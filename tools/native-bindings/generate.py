"""Generate local, relocation-aware native contracts from read-only PE fixtures."""

import argparse
import hashlib
import json
import re
import struct
import subprocess
import tempfile
from pathlib import Path


def unwind_ranges(image, entries):
    roots = {}

    def root(entry, visiting):
        if entry in roots:
            return roots[entry]
        if entry in visiting:
            raise ValueError("Cyclic PE chained unwind information")
        start, end, unwind = entry
        if not 0 <= start < end <= len(image) or unwind + 4 > len(image):
            raise ValueError("Invalid PE runtime function")
        flags = image[unwind] >> 3
        if flags & 4:
            chain = unwind + ((4 + image[unwind + 2] * 2 + 3) & ~3)
            if chain + 12 > len(image):
                raise ValueError("Invalid PE chained unwind record")
            parent = struct.unpack_from("<III", image, chain)
            result = root(parent, visiting | {entry})
        else:
            result = entry
        roots[entry] = result
        return result

    groups = {}
    for entry in entries:
        groups.setdefault(root(entry, set()), []).append(entry[:2])
    ranges = []
    for pieces in groups.values():
        start, end = sorted(pieces)[0]
        for next_start, next_end in sorted(pieces)[1:]:
            if next_start == end:
                end = next_end
            else:
                ranges.append((start, end))
                start, end = next_start, next_end
        ranges.append((start, end))
    return sorted(ranges)


class PE:
    def __init__(self, path):
        raw = Path(path).read_bytes()
        if raw[:2] != b"MZ":
            raise ValueError(f"Not a PE fixture: {path}")
        pe = struct.unpack_from("<I", raw, 0x3C)[0]
        if raw[pe : pe + 4] != b"PE\0\0":
            raise ValueError(f"Invalid PE signature: {path}")
        self.machine, count = struct.unpack_from("<HH", raw, pe + 4)
        optional = pe + 24
        magic = struct.unpack_from("<H", raw, optional)[0]
        if magic not in (0x10B, 0x20B):
            raise ValueError(f"Unsupported PE architecture: {path}")
        self.base = struct.unpack_from("<Q" if magic == 0x20B else "<I", raw, optional + (24 if magic == 0x20B else 28))[0]
        size, headers = struct.unpack_from("<II", raw, optional + 56)
        self.image = bytearray(size)
        self.image[:headers] = raw[:headers]
        self.sections = []
        table = optional + struct.unpack_from("<H", raw, pe + 20)[0]
        for i in range(count):
            entry = table + i * 40
            virtual, rva, length, offset = struct.unpack_from("<IIII", raw, entry + 8)
            flags = struct.unpack_from("<I", raw, entry + 36)[0]
            if rva + max(virtual, length) > size or offset + length > len(raw):
                raise ValueError(f"Invalid PE section: {path}")
            self.image[rva : rva + length] = raw[offset : offset + length]
            self.sections.append((rva, virtual, flags))
        directories = optional + (112 if magic == 0x20B else 96)
        self.relocations = {}
        rva, length = struct.unpack_from("<II", raw, directories + 5 * 8)
        end = rva + length
        while rva < end:
            page, block = struct.unpack_from("<II", self.image, rva)
            if block < 8 or block > end - rva or block % 2:
                raise ValueError(f"Invalid PE relocation block: {path}")
            for position in range(rva + 8, rva + block, 2):
                item = struct.unpack_from("<H", self.image, position)[0]
                kind = item >> 12
                if kind in (3, 10):
                    self.relocations[page + (item & 0xFFF)] = 4 if kind == 3 else 8
                elif kind:
                    raise ValueError(f"Unsupported PE relocation type {kind}: {path}")
            rva += block
        self.functions = []
        if magic == 0x20B:
            rva, length = struct.unpack_from("<II", raw, directories + 3 * 8)
            entries = [struct.unpack_from("<III", self.image, position) for position in range(rva, rva + length, 12)]
            self.functions = unwind_ranges(self.image, entries)

    def code(self, rva):
        return any(start <= rva < start + size and flags & 0x20000000 for start, size, flags in self.sections)

    def extent(self, rva, requested=4096):
        for start, end in self.functions:
            if start <= rva < end:
                return end - rva
        for start, size, _ in self.sections:
            if start <= rva < start + size:
                return min(requested, start + size - rva)
        raise ValueError(f"Native identifier 0x{rva:X} is outside the PE sections")


def probe(executable, fixture, ranges, scan_references=False):
    with tempfile.TemporaryDirectory(prefix="ketchup-native-") as directory:
        request = Path(directory) / "ranges.json"
        request.write_text(json.dumps({"ranges": ranges, "scanReferences": scan_references}), encoding="ascii")
        result = subprocess.run([str(executable), str(fixture), str(request)], capture_output=True, text=True)
        if result.returncode:
            raise ValueError(f"Native fixture decoder failed: {result.stderr.strip()}")
        return json.loads(result.stdout)


def contract(pe, decoded, key, reference=None):
    start = decoded["rva"]
    size = decoded["bytes"]
    canonical = bytearray(pe.image[start : start + size])
    fixups = {}
    for instruction in decoded["instructions"]:
        for operand in instruction["refs"]:
            if operand["relative"]:
                if start <= operand["target"] < start + size:
                    continue
            if not operand["relative"] and not operand.get("imageRva") and instruction["rva"] + operand["offset"] not in pe.relocations:
                continue
            fixups[instruction["rva"] - start + operand["offset"]] = (operand["bytes"], 0)
    for position, width in pe.relocations.items():
        if start <= position < start + size:
            if position + width > start + size:
                raise ValueError(f"Partial relocation in native contract 0x{key:X}")
            absolute = int.from_bytes(pe.image[position:position + width], "little")
            fixups[position - start] = (width, 3 if width == 4 and pe.base + start <= absolute < pe.base + start + size else 0)
    for fixup in decoded.get("rvaFixups", []):
        fixups[fixup["offset"]] = (4, fixup["kind"])
    for position, (width, kind) in fixups.items():
        if kind:
            origin = pe.base + start if kind == 3 else start
            value = (struct.unpack_from("<I", canonical, position)[0] - origin) & 0xFFFFFFFF
            struct.pack_into("<I", canonical, position, value)
        else:
            canonical[position : position + width] = bytes(width)
    mask = set(position + i for position, (width, _) in fixups.items() for i in range(width))
    pattern = " ".join("??" if i in mask else f"{byte:02X}" for i, byte in enumerate(pe.image[start : start + min(size, 64)]))
    return {
        "key": key,
        "pattern": pattern,
        "adjustment": 0,
        "reference": reference or {},
        "extent": size,
        "digest": hashlib.sha256(canonical).hexdigest(),
        "fixups": [(position, width, kind) for position, (width, kind) in sorted(fixups.items())],
        "executable": pe.code(key),
        "witnesses": [],
    }


def hash_at(pe, position, entry):
    if not pe.code(position) or position + entry["extent"] > len(pe.image):
        return None
    canonical = bytearray(pe.image[position : position + entry["extent"]])
    for offset, width, kind in entry["fixups"]:
        if kind:
            origin = pe.base + position if kind == 3 else position
            value = (struct.unpack_from("<I", canonical, offset)[0] - origin) & 0xFFFFFFFF
            struct.pack_into("<I", canonical, offset, value)
        else:
            canonical[offset : offset + width] = bytes(width)
    return hashlib.sha256(canonical).hexdigest()


def matches(pe, entry):
    pattern = b"".join(b"." if byte == "??" else re.escape(bytes.fromhex(byte)) for byte in entry["pattern"].split())
    expression = re.compile(b"(?=(" + pattern + b"))", re.DOTALL)
    results = []
    for start, size, flags in pe.sections:
        if not flags & 0x20000000:
            continue
        for found in expression.finditer(pe.image[start : start + size]):
            position = start + found.start()
            if position + entry["extent"] <= start + size and hash_at(pe, position, entry) == entry["digest"]:
                results.append(position)
    return results


def witness_target(pe, position, reference):
    operand = position + reference["offset"]
    if reference.get("imageRva"):
        target = struct.unpack_from("<I", pe.image, operand)[0]
    elif reference["relative"]:
        target = position + reference["end"] + struct.unpack_from("<i", pe.image, operand)[0]
    else:
        target = struct.unpack_from("<I" if reference["bytes"] == 4 else "<Q", pe.image, operand)[0] - pe.base
    target += reference.get("addend", 0)
    if reference.get("dereference"):
        target = struct.unpack_from("<I" if reference["dereference"] == 4 else "<Q", pe.image, target)[0] - pe.base
    return target


def owned_contract(executable, fixture, pe, entry, specification):
    start = int(specification["rva"], 0)
    decoded = probe(executable, fixture, [{"rva": start, "bytes": pe.extent(start), "stopAtReturn": True}])
    body = decoded["ranges"][0]
    result = contract(pe, body, entry["key"])
    result["reference"] = {
        "offset": 1, "end": 5, "bytes": 4, "relative": False,
        "addend": specification["createOffset"], "dereference": 4,
    }
    name_reference = {"offset": 6, "end": 10, "bytes": 4, "relative": False, "addend": 0}
    name = specification["name"].encode("ascii") + b"\0"
    name_position = witness_target(pe, start, name_reference)
    if pe.image[name_position : name_position + len(name)] != name:
        raise ValueError("Named native registration does not match its fixture")
    if witness_target(pe, start, result["reference"]) != entry["key"]:
        raise ValueError("Named native registration does not own the expected constructor")
    result["witnesses"] = [
        {**entry, "reference": result["reference"]},
        {"reference": name_reference, "extent": len(name), "digest": hashlib.sha256(name).hexdigest(),
         "fixups": [], "executable": False},
    ]
    return result


def disambiguate(executable, fixture, pe, bindings, bodies):
    ambiguous = [(entry, body, matches(pe, entry)) for entry, body in zip(bindings, bodies, strict=True)]
    calls = {}
    for entry, body, candidates in ambiguous:
        if not candidates:
            raise ValueError(f'Generated native contract 0x{entry["key"]:X} does not match its fixture')
        if len(candidates) == 1:
            continue
        for instruction in body["instructions"]:
            for operand in instruction["refs"]:
                if operand["kind"] == "call" and operand["relative"] and operand["bytes"] == 4 and pe.code(operand["target"]):
                    calls[operand["target"]] = None
    if calls:
        ranges = [{"rva": key, "bytes": pe.extent(key), "stopAtReturn": pe.machine == 0x14C} for key in calls]
        decoded = probe(executable, fixture, ranges)
        for key, body in zip(calls, decoded["ranges"], strict=True):
            calls[key] = contract(pe, body, key)
    for entry, body, candidates in ambiguous:
        if len(candidates) < 2:
            continue
        for instruction in body["instructions"]:
            for operand in instruction["refs"]:
                if operand["kind"] != "call" or operand["target"] not in calls:
                    continue
                expected = calls[operand["target"]]
                reference = {
                    "offset": instruction["rva"] - body["rva"] + operand["offset"],
                    "end": instruction["rva"] - body["rva"] + instruction["length"],
                    "bytes": operand["bytes"], "relative": True, "addend": 0,
                }
                kept = [position for position in candidates if hash_at(pe, witness_target(pe, position, reference), expected) == expected["digest"]]
                if len(kept) < len(candidates):
                    entry["witnesses"].append({**expected, "reference": reference})
                    candidates = kept
                if len(candidates) == 1:
                    break
            if len(candidates) == 1:
                break
        if len(candidates) != 1:
            raise ValueError(f'Cannot semantically disambiguate native contract 0x{entry["key"]:X}')


def inventory(specification, name):
    item = specification.get(name)
    if not item:
        return []
    text = (Path(__file__).resolve().parents[2] / item["file"]).read_text(encoding="utf-8")
    match = re.search(r"\b" + re.escape(item["array"]) + r"\s*\{", text)
    if not match:
        raise ValueError(f'Missing offline inventory {item["array"]}')
    start = match.end() - 1
    depth = 0
    for end in range(start, len(text)):
        depth += (text[end] == "{") - (text[end] == "}")
        if depth == 0:
            break
    else:
        raise ValueError("Unterminated offline native inventory")
    result = []
    for source in re.finditer(r"\bSource\s*\{", text[start:end]):
        begin = start + source.end() - 1
        depth = 0
        for finish in range(begin, end):
            depth += (text[finish] == "{") - (text[finish] == "}")
            if depth == 0:
                break
        key = re.search(r"\b0x[0-9A-Fa-f]+", text[begin:finish])
        if not key:
            raise ValueError("Offline native source has no identifier")
        result.append(int(key[0], 0))
    if not result:
        raise ValueError("Offline native inventory is empty")
    return result


def generate(executable, fixture, specification):
    pe = PE(fixture)
    code = list(dict.fromkeys([int(key, 0) for key in specification.get("code", [])]
        + inventory(specification, "codeInventory")))
    data = list(dict.fromkeys([int(key, 0) for key in specification.get("data", [])]
        + inventory(specification, "dataInventory")))
    data_owners = {int(key, 0): owner for key, owner in specification.get("dataOwners", {}).items()}
    extents = {int(key, 0): size for key, size in specification.get("extents", {}).items()}
    requested = [{"rva": key, "bytes": extents.get(key, pe.extent(key)),
        "stopAtReturn": pe.machine == 0x14C and key not in extents} for key in code]
    data_scope = [int(key, 0) for key in specification.get("dataScope", [])]
    decoded = probe(executable, fixture, requested,
        scan_references=not data_scope and any(key not in data_owners for key in data))
    if data_scope:
        for key in data:
            if key in data_owners:
                continue
            for owner in data_scope:
                body = next(item for item in decoded["ranges"] if item["rva"] == owner)
                if any(ref["target"] == key for instruction in body["instructions"] for ref in instruction["refs"]):
                    data_owners[key] = owner
                    break
            else:
                raise ValueError(f"No selected native consumer references data identifier 0x{key:X}")
    bindings = []
    contracts = {}
    bodies = []
    owners = specification.get("owners", {})
    links = specification.get("links", {})
    families = {int(key, 0) for key in specification.get("families", [])}
    for body, key in zip(decoded["ranges"], code, strict=True):
        entry = contract(pe, body, key)
        contracts[key] = entry
        if f"0x{key:X}" in owners:
            entry = owned_contract(executable, fixture, pe, entry, owners[f"0x{key:X}"])
        else:
            bodies.append(body)
        bindings.append(entry)
    ordinary = [(entry, body) for entry, body in zip(
        [entry for entry in bindings if not entry["witnesses"]], bodies, strict=True)
        if f'0x{entry["key"]:X}' not in links and entry["key"] not in families]
    disambiguate(executable, fixture, pe, [entry for entry, _ in ordinary], [body for _, body in ordinary])
    for index, entry in enumerate(bindings):
        if f'0x{entry["key"]:X}' not in links:
            continue
        link = links[f'0x{entry["key"]:X}']
        owner = int(link["owner"], 0)
        target = int(link["data"], 0)
        body = next(item for item in decoded["ranges"] if item["rva"] == owner)
        instruction, operand = next(
            (instruction, ref) for instruction in body["instructions"] for ref in instruction["refs"]
            if ref["target"] == target and ref["bytes"] in (4, 8)
            and (ref["relative"] or instruction["rva"] + ref["offset"] in pe.relocations))
        reference = {
            "offset": instruction["rva"] - owner + operand["offset"],
            "end": instruction["rva"] - owner + instruction["length"],
            "bytes": operand["bytes"], "relative": operand["relative"],
            "addend": link.get("addend", 0), "dereference": link.get("dereference", 0),
        }
        if witness_target(pe, owner, reference) != entry["key"]:
            raise ValueError(f'Native relation does not own code identifier 0x{entry["key"]:X}')
        source = next(item for item in bindings if item["key"] == owner)
        chain = list(source.get("chain", []))
        if source["reference"]:
            chain.append({**contracts[owner], "reference": source["reference"]})
        chain.append({**contracts[entry["key"]], "reference": reference})
        bindings[index] = {**source, "key": entry["key"], "reference": {}, "chain": chain}
    owners = []
    for key in data:
        if key in data_owners:
            relation = data_owners[key]
            if isinstance(relation, str):
                relation = {"owner": relation}
            elif isinstance(relation, int):
                relation = {"owner": hex(relation)}
            owner = int(relation["owner"], 0)
            target = int(relation.get("target", hex(key)), 0)
            body = next(item for item in decoded["ranges"] if item["rva"] == owner)
            references = [
                (instruction, ref) for instruction in body["instructions"] for ref in instruction["refs"]
                if ref["target"] == target and ref["bytes"] in (4, 8)
                and (ref["relative"] or ref.get("imageRva") or instruction["rva"] + ref["offset"] in pe.relocations)
            ]
            if not references:
                raise ValueError(f"Native owner 0x{owner:X} does not reference data identifier 0x{key:X}")
            instruction, ref = references[0]
            source = next(entry for entry in bindings if entry["key"] == owner)
            reference = {
                "offset": instruction["rva"] - owner + ref["offset"],
                "end": instruction["rva"] - owner + instruction["length"],
                "bytes": ref["bytes"], "relative": ref["relative"], "addend": relation.get("addend", 0),
                "dereference": relation.get("dereference", 0),
                "imageRva": ref.get("imageRva", False),
            }
            if witness_target(pe, owner, reference) != key:
                raise ValueError(f"Native data relation does not own identifier 0x{key:X}")
            chain = list(source.get("chain", []))
            if source["reference"]:
                chain.append({**contracts[owner], "reference": source["reference"]})
            bindings.append({**source, "key": key, "executable": pe.code(key), "reference": reference, "chain": chain,
                "equivalents": [{
                "offset": item["rva"] - owner + operand["offset"],
                "end": item["rva"] - owner + item["length"],
                "bytes": operand["bytes"], "relative": operand["relative"],
                "addend": relation.get("addend", 0), "dereference": relation.get("dereference", 0),
                "imageRva": operand.get("imageRva", False),
            } for item, operand in references[1:]]})
            continue
        candidates = [
            ref for ref in decoded["refs"]
            if ref["target"] == key and ref["bytes"] in (4, 8)
            and (ref["relative"] or ref["rva"] + ref["offset"] in pe.relocations)
        ]
        if not candidates:
            raise ValueError(f"No validated native reference to data identifier 0x{key:X}")
        owners.append((key, candidates[0]))
    if owners:
        ranges = [{"rva": ref["rva"], "bytes": pe.extent(ref["rva"]), "stopAtReturn": pe.machine == 0x14C} for _, ref in owners]
        output = probe(executable, fixture, ranges)
        for (key, ref), body in zip(owners, output["ranges"], strict=True):
            bindings.append(contract(pe, body, key, {
                "offset": ref["offset"], "end": ref["length"], "bytes": ref["bytes"],
                "relative": ref["relative"], "addend": 0,
            }))
    for key, site in specification.get("sites", {}).items():
        key = int(key, 0)
        owner = int(site["owner"], 0)
        offset = site["offset"]
        source = next(item for item in bindings if item["key"] == owner)
        if key != owner + offset or source["reference"] or not 0 <= offset < source["extent"]:
            raise ValueError("Invalid local native instruction site")
        bindings.append({**source, "key": key, "reference": {
            "offset": 0, "end": 0, "bytes": 0, "relative": False, "addend": offset,
        }})
    return pe.machine, bindings


def emit(name, machine, bindings):
    def fixup_text(items):
        kinds = ("Address", "ImageRvaOperand", "ImageRvaData", "InternalAbsolute")
        return ", ".join(f"Fixup {{{position}, {width}, Fixup::Kind::{kinds[kind]}}}" for position, width, kind in items)

    lines = [f"namespace {name}", "{"]
    for entry in bindings:
        if entry["fixups"]:
            entries = fixup_text(entry["fixups"])
            lines.append(f'    inline constexpr std::array fixups_{entry["key"]:X} {{{entries}}};')
        for index, witness in enumerate(entry["witnesses"]):
            if witness["fixups"]:
                entries = fixup_text(witness["fixups"])
                lines.append(f'    inline constexpr std::array fixups_{entry["key"]:X}_w{index} {{{entries}}};')
        if entry["witnesses"]:
            lines.append(f'    inline constexpr std::array witnesses_{entry["key"]:X} {{')
            for index, witness in enumerate(entry["witnesses"]):
                ref = witness["reference"]
                fixups = f'fixups_{entry["key"]:X}_w{index}' if witness["fixups"] else "{}"
                lines.append(
                    f'        Binding::Witness {{{{{ref["offset"]}, {ref["end"]}, {ref["bytes"]}, '
                    f'{str(ref["relative"]).lower()}, {ref["addend"]}, {ref.get("dereference", 0)}, {str(ref.get("imageRva", False)).lower()}}}, '
                    f'{witness["extent"]}, "{witness["digest"]}", {fixups}, {str(witness["executable"]).lower()}}},'
                )
            lines.append("    };")
        if entry.get("chain"):
            for index, step in enumerate(entry["chain"]):
                if step["fixups"]:
                    lines.append(f'    inline constexpr std::array fixups_{entry["key"]:X}_s{index} '
                        f'{{{fixup_text(step["fixups"])}}};')
            lines.append(f'    inline constexpr std::array chain_{entry["key"]:X} {{')
            for index, step in enumerate(entry["chain"]):
                ref = step["reference"]
                fixups = f'fixups_{entry["key"]:X}_s{index}' if step["fixups"] else "{}"
                lines.append(
                    f'        Binding::Witness {{{{{ref["offset"]}, {ref["end"]}, {ref["bytes"]}, '
                    f'{str(ref["relative"]).lower()}, {ref["addend"]}, {ref.get("dereference", 0)}, '
                    f'{str(ref.get("imageRva", False)).lower()}}}, '
                    f'{step["extent"]}, "{step["digest"]}", {fixups}, {str(step["executable"]).lower()}}},'
                )
            lines.append("    };")
        if entry.get("equivalents"):
            lines.append(f'    inline constexpr std::array equivalents_{entry["key"]:X} {{')
            for ref in entry["equivalents"]:
                lines.append(f'        Reference {{{ref["offset"]}, {ref["end"]}, {ref["bytes"]}, '
                    f'{str(ref["relative"]).lower()}, {ref["addend"]}, {ref.get("dereference", 0)}, {str(ref.get("imageRva", False)).lower()}}},')
            lines.append("    };")
    lines.append("    inline constexpr std::array bindings {")
    for entry in bindings:
        ref = entry["reference"]
        reference = "{}" if not ref else (
            f'{{{ref["offset"]}, {ref["end"]}, {ref["bytes"]}, '
            f'{str(ref["relative"]).lower()}, {ref["addend"]}, {ref.get("dereference", 0)}, {str(ref.get("imageRva", False)).lower()}}}'
        )
        fixups = f'fixups_{entry["key"]:X}' if entry["fixups"] else "{}"
        witnesses = f'witnesses_{entry["key"]:X}' if entry["witnesses"] else "{}"
        equivalents = f'equivalents_{entry["key"]:X}' if entry.get("equivalents") else "{}"
        chain = f'chain_{entry["key"]:X}' if entry.get("chain") else "{}"
        lines.append(
            f'        Binding {{0x{entry["key"]:X}, "{entry["pattern"]}", {entry["adjustment"]}, '
            f'{reference}, {entry["extent"]}, "{entry["digest"]}", {fixups}, '
            f'{str(entry["executable"]).lower()}, {witnesses}, {equivalents}, {chain}}},'
        )
    lines.extend(["    };", f'    inline constexpr Profile profile {{"{name}", 0x{machine:X}, bindings}};', "}"])
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, required=True)
    parser.add_argument("--specification", type=Path, required=True)
    parser.add_argument("--profile", required=True)
    parser.add_argument("--output", type=Path, required=True)
    arguments = parser.parse_args()
    specifications = json.loads(arguments.specification.read_text(encoding="ascii"))
    specification = {"name": arguments.profile, **specifications[arguments.profile]}
    machine, bindings = generate(arguments.probe, arguments.fixture, specification)
    text = (
        '#pragma once\n\n#include "ketchup_native_bindings.h"\n#include <array>\n\n'
        "// Generated from local instruction contracts, not executable identities.\n"
        "namespace Ketchup::NativeBindings::Profiles\n{\n"
        + emit(specification["name"], machine, bindings)
        + "\n}\n"
    )
    arguments.output.write_text(text, encoding="ascii")
    print(f'Generated {len(bindings)} native bindings for {specification["name"]}')


if __name__ == "__main__":
    main()

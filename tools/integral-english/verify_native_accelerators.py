"""Read-only validation of the MGS1 x64 accelerator catalogue.

Without --exe, checks the published metadata only. With --exe, independently
discovers registration records and verifies every mapping and SDK selector.
This verifies structure and provenance, not reverse-engineered intent.
"""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

DOCS = Path(__file__).resolve().parents[2] / "docs"


def check(condition, message):
    if not condition:
        raise ValueError(message)


def identity(table, ordinal):
    return f"{table}:{ordinal:04d}"


class PE:
    def __init__(self, data):
        self.data = data
        check(data[:2] == b"MZ", "Not a PE executable")
        pe = self.unpack("<I", 0x3C)[0]
        check(data[pe:pe + 4] == b"PE\0\0", "Invalid PE signature")
        machine, count = self.unpack("<HH", pe + 4)
        check(machine == 0x8664, "Expected an AMD64 executable")
        optional = pe + 24
        check(self.unpack("<H", optional)[0] == 0x20B, "Expected PE32+")
        self.base = self.unpack("<Q", optional + 24)[0]
        self.image_size = self.unpack("<I", optional + 56)[0]
        self.sections = []
        table = optional + self.unpack("<H", pe + 20)[0]
        for index in range(count):
            at = table + 40 * index
            name = data[at:at + 8].rstrip(b"\0").decode("ascii")
            _, rva, size, offset = self.unpack("<IIII", at + 8)
            flags = self.unpack("<I", at + 36)[0]
            check(offset + size <= len(data), f"Truncated section: {name}")
            self.sections.append((name, rva, size, offset, flags))

    def unpack(self, fmt, offset):
        check(0 <= offset <= len(self.data) - struct.calcsize(fmt), "Truncated PE data")
        return struct.unpack_from(fmt, self.data, offset)

    def offset(self, rva, size):
        for _, start, length, offset, _ in self.sections:
            if start <= rva and rva + size <= start + length:
                return offset + rva - start
        raise ValueError(f"RVA is not file-backed: {rva:#x}+{size:#x}")

    def read(self, rva, size):
        at = self.offset(rva, size)
        return self.data[at:at + size]

    def executable(self, rva):
        return any(flags & 0x20000000 and start <= rva < start + size
                   for _, start, size, _, flags in self.sections)

    def string(self, pointer):
        at = self.offset(pointer - self.base, 1)
        end = self.data.find(b"\0", at, at + 512)
        check(end >= at, "Unterminated module string")
        return self.data[at:end].decode("ascii")

    def records(self):
        names = {}
        for _, start, size, offset, _ in self.sections:
            for match in re.finditer(rb"\b(?:mgs_[a-z0-9_]+|acc_[a-z0-9_]+)\0",
                                     self.data[offset:offset + size]):
                names[self.base + start + match.start()] = match[0][:-1].decode("ascii")
        result = {}
        for section, start, size, offset, _ in self.sections:
            if section not in (".data", ".rdata"):
                continue
            for delta in range(0, size - 39, 8):
                name_pointer, checksum, _, table, count = self.unpack("<QIIQI", offset + delta)
                if name_pointer not in names or not 0 < count < 0x10000:
                    continue
                table_rva = table - self.base
                if not any(begin <= table_rva and table_rva + count * 16 <= begin + length
                           for _, begin, length, _, _ in self.sections):
                    continue
                entries = []
                for ordinal in range(count):
                    guest, handler = struct.unpack("<I4xQ", self.read(table_rva + ordinal * 16, 16))
                    if not self.executable(handler - self.base):
                        break
                    entries.append((guest, handler - self.base))
                if len(entries) != count:
                    continue
                name = names[name_pointer]
                check(name not in result, f"Duplicate module record: {name}")
                deps = []
                if name.startswith("mgs_"):
                    properties = self.unpack("<Q", offset + delta + 32)[0] - self.base
                    for pair in range(64):
                        key, value = struct.unpack("<QQ", self.read(properties + pair * 16, 16))
                        if not key:
                            break
                        if self.string(key) == "deps":
                            deps = self.string(value).split(",")
                    else:
                        raise ValueError(f"Unterminated properties: {name}")
                result[name] = dict(record_rva=start + delta, checksum=checksum,
                                    table_rva=table_rva, entries=entries, dependencies=deps)
        return result


def validate_rows(rows, manifest):
    check(manifest["schema"] == 1, "Unsupported catalogue schema")
    tables = {table["name"]: table for table in manifest["tables"]}
    check(len(tables) == len(manifest["tables"]), "Duplicate table")
    expected = {identity(name, ordinal) for name, table in tables.items()
                for ordinal in range(table["count"])}
    seen = set()
    for row in rows:
        key = row["id"]
        check(key not in seen, f"Duplicate registration: {key}")
        seen.add(key)
        table = tables[row["table"]]
        check(key == identity(row["table"], int(row["ordinal"])), f"Invalid identity: {key}")
        check(row["role"] == table["role"], f"Wrong table role: {key}")
        check(row["bucket"] in manifest["buckets"], f"Unknown bucket: {key}")
        check(row["confidence"] in manifest["confidence"], f"Unknown confidence: {key}")
        check(row["mode"] in manifest["modes"], f"Unknown execution mode: {key}")
        guest, dispatch, handler = (int(row[column], 0)
                                    for column in ("guest_pc", "dispatch_pc", "handler_rva"))
        check(0 <= guest <= 0xFFFFFFFF and dispatch == guest & 0x1FFFFFFF,
              f"Invalid dispatch alias: {key}")
        check(0 < handler < manifest["image_size"], f"Invalid handler RVA: {key}")
        if row["confidence"] == "unresolved":
            check(row["bucket"] == "unresolved", f"Invented unresolved classification: {key}")
    check(seen == expected, "Missing or unexpected registrations")
    check(len(rows) == manifest["registrations"], "Registration count mismatch")
    check(len({row["handler_rva"] for row in rows}) == manifest["distinct_handlers"],
          "Distinct handler count mismatch")
    for field in ("bucket", "confidence", "role", "mode"):
        check(dict(sorted(Counter(row[field] for row in rows).items())) == manifest[field + "_counts"],
              f"{field} totals mismatch")
    by_id = {row["id"]: row for row in rows}
    for row in rows:
        if row["role"] != "supplemental":
            check(not row["primary_id"] and not row["overrides_primary"],
                  f"Unexpected supplemental relationship: {row['id']}")
            continue
        primary = by_id[row["primary_id"]]
        check(primary["table"] == tables[row["table"]]["primary"] and
              primary["dispatch_pc"] == row["dispatch_pc"], "Invalid primary relationship")
        check(row["overrides_primary"] == str(primary["handler_rva"] != row["handler_rva"]).lower(),
              "Invalid override flag")
    for vector in manifest["sdk_vectors"]:
        check(len(vector["entries"]) == vector["count"], "SDK vector count mismatch")
        check([entry["selector"] for entry in vector["entries"]] == list(range(vector["count"])),
              "Missing SDK selectors")
        check(vector["module"] in tables and tables[vector["module"]]["role"] == "library",
              "Unknown SDK vector module")


def verify_executable(data, rows, manifest):
    check(hashlib.sha256(data).hexdigest() == manifest["executable_sha256"],
          "Executable SHA-256 mismatch; this catalogue is build-specific")
    pe = PE(data)
    check(pe.image_size == manifest["image_size"], "Image size mismatch")
    records = pe.records()
    check(set(records) == {table["name"] for table in manifest["tables"]},
          "Discovered registration records differ from catalogue")
    by_table = {}
    for row in rows:
        by_table.setdefault(row["table"], {})[int(row["ordinal"])] = row
    for table in manifest["tables"]:
        actual = records[table["name"]]
        for field in ("record_rva", "table_rva", "checksum", "dependencies"):
            check(actual[field] == table[field], f"{table['name']}: {field} changed")
        check(len(actual["entries"]) == table["count"], "Table count changed")
        for ordinal, (guest, handler) in enumerate(actual["entries"]):
            row = by_table[table["name"]][ordinal]
            check((guest, handler) == (int(row["guest_pc"], 0), int(row["handler_rva"], 0)),
                  f"Registration changed: {row['id']}")
    for vector in manifest["sdk_vectors"]:
        for entry in vector["entries"]:
            pointer = struct.unpack("<Q", pe.read(vector["table_rva"] + entry["selector"] * 8, 8))[0]
            actual = pointer - pe.base if pointer else None
            check(actual == entry["handler_rva"], f"SDK selector changed: {vector['module']}")
            check(actual is None or pe.executable(actual), "SDK target is not executable")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, help="Installed METAL GEAR SOLID.exe")
    parser.add_argument("--catalogue", type=Path, default=DOCS / "MGS1-native-accelerators.csv")
    parser.add_argument("--manifest", type=Path, default=DOCS / "MGS1-native-accelerators.json")
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        check(hashlib.sha256(args.catalogue.read_bytes()).hexdigest() == manifest["catalogue_sha256"],
              "Catalogue SHA-256 mismatch")
        with args.catalogue.open(encoding="utf-8", newline="") as handle:
            rows = list(csv.DictReader(handle))
        validate_rows(rows, manifest)
        if args.exe:
            verify_executable(args.exe.read_bytes(), rows, manifest)
        print(f"Verified {len(rows)} registrations, {len(manifest['tables'])} tables, "
              f"{len(manifest['sdk_vectors'])} SDK vectors"
              + (" against executable" if args.exe else " (metadata only)"))
        return 0
    except (OSError, ValueError, KeyError, struct.error) as error:
        print(f"Verification failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

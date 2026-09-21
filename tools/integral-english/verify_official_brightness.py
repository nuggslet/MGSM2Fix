"""Reproduce regional brightness fixes without distributing game artwork.

The default check regenerates the blank-only runtime header from pinned source
metadata. --game additionally checks all twelve original textures and official
replacements. --compiled checks the table dumped by test_mgs1_official; --asi
checks the blank payloads in a build. None of these checks deploys to the game.
"""
import argparse
from collections import defaultdict
import csv
from dataclasses import dataclass
import json
from pathlib import Path
import struct

from iso import Disc
from m2archive import Archive
import pcx4
from verify_official_catalogue import DOCS, check, sha256, validate_rows, verify_descriptors

HEADER = DOCS.parent / "src" / "games" / "mgs1" / "generated" / "mgs1_brightness.h"


@dataclass(frozen=True)
class Region:
    title: int
    version: str
    height: int
    first_blank: int
    splice: int
    size: int
    original_sha256: str


REGIONS = (
    Region(981, "USA", 70, 46, 4196, 5852,
           "0212fd509c6a95011f6e887584a0cf6d129a0e585e0c0dde541b31625df1aed1"),
    Region(982, "UK", 70, 46, 4196, 5852,
           "fad6f9a850fe00bf9553e9f0ddb60255734767812df056d79d422527269312a9"),
    Region(983, "GERMANY", 110, 81, 6075, 7876,
           "0810a076113bb7fa57d2c3447f2a9828ae815b6e61371fc4421e66474e3d2379"),
    Region(984, "FRANCE", 110, 76, 4877, 6792,
           "e4a31ba9580a548d758100a82e84a307360a3e38b1d43a056e5c47a2008cb7e0"),
    Region(985, "ITALY", 110, 77, 4902, 6748,
           "04f3ee53f39a1be46ac5613a303dccc347a60627dd14e0c431942e00e615fe10"),
    Region(986, "SPAIN", 110, 81, 4987, 6708,
           "e7b8a4668bb1e4b6382cf4e3020c013b86c309a43c75447d427c9288235e8564"),
)


@dataclass(frozen=True)
class Target:
    region: Region
    disc: int
    image: str
    cooked: int
    pieces: tuple

    @property
    def start(self):
        return raw_offset(self.cooked)

    @property
    def end(self):
        return raw_offset(self.cooked + self.region.size - 1) + 1


def raw_offset(cooked):
    check(cooked >= 0, "Negative cooked offset")
    return cooked // 2048 * 2352 + 24 + cooked % 2048


def cooked_offset(raw):
    sector, within = divmod(raw, 2352)
    check(24 <= within < 2072, "Offset is outside a sector payload")
    return sector * 2048 + within - 24


def chunks(cooked, data):
    result = []
    while data:
        count = min(2048 - cooked % 2048, len(data))
        result.append((raw_offset(cooked), data[:count]))
        cooked += count
        data = data[count:]
    return result


def blank_pixels(region):
    rows = [[0 if region.height == 110 else 12] * 232
            for _ in range(region.height - region.first_blank)]
    if region.height == 70:
        # Preserve the English canvas's two thin green backdrop edges.
        for y, row in enumerate(rows, region.first_blank):
            row[227] = 1
            if y < 68:
                row[1] = 1
    return rows


def payload(region):
    rows = blank_pixels(region)
    return pcx4.encode(bytes(128), 232, len(rows), [(0, 0, 0)] * 16, rows)[128:]


def row_boundaries(blob):
    check(len(blob) >= 128 and blob[65] == 4, "Expected four-plane PCX")
    stride = struct.unpack_from("<H", blob, 66)[0]
    height = struct.unpack_from("<H", blob, 10)[0] - struct.unpack_from("<H", blob, 6)[0] + 1
    check(stride > 0 and 0 < height <= 256, "Invalid PCX row dimensions")
    boundaries = [128]
    at = 128
    for _ in range(height):
        decoded = 0
        while decoded < stride * 4:
            check(at < len(blob), "Truncated PCX row")
            byte = blob[at]
            at += 1
            if byte > 0xC0:
                check(at < len(blob), "Truncated PCX run")
                decoded += byte - 0xC0
                at += 1
            else:
                decoded += 1
            check(decoded <= stride * 4, "PCX run crosses a row boundary")
        boundaries.append(at)
    return boundaries


def catalogue():
    manifest = json.loads((DOCS / "MGS1-official-patches.json").read_text())
    path = DOCS / manifest["catalogue"]
    check(sha256(path.read_bytes()) == manifest["catalogue_sha256"], "Source catalogue checksum differs")
    with path.open(newline="", encoding="utf-8") as handle:
        rows = list(csv.DictReader(handle))
    validate_rows(rows, manifest)
    return rows, manifest


def targets(rows):
    regions = {region.title: region for region in REGIONS}
    groups = defaultdict(list)
    brightness = [row for row in rows if row["bucket"] == "display.brightness-help"]
    check(len(brightness) == 54, "Brightness descriptor coverage changed")
    for row in brightness:
        check(row["kind"] == "cd" and row["availability"] == "available", "Unavailable brightness descriptor")
        observations = json.loads(row["observations"])
        check(len(observations) == 1, "Ambiguous brightness image")
        observation = observations[0]
        check(observation["stage"] == "option" and not observation.get("issues"), "Unverified brightness target")
        check(len(observation["resources"]) == 1
              and observation["resources"][0]["name"] == "2fbd.p", "Brightness target changed")
        groups[int(row["title"]), int(row["disc"])].append((row, observation))
    check(set(groups) == {(title, disc) for title in regions for disc in (0, 1)},
          "Regional brightness coverage changed")
    result = []
    for (title, disc), pieces in sorted(groups.items()):
        region = regions[title]
        pieces.sort(key=lambda pair: pair[1]["resources"][0]["offset"])
        first, observation = pieces[0]
        cooked = cooked_offset(int(first["offset"], 0))
        extent = 0
        for row, obs in pieces:
            resource = obs["resources"][0]
            check(resource["offset"] == extent and resource["size"] == region.size
                  and obs["image"] == observation["image"], "Noncontiguous brightness fragments")
            check(cooked_offset(int(row["offset"], 0)) == cooked + extent, "Fragment address changed")
            extent += int(row["size"])
        check(extent == region.size and region.splice + len(payload(region)) <= extent,
              "Brightness payload exceeds its original resource")
        result.append(Target(region, disc, observation["image"], cooked, tuple(pieces)))
    selected = {row["id"] for row in brightness}
    matched = {row["id"] for row in rows if row["kind"] == "cd"
               and any(int(row["title"]) == target.region.title and int(row["disc"]) == target.disc
                       and target.start <= int(row["offset"], 0) < target.end for target in result)}
    check(matched == selected, "Brightness ranges capture another functional bucket")
    return result


def records(selected):
    result = []
    for mode in ("collection", "fixed", "original"):
        if mode != "collection":
            result += [(mode, "range", target.region.title, "", target.disc, target.start, target.end, "")
                       for target in selected]
        if mode == "fixed":
            result += [(mode, "patch", target.region.title, target.region.version, target.disc, offset, 0, data.hex())
                       for target in selected
                       for offset, data in chunks(target.cooked + target.region.splice, payload(target.region))]
    return result


def render(selected):
    unique = {payload(target.region): "" for target in selected}
    lines = [
        "// Generated by tools/integral-english/verify_official_brightness.py --write.",
        "// Blank/background pixels only; no extracted game text or artwork.",
        "#pragma once", "", '#include "patch_range.h"',
        "#include <array>", "#include <span>", "#include <string_view>", "",
        "namespace MGS1Brightness", "{",
        "    enum class Mode { Collection, Fixed, Original };", "",
        "    struct Patch {", "        unsigned title;",
        "        std::string_view version;", "        unsigned disk;",
        "        uint64_t offset;", "        std::span<const unsigned char> data;", "    };", "",
    ]
    for index, data in enumerate(unique):
        name = f"Blank{index}"
        unique[data] = name
        lines.append(f"    inline constexpr unsigned char {name}[{len(data)}] = {{")
        for at in range(0, len(data), 12):
            lines.append("        " + ", ".join(f"0x{byte:02X}" for byte in data[at:at + 12]) + ",")
        lines += ["    };", ""]
    lines.append(f"    inline constexpr std::array<PatchRange, {len(selected)}> SourceRanges {{{{")
    for target in selected:
        lines.append(f"        {{{target.region.title}, {target.disc}, 0x{target.start:X}ull, 0x{target.end:X}ull}},")
    lines += ["    }};", ""]
    patches = [record for record in records(selected) if record[1] == "patch"]
    lines.append(f"    inline constexpr std::array<Patch, {len(patches)}> FixedPatches {{{{")
    for target in selected:
        data = payload(target.region)
        at = 0
        for offset, part in chunks(target.cooked + target.region.splice, data):
            lines.append(f'        {{{target.region.title}, "{target.region.version}", {target.disc}, '
                         f'0x{offset:X}ull, {{{unique[data]} + {at}, {len(part)}}}}},')
            at += len(part)
    lines += [
        "    }};", "",
        "    inline constexpr std::span<const PatchRange> Ranges(Mode mode) {",
        "        return mode == Mode::Collection ? std::span<const PatchRange>{} : SourceRanges;",
        "    }", "",
        "    inline constexpr std::span<const Patch> Patches(Mode mode) {",
        "        return mode == Mode::Fixed ? FixedPatches : std::span<const Patch>{};",
        "    }", "}", "",
    ]
    return "\n".join(lines)


def compiled_records(path):
    with path.open(newline="", encoding="ascii") as handle:
        return [(row["mode"], row["kind"], int(row["title"]), row["version"], int(row["disc"]),
                 int(row["start"]), int(row["end"]), row["data"]) for row in csv.DictReader(handle)]


def verify_sources(game, selected, rows, manifest, compiled):
    archive = Archive(str(game / "windata" / "alldata.bin"))
    by_id = {row["id"]: row for row in rows}
    for table in manifest["tables"]:
        if int(table["title"]) in {region.title for region in REGIONS}:
            verify_descriptors(archive, table, by_id, manifest["selection"]["pad_suffix"])
    images = {image["id"]: image for image in manifest["images"]}
    patches = [record for record in compiled if record[1] == "patch"]
    for target in selected:
        region = target.region
        image = images[target.image]
        disc = Disc(str(game / image["archive"]), image["offset"])
        try:
            original = disc.read(target.cooked // 2048,
                                 target.cooked % 2048 + region.size)[target.cooked % 2048:]
        finally:
            disc.f.close()
        check(sha256(original) == region.original_sha256, f"Original texture changed: {target.image}")
        check(row_boundaries(original)[region.first_blank] == region.splice, "Retained-row offset changed")
        official = bytearray(original)
        for row, observation in target.pieces:
            at = observation["resources"][0]["offset"]
            data = archive.extract(row["member"])
            check(sha256(data) == row["payload_sha256"]
                  and sha256(original[at:at + len(data)]) == observation["original_sha256"],
                  f"Official fragment changed: {row['id']}")
            official[at:at + len(data)] = data
        check(pcx4.decode(official)[:2] == (232, region.height), "Official texture dimensions changed")
        fixed = bytearray(original)
        for _, _, title, version, disk, raw, _, hex_data in patches:
            if (title, version, disk) != (region.title, region.version, target.disc):
                continue
            data = bytes.fromhex(hex_data)
            at = cooked_offset(raw) - target.cooked
            check(region.splice <= at < at + len(data) <= region.size, "Compiled write escapes blank tail")
            fixed[at:at + len(data)] = data
        before = pcx4.decode(original)
        after = pcx4.decode(fixed)
        check(len(fixed) == len(original) and fixed[:region.splice] == original[:region.splice],
              "Texture header, palette or retained encoded rows changed")
        check(after[:3] == before[:3] and after[3][:region.first_blank] == before[3][:region.first_blank],
              "Retained text pixels changed")
        check(after[3][region.first_blank:] == blank_pixels(region), "Return instruction was not blanked exactly")
        check(before[3][region.first_blank:] != after[3][region.first_blank:], "Original return instruction missing")
        print(f"{region.version} disc {target.disc + 1}: 232x{region.height}; "
              f"rows 0-{region.first_blank - 1} unchanged; return instruction removed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path)
    parser.add_argument("--compiled", type=Path, help="CSV dumped by test_mgs1_official")
    parser.add_argument("--asi", type=Path)
    parser.add_argument("--write", action="store_true", help="Regenerate the blank-only runtime header")
    args = parser.parse_args()
    try:
        rows, manifest = catalogue()
        selected = targets(rows)
        expected = render(selected)
        if args.write:
            HEADER.write_text(expected, encoding="ascii", newline="\n")
        check(HEADER.read_text(encoding="ascii") == expected, "Brightness header differs; regenerate with --write")
        compiled = records(selected)
        if args.compiled:
            compiled = compiled_records(args.compiled)
            check(compiled == records(selected), "Compiled brightness modes, ranges, routes or bytes differ")
        if args.asi:
            binary = args.asi.read_bytes()
            check(all(payload(region) in binary for region in REGIONS), "Built ASI is missing a blank payload")
        if args.game:
            verify_sources(args.game, selected, rows, manifest, compiled)
        writes = sum(row[1] == "patch" for row in compiled)
        print(f"Brightness: 54 descriptors, 12 textures, {writes} sector-safe fixed writes; header verified.")
    except (OSError, ValueError, struct.error) as error:
        parser.exit(1, f"Brightness verification failed: {error}\n")


if __name__ == "__main__":
    main()

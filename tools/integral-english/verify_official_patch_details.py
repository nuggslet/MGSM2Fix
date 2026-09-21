"""Verify or regenerate the player-facing MGS1 official patch detail catalogue.

Without --game, validate the published mapping. With --game, independently read
every available payload/preimage and reproduce its change metadata. --write
updates the two detail catalogues, never the game or runtime selector catalogue.
Requires lz4 only when reading the game's compressed boot snapshots.
"""
import argparse
from collections import Counter
from contextlib import ExitStack
import csv
from dataclasses import dataclass
import io
import json
from pathlib import Path
import re
import struct

from m2archive import Archive, Psb
from verify_official_catalogue import (
    DOCS, check, selected_payload, sha256, validate_rows, verify_descriptors,
)

CATEGORIES = {
    "integration.bridge": "Controller settings, achievements and automatic disc-change integration",
    "controls.codec-dialogue": "Button instructions during Codec calls",
    "controls.cutscene-dialogue": "Button instructions in cutscene subtitles",
    "controls.codec-ui": "Codec interface button hints",
    "controls.item-descriptions": "Item and weapon use-button help",
    "controls.font-glyphs": "Menu and View button symbol artwork",
    "controls.start-prompt": "Title-screen start-button artwork",
    "controls.torture-prompt": "Torture recovery and surrender button artwork",
    "controls.key-config-code": "Open the collection's controller settings",
    "controls.key-config-script": "Controller-settings menu navigation",
    "storage.labels": "Saving, loading and storage terminology",
    "content.guard-clothing": "Guard clothing",
    "content.medical-palettes": "Medicine and ration packaging colours",
    "content.ghost-photos": "Ghost photographs",
    "display.brightness-help": "Screen-brightness instructions",
    "display.texture-edge": "Texture-edge appearance",
    "display.font-width": "Bitmap letter spacing for e and p",
    "discs.prompts": "Disc-change instructions",
    "text.french-line-wrap": "French briefing subtitle line wrapping",
    "ui.result-bypass": "Results-screen flow",
    "achievements.photo": "Photograph achievements",
    "achievements.vr-start": "VR mission-start achievement signals",
    "achievements.vr-complete": "VR mission-completion achievement signals",
    "cutscenes.effect-lifetimes": "Cutscene smoke and explosion duration",
    "dialogue.voice-unavailable": "Unavailable cutscene-dialogue patch",
    "dialogue.codec-unavailable": "Unavailable Codec-dialogue patch",
}
SELECTORS = {
    **dict.fromkeys(("controls.codec-dialogue", "controls.cutscene-dialogue",
                     "controls.codec-ui", "controls.item-descriptions",
                     "controls.start-prompt", "controls.torture-prompt"), "ControllerIcons"),
    "storage.labels": "StorageText", "discs.prompts": "DiscPromptText",
    "achievements.photo": "Achievements", "achievements.vr-start": "Achievements",
    "achievements.vr-complete": "Achievements", "cutscenes.effect-lifetimes": "CutsceneEffects",
    "display.font-width": "BitmapWidths",
    "controls.font-glyphs": "ControllerFontIcons",
}
TEXT_BUCKETS = {
    "controls.codec-dialogue", "controls.cutscene-dialogue", "controls.codec-ui",
    "controls.item-descriptions", "storage.labels", "discs.prompts", "text.french-line-wrap",
}
BUTTONS = {
    "8080": "Confirm/use: Circle role, swap-aware",
    "8081": "Cancel: Cross role, swap-aware",
    "8082": "Triangle role", "8083": "Square role",
    "8084": "L1 / left shoulder", "8085": "R1 / right shoulder",
    "8086": "SELECT / Codec button, carriage-return wording", "8087": "R2 / right trigger",
    "8088": "SELECT / Codec button, inline wording",
    "8089": "SELECT / Codec button, encoded line-break wording",
    "8180": "Confirm/use: Circle role, swap-aware",
    "8181": "Cancel: Cross role, swap-aware",
    "8182": "Triangle role", "8183": "Square role",
    "8184": "L1 / left shoulder", "8185": "R1 / right shoulder",
    "8186": "SELECT / Codec button, carriage-return wording",
    "8187": "R2 / right trigger",
    "8188": "SELECT / Codec button, inline wording",
    "8189": "SELECT / Codec button, encoded line-break wording",
    "818A": "Configured Circle-role action", "818B": "Configured Cross-role action",
    "818C": "Configured Square-role action",
    "818D": "L1 / left shoulder, abbreviated",
    "818E": "R1 / right shoulder, abbreviated",
    "818F": "R2 / right trigger, abbreviated",
    "8190": "SELECT / Codec button, inline wording",
    "8191": "SELECT / Codec button, encoded line-break wording",
    "8192": "SELECT / Codec button, carriage-return wording",
}
FIELDS = ("id", "bucket", "player_category", "setting", "button_roles", "changed_item_slots",
          "effects", "related_fragments", "issues", "changes")
WORD = re.compile(r"(?:[A-Za-z0-9]|<1F:[0-9A-F]{2}>)+(?:['-](?:[A-Za-z0-9]|<1F:[0-9A-F]{2}>)+)*")
ORIGINAL_BITMAPS = {
    "08f87abc6e4de5dbb3dded9bb9cf32cb5af4b4da55d3b2b9e6f038289eebde0b": "Hiragana WI (U+3090)",
    "5566c80ead87468794d8bc7dfee59a00af1e3c8fc91b39ad87a6fc0c7342cea1": "Hiragana WE (U+3091)",
    "bcbf3c02eea4e0c8223d2f1b2949c661cb619ed11ff4d9ef7d6cf90f2a938e3c": "Filled diamond",
}


@dataclass(frozen=True)
class Unit:
    kind: str
    value: str


def issue_names(row):
    return ";".join(sorted({issue for observation in json.loads(row["observations"])
                            for issue in observation.get("issues", [])}))


def units(data):
    """Decode font-index units, not Shift-JIS; keep partial patch units explicit."""
    result = []
    at = 0
    while at < len(data):
        byte = data[at]
        if byte == 0x1F or byte >= 0x80:
            if at + 1 == len(data):
                result.append(Unit("partial", f"{byte:02X}"))
                break
            code = int.from_bytes(data[at:at + 2], "big")
            at += 2
            if byte == 0x1F:
                result.append(Unit("accent", f"<1F:{code & 255:02X}>"))
                continue
            code &= 0x9FFF
            if code == 0x8000:
                result.append(Unit("padding", ""))
            elif 0x8020 <= code <= 0x807E:
                result.append(Unit("text", chr(code & 255)))
            else:
                result.append(Unit("glyph", f"{code:04X}"))
        else:
            at += 1
            result.append(Unit("text", chr(byte)) if 32 <= byte < 127 or byte in (10, 13)
                          else Unit("control", f"{byte:02X}"))
    return result


def gcl_text_units(data):
    # Same 07/length/NUL framing as audit_text.gcl_strings, without its charset restriction.
    masked, frames, at = bytearray(data), [], 0
    while at + 3 <= len(data):
        size = data[at + 1]
        if data[at] == 7 and size and at + 2 + size <= len(data) and data[at + 1 + size] == 0:
            frames.append({"offset": at, "bytes": size})
            masked[at:at + 2] = b"\0\0"
            at += 2 + size
        else:
            at += 1
    return units(masked), frames


def text_facts(before, after, gcl=False):
    if gcl:
        old, old_frames = gcl_text_units(before)
        new, new_frames = gcl_text_units(after)
    else:
        old, new = units(before), units(after)
        old_frames, new_frames = [], []

    def facts(decoded):
        text = "".join(unit.value if unit.kind in ("text", "accent") else " " for unit in decoded)
        text = text.replace("#N", "\n").replace("|", "\n")
        return (Counter(WORD.findall(text)),
                Counter(unit.value for unit in decoded if unit.kind == "glyph"),
                {"encoded_spacers": sum(unit.kind == "padding" for unit in decoded),
                 "line_breaks": text.count("\n") + text.count("\r"),
                 "spaces": sum(unit.kind == "text" and unit.value == " " for unit in decoded),
                 "partial_units": [unit.value for unit in decoded if unit.kind == "partial"]})

    old_words, old_glyphs, old_layout = facts(old)
    new_words, new_glyphs, new_layout = facts(new)
    if gcl:
        old_layout["gcl_strings"] = old_frames
        new_layout["gcl_strings"] = new_frames
    return {
        "removed_words": dict(sorted((old_words - new_words).items())),
        "added_words": dict(sorted((new_words - old_words).items())),
        "removed_glyphs": dict(sorted((old_glyphs - new_glyphs).items())),
        "added_glyphs": dict(sorted((new_glyphs - old_glyphs).items())),
        "old_layout": old_layout, "new_layout": new_layout,
    }


def item_changes(before, after):
    """The styled heading delimiter is not a string NUL (8000 is padding)."""
    old, new = before.split(b"\xB0\x14")[1:], after.split(b"\xB0\x14")[1:]
    check(bool(old) and len(old) == len(new), "Item-heading count changed")
    result = []
    for slot, (left, right) in enumerate(zip(old, new)):
        if left == right:
            continue
        old_name, separator, old_body = left.partition(b"\xD0\x15")
        new_name, new_separator, new_body = right.partition(b"\xD0\x15")
        check(separator and new_separator and old_name == new_name, "Item-heading identity changed")
        name = "".join(unit.value if unit.kind in ("text", "accent") else f"<{unit.value}>"
                       for unit in units(old_name))
        result.append({"slot": slot, "heading": name, "changes": text_facts(old_body, new_body)})
    return result


def analyse(row, before, after):
    if after is None:
        return {"status": "unavailable"}
    if before is None:
        return {"status": "no-original-ram-extent", "after_sha256": sha256(after)}
    check(len(before) == len(after), "Patch preimage size differs")
    result = {"status": "unchanged" if before == after else "changed",
              "before_sha256": sha256(before), "after_sha256": sha256(after),
              "changed_bytes": sum(a != b for a, b in zip(before, after))}
    issues = issue_names(row)
    if row["bucket"] in TEXT_BUCKETS and not issues:
        if row["bucket"] == "controls.item-descriptions":
            result["items"] = item_changes(before, after)
        else:
            gcl = any(resource["name"].endswith(".g")
                      for observation in json.loads(row["observations"])
                      for resource in observation.get("resources", []))
            result["text"] = text_facts(before, after, gcl)
    elif row["bucket"] in TEXT_BUCKETS:
        result["text_analysis"] = "withheld: target issue; do not interpret the actual bytes as dialogue"
    if row["bucket"] == "controls.font-glyphs":
        check(row["file"] in ("font_menu.bin", "font_view.bin"), "Unknown bitmap artwork")
        result["bitmap"] = ("Menu: three horizontal bars" if row["file"] == "font_menu.bin"
                            else "View: overlapping rectangles")
        result["bitmap_applies_to_font"] = not bool(issues)
        result["original_bitmap_identity"] = (
            "Not font artwork: actual owner is anomalous" if issues else
            ORIGINAL_BITMAPS.get(sha256(before), "Blank" if not any(before)
                                 else "Original font artwork identity unverified"))
    return result


def read_snapshot(data):
    members = {}
    at = 0
    while at < len(data):
        check(len(data) - at >= 13 and data[at:at + 4] == b"lz4a", "Invalid LZ4A header")
        packed, size = struct.unpack_from("<II", data, at + 4)
        start = at + 13 + data[at + 12]
        end = start + packed
        check(start <= end <= len(data) and size <= 16 * 1024 * 1024, "Invalid LZ4A extent")
        name = data[at + 13:start].decode("ascii")
        check(name not in members, "Duplicate LZ4A member")
        payload = data[start:end]
        if packed == size:
            members[name] = payload
        else:
            from lz4.block import decompress
            members[name] = decompress(payload, uncompressed_size=size)
        check(len(members[name]) == size, "Invalid decoded LZ4A size")
        at = end
    check(members["arch"] == b"psx" and len(members["ram.le32.bin"]) == 0x200000,
          "Unexpected snapshot architecture/RAM extent")
    return members["ram.le32.bin"]


def read_disc(handle, image, offset, size):
    if size <= 2048:
        handle.seek(image["offset"] + offset)
        data = handle.read(size)
        check(len(data) == size, "Truncated raw write preimage")
        return data
    sector, within = divmod(offset, 2352)
    within -= 24
    check(0 <= within < 2048, "Invalid cooked write start")
    result = bytearray()
    while len(result) < size:
        count = min(2048 - within, size - len(result))
        handle.seek(image["offset"] + sector * 2352 + 24 + within)
        block = handle.read(count)
        check(len(block) == count, "Truncated cooked write preimage")
        result += block
        sector, within = sector + 1, 0
    return bytes(result)


def evidence(game, rows, manifest):
    archive = Archive(str(game / "windata" / "alldata.bin"))
    by_id = {row["id"]: row for row in rows}
    tables, rams = {}, {}
    for table in manifest["tables"]:
        verify_descriptors(archive, table, by_id, manifest["selection"]["pad_suffix"])
        root = Psb(archive.extract(table["member"])).root()
        key = table["title"], table["version"]
        tables[key] = root[table["version"]] if table["version"] else root
        rams[key] = read_snapshot(archive.read(table["snapshot_member"]))
        check(sha256(rams[key]) == table["decoded_ram_sha256"], "Decoded RAM source changed")
    images = {image["id"]: image for image in manifest["images"]}
    with ExitStack() as stack:
        handles = {name: stack.enter_context((game / name).open("rb"))
                   for name in {image["archive"] for image in images.values()}}
        for row in rows:
            key = row["title"], row["version"]
            patch = tables[key]["patchs"][int(row["ordinal"])]
            _, after = selected_payload(archive, row["title"], patch, manifest["selection"]["pad_suffix"])
            observations = []
            for observation in json.loads(row["observations"]):
                before = None
                if after is not None:
                    offset = int(row["offset"], 0)
                    if row["kind"] == "cd":
                        image = images[observation["image"]]
                        before = read_disc(handles[image["archive"]], image, offset, len(after))
                    elif offset < len(rams[key]):
                        before = rams[key][offset:offset + len(after)]
                if before is not None:
                    check(sha256(before) == observation["original_sha256"],
                          "Original source changed: " + row["id"])
                observations.append({"image": observation["image"], "before": before})
            yield row, after, observations


def fragment_contexts(source):
    groups = {}
    for row, after, observations in source:
        if (row["bucket"] != "storage.labels" or row["file"] or issue_names(row)
                or after is None or not 0 < len(after) <= 30):
            continue
        offset = int(row["offset"], 0)
        if row["kind"] == "cd":
            sector, within = divmod(offset, 2352)
            check(24 <= within and within + len(after) <= 2072, "Fragment crosses sector metadata")
            offset = sector * 2048 + within - 24
        for observation in observations:
            if observation["before"] is not None:
                key = observation["image"], row["kind"]
                groups.setdefault(key, []).append((offset, row["id"], observation["before"], after))
    contexts = {}
    for (image, _), fragments in groups.items():
        run, end = [], -1
        for fragment in sorted(fragments) + [None]:
            if fragment is None or fragment[0] != end:
                if len(run) > 1:
                    context = {"image": image, "ids": [part[1] for part in run],
                               "text": text_facts(b"".join(part[2] for part in run),
                                                  b"".join(part[3] for part in run))}
                    for part in run:
                        contexts.setdefault((part[1], image), []).append(context)
                run = []
            if fragment is not None:
                run.append(fragment)
                end = fragment[0] + len(fragment[3])
    return contexts


def build_details(source):
    source = list(source)
    contexts = fragment_contexts(source)
    result = []
    for row, after, observations in source:
        issues = issue_names(row)
        changes = []
        roles, slots, effects, related = set(), set(), set(), set()
        for observation in observations:
            change = analyse(row, observation["before"], after)
            change["image"] = observation["image"]
            if "bitmap" in change:
                owner = next(item for item in json.loads(row["observations"])
                             if item["image"] == observation["image"])
                change["bitmap_target"] = {"stage": owner.get("stage", ""),
                                           "resources": owner.get("resources", [])}
            context = contexts.get((row["id"], observation["image"]), [])
            if context:
                change["fragment_contexts"] = context
                related.update(identity for group in context for identity in group["ids"] if identity != row["id"])
            changes.append(change)
            effects.add(change["status"])
            texts = [change["text"]] if "text" in change else []
            for item in change.get("items", []):
                slots.add(str(item["slot"]))
                texts.append(item["changes"])
            for text in texts:
                roles.update(BUTTONS[code] for code in text["added_glyphs"] if code in BUTTONS)
                if text["removed_words"] or text["added_words"]:
                    effects.add("word-token-changes")
                if text["removed_glyphs"] or text["added_glyphs"]:
                    effects.add("glyph-token-changes")
                if text["old_layout"] != text["new_layout"]:
                    effects.add("layout-changes")
                if text["old_layout"]["partial_units"] or text["new_layout"]["partial_units"]:
                    effects.add("partial-code-unit")
        if issues:
            effects.add("anomalous-target")
        result.append({
            "id": row["id"], "bucket": row["bucket"], "player_category": CATEGORIES[row["bucket"]],
            "setting": SELECTORS.get(row["bucket"], "") if not issues and after is not None else "",
            "button_roles": "; ".join(sorted(roles)),
            "changed_item_slots": "; ".join(sorted(slots, key=int)),
            "effects": "; ".join(sorted(effects)), "related_fragments": "; ".join(sorted(related)),
            "issues": issues, "changes": json.dumps(changes, sort_keys=True, separators=(",", ":")),
        })
    return result


def serialize(rows):
    stream = io.StringIO(newline="")
    writer = csv.DictWriter(stream, fieldnames=FIELDS, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue().encode("ascii")


def summary(rows, base_manifest, data):
    return {
        "schema": 1, "catalogue": "MGS1-official-patch-details.csv", "catalogue_sha256": sha256(data),
        "source_catalogue_sha256": base_manifest["catalogue_sha256"],
        "descriptors": len(rows), "observations": sum(len(json.loads(row["changes"])) for row in rows),
        "categories": CATEGORIES, "button_codes": BUTTONS,
        "category_counts": dict(sorted(Counter(row["player_category"] for row in rows).items())),
        "settings": dict(sorted(Counter(row["setting"] for row in rows if row["setting"]).items())),
        "scope": base_manifest["selection"],
        "word_changes": "Case-sensitive token-count deltas, not full sentences or an alignment; "
                        "split fragments and encoded line breaks require context.",
        "glyph_changes": "Style-stripped font-index count deltas, not Shift-JIS. Bank-1 identities "
                         "are context-dependent. Controller placeholders can expand to text or icons.",
    }


def validate(details, manifest, rows, base_manifest):
    check(manifest["schema"] == 1 and manifest["source_catalogue_sha256"] == base_manifest["catalogue_sha256"],
          "Detail catalogue source identity differs")
    check(manifest == summary(details, base_manifest, serialize(details)), "Detail manifest differs")
    check(len(details) == len(rows), "Detail descriptor count differs")
    check([row["id"] for row in details] == [row["id"] for row in rows], "Detail descriptor identities differ")
    for detail, row in zip(details, rows):
        check(detail["bucket"] == row["bucket"] and detail["player_category"] == CATEGORIES[row["bucket"]]
              and detail["issues"] == issue_names(row), "Detail attribution differs: " + row["id"])
        expected = SELECTORS.get(row["bucket"], "") if not issue_names(row) and row["availability"] == "available" else ""
        check(detail["setting"] == expected, "Detail selector changed: " + row["id"])
        old = json.loads(row["observations"])
        new = json.loads(detail["changes"])
        check([item["image"] for item in old] == [item["image"] for item in new], "Detail images differ")
        for left, right in zip(old, new):
            check(right.get("after_sha256", "") == row["payload_sha256"], "Detail payload identity differs")
            if "before_sha256" in right:
                check(right["before_sha256"] == left["original_sha256"]
                      and right["changed_bytes"] == left["changed_bytes"], "Detail preimage differs")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path)
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    if args.write and args.game is None:
        parser.error("--write requires --game")
    try:
        base_manifest = json.loads((DOCS / "MGS1-official-patches.json").read_text())
        base = DOCS / base_manifest["catalogue"]
        check(sha256(base.read_bytes()) == base_manifest["catalogue_sha256"], "Source catalogue checksum differs")
        with base.open(newline="", encoding="utf-8") as handle:
            rows = list(csv.DictReader(handle))
        validate_rows(rows, base_manifest)
        path = DOCS / "MGS1-official-patch-details.csv"
        manifest_path = path.with_suffix(".json")
        if args.game is not None:
            details = build_details(evidence(args.game, rows, base_manifest))
            data = serialize(details)
            manifest = summary(details, base_manifest, data)
            validate(details, manifest, rows, base_manifest)
            if args.write:
                path.write_bytes(data)
                manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="ascii")
            else:
                check(path.read_bytes() == data and json.loads(manifest_path.read_text()) == manifest,
                      "Published details differ from original payload/preimage analysis")
        else:
            with path.open(newline="", encoding="ascii") as handle:
                details = list(csv.DictReader(handle))
            manifest = json.loads(manifest_path.read_text())
            check(sha256(path.read_bytes()) == manifest["catalogue_sha256"], "Detail checksum differs")
            validate(details, manifest, rows, base_manifest)
        print(f"PASS: {len(details)} descriptor details, {manifest['observations']} original-image observations"
              + (" reproduced from game sources" if args.game is not None else " (no game data required)"))
    except (OSError, ValueError, KeyError, ImportError) as error:
        parser.exit(1, f"Detail verification failed: {error}\n")


if __name__ == "__main__":
    main()

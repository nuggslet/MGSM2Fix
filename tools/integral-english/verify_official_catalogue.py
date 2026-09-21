"""Verify the MGS1 official-patch catalogue against an installed collection.

This is read-only. It checks descriptor coverage, source tables, selected STEAM
payloads and snapshot identities. --images also hashes all 19 original images.
It does not infer patch intent or independently repeat the ownership analysis.
"""
import argparse
from collections import Counter
import csv
import hashlib
import json
from pathlib import Path
import sys

from m2archive import Archive, Psb

DOCS = Path(__file__).resolve().parents[2] / "docs"


def check(condition, message):
    if not condition:
        raise ValueError(message)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def descriptor_id(title, version, ordinal):
    return f"{title}:{version or 'default'}:{ordinal:04d}"


def selected_payload(archive, title, patch, suffix):
    if "file" not in patch:
        return "", bytes(patch["data"])
    filename = patch["file"]
    if ".bin" not in filename:
        filename += f"_{suffix}.bin"
    member = f"{title}/patch/{filename}.m"
    if member not in archive.files:
        return "", None
    return member, archive.extract(member)


def validate_rows(rows, manifest):
    check(manifest["schema"] == 1, "Unsupported catalogue schema")
    check(len(rows) == manifest["descriptors"], "Descriptor count mismatch")
    tables = {(t["title"], t["version"]): t for t in manifest["tables"]}
    check(len(tables) == len(manifest["tables"]), "Duplicate table identity")
    expected = {descriptor_id(title, version, ordinal)
                for (title, version), table in tables.items()
                for ordinal in range(table["descriptors"])}
    seen = set()
    observations = Counter()
    buckets = Counter()
    unavailable = 0
    images = {image["id"]: image for image in manifest["images"]}
    check(len(images) == len(manifest["images"]), "Duplicate image identity")
    for row in rows:
        identity = row["id"]
        check(identity not in seen, f"Duplicate descriptor: {identity}")
        seen.add(identity)
        check(identity == descriptor_id(row["title"], row["version"], int(row["ordinal"])),
              f"Invalid descriptor identity: {identity}")
        check(row["bucket"] in manifest["buckets"], f"Unknown bucket: {identity}")
        buckets[row["bucket"]] += 1
        check(row["confidence"] in ("confirmed", "family", "effect-only", "unavailable"),
              f"Unknown confidence: {identity}")
        check(row["kind"] in ("ram", "cd"), f"Unknown address space: {identity}")
        check(row["availability"] in ("available", "unavailable"),
              f"Unknown availability: {identity}")
        if row["availability"] == "unavailable":
            unavailable += 1
            check(not row["size"] and not row["payload_sha256"] and not row["member"],
                  f"Unavailable payload has invented metadata: {identity}")
        else:
            check(int(row["size"]) > 0 and len(row["payload_sha256"]) == 64,
                  f"Invalid payload identity: {identity}")
        actual = json.loads(row["observations"])
        image_ids = [observation["image"] for observation in actual]
        applicable = {name for name, image in images.items()
                      if (image["title"], image["version"]) == (row["title"], row["version"])
                      and (row["kind"] == "ram" or int(row["disc"]) == image["disc"])}
        check(len(image_ids) == len(set(image_ids)) and set(image_ids) == applicable,
              f"Image applicability mismatch: {identity}")
        for observation in actual:
            observations[observation["image"]] += 1
            check(row["availability"] == "available" or
                  ("original_sha256" not in observation and "changed_bytes" not in observation),
                  f"Unavailable payload has invented preimage: {identity}")
    check(seen == expected, "Missing or unexpected descriptor identities")
    check(sum(observations.values()) == manifest["observations"], "Observation count mismatch")
    check(unavailable == manifest["unavailable"], "Unavailable payload count mismatch")
    check(dict(sorted(buckets.items())) == manifest["bucket_counts"], "Bucket counts mismatch")
    check(all(observations[name] == image["observations"] for name, image in images.items()),
          "Per-image observation counts mismatch")


def verify_descriptors(archive, table, rows, suffix):
    packed = archive.extract(table["member"])
    check(sha256(packed) == table["sha256"], f"Source table changed: {table['member']}")
    root = Psb(packed).root()
    selected = root[table["version"]] if table["version"] else root
    patches = selected["patchs"]
    check(len(patches) == table["descriptors"], "Source descriptor count changed")
    for ordinal, patch in enumerate(patches):
        identity = descriptor_id(table["title"], table["version"], ordinal)
        row = rows[identity]
        kind = "cd" if "disc" in patch else "ram"
        check(row["kind"] == kind and int(row["offset"], 0) == patch["offset"],
              f"Address changed: {identity}")
        check(row["disc"] == (str(patch["disc"]) if kind == "cd" else ""),
              f"Disc selection changed: {identity}")
        check(row["file"] == patch.get("file", ""), f"Filename changed: {identity}")
        check(json.loads(row["ignore_spec"]) == patch.get("ignore_spec", {}) and
              json.loads(row["highp"]) == patch.get("highp", False),
              f"Conditions changed: {identity}")
        member, payload = selected_payload(archive, table["title"], patch, suffix)
        available = payload is not None
        check(row["availability"] == ("available" if available else "unavailable"),
              f"Payload availability changed: {identity}")
        check(row["member"] == member, f"Payload resolution changed: {identity}")
        if available:
            check(int(row["size"]) == len(payload) and row["payload_sha256"] == sha256(payload),
                  f"Payload changed: {identity}")
    check(sha256(archive.read(table["snapshot_member"])) == table["snapshot_sha256"],
          f"Boot snapshot changed: {table['snapshot_member']}")
    check(sha256(archive.extract(table["profile_member"])) == table["profile_sha256"],
          f"Title profile changed: {table['profile_member']}")


def verify_image(archive, image):
    offset, size = archive.files[image["member"]]
    check(offset == image["offset"] and size == image["sectors"] * 2352,
          f"Image extent changed: {image['id']}")
    digest = hashlib.sha256()
    with open(archive.path, "rb") as handle:
        handle.seek(offset)
        remaining = size
        while remaining:
            block = handle.read(min(8 * 1024 * 1024, remaining))
            check(bool(block), f"Truncated image: {image['id']}")
            digest.update(block)
            remaining -= len(block)
    check(digest.hexdigest() == image["sha256"], f"Image changed: {image['id']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", required=True, type=Path, help="Installed MGS1 directory")
    parser.add_argument("--catalogue", type=Path, default=DOCS / "MGS1-official-patches.csv")
    parser.add_argument("--manifest", type=Path, default=DOCS / "MGS1-official-patches.json")
    parser.add_argument("--images", action="store_true", help="Also hash all original images")
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        check(sha256(args.catalogue.read_bytes()) == manifest["catalogue_sha256"],
              "Catalogue checksum mismatch")
        with args.catalogue.open(encoding="utf-8", newline="") as handle:
            catalogue = list(csv.DictReader(handle))
        validate_rows(catalogue, manifest)
        rows = {row["id"]: row for row in catalogue}
        archive = Archive(str(args.game / "windata" / "alldata.bin"))
        for path in sorted((args.game / "windata" / "dlc").glob("*.bin")):
            dlc = Archive(str(path))
            check(not any("/patch/" in member for member in dlc.files),
                  f"Additional DLC patch payloads are outside this catalogue's resolution scope: {path}")
        for table in manifest["tables"]:
            verify_descriptors(archive, table, rows, manifest["selection"]["pad_suffix"])
            print(f"Verified {table['title']}/{table['version'] or 'default'}: "
                  f"{table['descriptors']} descriptors")
        for evidence in manifest["script_evidence"]:
            check(sha256(archive.extract(evidence["member"])) == evidence["sha256"],
                  f"Loader/integration script changed: {evidence['member']}")
        if args.images:
            archives = {}
            for image in manifest["images"]:
                path = str(args.game / image["archive"])
                if path not in archives:
                    archives[path] = Archive(path)
                verify_image(archives[path], image)
                print(f"Verified image {image['id']}")
        print(f"PASS: {len(rows)} descriptors, {manifest['observations']} observations, "
              f"{manifest['unavailable']} unavailable payload references"
              + (f", {len(manifest['images'])} image hashes" if args.images else ""))
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"Catalogue verification failed: {error}\n")


if __name__ == "__main__":
    main()

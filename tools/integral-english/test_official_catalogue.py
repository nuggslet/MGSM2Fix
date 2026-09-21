"""Game-data-free tests for official catalogue coverage and drift rejection."""
from copy import deepcopy
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import verify_official_catalogue as catalogue


class FakeArchive:
    def __init__(self, members):
        self.members = members
        self.files = {name: (0, len(data)) for name, data in members.items()}

    def extract(self, name):
        return self.members[name]

    def read(self, name):
        return self.members[name]


class CatalogueTests(unittest.TestCase):
    def setUp(self):
        self.patches = [
            dict(memory=True, offset=0x10000, data=[1, 2]),
            dict(disc=0, offset=24, file="prompt", ignore_spec=dict(win=False), highp=False),
        ]
        self.archive = FakeArchive({
            "999/config/title_patchdata.psb.m": b"table",
            "999/patch/prompt_STEAM.bin.m": b"abc",
            "system/snapshot.lz4a": b"snapshot",
            "999/config/title_prof.psb.m": b"profile",
        })
        self.table = dict(title="999", version="", member="999/config/title_patchdata.psb.m",
                          descriptors=2, sha256=catalogue.sha256(b"table"),
                          snapshot_member="system/snapshot.lz4a",
                          snapshot_sha256=catalogue.sha256(b"snapshot"),
                          profile_member="999/config/title_prof.psb.m",
                          profile_sha256=catalogue.sha256(b"profile"))
        self.rows = []
        for ordinal, descriptor in enumerate(self.patches):
            member, payload = catalogue.selected_payload(self.archive, "999", descriptor, "STEAM")
            self.rows.append(dict(
                id=catalogue.descriptor_id("999", "", ordinal), title="999", version="",
                ordinal=str(ordinal), bucket="example", confidence="confirmed",
                kind="cd" if "disc" in descriptor else "ram",
                disc="0" if "disc" in descriptor else "", offset=hex(descriptor["offset"]),
                file=descriptor.get("file", ""), size=str(len(payload)), member=member,
                payload_sha256=catalogue.sha256(payload), availability="available",
                ignore_spec=json.dumps(descriptor.get("ignore_spec", {})), highp="false",
                observations=json.dumps([dict(image="test-image", original_sha256="0"*64)])))
        self.manifest = dict(schema=1, descriptors=2, observations=2, unavailable=0,
                             tables=[self.table], buckets=dict(example={}),
                             bucket_counts=dict(example=2),
                             images=[dict(id="test-image", title="999", version="",
                                          disc=0, observations=2)])

    def verify(self):
        rows = {row["id"]: row for row in self.rows}
        with patch.object(catalogue, "Psb") as psb:
            psb.return_value.root.return_value = dict(patchs=self.patches)
            catalogue.verify_descriptors(self.archive, self.table, rows, "STEAM")

    def test_complete_catalogue_and_payloads(self):
        catalogue.validate_rows(self.rows, self.manifest)
        self.verify()

    def test_missing_and_duplicate_descriptors_rejected(self):
        with self.assertRaisesRegex(ValueError, "count mismatch"):
            catalogue.validate_rows(self.rows[:-1], self.manifest)
        self.rows[1] = deepcopy(self.rows[0])
        with self.assertRaisesRegex(ValueError, "Duplicate descriptor"):
            catalogue.validate_rows(self.rows, self.manifest)

    def test_missing_image_observation_rejected(self):
        self.rows[0]["observations"] = "[]"
        with self.assertRaisesRegex(ValueError, "applicability mismatch"):
            catalogue.validate_rows(self.rows, self.manifest)

    def test_unknown_bucket_rejected(self):
        self.rows[0]["bucket"] = "unknown"
        with self.assertRaisesRegex(ValueError, "Unknown bucket"):
            catalogue.validate_rows(self.rows, self.manifest)

    def test_unavailable_payload_has_no_invented_preimage(self):
        row = self.rows[1]
        row.update(availability="unavailable", member="", size="", payload_sha256="")
        self.manifest["unavailable"] = 1
        with self.assertRaisesRegex(ValueError, "invented preimage"):
            catalogue.validate_rows(self.rows, self.manifest)
        row["observations"] = json.dumps([dict(image="test-image")])
        catalogue.validate_rows(self.rows, self.manifest)

    def test_explicit_filename_not_controller_suffixed(self):
        self.archive.members["999/patch/exact.bin.m"] = b"fixed"
        self.archive.files["999/patch/exact.bin.m"] = (0, 5)
        self.assertEqual(catalogue.selected_payload(
            self.archive, "999", dict(file="exact.bin"), "STEAM"),
            ("999/patch/exact.bin.m", b"fixed"))
        self.assertEqual(catalogue.selected_payload(
            self.archive, "999", dict(file="missing.bin"), "STEAM"), ("", None))

    def test_payload_table_and_condition_drift_rejected(self):
        self.archive.members["999/patch/prompt_STEAM.bin.m"] = b"changed"
        with self.assertRaisesRegex(ValueError, "Payload changed"):
            self.verify()
        self.archive.members["999/patch/prompt_STEAM.bin.m"] = b"abc"
        self.rows[1]["highp"] = "true"
        with self.assertRaisesRegex(ValueError, "Conditions changed"):
            self.verify()
        self.rows[1]["highp"] = "false"
        self.archive.members[self.table["member"]] = b"changed table"
        with self.assertRaisesRegex(ValueError, "Source table changed"):
            self.verify()

    def test_payload_availability_drift_rejected(self):
        del self.archive.files["999/patch/prompt_STEAM.bin.m"]
        with self.assertRaisesRegex(ValueError, "availability changed"):
            self.verify()

    def test_profile_and_snapshot_drift_rejected(self):
        self.archive.members[self.table["profile_member"]] = b"changed profile"
        with self.assertRaisesRegex(ValueError, "Title profile changed"):
            self.verify()
        self.archive.members[self.table["profile_member"]] = b"profile"
        self.archive.members[self.table["snapshot_member"]] = b"changed snapshot"
        with self.assertRaisesRegex(ValueError, "Boot snapshot changed"):
            self.verify()

    def test_image_hash_and_truncation_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "archive.bin"
            payload = b"x" * 2352
            path.write_bytes(b"prefix" + payload)
            archive = FakeArchive({})
            archive.path = str(path)
            archive.files = {"image": (6, len(payload))}
            image = dict(id="test", member="image", offset=6, sectors=1,
                         sha256=catalogue.sha256(payload))
            catalogue.verify_image(archive, image)
            image["sha256"] = "0" * 64
            with self.assertRaisesRegex(ValueError, "Image changed"):
                catalogue.verify_image(archive, image)
            path.write_bytes(b"prefix")
            with self.assertRaisesRegex(ValueError, "Truncated image"):
                catalogue.verify_image(archive, image)


if __name__ == "__main__":
    unittest.main()

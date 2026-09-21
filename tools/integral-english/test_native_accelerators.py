"""Game-data-free catalogue and synthetic PE regression tests."""
from copy import deepcopy
import csv
import hashlib
import json
import struct
import unittest

import verify_native_accelerators as catalogue


def fixture():
    data = bytearray(0x1200)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HH", data, 0x84, 0x8664, 3)
    struct.pack_into("<H", data, 0x94, 0xF0)
    struct.pack_into("<H", data, 0x98, 0x20B)
    base = 0x140000000
    struct.pack_into("<Q", data, 0x98 + 24, base)
    struct.pack_into("<I", data, 0x98 + 56, 0x4000)
    for index, (name, rva, size, offset, flags) in enumerate([
        (b".text", 0x1000, 0x200, 0x400, 0x60000020),
        (b".rdata", 0x2000, 0x800, 0x600, 0x40000040),
        (b".data", 0x3000, 0x400, 0xE00, 0xC0000040),
    ]):
        at = 0x188 + 40 * index
        data[at:at + len(name)] = name
        struct.pack_into("<IIII", data, at + 8, size, rva, size, offset)
        struct.pack_into("<I", data, at + 36, flags)
    for offset, value in [(0x600, b"mgs_r3000_test"), (0x620, b"acc_kernel"),
                          (0x640, b"deps")]:
        data[offset:offset + len(value)] = value
    struct.pack_into("<I4xQ", data, 0x700, 0x80010000, base + 0x1000)
    struct.pack_into("<I4xQ", data, 0x710, 0xF000, base + 0x1010)
    struct.pack_into("<QQQQ", data, 0x800, base + 0x2040, base + 0x2020, 0, 0)
    struct.pack_into("<QIIQIIQ", data, 0xE00, base + 0x2000, 0x12345678, 0,
                     base + 0x2100, 1, 0, base + 0x2200)
    struct.pack_into("<QIIQII", data, 0xE28, base + 0x2020, 0xFFFFFFFF, 0,
                     base + 0x2110, 1, 0)
    struct.pack_into("<Q", data, 0x900, base + 0x1010)
    tables = [
        dict(name="mgs_r3000_test", record_rva=0x3000, table_rva=0x2100,
             checksum=0x12345678, count=1, dependencies=["acc_kernel"]),
        dict(name="acc_kernel", record_rva=0x3028, table_rva=0x2110,
             checksum=0xFFFFFFFF, count=1, dependencies=[]),
    ]
    rows = [dict(id=catalogue.identity(table["name"], 0), table=table["name"],
                 ordinal="0", guest_pc=hex(guest), handler_rva=hex(handler))
            for table, guest, handler in zip(tables, [0x80010000, 0xF000], [0x1000, 0x1010])]
    manifest = dict(executable_sha256=hashlib.sha256(data).hexdigest(), image_size=0x4000,
                    tables=tables, sdk_vectors=[
                        dict(module="acc_kernel", table_rva=0x2300,
                             entries=[dict(selector=0, handler_rva=0x1010)])])
    return data, rows, manifest


class PublishedCatalogueTests(unittest.TestCase):
    def setUp(self):
        self.manifest = json.loads((catalogue.DOCS / "MGS1-native-accelerators.json").read_text())
        with (catalogue.DOCS / "MGS1-native-accelerators.csv").open(newline="") as handle:
            self.rows = list(csv.DictReader(handle))

    def test_complete_published_catalogue(self):
        catalogue.validate_rows(self.rows, self.manifest)
        digest = hashlib.sha256((catalogue.DOCS / "MGS1-native-accelerators.csv").read_bytes()).hexdigest()
        self.assertEqual(digest, self.manifest["catalogue_sha256"])
        self.assertEqual(len(self.rows), 11517)
        self.assertEqual(len(self.manifest["tables"]), 33)

    def test_missing_registration(self):
        with self.assertRaisesRegex(ValueError, "Missing or unexpected"):
            catalogue.validate_rows(self.rows[:-1], self.manifest)

    def test_duplicate_registration(self):
        with self.assertRaisesRegex(ValueError, "Duplicate registration"):
            catalogue.validate_rows(self.rows + [deepcopy(self.rows[0])], self.manifest)

    def test_unknown_bucket(self):
        self.rows[0]["bucket"] = "invented"
        with self.assertRaisesRegex(ValueError, "Unknown bucket"):
            catalogue.validate_rows(self.rows, self.manifest)

    def test_wrong_alias(self):
        self.rows[0]["dispatch_pc"] = "0"
        with self.assertRaisesRegex(ValueError, "dispatch alias"):
            catalogue.validate_rows(self.rows, self.manifest)

    def test_wrong_supplemental_override(self):
        row = next(row for row in self.rows if row["overrides_primary"] == "true")
        row["overrides_primary"] = "false"
        with self.assertRaisesRegex(ValueError, "override flag"):
            catalogue.validate_rows(self.rows, self.manifest)

    def test_unresolved_is_not_a_verified_bucket(self):
        row = next(row for row in self.rows if row["confidence"] == "unresolved")
        row["bucket"] = "rendering.geometry"
        with self.assertRaisesRegex(ValueError, "Invented unresolved"):
            catalogue.validate_rows(self.rows, self.manifest)

    def test_incomplete_sdk_vector(self):
        self.manifest["sdk_vectors"][0]["entries"].pop()
        with self.assertRaisesRegex(ValueError, "SDK vector count"):
            catalogue.validate_rows(self.rows, self.manifest)


class ExecutableTests(unittest.TestCase):
    def setUp(self):
        self.data, self.rows, self.manifest = fixture()

    def verify_changed(self):
        self.manifest["executable_sha256"] = hashlib.sha256(self.data).hexdigest()
        catalogue.verify_executable(self.data, self.rows, self.manifest)

    def test_independent_record_discovery_and_mapping(self):
        catalogue.verify_executable(self.data, self.rows, self.manifest)

    def test_executable_hash_guard(self):
        self.data[0x400] = 1
        with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
            catalogue.verify_executable(self.data, self.rows, self.manifest)

    def test_guest_mapping_drift_even_with_updated_file_hash(self):
        struct.pack_into("<I", self.data, 0x700, 0x80010004)
        with self.assertRaisesRegex(ValueError, "Registration changed"):
            self.verify_changed()

    def test_sdk_selector_drift_even_with_updated_file_hash(self):
        struct.pack_into("<Q", self.data, 0x900, 0x140001020)
        with self.assertRaisesRegex(ValueError, "SDK selector changed"):
            self.verify_changed()

    def test_missing_record(self):
        struct.pack_into("<Q", self.data, 0xE00, 0)
        with self.assertRaisesRegex(ValueError, "registration records differ"):
            self.verify_changed()

    def test_dependency_drift(self):
        self.data[0x660:0x66A] = b"acc_other\0"
        struct.pack_into("<Q", self.data, 0x808, 0x140002060)
        with self.assertRaisesRegex(ValueError, "dependencies changed"):
            self.verify_changed()

    def test_truncated_section(self):
        with self.assertRaisesRegex(ValueError, "Truncated section"):
            catalogue.PE(self.data[:-1])

    def test_unmapped_rva(self):
        with self.assertRaisesRegex(ValueError, "not file-backed"):
            catalogue.PE(self.data).read(0x5000, 4)

    def test_wrong_architecture(self):
        struct.pack_into("<H", self.data, 0x84, 0x14C)
        with self.assertRaisesRegex(ValueError, "AMD64"):
            catalogue.PE(self.data)


if __name__ == "__main__":
    unittest.main()

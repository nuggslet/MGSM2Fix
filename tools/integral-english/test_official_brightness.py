import copy
import json
import struct
import unittest

import pcx4
from verify_official_brightness import (
    HEADER, REGIONS, blank_pixels, catalogue, chunks, cooked_offset,
    payload, raw_offset, records, render, row_boundaries, targets,
)


class Brightness(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows, _ = catalogue()
        cls.targets = targets(cls.rows)

    def test_header_is_reproducible_without_game_data(self):
        self.assertEqual(HEADER.read_text(encoding="ascii"), render(self.targets))

    def test_all_and_only_54_official_fragments_are_filtered(self):
        self.assertEqual(len(self.targets), 12)
        self.assertEqual(sum(len(target.pieces) for target in self.targets), 54)
        self.assertEqual({(target.region.title, target.disc) for target in self.targets},
                         {(title, disc) for title in range(981, 987) for disc in (0, 1)})
        other = next(row.copy() for row in self.rows if row["bucket"] == "display.brightness-help")
        other.update(id="unrelated", bucket="unrelated")
        with self.assertRaisesRegex(ValueError, "another functional bucket"):
            targets(self.rows + [other])

    def test_wrong_resource_is_rejected(self):
        rows = copy.deepcopy(self.rows)
        row = next(row for row in rows if row["bucket"] == "display.brightness-help")
        observations = json.loads(row["observations"])
        observations[0]["resources"][0]["name"] = "wrong.p"
        row["observations"] = json.dumps(observations)
        with self.assertRaisesRegex(ValueError, "target changed"):
            targets(rows)

    def test_each_locale_has_its_own_retained_row_boundary(self):
        self.assertEqual([(r.version, r.height, r.first_blank, r.splice) for r in REGIONS], [
            ("USA", 70, 46, 4196), ("UK", 70, 46, 4196), ("GERMANY", 110, 81, 6075),
            ("FRANCE", 110, 76, 4877), ("ITALY", 110, 77, 4902), ("SPAIN", 110, 81, 4987)])
        self.assertEqual([len(payload(r)) for r in REGIONS], [426, 426, 116, 136, 132, 116])

    def test_blank_rows_roundtrip_with_exact_backdrop_edges(self):
        for region in REGIONS:
            with self.subTest(region=region.version):
                rows = blank_pixels(region)
                image = pcx4.encode(bytes(128), 232, len(rows), [(0, 0, 0)] * 16, rows)
                self.assertEqual(image[128:], payload(region))
                self.assertEqual(pcx4.decode(image)[3], rows)
                self.assertEqual(row_boundaries(image)[-1], len(image))
                if region.height == 110:
                    self.assertTrue(all(row == [0] * 232 for row in rows))
                else:
                    for y, row in enumerate(rows, region.first_blank):
                        expected = [12] * 232
                        expected[227] = 1
                        if y < 68:
                            expected[1] = 1
                        self.assertEqual(row, expected)

    def test_sector_splits_preserve_every_byte_without_metadata_writes(self):
        data = bytes(range(256)) * 17
        for start in (0, 2020, 2047, 2048):
            pieces = chunks(start, data)
            self.assertEqual(b"".join(part for _, part in pieces), data)
            at = start
            for raw, part in pieces:
                self.assertEqual(cooked_offset(raw), at)
                self.assertLessEqual(raw % 2352 + len(part), 2072)
                at += len(part)
        self.assertEqual(chunks(0, b""), [])
        self.assertEqual([len(part) for _, part in chunks(2020, bytes(426))], [28, 398])
        for raw in (0, 23, 2072, 2351):
            with self.assertRaises(ValueError):
                cooked_offset(raw)
        with self.assertRaises(ValueError):
            raw_offset(-1)

    def test_regional_writes_fit_one_sector_and_usa_destinations_are_unchanged(self):
        expected_usa = {0: 0x165A4790, 1: 0x11EE3E40}
        for target in self.targets:
            pieces = chunks(target.cooked + target.region.splice, payload(target.region))
            self.assertEqual(len(pieces), 1)
            if target.region.title == 981:
                self.assertEqual(pieces[0][0], expected_usa[target.disc])
            if target.region.title == 982:
                self.assertEqual(pieces[0][0] % 2352, 60)

    def test_modes_and_exact_runtime_version_routes(self):
        table = records(self.targets)
        self.assertFalse(any(row[0] == "collection" for row in table))
        original = [row for row in table if row[0] == "original"]
        fixed = [row for row in table if row[0] == "fixed"]
        self.assertEqual(len(original), 12)
        self.assertTrue(all(row[1] == "range" for row in original))
        self.assertEqual(sum(row[1] == "range" for row in fixed), 12)
        self.assertEqual(sum(row[1] == "patch" for row in fixed), 12)
        self.assertEqual({(row[2], row[3], row[4]) for row in fixed if row[1] == "patch"},
                         {(r.title, r.version, disc) for r in REGIONS for disc in (0, 1)})

    def test_row_decoder_accepts_literal_c0_and_cross_plane_runs(self):
        header = bytearray(128)
        struct.pack_into("<HH", header, 8, 7, 0)
        header[65] = 4
        struct.pack_into("<H", header, 66, 1)
        image = bytes(header) + b"\xC0\0\0\0"
        self.assertEqual(row_boundaries(image), [128, 132])
        self.assertEqual(pcx4.decode(image)[3], [[1, 1, 0, 0, 0, 0, 0, 0]])
        self.assertEqual(row_boundaries(bytes(header) + b"\xC4\0"), [128, 130])
        with self.assertRaisesRegex(ValueError, "row boundary"):
            row_boundaries(bytes(header) + b"\xC5\0")
        with self.assertRaisesRegex(ValueError, "Truncated PCX run"):
            row_boundaries(bytes(header) + b"\xC1")
        with self.assertRaisesRegex(ValueError, "Truncated PCX row"):
            row_boundaries(bytes(header))


if __name__ == "__main__":
    unittest.main()

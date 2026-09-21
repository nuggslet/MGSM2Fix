import os
import struct
import tempfile
import unittest
from pathlib import Path

from generate import PE, contract, probe, unwind_ranges


class UnwindRangesTests(unittest.TestCase):
    def test_contiguous_transitive_chains_cover_the_function(self):
        image = bytearray(0x500)
        first = (0x100, 0x109, 0x300)
        second = (0x109, 0x129, 0x320)
        third = (0x129, 0x150, 0x340)
        image[0x320] = image[0x340] = 4 << 3 | 1
        struct.pack_into("<III", image, 0x324, *first)
        struct.pack_into("<III", image, 0x344, *second)
        self.assertEqual(unwind_ranges(image, [first, second, third]), [(0x100, 0x150)])

    def test_unrelated_or_noncontiguous_code_is_not_included(self):
        image = bytearray(0x500)
        first = (0x100, 0x109, 0x300)
        unrelated = (0x109, 0x130, 0x310)
        cold = (0x180, 0x190, 0x320)
        image[0x320] = 4 << 3 | 1
        struct.pack_into("<III", image, 0x324, *first)
        self.assertEqual(unwind_ranges(image, [first, unrelated, cold]),
            [(0x100, 0x109), (0x109, 0x130), (0x180, 0x190)])

    def test_cyclic_chained_record_is_rejected(self):
        image = bytearray(0x500)
        entry = (0x100, 0x120, 0x300)
        image[0x300] = 4 << 3 | 1
        struct.pack_into("<III", image, 0x304, *entry)
        with self.assertRaisesRegex(ValueError, "Cyclic"):
            unwind_ranges(image, [entry])


@unittest.skipUnless(os.environ.get("KETCHUP_NATIVE_PROBE"), "Set KETCHUP_NATIVE_PROBE to the built decoder")
class ControlFlowProbeTests(unittest.TestCase):
    def decode(self, code):
        raw = bytearray(0x800)
        raw[:2] = b"MZ"
        struct.pack_into("<I", raw, 0x3C, 0x80)
        raw[0x80:0x84] = b"PE\0\0"
        struct.pack_into("<HH", raw, 0x84, 0x8664, 2)
        struct.pack_into("<H", raw, 0x94, 0xF0)
        optional = 0x98
        struct.pack_into("<H", raw, optional, 0x20B)
        struct.pack_into("<Q", raw, optional + 24, 0x140000000)
        struct.pack_into("<II", raw, optional + 56, 0x3000, 0x400)
        for index, (rva, offset, flags) in enumerate(((0x1000, 0x400, 0x60000020), (0x2000, 0x600, 0x40000040))):
            section = optional + 0xF0 + index * 40
            struct.pack_into("<IIII", raw, section + 8, 0x1000, rva, 0x200, offset)
            struct.pack_into("<I", raw, section + 36, flags)
        raw[0x400:0x400 + len(code)] = code
        with tempfile.TemporaryDirectory(prefix="ketchup-flow-test-") as directory:
            fixture = Path(directory) / "flow.exe"
            fixture.write_bytes(raw)
            decoded = probe(os.environ["KETCHUP_NATIVE_PROBE"], fixture, [{"rva": 0x1000, "bytes": len(code)}])["ranges"][0]
            return contract(PE(fixture), decoded, 0x1000), decoded

    def test_switch_preserves_image_base_only_in_the_reachable_case(self):
        def code(data):
            return (
                bytes.fromhex("48 8D 35") + struct.pack("<i", -0x1007)
                + bytes.fromhex("8B 84 86") + struct.pack("<I", 0x1020)
                + bytes.fromhex("48 03 C6 FF E0 33 F6 EB 08 48 8B 84 FE")
                + struct.pack("<I", data) + b"\xC3" + struct.pack("<II", 0x1013, 0x1017)
            )
        original, decoded = self.decode(code(0x2100))
        moved, _ = self.decode(code(0x2120))
        read = next(instruction for instruction in decoded["instructions"] if instruction["rva"] == 0x1017)
        self.assertTrue(any(reference.get("imageRva") and reference["target"] == 0x2100 for reference in read["refs"]))
        self.assertEqual(original["digest"], moved["digest"])

    def test_join_does_not_assume_an_image_base_overwritten_on_one_path(self):
        code = (
            bytes.fromhex("48 8D 35") + struct.pack("<i", -0x1007)
            + bytes.fromhex("85 C0 74 02 33 F6 48 8B 86") + struct.pack("<I", 0x2100) + b"\xC3"
        )
        _, decoded = self.decode(code)
        read = next(instruction for instruction in decoded["instructions"] if instruction["rva"] == 0x100D)
        self.assertFalse(any(reference.get("imageRva") for reference in read["refs"]))


if __name__ == "__main__":
    unittest.main()

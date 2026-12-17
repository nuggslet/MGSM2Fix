"""Replay BC1's original NES loader and mapper against its own cartridges.

Requires a local, unchanged supported game and the existing Unicorn test
dependency. Reads game files only; no ROMs or executable bytes are exported.
"""

import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_RAX, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8,
    UC_X86_REG_RSP, UC_X86_REG_RIP,
)

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integral-english"))
from m2archive import Psb, unmdf

EXE_HASH = "d80e7c3a5973e51094332f00eab98c877897a9ec5a4c3831298d3544dfc0d672"
ROMS = {
    "MetalGear_Japan.nes.m": "bd3dad68cbca73e4413673882a3cb9603a9b8f1569ef403097e49530aad994eb",
    "MetalGear_US.nes.m": "cd97b0b05f6bd287dc15f1475fc85b39cee07e1f501c7377454603ca3b3b1a5a",
    "SnakesRevenge.nes.m": "247af5dfce6941877e3a8d8a4c8e0f39d19496c886d6b9586021bd2a898c9327",
}
ARCHIVE, MACHINE, VDP = 0x10001000, 0x10002000, 0x10003000
READER, REPLACEMENT, OUT = 0x10004000, 0x10005000, 0x10006000
SOURCE, IMAGE, HEAP, STACK, RETURN = 0x10100000, 0x10200000, 0x11000000, 0x130FF008, 0x13000000


class Native:
    def __init__(self, executable):
        data = executable.read_bytes()
        assert hashlib.sha256(data).hexdigest() == EXE_HASH, "Unsupported BC1 executable"
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        assert data[pe:pe + 4] == b"PE\0\0"
        assert struct.unpack_from("<H", data, pe + 4)[0] == 0x8664
        optional = pe + 24
        count = struct.unpack_from("<H", data, pe + 6)[0]
        optional_size = struct.unpack_from("<H", data, pe + 20)[0]
        self.base = struct.unpack_from("<Q", data, optional + 24)[0]
        image_size, header_size = struct.unpack_from("<II", data, optional + 56)
        self.uc = Uc(UC_ARCH_X86, UC_MODE_64)
        self.uc.mem_map(self.base, (image_size + 4095) & ~4095)
        self.uc.mem_write(self.base, data[:header_size])
        for i in range(count):
            at = optional + optional_size + i * 40
            _, rva, size, offset = struct.unpack_from("<4I", data, at + 8)
            if size:
                self.uc.mem_write(self.base + rva, data[offset:offset + size])
        self.uc.mem_map(0x10000000, 0x4000000)
        assert bytes(self.uc.mem_read(self.base + 0x7B4C0, 23)) == bytes.fromhex(
            "40 57 41 56 48 83 EC 48 48 8b f9 4c 8b f2 48 8b 4a 38 48 85 c9 75 4a")
        self.next = HEAP
        self.allocations = {}
        self.source = b""
        self.pulled = 0
        self.stub(0x1FE678, self.allocate)
        self.stub(0x1FE664, self.release)
        self.stub(0x1EE160, self.memset)
        self.stub(0x1EDA10, self.memmove)
        self.stub(0x777D0, self.log)
        self.stub(0x77810, self.abort)
        self.stub(0x80920, lambda: 0)  # Rendering-only CHR bank refresh.
        self.stub(0x5BF00, lambda: 0)  # CPU bus/cache notification; bank pointers stay native.
        self.stub(RETURN + 16, self.pull, absolute=True)

    def w32(self, at, value):
        self.uc.mem_write(at, struct.pack("<I", value))

    def w64(self, at, value):
        self.uc.mem_write(at, struct.pack("<Q", value))

    def r32(self, at):
        return struct.unpack("<I", self.uc.mem_read(at, 4))[0]

    def r64(self, at):
        return struct.unpack("<Q", self.uc.mem_read(at, 8))[0]

    def arg(self, register):
        return self.uc.reg_read(register)

    def stub(self, rva, action, absolute=False):
        address = rva if absolute else self.base + rva

        def intercept(uc, _address, _size, _state):
            result = action()
            stack = uc.reg_read(UC_X86_REG_RSP)
            target = self.r64(stack)
            uc.reg_write(UC_X86_REG_RAX, result or 0)
            uc.reg_write(UC_X86_REG_RSP, stack + 8)
            uc.reg_write(UC_X86_REG_RIP, target)

        self.uc.hook_add(UC_HOOK_CODE, intercept, begin=address, end=address)

    def allocate(self):
        size = self.arg(UC_X86_REG_RCX)
        assert 0 < size <= 0x100000
        result = self.next
        self.next += (size + 15) & ~15
        assert self.next < 0x12F00000
        self.allocations[result] = size
        return result

    def release(self):
        address = self.arg(UC_X86_REG_RCX)
        if address:
            assert address in self.allocations, f"Native free of non-native storage {address:x}"
            del self.allocations[address]
        return 0

    def memset(self):
        target, value, size = (self.arg(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8))
        if size:
            self.uc.mem_write(target, bytes([value & 255]) * size)
        return target

    def memmove(self):
        target, source, size = (self.arg(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8))
        if size:
            self.uc.mem_write(target, bytes(self.uc.mem_read(source, size)))
        return target

    def log(self):
        address = self.arg(UC_X86_REG_RCX)
        text = bytes(self.uc.mem_read(address, 256)).split(b"\0", 1)[0]
        assert b"failed" not in text and b"not supported" not in text, text
        return 0

    @staticmethod
    def abort():
        raise AssertionError("Native loader reached its fatal assertion handler")

    def pull(self):
        count = min(4096, len(self.source) - self.pulled)
        if count:
            self.w64(self.arg(UC_X86_REG_RDX), SOURCE + self.pulled)
            self.pulled += count
        return count

    def call(self, rva, first=0, second=0, third=0):
        for register, value in [(UC_X86_REG_RCX, first), (UC_X86_REG_RDX, second), (UC_X86_REG_R8, third)]:
            self.uc.reg_write(register, value)
        self.uc.reg_write(UC_X86_REG_RSP, STACK)
        self.w64(STACK, RETURN)
        self.uc.emu_start(self.base + rva, RETURN, count=2000000)
        assert self.uc.reg_read(UC_X86_REG_RIP) == RETURN, f"Native call {rva:x} did not return"
        return self.uc.reg_read(UC_X86_REG_RAX)

    def check_banks(self, prg, size, low, high):
        actual = [self.r64(MACHINE + 40 + bank * 8) for bank in range(4)]
        expected = [prg + low * 0x4000, prg + low * 0x4000 + 0x2000,
                    prg + high * 0x4000, prg + high * 0x4000 + 0x2000]
        assert actual == expected, ([hex(x) for x in actual], [hex(x) for x in expected])
        assert all(prg <= address < prg + size for address in actual)

    def replay(self, source, image, mode):
        self.source = source
        self.uc.mem_write(SOURCE, source)
        self.uc.mem_write(IMAGE, image)
        self.w64(READER, RETURN + 16)
        self.w64(ARCHIVE + 56, READER)
        self.w64(MACHINE + 152, VDP)
        self.w64(VDP + 32, VDP + 0x800)
        # Exercise the actual streaming peeker, including its native coalescing allocation.
        assert self.call(0x77E20, READER, 16, OUT)
        assert self.r32(READER + 84) == 0
        assert self.call(0x77E20, READER, len(source), OUT)
        assert self.r32(READER + 84) == 0
        assert bytes(self.uc.mem_read(self.r64(OUT), len(source))) == source
        active = READER
        if mode != "baseline":
            # Same scoped reader ABI as Ketchup::CartridgeMemory::Binding, without replacing native PRG owners.
            self.w64(REPLACEMENT + 32, IMAGE)
            self.w64(REPLACEMENT + 40, len(image))
            self.w64(REPLACEMENT + 48, len(image))
            self.w64(ARCHIVE + 56, REPLACEMENT)
            active = REPLACEMENT
        assert self.call(0x7B4C0, MACHINE, ARCHIVE) == 1
        assert self.r32(active + 84) == len(image)
        assert self.r64(active + 48) == 0 and self.r64(active + 72) == 0
        prg_size, chr_size = image[4] * 0x4000, image[5] * 0x2000
        prg, chr_rom = self.r64(MACHINE + 24), self.r64(VDP + 144)
        assert prg in self.allocations and self.allocations[prg] == prg_size
        assert self.r32(MACHINE + 32) == prg_size
        assert bytes(self.uc.mem_read(prg, prg_size)) == image[16:16 + prg_size]
        if chr_size:
            assert chr_rom in self.allocations and self.allocations[chr_rom] == chr_size
            assert bytes(self.uc.mem_read(chr_rom, chr_size)) == image[16 + prg_size:]
        else:
            assert chr_rom == 0
        self.check_banks(prg, prg_size, 0, prg_size // 0x4000 - 1)
        mapper = self.r64(MACHINE + 88)
        mapper_id = (image[6] >> 4) | (image[7] & 0xF0)
        command = {1: 0x7D3C0, 2: 0x7D060, 4: 0x7D890}[mapper_id]
        assert self.r64(mapper) == self.base + command
        self.w32(OUT, 0xE000)
        self.w32(OUT + 8, prg_size // 0x4000 - 2)
        if mapper_id == 2:
            self.call(0x7D060, mapper, 6, OUT)
        elif mapper_id == 4:
            # MMC3 R6/R7 select the two switchable 8 KiB windows.
            for register in (6, 7):
                self.w32(OUT, 0x8000)
                self.w32(OUT + 8, register)
                self.call(command, mapper, 6, OUT)
                self.w32(OUT, 0x8001)
                self.w32(OUT + 8, (prg_size // 0x4000 - 2) * 2 + register - 6)
                self.call(command, mapper, 6, OUT)
        else:
            for bit in range(5):
                self.w32(OUT + 8, ((prg_size // 0x4000 - 2) >> bit) & 1)
                self.call(0x7D3C0, mapper, 6, OUT)
        self.check_banks(prg, prg_size, prg_size // 0x4000 - 2, prg_size // 0x4000 - 1)
        self.uc.mem_write(IMAGE, bytes(len(image)))
        assert bytes(self.uc.mem_read(prg, prg_size)) == image[16:16 + prg_size]
        if chr_size:
            assert bytes(self.uc.mem_read(chr_rom, chr_size)) == image[16 + prg_size:]
        self.w64(ARCHIVE + 56, READER)
        assert bytes(self.uc.mem_read(SOURCE, len(source))) == source


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--compiler", type=Path, required=True,
                        help="Built test_ketchup_nes.exe, used to identify and compile each real source")
    args = parser.parse_args()
    root = args.game / "windata"
    index = Psb(unmdf((root / "alldata.psb.m").read_bytes(), "alldata.psb.m")).root()["file_info"]
    total = 0
    with (root / "alldata.bin").open("rb") as archive:
        for name, digest in ROMS.items():
            offset, length = index["system/roms/" + name]
            archive.seek(offset)
            source = unmdf(archive.read(length), name)
            assert hashlib.sha256(source).hexdigest() == digest, name
            fixed = bytearray(source)
            fixed[0x4010] ^= 0x40
            grown = bytearray(source[:0x20010] + source[16:0x20010] + source[0x20010:])
            grown[4] = 16
            mmc3 = bytearray(source)
            mmc3[6] = (mmc3[6] & 0x01) | 0x40
            for mode, expected in [("baseline", source), ("fixed", fixed), ("grown", grown), ("mmc3", mmc3)]:
                compiled = subprocess.run(
                    [str(args.compiler), "--compile-proof", mode], input=source, capture_output=True, check=True)
                image = compiled.stdout
                assert image == bytes(expected), f"Actual NES compiler output mismatch: {name}/{mode}"
                Native(args.game / "MGS MC1 Bonus Content.exe").replay(source, image, mode)
                print(f"{name}: {mode}, {len(image)} bytes: native load, ownership and mapper banks passed")
                total += 1
    print(f"{total} executable-backed NES loads passed; gameplay/reset/save-state acceptance remains separate.")


if __name__ == "__main__":
    main()

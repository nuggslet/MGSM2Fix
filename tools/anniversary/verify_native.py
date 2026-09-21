"""Verify compiled cartridge packages against Anniversary's original x86 code.

Requires a local unchanged game, Unicorn and the built data-free test compiler.
Reads game files only. Rendering/audio/scheduler services are isolated; native
ROM allocation, copying, header detection, mappers and memory buses execute.
This is not a full emulator boot, live-detour or gameplay acceptance test.
"""

import argparse
import gc
import hashlib
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_EIP,
)

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integral-english"))
from m2archive import Psb, unmdf

EXE_HASH = "22ef972177d3aaddfbaa8c6185463be174b04a09ccb5de43412d0c36a498225f"
ARCHIVE, READER, REPLACEMENT, OUT = 0x10001000, 0x10002000, 0x10003000, 0x10004000
MACHINE, VDP, SOURCE, IMAGE = 0x10010000, 0x10020000, 0x10100000, 0x10500000
HEAP, STACK, RETURN = 0x11000000, 0x13FFF000, 0x10000000


class Native:
    def __init__(self, path):
        data = path.read_bytes()
        assert hashlib.sha256(data).hexdigest() == EXE_HASH, "Unsupported Anniversary executable"
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        assert data[pe:pe + 4] == b"PE\0\0"
        assert struct.unpack_from("<H", data, pe + 4)[0] == 0x14C
        optional = pe + 24
        count = struct.unpack_from("<H", data, pe + 6)[0]
        optional_size = struct.unpack_from("<H", data, pe + 20)[0]
        self.base = struct.unpack_from("<I", data, optional + 28)[0]
        image_size, header_size = struct.unpack_from("<II", data, optional + 56)
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        self.uc.mem_map(self.base, (image_size + 4095) & ~4095)
        self.uc.mem_write(self.base, data[:header_size])
        for i in range(count):
            at = optional + optional_size + i * 40
            _, rva, size, offset = struct.unpack_from("<4I", data, at + 8)
            if size:
                self.uc.mem_write(self.base + rva, data[offset:offset + size])
        self.uc.mem_map(0x10000000, 0x4000000)
        self.next = HEAP
        self.allocations = {}
        self.pulled = 0
        self.source = b""
        self.stub(0x61B485, self.allocate)
        self.stub(0x61B468, self.release)
        self.stub(0x60E100, self.memset)
        self.stub(0x60DB80, self.memmove)
        self.stub(0x60BC90, self.memmove)
        self.stub(0x474900, self.log)
        self.stub(0x61B2CD, self.abort)
        self.stub(RETURN + 16, self.pull)

    def w32(self, at, value):
        self.uc.mem_write(at, struct.pack("<I", value))

    def r32(self, at):
        return struct.unpack("<I", self.uc.mem_read(at, 4))[0]

    def argument(self, index):
        return self.r32(self.uc.reg_read(UC_X86_REG_ESP) + 4 * (index + 1))

    def stub(self, address, action):
        def intercept(uc, _address, _size, _state):
            result = action()
            stack = uc.reg_read(UC_X86_REG_ESP)
            uc.reg_write(UC_X86_REG_EAX, result or 0)
            uc.reg_write(UC_X86_REG_ESP, stack + 4)
            uc.reg_write(UC_X86_REG_EIP, self.r32(stack))

        self.uc.hook_add(UC_HOOK_CODE, intercept, begin=address, end=address)

    def reserve(self, size):
        assert 0 < size <= 0x400000, f"Unexpected native allocation {size:x}"
        result = self.next
        self.next += (size + 15) & ~15
        assert self.next < 0x13E00000, "Proof heap exhausted"
        self.allocations[result] = size
        return result

    def allocate(self):
        return self.reserve(self.argument(0))

    def release(self):
        address = self.argument(0)
        if address:
            assert address in self.allocations, f"Free of non-native storage {address:x}"
            del self.allocations[address]
        return 0

    def memset(self):
        target, value, size = (self.argument(i) for i in range(3))
        if size:
            self.uc.mem_write(target, bytes([value & 255]) * size)
        return target

    def memmove(self):
        target, source, size = (self.argument(i) for i in range(3))
        if size:
            self.uc.mem_write(target, bytes(self.uc.mem_read(source, size)))
        return target

    def log(self):
        text = bytes(self.uc.mem_read(self.argument(0), 256)).split(b"\0", 1)[0]
        assert b"failed" not in text and b"not supported" not in text, text
        return 0

    @staticmethod
    def abort():
        raise AssertionError("Native cartridge code reached abort")

    def pull(self):
        count = min(4096, len(self.source) - self.pulled)
        if count:
            self.w32(self.argument(1), SOURCE + self.pulled)
            self.pulled += count
        return count

    def call(self, address, ecx=0, edx=0, args=()):
        self.uc.reg_write(UC_X86_REG_ECX, ecx)
        self.uc.reg_write(UC_X86_REG_EDX, edx)
        self.uc.reg_write(UC_X86_REG_ESP, STACK)
        self.uc.mem_write(STACK, struct.pack("<" + "I" * (len(args) + 1), RETURN, *args))
        self.uc.emu_start(address, RETURN, count=10000000)
        assert self.uc.reg_read(UC_X86_REG_EIP) == RETURN, f"Native call {address:x} did not return"
        return self.uc.reg_read(UC_X86_REG_EAX)

    def prepare_reader(self, source, image, mode):
        self.source = source
        self.uc.mem_write(SOURCE, source)
        self.uc.mem_write(IMAGE, image)
        self.w32(READER, RETURN + 16)
        self.w32(ARCHIVE + 28, READER)
        assert self.call(0x474C50, READER, len(source), (OUT,))
        assert self.r32(READER + 44) == 0
        assert bytes(self.uc.mem_read(self.r32(OUT), len(source))) == source
        if mode == "baseline":
            return READER
        self.w32(READER + 24, 0)
        self.w32(READER + 28, len(source))
        self.w32(READER + 44, len(source))
        self.w32(REPLACEMENT, RETURN + 16)
        self.w32(REPLACEMENT + 16, IMAGE)
        self.w32(REPLACEMENT + 20, len(image))
        self.w32(REPLACEMENT + 24, len(image))
        self.w32(ARCHIVE + 28, REPLACEMENT)
        return REPLACEMENT

    def check_reader(self, reader, size):
        assert self.r32(reader + 44) == size
        assert self.r32(reader + 24) == 0 and self.r32(reader + 36) == 0
        self.w32(ARCHIVE + 28, READER)

    def mapped_read(self, bus, guest):
        masked = guest & self.r32(bus + 4)
        entry = self.r32(bus + 32) + 16 * (masked >> self.r32(bus + 8))
        secondary = self.r32(entry + 12)
        if secondary:
            entry = secondary + 16 * (masked & self.r32(bus + 12))
        region = self.r32(entry)
        assert region, "Proof expected a direct native ROM mapping"
        return self.r32(bus + 4 * (4 * region + 10)) - self.r32(entry + 4) + masked

    def nes(self, source, image, mode):
        reader = self.prepare_reader(source, image, mode)
        self.w32(MACHINE + 80, VDP)
        self.stub(0x483890, lambda: 0)  # CPU bank-change notification.
        self.stub(0x4864B0, lambda: 0)  # Renderer-only CHR refresh.
        self.stub(0x486600, lambda: 0)  # Renderer-only nametable refresh.
        assert self.call(0x482FC0, args=(MACHINE, ARCHIVE)) == 1
        self.check_reader(reader, len(image))
        prg, prg_size = self.r32(MACHINE + 12), image[4] * 0x4000
        assert self.r32(MACHINE + 16) == prg_size
        assert self.allocations[prg] == prg_size
        assert bytes(self.uc.mem_read(prg, prg_size)) == image[16:16 + prg_size]
        chr_size = image[5] * 0x2000
        if chr_size:
            chr_rom = self.r32(VDP + 340)
            assert self.allocations[chr_rom] == chr_size
            assert bytes(self.uc.mem_read(chr_rom, chr_size)) == image[16 + prg_size:]
        # Native mapper reset and explicit bank selection must stay within the new allocation.
        assert self.r32(MACHINE + 20) == prg
        assert self.r32(MACHINE + 32) == prg + prg_size - 0x2000
        self.call(0x4837E0, MACHINE, 0, (prg_size // 0x4000 - 1,))
        assert self.r32(MACHINE + 20) == prg + prg_size - 0x4000
        self.uc.mem_write(IMAGE, bytes(len(image)))
        assert bytes(self.uc.mem_read(prg, prg_size)) == image[16:16 + prg_size]

    def md(self, source, image, mode):
        reader = self.prepare_reader(source, image, mode)
        rom = self.call(0x478720, ARCHIVE, len(image))
        assert rom
        self.check_reader(reader, len(image))
        storage = self.r32(rom + 4)
        assert self.r32(rom + 12) == len(image) and self.allocations[storage] == len(image)
        swapped = bytearray(len(image))
        swapped[::2], swapped[1::2] = image[1::2], image[::2]
        assert bytes(self.uc.mem_read(storage, len(image))) == swapped
        assert bytes(self.uc.mem_read(self.r32(rom), 0x100)) == image[0x100:0x200]
        for at in (0, 0x80000, len(image) - 0x80000):
            assert self.call(0x478960, rom, at) == storage + at
        self.uc.mem_write(IMAGE, bytes(len(image)))
        assert bytes(self.uc.mem_read(storage, len(image))) == swapped

    def framework(self, snes):
        self.stub(0x4D8670, lambda: 1)  # Host initialization/registration.
        self.stub(0x4D54F0, lambda: self.reserve(0xB000))  # Audio output object.
        self.stub(0x4D6770, lambda: 1)  # Scheduler CPU registration.
        self.stub(0x4D67E0, lambda: self.reserve(128))  # Scheduler event.
        self.stub(0x4D68A0, lambda: 1)  # Scheduler event registration.
        self.stub(0x4D87E0, lambda: 0)  # Host initialization completion.
        self.stub(0x4D9DF0, lambda: self.reserve(0x2000))  # Collection input devices.
        self.stub(0x4D9E30, lambda: 0)  # Input callback registration.
        self.stub(0x4741C0, lambda: 0)  # Initial-state archive output.
        self.stub(0x4D4CD0, lambda: self.reserve(128))  # Collection rewind service.
        if snes:
            self.stub(0x4B1B10, lambda: self.reserve(0x200000))  # SNES PPU object.
            self.stub(0x4D1430, lambda: self.reserve(0x20000))  # SNES audio/DSP object.
            self.stub(0x49C770, lambda: 0)  # Initial-state capture.
        else:
            self.stub(0x48DBB0, lambda: self.reserve(0x2000))  # GB audio object.
            self.stub(0x48B490, lambda: 0)  # Initial-state capture.

    def gb(self, source, image, mode):
        self.framework(False)
        self.uc.mem_write(IMAGE, image)
        machine = self.call(0x489160, args=(0, IMAGE, len(image)))
        assert machine
        storage = self.r32(0x966F14)
        assert self.allocations[storage] == len(image)
        assert bytes(self.uc.mem_read(storage, len(image))) == image
        bus = self.r32(machine + 352)
        assert self.call(0x4D62B0, bus, 0x4010) == image[0x4010]
        bank = len(image) // 0x4000 - 1
        self.call(0x4D6420, bus, 0x2000, (bank,))
        assert self.mapped_read(bus, 0x4010) == storage + bank * 0x4000 + 16
        assert self.call(0x4D62B0, bus, 0x4010) == image[bank * 0x4000 + 16]
        self.uc.mem_write(IMAGE, bytes(len(image)))
        assert bytes(self.uc.mem_read(storage, len(image))) == image
        self.stub(0x48AE10, lambda: 0)  # Isolate non-ROM device destruction.
        self.stub(0x4D4D50, lambda: 0)
        self.stub(0x473F30, lambda: 0)
        self.call(0x489220, args=(machine,))
        assert storage not in self.allocations and self.r32(0x966F14) == 0

    def snes(self, source, image, mode):
        self.framework(True)
        self.uc.mem_write(IMAGE, image)
        machine = self.call(0x4D1CB0, args=(0, IMAGE, len(image), 0))
        assert machine
        storage = self.r32(machine + 364)
        assert self.r32(machine + 368) == len(image) and self.allocations[storage] == len(image)
        assert bytes(self.uc.mem_read(storage, len(image))) == image
        assert self.r32(machine + 380) == 0 and self.r32(machine + 384) == 0
        bus = self.r32(machine + 324)
        for at in (0, 0x4010, len(image) - 0x8000):
            guest = ((at // 0x8000) << 16) | 0x8000 | (at & 0x7FFF)
            assert self.mapped_read(bus, guest) == storage + at
            assert self.call(0x4D62B0, bus, guest) == image[at], (hex(guest), hex(at))
        self.uc.mem_write(IMAGE, bytes(len(image)))
        assert bytes(self.uc.mem_read(storage, len(image))) == image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--compiler", type=Path, required=True)
    args = parser.parse_args()
    directory = args.game / "windata"
    index = Psb(unmdf((directory / "alldata.psb.m").read_bytes(), "alldata.psb.m")).root()["file_info"]
    cases = 0
    with (directory / "alldata.bin").open("rb") as stream:
        for name, (offset, size) in index.items():
            if "/roms/" not in name:
                continue
            suffix = Path(name).suffixes[-2]
            console, backend = {
                ".nes": ("nes", "nes-rom"), ".gb": ("gb", "gb-rom"),
                ".smc": ("snes", "snes-rom"), ".bin": ("md", "md-rom"),
            }[suffix]
            stream.seek(offset)
            source = unmdf(stream.read(size), Path(name).name)
            for mode in ("baseline", "fixed", "grown"):
                result = subprocess.run(
                    [str(args.compiler), "--compile-proof", backend, mode],
                    input=source, capture_output=True, check=True,
                )
                native = Native(args.game / "game.exe")
                getattr(native, console)(source, result.stdout, mode)
                print(f"{Path(name).name} {mode}: {len(source)} -> {len(result.stdout)}; "
                      f"{result.stderr.decode().strip()}; native ownership/mapping passed")
                cases += 1
                del native
                gc.collect()
    assert cases == 45, f"Expected 15 sources times three cases, got {cases}"
    print("All 45 actual-source/native-code cases passed.")


if __name__ == "__main__":
    main()

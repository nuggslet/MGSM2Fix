"""Verify original PC vent-exit latch and prone controls with isolated sound I/O."""

import argparse
import hashlib
from pathlib import Path
import struct

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP

PLAYER, PAD, PACK, MOTION, STACK, RETURN = (
    0x10000000, 0x10002000, 0x10003000, 0x10004000, 0x10010000, 0x100FF000,
)
STATUS, CAMERA, MODE = 0x9942A8, 0x994002, 0x78E89E


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    args = parser.parse_args()
    image = args.exe.read_bytes()
    assert hashlib.sha256(image).hexdigest() == (
        "795f92c157d820fca62740f2144b45dd14a77d480585b60e3fec53475064f23e"
    ), "This reference test requires the verified original PC executable"
    pe = struct.unpack_from("<I", image, 0x3C)[0]
    assert image[pe:pe + 4] == b"PE\0\0"
    assert struct.unpack_from("<H", image, pe + 4)[0] == 0x14C
    sections, optional_size = struct.unpack_from("<H", image, pe + 6)[0], struct.unpack_from("<H", image, pe + 20)[0]
    optional = pe + 24
    base = struct.unpack_from("<I", image, optional + 28)[0]
    size, headers = struct.unpack_from("<II", image, optional + 56)
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    uc.mem_map(base, (size + 4095) & ~4095)
    uc.mem_write(base, image[:headers])
    for i in range(sections):
        at = optional + optional_size + i * 40
        _, rva, length, offset = struct.unpack_from("<4I", image, at + 8)
        if length:
            uc.mem_write(base + rva, image[offset:offset + length])
    uc.mem_map(PLAYER, 0x100000)

    def w32(at, value):
        uc.mem_write(at, struct.pack("<I", value))

    def w16(at, value):
        uc.mem_write(at, struct.pack("<H", value))

    def r32(at):
        return struct.unpack("<I", uc.mem_read(at, 4))[0]

    def r16(at):
        return struct.unpack("<H", uc.mem_read(at, 2))[0]

    def sound(_uc, _address, _size, _data):
        stack = uc.reg_read(UC_X86_REG_ESP)
        uc.reg_write(UC_X86_REG_EAX, 0)
        uc.reg_write(UC_X86_REG_EIP, r32(stack))
        uc.reg_write(UC_X86_REG_ESP, stack + 4)

    uc.hook_add(UC_HOOK_CODE, sound, begin=0x646660, end=0x646660)

    def call(address):
        w32(STACK, RETURN)
        w32(STACK + 4, PLAYER)
        uc.reg_write(UC_X86_REG_ESP, STACK)
        uc.emu_start(address, RETURN, count=20000)
        assert uc.reg_read(UC_X86_REG_EIP) == RETURN

    for initially_latched in (False, True):
        uc.mem_write(PLAYER, bytes(0x5000))
        w32(0x7227A4, 0)  # Game-over timer.
        w16(0x78E7F6, 1024)  # Vitality.
        w32(STATUS, 0)
        w16(CAMERA, 0)
        w16(MODE, 0)
        w32(PLAYER + 0x9B0, PAD)
        w16(PAD + 8, 0xFFFF)
        if initially_latched:
            w16(PAD + 6, 0x10)
            call(0x4E42C6)
            assert r16(CAMERA) == 1 and r16(MODE) == 1
            assert r32(PLAYER + 0x898) & 0x10
            w16(PAD + 6, 0)

        w16(PLAYER + 0x36, 1)
        w16(PLAYER + 0x38, 0x73D2)
        call(0x4DD3A9)
        assert r16(CAMERA) == 1 and r32(STATUS) & 2
        call(0x4DD3A9)
        assert r16(CAMERA) == 1 and r32(STATUS) & 2
        w16(PLAYER + 0x36, 0)
        call(0x4DD3A9)
        assert r16(CAMERA) == 0 and not r32(STATUS) & 3
        assert not r32(PLAYER + 0x898) & 0x30
        assert r16(MODE) == int(initially_latched), "The PC port disarmed its mode unexpectedly"
        assert r16(PLAYER + 0xA20) == 6 and r16(PLAYER + 0xA28) == 450

        # Execute the real prone movement callback: it must use the ordinary
        # world-relative direction, not the still-armed mode's tank yaw path.
        w32(PLAYER + 0x9B4, PACK)
        w32(PACK + 0x18, MOTION)
        uc.mem_write(MOTION + 3, b"\x06")
        w16(PLAYER + 0xAA, 6)
        w16(PAD, 0x1000)
        w32(0x73422C, 1024)
        call(0x4E3794)
        assert r16(PLAYER + 0x6E) == 1024
        if initially_latched:
            w32(PLAYER + 0x894, r32(PLAYER + 0x894) & ~4)
            w32(PLAYER + 0x898, r32(PLAYER + 0x898) & ~0x100)
            w16(PAD + 6, 0x10)
            call(0x4E42C6)
            assert r16(CAMERA) == 1 and r32(PLAYER + 0x898) & 0x10
    print("Original PC: vent exit clears camera and latch, restores normal prone controls, and permits a fresh double-tap.")


if __name__ == "__main__":
    main()

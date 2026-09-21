"""Verify retail save-disc requests against original regional callers and cores."""

import argparse
import csv
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_RAX, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8,
    UC_X86_REG_RSP,
)

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "pal60"))
from test_native import Native, CPU, RAM, SLOTS, STACK, RETURN

sys.path.insert(0, str(ROOT / "tools" / "integral-english"))
import m2archive
import portio

CODE, STOP, MACHINE, BUS = 0x10000, 0x1F000, 0x1000C000, 0x1000D000
ROMS = {
    "int": "INTEGRAL_DISC{disc}-washed.bin",
    "jp": "mgs-disc{disc}-ripped-washed.bin",
    "uk": "MGS_EN_DISC{disc}-washed.BIN",
    "us": "MGS_US_DISC{disc}-washed.BIN",
    "de": "MGS_DE_DISC{disc}-washed.BIN",
    "es": "MGS_ES_DISC{disc}-washed.BIN",
    "fr": "MGS_FR_DISK{disc}-washed.BIN",
    "it": "MGS_IT_DISC{disc}-washed.BIN",
}


def caller(game, rom, pc):
    disc = m2archive.open_rom(rom, game)
    try:
        entry = next(item for item in disc.walk() if item[0].upper() == "/MGS/STAGE.DIR;1")
        tags, payloads, _ = portio.stage(disc.read(entry[1], entry[2]), "abst")
    finally:
        disc.f.close()
    binaries = [payloads[i] for i, tag in enumerate(tags)
                if i in payloads and tag[2] == ord("b")]
    assert len(binaries) == 1
    code = binaries[0]
    jal = struct.pack("<I", 0x0C000000 | (pc >> 2))
    assert code.count(jal) == 1
    at = code.index(jal)
    move, argument, _, delay = struct.unpack_from("<4I", code, at - 8)
    assert move == 0x02402021  # s2 owns the disc-change work.
    assert argument & 0xFFFF0000 == 0x26440000
    enable = argument & 0xFFFF
    assert enable in (0x8CC, 0x9D8)
    assert delay == 0xAE400000 | enable
    assert struct.unpack_from("<I", code, at + 8)[0] == 0xAE420000 | (enable - 0x18)
    initialize = struct.pack("<I", 0xAE400000 | (enable - 4))
    end = code.index(initialize, at + 8, at + 48) + 4
    assert code.count(b"ab_ch.c\0") == 1
    return enable, code[at - 8:end]


def fixture(actor, enable, target_disc):
    ram = bytearray(0x200000)
    struct.pack_into("<6I", ram, actor, 0x800B68D8, 0x80180000,
                     0x800C9594, 0x800C9660, 0, 0x800D06BC)
    struct.pack_into("<I", ram, 0xB68DC, 0x80000000 | actor)
    struct.pack_into("<I", ram, 0x180000, 0x80000000 | actor)
    ram[0xD06BC:0xD06C4] = b"ab_ch.c\0"
    struct.pack_into("<I", ram, actor + enable + 8, target_disc)
    return ram


def helper(executable, path, ram, actor, logo, legacy, doorbell, pc, return_pc):
    path.write_bytes(ram)
    result = subprocess.run(
        [str(executable), "--retail", str(path),
         *map(hex, (actor, logo, legacy, doorbell, pc, return_pc))],
        capture_output=True, text=True, check=True,
    )
    fields = tuple(map(int, result.stdout.split()))
    assert len(fields) == 6, result.stdout
    return fields


def run_to(native, start, stop):
    slot = SLOTS + ((stop & 0x1FFFFFFF) // 4) * 8
    previous = bytes(native.uc.mem_read(slot, 8))
    reached = False

    def boundary(uc, _address, _size, _data):
        nonlocal reached
        reached = True
        uc.emu_stop()

    native.w64(slot, RETURN + 0x100)
    hook = native.uc.hook_add(
        UC_HOOK_CODE, boundary, begin=RETURN + 0x100, end=RETURN + 0x100,
    )
    try:
        native.uc.reg_write(UC_X86_REG_RCX, CPU)
        native.uc.reg_write(UC_X86_REG_RDX, 0)
        native.uc.reg_write(UC_X86_REG_R8, start)
        native.uc.reg_write(UC_X86_REG_RSP, STACK + 0xFF008)
        native.w64(STACK + 0xFF008, RETURN)
        native.uc.emu_start(native.base + 0x135850, RETURN, count=100000)
        assert reached and native.r32(CPU + 148) & 0x1FFFFFFF == stop & 0x1FFFFFFF, (
            hex(start), hex(stop), hex(native.r32(CPU + 148)),
        )
    finally:
        native.uc.hook_del(hook)
        native.uc.mem_write(slot, previous)


def machine(native, ram):
    native.guest(bytes(ram), {"clock": 0, "code": [0] * 30})
    for kind in (0, 1024):
        native.w64(CPU + 312 + (kind + 4) * 8, RAM + 0x200000)
    native.w64(CPU + 16, BUS)
    native.w64(CPU + 48, native.base + 0x1357E0)
    native.w64(CPU + 72, native.base + 0x133740)
    native.w64(CPU + 80, native.base + 0x133780)
    native.w64(CPU + 96, native.base + 0x133800)
    native.w64(BUS + 8, native.base + 0x10C390)
    native.w64(BUS + 32, native.base + 0x10C240)
    native.w64(BUS + 40, native.base + 0x10C6B0)
    native.w64(BUS + 64, MACHINE)
    native.w64(MACHINE + 40, RAM)
    native.w32(RAM + 0x200000, 0)


def regional(native, helper_exe, temporary, row, game):
    region = row["table"].removeprefix("mgs_r3000_")
    pc, handler = int(row["dispatch_pc"], 16), int(row["handler_rva"], 16)
    body = bytes(native.uc.mem_read(native.base + handler, 32))
    signature = bytes.fromhex("81 b9 ac 00 00 00")
    assert body.count(signature) == 1
    legacy_logo = struct.unpack_from("<I", body, body.index(signature) + len(signature))[0]
    legacy_state = (legacy_logo & 0x1FFFFFFF) - 4

    header = (ROOT / "src" / "games" / "mgs1.h").read_text()
    name = "Integral" if region == "int" else region.upper()
    table = re.search(r"MGS1_ModuleTable_" + name + r" = \{(.*?)\n    \};", header, re.S)
    assert table is not None
    assert f"{{0x{pc | 0x80000000:08X}, MGS1DiscChange::RetailLogo}}" in table[1]

    for disc in (1, 2):
        enable, instructions = caller(game, ROMS[region].format(disc=disc), pc)
        for shift in (0, 0x4000):
            actor = (legacy_logo & 0x1FFFFFFF) - enable + shift
            data = fixture(actor, enable, 3 - disc)
            data[CODE:CODE + len(instructions)] = instructions
            struct.pack_into("<2I", data, CODE + len(instructions), 0x08000000 | (STOP >> 2), 0)
            machine(native, data)
            native.w32(CPU + 156 + 18 * 4, actor | 0x80000000)
            run_to(native, CODE | 0x80000000, pc)
            logo = native.r32(CPU + 172)
            return_pc = native.r32(CPU + 280)
            assert logo == legacy_logo + shift
            assert return_pc == (CODE + 16) | 0x80000000

            native.w64(CPU + 48, RETURN + 48)
            native.w64(CPU + 112, RETURN + 32)
            previous_executions = native.callbacks
            native.call(handler, CPU, 7, pc)
            assert native.r32(RAM + 0x200000) == (0 if shift else 2)
            assert native.callbacks - previous_executions == bool(shift)
            native.w32(RAM + 0x200000, 0)

            current = bytes(native.uc.mem_read(RAM, 0x200000))
            request, next_pc, cycles, executed, writes, acknowledgement = helper(
                helper_exe, temporary, current, actor | 0x80000000,
                logo, legacy_state, 0, pc, return_pc,
            )
            target = (logo & 0x1FFFFFFF) - 4
            assert (request, next_pc, cycles, executed, writes, acknowledgement) == (
                0x4B000000 | target, return_pc, 8, 0, 1, target,
            )

            native.call(0x133740, CPU, 0x200000)
            assert native.uc.reg_read(UC_X86_REG_RAX) == 0
            native.call(0x133800, CPU, 0x200000, request)
            assert native.r32(RAM + 0x200000) == request
            native.call(0x10C240, MACHINE, 0x200000)
            assert native.uc.reg_read(UC_X86_REG_RAX) == request
            native.call(0x10C6B0, MACHINE, 0x200000, request)
            native.w64(CPU + 48, native.base + 0x1357E0)
            native.w64(CPU + 112, native.base + 0x135850)
            run_to(native, return_pc, STOP | 0x80000000)
            assert native.r32(RAM + target) == 0, "Constructor did not finish before acknowledgement"
            before = bytes(native.uc.mem_read(RAM, 0x200000))
            native.call(0x133780, CPU, acknowledgement, 5)
            expected = bytearray(before)
            expected[target] = 5
            assert bytes(native.uc.mem_read(RAM, 0x200000)) == expected

    print(f"{region}: both discs, original/shifted heap, actual caller/core/MMIO and live-state acknowledgement passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--helper", type=Path, required=True)
    parser.add_argument("--snapshot", type=Path)
    args = parser.parse_args()
    native = Native(args.exe.resolve())
    with (ROOT / "docs" / "MGS1-native-accelerators.csv").open(newline="") as stream:
        rows = [row for row in csv.DictReader(stream)
                if row["bucket"] == "integration.disc-change"]
    assert len(rows) == 8
    with tempfile.TemporaryDirectory(prefix="mgs1-disc-change-") as directory:
        temporary = Path(directory) / "actor.bin"
        for row in rows:
            regional(native, args.helper.resolve(), temporary, row, args.exe.resolve().parent)
        if args.snapshot:
            result = helper(args.helper.resolve(), temporary, args.snapshot.read_bytes(),
                            0x8012E848, 0x8012F114, 0x12B110, 0, 0x800D0210, 0x80010010)
            assert result == (0x4B12F110, 0x80010010, 8, 0, 1, 0x12F110)
            print("Captured live UK failure: actual actor recognized; acknowledgement redirected to 0x12F110")


if __name__ == "__main__":
    main()

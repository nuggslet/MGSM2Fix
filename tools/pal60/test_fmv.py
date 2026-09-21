"""Execute original PAL FMV subtitle clocks and native movie activation handlers."""

import argparse
import csv
import json
from pathlib import Path
import struct
import sys

from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS32, UC_MODE_LITTLE_ENDIAN, UC_HOOK_CODE
from unicorn.mips_const import UC_MIPS_REG_V0, UC_MIPS_REG_A1, UC_MIPS_REG_S0, UC_MIPS_REG_S1, UC_MIPS_REG_S2
from unicorn.x86_const import (
    UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_RSP, UC_X86_REG_RIP,
)

from test_native import Native, CPU, RAM, SLOTS, STACK, RETURN

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "integral-english"))
import m2archive

CODE, ACTOR, MACHINE = 0xC5C48, 0x1C0000, 0x1000C000
ACTIVATIONS = {
    "uk": (0xC5F18, 0x471D40, 2148228576, 2148388388),
    "de": (0xC63F0, 0x33DA20, 2148229816, 2148389668),
    "fr": (0xC64A8, 0x40AC40, 2148230000, 2148389852),
    "it": (0xC5F80, 0x3A3C00, 2148228680, 2148388532),
    "es": (0xC6050, 0x2D5A50, 2148228888, 2148388748),
}


SPECIAL_MISSIONS = "vr_eu"


class Layout:
    """Registers and span of one subtitle clock, from the instruction after mts_get_tick."""

    def __init__(self, region):
        if region == SPECIAL_MISSIONS:
            # s0 = actor, start at +0x48, elapsed*6/5 into s2; word 14 calls the subtitle printer.
            self.actor, self.start, self.result, self.first, self.stop, self.flag = 16, 0x48, 18, 4, 64, None
        else:
            # s1 = actor, start at +0x30, elapsed*630/1280 into a1.
            self.actor, self.start, self.result, self.first, self.stop, self.flag = 17, 0x30, 5, 8, 72, 0x4C


class Clock:
    def __init__(self, code, layout, native=None):
        self.native, self.layout = native, layout
        if layout.flag is None:
            # Execute the arithmetic only; the printer call is outside the clock.
            code = code[:56] + bytes(4) + code[60:]
        if native is None:
            self.uc = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
            self.uc.mem_map(0, 0x200000)
            self.uc.mem_write(CODE, code)
            if layout.flag is not None:
                self.uc.mem_write(ACTOR + layout.flag, struct.pack("<I", 1))
        else:
            native.guest(bytes(0x200000), {"clock": 0, "code": [0] * 30})
            native.uc.mem_write(RAM + CODE, code)
            if layout.flag is not None:
                native.w32(RAM + ACTOR + layout.flag, 1)

    def run(self, elapsed, start=0):
        tick = (start + elapsed) & 0xFFFFFFFF
        layout = self.layout
        if self.native is None:
            self.uc.mem_write(ACTOR + layout.start, struct.pack("<I", start))
            self.uc.reg_write(UC_MIPS_REG_V0, tick)
            self.uc.reg_write(UC_MIPS_REG_S0 if layout.actor == 16 else UC_MIPS_REG_S1, 0x80000000 | ACTOR)
            self.uc.emu_start(0x80000000 | (CODE + layout.first), 0x80000000 | (CODE + layout.stop), count=50)
            return self.uc.reg_read(UC_MIPS_REG_S2 if layout.result == 18 else UC_MIPS_REG_A1)
        n = self.native
        n.w32(RAM + ACTOR + layout.start, start)
        n.w32(CPU + 156 + 2 * 4, tick)
        n.w32(CPU + 156 + layout.actor * 4, 0x80000000 | ACTOR)
        n.w32(CPU + 120, 20000)
        n.stop_pc = CODE + layout.stop
        n.uc.reg_write(UC_X86_REG_RCX, CPU)
        n.uc.reg_write(UC_X86_REG_RDX, 0)
        n.uc.reg_write(UC_X86_REG_R8, 0x80000000 | (CODE + layout.first))
        n.uc.reg_write(UC_X86_REG_RSP, STACK + 0xFF008)
        n.uc.emu_start(n.base + 0x135850, RETURN, count=100000)
        assert n.uc.reg_read(UC_X86_REG_R8) & 0x1FFFFF == n.stop_pc
        n.stop_pc = None
        return n.r32(CPU + 156 + layout.result * 4)


def original_code(region, converted):
    words = list(converted)
    if region == SPECIAL_MISSIONS:
        words[6], words[8] = 0x00121040, 0x00021040
    else:
        words[2], words[4], words[15] = 0x3C046666, 0x34846667, 0x00061A43
    return struct.pack(f"<{len(words)}I", *words)


def movie_clocks(game, region, expected):
    if region == SPECIAL_MISSIONS:
        rom = "MGS_SPECIAL_MISSIONS-washed.BIN"
    elif region == "fr":
        rom = "MGS_FR_DISK1-washed.BIN"
    else:
        rom = f"MGS_{'EN' if region == 'uk' else region.upper()}_DISC1-washed.bin"
    disc = m2archive.open_rom(rom, game)
    try:
        entry = next(item for item in disc.walk() if item[0].upper() == "/MGS/STAGE.DIR;1")
        data = disc.read(entry[1], entry[2])
    finally:
        disc.f.close()
    result = []
    offset = 0
    while True:
        offset = data.find(expected, offset)
        if offset < 0:
            break
        assert offset % 4 == 0
        result.append((offset, data))
        offset += len(expected)
    assert len(result) == (1 if region == SPECIAL_MISSIONS else 9), (region, len(result))
    return result


def clocks(region, original, converted, native):
    layout = Layout(region)
    for engine in (None, native):
        before = Clock(original, layout, engine)
        legacy = [before.run(seconds * 50) for seconds in (1, 10, 52, 60, 600, 3600)]
        # The overlay counts 60 Hz units in Special Missions: 50 Hz VBlanks were rescaled by 6/5.
        assert before.run(3000) == (3600 if region == SPECIAL_MISSIONS else 1476)
        after = Clock(converted, layout, engine)
        assert [after.run(seconds * 60) for seconds in (1, 10, 52, 60, 600, 3600)] == legacy
        if region == SPECIAL_MISSIONS:
            expected = lambda elapsed: elapsed
        else:
            expected = lambda elapsed: elapsed * 105 // 256
        for elapsed in (0, 1, 2, 3, 5, 50, 59, 60, 61, 255, 256, 3000, 3600, 60000):
            assert after.run(elapsed) == expected(elapsed)
        assert after.run(60, 0xFFFFFFF0) == expected(60)


def activation(native, region, original_ram, original, converted, rows, plan):
    pc, handler, stage, info = ACTIVATIONS[region]
    assert any(row["table"] == f"mgs_r3000_{region}"
               and int(row["dispatch_pc"], 16) == pc
               and int(row["handler_rva"], 16) == handler for row in rows)
    clock = pc - 0x2D0
    prefix = "en" if region == "uk" else region
    tables = {f"mgs_r3000_{region}", f"mgs_{prefix}_disc1_r3000", f"mgs_{prefix}_disc2_r3000"}
    assert not any(row["table"] in tables
                   and clock <= (int(row["dispatch_pc"], 16) & 0x1FFFFF) < clock + 72
                   for row in rows), "Movie subtitle arithmetic has a native bypass"
    calls = []
    context = {"enabled": True}

    def write_byte(uc, _address, _size, _data):
        assert uc.reg_read(UC_X86_REG_RCX) == CPU
        assert uc.reg_read(UC_X86_REG_RDX) == plan["movie_flag_address"]
        value = uc.reg_read(UC_X86_REG_R8)
        active_pc = native.r32(CPU + 148) & 0x1FFFFFFF
        assert bytes(uc.mem_read(RAM + clock, len(original))) == original
        if active_pc == plan["credits_movie"]:
            assert value in (4, 5)
        else:
            assert active_pc == pc and value == 3 and abs(active_pc - clock) <= 0x1000
        if context["enabled"] and active_pc != plan["credits_movie"]:
            for i in (2, 4, 15):
                uc.mem_write(RAM + clock + i * 4, converted[i * 4:i * 4 + 4])
        calls.append(active_pc)
        # Tail-call the real native bus writer, retaining its original return address.
        uc.reg_write(UC_X86_REG_RCX, MACHINE)
        uc.reg_write(UC_X86_REG_RIP, native.base + 0x10C390)

    hook = native.uc.hook_add(UC_HOOK_CODE, write_byte, begin=RETURN + 80, end=RETURN + 80)
    try:
        for high_resolution, enabled in ((0, True), (1, True), (0, False), (1, False)):
            context["enabled"] = enabled
            native.guest(original_ram, {"clock": 0, "code": [0] * 30})
            native.uc.mem_write(RAM + clock, original)
            native.w32(RAM + pc, 0)
            native.w32(RAM + (stage & 0x1FFFFF), int.from_bytes(b"s04c", "little"))
            native.w32(RAM + (stage & 0x1FFFFF) + 4, 0)
            native.w32(RAM + (info & 0x1FFFFF), 0x80116B68)
            native.uc.mem_write(MACHINE, bytes(152))
            native.uc.mem_write(MACHINE + 137, bytes([high_resolution]))
            native.w32(native.base + 0xAC3CC0, high_resolution)
            native.w64(MACHINE + 40, RAM)
            native.w64(MACHINE + 64, CPU)
            native.w64(CPU + 48, native.base + 0x1357E0)
            native.w64(CPU + 80, RETURN + 80)
            native.w64(SLOTS + (pc // 4) * 8, native.base + handler)
            native.stop_pc = pc + 4
            native.uc.reg_write(UC_X86_REG_RCX, CPU)
            native.uc.reg_write(UC_X86_REG_RDX, 0)
            native.uc.reg_write(UC_X86_REG_R8, 0x80000000 | pc)
            native.uc.reg_write(UC_X86_REG_RSP, STACK + 0xFF008)
            native.uc.emu_start(native.base + 0x135850, RETURN, count=100000)
            assert native.uc.reg_read(UC_X86_REG_R8) & 0x1FFFFF == pc + 4
            assert bytes(native.uc.mem_read(MACHINE + 144, 1)) == b"\x03"
            expected = converted if enabled else original
            assert bytes(native.uc.mem_read(RAM + clock, len(original))) == expected
        assert calls == [pc] * 4
        credits = plan["credits_movie"]
        credit_handlers = {int(row["handler_rva"], 16) for row in rows
                           if row["table"] == f"mgs_r3000_{region}"
                           and int(row["dispatch_pc"], 16) == credits}
        assert len(credit_handlers) == 1
        credit_handler = credit_handlers.pop()
        for high_resolution, ending in ((1, 0), (1, 3), (0, 0)):
            context["enabled"] = True
            native.guest(original_ram, {"clock": 0, "code": [0] * 30})
            native.uc.mem_write(RAM + clock, original)
            native.w32(RAM + credits, 0)
            native.w32(RAM + (stage & 0x1FFFFF), int.from_bytes(b"roll", "little"))
            native.w32(RAM + (stage & 0x1FFFFF) + 4, 0)
            native.uc.mem_write(RAM + (stage & 0x1FFFFF) + 22, bytes([ending]))
            native.uc.mem_write(MACHINE, bytes(152))
            native.uc.mem_write(MACHINE + 137, bytes([high_resolution]))
            native.w64(CPU + 48, native.base + 0x1357E0)
            native.w64(CPU + 56, RETURN + 96)
            native.w64(CPU + 80, RETURN + 80)
            native.w64(SLOTS + (credits // 4) * 8, native.base + credit_handler)
            native.stop_pc = credits + 4
            native.uc.reg_write(UC_X86_REG_RCX, CPU)
            native.uc.reg_write(UC_X86_REG_RDX, 0)
            native.uc.reg_write(UC_X86_REG_R8, 0x80000000 | credits)
            native.uc.reg_write(UC_X86_REG_RSP, STACK + 0xFF008)
            native.uc.emu_start(native.base + 0x135850, RETURN, count=100000)
            expected_flag = (5 if ending == 3 else 4) if high_resolution else 0
            assert bytes(native.uc.mem_read(MACHINE + 144, 1)) == bytes([expected_flag])
            assert bytes(native.uc.mem_read(RAM + clock, len(original))) == original
        assert calls == [pc] * 4 + [credits] * 2
    finally:
        native.uc.hook_del(hook)
        native.stop_pc = None


def special_activation(native, original_ram, overlay, original, converted, rows, plan):
    # VR's only movie actor: 0xDAF94 sets the movie flag, 0xDB920 clears it; there are no credits.
    pc, clear, clock = 0xDAF94, 0xDB920, 0xDB6C4
    handlers = {int(row["dispatch_pc"], 16): int(row["handler_rva"], 16) for row in rows
                if row["table"] == f"mgs_r3000_{SPECIAL_MISSIONS}" and int(row["dispatch_pc"], 16) in (pc, clear)}
    assert handlers == {pc: 0x13AE60, clear: 0x13AEE0}
    assert plan["credits_movie"] == 0
    tables = {f"mgs_r3000_{SPECIAL_MISSIONS}", "mgs_sm_r3000"}
    assert not any(row["table"] in tables
                   and clock <= (int(row["dispatch_pc"], 16) & 0x1FFFFF) < clock + len(original)
                   for row in rows), "Movie subtitle arithmetic has a native bypass"
    offset, data = overlay
    base = 0xDA000
    image = data[offset - (clock - base):offset + 0x2000]
    calls = []
    context = {"enabled": True}

    def write_byte(uc, _address, _size, _data):
        assert uc.reg_read(UC_X86_REG_RCX) == CPU
        assert uc.reg_read(UC_X86_REG_RDX) == plan["movie_flag_address"]
        value = uc.reg_read(UC_X86_REG_R8) & 0xFF
        active_pc = native.r32(CPU + 148) & 0x1FFFFFFF
        assert bytes(uc.mem_read(RAM + clock, len(original))) == original
        calls.append((active_pc, value))
        # Mirror mgs1.cpp: convert on nonzero writes from anything but the credits movie.
        if context["enabled"] and value and active_pc != plan["credits_movie"]:
            uc.mem_write(RAM + clock, converted)
        uc.reg_write(UC_X86_REG_RCX, MACHINE)
        uc.reg_write(UC_X86_REG_RIP, native.base + 0x10C390)

    hook = native.uc.hook_add(UC_HOOK_CODE, write_byte, begin=RETURN + 80, end=RETURN + 80)
    try:
        # Activation writes 1 on stage "movie"; the clear handler writes 0 when a0 = 0x28.
        for high_resolution, enabled, stage in ((0, True, b"movie\0"), (1, True, b"movie\0"),
                                                (0, False, b"movie\0"), (1, True, b"s00a\0\0")):
            for at, a0 in ((pc, 0), (clear, 0x28), (clear, 0)):
                context["enabled"] = enabled
                calls.clear()
                native.guest(original_ram, {"clock": 0, "code": [0] * 30})
                native.uc.mem_write(RAM + base, image)
                native.uc.mem_write(RAM + 0xB5E00, stage.ljust(8, b"\0"))
                assert bytes(native.uc.mem_read(RAM + clock, len(original))) == original
                native.uc.mem_write(MACHINE, bytes(152))
                native.uc.mem_write(MACHINE + 137, bytes([high_resolution]))
                native.w32(native.base + 0xAC3CC0, high_resolution)
                native.w64(MACHINE + 40, RAM)
                native.w64(MACHINE + 64, CPU)
                native.w64(CPU + 48, native.base + 0x1357E0)
                native.w64(CPU + 56, RETURN + 96)
                native.w64(CPU + 80, RETURN + 80)
                native.w32(CPU + 156 + 4 * 4, a0)
                native.w64(SLOTS + (at // 4) * 8, native.base + handlers[at])
                native.stop_pc = at + 4
                native.uc.reg_write(UC_X86_REG_RCX, CPU)
                native.uc.reg_write(UC_X86_REG_RDX, 0)
                native.uc.reg_write(UC_X86_REG_R8, 0x80000000 | at)
                native.uc.reg_write(UC_X86_REG_RSP, STACK + 0xFF008)
                native.uc.emu_start(native.base + 0x135850, RETURN, count=100000)
                assert native.uc.reg_read(UC_X86_REG_R8) & 0x1FFFFF == at + 4
                movie = stage.startswith(b"movie")
                if at == pc and movie:
                    assert calls == [(pc, 1)]
                    assert bytes(native.uc.mem_read(MACHINE + 144, 1)) == b"\x01"
                elif at == clear and movie and a0 == 0x28:
                    assert calls == [(clear, 0)]
                    assert bytes(native.uc.mem_read(MACHINE + 144, 1)) == b"\x00"
                else:
                    assert calls == []
                converts = enabled and at == pc and movie
                assert bytes(native.uc.mem_read(RAM + clock, len(original))) == (
                    converted if converts else original)
    finally:
        native.uc.hook_del(hook)
        native.stop_pc = None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--ram-directory", type=Path, required=True)
    parser.add_argument("--plans", type=Path, required=True)
    args = parser.parse_args()
    plans = {p["region"]: p for p in json.loads(args.plans.read_text())}
    assert set(plans) == {"uk", "de", "fr", "it", "es", SPECIAL_MISSIONS}
    native = Native(args.exe)

    def read_byte():
        address = native.uc.reg_read(UC_X86_REG_RDX)
        if address == 0x1F802081:
            return bytes(native.uc.mem_read(MACHINE + 137, 1))[0]
        return bytes(native.uc.mem_read(RAM + (address & 0x1FFFFF), 1))[0]

    native.stub(RETURN + 96, read_byte, absolute=True)
    signature = bytes.fromhex(
        "40 57 48 83 EC 20 8D 82 00 00 80 E0 41 8B F8 4C 8B C9 3D FF 03 00 00 77 14 48 8B 41 30")
    assert bytes(native.uc.mem_read(native.base + 0x10C390, len(signature))) == signature
    assert args.exe.read_bytes().count(signature) == 1
    catalogue = Path(__file__).resolve().parents[2] / "docs" / "MGS1-native-accelerators.csv"
    with catalogue.open(newline="") as file:
        rows = list(csv.DictReader(file))
    for region, plan in plans.items():
        words = plan["movie_clock_code"]
        converted = struct.pack(f"<{len(words)}I", *words)
        original = original_code(region, words)
        overlays = movie_clocks(args.exe.parent, region, original)
        for offset, data in overlays:
            clocks(region, data[offset:offset + len(original)], converted, native)
        ram = (args.ram_directory / f"mgs_r3000_{region}.bin").read_bytes()
        if region == SPECIAL_MISSIONS:
            special_activation(native, ram, overlays[0], original, converted, rows, plan)
            print(f"{region}: the movie overlay, both interpreters, 60/50-Hz parity, counter rollover, "
                  "native activation/clear and PC ownership passed.")
            continue
        activation(native, region, ram, original, converted, rows, plan)
        print(f"{region}: nine original movie overlays, both interpreters, 60/50-Hz parity, "
              "counter rollover, native activation/PC ownership, HD/SD gating and credits passed.")


if __name__ == "__main__":
    main()

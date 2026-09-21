"""Run the original PAL stream clock and actor with deterministic external I/O."""

import argparse
import csv
from functools import cache
import json
from pathlib import Path
import struct

from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS32, UC_MODE_LITTLE_ENDIAN, UC_HOOK_CODE
from unicorn.mips_const import (
    UC_MIPS_REG_A0, UC_MIPS_REG_A1, UC_MIPS_REG_V0, UC_MIPS_REG_RA,
    UC_MIPS_REG_SP, UC_MIPS_REG_PC,
    UC_MIPS_REG_S0, UC_MIPS_REG_S1, UC_MIPS_REG_S2,
)
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_RSP

from test_native import Native, CPU, RAM, SLOTS, STACK

ACTORS = {"uk": 0x7A6B8, "de": 0x7AB84, "fr": 0x7AC30, "it": 0x7AB14, "es": 0x7ABEC, "vr_eu": 0x7A7C8}
SPECIAL_MISSIONS = {"vr_eu"}
ACTOR, HEADER, DATA, RETURN = 0x801C0000, 0x801C0400, 0x80180004, 0x801D0000
PACKETS, RECORD_SIZE = 512, 16


def word(data, at):
    return struct.unpack_from("<I", data, at)[0]


def shift(region):
    # Special Missions schedules one extra word before the actor's later calls.
    return 4 if region in SPECIAL_MISSIONS else 0


def functions(ram, region):
    actor, extra = ACTORS[region], shift(region)
    result = {}
    for name, offset in {
        "stream_tick": 0x14, "stream_data": 0x30, "demo_create": 0x44 + extra,
        "stream_clear": 0x50 + extra, "actor_destroy": 0x60 + extra, "stream_end": 0xD0 + extra,
        "demo_frame": 0x110 + extra, "stream_stop": 0x124 + extra,
    }.items():
        instruction = word(ram, actor + offset)
        assert instruction >> 26 == 3, (name, hex(actor + offset))
        result[name] = 0x80000000 | ((instruction & 0x3FFFFFF) << 2)
    tick = result["stream_tick"] & 0x1FFFFF
    # The second call in FS_StreamGetTick reads the actual streamed-audio counter.
    calls = [word(ram, at) for at in range(tick, tick + 0xC8, 4) if word(ram, at) >> 26 == 3]
    assert len(calls) == 2
    result["mts_tick"] = 0x80000000 | ((calls[0] & 0x3FFFFFF) << 2)
    result["sound_tick"] = 0x80000000 | ((calls[1] & 0x3FFFFFF) << 2)
    return result


def stream_globals(ram, get_data, region):
    result = {}
    # (LUI, LW) offsets of each FS_StreamGetData global.
    pairs = ({"stop": (0, 4), "top": (0x10, 0x2C), "bottom": (0x30, 0x34), "heap": (0x44, 0x4C), "size": (0x48, 0x50)}
             if region in SPECIAL_MISSIONS else
             {"stop": (0, 4), "top": (0x2C, 0x30), "bottom": (0x34, 0x38), "heap": (0x4C, 0x50), "size": (0x54, 0x58)})
    for name, (lui, lw) in pairs.items():
        high, low = (word(ram, (get_data & 0x1FFFFF) + offset) for offset in (lui, lw))
        assert high >> 26 == 15 and low >> 26 == 35 and (high >> 16) & 31 == (low >> 21) & 31
        result[name] = ((high & 65535) << 16) + struct.unpack("<h", struct.pack("<H", low & 65535))[0]
    return result


@cache
def helper_accelerators(region, start, end):
    prefix = "en" if region == "uk" else region
    tables = ({f"mgs_r3000_{region}", "mgs_sm_r3000"} if region in SPECIAL_MISSIONS else
              {f"mgs_r3000_{region}", f"mgs_{prefix}_disc1_r3000", f"mgs_{prefix}_disc2_r3000"})
    catalogue = Path(__file__).resolve().parents[2] / "docs" / "MGS1-native-accelerators.csv"
    handlers = {}
    with catalogue.open(newline="") as file:
        for row in csv.DictReader(file):
            pc = int(row["dispatch_pc"], 16) & 0x1FFFFF
            if row["table"] in tables and start <= pc < end:
                handler = int(row["handler_rva"], 16)
                assert pc not in handlers or handlers[pc] == handler, "Ambiguous record helper intervention"
                handlers[pc] = handler
    # Special Missions interprets FS_StreamGetData without native record scanners.
    expected = 0 if region in SPECIAL_MISSIONS else 4
    assert len(handlers) == expected, "Unexpected native record scanning blocks"
    return handlers


class NativeGuest:
    """Use the actual executable's R3000 interpreter, sharing only external I/O."""

    def __init__(self, native, ram, region, functions):
        self.native = native
        native.guest(ram, {"clock": 0, "code": list(struct.unpack_from("<30I", ram))})
        native.guest_hook = self.external
        start = functions["stream_data"] & 0x1FFFFF
        end = (functions["stream_clear"] & 0x1FFFFF) + 0x14
        for pc, handler in helper_accelerators(region, start, end).items():
            native.w64(SLOTS + (pc // 4) * 8, native.base + handler)
        self.actions = {}
        self.registers = {
            UC_MIPS_REG_A0: 4, UC_MIPS_REG_A1: 5, UC_MIPS_REG_V0: 2,
            UC_MIPS_REG_RA: 31, UC_MIPS_REG_SP: 29,
            UC_MIPS_REG_S0: 16, UC_MIPS_REG_S1: 17, UC_MIPS_REG_S2: 18,
        }

    def mem_write(self, address, data):
        self.native.uc.mem_write(RAM + (address & 0x1FFFFF), data)

    def mem_read(self, address, size):
        return self.native.uc.mem_read(RAM + (address & 0x1FFFFF), size)

    def reg_read(self, register):
        if register == UC_MIPS_REG_PC:
            return self.native.uc.reg_read(UC_X86_REG_R8)
        return self.native.r32(CPU + 156 + self.registers[register] * 4)

    def reg_write(self, register, value):
        self.native.w32(CPU + 156 + self.registers[register] * 4, value)

    def hook_add(self, kind, callback, data, begin, end):
        assert kind == UC_HOOK_CODE and begin == end
        self.actions[begin & 0x1FFFFF] = (callback, data)

    def external(self, address):
        address &= 0x1FFFFF
        if address in self.actions:
            callback, data = self.actions[address]
            callback(self, address, 4, data)

    def emu_start(self, begin, end, count):
        native = self.native
        native.stop_pc = end & 0x1FFFFF
        native.w32(CPU + 120, 20000)
        native.uc.reg_write(UC_X86_REG_RCX, CPU)
        native.uc.reg_write(UC_X86_REG_RDX, 0)
        native.uc.reg_write(UC_X86_REG_R8, begin)
        native.uc.reg_write(UC_X86_REG_RSP, STACK + 0xFF008)
        native.uc.emu_start(native.base + 0x135850, 0, count=count * 100)


class Stream:
    def __init__(self, ram, region, plan=None, native=None):
        self.functions = functions(ram, region)
        if native is None:
            self.uc = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
            self.uc.mem_map(0, 0x200000)
        else:
            self.uc = NativeGuest(native, ram, region, self.functions)
        self.uc.mem_write(0, ram)
        self.actor_pc = 0x80000000 | ACTORS[region]
        if plan is not None:
            assert plan["stream_actor"] == ACTORS[region]
            assert plan["stream_tick"] == (self.functions["stream_tick"] & 0x1FFFFF)
            code = plan["stream_code"]
            assert len(code) == 25
            self.w32(ACTORS[region] + 0xB0 + shift(region), 0x14400024)
            self.uc.mem_write(ACTORS[region] + 0xE8 + shift(region), struct.pack(f"<{len(code)}I", *code))
            code = plan["stream_tick_code"]
            assert len(code) == (49 if region in SPECIAL_MISSIONS else 51)
            self.uc.mem_write(plan["stream_tick"], struct.pack(f"<{len(code)}I", *code))
        self.tick = self.sound = 0
        self.globals = stream_globals(ram, self.functions["stream_data"], region)
        self.w32(self.globals["stop"], 0)
        self.w32(self.globals["top"], DATA - 4)
        self.w32(self.globals["heap"], DATA - 4)
        self.w32(self.globals["size"], (PACKETS + 1) * RECORD_SIZE)
        self.uc.mem_write((DATA - 4) & 0x1FFFFF, b"".join(
            struct.pack("<4I", (RECORD_SIZE << 8) | 5, frame, 0, 0) for frame in range(PACKETS)))
        self.available = PACKETS - 1
        self.next = 0
        self.empty = self.destroyed = self.stopped = 0
        self.drawn = []
        self.success = 1
        self.end = 0
        self.w32(ACTOR + 0x24, 1)
        self.w32(ACTOR + 0x2C, 0)
        self.w32(ACTOR + 0x30, HEADER)
        self.w32(HEADER + 8, 10000)
        # FS_StreamSoundMode initializes next_time=1. Infer the verified SW target.
        tick_pc = self.functions["stream_tick"] & 0x1FFFFF
        stores = [word(ram, at) for at in range(tick_pc, tick_pc + 0xC8, 4)
                  if word(ram, at) >> 16 in (0xAC22, 0xAE22)]
        assert len(stores) == 1
        self.next_time = stores[0] & 65535
        if self.next_time & 0x8000:
            self.next_time -= 0x10000
        self.next_time = (0x800A0000 + self.next_time) & 0xFFFFFFFF
        self.w32(self.next_time, 1)
        for name in self.functions:
            if name not in ("stream_tick", "stream_data", "stream_clear"):
                address = self.functions[name]
                self.uc.mem_write(address & 0x1FFFFF, bytes.fromhex("0800e00300000000"))
                self.uc.hook_add(UC_HOOK_CODE, self.external, name, begin=address, end=address)
        # Native scanning blocks can return directly to the actor, bypassing GetData's JR.
        for offset in (0x38, 0xC4 + shift(region)):
            address = self.actor_pc + offset
            self.uc.hook_add(UC_HOOK_CODE, self.observed_data, None, begin=address, end=address)

    @property
    def available(self):
        return (self.r32(self.globals["bottom"]) - (DATA - 4)) // RECORD_SIZE - 1

    @available.setter
    def available(self, frame):
        assert -1 <= frame < PACKETS
        self.w32(self.globals["bottom"], DATA - 4 + (frame + 1) * RECORD_SIZE)

    @property
    def next(self):
        for frame in range(self.available + 1):
            if self.r32(DATA - 4 + frame * RECORD_SIZE) & 255:
                return frame
        return self.available + 1

    @next.setter
    def next(self, frame):
        for index in range(PACKETS):
            self.w32(DATA - 4 + index * RECORD_SIZE, (RECORD_SIZE << 8) | (5 if index >= frame else 0))

    def observed_data(self, uc, _address, _size, _data):
        assert uc.reg_read(UC_MIPS_REG_A0) == 5
        pointer = uc.reg_read(UC_MIPS_REG_V0)
        if pointer:
            assert self.r32(pointer - 4) & 255 == 0x85
        else:
            self.empty += 1

    def w32(self, at, value):
        self.uc.mem_write(at & 0x1FFFFF, struct.pack("<I", value & 0xFFFFFFFF))

    def r32(self, at):
        return struct.unpack("<I", self.uc.mem_read(at & 0x1FFFFF, 4))[0]

    def external(self, uc, _address, _size, name):
        value = 0
        if name == "mts_tick":
            value = self.tick
        elif name == "sound_tick":
            value = self.sound
        elif name == "demo_frame":
            assert uc.reg_read(UC_MIPS_REG_A0) == ACTOR
            pointer = uc.reg_read(UC_MIPS_REG_A1)
            assert self.r32(pointer) & 255 == 0x85
            self.drawn.append((self.tick, self.r32(pointer + 4), self.r32(ACTOR + 0x2C)))
            value = self.success
        elif name == "demo_create":
            assert uc.reg_read(UC_MIPS_REG_A0) == ACTOR
            assert uc.reg_read(UC_MIPS_REG_A1) == DATA - 4
            value = self.success
        elif name == "stream_end":
            value = self.end
        elif name == "stream_stop":
            self.stopped += 1
        elif name == "actor_destroy":
            assert uc.reg_read(UC_MIPS_REG_A0) == ACTOR
            self.destroyed += 1
        else:
            raise AssertionError(name)
        uc.reg_write(UC_MIPS_REG_V0, value & 0xFFFFFFFF)

    def call(self, address, argument=ACTOR):
        self.uc.reg_write(UC_MIPS_REG_A0, argument)
        self.uc.reg_write(UC_MIPS_REG_SP, 0x801EFF00)
        self.uc.reg_write(UC_MIPS_REG_RA, RETURN)
        saved = (UC_MIPS_REG_S0, UC_MIPS_REG_S1, UC_MIPS_REG_S2)
        for i, register in enumerate(saved):
            self.uc.reg_write(register, 0x12345000 + i)
        self.uc.emu_start(address, RETURN, count=20000)
        assert self.uc.reg_read(UC_MIPS_REG_PC) == RETURN
        assert self.uc.reg_read(UC_MIPS_REG_SP) == 0x801EFF00
        for i, register in enumerate(saved):
            assert self.uc.reg_read(register) == 0x12345000 + i
        value = self.uc.reg_read(UC_MIPS_REG_V0)
        return value if value < 0x80000000 else value - 0x100000000

    def run(self):
        self.call(self.actor_pc)


def progression(ram, region, plan, hz, buffered, native=None):
    stream = Stream(ram, region, plan, native)
    for tick in range(2, hz * 10 + 1, 2):
        stream.tick = tick
        # Controlled input driving the original PAL audio conversion at 50 ticks/s.
        stream.sound = tick * 3150 // (32 * hz)
        if buffered:
            stream.available = 34 + ((tick - 1) // hz) * 25
        stream.run()
    ahead = max((frame - target for _, frame, target in stream.drawn), default=0)
    return stream, ahead


def clock_paths(ram, region, plan, native):
    stream = Stream(ram, region, plan, native)
    clock = stream.functions["stream_tick"]
    stream.w32(stream.next_time, 0)
    stream.w32(stream.next_time - 4, 1000)
    for elapsed in range(601):
        stream.tick = 1000 + elapsed
        assert stream.call(clock) == elapsed * 5 // 6
    for counter in (0, 1, 63, 105, 1000, 12345):
        stream.w32(stream.next_time, 1)
        stream.tick, stream.sound = 2000, counter
        expected = counter * 320 // 630 + 1
        assert stream.call(clock) == expected
        assert stream.r32(stream.next_time - 4) == 2000
        assert stream.r32(stream.next_time) == expected
        stream.sound = -1
        for elapsed in (0, 1, 2, 5, 6, 60, 601):
            stream.tick = 2000 + elapsed
            assert stream.call(clock) == expected + elapsed * 5 // 6
    stream.w32(stream.next_time - 4, -1)
    stream.w32(stream.next_time, 1)
    assert stream.call(clock) == -1
    stream.w32(stream.next_time, 0)
    stream.w32(stream.next_time - 4, 0xFFFFFFFE)
    stream.tick = 1
    assert stream.call(clock) == 2


def actor_paths(ram, region, plan, native):
    for success in (0, 1):
        stream = Stream(ram, region, plan, native)
        stream.w32(ACTOR + 0x2C, -1)
        stream.success = success
        stream.run()
        assert stream.next == 1 and not stream.drawn
        assert stream.r32(ACTOR + 0x2C) == 0
        assert stream.destroyed == 1 - success and not stream.stopped
    stream = Stream(ram, region, plan, native)
    stream.next = 100
    stream.run()
    assert stream.next == 100 and not stream.drawn and not stream.destroyed
    stream.next = 0
    stream.sound = 20  # Target frame 5: discard only the late records.
    stream.run()
    assert stream.drawn == [(0, 5, 5)] and stream.next == 6
    stream.run()
    assert len(stream.drawn) == 1 and stream.next == 6
    for end in (0, 1):
        stream = Stream(ram, region, plan, native)
        stream.available = -1
        stream.end = end
        stream.run()
        assert not stream.drawn and stream.destroyed == end and not stream.stopped
    stream = Stream(ram, region, plan, native)
    stream.w32(HEADER + 8, -1)
    stream.run()
    assert stream.destroyed == 1 and not stream.stopped and not stream.drawn
    stream = Stream(ram, region, plan, native)
    stream.success = 0
    stream.run()
    assert stream.destroyed == 1 and stream.stopped == 1 and stream.next == 0
    stream = Stream(ram, region, plan, native)
    stream.sound, stream.available = 20, 3
    stream.run()
    assert not stream.drawn and not stream.destroyed and stream.next == 4
    stream.available = 5
    stream.run()
    assert stream.drawn == [(0, 5, 5)] and stream.next == 6


def ownership_paths(ram, region, plan, native):
    stream = Stream(ram, region, plan, native)
    stream.next = 100
    tag = DATA - 4 + 100 * RECORD_SIZE
    for _ in range(3):
        stream.run()
        assert stream.r32(tag) == (RECORD_SIZE << 8) | 5, "Future packet remains leased or its size changed"
        assert stream.next == 100 and not stream.drawn
    stream.sound = 394
    stream.run()
    assert stream.drawn == [(0, 100, 100)] and stream.next == 101
    assert stream.r32(tag) == RECORD_SIZE << 8
    stream = Stream(ram, region, plan, native)
    stream.available = 7
    stream.w32(ACTOR + 0x24, 0)
    stream.w32(ACTOR + 0x2C, -1)
    stream.w32(stream.next_time - 4, -1)
    stream.sound = -1
    for tick in range(0, 60, 2):
        stream.tick = tick
        stream.run()
    assert stream.next == 2 and stream.drawn[-1][1] == 1
    assert all(stream.r32(DATA - 4 + i * RECORD_SIZE) & 255 != 0x85 for i in range(8))
    stream.sound = 0
    stream.run()
    assert stream.drawn[-1][1] == 2 and stream.next == 3
    stream = Stream(ram, region, plan, native)
    stream.next, stream.available = 1, 1
    wrap = DATA - 4 + (PACKETS - 1) * RECORD_SIZE
    stream.w32(wrap, 0xFF)
    stream.w32(stream.globals["top"], wrap)
    stream.run()
    assert not stream.drawn and stream.r32(DATA - 4 + RECORD_SIZE) == (RECORD_SIZE << 8) | 5
    stream.sound = 4
    stream.run()
    assert stream.drawn == [(0, 1, 1)] and stream.next == 2
    assert stream.r32(wrap) == 0xFF


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--ram-directory", required=True, type=Path)
    parser.add_argument("--plans", type=Path)
    parser.add_argument("--exe", type=Path, help="Also test with the actual native R3000 interpreter")
    args = parser.parse_args()
    plans = {p["region"]: p for p in json.loads(args.plans.read_text())} if args.plans else {}
    if args.plans:
        assert set(plans) == set(ACTORS), "Expected every PAL cutscene plan"
        assert all({"stream_actor", "stream_code", "stream_tick", "stream_tick_code"} <= p.keys()
                   for p in plans.values()), "Missing cutscene edits in test plans"
    else:
        print("Baseline reproduction only; use --plans to validate the correction.")
    engines = [("MIPS", None)]
    if args.exe:
        engines.append(("native R3000", Native(args.exe)))
    for label, native in engines:
        for region in ACTORS:
            reads = native.guest_reads if native is not None else 0
            ram = (args.ram_directory / f"mgs_r3000_{region}.bin").read_bytes()
            baseline, ahead = progression(ram, region, None, 50, True, native)
            current, current_ahead = progression(ram, region, None, 60, True, native)
            print(f"{region} ({label}): PAL50 draws={len(baseline.drawn)}, lead={ahead}, empty={baseline.empty}; "
                  f"current PAL60 draws={len(current.drawn)}, lead={current_ahead}, empty={current.empty}")
            assert ahead <= 1 and not baseline.empty
            assert current_ahead >= 10 and current.empty
            plan = plans.get(region)
            if plan is not None:
                ownership_paths(ram, region, plan, native)
                fixed, fixed_ahead = progression(ram, region, plan, 60, True, native)
                assert not fixed_ahead and not fixed.empty
                assert fixed.drawn[-1][1:] == (249, 249)
                assert len(fixed.drawn) >= 245
                assert not fixed.stopped and not fixed.destroyed
                gap = max(b[0] - a[0] for a, b in zip(fixed.drawn, fixed.drawn[1:]))
                old_gap = max(b[0] - a[0] for a, b in zip(current.drawn, current.drawn[1:]))
                assert gap <= 4 and old_gap >= 12
                clock_paths(ram, region, plan, native)
                actor_paths(ram, region, plan, native)
                print(f"{region} ({label}): fixed PAL60 draws={len(fixed.drawn)}, lead={fixed_ahead}, empty={fixed.empty}; "
                      f"max picture gap {old_gap * 1000 / 60:.0f} -> {gap * 1000 / 60:.1f} ms; "
                      "startup, record leases/wrap, and pre-audio/audio/end-of-audio clocks passed")
            if native is not None and region not in SPECIAL_MISSIONS:
                assert native.guest_reads > reads, "Native record scanning blocks did not execute"
                print(f"{region}: registered native scanners executed {native.guest_reads - reads} record reads")


if __name__ == "__main__":
    main()

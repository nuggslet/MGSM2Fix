"""Execute original x64 pacing, RTC, SPU and R3000 clock code with isolated I/O."""

import argparse
import csv
import json
from pathlib import Path
import struct

from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_RAX, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8,
    UC_X86_REG_RSP, UC_X86_REG_RIP,
)

TASK, CONSOLE, ARCH, COUNTER = 0x10001000, 0x10002000, 0x10003000, 0x10004000
RTC, GPU, INTC, SPU = 0x10005000, 0x10006000, 0x10007000, 0x10008000
CPU, RAM, SLOTS, STACK, RETURN = 0x10010000, 0x10400000, 0x10800000, 0x11000000, 0x100F0000


class Native:
    def __init__(self, path: Path):
        image = path.read_bytes()
        pe = struct.unpack_from("<I", image, 0x3C)[0]
        assert image[pe:pe + 4] == b"PE\0\0"
        assert struct.unpack_from("<H", image, pe + 4)[0] == 0x8664
        count, optional_size = struct.unpack_from("<H", image, pe + 6)[0], struct.unpack_from("<H", image, pe + 20)[0]
        optional = pe + 24
        self.base = struct.unpack_from("<Q", image, optional + 24)[0]
        image_size, header_size = struct.unpack_from("<II", image, optional + 56)
        self.uc = Uc(UC_ARCH_X86, UC_MODE_64)
        self.uc.mem_map(self.base, (image_size + 4095) & ~4095)
        self.uc.mem_write(self.base, image[:header_size])
        for i in range(count):
            at = optional + optional_size + i * 40
            _, rva, size, offset = struct.unpack_from("<4I", image, at + 8)
            if size:
                self.uc.mem_write(self.base + rva, image[offset:offset + size])
        self.uc.mem_map(0x10000000, 0x1000000)
        self.uc.mem_map(STACK, 0x100000)
        self.frames = self.callbacks = self.gpu_frames = 0
        self.guest_reads = 0
        self.stop_pc = None
        self.guest_hook = None

        signature = bytes.fromhex("48 89 5c 24 20 55 56 57 41 54 41 55 41 56 41 57 48 81 ec 40 01 00 00")
        assert bytes(self.uc.mem_read(self.base + 0x2D3E0, len(signature))) == signature
        assert image.count(signature) == 1, "Console initialization signature is not unique"
        self.stub(0x2D2A0, lambda: 0)  # Emulator query/device I/O.
        self.stub(0x2DBB0, self.frame)
        self.stub(0x2D990, lambda: 0)  # Input/screen maintenance during restart.
        self.stub(0x1AA60, lambda: 0)
        self.stub(0xE4A0, lambda: 0)  # Squirrel event dispatch.
        self.stub(0x10B3D0, self.cpu_command)
        self.stub(0x103290, self.gpu_frame)
        self.stub(0x717130, self.memset)
        self.stub(RETURN + 16, self.frame, absolute=True)
        self.stub(RETURN + 32, lambda: 0, absolute=True)
        self.stub(RETURN + 48, self.callback, absolute=True)
        self.stub(RETURN + 64, self.read_guest, absolute=True)
        self.uc.hook_add(UC_HOOK_CODE, self.step, begin=self.base + 0x135850, end=self.base + 0x135850)

    def w32(self, at, value):
        self.uc.mem_write(at, struct.pack("<I", value & 0xFFFFFFFF))

    def w64(self, at, value):
        self.uc.mem_write(at, struct.pack("<Q", value))

    def r32(self, at):
        return struct.unpack("<I", self.uc.mem_read(at, 4))[0]

    def stub(self, offset, action, absolute=False):
        address = offset if absolute else self.base + offset

        def intercept(uc, _address, _size, _data):
            result = action()
            stack = uc.reg_read(UC_X86_REG_RSP)
            target = struct.unpack("<Q", uc.mem_read(stack, 8))[0]
            uc.reg_write(UC_X86_REG_RAX, result or 0)
            uc.reg_write(UC_X86_REG_RSP, stack + 8)
            uc.reg_write(UC_X86_REG_RIP, target)

        self.uc.hook_add(UC_HOOK_CODE, intercept, begin=address, end=address)

    def frame(self):
        self.frames += 1
        return 0

    def callback(self):
        self.callbacks += 1
        return 1

    def gpu_frame(self):
        self.gpu_frames += 1
        return 0

    def read_guest(self):
        self.guest_reads += 1
        address = self.uc.reg_read(UC_X86_REG_RDX) & 0x1FFFFF
        assert address <= 0x1FFFFC
        return self.r32(RAM + address)

    def cpu_command(self):
        if self.uc.reg_read(UC_X86_REG_RDX) == 7:
            self.w64(self.uc.reg_read(UC_X86_REG_R8), 0)
        return 0

    def memset(self):
        target = self.uc.reg_read(UC_X86_REG_RCX)
        size = self.uc.reg_read(UC_X86_REG_R8)
        self.uc.mem_write(target, bytes([self.uc.reg_read(UC_X86_REG_RDX) & 255]) * size)
        return target

    def call(self, offset, a1=0, a2=0, a3=0):
        self.uc.reg_write(UC_X86_REG_RCX, a1)
        self.uc.reg_write(UC_X86_REG_RDX, a2)
        self.uc.reg_write(UC_X86_REG_R8, a3)
        self.uc.reg_write(UC_X86_REG_RSP, STACK + 0xFF008)
        self.w64(STACK + 0xFF008, RETURN)
        self.uc.emu_start(self.base + offset, RETURN, count=500000)
        assert self.uc.reg_read(UC_X86_REG_RIP) == RETURN, f"Native call {offset:x} did not return"

    def pacing(self, pal, restart=False):
        self.frames = 0
        self.uc.mem_write(TASK, bytes(0x600))
        self.uc.mem_write(CONSOLE, bytes(0x100))
        self.w64(TASK + 432, CONSOLE)
        self.w64(TASK + 344, COUNTER)
        self.w64(CONSOLE + 8, ARCH)
        self.w64(CONSOLE + 16, CONSOLE + 0x100)
        self.uc.mem_write(CONSOLE + 232, bytes([pal]))
        self.w32(ARCH, 1)
        self.w64(ARCH + 72, RETURN + 32)
        self.w64(ARCH + 80, RETURN + 16)
        for tick in range(600):
            self.w32(COUNTER, tick)
            self.call(0x16480 if restart else 0x1D270, TASK, 1, 0)
        assert self.r32(self.base + 0x1BCA400) == (50 if pal else 60)
        assert self.r32(self.base + 0x1BCA404) == 1
        return self.frames

    def rtc(self, step, frames):
        self.callbacks = self.gpu_frames = 0
        self.uc.mem_write(RTC, bytes(0x280))
        self.w64(RTC + 24, CPU)
        self.w64(RTC + 32, GPU)
        self.w64(RTC + 40, INTC)
        self.uc.mem_write(RTC + 432, struct.pack("<16H", *([16] * 16)))
        self.uc.mem_write(RTC + 464, struct.pack("<4H", 16, 16, 0, 16))
        self.w32(RTC + 48, 2)
        self.w64(RTC + 56, RETURN + 48)
        self.w32(RTC + 472, 13333333)  # 75-Hz CD-style timer.
        self.w32(RTC + 536, 13333333)
        self.w32(RTC + 632, step)
        for _ in range(frames):
            self.call(0x125840, RTC)
        assert self.gpu_frames == frames
        assert int.from_bytes(self.uc.mem_read(RTC + 0x260, 2), "little") == (263 * frames) % 65536
        assert self.r32(INTC + 16) & 1
        assert self.r32(RTC + 536) == 13333333 - step * 263 * frames + self.callbacks * 13333333
        return self.callbacks

    def audio(self, denominator, frames):
        self.uc.mem_write(SPU, bytes(0x9E8))
        self.w64(SPU + 16, RTC)
        self.w64(SPU + 40, 0x10009000)
        self.w64(0x10009000, 0x10009100)
        self.w64(0x10009108, 0x10009200)
        self.w32(0x10009218, 882)
        self.w64(SPU + 56, 0x1000A000)
        self.w32(SPU + 100, 1)
        self.w32(SPU + 108, denominator)
        self.w32(RTC + 48, 2)
        total = 0
        for _ in range(frames):
            self.call(0x12FF60, SPU)
            total += self.r32(SPU + 112)
        return total

    def step(self, uc, _address, _size, _data):
        if self.stop_pc is not None and (uc.reg_read(UC_X86_REG_R8) & 0x1FFFFF) == self.stop_pc:
            uc.emu_stop()
        elif self.guest_hook is not None:
            self.guest_hook(uc.reg_read(UC_X86_REG_R8))

    def guest(self, original, plan):
        self.uc.mem_write(RAM, original)
        self.uc.mem_write(RAM + plan["clock"], struct.pack("<30I", *plan["code"]))
        fetch, step = self.base + 0x135790, self.base + 0x135850
        self.uc.mem_write(CPU, bytes(0x10000))
        self.w64(CPU + 112, step)
        self.w64(CPU + 72, RETURN + 64)
        self.w32(CPU + 120, 20000)
        self.w64(CPU + 304, RAM)
        for page in range(4):
            for kind in (0, 1024, 2048):
                self.w64(CPU + 312 + (kind + page) * 8, RAM + page * 0x80000)
            self.w64(CPU + 312 + (3072 + page) * 8, SLOTS + page * 0x100000)
        self.uc.mem_write(SLOTS, struct.pack("<Q", fetch) * (0x200000 // 4))

    def clock(self, plan, total, tick, elapsed, paused=False):
        gp = plan["gp"] & 0x1FFFFF
        self.w32(RAM + gp + plan["total"], total)
        self.w32(RAM + gp + 0x50, tick)
        self.w32(RAM + gp + plan["passage"], elapsed)
        self.w32(CPU + 156 + 28 * 4, plan["gp"])
        self.w32(CPU + 156 + 2 * 4, 2 if paused else 0)
        self.stop_pc = plan["clock"] + 120
        self.uc.reg_write(UC_X86_REG_RCX, CPU)
        self.uc.reg_write(UC_X86_REG_RDX, 0)
        self.uc.reg_write(UC_X86_REG_R8, 0x80000000 | (plan["clock"] - 4))
        self.uc.reg_write(UC_X86_REG_RSP, STACK + 0xFF008)
        self.uc.emu_start(self.base + 0x135850, RETURN, count=500000)
        assert (self.uc.reg_read(UC_X86_REG_R8) & 0x1FFFFF) == self.stop_pc
        self.stop_pc = None
        return (
            self.r32(RAM + gp + plan["total"]),
            struct.unpack("<H", self.uc.mem_read(RAM + plan["hours"], 2))[0],
            struct.unpack("<H", self.uc.mem_read(RAM + plan["seconds"], 2))[0],
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--ram-directory", type=Path, required=True)
    parser.add_argument("--plans", type=Path, required=True)
    args = parser.parse_args()
    plans = json.loads(args.plans.read_text())
    assert {p["region"] for p in plans} == {"uk", "de", "fr", "it", "es", "vr_eu"}
    native = Native(args.exe)
    for restart in (False, True):
        assert native.pacing(1, restart) == 500
        assert native.pacing(plans[0]["pacing"], restart) == 600
    print("Actual frontend: 500 -> 600 emulation updates per 600 display ticks, including restart pacing.")
    for label, frames, step, denominator, samples, timers in (
        ("PAL baseline", 500, 76046, 1200, 441000, 750),
        ("rates-only regression", 500, plans[0]["rtc_step"], plans[0]["spu_denominator"], 367500, 624),
        ("PAL60", 600, plans[0]["rtc_step"], plans[0]["spu_denominator"], 441000, 749),
    ):
        assert native.rtc(step, frames) == timers
        assert native.audio(denominator, frames) == samples
        print(f"Actual RTC/SPU, {label}: {frames} frames, {samples} stereo samples, {timers} timer callbacks in 10 s.")

    catalogue = Path(__file__).resolve().parents[2] / "docs" / "MGS1-native-accelerators.csv"
    with catalogue.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    for p in plans:
        tables = {f"mgs_r3000_{p['region']}"}
        if p["region"] == "vr_eu":
            tables.add("mgs_sm_r3000")
        else:
            prefix = "en" if p["region"] == "uk" else p["region"]
            tables.update({f"mgs_{prefix}_disc1_r3000", f"mgs_{prefix}_disc2_r3000"})
        for row in rows:
            if row["table"] in tables:
                pc = int(row["dispatch_pc"], 16) & 0x1FFFFF
                assert not p["clock"] - 0x200 <= pc < p["clock"] + 120, "Clock has a native accelerator entry"
                assert not p["stream_actor"] <= pc < p["stream_actor"] + 0x168, "Demo actor has a native entry"
                assert not p["stream_tick"] <= pc < p["stream_tick"] + 0xCC, "Stream clock has a native entry"
        original = (args.ram_directory / f"mgs_r3000_{p['region']}.bin").read_bytes()
        # Every original draw loop reads DG_FrameRate = 2 before mts_wait_vbl.
        wait = {"uk": 0x1F3D0, "de": 0x1F5A4, "fr": 0x1F66C, "it": 0x1F540, "es": 0x1F608, "vr_eu": 0x22430}[p["region"]]
        high, low, call = struct.unpack_from("<3I", original, wait)
        base = (high >> 16) & 31
        assert high & 0xFFE0FFFF == 0x3C00800A and low >> 16 == 0x8C04 | base << 5 and call >> 26 == 3
        frame_rate = 0xA0000 + struct.unpack("<h", struct.pack("<H", low & 65535))[0]
        assert struct.unpack_from("<I", original, frame_rate)[0] == 2
        native.guest(original, p)
        seed = 50 * (12 * 3600 + 123) + 17
        total = seed
        for tick in range(2, 601, 2):
            total, hours, seconds = native.clock(p, total, tick, 2)
        assert (total, hours, seconds) == (seed + 500, 12, 133)
        for elapsed in (1, 2, 3, 5, 6, 7, 17, 119):
            for phase in range(6):
                tick = 6000 + phase
                added = elapsed - (tick // 6 - (tick - elapsed) // 6)
                total, hours, seconds = native.clock(p, 179999, tick, elapsed)
                expected = 179999 + added
                assert (total, hours, seconds) == (expected, expected // 180000, (expected // 50) % 3600)
        total, _, _ = native.clock(p, seed, 600, 2, paused=True)
        assert total == seed
        # Counter rollover must not cause an enormous jump in saved play time.
        total, _, _ = native.clock(p, seed, 1, 2)
        assert seed <= total <= seed + 2
        print(f"{p['region']}: actual native R3000 clock: 10 s, saved time, hitches, all phases, pause and rollover passed.")


if __name__ == "__main__":
    main()

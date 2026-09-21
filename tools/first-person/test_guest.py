"""Execute the generated MIPS payload together with original regional gameplay code."""
import argparse
import json
from pathlib import Path
import struct

from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_LITTLE_ENDIAN, UC_MODE_MIPS32, UC_HOOK_CODE
from unicorn.mips_const import (
    UC_MIPS_REG_A0, UC_MIPS_REG_A1, UC_MIPS_REG_A2, UC_MIPS_REG_A3,
    UC_MIPS_REG_GP, UC_MIPS_REG_PC, UC_MIPS_REG_RA, UC_MIPS_REG_SP, UC_MIPS_REG_V0,
    UC_MIPS_REG_S0, UC_MIPS_REG_S2, UC_MIPS_REG_S5, UC_MIPS_REG_V1,
)

from build import FUNCTIONS, SIZE

PLAYER = 0x800F0000
PAD = 0x80100000
PACK = 0x80102000
PRIM = 0x80105000
SOCOM = 0x80106000
RETURN = 0x80001000


class Fixture:
    def __init__(self, profile, plan, symbols, original):
        self.profile, self.plan, self.symbols = profile, plan, symbols
        self.uc = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
        self.uc.mem_map(0, 0x200000)
        self.uc.mem_write(0, original)
        self.uc.mem_write(plan["arena"], struct.pack(f"<{SIZE // 4}I", *plan["image"]))
        for edit in plan["edits"]:
            self.w32(edit["offset"], edit["after"])
        self.original = original
        self.actions = []
        self.shift = profile["shift"]
        # Sound queue I/O is outside this gameplay fixture. Run Enter/Exit themselves unchanged.
        enter = profile["functions"]["enter"]
        end = next(at for at in range(enter, enter + 0x100, 4)
                   if self.r32(at) == 0x03E00008)
        calls = [self.r32(at) for at in range(enter, end, 4) if self.r32(at) >> 26 == 3]
        sound = (calls[-1] & 0x3FFFFFF) * 4
        self.w32(sound, 0x03E00008)
        self.w32(sound + 4, 0)
        # Isolate object-resource setup, not the original movement/aiming callbacks.
        self.configure_action = self.find_configure_action(profile["set_action"])
        self.uc.hook_add(UC_HOOK_CODE, self.hook)
        self.uc.reg_write(UC_MIPS_REG_GP, 0x801D0000)
        self.reset_player()

    def r32(self, at):
        return struct.unpack("<I", self.uc.mem_read(at & 0x1FFFFF, 4))[0]

    def w32(self, at, value):
        self.uc.mem_write(at & 0x1FFFFF, struct.pack("<I", value & 0xFFFFFFFF))

    def r16(self, at):
        return struct.unpack("<H", self.uc.mem_read(at & 0x1FFFFF, 2))[0]

    def w16(self, at, value):
        self.uc.mem_write(at & 0x1FFFFF, struct.pack("<H", value & 65535))

    def stub_original(self, name):
        target = self.r32(self.symbols["fp_api"] + 44 + FUNCTIONS.index(name) * 4)
        self.w32(target, 0x03E00008)
        self.w32(target + 4, 0)

    def field(self, offset):
        return PLAYER + offset - self.shift

    def find_configure_action(self, setter):
        calls = [(self.r32(at) & 0x3FFFFFF) * 4 for at in range(setter, setter + 0x50, 4)
                 if self.r32(at) >> 26 == 3]
        if not calls:
            raise AssertionError(f"No object-action call at {setter:x}")
        return calls[0] | 0x80000000

    def hook(self, uc, address, _size, _user):
        if address == self.configure_action:
            obj, action = uc.reg_read(UC_MIPS_REG_A0), uc.reg_read(UC_MIPS_REG_A1)
            self.actions.append(action)
            self.w16(obj + 0xE, action)
            uc.reg_write(UC_MIPS_REG_PC, uc.reg_read(UC_MIPS_REG_RA))

    def reset_player(self):
        self.uc.mem_write(PLAYER & 0x1FFFFF, bytes(self.profile["actor_size"] + 16))
        self.uc.mem_write(PAD & 0x1FFFFF, bytes(16))
        self.w32(self.field(0x9B0), PAD)
        self.w32(self.field(0x9CC), self.profile["look_update"] | 0x80000000)
        self.w32(self.field(0x9C8), self.profile["functions"]["idle"] | 0x80000000)
        self.w32(self.field(0x9B8), 0x80001234)
        self.w32(self.field(0x9B4), PACK)
        self.w32(PACK, PACK + 0x100)
        self.w32(PACK + 4, PACK + 0x110)
        self.w32(PACK + 0x10, PACK + 0x120)
        self.w32(PACK + 0x18, PACK + 0x130)
        self.uc.mem_write((PACK + 0x100) & 0x1FFFFF, bytes([1, 1, 2, 3, 1, 1, 1, 1]))
        self.uc.mem_write((PACK + 0x110) & 0x1FFFFF, bytes([4, 4, 2, 6, 7, 4, 4, 5, 5, 5]))
        self.uc.mem_write((PACK + 0x120) & 0x1FFFFF, bytes([1] * 16))
        self.uc.mem_write((PACK + 0x130) & 0x1FFFFF, bytes([1] * 16))
        self.w16(PLAYER + 0xAA, 1)
        self.w32(self.profile["player_status"], 0)
        self.w32(self.profile["game_status"], 0)
        self.w32(self.profile["input_blocked"], 0)
        self.w16(self.profile["camera"], 0)
        self.w32(0x801D0000 + self.profile["move_dir_offset"] + 4, 0xFFFFFFFF)
        if not self.shift:
            self.w16(self.profile["first_person"], 0)

    @property
    def status(self):
        return self.r32(self.profile["player_status"])

    @property
    def active(self):
        if not self.shift:
            return bool(self.r32(PLAYER + 0x898) & 0x10)
        return bool(self.r32(PLAYER + self.profile["actor_size"]) & 2)

    def call(self, name, argument=PLAYER, second=0, limit=20000):
        self.call_address(self.symbols[name], argument, second, limit)

    def call_address(self, address, argument=PLAYER, second=0, limit=20000):
        self.uc.reg_write(UC_MIPS_REG_SP, 0x801FF000)
        self.uc.reg_write(UC_MIPS_REG_RA, RETURN)
        self.uc.reg_write(UC_MIPS_REG_A0, argument)
        self.uc.reg_write(UC_MIPS_REG_A1, second)
        self.uc.emu_start(address, RETURN, count=limit)
        assert self.uc.reg_read(UC_MIPS_REG_PC) == RETURN, (hex(address), hex(self.uc.reg_read(UC_MIPS_REG_PC)))

    def input(self, held=0, press=0, quick=0):
        self.w16(PAD, held)
        self.w16(PAD + 2, press)
        self.w16(PAD + 6, quick)
        self.call("fp_input")

    def latch(self):
        self.input(0x10, 0x10, 0x10)
        assert self.active and self.r16(self.profile["camera"]) == 1
        assert self.status & 1 and not self.status & 0x8000


def input_tests(f):
    f.input(0x10, 0x10)
    assert not f.active and f.status & 9 == 9
    f.call("fp_exit")
    assert f.r16(f.profile["camera"]) == 0
    f.latch()
    f.input()
    assert f.active
    f.input(0x10, 0x10)
    assert f.status & 0x8409 == 0x8409
    # Execute the original held-look callback and its real exit call.
    f.w16(PAD, 0)
    if f.shift:
        f.call("fp_dispatch", second=1)
    else:
        # Integral already has a guest-native held-look return-to-latch implementation.
        start = f.profile["look_update"] | 0x80000000
        f.uc.reg_write(UC_MIPS_REG_SP, 0x801FF000)
        f.uc.reg_write(UC_MIPS_REG_RA, RETURN)
        f.uc.reg_write(UC_MIPS_REG_A0, PLAYER)
        f.uc.reg_write(UC_MIPS_REG_A1, 1)
        f.uc.emu_start(start, RETURN, count=20000)
        assert f.uc.reg_read(UC_MIPS_REG_PC) == RETURN
    assert f.active and f.status & 1 and not f.status & 0x8408
    f.input(0x10, 0x10, 0x10)
    assert not f.active and not f.status & 9
    if not f.shift:
        assert f.r16(f.profile["first_person"]) == 0
        f.w16(f.profile["first_person"], 1)
        f.latch()
        f.input(0x10, 0x10, 0x10)
        assert not f.active and f.r16(f.profile["first_person"]) == 1
        f.w16(f.profile["first_person"], 0)
    for field, value in ((0x920, 0x200), (0x9AC, 2)):
        f.w32(f.field(field), value)
        f.input(0x10, 0x10, 0x10)
        assert not f.active
        f.w32(f.field(field), 0)
    for status in (2, 0x20000000):
        f.w32(f.profile["player_status"], status)
        f.input(0x10, 0x10, 0x10)
        assert not f.active
    f.w32(f.profile["player_status"], 0)


def cd_scratch_test(f):
    at = f.profile["cd_scratch"]
    target = ((f.r32(at - 4) & 0x3FFFFFF) * 4) | 0x80000000
    before = bytes(f.uc.mem_read(f.plan["arena"], SIZE))
    # Execute FS_CDInit's real argument setup, including the JAL delay slot.
    f.uc.emu_start(0x80000000 | (at - 8), target, count=10)
    assert f.uc.reg_read(UC_MIPS_REG_PC) == target
    scratch = f.uc.reg_read(UC_MIPS_REG_A0)
    # The live crash overwrote exactly this much of the old heap base during CD setup.
    f.uc.mem_write(scratch & 0x1FFFFF, bytes(0x820))
    assert bytes(f.uc.mem_read(f.plan["arena"], SIZE)) == before, (
        f.profile["region"], "CD initialization overwrites the first-person payload", hex(scratch))
    assert scratch == (0x80000000 | (f.plan["arena"] + SIZE))


def duct_tests(f):
    scanner = f.profile["duct_check"]
    prefix = struct.unpack_from("<14I", f.original, scanner)
    assert prefix[0] == 0x3C02800B and prefix[1] & 0xFFFF0000 == 0x8C420000
    timer = 0x800B0000 + struct.unpack("<h", struct.pack("<H", prefix[1] & 65535))[0]
    vitality_load = [i for i, word in enumerate(prefix) if word & 0xFFFF0000 == 0x84420000]
    assert len(vitality_load) == 1
    index = vitality_load[0]
    assert prefix[index - 1] == 0x3C02800B
    vitality = 0x800B0000 + struct.unpack("<h", struct.pack("<H", prefix[index] & 65535))[0]
    f.w32(timer, 0)
    f.w16(vitality, 1024)
    for latch, persistent in ((False, False), (True, False), (True, True)):
        if persistent and f.shift:
            continue
        f.reset_player()
        if persistent:
            f.w16(f.profile["first_person"], 1)
        if latch:
            f.latch()
        f.w16(f.field(0xA26), 2)
        f.w16(PLAYER + 0x36, 1)
        f.w16(PLAYER + 0x38, 0x73D2)
        f.call_address(scanner | 0x80000000)
        assert f.status & 2 and f.r16(f.profile["camera"]) == 1
        f.call_address(scanner | 0x80000000)
        assert f.status & 2 and f.r16(f.profile["camera"]) == 1
        if latch and f.shift:
            state = PLAYER + f.profile["actor_size"]
            f.w32(state, f.r32(state) | 8)
            f.w32(f.profile["player_status"], f.status | 0x40000)
        f.w16(PLAYER + 0x36, 0)
        f.call_address(scanner | 0x80000000)
        assert f.r16(f.profile["camera"]) == 0 and not f.status & 2
        assert not f.active, f'{f.profile["region"]}: vent exit left tank controls latched'
        assert not f.status & (1 | 0x40000), "Vent exit left a first-person dispatch marker"
        assert f.r16(f.field(0xA20)) == 6 and f.r16(f.field(0xA28)) == 450
        if not f.shift:
            assert f.r16(f.profile["first_person"]) == int(latch or persistent)
        else:
            assert not f.r32(PLAYER + f.profile["actor_size"]) & (2 | 4 | 8)
        direction = 0x801D0000 + f.profile["move_dir_offset"]
        f.w32(direction, 1024)
        f.w16(PAD, 0x1000)
        f.w16(PAD + 2, 0)
        f.w32(f.profile["player_status"], f.status | 16 | 0x40)
        f.w32(f.field(0x9B8), 0x80001234)
        prone = f.profile["functions"]["prone_move"] | 0x80000000
        if f.shift:
            f.w32(f.field(0x9C8), prone)
            f.call("fp_dispatch", second=1)
        else:
            f.call_address(prone, second=1)
        assert f.r16(PLAYER + 0x6E) == 1024, "Vent exit retained tank yaw instead of world-relative controls"
        assert f.r32(direction) == 1024
        # The original transition briefly blocks input. Once released, another
        # double-tap must enter cleanly, rather than merely clear the stale latch.
        f.w32(PLAYER + 0x894, f.r32(PLAYER + 0x894) & ~4)
        if not f.shift:
            f.w32(PLAYER + 0x898, f.r32(PLAYER + 0x898) & ~0x100)
        f.latch()
        f.call("fp_exit")
        assert not f.active and f.r16(f.profile["camera"]) == 0
        if not f.shift:
            assert f.r16(f.profile["first_person"]) == int(persistent)


def movement_tests(f):
    if not f.shift:
        return
    f.reset_player()
    f.latch()
    f.w16(f.field(0x9D0) + 14, 32)
    f.w16(f.field(0x9D0) + 16, 32)
    direction = 0x801D0000 + f.profile["move_dir_offset"]
    for buttons, expected in ((0x8000, 32), (0x2000, -32), (0, 0)):
        f.w16(PLAYER + 0x6E, 0)
        f.w32(f.field(0x9B8), 0x80001234)
        f.w16(PAD, buttons)
        f.w16(PAD + 2, 0)
        f.w32(direction, 2048)
        f.call("fp_dispatch", second=1)
        assert f.r16(PLAYER + 0x6E) == expected & 65535
        assert f.r32(direction) == 2048
    f.w16(PAD, 0x1000)
    f.call("fp_dispatch", second=1)
    assert f.r32(f.field(0x9B8)) != 0x80001234
    for fn in ("run", "rungun"):
        f.w32(f.field(0x9C8), f.profile["functions"][fn] | 0x80000000)
        f.w32(f.field(0x9B8), 0x80001234)
        f.w32(f.profile["player_status"], 1 | 16 | (0x800 if fn == "rungun" else 0))
        f.w16(PAD, 0x8000)
        f.call("fp_dispatch", second=1)
        assert not f.status & 16
        assert f.r32(f.field(0x9B8)) != 0x80001234
    for fn in ("run", "rungun", "box_move"):
        f.w32(f.field(0x9C8), f.profile["functions"][fn] | 0x80000000)
        f.w32(f.field(0x9B8), 0x80001234)
        f.w32(f.profile["player_status"], 1 | 16 | (0x800 if fn == "rungun" else 0))
        f.w16(PLAYER + 0x6E, 0)
        f.w16(PLAYER + 0x70, 5)
        f.w16(PAD, 0x4000 | (0x40 if fn == "rungun" else 0))
        f.call("fp_dispatch", second=1)
        assert f.r16(PLAYER + 0x6E) == 0
        assert f.r32(PLAYER + f.profile["actor_size"]) & 8
        if fn != "box_move":
            assert f.r16(PLAYER + 0x70) == 5
    f.w32(f.field(0x9C8), f.profile["functions"]["prone_move"] | 0x80000000)
    f.w32(f.field(0x9B8), 0x80001234)
    f.w16(f.field(0xA26), 2)
    f.w16(f.field(0xA2A), 100)
    f.w16(PLAYER + 0xAA, 6)
    for buttons, action in ((0x4000, 7), (0x1000, 6), (0x4000, 7)):
        f.w32(f.profile["player_status"], 1 | 16 | 0x40)
        f.w16(PAD, buttons)
        f.call("fp_dispatch", second=1)
        assert f.r16(PLAYER + 0xAA) == action
        assert f.r16(PLAYER + 0x6E) & 4095 == 0 and f.r16(PLAYER + 0x6C) == 100


def laser_tests(f):
    if not f.shift:
        return
    f.reset_player()
    f.latch()
    f.w32(SOCOM + 0x44, PLAYER + 0x20)
    f.w32(SOCOM + 0x58, PRIM)
    for original in (0, 1, 512, 1024, 5000, 20000):
        f.w32(SOCOM + 0x100, original)
        f.call("fp_laser", SOCOM)
        length = (original or 10240) + 515
        count = min((length + 1023) // 1024, 10)
        assert f.r16(PRIM + 0x2A) == count
        assert f.r16(SOCOM + 0x62) == 300
        assert f.r16(SOCOM + 0x60 + count * 16 - 6) == (300 - length) & 65535
        assert f.r32(SOCOM + 0x100) == original


def adapter_tests(f):
    f.reset_player()
    f.latch()
    state = PLAYER + f.profile["actor_size"]
    # Ordinary weapon/item exits retain the camera; forced cameras do not retain the latch.
    f.w32(state, f.r32(state) | 32)
    f.call("fp_exit")
    assert f.active and f.r16(f.profile["camera"]) == 1
    f.w32(state, f.r32(state) & ~32)
    f.w32(f.field(0x920), 0x200)
    f.call("fp_exit")
    assert not f.active and f.r16(f.profile["camera"]) == 0
    f.w32(f.field(0x920), 0)
    f.latch()
    f.w32(f.profile["game_status"], 0x10000000)
    f.input()
    assert not f.active
    f.w32(f.profile["game_status"], 0)
    if not f.shift:
        return
    f.latch()
    # The fixture does not construct animation resources; exercise the reverse adapter around a no-op SDK call.
    motion = f.profile["functions"]["motion"]
    f.w32(motion, 0x03E00008)
    f.w32(motion + 4, 0)
    f.w32(state, f.r32(state) | 8)
    for offset, value in ((0x64, 5), (0x66, 3), (0x68, -9)):
        f.w16(PLAYER + offset, value)
    f.call("fp_motion", PLAYER + 0x9C)
    assert f.r16(PLAYER + 0x64) == (-5 & 65535)
    assert f.r16(PLAYER + 0x66) == 3 and f.r16(PLAYER + 0x68) == 9
    assert not f.r32(state) & 8
    f.call("fp_motion", PLAYER + 0x9C)
    assert f.r16(PLAYER + 0x64) == (-5 & 65535) and f.r16(PLAYER + 0x68) == 9
    # Enter the installed mid-function gate, not just its C predicate.
    contact = f.profile["contact"]
    branch = struct.unpack_from("<I", f.original, contact + 16)[0]
    displacement = struct.unpack("<h", struct.pack("<H", branch & 65535))[0]
    skip = 0x80000000 | (contact + 20 + displacement * 4)
    for active, destination, count in ((True, skip, 0), (False, 0x80000000 | contact + 24, 1)):
        if not active:
            f.call("fp_exit")
        f.uc.mem_write((PLAYER + 0x78) & 0x1FFFFF, b"\x01")
        f.w32(PLAYER + 0x79C, 99)
        f.uc.reg_write(UC_MIPS_REG_S2, PLAYER)
        f.uc.reg_write(UC_MIPS_REG_V1, 123)
        f.uc.reg_write(UC_MIPS_REG_SP, 0x801FF000)
        f.uc.emu_start(0x80000000 | contact, destination, count=2000)
        assert f.uc.reg_read(UC_MIPS_REG_PC) == destination
        assert f.uc.reg_read(UC_MIPS_REG_S0) == count
        assert f.uc.reg_read(UC_MIPS_REG_S5) == 123 and f.r32(PLAYER + 0x79C) == 0


def snapshot_test(f):
    f.reset_player()
    f.w16(PAD, 0x10)
    f.w16(PAD + 2, 0x10)
    f.w16(PAD + 6, 0x10)
    f.uc.reg_write(UC_MIPS_REG_SP, 0x801FF000)
    f.uc.reg_write(UC_MIPS_REG_RA, RETURN)
    f.uc.reg_write(UC_MIPS_REG_A0, PLAYER)
    f.uc.emu_start(f.symbols["fp_input"], RETURN, count=70)
    pc = f.uc.reg_read(UC_MIPS_REG_PC)
    assert pc != RETURN
    ram = bytes(f.uc.mem_read(0, 0x200000))
    context = f.uc.context_save()
    f.uc.emu_start(pc, RETURN, count=20000)
    assert f.uc.reg_read(UC_MIPS_REG_PC) == RETURN and f.active
    expected = bytes(f.uc.mem_read(0, 0x200000))
    restored = Fixture(f.profile, f.plan, f.symbols, f.original)
    restored.uc.mem_write(0, ram)
    restored.uc.context_restore(context)
    restored.uc.emu_start(pc, RETURN, count=20000)
    assert restored.uc.reg_read(UC_MIPS_REG_PC) == RETURN and restored.active
    assert bytes(restored.uc.mem_read(0, 0x200000)) == expected


def lifecycle_tests(f):
    # Isolate scheduling/resource teardown; execute the extension's ownership transitions.
    f.stub_original("actor")
    f.stub_original("die")
    f.reset_player()
    f.latch()
    f.call("fp_actor")
    assert f.active and f.status & 0x40000
    f.w32(f.profile["game_status"], 0x80000000)
    f.call("fp_actor")
    assert not f.active and not f.status & 0x40000
    assert f.r16(f.profile["camera"]) == 0
    f.w32(f.profile["game_status"], 0)
    for persistent in ((False, True) if not f.shift else (False,)):
        f.reset_player()
        if persistent:
            f.w16(f.profile["first_person"], 1)
        f.latch()
        f.call("fp_die")
        assert f.r32(PLAYER + f.profile["actor_size"]) == 0
        assert f.r32(f.symbols["owner"]) == 0
        if f.shift:
            assert not f.active
        else:
            assert f.r16(f.profile["first_person"]) == int(persistent)
    if not f.shift:
        return
    f.reset_player()
    f.latch()
    f.stub_original("auto_aim")
    f.w16(PLAYER + 0x728, -123)
    f.call("fp_auto_aim")
    assert f.r16(f.profile["snake_camera"] + 0x28) == (-123 & 65535)
    f.call("fp_exit")
    f.w16(PLAYER + 0x728, 456)
    f.call("fp_auto_aim")
    assert f.r16(f.profile["snake_camera"] + 0x28) == (-123 & 65535)
    f.latch()
    f.stub_original("socom_act")
    light = PRIM + 0x100
    flags = PRIM + 0x200
    f.w32(SOCOM + 0x44, PLAYER + 0x20)
    f.w32(SOCOM + 0x50, flags)
    f.w32(SOCOM + 0x58, PRIM)
    f.w32(SOCOM + 0x10C, light)
    for belongs, enabled in ((False, True), (True, False), (True, True)):
        f.w32(SOCOM + 0x44, PLAYER + (0x20 if belongs else 0x40))
        f.w32(flags, int(enabled))
        f.w32(PRIM + 0x24, 0x145)
        f.w32(light + 0x24, 0x163)
        f.w16(SOCOM + 0x112, -215)
        f.call("fp_socom", SOCOM)
        visible = belongs and enabled
        assert f.r32(PRIM + 0x24) == (0x45 if visible else 0x145)
        assert f.r32(light + 0x24) == (0x63 if visible else 0x163)
        assert f.r16(SOCOM + 0x112) == (300 if visible else -215 & 65535)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ram-directory", type=Path, required=True)
    parser.add_argument("--plans", type=Path, required=True)
    args = parser.parse_args()
    profiles = json.loads((Path(__file__).parent / "profiles.json").read_text())
    compiled = json.loads(args.plans.read_text())
    for profile, plan in zip(profiles, compiled["plans"], strict=True):
        assert profile["region"] == plan["region"]
        ram = (args.ram_directory / f'mgs_r3000_{profile["region"]}.bin').read_bytes()
        symbols = compiled["symbols"][str(profile["arena"])]
        fixture = Fixture(profile, plan, symbols, ram)
        cd_scratch_test(fixture)
        input_tests(fixture)
        duct_tests(fixture)
        movement_tests(fixture)
        laser_tests(fixture)
        adapter_tests(fixture)
        snapshot_test(fixture)
        lifecycle_tests(fixture)
        coverage = "CD scratch isolation, input, held-look, original vent transitions, adapters, lifecycle and mid-call snapshot"
        if fixture.shift:
            coverage += ", original movement and laser"
        else:
            coverage += ", preserved Integral mode (native movement/laser unchanged)"
        print(profile["region"], coverage, "tests passed", flush=True)


if __name__ == "__main__":
    main()

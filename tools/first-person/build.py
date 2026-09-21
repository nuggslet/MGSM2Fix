"""Rebuild the freestanding guest payload; normal MSVC builds use the generated header."""
import argparse
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BASE = 0x80117000
SIZE = 0x4000
TRAMPOLINES = 0x3C00
FUNCTIONS = [
    "enter", "exit", "actor", "die", "weapon_switch", "item_switch", "auto_aim",
    "socom_act", "socom_laser", "nikita", "throw", "choke", "motion", "yaw",
    "matrix_euler", "nothing", "prone_begin", "idle", "crouch", "prone_idle",
    "run", "prone_move", "box_idle", "box_move", "shoot", "rungun", "rungun_begin_update",
    "run_begin_update", "duct_exit",
]
WRAPPERS = {
    "exit": "fp_exit", "die": "fp_die", "actor": "fp_actor",
    "weapon_switch": "fp_weapon", "item_switch": "fp_item", "auto_aim": "fp_auto_aim",
    "socom_act": "fp_socom", "socom_laser": "fp_laser", "nikita": "fp_nikita",
    "throw": "fp_throw", "choke": "fp_choke",
    "duct_exit": "fp_duct_exit",
}


def word(data, at):
    return struct.unpack_from("<I", data, at)[0]


def jump(address, link=False):
    return (0x0C000000 if link else 0x08000000) | ((address >> 2) & 0x03FFFFFF)


def elf_image(data, base):
    if data[:6] != b"\x7fELF\x01\x01":
        raise ValueError("Expected a little-endian ELF32 guest payload")
    offset = word(data, 32)
    count = struct.unpack_from("<H", data, 48)[0]
    headers = [struct.unpack_from("<10I", data, offset + i * 40) for i in range(count)]
    image = bytearray(SIZE)
    symbols = {}
    for _, kind, flags, address, at, size, link, _, _, entry_size in headers:
        if flags & 2 and size:
            if not base <= address <= address + size <= base + TRAMPOLINES:
                raise ValueError(f"Guest section outside reserved payload: {address:x}+{size:x}")
            if kind != 8:
                image[address - base:address - base + size] = data[at:at + size]
        if kind == 2:
            strings_header = headers[link]
            strings = data[strings_header[4]:strings_header[4] + strings_header[5]]
            for entry in range(at, at + size, entry_size):
                name, value, _, _, _, section = struct.unpack_from("<IIIBBH", data, entry)
                if section and name:
                    name = strings[name:strings.index(0, name)].decode()
                    symbols[name] = value
    if symbols["fp_api"] != base:
        raise ValueError("Guest API layout moved")
    return image, symbols


def create_plans(compiled, profiles, ram_directory):
    plans = []
    for profile in profiles:
        region = profile["region"]
        base = profile["arena"] | 0x80000000
        payload, symbols = compiled[base]
        ram = (ram_directory / f"mgs_r3000_{region}.bin").read_bytes()
        if len(ram) != 0x200000:
            raise ValueError(f"{region}: expected 2 MiB original RAM")
        image = bytearray(payload)
        functions = dict(profile["functions"])
        edits = []
        cursor = TRAMPOLINES

        def edit(at, after):
            edits.append({"offset": at, "before": word(ram, at), "after": after})

        def append(words):
            nonlocal cursor
            start = base + cursor
            for value in words:
                if cursor + 4 > SIZE:
                    raise ValueError("Guest trampoline area exhausted")
                struct.pack_into("<I", image, cursor, value)
                cursor += 4
            return start

        for name, wrapper in WRAPPERS.items():
            if region == "int" and name not in ("exit", "die"):
                continue
            at = functions[name]
            prefix = [word(ram, at), word(ram, at + 4)]
            for instruction in prefix:
                opcode = instruction >> 26
                if opcode in (1, 2, 3, 4, 5, 6, 7) or (opcode == 0 and instruction & 63 in (8, 9)):
                    raise ValueError(f"{region}: control transfer in {name} trampoline")
            trampoline = append(prefix + [jump(0x80000000 | at + 8), 0])
            edit(at, jump(symbols[wrapper]))
            edit(at + 4, 0)
            functions[name] = trampoline

        edit(profile["allocation"], 0x24050000 | (profile["actor_size"] + 16))
        old_size = 0x1E0000 - 188 * 1024 * 2 - profile["arena"]
        for at, expected, after in (
            (profile["heap_reset"] + 0x24, 0x34C60000 | (base & 65535),
             0x34C60000 | ((base + SIZE) & 65535)),
            (profile["heap_reset"] + 0x30, 0x34E70000 | (old_size & 65535),
             0x34E70000 | ((old_size - SIZE) & 65535)),
        ):
            if word(ram, at) != expected:
                raise ValueError(f"{region}: normal heap layout changed at {at:x}")
            edit(at, after)
        # FS_CDInit uses MEM_ADDR as temporary disc-table storage before normal allocations.
        at = profile["cd_scratch"]
        if (word(ram, at - 8) != 0x3C040000 | (base >> 16)
                or word(ram, at - 4) >> 26 != 3
                or word(ram, at) != 0x34840000 | (base & 65535)
                or (base + SIZE) >> 16 != base >> 16):
            raise ValueError(f"{region}: CD scratch layout changed at {at:x}")
        edit(at, 0x34840000 | ((base + SIZE) & 65535))
        at = profile["input"]
        for offset, instruction in enumerate((
            jump(symbols["fp_input"], True), 0x02402021,
            jump(0x80000000 | profile["input_end"]), 0,
        )):
            edit(at + offset * 4, instruction)
        if region != "int":
            at = profile["dispatch"]
            if word(ram, at) != 0x0040F809:
                raise ValueError(f"{region}: callback dispatch changed")
            edit(at, jump(symbols["fp_dispatch"], True))
            at = profile["motion_call"]
            edit(at, jump(symbols["fp_motion"], True))
            at = profile["contact"]
            if word(ram, at + 8) != 0x82500078 or word(ram, at + 16) >> 16 != 0x1A00:
                raise ValueError(f"{region}: collision gate changed")
            branch = word(ram, at + 16)
            skip = at + 20 + struct.unpack("<h", struct.pack("<H", branch & 65535))[0] * 4
            stub = append([
                word(ram, at), word(ram, at + 4), 0x0060A821, 0x02402021,
                jump(symbols["fp_contact_count"], True), 0, 0x00408021,
                0x1A000003, 0, jump(0x80000000 | at + 24), 0,
                jump(0x80000000 | skip), 0,
            ])
            edit(at, jump(stub))
            edit(at + 4, 0)
        api = [
            0x32435046, 1, profile["actor_size"], profile["shift"],
            profile["player_status"], profile["game_status"], profile["input_blocked"],
            profile["camera"], profile["snake_camera"], profile["first_person"],
            profile["move_dir_offset"] & 0xFFFFFFFF,
        ] + [(functions[name] | 0x80000000) for name in FUNCTIONS]
        struct.pack_into(f"<{len(api)}I", image, 0, *api)
        if len({edit["offset"] for edit in edits}) != len(edits):
            raise ValueError(f"{region}: overlapping patches")
        if any(ram[profile["arena"]:profile["arena"] + SIZE]):
            raise ValueError(f"{region}: code reservation is not empty")
        plans.append({
            "region": region, "checksum": profile["checksum"],
            "arena": profile["arena"],
            "heap_system": profile["heap_system"], "edits": edits,
            "image": list(struct.unpack(f"<{SIZE // 4}I", image)),
        })
    return plans


def header(plans, payload, symbols, output):
    lines = [
        "// Generated by tools/first-person/build.py. Do not edit.",
        "#pragma once", "#include <array>", "#include <cstdint>", "#include <span>",
        "#include <string_view>",
        "namespace MGS1FirstPerson::Generated {",
        "struct Edit { uint32_t offset, before, after; };",
    ]
    lines.append(f"inline constexpr uint32_t OwnerOffset = 0x{symbols['owner'] - BASE:08X};")
    common = list(struct.unpack(f"<{SIZE // 4}I", payload))
    lines.append(f"inline constexpr std::array<uint32_t, {len(common)}> Payload {{")
    for at in range(0, len(common), 8):
        lines.append("    " + ", ".join(f"0x{x:08X}" for x in common[at:at + 8]) + ",")
    lines.append("};")
    for plan in plans:
        region = plan["region"]
        lines.append(f"inline constexpr std::array<Edit, {len(plan['edits'])}> Edits_{region} {{{{")
        for edit in plan["edits"]:
            lines.append("    {" + ", ".join(f"0x{edit[key]:08X}" for key in ("offset", "before", "after")) + "},")
        lines.append("}};")
        differences = [
            (at * 4, value) for at, value in enumerate(plan["image"]) if value != common[at]
        ]
        lines.append(f"inline constexpr std::array<std::array<uint32_t, 2>, {len(differences)}> Data_{region} {{{{")
        for at, value in differences:
            lines.append(f"    {{0x{at:08X}, 0x{value:08X}}},")
        lines.append("}};")
    lines.extend([
        "struct Profile {",
        "    std::string_view region;",
        "    uint32_t checksum, arena, heapSystem;",
        "    std::span<const Edit> edits;",
        "    std::span<const std::array<uint32_t, 2>> data;",
        "};",
        f"inline constexpr std::array<Profile, {len(plans)}> Profiles {{{{",
    ])
    for plan in plans:
        region = plan["region"]
        lines.append(f'    {{"{region}", 0x{plan["checksum"]:08X}, 0x{plan["arena"]:08X}, '
                     f'0x{plan["heap_system"]:08X}, Edits_{region}, Data_{region}}},')
    lines.extend(["}};", "}"])
    output.write_text("\n".join(lines) + "\n", encoding="ascii")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ram-directory", type=Path, required=True)
    parser.add_argument("--clang", default="clang")
    parser.add_argument("--linker", default="ld.lld")
    parser.add_argument("--plans", type=Path)
    parser.add_argument("--output", type=Path, default=ROOT / "src/games/mgs1/generated/mgs1_first_person_generated.h")
    args = parser.parse_args()
    compiler = shutil.which(args.clang)
    linker = shutil.which(args.linker)
    if not compiler or not linker:
        raise FileNotFoundError("Regeneration requires a MIPS-capable clang and ld.lld on PATH")
    profiles = json.loads((Path(__file__).parent / "profiles.json").read_text())
    compiled = {}
    with tempfile.TemporaryDirectory(prefix="mgs1-first-person-") as directory:
        obj = Path(directory) / "guest.o"
        elf = Path(directory) / "guest.elf"
        subprocess.run([
            compiler, "--target=mipsel-none-elf", "-march=mips1", "-mabi=32",
            "-mno-abicalls", "-fno-pic", "-G0", "-O2", "-ffreestanding",
            "-fno-builtin", "-fno-stack-protector", "-Wall", "-Wextra", "-Werror",
            "-c", str(ROOT / "src/games/mgs1/mgs1_first_person_guest.c"), "-o", str(obj),
        ], check=True)
        for base in sorted({profile["arena"] | 0x80000000 for profile in profiles}):
            subprocess.run([
                linker, "-m", "elf32ltsmip", "--defsym", f"GUEST_BASE={base}",
                "-T", str(Path(__file__).parent / "guest.ld"), str(obj), "-o", str(elf),
            ], check=True)
            compiled[base] = elf_image(elf.read_bytes(), base)
    payload, symbols = compiled[BASE]
    plans = create_plans(compiled, profiles, args.ram_directory)
    header(plans, payload, symbols, args.output)
    if args.plans:
        args.plans.write_text(json.dumps({
            "symbols": {str(base & 0x1FFFFF): item[1] for base, item in compiled.items()},
            "plans": plans,
        }, indent=2))
    print(f"Generated {len(plans)} verified regional payloads from MIPS-I guest source.")


if __name__ == "__main__":
    main()

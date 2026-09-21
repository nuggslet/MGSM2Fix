# Gradius Origins VS cartridge contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
This supersedes the build gates below. Offline proof uses the unpacked companion; runtime observes loaded code.
ROM/source identities remain strict.

The experimental x64 adapter covers the source-pinned VS Gradius cartridge in
title `050`, version `ARCADEVS`. Other arcade/original-board routes use the
separate [arcade region contract](Ketchup-Gradius-arcade-verification.md), not
this NES adapter. Original-native execution and live acceptance remain deferred.

## Executable and native-image identity

Installed executable:
`F:\Steam\steamapps\common\GRADIUS origin collection\Gradius Origin Collection.exe`

SHA-256:
`82176d33692734d5380ce07a3538a0c8693f48d3d1ac8c43930975d01ac9ba09`

File size: 77,659,720 bytes; architecture: x64; preferred/IDA base:
`0x140000000`.

The database metadata retains this input hash, but its native code bytes are
not the raw executable's `.text`. This was checked, not assumed: 7,137,524
bytes differ in the raw 7,400,388-byte code section.

The already-present companion native image,
`F:\Steam\steamapps\common\GRADIUS origin collection\Gradius Origin Collection`,
has size 77,612,048 bytes and SHA-256:
`c8f72036a7054271cc2e70de83afe109bb5c82842d2f4108099e0ef5f0200288`.
Its complete 7,395,956-byte native `.text` matches the database exactly.
Read-only data matches except 1,888 bytes confined to the import slots at
`0x14070F000..0x14070F7E7`; initialized native data also matches.

Production pins the installed executable's hash and separately requires the
loaded native loader/peek signatures at their verified RVAs. Signature proofs
below refer to the supplied native view, **not** raw executable code. Runtime
activation in the installed game still needs final acceptance. Neither image
was generated, replaced or patched by this task.

## Authoritative archive and scope

`windata\alldata.bin` is 3,419,430,912 bytes. Native configuration at
`0x1400061B0` supplies the collection's MDF filename prefix and 64-byte stream
length. The existing archive helper was used with a local prefix override and
was not modified.

Decoded current `alldata.psb.m` is 108,005 bytes with 1,638 entries. The installed
plaintext `alldata.psb` is **stale**: 107,459 bytes, 1,630 entries and 1,624
changed/missing member records relative to the current index. Its VS cartridge
offset is also different. Every source/configuration read used the authoritative
decoded MDF index; the stale plaintext file was not rewritten.

All ten title profiles were inventoried:

| Title | Native machine(s) | Cartridge scope |
|---|---|---|
| `031` | `gradius` | Separate arcade regions, including Bubble media |
| `032` | `gradius2` | Separate arcade regions |
| `033` | `gradius3` | Separate arcade regions |
| `035`, `036`, `037` | `salamander` | Separate arcade region variants |
| `040` | `salamander2`, `salamander2cnv` | Separate arcade regions; converted graphics/PCM only |
| `050` | `nes` | VS Gradius cartridge |
| `060` | `salamander3` | Native C++; archive asset overlays, not a ROM backend |
| `010` | Collection shell configuration | No cartridge |

The named Gradius/Gradius II start and training `.bin` members are state
snapshots, not cartridge images. Representative decoded files begin with
`VCQS`: Gradius start/training are each 338,384 bytes, and Gradius II start is
657,054 bytes. They are not eligible for cartridge growth.

## Exact cartridge and package identity

Member: `system/roms/VS_Gradius_patch.nes.m` (MDF wrapper); decoded size:
131,088 bytes.

Source/baseline SHA-256:
`c07e0c8b17b7e4db5e2580251b1b42eaad4a62758486c7721c1047135c7f71c8`

Original header:
`4E 45 53 1A 04 08 B1 49 00 00 00 00 00 02 00 05`.

This is the collection's NES 2.0/VRC1 adaptation, not a guessed retail VS ROM:
mapper 75, 64 KiB PRG, 64 KiB CHR and original VS console/palette/input metadata.
Title `050/config/title_prof.psb.m`, `ARCADEVS`, selects `arch=nes`,
`country=us` and `roms/VS_Gradius_patch.nes`.

| Folder under `mods\` | Backend | Manifest game |
|---|---|---|
| `VsGradius\ARCADEVS` | `nes-rom` | `vs-gradius-nes-us` |

Packages: `mods\VsGradius\ARCADEVS\<package>\ketchup.json`.
The existing `[Ketchup] Enabled` option defaults off; restart after package changes.
Source and baseline pins refer to complete decoded iNES bytes before native
separation/copying, not PRG alone or an arcade snapshot.

## Native boundaries and ownership

Addresses are VAs; subtract `0x140000000` for RVA.

| Entry | VA | Contract |
|---|---|---|
| NES machine creation | `0x1405283F0` | Allocates original core/RAM/devices |
| NES archive load | `0x140528D90` | x64 `(machine, archive)`; header-derived lengths and native VS setup |
| NES machine destruction | `0x140528810` | Frees native PRG, CHR, mapper and remaining owners |
| Archive peek | `0x1400F5BD0` | RCX reader, RDX count, R8 output pointer |
| PRG reset/16 KiB mapping | `0x140529C60`, `0x140529F60` | Allocated-length-derived fixed banks and masked offsets |
| PRG bus publication | `0x14052A070` | Publishes current native-owned 8 KiB windows to CPU bus |
| Mapper creation | `0x14052A780` | Original table at `0x1445D1570`, including mapper 75 |
| Mapper 75 command | `0x14052C1F0` | Original PRG/CHR/mirroring behavior |
| VS palette construction | `0x14052D610` | Selects native palette from original VS header-derived state |
| VS controller reads | `0x14052A100` | Original player swapping, coin/DIP and serial input behavior |
| M6502 accelerator initialization | `0x140116970` | Native checksum selection and allocated-length-derived PRG page tables |

The content reader slot is archive offset 56. Its 88-byte layout matches the
shared scoped binding: buffer 32, available 48, offset 56, block 64, remaining
72, blockOffset 80, position 84. This is the normal x64 ABI, not the private
Win32 caller-cleaned bridge.

The loader allocates PRG at machine offset 24, copies synchronously and publishes
its owned pointer/length. Temporary CHR is copied into PPU-owned storage at
offset 144 and released. Native destruction frees these allocations. Ketchup's
prepared vector/replacement reader exist only through native load, while the
original reader advances by original source length. Native calls remain outside
preparation catches and are never retried.

## Growth and preserved VS behavior

Fixed-size edits retain 131,088 bytes. Admitted growth doubles PRG from 64 to
128 KiB, inserts it before the unchanged 64 KiB CHR and sets header byte 4 to 8,
producing 196,624 bytes. Mapper 75 writes three native 8 KiB PRG selectors whose
offsets mask against allocated length; reset derives fixed windows from length.
The upper doubled banks are addressable without changing mapper.

All other header bytes are protected, including NES2/VS flags at byte 7,
palette selection at byte 13 and input expansion behavior at byte 15. Native
palette setup and VS controller swapping/coin/DIP paths remain unchanged.
CHR geometry, mirroring, mapper and save identity cannot change.

The loader computes a big-endian-word sum of the first 8 KiB PRG:
`0x19B51C3E` for the pinned source. Accelerator registration/selection stays
native; native page allocation derives from owned PRG length, not prepared
storage. The real growth proof preserves this checksum and original code/data.
Authoring code replacements must account for the original native accelerators;
this adapter does not provide custom accelerator/trap overrides.

Packages independently start from the same baseline and reject conflicting
writes. Growth requires one enabled package; shrinking/unsupported geometry
reject. Missing roots/no packages/disabled packages retain original loading.
Invalid roots, unsupported source/package metadata, cache corruption and
preparation failures reject with explicit logs.

Cache: `ketchup-cache\gradius\<key>.ktcart`; magic `KTGRD001`; compiler version
`Ketchup Gradius Origins VS cartridge v1`. Shared checked/atomic publication
validates compiler key, payload digest and final image policy.

## Completed automated verification

- Win32/x64 Gradius, BC1 NES and Namco Vol.2 suites passed. Gradius tests cover
  composition/conflicts, compact growth, cache corruption and reader lifetime.
  Every protected header byte is individually tested for rejection; VS
  palette/input metadata survives admitted growth.
- The actual authoritative source digest, size and complete header match the
  production profile/fixture.
- Loader RVA `0x528D90` and peek RVA `0xF5BD0` patterns are unique in the supplied
  native image whose code matches IDA.
- Both architecture compilers passed baseline/fixed/grown modes: six actual-ROM
  package/compiler proofs, identical across architectures. Independent byte
  comparisons checked original PRG, inserted PRG, unchanged CHR, complete
  protected header and output length.
- Baseline/fixed/grown proof BPS sizes were 26/31/**33 bytes**, respectively.
  Growth retained the native first-8-KiB checksum.
- Release builds passed without pre/post deployment events: Win32 2 warnings,
  x64 77 warnings, zero errors. Warning origins were not classified.
- Fourteen verified native functions were named and five ownership/VS comments
  appended; the active database was saved without patching native bytes.
- Startup, project/filter, CMake, CI and README wiring are present. No proprietary
  fixture was exported; no installed executable/DLL/configuration/log was
  overwritten and no game was launched.

## Deferred acceptance

Still required: runtime entry guards against the installed game's loaded native
view; real hook/cold-cache/warm-cache publication; original-native baseline,
fixed and grown cartridge execution; reachable added banks; VS palette, player
swapping/coin/DIP input, native accelerators, replay/training/ranking modes,
title switching/reset, save-state compatibility and disabled/no-package/error
paths. Other arcade/original boards require separate contracts/adapters.

Compiler proofs and builds do not establish native execution or live acceptance.

# Namco Museum Archives Vol.2 native cartridge contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Build hashes/RVAs below are offline evidence, not live pins; guest source identities remain strict.

The experimental Win32 adapter covers all eleven decoded NES cartridges,
including Gaplus. Original-native execution and live acceptance remain
deferred. Nine sources admit PRG doubling; Pac-Land and Dig Dug II remain
fixed-size at NROM's 32 KiB CPU window.

## Executable and archive identity

Installed input:
`I:\Steam\steamapps\common\NAMCO MUSEUM ARCHIVES Vol 2\NMA2.exe`

SHA-256:
`a18078c7af776aa0924688f974952dc849156eeb437ecf6c05e76cc542ab9310`

Architecture: Win32; preferred/IDA base: `0x400000`; file size: 2,718,864 bytes.
The installed executable and attached database hashes match. All 1,893,179
native `.text` bytes match the database and Vol.1's installed executable
exactly; the 21-entry mapper table at `0x5E5850` also matches Vol.1.

This is evidence for sharing the native glue in
`src\ketchup\backends\ketchup_namco.cpp`, not for reusing Vol.1 source policies. The
two volumes retain distinct executable pins, profile tables, package roots,
cache directories, compiler keys and cache magic.

The authoritative index is decoded from `windata\alldata.psb.m`: 25,795 decoded
bytes and 317 entries in the 43,145,216-byte `windata\alldata.bin`. No plaintext
index was present or needed. Native setup at `0x402540` independently confirms
the MDF filename-prefix/64-byte stream configuration. Every source member was
decoded using its own basename, with the existing archive helper unchanged.
Production consumes the native archive's already-decoded cartridge input.

Source and baseline hashes identify complete original iNES bytes, before
PRG/CHR separation or native-owned copying. No proprietary ROM fixtures were
exported.

## Exact sources

Members are under `system/roms`; the MDF suffix `.m` is omitted below.
Rows follow GAME000 through GAME010 in `013/config/title_prof.psb.m`.

| Folder under `mods\` | Source member | Bytes | SHA-256 |
|---|---|---:|---|
| `Namcot\GAME000` | `Galaga_jp.NES` | 24592 | `c853aaa77dd5f4c4d85cf7fa5028fe0f6102aa736ddb7d81a7381d7d148e9325` |
| `Namcot\GAME001` | `Battle_City_jp.NES` | 24592 | `95231e00d66b5c718f9832fc9850564f21662bad2da7b08e2f80be88f1cd2005` |
| `Namcot\GAME002` | `Pac_Land_jp.NES` | 40976 | `a6913a167a24cf433a867f0b3cdc2948cbb433920c1c9583c98876848bc6325b` |
| `Namcot\GAME003` | `Dig_Dug_II_jp.NES` | 40976 | `00825457cc143cdad7e288bf3591248c88898f2806cfa443c74b0b8ab138cd38` |
| `Namcot\GAME004` | `Super_Xevious_Gump_no_Nazo_jp.NES` | 163856 | `479622e78926a0a475e84615b792b95e633031b9bb28842f6071ffbe1b0c3db3` |
| `Namcot\GAME005` | `Mappy_Land_jp.NES` | 163856 | `7358d3fe08acedff3534b7211a0770cc66c7a3ba363c26b744425faeeb9088a2` |
| `Namcot\GAME006` | `Legacy_of_the_Wizard_us.NES` | 196624 | `18d7c43781a9a88c24e1490d70901668dccfe4e9ffdb426e5df5a2b6908625c5` |
| `Namcot\GAME007` | `Rolling_Thunder_jp.NES` | 262160 | `d9db6b2f74485c7d1148c09dd0de27d1aac27edb7addc96572bc774e668f9c4f` |
| `Namcot\GAME008` | `Dragon_Buster_II_jp.NES` | 196624 | `39d02cf358e94f6433d78c27c9e7c99ce2a370294d9e3b1267e6d09f28cd593b` |
| `Namcot\GAME009` | `Mendel_Palace_us.NES` | 262160 | `8f088a40b067e9b941ea4defe2c20448df2930ccb68ec4e8c3734cdccb5a9f22` |
| `Namcot\GAME010` | `gaplus.NES` | 262160 | `2f66a8787c042ea8fed0023ebda73a6a9150bad905ce0a6517e5122c7f25c595` |

All menu country fields say `jp`, including the actual US Legacy of the Wizard
and Mendel Palace sources. Package identity follows source bytes, not labels.

## Native boundaries and ownership

Addresses are VAs; subtract `0x400000` for RVA.

| Entry | VA | Contract |
|---|---|---|
| NES registration | `0x46DAB0` | Collection `nes` M2EPI descriptor |
| Collection constructor | `0x472390` | cdecl `(context, source, length, extraInfo)`; low 12 extraInfo bits set native scanline offset |
| Machine creation | `0x4724A0` | Native NES, VRC6 and Namcot163 devices/core |
| Archive load | `0x472A70` | cdecl `(machine, archive)`; header-derived PRG/CHR lengths |
| Machine destruction | `0x472610` | Frees native PRG, mapper, CHR/core and remaining owners |
| Archive peek | `0x46F1C0` | ECX reader, EDX count, caller-cleaned stack output pointer |
| Mapper creation | `0x4754B0` | Native 21-entry table at `0x5E5850` |
| PRG reset/bank setters | `0x4730A0`, `0x473310`, `0x4732E0` | Owned-length-derived fixed banks and masked 8/16 KiB mapping |
| MMC3 command/PRG update | `0x473ED0`, `0x473C50` | Original bank switching, scanline IRQ and RAM paths |
| Namcot163 command | `0x474570` | Original Rolling Thunder banking/audio/internal RAM |
| Mapper 88 command/PRG update | `0x475290`, `0x475110` | Original Dragon Buster II mapper and owned-length-derived final banks |
| Copied CHR creation | `0x477710` | Native allocation/copy, mirroring and PPU ownership |

The archive's content reader is at offset 28 and has the verified 48-byte
Win32 layout. Peek returns with plain `ret`; the loader pushes the output
pointer at `0x472ADB`, calls at `0x472ADC` and cleans four stack bytes at
`0x472AE1`. Use `CartridgeHost::PeekCallerClean`, not three-declared-argument
Microsoft `__fastcall`.

Native load rounds and allocates PRG, copies it synchronously, initializes
native-owned CHR, creates the original mapper and resets its banks. The scoped
prepared vector/replacement reader live only through this call. The original
reader advances by original source length; the replacement exposes prepared
length. Native destruction remains responsible for native allocations.
Original native calls stay outside preparation catches and are never retried.

## Growth and preserved semantics

| Sources | Mapper | PRG policy | CHR |
|---|---:|---|---:|
| Galaga, Battle City | 0 / NROM | 16 to 32 KiB | 8 KiB |
| Pac-Land, Dig Dug II | 0 / NROM | Fixed 32 KiB only | 8 KiB |
| Super Xevious, Mappy-Land | 4 / MMC3 | 128 to 256 KiB | 32 KiB |
| Legacy of the Wizard | 4 / MMC3 | 128 to 256 KiB | 64 KiB |
| Mendel Palace, Gaplus | 4 / MMC3 | 128 to 256 KiB | 128 KiB |
| Rolling Thunder | 19 / Namcot163 | 128 to 256 KiB | 128 KiB |
| Dragon Buster II | 88 | 128 to 256 KiB | 64 KiB |

Mapper 88 uses byte PRG selectors at mapper offsets 30/31, masked against
native-owned PRG size, with the final two banks derived from length shifted
by 13. It admits the doubled Dragon Buster II PRG without changing CHR or
mapper. MMC3 likewise derives fixed banks from length; Namcot163 selectors
admit Rolling Thunder's doubled PRG. NROM has no additional bank registers:
Pac-Land and Dig Dug II cannot expose a larger allocation without an explicit
mapper-changing feature.

All eleven sources support fixed-size edits. Admitted growth inserts PRG before
the original CHR and updates iNES byte 4. CHR geometry, mapper/mirroring,
trainer/save and other protected header bytes remain unchanged. Shrinking and
unsupported geometry reject. Packages independently start from the same
baseline; conflicting writes reject; growth requires one enabled package.

Rolling Thunder GAME007 preserves `sram_support=false` and its Namcot163
sound filter/preamp settings. Gaplus preserves its original battery flag and
native MMC3 RAM/save ownership. Original controller/options/extraInfo, global
sound settings, post-reset `setMemoryPatch` and SRAM capture/apply remain
native. No title-specific patch/trap/ROM override was found in
`013/script/title_standalone.nut.m`.

Packages: `mods\Namcot\GAMExxx\<package>\ketchup.json`, backend `nes-rom`.
Manifest game slugs/setup are in the [collection notes](../Ketchup-collections.md#namco-museum-archives-vol2-packages).
The existing `[Ketchup] Enabled` option defaults off; restart after changing packages.
Unsupported executable hashes/architectures do not activate hooks. Missing
roots, no packages and disabled packages retain original loading. Invalid roots,
unsupported sources/packages and preparation errors reject with explicit logs.

Cache: `ketchup-cache\namco2\<key>.ktcart`, magic `KTNM2001`, compiler version
`Ketchup Namco Archives Vol.2 cartridges v1`. Shared checked/atomic publication
validates compiler key, payload digest and final image geometry, explicitly
rejecting corruption. Vol.1's existing cache identity remains unchanged.

## Completed automated verification

- Both architecture Vol.2, Vol.1, Anniversary and Contra suites passed.
  Coverage includes composition/conflicts, growth/fixed-only policies, cache
  corruption and scoped reader lifetime. Win32 repeatedly exercises the
  caller-cleaned native peek stub.
- Additional Vol.2 checks verify distinct volume compiler/cache keys and
  disjoint release/source pins.
- All eleven production digests and lengths match decoded original sources.
- Both installed-PE `.text` signatures are unique and match loader RVA
  `0x72A70` and peek RVA `0x6F1C0`.
- Both architecture compilers passed 22 baseline, 22 fixed-edit and 18 grown
  actual-source cases: **62 successful cases**. Four additional Pac-Land/
  Dig Dug II growth attempts rejected with the expected unsupported BPS
  target-size error.
- Independent comparisons checked original PRG, inserted PRG, unchanged CHR,
  header byte 4/other header bytes and final length. Output was identical
  across architectures. Each tested PRG doubling used a **33-byte BPS patch**.
- Both Release DLL builds passed with pre/post deployment events disabled:
  Win32 2 warnings, x64 75 warnings, zero errors. Warning origins were not
  classified.
- Twenty verified native functions were named, eight contract comments appended
  and the active database saved in place. The missing MMC3 function definition
  was restored from its native table entry; no executable bytes were patched.
- Startup, project/filter, CMake and CI wiring are present. No installed
  DLL/configuration/log was overwritten and no game was launched.

## Deferred acceptance

The final cross-console pass must still exercise original-native execution of
the generated cartridges, real hook/cold-cache/warm-cache publication, gameplay
and reachable grown banks on all titles, title switching/reset, controllers,
MMC3 IRQ behavior, Rolling Thunder audio/save policy, Gaplus save RAM,
save-state compatibility, and disabled/no-package/error paths in both volumes.

Compiler proofs and DLL builds do not establish original-native execution or
live acceptance.

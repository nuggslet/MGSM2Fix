# Ketchup collection notes

What Ketchup supports in each collection, with links to each one's developer notes.

## Getting started

All Ketchup support is off by default. In **MGSM2Fix.ini**:

- `[Ketchup] Enabled = true` turns on mod packages for every collection below:
  console and arcade ROMs, PSX discs and DS resources.
- `[Ketchup] AssetOverlays = true` separately turns on
  [archive asset overlays](#archive-asset-overlays), which replace or add
  individual files inside the game's archives.

Packages use the version-1 `ketchup.json` format described in
[Making Ketchup mod packages](Ketchup-packages.md), which also lists the
[package folder and game ID](Ketchup-packages.md#where-packages-go) for every
title. Restart the game after changing settings or packages; there is no
hot reload.

## Native backend coverage

The mod package and cache mechanism is shared, but each collection's native
support is added and checked separately; not every emulator M2Fix runs is
covered. Developers can find the test cases in the
[acceptance checklist](dev/Ketchup-v2-acceptance.md).

| Collection | What can be modded |
|---|---|
| Standalone MGS1 | PSX disc, RAM and resource packages |
| Vol.1 Bonus Content (BC1) | NES Metal Gear JP/US and Snake's Revenge |
| Vol.2 Bonus Content (BC2) | Ghost Babel GB cartridges |
| Castlevania Dominus | Three title-specific DS resource backends; original Haunted Castle fixed-size program/graphics/audio regions; Revisited archive assets only |
| Castlevania Anniversary | NES, GB, SNES and Mega Drive cartridges |
| Castlevania Advance | GBA and its separate SNES host |
| Operation Night Strikers CS Pack | SMS, NES, HiROM SNES and Mega-CD data-track packages |
| Operation Night Strikers arcade | Night Striker, Space Gun, Operation Wolf and Thunderbolt program/graphics/audio ROMs across 18 routes |
| MGS4's MGS1 flashback | Not supported; existing M2Fix enhancements retained |
| Contra Anniversary | NES, GB, SNES and Mega Drive cartridges; five Contra/Gryzor/Super Contra arcade routes with fixed-size program/graphics/audio regions |
| Ray'z Arcade Chronology | F3 RayForce, FX RayStorm and G-Net RayCrisis fixed-size region packages |
| Darius Cozmic Arcade | Darius/Darius II/Sagaia fixed-size program regions and all five Gaiden F3 regions |
| G-Darius HD | Consumer PSX boot-RAM/raw-disc and arcade/V2/exhibition fixed FX regions |
| Gradius Origins | VS Gradius NES cartridge; 19 fixed-size arcade routes, including Bubble media and converted Salamander II graphics/PCM; Salamander III archive assets only |
| Namco Museum Archives Vol.1 | Eleven NES cartridges, including Pac-Man Championship Edition |
| Namco Museum Archives Vol.2 | Eleven NES cartridges, including Gaplus |

## Ray'z arcade region packages

Packages live in `mods\RayForce\ARCADERF\<package>\ketchup.json`,
`mods\RayStorm\<package>\ketchup.json`, or
`mods\RayCrisis\<package>\ketchup.json`; RayStorm and RayCrisis packages apply
to both the original and arrange versions.

Use backend `arcade-roms` with resource-local patches against decoded
`cpu.bin`/sound/graphics regions, FX ROM/boot RAM, or G-Net card/boot RAM.
Regions must preserve their exact lengths; audio, BIOS, snapshots, indexes
and the G-Net placeholder ROM are excluded.

Changed code-bearing regions select the affected CPU's native generic
instruction decoder instead of game/library accelerators. This policy lasts
through reset. Unchanged CPUs retain their accelerators. Generic execution can be slower.
See [regions, manifest examples and developer notes](dev/Ketchup-Rayz-verification.md).

## G-Darius arcade region packages

Use `mods\GDarius\ARCADE\<package>\ketchup.json`,
`mods\GDarius\ARCADEV2\<package>\ketchup.json`, or
`mods\GDarius\EXHIBITION\<package>\ketchup.json`. These are separate from the PlayStation (`CONSUMER`) packages.

Backend `arcade-roms` patches `/ram.le32.bin` and `/rom.le32.bin` at their
exact native lengths. Opus audio is not exposed. Code-bearing changes use the custom CPU's native generic
decoder, which can be slower.
See [sources, manifests and developer notes](dev/Ketchup-GDarius-verification.md#arcadev2exhibition-fx_101-contract).

## Darius Cozmic Arcade region packages

The nine title routes and sources are listed in
[the Darius developer notes](dev/Ketchup-Darius-verification.md).

Backend `arcade-roms` supports exact-size `/main.bin` and `/sub.bin` for
Darius, `/main.bin` for Darius II/Sagaia, and `/cpu.bin`, `/sub.bin`,
`/spr1.bin`, `/spr2.bin`, `/pcm.bin` for Gaiden. Classic graphics/audio are
not exposed. Author classic patches against embedded source bytes before
native word swapping; required Darius II boot-fixup ranges cannot be changed.
Changed programs run on a generic CPU core, which can be slower.
This does not add new UI versions.

## Operation Night Strikers arcade region packages

All four base arcade boards are supported, with packages kept separate from
CS Pack console packages. The 18 title directories, identities and sources are in
[the arcade developer notes](dev/Ketchup-Night-Strikers-arcade-verification.md).

Backend `arcade-roms` supports fixed-size program, graphics, sprite-map,
road and audio ROM regions. Author patches against the embedded source
bytes, not native swapped/decoded buffers; Night Striker EU's sound source is
encoded. Required native program fixups and Thunderbolt sprite-map bounds are
protected. This does not enable ROM growth or add UI versions.

The game executable on disk is never changed. Changed main/sub programs turn off idle-loop speedups for that CPU, which can be slower.

## Gradius Origins arcade region packages

The 19 routes, manifest identities and exact source representations are listed in
[the arcade contract](dev/Ketchup-Gradius-arcade-verification.md).

Backend `arcade-roms` supports fixed-size guest program/data, graphics and
chip-audio sources for Gradius I/II/III, Salamander/Life Force/Salaforce and
ordinary Salamander II. Bubble uses its real `/bubble.bin` media records, not
unused main/boot ROM buffers. Native Gradius II startup-fixup bytes are
protected from conflicting patches. Modified program-bearing Gradius I/II
regions cold boot instead of loading stock quick-start RAM; this can restore
original boot/warmup time. No-op and Z80-only changes retain quick start.

Changed programs use native generic CPU decoding where needed. Converted
Salamander II supports only `/pcm.bin`, `/sprites.bin` and `/tiles.bin`, not
translated native program edits; its graphics are native decoded pixels.
Native M2 enhanced sample tables are not exposed as chip PCM. Salamander III
uses the independent archive overlays below for `smd3/...` assets, not a ROM
code backend. This does not add ROM growth or UI versions.

## Contra Anniversary arcade region packages

Packages live under `mods\ContraAc\<version>\<package>\ketchup.json` or
`mods\SuperContraAc\<version>\<package>\ketchup.json`.
[The arcade contract](dev/Ketchup-Contra-arcade-verification.md) lists all five
Contra Japan/USA, Gryzor Europe and Super Contra Japan/USA routes, exact regions
and source identities.

Backend `arcade-roms` supports fixed-size programs, graphics, lookup tables
and chip audio. Contra exposes separate `/main-banks.bin` and `/main-fixed.bin`,
not an invented contiguous main ROM. Super Contra exposes `/main.bin`.
ROM growth, graphics/audio import and new UI versions
are not included. The separate cartridge adapter is unchanged.

## Dominus Haunted Castle region packages

Original Haunted Castle packages live under
`mods\DraculaAc\<package>\ketchup.json`.
[The Dominus arcade contract](dev/Ketchup-Dominus-arcade-verification.md)
lists the seven exact program/graphics/lookup/chip-audio regions and source
identity. Japan/USA/Europe menu choices share one embedded board.

Haunted Castle Revisited is a native C++ game, not another guest-ROM backend.
Use `[Ketchup] AssetOverlays` instead: JSON for Squirrel-consumed `099/...`
frontend roots, complete raw decoded members for native `remake/...` assets.
ROM growth, native-code patching and image/audio import are not included.

## Archive asset overlays

`[Ketchup] AssetOverlays` loads replacement or additional archive **members**, independently of console patch packages. It does not replace
the entire `alldata.bin` container and does not modify installed `windata` files.

Mirror the logical resource path under a named package:

```text
mods\ALL\my-mod\json\system\config\system_prof.psb.json
mods\ALL\my-mod\raw\system\roms\example.bin
```

`mods\ALL` is created when the game starts. Mod packages can carry the same
`json\`/`raw\` layout in an `"assets"` folder; in a game's mod folder it is
used only while that game runs. See [Assets](Ketchup-packages.md#assets).

Package names use lowercase letters, digits, `.`, `_` or `-`. JSON files append
`.json` to the original logical resource name. Raw files use the original name
without the archive's MDF `.m` wrapping suffix.

JSON replaces the **complete decoded root**, not individual keys. Use the decoded
JSON from MArchiveBatchTool as the starting point. Objects and arrays become
ordinary Squirrel tables and arrays; strings, booleans and null retain their
types. Integer values must fit signed 32-bit Squirrel integers, and floating
values must fit Squirrel floats. JSON is limited to 32 MiB, 1,048,576 values and
128 nested levels. Mod paths must not contain links or reparse-point directories.
`Resource.find` still respects native loading completion and errors. Its JSON
replacement exposes `root`; native PSB/binary methods are not emulated.

For assets that cannot be represented as JSON, use the **decoded binary member
bytes** instead. Raw inputs are snapshotted into a checksum-verified
`ketchup-cache\assets` file. The game reads that file in place of the archive member. MDF decoding is skipped because the replacement is already decoded. Raw members may change length within the native asset's
own format constraints; this does not relocate offsets embedded inside that
format or create a new console-resource growth contract. Raw inputs are limited
to 256 MiB. The game folder's path must only use characters from your Windows ANSI code page.
Ranged reads also redirect decoded members and validate the original
offset/length against replacement size. A zero length retains the native
whole-file-length convention; slicing MDF-wrapped byte ranges is rejected.
Direct console ROM/disc/DS readers outside these resource queues are not redirected;
use the corresponding console package backend for those sources.

Raw files may also **add** members that the archives do not contain. The game
only reads a file it is asked for, so a new file also needs something that names
it, such as a JSON replacement of the config that lists the path. Script
existence checks and size queries go through the same resolver, so they see
added files. JSON replacements require an existing member: add a new PSB as a
raw file instead.

Raw files hook the archive resolver of standalone MGS1, BC1, Ghost Babel,
Castlevania Anniversary/Advance/Dominus, Contra Anniversary, Namco Museum
Archives Vol.1/Vol.2, Gradius Origins, Ray'z Arcade Chronology, Operation Night
Strikers, G-Darius HD and Darius Cozmic Arcade. If a game's archive resolver can't be found, raw packages are rejected rather than guessed at. MGS 4's MGS 1 flashback is not supported.

Duplicate targets across packages, including simultaneous raw and JSON
replacements, are errors; package names do not silently decide precedence.
Malformed JSON, invalid paths, cache corruption and unsupported native profiles
are reported explicitly. Prepared raw cache inputs stay read-locked while the game runs.
When a console package is enabled, the `system\roms`, `alldata`
and `dlc` asset namespaces are conservatively reserved to that transaction.
Asset overlays in those namespaces reject rather than bypassing its source hashes
or mixing independently prepared baselines. Disabled packages/backends do not
reserve them; unrelated frontend assets remain compatible.

## G-Darius HD consumer PSX packages

Only the `CONSUMER` PSX mode is covered; arcade, V2 and exhibition `fx_101`
machines are unchanged.

Use packages with binary `patches` under:

| Root | Backend | Manifest game | Source |
|---|---|---|---|
| `mods\GDarius\CONSUMER\<package>\ketchup.json` | `psx-memory` | `g-darius-psx-jp-memory` | Decoded `ram.le32.bin`, exactly 2 MiB |
| `mods\GDarius\CONSUMER\<package>\ketchup.json` | `psx-disc` | `g-darius-psx-jp` | Collection's washed raw disc, 714,260,064 bytes |

Both share one folder, so each package must set its `backend` (or game).

RAM accepts PPF3/IPS/IPS32/BPS/xdelta but must retain its size. Disc PPF3/IPS/IPS32/BPS
actions are fixed-size positional patches; a whole-track xdelta requires
**one enabled package containing one patch**. Package xdelta checksums remain strict: author against the supported collection
source, not an assumed retail dump.

Whole-track patches may relocate/resize data files **within the original track**;
authors must update ISO records and any guest references. Appended sectors,
boot-file changes, MGS1 resource recipes, `files` actions and trap overrides are
not supported. Executing program changes use the separate RAM target; the
washed disc's boot header is stripped. RAM and disc targets are independent
transactions, not an atomic cross-target bundle.

The native rip omits `BGM/DUMMY.WAV` while its ISO still advertises that absent
allocation. The unchanged original record is retained, not treated as usable
capacity.

See [G-Darius verification](dev/Ketchup-GDarius-verification.md) for sources and native contracts.

## Namco Museum Archives Vol.1 packages

Place `nes-rom` packages under
`mods\Namcot\GAME000\<package>\ketchup.json` to `GAME010`.
Source and baseline hashes identify the decoded original iNES file.

| Folder under `mods\` | Manifest game |
|---|---|
| `Namcot\GAME000` | `galaxian-nes-jp` |
| `Namcot\GAME001` | `pac-man-nes-jp` |
| `Namcot\GAME002` | `xevious-nes-jp` |
| `Namcot\GAME003` | `mappy-nes-jp` |
| `Namcot\GAME004` | `dig-dug-nes-jp` |
| `Namcot\GAME005` | `tower-of-druaga-nes-jp` |
| `Namcot\GAME006` | `sky-kid-nes-jp` |
| `Namcot\GAME007` | `dragon-buster-nes-jp` |
| `Namcot\GAME008` | `dragon-spirit-nes-us` |
| `Namcot\GAME009` | `splatterhouse-wanpaku-graffiti-nes-jp` |
| `Namcot\GAME010` | `pac-man-championship-edition-nes` |

Xevious and Tower of Druaga already occupy NROM's complete 32 KiB CPU window:
extending them would require an explicit mapper-changing feature, not merely a
larger native allocation. Other admitted growth doubles PRG only, with the
updated iNES PRG count and unchanged CHR/mapper/save headers. Growth requires
one enabled package; fixed-size packages retain normal conflict-checked
composition. Namcot163 audio, save policy, controller/region
options and Sky Kid's scanline offset remain unchanged.
See [Vol.1 verification](dev/Ketchup-Namco1-verification.md) for sources
and native contracts.

## Namco Museum Archives Vol.2 packages

Place `nes-rom` packages under
`mods\Namcot\GAME000\<package>\ketchup.json` to `GAME010`.
Source and baseline hashes identify the decoded original iNES file.
Vol.1 and Vol.2 keep separate source profiles and cache identities.

| Folder under `mods\` | Manifest game |
|---|---|
| `Namcot\GAME000` | `galaga-nes-jp` |
| `Namcot\GAME001` | `battle-city-nes-jp` |
| `Namcot\GAME002` | `pac-land-nes-jp` |
| `Namcot\GAME003` | `dig-dug-ii-nes-jp` |
| `Namcot\GAME004` | `super-xevious-nes-jp` |
| `Namcot\GAME005` | `mappy-land-nes-jp` |
| `Namcot\GAME006` | `legacy-of-the-wizard-nes-us` |
| `Namcot\GAME007` | `rolling-thunder-nes-jp` |
| `Namcot\GAME008` | `dragon-buster-ii-nes-jp` |
| `Namcot\GAME009` | `mendel-palace-nes-us` |
| `Namcot\GAME010` | `gaplus-nes` |

Pac-Land and Dig Dug II already fill NROM's 32 KiB CPU window and cannot grow
without an explicit mapper-changing feature. Other admitted growth doubles PRG
only, retaining CHR geometry and all protected mapper/save headers. Growth
requires one enabled package; fixed-size packages compose with conflict checks.
The native mapper 88, MMC3 and Namcot163 banking, audio, save behavior and
controller options remain native, including Rolling Thunder's disabled SRAM
support and Gaplus's original battery flag.
See [Vol.2 verification](dev/Ketchup-Namco2-verification.md) for sources
and native contracts.

## Gradius Origins VS Gradius packages

Place VS Gradius `nes-rom` packages under
`mods\VsGradius\ARCADEVS\<package>\ketchup.json`, with manifest game
`vs-gradius-nes-us`. Source and baseline hashes refer to the complete decoded
`VS_Gradius_patch.nes` image.

Fixed-size edits and 64 to 128 KiB PRG growth are supported. CHR remains 64 KiB,
and the original NES 2.0 mapper, VS console/palette/input metadata and save
header must remain unchanged. Growth requires one enabled package; fixed-size
packages compose with conflict checks. VS controls and palette selection are unchanged.

The Gradius/Gradius II/Gradius III/Salamander/Salamander II/Salamander III arcade
and original-board routes are separate backends, not cartridge aliases. Their
named start/training `.bin` members are state snapshots, not growable ROM files,
and are not covered by this adapter. See the separate
[arcade region support](dev/Ketchup-Gradius-arcade-verification.md) for those
routes and Salamander III asset-only scope.
See [Gradius verification](dev/Ketchup-Gradius-verification.md) for the native
image/executable distinction, sources and native contracts.

## Contra Anniversary packages

NES, GB, SNES and Mega Drive cartridges are supported.

| Folders under `mods\` | Backend |
|---|---|
| `ContraFcJAPAN`, `ContraFcUSA` | `nes-rom` |
| `SuperContraFc\JAPAN`, `SuperContraFc\USA`, `SuperContraFc\EUROPE` | `nes-rom` |
| `ContraGb\JAPAN`, `ContraGb\USA`, `ContraGb\EUROPE` | `gb-rom` |
| `ContraSpiritsSfc\JAPAN`, `ContraSpiritsSfc\USA`, `ContraSpiritsSfc\EUROPE` | `snes-rom` |
| `ContraTheHardcoreMd\JAPAN`, `ContraTheHardcoreMd\USA`, `ContraTheHardcoreMd\EUROPE`, `ProbotectorMd\USA` | `md-rom` |

The source and baseline hashes both identify the decoded original cartridge,
before native byte swapping/copying. Menu aliases share the same source
identity; the supplied 60 Hz Probotector MD image is a separate release.
Fixed-size packages compose normally; growth requires exactly one enabled
package. NES permits PRG 128 to 256 KiB while retaining CHR and mapper geometry,
GB 128 to 256 KiB, LoROM SNES 1 to 2 MiB and MD 2 to 4 MiB. Expanded images must
update the relevant size/checksum fields without changing boot, mapper or save
hardware headers. Controller and region settings are unchanged.
Contra III US retains M2's explicit LoROM override for its unusual original
mapping byte; other SNES sources must still pass unambiguous autodetection.
The arcade Contra/Super Contra routes are not part of this cartridge adapter.
They use the separate [arcade region adapter](dev/Ketchup-Contra-arcade-verification.md).
See [Contra verification](dev/Ketchup-Contra-verification.md) for sources and native
contracts.

## Operation Night Strikers CS Pack packages

SMS, NES, SNES and Mega-CD versions are supported.

| Folders under `mods\` | Backend |
|---|---|
| `OpWolfSMS\NORMAL`, `OpWolfSMS\ANALOG` | `sms-rom` |
| `SpaceGunSMS\NORMAL`, `SpaceGunSMS\ANALOG` | `sms-rom` |
| `OpWolfFC` (shared) | `nes-rom` |
| `OpThunderSFC` | `snes-rom` |
| `NightStrikerMCD\NORMAL`, `NightStrikerMCD\ANALOG` | `megacd-disc` |

Cartridge offsets refer to the complete decoded shipped image, including the
NES header. SMS can double capacity: **256 to 512 KiB** for Operation Wolf,
**512 KiB to 1 MiB** for Space Gun. NES permits **128 to 256 KiB PRG**, preserving
CHR geometry and mapper 33 (JP) or 1 (US). Thunderbolt is a **1.25 MiB HiROM**
image, not LoROM, and can expand to its nominal **2 MiB** capacity. Growth
requires exactly one enabled package and valid size/checksum fields.
Unmodified Space Gun's stale SMS capacity nibble is deliberately accepted.

Mega-CD patch offsets instead refer to the **decoded 2048-byte-sector data
track**, initially 13,588,480 bytes. `source_sha256` is the hash of the original `.mcd`
container; `baseline_sha256` is the hash of that decoded data track. PPF3/IPS/IPS32/BPS/xdelta
packages can modify it or grow it up to twice its original sector count.
Ketchup rebuilds the native encrypted/Zstandard container, adjusts block offsets
and audio-track LBAs, and preserves BIOS, audio metadata and encoded audio.

Authors must supply valid expanded guest data, code, banks and filesystem
metadata. Mega-CD packages are not raw `.mcd`, BIN/CUE or audio-track patches,
and do not automatically relocate ISO files. Arcade versions and unlisted
alternate cartridges are outside this adapter. Errors reject preparation with
explicit logging and original loading preserved.
See [native boundaries, sources and developer notes](dev/Ketchup-Night-Strikers-verification.md).

## BC1 NES cartridge packages

Packages use the same `ketchup.json`, dependencies,
conflict handling and PPF3/IPS/IPS32/BPS/xdelta assets as the other cartridge backend.
Offsets include the complete 16-byte NES header; this is not a headerless PRG patch.

| Folder under `mods\MetalGearBonus` | Manifest backend |
|---|---|
| `MetalGear_fc` | `nes-rom` |
| `MetalGear_nes` | `nes-rom` |
| `SnakeRev_nes` | `nes-rom` |

Source and baseline hashes identify the collection's own decompressed cartridge,
not an arbitrary retail dump. Normal collection boot patches change RAM and
remain untouched.

Fixed-size packages compose. With exactly one enabled package, PRG can grow
from 128 to **256 KiB**, and the cartridge can switch to another mapper the
collection runs (1 to 4: MMC1, UxROM, CNROM or MMC3), e.g. a UxROM-to-MMC3
conversion. Mirroring, battery and NES 2.0 submapper bits may change only with
the mapper; CHR size, four-screen, trainer and other header bytes stay
unchanged. BPS/xdelta source copies can insert banks and move the CHR tail
without a giant positional patch. Authors must provide a valid expanded or
converted ROM, including placement of fixed-bank code/vectors; Ketchup does not
relocate guest code automatically. Other mappers, CHR growth, trainers, ROM
shrinkage and other collections are unsupported. MMC3 starts its CHR bank
registers at 0, 2, 4, 5, 6, 7, as other emulators do, so conversions that keep
CHR RAM and never set those registers display correctly.

Malformed packages or caches reject the whole title transaction before native
publication, with an explicit error and original loading preserved. Disabled,
unsupported game versions and absent packages retain normal loading.
See [BC1 NES verification and package contract](dev/Ketchup-NES-verification.md).

## Castlevania Anniversary cartridge packages

NES, GB, SNES and Mega Drive cartridges are supported.

| Folders under `mods\` | Manifest backend |
|---|---|
| `AkumajouDraculaFc\JAPAN`, `AkumajouDraculaFc\USA` | `nes-rom` |
| `AkumajouDracula2Fc` | `nes-rom` |
| `AkumajouDensetsuFc\JAPAN`, `AkumajouDensetsuFc\USA` | `nes-rom` |
| `BokuDraculaKunFc\JAPAN`, `BokuDraculaKunFc\USA` | `nes-rom` |
| `DraculaDensetsuGb\JAPAN`, `DraculaDensetsuGb\USA` | `gb-rom` |
| `DraculaDensetsu2Gb\JAPAN`, `DraculaDensetsu2Gb\USA` | `gb-rom` |
| `AkumajouDraculaSfc\JAPAN`, `AkumajouDraculaSfc\USA` | `snes-rom` |
| `VampireKillerMd\JAPAN`, `VampireKillerMd\USA` | `md-rom` |

Use the collection's complete decompressed cartridge as the source, including
the 16-byte NES header; SNES images have no copier header, and Mega Drive images
use normal big-endian byte order, **before** M2's native word swap. Source and
baseline hashes are identical at these boundaries and are recorded per release.
Normal collection boot-time RAM fixes remain unchanged.

Fixed-size packages compose using the existing PPF3/IPS/IPS32/BPS/xdelta
machinery. Exactly one enabled package may double original ROM capacity, or
**PRG only** on NES. CHR, mapper, save hardware and protected boot headers stay
unchanged. GB/SNES/MD growth requires corrected size/end fields and checksums.
SNES output must remain unambiguously non-interleaved LoROM: a second valid
header can confuse M2's detector and is rejected before publication. Authors
remain responsible for valid guest code, vectors and bank placement.

Expanding a cartridge needs only a small BPS patch (33-52 bytes in the
examples), not a megabyte-sized positional patch. Nothing is installed
automatically. See [the native contract and reproduction commands](dev/Ketchup-Anniversary-verification.md).

## Castlevania Advance cartridge packages

GBA and SNES versions are supported.

| Folders under `mods\` | Manifest backend |
|---|---|
| `DracuraCircleofMoonGba\JAPAN`, `DracuraCircleofMoonGba\USA`, `DracuraCircleofMoonGba\EUROPE` | `gba-rom` |
| `CastleVaniaByakuyaGba\JAPAN`, `CastleVaniaByakuyaGba\USA`, `CastleVaniaByakuyaGba\EUROPE` | `gba-rom` |
| `CastleVaniaAkatsukiGba\JAPAN`, `CastleVaniaAkatsukiGba\USA`, `CastleVaniaAkatsukiGba\EUROPE` | `gba-rom` |
| `DracuraXXSfc\JAPAN`, `DracuraXXSfc\USA`, `DracuraXXSfc\EUROPE` | `snes-rom` |

Use the collection's complete decompressed source, not a retail ROM or the MDF
container. Despite their filenames, the GBA `.patch_*.bin` assets are complete
8 MiB images. Source/baseline hashes are identical **before** native copying and
any native instruction optimization.

Fixed-size packages compose. Exactly one enabled package may grow GBA from
**8 to 16 MiB**, or Dracula X SNES from **2 to 4 MiB**. GBA boot/identity bytes
`0x04..0xBF` and native FLASH1M save detection stay unchanged; the entry branch
may change. SNES retains its cartridge/save layout and requires corrected
capacity/checksum fields on growth, with no ambiguous extra layout header.
Authors remain responsible for guest code, RAM/save compatibility and the
collection's title-specific gadget assumptions. There is no automatic
relocation of guest code, save data or gadget addresses.

Nothing is installed or launched automatically. See [the Advance native and package contract](dev/Ketchup-Advance-verification.md).

## Ghost Babel cartridge packages

Install package directories under
`mods\MGBC2_GhostBabel\GhostBabel_EU` or `mods\MGBC2_GhostBabel\GhostBabel_JP`; each contains the same
`ketchup.json` package manifest and binary patch assets. The target
backend (`gb-rom`), game (`ghost-babel-gb-eu` or `ghost-babel-gb-jp`) and hashes are
taken from the folder when omitted.

Patches apply on top of the game's built-in ROM edits.
PPF3/IPS/IPS32/BPS/xdelta actions use byte offsets, not CD-sector addresses.
Controlled growth permits larger power-of-two MBC5 cartridges up to 8 MiB,
currently with exactly one enabled package. Only the ROM-size header byte
and valid checksums may change in an expanded cartridge's protected header;
mapper, title, boot and save-RAM layout remain unchanged. Fixed-size packages
retain their previous header restrictions. PSX resource actions are rejected.
Expanded packages must explicitly declare `native_trap_banks`. Copied native
trap sites need source/target bank mappings so the game's built-in callbacks
remain valid; an empty array is only for growth without relocated traps.
Original loading is unchanged when disabled or the game version is unsupported.
See [Ghost Babel installation notes](dev/Ketchup-GB-verification.md)
for more detail.

## Dominus DS resource packages

Resource packages are supported for **Dawn of Sorrow / DRA01**, **Portrait of Ruin /
DRA02** and **Order of Ecclesia / DRA03**. Install packages under the matching
`mods\DRA01DS`, `DRA02DS` or `DRA03DS` folder. Use backend `ds-files` and
game `dawn-of-sorrow-ds`, `portrait-of-ruin-ds` or `order-of-ecclesia-ds`, respectively.
The shared manifest supports resource-local PPF3/IPS/IPS32/BPS/xdelta actions.

Replacements are appended to the resource bundle and the index is updated, so unrelated resources don't move. Resource lengths stay
fixed except for the explicit `growth: "dra01-latin12-256"` contract: Dawn's
WIN Latin12 font can grow from 232 to exactly 256 records (6,032 to 6,656
bytes), with the selected index length updated too. Other fonts, titles and
resources cannot grow. Growth alone adds no text mapping. A separate opt-in
`ds_text` contract supports fixed-length English edits for five
Dawn 12px language-menu labels, with explicit tokens selecting appended slots.
It is not general Unicode or small-font support. Each title has its own preparation, cache and
host route, so a rejected package in one title does not affect the others.

See [DS installation and bounded font growth](dev/Ketchup-DS-verification.md).

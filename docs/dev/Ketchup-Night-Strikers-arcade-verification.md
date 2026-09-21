# Operation Night Strikers arcade ROM adapter contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Selected families recover registered factories, indexed ROM sources, converted mirrors and local copy witnesses.
Build hashes/RVAs below are offline evidence; ROM/source identities remain strict.

Experimental **Win32** native support covers Night Striker, Space Gun,
Operation Wolf and Thunderbolt across the eighteen shipped base arcade
routes. Program, graphics and audio sources are included in this pass.
Focused tests, non-deploying builds and actual-source preparation proofs pass;
native/gameplay acceptance remains deferred. No game was launched and no
installed executable, DLL or configuration was replaced.

This is fixed-size ROM editing, not arbitrary growth, new board variants,
whole-archive replacement, decoded image/audio import or complete validation
of arbitrary guest program behaviour. The independent
[CS Pack adapter](Ketchup-Night-Strikers-verification.md) retains its existing
SMS, NES, SNES and Mega-CD contracts.

## Image and inventory

Inspected executable: `Operation Night Strikers\OperationNightStrikers.exe`.
Preferred/IDA base: `0x400000`; SHA-256:
`a43d132c8c365367c0353cdfd88d53eec4200d1334db6e4b88920b1055dcc5e2`.
Subtract the preferred base from VAs below for production RVAs.

The current decoded base archive index contains 677 members;
`windata\alldata.bin` is 725,442,560 bytes. Its index wrapper is MZS/Zstandard,
not MDF/zlib. Inventory used that current decoded index, not a plaintext
snapshot. Profiles `030`, `040`, `050`, `060` describe the four arcade boards;
`020` is the shell. The arcade ROM sources are embedded in the executable,
not archive members. CS Pack media remains under `windata\dlc\3380600`.

All thirty-six distinct source extents were extracted through raw PE
RVA-to-file mapping and independently hashed against
[the production source descriptors](../../src/ketchup/backends/ketchup_night_strikers_arcade_rom.h).
None contains a host `IMAGE_REL_BASED_HIGHLOW` relocation. Every native
entry/witness byte guard and all thirteen guarded address operands were
verified against the raw executable; all thirteen operands have real HIGHLOW
relocations. Loaded guards use the actual module base.

## Packages and routes

Enable default-off `[Ketchup] Enabled = true`. Restart after changing
packages or options. The x64 build tests shared code and guarded startup,
**not** an x64 native adapter for this Win32 executable.

Package root:
`mods\<title>\<version>\<package>\ketchup.json`.
Cache root:
`ketchup-cache\night-arcade\<manifest-game>\<key>.ktarc`.

| Folder under `mods\` | Manifest game | Native arch | extra_info | Source/baseline SHA-256 |
|---|---|---|---:|---|
| `NightStriker\NIGHTSTRJ` | `night-striker-arcade-jp` | `nightstr` | 0 | `e5a61959f49d2f8d1f1d1d7bffb93db54c84194c58c70a620cc0f5d3f7c5f354` |
| `NightStriker\NIGHTSTRU` | `night-striker-arcade-us` | `nightstr` | 1 | `7964df924fa7c5e687d7dcac64dad70829bca12e301ee2da7fcb766938ad263b` |
| `NightStriker\NIGHTSTRW` | `night-striker-arcade-world` | `nightstr` | 2 | `69fb1cebdb2c14982bea7034b8d23777070b1cb4b0c261ed620b525dd4960c98` |
| `NightStriker\NIGHTSTRE` | `night-striker-arcade-eu` | `nightstr` | 3 | `832c30a6d4f072df2a50c8a250cd20a1b9518229196d733dccf9a55ae686c001` |
| `SpaceGun\ARCADE` | `space-gun-arcade-jp` | `spacegun` | 0 | `d090bd3c078a78b340540c7137b218aa2ce4c27dab5456b538145cef480b158b` |
| `SpaceGun\ARCADEUS` | `space-gun-arcade-us` | `spacegun` | 1 | `096c31719ae8b77dede04720289c52350b081fa5ff036cfc7728eed991273d42` |
| `SpaceGun\ARCADEEASY` | `space-gun-arcade-easy-jp` | `spacegun` | 4 | `18b2aaafd9c1af8efb016d0326d09ffb4e7cc32f0ddc84802cca3f6dbe843640` |
| `SpaceGun\ARCADEUSEASY` | `space-gun-arcade-easy-us` | `spacegun` | 5 | `44f95346bd2c2becf47d4a7dfd10e8e97bc1862b7276d3292be3dcf2f61a97ca` |
| `OpWolf\ARCADEJ` | `operation-wolf-arcade-jp` | `opwolf` | 0 | `445ce9e07888eaf8af6995b5f99814220e6f2be03ef0c4d90746bcc89c81a82a` |
| `OpWolf\ARCADEU` | `operation-wolf-arcade-us` | `opwolf` | 1 | `04979185fdec0e5dbe3d26e6a9b8d6cc26e8eb2ae0e8a5de03feb03b92e1792b` |
| `OpWolf\ARCADEEASY` | `operation-wolf-arcade-easy-jp` | `opwolf` | 5 | `75bce3f388fe25c6149afb22861266a038e81f9dae6656ccf0794e2bb6ed37c3` |
| `OpWolf\ARCADEEASYU` | `operation-wolf-arcade-easy-us` | `opwolf` | 6 | `eeae93bc5fec3525a1adb1d4554608d62ceb705a625d79c22f1de652a30510bb` |
| `OpThunder\ARCADE` | `operation-thunderbolt-arcade-jp` | `opthunder` | 3 | `f0969b65cc1f7c9a5223ef9d37165966ad8b30e9ce1a2154b869b3cbabb00802` |
| `OpThunder\ARCADEU` | `operation-thunderbolt-arcade-us` | `opthunder` | 4 | `9c630ccbc5b4a71f15ae7908ad276fee4100dc5ed289c4fd19b2accee0401569` |
| `OpThunder\ARCADEC` | `operation-thunderbolt-arcade-custom-jp` | `opthunder` | 7 | `996238996973f969c5c7bb3862b1e60f0e2b99f61481d3ab8f4d947b60512682` |
| `OpThunder\ARCADECU` | `operation-thunderbolt-arcade-custom-us` | `opthunder` | 10 | `45a7bb2885d3e7609515696f5030115142d1160dc704e63873202678fc8d3f98` |
| `OpThunder\ARCADEEASY` | `operation-thunderbolt-arcade-easy-jp` | `opthunder` | 8 | `01549f2840df11e0b4cf3beeb9b3c16684a9ec1768b89a4dc04abbee58972fe6` |
| `OpThunder\ARCADEEASYU` | `operation-thunderbolt-arcade-easy-us` | `opthunder` | 11 | `b97967fc907ee95d1818eef00a2387e5dd6b75cc202f37f0474cb4d871e18fc7` |

Identity hashes cover the manifest game and ordered name/length/digest list,
not just the main program or whole executable. Shared source bytes can have
different route identities. Existing `Ketchup Rayz regions v1` identity seed,
compiler identity and `KTRAY001` cache magic are deliberately preserved.

Example: `mods\NightStriker\NIGHTSTRJ\example\ketchup.json`:

```json
{
  "version": 1,
  "id": "night-striker-arcade-jp-example",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "arcade-roms",
    "game": "night-striker-arcade-jp",
    "source_sha256": "e5a61959f49d2f8d1f1d1d7bffb93db54c84194c58c70a620cc0f5d3f7c5f354",
    "baseline_sha256": "e5a61959f49d2f8d1f1d1d7bffb93db54c84194c58c70a620cc0f5d3f7c5f354"
  },
  "requires": [],
  "patches": [],
  "resources": [
    {
      "path": "/road.bin",
      "patches": [
        { "format": "bps", "file": "road.bps", "sha256": "<actual patch SHA-256>" }
      ]
    }
  ]
}
```

Replace the placeholder with the real patch digest. Top-level `patches`
stays empty. Resource-local BPS, xdelta, IPS/IPS32 and raw PPF3 use the shared
compiler. Every intermediate/final region preserves its exact length.
Growth/shrinkage, trap, DS-resource, ISO and whole-archive actions reject.

## Canonical regions

Package paths are the names below prefixed with `/`. Author against exact
embedded source bytes, before native adjacent-byte swapping, graphics
decoding and country/boot fixups. These are raw board ROM representations,
not screenshots, decoded tiles, WAV files or native RAM dumps. Individual
SHA-256 pins and variant source sets are authoritative in
[the ROM header](../../src/ketchup/backends/ketchup_night_strikers_arcade_rom.h).

### Night Striker

| Region | Source VA | Bytes |
|---|---:|---:|
| `main.bin` | `0x6EB130` | 524,288 |
| `sub.bin` | `0x76B130` | 262,144 |
| `sound.bin`, JP/US/world | `0x7AB130` | 131,072 |
| `sound.bin`, EU encoded | `0x6CB130` | 131,072 |
| `pcm-a.bin` | `0x84B130` | 1,048,576 |
| `pcm-b.bin` | `0x7CB130` | 524,288 |
| `sprites-a.bin` | `0xBCB130` | 2,097,152 |
| `sprites-b.bin` | `0x94B130` | 2,097,152 |
| `sprite-map.bin` | `0xB4B130` | 524,288 |
| `tiles.bin` | `0xDCB130` | 524,288 |
| `road.bin` | `0xE4B130` | 524,288 |

EU sound remains **encoded**: the native constructor applies its bit/address
permutation and inversion unless the existing native bypass flag is set.
The adapter neither changes that flag nor substitutes a decoded ROM pin.
Sprite-map IDs retain native fourteen-bit masking.

### Space Gun

| Region | Source VA | Bytes |
|---|---:|---:|
| `main.bin`, JP | `0xFCB2D0` | 524,288 |
| `main.bin`, US | `0xECB2D0` | 524,288 |
| `main.bin`, easy JP | `0x110B2D0` | 524,288 |
| `main.bin`, easy US | `0x118B2D0` | 524,288 |
| `sub.bin` | `0x104B2D0` | 262,144 |
| `pcm-a.bin` | `0x108B2D0` | 524,288 |
| `pcm-b.bin` | `0xF4B2D0` | 524,288 |
| `sprite-map.bin` | `0x120B2D0` | 524,288 |
| `sprites.bin` | `0x128B2D0` | 4,194,304 |
| `tiles.bin` | `0x168B2D0` | 524,288 |

Its four-MiB decoded sprite allocation admits every non-`0xFFFF` uint16
map index at sixty-four bytes per tile. `0xFFFF` remains the absent sentinel.
Space Gun has no separate exposed Z80 sound-program region.

### Operation Wolf

| Region | Source VA | Bytes |
|---|---:|---:|
| `main.bin`, normal JP/US | `0x178B840` | 262,144 |
| `main.bin`, easy JP/US | `0x17CB840` | 262,144 |
| `sound.bin` | `0x180D840` | 65,536 |
| `pcm.bin` | **`0x170B7A8`** | 524,288 |
| `gfx-a.bin` | `0x18DD840` | 524,288 |
| `gfx-b.bin` | `0x185D840` | 524,288 |

The PCM source starts at `0x170B7A8`, not the nearby `0x170B840` symbol.
Both native ADPCM callbacks index the former address with a `0x7FFFF` mask.
Graphics keep native copying and word conversion.

### Thunderbolt

| Region | Source VA | Bytes |
|---|---:|---:|
| `main.bin`, normal | `0x195DA60` | 524,288 |
| `main.bin`, custom | `0x1C5DA60` | 524,288 |
| `main.bin`, easy | `0x1ADDA60` | 524,288 |
| `sound.bin` | `0x1CDDA60` | 65,536 |
| `pcm-a.bin` | `0x1BDDA60` | 524,288 |
| `pcm-b.bin` | `0x19DDA60` | 524,288 |
| `sprite-map.bin` | `0x1D6DA60` | 524,288 |
| `sprites.bin` | `0x1DEDA60` | 2,097,152 |
| `tiles.bin` | `0x1FEDA60` | 524,288 |

Its two-MiB decoded sprite allocation admits indices `0..32767`.
Little-endian map entries `32768..65534` reject; `65535` is the absent sentinel.
The complete original map satisfies this bound. Output policy checks run
before cache publication **and** on verified warm-cache reads.

## Native publication and ownership

M2EPI registration is at VA `0x43B200`; this executable's descriptor has
create/destroy at **+32/+36**, not Darius's +28 create field. The four owning
creators use cdecl with four arguments; the fourth is `extra_info`.

| Board | Owning create VA | Owning destroy VA | Program-copy witness VA |
|---|---:|---:|---:|
| Night Striker | `0x4710C0` | `0x4700B0` | `0x47ADB9` |
| Space Gun | `0x4800D0` | `0x47F330` | `0x48231A` |
| Operation Wolf | `0x485620` | `0x4848A0` | `0x488433` |
| Thunderbolt | `0x48AAB0` | `0x489D30` | `0x48CC57` |

Preparation finishes before calling native creation once. A pinned ROM-data
view is published into the existing mapped source spans. Native constructors,
hardware maps, program conversion, graphics decoders and audio devices consume
their original source addresses. Copy witnesses compare every main/sub byte
against the selected output in native word order **before** country/boot
stores and functional CPU breakpoints rewrite program RAM.

This intentionally differs from a constructor-only substitution:

- Night Striker road rendering at `0x47DD90` directly reads `road.bin` during
  play.
- YM2610 construction at `0x514FE0` retains PCM pointers in the device.
- Wolf ADPCM callbacks at `0x487950`/`0x487960` directly read embedded PCM.

Consequently the source view remains alive throughout the native machine's
life, including reset, snapshot operations and audio release. The **owning**
destructor finishes before restoration; destroying only the inner board is
insufficient. Failed publication destroys the returned native owner before
restoring the view. Unrelated destruction does not restore a live view.

The frontend transition path `0x411DA0` stops existing activity, deletes its
previous `EmuConsole`, clears the console slot, then allocates the replacement.
`EmuConsole` destruction at `0x425190` invokes descriptor +36 for its machine.
The later initialization path `0x421D10 -> 0x421D90 -> 0x421EC0 -> 0x4253B0`
invokes descriptor +32. Thus ordinary title replacement tears down the
previous owner before creating the next. The adapter permits one live base
arcade ROM view; overlapping creation rejects rather than replacing borrowed
source data. This does not certify arbitrary simultaneous frontend instances
or gadget/replay combinations; those remain runtime acceptance checks.

Only pinned **non-executable `MEM_IMAGE` data** belonging to the main image
can be written. The writer verifies tracked bytes and lengths, acquires every
required writable page before copying any byte, and restores original
protection afterward. An acquisition failure restores acquired protections
and propagates an OS error. Protection-restoration failure logs critically
and terminates rather than claiming success with writable pages left behind.
Data-restoration failure rejects future creation until restart.

The disk executable, native instructions, metadata and source addresses are
unchanged. No per-byte Squirrel transfer, executable-code source patch or
manual Squirrel resource lifetime is introduced.

## Required native fixes and CPU policy

Protected offsets are **canonical source offsets before word swapping**:

| Board | Unmodifiable `main.bin` offsets |
|---|---|
| Night Striker / Space Gun | `[0x7FFFE, 0x80000)` |
| Thunderbolt | `[0x3FFFE, 0x40000)` |
| Operation Wolf | `[0x1134, 0x1138)`, `[0xBB66, 0xBB6C)`, bytes `0x3FFAF`, `0x3FFB1`, `0x3FFB5`, `0x3FFFF` |

Thunderbolt's protected word is at the **midpoint**, not the end of its
512-KiB program. Wolf country stores address even native byte offsets;
canonical offsets are native offsets XOR 1, hence the protected odd bytes.
Native country rows, NOP/branch fixes and functional breakpoint commands stay
in control. Conflicting output rejects before source-view publication.

M68k creation at `0x51D810` uses ECX memory interface / EDX owner, with no stack
arguments. Destruction at `0x51DBC0` is cdecl CPU; command at `0x52AC90` is
cdecl CPU/command/args. The core builds a generic decode table over all
65,536 opcodes, independent of a title's original program image.

Changed main/sub programs suppress command 13 idle hints for affected CPU
pointers until destruction. Night Striker and Space Gun conservatively
disable hints for both M68ks if either program changes; Wolf and Thunderbolt
have one M68k. Hint storage is CPU+**2440**. Command 12 callbacks/context and
all functional commands remain native. Unchanged programs retain native
hints; graphics/audio-only edits do not claim a changed M68k code region.
Pointer-keyed policy is removed before native free/address reuse.

Z80 creation at `0x5126D0` builds register/parity/device state, not a
title-program compiled image. Execution at `0x5128E0`, including the EI
helper `0x5098F0`, fetches mapped ROM bytes and dispatches their opcodes.
Sound-program edits therefore retain this native interpreter and bank maps;
they do not falsely select an M68k generic flag.

## Validation

- Win32 Release production build: zero warnings/errors. x64 Release:
  successful, 89 warnings and zero errors; guarded Win32-only startup verified.
  Builds disable deployment/pre/post-build events.
- Both architectures pass `test_ketchup_rayz`, `test_ketchup_night_strikers`,
  `test_ketchup_gdarius`, `test_ketchup_package`, `test_ketchup_assets`.
- Focused regressions cover owning destruction order, unrelated destruction,
  live-view selection rejection, stale source bytes, invalid source lengths,
  failed writer error propagation, all native fixup boundaries, Wolf's
  canonical odd-byte policy and Thunderbolt's actual `32767`/`32768`/`65535`
  map boundary.
- Real Windows tests separately map the test executable as `SEC_IMAGE`,
  replace/restore non-executable data across pages, verify page protection
  restoration and reject executable/non-image data without partial writes.
- Output-policy regressions prove rejection before cache persistence and on
  cache hits. Existing shared arcade and CS Pack behaviour remains covered.

Actual-source proofs comprise **52 region cases on each architecture**:
eighteen main-program routes, plus every exposed region in representative
boards and the separate encoded EU sound source. Each case performs cold/warm
preparation, changes exactly one selected byte by XOR 1, and independently
compares the **complete** packed output, including every unselected byte, on
Win32 and x64. All source/title identities match. Main/large-region edit
offset is `0x11000`; 64-KiB sound proofs use `0xFFFF`. BPS sizes are **28..34
bytes**, rather than transferring full ROMs through Squirrel.

| Board | Complete canonical output bytes |
|---|---:|
| Night Striker | 8,257,536 |
| Space Gun | 7,077,888 |
| Operation Wolf | 1,900,544 |
| Thunderbolt | 4,784,128 |

Representative main-edit complete-output SHA-256:

| Route | SHA-256 |
|---|---|
| Night JP/US/world | `aaf3fd420a21d6a98870d04e29d24a0466d0f8a1db8853a46cf573bb61abaa82` |
| Night EU | `e114adaf7559f1d2c146e1ffc72cfbf807ca008c0f7545539a59b17c30db235f` |
| Space JP | `8d8f05e0149f4df0d3ee69496fde963dd2aae200a8c1c561d1d710dfd11e9626` |
| Space US | `20fbb66404d5cbd0ceec60085f9b3dc8ea4c3cb42f18a4df5cea7f14a6c4a6a2` |
| Space easy JP | `8694be524be45e10c913aa2f909fe66c1b42262dd42e46f1a94724a3b07c2e2a` |
| Space easy US | `2db4d6114629ab9fb2a6990b4778178b648d658ac94ec4a64d91344419c902e3` |
| Wolf normal JP/US | `8da89dda67d663f2ffbd3fd2db7bc5daeb16a59474d1645765221d91bc03ee85` |
| Wolf easy JP/US | `addfb451db05545665dac5ff2314bb239a84eb0caa227cc304538451e8486492` |
| Thunder normal JP/US | `fb3e07d2a6513123dd3f48dc8f5a4341b14f512e8bf381e274f81e4b5159cd60` |
| Thunder custom JP/US | `3b6927365f0c6b8a982ae1394fd9299b21ec0642861a0426eefe0590c79a435a` |
| Thunder easy JP/US | `0ecef63e186d30b48a6458020525c4e83d67ffbbda1322fa7175729d3f81516d` |

These are preparation/publication-helper proofs, **not** evidence that changed
programs boot or that native graphics/audio decode and playback are accepted.
Final native acceptance must check title switching, failure handling, audio
lifetime, reset/snapshots/replays, graphics/road/map output, input/timing,
collection features and performance with idle hints disabled. Arbitrary guest
code correctness remains the mod author's responsibility.

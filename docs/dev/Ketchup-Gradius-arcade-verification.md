# Gradius Origins arcade region contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Selected families recover current sources/mirrors, module-RVA operands and converter call chains.
Build hashes/RVAs below are offline evidence; ROM/source identities remain strict.

Experimental **x64** support covers nineteen shipped routes across Gradius,
Gradius II, Gradius III, Salamander/Life Force/Salaforce, Salamander II and its
converted variant. The five emulated board families expose fixed-size guest
program/data, graphics and chip-audio sources. Converted Salamander II exposes
graphics/PCM only. Salamander III uses the independent archive overlay system,
not a ROM-code backend.

Automated preparation proofs pass; installed-native execution and gameplay
acceptance remain deferred. No game was launched and no installed executable,
DLL or configuration was replaced. This does not add UI versions, ROM growth,
native-code patching, image/audio import or compatibility with arbitrary saved
states. The independent [VS Gradius NES adapter](Ketchup-Gradius-verification.md)
retains its existing cartridge contract.

## Executable, native image and archive

Installed executable:
`GRADIUS origin collection\Gradius Origin Collection.exe`;
77,659,720 bytes; preferred/IDA base `0x140000000`; SHA-256:
`82176d33692734d5380ce07a3538a0c8693f48d3d1ac8c43930975d01ac9ba09`.

The database retains that input identity, but its native bytes match the
already-present, extensionless companion `Gradius Origin Collection`:
77,612,048 bytes; SHA-256:
`c8f72036a7054271cc2e70de83afe109bb5c82842d2f4108099e0ef5f0200288`.
The companion's complete 7,395,956-byte native `.text` matches IDA; the packed
executable's code does not. The read-only-data differences are confined to
import slots `0x14070F000..0x14070F7E7`. Initialized native data also matches.
Neither image was generated or rewritten.

Production separately pins the installed executable, forty complete loaded
native functions and fifty embedded source extents. Offline source/function
proofs use PE RVA-to-file mapping in the companion, not guessed offsets in the
packed executable. No source extent contains a host base-relocation slot.
All addresses below are RVAs unless explicitly marked VA.

The current decoded MDF archive index contains 1,638 members, including 71
under `smd3/`; `windata\alldata.bin` is 3,419,430,912 bytes. The installed
1,630-member plaintext PSB snapshot is stale and was not used for inventory.
Classic board sources are embedded native data, not start/training members.
Those named `.bin` members are `VCQS` snapshots, not growable ROM images.

## Packages, routes and identities

Enable default-off `[Ketchup] Enabled = true`, then restart. Packages:
`mods\<title>\<version>\<package>\ketchup.json`.
Caches: `ketchup-cache\gradius-arcade\<manifest-game>\<key>.ktarc`.
Restart after changing options or packages. Win32 builds test portable code
and guarded startup, not a Win32 native adapter for this x64 collection.

Use backend `arcade-roms`. Both target hashes are the route identity below,
which covers the manifest game and ordered region name/length/source-digest
list, not just the main program or executable.

| Directory | Manifest game | Source/baseline SHA-256 |
|---|---|---|
| `Gradius\ARCADE` | `gradius-arcade-jp` | `8d8a0fa2f1f1bdd20bdb98f461ce404c02eaa2f6dbec0b3d442c637fa6885790` |
| `Gradius\ARCADEBB` | `gradius-arcade-bubble` | `a35733e969eaf7718d213ef8fe89e88384a14c05b726c6391e0bb950e37a462a` |
| `Gradius\ARCADEUS` | `gradius-arcade-us` | `b13f592589c84dda3d6073b483d63e2db4f1247ff579088228c5933876968855` |
| `Gradius\ARCADEUS2` | `gradius-arcade-us2` | `647e2ac60133cd4c51f21453f736a7b2e9ef6cbcbd546070249d96ba74a93045` |
| `Gradius\ARCADEEU` | `gradius-arcade-eu` | `8a130ff59208f9211f28983548151ee7146a12ffc61c0e9eb27ec7957c18e7cc` |
| `Gradius2\ARCADE` | `gradius-ii-arcade-jp` | `c36c8dd4047f70f3e0a78c57d207b4fc9540a7db29871f63f4ae7b3790dc0cf0` |
| `Gradius2\ARCADEOLD` | `gradius-ii-arcade-old` | `ed6963836aaf39112e85b1c130570ff4f8a8377fa6f51e5067f4cafeb5cff482` |
| `Gradius2\ARCADEOLDER` | `gradius-ii-arcade-older` | `713f095205b1ac220841083891122a58056b88a736151dfd4bd7e2a25de81b33` |
| `Gradius2\ARCADEVV` | `gradius-ii-arcade-vulcan` | `b82c33f0d40150238fe7e4a1b9b9d46b34aa071f7f242766e47cfcea376d607e` |
| `Gradius3\ARCADEOLD` | `gradius-iii-arcade-old` | `e06f787ac5a7dfa567bbe1d15a14496ee16d0f97a8d0fcda42f731629b42b428` |
| `Gradius3\ARCADENEW` | `gradius-iii-arcade-new` | `7e27438f035412700fe5694cdaf4b6b0fb28745accbf1b5c992d9098c1ea6e7e` |
| `Gradius3\ARCADEASIA` | `gradius-iii-arcade-asia` | `002ff675a1eb23c2119252a282ff5fe88376e36f3544c5480b44b0f7f05262b7` |
| `Gradius3\ARCADEAMS` | `gradius-iii-arcade-ams` | `81f0f3aa38e58e9070dd20453cceae9a4976cf36ad237379dac5e68e86ae299b` |
| `Salamander\ARCADE` | `salamander-arcade-jp` | `64cb79182277889ffbbdcd33a2d54bbb08db91b97d000f95828bc518877c6a87` |
| `LifeForce\ARCADELFJ` | `lifeforce-arcade-jp` | `e9dd0e9b47f8d7acbb4ee91dc26695add77d1f7c901c3e0a3d2713a8dd0bc510` |
| `Salamander\ARCADELFU` | `lifeforce-arcade-us` | `d9e2217699de43964905fdd147323cef6c5b161c9cbab00a89a717ea9de9d0c5` |
| `SalaForce\SALAFORCE` | `salaforce-arcade` | `9128e4bbd98c64eb740e36b395ba0312e6ac506f92dac730591416eeec82d7fb` |
| `Salamander2\ARCADE` | `salamander-ii-arcade` | `a517045a33a01c280d150e86e24a6cb30e8f08b5607e71c118c527d8ab12374f` |
| `Salamander2\ARCADECNV` | `salamander-ii-arcade-converted` | `52bcd7a7ec5244f8c438a391c8650d1a309656fb4998acc410a0d595d602cf84` |

Example `031_ARCADE` manifest:

```json
{
  "version": 1,
  "id": "gradius-jp-example",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "arcade-roms",
    "game": "gradius-arcade-jp",
    "source_sha256": "8d8a0fa2f1f1bdd20bdb98f461ce404c02eaa2f6dbec0b3d442c637fa6885790",
    "baseline_sha256": "8d8a0fa2f1f1bdd20bdb98f461ce404c02eaa2f6dbec0b3d442c637fa6885790"
  },
  "requires": [],
  "patches": [],
  "resources": [
    {
      "path": "/main.bin",
      "patches": [
        { "format": "bps", "file": "main.bps", "sha256": "<actual patch SHA-256>" }
      ]
    }
  ]
}
```

Replace the placeholder with the actual patch digest. Resource-local BPS,
xdelta, IPS/IPS32 and raw PPF3 use the shared dependency/conflict-aware
compiler. Top-level patches stay empty. Every intermediate and final region
keeps its exact length; unknown regions, growth/shrinkage, trap, DS-resource,
ISO and whole-archive actions reject. Existing shared region identity seed,
compiler identity and `KTRAY001` cache magic are preserved.

## Canonical source representations

Package paths prefix these names with `/`. Author patches against the pinned
embedded bytes, before native program word swapping and runtime conversion.
Complete per-variant RVAs, lengths and SHA-256 pins, together with explicit
route-to-source mappings, are authoritative in
[the ROM contract](../../src/ketchup/backends/ketchup_gradius_arcade_rom.h).

| Routes | Canonical regions and exact byte lengths |
|---|---|
| `Gradius\ARCADE` | `main.bin` 262,144; `boot.bin` 65,536; `sound.bin` 8,192 |
| `Gradius\ARCADEBB` | `bubble.bin` 294,912; `sound.bin` 8,192 |
| Other `031_*` | `main.bin` 262,144; `sound.bin` 16,384 |
| All `032_*` | `main.bin` 262,144; `sub.bin` 262,144; `data.bin` 2,097,152; `sound.bin` 32,768; `pcm.bin` 131,072 |
| All `033_*` | `main.bin` 262,144; `sub.bin` 1,048,576; `data.bin` 2,097,152; `sound.bin` 65,536; `pcm.bin` 524,288 |
| `035_*`, `036_*`, `037_*` | `main.bin` 131,072; `data.bin` 262,144; `sound.bin` 32,768; `pcm.bin` 131,072 |
| `Salamander2\ARCADE` | `main.bin` 131,072; `data.bin` 1,048,576; `sound.bin` 131,072; `pcm.bin` 3,145,728; `sprites.bin` 8,388,608; `tiles.bin` 6,291,456 |
| `Salamander2\ARCADECNV` | `pcm.bin` 3,145,728; `sprites.bin` 8,388,608; `tiles.bin` 6,291,456 |

Gradius I and Salamander upload graphics from guest-readable program/data
into character RAM; there is no invented separate graphics ROM. Gradius II
retains its swapped data bus copy. Gradius III retains native data-to-graphics
conversion and its separate swapped data copy.

Salamander II's `sprites.bin` and `tiles.bin` are **native decoded pixel
representations**, not conventional interleaved board ROM dumps. Native
renderers read these byte pixels and combine them with palette/priority data.
Normal and converted graphics/PCM have identical source hashes but distinct
native addresses; mapping uses the actual route, never a hash-only lookup.
PCM sources retain native chip encoding, not WAV headers.

### Bubble System

The Bubble route does not consume the ordinary main/boot ROM copies.
Its actual media source is RVA `0x768B70`, SHA-256
`1de93f1e9f0122609d87b8a3d3563f4e29f0111ae503a8b0b35d685627ca8377`.
Reader `0x1423B0` masks the page command to eleven bits and selects one of
2,048 **144-byte records**. It transfers the first 128 bytes, interpreted as
big-endian words, to guest address `0xF00`, then consumes the status word at
record offset 128. The remaining fourteen bytes are not consumed by that
reader. This is not a flat 128-byte-per-page payload.

Native bootstrap bytes at RVA `0x72A9F0` remain outside the package contract.
`main.bin` and `boot.bin` reject for Bubble; overseas Gradius also rejects
`boot.bin`, which is only mapped by normal Japanese Gradius.

### Audio and native-original exclusions

Exposed audio means guest sound programs and the listed chip PCM regions.
It does **not** include every native M2 enhanced sample:

- Gradius I's table at RVA `0x8C50D0` has 38 pointer/length entries, first null.
- Salamander's four native tables have 31, 45, 45 and 53 samples.
- These are relocated native pointers to signed-16-bit sample buffers, not
  guest program tables or directly interchangeable chip PCM.

Those enhanced tables/buffers are not exposed as ROM regions. The adapter does
not claim editing them through `/pcm.bin`.

Converted Salamander II executes translated native routines (initialization
`0x197BB0`, boot `0x197C30`, VBlank `0x174860`); no generic program fallback was
verified. Primary/data/sound-program regions therefore reject for that route.
Salamander III creates a native C++ loop at `0x47DF90`, not an emulated ROM
CPU. Use the independent default-off `[Ketchup] AssetOverlays` system for its
logical `smd3/...` members, including decoded JSON-compatible PSBs or complete
raw decoded-member replacements. The Gradius archive resolver hook is at
`0x6374A0` (`GradiusAssets`). This is asset editing, not S3 code support;
new live S3 overlay acceptance was not performed in this pass.

## Native publication, lifetime and rejection

M2EPI descriptor registration is `0xF4DC0`; create/destroy/command fields are
at +32/+40/+48. Owning creation uses the x64 ABI
`(arch, startupBytes, startupLength, extraInfo)`.

| Family | Create | Destroy | Inner board | Pre-conversion/copy witness |
|---|---:|---:|---:|---:|
| Gradius | `0x13B240` | `0x13B360` | `0x142660` | `0x14283C` |
| Gradius II | `0x1462B0` | `0x1463C0` | `0x14CFA0` | `0x14D14D` |
| Gradius III | `0x150EC0` | `0x1504B0` | `0x15E470` | `0x15E666` |
| Salamander | `0x1621D0` | `0x1617C0` | `0x169600` | `0x1697CC` |
| Salamander II | `0x16B5D0` | `0x16B6A0` | `0x16F240` | `0x16F37B` |
| Converted Salamander II | `0x172E60` | `0x172F20` | `0x1778E0` | Guarded inner-board return |

Normal program/data witnesses compare complete native copies against selected
source bytes with adjacent-byte swapping; Gradius III sound is a direct-copy
exception. Bubble and overseas Gradius do not witness unused ROM copies.
Native CPU/board counts and publication must match the selected family.

The shared embedded-image view acquires non-executable `MEM_IMAGE` data pages,
validates complete expected bytes/lengths and applies the selection only after
all page leases succeed. Exact protections are restored. Protection-restoration
failure is fatal. Code pages and installed files are never substituted.
Original source bytes remain immutable in the view. Selected data stays
published through complete owning native destruction, not just inner-board
creation, because devices/renderers can retain embedded pointers.

The frontend transition is closed: `0x17D70` first calls release `0x17F70`;
release invokes the previous `EmuConsole` deleting destructor `0x32A50`,
which calls descriptor +40 with the old owner before freeing the console.
Only afterwards is the new frontend allocated, and later `0x32B60` invokes
descriptor +32. Overlapping owners are rejected rather than restoring a
borrowed view. The complete four frontend functions are also hash-guarded.

Unsupported discovery/native signatures log rejection before enabling hooks
and leave original loading unchanged. Once a hooked machine is requested,
preparation/publication failure logs an error and terminates explicitly after
any applicable native-owner cleanup; it does not silently launch stock data.
The native frontend has no safe null-machine creation-failure branch.

### Required Gradius II startup patches

Native initializer `0x149C70` applies four two-byte main-program changes through
the native patch manager, independently of CPU shortcut registration.
Packages must leave source bytes unchanged in these half-open ranges:

- JP: `0x18F2..0x18F4`, `0x193C..0x193E`, `0x1B80..0x1B82`,
  `0xFC36..0xFC38`.
- OLD/OLDER: the first three above, plus `0xFC46..0xFC48`.
- Vulcan: none of these startup fixups.

Conflicts reject before cache publication and on verified warm-cache reads.
Native startup patches themselves remain unchanged.

## Execution and initial-state policy

The M68k core (`0x5727F0` create, `0x572C40` destroy, `0x581FD0` run,
`0x582500` command) has a real generic opcode decoder. Command 12 installs a
title callback; command 13 enables individual shortcut PCs. Changed
M68k-bearing program/data selects generic execution by suppressing command 13
for that core's lifetime, including later registration. Policy is removed
before native core free. Conservatively, both M68ks in Gradius II/III use
generic execution when any of their shared program/data regions changes.

Z80 run `0x552320` uses a generic decoder when its optional breakpoint callback
at core +8360 is null. Changed `sound.bin` in the first four families selects
that path; stock/no-op sound retains the title callback. Inner-board return
sets the policy before owning creation starts the scheduler. Gradius III's
stock sound-byte patch registration `0x15B600` is skipped for modified Z80 code.
Its context ID is otherwise used only by the now-disabled sound callback.

Ordinary Salamander II uses a generic M68020 interpreter (`0x56D650` create,
`0x56D970` run); its constructor installs no title-specific primary shortcut.
Its sound program is M68k, not Z80, and uses the M68k policy above. Converted
Salamander II has no exposed program CPU.

Gradius I/II's shipped initial snapshots can preload old executable/graphics
RAM, especially Bubble media pages. When a M68k-bearing region actually
changes, owning creation receives null startup bytes/zero length and follows
the native **cold-boot** path. This can restore original boot/warmup time.
No-op packages and Z80-only audio changes retain quick-start behaviour.
Other families retain native startup behaviour.

Shipped training snapshots, user states and replays still require compatibility
with the selected mod. Ketchup does not disable all user states or promise
that states made with stock/different code can be loaded safely. Native reset,
device state, graphics conversion and ordinary collection options remain
native. Generic execution may be slower; timing, graphics, audio and
collection-feature behaviour need final gameplay acceptance.

## Automated verification and remaining acceptance

- Shared arcade regression runner passed on Win32 and x64, including swapped
  and direct copy witnesses, corrupt/truncated publication, unused Bubble ROM
  copies, converted-program rejection, sound/cold-boot policy and Gradius II
  fixup conflicts on both cold construction and warm cache validation.
- Existing VS Gradius, archive overlay and package suites passed on both
  architectures.
- Final non-deploying production builds passed on both architectures: Win32
  zero warnings/errors; x64 two existing C4267 shared-header warnings and zero
  errors (`m2hook.h:403`, `sqratTypes.h:775`).
- All fifty embedded source pins and forty native function guards matched the
  companion image; source spans were checked for host relocations and all five
  witness instruction boundaries were checked.
- Fifty actual-source edit cases **per architecture** covered every route and
  unique source. Each asserted a cold miss and warm hit, compared the complete
  packed result independently with the intended one-byte change, checked
  untouched regions and required Win32/x64 equality. CPU and cold-boot
  decisions were also checked against the real selected regions.
- Proprietary extracted fixtures were removed; only nonproprietary proof
  metadata remains outside the repository. IDA function names, owning ABI
  declarations and contract comments were added and the database saved.

These are offline preparation/contract tests, not execution of the hooked
game. Remaining acceptance includes runtime guard activation, real copy
witnesses, cold boot/Bubble startup, modded program and Z80 execution,
graphics/PCM playback, title switching/reset, training/save states/replays and
performance on the installed x64 build.

# Ray'z arcade region adapter contract

The experimental x64 adapter implements fixed-size F3/FX/G-Net region packages
and per-CPU generic execution for code-bearing changes. Automated and offline
real-source verification are complete; native/gameplay acceptance is deferred.
The user selected code-mod support rather than a data-only first pass.
No game was launched and no installed executable, DLL or configuration replaced.

## Executable identity

The collection is installed under the Steam common directory as
`Ray<U+2019>z Arcade Chronology`. The attached database displays the input path
`game.exe` and database path `game.exe.i64`, but its **current stored input
SHA-256 is the alternate executable's hash**:

| Installed image | Bytes | SHA-256 |
|---|---:|---|
| `game.exe` | 12,396,048 | `784608c51d58d0def005d7d26d4b77d206f5a4da22bec1bf002b2da51fc95619` |
| `gamep.exe` | 12,359,960 | `f3b81025c7ab340bf596771721f8fde2ccf4335d5c7e865940cf08802feb1fbc` |

The database's complete 7,751,412 meaningful `.text` bytes match `gamep.exe`:
SHA-256 `e2ccf70e6c530a56f64c8f659ec586b45636cb3cf16ae371733ada50a9b9dd76`.
The database segment extends to the next page; hashing that padded extent is
not the same comparison.

The main executable's `.text` is 7,763,044 meaningful bytes, with SHA-256
`9a3258ccfb6df46623773f498da42ae5f611aefd82a2304b0061d48f46a54e28`.
Its read-only/data section RVAs and some RIP-relative operands differ.
For example, the accelerator-install entry at RVA `0x4FC40` has different
RIP-relative bytes in the two images despite an otherwise matching prologue.
Do not infer compatibility from the displayed input filename, from matching
early prologue bytes, or from a previously recorded database identity.

All addresses below refer to the inspected alternate x64 native view at base
`0x140000000`, except where explicitly identified as main-image RVAs.
Production now uses one relocation-aware local-contract profile for both
executables, recovering the current native entries before creation interception.
The hashes and RVAs below are offline fixture evidence, not runtime version gates.

The separate main-image comparison covered 2,926 instructions in 28 required
functions. Fixed instruction layouts/field offsets match, while 258
image-relative operands differ; this is not a claim that their code bytes
are identical. The main F3 creator/destructor are RVAs `0x724A60`/`0x724C30`,
versus alternate `0x724A70`/`0x724C40`. All other directly used entry RVAs
match. The earlier 19 entry guards were independently checked against each
installed image; the current 21 local contracts also pass both images and
function-movement proof. Loaded-runtime/gameplay acceptance remains outstanding.

## Authoritative sources

The current decoded `windata\alldata.psb.m` index has 573 members.
`windata\alldata.bin` is 862,711,808 bytes. Inventory used that decoded index,
not an extracted plaintext PSB snapshot.

These members are ZIP/LZ4A payloads, not MDF-wrapped members:

| Member under `system/roms/` | Stored bytes | SHA-256 |
|---|---:|---|
| `rayforce-23j-20230130.zip` | 32,026,741 | `c20b1240fa465083071cdb14ec558a13f65d527e3e90136a4f878ece0fd36d7a` |
| `raystorm-205j-20221214_original.lz4a` | 29,727,689 | `34df7e15b05da2e248f87fcaf4aaaa4b38a1a3cbe1c0aaff0afbe29736802ced` |
| `raystorm-205j-20221214_arrange.lz4a` | 54,580,743 | `51657053ffed05af27b68025c24d00014e046d18eb9326c250dadc2c823806fb` |
| `raycrisis-20221111_original.lz4a` | 83,151,748 | `c23b047c6b179e9e1cb636569da6436c20924568e29e583946c68c234e29e149` |
| `raycrisis-20221111_arrange.lz4a` | 79,399,042 | `e6def7e94689ab8332d8a67e695379389d098a3f838ef8cdeb2ec592a9ade175` |

The four `.index` members are filename strings selecting the respective
RayStorm/RayCrisis archives, not additional binary region indexes.

The existing `ReadCollectionMember` helper expects MDF metadata and imposes
its metadata limit. It cannot be used unchanged to read these large raw
archives. Production instead preflights F3 through its native iterator/peek
functions and uses FX/G-Net's native unpacked region allocations.
No new production ZIP/LZ4A decoder, dependency or metadata-reader change was
needed.

### Region pins

Hashes below refer to decoded archive bytes **before native endian conversion**.
RayForce's `arch` member was directly verified as `f3`; RayStorm and RayCrisis
use `fx` and `gnet`, respectively.

| Game | Region | Bytes | SHA-256 |
|---|---|---:|---|
| RayForce | `cpu.bin` | 1,048,576 | `9e213a1850bcedecc0eb5db0b50f269baa0f82b9c82d82a3fafb8cca0f8569e5` |
| RayForce | `sub.bin` | 524,288 | `6889589762c586df07227f3546c0293bc78ca1c46700bcedaa029f4433aacc01` |
| RayForce | `pcm.bin` | 4,194,304 | `f079cfec6c871f65da3203f3df38df346477700337d21f6a2f5012d26c73d63d` |
| RayForce | `spr1.bin` | 3,145,728 | `7fed7fddfa173d5d76c29064986e8b404e94e36b63c1534ccc6167035d6fc050` |
| RayForce | `spr2.bin` | 3,145,728 | `8e118b07dc9ecf471a39ec964e9f897cdfb37bbacd963b61049c6a6bbba2063e` |
| RayStorm | `ram.le32.bin` | 4,194,304 | `8877b4684633eff35d50787ed7e87816f14cf980b33f1eb5f2b308425b70822d` |
| RayStorm | `rom.le32.bin` | 12,582,912 | `061d3a70bbdd6709d0b545479be8f69dd24b790e9494f2dcbdd5340a96149945` |
| RayCrisis | `ram.le32.bin` | 4,194,304 | `642ed239ad63e204612eed09bbff7b28091cf62f26f07badadbe6a950f6be76f` |
| RayCrisis | `card.bin` | 40,960,000 | `977fc9383392a79f8bd4d76c0923505c308e13a82e79782ac6f0c1c938b9a1bb` |

All listed RayStorm/RayCrisis regions were independently decoded and hashed in
both original and arrange archives. Their hashes match across the variants,
even though the full archives and audio payloads differ.

RayCrisis also has a 16-byte zero-filled `rom.le32.bin` placeholder, hash
`374708fff7719dd5979ec875d56cd2286f6d3cf7ec317a3b25632aab28ec37bb`.
It is not a proposed editable/growable ROM region.

LZ4A consists of sequential `lz4a` records: little-endian packed size, decoded
size, one-byte name length, name, payload. Equal packed/decoded sizes indicate
stored bytes; otherwise the payload is an LZ4 block. Existing Python snapshot
decoding confirms this format, but its PSX-specific assertions/limits cannot
be reused unchanged for these boards.

## Package and cache contract

Fixed-region preparation lives in the shared compiled arcade module; CPU-lifetime
helpers remain in the shared arcade headers. Initial source/cache identifiers and
Rayz native bindings are unchanged.

Enable `[Ketchup] Enabled = true`; it defaults off and only routes this
adapter on Ray'z x64. Packages and patch inputs are snapshotted at startup.
Restart before changing them.

| Folder under `mods\` | Manifest game | Source/baseline SHA-256 |
|---|---|---|
| `RayForce\ARCADERF` | `rayforce-arcade` | `2a5917fd535d17d1ec45f0f496a1341ff8a3fa1fbb50919b28e6d5f468f027f5` |
| `RayStorm` | `raystorm-arcade` | `eb58b32b0a9dc4545ddc03beb9897b82c4abd9a11ef3e26ab9b273bcf962a52d` |
| `RayCrisis` | `raycrisis-arcade` | `247915a761f25ec0f08a15910878b2ae60071de54b27d68d8cc460d9ba8f4e08` |

These identities hash a versioned title/region-name/length/digest list, not a
compressed archive, an individual region, or a save state. Every actual native
region must still match its individual size/digest above. Source and baseline
pins are the same fixed-source identity; original/arrange share it.

Example: `mods\RayForce\ARCADERF\example\ketchup.json`:

```json
{
  "version": 1,
  "id": "rayforce-example",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "arcade-roms",
    "game": "rayforce-arcade",
    "source_sha256": "2a5917fd535d17d1ec45f0f496a1341ff8a3fa1fbb50919b28e6d5f468f027f5",
    "baseline_sha256": "2a5917fd535d17d1ec45f0f496a1341ff8a3fa1fbb50919b28e6d5f468f027f5"
  },
  "requires": [],
  "patches": [],
  "resources": [
    {
      "path": "/cpu.bin",
      "patches": [
        { "format": "bps", "file": "program.bps", "sha256": "<actual patch SHA-256>" }
      ]
    }
  ]
}
```

Replace the patch-hash placeholder with the patch file's real digest. Resource
paths are exactly the whitelisted region names with a leading `/`. Patch inputs
are decoded archive bytes before native endian conversion. Do not author against
compressed ZIP/LZ4A offsets or transformed guest-memory representations.

BPS, xdelta, IPS/IPS32 and raw PPF3 actions reuse the shared binary compiler.
Every intermediate/final region preserves its exact size. There are no growth,
whole-archive, DS-font, ISO, BIOS, audio, index, placeholder-ROM or snapshot
actions. A package may patch multiple regions; dependencies use the ordinary
package rules. Different packages independently start from the same baseline;
compatible writes to one region compose, and conflicting bytes reject.
The decoded-write/expanded-byte budget is shared across the whole transaction.

Cache: `ketchup-cache\rayz\<manifest-game>\<key>.ktarc`, magic `KTRAY001`,
compiler `Ketchup Rayz fixed regions v1 generic CPUs`. The checked, atomic
cache contains every fixed-size region in profile order, with compiler/input
identity and payload digest. Warm loads revalidate source pins, shape, checksum
and unchanged unselected regions; generic CPU selection uses final byte
differences, not merely the presence of a patch action.

Preparation uses verified lengths instead of packing an unused baseline, and
moves the validated, unpacked output into publication instead of unpacking it
again. Both cold and warm outputs still pass backend policy before publication;
warm loads still hash every source region and compare every unselected region.

Missing roots/no enabled packages preserve original native loading. Startup
package/profile/hook errors disable interception with explicit logs. A selected
creation-time source/cache/publication failure rejects that creation; it does
not retry native creation or expose a partially modded machine. Enabled arcade
packages also reserve the shared ROM/bundle source namespaces against conflicting
JSON/raw asset overlays. Disabled arcade packages/backends do not reserve them.

## Native publication and lifetime

| Function | VA | Verified boundary |
|---|---|---|
| `Rayz_M68k_CreateFromArchive` | `0x140724A70` | Chooses/creates a native board, then imports its archive |
| `Rayz_M68k_DestroyWrapper` | `0x140724C40` | Destroys its owned board before wrapper/profile/video allocations |
| `Rayz_F3_ImportArchive` | `0x14008CFB0` | Imports separate program, sound, PCM and sprite regions |
| `Rayz_F3_ImportArchiveCallback` | `0x14008D400` | Reports import failure |
| `Rayz_F3_ImportSprites` | `0x14008E010` | Decodes temporary raw sprite data into native-owned graphics |
| `Rayz_MArchive_Next` | `0x140047AF0` | Frees the previous entry name and reader before advancing |
| `Rayz_Reader_Peek` | `0x1400470E0` | Coalesces complete reader bytes without consuming logical position |
| `Rayz_MArchive_ReadBE16` | `0x140047F00` | Preserves native program/sound word conversion |
| Native archive-from-buffer factory | `0x140045BC0` | Creates an owning archive/read state over borrowed input bytes |
| `Rayz_MArchive_Destroy` | `0x1400479E0` | Releases native archive/read state without freeing borrowed input bytes |
| `Rayz_PSX_CreateFromFilename` | `0x140085FF0` | Opens archive, constructs board synchronously, then destroys archive |
| Native PSX wrapper destruction | `0x140086450` | Releases wrapper/scene/FFT and its owned native board |
| `Rayz_PSX_UnpackArchive` | `0x1400889F0` | Allocates decoded, name-converted, native-owned region buffers |
| Unpacked-list destruction | `0x140088970` | Frees region bytes, names, descriptors, nodes and list owner |
| `Rayz_FX_Create` | `0x140075BF0` | Retains region descriptors; copies boot RAM before CPU initialization |
| `Rayz_GNet_Create` | `0x1400709A0` | Retains descriptors, passes card bytes to ATA flash, copies boot RAM |
| `Rayz_FX_Reset` | `0x140076D30` | Remaps memory; ordinary reset copies retained boot RAM and selects acceleration again |
| `Rayz_GNet_Reset` | `0x140072030` | Same retained boot-RAM/reset principle |
| `Rayz_FXGNet_Destroy` | `0x140071F40` | Releases native owners including unpacked-region list |
| `Rayz_ATAFlash_CreateBorrowedCard` | `0x140073600` | Stores card pointer/length; does not copy or take allocation ownership |

F3's content reader slot is archive offset 56, with the shared 88-byte x64
`CartridgeMemory::Reader` layout. Production reads and validates all five
original regions and all other native-import members first, prepares the
coherent output and generates a stored ZIP preserving the original member order.
Only the supported ROM bytes are replaced. The original archive is consumed
once, as native import would consume it.

The inspected original order is `arch`, CPU, PCM, sprite1, sprite2, sound program,
then `tr01.opus` through `tr18.opus`. Those tracks are loaded by F3's native
importer, not a separate frontend owner, and are preserved byte-for-byte.
The complete decoded archive is 38,823,004 bytes; source preflight bounds all
members to the shared 256 MiB budget and rejects iteration errors explicitly.

The native archive-from-buffer factory borrows that prepared ZIP only through
synchronous machine creation. Its scoped owning destructor frees archive/reader
state, not the vector's bytes. Native CPU/sound/graphics allocations copy/decode
the selected regions and outlive the temporary archive. No borrowed-reader slot
substitution or new production decompressor is required.

Native ZIP admission was inspected at `0x140049440` and next-entry handling at
`0x1400494E0`: local-header signature, packed/decoded lengths, method-zero raw
readers, and central-directory termination match the emitted stored ZIP.
The publication witness checks each ROM/track reader position **before** native
iteration frees it, plus exact names/lengths/order and the complete member set.
Native BE16 conversion and sprite decoding are retained.

FX/G-Net descriptors are three pointer-sized words: name, buffer, size.
The board owns the unpacked list at offset 16; boot-RAM descriptor is at 32,
working RAM at 48, CPU at 96. Boot-RAM edits must change the retained source,
not only working RAM, so ordinary reset retains the mod.

ATA flash borrows the card allocation from that list. The shared device
destructor at `0x14006F6F0` frees device/state ownership, not the card bytes.
Never replace its pointer with a temporary vector. Validate all selected
native descriptors first, then copy exact-size prepared bytes into their
native-owned allocations before the board retains/maps/copies them.

**F3 failure must be handled at the owner boundary.** Its outer creator
ignores the archive-import result and still returns a machine wrapper.
Returning zero only from the import callback is not atomic rejection.
The implemented creation transaction checks import success and the complete
publication witness before exposing the returned wrapper. A failed wrapper is
destroyed through its verified native destructor; the scoped temporary archive
then releases its own readers. Native creation is never retried and a mixed
original/modded machine is never returned.

## Guest-code execution: verified generic paths

Native accelerators replace guest routines with handwritten/native function
pointers. Their checksum probes cover only small parts of the program:

- F3 program identification probes 4 KiB; sound identification probes 32 KiB.
- R3000 selection at `0x140081120` sums 1,024 bytes at guest `0x10000`.
- RayStorm/RayCrisis selected tables contain 1,079/12,131 native entry points
  and recursively install library accelerator dependencies.

Consequently, preserving a checksum, or changing code outside its probe, does
not establish correct execution of a mod. Protecting only hook-entry bytes
also does not prove that the bodies of accelerated routines remain unchanged.

The generic paths already exist in the inspected native code:

| Function | VA | Evidence |
|---|---|---|
| `Rayz_M68k3_InstallAccelerator` | `0x14004D530` | Checks native `no_acc` before allocating/installing accelerator tables |
| `Rayz_M68020_InstallAccelerator` | `0x14004FC40` | Same supported no-accelerator branch |
| `Rayz_M68020_Run` | `0x140050330` | Null accelerator table at CPU offset 6856 selects generic continuation |
| `Rayz_M68020_GenericContinue` | `0x140050310` | Calls native instruction decoding while cycle budget remains |
| `Rayz_M68k_DecodeInstruction` | `0x14004DD00` | Fetches guest opcode and dispatches its native generic instruction handler |
| `Rayz_R3000_InstallAccelerator` | `0x140080EB0` | Installs game/library native handlers into per-CPU decoded-instruction slots |
| `Rayz_R3000_SelectAccelerator` | `0x140081120` | Checksum-selects a registered table, then invokes installation |
| `Rayz_R3000_InvalidateDecodedInstructions` | `0x140080DE0` | Replaces mapped instruction slots with the generic decoder |
| `Rayz_R3000_DecodeAndCache` | `0x1400836D0` | Decodes the current guest opcode and caches its generic handler |
| `Rayz_R3000_ResetDecodeCache` | `0x140080DB0` | Clears decoded slots, then attempts accelerator selection again |
| `Rayz_R3000_Command` | `0x1400813D0` | Command 6 selects accelerators; used after boot-RAM copy/reset |
| `Rayz_R3000_Write32` | `0x140081710` | Guest cache-control invalidation clears slots and attempts selection again |

### Implemented execution policy

Creation-scoped state associates the title's policy with each native CPU.
For FX/G-Net, R3000 is conservatively generic before native unpack completes;
final byte equality restores acceleration eligibility for no-op outputs before
boot-RAM copying and initial accelerator selection.

1. Prepare one coherent, fixed-size, title-level region transaction. Reuse the
   shared package/patch/cache machinery; do not patch compressed archive offsets
   as the authoring interface. Audio, BIOS, archive indexes, snapshots and the
   G-Net placeholder remain outside this initial contract.
2. Compare final region outputs to baseline bytes. Any F3 `cpu.bin` change
   selects generic execution for its M68020; any `sub.bin` change selects it for
   its sound M68k. PCM/sprite-only changes need not disable those accelerators.
   Conservatively treat any FX RAM/ROM or G-Net RAM/card change as potentially
   executable; do not guess code/data boundaries from offsets.
3. Associate generic-execution policy with each affected **native CPU lifetime**,
   before accelerator installation. Creation is at `0x14004F440` (M68020),
   `0x14004CC30` (M68k), and `0x1400809C0` (R3000). Unselected machines retain
   original acceleration and native hardware/device/timing ownership.
4. Gate all relevant installation paths, including R3000 library dependencies.
   Retain the policy through reset and cache invalidation; a boot-only checksum
   hook is insufficient. Do not forge source checksums or mutate the global
   accelerator registry.
5. Remove per-CPU policy at the verified native destructor, before allocator
   address reuse: `0x14004CF60` for both M68k cores, `0x140080CD0` for R3000.
   A failed creation must release its policy through the same ownership path.
6. Make the generic-execution behavior explicit to mod authors and log it once
   per affected creation. It can be slower and may interact with collection
   features implemented by native game/library accelerators.

This establishes the structural execution route, **not** its gameplay speed,
timing equivalence, audio correctness or frontend-feature compatibility.
Skipping game/library accelerators requires native acceptance before claiming
fully working code mods.

## Completed evidence and remaining acceptance

Completed: current archive inventory; all listed decoded region hashes; equality
of original/arrange game-data regions; F3 architecture; native owner/reset/card
lifetimes; generic instruction-decoder and reinstallation paths; alternate
executable native-text identity. Thirty-nine verified functions were named in
the attached database; ownership/execution comments accompany the key entries.

Also completed:

- Separate main/alternate hash-pinned profiles and all 19 raw-image entry guards.
- Default-off configuration, startup, project/filter, package parser, shared
  compiler, cache, CI and README wiring.
- Win32/x64 strict Rayz tests: same-region compatible/conflicting composition,
  shrink/growth rejection, wrong/missing sources, unsupported actions, cold/warm
  cache/corruption, no-op/main/sound CPU policy and creation-owner rejection.
- CPU-lifetime tests exercise repeated selection/dependency attempts through
  reset/invalidation, untouched CPUs, cleanup before destructor/address reuse,
  and no-op restoration. These are synthetic host tests, not game execution.
- Both architectures passed shared package, Gradius cartridge, DS bundle and
  asset-overlay regression suites. Enabled/disabled arcade source-namespace
  conflicts have a focused asset-overlay regression.
- Six real-source compiler/cache proofs: RayForce's 12,058,624-byte region set,
  RayStorm's 16,777,216-byte set and RayCrisis's 45,154,304-byte set on each
  architecture. Independent byte comparisons establish exactly one intended
  changed byte, unchanged other regions and identical Win32/x64 outputs.
- Real-source code-bearing edits used 32/34/34-byte BPS patches. The RayForce
  program edit is outside its checksum probe; generic selection still occurs.
- Python's independent ZIP reader accepted the emitted F3 ZIP, exact member
  names/lengths/bytes and every CRC; the arch member is exactly `f3`. The final
  full-archive proof preserves all 24 original-order members and all 18 Opus
  tracks, with exactly the intended one-byte program change. Both architectures
  emitted the same ZIP SHA-256:
  `68eea4d06f73289ebb6bac371b289693bb287c703d3b245d7c81a6722b949e60`.
  The synthetic stored-ZIP regression covers original ordering, unmodified
  track/metadata passthrough, modified ROM bytes and complete ZIP termination.
- Non-deploying Release builds passed: initial x64/Win32 validation had 135/5
  warnings; the final affected rebuilds also passed with zero errors. Warning
  origins were not classified. The stale generated compiler
  metadata was refreshed for the installed MSVC toolset; no dependencies were
  newly installed.

Deferred: loaded-runtime guards/ABI, real hooks and original-native baselines,
cold/warm native publication, generic code execution/speed, audio/timing,
title/variant switching, resets/cache-control behavior and save/replay/training
compatibility. Automated/compiler/ZIP proofs do not establish native gameplay
acceptance. No installed game files were replaced and no game was launched.

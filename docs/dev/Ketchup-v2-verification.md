# Ketchup v2 verification cases

> Historical/reference record of Ketchup development and testing. For current instructions see [Making Ketchup mod packages](../Ketchup-packages.md), [Ketchup for MGS 1](../Ketchup-MGS1.md) and [Ketchup collection notes](../Ketchup-collections.md).

For the consolidated current cross-console and archive-overlay test plan, use
[Ketchup v2 release acceptance](Ketchup-v2-acceptance.md). This document retains
the detailed MGS1 protocols and historical evidence.

## Native update portability

The current Ketchup adapters and MGS1 disc/subdivision bindings no longer admit
an executable by its complete-file SHA-256 or treat seed RVAs as live addresses.
This supersedes executable-build gates described in the older per-title proof
records; their binary hashes, addresses and byte inventories remain useful
offline evidence. Guest ROM/boot/resource, archive and package identities are
still required.

[`NativeBindings`](../../src/ketchup/core/ketchup_native_bindings.h) checks the mapped PE
architecture/sections and locates unique local instruction contracts. Certified
code extents are hashed after normalizing relocatable address operands.
Image-base register facts follow reachable branches and certified switch tables,
intersect at control-flow joins, and retire on partial/implicit writes or volatile
call clobbers. A write in an unrelated switch case cannot pin another case's
data-table RVA.
Internal branches and dispatch mappings, including trailing byte-index tables,
remain authoritative. x64 chained unwind records provide complete contiguous
extents; x86 early-return consumers use explicitly verified extents where needed.
Recovered calls, globals, pointer-table fields and local instruction sites must
remain inside the appropriate readable/executable sections.

Identical functions are owned through named registrations or certified native
call chains, not a first match. Explicit clone-family discovery is limited to
MGS1 subdivision implementations and Darius's two F3 accelerator owners.
Each MGS1 subdivision clone must reference the same vertex table at both native
sites. Selected arcade families resolve only their own required entries/sources;
unrelated disabled families are not admission prerequisites. Unloadable Dominus
modules retain observers/addresses only within their module lease/lifetime.
Missing, changed, ambiguous or inconsistent contracts reject explicitly before
calling native code; native loading and documented fatal-creation policies are
unchanged.

Offline authoring uses [`profiles.json`](../../tools/native-bindings/profiles.json),
[`generate.py`](../../tools/native-bindings/generate.py) and the Zydis-backed
[`probe`](../../tools/native-bindings/probe.cpp). Seed RVAs identify verified fixture
contracts, never runtime fallbacks. The optional x64
[`verifier`](../../tools/native-bindings/verify.cpp) maps owned binaries read-only,
checks actual recovered owner RVAs, mutates an unrelated PE timestamp, and
relocates a certified function in a private memory copy. Alternate-build
`key=expected-RVA` arguments are offline expectations only.

```powershell
cmake --build .\x64\ketchup-deps-v145 --config Release --target ketchup_native_probe ketchup_native_verify
.\x64\ketchup-deps-v145\Release\ketchup_native_verify.exe ContraArcade 'C:\owned-fixtures\contra.exe'
$env:KETCHUP_NATIVE_PROBE = (Resolve-Path '.\x64\ketchup-deps-v145\Release\ketchup_native_probe.exe').Path
python -B .\tools\native-bindings\test_generate.py
```

The Python runner covers three unwind cases and two decoder flow cases. Without
`KETCHUP_NATIVE_PROBE`, only the decoder cases are skipped.

The installed alternate `gamep.exe` fixtures use these additional verifier
arguments; the production profiles remain unchanged:

| Profile | Offline expected-owner arguments |
|---|---|
| `DominusHost` | `0x3FA10=0x3F9A0 0x299D0=0x29960 0x1966B0=0x1965D0` |
| `RayzAssets` | `0x6936F0=0x693700` |
| `RayzArcade` | `0x724C30=0x724C40 0x724A60=0x724A70` |

The `MGS1Text` profile owns the HD glyph reader and button-label decoder used
by `mgs1_text` packages, generated from the installed `METAL GEAR SOLID.exe`.
At runtime it additionally checks the resident glyph-table lookup bytes before
patching them, and declines text mods if they have changed.

The portability refresh passed all **24 baseline profiles** plus **11
alternate/second-install fixture checks**, each checking recovered owners,
an unrelated timestamp change and movement of a certified function. Both
production Release architectures linked with deployment events disabled.
Ketchup passed **31/31 checks per architecture**; the native/MGS1 regressions
also passed. The Win32 generic runner encountered an access-denied shared
output; its remaining checks passed using isolated outputs and dedicated runners.

Use the verified unpacked Gradius companion for offline code proof, not the
shipped packed entry stub; runtime discovery observes the loaded image. No
binary is launched, modified on disk or deployed by these tools. Synthetic
binding tests additionally move/rebase code and data, traverse nested ownership,
and reject ABI changes, bad pointers, conflicting references and altered
dispatch mappings. Offline success is not live gameplay or update acceptance;
use the [current acceptance plan](Ketchup-v2-acceptance.md#native-bindingupdate-checks).

Common manifest parsing, package selection/asset loading, recipe parsing, cache
serialization and fixed-region helpers are compiled once in `ketchup_core` for
CMake consumers. Production compiles the same sources. Lightweight recipe/resource
types keep cartridges independent of PSX authoring/source/PNG implementation;
PSX preparation lives in separate `ketchup_package_psx.cpp` and
`ketchup_recipe_psx.cpp`. Archive/xdelta dependencies remain owned by `ketchup_delta`.

Native PSX disc state and pending preparation belong to
[`DiscSession`](../../src/ketchup/psx/ketchup_disc_session.h), not transaction globals.
Rejection, abandonment and baseline invalidation discard only that owner's
preparation. Published sector-buffer allocations and manager-lifetime source
guards remain valid until native setup/destruction retires the disc owner;
an outgoing preparation cannot publish through another disc.

This checklist targets the current MGS1 x64 prototype. It separates tests
that can be run in the game now from developer checks and future growth
acceptance tests. It does not imply unrestricted disc growth. Separate
backend scope and acceptance are documented for
[Ghost Babel](Ketchup-GB-verification.md) and
[Dominus DS bundles](Ketchup-DS-verification.md).

## Current regional and official-patch scope (2026-10-26)

This section supersedes the Integral-only admission limits and filename-based
English grouping in the older milestone records below. It does not expand the
bounded resource/file contract into unrestricted ISO growth or arbitrary MIPS
relocation. The implementation is built and offline-verified. A backed-up
official-CD test build is deployed. After correcting duplicate Squirrel
tail-return dispatch, the user accepted English/Mint gameplay and the disc
transition with ordinary RAM disabled. The deployed RAM-enabled build maps
ordinary RAM effects through the shared disc compositor. After correcting
outgoing guest-image RAM ownership, it passes startup, cold/warm publication
and the logged disc-2 handshake. RAM-enabled gameplay and broader lifecycle
acceptance remain outstanding.

### Verified regional sources

The native adapter and offline importer share 19 hash-pinned profiles in
[`ketchup_image.h`](../../src/ketchup/psx/ketchup_image.h):

| Release | Package game IDs |
|---|---|
| Integral story | `mgs1-psx-integral-disc1`, `mgs1-psx-integral-disc2` |
| Integral VR | `mgs1-psx-integral-vr` |
| Japanese story | `mgs1-psx-jp-disc1`, `mgs1-psx-jp-disc2` |
| US story | `mgs1-psx-us-disc1`, `mgs1-psx-us-disc2` |
| UK story | `mgs1-psx-uk-disc1`, `mgs1-psx-uk-disc2` |
| German story | `mgs1-psx-de-disc1`, `mgs1-psx-de-disc2` |
| French story | `mgs1-psx-fr-disc1`, `mgs1-psx-fr-disc2` |
| Italian story | `mgs1-psx-it-disc1`, `mgs1-psx-it-disc2` |
| Spanish story | `mgs1-psx-es-disc1`, `mgs1-psx-es-disc2` |
| US VR | `mgs1-psx-us-vr` |
| EU Special Missions | `mgs1-psx-eu-vr` |

Existing Integral IDs are unchanged. Region-specific source hashes, geometry
and authoritative boot paths are metadata, not separate composition algorithms.
Profile and archive-extension matching are ASCII case-insensitive.

Sources are resolved by `system/roms/<filename>` through the main/DLC archive
indices; there are no baked DLC offsets. The bounded MDF/zlib and PSB-index
reader rejects corrupt, missing, ambiguous and out-of-bounds members. US/PAL
story boot files are at the ISO root, unlike Integral/Japanese story; VR discs
can contain duplicate basenames, so the full verified boot path is used.

All 19 installed source images passed complete SHA-256 checks, indexed lookup,
authoritative boot-path checks (including identity copy-image validation),
stage catalogs and growth-arena/layout admission. Story stage counts are
95 Integral, 93 Japanese, 96 US and 94 for each PAL release; VR counts are 105.
This verifies source admission, not gameplay of every region/mod combination.

### Ordered legacy groups are declared, not inferred

An adjacent `ketchup-legacy.json` declares an author's sequential PPF build:

```json
{
  "schema": 1,
  "ordered_groups": [
    {
      "id": "example-mod",
      "patches": [
        {"file": "first.ppf", "sha256": "<64 hexadecimal characters>"},
        {"file": "second.ppf", "sha256": "<64 hexadecimal characters>"}
      ]
    }
  ]
}
```

Selected members are hash-checked and reordered into the declared order;
disabled members need not be loaded. IDs must satisfy package ID rules.
Duplicate groups/files, path traversal, xdelta group members, stale selected
hashes and conflicting CLI group assignments reject preparation. Explicit
`--legacy-group` remains available. The runtime ignores the manifest itself
as a loose patch.

The English builder emits these manifests for both story folders and VR,
including the optional English grenade addon in the VR group. **Install
matching manifests beside older English PPFs when upgrading the ASI.**
No English filename automatically receives privileged composition semantics.
The accepted PPF payloads need not change; do not modify the old ZIP in place
just to add metadata. Raw builds remain independent of this collection format.

Legacy target normalization can discard whole trailing stage sectors only
after verifying that every discarded byte is zero and that all tag extents
are valid. It then updates the sector count. Strict resource/package parsing
remains unchanged by default; header-only input cannot establish zero padding.
This handles packers retaining an unused final sector without treating
nonzero or unknown stage data as padding.

### Selected official patches and priority

The composition baseline is **selected official CD-ROM effects, then
MGSM2Fix built-ins, then user mods**. It records actual native registrations
in order, after the collection's platform/controller selection and existing
filters, rather than loading every entry from `title_patchdata.psb`.
Descriptor contents, geometry and conditions (including inactive conditional
records), selected highp state and RAM ownership identity participate in cache
provenance. Native accelerator hooks are not ordinary patch-table records
and remain separate.

When a lower-priority positional baseline exists, PPF/xdelta and resource/file
package composition use the semantic path instead of silently retaining old
offsets after relocation. Structural edits carry lower-priority changes in
retained, unchanged resources by verified identity. A user replacement owns
its complete resource and can supersede the official/built-in version there.
This is **not** a bytewise merger within a replaced resource or an instruction/
pointer relocator. Independent user/user conflicts still reject unless
identical; unowned structural changes reject instead of being guessed.

Packages pinned to the actual effective baseline remain strict. PSX packages
pinned to either verified empty native inventory can instead be checked against
the unpatched source and rebased onto the selected native baseline. File edits
preserve disjoint lower-priority bytes and explicit write intent. Arbitrary
prepatched baselines are not admitted as substitutes. An intentional package
dependency on selected PPF bytes retains its exact post-PPF baseline check;
failure is never retried as unsafe positional composition.

### RAM and live-condition boundaries

RAM ownership is captured only around the collection's `setDefaultPatch_MGS`.
Record extents are inspected once and the existing native byte writes supply
the owned data; no extra per-byte Squirrel extraction is added. Arbitrary
runtime RAM traffic and trailing controller writes are not patch input.

- `DisableRAM` continues to suppress ordinary selected RAM records.
- The record at physical `0x200000` is fixed collection mailbox/control ABI.
  It remains enabled and is **never** put into periodic mod RAM repair.
- Enabled ordinary RAM records are projected into disc payloads through the
  existing per-disc mappings in `mgs1.h`, splitting at cooked-sector boundaries.
  The complete captured replacement bytes enter the official baseline before
  built-ins and user mods, using the existing semantic file/resource compositor.
  The final effective boot bytes are mapped back to physical RAM at publication.
  Unmapped extents, aliased files or an allocation inconsistent with the verified
  image reject. There is no blanket boot-mod/RAM conflict guard any more, nor
  any new arbitrary MIPS instruction/pointer relocation.
- The mapped executable is selected by its verified allocation, not by the
  `SYSTEM.CNF` bootstrap path. PAL story releases preload `/MGS/MGS1.EXE;1`;
  Special Missions preloads `/MGS/SLES_021.36;1`. Their root-level bootstraps
  are different files. Whole-disc views must preserve both allocations.
- Composed boot RAM is replayed on publication and after the collection's
  `setDefaultPatch_MGS` initialization/reset scope. The scoped capture finishes
  before replay, so replay is not recaptured as official input. Only the existing
  mod/built-in write ownership remains in periodic repair: ordinary official
  text may contain legitimate runtime-mutated fields and must not be frozen
  merely because its initialization blob rewrites a large arena.
- Missing, incomplete or mismatched scoped ownership is an explicit error.
  Failed composition does not publish a partial disc plan or deferred mod RAM.
- Late native registration, a changed selected RAM identity, or a changed
  relevant highp condition invalidates a prepared relocated baseline. There
  is **no automatic live recomposition**: the next relocated read logs a
  critical error and terminates rather than serving stale data. Restart/reload
  the disc with the intended selection; do not hot-change these conditions.

The last boundary is intentionally conservative and still needs real-VM
lifecycle acceptance. The accepted official-CD installation uses
`DisableRAM=true`, `DisableCDROM=false` and `DisableFont=true`; it therefore
does not establish ordinary official-RAM-enabled gameplay coverage.

### Verification recorded so far

- Real selected Windows/Steam CD/RAM fixtures were verified for all 19
  profiles, with highp off/on and RAM filtering off/on. Legitimately absent
  named payloads were explicitly recorded and skipped, matching the collection
  script's null-path behavior; extraction/checksum failures were not ignored.
- Identity semantic import preserved each official baseline. Every officially
  changed stage was relocated individually and read back byte-for-byte:
  17-24 per story disc, 53 Integral VR, and 52 each US/EU VR, for both highp
  states. This proves transport of selected CD bytes, not arbitrary RAM/code
  relocation or gameplay.
- Accepted Mint/English regression with the new manifests passed on both story
  discs: 95 complete stage oracles, eight non-stage file oracles and all 3,763
  boot RAM values/write masks per disc, plus equal cold/warm cache output.
- Integral VR's three nonempty English/grenade selections each passed all 105
  canonical complete-stage oracles, both without official CD patches and with
  the real selected official CD baseline. The independent priority oracle
  carries official bytes only into retained resources unchanged by the user.
  English/grenade both off selects no user PPFs. Canonicalization verifies and
  removes only unused zero-filled tail sectors/alignment, not live resources;
  this is not a claim of identical physical allocations or VR gameplay.
- Native archive, package and legacy tests cover bounds, corrupt indices,
  regional target isolation, declared groups, resource priority, structural
  carry, verified raw-baseline rebasing and forged-baseline rejection.
  RAM ownership, inventory, disc-change handshake and primitive tests pass;
  the English Python suite has 58 passing tests and both changed Python files
  pass syntax validation. x64 and Win32 archive/legacy/package suites and
  GB/DS/shared decoder regressions also pass. Release x64/x86 runtime builds
  are checked with deployment hooks disabled; x86 does not gain a native PSX
  resource adapter.

#### Official-CD test deployment (2026-10-26)

The user selected an official-CD test with the existing Mint/English inputs.
Before deployment, both actual installed story selections were copied to
private staging and checked against all their declared member hashes. They
compiled with the real full Windows/Steam official CD fixtures for both highp
states, with byte-identical cold/warm output and verified read-back: 25 rebuilt
stages and one ISO file per disc; 8,585 / 8,600 proof sectors. Live native
filters can select a different baseline, which the runtime captures directly.

The first deployed x64 ASI had SHA-256
`5e88ac6b4ed6314481ecca5c6a120f619785437da87535a0f3a4d2d17df8eca7`,
with matching build symbols and hash-pinned manifests added to both story
folders. All 515 pre-existing mod files are hash-verified unchanged. No VR
payloads, saves or existing caches were changed. The only INI change is
`DisableCDROM=true` to `DisableCDROM=false`; `DisableRAM=true`,
`DisableFont=true`, English selection and unrelated settings are preserved.

The local backup `mod-backups/ketchup-official-cd-20261026-021920` contains
the actual pre-test ASI/PDB/INI/log, original mod-file inventory, before/after
hashes and `Restore.ps1`. The script validates backup/current-file integrity,
retains the test log, restores original components and removes only the two
new manifests. It refuses to overwrite files edited after deployment.

The first run aborted in `OfficialRamCapture::Finish()` with
`Incomplete official RAM patch initialization`. The local dump established
that `setDefaultPatch()` tail-called `setDefaultPatch_MGS()`: the physical
Squirrel frame had `_ncalls=2`, and both return debug events identified the
same innermost closure. The first event had already finished a legitimate
empty RAM scope; dispatching the second event attempted to finish it again.
This was duplicate callback dispatch, not an unproven relocation or missing
RAM bytes. The failed runtime, symbols, INI, log, dump and debugger proof are
preserved in the backup's `failed-first-run` directory.

The dispatcher now gates repeated physical-frame return events per VM, before
running return handlers. RAM scope validation remains strict. Native regressions
cover two/three-event tail returns, nested frames, sibling VMs, frame reuse,
invalid counts, and exactly-once publication of empty/populated RAM captures;
an actual second `Finish()` still rejects. The standalone native suite and
Release x64/x86 builds pass.

The corrected deployed x64 ASI has SHA-256
`bc79f6284c8a58dfd51be786008c13614d6959a331bcc2958446156200e71c88`.
The retry replaced only the ASI/PDB, preserving the current user-edited INI,
manifests and mod payloads. The authorized startup check launched the game
without save/gameplay input from the assistant. The retained
`tail-return-startup.log` records:

- Startup proceeds past the original abort into title/opening, with a
  responsive game process.
- Disc 1 prepares 10 legacy PPFs and one package, rebuilding 25 stages and
  one ISO file; it publishes 17,570,031 bytes across 8,586 sectors.
  Cold preparation takes 5,271.6 ms; a subsequent same-process cache hit takes
  325.2 ms with the same output identity.
- The subsequent disc-2 selection prepares 11 legacy patches, rebuilding
  25 stages and one ISO file; it publishes 17,600,751 bytes across 8,601
  sectors in 8,563.2 ms. The disc-change handshake receives acknowledgement.
- No MGSM2Fix critical/error entries or new dump are observed. The log ends
  with the collection's normal quit flow.

These observations verify live capture/publication and the logged disc-2
handshake, not visual mod correctness or the complete gameplay matrix.
Remaining acceptance includes title/reset/save-state lifecycles, broader
story progression and relevant highp behavior. Keep graphics/patch conditions
stable during the first pass; do not mistake startup or offline regional
checks for successful gameplay.

The user subsequently confirmed correct appearance/gameplay and the disc
transition for that deployed official-CD build. This accepts that test scope,
not the newer RAM-enabled composition or the full reset/save-state matrix.

#### Mapped official RAM composition (2026-10-26)

The user's proposed route is now implemented: **RAM addresses -> existing
disc mapping -> shared official CD/RAM baseline -> built-ins -> user mods ->
final boot RAM writes**. No Integral-specific string rules, new patch format,
or separate RAM compositor are introduced.

All 19 selected RAM fixtures were audited against the collection's 11
immutable LZ4A boot snapshots. The ordinary records cover item/codec/storage
text arenas; the separate 2,108-byte control initialization remains at physical
`0x200000`. Ordinary selection sizes, excluding that control record, are:

| Release | Records | Written bytes | Bytes differing from boot snapshot |
|---|---:|---:|---:|
| Integral story, each disc | 11 | 3,070 | 171 |
| Integral VR | 9 | 2,920 | 167 |
| Japanese story, each disc | 11 | 3,013 | 167 |
| US/UK story, each disc | 12 | 2,603 | 179 |
| German story, each disc | 14 | 2,980 | 201 |
| French story, each disc | 14 | 3,078 | 246 |
| Italian story, each disc | 14 | 2,912 | 201 |
| Spanish story, each disc | 15 | 2,955 | 261 |
| US VR / Special Missions | 22 | 14,266 | 610 |

The installed English PPFs explicitly own 3,763 boot bytes per story disc.
Naively replaying the official blobs would conflict with 2,688 of them;
2,646 conflicts come from the 2,895-byte item blob alone. That blob changes
only 70 bytes relative to the snapshot. Composition preserves the explicit
mod ownership rather than replaying the blob over the English output.

Boot snapshots establish those audit comparisons but are not a new runtime
dependency. Selected RAM capture already owns the full replacement payload,
including unchanged and zero bytes. Those explicit writes can be projected
directly onto the verified washed ISO's executable allocation; no code is
reconstructed from zero-filled sectors, and no LZ4 decoder is added to the ASI.

Both installed English/Mint selections pass with ordinary RAM disabled/enabled
and highp off/on. Each of the eight combinations retains 25 rebuilt stages,
one modified ISO file and byte-identical cold/warm output. Every final RAM value
and write-mask address matches an independent ordered overlay: 3,763 bytes
with ordinary RAM disabled and 4,115 with it enabled. The latter includes
81 actual official byte changes outside the English ownership mask.

Native tests cover RAM/disc round trips, cooked-sector crossings, explicit
zeros, record ordering, disabled records, mailbox isolation, invalid mappings,
bootstrap/main-executable separation and semantic priority alongside an
independent structural xdelta. Release x64/x86 builds pass. The source build
also passes 76 real regional CD/RAM semantic round trips: all 19 images with
ordinary RAM off/on and highp off/on, including the PAL/Special Missions
bootstrap distinction. These offline checks alone do not establish
initialization/reset acceptance in the real VM.

#### RAM-enabled deployment and ownership handoff (2026-10-26)

The authorized test backed up the accepted runtime and changed only
`DisableRAM=true` to `false`; official CD patches remain enabled and HD fonts
disabled. All 517 installed mod payloads/manifests remain hash-identical.
The backup is `F:\MGS1\mod-backups\ketchup-official-ram-20261026-031712`;
its `Restore.ps1` integrity check passed before the corrected startup.

The first run aborted in `ApplyComposedRam`. The matching dump/PDB prove
the exception was `Official RAM selection changed; restart the disc to
recompose boot RAM`: the published RAM belonged to `980/JAPAN`, while
Integral's early, empty initialization already belonged to `99/INTEGRAL`.
That legitimate image handoff precedes release of the outgoing CD manager.
The original failure's dump, runtime, symbols, INI and log are preserved in
the backup's `failed-first-run` directory.

The correction retires the outgoing composed RAM and periodic repair mask
at a scope handoff. It retains the outgoing manager's CD state and returned
buffers until their existing release/destruction boundary. New-image RAM
capture cannot invalidate that outgoing manager merely because its contents
are different. Genuine changes within a prepared image's own RAM selection,
native registrations or highp conditions still reject stale composition.
Focused scope-handoff, empty/populated initialization, same-scope mutation,
return-gate and semantic tests pass, as do Release x64/x86 builds.

The corrected runtime is installed. The authorized startup-only retry, without
assistant save/gameplay input, records:

- Explicit retirement of Japanese composed RAM before Integral initialization.
- Integral's 3,070 selected official RAM bytes enter the common baseline.
- Disc 1 rebuilds 25 stages and one ISO file, publishing 17,570,383 bytes
  across 8,586 sectors. Cold preparation takes 5,270.1 ms; the same-process
  cache hit takes 385.4 ms with identical publication size.
- Composed boot RAM is replayed at publication and later initialization/reset
  callbacks, including 3,535 changed bytes initially and 2,688 after the
  official text is reapplied. These are changed-byte counts, not ownership
  mask sizes.
- The subsequent disc-2 publication contains 17,601,103 bytes across
  8,601 sectors, with the disc-change acknowledgement logged.
- The process remains responsive, with no MGSM2Fix critical/error entries
  or new dump at the observation point. The retained retry evidence is
  `owner-handoff-startup.log`.

This verifies the previously failing ownership boundary and live preparation/
replay. It is not user acceptance of RAM-enabled gameplay or the full
reset/save-state matrix.

#### Bitmap-font/CD-patch compatibility (2026-10-26)

The user's skewed English item-description screenshot reproduced with
`DisableRAM=true`, and the log confirmed ordinary RAM records were filtered.
Disabling official CD patches removed the distortion. A captured GP0
description packet was the normal 200x80 image sprite, not individual
skewed character polygons.

The exact defect is a width-only edit in the original font's ASCII descriptor
table. The collection changes lowercase `e` and `p` from eight pixels to seven,
without repacking their two-bit, eight-pixel-wide glyph data. The guest bitmap
decoder consumes `width * 12` pixels continuously; the wrong width shifts each
successive row's bit position. This is not conflicting English/RAM string
intent. Integral disc 1 has these edits in three copies of the font:

| Font copy | `e` raw offset | `p` raw offset | Width |
|---|---|---|---|
| 1 | `0x138CE4EC` | `0x138CE518` | 8 -> 7 |
| 2 | `0x180A9FAC` | `0x180A9FD8` | 8 -> 7 |
| 3 | `0x1835DEA0` | `0x1835DECC` | 8 -> 7 |

`DisableFont=true` now filters incompatible one-byte width edits at the
official Squirrel registration boundary, before native inventory capture.
The check uses the hash-verified source image, the bounded `font.res` header
and ASCII descriptor structure, not Integral filenames, raw offset tables or
translation recognition. Its immutable source reader is available without
live v2 hooks, so v1 and v2 share the configuration fix. HD-font-enabled
behavior, agreeing widths, unrelated data, vertical-only changes, compound
patches and unrecognized font layouts retain their existing behavior.
Each matching image/offset is logged once with the character, original/new
width and the packed-bitmap width retained.

Strict regressions cover descriptor limits, cross-sector source reads, raw
headers/tails and nonmatching writes. All 19 verified images and their official
fixtures were audited: six matching width-only edits on Integral disc 1 and
two on Integral VR, with unchanged glyph pixels in every case. Release x64/x86
builds and the semantic composition regression pass.

The authorized deployment is backed up at
`F:\MGS1\mod-backups\ketchup-bitmap-font-20261026-041117`.
It restores official CD and RAM patches while retaining `DisableFont=true`;
all 517 mod files/manifests remain unchanged. The startup log confirms exactly
six filtered edits, cold/warm English/Mint publication, composed RAM replay
and no critical/error records or new dump. The user confirmed that the same
item-description text now renders correctly. This accepts that visual case,
not the broader gameplay/reset/save-state matrix.

## Preparation and evidence

- Back up the installed INI, memory-card saves and collection save states.
  Use disposable copies for save/load and disc-change tests.
- Record the EXE/ASI SHA-256 hashes, game release, disc, INI and hashes of all
  selected PPFs. Keep other mods/settings identical when comparing backends.
- For the installed third-party translation, use `[Patches] DisableFont = true`
  in **both** v1 and v2 runs. The collection's native HD font lookup cannot
  handle its custom character encoding. Do not deliberately reproduce that
  known crash as a normal test.
- Change `[Ketchup] Enabled` or installed mod files only while the process is closed.
  Live mod-folder editing is not a supported hot-reload operation.
- Preserve each run's log before starting another run. Record the exact
  action and capture a screenshot when reporting missing text or textures.
  For crashes, retain the local dump and matching ASI/PDB.
- Native evidence should include all four successful hook installations and
  a publication line for the selected disc. Unsupported builds must clearly
  report v1 fallback. A publication count alone does not prove correct reads.
- An empty mod directory can still produce a nonempty plan because of
  built-in fixes. Compare with a baseline using the same configuration.

The user reports the suggested manual gameplay tests passed, including actual
disc changes and switching to unpatched releases, after disabling HD fonts for
the third-party translation. This closes the reported runtime smoke/lifecycle milestone,
not the developer instrumentation or future file-growth acceptance cases.
No independent end-to-end timing or memory-growth figures are recorded here.

## First manual pass

Run T01-T04 first, then T05 when a suitable disc-change save is available.
Each case should be reported as **Pass**, **Fail**, **Blocked**, or **Not run**.

### T01 - Vanilla behavior and v1/v2 baseline [P0, ready]

**Setup:** No external PPFs selected. Preserve built-in fix settings.

**Steps:** Cold-start with `[Ketchup] Enabled = false`; visit the title menu, start
gameplay and change area. Close the process, enable v2 and repeat.

**Pass:** Same text, textures, controls and progression; no crash or hang.
The v2 log confirms the native backend rather than fallback. Differences
already caused by configured built-in fixes are not attributed to v2.

### T02 - Third-party translation parity [P0, ready]

**Setup:** Install the existing third-party translation PPF set; `DisableFont = true`.

**Steps:** Repeat the same route under v1 and v2: title menu, opening
gameplay, a subtitle sequence, a Codec conversation, pause/inventory and an
area transition. Check any briefing/recap feature covered by the mod.

**Pass:** Matching translations and glyphs at the same checkpoints, no
garbled scripts or missing textures, and matching gameplay progression.
Do not judge untranslated content as a regression without checking v1.

### T03 - Switch patched and unpatched titles [P0, ready]

**Setup:** Translation PPF on Integral disc 1, no external PPFs on the comparison release.

**Steps:** In one process, enter Integral, return to the collection's title
selection, enter the unpatched release, then return to Integral. Repeat five
times. Do not remove files while the process is running.

**Pass:** The comparison release never inherits translated text or executable
changes; Integral retains its translation on every return. Logs select the
correct release/disc each time. No stale-sector symptoms or crashes.

### T04 - Reset, continue and save-state restoration [P0, ready]

**Setup:** One fixed release, disc, mod set and INI throughout.

**Steps:** Reach translated gameplay. Exercise the available game reset/
return-to-title path, continue from a memory-card save, and separately save
and restore a collection save state. After each restoration, trigger a new
area or resource load; do not check only the already-resident scene.

**Pass:** Translation and progression remain correct after new reads, with
no lost executable patches or stale resources. Repeat each supported path
three times. A reset need not publish a new plan if it retains the manager.

**Scope:** Loading a state made with a different mod set is a separate,
currently undefined compatibility policy, not a requirement of this case.

### T05 - Real disc change and return [P0, needs suitable save]

**Setup:** Translation PPFs for both story discs and a disposable legitimate save
near the disc-change sequence.

**Steps:** Follow the game's actual disc-change prompt. Continue far enough
on disc 2 to load translated resources. Then use the collection's supported
route/save to return to disc 1.

**Pass:** Each disc loads its own content and plan. No disc-1 bytes leak into
disc 2, no missing translation after the swap, and no hang during teardown.
Record the selected image, disc ID and publication totals for each change.
Changing a frontend selection alone is not a substitute for this test.

### T06 - Story/VR isolation [P1, ready]

**Setup:** The story and VR translation PPFs in their respective folders.

**Steps:** Enter story gameplay, return to selection, enter Integral VR,
start a mission, then return to story. Repeat three times.

**Pass:** Correct release-specific text/resources each time, including a
fresh resource load after returning. No stale RAM repair from the other title.

### T07 - Removing and restoring a mod [P1, ready]

**Steps:** Close the process and move the translation PPFs outside the mod tree.
Cold-start the same release and compare against T01. Close again, restore
the files and repeat T02's first checkpoints.

**Pass:** Only the restored run has translated content; no externally patched bytes
survive the unmodded restart. Baseline built-in fixes remain intact.

### T08 - Lifecycle soak and loading performance [P1, ready]

**Steps:** Run 20 T03-style patched/unpatched transitions, reaching a fresh
area/resource each time. Record private bytes and handle count at comparable
idle points. Separately perform five cold process launches per backend with
the same PPFs, route, logging level and font settings.

**Pass/evidence:** No crash or loss of patches. Record whether memory/handles
plateau or grow with each cycle; a repeated full-plan-sized increase needs
investigation. Report end-to-end load-time median and range for each backend.
Record native preparation time separately: its publication timer and the
synthetic lookup benchmark are not end-to-end loading measurements.

## Existing automated checks [ready]

From an x64 Visual Studio developer prompt at the repository root:

Configure the check tree once with
`cmake -S tools\ketchup-deps -B x64\ketchup-checks -A x64 -DKETCHUP_BUILD_CHECKS=ON`.
The individual examples below use that tree and link the shared compiled core.
For the complete cross-console gate, use the
[acceptance runner](Ketchup-v2-acceptance.md).

```bat
cmake --build x64\ketchup-checks --config Release --target test_ketchup_sector
if errorlevel 1 exit /b 1
x64\ketchup-checks\Release\test_ketchup_sector.exe
```

Optionally pass local PPF paths as arguments to the executable. These checks
need no source image: they compare prepared sectors with ordered raw writes
on zero-filled sectors. They do not validate the target release, official
patch ordering, native hook ABI, live pointer lifetime or boot RAM mirroring.

| Existing coverage | Required result |
|---|---|
| Random ordered writes and overlaps | Every touched byte equals the independent ordered-write reference; untouched bytes remain unchanged. |
| Raw-sector crossings | A record spanning offset 2351/2352 reaches both sectors without clobbering adjacent bytes. |
| Native blocks larger than 2048 bytes | First span and cooked continuations match the native descriptor rules; raw headers/tails outside the writes stay unchanged. |
| PPF headers, undo data and DIZ trailers | Valid combinations decode correctly; malformed/truncated inputs are rejected before record application. |
| Invalid ranges | Empty, overflowing and invalid cooked writes are rejected without partially changing the builder. |
| Four-slot output reuse | Native input remains unchanged; another slot does not invalidate a returned buffer; reused slots do not retain old overlay bytes. |
| Configured overrides | Overridden bytes participate in normal last-writer precedence. |

Pinned local fixtures verified on 2026-10-23:

| Translation fixture | SHA-256 | Records | Unique bytes | Sectors |
|---|---|---:|---:|---:|
| Integral story disc 1 | `C6A26F1E584727B8F704C7A24760A74930EA95A70B08A4D71A7F9DFE1A3B92F6` | 107869 | 1991270 | 1503 |
| Integral story disc 2 | `8920B6AC30BF405A59EB0CF444FEC552CEA00FA98AB9C0433FD1A5F048E9163D` | 94738 | 1733196 | 1205 |
| Integral VR | `D075DA0F0D23BA7630D4AAB713309FA54BCC82DF6FF533CB74F3329BE34785BA` | 7011 | 107420 | 268 |

These totals are per-file core outputs, not unconditional runtime-plan
totals: built-ins, selection and other PPFs can change the composed result.

## Developer verification [instrumentation/fixtures still needed]

Do not install arbitrary marker writes into playable data. Use a controlled
fixture/source and an in-process read oracle or debugger.

| ID | Case and procedure | Required oracle |
|---|---|---|
| D01 [P0] | Apply patch A, read a sector repeatedly, release patches, rebuild as B, then reread; include more than four sectors and backward seeks. | All 2352 output bytes match the ordered reference on every read. Native cache bytes remain unchanged by Ketchup. Check pointers only for their supported slot lifetime, never after manager destruction. |
| D02 [P0] | Read while exercising native setup, release and destruction; interrupt preparation with a manager change in a harness. | No freed-buffer access, deadlock or publication for the old manager. Pending storage is released. A rejected transaction does not leave its RAM half active. Use sanitizers/debugger, not just logs. |
| D03 [P0] | Place distinct official, built-in, A and B writes on the same safe fixture byte. Test equal-value overlaps and reverse selected A/B order. | Current v2 contract: official writes, then built-ins, then selected files in plan order. Last selected write wins; conflicting sources are reported within the diagnostic limit. Check the actual byte and repeat after cache reuse. Test later official registration separately; do not assume it behaves like v1. |
| D04 [P0] | Patch a known boot-executable byte; reset and restore a same-mod state. | Guest RAM reaches the expected value and unrelated RAM does not change. CD-sector correctness alone does not satisfy this test. |
| D05 [P0] | Mix a valid fixture with a malformed PPF; separately submit a valid PPF containing a write outside the native 32-bit range. | Malformed PPF contributes no writes; other valid files may load. Native range failure rejects the complete prepared native plan and its RAM writes. Both outcomes are explicitly logged. |
| D06 [P1] | Run on an unsupported EXE build and simulate each hook-install failure in a harness. | Explicit v1 fallback and normal v1 behavior; no partially active native overlay. Do not patch the user's EXE to simulate this. |
| D07 [P0, known gap] | Validate a patch against the wrong original release and a mismatched PPF block check. | Desired behavior: reject before activation. Current block checks are skipped, so this is not a passing capability and should not be tested by playing a knowingly mismatched image. |

## Offline stage compiler

The independent [placement allocator](../../src/ketchup/psx/ketchup_layout.h) and
[Integral stage compiler](../../src/ketchup/psx/ketchup_stage.h) can now prepare a
`StageRelocationPlan` containing placements and a `SectorPlan`. They do not
open files, publish runtime patches or change the play-test build.

`CompileStageRelocations` takes:

- The actual image geometry in complete 2352-byte sectors.
- A caller-verified stage-directory **table** snapshot and its base LBA;
  include table padding if needed, but not the stage payloads in STAGE.DIR.
- Explicitly approved free-space arenas, not a list discovered by zero scans.
- All known occupied extents, including allocated pages that contain zeroes.
- All pre-existing raw write ranges. Native cooked-continuation descriptors
  must first be expanded to their actual raw ranges.
- Ordered replacements identifying a directory offset field, its expected
  source value, the verified original stage sector count, and the complete
  rebuilt stage bytes.

The compiler checks the expected directory field and signed 16-bit stage
length, reserves the directory/all source stages/occupied sectors, places
replacements deterministically, and emits complete cooked payloads plus
four-byte directory updates. It preserves raw headers/tails and old extents;
even zero replacement pages are written. Failure returns no partial plan and
does not mutate caller-owned inputs.

Known raw edits to a source stage or its updated directory field are rejected,
not silently stranded by relocation. This is conservative: composing those
edits at resource level is still caller work. A full occupied allocation must
be supplied even if its selected patches write only a few of its sectors.

This is not a release/ISO validator, resource rebuilder, PPF importer, automatic
free-space detector or disc extender. The caller must validate source identity,
read original stage counts, rebuild valid internal resources, and inventory
official patches and other mods. No offsets or DUMMY3M allocations are
hard-coded. Output is for the emulator overlay, not an ECC-repaired physical
disc image. Publication/cache serialization and runtime integration remain
separate work.

Compile and run the synthetic fixture tests from an x64 Visual Studio prompt:

```bat
cmake --build x64\ketchup-checks --config Release --target test_ketchup_stage
if errorlevel 1 exit /b 1
x64\ketchup-checks\Release\test_ketchup_stage.exe
```

Coverage includes ordered batch placement, a bitmap allocation oracle,
alignment/fragmentation, occupied zero sectors, 100,000 legacy write ranges,
boundary-spanning raw writes, multi-sector directory addressing, exact output
bytes, untouched old data/raw envelopes, zero-page writes, signed stage-size
limits, conflicting source edits, exhaustion and failed-batch rollback.
These fixtures validate layout, not game-valid resource structures.

## Verified source preparation

[`ketchup_prepare_stage`](../../tools/ketchup_prepare_stage.cpp) is an offline
command, separate from the live native loader. From an x64 Visual Studio
developer prompt at the repository root:

```bat
cmake -S tools\ketchup-deps -B x64\ketchup-checks -A x64 -DKETCHUP_BUILD_CHECKS=ON
if errorlevel 1 exit /b 1
cmake --build x64\ketchup-checks --config Release --target ketchup_prepare_stage --parallel
if errorlevel 1 exit /b 1
cmake -E copy x64\ketchup-checks\Release\ketchup_prepare_stage.exe "%TEMP%\ketchup_prepare_stage.exe"
if errorlevel 1 exit /b 1
"%TEMP%\ketchup_prepare_stage.exe" "IMAGE.bin" EXPECTED_SHA256 preope "relocated.ppf"
```

The required digest identifies the exact original raw track. Record it from
a trusted source before preparing changes; there is no bundled known-good
release database. The source is opened read-only, denying write/delete sharing,
and its complete selected range is hashed before inventory or compilation.
For a track embedded in a container, append `--image-offset BYTES
--image-sectors COUNT` (decimal, 2352-byte sectors). The digest then covers
only that explicit subrange. The command does not parse collection archives,
decompress PSBs, infer track boundaries or extract a large temporary image.

Without `--replacement`, the effective stage is relocated byte-identically,
but the default compiler still rejects known source-stage edits.
To prepare growth, append `--replacement "rebuilt-stage.bin"`; the entire
sector-aligned stage, internal resource layout and signed header sector count
must already be valid. Merely appending unused padding is not G02.

Append `--patch "selected.ppf"` for **every existing disc patch**, in actual
application order, including official patches. The importer:

- Requires raw-image PPF3 with a matching original 1024-byte source block
  check, and rejects absent/mismatched checks or out-of-range writes.
  That small check alone does not certify a patch's intended release.
- Reads ISO9660 allocations and both original/effective stage catalogs.
  Only complete, originally blank DUMMY3M payload sectors are candidates;
  its partial trailing sector, other ISO allocations and entire original/
  effective stages remain occupied, including unwritten zero pages.
- Reserves every sector touched by imported raw writes. Changes to ISO
  metadata or stage-table structure/names are unsupported and rejected.
- By default rejects known edits to the stage being relocated or its pointer field.
  Dependent patches are not silently lost or automatically retargeted.
- Emits only the replacement payload and directory field as PPF3, including
  a source block check. The serialized output is reimported and the requested
  stage reconstructed byte-for-byte before any output is written.
- Publishes via a new `.pending` file and a non-overwriting rename. Failure
  leaves existing outputs/source files intact and removes owned partial output.

**Limit:** the caller must supply a complete patch inventory. The command
does not discover live descriptors by itself; use the diagnostic native
snapshot below instead of manually guessing them. Neither path certifies
compatibility with native accelerated resources or arbitrary rebuilt resource
layouts. Do not install a bare-source proof alongside an unrelated mod stack.
PPFs without source block checks are intentionally unsupported here even
though the existing runtime accepts them. Raw headers/ECC are preserved,
not regenerated: the output is for emulator overlays, not a repaired physical
disc image. No DLL rebuild or deployment is needed to run this command.

### Native disc inventory and exact-stage composition

The runtime now has an **opt-in diagnostic exporter**, separate from normal
loading. A build containing this change must be installed manually to collect
a live snapshot; the offline tool alone cannot capture the game's descriptors.
Live Japanese, English and Integral captures have now succeeded; repeated
captures for each release are byte-identical. This closes the live collection
gate, not the relocated-stage gameplay/read-consumption gate.

```ini
[Ketchup]
Enabled = true
InventoryDirectory = ketchup-inventory
```

Restart after changing these settings. The directory is relative to the game
EXE (or may be absolute), and **must be outside the mods tree**. Leave the
value empty for normal use: there is then no extra registration hook, native
descriptor scan or diagnostic source-sector read.

Enter the intended release/disc with the exact baseline settings and selected
mods. After Ketchup publishes, the collector:

- Copies the native descriptor effects in registration order, then applies
  Ketchup's overlay last, matching the reader's precedence. Game-owned buffers
  are never transferred or retained by the exported plan.
- Queries `highp` through the same native info-command interface used by the
  sector reader, without Squirrel's default-return behavior. Conditional
  patches are resolved for that captured mode; this is not a portable
  conditional mod.
- Checks descriptor layout, native cooked-continuation rules, address ranges
  and bounded input/output sizes. Invalid or unsupported descriptors reject
  export, not the already-published normal patch plan.
- Reads the native source block from sector 16 before Ketchup's output overlay.
  Export is refused if any native registration has touched that sector during
  the manager's lifetime, even if later released/inactive: the native cache
  cannot then establish the original source check safely. An unavailable
  source sector or unresolved `highp` value also fails explicitly.
- Writes a uniquely named, source-checked PPF3 in the diagnostic directory,
  with one summary containing its path, source name, descriptor totals and
  captured `highp` mode. There is no per-record/sector logging.

Keep that snapshot with the matching game log, EXE/ASI hashes, INI, release,
disc and selected-mod hashes. It describes **the disc-only publication
boundary**, not RAM patches, native accelerated resources or future writes.
Additional native registrations produce a stale-snapshot error; recapture
after changing any settings/mods or conditional state. Failure to export is
logged without silently falling back to an incomplete inventory.

Use the snapshot **instead of**, not in addition to, the individual PPF stack:

```bat
"%TEMP%\ketchup_prepare_stage.exe" "IMAGE.bin" EXPECTED_SHA256 preope "relocated.ppf" --inventory "captured-snapshot.ppf" --compose
```

Add the image-range arguments above when using an embedded track. `--inventory`
and `--patch` are mutually exclusive; unmarked/malformed snapshots and
original-block mismatches are rejected. The expected full-range SHA-256 is
still mandatory: the small PPF source check is not a release certificate.

`--compose` copies **exactly the effective stage**, including the known edits
already applied at that layout, then writes one new directory pointer. It
preserves other baseline writes and reserves entire original/effective stage
extents. Recognized Mode 2 Form 1 EDC/P/Q updates may remain at their old
addresses: their complete effective tails must match the existing CD-ROM
reference algebra. Header/subheader changes and non-derived tail changes are
rejected. Destination raw envelopes remain untouched, as for other emulator
overlays. Record boundaries do not determine logical ownership.

`--compose` cannot be combined with `--replacement`: this is not permission
to replay old offsets onto an arbitrary rebuilt resource. Keep the default
strict compiler for arbitrary replacements. The explicit G02 editor below is
the first narrow resource-aware composition path; it does not enable generic
offset retargeting. Captured snapshots are diagnostic inputs, **not installable
mods**; only an approved, separately prepared relocation should be considered
for the controlled G01 gameplay test, with the identical baseline stack.

With `InventoryDirectory` enabled, a generated PPF carrying the controlled
relocation description also arms a diagnostic read proof. It owns a copy of
each complete replacement payload, excludes partial metadata writes, and
checks the final bytes returned by the native sector hook. It logs arming,
the first match and completion once per publication; repeated reads do not
inflate coverage. A mismatch rejects the proof with an error, and release,
destruction, setup and a new publication discard the old proof. Empty
`InventoryDirectory` leaves this diagnostic inactive.

An armed/published line alone is not a pass. All expected payload sectors must
actually be returned and match, alongside a visual test of the relevant
resource. The proof establishes native-reader returns, not guest execution
or arbitrary host-accelerator compatibility.

### Source adapter regression checks

```bat
cmake --build x64\ketchup-checks --config Release --target test_ketchup_source
if errorlevel 1 exit /b 1
x64\ketchup-checks\Release\test_ketchup_source.exe
```

These synthetic tests cover SHA-256 rejection, read-only ownership, valid and
invalid embedded ranges, ISO bounds/endian fields, partial DUMMY3M tails,
stage-directory terminal entry bounds, ordered patch occupancy, unwritten
pages, conflict rejection, and source-to-PPF-to-stage round trips. A full-image
byte oracle checks every raw byte, including old content and sector envelopes.
They also cover exact effective-stage composition, pointer ownership,
recognized EDC/ECC updates and rejection of unsupported header/tail edits.
The parity fixture is independently pinned to the existing `cdecc.py`
implementation. `tests\test_ketchup_inventory.cpp` separately checks native
descriptor order, conditional selection, cooked continuations, Ketchup's
precedence, invalid descriptors, snapshot serialization, full-payload read
coverage, PPF chunk reconstruction, single-sector completion, repeated/
out-of-order reads, failed-proof rejection and publication reset. Both suites pass
on x64/x86 and under x64 AddressSanitizer.

### Recorded real-source offline proof

An unchanged `preope` was prepared from the Integral track at offset 0 in
`dlc_japan.bin`, explicitly bounded to 305,981 raw sectors (719,667,312 bytes).
Its independently computed source SHA-256 is:

```text
df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea
```

The stage moved from LBA 163,903 to 292,330, retaining all 87 payload sectors.
An independent PowerShell decoder located the source through ISO/stage
records, reconstructed the emitted raw-sector writes and checked every
destination byte and the complete affected table sector against a reference.
It confirmed 178,176 replacement bytes plus one 4-byte field update, untouched
raw envelopes and no writes elsewhere. Original and reconstructed stage data
share this SHA-256:

```text
88ee8414891236dc72621d199e2d780e82f3b6d36b42d8679b3f955544154d23
```

The PPF was 186,320 bytes, with no shifted disc tail. CLI checks also confirmed
that wrong hashes and existing output paths fail without overwriting a file
or leaving an owned `.pending` output behind. Including the installed translation PPF
correctly rejected existing source-stage edits under the default strict mode.
This was a bare-source offline proof, **not**
an approved patch for the installed mod stack; nothing was deployed. At that
point G01 gameplay and G02 genuinely exercised resource growth were still
open; the later live-stack G01 result is recorded below.

An additional offline `--compose --patch translation.ppf` proof now succeeds for the
same 87-sector stage and destination. The translation PPF includes derived EDC/ECC
edits, which are validated before copying only the effective payload. An
independent ordered-raw-write oracle confirmed the 178,180-byte output
footprint, every destination raw byte and the sole directory-field change.
Its effective-stage SHA-256 is:

```text
43fef359c472c4476b90fb8f2959db307d9a96e5003e30d2f9e487aa706e9bd4
```

The output is again 186,320 bytes. This checks translation composition, **not** a live
official/native snapshot or host-accelerator compatibility. Neither proof was
deployed; the generated scratch PPFs are removed after verification.

### Recorded live-stack G01 preparation

The matching live Integral log reports 421 native descriptors, 12 conditional,
`highp=true`, and 2,027,197 effective bytes. Four Integral captures are
byte-identical; their SHA-256 is:

```text
f42e2fce823eec9dfb97cbb04d420eeb20211ab19038e24aef29091183739b42
```

The selected snapshot is
`INTEGRAL_DISC1-washed-571693250-3.ppf`. Repeated English and original Japanese
captures are also identical within their respective releases. The log has no
inventory export or stale-registration failure.

Baseline identities for that capture:

| Input | SHA-256 |
|---|---|
| Game EXE | `67596d1860991d98a76fadff9558564e8e2b19472adcc324288d39c10bd61079` |
| Installed ASI | `a0c7c707445f4ee667018779acd8efdb0f1294cec6e31bf13eca9f4ddc2806fb` |
| INI | `2d67d6a92ddd540f0ea9ac2cfce98d3fdddc5455c082e680899d5726a73c2ec` |
| Integral disc-1 translation PPF | `c6a26f1e584727b8f704c7a24760a74930ea95a70b08a4d71a7f9dfe1a3b92f6` |

The captured installed ASI is not byte-identical to the prior staged collector
build. Its identity is recorded rather than assuming they match. The G01
diagnostic build is another binary; retain its new log and inventory so that
the effective test stack can also be checked.

Preparing `preope` with this snapshot and `--compose` passes source pinning and
serialized stage read-back. An independent decoder then located the stage
through ISO records and the effective directory, applied the live snapshot
in order, and verified every emitted raw byte. It confirmed:

- Original LBA 163,903, destination 292,330, still 87 payload sectors.
- Exactly 178,180 written bytes: 178,176 payload bytes and one 4-byte pointer.
- Stage-directory base LBA 136,654, pointer field at cooked byte 768.
- Unchanged destination raw envelopes, the complete expected directory sector,
  and no relocation writes to the original stage or unrelated sectors.
- Effective-stage SHA-256
  `43fef359c472c4476b90fb8f2959db307d9a96e5003e30d2f9e487aa706e9bd4`.
  It matches the earlier translation-only stage hash, but was independently measured.

The retained test output is `zz_Ketchup_G01_preope.ppf`, 186,320 bytes, SHA-256:

```text
c1e4bf1d46b775a1e6ac69406a2d71c1ff5a6eae03e5e81fbdf993b4911ae9f6
```

Only this generated relocation is an installable test patch; the inventory
snapshot is not. No installed file was changed during preparation.

The retained x64 G01 diagnostic ASI SHA-256 is
`2142c97f4e200e64e59282061388898ec5724bfbda9fe551359f8ad60898927c`;
its matching PDB SHA-256 is
`2bb1cd40f99fdee36a67522b95a8aa98138b2595673952a36bd553027e81b379`.
Release x64/Win32 DLL builds, focused source/read-proof tests on both
architectures, and x64 AddressSanitizer read-proof tests pass.

An offline replay of the actual retained PPF through the diagnostic helper
arms and completes exactly 87 out-of-order payload reads. This is a
simulation, not evidence of live game reads. Canonically composing the
captured inventory with the test PPF predicts a 3,184,410-byte post-install
snapshot with SHA-256:

```text
a9456b73f75db8731fce59c8a344e0ceefea0bd9d579f3b579983fa736d64d49
```

That prediction was subsequently matched by both live G01 captures, as
recorded below.

#### Controlled G01 test route

1. Close the game. Back up the current ASI, then manually install the x64
   G01 diagnostic ASI; keep its matching PDB available for any dump.
2. Copy only `zz_Ketchup_G01_preope.ppf` alongside the unchanged `translation.ppf` in
   `mods\INTEGRAL\INTEGRAL\0`. The `zz_` name sorts after `translation.ppf`; unknown PPF names
   are retained by the normal patch planner. Do not add the snapshot.
3. Keep `[Ketchup] Enabled=true`, `InventoryDirectory=ketchup-inventory`,
   `DisableFont=true` and all other baseline settings/conditional state
   unchanged. Use the same Integral story disc 1.
4. Cold-start the game, without loading a save state. `preope` is the
   **Previous Operations** viewer, not the opening gameplay/Briefing stage.
   Open Previous Operations, read through both Metal Gear and Metal Gear 2
   recaps, return to the title, then reopen it. Compare text, pagination,
   graphics and navigation to the translation baseline.
5. Retain the new log and inventory. Expect
   `Relocation read proof armed for 87 full payload sectors`, followed by
   `Relocation read proof complete: all 87 expected payload sectors were
   returned and matched`. Missing completion or any proof/export/stale
   error leaves the result blocked even if the viewer looks correct.
6. With the game closed, remove only the test PPF to undo relocation.
   Restore the backed-up ASI too if reverting the diagnostic build.

#### Recorded live G01 result: passed

On 2026-10-24 the user reported completing the prescribed manual test and
supplied the new inventory and matching game log. Both Integral snapshots,
`INTEGRAL_DISC1-washed-573310531-2.ppf` and
`INTEGRAL_DISC1-washed-573310796-3.ppf`, are 3,184,410 bytes and exactly match
the predicted SHA-256 above. The effective disc stack therefore matches the
captured baseline plus the approved relocation, not merely a similar-sized
publication.

The installed diagnostic ASI and test PPF match their recorded delivery
hashes. The EXE, INI and translation PPF retain their captured baseline hashes.
The native stack remains 421 descriptors, 12 conditional, `highp=true`,
with 2,205,377 effective bytes after relocation.

The game log records:

- `01:22:42.832`: `load preope`.
- `01:22:42.849`: first matched destination LBA 292,330.
- `01:22:43.431`: read proof completed; all 87 expected payload sectors were
  returned and matched, ending at LBA 292,416.
- `01:22:43.481`: stage `LoadEnd`, followed by scenario execution and the
  title-to-`preope` scene transition.
- A return to title, then `load preope` at `01:23:26.732`, `LoadEnd` at
  `01:23:27.382` and another title-to-`preope` transition, followed by another
  return to title.

The proof is deliberately one-shot per publication; the second entry does
not claim a second independent 87-sector byte comparison. The user's
reported manual completion supplies the visual test result; the log alone
does not prove per-page visual correctness.

There are no relocation-proof mismatch, inventory-export failure or
stale-registration messages. The log is not otherwise error-free: the known
attempt to parse `translation.txt` as PPF remains, and guest console `GCL:WRONG CODE 22`
and old-HZM-version diagnostics occur, including before the first `preope`
entry. Their causes are not established by this relocation test and no fix
or clean-log claim is made here.

This closes G01 for the recorded Integral/translation configuration: source-verified
preparation, exact effective-stack publication, observed relocated native
reads and user-reported visual testing. It does not certify arbitrary
resource layouts, all host accelerators or other releases. At that point G02
growth was still open; its later result is recorded below. Full enlarged-stage
lifecycle coverage remains open. Remove the G01
test PPF with the game closed before establishing the next fixture's baseline;
retain the original and post-relocation inventories and matching log.

### Controlled G02 resource growth [passed]

The first growth fixture edits MG1 cover texture `0xE625` in the effective
Previous Operations stage. It adds a visible **K2 GROW** label and deterministic
grayscale calibration raster to the lower-left part of the Foxhound artwork.
Only that rectangle changes visually. Texture dimensions, PCX/VRAM placement
and palette remain unchanged; the extra file bytes encode actual image pixels
using normal maximum-62 RLE, not padding or deliberately disabled compression.
`ketchup-g02-expected-cover.png` is an offline decoded preview, not a gameplay
screenshot.

The editor receives the complete source-checked effective stage through
`StageSource::CompileResource`. It validates the known stage tags, cache-relative
offsets, bounded PCX stream/palette and four-byte DAR alignment; edits the
texture; rebuilds the archive; updates its tag size and the signed stage-sector
count; and shifts subsequent padded resource blocks intact. Game code, translation
text/script, other textures, sound and cache-relative offsets are preserved.
Unsupported layouts or nonzero alignment data that would be consumed are
rejected. This is a deliberately narrow test fixture, not a general texture
replacement or arbitrary rebuilt-stage importer.

Prepare it with the original Integral track and the **pre-G01** live snapshot:

```bat
ketchup_prepare_stage.exe dlc_japan.bin df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea preope zz_Ketchup_G02_preope.ppf --image-offset 0 --image-sectors 305981 --inventory INTEGRAL_DISC1-washed-571693250-3.ppf --g02-preope
```

`--g02-preope` requires the `preope` stage and cannot be combined with
`--compose` or `--replacement`. Ordinary `--compose` remains exact-stage only;
arbitrary `--replacement` still rejects existing source-stage edits.

Recorded offline results:

| Item | Original | G02 |
|---|---|---|
| Edited PCX bytes | 7,132 | 13,152 |
| DAR bytes | 113,716 | 119,736 |
| Stage payload bytes | 178,176 | 184,320 |
| Stage sectors | 87 | 90 |
| Stage LBA | 163,903 | 292,330 |

The retained `zz_Ketchup_G02_preope.ppf` is 192,707 bytes, 811 records, SHA-256:

```text
210b5b5828ae5bc5117870be90ed5e6f8da36280887b14e49a8a0369a794d1d9
```

The grown stage SHA-256 is:

```text
ab8ef473d8fdb384db88655e483ce8615991f2fbd97a58cf919183df6aee94f4
```

An independent Python oracle using the existing `pcx4.py`, ISO and PPF
helpers reproduced the exact image edit and complete grown stage, checked
every affected raw-sector byte, and confirmed exactly 184,324 writes: all
90 complete payloads plus one four-byte directory field. Raw envelopes,
the original source stage and unrelated extents receive no relocation writes.
The decoder consumes the actual image stream, followed by its unchanged
769-byte palette and at most three alignment bytes. The 6,020-byte resource
increase therefore genuinely forces three additional stage sectors.

Optimized x64/Win32 growth and source-composition suites pass with `/W4 /WX`;
both suites also pass x64 AddressSanitizer. The final x64 and Win32 CLIs
produce byte-identical G02 output. Exact-stage G01 output remains byte-identical;
invalid mode combinations/stages and strict source-edit conflicts reject
without publishing output.

The predicted post-G02 inventory is **3,190,797 bytes**, SHA-256:

```text
e8cf7b87fd195288ba7c7f940a661ecd99a6d7954ab3f8b98e8e75321c29e76f
```

Both subsequent live G02 captures match this prediction exactly, as recorded
below.

#### Manual G02 acceptance and rollback

1. Close the game. Leave G01 removed. Copy only the G02 test PPF alongside
   the unchanged translation PPF in `mods\INTEGRAL\INTEGRAL\0`, keeping its `zz_`
   filename. Do not install an inventory snapshot.
2. Keep the installed G01 diagnostic ASI; **no new DLL build is required**.
   Preserve all baseline settings, including `[Ketchup] Enabled=true`,
   `InventoryDirectory=ketchup-inventory`, `DisableFont=true` and the same
   conditional mode. Cold-start Integral story disc 1, without a save state.
3. Open Previous Operations and select Metal Gear. Confirm the **K2 GROW**
   panel is visible on the Foxhound artwork, matching the offline preview.
   Browse both MG1/MG2 recaps, check translated text/navigation, return to title and
   reopen the viewer. MG2 artwork is not deliberately changed.
4. Retain the new log and captures. Require read-proof completion for **all
   90** payload sectors, LBA 292,330 through 292,419, plus the visible edit and
   the predicted inventory fingerprint. Arming, no crash, or 90 reads alone
   do not certify that the edited resource was displayed.
5. Remove only the G02 test PPF with the game closed to roll back.

Preparation did not install anything automatically. The user manually
installed the fixture for the following live test.

#### Recorded live G02 result: passed

On 2026-10-24 the user reported that the fixture works and supplied the game
log, new inventories and a screenshot. The screenshot visibly shows the
**GROW** label and calibration raster on the Foxhound artwork, behind the
normal translated recap text. It confirms that the enlarged image is actually
decoded and rendered, rather than merely included in a larger loaded stage.
This is separate evidence from the offline preview.

Both `INTEGRAL_DISC1-washed-575121812-2.ppf` and
`INTEGRAL_DISC1-washed-575122093-3.ppf` are 3,190,797 bytes and exactly match
the predicted SHA-256 above. The installed ASI retains the G01 diagnostic
build hash, the G02 PPF matches its delivery hash, and the EXE, INI and translation
PPF retain their recorded baseline identities. G01 is no longer installed.
The native snapshot reports the unchanged 421 descriptors, 12 conditional,
`highp=true`, and 2,211,521 effective bytes.

The matching game log records:

- `01:52:04.800`: `load preope`.
- `01:52:04.816`: first matched destination LBA 292,330, one of 90 payloads.
- `01:52:05.416`: read proof completed; all 90 expected payload sectors were
  returned and matched, ending at LBA 292,419.
- `01:52:05.465`: stage `LoadEnd`, followed by scenario execution and the
  title-to-`preope` transition at `01:52:05.516`.
- Return to title at `01:53:00.702`, then another `load preope` at
  `01:53:03.667` and successful title-to-`preope` transition at `01:53:04.381`.

There are no relocation-proof mismatch, inventory-export failure or
stale-registration messages. The known `translation.txt` parse errors remain; this is
not a clean-log claim. The byte proof is one-shot per publication and does
not claim a second independent byte comparison on re-entry. Screenshot
evidence confirms the edited resource, while the user's report supplies
the broader manual gameplay result, not an automated per-page visual oracle.

G02 is passed for this Integral/translation fixture: a genuine 6,020-byte texture
increase forces three additional stage sectors, the exact expected disc
stack is published, all 90 destination payloads are observed at the native
reader, and the changed resource is visibly used. The delivered PPF is only
192,707 bytes; no unchanged disc tail is shifted or distributed.

This does not certify arbitrary resource formats, other releases/backends,
all accelerators, or full reset/save-state/disc-switch coverage of an enlarged
stage. The observed title return/re-entry is a subset of G05, not a complete
G05 pass. The G02 test PPF can be removed with the game closed to restore the
translation baseline; keep the captures/log and user-supplied screenshot as evidence.

### Reusable DAR resource import

The offline tool now exposes the resource-aware rebuilding path independently
of the G02 artwork fixture. Its shared
[resource parser/editor](../../src/ketchup/psx/ketchup_resource.h) owns the effective
stage bytes, parses stage blocks and DAR entries, checks the selected resource
baseline, and rebuilds a changed archive without replaying old raw offsets.
The source reader and resource catalog use the same streaming
[SHA-256 implementation](../../src/ketchup/core/ketchup_sha256.h).

Use the build command under [source preparation](#verified-source-preparation).
In the examples below, define `IMAGE`, `IMAGE_SHA256` and `INVENTORY` for the
verified original track and complete live baseline snapshot. For an embedded
track, add the same `--image-offset BYTES --image-sectors COUNT` arguments
to **every** invocation. The earlier Integral example uses offset 0 and
305,981 sectors. Keep exports, snapshots and intermediate files outside the
mods tree.

```bat
rem 1. List effective file-resident DAR entries, sizes and SHA-256 hashes.
"%TEMP%\ketchup_prepare_stage.exe" "%IMAGE%" "%IMAGE_SHA256%" preope - ^
  --inventory "%INVENTORY%" --list-dar

rem 2. Export the selected resource, including its existing DAR padding.
"%TEMP%\ketchup_prepare_stage.exe" "%IMAGE%" "%IMAGE_SHA256%" preope "e625-original.pcx" ^
  --inventory "%INVENTORY%" --export-resource --dar-entry 1:e625.p

rem 3. Edit with an MGS-aware encoder, preserving geometry and PCXINFO.
rem    Keep the exported baseline hash, NOT the edited asset's hash.

rem 4. Build a new relocation PPF; replace RESOURCE_BASELINE_SHA256 below.
"%TEMP%\ketchup_prepare_stage.exe" "%IMAGE%" "%IMAGE_SHA256%" preope "my-artwork.ppf" ^
  --inventory "%INVENTORY%" --resource "e625-edited.pcx" ^
  --dar-entry 1:e625.p --expect-resource-sha256 RESOURCE_BASELINE_SHA256
```

`--list-dar` requires `-` as its output argument and writes only to stdout.
Export/import require an explicit `--dar-entry TAG:HHHH.TYPE`: a zero-based
**decimal stage tag index**, four hexadecimal resource-ID digits, and either
one ASCII type letter or four hexadecimal type digits. Thus `1:e625.p` and
`1:E625.0070` select the same entry. The tag index distinguishes archives
when a stage contains multiple `nd` blocks. Missing or duplicate matching
keys are rejected; the exporter does not guess.

The positional image hash identifies the **complete original selected raw
track**. `--expect-resource-sha256` instead identifies the **existing effective
DAR entry payload**, including its padding and all effects in the supplied
patch stack. It is mandatory for import and is not the replacement's hash.
A changed baseline is reported with its actual hash before any output is
published. Hash letter case is ignored.

Current editing policy:

- Listing/export covers resident `r/d`, file-resident `n/d` DAR archives,
  individual cached resources and standalone `s/b` binary tags. Import accepts
  PCX (`p`), KMD (`k`) and fixed-size binary `g`/`r`/`b` resources;
  other types remain read-only. For cache and `s/b` entries the tag index selects
  the resource itself, not a containing DAR, and its key must match exactly.
- Both MGS 4-plane 1-bit and single-plane 8-bit PCX are checked against the
  native decoding rules, including row boundaries and the 4-bit row-buffer
  limit. Zero-filled trailing slack is allowed: existing translation assets use it.
  Truncated streams, invalid palettes and nonzero trailing data are rejected.
- A raw PCX replacement must preserve the original 128-byte header, except that
  the 4-bit palette at bytes 16-63 may change. An 8-bit palette after the
  image stream may also change. Dimensions, stride, format, PCXINFO and
  VRAM/CLUT placement cannot change. Generic image editors may strip those
  game-specific fields and will then be rejected. Existing template-preserving
  encoders are in [pcx4.py](../../tools/integral-english/pcx4.py). The
  [PNG path below](#png-texture-authoring) preserves these fields automatically;
  neither path allocates new texture geometry.
- Advanced recipe/package imports may explicitly select `format: "pcx-native"`
  for a raw authored PCX. This permits native geometry, depth, stride and
  VRAM/CLUT metadata changes, retaining bounded PCX decoding and checking PSX
  transfer dimensions, coordinate ranges, 16-word CLUT alignment and palette
  upload capacity. Hardware transfer wrapping is allowed. This is **not** a
  VRAM allocator or a proof of collision-free/dynamically correct placement;
  authors must verify texture-page/palette ownership and rendering. Ordinary
  `pcx`, `png` and single-resource CLI imports remain layout-preserving.
- DAR/cache replacement payloads are aligned to four bytes. The containing DAR size,
  stage block alignment and signed sector count are rebuilt. Other resource
  bytes remain intact; changed cache groups receive new cumulative offsets
  and boundary sizes. KMD object/bone counts and parent/extension hierarchy
  remain pinned, while valid aligned geometry tables may grow or shrink.
  A changed archive/cache with nonzero old sector-alignment padding is rejected
  rather than silently discarding unknown bytes.
  Fixed-size `s/b` imports retain their exact payload length and preserve even
  nonzero sector-alignment padding.
- An unchanged import reconstructs the original effective stage exactly;
  preparation still emits its relocation, equivalent to `--compose`, rather
  than an empty PPF. PCX/KMD growth and shrink are both supported within the
  existing bounded free-space allocator; binary `g`/`r`/`b` lengths remain fixed.
- Select only one operation: default strict relocation, `--replacement`,
  `--compose`, `--g02-preope`, `--list-dar`, `--export-resource`, `--resource`,
  `--export-png` or `--resource-png`.
  Orphan selectors/hashes and incompatible flags are rejected.
- Exports and PPFs use the existing atomic, non-overwriting output writer.
  Existing output or `.pending` files are never replaced. Import re-reads
  the serialized PPF and requires the complete rebuilt stage to match before
  publication. Nothing is automatically installed or written into the image.

The generated PPF contains only this relocation. Apply it after the exact
baseline used to prepare it, never in place of that baseline or alongside an
inventory snapshot. Existing source-envelope, EDC/ECC, occupancy and complete
patch-inventory checks still apply. This is currently verified Integral
tooling, not a portable package manifest or certification of other backends.

#### Automated resource checks

From a Visual Studio developer prompt:

```bat
cmake --build x64\ketchup-checks --config Release --target test_ketchup_resource
if errorlevel 1 exit /b 1
x64\ketchup-checks\Release\test_ketchup_resource.exe
```

The [resource suite](../../tests/test_ketchup_resource.cpp) covers known SHA-256
vectors, incremental hashing, owning stage lifetime, exact no-op round-trip,
growth/shrink, multiple archives, resident-block preservation, stale hashes,
invalid selectors/layouts, 4-bit/8-bit palettes and RLE boundaries.
Existing growth and verified-source suites remain required regression tests.

Optional real-source validation takes the local Integral container and the
frozen pre-G01 snapshot as two arguments. Both identities are pinned in the
test; no copyrighted source data is bundled:

```bat
"%TEMP%\test_ketchup_resource.exe" "path\to\dlc_japan.bin" "path\to\INTEGRAL_DISC1-washed-571693250-3.ppf"
```

On the recorded local source, **all 95 stages and 154 file-resident DAR
archives** parse for both original and translation-effective data. Each stack has
20,709 valid PCX entries: 19,890 four-bit and 819 eight-bit. This is parser
coverage, not gameplay certification for every texture.

The reusable end-to-end proof exports the original 7,132-byte `1:e625.p`
from the pre-G01 inventory and the already-played 13,152-byte version from
the post-G02 inventory. Their SHA-256 values are respectively:

```text
5beef224a7b26df64cc66605d710ed6fdf3aee4a5f0ee9597d12eb7d0dc8711d
04a1375c79fe997853a1d6bf8e2c56dab4e2b783ad4735866a01e39ba222ce2e
```

Importing that external grown asset against the clean baseline reproduces
the **exact already-played G02 PPF**, SHA-256
`210b5b5828ae5bc5117870be90ed5e6f8da36280887b14e49a8a0369a794d1d9`,
on x64 and Win32. The refactored fixture also retains those bytes. An
unchanged exported-asset import reproduces G01's exact PPF. Focused resource,
growth and source suites pass AddressSanitizer. CLI checks additionally
verify invalid flag/selector combinations, stale resource hashes, malformed
assets and preservation of existing output/`.pending` files.

An additional real four-bit round-trip exports the translation's `s03b` entry `2:177b.p`,
changes a palette byte, prepares a relocation and re-exports from the baseline
plus serialized output. The resulting 608-byte asset matches the supplied
replacement exactly, including its existing zero-filled slack. This verifies
the four-bit preparation path offline, not its appearance in gameplay.
Full original/effective source parsing also passes on Win32 and under
AddressSanitizer.

These checks require no new deployment. G01/G02 remain removed from the
installed mods; the existing ASI, INI and translation PPF are unchanged. The next
gameplay gate is a genuinely different authored asset or a broader G05
scenario, not replaying the identical G02 bytes under another tool option.

### PNG texture authoring

PNG conversion is built into the same native offline command. Its
[Windows Imaging Component adapter](../../src/ketchup/psx/ketchup_png.h) handles PNG
containers, while the shared resource code decodes/encodes the game's PCX
RLE, planes and palettes. No Python installation or additional runtime DLL
deployment is needed to use it. Python/Pillow were used only as an
independent verification oracle.

Define `IMAGE`, `IMAGE_SHA256` and `INVENTORY` as in the resource workflow.
For a track embedded in a container, append the same explicit
`--image-offset BYTES --image-sectors COUNT` to each invocation. Use new
output paths outside the mods tree.

```bat
rem Export the effective texture as an indexed PNG.
"%TEMP%\ketchup_prepare_stage.exe" "%IMAGE%" "%IMAGE_SHA256%" preope "cover.png" ^
  --inventory "%INVENTORY%" --export-png --dar-entry 1:e625.p

rem Edit cover.png without resizing. Keep the PCX baseline hash printed above.
rem Save a separate edited PNG, not a PCX with a regenerated generic header.

rem Convert the PNG using the existing effective PCX as the template and build a PPF.
"%TEMP%\ketchup_prepare_stage.exe" "%IMAGE%" "%IMAGE_SHA256%" preope "my-artwork.ppf" ^
  --inventory "%INVENTORY%" --resource-png "cover-edited.png" ^
  --dar-entry 1:e625.p --expect-resource-sha256 RESOURCE_BASELINE_SHA256
```

The hash printed by PNG export still identifies the **effective PCX entry**,
including its existing padding. It is not a hash of the PNG file. Import
checks that baseline before decoding the replacement, then takes the PCX
header, geometry, native bit depth and VRAM/CLUT metadata from that verified
entry. There is no editable metadata sidecar to copy or accidentally strip.
The existing raw-PCX export/import operations remain available.

Supported image behavior:

- Export produces an opaque indexed PNG with all 16 or 256 palette colors.
  Re-importing it unchanged retains the **exact original PCX bytes**,
  including noncanonical RLE, duplicate color indices and zero-filled slack.
  The resulting stage relocation is therefore identical to `--compose`.
- Indexed PNGs preserve supplied indices and palette colors. Packed
  1/2/4/8-bit PNG indices are supported. Pixels must reference valid palette
  entries within the original 16/256-entry capacity. Unused PNG palette
  entries beyond that capacity are not imported; absent unused entries
  within capacity retain their template colors.
- Opaque RGB/RGBA and grayscale PNGs are mapped to the existing capacity
  **without quantization or dithering**. Existing color slots are retained
  where possible; new colors use unreserved slots deterministically.
  An unchanged RGB image preserves duplicate native indices. For intentional
  index-level control, use indexed PNGs: RGB cannot describe which of two
  identical palette colors an editor intended.
- Four-bit images may use at most **16 distinct RGB colors**, eight-bit
  images at most **256**. An over-budget image is rejected; reduce its
  colors explicitly in the editor rather than relying on an implicit lossy
  conversion. Native PCX palette entries remain the original byte-valued
  RGB representation, not a simulated final PlayStation framebuffer.
- Dimensions must match the template exactly. Non-opaque alpha, indexed
  transparency (`tRNS`), animation and 16-bit-per-channel PNGs are rejected.
  Export does not simulate the game's transparency/semitransparency rules;
  those remain governed by the preserved native metadata and palette.
  Flatten PNG alpha explicitly to the intended opaque RGB colors.
- Compressed input is capped at 256 MiB and the decoded PCX raster at
  16,777,216 pixels. Four-bit encoding preserves invisible stride/padding
  bits as well as geometry. Changed assets use the existing deterministic
  maximum-62 native RLE and four-byte DAR alignment.
- Every PNG chunk's CRC-32 is checked before Windows decoding. This is
  deliberate: the platform decoder was observed accepting a corrupt IEND
  checksum. Truncation, malformed chunk bounds and bytes after IEND are also
  rejected. The non-overwriting output and full serialized-stage read-back
  checks remain in force for PNG authoring.

#### Recorded PNG verification

The [PNG suite](../../tests/test_ketchup_png.cpp) builds independent PNG fixtures
using stored DEFLATE blocks and separately calculated checksums. It covers
both native PCX depths, packed indexed PNG formats, RGB/opaque RGBA, palette
changes, exact no-ops with duplicate colors/slack, four-bit stride-bit
preservation, 17/257-color rejection, alpha, animation, dimensions, high-bit
depth, malformed input and corrupt checksums.

```bat
cmake --build x64\ketchup-checks --config Release --target test_ketchup_png
if errorlevel 1 exit /b 1
x64\ketchup-checks\Release\test_ketchup_png.exe
```

x64 and Win32 tests pass, as do the focused AddressSanitizer checks.
The optional full-source resource suite now also requires exact PCX
decode/encode no-ops for all 20,709 entries in both original and translation-effective
stacks.

Independent Pillow and the existing Python PCX decoder agree with native
exports on dimensions, indices and palette bytes for the real eight-bit
cover and four-bit `s03b` resource. Exporting the played G02 cover to PNG,
then importing that PNG against the clean baseline, produces the **exact
played G02 PPF** on x64 and Win32, with the SHA-256 recorded above.
Unchanged PNG import reproduces G01 exactly.

A separately edited real four-bit PNG, saved as indexed, RGB and opaque
RGBA, is imported and re-exported from the serialized PPF plus its baseline.
All three reproduce the supplied RGB pixels; indexed import also preserves
the supplied indices. CLI checks reject corrupt CRCs, alpha, indexed
transparency, resized images, 16-bit samples, animation and 257 colors
without publishing partial output. Existing output and `.pending` files
are preserved for both PNG export and import.

No new gameplay or deployment is claimed by these offline checks. The exact
G02 output retains its earlier live proof; different artwork and other
assets still need their own gameplay checks.

### Multi-asset build recipes

`--recipe` builds multiple PCX/PNG/KMD or binary edits, additions and removals against **one immutable effective
baseline** and emits one relocation PPF3. It supports multiple entries in
one DAR, multiple DARs in a stage and multiple stages in the same disc.
Existing single-resource commands remain available.

Export/catalog the desired entries first, using the same selected track and
complete baseline patch stack. Keep each printed **original effective resource
hash**; edits never use the result of another edit as their baseline.
Create a UTF-8 JSON recipe alongside its assets. For example, this uses the
recorded pre-G01 Integral/translation inventory and two known texture selectors:

```json
{
  "version": 1,
  "source_sha256": "df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea",
  "patches_sha256": [
    "f42e2fce823eec9dfb97cbb04d420eeb20211ab19038e24aef29091183739b42"
  ],
  "edits": [
    {
      "stage": "preope",
      "entry": "1:e625.p",
      "expect_sha256": "5beef224a7b26df64cc66605d710ed6fdf3aee4a5f0ee9597d12eb7d0dc8711d",
      "file": "assets\\cover-edited.png",
      "format": "png"
    },
    {
      "stage": "s03b",
      "entry": "2:177b.p",
      "expect_sha256": "c1c385369571142b9d3f9d788e28a714c40a734b67ab42beafbf28d777d9a8f5",
      "file": "assets\\label-edited.png",
      "format": "png"
    }
  ]
}
```

These hashes are specific to that captured baseline, not defaults for other
discs, releases or mod stacks. `source_sha256` identifies the selected raw
track range, not necessarily the entire container. `patches_sha256` contains
SHA-256 hashes of the **complete PPF files**, in exact application order.
With `--inventory`, it contains that one snapshot's file hash, not the hashes
of the individual mods captured inside it. With repeated `--patch`, list
every supplied PPF in CLI order. Use `[]` only for an unpatched source.

Build with a real output path and **`-` as the positional STAGE**:

```bat
"%TEMP%\ketchup_prepare_stage.exe" "%IMAGE%" "%IMAGE_SHA256%" - "combined.ppf" ^
  --image-offset 0 --image-sectors 305981 ^
  --inventory "%INVENTORY%" --recipe "build.json"
```

Use the appropriate offset/count for your source, as in the preceding
workflows. The count above selects Integral disc 1 from its container.
The recipe does not select or discover the image, patches or output path;
those remain explicit CLI inputs and must match its pins. For multiple
baseline PPFs, replace `--inventory` with ordered `--patch` options.
Recipe mode cannot be combined with other operations or command-line
resource selectors/hashes.

Schema and build behavior:

- Every shown field is mandatory. Version must be integer `1`; unknown or
  duplicate JSON keys, unknown fields and duplicate targets are errors.
  Different selector spellings such as `1:e625.p` and `01:E625.0070`
  identify the same target and cannot appear together. Stage names must
  match the source catalog; editable entries support native PCX `p`, KMD `k`
  and binary `g`/`r`/`b`.
- An edit's optional `action` is `replace` (the default), `add` or `remove`,
  and applies only to DAR members, not cached resources or standalone tags.
  `add` takes `file` and `format` but no `expect_sha256`, the key must not
  exist yet, and an added `p` requires `pcx-native`. Its optional `after`
  names the member it follows in the same DAR tag, which may itself be an
  addition; without `after` the member is appended. A member cannot be added
  before a DAR's first entry. `remove` takes only `stage`, `entry`,
  `expect_sha256` and `action`. Removing every member of a DAR rejects.
- `format` is explicitly `png`, `pcx` or opt-in `pcx-native` for `.p`, `kmd` for raw `.k`,
  and `raw` for `.g`/`.r`/`.b`,
  independent of the filename suffix. Ordinary PCX/PNG imports retain their native geometry
  and VRAM/CLUT restrictions. Models retain object/bone counts and each object's
  parent/extension hierarchy; all model tables must satisfy the native
  bounds/alignment checks. `expect_sha256` includes the original
  entry's zero-filled padding/slack; it is never a PNG file hash.
  Only `pcx-native` may change the native texture layout; it requires a raw PCX
  asset and the advanced ownership checks described above, not a PNG conversion.
- Asset paths are UTF-8 and relative to the **recipe directory**, not the
  process's working directory. JSON backslashes must be escaped as shown.
  Rooted, absolute and drive-relative paths are rejected. Parent-relative
  paths such as `..\\shared\\cover.png` are allowed for local asset libraries;
  this is a local build input, not a sandboxed installation manifest.
- Each normalized asset path is read once. Edits are canonically ordered
  by stage and selector, so changing the JSON edit order does not change
  the PPF. Each selected DAR and stage is rebuilt once from its baseline,
  including simultaneous growth/shrink. Unselected resources, blocks,
  archive padding remain intact. Resident `rd` and normal `nd` DARs are editable;
  cached resources use their individual tag index and exact key. Edited cache
  groups are rebuilt with updated cumulative offsets and `c/FF` boundaries.
- All stage relocations share one allocator. Batches fitting the original
  dummy-arena count retain strict allocation and existing placements. Larger
  batches first rebuild every selected stage from immutable inputs, then may
  reclaim those selected stages' virtual source allocations plus the dummy
  arena. Original/effective unselected stages, other ISO files, metadata and
  remaining imported writes stay protected; aliases reject the transaction.
  Destinations cannot overlap. Largest stages and largest available gaps are
  chosen first for this repacking path. No underlying source image is changed
  and the disc tail is not shifted.
- The recipe is limited to **1 MiB**, **1..1024 edits**, **0..1024 baseline
  hashes**, JSON nesting depth 8 and **256 MiB of combined input assets**
  across distinct normalized paths. Existing per-image, PCX raster, signed
  stage-sector and approved free-arena limits still apply.
- Every rebuilt stage must match after serializing the combined PPF and
  re-importing it over the baseline. Only then does non-overwriting
  `.pending` publication run. A bad later edit cannot publish an earlier
  stage alone; existing output and `.pending` files are never overwritten.

The output contains the newly rebuilt relocations, **not** its baseline
PPFs. It must be applied after that exact baseline. Never install an
inventory snapshot as a mod. To inspect a generated result offline, use
`--patch "%INVENTORY%" --patch "combined.ppf"` with the existing catalog/
export commands; do not mix `--inventory` with additional `--patch` options.

#### Recorded recipe verification

The [recipe suite](../../tests/test_ketchup_recipe.cpp) tests strict schema
validation, exact byte/edit/hash-count limits, baseline order, selector
aliases, UTF-8/relative paths, multi-entry growth/shrink, multiple archives
and preservation of unselected nonzero archive padding. The
[source suite](../../tests/test_ketchup_source.cpp) adds combined-allocation
occupancy/footprint checks, shared PCX/PNG input caching across stages,
converted-buffer lifetime, exact no-ops, serialized read-back and failure
after preparing an earlier stage.

```bat
cmake --build x64\ketchup-checks --config Release --target test_ketchup_recipe test_ketchup_source
if errorlevel 1 exit /b 1
x64\ketchup-checks\Release\test_ketchup_recipe.exe
if errorlevel 1 exit /b 1
x64\ketchup-checks\Release\test_ketchup_source.exe
```

x64 and Win32 focused source/recipe/resource/growth/PNG regressions pass.
AddressSanitizer also passes for source, recipe and resource tests.

A real recipe against the pinned pre-G01 inventory combined three edits:
the played grown MG1 cover as PNG, a separate palette-edited PCX in the
same `preope` DAR, and an edited four-bit `s03b` PNG. Placement was:

| Stage | Source LBA | Destination LBA | Sectors |
|-------|------------|-----------------|---------|
| `preope` | 163903 | 292330 | 90 |
| `s03b` | 144520 | 292420 | 453 |

The combined PPF was **1,157,157 bytes**, SHA-256
`1d3ba9d9f8f898007b501445237fec1eb5505581d3513e22171a961c9f99f749`.
An independent PPF parser checked disjoint destinations and the exact
**1,112,072-byte raw-write footprint**: 543 cooked payloads plus two
four-byte directory fields, with no raw-envelope or unrelated writes.
All unselected stage-directory entries stayed unchanged. Re-exporting
through the serialized PPF reproduced the supplied PNG indices/colors and
raw PCX bytes. Reversing the edit list and building on Win32 produced
byte-identical output; Unicode asset names worked from another directory.

A one-edit recipe reproduced the **exact played G02** PPF, while a no-op
recipe using an explicitly ordered two-PPF baseline reproduced **G01**.
Thirty negative CLI checks covered missing/stale/wrong/reordered baseline
and resource pins, whole-file PPF hashing despite identical block checks/
records, malformed assets/JSON, incompatible flags and non-overwriting
publication. No partial output was published; existing output/pending
files survived. Scratch fixtures were removed.

This remains offline Integral authoring, not a universal console package
format, automatic installation or new gameplay certification. The exact
G02 component retains its existing live proof; the other edited artwork
and combined two-stage patch still need gameplay checks. Installed files
and the current mod stack are unchanged.

### Whole-disc PSX xdelta mods

This path addresses retail xdelta mods that relocate large unchanged
parts of a raw disc. It is not a package-format relaxation or a general
CD-geometry expansion feature.

#### Selection and source contract

- Requires `[Ketchup] Enabled=true`, the pinned x64 MGS1 host and verified Integral
  story disc 1 or 2. Place exactly one `.xdelta`, `.xdelta3` or `.vcdiff`
  directly in `mods\INTEGRAL\INTEGRAL\0` or `mods\INTEGRAL\INTEGRAL\1`.
  Extension matching is case-insensitive. No external decoder is needed.
- This single-xdelta view never layers another positional binary patch.
  Selecting exactly one xdelta together with PPF3 instead uses the separate
  [semantic legacy importer](#legacy-xdelta-and-ppf-semantic-import).
  Whole-disc xdelta plus resource/file packages also uses semantic composition.
  Multiple whole-disc deltas or loose BPS/IPS/IPS32 still reject the transaction
  and discard deferred RAM writes. Move unused
  assets outside the active folders, or disable package manifests, with the
  game closed. Renaming an enabled package folder does not disable discovery.
- The read-only source is the original washed track in
  `windata\dlc\dlc_japan.bin`, not a translation/package-mutated image. Disc 1 uses
  offset 0, 305,981 sectors and SHA-256
  `df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea`.
  Disc 2 uses offset `0x2AE54800`, 317,087 sectors and SHA-256
  `81165d05a12222908d22db47d084a3244ecff5578f2e5884ff26340d5ac23a63`.
  The complete selected track is hashed once per process/profile, with its
  read-only handle retained. The source files are not rewritten.
- **Intentional compatibility exception:** the whole-disc PSX view and the
  PSX semantic legacy importer disable VCDIFF target-window Adler verification. Retail patches
  refer to original PlayStation data that Master Collection deliberately
  removes from its washed images. Every preparation logs this exception;
  it is not reported as a verified retail target. This does not recover
  missing source executable/SDK bytes or prove arbitrary retail mods safe.
  Package, GB, DS and ordinary decoder calls retain strict checksums.
- Raw tracks must contain complete 2,352-byte sectors and may not shrink.
  ISO boot-file LBA/size must remain unchanged, so the existing snapshot/RAM
  mapping stays valid. Additional sectors are accepted only when every
  2,048-byte user payload is zero. The native TOC is unchanged; this is
  padding compatibility, not support for new playable content past lead-out.

#### Native view, ordering and cache

The pinned embedded decoder observes its already-validated COPY
instructions. A complete image view retains large source copies as
immutable original-track references. Bounded target-copy aliases reuse
existing source/literal extents; short or heavily fragmented/overlapping
copies use decoded literals rather than exploding the extent count.
The observer does not replace VCDIFF parsing, decompression, source bounds
or strict default verification.

In-track reads first call the original native reader and retain its null/
not-ready result and exact four-slot cache selection. The view resolves into
the corresponding disc-owned output slot; repeated reads of the same native
slot do not rotate other buffers. Accepted blank padding outside the source
track uses the pinned manager's logical ring slot. Replacing or disabling a
view does not free returned buffers before manager teardown.
The returned native sector, including its official patches and `highp`
selection, supplies the actual runtime baseline. Official/native patches and built-ins
are preserved where the reconstructed target byte equals the washed
original byte at that target address. Actual positional changes from the
xdelta win over that baseline, just as applying the equivalent byte delta
last would. The source dictionary itself is never mutated by those patches.
Native patch registration/cache behavior remains owned by the original
reader; whole-disc views no longer synthesize separate official snapshots.
Changed boot payload bytes also use the existing deferred RAM mechanism;
headers/parity do not enter RAM. A rejected transaction publishes neither
the view nor its deferred RAM edits.

Caches use a separate `KTCOPY01` representation under
`ketchup-cache\psx\<key>.ktcopy`, never the literal-only prepared-plan format
(`KTPLAN02` in the current backend).
The key includes the source hash, exact patch hash and washed-checksum/
baseline-order policy version. Each cache has a SHA-256 body checksum,
complete ordered target coverage, bounded source/literal references and
independently validated raw geometry/boot layout. Limits remain 4 GiB
logical image, 1,048,576 observed COPY instructions/extents and 256 MiB
each for input patch, retained literals and serialized cache.
Source verification still happens on a cache hit in a new process.
Publication uses the existing non-overwriting `.pending`/rename protocol.
Corrupt or incomplete caches reject explicitly; there is no fallback to a
partial image. With the game closed, remove only the reported invalid
cache/pending file before retrying. Neither caches nor source data are
automatically pruned.

#### Recorded MINT offline verification

Both user-supplied patches were decoded against the verified washed
sources. Upstream `xdelta3 -n -d` supplied independent local oracles.
Every output byte matches before native baseline overlays, both through
the copy image and its serialized/reloaded cache, and through every
runtime raw-sector read. These are washed-source reconstructions, not
verified original-retail targets.

| Disc | Target bytes / sectors | Retained literals | Extents | Serialized cache |
|---|---|---|---|---|
| 1 | 719,700,240 / 305,995 | 4,352,181 | 393,084 | 11,034,777 bytes |
| 2 | 745,847,424 / 317,112 | 4,398,029 | 482,301 | 12,597,314 bytes |

Reconstructed SHA-256:

- Disc 1: `31cd2fae06a8274de0938c8a7724eba026095bb8fe5e41a84ae98feb86dc9eed`.
- Disc 2: `37d71fecea41313fdb8ba601b5f1e39d2a9babde91cb3629213fda71b1374d38`.

Both retain their original boot-file extent and have only zero user
payloads in the extra 14/25 tail sectors. Disc 1 grows `STAGE.DIR` by 164
cooked sectors and shifts VOX/movie extents. A positional diff would retain
351,568,268 bytes across 8,581,413 changed runs; the compact view avoids
that shifted-tail cost without raising the existing literal budgets.

The [copy-image suite](../../tests/test_ketchup_copy_image.cpp) covers shifted
source copies, secondary codecs, strict-versus-washed checksum behavior,
target/literal aliases, unaligned reads, persistent cold/warm files,
non-overwriting output/pending collisions, malformed-cache fields with valid
outer checksums, raw/padding bounds, unchanged boot mapping, RAM payload
filtering and the deferred-RAM native-block bridge, actual native baseline
precedence, repeated-LBA pointer stability, nontrivial native slot selection,
invalid slots and four-slot returned-buffer lifetime.
It runs in the x64/Win32 CMake checks and CI alongside the existing strict
delta/package/cartridge/DS suites. It also has file-backed interoperability
mode, avoiding the 256 MiB in-memory source-asset limit:

```bat
test_ketchup_copy_image.exe CONTAINER OFFSET SECTORS SOURCE_SHA256 PATCH ORACLE
```

`ORACLE` may also be `sha256:HASH` using a previously recorded independent
full-output oracle hash; this verifies both complete reconstructions/cache
and every runtime sector without retaining another game-data image.

These decoder/oracle results describe the original MINT outputs, not
successful archive validation or in-game certification.

The first live MINT attempt crashed in the R3000 resident loader. Inspection
found that the initial whole-disc adapter bypassed the native reader and
rotated output buffers on every call, violating its readiness/cache-slot
contract. A repeated-LBA pointer regression failed on that build. The
corrected adapter retains the original reader and native slot selection,
but its live retest reproduced the identical crash. The EXE mirror was not
missing: the actual disc-1 MINT COPY map covers the entire 736,176-byte raw
EXE area with identity source references, with no literals or redirected
copies there, so its zero deferred boot-write count is correct.

#### Confirmed resident-loader failure and alignment repair

The boot snapshot's guest loader uses `LW` to read each DAR entry size at
`header+4` and advances by exactly `8+size`. Master Collection's
`psx_mainbus_read_l` indexes its RAM DWORD array using `address >> 2`, so
an unaligned read rounds down instead of reading the requested four bytes.
The original MINT disc-1 `init` resident archive has:

- `e1d2.k` at archive offset `0x21E9C`, size `0xDF6`.
- Next entry `1303.s` at offset `0x22C9A`, two-byte misaligned, true size
  `0xCFC`.
- The rounded-down size read returns **`0x0CFC0073`**.
- Replaying the preceding five allocations from resident top
  `0x80116B3C` leaves `0x800F3EC8`; subtracting the bogus rounded size
  yields **`0x73133E54`**, whose bus address is **`0x13133E54`**.
- The archive buffer base `0x801170AC` plus `0x22C9A` also reproduces the
  logged source-header pointer `0x80139D46`.

Thus the exact crash is reproduced from mod bytes and inspected native/
guest code, not inferred from a generic corrupt-data symptom. The two
unaligned KMD lengths in `init` are explicitly present in the xdelta
output; they are not artifacts of washed EXE bytes or missing RAM mirrors.

This need not fail identically in conventional emulators. For example,
DuckStation's [unchecked CPU reads](https://github.com/stenzek/duckstation/blob/master/src/core/cpu_core.cpp)
call the RAM handler without an alignment check;
its [RAM word handler](https://github.com/stenzek/duckstation/blob/master/src/core/bus.cpp)
copies from the exact byte address, and
[recompiler memory exceptions default to off](https://github.com/stenzek/duckstation/blob/master/src/core/settings.h).
Such a path reads `0xCFC` where Master Collection reads `0x0CFC0073`.
This explains how an emulator-tolerated ISO can fail here; the user's
specific conventional emulator/CPU mode and real-hardware behavior have
not been certified. The collection's washed EXE is zero-filled, so it
also cannot establish byte-for-byte equality with the retail loader.

Whole-disc preparation now walks stage/tag/DAR **headers only**, with
bounded table, stage, resource and work limits. It reuses the resource
authoring parser's existing four-byte DAR rule, checks both `rd` and `nd`
archives before cache publication or boot-write extraction, and runs
again on cache hits. Stage addresses are bounded by the target track,
not the ISO file length, preserving stages relocated outside that file.
The known textual `order` manifest is not interpreted
as a stage; both Integral variants and repeated manifest entries are
supported. Rejections identify the stage, tag, resource key, archive
offset and bad length. The original MINT patches currently reject first
at `d00a`, `nd` tag 1, key `0xC1BD/0x70`, size `0x18AE`, before the later
`init` crash could occur. Ketchup does **not** automatically normalize
patch output or change CPU alignment behavior.

With user approval, separate `*.mc-aligned.xdelta` copies were generated:

| Disc | Repaired resources | Affected stages / archives | Zero padding added | Patch bytes | Native cache bytes |
|---|---:|---:|---:|---:|---:|
| 1 | 205 | 16 / 19 | 414 | 2,173,415 | 9,931,532 |
| 2 | 208 | 16 / 19 | 423 | 2,201,565 | 11,491,804 |

Every original resource payload and key is retained; only zero padding,
entry lengths, enclosing DAR lengths and within-archive placement change.
All repairs fit the existing rounded DAR allocations: ISO/stage extents,
sector counts, raw geometry and other data remain unchanged. Raw EDC/ECC
was not regenerated. These are **Master Collection washed-source-only
patches, not replacements for retail ISO patches or hardware-certified
disc images**. Original installed patches and cache files were untouched.
Per-disc JSON manifests alongside the repaired copies record resource
payload hashes, repairs, source pins and artifact hashes.

Repaired output SHA-256:

- Disc 1:
  `21d0aa80525b78574aa25c676ef744da32d12560e66f5e75b36dae1f784dcc85`.
- Disc 2:
  `9481bb71304ff739f05b442d2d1ee8fc7b368185cafa1982a571f7c6d184c12b`.

Each output was independently re-encoded and decoded by upstream xdelta3
with checksums **enabled**, then checked by the embedded decoder, cache
round trip and every runtime sector. Each disc passes 157 archives /
20,836 resource records. The regression fixture reproduces the exact
bogus size/destination/bus values above, tests cold/warm rejection with
resource context, valid `rd`/`nd` archives, both order-manifest layouts,
zero/unaligned/oversized records, all three misalignment remainders,
table/track bounds and stages relocated outside their ISO file. Appending
`--reject-archives` to the oracle command exercises expected rejection
of an original malformed MINT output.

Validation also passed the x64/Win32 strict delta, package, cartridge and
DS suites, copy-image/decoder AddressSanitizer checks, a full real disc-1
oracle/cache/runtime-sector pass under AddressSanitizer, existing sector/
inventory/source regressions and the exact real 543-sector package golden.
Release x64/x86 ASIs build with deployment disabled; the x86 build does not
gain a native PSX whole-disc backend. No external decoder DLL is imported.
The broad standalone runner passes those sector/inventory/source checks
but stops at the legacy `test_ram_patch.cpp`, whose included
`src/m2fix/ram_patch.h` is absent from this checkout. That unrelated test
prerequisite was not changed.

Archive-validation build SHA-256 (supersedes both earlier crashing builds):

- x64 `x64\Release\MGSM2Fix.asi`:
  `6b39d91b5467bb06cda97ec563fa4ef476c9302626060edaf50fc6e61a4359e6`.
- x86 `Release\MGSM2Fix.asi`:
  `9eb38a20c0667490ae8c1607b7d0087d78e080598de43a76b406359b911ed387`.

#### Archive-only live result

The archive-only repair above reached the menus in the live test, but loading
a normal save into `s04b` then produced `gpu_g0_write: bad cmd 0x8199fe26`,
followed by the `qf08` GPU-busy assertion. That build is **not** a successful
gameplay acceptance result. The current log still has both collection patch
disable flags set.

#### Internal model-table repair

The entire `s04b` stage is unchanged from the verified original source:
495 cooked sectors, SHA-256
`5ed1c3113ab9e8ba82df2289d3aaa5b1f9ab04c7ed03714e26a88b51e57230e5`.
Only its disc location moved. However, MINT replaces the resident Snake model
and related cached variants. The [MINT README](https://github.com/virusek20/mint)
identifies this as a model-swap mod and lists Master Collection support as WIP.

Archive padding does not align a KMD's internal tables. In the replacement
`992d.k`, eight of sixteen objects have two-byte-aligned word tables.
The torso's vertex-index table starts at `0x12E2`. Its intended first face is
`[0,1,2,3]`, word `0x03020100`. The preceding normal ends in `0xFFFF`;
Master Collection's rounded-down word read produces `0x0100FFFF`.

This is an actual renderer access, not just a hypothetical CPU operation:
the Integral boot snapshot's `0x8001DDC4` executes `LW a2,0(s3)`, then
tests `0x80808080` and calls the indirect/parent-vertex path at `0x8001DDE0`
when those bits are set. The malformed read takes that path using slot
127 rather than ordinary vertices 0 and 1. See the independent
[guest renderer reconstruction](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/libdg/trans.c).
The GPU's later busy assertion is not repaired by clearing its state or
accepting the bad command.

Separate `*.mc-model-aligned.xdelta` copies retain the archive padding repair
and repair **22 model instances in 14 stages on each disc**, including
resident archives and cached variants. Word-accessed tables are packed first,
and the two-byte texture-ID tables are packed last. This leaves every
model's size unchanged; `992d.k` remains 25,376 bytes. All table bytes,
object metadata other than table offsets, resource keys, other resources,
archive/cache lengths, stage/ISO locations and raw geometry are preserved.
Every original model on each disc is also inspected: 2,015 models, including
1,954 cache models, plus 157 DAR archives. No runtime normalization or global
emulator alignment change is introduced.

| Disc | Revised patch bytes | Native cache bytes | Revised patch SHA-256 |
|---|---:|---:|---|
| 1 | 2,173,404 | 9,926,279 | `16427cfbf41b00448a0634700f1ea70d0bb1e8d72c050cbc29fc7b91458d6a89` |
| 2 | 2,201,760 | 11,484,532 | `6ccedf37a59320952d156c13c17af5f04ea57156a32aa509ead0b13e8a813a21` |

Revised output SHA-256:

- Disc 1: `c55f33c86febf56ca13b8cf9e8f657b84b9b7b21ac2d2c15af8f36f58aab73bc`.
- Disc 2: `6e4fdcd60fe15f8afb61325f1092de8dc6fed8ce85a10a8557e25d884c1659d3`.

Both copies pass independent checksum-enabled upstream xdelta round trips,
table-byte/metadata preservation assertions and idempotent layout checks.
The new native guard inspects KMD headers/objects before publication and on
cache hits, rejecting unaligned resource bases, word tables, invalid table
bounds and oversized object counts. Sixteen-bit texture IDs need only
two-byte alignment. Work shares the existing bounded metadata budget; model
payloads are not bulk-loaded for this check. Rejection context includes
stage, tag, resource key, object and table.

The x64/Win32 strict copy-image and package regressions pass, including
resident, normal and cached models, cold/warm rejection, resource-base
alignment, all table misalignment remainders, bounds/count overflow and
valid two-byte texture-ID alignment. Both complete disc outputs match the
independent upstream reconstructions through the embedded decoder, cache
round trip and every runtime sector. AddressSanitizer passes the synthetic
checks and the complete real disc-1 oracle/cache/runtime-sector pass.
Both archive-only revisions now reject before publication at `d00a`,
`ck` tag 5, key `0x7696`, object 1, vertices offset `0xCE2`. Both original
source discs require no model normalization. The repaired real torso
table starts at `0x1280` and reads `0x03020100`, without the erroneous
parent-vertex branch.

These remain **washed-source-only** patches, with raw EDC/ECC unchanged.
The user subsequently confirmed that the revised model-aligned patch is
fully working in-game, resolving the reported save-load GPU failure.
This does not claim exhaustive disc-switch, reset or alternate-baseline coverage.

Model-validation release builds (deployment disabled):

- x64 `x64\Release\MGSM2Fix.asi`:
  `aad27f82e792231ff491c5b6b9b23ca93c03bdb2120f965305d49b260df354f0`.
- x86 `Release\MGSM2Fix.asi`:
  `d659368edf559b88051c1298c53e123126efa0fc71f600a5de62acdf368959da`.

#### Revised manual acceptance route: save-load passed; broader coverage pending

1. Close the game, back up the current ASI and manually install the new x64
   build with its notices. Keep `[Ketchup] Enabled=true`. For the first same-save
   retest, leave both disable flags and other settings unchanged to isolate
   the model repair. After it succeeds, return `DisableRAM` and `DisableCDROM`
   to `false` and repeat under the normal collection baseline. Those flags
   filter collection patch registration, not the native whole-disc mod.
   Keep existing `.ktcopy` files; the encoding is unchanged. Repaired
   patches have distinct identities and will create their own caches.
   Do not change saves.
2. Temporarily move `translation.ppf` (and its text companion) outside **both**
   selected Integral story-disc folders. Disable/move the enabled
   `cover`/`labels` package folders. Move the **original** MINT xdelta
   outside each selected folder and install only that disc's revised
   `*.mc-model-aligned.xdelta` as the binary mod. Also move the older
   `*.mc-aligned.xdelta` outside the selected folders; do not select both.
   Keep unrelated settings unchanged.
3. Fresh-boot Integral disc 1. Require `Whole-disc xdelta prepared`, the
   explicit washed-checksum warning, 305,995 raw sectors and `cache created`
   (or `hit` if already prepared), plus
   `157 stage archives and KMD tables validated`.
   No `Package selection rejected` or
   `Whole-disc ... rejected/failed` message should follow.
4. Load the same normal save into `s04b` first and verify that gameplay renders
   without the bad GP0 command or GPU-busy assertion. Check the mod's visible
   behavior and exercise a
   stage transition plus radio/audio/movie playback. Then return to title,
   re-enter and Reset. Retain the complete log; report observed results
   separately from preparation evidence.
5. Restart the process with the same stack and require `cache hit` plus
   unchanged visible behavior. Source hashing in a new process is expected.
6. With a suitable normal save, check disc 2 and the disc-1/disc-2 switch/
   return route. Expect 317,112 raw sectors for disc 2. Do not substitute
   save states made with another mod stack for this check.
7. With the game closed, remove the xdelta and restore the original
   translation/package stack. Check baseline restoration. For a rejection control,
   selecting MINT plus the translation PPF or an enabled package must reject the entire
   native Ketchup transaction rather than report a mixed-stack success.

No game deployment, mod/configuration/save changes or commits were made
automatically for these offline checks.

### MINT Snake resource-only packages

After the user confirmed working gameplay with the model-aligned whole-disc
patch, its Snake appearance was extracted into two independent native packages.
The approved scope is **all 22 Snake model instances per disc plus their texture
dependencies**, not every unrelated change in the original MINT ISO delta.
Neither package includes binary patch actions or an ISO/xdelta payload.

The initial packages used `id: "mint-snake"`, `mod_version: "1.0-resource"`, and an empty
`patches` array. The two manifests/assets are placed at:

```text
INTEGRAL\INTEGRAL\0\mint-snake\ketchup.json
INTEGRAL\INTEGRAL\1\mint-snake\ketchup.json
```

#### Initial v1.0 proof: superseded after live texture failure

Models were copied from the exact working, aligned xdelta reconstruction.
Its 22 normal-Snake texture IDs and the cached variants together reference
24 distinct IDs. Changed textures are decoded from that reconstruction,
then encoded using each **original effective PCX template**. Visible palette
indices/pixels and palette colors must match the working texture exactly;
original stride, VRAM/CLUT metadata and header placement remain pinned.
This avoids weakening the generic texture contract to accept MINT's changed
stride/CLUT header fields.

Both packages rebuild `d00a`, `d18a`, `init`, `s00a`, `s03b`, `s03c`, `s03e`,
`s10a`, `s18a`, `s03er`, `s18ar`, `d18ar`, `opening` and `init_ve`.
Every selected input is rebuilt before atomic source-extent reuse begins.
The selected stages grow from 6,261 to 6,386 cooked sectors in total;
neither the track nor unrelated allocations move.

| Recorded result | Disc 1 | Disc 2 |
|---|---:|---:|
| Model replacements | 22 | 22 |
| Texture edits | 134 | 134 |
| Unique asset files | 136 | 136 |
| Asset bytes | 200,144 | 200,144 |
| Manifest bytes | 42,626 | 42,626 |
| Rebuilt stages | 14 | 14 |
| Byte-identical unselected stages | 81 | 81 |
| Byte-identical unrelated resources in rebuilt stages | 4,416 | 4,416 |
| Native plan bytes | 13,078,584 | 13,078,584 |
| Prepared `.ktplan` cache bytes | 13,156,503 | 13,156,503 |

The approximately 237 KiB per-disc package is the distributable source input;
the approximately 12.55 MiB cache is a locally rebuilt native plan, not a
distributed full-disc patch. No startup-time claim is inferred from file size.

The initial package compiler identity was
`Ketchup packages psx-disc v3 atomic-repacking-kmd`; cache encoding is unchanged.
Older cache files remain untouched and are not reused as new-compiler plans.

Source hashes are the verified Integral profiles listed above. The initial
packages pin the current **empty native descriptor baseline with `highp=true`**:

| Disc | `baseline_sha256` |
|---|---|
| 1 | `05bf7373b9205fc10696b235ee42f3d9821869922d551161076a1135e36c6f31` |
| 2 | `97dd9c55d1cb1e62006f5cc9d219d0e86facc0fdb987449a18dbb8c1da6a87fe` |

For the first live test retain `[Ketchup] Enabled=true`, `DisableRAM=true` and
`DisableCDROM=true`, and leave other baseline settings unchanged. Collection
patches or the translation PPF require a separately verified compatible baseline; do not replace
these pins blindly or restore the disable flags during this initial test.

Offline checks passed for both real discs, including full working-target SHA-256,
model alignment/hierarchy, normalized texture fidelity, every resource in every
rebuilt stage, unchanged direct blocks and all unselected stage bytes.
Cold/warm cache preparation and serialized PPF read-back passed. The public CLI
also exported/read-back-verified both packages using their own source profiles
and rejected the real disc-2 package on disc 1 without creating output.
Both complete real-source passes and focused source/resource/recipe/package/
whole-disc regressions passed AddressSanitizer. x64/Win32 targeted tests cover
resident/cache growth, selected-source repacking, aliases, allocation exhaustion,
failed transactions, corrupted caches and incorrect disc/source/baseline pins.
Existing G02/default-placement regressions remain unchanged.

The first live resource-package test booted and loaded gameplay, but the user
reported dark/corrupted Snake textures. The decoded-file checks above did not
prove shared GPU palette-bank equivalence. **Do not use the v1.0 package for
acceptance; use the corrected v1.1 package below.** Its original test route was:
with the game closed,
back up/install the new x64 ASI and notices, then copy the two package branches
under `mods`. Move all MINT xdelta revisions, translation/other loose binary patches and
other enabled packages outside the selected disc folders; do not mix this
package with the whole-disc mod. Fresh-boot disc 1 and require the baseline
hash above, `Package mint-snake 1.0-resource`, and
`Prepared 1 packages, 14 rebuilt stages; cache created` (or `hit`).
Load the same normal `s04b` save, check Snake and a stage transition, then test
a new-process warm-cache boot. Separately exercise cached variants, disc 2 and
the disc-switch/return route. A baseline mismatch is an explicit rejection,
not permission to remove the compatibility pin. No files were deployed.

Resource-package release builds (deployment disabled):

- x64 `x64\Release\MGSM2Fix.asi`:
  `909be2ecbe230bc356ee1648abf9df16a0b65ea1d8c230044f61fbb4340294bf`.
- x86 `Release\MGSM2Fix.asi`:
  `2d4d480b79298f4bf5d78231611bf6451353cad2c477ad348a17dfca84a79bf9`.

#### Native-PCX palette correction: v1.1

The conversion incorrectly treated each file's palette as independent.
The game uploads palette words into shared VRAM and records a CLUT binding
for each texture. For example, MINT moves `fe0a.p` from `(784,226)` to
`(768,226)`. Restoring the old header mixed incompatible palette groups even
though each file's decoded indices and RGB palette matched. Other texture
files also write these banks, including files not referenced by the new model.

The user approved explicit `pcx-native` support while retaining strict ordinary
imports. The corrected package imports **exact working native PCX bytes**,
without template normalization. It collects all occurrences of the 24 model
texture IDs and closes palette-writer dependencies in their resident/local
stage scopes. Palette addresses reused by unrelated menu contexts are not
globally claimed; `title` remains byte-identical. The additional `s10ar`
texture-only stage contains seven geometry-changing occurrences, including
`5d54.p` from 24x16 to 8x16 and `fe0a.p` from 4x12 to 44x36.

Both manifests now use `mod_version: "1.1-resource-palettes"` and an empty
binary `patches` array. Models remain raw `kmd`; textures use `pcx-native`.
The source/baseline pins above are unchanged.

| Corrected result, per disc | Value |
|---|---:|
| Model replacements | 22 |
| Texture edits | 503 |
| Unique assets | 493 |
| Asset bytes | 492,588 |
| Manifest bytes | 146,032 |
| Rebuilt stages | 15 |
| Byte-identical unselected stages | 80 |
| Byte-identical unrelated resources in rebuilt stages | 4,351 |
| Native plan bytes | 14,219,324 |
| Replayed stage contexts | 95 |
| Compared native sampled texels | 1,565,228 |
| Corrected sampled-color mismatches | 0 |
| v1.0 `s04b` normal-Snake mismatches, regression control | 15,100 |

The replay models native RGB555/STP palette conversion, upload order, shared
VRAM writes, 4/8-bit texture-page addressing, wrapping and CLUT lookup. It checks
normal-Snake textures plus the modified model variants relevant to each context,
not arbitrary cached variants in unrelated scenes. Both full real-disc passes
also pass AddressSanitizer, cold/warm cache and serialized read-back checks.
Focused x64/Win32 tests cover DAR/cache native imports, geometry/depth/placement
changes, rejected native limits, strict-default rejection and cache separation.
Source, G02 and ordinary PNG regressions still pass.

The initial corrected build used `Ketchup packages psx-disc v4 native-pcx`;
encoding is unchanged, and old cache files are left untouched. Install the
**new x64 ASI and both replacement package directories**, not just new assets
over the old manifest. Expected log lines include
`Package mint-snake 1.1-resource-palettes` and
`Prepared 1 packages, 15 rebuilt stages; cache created` (or `hit`).
The later v5 backend also reports `0 patched ISO files` for this same
resource-only Snake package.
Keep the same disabled collection-patch baseline and exclude loose MINT/translation
or other packages for this retest. No source images, installed game/mod/config
files or saves were changed.

Corrected release builds (deployment disabled):

- x64 `x64\Release\MGSM2Fix.asi`:
  `cb36dec0432327b228bbe4b029bf1a468b45890d7349d77b0d3ffbdbf03bc656`.
- x86 `Release\MGSM2Fix.asi`:
  `e8a7ea0c5d859336c9bb8f2c0c432fb4dd68cc2274f495a6d839be33d734e457`.

On 2026-10-25 the user confirmed that v1.1 works in game. This closes the
reported dark-texture regression. Broader regression coverage should still
include a new-process warm-cache boot, stage transitions/cached variants and
disc 2/switch-return; that brief confirmation is not a claim of exhaustive
coverage of every replayed context.

### Third-party translation file-level packages

The user supplied `translation.zip` and approved fixed-size, named-ISO-file packages
for **both story discs and VR**. These are file-relative BPS deltas, not
raw-disc offsets, an embedded PPF or full replacement game containers.
The original translator notes are preserved byte-for-byte inside each package.
They document untranslated STAFF Codec text and warn that untranslated Codec
lines may display garbled characters.

Story discs each change `/MGS/DEMO.DAT;1`, `/MGS/RADIO.DAT;1`,
their `/MGS/SLPM_862.47;1` or `SLPM_862.48;1` executable,
`/MGS/STAGE.DIR;1`, `/MGS/VOX.DAT;1` and `/MGS/ZMOVIE.STR;1`.
VR changes `/MGS/SLPM_862.49;1` and `/MGS/STAGE.DIR;1`.
All file lengths and ISO allocations remain unchanged. No PPF payload changes
fall outside these named files; all touched sectors are Mode 2 Form 1.

| Result | Disc 1 | Disc 2 | VR |
|---|---:|---:|---:|
| File actions / BPS assets | 6 | 6 | 2 |
| Asset bytes | 1,823,452 | 1,614,416 | 53,066 |
| Manifest bytes | 17,618 | 17,618 | 17,996 |
| Native prepared bytes | 2,019,046 | 1,753,201 | 120,966 |
| Deferred boot RAM bytes | 3,367 | 3,367 | 3,262 |
| Included source-equal boot writes | 1,846 | 1,846 | 1,828 |
| Original PPF touched sectors | 1,503 | 1,205 | 268 |
| Canonicalized noncanonical parity sectors | 10 | 9 | 4 |
| Offline cold compilation/read-back, ms | 7,254 | 7,180 | 917 |
| Offline warm-cache read-back, ms | 1,057 | 1,046 | 181 |

Timings exclude initial per-process track hashing and are local offline
measurements, not a total game-startup benchmark.

Executable **write intent** matters separately from final disc-file bytes:
the collection preloads boot code from its RAM snapshot. A sparse delta alone
would drop the source-equal writes in the table. File-relative `write_ranges`
retain them through native publication and the existing deferred RAM mapping.
Both written-address coverage and byte values match the original PPFs.

Every translated logical file matches the original PPF target by SHA-256.
The union of original/native written sectors is independently compared:
all 2048-byte payloads and sector headers match, and other sectors are unchanged.
Native output regenerates Form 1 EDC/ECC; the old PPFs leave the listed
10/9/4 sectors with noncanonical parity. Consequently those raw tails are
deliberately not byte-identical to the old patch. After canonicalizing only
that derived parity, all 2352 bytes match on every compared sector.
Cold/warm serialized plans, public CLI exports and all three complete real-source
passes under AddressSanitizer pass. x64/Win32 package tests also cover explicit
no-op writes, cross-sector and partial-sector imports, source/result pins,
alias/reserved-file rejection, resizing rejection, non-Form-1 rejection,
cache corruption and failed publication. BPS/xdelta file-relative sources and
the GB/DS schema/cache regressions pass.
Real-package controls also reject wrong-disc/source/baseline identities for all
three manifests and reject the actual translation plus Snake selections on both story discs.
The final ZIP contains 20 files (14 BPS assets, three manifests and three original
notes), 3,547,139 uncompressed bytes, compressed to 1,060,559 bytes. SHA-256:
`0fcc91356bb0e051e4e9cd1b3a782340dbbde29259a2dcecbe5235514f30a1d0`.

The new verified VR profile is `mgs1-psx-integral-vr`, image
`INTEGRAL_DISC3-washed.bin`, boot `/MGS/SLPM_862.49;1`, offset `0x57592000`,
204,919 sectors, SHA-256
`fb4a7eb24f5f00fc929ae6a5d6787bf69e4f339240ddfbd89265f5982198c2e9`.
The archive index independently confirms its filename/extent.
Whole-disc xdelta support remains restricted to the two story discs.

This is the earlier whole-file translation package. Both story source identities
and empty-inventory baseline pins are the same as the Snake package above.
The VR empty-inventory (`highp=true`) baseline is
`e832f0978e4ffc0b619c39921f8ba2abbbfa866aec36fc0735a5b55f8afd1ee2`.
Compiler identity is `Ketchup packages psx-disc v5 fixed ISO files`;
the PSX cache format is now `KTPLAN02`, including pinned output-file hashes.
Old cache files are left untouched and cannot be reused under the new key.

Initial file-package release builds (deployment disabled; superseded by the
runtime read-proof fix below):

- x64 `x64\Release\MGSM2Fix.asi`:
  `43d0b14cd612b765834aaecbeef5c621adda936b3e4379dbf5896375308ae6de`.
- x86 `Release\MGSM2Fix.asi`:
  `b3589fc259148db27066c57f480a41772dcd295ad9021c6f17448860fcad7a91`.

The first live test on 2026-10-25 found that the packages were **not published**.
With `InventoryDirectory` enabled, both story discs repeatedly reported
`Package relocation read proof could not be armed`, followed by
`Preparation failed; native patch plan was not published`. The reported
remaining Japanese text therefore cannot establish an untranslated part of
the converted package: that run rejected the translation before publication.

The file verifier correctly returns sparse payload writes, but the runtime
read-proof consumer previously accepted only whole 2048-byte payload runs.
Those content/read-back checks did not exercise this runtime boundary.
`SectorReadProof::Include` now tracks a per-payload-byte mask and checks every
published payload byte, counting each sector once. Unpublished bytes, headers
and parity are excluded. The legacy marked-relocation entry point explicitly
retains full-payload-only selection through `IncludeFullPayloads`, so partial
directory metadata still does not count as relocated-stage read coverage.
Publication diagnostics now say `payload sectors`, not `full payload sectors`.
The package manifests, assets, compiler identity and cache format are unchanged;
neither re-extracting the ZIP nor deleting valid caches is required for this fix.

The focused package regression reproduces the original rejection before the
fix and passes afterward. x64/Win32 package and inventory/read-proof tests
pass, including cold/warm publication, sparse edge spans, duplicate sectors,
overlapping writes, ignored unpublished bytes and terminal mismatch rejection.
The x64 AddressSanitizer suites also pass. A real-source ASan run compiles and
reloads every translation package, publishes through `ForEachNativeBlock`/`AddNativeBlock`
and completes the runtime byte-mask proof on all **1,503 / 1,205 / 268** expected
sectors for disc 1 / disc 2 / VR, respectively, on both cold and warm paths.
Deliberately corrupting a published payload byte rejects each disc's proof.
These are offline native-publication checks, not gameplay acceptance.

Corrected release builds (deployment disabled):

- x64 `x64\Release\MGSM2Fix.asi`:
  `37e17642aef416f00c2c8efb87939cfaba1f4327ecd491207d2a740da9ff1081`.
- x86 `Release\MGSM2Fix.asi`:
  `9ae55c39519972ba337c0390eff473f65e9c6163571b074f91f74849a3973ecf`.

On 2026-10-25 the user confirmed that the corrected file-level package works.
This closes the reported preparation failure, not exhaustive disc-switch/VR
coverage. The original file-level installation route is retained below:

With the game closed:

1. Install the new x64 ASI. Extract only the package ZIP's `INTEGRAL` branch
   into `mods`; the resulting package directories are
   `mods\INTEGRAL\INTEGRAL\0\translation`,
   `mods\INTEGRAL\INTEGRAL\1\translation` and
   `mods\INTEGRAL\VR-DISK\translation`.
2. Disable/move the old loose translation PPFs and other mods, including Snake and every
   whole-disc MINT delta. Keep the recorded `[Ketchup] Enabled=true`, `DisableRAM=true`,
   `DisableCDROM=true`, `DisableFont=true` settings and baseline state.
   No config, installed mod, game image or save has been automatically changed.
3. Expect the earlier whole-file translation package's `Package` line, zero rebuilt stages and
   six patched ISO files on each story disc, or two on VR, followed by cache
   `created`/`hit`. A source/baseline mismatch must reject, not silently repin.
4. Check translated menus, a story save/cutscene/subtitles, Codec calls and save
   UI; repeat a warm restart, then disc 2/switch-return and the VR menus/text.
   Preserve the original translation's known untranslated-text limitations.

The earlier whole-file translation package claims the entire logical `STAGE.DIR` file, so combining it with
the Snake resource package is currently **explicitly rejected**. Resource-level
translation decomposition is described below; general ISO-file growth remains
separate work. The whole-file ownership guard is not weakened.

### Composable translation and Snake story packages

The resource-only translation package removes the story-disc `STAGE.DIR` file
claim and replaces only the translated resources inside it. The other five
file-relative BPS actions, source/result hashes, original notes and explicit
boot executable write ranges are retained unchanged. The VR whole-file translation
package is unchanged: Snake has no VR target.

| Result | Disc 1 | Disc 2 |
|---|---:|---:|
| Translation resource actions | 18 | 15 |
| Translation rebuilt stages | 14 | 12 |
| Retained translation file actions | 5 | 5 |
| Existing Snake resource actions | 525 | 525 |
| Resource ownership overlaps | 0 | 0 |
| Combined rebuilt stages | 27 | 25 |
| Translation native plan bytes | 7,446,794 | 5,302,943 |
| Combined native plan bytes | 20,508,990 | 18,365,139 |
| Translation expected payload sectors | 4,132 | 2,924 |
| Combined expected payload sectors | 10,510 | 9,302 |
| Original boot RAM address/value writes retained | 3,367 | 3,367 |

The translated resources are cached `g` scripts, the `ca68.r` font member
in `init`/`init_tux`/`init_ve`, and `camera`'s `0:eee9.b` standalone binary
block. No translation PCX/KMD resource is changed, and all binary resource
lengths and stage headers remain unchanged. Bounded `format: "raw"` imports
are documented below. Each affected stage is rebuilt once for the complete
selection; neither package is compiled against the other's relocated offsets.
Both packages retain the original matching story source/baseline pins and
can be enabled independently. They do not depend on a special combined mod.

Verification compares all **95 stage payloads per disc**:

- The translation alone exactly matches the original translation PPF's stage bytes.
- Snake alone matches every asset in `1.1-resource-palettes`.
- For the combination, an independent oracle starts with Snake-alone stage
  bytes and copies only the original translation binary payloads to their parsed
  resource locations. Every combined stage equals this oracle byte-for-byte,
  including tag tables, resource order, padding and unselected bytes.
- All **20,712 PCX and 2,015 KMD occurrences per disc** are byte-identical to
  Snake alone. In particular, the native PCX layouts, CLUT bindings and
  palette writers from the previously validated Snake package are unchanged.
  This is preservation of that package's PCX upload inputs/order, not a claim
  of exhaustive emulation of every non-PCX font upload or runtime game state.
- All five retained translated files pass full target SHA-256 checks with
  the translation alone and with both mods. Native block publication preserves the
  exact physical boot RAM address/value mask of the original PPF.
- Cold/warm caches and runtime byte-mask read proofs pass independently for
  the translation, Snake and both mods. Corrupt returned payloads reject. Reversing
  package order produces the same cache key and compiled output.
- Wrong source/game/baseline pins, duplicate resource claims and the old
  whole-file translation package plus Snake remain rejection controls. Ownership
  checks have not been weakened to make the new packages compose.

The public authoring CLI also verifies the translation alone and both mods on each
disc: `14/27` rebuilt stages on disc 1 and `12/25` on disc 2, with five file
actions in every translation selection. The exported verification PPFs are
temporary offline checks, not part of either package.

Focused x64/Win32 resource, recipe and package suites pass with `/W4 /WX`,
including fixed-size rejection, wrong keys/hashes, nonzero `s/b` padding,
binary/texture composition and independent selection. The x64 ASan suites
and both complete real-disc translation/Snake/combined passes also pass, including
all rejection controls above. All 47 installable files are identical between
regular and ASan runs. Shared BPS/xdelta, GB cartridge and DS package/cache
regressions pass, and both release ASIs build with deployment disabled.
Existing unrelated production conversion warnings remain.

Compiler identity is `Ketchup packages psx-disc v6 fixed binary resources`;
cache encoding remains `KTPLAN02`. Old caches are left untouched and the
compiler-key change selects new plans. No game images, installed mods,
configuration or saves are automatically changed.

The both-story-disc translation ZIP contains 47 files: 33 binary resource assets,
10 BPS assets, two manifests and two original notes. Its size is 1,136,619
bytes (3,698,424 uncompressed); SHA-256:
`89b0fdbe9847d8aa99484b1c3187df2a808894407475665a2b01d4d7dde75b27`.
Every archive member is checked against its source by SHA-256.

Release builds (deployment disabled):

- x64 `x64\Release\MGSM2Fix.asi`:
  `f0451db8a4732c9fa45ad2a9c7bb1da86a7d2a51b627e513551da26595bf2a1b`.
- x86 `Release\MGSM2Fix.asi`:
  `1ceb78bf73f193d31d3ee0a5236de6f14bc36c69bd50022ecae484cc6577bd13`.

On 2026-10-25 the user confirmed that the combined translation/Snake setup works
in game. This closes initial combined gameplay acceptance; the confirmation
does not establish exhaustive stage/cached-variant, disc-switch or VR coverage.
The installation and regression-test route is retained below.

With the game closed:

1. Install the new x64 ASI. Move the old story-disc whole-file translation package folders
   outside the active mods tree; simply renaming an enabled package folder
   does not disable discovery. Extract the new translation ZIP into `mods`.
   Leave the existing VR package alone.
2. Enable the existing `mint-snake 1.1-resource-palettes` package alongside
   the resource-only translation package in each story-disc folder. Do not enable
   older translation packages, loose translation PPFs or whole-disc MINT deltas.
3. Retain `[Ketchup] Enabled=true`, `DisableRAM=true`, `DisableCDROM=true`,
   `DisableFont=true` and the recorded baseline settings. Expect two prepared
   packages, **27 stages / five files** on disc 1 and **25 stages / five files**
   on disc 2, followed by cache `created`/`hit`.
4. Test a normal game save, not an emulator save state made with another mod
   set. Check translated menus/subtitles/Codec and the corrected Snake model and
   textures in the same session. Repeat a warm process restart and exercise
   disc 2/switch-return. The original translation's known untranslated STAFF
   Codec text remains unchanged.
5. Read-proof coverage accumulates as the corresponding stages/files are
   actually read. Do not expect all 10,510/9,302 payload sectors to complete
   during a single boot or one visited stage.

### Legacy xdelta and PPF semantic import

The native x64 loader can lift original-format patches into logical edits on
verified Integral story discs. This is deliberately distinct from applying a
translation PPF to an already relocated MINT image. Every input reads the same
immutable, SHA-256-verified original track.

#### Selection and bounded contract

- Requires `[Ketchup] Enabled=true` and one of the two verified Integral story profiles
  above. VR and the GB/DS legacy paths are not enabled by this change.
- One loose `.xdelta`, `.xdelta3` or `.vcdiff` plus one or more loose `.ppf`
  files selects semantic import. Extensions are case-insensitive. The planner's
  PPF byte overrides are applied to explicit records and included in the key.
  Xdelta byte overrides reject. Other companion files are ignored, with a log,
  and cannot be applied positionally after the prepared import.
- Enabled resource/file packages can participate in the same transaction,
  including PPF-only legacy selections; see mixed composition below.
  A second xdelta or loose BPS/IPS/IPS32 rejects before publication.
  Single-xdelta selection without packages still uses
  the existing whole-disc view, including its strict alignment requirements;
  use the corrected MINT delta when testing that separate mode alone.
- ISO files and real stage/resource membership must remain identifiable.
  Input ISO allocations and stage locations may move; the output retains the
  native TOC and uses the existing verified stage allocator. Non-stage files
  must retain their original size. New files/stages, resource insertion,
  removal, reordering, changed tag identities and unsupported blocks reject.
- Supported resource edits are PCX, KMD and existing `g/r/b`
  binaries. PCX imports preserve layout where possible and otherwise use the
  existing bounded native-layout validation. KMD hierarchy checks are not
  bypassed.
- Packed DAR records are word-padded and unaligned KMD tables are repacked
  without changing any table bytes or non-offset header data. KMD repair
  requires nonoverlapping tables, zero unowned gaps/trailers and no model
  growth. Alignment repair cannot expand a physical stage block; logical
  resource growth is subsequently handled by the normal native rebuilder.
- Recognized physical packing metadata is normalized: ISO allocation fields,
  valid seven-byte recording dates, raw sector addresses, Form 1 parity and
  EOF/EOR flags that correctly move with an enlarged `STAGE.DIR` allocation.
  Other mode/subheader changes and non-Form-1 data changes reject.
- The MINT packer also includes its `order` build list, twice on disc 2.
  Only one or two identical, zero-padded name/CRLF lists naming every original
  stage exactly once are recognized; bounded self references are permitted.
  These authoring lists are metadata, not added runtime stages. Unknown names,
  conflicting copies, nonzero trailers and unrelated unowned table/disc data
  reject rather than being discarded.

Different resources compose; non-identical edits to the same resource reject
with the stage/selector. Named files merge disjoint byte writes, and reject
different values claimed at the same byte. Identical claims coalesce. Explicit
PPF writes in named files remain writes even when equal to the source, which
is essential for the separately loaded executable RAM snapshot. Unchanged
native baseline bytes are retained; selected file writes have normal mod
precedence. A native baseline that changes a claimed resource rejects rather
than being silently replaced.

The importer reuses the package compiler, strict output read-back and native
reader/publication path. Its cache key includes importer/compiler versions,
the original source, complete captured baseline, input hashes and overrides;
independent input order does not affect the result. The `.ktlegacy` cache
stores a prepared native sector plan, not a materialized ISO. Cold and warm
loads validate the cache identity/checksum and all recorded output stage/file
hashes. With inventory observation enabled, the existing sparse returned-byte
proof is armed for publication. Preparation failure publishes nothing and
discards deferred RAM writes.

Limits are 32 legacy inputs, exactly one whole-disc xdelta without packages
(zero or one with packages), 256 MiB combined patch
inputs, 256 MiB combined generated assets and 1,024 resource edits, plus the existing decoder, native
address, stage and verified allocation budgets. The washed-PSX target-window
checksum exception is logged; it is not proof that an arbitrary retail patch
matches this source. Package, GB, DS and ordinary delta checks stay strict.

#### Original-input logical verification

Both original Integral MINT xdelta files were used as importer inputs, not the
previously repaired deltas or selected Snake packages:

| Input | SHA-256 |
|---|---|
| Original MINT disc 1 | `899db708ecb9116517942d0c293b533e1fcaea194f8768e2a94c80f7dff07ab2` |
| Original MINT disc 2 | `3c79becc7f215e387f889318d421aa9d13124a7346db7848fa69a446780440c1` |
| Original translation disc 1 PPF | `c6a26f1e584727b8f704c7a24760a74930ea95a70b08a4d71a7f9dfe1a3b92f6` |
| Original translation disc 2 PPF | `8920b6ac30bf405a59eb0cf444fec552cea00fa98ab9c0433fd1a5f048e9163d` |

An independent oracle strictly decodes the known corrected **full** MINT
targets, then copies every translation resource edit into its corresponding
relocated logical resource. It does not use the importer's inference to
decide the expected result. All 95 complete stage payloads per disc match
this oracle; all five non-stage file hashes match the original translation
target. Full MINT includes a few edits beyond the selected Snake package:

| Result | Disc 1 | Disc 2 |
|---|---:|---:|
| MINT KMD edits retained | 26 | 28 |
| MINT PCX edits retained | 507 | 510 |
| Translation resource edits retained | 18 | 15 |
| Total inferred resource actions | 551 | 553 |
| Rebuilt stages | 27 | 25 |
| Patched named ISO files | 5 | 5 |
| Prepared raw write bytes | 20,519,230 | 18,395,859 |
| Native payload sectors independently published/observed | 10,515 | 9,317 |
| Exact physical boot RAM writes | 3,367 | 3,367 |

The RAM oracle checks original PPF record intent, including 1,846 source-equal
bytes per story disc, not just a source/target executable diff. Fresh
compilation and reversed-order warm cache output also match. Representative
normal preparation measurements were about 19.4/13.5 seconds cold and
1.1-1.4 seconds warm for discs 1/2, excluding initial complete source
verification; these are local observations, not a performance guarantee.

Focused regression coverage includes moved/grown resources, packed DAR/KMD
repair, disjoint and conflicting resource/file claims, identical duplicates,
source-equal file writes, configured PPF overrides, cache corruption and
source/baseline isolation. Positive and negative metadata cases exercise ISO
dates, relocated EOF/EOR, table padding and bounded duplicate/self-referencing
build-order lists. Unknown payload, unsupported structures/formats, invalid
PPF block checks and multiple xdelta inputs reject. Importer/package tests
pass on Win32 as well as x64; importer, package and copy-image tests also
pass under AddressSanitizer.

Both full original-input oracles also pass under AddressSanitizer using a
fresh cache, exercising cold inference/alignment and reversed-order warm
read-back. Normal and sanitized cold builds produce byte-identical cache
files for both discs. The public CLI independently imports both original combinations
with the verified baseline snapshots and reports the same 551/553 actions,
27/25 stages and five files per disc. Existing source, resource, recipe,
inventory, delta/copy-image and shared GB/DS regression checks pass.

Final Release runtime builds pass on x64 and x86 with deployment hooks
disabled; existing conversion warnings remain. The x86 build is a compile
compatibility check, not enablement of this x64-native import backend.
No game files, settings or installed mods were changed for these checks.

| Original-only legacy-import build (before mixed support) | SHA-256 |
|---|---|
| `x64\Release\MGSM2Fix.asi` | `9e8f9ca8258c60a6178fceb3c69ec60b5cdeb98e3c5258b99f3fd38e3330ed84` |
| `Release\MGSM2Fix.asi` (x86) | `9af4543dfb1f041c6596525c57477acaede4d155f7996233c1b62d65b70a99c8` |
| `x64\ketchup-deps\Release\ketchup_prepare_stage.exe` | `b29bb17655549547323afd64b06c3205d18f516ee5693e1616391f0bdc91037a` |

#### Mixed legacy/package composition

On the verified Integral story discs, enabled resource/file packages can be
selected alongside original legacy patches:

- Original translation PPF + corrected Snake resource package.
- Original MINT xdelta + resource-only translation package.
- One xdelta plus PPFs plus resource/file packages.

The native inventory is captured **before** selected loose patches. Packages
must match that original source and effective native/built-in baseline.
Legacy edits are inferred independently, then merged with validated package
resource/file actions into a single compiler input and rebuilt once. Package
assets, dependency selection and source/baseline/expected-resource hashes are
still checked. No manifest schema change or baseline re-pinning is required.

Identical decoded legacy/package resource outputs coalesce, including PNG
conversion through the existing native PCX importer; different outputs for
the same stage/selector reject. Package file deltas are independently decoded
against the same immutable file source, and their individual target hashes
are verified before merging. Changed-byte writes and explicit `write_ranges`
participate in conflict detection. Disjoint/identical writes merge; differing
claimed bytes reject, even if one claim equals the source. The combined file
receives its own output hash for normal strict read-back and caching.

Mixed semantic mode accepts packages containing resource/file actions, not
embedded positional `patches` actions. Package-only binary actions keep their
existing route. The combined resource/file action count is limited to 1,024,
and generated assets share the existing 256 MiB budget. Mixed cache identity
also includes the loaded package stack identity (manifests, selected assets,
dependencies and target pins), not just the legacy inputs.

**Backward-compatible PPF baselines:** some packages intentionally pin a
baseline that already contains a loose PPF. If PPF-only selection does not
match the pre-selection baseline, the native loader retains the positional
baseline route and requires the complete post-PPF baseline hash to match.
It does not retry failed semantic inference as positional patching. Overrides,
explicit source-equal writes, native inventory precedence and deferred RAM
publication remain intact. Xdelta cannot use this exception to bypass a
baseline mismatch. Existing VR PPF-baseline handling remains positional;
VR semantic import is not enabled.

The earlier failed installation on 2026-10-25 selected precisely the first
two mixed combinations, which the original importer did not yet route.
Switching both discs to original xdelta + original PPF was confirmed working
in game. The subsequent mixed build was also reported working on 2026-10-25
at 17:01. Its runtime log confirms translation PPF + Snake package on disc 1
(27 rebuilt stages, five files, cache creation and repeated hits), then MINT
xdelta + translation package on disc 2 (25 stages, five files, cache creation).
Publication took about 7.0 seconds cold / 1.18-1.21 seconds warm on disc 1
and 15.2 seconds cold on disc 2. Both cache identities and published byte
counts match the offline proofs.

The live read proof was armed for 10,510 / 9,317 payload sectors; disc 1
records initial matched reads, with no mismatch reported. This is not a
complete live traversal of every proof sector or exhaustive stage coverage.
One `gpu_g0_write: bad cmd 0x99c26ac3` diagnostic occurs during the disc-2
transition at 16:59:32.350. Unlike the earlier fatal GPU failure, no CPU
assertion/register dump follows: the guest continues to load `s11i`,
records `LoadEnd` and executes the scenario. Its cause is not established
by this log and the diagnostic is retained as a follow-up caveat rather
than classified as harmless. Raw-tail RAM-mirroring warnings also occur
for the native plans' nonpayload parity writes; those bytes are published
to the disc plan but are intentionally not executable RAM payload.

Both mixed combinations have now been checked offline on **both** story
discs. Every complete stage payload (95 per case) matches its accepted
logical oracle: the previously working two-package build for selected Snake,
and the independently verified full original-MINT/translation result for full
MINT. All five file hashes and every one of the 3,367 physical boot RAM write
values/masks match per case, including source-equal intent. Native block
publication and returned-byte proofs also pass, as do cold/warm cache
round-trips.

| Mixed selection | Resource actions | Rebuilt stages | Files | Native proof sectors | Raw write bytes |
|---|---:|---:|---:|---:|---:|
| Disc 1 translation PPF + Snake package | 543 | 27 | 5 | 10,510 | 20,508,990 |
| Disc 2 translation PPF + Snake package | 540 | 25 | 5 | 9,302 | 18,365,139 |
| Disc 1 MINT xdelta + translation package | 551 | 27 | 5 | 10,515 | 20,519,230 |
| Disc 2 MINT xdelta + translation package | 553 | 25 | 5 | 9,317 | 18,395,859 |

The public `--legacy` + `--packages` CLI reproduces the originally selected
disc-1 PPF/Snake and disc-2 xdelta/translation combinations, reports 543/553
resource actions, and verifies all output before export. Focused fixtures
cover identical/differing resource claims, disjoint/identical/differing file
claims, explicit source-equal conflicts, PNG conversion, invalid resource
and individual file target hashes, package manifest/asset cache isolation,
and preservation of intentional PPF-baseline dependencies.

All four real cases also pass under AddressSanitizer with fresh cold caches
and warm read-back; their cache files are byte-identical to normal builds.
Mixed/package fixtures pass on x64, Win32 and ASan. The combined action limit
is tested at the exact boundary: 1,024 inferred/package actions are accepted,
and 1,025 reject. Final x64 and x86 Release runtime builds pass with deployment
hooks disabled; existing unrelated conversion warnings remain. The x86 build
does not enable the x64-only native adapter.

##### Disc-switch GPU rejection investigation

The disc-2 transition's `0x99c26ac3` rejection is not merely a diagnostic
severity choice. In the inspected x64 MGS1 decoder, the default GP0 branch
prints the word and sets stream state to 3. Subsequent GP0 words are ignored
until a GP1 reset (`00h` or `01h`) resets state/FIFO. The previous log proves
that guest execution continues afterwards, not that the rejected stream was
valid. Relevant image-relative addresses are GP0 `0x1064D0`, rejection
`0x106A26`, and GP1 `0x106C30`.

An offline scan of every disc-2 stage in both the effective native baseline
and the selected MINT-xdelta/translation-package output located the exact
little-endian bytes `c3 6a c2 99` in the compressed PCX resource
`title`, tag 1, resource `392e.p`, at resource offset `0x7D08`.
The corresponding stage offsets are `0x38EB8` baseline / `0x39A28` mixed.
The complete resource is byte-identical in both outputs:

| Property | Value |
|---|---|
| Dimensions / palette | 160 x 224 / 256 colors |
| Native PCX file size | 33,624 bytes |
| SHA-256 | `dd27bec3f52bb7dd81ebb2fa6541adca05b7227a3f9a077884638adea9be7a5d` |

The same word was not found in any of the 41,424 decoded texture-raster
occurrences inspected across these two 95-stage catalogs (4-bit indices
packed back into native pixel bytes, or direct 8-bit indices). This is
evidence for a candidate compressed-data source, **not** proof of the
runtime DMA address or the reason those bytes reached GP0. No texture,
model, RAM patch, GPU alias handling or busy/reset behavior was changed on
the strength of this scan.

The first reproduction under instrumentation reached the same branch at
17:34:25.833, this time rejecting `0x996ac299`. It recorded state 0, FIFO
depth 1, transfer X range 1008..1024, cursor (1008,453), bottom 453 and
buffer position 0. Full capture explicitly failed because `PSX::Emulator`
was unset on this boot path; no RAM snapshot was produced. The capture
implementation was corrected rather than treating that run as successful.

To obtain the missing runtime evidence, the matched x64 MGS1 build now
binds diagnostic GPU owners at the native machine factory return and
removes them before native machine destruction. It does not rely on the
script-side emulator pointer. The registry supports multiple machines and
address reuse, and holds the owner binding through capture. Factory
`0x10B400`, destroy `0x10BDA0` and rejection signatures each have exactly one
match in the attached executable. Error-context capture runs only at the
rejection branch, before its original printf/state change; there is no new
per-word tracing on the normal GP0 path. The first four rejections per
process save two uniquely named files beside the executable:

```text
MGSM2Fix-gpu-<pid>-<uptime_ms>-<capture>.json
MGSM2Fix-gpu-<pid>-<uptime_ms>-<capture>.ram.bin
```

The JSON includes the complete 16-word GPU FIFO, stream/status/transfer
cursor, CPU PCs and 32 registers, DMA registers including DMA2 MADR/BCR/CHCR,
and host register/return-address context. The binary is native guest DRAM
backing only (MGS1 configures `0x210000` bytes: 2 MiB plus 64 KiB), bounded
independently to 4 MiB, not a host-process dump.
Each file uses create-new publication; existing captures are not overwritten.
Write/cleanup failures are logged explicitly. The original rejection and
native state transition still execute unchanged. Capture limits do not
suppress the native error.

Focused x64, x86 and x64 AddressSanitizer tests cover native owner
registration/removal, multiple machines and address reuse, the serialized
shape, exact 2 MiB and native `0x210000`-byte RAM output, acceptance of the
exact 4 MiB limit/rejection above it, no-overwrite/error/cleanup behavior,
and unchanged guest RAM/GPU state.
Both Release runtimes build with deployment hooks disabled; existing
unrelated warnings remain.

| Diagnostic runtime | SHA-256 |
|---|---|
| x64 | `07ee4a4d6d9f66c5939d1d3c83095f3bf84909c099d9a467eeb4ce17adf53fd3` |
| x86 (capture hooks excluded) | `3735a3771a7a4afb00ea9bb1899ac61fbe9c8af2e28133cc457a1ae2032ea271` |

The second reproduction at 18:03:30.343 captured the same `0x996ac299`
rejection successfully. Its JSON and exact `0x210000`-byte RAM snapshot
are `MGSM2Fix-gpu-58656-723417625-1.json` and
`MGSM2Fix-gpu-58656-723417625-1.ram.bin`. DMA2 was in linked-list mode
(`MADR=800B186C`, `BCR=0`, `CHCR=01000401`). The chain reached a
malformed packet at physical `0x138E84`: its tag `C30B0A70` advertised
195 words instead of a quad's nine; the rejected word was at `0x138F14`.
Native OT insertion had replaced the tag's link while preserving its
uninitialized length byte. This is not a model/KMD packet.

The packet belongs to the `abst.c` abstract/save-summary UI actor:

| Guest object | Address | Packet storage |
|---|---|---|
| Actor | `80132FB8` | Action `800C5410`, destructor `800C5F8C` |
| Six background FT4 quads | `80138D68` | `80138DBC`, `80138EAC` |
| Nine cursor FT4 quads | `80138FA8` | `80138FFC`, `80139164` |

Both objects have valid `DG_PRIM_SORTONLY | DG_PRIM_POLY_FT4` metadata,
40-byte packets, and uninitialized contents in **both** packet buffers.
The actor already has a valid first inline template. Its public reference
implementation allocates and queues the primitives before texture/font
loading, but copies the inline templates into packet storage only at the
end of its first action (`abst_800C51F4`). The exact scheduler interleaving
has not been instrumented. The final constructor call `sub_80048124`
performs font texture uploads; it is not evidence of a forced OT draw.
The heap contents resemble compressed PCX data; the original offline PCX
match is not by itself proof of this allocation's exact prior owner.

The captured guest `DG_MakePrim` routine establishes the initialization
gap directly: it allocates `0x54 + 2 * packet_size * count` bytes, but calls
`GV_ZeroMemory` with only `0x54`. Thus initialized object metadata can be
published alongside uninitialized drawable packet storage.
Reference implementations:
[primitive factory](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/libdg/prim.c),
[allocation/publication wrapper](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/game/g_macro.h),
[queue](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/libdg/chanl.c),
[actor](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/onoda/abst/abst.c).

The correction in [mgs1_primitive_init.h](../../src/games/mgs1/mgs1_primitive_init.h)
initializes the **complete new primitive allocation inside its factory**,
before it can be queued. Zero packet lengths represent empty packets until
the owner supplies its real geometry. Five guest instructions retain the
combined packet size through the existing allocation/clear, then restore
the per-buffer size and calculate the second buffer from the first.
Allocation size, metadata, double-buffer addresses, return value, saved
registers and control flow are unchanged. This is not a general heap
clear, a GPU-command filter, an opcode alias, or a GPU reset.

Only the exact verified Integral routine `8001BABC..8001BC03` is supported:

| Complete 328-byte routine | SHA-256 |
|---|---|
| Original | `76de9cde17d7398e233eba6ab4557c7f3fe83d45807f29788a9e423ca2083f9f` |
| Initialized | `c31de0ff8f02c00f5c468f72c50f390ee88c26f7cd01744733c5e646fffb0a6c` |

The patch is staged and its result fingerprint checked before any RAM
write. Unknown, modified and partially patched routines are left unchanged
with an explicit warning; already initialized code is recognized.
The x64 MGS1 native RAM-reload hook (`0x10BE00`, unique signature) runs
after the original snapshot/state restoration, so cold starts and later
native restores receive the same correction. It is independent of the
diagnostic owner hooks. No disc, mod package or native-plan cache changes.
Other regions and x86 runtime behavior are not changed.

Native accelerator selection sums only `0x10000..0x103FF`, which is
unchanged (`7FD6F607` in the capture). Neither the 1,036-entry
`mgs_r3000_int` table nor its eight-entry disc overlay accelerates
`DG_MakePrim`; the corrected guest instructions therefore remain the
execution surface, rather than being bypassed by a translated factory.
The four retained mixed-composition plans also contain zero write claims
in this complete routine's executable/RAM range, so their later boot RAM
application/retries cannot overwrite the correction.

Focused x64/x86 and x64 AddressSanitizer validation exercises the original
and corrected instruction arithmetic against dirty heaps, including the
actual captured RAM. It checks both six-/nine-quad buffers and varied
packet sizes/counts, unchanged allocation size and buffer addresses,
empty packet lengths, neighboring canaries, exactly five changed code
words, accelerator-key preservation, idempotence, restored-RAM
reapplication and rejection of unknown/partial code. Existing diagnostic
owner/capture tests also pass under AddressSanitizer; both Release
runtimes build.

The user completed the same disc-2 transition on 2026-10-25 with normal
UI/gameplay and reported that the bad command had disappeared. The fresh
20:47:17..20:48:10 log independently confirms two correction applications,
two already-initialized detections, the `abst` to `s11i` transition and
`s11i`'s `LoadEnd` at 20:48:00.735. It contains zero native bad-command
messages, GP0 rejections or initialization/capture/owner errors.
Early unmatched boot snapshots were explicitly skipped without writes;
the verified Integral code was initialized before the tested transition.
The installed ASI hash matches the validated build below, and the
successful log was preserved. This confirms the reported route, not
exhaustive coverage of every region, stage or state-restore combination.

| Primitive-initialization runtime | SHA-256 |
|---|---|
| x64 / installed ASI | `612ea13a4386aee496eb7a8e15d6d8fa4b60d0fd154bf78904078d2e775370b9` |
| x86 (runtime correction excluded) | `c5c14e9c64945319d063c9470f3554a8bf452d902cf4cf973d7f7d71052c8e82` |

| Mixed-composition build | SHA-256 |
|---|---|
| `x64\Release\MGSM2Fix.asi` | `bc2655d61e256746931847978aa8547223f87fe80f9181a251e3f50bf827338d` |
| `Release\MGSM2Fix.asi` (x86) | `6a4fcd7fc463e73388e2d425a31c1a78280c360b29ef4f96b9d643c765d67a44` |
| `x64\ketchup-deps\Release\ketchup_prepare_stage.exe` | `ec6dd8173e24a634ac3ae378243a65fec423e3c47fac13ff5c1416f67b349a2e` |

#### Offline reproduction

The existing preparation tool accepts repeated `--legacy` inputs, `-` as its
stage argument and one complete native `--inventory` baseline. For example,
using the verified disc-1 baseline captured with the intended settings:

```text
x64\ketchup-deps\Release\ketchup_prepare_stage.exe ^
  F:\MGS1\windata\dlc\dlc_japan.bin ^
  df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea ^
  - combined-disc1.ppf ^
  --inventory verified-disc1-baseline.ppf --image-offset 0 --image-sectors 305981 ^
  --legacy F:\MGS1\mint_ps1_integral_disc1.xdelta --legacy translation-disc1.ppf
```

This exports a read-back-verified PPF for offline inspection. Do not install
that export alongside its original inputs. Runtime imports the originals and
uses the native prepared-plan cache automatically.

For semantic mixed builds, add `--packages DIRECTORY` to the same command.
For example, use only `--legacy translation-disc1.ppf` plus a directory containing the
enabled Snake package, or only `--legacy mint-disc2.xdelta` plus the translation
resource/file package directory. Supply the pre-selection native inventory.
An intentional positional PPF-baseline package is reproduced with the
existing `--packages` operation and a complete post-PPF inventory, without
also selecting that baseline as `--legacy`.

#### In-game test route

With the game closed, install the current x64 ASI and move enabled decomposed
translation/Snake package folders outside the active mods tree (or set their
manifests' `enabled` fields to `false`). Put only the original matching MINT
xdelta and translation PPF in each story-disc folder:
`mods\INTEGRAL\INTEGRAL\0` and `mods\INTEGRAL\INTEGRAL\1`.
Keep the previously tested `[Ketchup] Enabled=true`, `DisableRAM=true`,
`DisableCDROM=true` and `DisableFont=true` settings for the initial comparison.

Expect a `Prepared ... legacy patches` log with rebuilt stage/file counts and
cache `created`/`hit`, not a whole-disc view or package-stack publication.
Fresh-boot and load a normal game save rather than an emulator state from a
different mod set. Check translated menus/subtitles/Codec and MINT's model,
textures and variants together; then restart for a warm load and exercise
disc 2/switch-return. Existing translation omissions, including STAFF Codec
text, are not repaired by the importer. The original-format combination was
confirmed working after the folder correction on 2026-10-25. For mixed-mode
testing, select only one representation of each mod: PPF + enabled Snake
package, or MINT xdelta + enabled translation resource package. Move the redundant
loose patch outside the active disc folder. The working original-only game
installation is not automatically changed by building mixed-mode support.

#### Integral English ordered families and structural stages

The legacy importer also supports the generated Integral English story set
without converting Mint to a different baseline. The MGS1 planner identifies
the ten known English PPFs per story disc as one `integral-english` group,
preserving filename order. Each member is checked against the immutable
verified source, then their positional writes are combined before semantic
inference. Independent mods remain separate inputs with normal conflict checks.
This matters because early English steps edit old stage allocations that later
steps replace or relocate; treating every step as a separate mod is incorrect.

Target stages may occupy validated full-sector allocations inside
`DUMMY3M.DAT`. Membership changes and supported binary-resource growth become
internal, source-hashed whole-stage actions, compiled in the same allocation
batch as ordinary resource edits. Independent edits to unchanged members can
be merged; conflicting members, removed required resources and incompatible
structural replacements reject the transaction. The public package schema
does not gain a general whole-stage replacement escape hatch.

Only an explicit group's abandoned original allocation for a named stage
moved into validated DUMMY space can contain obsolete intermediate writes.
Neighboring unowned STAGE data, table padding, unsupported resource edits,
overlapping allocations and nonzero unused DUMMY data remain rejected.

Offline, place `--legacy-group integral-english` before the ten filename-sorted
English `--legacy` inputs; use `--legacy-group -` to reset subsequent inputs
to independent mode. Do not group an xdelta. Native cache identities include
the group ID, ordered member hashes and overrides. Independent inputs/groups
remain order-independent as units.

The rebuilt collection package and the following real-data stacks passed
independent full-stage, non-stage-file and boot-write comparisons:

| Disc | Selected inputs | Complete stage oracles | Rebuilt stages | File oracles | Boot RAM bytes | Native proof sectors |
|---|---|---:|---:|---:|---:|---:|
| 1 | Ten English PPFs + selected Mint/Snake resource package | 95 | 25 | 8 | 3,763 | 8,585 |
| 2 | Original MINT xdelta + ten English PPFs | 95 | 25 | 8 | 3,763 | 8,600 |

The comparison checks complete normalized stage bytes against the ordered
English target and the independently decoded original Mint/selected package
target, including the overlapping stage on disc 2. It also checks exact boot
write values and source-equal masks, native publication, all read-proof sectors,
and cold/warm cache equality after moving the independent xdelta. No boot write
overlaps the `DG_MakePrim` correction. Both real stacks passed AddressSanitizer.
Legacy/package tests, explicit group ordering/override/conflict/ownership
regressions, recipe tests, English policy tests, primitive-initialization tests,
x64/x86 runtime builds, 56 Python tests and all four real VR option modes passed.

The final collection build contains 20 story PPFs and ten VR PPFs; its 30 patch
payloads match the initial successful build. ZIP integrity and all 35 manifest
hashes passed. Package SHA-256:
`06a7191e93a4bb95054b5912fbc2248f2ddfcca4355ad3c0ed5cbf1c89a549e2`.
Runtime x64 SHA-256:
`5a6cbf3d85c48523fd6a044281b72de04563cfd8d4e0e6a5df02e442ed9af1ff`.
These are offline/build results, not gameplay acceptance of the English/Mint set.

For the initial gameplay comparison, replace only the active translation story
inputs, retain Mint unchanged, set `[Patches] IntegralEnglish=true` and
`[Game] EnglishText=true`, and preserve the accepted native/Disable settings.
Keep backup inputs outside the active mods tree. The packaged VR set is
separate; installing story English need not change VR selections.

### Native mod packages

This is the first opt-in runtime package prototype. Instead of distributing
independently relocated PPFs that can select the same destination sectors or
overwrite another rebuilt stage, distribute **source edits**. Ketchup prepares
all enabled packages in one transaction and reuses a verified native cache.
The authoring recipe above remains a separate offline build input.

#### Installation and supported target

- The runtime backend supports **MGS1 x64, Integral story discs 1 and 2 and VR**,
  the pinned host build and their verified raw tracks in
  `windata\dlc\dlc_japan.bin`. Other PSX discs are explicitly rejected,
  not guessed or routed through Squirrel. `[Ketchup] Enabled=true` is required.
- A package is an immediate child directory of the existing selected
  release/disc mod folder. For this target, use
  `mods\INTEGRAL\INTEGRAL\0\MyMod\ketchup.json` for disc 1, or the corresponding
  `1\MyMod\ketchup.json` for disc 2, with assets inside `MyMod`.
  VR uses `mods\INTEGRAL\VR-DISK\MyMod\ketchup.json` without a disk subfolder.
  Do not put packaged patch files beside the loose legacy PPFs or they may
  be processed twice. Package discovery does not recurse.
- All valid packages with `"enabled": true` are selected. Set it to `false`
  or move the directory outside the selected mods folder to disable it.
  Disabled manifests still require valid syntax/schema, but their assets
  are not loaded and they cannot satisfy enabled dependencies.
- Existing loose-file selection, optional PPF switches, companion overrides,
  built-ins and PPF-only/v1 fallback behavior remain in place. Resource
  packages cannot fall back to v1; a package error rejects the native Ketchup
  transaction and clears its deferred RAM writes rather than applying a
  partial stack. Unknown legacy text/companion files retain their existing
  diagnostics; a failed selected `.ppf` rejects package preparation.
- Change packages only with the game closed. Live native-patch registration
  after package preparation is unsupported and explicitly logged; a change
  detected before publication rejects that transaction. Restart the disc
  after a reported late change. Save states made with another mod set remain
  outside the supported compatibility contract.

No inventory export or offline PPF build is needed by an **end user**.
The runtime opens and SHA-256-verifies the known container track read-only,
captures the current effective native/legacy baseline in memory and checks
each package's compatibility pins. It does not treat the emulator's virtual
`system/roms/...` names as ordinary disk files.

#### Manifest version 1

[Making Ketchup mod packages](../Ketchup-packages.md) is the author guide: field
defaults, patch shorthand, and how omitted target fields are filled in from the
install folder. This section covers backend-specific rules.

The shared schema also accepts the GB-only `native_trap_banks` extension
described in [Ghost Babel packages](Ketchup-GB-verification.md#native-trap-relocation-metadata).
PSX packages reject that field, including an empty array.
The DS-only `ds-files` variant uses `resources: [{path, patches}]` and an
empty top-level `patches` array; it does not accept PSX resource recipes.
Resources may opt into the exact Dawn WIN Latin12 256-record growth contract
with `growth: "dra01-latin12-256"`; all other resource lengths remain fixed.
The separate Dawn-only `ds_text` object can opt into fixed-length English
edits for five verified 12px language-menu labels and select appended glyphs.
It requires its own message-source pin and the expanded font in the selected
transaction; other backends/strings reject it. This is not general Unicode
or arbitrary message-file patching. See the
[bounded visible glyph proof](Ketchup-DS-verification.md#bounded-dawn-language-menu-glyph-proof).
See [DS manifests](Ketchup-DS-verification.md#installation-and-manifest) and
[bounded font growth](Ketchup-DS-verification.md#bounded-dawn-win-latin12-growth).

A texture-only example against the recorded pre-G01 Integral/translation baseline:

```json
{
  "version": 1,
  "id": "cover",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "psx-disc",
    "game": "mgs1-psx-integral-disc1",
    "source_sha256": "df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea",
    "baseline_sha256": "f42e2fce823eec9dfb97cbb04d420eeb20211ab19038e24aef29091183739b42"
  },
  "requires": [],
  "patches": [],
  "resources": [
    {
      "stage": "preope",
      "entry": "1:e625.p",
      "expect_sha256": "5beef224a7b26df64cc66605d710ed6fdf3aee4a5f0ee9597d12eb7d0dc8711d",
      "file": "cover.png",
      "format": "png"
    }
  ]
}
```

Only `version` is required; the example spells out every field. Omitted
`target` fields come from the install folder, except that `psx-disc` packages
must state `baseline_sha256`. Unknown/duplicate fields and duplicate JSON keys
are rejected. IDs are 1..80 lowercase ASCII letters, digits, `.`, `_` or `-`;
`mod_version` is a nonempty string of at most 80 bytes, not a dependency
version constraint. `requires` lists enabled package **IDs**, not filenames
or URLs. Dependencies load first, with stable ID ordering for other choices;
missing dependencies, cycles and duplicate enabled IDs are errors.

`source_sha256` pins the original selected track. `baseline_sha256` pins
the effective **official patches + built-ins + selected loose patches**,
before any package actions. It is printed by native preparation; for this
PSX backend it equals the canonical native inventory snapshot's full SHA-256.
Authors should capture/export that baseline **with packages disabled**, not
use an inventory captured after their packages were applied. Changing
baseline settings or selected legacy patches may require a compatible
package build; do not replace pins blindly just to suppress an error.

Paths are UTF-8, relative to the package directory, with JSON backslashes
escaped. Rooted/drive-relative paths and `..` components are rejected.
Packages are local trusted mod inputs, not a sandbox or signed installer.
No downloads, archive extraction or installation scripts are run.

`resources` uses the same selectors, source hashes and compatibility rules
as the authoring recipe, including explicit `pcx-native` opt-in alongside
ordinary PCX/PNG and KMD imports, plus the fixed-size binary contract below.
The original effective entry hash is checked
against the baseline **after the package binary-patch phase**, never
against an earlier resource edit. Distinct resources in one DAR/stage are
merged; two packages claiming the same resource are rejected explicitly,
even if their proposed edits happen to be identical. This version does not
silently implement last-package-wins resource overrides.

#### Binary stage resources

PSX recipes and package `resources` accept `format: "raw"` for resource types
`g`, `r` and `b`. These are byte-preserving imports, not text decoding or image
conversion. The replacement may grow or shrink but must not be empty, and its
complete effective source must match `expect_sha256`.
Raw imports cannot bypass PCX/KMD validation or opt into `pcx-native`.
Unsupported types, empty data, wrong keys and duplicate ownership are rejected.

The same `TAG:HHHH.TYPE` selector addresses a DAR member, an individual cached
resource or a standalone `s/b` binary tag. For `s/b`, `TAG` is the stage tag
index and `HHHH` must match that tag's 16-bit ID, e.g. `0:eee9.b` in `camera`.
Cache boundaries and other standalone/streamed tag types remain noneditable.
Standalone binary replacement preserves its tag metadata and all sector
alignment padding, including nonzero unowned bytes. Stage rebuilding still
merges every selected resource edit once and allocates the combined stage batch
atomically. A resized standalone binary is rewritten with zero alignment
padding; only a same-size replacement preserves the original padding bytes.
This does not add arbitrary stream rewriting.

#### Fixed-size named ISO-file actions

PSX manifests may additionally include a nonempty top-level `files` array.
`patches` and `resources` may then be omitted or empty. Other backends reject this field.
Each entry requires:

| Field | Contract |
|---|---|
| `path` | Exact absolute ISO path, including `;1`; e.g. `/MGS/RADIO.DAT;1` |
| `expect_sha256` | Complete effective cooked input-file SHA-256 |
| `target_sha256` | Complete resulting cooked file SHA-256, verified after serialization |
| `patch` | One binary patch action (see below); its format must be `bps` or `xdelta` |
| optional `write_ranges` | Ordered, disjoint `{offset, size}` cooked byte ranges to publish even when source-equal |

Offsets in the patch and ranges are relative to the named file, not the raw
track or guest RAM. The file source includes the selected canonical baseline
and the complete package binary phase, before file actions or resource edits.
File lengths must remain unchanged; source-aware size/CRC/Adler checks are strict.
The whole-disc washed-source checksum exception does not apply here.
Ranges have nonnegative integer offsets, positive integer lengths, at most
1024 entries per file and must fit inside the file and combined write budget.
Their values come from the patched target, including where they intersect
changed bytes. This preserves necessary boot snapshot writes without replacing
the entire snapshot with washed disc bytes.

The compiler maps cooked offsets to 2048-byte payloads without crossing sector
headers or final-file allocation slack. Modified sectors must be Mode 2 Form 1;
EDC/ECC is regenerated from the final payload. Missing/empty files, directories,
ISO-metadata/other-file aliases and the reserved `DUMMY3M` allocation are rejected.
All packages share a unique claim per ISO path, even for identical patches.
An entire `/MGS/STAGE.DIR;1` claim cannot coexist with any stage-resource edit.
Disjoint non-stage file actions and resource edits may share a transaction.
This is explicitly **not** general ISO-file relocation/growth support.

Prepared file hashes are checked on cold and warm read-back, against the exact
selected manifest table. The native read proof includes only published file
payload bytes, not hundreds of megabytes of unchanged data or parity.
File actions participate in dependency ordering, source/baseline and asset
identity, action/expanded-byte limits, atomic publication and cache keys.
No installed game files are rewritten.

#### Multiple binary patch formats

Each entry in `patches` is either a package-relative file name or an object:

- `file`: a package-relative patch file.
- optional `format`: `ppf3`, `ips`, `ips32`, `bps` or `xdelta`. When omitted it
  comes from the extension (`.ppf`, `.ips`, `.ips32`, `.bps`, `.xdelta`,
  `.xdelta3`, `.vcdiff`); other extensions must state it.
- optional `sha256`: its complete 64-hex-digit file hash. On PowerShell,
  `(Get-FileHash .\changes.ips -Algorithm SHA256).Hash.ToLowerInvariant()`
  supplies it.

The [format layer](../../src/ketchup/core/ketchup_patch.h) reconstructs byte-addressed
writes and optional target-size information independently of PSX sectors.
IPS has 24-bit offsets; IPS32 has 32-bit offsets. Malformed
headers, truncation, empty RLE runs and trailing data are rejected. PPF3
source block checks are verified when present.

The **backend**, not the decoder, enforces fixed-size raw PSX addressing:
GI-image PPFs, writes outside the selected track, image-resize requests and
unsupported ISO/stage layout changes are rejected. This does not claim
that byte patch formats provide resource relocation automatically.
Loose files still use the legacy workflow; these additional formats are
explicit package actions, not extension-based loose-file loading.
UPS and DS runtime adapters remain future work. Ghost Babel now has a
separate [fixed-size cartridge adapter](Ketchup-GB-verification.md);
the raw-sector/resource rules in this section remain PSX-specific.

Within a package, binary actions apply in listed order. Across packages,
different values claimed for the same raw byte are errors; identical
overlaps coalesce. After all binary actions, resource edits are grouped and
compiled together, with each selected DAR/stage rebuilt once and all
destinations allocated together. Only the fully verified delta is published
over the legacy native overlay; existing boot-RAM mirroring is preserved.

#### Source-aware BPS and xdelta actions

Use `"format": "bps"` or `"format": "xdelta"` with the same required
`file` and complete patch-file `sha256` fields as other binary actions.
These are native decoders, not invocations of an external executable.

Their source is the complete **effective raw image**: the pinned original
track with the canonical official/built-in/legacy baseline applied, followed
by earlier binary actions **in this package only**. Generate the patch
against that exact source, not an unmodified disc dump if the baseline
changes it. Independent packages do not silently become each other's
source, and dependencies do not grant permission to overwrite conflicts.
Resources are still checked and rebuilt after the entire binary phase.

- BPS implements source-read, literal, relative source-copy and overlapping
  target-copy operations, including negative relative seeks. Source size
  and source, target and patch CRC32 values are checked. Opaque metadata is
  skipped within the declared bounds.
- `xdelta` means xdelta3-compatible **VCDIFF version 0**, not xdelta 1/2.
  The embedded xdelta3 3.2.2 decoder supports normal source/target copies,
  multiple windows and uncompressed, DJW, FGK and LZMA secondary sections.
  Present window Adler-32 checksums are verified. VCDIFF does not require a
  whole-source checksum: package source/baseline identities supply that
  binding. Filename hints and other application-header metadata are ignored
  and never used as filesystem paths; application-level armor/BLAKE3
  metadata is not independently verified. Unsupported custom code tables,
  version extensions and upstream-unsupported cross-window target references
  fail explicitly.
- Outputs retain only bytes differing from their input source, plus an
  explicit target length. A no-op whole-image patch does not allocate a
  complete target image. The generic layer supports growing/shrinking
  images up to 4 GiB; the PSX caller requires the original fixed raw size.
  This is not a substitute for the resource relocation allocator.
- Changed bytes remain limited to 256 MiB and emitted writes to 1,048,576
  across a package stack. BPS additionally permits at most 1,048,576 actions
  per patch; xdelta permits that many windows, each at most 64 MiB. The
  xdelta core has a 256 MiB allocation budget and each LZMA secondary stream
  has a 128 MiB decoder-memory limit. Unsupported oversized encodings are
  rejected rather than invoking an unbounded decoder.

Source-aware decoding/checks run during compilation on a cache miss.
The compiler cache salt has changed, so older prepared plans are not reused;
old content-addressed cache files are left untouched. Cache hits retain the
existing key, asset, checksum, range and stage read-back checks. No new
runtime performance claim is made for source-aware patches.

#### Persistent native cache

Prepared files are stored outside the mods tree as
`ketchup-cache\<key>.ktplan`, relative to the ASI directory. This internal
versioned format is **not** a distributable patch or manifest.

- Keys include the compiler version, backend/game, verified source,
  effective baseline, ordered enabled package manifests and actual assets.
  Changing assets, package selection, manifests or baseline invalidates reuse.
  Patch files must also match their manifest hashes.
- Warm loading avoids PNG decoding, BPS/xdelta decoding and DAR/stage rebuilding. It still
  validates source/asset identity, cache checksums/ranges and serialized
  stage and complete named-file hashes. The source track is fully hashed once per process and its
  read-only handle retained; identity is not inferred solely from timestamps.
- Cache writes use non-overwriting `.pending` publication only after all
  rebuilt stages and named files pass serialized read-back. Corrupt caches or existing
  pending files cause explicit rejection, not a silent stale-plan fallback.
  With the game closed, remove the **reported** invalid cache/pending file
  before retrying. Old content-addressed files are not automatically pruned.
- No runtime benchmark improvement is claimed yet. Compare cold and warm
  `preparation ... ms` lines on the same stack, distinguishing the initial
  per-process source hash from later disc preparations.

Limits: 128 discovered package directories, 1 MiB per manifest, 128
dependencies per manifest, 1024 total patch/range actions and 1024 total resource/file
edits. Combined unique input assets, expanded writes (including explicit file ranges/parity) and each encoded
cache are separately capped at 256 MiB. Binary patches are additionally
limited to 1,048,576 decoded writes across the stack, including repeated
writes to the same address. Existing texture, stage and
approved-arena bounds still apply.

#### Offline validation and recorded checks

Authors can validate a package folder and export a diagnostic PPF using
the same compiler, without deploying an ASI or touching installed mods:

```bat
"%TEMP%\ketchup_prepare_stage.exe" "%IMAGE%" "%IMAGE_SHA256%" - "package-check.ppf" ^
  --image-offset 0 --image-sectors 305981 ^
  --inventory "%INVENTORY%" --packages "my-packages"
```

This mode requires one complete native inventory baseline. Its output
contains only the package delta, not that baseline. End users normally
install the package directories instead; do not install this diagnostic PPF
as well as the packages or install an inventory snapshot as a mod.

The [package suite](../../tests/test_ketchup_package.cpp) verifies strict
manifests, dependency ordering, shared non-PSX target/input handling,
PPF3/IPS/IPS32 parsing, maximum IPS RLE runs, raw cross-sector publication,
resource/binary conflicts, source immutability, cache invalidation,
checksum/range checks, stage read-back, actual cold/warm cache files,
corrupt-cache rejection and non-overwriting pending-file behavior.

The package suite now links the embedded decoder. From a Visual Studio
developer prompt with CMake 3.24+ and Git available:

```bat
cmake -S tools\ketchup-deps -B x64\ketchup-checks -A x64 -DKETCHUP_BUILD_CHECKS=ON
cmake --build x64\ketchup-checks --config Release --target test_ketchup_delta test_ketchup_package ketchup_prepare_stage --parallel
x64\ketchup-checks\Release\test_ketchup_delta.exe
x64\ketchup-checks\Release\test_ketchup_package.exe
```

Use a separate build directory and `-A Win32` for 32-bit checks. The first
configure fetches pinned xdelta3 and XZ/liblzma commits; normal ASI builds
also restore/build these dependencies through
[`ketchup-deps.targets`](../../tools/ketchup-deps.targets). Release libraries
match the project's static CRT; Debug matches its debug DLL CRT. Platforms
and toolsets have separate build trees. Distribution notices are copied
beside each ASI; retain them when distributing an ASI/tool. These libraries
do not add a separately installed decoder DLL or executable.

The [source-aware suite](../../tests/test_ketchup_delta.cpp) checks BPS copy
modes/CRCs, negative source seeks, overlapping/chunked target copies,
empty/grown/shrunken targets, exact action-count limits, sparse logical
sources, xdelta secondary codecs, source ordering/isolation, PSX resizing
rejection and binary-only cache round-trips over an effective PSX baseline.
Independent Flips v198 delta, linear and delta-moremem patches decode
byte-for-byte, and Flips applies the authored all-action BPS fixture to
the expected target. Upstream xdelta CLI patches using all four secondary
modes and 16 KiB windows also decode byte-for-byte.

The source-aware milestone passes x64/Win32 suites and fully instrumented
x64 AddressSanitizer builds, including the 64 MiB xdelta window boundary and
its rejection one byte above that limit. A strict filesystem manifest
containing ordered BPS then LZMA-xdelta actions over a synthetic native
inventory produces the exact expected 1,095-byte PPF with both final CLIs.
A stale patch digest rejects without output or a pending file. Both CLIs
still reproduce the real three-edit/two-stage golden result below.
PNG/source/recipe regressions and Release x64/Win32 plus Debug x64 DLL
builds pass. The linked Release ASI has no xdelta/liblzma DLL dependency.
Installed game files, package assets and caches were not modified.
These offline checks do not certify live BPS/xdelta gameplay or additional
console backends; the earlier live package pass below used resource actions.

Optional arguments are the Integral container and frozen pre-G01 inventory.
On the real baseline, two independently parsed packages reproduce the
**exact** three-edit/two-stage recipe above: 543 destination payloads,
1,112,072 raw-write bytes and PPF SHA-256
`1d3ba9d9f8f898007b501445237fec1eb5505581d3513e22171a961c9f99f749`.
Cold/warm persistent-cache checks pass on both architectures and under
AddressSanitizer. The CLI also produces identical output on x64/Win32,
independent of package directory names. Disabling the second package
reproduces the played G02 PPF exactly. Thirteen negative filesystem/CLI
cases plus existing output/pending checks reject without partial output.

Release x64 and Win32 DLL builds pass with deployment disabled; Win32
does **not** gain a native resource backend. Existing source, recipe,
PNG, growth and full original/effective resource regressions pass.
These offline checks alone do not certify the in-game package entry point
or cache lifecycle. The first live observations are recorded below.

For a live pass, deploy the new x64 ASI only with the game closed.
The prepared fixture contains `cover` and `labels` package directories:
copy those two directories into the Integral disc-1 mod folder, preserving
the existing baseline and keeping G01/G02/diagnostic export PPFs absent.

1. Cold-start Integral disc 1. Require `Prepared 2 packages, 2 rebuilt stages`
   and `cache created` (or `hit` if already prepared).
2. Open Previous Operations and check the known G02 cover artwork. The
   combined read proof expects **543** payloads; visiting only `preope`
   cannot complete it because the `s03b` component remains unread.
3. Exercise a fresh `s03b` load before claiming the full read proof. Retain
   the log and inventory; do not infer coverage just from publication.
4. Repeat title return/re-entry and a process restart. Require `cache hit`
   for the unchanged stack, with correct artwork after fresh reads.
5. Repeat the applicable G05 reset/save-state/disc-switch cases. An
   unpatched release must never inherit this package plan.

#### First native package/cache live pass (2026-10-24)

The user reports correct in-game behavior with both packages installed.
The supplied log independently confirms the matching original baseline,
two packages and two rebuilt stages, first creating the native cache and
then reusing it in the same process. Total preparation was **2034.0 ms**
cold and **150.2 ms** on the cache hit. The cold path includes the initial
full source-track verification; this is not an isolated cache/compiler
benchmark or proof of cross-process cache reuse.

Read-only verification of the actual installed manifests/assets and
`ketchup-cache` file confirms:

- The cache input key, body checksum and both reconstructed stage hashes
  are valid. The 1,118,896-byte cache matches a fresh two-package build.
- Its 1,112,072-byte raw delta reproduces the exact golden PPF above,
  including all 543 destination payloads and both directory fields.
- The cold and warm publication captures,
  `INTEGRAL_DISC1-washed-616830609-2.ppf` and
  `INTEGRAL_DISC1-washed-616831015-3.ppf`, are byte-identical to each other
  and to the expected complete baseline-plus-package overlay. Each is
  4,155,247 bytes, with SHA-256
  `3ae9524b3f345d8b7d487042374bc8cd1ef85351fea9407124fbe136bc7beb18`.
- No pending cache publication file remains. The installed ASI matches
  the tested x64 build.

The live read proof is armed for 543 sectors and records its first match
at LBA 292330. It does **not** report full completion in this log, so the
complete `s03b` read proof remains pending. Cross-process cache reuse and
the broader G05 reset/save-state/disc-switch cases are not established by
this capture. The known legacy `translation.txt` parse errors and raw-tail RAM
diagnostics are still present; they are not package/cache failures.

This pass confirms the native package entry point and same-process
warm-cache publication, not every lifecycle case. The G02 image component
also retains its earlier gameplay proof.

## File-growth proof [G01/G02 passed; broader coverage pending]

Use [the stage relocation notes](../../tools/integral-english/REFERENCE.md) as
prior art, not a universal allocator specification. In the inspected Integral
build, the stage directory supplies the location and the stage header supplies
its sector count. The recorded DUMMY3M space has 13,501 sectors, but physical
zeroes do **not** prove availability: existing overlays can occupy those slots.
Known recorded occupants include `preope`, `brf`, `option` and `abst`; derive
current occupancy from the complete selected plan, not this historical list.

| ID | Fixture/procedure | Required result |
|---|---|---|
| G01 [P0, passed for recorded Integral/translation baseline] | Relocate one otherwise byte-identical stage into a verified free extent within existing geometry. | Gameplay matches baseline; the effective directory points to the new extent; reconstructed stage hash matches the original; unrelated extents are unchanged; native read proof confirms every expected destination payload was returned and matched. |
| G02 [P0, passed for recorded Integral/translation fixture] | Grow that stage across at least one 2048-byte payload boundary with a valid, visibly exercised resource edit. | Internal offsets, directory location and header sector count agree; final payload bytes are actually consumed. A padded stage that never uses its extra data is not sufficient. |
| G03 [P0] | Select another mod occupying the proposed destination, and separately exhaust the available extent budget. | Preparation rejects the collision/exhaustion before publishing disc or RAM changes. Blank backing-image bytes must not bypass the overlap check. |
| G04 [P0] | Relocate a stage that receives official/native patches or another resource edit at its old address. | Each dependent edit is deliberately retargeted/reconstructed or reported as unsupported. No silent loss of a label, control hook or other behavior. |
| G05 [P1] | Repeat reset, save-state and title/disc-change cases with the enlarged stage. Compare package/cache sizes for edits near the start and end of the disc. | Correct content after fresh reads; distributed payload contains no shifted unchanged disc tail. Record replacement, metadata and local cache sizes separately. |

## Result template

```text
Case ID / status:
EXE and ASI hashes:
Release / disc / backend / font setting:
Selected PPF names and hashes:
Starting save or route:
Steps actually performed / repetition count:
Expected result:
Actual result:
Log timestamps / screenshot / local dump path:
Byte-oracle or instrumentation used (if required):
Blocker or remaining uncertainty:
```

A manual gameplay pass does not close a developer byte/lifetime test. Mark
missing fixtures, unavailable saves and absent instrumentation as Blocked,
rather than treating "no crash observed" as a substitute.

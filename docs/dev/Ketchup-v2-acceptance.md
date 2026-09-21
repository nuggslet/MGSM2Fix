# Ketchup v2 and archive overlays: release acceptance

Scope: Ketchup v2 and archive overlays. This is the cross-collection test plan, not a
claim that every backend has passed live testing. It excludes unrelated MGS1
rendering, freecam, first-person and PAL60 features.

The open work is native acceptance, representative
authored fixtures, performance measurements and any defects those tests expose.
Intentional limitations below are not unfinished promises.

## Start here

1. Run the **data-free checks** below on x64 and Win32.
2. Choose one ordinary route per new collection; run **C01-C04** with an
   identity package, then a known-good visible modification. Do not begin with
   growth or a large combined stack.
3. Prioritize **Dominus DS -> Haunted Castle -> Revisited -> DS**, Night
   Strikers **arcade -> cartridge -> Mega-CD**, and the JSON/raw overlay cases.
4. Expand to every supported source/profile and alias in the coverage matrix.
   Add reset/state, disable/restore, growth and mixed-stack tests afterward.
5. Record `PASS`, `FAIL`, `BLOCKED` or `NOT RUN` for each **candidate build**.
   Old acceptance is evidence for regression selection, not a pass for a new ASI.

**P0:** admission, publication, visible correctness, lifetime and isolation.
**P1:** remaining routes, growth, authoring, formats, performance and soak.
A failure stops that route's progression. A missing DLC, fixture, route selector
or suitable save is `BLOCKED`, not `PASS`.

## What is already evidenced

| Area | Recorded evidence | Still needed for this candidate |
|---|---|---|
| Shared formats/compiler/cache | Synthetic automated tests and real-source proofs across backends | Run current checks; native consumption and performance |
| Native update portability | 24 baseline profiles and 11 alternate/second-install offline owner/movement checks; x64/Win32 Release links | Gameplay and real-update acceptance below |
| MGS1 | Reported translation/disc-change smoke, G01 relocation/G02 visible growth, selected package/mixed-format and official-CD acceptance | Regress current stack; ordinary official-RAM gameplay and broader regional/lifecycle combinations |
| Ghost Babel JP/EU | Visible menu and reachable appended-bank growth, cold/warm, reset/state and disable-isolation acceptance | Regress current ASI; longer gameplay and other mods |
| Dominus DS | Three-title routing/lifecycle/disable acceptance; scoped Dawn growth, visible glyph and rejection evidence | Regress current ASI; Portrait/Order rejection directions; mixed arcade/Revisited transitions |
| Later cartridge/arcade adapters | Offline source/ABI/ownership/guard proofs and builds | Original-native admission, visible effects, resets, states, switches and gameplay |
| Archive overlays | Automated JSON/VM/raw/cache/path/range checks and builds | Actual Squirrel and native asset consumption in each admitted executable |

Historical details remain in [MGS1](Ketchup-v2-verification.md),
[GB](Ketchup-GB-verification.md) and [DS](Ketchup-DS-verification.md).
Use their latest recorded corrections, not superseded proof packages.

## Data-free checks

[The runner](../../tests/run_ketchup_checks.ps1) builds and runs all 29
`test_ketchup*.cpp` executables plus RAM ownership and Squirrel dispatch checks:
**31 tests per configured architecture**. It verifies that no matching source
test is missing from CTest. No ROMs, installed games or mod packages are needed;
no game is launched and no deployment target is invoked.

From the repository root, using CMake on PATH and already configured trees:

```powershell
.\tests\run_ketchup_checks.ps1 -BuildDirectory @(
    '.\x64\ketchup-deps-v145',
    '.\Win32\ketchup-deps-v145'
)
```

The tree names are examples from the current workspace, not required names.
If using Visual Studio's bundled CMake from Developer PowerShell:

```powershell
$cmake = Join-Path $env:VSINSTALLDIR 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
.\tests\run_ketchup_checks.ps1 -BuildDirectory '.\x64\ketchup-deps-v145' -CMakePath $cmake
```

For a fresh checkout, explicitly configure each tree first. Configuration may
download the pinned build dependencies; the runner does not install tools or
configure arbitrary directories automatically:

```powershell
cmake -S .\tools\ketchup-deps -B .\x64\ketchup-checks -A x64 -DKETCHUP_BUILD_CHECKS=ON
cmake -S .\tools\ketchup-deps -B .\Win32\ketchup-checks -A Win32 -DKETCHUP_BUILD_CHECKS=ON
.\tests\run_ketchup_checks.ps1 -BuildDirectory @('.\x64\ketchup-checks', '.\Win32\ketchup-checks')
```

| Automated area | Executables |
|---|---|
| Patch formats, composition, whole images, provenance/cache | `delta`, `package`, `legacy`, `copy_image`, `sector`, `archive` |
| MGS1 source/official RAM, stages, resources, authoring | `source`, `inventory`, `official_ram`, `stage`, `resource`, `growth`, `png`, `recipe` |
| Cartridges, DS, shared arcade contracts | `rom`, `nes`, `anniversary`, `contra`, `namco1`, `namco2`, `gradius`, `gdarius`, `advance`, `night_strikers`, `ds`, `rayz` |
| Archive JSON/raw and actual Squirrel VM integration | `assets`, `asset_vm` |
| Native update portability, clone/registration ownership and changed-ABI rejection | `native_bindings` |
| Dependent ownership/dispatch helpers | `test_ram_patch`, `test_sq_dispatch_gate` |

Short names mean `test_ketchup_<name>`. `rayz` also covers G-Darius, Darius,
Night, Gradius, Contra and Dominus portable arcade policies/witnesses.
These synthetic checks are not the optional proprietary-source proofs or
gameplay tests. Use the individual contracts' `--proof`/export commands when
reproducing real-source checks; do not feed arbitrary images to those modes.

When this checklist was first assembled, the runner passed **30/30 Release checks on
x64 and 30/30 on Win32**. Its single-directory form and missing-tool/cache/
directory rejection were also exercised. Local links/anchors and all 41 unique
manual-case IDs were validated. This did not launch games, deploy a candidate,
change installed game files or perform any of the new manual acceptance cases.

The portability refresh passed the expanded **31/31 Release checks on x64 and
31/31 on Win32**, plus five unwind/decoder regressions. Its offline fixture
matrix and non-deploying production links also passed; see
[the recorded portability evidence](Ketchup-v2-verification.md#native-update-portability).
These results do not mark any manual acceptance case as passed.

### Native binding/update checks

Native adapters now certify local instruction contracts, not whole EXE/DLL
hashes or historical RVAs. See [binding verification](Ketchup-v2-verification.md#native-update-portability)
for the offline fixture tools. ROM, archive, guest-profile and package hashes
remain required source identities; they are not executable-version gates.

- On the current release, repeat each enabled backend's normal-load, visible
  effect, cache-hit and creation/destruction cases below.
- When testing a game update, record its EXE/DLL hashes as evidence, but do not
  replace source pins or regenerate bindings merely to bypass a rejection.
  Unchanged local contracts should discover moved functions/data automatically.
- Exercise only one selected title/family, then another. An unused arcade
  family's unavailable binding must not prevent the selected family loading.
- For Dominus, repeat title-module unload/reload and Haunted Castle switching;
  callbacks and recovered addresses must retire with their module owner.
- A missing/changed/ambiguous contract must log rejection and retain native
  loading (or the documented fatal creation policy), not call a historical RVA.

The offline tools mutate only private in-memory fixture copies. They neither
launch games nor alter the installed executable. Passing them is not gameplay
acceptance.

## Safe setup and evidence

- Close the game before any ASI, option, package or cache change. Restart after
  changes; hot reload/live package mutation is not supported.
- Back up the current ASI, personal INI, mods and saves. Manually deploy the
  candidate of the **game's native architecture**, with its dependency notices.
  Do not replace personal settings wholesale or modify the game EXE/DLL.
- Record EXE/ASI hashes, release/country/UI mode, options, package IDs/versions/
  asset hashes and source/baseline/output identities. Source bytes come from
  the **current decoded archive index**, not stale plaintext PSB snapshots or
  arbitrary retail dumps.
- Save each log before relaunch; capture visible results and the precise action.
  Keep a matching PDB/local dump for a crash. Do not upload proprietary assets.
- Use disposable same-package saves/states. Fresh boot when changing package
  geometry. Stock/different-mod states are neither certified nor necessarily
  automatically rejected.
- For third-party translation/English custom-encoding MGS1 fixtures, keep the documented
  `DisableFont=true` control. Do not reproduce the known HD-font crash.
- For cold cache tests, with the process closed, back up/move only the **exact
  candidate generation** named by its contract/log. Never clear the whole
  cache tree or delete a raw/Mega-CD file while native readers hold it.
- Some invalid configurations deliberately log and terminate. Distinguish
  those cases from an unlogged crash or partial publication; see R01-R04.
- UI aliases sharing bytes still need selection/transition checks. Hidden
  routes without an existing safe selector are blocked; do not invent a new
  UI or patch the executable to reach them.

## Fixture set to prepare

Prepare locally from owned, pinned inputs. This plan does **not** ship new ROM
mods or claim that every later backend already has an installable visible proof.

| Fixture | Definition and preflight | Availability |
|---|---|---|
| N: identity | Valid nonempty BPS action, identical source/target. Cartridge top-level action or arcade/DS resource-local action as appropriate. Never substitute an empty/invalid manifest. | Author from each admitted source; tests' no-op outputs are not automatically installable packages |
| V: visible fixed-size | One known-good text/texture/gameplay/audio edit, valid for that native representation. Record location, before/after screenshot or audible cue and exact output digest. | Reuse corrected MGS1, GB and Dawn proofs; author later routes |
| G: reachable growth | Correct geometry/header/checksums plus guest code/index/filesystem actually reaching appended content. Unused padding or a larger allocation is not a positive test. | Existing GB 1.1, Dawn bounded growth and MGS1 G02; author other admitted sources |
| D: composition | Two individually valid disjoint edits, a conflicting pair and a declared dependency pair; include exact input/output identities. | Shared test patterns; author per backend capability |
| J: frontend JSON | Complete original Squirrel-consumed root with one visible string changed; preserve required keys/types and append `.json` to the logical name. | Author per collection; not a native PSB replacement |
| B: native raw asset | Complete decoded member, first unchanged, then a valid visible binary edit. Use a real PSB/chunk/audio authoring tool and correct internal offsets. | Author per actual native consumer |
| X: negative | Copy of a known-good fixture with exactly one invalid property; recompute outer hashes when testing decoder/output policy rather than asset-hash rejection. | Prepare one at a time in disposable folders |

Use [MGS1's authoring/import/recipe protocols](Ketchup-v2-verification.md),
[GB export modes](Ketchup-GB-verification.md#exporting-and-live-acceptance),
and [DS proofs](Ketchup-DS-verification.md#installation-and-manifest).
Contract manifests must use their real hashes; placeholders are not runnable.
Never create a code fixture by flipping an arbitrary ROM instruction.

## Shared native cases

Instantiate IDs as `C03/<collection>/<directory>/<variant>`. Repeat C01-C04
for every source row in the coverage matrix; scope the remaining cases as noted.

| ID / priority | Exact procedure | Pass condition |
|---|---|---|
| C01 / P0 | Backend off, valid package present; fresh boot and play to the fixture location. Repeat backend on with no enabled packages. | Original behavior and no mod publication. Account for native MGS1 built-ins/official patches under identical settings, not an assumed empty plan. |
| C02 / P0 | Enable only N. Boot, start gameplay, return to selector/title and re-enter. | Admitted source/route, successful native consumption and unchanged behavior. Startup preparation alone is insufficient, especially for DS. |
| C03 / P0 | Replace N with only V. Fresh boot, reach the edited content, play beyond it. | Correct visible/audible result, expected digest, working controls and no unexpected diagnostics. |
| C04 / P0 | Cold generation, then full process exit/relaunch unchanged twice. | Initial creation then persistent hits for the same key/output; identical visible effects. In-process reuse alone does not pass. |
| C05 / P0 | With V unchanged, save a state, reset and continue; restore it and verify position/content/controls. Exit/relaunch and restore the same-stack state again. Use only supported state UI. | Actual restoration, not just `Save completed`, SRAM or restart log lines; mod remains effective. |
| C06 / P0 | Patched A -> unpatched B -> patched A, then patched A -> differently patched B -> A. Repeat ten cycles for each collection with multiple machines. | No leaked patch/ROM/reader/policy into B; A remains correct on return; correct per-title consumption and no stale source/view errors. |
| C07 / P0 | Close, disable one valid package, restart; then restore it and restart. Separately set `[Ketchup] Enabled = false` (all native adapters for that collection), then restore it. | Original content when disabled, unchanged other titles/features, corrected content restored with the expected generation. |
| C08 / P1 | Only G enabled; cold boot, explicitly reach appended content, reset/revisit, same-G state round trip, warm process relaunch, disable/restore with fresh boots. | Newly addressable content works across lifecycle; original content remains correct. Apply only to rows admitting growth. |
| C09 / P1 | D: disjoint fixed edits together; reverse discovery names/order without changing declared dependencies; then dependency chain. | Both effects, contract-defined ordering and correct baseline pins. Do not apply a two-package stack to single-package growth/whole-image modes. |
| C10 / P1 | Play at least one complete level/area plus a boundary, graphics-heavy section and audio event; test supported SRAM save/relaunch. | No later opcode/banking/audio/gadget regressions and no unintended save-hardware changes. |

For fresh native backends, C01-C04 are the first gate; lack of V keeps visible
acceptance blocked even if N loads. Do not label offline padding/one-bit proofs
as playable visible/growth fixtures.

## Coverage matrix

Each link is the authoritative list of source pins, package directories,
variants and exclusions. Check **every listed source**, not only the first
regional label. Start with one ordinary route per collection, then expand.
Numbers count package/source routes, not every UI alias.

| Coverage card | Architecture / options | Package root below `mods\` | Required expansion and special observations |
|---|---|---|---|
| [MGS1: 19 profiles](Ketchup-v2-verification.md#verified-regional-sources) | x64 / `Enabled` | Region/disc layout in contract, including `INTEGRAL\INTEGRAL\0` and `1` | Story pairs in Integral/JP/US/UK/DE/FR/IT/ES, Integral/US/EU VR; P01-P08 |
| [Ghost Babel: JP/EU](Ketchup-GB-verification.md) | x64 / `Enabled` | `MGBC2_GhostBabel\<version>` | Corrected growth-proof **1.1**, K2GROW menu + heading, JP 4 MiB/39 relocated traps and EU 8 MiB/33; test EU ninth MBC5 bank bit |
| [Dominus DS: DRA01/02/03](Ketchup-DS-verification.md) | x64 / `Enabled` | `DRA0xDS` | Both native bundle and index requests for each visited title; Dawn literals/growth; D01-D03 |
| [BC1: 3 NES sources](Ketchup-NES-verification.md) | Win32 / `Enabled` | `MetalGearBonus\<version>` | JP NES 2.0 metadata, MMC1/CHR RAM vs MMC3/CHR ROM, authored PRG growth/fixed-bank vectors |
| [CV Anniversary: 15 cartridges](Ketchup-Anniversary-verification.md) | Win32 / `Enabled` | `<title>\<version>` | NES 7 / GB 4 / SNES 2 / MD 2; Simon's Quest UI aliases; unambiguous LoROM, MBC1 banking, native MD word order |
| [CV Advance: 12 sources](Ketchup-Advance-verification.md) | Win32 / `Enabled` | `<title>\<version>` | Nine 8 MiB GBA and three 2 MiB SNES; FLASH1M, native instruction optimization and title gadgets; GBA 16 MiB/SNES 4 MiB authored growth |
| [Contra Anniversary: 15 cartridges](Ketchup-Contra-verification.md) | Win32 / `Enabled` | `<title>\<version>` | NES 5 / GB 3 / SNES 3 / MD 4; menu aliases including hacked-WW MD; preserve Contra III US map `0x53` and forced LoROM |
| [Namco Vol.1: 11 NES](Ketchup-Namco1-verification.md) | Win32 / `Enabled` | `Namcot\GAMExxx` | Mapper 0/4/95/19 and Namcot163 audio; nine growth admissions, Xevious/Druaga fixed only; Sky Kid scanline setting and CE SRAM policy |
| [Namco Vol.2: 11 NES](Ketchup-Namco2-verification.md) | Win32 / `Enabled` | `Namcot\GAMExxx` | Mapper 0/4/19/88, Dragon Buster II banks and Gaplus battery behavior; Pac-Land/Dig Dug II fixed only |
| [VS Gradius: 1 NES](Ketchup-Gradius-verification.md) | x64 / `Enabled` | `VsGradius\ARCADEVS` | VS controller/security/PPU behavior and admitted PRG growth, not new CHR/mapper geometry |
| [Night CS Pack: 9 sources](Ketchup-Night-Strikers-verification.md) | Win32 / `Enabled` | `<title>\<version>` | SMS PAD/ANALOG variants, NES JP/US mappers, Thunderbolt **HiROM** 1.25 -> 2 MiB, two Mega-CD routes; M01-M02 |
| [G-Darius consumer](Ketchup-GDarius-verification.md) | Win32 / `Enabled` | `GDarius\CONSUMER` | Test RAM and raw-disc packages separately then compatible together; correct RAM program path, fixed washed track, movie/CD audio; P09 |
| [Ray'z: 3 package identities](Ketchup-Rayz-verification.md) | x64 / `Enabled` | `RayForce\ARCADERF`, `RayStorm`, `RayCrisis` | RayForce F3, RayStorm FX and RayCrisis G-Net; original/arrange modes share identity but **all five modes** need checks; both admitted EXE profiles |
| [G-Darius arcade: 3 routes](Ketchup-GDarius-verification.md#arcadev2exhibition-fx_101-contract) | Win32 / `Enabled` | `GDarius\ARCADE`, `ARCADEV2`, `EXHIBITION` | Arcade/V2/exhibition identities, program generic execution, exhibition settings, arcade <-> consumer transitions |
| [Darius arcade: 9 routes](Ketchup-Darius-verification.md) | Win32 / `Enabled` | `<title>\<version>` | Eight classic program routes + Gaiden's five regions; native endian copies, Darius II boot-fix conflicts; hidden routes may be blocked by UI |
| [Night arcade: 18 routes](Ketchup-Night-Strikers-arcade-verification.md) | Win32 / `Enabled` | `<title>\<version>` | Night Striker/Space Gun/Wolf/Thunderbolt; easy/custom/regional flags, boot fixups, enhanced-audio exclusions; cross CS Pack/Mega-CD lifecycle |
| [Gradius arcade: 19 routes](Ketchup-Gradius-arcade-verification.md) | x64 / `Enabled` | `<title>\<version>` | Five emulated families, Bubble, converted Salamander II assets; A01-A04 and native-original Salamander III overlays |
| [Contra arcade: 5 routes](Ketchup-Contra-arcade-verification.md) | Win32 / `Enabled` | `ContraAc`, `SuperContraAc` | Contra JP/US, Gryzor EU, Super Contra JP/US; split banks/fixed program, lookup/nibble graphics and PCM; cartridge <-> arcade isolation |
| [Dominus Haunted Castle: 1 identity](Ketchup-Dominus-arcade-verification.md) | x64 / `Enabled` | `DraculaAc` | All JP/US/EU menu selections; seven regions, backed banks 0..15, title-DLL lifetime; A05/D03 |
| [Archive overlays](../Ketchup-collections.md#archive-asset-overlays) | Native EXE architecture / `AssetOverlays` | `ASSETS\<package>\json` or `raw` | O01-O06 in each admitted collection/profile; includes Salamander III and Revisited assets, not their native C++ programs |

Raw overlay coverage includes standalone MGS1, BC1, Ghost Babel,
CV Anniversary/Advance/Dominus, Contra, both Namco volumes, Gradius Origins,
Night Strikers, G-Darius and Darius Cozmic Arcade. Ray'z has JSON frontend
coverage through the shared Squirrel path; its raw backend is **not** listed
as admitted by the current native raw-profile table. Do not infer raw coverage
from the existence of an arcade adapter.

## MGS1-specific cases

| ID | Fixture/procedure | Required result |
|---|---|---|
| P01 / P0 | Same accepted translation/English stack through legacy Squirrel then native; fixed baseline options; menus, Codec, subtitles, normal save load and a stage transition. | Translation parity and correct model/textures. Re-test the documented omissions, not an invented promise to translate previously untouched text. |
| P02 / P0 | Normal save near story disc swap; disc 1 -> disc 2 -> return, twice, then launch the other story region and VR. | Correct per-disc source/publication/RAM handoff, no outgoing-image corruption or leaked stage data. |
| P03 / P0 | Selected official CD baseline plus built-ins plus user edit; repeat ordinary official RAM enabled/disabled with fresh processes. Play beyond startup, transition, reset and disc swap. | Correct priority, mapped boot RAM and native control mailbox behavior; legitimate runtime fields not frozen. This extends the older official-CD acceptance. |
| P04 / P1 | G01 relocated-stage fixture, then corrected visible G02 independently, using exact frozen baseline/preflight in the contract. | Read proof for full relocated stage and visible **K2 GROW** resource, not padding-only growth; predicted fingerprints and rollback |
| P05 / P1 | DAR/resource import, PNG palette-preserving edit, multi-asset recipe and named ISO-file action; cold/warm and later-edit failure. | Correct complete resources, relocated metadata, unchanged unrelated bytes and atomic failure. PNG is MGS1 authoring, not a generic arcade graphics importer. |
| P06 / P1 | Original MINT xdelta + translation PPF semantic import; then PPF + decomposed Snake package and xdelta + decomposed translation package, one representation per mod. | Both logical effects, exact source/effective-baseline priority, no duplicate selection or unsafe positional fallback |
| P07 / P1 | Separate repaired whole-disc MINT `mc-model-aligned` stack, no loose translation PPF or enabled packages. Load `s04b`, transition, Codec/audio/movie, cold/warm, disc swap. | Repaired model tables and correct read-aligned image; broader coverage beyond the earlier same-save pass |
| P08 / P1 | English ordered families + `ketchup-legacy.json`, story/VR including grenade addon; reorder filenames while preserving declaration. | Declared ordering and hashes respected, unrelated loose patches not implicitly grouped; missing/stale/conflicting groups reject |
| P09 / P0 | G-Darius CONSUMER RAM-only, disc-only, then compatible stack. Test program effect, loaded data, movie and CD audio, reset and original restoration. | Two independent correct publications; unchanged boot/System.CNF allocations and fixed track geometry |

Late MGS1 baseline/owned-RAM/highp changes must invalidate relocated views rather
than silently serve stale data. Test that boundary first in automated/developer
checks; do not casually hot-toggle live options during a gameplay pass.

## Arcade, DS and Mega-CD cases

| ID | Exact procedure | Required result |
|---|---|---|
| A01 / P0 | Per family, one **authored program** edit, then graphics-only and audio-only edits independently. Enter the affected level/event and repeat C05-C07. | Program executes modded guest code; required generic/idle-shortcut policy applies only to the relevant CPUs; data-only edits do not accidentally change it. Compare logged prepared input, not an optimized native allocation, where applicable. |
| A02 / P0 | Modified Darius/Gradius/Night program with safe boot-fix offsets preserved; reset/restart after native initial-state/training path. | Mod survives; Gradius I/II changed programs cold boot rather than restoring a pre-mod startup snapshot; required native fixups remain intact |
| A03 / P1 | Bubble boot/record edit through its admitted representation, plus converted Salamander II graphics/PCM edit. Test startup/load wait and actual edited content. | Correct Bubble boot/record/header layout; converted route changes assets without claiming program fallback support |
| A04 / P1 | Exercise bank changes, region flags, original/arranged or enhanced sound modes, and lookup/palette transparency; compare unselected regions. | Correct native representations, timing/options/audio preserved; no exposure of enhanced sample tables as chip PCM or invented bank space |
| A05 / P0 | Dominus: DS Dawn -> Haunted Castle -> Revisited -> Haunted Castle -> Portrait -> Haunted Castle -> Order -> Dawn; repeat five times with V and native raw asset fixtures. | Correct fresh owners/source views on DLL reload; no stale detour/view, wrong callback, lost DS literal reader or residual arcade bytes |
| D01 / P0 | All three DS relocation fixtures, both visit orders; per-title C04-C07. | Matching complete native `files.bin` + `files_info.psb` request pairs for visited titles, correct identities and original loading for disabled ones |
| D02 / P1 | Corrected Dawn bounded WIN Latin12 growth and visible-glyph fixture; menu/heading, reset/state/relaunch, literal token capacity and disable/restore. | Appended resource/literal glyph visibly used; same-stack behavior and original label restoration |
| D03 / P1 | Bad package originating in Portrait, then Order, each alone with two other good DS titles. Recover original fixture afterward. | Only bad title rejected; other two still consumed; no stale bundle/index route. Repeat Dawn's recorded rejection matrix as a regression. |
| M01 / P0 | Both Mega-CD PAD/ANALOG routes: unchanged raw decoded data fixture, visible fixed edit, data loading and several CDDA transitions before/after reset/re-entry. | Native persistent file/size/range behavior correct; BIOS, audio tracks and native ownership preserved |
| M02 / P1 | Authored expanded Mega-CD data track, complete guest filesystem metadata and reachable new file; load content and cross music tracks, then warm relaunch. | Updated blocks/offsets/audio LBAs and unchanged encoded audio; <= twice original data sectors, no whole-container/BIN/CUE substitution |

Full bank-space, byte-order, PCM, fixup and snapshot policies differ between
families: use the linked contracts, not one arcade-wide guessed transform.

## Archive-overlay cases

| ID | Exact procedure | Required result |
|---|---|---|
| O01 / P0 | One J on a confirmed Squirrel `Resource.find` consumer; navigate to the changed label, leave/re-enter, disable/restore in fresh processes. | Complete replacement `root`, preserved value types/loading/error semantics and correct label; no invented native binary methods |
| O02 / P0 | Native B unchanged decoded member first, then valid visible binary edit on the same logical path, without MDF `.m` suffix. | Real native parser/consumer uses the redirected file; successful preparation alone is not proof |
| O03 / P0 | B with valid changed length/internal offsets; exercise load and any known ranged consumer; zero-length/full-file and bounds cases remain covered by automated checks. | Correct native size/ownership/decode mode, no double MDF decoding, truncation or stale buffer; missing real ranged consumer is blocked, not guessed |
| O04 / P0 | Revisited native `remake/...` motion/map/sound B plus Squirrel `099/...` frontend J; separately Salamander III `smd3/...` native B. Enter edited gameplay/audio and return/re-enter. | Correct separate consumers. JSON-decodable native PSB still needs raw replacement if loaded natively; neither route is a ROM-code backend |
| O05 / P1 | J and B on disjoint paths together; native console package plus unrelated frontend overlays; full process cold/warm, then backend-specific disable/restore. | Independent features remain effective; no console ROM/disc/DS-reader bypass through asset queues |
| O06 / P0 | One X per process: malformed/duplicate-key JSON, invalid numeric type/range, duplicate normalized target across packages, JSON/raw collision, reparse/path traversal, corrupt selected raw cache, unsupported raw EXE. | Explicit loading rejection/intentional termination, never a partial catalog or successful-looking stock substitution. Recover with original inputs. |

When a source-pinned console package is enabled, reserved `system\roms`,
`alldata` and `dlc` overlay namespaces must reject rather than bypass source
pins. Test that conflict separately, using only backed-up disposable fixtures.
`AssetOverlays=false` with valid overlays present must restore original behavior.
Do not probe unsupported profiles by editing a production EXE.

## Failure, recovery and performance

| ID | Procedure | Expected boundary |
|---|---|---|
| R01 / P0 | One bad hash, missing dependency, duplicate ID, cycle, incompatible baseline or nonidentical write conflict. | No successful publication of rejected selection; explicit reason. DS rejection remains title-local; ordinary cartridge preparation may preserve original loading. |
| R02 / P1 | Growth where forbidden, multiple enabled growth packages, bad mapper/CHR/save/header/checksum/layout, malformed patch with corrected outer SHA. | Output/decoder policy rejects before unsafe native construction; ambiguous SNES header specifically covered |
| R03 / P0 | Back up exact generation, corrupt it with process closed, relaunch, preserve rejection log, restore original cache/input and relaunch. | No stale/corrupt hit or partial publication; corrected original generation restored. Do not reuse a rejected process for the recovery pass. |
| R04 / P0 | Whole-image MGS1 mode plus forbidden additional input; arcade hooked preparation/post-create failure; asset catalog failure. | Whole transaction rejected. Arcade requests and asset loading may **intentionally terminate** because safe native fallback is unavailable. Logs must explain it; no double creation or partial success. Prefer existing developer fault tests for post-create cleanup. |
| T01 / P1 | Matched large known-good stack: five fresh-process warm runs for v1 where supported and v2, fixed settings/save/route; one cold run each. | Record median preparation and end-to-end ready-to-play time, cache/output identities and improvement. Suggested performance gate: native warm median no worse than matched v1, investigating regressions; no universal millisecond threshold is assumed. |
| T02 / P1 | Ten C06 loops, then 30 minutes mixed gameplay; sample process memory before and after steady-state cycles and normal exit. | No reproducible progressive retained-view/buffer growth, freeze, stale policy or shutdown error; distinguish one-time caches/allocator variation from a leak |

Formats PPF3/IPS/IPS32/BPS/xdelta are all automated. For manual transport parity,
author the **same** fixed-size visible target as each admitted format; compare
result digest and actual effect. Resource-only/file-only modes use their own
admitted schema. Legacy whole-disc checksum exceptions are not carte blanche
for source-pinned packages.

## Intentional exclusions: do not count as missing implementation

- Arcade Classics Anniversary Collection is not an M2ENGAGE title and is outside
  MGSM2Fix's supported scope. Haunted Castle support covers Dominus; the embedded
  `dracula` registration in Castlevania Anniversary does not establish a playable
  shipped route and is not a remaining backend gap.
- MGS1in4 modding is excluded; standalone MGS1 support is separate.
- Native C++ Revisited/Salamander III code is not exposed as guest ROM.
- Arcade regions are fixed-length; converted Salamander II exposes assets
  only. Darius classic exposes programs, not every board's graphics/audio.
- Native maps, save hardware, CPU code pointers and guest filesystem offsets
  are not automatically repaired by appending bytes.
- NROM sources already filling the CPU window cannot grow without an
  unsupported mapper change. Ghost Babel trap metadata is title-specific,
  not an option for other GB releases.
- G-Darius consumer has a fixed washed track and separate boot-RAM source;
  it does not inherit MGS1's boot/resource-growth compositor.
- JSON overlays replace Squirrel roots; raw overlays replace decoded queued
  archive members. Neither replaces all `alldata.bin` nor intercepts every
  direct console source reader.
- No hot reload, arbitrary cross-mod state compatibility, new menu versions
  or generic PNG/WAV import is implied.

## Per-case result and completion gate

Copy this record for each route/case. Keep evidence locally:

```text
Case ID / priority:
Result: NOT RUN | BLOCKED | FAIL | PASS
Candidate EXE / ASI hashes and native architecture:
Collection / source directory / country / mode:
Options and package IDs, versions, input hashes:
Fixture / source, baseline, output and cache-generation identities:
Start state/save and exact actions:
Expected versus observed visible/gameplay result:
Log path / relevant publication AND native-consumption lines:
Screenshot/audio cue / dump + matching PDB, if needed:
Preparation time / total ready time / memory samples, if applicable:
Disabled control and rollback verified:
Blocker / follow-up:
```

Release review requires: data-free checks on both architectures, P0 cases for
each claimed live-admitted route/feature, explicit blocked/P1 list, no unexplained
diagnostics and verified rollback. Do not promote an offline-only backend to
live-certified because another collection shares its compiler or console.
Default-off experimental scope can remain documented as such; publishing the
checklist does not silently change that support promise.

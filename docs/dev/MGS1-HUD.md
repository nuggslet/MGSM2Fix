# MGS1 Widescreen HUD

> Historical/reference record of the widescreen HUD work. For current settings see [MGS 1 features](../MGS1-features.md#widescreen-hud).

## Current Stage

`MGS1HUD` provides GP0/D3D capture for standalone x64 MGS1, with opt-in
widescreen HUD corrections and SD density reconstruction for standalone MGS1.
The standalone trial has been visually confirmed. All options are disabled
by default. The SD quality trial below adds D3D draw replay; there is no guest GPU register mutation.
The captured two-slice return sweep is also supported.
The LIFE and bottom item/weapon panel trials below are enabled by the same option.

### HUD Settings

`[Internal Resolution] WidescreenHUD` enables the radar, LIFE bar and
item/weapon panel corrections and the 4x HUD density together; they can no
longer be toggled individually. It requires
`[Internal Resolution] Widescreen = true` and applies to standalone MGS1 x64
only. `[Tracing] HUDCapture` (the F11 research capture) is unchanged and stays
in `[Tracing]`. Both remain disabled by default. The former individual
`[Tracing]` correction keys and the earlier `Prototype`-suffixed keys are no
longer read; update local INIs when installing this build. Runtime messages
use the same non-trial naming.

### Capture Ownership

`mgs1_hud_capture.h` owns GP0/draw/group/upload/mapping history, F11 arming,
sequence numbers, diagnostic group IDs, limits/drop counters and schema-9 JSON
serialization/saving. The production module supplies typed diagnostic events
and read-only submission/scene state; it does not build JSON or own capture
storage. Submission mapping, resource tracking, classification and SD replay
remain production responsibilities, independent of whether capture is armed,
recording or full. The existing capture filename, word/event limits and schema
are unchanged.

`tests/mgs1_hud_capture.cpp` tests the actual recorder against exact expected
schema-9 records, including all event kinds, sequence ordering, nullable fields,
runtime-to-diagnostic group IDs, trigger polling only at eligible packet
boundaries and 8,192-entry group/upload/mapping limits. Immediate/deferred WARP
snapshots leave native state unchanged; overflow does not change submission
mapping. The trigger is supplied by the test instead of requiring a physical
F11 press; the production entry point still polls F11. These checks do not exercise
the million-word automatic-save endpoint or certify live game capture.

Build this x64 test with the production-object integration recipe below,
substituting `tests\mgs1_hud_capture.cpp`, `mgs1_hud_capture.obj` and
`mgs1_hud_capture.exe` for the D3D11 test source/output names.

### D3D11 Integration

`DX11` has no HUD dependency. Its startup-registered `DX11Callbacks` notify
consumers when the intercepted device and contexts are ready, and offer ordered
`Draw`/`DrawIndexed` callbacks. Returning false passes the draw to the next
callback, then native rendering; returning true means the callback handled it.
Registration closes before interception is installed, leaving dispatch immutable.
Callbacks are copied function pointers; this mechanism does not retain consumer
objects or COM resources and does not support runtime registration/unregistration.

There is one device hook list and one context hook list, shared by x64/Win32 and
immediate/deferred contexts. Hook selection is independent of `RendererLevel`;
that setting controls logging, not interception coverage. Original COM vtables
are retained. Immediate installation covers unprotected, protected and locked
dispatch variants without leaving protection or pipeline changes behind. The
same inline adapter uses `FunctionTraits` to select cdecl/stdcall/fastcall entry
points and forwards the correct native ABI on both architectures. Unsupported
calling conventions and C-style variadic callbacks fail at compile time.
`tests/m2hook_virtual_inline.cpp` checks exact adapter pointer types and 8,192 calls per
convention, including native register/stack forwarding and cleanup on Win32/x64.

Every hooked virtual method has a callback, including texture/shader/view/sampler
creation, both shader stages' resources and samplers, input assembly, rasterizer
and render-target setters, depth/stencil clearing, and command-list completion
and execution. These are observational notifications; only draw callbacks can
consume a call. Setters notify after forwarding and describe the forwarded
arguments, not queried state (D3D may reject a conflicting binding). Creation and
command-list completion notify only on native success with a real output, not
validation-only calls. Creation describes the primary native result. Deferred factory
notifications include later contexts even when the first-context installer is
already established; `ContextCreated` still means interception is ready.

`MGS1HUD` registers before loading D3D11 interception when capture or SD quality
is enabled. It consumes buffer creation, successful mapping, pre/post unmapping,
upload completion, pre-clear and copy-completion events; it no longer installs
COM hooks or forwards native calls. Its draw callbacks capture state before replay,
with internal replay excluded by the existing HUD guard. Resource notification
pointers are borrowed for the callback only. Deferred notifications describe
command recording, not GPU execution. The first-device/context installation
scope remains unchanged; shared implementations can also intercept calls from
other contexts, so consumers must still verify resource/submission ownership.
HUD capture/replay does not allocate replacement render textures or mutate
descriptors.

`tests/dx11_hooks.cpp` checks empty/optional callbacks, registration sealing,
callback order and draw consumption. Real immediate/deferred WARP interception
also checks native fallthrough and reentrant replacement: 16 requested triangles
produce exactly 48 input vertices and 16 primitives, including eight replacements.
The existing protected-dispatch tests still cover 4,096 uploads/draws per mode.

`tests/dx11.cpp` additionally links the actual production module, not a duplicate
test hook list. Both x64 and Win32 debug-WARP runs check the common installer,
unchanged COM vtable identity, successful/failed buffer creation and Map HRESULTs,
validation-only creation calls, pre-Unmap data lifetime, depth clears,
copy/upload notification arguments, and exact
`Draw`/`DrawIndexed` primitive counts while protection changes. Boxed upload/copy
readback is compared with an unhooked baseline for each context mode, retaining
the native driver's deferred-box behaviour. Both runs require no D3D corruption
or error messages after deliberately invalid-call checks.
Every newly exposed callback is exercised, including nonzero binding slots,
null unbindings and empty arrays, post-set native-state queries on both context
types, additional deferred factories and both command-list restoration flags.

These software-driver checks do not replace a live game smoke test. The unified
interception refactor still needs that check.

Run this integration test from the matching x64 or x86 MSVC Developer PowerShell.
The release build must match the selected platform; the test links only current
project objects, excluding the DLL entry point and stale intermediates:

```powershell
$platform = 'x64' # Use Win32 from the x86 developer shell.
msbuild MGSM2Fix.vcxproj /t:Build /p:Configuration=Release "/p:Platform=$platform" /p:PostBuildEventUseInBuild=false /p:PreBuildEventUseInBuild=false /m /v:quiet
if ($LASTEXITCODE -ne 0) { throw 'Release build failed' }
[xml]$project = Get-Content .\MGSM2Fix.vcxproj
$paths = ($project.Project.PropertyGroup | Where-Object { $_.IncludePath } | Select-Object -First 1).IncludePath -split ';'
$includes = (@('src\machines','src\games','src\bindings','src\modules') + ($paths | Where-Object { $_ -and $_ -notmatch '\$' })) | ForEach-Object { '/I' + $_ }
$names = @($project.Project.ItemGroup.ClCompile | Where-Object { $_.Include } | ForEach-Object { [IO.Path]::GetFileNameWithoutExtension($_.Include) + '.obj' })
$objDir = if ($platform -eq 'x64') { 'MGSM2Fix\x64\Release' } else { 'MGSM2Fix\Release' }
$zydis = if ($platform -eq 'x64') { 'ReleaseX64' } else { 'ReleaseX86' }
$objects = Get-ChildItem -LiteralPath $objDir -Filter *.obj | Where-Object { $_.Name -in $names -and $_.Name -ne 'dllmain.obj' } | ForEach-Object { $_.FullName }
$out = Join-Path $env:TEMP "MGSM2Fix-dx11-$platform"
New-Item -ItemType Directory -Force $out | Out-Null
cl /nologo /utf-8 /EHsc /std:c++latest /Gy /Gw /Zc:inline /wd4661 /D_CRT_SECURE_NO_WARNINGS /DSPDLOG_COMPILED_LIB /DZYDIS_STATIC_BUILD /DZYCORE_STATIC_BUILD @includes tests\dx11.cpp "/Fo$out\dx11_test.obj" "/Fe$out\dx11.exe" /link /LTCG /OPT:REF @objects "src\extern\zydis\msvc\bin\$zydis\Zydis.lib" d3d11.lib d3dcompiler.lib dxguid.lib user32.lib shell32.lib version.lib advapi32.lib
if ($LASTEXITCODE -ne 0) { throw 'D3D11 integration-test build failed' }
& "$out\dx11.exe"
if ($LASTEXITCODE -ne 0) { throw 'D3D11 integration test failed' }
```

For the generic adapter ABI tests, use the same build recipe with
`tests\m2hook_virtual_inline.cpp` and separate `m2hook_virtual_inline.obj` /
`m2hook_virtual_inline.exe` output names.

### Deferred Rendering

SD reconstruction now records on the game's deferred D3D11 context as well as
rendering on its immediate context. Both use the existing native draw/upload
hooks and pipeline guards; no game setting is forced and no additional state
mirror or command-list execution hook is needed. Deferred pipeline getters were
verified directly on a debug WARP device. Capture snapshots now include their
state too; those snapshots describe recording, not completed GPU execution.

The archived `sd-deferred` failure fixture contains 174 verified upload chains,
174 radar groups and 174 panel groups. Its 8,352 bound deferred draws previously
had no state snapshots or density reconstruction because of immediate-only
guards. The archive is `MGSM2Fix-hud-sd-deferred-pixel-crush.json`, SHA256
`CC140EF4C68E98FE9AD697FDE3B3241EFC4A4C5A7BE0CEBA239BB4F0D86BC556`.
It preserves the failure and mapping evidence, not a successful live rendering.

The complete 240/256-line WARP pixel/state suite passes in both context modes.
Deferred tests also record complete native/HUD/resolve frames before execution,
checking exact native and reconstructed pixels with all four combinations of
`FinishCommandList` and `ExecuteCommandList` state-restoration flags. The debug
layer reports no corruption/errors. The user subsequently confirmed the
alternate game setting works; the later callback refactor still needs a live
smoke test.

### Refactoring Baseline and Ownership

After the LIFE-growth fix, the user reported that basic checks of all four
PAL/NTSC and SD/HD combinations looked extremely good. Extensive community
playtesting remains pending. That confirmation predates the ownership refactor
below; it is not a live certification of the refactored build.

The first cleanup deliberately leaves recognition signatures, bar identities,
animation tolerances, command-buffer snapshots, protected D3D dispatch hooks and
reverse-engineered ABI layouts unchanged:

- `mgs1_hud_group.h` owns the shared flat collector and contiguous-range
  validation used by LIFE, subtitles, panels and descriptions. LIFE/subtitles
  share their simple tracking transitions. Panels keep pending-anchor handling,
  descriptions keep their armed boundary/LIFE subset, and radar retains its
  separate clipping-aware collector. Range/transform preflight still completes
  before any native vertices are modified.
- Pending runtime tags belong to a submission-side group registry, which
  consumes them once for the exact native buffer/data pair. Runtime identities
  are independent of capture-record indices and unique across registry instances.
  Capture observes registration rather than supplying its identity. Quality
  rendering retains tags with capture disabled, before F11, after diagnostic
  capacity fills and after capture completes. Capture-only mapping remains
  limited to groups that are actually recorded.
- Schema 8 still exposes capture-record indices in `mapping_group` and
  `native_spans.group`. A capture-owned lookup translates opaque runtime IDs
  only when serializing draw diagnostics; unrecorded groups remain null in
  diagnostic spans without losing their runtime classification.
- The full pipeline guard owns one target snapshot. Its explicit restore
  operation restores shaders, resources, blend/depth/rasterizer state, all
  saved targets, viewports and scissors. Render targets are unbound before
  restoring shader resources to avoid read/write binding hazards. Lightweight
  target-only guards remain available for paths that do not alter the full
  pipeline; native-effect replay no longer maintains a second snapshot or
  manually restores target state between triangles.

Focused tests exercise the actual shared registry/collector helpers: quality
on/off across capture disabled/armed/recording/full/completed phases, unique
runtime versus diagnostic identities, one-shot sorted tags, stale data/owner
rejection, range validation and scale/FIFO/GPU transitions. WARP/debug-layer
tests additionally require repeatable complete state restoration, correct
target-to-SRV hazard ordering and unchanged SD compositing pixels at 240/256
lines. The LIFE-growth, Gunner/death, Ocelot-subtitle, protected SD PAL and Integral
SD NTSC fixtures retain their exact recognition/mapping assertions. x64 and
Win32 builds pass.

The post-refactor PAL HD smoke test was visually successful in several areas.
Its schema-8 capture contains 616 groups (154 each of LIFE, Meryl, radar and
panels), all at scale 0.75, with every group referenced by native spans.
All 4,082 mapped draws have complete contiguous spans, and every tagged span
fits its referenced group's native ranges. All 154 queued submissions have
matching executions, verified uploads and mapped draws. Capture-record IDs are
sequential, with no opaque runtime IDs leaking into diagnostic group references,
and no draw/group/upload/mapping records were dropped. The capture is archived
as `MGSM2Fix-hud-ownership-pal-hd-working.json`, SHA256
`6CC56D31260A2D9DB8440610257C57CE0BA6A3961B67C0803313FBBB62835A5B`.
No SD reconstruction is active in this HD capture, as expected.

A subsequent NTSC SD smoke test was also visually successful. Its schema-8
capture contains 1,044 groups (870 panels and 174 menu descriptions), all
referenced by valid native spans across 7,830 mapped draws. All 174 queued
submissions have matching executions, verified uploads and mapped draws.
Reconstruction begins 174 times at density 4, producing 1280x960 scenes from
320x240 native rendering, with 3,654 HUD replays and 348 successful resolves.
There are no SD fallback/unsupported events, invalid diagnostic IDs, out-of-range
group spans or dropped records. The capture is archived as
`MGSM2Fix-hud-ownership-ntsc-sd-working.json`, SHA256
`5BA92F7FE354F487BB7582C10EE6B629915A49FD32F86B2A75412B7AE0ED0621`.
These post-refactor checks cover PAL HD and NTSC SD, not every scene or all four
region/render-mode combinations. PAL SD and NTSC HD retain the earlier
pre-refactor visual confirmation and archived/synthetic regression evidence.

### Structural Status Bars and Relative Menu LIFE

The public Integral guest
[`menu_draw_bar`](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/menu/life.c)
draws configurable status bars through one renderer. Recognition now follows
that shared structure instead of selecting character-specific signatures:
four frame tiles, the common background, matching gradient geometry and
endpoints, an optional bounded damage tile, and a font-sized shadow followed
by a complete reverse-order label. The supported palette families remain
capture-backed: LIFE's fill formula, flat green, the verified boss-color
union, and the shared blue O2/TIME endpoint bounds.

Frame width is derived from the packet and bounded by the native canvas.
All families permit the renderer's one-pixel rounding difference between
`max / 8` frame width and `(now + 7) / 8` fill width. Standalone bars begin
at X=16 in the bounded Y=-40..40 top-HUD region on the common four-pixel
lattice. This replaces per-character width, height and animation-lane
whitelists; it does not establish live coverage of every newly admissible
combination.

The shadow width proves the label's right edge; font advances, narrow-glyph
padding and invisible space gaps must reach exactly X+4. Bars and item cards
share the small-font decoder. White and flashing red text are renderer
properties rather than character-name exceptions. `Kind` stays `None` until
the whole status bar completes, then its decoded name selects the existing
capture identity. A valid unfamiliar name receives `status_bar` and the same
transform. Names no longer determine geometry, palette or label length.
Ocelot ammunition retains its separate six-sprite and texture-switch grammar.

Description menus call the same recognizer at their actual X origin and
Y=24, without copying or rewriting packet coordinates. Their caller still
requires the seven-pixel-high LIFE configuration, width 1..128, LIFE palette
and complete LIFE label. Description headings, boundaries, ownership and
native-range collection remain unchanged. Radar, subtitles, D3D11
reconstruction and resource lifetimes are outside this refactor.

Synthetic regressions cover all existing names and packet mutations,
cross-name palette combinations, generic one-pixel overhangs, arbitrary names,
narrow/punctuation glyphs, valid and invalid space gaps, shadow agreement,
relative origins, canvas limits and strict description context. Guest-source
structure motivates these rules; archived captures, not the decompilation
alone, establish compatibility with the current host.

Validation passes x64 and Win32 Release builds, classifier tests on both
architectures, and the complete x64 mapping/immediate/deferred debug-WARP
suite with no corruption or error messages. All 61 selected archived captures
pass: 24 status-bar captures plus the preceding 37 menu, description and
ownership regressions. Known bar identities and native coverage remain
stable; description checks now assert their real X origins and Y=24 rather
than normalized coordinates. Liquid's capture still proves recognition only,
not GPU recovery. This refactor is built but not deployed; its live visual
confirmation remains separate from the user-confirmed item-panel build.

The identity cleanup and named-bar sections below record earlier recognition
rules and capture evidence. This structural grammar supersedes their
name-specific restrictions, provisional identity transitions and exact-name
rejection rules.

### Earlier Bar Identity and Fixture Cleanup

The next cleanup replaces the status-bar identity booleans with one `Kind`.
It is provisional while a packet group is being recognized, then retained across
the completion reset. Shared prefixes still refine at the same boundaries:
oxygen/Meryl/TIME at the gradient or shadow, Gunner/Ninja/Wolf/Hind/Raven at the
shadow, and Meryl/Baker or Gunner/Ocelot at the first glyph. Ammo and reload have
separate identities while retaining spent-round and texture-switch validation.
No signatures, palettes, animation limits, geometry transforms, native ABI
layouts or D3D interception/compositing paths are changed.

One label catalogue now pairs each glyph's position with its texture and owns
the capture name, shadow width and glyph count. Recognition uses that metadata
for labels and completion length; runtime registration uses the same capture
name instead of a separate identity-to-string chain. Only Snake LIFE still
accepts the red text palette. Synthetic tests retain independent packet fixtures
and mutation checks rather than generating expected packets from the catalogue.

The standalone test runner selects one fixture from a central catalogue and
reuses its name/menu classification instead of rebuilding command-line strings
and maintaining a separate menu-selector list. Existing selector names and
fixture assertions are preserved. Unknown selectors now report an error and
exit with code 1 rather than silently running only generic assertions.
`ownership-pal-hd` and `ownership-ntsc-sd` add exact regressions for the two
post-ownership-refactor smoke captures above, including diagnostic IDs, complete
group coverage, upload/execution chains and density state. This remains a
focused cleanup, not a wholesale reorganization of the standalone test program.

Validation passes the synthetic classifier/mutation and identity/metadata
checks, fixture lookup/unknown-selector checks, shared ownership lifecycle tests,
and 240/256-line WARP pixel/state/hazard tests with no debug-layer corruption or
errors. All 26 archived regressions pass: LIFE growth, Gunner/death, Ocelot SD
subtitles, protected PAL SD, Integral SD, both ownership smoke captures, oxygen
slide, Meryl/short/damage, Mantis/Meryl, Gunner damage, Ocelot/ammo/reload, Ninja,
Wolf/Meryl, Hind, Raven, REX/appearance, Liquid and all three TIME captures.
Liquid's fixture still proves recognition only, not submission-mapped rendering.
Both x64 and Win32 release builds pass.

The installed x64 plugin and matching symbols were hash-verified, with unchanged
configuration and the previous plugin/symbols/INI/log archived for rollback.
Plugin SHA256:
`4E38A2D8FA2C553936E0C2A686FFCCF57B21155CC2CEE5C33807F9D2CF482FA7`.
The earlier PAL HD and NTSC SD live checks predate this identity cleanup.
The user also confirmed a successful smoke test of this identity-cleanup build;
the region/render-mode combination was not specified, so this is not a fresh
four-mode certification.

### Selectable Test Suites and Stale-Code Cleanup

Classifier headers are split by HUD component: `mgs1_hud_bar.h` owns status bars
and Ocelot's ammo counter, `mgs1_hud_panel.h` owns item/weapon panels and their
menu descriptions, and `mgs1_hud_subtitle.h` owns subtitles. Runtime and tests
include the component headers explicitly.
All `mgs1_hud_*.h` helpers live alongside the runtime in `src/modules` and
appear under the Visual Studio `Modules` filter.

`mgs1_hud_common.h` owns the cross-component framebuffer geometry, horizontal
scale, packed XY helper, vertex `Range` and primitive/completion `Part` type.
Radar keeps its distinct interior/border result and clipping helpers. Bars,
subtitles and shared group collection no longer depend on the radar header;
subtitles no longer depend on bars either. Panels retain the bar dependency
because menu descriptions really do recognize an embedded LIFE bar. Component
`Part` aliases retain the classifier API while sharing the neutral type.
Component-specific bounds and recognition rules are unchanged.

The production HUD headers and runtime follow the dithering/reverb presentation:
four-space indentation, expanded function/type definitions, same-line braces for
single-line control conditions and next-line braces for multiline conditions,
spaced braced initializers, and consistent continuation/call wrapping. Short
guards remain concise; compound statement lines are expanded. Existing symbol
names, include order, packet signatures, shader strings and behaviour are
unchanged. No project-wide formatter configuration or test-source reformat was
introduced. Validation preserves all 34,337 C++ tokens (including literals and
comments), passes the synthetic/mapping and 240/256-line debug WARP suites,
replays ownership PAL HD/NTSC SD and Ocelot SD subtitles, and builds both release
architectures. This formatting pass does not deploy a new game plugin.

The standalone runner now has named test functions for metadata/options,
mapping/lifecycle, regional bounds, bars, descriptions, panels, transforms,
radar, subtitles, GPU state/pixels, capture replay and executable signatures.
No arguments still run all compiled synthetic suites. The original
`capture.json game.exe fixture` invocation still runs the complete set plus
capture replay and signature checks. Targeted modes avoid those unrelated suites:

```powershell
.\x64\tests\mgs1_hud.exe --suite classifiers
.\x64\tests\mgs1_hud.exe --suite mapping
.\x64\tests\mgs1_hud.exe --suite gpu
.\x64\tests\mgs1_hud.exe --suite capture .\life-growth.json life-growth
.\x64\tests\mgs1_hud.exe --suite signatures "F:\MGS1\METAL GEAR SOLID.exe"
```

`--suite all` accepts the legacy positional arguments; `--help` prints usage.
The capture fixture argument is optional, but fixture-specific exact assertions
require the matching selector. Unknown suites/selectors, missing/extra arguments,
unreadable inputs and invalid JSON report errors and return a nonzero exit code.

Build from an x64 Visual Studio developer PowerShell at the repository root:

```powershell
New-Item -ItemType Directory -Force x64\tests | Out-Null
cl /nologo /EHsc /O2 /std:c++20 /DHUD_DRAW_TEST /DHUD_D3D_DEBUG_TEST /Isrc /Isrc\extern\json\single_include tests\mgs1_hud.cpp /Fe:x64\tests\mgs1_hud.exe /Fo:x64\tests\mgs1_hud.obj /link d3d11.lib d3dcompiler.lib
```

Omit both HUD test defines and the link libraries for a CPU-only runner.
It still supports classifier, mapping, capture-replay and signature suites;
explicitly requesting `gpu` reports that the suite was not compiled in.
Assertions must remain enabled: `NDEBUG` builds are rejected at compile time.

The stale-code pass removes only two superseded interfaces:

- The draw plan's old `Prefix` counter is gone. The compositor already consumes
  ordered world/HUD runs; tests now inspect those runs directly. CPU draw-plan
  merging/alignment assertions belong to the mapping suite rather than being
  repeated for each GPU drawing height.
- The single-clip radar transform adapter is gone. Runtime already uses the
  validated multi-clip interface; its remaining tests now use that same API
  with an explicit one-clip range.

Active standalone MGS1 hooks/options, Win32 stubs, renderer
inspection helpers and historical regression fixtures remain. Recognition,
transforms, capture schema and GPU replay behaviour are unchanged.

Validation passes the CPU-only default/classifier/mapping runs, isolated
240/256-line debug WARP suite, signature-only checks, CLI/input/JSON failures,
the compile-time assertion guard and both release builds. Seven representative
captures pass in isolated replay mode without running synthetic/GPU suites:
LIFE growth, Gunner/death, Ocelot SD subtitles, protected PAL SD, Integral SD,
ownership PAL HD and ownership NTSC SD. The legacy full-run command also
passes against ownership PAL HD, including all compiled suites and executable
signatures. CPU-only isolated replay additionally passes the Integral SD fixture.

The cleanup plugin and matching symbols are installed and hash-verified, with
unchanged configuration and rollback copies of the previous plugin, symbols,
INI and log. Plugin SHA256:
`522010342B09A1DB10679BB5FEBE7BA6D3DA99EEB81553010A207EF0CF64A1F0`.
The preceding identity build remains the latest user-confirmed visual baseline;
this cleanup build has automated validation but no new live smoke confirmation.

### Ocelot and Baker Slide-In

The next capture confirms a recognition gap during the battle's entrance
animation, rather than a compositor or ownership failure. Ocelot's bar appears
once each at Y=4,12,20 before settling at 28; Baker's appears at Y=16,24,32
before settling at 40. Both previously required their resting coordinates.
Snake's LIFE bar is already recognized throughout the same transition.
This reproduction is HD (1800x1440 native draws), with no SD-density events.
The archived fixture is `MGSM2Fix-hud-ocelot-bar-slide.json`, SHA256
`B472D15AE3DF0C86422F5FD98C6C6DE5FA1C8D4282FE95CEC742A2D0C3997162`.

Moving candidates now retain the exact Ocelot/Baker widths and frame heights
while accepting eight-pixel vertical steps up to 64 pixels above rest, following
the existing bounded REX-appearance approach. Their complete frame, fill,
damage overlay, shadow and exact white label glyphs must still match.
The resting shared-prefix recognition paths and other bars' bounds are unchanged.
No coordinate transform, radar, renderer, ABI or capture-schema change is needed.

The `ocelot-slide` regression recognizes all 73 Ocelot and 73 Baker bars.
The six newly recognized bars cover exactly 450 previously untagged native
vertices, while preserving all 140 recorded resting bars and 73 Snake LIFE/ammo
pairs: 292 complete groups and 3,066 primitives in total. Exact position
histograms and the captured ammo distribution (61 full, 12 with one spent
round) are asserted, not inferred from total group counts alone.

Independent synthetic packets cover both origins, 224/240/256-line drawing,
all nine positions from rest through 64 pixels above it, empty/half/full fills
and damage overlays. Packet mutations, wrong-family/interrupted labels and
invalid vertical steps/bounds must fail recognition. Only the three moving
positions per bar are captured live; the wider animation envelope is synthetic
coverage, not additional live evidence.

Validation includes classifier, mapping/lifecycle and 240/256-line debug WARP
suites, this exact capture and preservation regressions for Ocelot/ammo/reload,
Meryl/short/damage, REX appearance, oxygen slide, all three TIME fixtures,
LIFE growth and ownership PAL HD/NTSC SD. Both release architectures build.
The x64 plugin and matching symbols are installed with unchanged configuration
and verified rollback copies of the cleanup build. Plugin SHA256:
`D99EA0FF7D69A269DCB49C98B3CBE6F38918ABC70352B08CDFE52D8DC7BA5809`.
A live recheck of the battle entrance remains pending.

### FMV / Device-Failure Diagnostics

FMV isolation found that coordinate correction alone plays and skips normally,
while capture-only interception can still freeze playback, with SD reconstruction,
coordinate correction, submission mapping and D3D diagnostics disabled. This
narrows the failure to the basic capture/interception path; it does not prove
which hook or operation caused the device failure.

The x64 D3D interception candidate now hooks method implementations without
replacing device/context vtables. Shared immediate/deferred implementations are
intercepted once, and their original calls retain the existing callbacks.
Implementation hooks also observe other instances sharing that implementation;
SD drawing still requires the existing exact submission/resource ownership.
Hook trampolines are registered before activation and remain alive through
in-flight original calls. Win32 keeps its existing VMT hooks.
With the same capture-only settings, the user confirmed that the problematic
FMV now plays and skips back to gameplay. The log verifies all eighteen
immediate/deferred/device method hooks installed with original vtables retained,
followed by normal movie stop calls. The previous shadow-vtable build failed
under those settings. This verifies the capture-only reproduction on the new
interception path. With all three HUD corrections and SD reconstruction restored,
the user also confirmed a sharp SD HUD, normal FMV playback, and successful skip
back to gameplay. The full-HUD log verifies all options enabled, all eighteen
method hooks installed, and normal movie stop calls without reported hook or
reconstruction failures. That run covers approximately 2.7 seconds between the
movie play and stop calls; sustained/full-clip playback and the original
post-REX sequence remain unverified. The evidence implicates the old
cloned-vtable interception path, but does not establish the precise internal
D3D11/driver mechanism.

`tests/dx11_hooks.cpp` checks unchanged vtable pointers, shared-implementation
deduplication, register/stack argument forwarding, cleanup/reinstallation, and
real WARP immediate/deferred Map and boxed copy/readback. It also checks that
failed Map HRESULTs remain failures and valid operations produce no debug-layer
corruption/error messages. Build it with the standalone hook-test recipe in
`MGS1in4-GPU-dithering.md`, substituting `dx11_hooks` for `m2hook`.

### Multithread Dispatch and SD Regression

The later SD PAL regression capture contains 272 recognized radar groups and
544 recognized bottom panels, with 272 matched renderer executions and complete
two-copy CPU staging chains. However, it records only one verified D3D vertex
upload, eleven draw snapshots, no mapped native spans and no active SD-density
draws. Geometry recognition was working; missing D3D interception prevented
high-density reconstruction. `internal_height=1440` is the configured host
height, not proof of HD-native rendering: the PSX draws use a 320x256 viewport.

Read-only inspection of the running game found unpatched immediate-context Draw
and UpdateSubresource implementations despite successful initial hook installation.
A local WARP reproduction established that `ID3D11Multithread` protection changes
the entries inside the original context table. Dispatch replacement is lazy:
GetType/Flush do not settle the draw/upload entries, but rebinding the existing
input layout does. Hooking only the implementations visible at device creation
therefore misses later protected dispatch. This also explains why earlier
immediate/deferred tests with fixed protection passed.

Immediate-context installation now covers unprotected, protected and explicitly
entered dispatch, restoring the original protection and input-layout binding.
It still retains the original object vtable pointer; shadow-vtable hooks are
not restored. Typed variant adapters retain the exact trampoline for each entry,
including register/stack arguments and HRESULTs. Nested forwarding between
implementations of the same API on the same context is observed once, not twice.
Shared implementations remain deduplicated.

The extended hook test runs 4,096 uploads and 4,096 draws per immediate/deferred
case, requiring exact counts while switching protection and entering/leaving its
lock. WARP runs by default; `dx11_hooks.exe --hardware` additionally runs the
hardware cases. Tests also check unchanged vtable pointers, pre-existing pipeline
and protection state, protected boxed readback, failed Map HRESULT preservation,
and no unexpected debug-layer errors. Shared SD rendering tests at both 240 and
256 lines and the existing Integral SD capture remain passing.

The user confirmed SD PAL is sharp/correct after installing this extension.
The `sd-pal-protected` replay fixture verifies all 257 GPU uploads and 10,941
mapped draws with exact classified vertex coverage, 13,613 active-density draw
snapshots and 616 resolved-presentation snapshots. All mapped native draws use
the expected 320x256 viewport; all 257 radar and 514 bottom-panel groups remain
recognized. Draw, upload and group records have no drops. The separate diagnostic
mapping-event stream reaches its 8,192-record limit and drops 2,998 events;
it is not a complete event history, and replay uses the complete upload/draw records.
This is direct live SD reconstruction evidence, not merely classifier coverage.

The user subsequently confirmed FMVs remain working with the dispatch extension.
The other SD/HD and PAL/NTSC combinations still require confirmation; this is not
a recorded full-duration or original post-REX FMV retest.

Historical FMV diagnostic builds supported two diagnostic-only `[Tracing]`
options. These settings and their runtime integration are no longer present
in the current source; the details below describe that investigation, not
currently available configuration. The orphaned `DiagnoseUpload` declaration
and calls have also been removed. Immediate/deferred uploads still forward the
original call once and then record HUD upload mapping. x64 and Win32 release
builds pass with this cleanup.

```ini
D3D11Diagnostics = true
D3D11DebugLayer = true
```

Both default to false. Restart after changing them. The debug-layer option
implies diagnostics and requests `D3D11_CREATE_DEVICE_DEBUG` at device creation.
If D3D11 returns `DXGI_ERROR_SDK_COMPONENT_MISSING`, the hook explicitly warns
and retries with the original flags; other failures are not retried. Windows
Graphics Tools supplies the debug layer. Check the startup log for the actual
`debug layer=true/false` status rather than assuming it loaded.

Diagnostics log texture-creation failures with their original HRESULT,
descriptor, caller address and device-removal reason, plus successful HD-sized
BGRX texture candidates (not a definitive movie-asset identification). A null
upload destination is logged and flushed before forwarding the unchanged call.
No failure is suppressed and no invalid resource is replaced or skipped.

With the debug layer active, immediate draws poll at most every 250 ms for
device failure and queued corruption/error/warning messages. Each message ID
and severity is logged once. The queue retains up to 512 messages; overflow
and read failures are reported. Texture events and null uploads also drain
and flush diagnostics immediately. No device or context is retained by the
diagnostic reporter. GPU errors can precede the first observed device failure;
these diagnostics do not establish which draw caused a driver error.

For a short test, keep the existing HUD options unchanged and start a new game
to reach an early HD replacement FMV. Earlier disc-one clips use the same
movie manager/native player and 1280x704 decoded dimensions as the post-REX
failure. A successful early movie does not rule out an accumulated-state bug.
After testing, preserve `MGSM2Fix.log` before restarting, and save a minidump
with heap if another crash occurs. Disable the debug layer for normal play.

The standalone diagnostics test uses a real WARP debug device to check severity
filtering, duplicate-ID suppression without suppressing higher severity, queue
draining, invalid texture HRESULT logging, valid 1280x704 BGRX creation, and
operation without the debug layer. From an x64 VS developer shell:

```powershell
cl /nologo /EHsc /std:c++20 /utf-8 /Isrc /Isrc\extern\spdlog\include tests\dx11_diagnostics.cpp /Fe:$env:TEMP\MGSM2Fix-d3d11-diagnostics-test.exe /Fo:$env:TEMP\MGSM2Fix-d3d11-diagnostics-test.obj /link d3d11.lib
& "$env:TEMP\MGSM2Fix-d3d11-diagnostics-test.exe"
```

The HUD draw-test command below also accepts `/DHUD_D3D_DEBUG_TEST`. This enables
the real WARP debug layer and asserts zero corruption/error messages across
both native surface heights. These checks pass; hardware-driver behavior still
requires the live FMV test.

### PAL and NTSC Drawing Areas

M2's 320x256 render/display metadata describes the backing surface, not
necessarily the game's active drawing area. Integral's captured full-screen
GP0 clip is 320x224. Recognition derives the active height from the exact
full-width drawing bounds (224, 240 or 256 lines), including radar restores.
Bottom panels start at `active_height - 40`; menu-column limits use the same
bottom-relative calculation. Native Y, sprite sizes, texture coordinates and
the backing-surface density reconstruction are not rescaled.

The Integral capture replays ten complete radar and ten equipped-item groups
that the PAL-only checks previously rejected. Synthetic tests cover all three
heights, both framebuffer origins, LIFE and bottom/menu/departing panel lanes,
including rejection when the drawing height changes mid-panel. The user
confirmed Integral coordinate correction in HD, including expanded menus.

Integral SD uses a 320x240 D3D viewport and BGRA resolve texture despite
320x256 guest render metadata and a 320x224 active GP0 clip. Reconstruction
allocates from the verified native viewport height: 1280x960 for NTSC or
1280x1024 for PAL. Resolve UV remapping, presentation ownership/copies and
capture dimensions follow that same surface height. The active clip remains
224 lines; neither the world nor HUD Y coordinates are stretched.

WARP tests run the complete pixel-preservation, glyph recovery, BGRA resolve,
attached-depth, rotating-cache and delayed-presentation regressions at both
surface heights. The NTSC test also verifies the 224-line clip, rejection of
a changed viewport and unchanged pipeline state. The latest Integral SD
capture contains 258 native 320x240 draws and twelve BGRA resolves.
The user confirmed NTSC SD gameplay and menus are working.

### Implementation Boundaries

The module and helpers use `MGS1HUD` / `mgs1_hud` naming because recognition
and correction are specific to MGS1, not a general PSX HUD facility.
Generic PSX emulator types, existing HUD configuration keys,
the capture schema and `MGSM2Fix-hud.json` filename are unchanged.
Original PSX render-mode reconstruction uses `MGS1HUDPSX` in
`mgs1_hud_psx.h`; existing SD-named configuration and capture fields remain
unchanged for compatibility.

Radar, LIFE, panels and descriptions share the native scene eligibility and
horizontal scale calculation. LIFE, panels and descriptions also share bounded
vertex collection, retaining their separate recognition, completion and
discard rules. Description LIFE ranges remain a subset of the full description.
Coordinate correction is independent of capture; SD reconstruction remains
submission-mapped and texture-owned, with separate active drawing-area and
native surface heights.

### Suppressor Label Bounds

The PAL suppressor capture contains a six-by-five font sprite on the label
row extending two pixels beyond the 51-pixel panel frame. Label-row sprites
of that exact size and the known font CLUT may extend to `panel_left + 53`;
icons and all other sprites retain the original frame bounds. Tests reject
one additional pixel of overhang, a different row, palette or sprite size.
All six selected panels and their descriptions now complete recognition;
the corrected label bounds retain a 2.25-guest-pixel gap to the next panel.

### Stinger Icon Bounds

Stinger and Nikita menu geometry now uses the existing recognized menu
palette set rather than treating individual texture/CLUT words as item
identities. Equipped variants still require exact word `0x787C9800` and a
right anchor; all size, position and departing-panel checks remain intact.
The `right-menu-palettes` capture uses Stinger word `0x793DB0C0`.
Recognizing that column card prevents discarding the four preceding pending
horizontal cards. Replay verifies all 63 cards and seven descriptions,
including 3360 previously untagged horizontal-card/Stinger vertices across
seven frames. Synthetic tests cover both menu geometries on all nine
recognized palettes and retain equipped-side rejection tests.

The `stinger-opening` capture contains two opening frames, including a
menu card at X=5 before any column establishes the menu side. A recognized
menu icon crossing an equipped-panel boundary with no menu anchor is now
collected with anchor -1, not rejected or assigned the equipped-side anchor.
The existing pending collector transforms it only when a complete column
proves the side. Same-side anchored departing menu cards remain rejected;
equipped palette restrictions are unchanged. Replay verifies all 18 cards,
including 108 previously untagged vertices from the crossing card.
Synthetic tests cover both crossing directions, no transform before an
anchor is known, and the subsequent column-resolved transform.
This capture contains no Nikita icon; the separate `nikita-opening`
capture below certifies its iconless entering transition.

The `stinger-raised` capture verifies a menu-only Stinger layout at
`(panel_left + 9, panel_top - 1)` with the same 52x15 size. It permits one
pixel of top overhang and the existing ten-pixel right overhang. Equipped
variants still require their original Y position. Tests cover all nine menu
palettes and reject altered size/position or equipped palettes for this
raised layout. Replay verifies 62 complete cards and six descriptions,
including six uploaded previously rejected cards covering 648 native vertices;
the final selected card is truncated and its frame has no native upload.
Positions are unchanged between the
sampled frames, so entering/departing animation still needs a visual check.

The `socom-animation` capture samples seven moving menu frames. The first
three SOCOM cards already belong to corrected native ranges. In the fourth
frame, an entering PSG1 column card at `(256,25)` has no icon: it contains
the exact four-glyph PSG1 label and five ammo glyphs instead. Rejecting this
card discarded the four pending horizontal cards. The structural menu-card
recognizer described below accepts the label and complete quantity layout
without requiring a cached icon. The fixed column establishes the side
through the existing pending collector. Replay recognizes all 63 cards and verifies 516
previously untagged native vertices across the five affected cards.
This fixes the captured transition; the reported brief SOCOM stretch still
needs an in-game check because the sampled SOCOM cards were already corrected.

The extended `psg1-variable` capture includes three more iconless PSG1 entries
at `(256,25)` with different ammo values. Their four name glyphs and five ammo
glyphs retain the same geometry, colors and ordering. The four numeric fields
accept only the ten exact digit textures `0x7FFCE89C` through `0x7FFCE8D2`
in six-texel increments, while the slash stays exactly `0x7FFCE8E0`. Recognition
does not depend on one recorded ammo count or weapon name. Synthetic tests
enumerate every combination of the four digits and reject non-digit textures,
a replaced slash, invalid spacing and incomplete quantities. Valid bottom
and horizontal copies use the same grammar without guessing their menu side.

The same capture contains 88 right-menu descriptions with an 80-pixel LIFE
frame at `(34,24)`, previously rejected by the description-width whitelist.
That exact width is now supported with the existing border, gradient and label
validation, preserving its menu-relative anchor and Y. Synthetic tests include
empty/partial/full fills, both anchors/origins and all supported drawing heights,
and reject widths outside the shared LIFE bounds. Replay recognizes 1,152 cards and
88 complete descriptions, recovering 1,548 untagged vertices across the three
PSG1 entries and their pending neighbours, and verifying all 88 description
suffixes. The 1,048,576-word capture has no dropped diagnostic records.
Two iconless SOCOM closing cards at `(13,216)` also satisfy the shared label
and quantity grammar, but initially have no established menu anchor. Both
remain pending without vertex mutation until the following complete right
column proves ownership. Their two 102-vertex intervals match previously
untagged native spans immediately before that column in the same submission
generation, recovering another 204 vertices without guessing from the name.

The later `menu-life-width` capture contains 137 right-menu LIFE bars with an
88-pixel frame at `(34,24)`. It exposes the same unnecessary description-width
whitelist, rather than a different bar layout. Description recognition now
uses the shared LIFE validator's existing 1..128-pixel width bound instead of
enumerating captured widths. The enclosing selected-card/description sequence,
exact menu-relative coordinates and Y=24, matching border/background widths,
bounded gradient fill and endpoint colors, damage-tile rules and LIFE glyphs
are still required before correction.

Synthetic tests cover every width from 1 through 128 with empty/partial/full
fills, optional damage, both menu anchors/framebuffer origins and all supported
drawing heights. They reject zero/oversized widths, altered packet geometry
and displaced LIFE bars, and preserve the menu-relative anchor, Y and every
non-X vertex field. Replay verifies all 1,233 cards and 137 complete
descriptions, including 18,084 previously untagged description vertices
(9,042 belonging to LIFE). Other widths are synthetic coverage, not additional
live captures.

The `pal-key-life` capture contains 134 left-menu descriptions with the
same supported 88-pixel LIFE frame at `(76,24)` and a 31-pixel fill.
These descriptions draw an additional PAL-key illustration after the text
sprite and before the drawing-state restore. The complete description
recognizer now permits that one exact optional sprite: color `0x64808080`,
texture `0x543C5100`, size 48x30, X=230 and Y=12 below the description.
It is restricted to the left menu; duplicates, changed fields, misplaced
sprites and incomplete restore sequences reject.

Replay recognizes all 1,206 cards and 134 illustrated descriptions,
verifying 17,688 previously untagged description vertices, including
8,844 LIFE vertices. Only LIFE is horizontally corrected about its
menu-relative anchor; the illustration, description text and other
non-LIFE geometry retain their native coordinates. Synthetic tests cover
the optional illustration alongside every supported LIFE width, fills,
damage, origins and drawing heights, including invalid and duplicate
illustrations. Other PAL-key illustration textures remain unverified.

The extended `nikita-opening` capture catches the same failure with a Nikita
column card at `(256,25)`: the icon is omitted, leaving the exact six-glyph
Nikita label and five ammo glyphs. The shared text-layout grammar completes
this fixed-column card, resolving its four pending horizontal cards through
the existing collector. Font colors, atlas entries, sizes, spacing and
quantity ordering are validated independently of the weapon name.
Replay recognizes all 504 cards and 47 descriptions, including 492
previously untagged vertices across the five affected cards.
The 262,144-word capture has no dropped draws, groups, uploads or mapping
events, confirming the longer tracing window retained its diagnostic data.

The `nikita-no-use` capture adds the crouched re-entry variant at `(256,25)`:
the same eleven iconless label/ammo sprites are followed by the exact NO USE
banner described below. The banner may follow a structurally complete label
and quantity, without an item-specific exception or fabricated icon. Tests
reject altered banner fields, early/repeated banners and incomplete quantities.
Replay recognizes
all 1,449 cards and 152 descriptions, including 498 previously untagged native
vertices across the entering card and its four pending neighbours. The
1,048,576-word capture has no dropped diagnostic records.

The `stun-opening` capture catches an entering stun grenade card at
`(256,25)` without its icon. Its exact six label glyphs and five ammo glyphs
complete the same structural recognition used for PSG1 and Nikita.
Malformed frames, invalid glyph layouts and incomplete quantities still
reject. Replay recognizes all 486 cards and
45 descriptions, including 516 previously untagged vertices across the
entering card and its four pending horizontal neighbours.

### Icon-Optional Menu Cards

The public Integral guest decompilation explains the recurring missing icons:
[`menu_draw_texture_8003CEF8`](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/menu/weapon.c#L152)
uses a nine-slot menu-icon cache. If no slot is free, the texture remains
unassigned. Both item and weapon renderers skip that icon sprite but still
draw the label and frame. Unused slots are reclaimed only after the menu
has been drawn, allowing a newly entering icon to be missing for a frame.
The cache initializer produces the same nine CLUTs recognized by this module.
This is guest-source evidence consistent with the captures, not a measurement
of the current host's cache occupancy.

Card recognition therefore does not require an icon or a known item name.
The exact five-tile frame, supported drawing state and lanes, bounded
sprites and closing command remain mandatory. Iconless cards additionally
require a right-aligned label using the shared menu font atlas, color,
6x5 glyphs, narrow-character advances and space gaps. Optional numeric
details use the 6x7 digit atlas and supported rows; quantities must contain
complete total/slash/current runs at matching six-pixel positions and colors.
The LV text row and single timer/level number layouts remain available.
The font grammar follows
[`_menu_number_draw_string`](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/menu/radio.c#L1886);
it validates layout, not the spelling or semantic completeness of a name.

Status banners retain their exact geometry, texture and color checks and may
follow a complete iconless text layout. Each banner is allowed at most once;
details cannot resume after a banner. Item-only FROZEN still requires an
item-side or unresolved menu card. No game texture allocation is modified.

Fixed-column geometry proves the anchor. Interior horizontal cards retain a
verified menu anchor or remain pending until the column proves ownership;
text alone never guesses a side. Iconless bottom equipped cards do not seed
menu ownership. A structurally valid iconless card crossing an equipped
boundary may retain an established opposite menu anchor. The exact NO ITEM
signature remains only for its special unanchored crossing rule; ordinary
equipped departures still require their side-specific icon. GPU identity,
scale, framebuffer state and contiguous single-owner native ranges continue
to gate correction.

Synthetic tests cover every letter, digit and punctuation entry, narrow
spacing, arbitrary names, complete and malformed quantities, status banners,
both origins/anchors and 224/240/256-line heights. Invalid frame packets,
font fields, ordering, bounds and closing commands reject without mutation;
unanchored cards cannot transform vertices until ownership is resolved.

Validation passes the x64 and Win32 Release builds, the complete classifier,
mapping and immediate/deferred debug-WARP suite, and 37 archived menu/ownership
captures. The WARP debug queue reports no corruption or errors. This validates
replay and reconstruction behavior; live in-game confirmation remains separate.
The user subsequently confirmed that the icon-optional item-panel build looks
correct in game; the region/render-mode combination was not specified.

The `scope-cycle` capture catches nine Scope cards at `(255,184)` on a 224-line
framebuffer whose cycling animation omits the icon. The five label glyphs are
intact, but the previous icon requirement discarded the entire card, leaving
its frame and text stretched. The shared font grammar completes these cards
with their established left-menu anchor; there is no Scope-specific path.

Replay recognizes 2,565 left cards and 45 descriptions. The shared grammar
also recovers eight iconless body-armor cards at `(12,11)` in this capture,
without a body-armor-specific rule. Native spans verify all 540 Scope vertices
and another 576 body-armor vertices, for 1,116 newly covered vertices. The archived
failure capture is `MGSM2Fix-hud-scope-cycle.json`, SHA256
`5B6707CCE73AEE705A5AEDB4F1306AB720030C79FAF7583F65697C78F43E70D0`.
The `scope-cycle` fixture checks the exact recovered intervals against native
draw spans; a live in-game check of the fix remains pending.

The `no-item-crossing` capture includes five NO ITEM cards at bottom-lane
X positions 32, 32, 23, 14 and 5. The X=5 card crossed the equipped-panel
boundary without an icon to establish its menu identity. At completion,
the exact six-glyph NO ITEM sequence now uses the same crossing rule as a
recognized menu icon: retain the opposite menu anchor, or remain pending
with anchor -1 until a complete fixed-column card proves the side.
Same-side anchored departures, changed glyph fields and missing/extra
glyphs remain rejected. Replay recognizes all 63 cards, including the
66 previously untagged vertices of the crossing empty card. Tests cover
both crossing directions and framebuffer origins, no mutation with an
unknown anchor, and subsequent column-resolved correction.

The `stinger-no-use` capture contains seven crouched Stinger cards with a
NO USE overlay: exact color `0x64808080`, texture word `0x78BCB000`,
size 56x11 and position `(panel_left, panel_top + 4)`. Like FROZEN, this
status banner extends five pixels past the frame and requires an already
recognized icon or a structurally complete menu-text layout.
It is accepted on non-departing menu cards or right-equipped
cards, without establishing an icon or changing the anchor itself.
FROZEN retains its existing menu/left-equipped restriction. Tests cover
all nine menu palettes, regional heights, both framebuffer origins,
equipped-side and departing rejection, and mutations of every banner field.
Replay recognizes all 63 cards and seven descriptions, including
798 previously untagged native vertices in the seven Stinger/banner cards.

PSG1 menu icons use size 52x13 at the exact position
`(panel_left + 2, panel_top + 2)` with a recognized menu palette.
Only this geometry permits its three-pixel right overhang; departing
equipped panels retain their palette restrictions. The `psg1-menu` capture
verifies all 63 cards, including seven selected PSG1 cards containing
630 previously untagged native vertices. Recognizing the selected card also
restores seven complete descriptions and their existing 96-pixel LIFE
correction without changing the LIFE anchor or position.

The `psg1-equipped` capture verifies the same 52x13 geometry at
`(panel_left + 2, panel_top + 2)` using exact equipped texture word
`0x787C9800`. Like Stinger and Nikita, this variant is accepted only with
a right anchor, including equipped-panel animation. Other equipped words,
left anchors and altered geometry remain rejected. Replay verifies all
72 right panels and 72 unchanged left panels, including 6,912 previously
untagged right-panel vertices.

The `famas-equipped` capture contains a 26-marker magazine display starting
at `(panel_left - 29, panel_top + 20)`, stepping three pixels per marker.
Each marker uses exact texture `0x7FFCE8D8` (remaining) or `0x7FFCE8DC`
(spent), size 4x9 and either live color
`0x64808080` or empty color `0x64202080`. This sequence may extend left of
an unselected right-equipped card; ordinary font bounds remain unchanged.
The `famas-variable` capture instead has 25 markers starting at
`panel_left - 26`. The initial overhanging marker determines the expected
count from the fixed last-marker position `panel_left + 46`, with a maximum
of 26 markers. Once started, every marker at three-pixel spacing and a
following equipped icon are required. Displays entirely inside the card
continue through the original font rules without extra sequence requirements.
Tests reject changed marker fields, incomplete sequences and left anchors,
and cover regional heights and both framebuffer origins. Replay verifies
64 right panels and 64 unchanged left panels, recovering 14,976 previously
untagged right-panel vertices. The capture shows equipped FAMAS, not an
expanded-menu selection.
The variable-count replay additionally verifies 63 right and 63 left panels,
recovering 14,364 previously untagged right-panel vertices.
The `famas-firing` capture includes two spent-texture markers before the
remaining-ammo markers. Both textures now participate in the same sequence,
independently of marker count or color. Synthetic tests enumerate every
spent/remaining/unavailable split for each display size from 1 through 26,
including fully spent and fully unavailable displays; mutation tests cover
both textures. Replay verifies all 40 right and 40 left panels in the firing
capture, recovering 9,120 previously untagged right-panel vertices.

The VR Missions capture uses the Stinger menu icon at `panel_left + 9`,
on the panel's top row, with texture/CLUT word `0x793C8040` and size 52x15.
It extends ten pixels beyond the frame. That exact sprite is recognized
without relaxing other icon bounds or departing-equipped-panel restrictions.
The complete frame, icon, label and ammo group scales together; the icon
keeps its intentional relative width. The rule is shared with full-game
panels using the same packets. Tests cover PAL/NTSC drawing heights, both
origins, exact sprite rejection boundaries and six captured selected panels
containing 720 previously untagged vertices.

The first-person equipped Stinger uses the same 52x15 geometry and panel-relative
position with texture/CLUT word `0x787C9800`. That exact variant is accepted only
for right-anchored weapon panels, including equipped-panel animation; the menu
variant retains its existing departing-panel rejection. The first-person capture
replays 23 complete equipped panels and 2,622 previously untagged vertices.
Targeting-overlay geometry is not included in this correction.

### Expanded Left Item Menu

PAL key cards also use menu palette `0x793D`; the captured icon word is
`0x793DB0C0`, size 24x14 at `(panel_left + 20, panel_top + 3)`.
This palette uses normal sprite bounds and the existing departing-panel
restrictions. The `pal-key` capture verifies all 63 cards complete with the
left anchor, including seven previously rejected PAL key cards covering
504 native vertices, and seven complete descriptions.

Frozen ration cards add a 56x11 banner with exact texture/CLUT word
`0x78FCC800`, color word `0x64808080` and position
`(panel_left, panel_top + 4)`. This status sprite may extend five pixels
beyond the frame after a recognized icon or complete iconless text layout
in an item-side or unresolved menu card, or a left-anchored equipped-item card.
It does not establish an icon or menu anchor on its own. The `ration-frozen`
capture verifies all 63 panels and seven descriptions, including seven
previously rejected ration/banner groups covering 672 native vertices.
The `ration-frozen-equipped` capture verifies the same banner on seven
collapsed left-item panels using equipped icon palette `0x783C`, covering
672 previously untagged native vertices. Exact banner geometry and color
checks remain shared; right-equipped and unproven departing cards reject it.

The five-row left-menu capture verifies columns from `active_height - 216`
through `active_height - 40` (PAL Y=40..216), including menu CLUTs `0x78FD`
and `0x78BD`. The mine-detector icon uses a recognized menu palette, size
40x13 and exact position `(panel_left + 13, panel_top + 4)`;
only this layout permits its two-pixel right overhang. Departing-panel
palette restrictions remain unchanged.

The `mine-detector-equipped` capture verifies the same 40x13 icon at
`(panel_left + 13, panel_top + 4)` on 213 equipped left-item panels, using
the exact texture word `0x783C8000`. This variant now shares the menu icon's
two-pixel overhang allowance, restricted to the left anchor; it does not
establish menu identity or bypass departing-panel palette checks. Tests cover
both framebuffer origins, supported drawing heights and equipped sides, and
reject changed texture words, positions and sizes. Replay recognizes all
213 left and 213 unchanged right panels, recovering 15,336 previously untagged
left-panel vertices. The full-length capture has no dropped diagnostic records.

Recognizing the column entries preserves the existing left menu anchor for
the subsequent horizontal entries. Replay verifies all 54 panels across six
frames, including 1872 previously untagged column vertices. The complete
description also supports the captured 40-pixel LIFE bar alongside the
existing 32-pixel layout, retaining exact border/fill consistency and Y=24.
Six descriptions cover another 756 previously untagged suffix vertices.
The `left-many` test selector verifies this capture.
The `mine-detector` selector verifies all 54 panels in a second capture
using the alternate texture/CLUT word. These palettes are shared by other
items, so neither palette alone qualifies for the overhang exception.
Repeated captures place the same mine-detector geometry in different
recognized menu palettes, including `0x79BC` in `mine-detector-palettes`.
The overhang rule therefore uses the existing menu palette set rather than
individual texture/CLUT words. No additional palettes or geometry bounds
are introduced. Tests cover all nine recognized menu palettes, reject
font/banner/equipped palettes and altered size/position, and preserve
departing equipped-panel restrictions. This capture verifies all 63 cards
complete with the left anchor, seven descriptions and 504 previously
untagged mine-detector vertices.
Its six mine-detector panels cover 432 previously untagged native vertices.
The `mine-detector-late` capture verifies the third texture/CLUT variant,
all 63 panels and seven descriptions with 96-pixel LIFE bars. Its seven
mine-detector panels cover 504 previously untagged native vertices.
The additional LIFE width retains exact border/fill checks and Y=24.
The `left-menu-gaps` capture verifies the fourth mine-detector texture/CLUT
variant in the horizontal row. Recognizing it preserves the left anchor
through all 63 cards and avoids mixing an uncorrected card with corrected
neighbours. Seven mine-detector cards cover 504 previously untagged native
vertices; all seven descriptions remain recognized.

The `item-animation` capture verifies another row's travel above this
stationary range: columns may start at `max(0, active_height - 260)`.
All frame and sprite checks still apply. A menu card crossing the opposite
equipped-panel boundary (left-menu X=263 in the capture) retains a previously
verified opposite-side menu anchor only after accepting a menu icon.
Unanchored crossing menu cards remain pending until a column proves their
side; same-side anchored departing cards keep equipped-only palette
restrictions. Tests verify both crossing directions and all 54 captured
cards, without unresolved or right-anchored groups.

### Nikita Icon Bounds

Integral VR-DISC's Nikita menu icon uses texture/CLUT word `0x793C8040`,
size 40x19 and position `(panel_left + 14, panel_top - 1)`. Its exact layout
may extend one pixel above and three pixels to the right of the frame;
other sprites retain their existing bounds and departing-panel restrictions.
The complete panel receives the shared X correction with native Y unchanged.
Tests cover exact position, texture and size rejection boundaries at all
supported drawing heights and both framebuffer origins, plus eight captured
selected panels containing 912 previously untagged vertices.

Collapsed Nikita uses the same geometry with equipped texture/CLUT word
`0x787C9800`. Like equipped Stinger, this variant is restricted to
right-anchored weapon panels. Both variants use the same geometry bounds;
the collapsed capture verifies seven panels and 798 previously untagged
vertices, with full-screen restore completion and no menu-description group.

Another weapon-menu capture uses Nikita texture/CLUT word `0x79FC9840`
with the same 40x19 size and `(panel_left + 14, panel_top - 1)` position.
This exact variant shares the existing one-pixel top and three-pixel right
overhang allowances; other sprites retain normal bounds. The
`nikita-alternate` selector verifies all 63 panels, including seven
previously rejected Nikita panels covering 672 native vertices. Its seven
complete descriptions also certify a 48-pixel LIFE width alongside the
32/40-pixel layouts, with border/fill consistency and Y=24 unchanged.

Integral's expanded weapon-menu capture also verifies that description
backgrounds, tabs and headings are 32 lines above their PAL positions.
Their shared baseline is calculated as `active_height - 152`, including the
selected-panel closing boundary. The menu LIFE bar stays at Y=24 and is not
shifted. Replay recognizes all six selected panels and five complete
descriptions (the sixth frame is truncated), covering 330 previously untagged
selected-panel vertices in the five uploaded frames. Corrected adjacent panel
bounds retain a 3.75-guest-pixel gap instead of overlapping.

## MGS1in4 Scope

MGS1in4 does not currently support widescreen. Its HUD integration, including
research capture, has been removed: the HUD module loads only for standalone
MGS1. MGS1in4 dithering, reverb and non-HUD features are unaffected. Revisit the
port only if widescreen support becomes available.

## Radar Trial

Enable `[Internal Resolution] WidescreenHUD = true`, enable internal widescreen,
and restart. Capture is independent and need not be enabled. Test the normal
radar, active-alert, evasion and jamming panels with PGXP both enabled and disabled. Verify the
border, wall lines, dots, alert text/counter and clipping, and confirm world
geometry is unchanged; LIFE and the weapon panel are corrected by the same
option (see their trials below). Test the bright return
sweep in SD and HD as well. Other transitions and regions remain uncertified;
These HUD trials apply only to standalone MGS1.
The user confirmed the primary radar colors and return sweep work, including blinking vision cones.
Do not treat this as a general HUD fix.

## Historical LIFE Trial and Capture Coverage

`[Internal Resolution] WidescreenHUD = true` also enables the LIFE correction,
together with the radar.
The standalone cigarette capture contains one complete LIFE group at `(16,16)`
with a 32-pixel maximum width: four border tiles, background, gradient fill,
a zero-width red damage tile, label background and four red LIFE glyphs.
The left cigarette and right weapon panels precede it and are excluded.

The correction scales native X coordinates about the left screen edge only
after all LIFE primitives are collected. It leaves the shared full-screen clip,
Y, UV, colors, perspective and texture fields unchanged. Tests cover both
framebuffer origins, widths 1..128, empty/partial/full fills, optional damage,
white/red labels and the bar's vertical slide positions. A rejected or
incomplete group is not modified. Replay of the supplied capture matches
12 LIFE primitives and one complete group independently of the radar.

The user confirmed LIFE appears correct. Separate SD/HD and PGXP on/off
coverage is not yet recorded. The captured oxygen layout is supported as
described below; menu-description LIFE bars outside the verified layouts and region-specific
font layouts are not supported by this trial. Verify the cigarette LIFE bar's
border, gradient and flashing text, and that world geometry remains unchanged;
both bottom panels are corrected by the same option.

### Post-Boss LIFE Growth

The `life-growth` capture contains 42 LIFE bars: the frame grows from 40 to
48 pixels while Snake gains health. Four intermediate frames have fills of
41/42/43/44 pixels inside frames of 40/41/42/43 pixels respectively. Their exact
gradient colors follow the fill width, and the border/background/label remain
the normal LIFE sequence. The previous fill-within-frame constraint rejected
these four groups entirely, briefly leaving the bar stretched. The other
38 bars were already corrected; this is distinct from the earlier growth
capture whose fills never overhung their frames.

Snake LIFE now permits an exact one-pixel fill overhang, retaining the width,
gradient, vertical bounds and complete label checks. This preserves the game's
animation rather than clipping the fill. It does not extend the bounds for
Meryl, oxygen or other boss bars, or change the SD compositor. Synthetic tests
cover all frame widths 1..128, every slide position, both framebuffer origins
and all supported drawing heights, including valid one-pixel overhangs,
mutated gradient packets and rejection of two-pixel overhangs.

Replay recognizes all 42 complete sequences, including exactly the four
previously missing groups. The fixture has no native submission tags for
those four rejected frames, so it does not independently prove their new
runtime transformation or SD reconstruction. A live retest remains necessary.

### Oxygen Meter

`WidescreenHUD` also enables the captured standalone oxygen meter.
The `oxygen` capture contains 39 complete meters at `(16,28)`, each 128
pixels wide, with a six-pixel frame, four-pixel blue gradient fill, label
background and exact white O2 glyphs. It uses the existing status-bar
collector, left-edge horizontal transform and submission-mapped PSX
reconstruction. The native Y positions, world geometry and shared clip
remain unchanged; no separate oxygen collector or configuration key is added.

Recognition validates the whole frame, gradient endpoint colors, fill bounds
and label sequence before applying any transform. Synthetic tests cover
every fill width from 0 through 128 at each supported vertical position,
224/240/256-line drawing areas and both framebuffer origins, mutated packet
fields, incomplete sequences and rejection of out-of-range/off-grid positions.
Replay verifies all 39 oxygen and 39 LIFE groups, including 2,106 previously
untagged oxygen vertices. The capture samples fills 117 through 121;
other fills are synthetic coverage, not live confirmation.

The extended `oxygen-slide` capture includes 101 stationary meter pairs followed
by seven slide-out pairs. Oxygen moves from Y=28 to Y=-28 in eight-pixel steps;
LIFE stays 12 pixels above it, from Y=16 to Y=-40. LIFE was already recognized
throughout the animation, but oxygen was rejected after leaving Y=28. Recognition
now permits only these verified oxygen positions, retaining every frame, fill
and label check. Replay verifies all 108 oxygen and 108 LIFE groups, including
378 previously untagged oxygen vertices from the seven moving frames. Transform
tests preserve Y and all non-X fields even when the meter moves above the clip.
Other oxygen positions, label colors and regional glyph layouts are not yet
certified.

### Meryl Health Bar

`WidescreenHUD` also enables the captured Meryl health bar through the same
status-bar collector and left-edge horizontal transform. The `meryl` capture
contains 156 complete 56-pixel bars at `(16,28)`, each with a seven-pixel frame,
five-pixel green fill (`0x5FBF1F` at both gradient endpoints), 32x7 label
background and five exact white MERYL glyphs. Recognition requires the entire
sequence; it does not treat an arbitrary second LIFE bar as Meryl.

The shared 1..128-pixel width bound and fill bounds remain enforced. Synthetic
tests cover every width with empty/partial/full fills, all supported drawing
heights and both framebuffer origins, mutations of every used packet field,
incomplete labels and kind transitions. Horizontal correction preserves Y, UV, colors, perspective and texture
fields. Replay verifies all 156 Meryl and 156 Snake LIFE groups, recovering
11,232 previously untagged Meryl vertices immediately before the radar groups.
The full-length capture has no dropped diagnostic records.

The next-room `meryl-short` capture verifies 172 more bars with a six-pixel
frame and four-pixel fill at the same position, retaining the green fill and
MERYL label. Frame geometry now follows the verified first border tile's
six/seven-pixel height, rather than deriving Meryl's height from its identity.
Both layouts retain their full frame/fill/label checks.

A six-pixel, 128-pixel-wide bar at Y=28 has the same initial frame as oxygen.
The exact green fill packet selects Meryl in that case; the exact blue fill
packet retains oxygen, and the corresponding complete label remains required.
Tests cover both Meryl heights across all supported widths, including this
ambiguous frame, while the oxygen regressions retain their original identity.
Replay of the short-frame capture verifies all 172 Meryl and 172 Snake LIFE
groups, recovering another 12,384 untagged Meryl vertices.

The boss-room `meryl-damage` capture contains 80 complete Meryl/Snake pairs.
Three Meryl frames insert a red `0x600000C8` damage tile after the green fill;
rejecting that tile left those complete groups uncorrected. Meryl now shares
Snake's existing damage-tile bounds: one optional tile at Y=29, starting at
the fill endpoint or one pixel before it, contained within the frame width.
Tile height follows the frame's interior (four pixels for the short frame,
five for the tall frame). Oxygen still rejects damage tiles, and the complete
MERYL label remains required.

Tests cover both Meryl frame heights, every supported width with empty/partial/
full fills, the one-pixel overlap, and rejection of changed color/position/size,
duplicate overlays and incomplete labels. The boss-room replay recognizes all
80 Meryl and 80 Snake LIFE groups, preserving 77 existing Meryl groups and
recovering 234 previously untagged vertices across the three damage frames.
The captured green fills shrink from 56 to 55, 54 and 52 pixels; the white
label and Y=28 position remain unchanged.

The `mantis-meryl` capture verifies Meryl's second stationary lane at Y=40:
88 six-pixel frames retain the complete green fill and MERYL label, moved
down twelve pixels to make room for Mantis. Both stationary lanes now share
the same frame/fill/label and damage checks; synthetic tests cover both.

Only the stationary Y=28/Y=40 positions, green fill and white label are live-verified.
Other widths/fills are synthetic coverage; slide animations, warning colors,
regional label variants and tall-frame damage overlays remain unverified.

### Mantis Health Bar

The same LIFE collector also recognizes the `mantis` identity:
an exact 135-pixel-wide, seven-pixel frame at `(16,28)`, a five-pixel fill
starting with RGB `0x9F6F10`, a 36x7 label background, and six exact white
MANTIS glyphs. The full label, ordering, frame and fill bounds are mandatory;
other bosses do not inherit this signature.

Boss gradient endpoint colors are validated separately from Snake's
pixel-width formula. The right endpoints must match, the left endpoints
remain exactly `0x9F6F10`, and the right RGB channels are bounded to
R=16..31, G=111..175, B=159..163. This does not infer health from the rounded
fill width. The capture verifies widths 135 and 130 with right colors
`0xA2AC1E` and `0xA2A91E`, respectively; other fills and palette endpoints
are synthetic coverage, not live verification. One captured frame also has
a five-pixel-wide red damage overlay at the fill endpoint. Mantis shares
the existing single bounded damage-tile rule, including synthetic coverage
of one-pixel overlap, duplicates and invalid color/geometry. Other frame
widths, animations and regional labels remain unsupported.

Replay recognizes all 88 Mantis bars, all 88 relocated Meryl bars and all
88 Snake LIFE bars. Submission-mapped native coverage verifies 6,870 Mantis
and 6,336 Meryl vertices were previously untagged. Synthetic tests cover
every fill from 0 through 135, both framebuffer origins, all supported
drawing heights, palette bounds, changed frame/fill/label fields,
incomplete labels and identity transitions.

### Gunner Health Bar

The `gunner` capture verifies 168 stationary bars at `(16,28)`: a
128-pixel-wide, seven-pixel frame, five-pixel fill with left RGB `0x9F6F10`
and right RGB `0x7FDF1F`, a 38x7 label background and six exact white
GUNNER glyphs. The initial frame also fits Meryl; the exact boss fill
switches identity, and completion still requires the entire GUNNER label.
Recognition does not broaden Mantis's frame or palette signature.

Replay verifies all 168 Gunner and 168 Snake LIFE groups, recovering
13,104 previously untagged Gunner vertices immediately before radar groups.
The original captured fill is full throughout. The later `gunner-damage`
capture contains 40 full-health frames, one damage frame and 55 subsequent
reduced-health frames. The fill drops from 128 to 96 pixels and the right
endpoint changes from `0x7FDF1F` to `0x87C31B`. Gunner now uses bounded
right RGB channels R=16..31, G=111..223, B=127..159 instead of a
full-health-only color check. Both right endpoints must match, and both
left endpoints remain exactly `0x9F6F10`. No health formula is inferred
from rounded fill width. Mantis retains its separate palette bounds.

Gunner reuses the existing LIFE/Meryl/Mantis damage-overlay rule:
one optional red `0x600000C8` tile at Y=29, height five, starting at the
fill endpoint or one pixel before it, and contained within the frame.
Synthetic tests cover all fill widths, overlap, changed color/geometry,
duplicates and incomplete labels at both origins and all supported drawing
heights. The damage capture confirms one 32-pixel-wide red tile at the
96-pixel fill endpoint, with the predicted position, height and command.
Replay recognizes all 96 Gunner and 96 Snake LIFE groups, preserving the
40 previously corrected Gunner groups and recovering 4,374 untagged
vertices from the other 56 frames. Every fill width from 0 through 128
is covered synthetically with both captured colors and the low palette
endpoint; out-of-range channels and mismatched endpoints reject.
Other health states, animations and palettes remain unverified live.

### Ocelot, Baker and Boss Ammunition

The `ocelot` capture contains 79 complete sets, ordered Baker, Ocelot's
ammo, Ocelot, then Snake LIFE. Baker has a 24-pixel-wide, six-pixel frame
at `(16,40)`, the known constant green fill, a 32x7 background and five
exact white BAKER glyphs. Ocelot shares Gunner's 128-pixel-wide,
seven-pixel frame at `(16,28)`, boss gradient palette and 38x7 label
background, but requires six exact white OCELOT glyphs. Their first label
glyphs select distinct identities; mixed or incomplete labels reject.

The `baker` and `ocelot` identities reuse the existing status-bar collector,
left-edge transform and bounded single red damage-overlay rule. Captured
fills are full and no damage overlays appear. Synthetic coverage tests
Baker's empty/partial/full fills and Ocelot's every fill width, palette
bounds, optional damage, changed packet fields and incomplete labels.
Damage and other health states still need live verification.

The separate `ocelot_ammo` identity requires all six captured 6x12 sprites:
color `0x64808080`, loaded texture/CLUT `0x3B3EF1D8`, Y=28 and X=178,172,166,
160,154,148, in that order. The same collector transforms the entire
sequence around the left edge, preserving spacing relative to the boss
bar. Missing/reordered/altered sprites and truncated sequences reject.
All six rounds are present throughout the original capture.

The `ocelot-ammo` capture verifies 70 counters with three spent rounds
followed by three loaded rounds. Spent slots use texture/CLUT `0x3B3F12E4`
with identical color, position and size. An exact `0xE100021B` texture-page
command separates the spent and loaded runs. The tracker retains its
pending geometry across that command without collecting or changing
rendering state. All six sprites remain mandatory, with spent slots first,
loaded slots second and exactly one page switch at a mixed counter's
transition. Loaded-only and spent-only counters need no intervening switch.
Wrong/missing/duplicate switches, interleaved states and changed sprites reject.

All seven remaining-ammo counts are covered synthetically at both origins
and all supported drawing heights, including mutations of every sprite
field and all 64 loaded/spent slot combinations. Live captures currently
verify six and three remaining rounds.

The `ocelot-reload` capture verifies a third texture/CLUT, `0x3B3DF334`,
for the reload graphic, with the same sprite color, size and positions.
The same spent-prefix/page-switch rule applies, but the trailing slots
must all use either the loaded texture or the reload texture, never a
mixture. Completed reload groups are tagged `ocelot_reload`; they retain
the same collector, native ownership checks and horizontal transform.

The capture contains 64 counters across five stages: four spent/two
reload slots (12 frames), three/three (14), two/four (14), one/five (14),
then zero/six (10). Replay verifies all 64 complete reload groups and
recovers 2,304 previously untagged vertices, preserving all 64 Ocelot,
Baker and Snake LIFE bars. Synthetic tests cover every possible ordered
spent/reload split, altered sprites, missing/changed/duplicate page
switches, interleaved states, truncated groups and mixtures of loaded
and reload textures. The earlier full and reduced-ammo layouts remain
distinct and unchanged.

Replay verifies all 79 Ocelot bars, 79 Baker bars, 79 ammo counters and
79 Snake LIFE bars. Submission-mapped coverage proves recovery of 14,694
previously untagged vertices, accounting for the two intervening equipped
panels in the first frame rather than assuming all groups are adjacent.
Both framebuffer origins and all supported drawing heights are covered
synthetically, with no changes to world pixels or rendering state.
The reduced-ammo replay recognizes all 70 counters and recovers their
2,520 previously untagged vertices, while preserving all 70 already
corrected Ocelot, Baker and Snake LIFE bars. Ocelot's fill is 115 pixels
with right RGB `0x83D31D` throughout this capture, also verifying the
existing boss-palette recognition at reduced health.

### SD Subtitles Following Ocelot's Bars

The `ocelot-sd-subtitles` fixture contains 67 complete Baker/ammo/Ocelot/Snake
sets, with 49 subtitle groups immediately following Snake's LIFE label.
The subtitle is five 256x18 sprites: four black outlines at (X,Y-1),
(X,Y+1), (X+1,Y), (X-1,Y), then an `0x808080` textured center.
The exact page command is `E100041F`, UV/CLUT word `7FBC0000`, and Y is
drawing-height minus 32. Captured X positions are 95 and 139.

The then-current SD renderer rejected unclassified geometry after the HUD began.
In 49 draws, LIFE glyphs and the subtitle shared one batch, producing a HUD
prefix followed by 30 unclassified subtitle vertices. Rejecting this suffix
discarded the reconstructed bars and caused sharp/crushed flicker.

A bounded quality-only classifier now recognizes the complete page/five-sprite
sequence within full framebuffer drawing bounds. It requires matching colors,
UV/CLUT, dimensions, one-pixel outline offsets, and a bounded center X; interrupted,
truncated or malformed sequences remain unclassified. The existing flat collector
and submission mapping tag exactly 30 subtitle vertices. No subtitle coordinates,
widths, UVs, colors or clip bounds are transformed; the group has scale 1.
The later mixed-resolution compositor described below supersedes the strict
suffix guard; this classifier still improves verified subtitles themselves.

Replay verifies all 49 subtitle groups and their 1,470 previously unclassified
vertices against complete native upload/draw spans. After adding only these tags,
all 67 submissions have a classified HUD suffix, with no unclassified draws after
the HUD begins. All 268 existing bars/ammo groups and 20 bottom panels remain
recognized. Synthetic tests cover both framebuffer origins, 224/240/256 drawing
heights, both captured and boundary X positions, packet mutations, missing page,
changed clipping and truncation. Shared SD pixel-preservation/debug-layer tests
still run.

The user confirmed Ocelot's bars remain consistently sharp after installation.
The follow-up capture records 43 complete subtitle groups (1,290 vertices), each
with scale 1, and no remaining mapped HUD-boundary violations across 66 native
submissions. It contains 158 successful density resolves and no record drops.
The user also reported similar flicker during Gunner. A separate Gunner/death
capture subsequently established a broader draw-order limitation, addressed by
the mixed-resolution compositor below. Other subtitle layouts remain
unverified for high-density recognition; they no longer need recognition merely
to preserve other classified HUD elements.

### Ninja Health Bar

The `ninja` capture verifies 85 full-health bars with the shared
128-pixel-wide, seven-pixel boss frame at `(16,28)` and the same
`0x9F6F10` / `0x7FDF1F` gradient endpoints as Gunner and Ocelot.
Ninja's exact 30x7 label background selects a separate identity;
completion requires five exact white NINJA glyphs, including their
nonuniform X positions. Gunner and Ocelot retain their 38x7 background
and distinct complete labels.

Ninja reuses the existing boss palette bounds, fill bounds and single
bounded red damage-overlay rule. Synthetic tests cover every fill from
0 through 128, both framebuffer origins, all supported drawing heights,
palette limits, changed frame/fill/label fields, damage overlap and
invalid/duplicate overlays, incomplete labels and identity transitions.
The capture contains no damage or reduced-health bars, so those remain
synthetic coverage rather than live verification.

Replay recognizes all 85 Ninja and 85 Snake LIFE groups. Exact
submission-mapped coverage verifies 6,120 previously untagged Ninja
vertices immediately before the following corrected panel groups.

### Wolf Opening Phase with Meryl

The `wolf-meryl` capture verifies 160 complete opening-phase sets.
Wolf uses the shared 128-pixel-wide, seven-pixel boss frame at `(16,28)`
and full-health boss gradient, with a distinct 26x7 background and four
exact white WOLF glyphs. The label background selects the `wolf`
identity, but completion still requires the entire exact glyph sequence.
The existing palette/fill bounds and bounded single red damage-overlay
rule apply, with synthetic coverage of every fill width, both origins,
all supported drawing heights, altered packets and invalid/incomplete
sequences. Wolf damage and reduced-health states are not captured here.

Meryl is already recognized at `(16,40)` with a six-pixel frame,
64-pixel width and 32-pixel green fill. This capture verifies that wider,
half-filled layout without changing Meryl's recognizer. Replay recognizes
all 160 Wolf bars and proves recovery of 10,560 previously untagged
vertices immediately before corrected radar groups, while preserving
all 160 existing Meryl and 160 Snake LIFE groups. Later phases of the
fight and other Wolf layouts remain unverified.

### Hind

The `hind` capture verifies 112 complete bars with the shared 128-pixel,
seven-pixel boss frame at `(16,28)`. A distinct 24x7 label background
selects the `hind` identity; completion requires all four exact white
HIND glyphs at X=36,30,27,20. Existing boss palette bounds, fill bounds
and the single bounded red damage-overlay rule remain unchanged.

The capture contains one full-health bar and 111 bars with a 120-pixel
fill, including nine shrinking red damage overlays. Full and reduced
right endpoint colors are `0x7FDF1F` and `0x81D81E`. Replay recognizes
all 112 Hind and 112 Snake LIFE groups, proving recovery of 7,446
previously untagged Hind vertices before the corrected radar groups.
The intervening magenta 2x2 marker stays native and is excluded from
the recovered ranges.

Shared synthetic boss tests cover every fill width, both framebuffer
origins, all supported drawing heights, palette bounds, mutated packet
fields, damage overlap, invalid/duplicate overlays, incomplete labels
and identity transitions. Other Hind layouts remain unverified live.

### Raven

The `raven` capture verifies 116 complete bars with the shared 128-pixel,
seven-pixel boss frame at `(16,28)`. A distinct 32x7 label background
selects the `raven` identity; completion requires all five exact white
RAVEN glyphs at X=44,38,32,26,20. Existing boss palette bounds, fill bounds
and the single bounded red damage-overlay rule remain unchanged.

The capture contains 13 full-health bars and 103 bars with a 112-pixel
fill, including 16 shrinking red damage overlays. Full and reduced
right endpoint colors are `0x7FDF1F` and `0x83D11D`. Replay recognizes
all 116 Raven and 116 Snake LIFE groups, proving recovery of 8,448
previously untagged Raven vertices immediately before corrected radar
groups.

Shared synthetic boss tests cover every fill width, both framebuffer
origins, all supported drawing heights, captured colors and palette
bounds, mutated packet fields, damage overlap, invalid/duplicate overlays,
incomplete labels and identity transitions. Other Raven layouts remain
unverified live.

### MG-REX

The `mg-rex` capture verifies 61 complete seven-pixel bars at `(16,28)`
with a distinct 187-pixel frame. Every captured fill is 188 pixels,
extending one pixel past the right border, with matching right endpoint
colors `0x81DE1E`. Only this exact REX frame permits the one-pixel
overhang among the boss bars; larger overhangs and other frame widths
reject. Existing standard-boss palette bounds and exact left endpoint
colors remain required.

The label uses a 38x7 background and six exact white MG-REX glyphs at
X=50,44,38,32,26,20, including the hyphen. Complete frame/fill/label
recognition selects the `mg_rex` capture identity. Replay recognizes all
61 REX and 61 Snake LIFE groups, proving recovery of 4,758 previously
untagged vertices immediately before corrected radar groups.

Synthetic tests cover every fill from 0 through 188, both origins,
all supported drawing heights, captured color and palette bounds,
changed frame/fill/label fields, negative fill endpoints, excessive
overhangs and incomplete labels. The existing bounded single red
damage-overlay rule applies; overlays extending outside the frame reject.
Reduced-health and damage states are synthetic coverage only. Other
REX phases and layouts remain unverified live.

The `mg-rex-appearance` capture verifies the short slide-in animation:
eight complete bars at Y=-36,-28,-20,-12,-4,4,12,20, followed by 55
settled bars at Y=28. Frame width, fill overhang, palette and the full
label are unchanged. REX recognition now accepts those discrete
eight-pixel slide positions, bounded to -36..28; it preserves the native
Y coordinates and does not move or rescale the animation vertically.
Other boss bars retain their existing position limits.

Replay recognizes all 63 REX bars and verifies recovery of 624
previously untagged vertices across all eight slide frames, including
offscreen frames. All 55 previously corrected settled REX bars and all
62 captured Snake LIFE groups remain recognized. Synthetic tests cover
every slide position at both framebuffer origins and every supported
drawing height, with empty/partial/full/overhanging fills, bounded damage
overlays, changed per-packet Y coordinates, and out-of-range or off-step
starting positions. Damage and reduced-health slide states remain
synthetic coverage only.

### Liquid

The `liquid` capture uses a 96-pixel-wide, seven-pixel frame at `(16,28)`.
Its initial frame fits Meryl's geometry; the exact boss-gradient left color
`0x9F6F10` disambiguates it without changing Meryl's existing flat-green bars.
Liquid uses the standard boss palette bounds, a 34x7 label background and six
exact white LIQUID glyphs at X=46,43,36,30,27,20. Complete frame/fill/label
recognition selects the `liquid` capture identity. The shared transform corrects
the entire group, including its frame, gradient, label and bounded damage strip.
Fill remains bounded to the frame, with no REX-style overhang.

Replay recognizes all 90 Liquid bars and preserves all 90 Snake LIFE groups
and 90 Warning panels. There are 39 full-width fills and 51 fills of 95 pixels;
the captured endpoint colors are `0x87C31B` and `0x88C21B`. Two bars include the
single red damage strip. Synthetic boss tests cover every fill from 0 through
96, both origins, all three drawing heights, palette limits, changed packet
fields, incomplete labels, excessive fills and invalid/duplicate damage strips.

This HD-height-1440 fixture has no submission-mapped native spans and no recorded
GPU upload, so replay proves recognition rather than GPU recovery or SD density.
The fixture check explicitly reports that limitation. Shared SD WARP tests still
pass with no debug-layer corruption/errors. Live Liquid appearance, low-health
states and other Liquid layouts remain unverified.

### Captivity TIME Bar

The `time` capture verifies 118 six-pixel-high bars at `(16,28)`.
TIME uses oxygen's blue palette, but its frame width
varies from 95 through 115 pixels in this capture, with a 24x7 label
background and four exact white TIME glyphs. Complete frame/fill/label
validation selects the `time` identity; a full-width short blue frame
remains oxygen until the distinct label background disambiguates it.

TIME alone permits a fill extending one pixel past the frame, bounded
to the native 320-pixel canvas. Four first-round frames exhibit this rounding
difference; larger overhangs reject. Frame widths remain bounded to
1..303, keeping the one-pixel right border inside the canvas; the fill
may extend to X=320. TIME stays at Y=28, and damage tiles are unsupported.
Synthetic coverage tests every frame width with empty/partial/full
fills and the one-pixel overhang, both origins, all supported drawing
heights, mutated packet fields, incomplete labels, damage rejection
and overflowing fills.

The `time-second` capture verifies a larger 130-pixel frame throughout
109 bars, with fills decreasing from 130 to 82 pixels. Colors also
depend on the round's timer range, rather than oxygen's exact 128-pixel
fill-width formula: full fill uses `0xFE7E1F`, and 82 pixels uses
`0xE7671F`. TIME therefore requires matching right endpoints within
R=31, G=63..127, B=192..255, with both left endpoints exactly `0xC03F1F`.
Oxygen retains its exact formula, frame and label checks. Ambiguous
128-pixel blue frames must finish with the corresponding complete label;
palette-only TIME candidates cannot complete as oxygen.

Replay recognizes all 118 TIME and 118 Snake LIFE bars, proving
recovery of 7,788 previously untagged TIME vertices immediately before
the corrected LIFE groups. Warning colors, slide animations and
regional labels remain unverified. Second-round replay recognizes all
109 TIME and 109 Snake LIFE bars, recovering 7,194 untagged TIME vertices.
Synthetic tests cover all frame widths through the canvas bound, palette extrema,
both captured rounds' colors and rejection of changed/mismatched or
out-of-range endpoints, including the ambiguous 128-pixel frame.

The `time-third` capture verifies 112 bars with a 140-pixel frame and
fills from 140 down to 105 pixels, retaining the same palette and exact
TIME label. Replay recognizes all 112 TIME and 112 Snake LIFE groups,
recovering 7,392 previously untagged vertices. TIME no longer inherits
a round-specific ceiling: complete frame/fill/label recognition is
bounded by the native canvas instead. Other status bars retain their
existing width limits. Widths beyond the live-verified 140 pixels,
including potential later rounds, are synthetic coverage only.

Tests verify the exact maximum frame and fill positions, reject a
frame extending outside the canvas, larger-than-one-pixel overhangs
and fills ending left of X=16, using valid palette colors so geometry
rejection is not masked by color rejection.

## Bottom Panel Trial

Enable `[Internal Resolution] WidescreenHUD = true` and restart standalone x64 MGS1
with internal widescreen enabled. The LIFE and radar corrections are enabled
by the same option. The existing cigarette/weapon capture contains four complete left
panels and four complete right panels on alternating framebuffer origins,
with 136 panel primitives in total.

The classifier requires the five captured background/border tiles at left
X=12 or right X=256, followed by bounded sprites using the captured font/icon
CLUTs, at least one icon, and either the closing texture-page command or the
exact full-screen draw-area restore when LIFE is hidden. Native X is scaled
about the left or right screen edge only after that command returns.
All collected backgrounds, icons, labels, ammo counts and ammo bars move
together. The shared full-screen clip and all non-X vertex fields remain
unchanged. Incomplete or mismatched groups are discarded without mutation.

Tests cover both origins and anchors, variable text lengths, missing icons,
out-of-bounds sprites, foreign textures, invalid drawing states and atomic
transform failure. The card-equipped capture with LIFE hidden completes four
left and four right groups containing 152 primitives. Both completion paths
are tested; mismatched draw-area restores still reject the group.
Live SD/HD and PGXP on/off confirmation is pending. Verify
both panels in the supplied cigarette/weapon scene, including weapon ammo
and item text, and that LIFE, radar and world geometry remain correct.
The captured expanded left item menu is also supported: five frames contain
30 complete entries with 370 primitives. Entries use the same five-tile frame
at `(12,128)`, `(12,172)` and bottom-row X positions 12/68/124/180 at Y=216.
The captured menu icon CLUTs and blue selection background are recognized.
An iconless entry, selected or unselected, must satisfy the shared menu-font
and optional numeric/status layout described under Icon-Optional Menu Cards.
The exact NO ITEM label is retained only to resolve its special crossing
ownership, not as an exception to an icon requirement.
Every entry scales about the left screen edge, including inter-entry spacing;
vertical spacing is unchanged. Tests cover these positions, both framebuffer
origins, icon variants, selected entries and iconless-label rejection.

When the selected item has a description, its group closes at the exact
captured description-background packet `(76,104)` with size `210x80`, before
the description geometry is collected. The overlap regression capture
contains four frames and 24 complete entries with 296 primitives. Tests also
reject a mismatched description boundary. The description and its separate
LIFE bar are not transformed by this correction.

The captured item shuffle also uses intermediate positions between the fixed
slots. These are accepted along the bottom lane X=12..236 at Y=216 and the
left column X=12 at Y=128..216, while retaining the complete frame and sprite
checks. Replay matches all 24 entries and 296 primitives across four frames.
Tests cover every coordinate in both lanes at both framebuffer origins and
reject coordinates outside them. Horizontal motion uses the same left-edge
scale as the entries; vertical motion remains unchanged.

The user confirmed the left-menu shuffle works. The expanded weapon menu
uses the mirrored column X=256 at Y=128..216 and bottom lane X=32..256 at
Y=216. Its icon palettes, blue selected entry and description boundary at
`(34,104)` are recognized. The supplied capture contains four frames with
12 entries and 172 primitives, all resolved to the right screen edge.

Horizontal positions alone do not identify a menu's side: X=200 can be a
left or right entry. The classifier establishes the anchor from a valid
column or selected entry. Earlier ambiguous entries are collected without
mutation and committed with the next complete entry once the anchor is known.
Malformed packets, buffer changes or unresolved groups discard the candidate.
Tests cover deferred anchor resolution, mirrored movement, both framebuffer
origins, description boundaries and reset before another menu frame.

The user confirmed the right-menu fix works. Other icon CLUTs,
animation positions outside these lanes and description panels remain
unsupported or uncertified; unmatched groups remain unchanged.

The classifier requires the exact normal or supported status background packet and draw state,
allowed interior packets, the captured six-word environment restore, and all
four border tiles in order. Native vertex ranges and the interior clip records
are collected, but not modified until the final border packet returns from
`WriteGP0`. A mismatch discards the candidate without changing its geometry.
The synchronous dispatch scope prevents later appends inheriting HUD state.

The native tail signature is at RVA `0x102487`, downstream of the dither
entry hook and final packet coordinate selection. The collector records ranges
in the existing vertex buffer. Once complete, X coordinates and native clip
boundaries are corrected together. Other vertex fields and commands remain
unchanged. This is packet-sequence recognition, not proven guest provenance.

## Capture

1. Enable `HUDCapture = true` under `[Tracing]` in the installed configuration.
2. Start gameplay with the radar visible and press F11.
3. Wait for the log to report that `MGSM2Fix-hud.json` was saved beside the
   game executable. Capture stops after 1,048,576 GP0 command words. Image-transfer
   payloads and non-command GPU states are excluded.
4. Disable the option after collecting the trace. Restart to take another
   capture; the same output file is overwritten.

The tracing window and its diagnostic record limits are 32 times the
original capacity (four times the previous extended window). For short menu animations, press F11 before starting the
movement, rather than trying to trigger capture during the stretched frame.
The longer window still starts at F11; it does not include earlier frames.
Capture duration depends on the scene's command volume.

For the LIFE/O2 slide-out after surfacing, press F11 when O2 first reaches full,
while both meters are still stationary. The previous window captured only
46 stationary meter pairs in this scene; the new capacity allows roughly
four times that duration at the same command volume. It is not a fixed
frame or time guarantee.

Saving is synchronous and may pause the game longer with the larger file. The capture is bounded
by words, not frames, and may end partway through a command. It does not
automatically save a shorter capture when the game exits.

Collect separate traces for standalone PGXP on/off. Include a
screenshot of the radar state, selected guest version/region, resolution,
widescreen setting, and whether it is normal, alert, evasion, or jammed.

## Format

New captures use schema 9: the top-level SD-quality flag is named `sd_quality`
instead of schema 8's `sd_quality_prototype`. The remaining capture fields and
their meaning are unchanged; archived schema-8 fixtures retain their original
metadata.

Schema 4 records each input word before the original `WriteGP0` executes
and retains all schema 1, 2 and 3 word fields:

- GPU instance address, FIFO position, and preceding words already in its FIFO.
- Draw-area bounds and drawing offset, before this word changes them.
- Display-area, display-range, and GPU status values.
- Sampled guest PC, return address, and accelerator ID when available.
- Machine screen size, horizontal/vertical scale factors, and screen mode.
- Standalone scene render/display origins and sizes.

### Raster Measurements

With `HUDCapture` enabled at startup, standalone x64 loads a capture-only
D3D11 module. It hooks device creation, deferred-context creation and the
first immediate/deferred contexts' `Draw`/`DrawIndexed` entry points without
initializing the optional overlay or replacing shaders/resources.
Those contexts also hook `Map`/`Unmap` for submission-scoped vertex binding.
`RendererLevel` need not be enabled. Startup logs report generic `[D3D11]`
device/context hooks, including upload/resource interception. Earlier schema 3 builds left DX11 loading guarded
to Win32, so their x64 captures contained no draw records; those captures
cannot establish actual raster target dimensions.

Standalone x64 captures also contain up to 65,536 `draws` and 8,192 `groups`.
`dropped_draws` and `dropped_groups` report records omitted at those limits.
Words, draw calls and validated corrected HUD groups share increasing
`sequence` values; `gp0_words_seen` records the word count at observation.
Groups are recorded only when the corresponding correction is enabled and
its completed transform succeeds. Rendering and classifier behavior are
unchanged by this instrumentation.

Immediate- and deferred-context `Draw` and `DrawIndexed` records contain target slot 0's
texture and actual RTV mip dimensions, viewport and scissor arrays, scissor
enable state, topology, vertex slot 0's resource/size/stride/offset, vertex
constant-buffer slot 0 identity and pixel-sampler slot 0 filtering. Indexed
records also include index-buffer identity/format/offset and the base vertex.
Older captures explicitly marked deferred records `state_available = false`
and omitted their pipeline state. Current snapshots query both context types;
deferred records describe command recording, not command-list execution.
Other draw entry points are not instrumented.

Groups contain native scene/buffer/data identities, current buffer length,
render origin, anchor, scale, vertex ranges `[start,count,offset]` and original
clip metadata `[start,left,width]`. Pointer values are diagnostic observations,
not durable identities or buffer generations. Temporal proximity does not
prove which D3D draw contains HUD vertices, especially in mixed batches.
`draw_mapping` explicitly marks that correspondence as unproven.

Schema 4 adds an exact submission/copy bridge when HUD capture and at least
one correction are enabled. The verified HAL submission at RVA `0x10A2D0`
receives the native vertex buffer as argument-descriptor slot 4. The native
copy call at RVA `0x10ABDE` copies `20 * vertexCount` bytes from its data
into renderer memory. The command executor at RVA `0xFDC40` runs the queued
draws later; all three sites are located by unique signatures.
The collector queues completed ranges; submission consumes matching ranges
and binds them to a new generation. A copy destination is associated with a
D3D vertex resource only when an actual `Map` observation matches it, and
draw association waits for that resource's `Unmap` to return. The binding
is handed to the exact renderer command-buffer owner, not kept active merely
because a later draw resembles HUD. The pending queue is capped at 64 entries
and retains a reference to any matched GPU resource until execution consumes
the entry. Command-storage/length changes and intervening resource remaps
discard the candidate.

Up to 8,192 `uploads` describe native copies; `dropped_uploads` reports
omitted records. Copies without a matching D3D `Map` explicitly set
`mapped_resource_verified = false` and leave resource/context null. Their
CPU destination is not treated as a GPU buffer. Non-indexed draws on the
same execution scope, context, resource and submission
generation with a 20-byte stride and a valid uploaded interval receive
`submission_generation` and ordered `native_spans`. Each span has native
`start`, `count` and a `group` referring to `groups[].mapping_group`, or null
for unclassified geometry. Spans describe a partition of the original draw;
the bridge does not actually split, duplicate or modify draws. Invalid or
overlapping tags, unmatched uploads, remaps, nested submission and return
from command execution invalidate the applicable active binding. Recursive
execution of the same command owner retains its scope; repeated pending
submissions for one owner are rejected as ambiguous. Indexed draws remain
unmapped because their index contents are not tracked.

Pending native ranges still require live confirmation of buffer-reset and
submission lifetime behavior. No higher-density rendering consumes this
metadata yet. The mapping tests cover stale generation/address reuse, exact
upload intervals, overlaps and ordered mixed draws. A fresh standalone SD
trace can verify that `uploads` and HUD-tagged `native_spans` appear before
implementing renderer changes; an empty mapping is not proof of absent HUD.

### SD staging upload bridge (schema 5)

The latest SD capture has 402 draws, 16 corrected HUD groups and four native
copies, but no mapped draws. All four copy destinations are unverified by
`Map`. IDA confirms that this is expected: submission copies vertices into
CPU staging memory, and command execution uploads that memory into the
vertex buffer using `UpdateSubresource` at RVA `0xFE290`, immediately before
binding the buffer and drawing. Treating the CPU copy as a D3D map misses
this path entirely.

Schema 5 also hooks immediate and deferred `UpdateSubresource`. A native
copy records its exact staging interval within the submission generation.
Only an upload sourced from that interval can establish a GPU association.
Whole-buffer uploads may include unused capacity; only the known copied
vertex prefix is tagged. Boxed uploads track their destination byte offset.
Draws must still match the context, GPU resource, stride and valid uploaded
interval, and overlapping updates/remaps invalidate the previous association.
Native copy records use `upload_kind = "native_copy"` and
`staging_destination`; verified GPU uploads use
`upload_kind = "UpdateSubresource"`, `gpu_resource_verified = true`,
`native_start`, `native_count` and `buffer_byte_offset`.
The original Map/Unmap bridge is retained.

Submission and execution receive different object types. Submission's
argument-descriptor slot 0 points directly to the native command storage,
with command data at `0x18` and word count at `0x24`. The executor receives
a separate stack context, whose storage pointer is at `0x08`. Its caller
constructs this context at RVA `0xFADB6` before calling the executor at
`0xFADFD`. The queue is keyed by the native storage, not the stack context.
Validation checks storage identity, command data and word count. Recursive
execution of the same context keeps the association.

The first schema-5 build incorrectly interpreted submission's storage as
that execution context, causing an access violation on capture (then bound to F8) by dereferencing a
numeric storage field. This layout mix-up is corrected without speculative
pointer-validity checks. A regression uses `0x100000000` in that field,
distinct submission/execution addresses, and changed storage/data/count.

The tests exercise staging generations, partial native copies, full-capacity
uploads, boxed destination offsets, mixed draws, invalid intervals and
overflow. WARP tests perform actual full and boxed uploads and read back
the results without changing pipeline state.

This repairs capture mapping, not SD detail loss. The latest trace still
uses a 320x256 native viewport. The chosen quality target is to preserve
the world's original SD pixels and improve only the HUD. A new live schema-5
capture must establish `native_spans` before implementing that in-order,
destination-aware higher-density path. A full-scene resolution increase or
late transparent HUD overlay is not a substitute.

### Live bridge diagnostics (schema 6)

The first successful schema-5 SD capture contains 393 draws, 16 HUD groups
and four native copies, with no dropped records, but still no verified GPU
uploads or `native_spans`. The absence of success-only upload records does
not identify whether queue validation or staging-source matching failed.
The bridge is therefore not yet live-verified.

Schema 6 adds `mapping_events` (now capped at 8,192, with
`dropped_mapping_events`) for submission and execution. Submission events
report the queue decision, generation, native storage, command data and
word count. Execution events report both expected and actual data/count,
the native storage, stack context, start word, active binding and explicit
status. This distinguishes missing/ambiguous queues, changed commands and
nested execution without weakening validation.

Vertex-buffer `UpdateSubresource` attempts are now captured even without an
active submission or matching staging interval. They report `mapping_status`,
`binding_active`, the source, resource, context, buffer size and upload
interval. Unverified attempts keep `gpu_resource_verified = false` and null
native start/count. Draws additionally record `binding_active`,
`upload_ready`, `execution_context` and, when active, `mapping_generation`.
These diagnostics leave the original upload and rendering behavior unchanged.

### Renderer staging-copy chain (schema 7)

The schema-6 SD trace establishes that all four native submissions match
their command executions: storage, command data and word counts agree.
There are 288 native-format draws inside active bindings, but all four
vertex uploads fail with `unmatched_staging_source`. Each native copy writes
94,080 bytes (4,704 vertices) to one CPU address, whereas the GPU upload reads
400,000 bytes from a different address.

The executor's command 6 performs the missing CPU-to-CPU resource copy at
RVA `0xFDE0E`. Its source/destination are resource memory plus the recorded
offsets, with the byte count from the command. A unique signature locates
the call with destination in RCX, source in RDX and bytes in R8.
Schema 7 hooks that call to carry the exact known vertex interval through
the copy. Full-capacity copies retain only the known vertex prefix;
partial copies retain their corresponding native start/count. Unrelated
copies do not acquire tags, and untracked overwrites of the current staging
interval invalidate it. The original copy operation is unchanged.

`uploads` now also contains `upload_kind = "staging_copy"` with source,
destination, bytes, generation, matching status and native interval.
The expected chain is native copy -> matched staging copy -> verified
`UpdateSubresource` -> HUD-tagged `native_spans`. Existing queue validation
and failure diagnostics remain enabled.

Tests cover copy chains, stale generations, partial intervals, unused
capacity, foreign overwrites and address overflow. WARP uploads and reads
back data after two real CPU buffers. The captured-address replay model
checks every tagged HUD vertex against the observed native draw intervals;
it is a regression model, not confirmation that the live copy hook fired.
The subsequent schema-7 live trace verifies all four copy chains: 288 native
draws are mapped, including 24 HUD-containing draws, with no dropped mapping
records. Its eight groups are four complete radar/right-panel pairs.
LIFE and the left panel are absent or unclassified in this trace.
SD detail loss remains unchanged by the mapping bridge itself.

For the detail-loss investigation, keep the working corrections enabled and
capture the same HUD scene separately in SD and HD. Include screenshots,
internal resolution, output resolution and PGXP setting. The measurements
can establish actual raster density before choosing a higher-resolution or
renderer-stage correction; they do not themselves fix compressed detail.

The updated SD/HD traces establish different native raster densities despite
identical configured internal height (1440) and HUD correction scale (0.75):

- SD: 288 non-indexed triangle-list draws with 20-byte vertices into a
   3072x2048 texture, but using a 320x256 viewport. There is also a 320x256
   presentation intermediate. The capture contains 369 total draws and four
   complete radar/right-panel pairs.
- HD: 201 corresponding native-format draws into a 3072x2048 texture using
   an 1800x1440 viewport. The capture contains 264 total draws and three
   complete radar/right-panel pairs.
- Both native-format paths use point filtering. Neither capture drops draw
   records. These observations identify the native raster path, not exact
   HUD-to-D3D draw correspondence, now verified by the schema-7 bridge above.

At SD density, horizontal correction reduces a one-native-pixel feature to
0.75 raster pixels; coverage and glyph sampling can be lost before the image
is enlarged. At HD density, that width is approximately 4.22 raster pixels.
The live screenshots show the same SD/HD detail difference. A large backing
texture or configured output height therefore does not imply sufficient
HUD raster density. Changing fixed-point coordinates to floating point alone
would not recover samples discarded by the SD raster pass.

No rendering-quality fix is applied by capture. Raising shared scene density
is the smallest comparison path, but also changes world rendering. Preserving
the SD world while improving only HUD requires exact native-range mapping
and an in-order high-density path that preserves destination-dependent PSX
blending; a transparent overlay added after the scene is not equivalent.

### HUD-only SD density trial (schema 8)

Enable `[Internal Resolution] WidescreenHUD = true` in standalone x64 MGS1
with internal widescreen enabled, then restart; the radar/LIFE/panel
corrections are enabled with it. Capture is optional; runtime HUD tags remain available before
F11 and after capture completes. This SD-density renderer remains standalone-only.

The renderer copies the native 320x240 (NTSC) or 320x256 (PAL) world prefix
and replicates every pixel exactly into a 1280x960 or 1280x1024 RGBA target.
It replays classified HUD geometry
with the game's shaders, textures and blend state, scaling the viewport and
scissor by four. Seeding with opaque world pixels preserves destination-dependent
blending; this is not a transparent overlay. The original native draws still
execute, preserving emulator-owned resources and the unchanged fallback path.

The game's archived four-vertex scene-resolve quad is replayed into a
a four-times-density BGRA equivalent of its 320x240 or 320x256 intermediate, with UVs adjusted for
the smaller texture extent. Subsequent presentation draws sample that
higher-density equivalent instead of the original SD intermediate.

The trial accepts verified, triangle-aligned runs on an immediate or deferred
context with a 320x240 or 320x256 viewport, one RGBA8 target and no depth view. It requires
the captured 16-byte-vertex triangle-strip resolve path, bounded source UVs,
one BGRA8 target and blending disabled. Unmapped draws after
the HUD, unsupported replay/resolve states and resource overwrites discard the
reconstruction and retain original rendering. Fallback reasons are logged.
HD rendering is unchanged. Unrecognized HUD remains at SD quality.

#### Interleaved Native World and Effects

The `gunner-sd-death` capture exposed the limitation of requiring a HUD-only
suffix. Both health bars are recognized in all 63 captured fight frames, but
a full-screen reverse-subtractive fade and death-animation geometry follow
them. The suffix guard discarded those reconstructions. This is genuine
world/effect geometry, not another missing subtitle signature.

The renderer now partitions each verified draw into contiguous world/HUD runs,
merging collector fragments before requiring triangle-aligned boundaries.
World before the first HUD still executes only at native resolution. Classified
HUD replays at four-times density. World after HUD uses native-resolution
fragment compositing, without acquiring HUD tags or changing guest geometry:

- The original shader, viewport, scissor and rasterizer produce fragments into
  a native-size floating-point scratch target with blending disabled.
  Stencil records actual pixel coverage, including shader discard and
  zero-alpha fragments; alpha is not used as a coverage mask.
- Each covered native pixel expands to an exact 4x4 block. A geometry shader
  bounds the composition work to each triangle's conservative screen rectangle,
  rather than rerasterizing its edges at high resolution.
- Composition applies the original blend equation, factors, sample mask and
  color write mask to the reconstructed destination. Blended triangles remain
  separate and in order, preserving overlaps, subtraction and saturation.
  Opaque draws can share one scratch pass because their final writes are
  destination-independent.
- The native target still receives every original run exactly once, in order.
  Scratch passes restore pipeline/resource bindings and never replace the
  native framebuffer. Later HUD runs can render sharply over later world runs.

This removes the need to identify every subtitle, fade or death-screen primitive
just to retain an already-recognized HUD. Recognition is still required to
correct a HUD element's placement/width or give that element higher density.
Unverified uploads, triangle-splitting boundaries, geometry/tessellation shaders,
dual-source blending, depth-bound native targets and unsupported resolves still
fall back explicitly; the compositor does not guess ownership or rasterization.

The Gunner fixture checks all 6,170 mapped draws across 177 submissions, including
662 late-world runs (40,410 vertices) in the 63 affected health-bar frames.
All 531 existing radar/bar/panel groups remain classified. WARP/debug-layer tests
at 240 and 256 lines check 28 overlapping/clipped/discard/blend combinations per
height against native coverage and per-pixel expected colors, including zero-alpha
writes, write masks, alpha blending and reverse subtraction. Uncovered sharp HUD
pixels, the entire original native target and pipeline state must remain exact.
An additional HUD replay after the native effect checks HUD/world/HUD ordering.
These are local GPU and captured-mapping checks, not a live Gunner rendering or
performance confirmation. The extra passes for blended triangles need a live
performance check, especially for effect-heavy scenes.

After installation, the user reported the general compositor is much improved.
The subsequent LIFE-growth capture exposed a separate bounded recognition
failure described above, not another mixed-resolution ordering rejection.

Schema 8 adds shader/resource identities, `sd_quality_prototype`,
`sd_density_active`, `sd_density_resolved`, and `sd_density` mapping events.
A successful live frame should contain `native_begin`, `native_replay`,
`resolve`, then `presentation` or `indexed_presentation`.
Interleaved native world/effects additionally emit `native_world_replay`.
The resolve event also records the quad endpoints; rejection events and the
log distinguish missing quad data from unsupported rendering state.

The first live schema-8 trial produced four `native_begin` and 24
`native_replay` events, but no resolve or presentation. The native RGBA
targets alternate, and each resolve samples the *previous* native target,
not the one just rendered. The initial single-scene reconstruction therefore
never matched the sampled source and made no visible improvement.
Reconstruction is now retained per native texture in a bounded three-scene
cache, independently of submission lifetime. Starting another submission
does not discard the previous scene. Texture writes invalidate only their
owner, while allocated shaders/targets are reused on the next frame.
Resolved intermediate ownership is likewise resource-specific; full,
same-sized BGRA copies can carry it to a delayed presentation texture
(`presentation_copy`) on either context type. Partial copies and unrelated
overwrites do not acquire reconstruction. Repeated resolve of an unchanged
scene preserves its copied presentation aliases.

WARP readback checks all 1,310,720 seeded pixels against exact SD replication,
then verifies a 2.2-SD-pixel-wide, three-texel glyph recovers 48 green pixels
at 4x versus zero at SD density, without changing pixels outside the HUD.
The sample avoids an exact point-filter texel boundary. Tests also check
destination blending within one UNORM step, BGRA resolve, pipeline restoration
(including blend factors, sample mask, depth/stencil, rasterizer and sampler),
and unsupported UV/target rejection.
An alternating-target regression additionally renders the next scene before
resolving the previous one, checks the previous scene's exact BGRA pixels,
and verifies submission lifetime, copied intermediate ownership, selective
write invalidation and allocation reuse.

The next live trace matches the previous native scene but rejects all four
resolves. Its archived quad is centered at `(-160,-128)..(160,128)` with
UVs `0..(320/3072,256/2048)`, which are valid for the preserved source region.
Resolve rejection now reports the exact failing guard in the event's
`reason` and the log, including blend factors/write mask or texture dimensions,
mip/array/sample counts. No state guard has been relaxed on this evidence.
A WARP regression verifies centered resolve geometry and explicit rejection
reasons without modifying the original pipeline.

The exact live rejection is an attached depth view during resolve, not
invalid quad geometry. Native HUD replay still requires no depth view.
Scene resolve now permits an attached depth view only with stencil disabled
and depth either disabled or using `ALWAYS`. The high-density color-only
resolve cannot discard fragments under these states; it leaves the original
depth surface untouched, and the original draw still performs its normal
depth writes. Other depth comparisons, default depth state with an attached
view, and enabled stencil remain unsupported. WARP checks identical resolved
color, unchanged depth/stencil pixels, binding restoration and rejection of
`LESS`/default depth and stencil testing. Capture snapshots now include
depth/stencil and blend descriptors so a later guard can be diagnosed
without another diagnostic-only build.

The user subsequently confirmed that the normal ammo display improves with
SD density enabled. Opening the captured right weapon menu exposes a separate
failure: its menu entries replay, but the description background/tab,
description LIFE bar, WEAPON heading and description-text texture follow
them without HUD tags. The trace has five frames, ten committed panel groups
(fifteen recognized entries), and 132 unclassified suffix vertices per frame.
The then-current unclassified-after-HUD guard discarded each reconstruction.

With SD quality enabled, a quality-only description classifier now starts
only at the exact right selected-entry description boundary. It requires the
captured pair of background/tab pairs, texture-page state, complete shifted
32-pixel LIFE sequence, six exact WEAPON glyphs, the bounded 200x80 description
texture, and all three full-screen drawing-state restore commands.
Only a complete group receives `kind = "menu_description"` tags. Its native
coordinates are unchanged (`scale = 1`); the existing menu entry corrections
are unchanged, too. This keeps destination-dependent ordering intact without
replaying arbitrary world or unknown menu geometry.

Tests check both framebuffer origins, LIFE fill/damage variants, unarmed
and malformed sequences, incomplete groups, and exact coverage of all 660
formerly unclassified vertices in the supplied five-frame trace. Other
description layouts and palettes remain uncertified.
The later mixed-resolution compositor retains unclassified draws at native
density instead of discarding a verified reconstruction solely for their order.

The user confirmed the right-menu correction. The subsequent left-menu trace
shows the same description sequence at X=76 instead of X=34, with a 32-pixel
tab, shifted LIFE bar and five ITEMS heading glyphs. The shared classifier now
uses the completed panel's verified anchor to select these exact left/right
layouts; the opposite side's boundary and heading are not interchangeable.
The description and LIFE coordinates remain unchanged. Replay checks all
504 missing vertices (84 primitives) across four left-menu frames, alongside
the previous right-menu trace. Synthetic tests cover both sides, both
framebuffer origins, LIFE fill/damage variants and invalid anchors. Left-menu
visual confirmation is pending.

The user confirmed both description menus, then reported a brief SD fallback
while opening the left menu with a weapon equipped on the right. The capture
contains three frames in which all six left-menu entries are tagged, followed
by complete untagged equipped right panels at X=272, 288 and 304 (96 vertices per frame).
This is an outward panel animation, beyond the previous X<=256 limit.

Bottom-row equipped panels can now depart within X=-51..11 on the left or
X=257..320 on the right. These bounds cover the 51-pixel panel until it leaves
the 320-pixel viewport. The complete five-tile frame, bounded sprites, exact
restore and a side-specific equipped-icon CLUT are still required: `0x783C`
on the left and `0x787C` on the right. A label alone cannot establish an
equipped departure; menu crossings require verified opposite-menu ownership
(or the special pending NO ITEM rule described above). Interior menu anchor
resolution is unchanged. Coordinates use the same side-anchored correction
as the stationary panel; clipping remains unchanged.

Tests cover every integer position in both departing ranges at both
framebuffer origins, wrong-side/menu/missing icons, rejection beyond the
bounds, and preservation of non-X vertex fields. Captured replay covers all
288 previously untagged vertices across the three right-panel frames.

The user confirmed the slide-out correction, then reported flickering with
the mosaic blur visible. The capture shows three rotating 3072x2048 native
RGBA textures, not the normal two: one receives world rendering, another
receives the classified HUD, and the previous HUD texture is resolved.
The old two-entry cache could evict that previous texture, producing resolve
and presentation events on alternating frames despite complete HUD mapping.
The cache now retains all three texture-owned reconstructions. Original
mosaic/world rendering is unchanged; resource writes still invalidate only
the affected texture. WARP tests simulate six rotations with distinct world,
current-HUD and previous-HUD targets, require a successful previous-scene
resolve on every frame, compare all resolved pixels, and verify target
allocation reuse. The user confirmed that this fixes the mosaic flicker.

A subsequent right-menu opening capture exposed stale panel anchor state.
The left equipped panel departs first; a right-menu entry at X=228 or X=242
then inherited its left anchor, moving 80 guest pixels too far left until a
right column entry at X=256 supplied the correct anchor. Each new panel now
starts with its own verified side anchor, or an unresolved anchor for
ambiguous horizontal entries. The existing pending-range mechanism retains
those entries until a fixed-side panel resolves their anchor. Captured replay
checks all four affected panels (264 vertices), their right-anchor transform,
and all 17 panel sequences. Synthetic tests seed both stale anchors before
starting either captured sliding position. The user confirmed the right-menu
opening correction.

The next left-menu rotation capture showed that clearing every entry's
anchor was too aggressive: horizontal entries can follow the fixed-side
column, with no later column entry to resolve their pending ranges. The
classifier now retains a separate menu anchor only from completed menu
entries (menu icon palettes or the verified NONE label). Equipped/departing
panels do not supply that scope, and invalid packets/draw-state restoration
clear it. This preserves trailing menu entries without reintroducing the
opposite equipped-panel anchor leak.

The capture also has complete column entries at Y=107 and Y=114, above
the former Y=128 cutoff. The column range now covers Y=84..216, including
the full 44-pixel rotation interval above the original first row. Complete
frame geometry and bounded, known-palette sprites are still required.
Captured replay verifies all 24 panels and 1,776 contiguous HUD vertices
over four frames, including 1,272 formerly untagged vertices. Synthetic
tests cover both framebuffer origins, the extended column interval on both
sides, scoped trailing entries, equipped-panel scope clearing and draw-state
reset. Left-menu rotation visual confirmation is pending.

A subsequent HD-mode capture/screenshot shows a RATION entry overlapping
its corrected neighbour. Its icon uses CLUT `0x787D`, absent from the menu
palette allowlist, so the complete X=68 panel was left at its original width
and position. This verified menu palette is now accepted with the same full
frame and sprite bounds as the other menu icons; it remains rejected for
departing equipped panels. Captured replay covers all seven affected panels
(630 formerly untagged vertices), all 49 menu panels and seven description
sequences. A transform regression checks that the RATION and adjacent CIGS
panel bounds do not overlap after correction. The shared recognition change
applies to HD and SD modes. Visual confirmation is pending.

The user subsequently reported that rendering is essentially flawless,
then requested correction of the stretched menu LIFE bar. The verified
description sequence already identifies its complete 32-pixel LIFE bar,
but originally tagged it for density replay without correcting its width.
With `WidescreenHUD` enabled, only that sequence's LIFE vertex ranges
now receive the normal X-scale correction, anchored at their original menu
left edge (X=76 for ITEMS, X=34 for WEAPON). The user chose to preserve this
menu-specific position. Bar borders, fill, optional damage and LIFE lettering
shrink together; Y, colors, UVs and all non-LIFE description geometry remain
unchanged. Mutation waits until the entire description sequence is verified.
The correction is enabled together with SD quality and panel correction;
panel recognition supplies the validated description boundary.
Disabling `WidescreenHUD` retains the original description geometry.

Captured replay identifies 396 LIFE vertices across six complete descriptions,
leaving 360 background/tab/heading/description vertices untouched. Synthetic
checks cover both menu positions, both framebuffer origins, empty/half/full
fill, optional damage, rejected incomplete sequences, exact 32-to-24-pixel
width at scale 0.75, unchanged left-edge placement and preserved non-X fields.
Menu LIFE visual confirmation is pending.

These are synthetic GPU tests, not live visual certification. Capture and
compare the same SD scene with the trial on/off; check world pixels, radar
lines, panel text, clipping and transparency. Confirm the event chain above
before attributing improvement to replay. LIFE, both menus, transitions,
PGXP on/off, shader dithering and alternative presentation paths still need
live validation. Do not treat this as a completed general SD HUD fix.

The optional WARP snapshot and density checks run with the existing tests:

```powershell
cl /nologo /EHsc /std:c++20 /DHUD_DRAW_TEST /Isrc /Isrc\extern\json\single_include tests\mgs1_hud.cpp /Fe:$env:TEMP\MGSM2Fix-hud-draw-test.exe /Fo:$env:TEMP\MGSM2Fix-hud-draw-test.obj /link d3d11.lib d3dcompiler.lib
if ($LASTEXITCODE -eq 0) { & "$env:TEMP\MGSM2Fix-hud-draw-test.exe" }
```

PC and return address are context samples, not reliable packet provenance:
DMA and accelerated execution can leave them stale. Pointer values are
process-local. No capture field is itself proof that a primitive is HUD.

## Verified Boundaries

Both IDA databases were queried on 2026-10-10. Each installed entry signature
uniquely matches its `WriteGP0` implementation:

- Standalone: RVA `0x1064D0`; GPU in RCX, input word in EDX.
- Flashback: RVA `0xBAB0`; GPU in RCX, input word in EDX.

Both implementations have the same FIFO prefix: state at `0x20`, sixteen
words at `0x2C`, and write position at `0x6C`. Their scene pointers/layouts
differ and are read through the corresponding declarations.

Standalone polygon and rectangle emission converge on `AppendVertices`.
Standalone PGXP uses tagged packet coordinates; rectangle emission also
recognizes tagged coordinates. Raw XY edits must not be assumed PGXP-safe.

The [Integral decompilation's radar source](https://github.com/FoxdieTeam/mgs_reversing/blob/master/source/menu/radar.c)
uses a shared horizontal anchor for the border and draw environment. Its
normal interior is 69 by 52 guest pixels, with changing draw areas during
radar transitions. These are research leads, not a shipping classifier.
The known Integral update/init addresses were not found in either host
binary's static data tables; an existing accelerator-table hook is not yet
established for these routines.

## Next Gate

The first standalone HD capture at 2560 by 1440 contains the normal radar
interior at `(235,16)` through `(303,67)`, drawing offset `(269,42)`,
147 line commands, a background tile, and two dots. Four black border tiles
follow the full-screen draw-state restore; the weapon panel follows those
tiles and must not be included. The screenshot is from the same save and
character position, not necessarily the same rendered frame. Guest context
samples were zero, and the selected region remains unspecified.

The schema-2 capture confirms a 320 by 256 render surface, alternating X
origins 0/320, screen mode 7 and scale factors 4/3. Its replay matches 148
interior primitives and four border tiles, completing one group. Mode 7 uses
the same 3/4 correction as the existing world GTE hook; mode 3 uses the current
machine scale ratio. The right-anchored mapping is `320 + (x - 320) * scale`.
Vertices remain local to the separately stored draw offset, so that offset is
added before mapping and subtracted afterwards. Native clipping is in
render-relative screen coordinates and rounds outwards at both boundaries.

On 2026-10-10 the user confirmed the normal radar looks correct in both SD
and HD modes. Supplied screenshots show the corrected interior and border
aligned, with the weapon panel and open item-menu layout unaffected. This
is visual validation for the supplied save, not certification of every radar
state or region. PGXP on/off coverage was not explicitly identified.

General HUD ownership, alternative radar states and flashback remain outside
this correction's verified scope.

The first-person camera trial exposed intermittent fallback to stretched
radar geometry. The decompiled guest source emits Snake's vision cone as a
semitransparent Gouraud quad (`0x3A`) when `GV_Time % 8 >= 2`, explaining a
camera-dependent packet absent from the original trace. The classifier now
accepts its eight-word packet only after the exact normal background and
inside the normal radar draw state. The complete border sequence is still
required before any mutation. An eight-frame regression checks both render
origins, with and without the cone; live confirmation of this fix is pending.

The active-alert capture uses the same draw state, environment restore and
border sequence. Its background is `620000DE FFE6FFDE 00340045`, followed by
semitransparent lines (`0x42`), tiles (`0x62`) and sprites (`0x66`). Replay
recognizes 28 interior primitives and four border tiles, completing one group
on the framebuffer at X=320. Alert-specific packets are accepted only after
that background; normal-mode restrictions remain unchanged. Counter/text
sprite X coordinates are corrected with their group while UV, color and CLUT
are preserved. The nearby screenshot need not match the exact counter frame.

The evasion capture shares that group boundary and packet types. Its yellow
background is `62006E6E FFE6FFDE 00340045`. Replay recognizes 29 interior
primitives and four border tiles, completing one group at framebuffer X=320.
The green jamming background is `6248A000 FFE6FFDE 00340045`. Its capture
uses the same clip, offset, status primitive types, restore and border sequence.
Replay recognizes 22 interior primitives and four border tiles, completing one
group at framebuffer X=320. All three status backgrounds are covered by
synthetic complete-group tests at X=0 and X=320. Unknown backgrounds remain
unmatched rather than being treated as generic status panels.

### Warning Radar Panel

The Warning capture uses the existing exact red status background and normal
radar clip/offset, but adds semitransparent textured quads (`0x2E`, nine words)
and flat four-point polylines (`0x4E`, six words ending in `55555555`).
Previously either command reset recognition, leaving the entire panel stretched.
Both are now accepted only within an established, non-transition status panel,
with all four vertex coordinates bounded to the captured local radar extent
(X=-34..37, Y=-26..25). Unknown backgrounds, normal radar, changed clipping,
out-of-bounds coordinates and other polyline lengths/terminators remain rejected.
The complete six-command restore and four border tiles are still mandatory.
Texture/color words are preserved, including the blinking label's grayscale fade.

Replay of `MGSM2Fix-hud-warning.json` recognizes all 240 complete panels:
12,240 interior primitives and 960 border tiles, while preserving all 84 LIFE
groups (924 primitives). Each panel includes two textured quads and 42 four-point
polylines. Native disassembly confirms polyline emission only on the terminator,
with each segment reaching the existing collector as 4+1+1 vertices; no collector
count expansion is needed. Synthetic tests cover both origins, all three drawing
heights, label fading, both segment palettes, and malformed/out-of-scope packets.
The existing shared group transform corrects both geometry and scissor bounds.

This fixture was captured at internal height 1440, not PSX-resolution SD.
Its four recorded draws contain no submission-mapped native spans, so it proves
GP0 recognition, not live GPU recovery or SD density. The test explicitly reports
that limitation instead of claiming a successful GPU mapping replay. Shared WARP
SD rendering regressions still run with the debug layer. The user confirmed the
installed update fixes the Warning panel; this HD fixture alone does not verify
Warning-specific SD density.

## Return Sweep

The return-from-evasion trace captures a left normal-radar slice at X=235
with width 16, a bright `0x3A` Gouraud sweep, then a right status slice at
X=251 with width 53. Both clips retain Y=16 and height 52, followed by the
usual restore and four border tiles. Replay matches 67 interior primitives
and four border tiles as one complete group.

The classifier requires a left slice beginning at X=235, the matching sweep
position/color prefix, a complementary right slice ending at X=304, and its
normal-colored status background before allowing the final restore. Changing
clip registers alone does not qualify an arbitrary group. Full-width and
zero-width endpoints are covered; empty clips remain empty after rounding.
The collector records each slice's native clip. All ranges and clips must
validate before any vertex or clip is changed, avoiding partial correction.
Other draw-area changes and radar slide animations remain uncertified.

A subsequent transition capture exposed blinking guard vision cones (`0x3A`)
before the actual sweep. The initial transition classifier rejected those
quads as mismatched sweeps, causing intermittent fallback. Ordinary radar
cones now remain part of the normal slice; only the matching sweep prefix
sets the sweep marker required for the complementary slice. Missing or
duplicate sweeps still reject the candidate. Replay matches 80 interior
primitives and four border tiles as one complete group. Tests cover cones
present and absent for every split width on both framebuffer origins; live
confirmation of this intermittent-fallback fix is pending.

## Focused Test

From Developer PowerShell, compile and replay the supplied standalone trace:

```powershell
cl /nologo /EHsc /std:c++20 /Isrc /Isrc\extern\json\single_include tests\mgs1_hud.cpp /Fe:$env:TEMP\MGSM2Fix-mgs1-hud-test.exe /Fo:$env:TEMP\MGSM2Fix-mgs1-hud-test.obj
& "$env:TEMP\MGSM2Fix-mgs1-hud-test.exe" 'F:\MGS1\MGSM2Fix-hud.json' 'F:\Steam\steamapps\common\MGS1\METAL GEAR SOLID.exe'
```

The test checks classification, complete-group recognition, restore mismatch
rejection, border exclusion, both framebuffer origins, local-offset mapping,
clip rounding, first-person cone blinking, alert sprite geometry and unique
native tail signature. Sweep tests cover split widths 0 through 69 on both
framebuffer origins, missing-sweep rejection and atomic multi-clip updates.
They also check blinking vision cones do not qualify as the sweep or abort it.
It does not execute live hooks
or certify rendered output. Trace and executable arguments are optional.

# MGS1in4 GPU Dithering Investigation

Static analysis of the x64 flashback executable, 2026-09-10, followed by a
guarded runtime patch in MGSM2Fix. The executable on disk is not modified.
IDA image base: `0x7FF774130000`. Addresses below are RVAs.

## Identified Functions

| RVA | IDA name | Role |
| --- | --- | --- |
| `0x91C0` | `PSX_GPU_FlushVertexBatch` | Emit scene command 1: vertex count/start |
| `0x9240` | `PSX_GPU_AppendVertices` | Apply dirty offset/scissor state, append vertices |
| `0x9470` | `PSX_GPU_ResetTextureState` | Flush and emit scene command 2 with value zero |
| `0x94F0` | `PSX_GPU_SelectBlendMode` | Flush and emit scene command 4 |
| `0x9580` | `PSX_GPU_ResolveTexturePage` | Decode page/depth and allocate texture repack keys |
| `0x9710` | `PSX_GPU_EmitPolygon` | Decode flat/Gouraud, textured/untextured triangles/quads |
| `0xA080` | `PSX_GPU_EmitRectangle` | Emit rectangles as host triangles |
| `0xA470` | `PSX_GPU_EmitLine` | Emit line segments as host triangles |
| `0xAA40` | `PSX_GPU_Create` | Allocate GPU, scene and staging buffers |
| `0xAD30` | `PSX_GPU_Destroy` | Release GPU/host resources |
| `0xB4C0` | `PSX_GPU_CopyVRAM` | VRAM rectangle copy and dirty-band tracking |
| `0xBAB0` | `PSX_GPU_WriteGP0` | Packet assembly, primitive dispatch, GP0(E1h-E6h) |
| `0xC6A0` | `PSX_GPU_WriteGP1` | Display/control commands |
| `0xC990` | `PSX_GPU_ReadPort` | GPUREAD/GPUSTAT readback |
| `0xCB90` | `PSX_GPU_ExpandVRAMTextures` | Expand VRAM colours/palette indices for host textures |
| `0xD140` | `PSX_GPU_RepackTextures` | Texture-window/interleaved texture expansion |
| `0xD400` | `gpu_set_device` | Existing name; create rendering resources and shaders |
| `0xDB20` | `PSX_GPU_SubmitScene` | Translate scene commands into host draw commands |
| `0x2E120` | `GW_DX11_CreatePSXShader` | Compile embedded VS/PS source through D3DCompile |

Vertex source: `0x3193F0`. Pixel source: `0x3197B0`.
The compiler uses shader kinds 1 (VSMain, vs_5_0) and 16 (PSMain, ps_5_0).
The D3DCompile call is at `0x2E272`.

## Verified Layouts

The original `M2_EmuGPU` and `M2_SceneGPU` declarations are **not** the flashback
layouts after their common prefixes. Keep those types for existing callers;
use the explicit `_MGS1in4` types when accessing flashback-specific fields.
Existing runtime VRAM access uses the common pointer at GPU offset `0x10`.

| Field | Flashback offset |
| --- | --- |
| GPU allocation size | `0x200148` |
| GPU.Scene | `0x130` (existing generic type: `0xF0`) |
| GPU.SceneResetPending | `0x138` |
| GPU.DirtyVRAMBandMask | `0x13C`, one bit per 32-row band |
| GPU.TransferBuffer | `0x140`, 0x100000 halfwords |
| GPU.TransferBufferPosition | `0x200140` |
| Scene allocation size | `0x140` (existing generic type: `0x150`) |
| Scene.CommandWritePosition / VertexWritePosition | `0x10` / `0x20` |
| Scene.BatchStartVertex | `0x24` |
| Scene.RepackedTextureKeys / RepackedTextureCount | `0x28` / `0xA8` |
| Scene.TextureWindow / DrawMode | `0xAC` / `0xB0` |
| Scene.TextureState / BlendMode | `0xB4` / `0xB8` |
| Scene.RenderOrigin | `0xBC` |
| Scene.DrawTopLeft / DrawBottomRight / DrawOffset | `0xC0` / `0xC4` / `0xC8` |
| Scene.TextureUploadPending / DrawOffsetDirty / DrawAreaDirty | `0xCC` / `0xD0` / `0xD4` |
| Scene.WorldViewProjection | `0xD8` |
| Scene.TransformBuffer / TransformCount | `0x128` / `0x130` |
| Scene.MaskControl | `0x134` |

These types have size/offset assertions in `src/m2/psx.h` and matching IDA types.
Unknown members remain unnamed beyond their offsets. The existing common names
`Command`, `Vertex`, `TexturePage`, `DrawOffsetReset` and `DrawAreaReset` were
clarified to buffer write positions, `DrawMode`, and dirty flags, respectively.
Vertex `Color` is now `ColorAndControl`: RGB occupies the low 24 bits; the high
byte carries renderer control information, not ordinary opacity.

## Findings

1. GP0(E1h) writes the complete low 16-bit draw mode to Scene.DrawMode at
   `0xC3A3`. GPUSTAT readback includes its bit 9 for the standard PSX mode.
2. Textured polygon emission **overwrites that entire word** with the second
   texture coordinate's high halfword at `0x9856` (`mov [rsi+0xB0], cx`).
   PSX texture-page attributes should update bits 0-8 and 11 only, preserving
   GP0(E1h) dithering and the other non-page bits. This is a separate state bug.
3. Polygon/line emission does not turn DrawMode bit 9 into a renderer control
   bit. The vertex control byte instead carries mask, texture and blend modes.
4. The scene stream recognises draw, texture state, offset, blend and scissor
   commands (IDs 1-5). Submission contains no dither-state command.
5. Embedded PSMain samples/modulates textures or shades untextured primitives,
   tests transparency/mask, applies semi-transparency factors and writes colour.
   It contains neither a dither matrix nor RGB5 quantisation. VSMain carries
   no explicit dither-enable or native framebuffer-coordinate interpolant.

Thus enabling a GPU status bit alone cannot restore dithering. Both state
preservation and pixel processing are missing in the inspected path.

## Implemented Fix Boundary

- Preserve non-page bits when textured polygons update DrawMode, using the
  standard PSX page mask `0x09FF`. Do not apply this blindly to the alternate
  GPU type, whose page-bit meanings differ.
- Determine dither eligibility at primitive emission, while the GP0 command and
  current draw state are available. Gouraud/modulated polygons and lines need
  the appropriate flag; sprites/rectangles, fills and VRAM/display copies do not.
  Eligibility follows the documented Gouraud-or-modulated rule; the unusual
  raw-texture/Gouraud combination still needs hardware-level confirmation.
- Carry a per-primitive flag into replacement VS/PS code. Do not read the final
  scene state once per host batch: primitives with different flags can share it.
  Control-byte bit 2 marks emitted dither-enabled polygons/lines, including
  their second transparency pass. Original blend tables use bits 5-8 of the
  intermediate control word, texture kind uses bits 3-4 and mask uses bits 0-1.
  Display-copy vertices use control byte 0x08 and remain unmarked.
- In the pixel shader, after shading/modulation and before transparency scaling,
  apply the PSX 4x4 matrix and saturated RGB8-to-RGB5 conversion to marked
  primitives only. Expand RGB5 back to the host target using bit replication.
  Unmarked primitives keep M2's original colour path. Preserve the separate
  mask output, texture transparency tests and existing blend modes.
- Anchor the pattern to native PSX framebuffer coordinates, including draw
  offset/render origin. Host SV_Position alone is insufficient when internal
  resolution or viewport scaling is enabled.

The phase of DrawOffset X/Y is packed into otherwise unused CLUT bits 10-13.
The VS masks those bits before palette sampling on marked primitives and passes
position/16 plus that phase to the PS with noperspective interpolation.
RenderOrigin is subtracted only for host placement, not for the native pattern.
No vertex layout, constant-buffer layout or scene command changes are needed.

`MGS1in4Dither::Load` finds its hook sites and shader references by signatures,
precompiles the modified source using the game's D3DCompile import, and installs
two emitter detours plus mid-hooks at the page store and shader compile call.
The latter supplies precompiled blobs with a reference owned by the caller.
Hooks install normally but remain pass-through until all setup succeeds;
setup failures clear this feature's hooks.
The patch is loaded only for MGS1in4 x64; the alternate GPU type is excluded.

Hardware dither matrix (rows indexed by native Y modulo 4):

```text
-4  0 -3  1
 2 -2  3 -1
-3  1 -4  0
 3 -1  2 -2
```

For an RGB8 channel, reference conversion is
`clamp(channel + matrix[y & 3][x & 3], 0, 255) >> 3`.
M2's expanded textures and host blending are not bit-exact PSX arithmetic;
replacing this stage alone must not be advertised as complete GPU accuracy.

## Validation

`tests/psx_dither.cpp` maps the installed executable as a resource without
executing it, runs the production signature/data resolver, and compiles its modified
VSMain/PSMain. It checks all 65,536 prior draw-mode values for page-bit
preservation, all 16 packed coordinate phases, and rejection of already-patched sources.
Discovery tests reject missing/ambiguous signatures and out-of-image references,
and accept a moved polygon signature. Known-binary hook targets are checked explicitly.

`src/machines/psx_dither.h` holds only the helpers shared by both games: scan/shader
text utilities, the dither matrix, `Eligible`, `MergeDrawMode` and `ScaleLiteral`.
Game-specific types and function declarations live in
`src/games/mgs1/mgs1_dither.h` (`MGS1Dither`, standalone) and
`src/modules/mgs1in4_dither.h` (`MGS1in4Dither`, flashback). Their respective
`.cpp` files define the resolvers, shader transforms and shader constants;
neither binary's signatures or shader anchors apply to the other.

D3D11 WARP renders 3,024 cases through those shaders: all phases at 1x/2x/4x,
nine channel values including clamp boundaries, mixed marked/unmarked geometry
in one draw, nonzero palette coordinates, blend factors and both mask outputs.
RGB comparisons are exact except a one-byte tolerance for half/quarter blend
factor conversion to the host UNORM target. These tests passed.

The user subsequently tested the flashback patch and confirmed the visual result.
This does not establish bit-exact textured semi-transparency or hardware blend
rounding. No game deployment or runtime GPU capture was performed by the assistant.
This is not a complete GPU accuracy overhaul.

## Standalone MGS1 Port

The standalone x64 renderer has a separate adapter, `MGS1Dither::Load`,
in `src/games/mgs1/mgs1_dither.cpp`. It uses the same eligibility and quantisation
rules without changing the working flashback hooks. Standalone GPU.Scene is at
`0x90`; Scene.VertexBuffer, DrawMode and DrawOffset are at `0x18`, `0x20` and
`0x30`. Vertices are 20 bytes, with CLUT at `0x0A`, signed U/V at `0x0C`/`0x0E`
and texture range at `0x10`. These are not the flashback layouts.

| RVA | Role |
| --- | --- |
| `0x103EE0` / `0x104AC0` | Polygon / line emitters; capture primitive draw state |
| `0x104151` | Destructive page store; merge AX with Scene.DrawMode through R15 |
| `0x102180` | Append vertices after CPU pipeline selection |
| `0x1092C0` | Raw vertex-buffer append |
| `0xFD160` | Create shaders from embedded DXBC |
| `0xFD249` | Pixel shader constructor bytecode/size arguments |
| `0xFD289` | Vertex shader metadata bytecode/size arguments |
| `0xFD2E1` / `0xFD310` | CreateInputLayout / CreateVertexShader bytecode arguments |

The append hook copies the emitter's vertices and clears control-byte bit 4,
then sets it only for eligible primitives. That bit previously participated in
CPU texture-pipeline selection but was ignored by the original vertex shader.
Inspected synthetic-copy paths bypass this hook and use unmarked control values.
The verified emitter call sites append at most six vertices. U/V bits 14-15
carry draw-offset phase; textured coordinates outside `0..16383` leave the append
unmarked and retain their original values. Non-perspective interpolation anchors
the pattern to native coordinates, independently of host scaling.

Standalone uses precompiled DXBC rather than the flashback's runtime HLSL.
The adapter resolves the original VS, the nine-entry pixel bytecode table and
eight embedded GLSL sources through RIP-relative instruction references. It
checks data bounds, DXBC headers/sizes and GLSL headers, then translates the sources
to HLSL and compiles the replacement VS/eight primitive pixel shaders through
the system D3DCompile. The ninth, display-copy pixel shader remains original.
Shader metadata, input layout and vertex shader creation receive the same new
bytecode. All callbacks remain pass-through until setup completes; failure clears
the adapter's hooks and releases its replacement blobs.

Standalone dithering initializes in the x64 `MGS1::Load`, after the machine's
GPU hooks. `GPU_SetSmoothing` patches `0x10410B` in the same polygon function,
but the dither entry signature does not include that instruction.

When render capture owns the polygon or line emitter, dithering reuses its
published native entry address instead of scanning the overwritten prologue or
installing another detour. Both capture wrappers establish the shared primitive
draw-state scope before native emission; without capture, dithering owns its
original emitter hooks. Rectangle emission remains outside this scope.
The discovery regression overwrites polygon/line entry signatures independently
and together, then verifies that the published capture-owned addresses still
resolve while missing ownership is rejected.
The startup fixture also relocates a private copy of the game image and runs
the real dithering initializer with both emitter prologues overwritten. It
requires successful adapter hook installation without replacing either
capture-owned entry; no game or emulator code is executed.

The replacement VS must retain the implicit `$Globals` constant buffer.
The game's variable lookup at `0x6B87D0` defaults to that buffer when the caller
does not specify one, as shader setup does for `WorldViewProj` and `ViewPort`.
Naming the replacement buffer `Transform` caused both lookups to fail and
produced a black screen in both PGXP modes. Direct-binding WARP tests did not
exercise this name-based lookup. Replacement textures/samplers also retain the
original `samNTexture`/`samNSampler` reflection names and slots.

The `--mgs1` test mode checks signature/data discovery, control/phase round-trips, unmarked
UV preservation and out-of-range UV fallback. It also compares original and
replacement reflection resource names/slots and constant-buffer variable
names, offsets, sizes and types. It passes 291 WARP comparisons:
all nine original/replacement shader paths over nine control values at three
scales, plus 16 dither phases at each scale for untextured output. Baseline
parity allows one UNORM byte; the dither reference checks are exact. This covers
the retained display-copy shader with the new vertex shader, but not every
filter, texture content or perspective configuration. The user confirmed standalone
gameplay in both PGXP and non-PGXP modes after the `$Globals` correction. The
subsequent hook-wrapper refactor has automated coverage but still needs a live
regression check. The flashback's 3,024-case suite also passes after the port.

## Hook Compatibility and Maintenance

Reverb uses the default `M2Hook` instance, preparing its state before installing
its single mid-hook. `PSXReverb` in `src/modules/psx_reverb.cpp` owns the reverb
runtime state and callback; the pure FIR/resampler helpers remain in
`src/machines/psx_reverb_fir.h`. Like `MGS1Dither` and `MGS1in4Dither`, it derives
from `M2FixBase` and uses `LoadInstance()` to invoke its `Load()` override.
Both games load reverb immediately before their dithering module.
The two dithering adapters use named `M2Hook::GetInstance` instances so cleanup
cannot remove unrelated hooks. All `Hook`/`MidHook` calls install immediately;
there is no deferred mode or activation pass. `Invoke` calls the original trampoline.

Dithering resolves all addresses and compiles all shaders first, installs ordinary
hooks with its `Active` flag still false, then sets that flag after every hook
succeeds. A failure clears the feature's hooks and releases its shader blobs.
Mid-hooks are owned by target address, so the same callback can service multiple
sites; inline hooks remain keyed by callback. Duplicate registrations are rejected.

Installation and failure cleanup must run while the existing loader holds game
startup. This is not thread-atomic installation: in particular, trampolines must
be registered before game execution reaches the hooks. Do not clear hooks while
callbacks are executing. `ClearHooks` affects inline/mid-hooks, not virtual hooks.

Compatibility policy:

- SPU functions are located with the established `Scan` API. Per-game hook and
  continuation offsets are relative to the matched frame function, not image RVAs.
- GPU discovery uses unique instruction signatures. Shader pointers and tables
  are resolved from RIP-relative references, with bounds checks before reading.
  The RVAs in this document describe the inspected binaries, not runtime profiles.
- Whole-function and shader fingerprints are removed. Shader transformations
  still require unique source anchors, and compilation must succeed before hooking.
- Short signatures locate instructions; they do not validate scene/SPU layouts,
  vertex packing, register liveness, stack arguments, or shader reflection names.
  Those contracts differ between standalone and flashback and remain explicit.
- To support a new executable, first locate the owning functions with unique
  signatures/xrefs, verify structure offsets and every hook/continuation ABI,
  then update the relevant signatures or adapter as needed. Do not assume all
  code/data moved by the same delta or that a matching signature proves ABI compatibility.

Run the shader/reflection/FIR tests for each executable, then test startup, chaff,
mixed dither states, transparency, palette rendering and both PGXP modes in-game.
Keep standalone dithering initialization owned by `MGS1::Load`; its discovery
signatures must tolerate the GPU hooks installed earlier by `PSX::Load`.

`tests/m2hook.cpp` exercises real executable stubs: immediate installation,
inactive pass-through, `Invoke`, shared mid-hook callbacks, duplicate rejection,
retry, cleanup/destruction and unique-scan ambiguity/bounds. Build both test
executables from x64 MSVC Developer PowerShell:

```powershell
[xml]$project = Get-Content .\MGSM2Fix.vcxproj
$paths = ($project.Project.PropertyGroup | Where-Object { $_.IncludePath } | Select-Object -First 1).IncludePath -split ';'
$includes = (@('src\machines', 'src\games') + ($paths | Where-Object { $_ -and $_ -notmatch '\$' })) | ForEach-Object { '/I' + $_ }
$hooks = @('allocator','inline_hook','mid_hook','os.windows','utility','vmt_hook') | ForEach-Object { "src\extern\safetyhook\src\$_.cpp" }
$squirrel = Get-ChildItem src\extern\squirrel\squirrel\*.cpp,src\extern\squirrel\sqstdlib\*.cpp | ForEach-Object { $_.FullName }
$output = Join-Path $env:TEMP 'm2hook-tests'
New-Item -ItemType Directory -Force $output | Out-Null
foreach ($test in @('m2hook', 'psx_dither')) {
  $adapters = if ($test -eq 'psx_dither') { @('src\games\mgs1\mgs1_dither.cpp', 'src\modules\mgs1in4_dither.cpp') } else { @() }
  cl /nologo /utf-8 /EHsc /std:c++latest /Gy /Gw /Zc:inline /wd4661 /D_CRT_SECURE_NO_WARNINGS /DZYDIS_STATIC_BUILD /DZYCORE_STATIC_BUILD @includes "tests\$test.cpp" @adapters @hooks @squirrel src\m2fix\sq_lifetime_trace.cpp "/Fo$output\" "/Fe$output\$test.exe" /link /OPT:REF src\extern\zydis\msvc\bin\ReleaseX64\Zydis.lib d3d11.lib d3dcompiler.lib dxguid.lib
  if ($LASTEXITCODE -ne 0) { throw "$test build failed" }
}
```

The Squirrel objects are needed only because the repository's common header
explicitly instantiates its templates. This test does not run the emulator.

## Independent dither scale

`[Screen] Dithering = false` skips loading both dithering modules, so no GPU
hooks are installed and the original Master Collection rendering is kept.

`[Screen] DitheringScale` accepts finite floating-point values greater than 0
and at most 4 in both 64-bit builds, including 0.75, 1.25 and 1.5.
It is a pattern-frequency multiplier, not a render-resolution setting. The
default, 1, preserves the native PSX pattern at every rendering resolution.
Values below 1 enlarge the cells; 2 and 4 make cells half and quarter of a
native pixel wide, respectively.
At 4x internal resolution, factors 1, 2 and 4 produce cells spanning 4, 2 and 1
rendered pixels. Restart after changing the setting. Invalid values fall back
to 1. Factors above the internal resolution multiplier can alias; non-divisors
can produce uneven cell widths.

Both vertex shaders produce `nativePosition * DitheringScale + phase`; the
pixel shaders floor this coordinate to index the unchanged matrix. The packed
native drawing-offset phase is deliberately unscaled: multiplying a truncated
offset by a fractional factor cannot reconstruct scaled absolute VRAM phase.
This defines an enlarged/finer pattern with native phase, not a scaled absolute
VRAM grid. Scale 1 is unchanged; non-default integer factors can have a different
phase from the earlier integer-only implementation. Quantization, primitive
eligibility and blending are unchanged. Shader literals use locale-independent
float formatting, without adding bindings or changing vertex layouts.

Run the existing WARP comparisons with an independent dither factor:

```powershell
foreach ($factor in @(0.5, 0.75, 1, 1.25, 1.5, 1.75, 2.5, 3.5, 4)) {
  & "$output\psx_dither.exe" 'F:\Steam\steamapps\common\MGS1\METAL GEAR SOLID.exe' --mgs1 $factor
  if ($LASTEXITCODE -ne 0) { throw "Standalone dither test failed: $factor" }
  & "$output\psx_dither.exe" 'F:\Steam\steamapps\common\METAL GEAR SOLID 4\MGS1\mgs1.exe' --flashback $factor
  if ($LASTEXITCODE -ne 0) { throw "Flashback dither test failed: $factor" }
}
```

Each factor tests render scales 1x, 2x and 4x against fractional pixel-centre
reference coordinates: 291 standalone comparisons and 3,024 flashback renders.
Omitting the factor retains the original scale-1 test behavior.

Reference: [PSX-SPX GPU documentation](https://psx-spx.consoledev.net/graphicsprocessingunitgpu/),
especially Texpage Attribute, GP0(E1h), and 24bit RGB to 15bit RGB Dithering.
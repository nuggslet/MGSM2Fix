# MGS1 x86 to x64 IDA Annotation Port

## Scope

This is a partial, evidence-backed annotation transfer, not a complete binary diff.
The follow-up inventories every source user-name entry, but does not claim every
entry has a verified x64 counterpart. See [name coverage](IDA-x64-name-coverage.json).
Only the target IDA database was modified. No executable bytes, source database
annotations, plugin code, or deployed game files were changed.

- Source: `F:\MGS1\METAL GEAR SOLID v1.2.2.i64`, x86, image base `0xFB0000`.
- Target: `F:\Steam\steamapps\common\MGS1\METAL GEAR SOLID.exe.i64`, x64,
  image base `0x7FF62FC50000`.
- Target database saved successfully after verification.
- All addresses below are target RVAs, not absolute addresses.

## Initial Results

- 157 function names assigned or corrected: 45 string-supported matches,
  87 instruction-dispatch matches, and 25 manually compared helpers.
- Six R3000/GTE dispatch tables named; all 256 slots checked against the source.
- Nine existing structures corrected and two supporting structures added.
- Added `M2R3000Handler` and applied focused x64 prototypes.
- Existing descriptive GPU, shader, SPU, and flashback-specific annotations retained.
- Counterpart/evidence comments accompany transferred names in the target IDB.

Unique shared strings supplied candidates, not proof of a common ABI. The
string-supported group includes archives, device creation, module loading,
emulated BIOS callbacks, and Squirrel bindings. Prototypes were not copied from
x86 solely on the strength of a string match.

## Follow-Up Results

The target already contained additional user annotations when work resumed.
Those were preserved. The follow-up ledger contains 189 verified records:

- 52 function-name transfers.
- 9 corrected-name aliases, retaining the source name as provenance.
- 26 inlined-function mappings, without creating artificial function boundaries.
- 72 old constructor labels identified as Squirrel binding registration aliases.
- 30 data names, including device tables, module descriptors, and GTE buffers.

These are mapping records, not 189 new standalone functions. Some targets contain
several source functions. Registration aliases are attached to individual string
reference sites because IDA truncates long comments. All 189 records passed name
and comment read-back checks. Relevant table slots, descriptor strings, and global
uses were checked. No x86 prototypes were copied in this follow-up.

All 31 source kernel identities are accounted for: 20 existing named target
functions and 11 inlined mappings within `kernel_function` at `0x5BAA30`.
This count includes `_kernel_96_remove`, whose leading underscore matters.
The inlined names include interrupt/syscall installation, memory initialization
and allocation, and the card initialization/status/sector helpers.

Additional corrections:

| Target RVA | Annotation | Correction |
| --- | --- | --- |
| `0x106F60` | `gpu_read_l` | Previously labelled `gpu_response`; dispatches both GPU ports, with response/status helpers inlined. |
| `0x1083C0` | `create_device_components` | Old `list_create` allocates four list heads, not an individual node. |
| `0x10FA20` | `device_destroy_thunk` | Shared device destructor thunk, not exclusively `c352_destroy`. |
| `0xF8000` | `pglib_format_string` | Old `sprintf` returns an allocated string; it is not the CRT buffer-writing API. |
| `0xFCC60` | `gw_dx11::CreateFramebuffer` | GW factory, not an `MRenderTarget` member. |
| `0xFF620` | `archive_read_dispatch` | Contains the old `archive_read_lz4a` branch alongside other read paths. |
| `0x5D4850` | `sq_seterrorhandler` | Writes VM `+0x78`; a tentative debug-hook mapping was rejected after checking the separate `+0x88` debug-hook use. |

The source label `sq_pop` at `0x1541610` actually pushes an integer; it remains
unmapped rather than being copied onto a stack-pop function. The actual
`SQVM::Pop` implementation is mapped at `0x5FB520`.

## Full Name Inventory

[IDA-x64-name-coverage.json](IDA-x64-name-coverage.json) contains all 8,287 source
user-name entries, including 1,981 function entries. Each record includes its
source address, kind, category, status, and target RVA/evidence where available.

- 337 entries have mapping evidence from this follow-up or the earlier report.
- 3,079 names already exist in the target but are not counted as verified ports
    merely because their spelling agrees.
- 4,871 entries remain unresolved. Generated names and ABI-specific symbols are
    included in this count, not silently discarded or asserted to be absent.
- Unresolved functions include 128 descriptive names, 776 generated labels,
    250 ABI-decorated symbols, and 433 runtime/private symbols.

The descriptive remainder includes application/input methods, rendering helpers,
Squirrel APIs, resource and display methods, plus some runtime assembly labels.
This category is lexical, not a claim that every entry is game-specific. Graph
and string matches alone were insufficient for these mappings; some candidates
were disproved by paired decompilation. Further comparison is still required.

## Important Corrections

| Target RVA | Annotation | Evidence or correction |
| --- | --- | --- |
| `0x1024B0` | `PSX_GPU_SelectPipeline` | Selects pipeline and flushes the batch; not a texture-page resolver. |
| `0x102820` | `PSX_GPU_GetTexturePage` | Scene-level helper taking scene and output pointer; separate from the HAL resolver. |
| `0x106C30` | `PSX_GPU_WriteGP1` | GP1 control/display/status commands, separate from GP0. |
| `0x103200` | `gpu_reload` | Third device-method slot resets scene/HAL cache and transfer position. |
| `0x1355B0` | `r3000_rfe` | Old `r3000_scp` label corrected to the actual COP0 RFE operation. |
| `0x1356A0` | `r3000_decode` | Explicit RAX/RCX/RDX clobbers; fetch relies on preserved R8/R10/R11. |
| `0x135790` | `r3000_fetch` | Full address-register width modeled for its 64-bit cache-index shift. |
| `0x710D80` | `M2_WinMain` | Old `main` label induced an incorrect console prototype; CRT call verifies WinMain arguments. |

The routines at `0x5E20`, `0xF0E0`, and `0x23EC0` register Squirrel bindings for
InputHubDM, EmuTaskBase, and EmuTask. Their old constructor labels were replaced
with `Class::RegisterSquirrelBindings` names.

## Corrected Layouts

| Type | x64 size | Principal correction |
| --- | --- | --- |
| `M2EmuGPU` | `0x2000A0` | Device `+0x88`, scene `+0x90`, transfer buffer `+0x98`, position `+0x200098`. |
| `M2SceneGPU` | `0xC0` | Standalone layout, not the legacy/flashback scene; draw mode `+0x20`, HAL `+0x98`. |
| `M2MethodsGPU` | `0x18` | Three function-pointer slots instead of a one-byte placeholder. |
| `M2EmuRTC` | `0x280` | Pointer-sized source records, source lists, counters, and register offsets. |
| `M2EmuDMAC` | `0xD8` | RTC source IDs at `+0x48/+0x4C` are 32-bit integers, not pointers. |
| `M2BusPSX` | `0x48` | Two reserved pointer-sized slots; machine pointer at `+0x40`. |
| `M2MethodsPSX` | `0x28` | Actual five-slot machine table, not the six-slot outer wrapper interface. |
| `M2EmuR3000` | `0x8148` | Execute/Step return cycle counts, not bool; segments contain table pointers. |
| `M2EmuCoprocGTE` | `0x118` | Command latch at `+0x100` is Instruction, not SR. |
| `M2GPUBuffer` (new) | `0x18` | Data pointer, 64-bit capacity, 32-bit length. |
| `M2RTCSource` (new) | `0x18` | 32-bit kind, callback pointer, context pointer. |

Unknown scene fields remain explicitly unknown. Mixed CPU segment payloads and
RTC callback signatures remain opaque where their interpretation was not proved.
The full scene type is applied to vertex helpers to replace misleading accesses
beyond the old prefix type. Separate project/flashback types were not rewritten.

## Verification and Limits

Names were read back, all dispatch slots compared, and structure sizes checked
through IDA's type API. Focused decompilation checked constructor field use,
GPU/RTC/DMAC layout behavior, vertex helpers, CPU fetch/execute, GTE accessors,
and WinMain. Prototype-related local-variable allocation warnings encountered
in the changed helpers were resolved before saving.

The initial source export contained 622 filtered named candidates; the follow-up
replaced that limited inventory with the complete user-name inventory above.
This work does not claim to map them all. Merged constructors and inlined helpers
were recorded only where verified; ambiguous matches and weak one-string matches
were not assigned speculative names. In particular,
the legacy `M2Archive`, `M2File`, and `M2BindEntry` layouts remain unverified and
should not be treated as corrected x64 definitions. Further application/UI
matching and detailed opaque-field reconstruction remain outstanding.
# MGS1 native x64 accelerator catalogue

This inventories the collection executable's native replacements and
interceptors for emulated PSX code, **not MGSM2Fix's own detours**.
It separates ordinary translated guest work from collection-specific behavior.
No runtime settings, accelerator registrations or installed game files were
changed for this investigation.

The registration inventory is exhaustive for the pinned executable. Functional
understanding is not: **3,138 rows remain unresolved**, and **1,165 more have
tentative family attributions**. These are explicitly labelled, not assigned
plausible-sounding purposes to make the catalogue appear complete.

## Deliverables

- [Registration mapping](../MGS1-native-accelerators.csv): **11,517 rows**, identified
  by table name and zero-based ordinal.
- [Manifest](../MGS1-native-accelerators.json): executable identity, all 33 table
  extents, dependencies, bucket definitions/counts, original snapshot identities,
  confidence vocabulary and nine nested SDK selector tables.
- [Read-only verifier](../../tools/integral-english/verify_native_accelerators.py)
  and [game-data-free tests](../../tools/integral-english/test_native_accelerators.py).

All native addresses below are **RVAs**, independent of ASLR. Guest addresses
remain original PSX addresses. `dispatch_pc` normalizes the guest aliases with
`guest_pc & 0x1FFFFFFF`; it is not a native address.
The CSV's Integral references are **candidate source owners**, not regional
symbols or a guarantee of equivalent behavior.

## IDA function names

The inspected database has **10,794 named/commented functions**: all 10,613
registered handlers, plus 181 nested SDK targets, controller-glyph and
high-precision helpers, and module/dispatch infrastructure functions.
These counts describe unique native functions, not catalogue registration
rows. The annotations do not modify executable bytes.

Names follow:

```text
MGS1_<scope>__<behavior-status>__<purpose/source-reference>__N<native-RVA>
```

Regional scopes are `INT`, `JP`, `US`, `UK`, `FR`, `DE`, `IT`, `ES`,
`VRJP`, `VRUS` and `VREU`. A function reused across releases uses `SHARED`,
not an arbitrary owning region. `SDK_<library>` and `CORE` identify SDK
services and native dispatcher infrastructure.

| Name marker | Functions | Meaning |
|---|---:|---|
| `BehaviorChange` | 223 | Known observable game/collection behavior or conditional presentation changes, including remapping, HD fonts, achievements, automatic disc change, high-precision geometry and fog |
| `DiffIntegration` | 35 | Established native integration work; not every individual write is asserted to be directly visible |
| `DiffEffectOnly` | 12 | Stage-conditioned early return; observable consequence/motivation unresolved |
| `AccelCandidate` | 6,336 | Presumed translated guest acceleration; equivalence and absence of observable differences **not verified** |
| `AccelTentative` | 1,165 | Presumed acceleration with tentative source-family attribution |
| `AccelUnresolved` | 2,760 | Source/purpose and behavior equivalence unresolved |
| `AccelAlternateUnverified` | 22 | Supplemental geometry implementation; not assumed equivalent to its primary wrapper |
| `SDKServiceUnverified` | 233 | Native SDK service; fidelity is not certified |
| `DispatchInfrastructure` | 8 | Native loader/dispatcher, not an original guest function |

`PureAccel` is intentionally **not** used: symbol ownership, structural
matching and a lack of identified changes are not semantic-equivalence proofs.

Representative names:

```text
MGS1_INT__BehaviorChange__HighPrecisionGeometry__DG_TransObj__N0026E290
MGS1_INT__BehaviorChange__AchievementEvents__GCL_SetVar__Block_005C__N0026D2C0
MGS1_INT__AccelCandidate__runtime_tasks__mts_SioTaskEntrypoint__Block_000C__N0026E350
MGS1_INT__AccelAlternateUnverified__GeometrySupplemental__DG_TransObj__N0026C850
```

`Block_<offset>` is used for an exact Integral containing-symbol offset.
`Candidate_<symbol>` marks an inferred source reference; `IntegralRef_<symbol>`
identifies an Integral reference on a shared implementation or native helper,
not a verified symbol for every regional registration. `G<address>` is a
normalized guest address. Infrastructure functions retain their previously
identified native entry names within the new scope.

Repeatable function comments preserve the registrations, regional checksum
IDs, confidence/evidence, source-owner offsets, candidate names and
primary/supplemental relationships. Existing comments and meaningful previous
IDA labels are retained. Original names/comments were backed up before
application, every annotation was read back, all annotated function bytes
were verified unchanged, and the database was saved through IDA's native save.

### What the counts mean

| Inventory component | Tables | Registration rows |
|---|---:|---:|
| Regional primary game tables | 11 | 11,338 |
| Supplemental/disc-named game tables | 11 | 85 |
| SDK/kernel library tables | 11 | 94 |
| **Total** | **33** | **11,517** |

There are **10,613 distinct registered native handler addresses**. Table rows
are not distinct features, whole guest functions, or simultaneously active
handlers across all releases.

The primary tables contain **10,955 translated-block rows** and **383
native-intervention rows**. The supplemental tables repeat 63 of those
interventions and contain 22 alternate geometry handlers. The SDK tables add
94 registered traps; some dispatch onward through selector arrays.

Each primary table has unique normalized guest slots internally. Every
supplemental slot already exists in its corresponding primary. Exactly
**two handlers per release differ**, so the 85 supplemental rows must not be
counted as 85 additional active guest slots.

## Functional buckets

The full, finer-grained vocabulary and exact counts are in the manifest.
These broad totals count **primary rows only**, excluding supplemental
duplicates and the SDK tables.

| Family | Primary rows | Work represented |
|---|---:|---|
| Rendering | 4,268 | Geometry, visibility, subdivision, lighting, primitives, ordering, texture loading and native rendering bridges |
| Audio | 949 | Sound driver/sequencer, volume/pitch, SPU transfers, sound interrupts and streaming |
| Runtime | 751 | Task scheduling, VBlank/ticks, actor execution, messages, memory and utilities |
| Gameplay | 621 | Hazards, routes, floor/wall tests, target intersections, control/object processing |
| UI | 579 | Bitmap/HD fonts, font contexts, controller glyphs, codec/radio, radar and menus |
| Animation | 480 | Joint/keyframe decoding, interpolation and motion |
| Cutscenes | 298 | Demo execution and model/camera transforms |
| Input | 132 | Guest pad work and collection remapping |
| Integration | 73 | Disc-change/load signals, achievement bytes and stage-conditioned bypasses |
| Bootstrap | 22 | Entry initialization and the `__main` trampoline |
| Scripting | 22 | Ordinary GCL lookup/variable processing |
| Streaming | 5 | Attributed guest stream-buffer/availability processing |
| Unresolved | 3,138 | Verified registrations without defensible functional attribution |

These are confidence-mixed totals, including tentative rows. In particular,
five streaming attributions do not establish that only five accelerators
perform I/O; unresolved code and SDK services are separate.

### Ordinary translated guest work

Integral's original symbol intervals contain **1,021 of its 1,036
registrations**, spread over **177 source functions**. Only 93 are at symbol
starts; 928 land inside functions. The remaining 15 lack an interval owner.
Most of those 15 are separately recognizable native interventions. Integral's
three unresolved rows are one unavailable SDK window and two entries inside
an ambiguously named static `Act` function.

Examples of source-owner registration counts, including interceptors:

| Integral owner | Rows | Functional family |
|---|---:|---|
| `DG_TransObj` | 67 | Object transformation |
| `BoundObjs` | 47 | Bounds/visibility |
| `DG_BoundChanl` | 33 | Channel bounds |
| `NextKeyframe` | 30 | Motion decoding |
| `DG_SubDivideRVectors` | 25 | Geometry subdivision |
| `DG_InitRVector` | 21 | Rendering-vector setup |
| `drawMap_800391D0` | 21 | Radar |
| `DemoApplyRots` | 21 | Demo animation |
| `DG_ShadePacksIndirect` | 19 | Lighting/shading |
| `PcxInflate4` | 18 | Texture decompression |
| `IntSdMain` | 17 | Sound processing |
| `mts_slp_tsk` | 14 | Task scheduling |

The native block implementations reproduce guest register, memory and GTE
effects, account for cycles, and resume at another guest PC. A native entry
can replace only a loop/body segment, not its entire containing function.
Source ownership alone is **not proof** that the replacement has no extra
effects or that disabling just its entry is a safe mod-compatibility policy.

### Collection-specific interventions

These deserve their own buckets rather than being called optimizations.
Example RVAs and guest PCs in this table are for Integral unless noted.

| Bucket | Example native RVA / guest PC | Mechanism and conditions |
|---|---|---|
| `bootstrap.entry` | `0x26BD80` / `0x80098E6C` | Rewrites guest SDK stubs to native trap/selector calls, clears BSS, initializes guest registers/stack and enters initialization. Not an optional speed-only replacement. |
| `bootstrap.main` | `0x138EB0` / `0x80098F14` | Logs entry and resumes at the guest return address. |
| `input.bridge` | `0x13AA50` / `0x800166F0` | Replaces `GV_ConvertButtonMode` behavior using remapping/configuration bytes in the shared `0x200000` bridge, including keyboard/button-mode handling. |
| `integration.disc-change` | `0x26D260` / `0x800CE34C` | Under a specific guest calling context, writes **command 2** to `0x200000` and returns; otherwise uses normal execution. This is the automatic disc-change handshake, not an achievement. |
| `integration.load-signal` | `0x138EF0` / `0x8008BBA0` | Recognizes the load-complete printf format, writes `2052` to `0x1FFE0130`, and continues through the print dispatch. |
| `integration.achievements` | `0x26D2C0`, `0x26D340`, `0x26D3A0`, `0x26D450` | Watches script variables, stage/context and game state; sets achievement/event bytes in `0x80200080` onward. Separate from the command byte. |
| `ui.controller-glyphs` | `0x26D4D0`, `0x26D530`, `0x26D590` | Intercepts encoded characters and consults controller/configuration state to replace characters or emit alternate text. Integral recognizes `0x8180..0x8192`; other releases have different ranges/entry registers. |
| `ui.hd-font` | `0x13B160`, `0x209320`, `0x13B570`, `0x13B5E0`, `0x13B680` | Registers font data, captures guest text coordinates/style, submits host font draws and clears/updates native text. Several paths require an existing native font object and then continue normal guest execution. |
| `ui.font-context` | `0x26DB80..0x26E070` | Stage/overlay-conditioned selection/reset of the native font context through `0x1F802088`. Guards cover contexts such as `s03a`, `s16a`, `s04c`, `d18a` and `roll`. Numeric context values are known; not every visual rationale is established. |
| `rendering.texture-bridge` | `0x13AF60`, `0x13B060` | Intercepts PCX loading to send texture/upload rectangle information to the native presentation layer. Japan has an additional conditional native-rendering path. |
| `rendering.native-pipeline` | `0x26BEB0`, `0x26C030` | Tracks object/packet state around channel sorting and coordinates guest/native rendering-buffer state. These are not just generic GTE arithmetic blocks. |
| `rendering.highp-geometry` | `0x26E290`, `0x26E2F0` | Primary `DG_TransObj` / `DG_InitRVector` wrappers select native high-precision helpers when `highp` is enabled; otherwise fall back to guest execution. |
| `rendering.fog` | `0x26D1E0` / `0x80018598` | Intercepts `DG_SetChanlSystemUnits` only for `highp && R4 == 2`, changes native fog state and returns its previous value; otherwise falls back. |
| `integration.stage-bypass` | Spain `0x2D5320`, `0x2D5390` | Immediate guest return in specific `s03d` / `s03a` contexts; normal execution otherwise. **Effect-only:** the reason for bypassing these routines is not established. |

The achievement bucket establishes the event-byte mechanism, not a named
trophy for every condition. For example, the common script-variable hook
handles the `R5 >> 6` values 5 through 12. The VR-completion family writes
index 16 when its completion condition is met. Names beyond independently
verified indices are not invented here.

Overlay font hooks also capture text for particular screen contexts. A guest
overlay address cannot be identified by looking up the nearest boot-program
symbol: overlays reuse guest RAM.

## Registration, dependencies and activation

The observed native path is:

1. `create_emu_psx_ps1_acc` registers the eleven regional primary game modules.
2. The module loader separates SDK/kernel, system/device and user modules.
   Device modules and attempted external accelerator DLL loads are **not**
   additional rows in these game/SDK dispatch tables.
3. `r3000_accelerate` (`0x133200`) sums 256 little-endian words at guest RAM
   `0x10000..0x103FF`, selecting a module whose ID equals that checksum.
4. `r3000_import` (`0x132F90`) recursively imports declared dependencies first,
   then writes the guest-to-host dispatch slots. Later writes to a slot win.
5. R3000 command 6 triggers identification/import; commands 3/4 handle
   invalidation/deceleration. This is lifecycle machinery, not a feature
   classification.

All game records declare these **nine** SDK dependencies:

```text
acc_kernel,acc_libc2,acc_libcard,acc_libcd,acc_libetc,
acc_libgpu,acc_libgte,acc_libpad,acc_libspu
```

The executable also contains `acc_libsnd` and `acc_libpress`. Presence is not
activation: neither is in the MGS dependency list. Their nested selectors
have not been inventoried here.

### SDK service families and nested dispatch

| Module | Registered rows | Inspected R9 selector slots | Purpose |
|---|---:|---:|---|
| `acc_kernel` | 24 | 64 | BIOS/kernel, heap, callbacks, files/cards and trap vectors |
| `acc_libc2` | 1 | 18 | C-library utilities |
| `acc_libcard` | 19 | 14 | Memory-card protocol and filesystem operations |
| `acc_libcd` | 12 | 35 | CD commands, status, synchronization and transfers |
| `acc_libetc` | 6 | 14 | VSync, callbacks and interrupts |
| `acc_libgpu` | 18 | 41 | GPU packets, images and display/draw state |
| `acc_libgte` | 1 | 41 | Geometry/vector/matrix operations |
| `acc_libpad` | 5 | 13 | Controller initialization/polling |
| `acc_libspu` | 6 | 27 | Audio registers and transfers |
| `acc_libsnd` | 1 | Not inventoried | Additional sound-library dispatcher |
| `acc_libpress` | 1 | Not inventoried | Compressed-image/MDEC dispatcher |

The nine inspected arrays contain **267 slots: 191 non-null and 76 null**.
These are selector slots, not 267 distinct implemented operations. Registered
traps and vector slots can share handlers; BIOS A0/B0/C0 processing has further
internal dispatch.

The normal selector wrappers report invalid/null selectors and signal a CPU
error. The card wrapper additionally handles selectors `0xA0A7..0xA0AA` through
a separate guest continuation. Merely indexing the normal arrays would miss
that path.

### Supplemental records: stock versus MGSM2Fix

The eleven supplemental records have names such as
`mgs_integral_disc1_r3000` and `mgs_sm_r3000`. Their checksum IDs match the
corresponding primary records.

The observed stock registration path registers the primary payload and its
declared count; `load_user_module` does not iterate adjacent payloads, and
`r3000_import` (the only importer, and the only site of the
`cpu->segs[si] != cpu->noacc_seg` assertion) reads only the record it is
given. The supplemental records have no code references, so stock never
installs them.

The [MGSM2Fix module cloner](../../src/machines/psx.cpp) matches this: it
clones only the primary record. (Earlier 4.0 development builds appended an
adjacent supplemental table, which made VR US, VR JP, Integral, Italy, France,
UK, US and Japan use the ungated supplemental handlers below; that was
removed.)

The two differing slots are `DG_TransObj` and `DG_InitRVector`. Their
supplemental targets call the high-precision helper unconditionally, whereas
the primary wrappers fall back to guest code when `highp` is off. The
effective stock handler is the primary one.

## Coverage and confidence

| Primary table | Checksum ID | Rows | Unresolved | Tentative |
|---|---|---:|---:|---:|
| `mgs_r3000_vr_eu` | `7C1C0604` | 1,016 | 201 | 55 |
| `mgs_r3000_vr_us` | `852CC462` | 1,012 | 188 | 7 |
| `mgs_r3000_vr_jp` | `8020ADBB` | 1,009 | 110 | 4 |
| `mgs_r3000_int` | `7FD6F607` | 1,036 | 3 | 0 |
| `mgs_r3000_es` | `63B21C41` | 1,038 | 416 | 165 |
| `mgs_r3000_de` | `66AEFE85` | 1,038 | 359 | 164 |
| `mgs_r3000_it` | `67AEE2C9` | 1,038 | 417 | 165 |
| `mgs_r3000_fr` | `65AF35FD` | 1,038 | 358 | 164 |
| `mgs_r3000_uk` | `5FB57AB9` | 1,038 | 358 | 165 |
| `mgs_r3000_us` | `B20744CD` | 1,038 | 360 | 141 |
| `mgs_r3000_jp` | `77C8ED13` | 1,037 | 368 | 135 |

Across **all registration rows**, including repeated supplemental entries:

| Confidence | Rows | Meaning |
|---|---:|---|
| `source-owned` | 995 | Original Integral symbol interval identifies the containing source function; no claim of semantic equivalence |
| `family` | 6,207 | Inspected native mechanism/SDK role or unambiguous structural family correspondence |
| `tentative` | 1,165 | Long opcode-only family correspondence; operands/registers/addresses are not preserved |
| `effect-only` | 12 | Stage-conditioned bypass effect known; motivation unresolved |
| `unresolved` | 3,138 | No sufficiently unambiguous supported attribution |

Integral source intervals come from FoxdieTeam's matching decompilation,
commit `7964de7fd2e9e8276a6307d59fc7a0cdf96aae21`. The manifest pins the
original symbol-list SHA-256. Ambiguous static names are not resolved by
choosing an arbitrary same-named C definition.

For other releases, the analysis uses original regional RAM snapshots,
normalized native instruction shapes and original MIPS instruction windows.
The stronger channels preserve more operand information; their candidate
function sets must agree before a family is assigned. Longer opcode-only
matches are separately labelled tentative. Conflicting candidates, short
generic fragments and unavailable/blank guest windows are not promoted to
verified identities. No guessed region-wide address delta is used.

All **eleven representative boot snapshots** were decoded and independently
matched the module-identification checksum. This is not a new per-disc
validation of all 19 images, nor proof of compatibility with relocated mods.

## Executable identity and verification

The installed executable SHA-256 is:

```text
67596d1860991d98a76fadff9558564e8e2b19472adcc324288d39c10bd61079
```

IDA's stored input SHA-256 is different:

```text
e320062847ec71a52292e9931bcf2ee33ea6586429ecb2a38e567ab37b66c373
```

That discrepancy was not ignored or treated as whole-file identity. The
installed PE was independently parsed: **all 33 records, 11,517 mappings,
dependency properties and nine SDK selector arrays agree**. In addition,
the **complete extents of all 10,613 registered native handlers** match IDA's
bytes after applying the PE's DIR64 image-base relocations. There were zero
handler mismatches. This establishes the registered code used by the
catalogue, not an explanation for the historical whole-file hash difference.

Run structural checks without game data:

```powershell
python tools\integral-english\verify_native_accelerators.py
python -m unittest discover -s tools\integral-english -p test_native_accelerators.py
```

Verify against an installed executable:

```powershell
python tools\integral-english\verify_native_accelerators.py --exe "F:\MGS1\METAL GEAR SOLID.exe"
```

The verifier fails on executable/catalogue hash drift, missing/extra records,
changed guest/host mappings, properties or SDK selectors. It does **not**
independently reproduce reverse-engineered intent, source correspondence or
the comparison with the private IDA database.

Only original descriptions, identities and metadata are published. No
extracted executable bodies, decompiler output, game source, RAM images or
artwork are included.

## Implications for Ketchup v2

**Recommendation: treat native acceleration as a separate compatibility
layer, not another set of relocatable RAM patches or one blanket toggle.**

1. Keep bootstrap, SDK services and shared command/input integration separate
   from replaceable translated blocks. Blindly disabling every handler would
   also remove initialization and collection behavior.
2. Treat HD fonts, controller glyphs, achievement events and native rendering
   interventions as distinct policy groups. They can be additive hooks that
   continue guest execution, rather than replacements of the guest routine.
3. A later mod-aware acceleration policy must validate the original guest-code
   dependencies and safe fallback for each affected family. The startup
   checksum examines only `0x400` bytes, so it cannot establish that the rest
   of a modded program still matches its native replacements.
4. Do not use individual changed bytes, guessed containing functions, or this
   catalogue's tentative/unresolved rows as automatic invalidation boundaries.
   Interior entries, inlined behavior, continuation PCs and data-layout
   dependencies need explicit treatment.
5. The effective handler, not just its primary table name, determines the
   behavior being controlled; supplemental records are not installed.

The existing `[Official Patches]` controls select patch-table descriptors;
they are **not controls for this native catalogue**. For example, skipping
dedicated guest achievement patches does not automatically suppress native
achievement-byte interceptors. No new toggles or runtime invalidation policy
are introduced by this report.

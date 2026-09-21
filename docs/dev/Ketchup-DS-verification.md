# Ketchup native DS bundle packages

Current executable/module admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Build hashes/RVAs below are offline evidence, not live pins. Glyph bindings retire with the title DLL.
Guest bundle/index/message identities remain strict.

## Status and boundaries

The opt-in adapter targets the inspected **Dominus x64** build:

| Title | Mod directory | Manifest `target.game` | Cache directory |
|---|---|---|---|
| Dawn of Sorrow | `mods\DRA01DS` | `dawn-of-sorrow-ds` | `ketchup-cache\ds\dra01` |
| Portrait of Ruin | `mods\DRA02DS` | `portrait-of-ruin-ds` | `ketchup-cache\ds\dra02` |
| Order of Ecclesia | `mods\DRA03DS` | `order-of-ecclesia-ds` | `ketchup-cache\ds\dra03` |

The prior fixed-length multi-title build passed scoped native-load, cold/warm-cache,
cross-title loading, soft-reset and same-package save-state smoke tests,
including state restoration after application relaunch. Each title disabled
individually, all packages disabled, backend disabled and restored warm loading
also passed. Lifecycle/gameplay results are user-observed; logged operations
and route masks are independently checked below. These results cover the
supplied proof packages and pinned build, not arbitrary mods or resource growth.
Five selected invalid Dawn-package cases also pass scoped live rejection
isolation: Dawn's whole stack is rejected while valid Portrait/Order routes
remain active, including return to Dawn. Rejections originating in the other
titles are not separately live-tested.
The bounded-growth build additionally passed scoped live cold/warm loading
and user-observed same-stack state smoke checks, including relaunch, with
unchanged Portrait/Order outputs. See the recorded growth acceptance below.
The later visible-glyph follow-up below also passes scoped growth
disable/restore, explicit Reset and return-to-Dawn acceptance.

This is a resource-local backend, not an NDS ROM patcher. It prepares
`files.bin` and `files_info.psb` together before title initialization, then
redirects the collection's native host file service to the verified pair.
No bulk game data passes through Squirrel.
The separate, explicitly opted-in [language-menu proof](#bounded-dawn-language-menu-glyph-proof)
also prepares a pinned Dawn message payload in the same cache transaction.
Its native selector/lifetime hooks have offline coverage and scoped live
marker, Reset, warm-process, title-return and disable/restore acceptance.

Current supported actions:

- PPF3, IPS, IPS32, BPS and xdelta/VCDIFF, using byte offsets **within an
  existing indexed resource**, not offsets in the entire bundle.
- Sequential patches within a resource; each action sees preceding actions.
- Multiple packages with normal shared IDs, dependencies and enabled flags.
  Two enabled packages for the same title cannot claim the same resource,
  even identically. Different titles have independent selections.
- Append-only bundle relocation. Original bytes remain untouched; patched
  copies are appended at 16-byte boundaries and selected index offsets change.
  The bounded font-growth contract also updates the selected entry's length.
  All other entry paths, order, string IDs, offsets and lengths stay unchanged.
- Optional `ds_text` for five verified Dawn 12px language-menu labels.
  This is fixed-length English message editing, not general text/Unicode support.

**Individual resource lengths remain unchanged unless the exact
[Dawn WIN Latin12 contract](#bounded-dawn-win-latin12-growth) is selected.** The bundle itself can
grow without moving its original contents or distributing a shifted-tail
patch. This is intentionally not arbitrary per-resource growth: some native
consumers derive capacity from dimensions, add workspace or copy into
caller-supplied guest allocations. A size-aware caller alone does not certify
other consumers or guest-heap limits.

New resource paths/compiled IDs, raw NDS images, `bindata.psb`, SDAT changes,
PSX resource recipes and GB trap metadata are outside this adapter's scope.
Defaults remain `[Ketchup] Enabled=false`; Win32 does not install this native adapter.

## Pinned inputs

All SHA-256 hashes are over complete files. These are compatibility checks,
not claims that other revisions are unsafe.

| Input | SHA-256 |
|---|---|
| `game.exe` | `e6fa885f560c8a47640ff8df4de3ce4a938c8053eb11a90a7b65f5ebf1ab6b64` |
| `emu_integration.dll` | `9c9122b0ef26fc9cb0d53ddb859d340a5f42e50021d793169119fc99a073894f` |
| `dra01.dll` | `52e20914e3668ed3e88bc858540292d52fcf6ed3dff6f461ac49b53fa2f9cd6e` |
| `windata\alldata\dra01\data\files.bin` | `b620734851eb4683554567c03d5b348f55d38df8c44ec5a6de26a76b910f170c` |
| `windata\alldata\dra01\data\files_info.psb` | `16e7c5faa8656ba4bebac1ea5f75787a85c12cd01504c9bce0ad27e99c010ff4` |
| `dra02.dll` | `ffefa1109a43fa7a019a80ee16c6f287884302c8cbb921d361f595e730c38744` |
| `windata\alldata\dra02\data\files.bin` | `02cc9838e6b6122e45c1583ee489b5930a285754ab47ea59845382b0afb82f59` |
| `windata\alldata\dra02\data\files_info.psb` | `b682fd98bea8f8d4b1a2f1a1d3ea60ce19b497489e0d49d946bee25662bcc887` |
| `dra03.dll` | `2e47dbc5f5f1eb886ca00502f1d007f9d68c591bb08a32c54b10926cf6a25c96` |
| `windata\alldata\dra03\data\files.bin` | `c5b7affde9de5c73ba970252ce7e2fd02ae9300ec71fd081ad505143bdb60fe3` |
| `windata\alldata\dra03\data\files_info.psb` | `d4c3f2f167f40b6802a78c2362a0d2c554b35a205d90fca41fd0032a2bb26d73` |

Each index is unencrypted PSB v3. Source identity is the SHA-256 of this ASCII
string, with no newline:

```text
Ketchup ds-files source v1:<bundle SHA-256>:<index SHA-256>
```

| Title | Original bundle bytes | Original index bytes | Indexed entries | Source-pair identity |
|---|---:|---:|---:|---|
| DRA01 | 12,387,888 | 67,321 | 1,523 | `9e8feaba64decc5decb998e2f151e083c8183e8ccb05745e3392739688eb9a4a` |
| DRA02 | 24,466,224 | 135,635 | 2,968 | `326cac0e10f405c9e0c693c1839ff20eb53c9cb1c495a40538da7166c584a330` |
| DRA03 | 20,812,480 | 116,711 | 2,607 | `16277f58f9b019f5d29b55fe9f8dd89ff95e700de4695e4edfcca5c60c87bb25` |

Both manifest source and baseline pins use the title's pair identity. There are no
reconstructed built-in edits at this native host-file boundary.

## Installation and manifest

With the collection closed, install each package as an immediate child of
the matching title directory in the table above, then manually enable:

```ini
[Ketchup]
Enabled = true
```

Keep existing INI settings and back up the installed ASI/INI and saves before
testing. Do not copy a replacement INI over personal settings.

Each relocation proof contains only `ketchup.json` and a 24-byte `proof.bps`.
The DRA01 example is unchanged:

```json
{
  "version": 1,
  "id": "relocation-proof",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "ds-files",
    "game": "dawn-of-sorrow-ds",
    "source_sha256": "9e8feaba64decc5decb998e2f151e083c8183e8ccb05745e3392739688eb9a4a",
    "baseline_sha256": "9e8feaba64decc5decb998e2f151e083c8183e8ccb05745e3392739688eb9a4a"
  },
  "requires": [],
  "patches": [],
  "resources": [
    {
      "path": "/sc/f_maf00.dat",
      "patches": [
        {
          "format": "bps",
          "file": "proof.bps",
          "sha256": "e920ca64568f1700ce1ac1be1291b88127ff24994077fd4d23c7dca8a3d21be9"
        }
      ]
    }
  ]
}
```

The top-level `patches` array must be empty. Every resource needs a
nonempty `patches` array, and binary assets use package-relative paths with
SHA-256 pins. Logical resource paths are case-sensitive printable ASCII,
2-240 bytes, beginning with `/`, without backslashes, colons, whitespace,
empty segments, `.` or `..`.

Discovery, disabled-manifest validation, asset verification and dependency
ordering use the [shared package mechanism](Ketchup-v2-verification.md#native-mod-packages).
Limits per title include 128 package directories, 1,024 resource edits and
1,024 binary actions across its selected stack, 256 MiB of combined
assets/expanded writes, a 256 MiB compiled bundle, a 4 MiB index and 16,384
indexed entries.

## Native ownership, index and cache

- Host callback RVA `0x3FA10` receives Windows x64 varargs in 8-byte slots.
  Only operations 4-7 for the exact paths `<title>/data/files.bin` and
  `<title>/data/files_info.psb` are redirected, with `<title>` equal to
  `dra01`, `dra02` or `dra03` and only when that title prepared successfully.
  Output pointers, status,
  decompression flags, range arguments and synchronous completion remain
  native. Backup operations, inactive titles and unrelated resources are untouched.
- Operation 5 still returns the native parsed PSB object, not a raw buffer
  pretending to be that object. Native workers retain allocation/destruction;
  Each title retains its own bundle/catalog ownership.
- The rewritten index retains original name/string/chunk sections and appends
  a canonical root tree. Only the header root offset and Adler32 change.
  Inspection of host constructor/header initialization at RVAs `0x1ADF60`,
  `0x1AE250`, `0x1AE2E0` and `0x1AE560` found no requirement that the root
  precede the original empty chunk-data section. Header initialization takes
  the root directly from header offset 36.
- Cold preparation writes both payloads and a receipt into an exclusively
  created pending directory, then publishes the whole directory atomically.
  A competing writer's pending directory is not reused or removed.
- Generations live under `ketchup-cache\ds\<title>\<key>`. Keys cover the
  compiler version, target identities, ordered manifests and verified assets.
  Warm loads check the receipt, complete-file hashes and relocation invariants.
  Missing/corrupt generations reject explicitly, rather than silently rebuilding.
- Read-only handles prevent payload modification/deletion while interception
  can use them. The hook is destroyed before those handles and path strings.
  Both locked payloads are re-read and compared before hook activation.
- Native file opening uses `CreateFileA`. Preparation rejects lossy ANSI
  conversions, DBCS characters that native separator normalization would
  corrupt, and paths that the native ANSI API cannot actually open, including
  unsupported path lengths. These failures leave original loading unchanged.
- Unsupported builds, invalid packages and preparation/hook errors log an
  explicit rejection and retain original loading. There is no DS-to-Squirrel
  fallback and no partially installed bundle/index pair.
- Preparation is isolated per title: a bad selected DRA02 package, for
  example, leaves DRA02 original while valid DRA01/DRA03 pairs can still be
  routed. A common host/integration pin or hook failure rejects the common
  adapter. Missing folders or no enabled packages skip that title's source
  hashing/cache reads entirely; an all-disabled existing folder logs that
  original loading is unchanged.
- Fixed-length Dawn's compiler salt, manifest representation and cache keys are unchanged.
  The existing installed proof key
  `38bcfa66eb7571ce9441d1207ff6a4ffe3539923032a9c88b196c5fa89cdb91c`
  is explicitly pinned by the real-source regression. Explicit growth uses a
  separate compiler namespace and cannot alias the fixed-length generation.

Keep packages unchanged until the process exits. `[Ketchup] Enabled` off or no enabled
package leaves original DS loading in place; cache files can remain on disk.
Do not distribute generated caches: they contain original game data.

## Exact relocation proof

The proof relocates an unchanged existing 8 KiB UI resource,
`/sc/f_maf00.dat`, compiled native ID 712 / type 1. The inspected caller
at DRA01 RVA `0x2B6C0` passes this resource through
`Dra01_LoadResourceToGuest`; its existing 8 KiB capacity is preserved.
This avoids assuming that a platform-specific font is used on Windows.

| Property | Expected |
|---|---|
| Resource length | 8,192 bytes, unchanged |
| Original offset | 7,223,856 |
| Appended offset | 12,387,888 |
| Compiled bundle length | 12,396,080 |
| Compiled index length | 152,637 |
| Compiled bundle SHA-256 | `1e4fe5d3a6d0974adbf49279fabb9b8c507eb8b9718237a40cbdda9aba1e4397` |
| Compiled index SHA-256 | `78447dee58e8591d6e6aad44cc8b3dc64c87b6ea1ee89455600aff85bac4a97a` |

All 12,387,888 original bundle bytes and all other 1,522 index entries remain
exactly unchanged. The BPS is an identity SourceRead, not a copy of game data.
**There is no intentional visible change.** Successful preparation alone
does not prove live native consumption or gameplay correctness.

## Bounded Dawn WIN Latin12 growth

This is one explicit exception, not a general resource-size override.
Only `dawn-of-sorrow-ds` and `/font/LD_font_u12_WIN.DAT` may select it.
The original resource is compiled ID 8 / type 4096, offset 3,449,536,
6,032 bytes, SHA-256
`f40db48fdc28635ea91a3cf3149a3304611a8ae69929ab87bae0b9851b0c9f68`.
The pinned inputs above remain mandatory in the native adapter.

The version-1 resource entry is:

```json
{
  "path": "/font/LD_font_u12_WIN.DAT",
  "growth": "dra01-latin12-256",
  "patches": [
    {
      "format": "bps",
      "file": "growth.bps",
      "sha256": "53e71e56dbd550a83bb8f6831537c7db4a4994d8f2d09289da48bd80e4b46e94"
    }
  ]
}
```

Use the same Dawn target/source/baseline shape as the relocation example.
Omitting `growth` retains fixed-length behavior. Unknown contracts, non-string
values and use on another title/path reject explicitly.

- The only permitted final size is **6,656 bytes: 256 records of 26 bytes**.
  Intermediate actions may retain 6,032 bytes or reach 6,656, but cannot
  shrink after expansion, leave a partial record or choose another capacity.
- Preserve both header bytes of every original record. These headers are
  not a simple sequence of slot IDs. Added records must carry the big-endian
  labels 232 through 255. Bitmap bytes may change; records contain no pointers.
- BPS, xdelta and IPS/IPS32 with explicit target-size footers can expand the
  resource. PPF3 can edit the expanded result but cannot independently
  declare a new length. Subsequent actions see the current expanded bytes.
- Structural checks apply after each action, to the final result, and to
  warm-cache contents, even when a corrupt payload has a matching receipt.
- No new resource IDs, Unicode/text mapping, language aliases, Japanese/small
  font growth or Portrait/Order font growth are enabled.

### Stock text-selection boundary

The low-level renderer's 256-slot footprint is not a stock text encoding.
The inspected Latin text dispatcher (`0x27DE0`) treats `0xE0` through `0xFF`
as controls. Selectors `0xEB` through `0xFE` enter the icon mapper (`0x29260`),
which chooses existing two-record button icons rather than literal glyph
slots. In particular, the default mapping is `192 + 2 * (selector - 0xEB)`,
covering slots 192 through 231, including the second icon halves.
Simply inserting `0xFF` does not select the proof's appended X.

The inspected text callers pass normal dispatch mode; the literal-mode bit
`0x80` is used internally for the second half of an icon. Dialogue processing
(`0x737C0`) also recognizes controls before calling the glyph dispatcher.
Consequently, patching the low-level glyph reader alone would not establish
a usable literal-glyph text contract.

The main string lookup (`0x203F10`) reads native decoded tables loaded from
the separate `dra01/data/message.psb` by `0x203890`, not an indexed text entry
in `files.bin`. Ordinary resource packages do not redirect that file.
A visible appended-glyph text mod therefore needs separately verified
message-table support and a bounded selector/encoding extension. Neither is
enabled by `dra01-latin12-256`; the existing growth proof certifies storage
capacity and the low-level reader, not new text-code assignments.

### Native capacity and ownership evidence

These are DRA01 RVAs in the pinned DLL:

| Path | Evidence |
|---|---|
| `0x9400` size query, `0x6F5B0` heap loader | Query indexed bytes before allocating/loading this type-4096 font; no type-4 workspace is added. |
| `0x6F720` release | Original native tracked allocation/free remains responsible for the font. |
| `0x5EB90` scratch fallback | Main font starts at scratch + `0x3400`; 6,656 bytes end at `0x4E00`, below fixed graphics slots beginning at `0xE400`. |
| `0x279F0` non-Japanese renderer | Uses `26 * uint8(character)`, then reads twelve two-byte rows; 256 records cover its entire selector footprint. |
| `0xA860`, `0x212790` scratch/state paths | Initialize and serialize the existing 3.5 MiB native scratch arena and its heap metadata. |

The smaller-font loader does not select this ID. Other inspected fixed 8 KiB
copy paths also contain the expanded font. No allocator replacement,
font-allocation lifetime hook or custom state serializer is introduced by growth alone. This static
evidence does not replace the live lifecycle checks below.

### Tiny growth proof and exact outputs

The exported `DRA01DS\latin12-growth-proof` package contains a manifest
and a **650-byte BPS**: SourceRead of all 6,032 original bytes, then 624
generated bytes. Added slots are blank except slot 255, a generated 12px X.
No original glyph bitmap is distributed. Existing glyphs are unchanged and
the proof does not make normal text request the added slots.

| Property | Growth proof alone | With existing Dawn UI relocation proof |
|---|---|---|
| Font appended offset / length | 12,387,888 / 6,656 | 12,387,888 / 6,656 |
| UI appended offset / length | Unchanged original entry | 12,394,544 / 8,192 |
| Bundle bytes | 12,394,544 | 12,402,736 |
| Index bytes | 152,637 | 152,637 |
| Bundle SHA-256 | `1f5a4dc0c8ef9cd5cd3e6ed44786df5269a947df153075cc232e086e27e63917` | `ebf4b6c84dab3329aafe79865301b6fe159120a82454905b121b19912921a8b7` |
| Index SHA-256 | `e13ce0f3c56528f7c15a195536ab9df4f9ef9a7f78ba2dff772da048f9fa64dd` | `a053715b0390477ca71ee347cb5221fec06a861ef95d27ee063877fed3b88d78` |

The unchanged original bundle prefix and every unrelated index entry are
checked against the source. The exported standalone proof's cache key is
`42d0e43e7d733b54ac7a4b1c875ba5cfbf35cb36776f6d3e5b71dad0e6cbdb4e`.
Its BPS SHA-256 is shown in the resource entry above; the expanded font digest is
`d7db1c37d3bfd2c38483ca8411510acac9f7dc9466270db99f60711023b39ae3`.
The combined stack has a different generation; do not use the standalone
key to identify it.

### Growth build and manual acceptance

Both Release ASIs were built without deployment:

| Build | SHA-256 |
|---|---|
| x64 `MGSM2Fix.asi` | `f3851ff8a185e96adcda957ee5d1dba1a6ec31633f3efd71b4b82beead6eeae1` |
| Win32 `MGSM2Fix.asi` | `6a203d4f4a44644f074d0b940bd5fdb75b6c8f022d4c82b0c77fc3b749a2bd13` |

**Use x64 for Dominus. Scoped live acceptance is recorded below.** No installed
ASI, settings, packages, caches or saves were changed for the original handoff.
Retain this protocol for future builds and the remaining growth-disable check.

1. Close the collection. Back up the installed ASI/INI and saves. Manually
   install the new x64 ASI and copy only the growth proof folder into
   `mods\DRA01DS`, alongside the existing `relocation-proof`.
   Leave the Portrait/Order proofs and `[Ketchup] Enabled = true` unchanged.
2. Select a **non-Japanese language** so Dawn's main-font path selects WIN
   Latin12. Fresh-boot Dawn, inspect menus/text and continue gameplay across
   areas. Expect existing text to look unchanged; slot 255 is not normally
   selected. Preserve a `growth-cold` log.
3. Require two Dawn packages / two relocated resources, a newly created
   generation and the combined output sizes/hashes above. Require completed
   native bundle/PSB requests, but do not interpret those outer callbacks as
   proof that a specific font allocation or glyph was used.
4. Use **new disposable states for this package stack**. Check save/load,
   soft reset, restoration and continued gameplay. Fully quit, relaunch
   unchanged, require a warm hit with identical hashes, then restore a state
   from this same stack and preserve a `growth-warm` log.
5. Visit Portrait and Order and return to Dawn; their output identities
   should remain unchanged. Close the collection, disable only
   `latin12-growth-proof`, relaunch, and require Dawn's original one-resource
   proof generation/key again. Do not load growth-stack states while it is
   disabled. Re-enable it only with the application closed.

The offline harness executes the unmodified stock renderer for all 256 slots,
including the X, with a no-access page immediately after the font and output
canaries. It compares all 24 packed output words against an independent
forced-12px reference calculation. This certifies the inspected reader's
bounded accesses and output in that harness, **not live font consumption,
whole-game initialization, state compatibility or arbitrary font content**.

### Recorded bounded-growth smoke acceptance: 2026-10-24

The user reports that the requested checks are done and "seems fine".
`MGSM2Fix-1st.log` and `MGSM2Fix-2nd.log` were inspected read-only, along with
the installed ASI, current configuration/manifests and the combined cache.
The installed ASI matches the growth-build x64 SHA-256 above. Both logs
report `NativeDS=true`, the three expected source identities and a host hook.
Dawn selects **two packages / two relocated resources**; Portrait and Order
retain one package / one relocation each.

The first process starts at 21:39:26.162 local time (BST / UTC+1); the second
starts at 21:41:31.932. Every enabled-title report has the exact expected
bundle size and both output hashes:

| Title | First process | Second process | Completed native buffer/PSB pairs: first / second |
|---|---|---|---|
| DRA01, growth + UI proof | Created, 325.7 ms | Hit, 28.2 ms | 2 / 2 |
| DRA02, unchanged UI proof | Hit, 470.9 ms | Hit, 53.0 ms | 0 / 2 |
| DRA03, unchanged UI proof | Hit, 539.2 ms | Hit, 45.0 ms | 0 / 2 |

These are package/cache preparation intervals, not total startup time;
module/source verification is outside that timer. Every buffer completion
has a matching PSB completion. The second run visits Dawn, Portrait and
Order; neither startup preparation nor the first run's unvisited routes
are counted as title consumption.

The persisted combined generation is
`6f2fa7f53e9920beaa6653b322bbd70e0446622eb2537f5366eea56945431543`.
Its 12,402,736-byte bundle and 152,637-byte index match the combined goldens
above; its receipt carries the matching key, source identity and hashes.
The actual 6,656-byte font slice at offset 12,387,888 also matches
`d7db1c37d3bfd2c38483ca8411510acac9f7dc9466270db99f60711023b39ae3`.
This checks the expanded bytes, not just the outer bundle size or a log message.

The logs report `eng` item strings and USA Dawn. The first run records
`Save completed.` at 21:40:22.440, followed by `Loading save data.` and
restart callbacks at 21:40:32.698 / 21:40:32.818. The relaunched process
records `Loading save data.` and callbacks at 21:41:58.071 / 21:41:58.168.
These corroborate state-operation paths; successful visual restoration,
controls and gameplay remain user-observed. Restart callbacks following
state loading and `menu reset _rotate` are not independent soft-reset evidence.

Both logs contain no warning/error/critical severity entries or DS
rejections. Current settings remain `NativeDS=true`, with both Dawn proofs
and the Portrait/Order proofs enabled. No installed files, settings, mods,
caches or saves were changed during inspection.

This closes the scoped growth-stack native-load, cold/warm-cache,
three-title loading and user-observed same-stack state/relaunch smoke
milestone. These two logs do **not** show a growth-disabled process returning
to the legacy Dawn generation, a return to Dawn after the other titles, or
font-level allocation/glyph-read instrumentation. Growth-specific disable
isolation, selected invalid-package rejection, independently identified soft
reset, cross-package state compatibility, arbitrary growth and explicit clean
shutdown are not certified by this evidence. The older fixed-length stack's
separate reset/disable acceptance remains historical.

## Bounded Dawn language-menu glyph proof

The separate opt-in `dra01-latin12-literals-v1` contract makes an appended
glyph reachable through ordinary 12px text rendering. It requires the expanded
Dawn WIN Latin12 font in the **same selected transaction**. The font-growth
contract alone still changes no text encoding or native hook behavior.

Add this top-level object to a normal Dawn resource package:

```json
"ds_text": {
  "contract": "dra01-latin12-literals-v1",
  "source_sha256": "856787a8e1a172cc1d9eb14a6961416cc1e015c580d3a61cde1b67d5090531c0",
  "edits": [
    { "string": 1138, "character": 0, "glyph": 255 }
  ]
}
```

The source pin is for the complete original 907,312-byte
`windata\alldata\dra01\data\message.psb`, independently of the existing
bundle/index source pin. Only string IDs **1138 through 1142** are accepted:
the native five-language menu uses these IDs through the 12px dispatcher at
`0x57DE0`. Other IDs/consumers, small fonts and Japanese text are not enabled.
There may be 1-128 unique edits, with glyph slots 232-255. `character` is a
zero-based word offset within the string's initial plain-literal prefix;
edits at or beyond a control, its arguments, or the terminator reject.
Only one selected package may own `ds_text`.

Preparation preserves the entire PSB except the selected two-byte words.
Its English chunk is at offset 240,220, length 160,875; native PSB getters
verify that `us_en` and `eu_en` share that chunk. Other language chunks,
metadata, offsets, lengths and message headers are unchanged.

### Selector and ownership boundary

The compiler writes words **`0x0100` through `0x0117`** for slots 232-255.
All pass the existing menu/dialogue control masks as ordinary characters.
The pinned five Latin message tables contain no existing words in that window.
Only the 12px reader translates them, after control dispatch; measurement
and drawing therefore use the same selector. Existing 8-bit codes, icon
pairs, controls and Japanese-region interpretation are unchanged. These
are explicit Ketchup tokens, not Unicode character assignments.

Native message vectors, font buffers, allocations and state serialization
retain their original owners. The font-reader hook instead follows the
**DLL's** lifetime: the pinned frontend loader at `0x299D0` frees its preceding
title DLL, so its old glyph hook is removed **before** that call and recreated
after a Dawn load. The DLL is not pinned in memory. All three Dawn routes
remain gated until the reader is ready; hook failure explicitly rejects
Dawn's transaction rather than publishing text without its selector.
Other prepared titles remain independent.

Text-enabled generations use a distinct compiler key and version-2 receipt.
The directory atomically publishes `files.bin`, `files_info.psb`,
`message.psb` and its receipt. Each payload is read-locked before native
publication. Warm-cache verification checks the exact allowed message edits,
even if corrupt message bytes have a matching receipt hash. Packages without
`ds_text` keep their old keys, two-file receipts and hook behavior.

The pinned module initializer at `0x1450` registers its machine interface;
message-table loading is in the later machine-creation path. The reader can
therefore be installed after the native DLL loader returns and before these
resource requests, without intercepting native font allocation.

### Exported visible package and offline checks

The harness exports `DRA01DS\latin12-visible-proof`: one manifest and
the existing **650-byte generated BPS**, without original game text/bitmaps.
It changes the first character of the English language-menu label to the
generated X at slot 255: **`Xnglish`**. Exactly two message bytes change,
at offsets 301,630-301,631, from glyph word `0x0025` to token `0x0117`.
It does not change a second, unverified menu consumer.
The exported manifest is 953 bytes; total package size is 1,603 bytes.

| Output | Value |
|---|---|
| Standalone installed-package cache key | `1768712696e0a9f3eed04f23db2522cb46927f00970dc9e6f2aa85ec1121e6c9` |
| Message bytes | 907,312 (unchanged) |
| Message SHA-256 | `42ff67f96839a19e8d1e9ecb6c73fe8a70c9f71f307479957ef274a81c608a91` |
| Standalone bundle/index | Exact growth-alone goldens above |
| With existing Dawn UI proof | Exact growth-plus-UI goldens above; same message digest |

The old `latin12-growth-proof` must be disabled: both packages own the font.
All three existing UI relocation proofs may remain enabled. Their presence
changes the stack key, so the standalone key above does not identify that stack.

Run the existing harness with:

```powershell
.\x64\ketchup-deps\Release\test_ketchup_ds.exe --literal-native "I:\Steam\steamapps\common\Castlevania Dominus Collection" "C:\new-visible-proof"
```

The export directory must be new. Strict x64/Win32 and x64 ASan checks cover
the schema/ID bounds, control-prefix rejection, exact output, cold/warm
standalone and stacked caches, message read locks, receipt-correct corrupt
messages and production rediscovery. On x64, the actual stock dispatcher,
width reader and production glyph hook select all 24 appended slots in
both normal and forced-width modes. Tile output matches explicit literal
rendering; an additional font with distinct added bitmaps rules out
equal-looking-slot mistakes. Native PSB getters agree on both English aliases.
The original three DS verification modes and shared package/cartridge
regressions retain their accepted outputs.

### Manual visible, reset and restore acceptance

**Scoped live acceptance passed on 2026-10-25.** The user first confirmed
`Xnglish` on the European Dawn language screen after switching from USA,
then reported completing the four follow-up checks recorded below.
This establishes visible selection of appended slot 255 and the supplied
stack's Reset, title-return, warm-process and disable/restore behavior.
Retain this protocol for regressions. Install/deploy/configure manually, with the
collection closed; retain backups and existing personal INI settings.
Both Release ASIs were built with deployment disabled:

| Build | SHA-256 |
|---|---|
| x64 (use for Dominus) | `ef62ea0c281b16bcb3946be5aa54b058a3cffea700bf9898ba50fc6aa07e387e` |
| Win32 (build regression only) | `7738be34210df7a4b4b0f79c06f00b8880d7f0ed135762da2cea0e22b9308416` |

At the initial handoff, the installed Dominus ASI was still the preceding growth build
(`f3851ff8a185e96adcda957ee5d1dba1a6ec31633f3efd71b4b82beead6eeae1`);
no installed packages, settings, caches or saves were changed for this handoff.

1. Install the new **x64** ASI and the exported `latin12-visible-proof`
   folder under `mods\DRA01DS`. Keep `[Ketchup] Enabled = true`, disable
   `latin12-growth-proof`, leave the three UI proofs unchanged, and remove
   any rejection fixture. Do not replace the whole personal INI.
2. Return to the collection's game-selection menu, open **Settings**, and
   change **Dawn of Sorrow's game version/region to Europe**. Launch Dawn
   afresh rather than loading a state. Its five-language selection is a
   **European boot screen, before the title menu**, not an option beneath
   `Game Start` or `Enemy Set Mode`. The USA version starts without it.
   With English active, the English entry should show `Xnglish`. If another
   in-game language is active, select English and Reset to revisit the boot
   screen. Do not confuse the collection's interface language with Dawn's
   game version. No save deletion is required by this test.
3. Record the marker, perform the collection's explicit **Reset**, and
   recheck it. Switch to Portrait and Order, then return to Dawn and recheck
   the marker: this specifically exercises DLL-hook removal/recreation.
   Keep the first-run log.
4. Exit and relaunch unchanged. Repeat the marker/reset/title-return check
   with a warm cache and retain the second-run log. A same-stack state
   round trip may use a disposable slot; do not overwrite valuable states
   or mix region/stack versions.
5. With the collection closed, disable **only** the visible package.
   The old growth proof stays disabled. Confirm the ordinary `English`
   label under the remaining UI-only stack; preserve that control log.
6. Close, re-enable the visible package, and confirm `Xnglish` after warm
   restoration and explicit Reset. Preserve this restored-run log.

Expect a literal-reader activation line for each Dawn DLL load and native
cached message-PSB completion alongside the bundle/index completions.
No warnings/rejections should appear. Logs establish routes/cache identities;
the marker, reset/state correctness and gameplay still require observation.
This protocol carries forward the remaining positive growth disable/restore
and explicit-reset gate without claiming that the earlier rejection logs
already established it.

### Recorded visible-glyph follow-up: passed

The user supplied `MGSM2Fix-A.log` through `MGSM2Fix-D.log` in the preceding
four-test order and reported completion. The installed x64 ASI hashes to
`ef62ea0c281b16bcb3946be5aa54b058a3cffea700bf9898ba50fc6aa07e387e`,
matching the build above. Visual marker/normal-label and post-Reset behavior
are user-observed; the following preparation/routing evidence is log-verified:

| Log | Check | Dawn packages/resources | Dawn cache preparation | Glyph activations | Dawn bundle/index/message completions |
|---|---|---|---|---:|---|
| A, 01:11:46 | Reset, Portrait/Order, return to Dawn | 2 / 2 | Hit, 31.8 ms | 5 | 5 / 5 / 5 |
| B, 01:14:13 | Unchanged-stack relaunch and title return | 2 / 2 | Hit, 30.4 ms | 5 | 5 / 5 / 5 |
| C, 01:16:24 | Visible package disabled; ordinary `English` | 1 / 1 | Hit, 203.4 ms | 0 | 5 / 5 / 0 |
| D, 01:17:54 | Visible package restored; `Xnglish` and Reset | 2 / 2 | Hit, 32.7 ms | 3 | 3 / 3 / 3 |

All four are warm-cache runs, not a new cold-cache creation test; preparation
times exclude source verification and total game startup. In A/B, both
Portrait and Order have two bundle/index completion pairs and their unchanged
UI-proof hashes. Dawn's reader reactivates and all three cached payload routes
complete on return. D prepares the other titles but does not consume them.

A records the explicit Reset confirmation at 01:12:20.831 and restart callback
at 01:12:21.466. C records the same pair at 01:16:47.830 / 01:16:48.398;
D records it at 01:18:16.636 / 01:18:17.104. B has no such explicit pair:
it establishes separate-process warm loading and title return, not an
independently logged Reset. Generic `menu reset _rotate` lines are not counted
as Reset evidence.

A/B/D select the exact combined goldens above. The persisted generation is
`bb9ecf272cbba1b484c40a4afd4592722536dd486cc01468440a8e5027588ba6`:
its 12,402,736-byte bundle, 152,637-byte index and 907,312-byte message payload
all independently hash to their expected outputs, and the version-2 receipt
has the matching generation key, source pins and output hashes.
C returns to the unchanged legacy UI-only generation
`38bcfa66eb7571ce9441d1207ff6a4ffe3539923032a9c88b196c5fa89cdb91c`.
Its two payloads and version-1 receipt also match the accepted goldens.
There is no literal-reader activation or cached-message redirect in C.

All four logs contain no warning/error/critical severity entries or DS
rejections. Informational save-slot probe failures are not treated as native
DS payload failures. No installed files, settings, mods, caches or saves were
changed during inspection.

This closes the supplied visible-growth stack's marker, positive disable/
restore, explicit-Reset and DLL title-return smoke gates. It does not certify
arbitrary glyphs/mods, Japanese/small-font growth, a new text-enabled save-state
round trip, cross-stack state compatibility, exhaustive gameplay or explicit
native teardown instrumentation. Prior growth-only and rejection results
retain their separately recorded scopes.

## Portrait and Order: independently verified contracts

The added IDA databases were inspected separately. Addresses below are RVAs
in the pinned title DLL, not offsets borrowed from Dawn:

| Native contract | DRA02 | DRA03 |
|---|---|---|
| Host-service varargs bridge | `0x3008B0` | `0x248500` |
| Bundle and index loading | `0x3014F0` | `0x2492B0` |
| Index-to-catalog conversion | `0x301260` | `0x249020` |
| Indexed resource copy | `0x77A0` | `0x107B0` |
| Guest resource loading | `0x18490` | `0x10F70` |
| Size/workspace query | `0x79E0` | `0x10B70` |
| PSB lookup / element / string / integer | `0x5AF0` / `0x5520` / `0x5130` / `0x5050` | `0x5580` / `0x4FB0` / `0x4BC0` / `0x4AE0` |

Both bridges forward Windows x64 varargs in 8-byte slots to the host callback.
Both loaders request a native buffer for `files.bin` with operation 4, copy
it into a native-owned vector, and free the temporary buffer. They request
the actual native PSB object for `files_info.psb` with operation 5, construct
their own path-to-offset/length catalog, then destroy the temporary PSB object.
Their original allocation, ownership and completion paths are retained.

The compiled resource tables are **not identical to Dawn's**. DRA02 and
DRA03 use 48-byte rows with paths at +18; Dawn uses 56-byte rows with paths
at +2. DRA02 has 2,488 compiled rows but 2,968 indexed entries; DRA03 has
2,607 of each. DRA02 adds guest workspace for type 4, while DRA03 uses type 8.
Both inspected copy routines copy the indexed byte count without a destination
capacity argument. These differences are why resource lengths remain fixed,
and why the adapter does not infer or create new native resource IDs.

### Tiny nonvisual proofs

Both new proofs relocate `/sc/f_com00.dat`, an existing type-1 UI resource:
compiled ID 410 in DRA02 and ID 371 in DRA03. Each BPS is a 24-byte identity
SourceRead. Every original bundle byte and every unselected index entry is
preserved; only the selected entry's offset changes. These do not intentionally
change graphics or text and do not certify live consumption by a particular
guest-resource caller.

| Property | DRA02 | DRA03 |
|---|---|---|
| Resource length | 8,192 bytes | 8,192 bytes |
| Original resource offset | 8,099,280 | 8,633,584 |
| Appended offset | 24,466,224 | 20,812,480 |
| Compiled bundle bytes | 24,474,416 | 20,820,672 |
| Compiled index bytes | 301,871 | 262,731 |
| Bundle SHA-256 | `727056e86afba3ed840d6c492519be144d8b061c1d832f78e7e1dd952c24fc2e` | `262ec6486ac96bd1d564057a66d3a4b2552694bd143d0f3f81e28bacef54c6f8` |
| Index SHA-256 | `362cafc8fbbe0ac083dd195fc7f3c6eacd7706fd6ef06537fca4887572a6a487` | `24f05e2d26de8feb6c05070e2a6a7ee0fc54ae77457b30b983f6159dfe4341c6` |
| BPS SHA-256 | `4a67bab1e4371c84a0a055c842c90e6b7daa3c1e77a3f57d28a798e4036a5274` | `929bb267719b2ac5a34cfba2fa48049a5fb741798aae1ffea342441e75156458` |
| Installed proof cache key | `a8803a39bbdb91fceff7733e2718e6ced3539ee47e35bd30500caa60fcc0639d` | `30e8c2d99032c00c730d0042eef62c486e8a54c77d6c26f1f4ba30321cf9e979` |

Use the matching title's `target.game`, source/baseline pair identity, resource
path and BPS digest in the same version-1 manifest shape shown above. The
exports already contain these complete, verified manifests.

## Automated verification

[The DS harness](../../tests/test_ketchup_ds.cpp) covers synthetic PSB round trips,
malformed headers/nested offsets/counts/string IDs/negative lengths/duplicate
paths, all five patch formats in one source-aware chain, size-change rejection
outside the exact font contract,
package conflicts and identity/digest checks. It also checks coherent
cold/warm caching, missing/corrupt payload rejection, competing-writer
isolation, payload sharing locks, native ANSI reopening and exact host slot
routing, including other-title/backup isolation.
Every combination of enabled/absent title routes is checked, including an
empty set, all three together, both payload kinds and operations 0-9.
The same five-format patch chain is compiled for each supported title, with
distinct cache keys and cross-title package rejection.
The font-growth suite additionally checks BPS/xdelta/IPS/IPS32 expansion
equivalence, five-format chaining after expansion, exact original/final
sizes, glyph headers, partial/shrinking/over-capacity rejection, wrong
title/path/contract, index-length tampering and receipt-correct corrupt
warm-cache rejection.
The data-free suite also builds five dependency-aware rejection fixtures.
Each must reject twice at its exact load/compiler stage and error, with both
valid Dawn generations already cached. It fingerprints every cache file and
directory, checks unaffected-title warm outputs and routes, disables each bad
fixture to recover the UI-only baseline, then restores the grown stack.
These exercise shared production discovery/load/cache/compiler/routing code;
they do not call the live host hook or prove the runtime's per-title catch
boundary without the manual runs below.

The optional real-source mode compares complete outputs against independent
Node goldens, verifies the untouched original prefix and every unrelated
entry, and on x64 executes **each title's own inspected PSB getters** for
every original and rewritten entry: **1,523 DRA01, 2,968 DRA02 and 2,607
DRA03 entries**, with the native v3 lookup mode.
It does not initialize the whole collection or exercise live catalog ownership.

Recorded passes: strict `/W4 /WX` x64 and Win32, fully instrumented x64 ASan,
and both Release ASI builds without deployment. Shared decoder/package/GB
ASan regressions pass; existing normal x64/Win32 regressions and real PSX
543-sector / GB growth-trap goldens also pass after the schema extension.
The ASan linker's existing LNK4302 debug-information advisory is nonfatal.
The full ASI retains existing shared-header conversion warnings.

Previously accepted fixed-length multi-title handoff builds (historical):

| Build | SHA-256 |
|---|---|
| x64 `MGSM2Fix.asi` | `a096dc0e9be598aa7b64345a625a864a820c15d34899046ebedfbdb8cd4132d2` |
| Win32 `MGSM2Fix.asi` | `2d2d49fce8ca1a807b216a45d5bf8b393e870b3679969f963cb281c7134d1933` |

These hashes identify the build used for the recorded multi-title/lifecycle
acceptance below, not the newer growth build above or the ASIs previously
installed for GB / initial Dawn acceptance.

Example PowerShell commands from the repository root, after configuring the
existing decoder dependency build with `KETCHUP_BUILD_CHECKS=ON`:

```powershell
cmake --build x64\ketchup-deps --config Release --target test_ketchup_ds
& .\x64\ketchup-deps\Release\test_ketchup_ds.exe
& .\x64\ketchup-deps\Release\test_ketchup_ds.exe --native `
    "I:\Steam\steamapps\common\Castlevania Dominus Collection"
& .\x64\ketchup-deps\Release\test_ketchup_ds.exe --growth-native `
    "I:\Steam\steamapps\common\Castlevania Dominus Collection"
& .\x64\ketchup-deps\Release\test_ketchup_ds.exe --rejection-native `
    "I:\Steam\steamapps\common\Castlevania Dominus Collection" `
    "$env:USERPROFILE\KetchupChecks\ds-rejection-proofs"
```

Real-source mode now checks all three titles. An optional final argument
exports all three tiny proofs to a **new** directory.
The harness reloads the exported files through production discovery and
compilation and requires identical verified outputs. No bundle/cache/game
payloads are exported. CI runs the data-free DS suite on x64 and Win32.
`--growth-native` instead checks standalone/stacked font-growth goldens,
native getters, stock glyph rendering on x64 and cold/warm cache loading.
Its optional new export directory receives only the growth manifest/BPS;
production discovery/recompilation must reproduce the standalone output.
The growth build passes strict x64/Win32 and x64 ASan DS, package and GB ROM
regressions, both real-source DS modes and both Release ASI builds.
`--rejection-native` runs the same negative/control matrix on all three
pinned source pairs and optionally exports the five tiny packages plus
`cases.json` to a **new directory outside the installation/mods**. Exported
manifest/assets are reloaded before the checks. Source bundles, indexes and
test caches stay in an exclusively owned temporary directory and are removed.
The rejection extension passes strict x64/Win32 and x64 ASan, including all
three real-source modes; prior title goldens and the stock glyph checks remain
unchanged. Only the harness/docs changed, so no new ASI build is required.

## Manual rejection-isolation matrix

**The five Dawn-targeted live rejection cases passed; evidence is recorded
below.** Retain this matrix for regressions and the positive growth
disable/restore and explicit-reset controls not covered by those five logs.
Use the existing growth-build x64 ASI (`f3851ff8...` above); no replacement ASI or decoder dependency is
needed. The exported fixtures are deliberately invalid and are not real mods.
They contain only manifests and BPS patches of at most 650 bytes, with no
original game glyphs. `cases.json` records the expected stage/error and actual
patch digest for each case; the wrong-asset case intentionally declares a
different digest inside its package manifest.

### Preparation and UI-only control

With the collection fully closed:

1. Back up the current manifests/settings and saves outside `mods`. Keep
   `[Ketchup] Enabled = true` and all three existing `relocation-proof` packages enabled.
2. Set **only** Dawn's existing `latin12-growth-proof` to `enabled=false`.
   Leave its files and both old cache generations in place. If it remains
   enabled, the size/header cases will reject for a resource conflict instead
   of the intended compiler error. Each bad fixture depends on
   `relocation-proof`; disabling that proof also invalidates the test setup.
3. Before installing a bad case, run Dawn -> Portrait -> Order -> Dawn.
   Expect normal gameplay, all three native routes and warm, unchanged UI-proof
   outputs. Dawn must report **one package / one relocated resource**, with
   the exact legacy bundle/index hashes above. Its expected generation is
   `38bcfa66eb7571ce9441d1207ff6a4ffe3539923032a9c88b196c5fa89cdb91c`.
   Preserve a log named
   `MGSM2Fix-reject-control.log`. This also checks growth-only disable and
   returning to Dawn after the other titles.

Do not load states across these package sets. Use fresh boots during all
negative runs, rather than loading a state from the enabled-growth stack.
Changing a folder name inside the title directory does not disable its
manifest; use `enabled=false` or move the package outside `mods`.
Reports identify outputs by their hashes, not by printing a generation key.
Keys here identify cache directories/receipts; a directory's existence alone
does not establish that the current run selected it.

### One bad package per process

For each row, close the collection and copy **only**
`<case>\DRA01DS\rejection-proof` into `mods\DRA01DS`.
The resulting directory is `mods\DRA01DS\rejection-proof`, alongside
the existing UI proof and disabled growth proof. Never install the export
root, all cases together, or an extra case-directory nesting level.
Before switching cases, move the previous `rejection-proof` entirely outside
`mods`; do not overlay files or leave a second enabled copy behind.

| Case / suggested log suffix | Required rejection stage | Exact expected cause after `[Ketchup] [DS] DRA01:` |
|---|---|---|
| `wrong-source` | Package load | `Package target/source/baseline mismatch: rejection-proof` |
| `wrong-asset-sha` | Package load | `Package DS patch SHA-256 mismatch: rejection-proof` |
| `invalid-growth-size` | Compilation | `Dawn Latin12 growth must produce exactly 256 complete bitmap records` |
| `invalid-glyph-id` | Compilation | `Dawn Latin12 growth must preserve original glyph IDs and label added slots` |
| `resource-conflict` | Package load | `DS resource target conflict: rejection-proof at /sc/f_maf00.dat` |

In **each** process, visit Dawn -> Portrait -> Order -> Dawn and observe
normal original Dawn loading and working Portrait/Order gameplay. Preserve
the log as `MGSM2Fix-reject-<case>.log`. Require:

- The exact cause above, followed by
  `[Ketchup] [DS] DRA01 transaction rejected; original loading is unchanged.`
  A different failure, missing dependency or missing asset is **not a pass**.
- **No** `Native adapter enabled for DRA01` report and **no** cached native
  buffer/PSB completion lines for Dawn, including on return to Dawn.
  Its valid UI package is rejected with the rest of the title's stack;
  the old UI/growth caches must not silently become a fallback selection.
- DRA02 and DRA03 still report their unchanged one-package/one-resource warm
  outputs and complete their own native buffer/PSB requests. The common host
  hook remains active for these two titles.
- No unrelated warning/error/critical entries, crashes or cache publication
  for the rejected selection. The two expected DRA01 error lines are
  intentional, not a reason to demand an entirely error-free log.

For an extra cross-process stale-cache check, relaunch `invalid-growth-size`
unchanged once and retain `MGSM2Fix-reject-invalid-growth-size-repeat.log`.
It must reject again, not report a Dawn cache hit.

### Restore the accepted growth stack

Close the collection, move the last bad package outside `mods`, and restore
`latin12-growth-proof` to `enabled=true`. Keep all three UI proofs enabled.
Do not delete any cache generations. Run Dawn -> Portrait -> Order -> Dawn;
require the accepted Dawn **two-package/two-resource warm generation**
`6f2fa7f53e9920beaa6653b322bbd70e0446622eb2537f5366eea56945431543`,
the combined hashes above, unchanged other-title outputs and no rejection.
Preserve `MGSM2Fix-reject-restored.log`.

While Dawn is active under this restored stack, explicitly choose and
confirm the collection's **Reset** action, then check text/gameplay again.
Record that reset was explicitly confirmed: state-load restart callbacks
alone do not identify a soft reset. Existing growth-stack states may only
be used after restoring exactly that stack; do not use states from the
UI-only or rejected configurations. This final run covers the remaining
growth restore, explicit-reset and return-to-Dawn observations.

## Recorded rejection-isolation acceptance: 2026-10-24

The user reports running each rejection test. These five logs were inspected
read-only; their names omit the suggested `reject-` prefix, without changing
the required checks:

| Log | Exact intended cause matched | Completed native buffer/PSB pairs: DRA01 / DRA02 / DRA03 |
|---|---|---|
| `MGSM2Fix-wrong-source.log` | Source/baseline target mismatch | 0 / 2 / 2 |
| `MGSM2Fix-wrong-asset-sha.log` | DS patch SHA-256 mismatch | 0 / 2 / 2 |
| `MGSM2Fix-invalid-growth-size.log` | Exactly 256 complete records required | 0 / 2 / 2 |
| `MGSM2Fix-invalid-glyph-id.log` | Original glyph IDs / added-slot labels required | 0 / 2 / 2 |
| `MGSM2Fix-resource-conflict.log` | Conflict at `/sc/f_maf00.dat` | 0 / 2 / 2 |

The first run starts at 23:41:26.933 local time (BST / UTC+1), and the last
at 23:48:06.681. The installed ASI still matches the growth-build SHA-256
`f3851ff8a185e96adcda957ee5d1dba1a6ec31633f3efd71b4b82beead6eeae1`.
Every log was checked for:

- `NativeDS=true`, the three exact source identities and an active common
  host hook.
- Exactly **two error-severity lines**: the fixture's full cause from the
  matrix, then `DRA01 transaction rejected; original loading is unchanged.`
  No different/masked cause or other warning/error/critical entry appears.
- No Dawn preparation report or cached native request completion. The
  selected title's whole stack, including its valid UI proof, is rejected:
  neither its UI-only nor its grown cached selection is silently substituted.
- Portrait/Order retain one package / one relocation each, cache hits and
  their exact accepted bundle sizes and both hashes. Every buffer completion
  has a corresponding PSB completion.
- Loaded-title markers for **Dawn -> Portrait -> Order -> Dawn**: each late
  title-ID marker 95 / 96 / 97 / 95 is followed by a USA title-version marker,
  rather than counting the collection's initial title-list enumeration.
  Dawn remains unrouted after the other titles, not merely before visiting it.

This establishes the live native preparation/routing rejection boundary for
the five supplied Dawn cases. Continuing title-load paths and the user's test
execution are recorded; rendering, controls and arbitrary gameplay correctness
are not inferred from cache hashes or absent error logs.

Post-test cache inspection finds only the four accepted generations: Dawn's
legacy UI and grown stacks, plus Portrait and Order's UI proofs. All eight
payload hashes match their accepted goldens and all four receipts match their
generation keys and payload hashes; no pending or rejected generation is
present. This verifies the current persisted state, not a historical file-write
trace.

Current settings are `NativeDS=true`, all three UI proofs enabled and
**Dawn's growth proof still disabled**. No rejection package remains under
the installed title directories. No installed file, setting, mod, cache or
save was changed during inspection.

No separate UI-only control, restored-growth or unchanged-case repeat log
was supplied in this batch. Consequently, standalone positive growth
disable/re-enable, explicit reset of the restored growth stack and a repeat
of the same invalid selection across processes remain unverified here.
The observed return to Dawn is under a **rejected/original-loading** stack,
not the restored growth stack. Earlier growth and fixed-length acceptance
retain their separately recorded scopes. Rejections originating in Portrait
or Order and arbitrary malformed packages are not certified by these five cases.

## Manual Dawn live acceptance protocol

The initial Dawn native-load / warm-cache gameplay smoke milestone is recorded below.
The multi-title follow-up also records cross-title loading and return to Dawn.
The later follow-up records lifecycle and disable-isolation results. Retain
these procedures for regressions with other builds and package sets.

Use the supplied x64 ASI and copy the proof's `DOMINUS` directory under the
collection's existing `mods` directory. Leave original extracted files alone.

1. **First process:** set `[Ketchup] Enabled = true`, fresh-boot Dawn, open menus, begin or
   load gameplay with disposable save copies, and change areas. Check normal
   graphics/text/controls; the proof should look unchanged. Preserve the log.
   Require source identity above, successful HostService installation at the
   pinned RVA, one package / one relocated resource, the exact output hashes
   and `cache created` on a new generation. Also require the native buffer
   and PSB request-completion lines for `dra01/data/files.bin` and
   `dra01/data/files_info.psb`: preparation alone does not prove the title
   requested the redirected pair. These lines record native callback return,
   not a separate assertion that rendering/gameplay passed.
2. **Second process:** fully quit and relaunch with identical files/settings.
   Repeat that route; require `cache hit` and the same hashes. A same-process
   repeat is not evidence of cross-process cache reuse.
3. **Lifecycle:** explicitly exercise soft reset and same-package save-state
   round trips; repeated native pair loads alone do not identify these events.
   Do not load a state created under a different package set as a normal
   acceptance test.
4. **Isolation:** while closed, disable only the proof and check baseline Dawn
   loading; then set `[Ketchup] Enabled = false` and repeat. For a Dawn-only test,
   leave Portrait/Order packages disabled; multi-title isolation is a separate
   gate in the checklist below.

Report observed rendering, reset and state behavior separately from log/cache
evidence. For a crash, retain the dump, log and matching ASI/PDB. Do not claim
this gate closed merely because the prepared pair hashes match.

## Recorded live smoke acceptance: 2026-10-24

Read-only inspection of the installed Dominus ASI, `MGSM2Fix.log` and
`ketchup-cache\ds\dra01` confirmed:

- The installed x64 ASI matches the handoff build
  `9f51bf71276bedeec9bf9790e2d68a8cc3fd97843d88e9c865544e22cca9cc2f`.
- The recorded application startup is 20:11:54 local time (BST / UTC+1);
  `NativeDS=true`, the exact pinned source-pair identity and the host callback
  at RVA `0x3FA10` are present.
- One package relocates one resource. Warm preparation reports **34.3 ms**;
  this is the backend's measured preparation interval, not end-to-end launch
  or title-loading time.
- Cache key:
  `38bcfa66eb7571ce9441d1207ff6a4ffe3539923032a9c88b196c5fa89cdb91c`.
  Its receipt agrees with the expected key/source/output identities.
- Independent complete-file hashing of the installed cached pair matches
  both exact proof goldens above: bundle 12,396,080 bytes and index 152,637
  bytes. This also establishes identity with the offline-verified output,
  including the untouched original prefix and unrelated entries.
- Both payloads and receipt were created/written at 19:10:08 UTC, before
  this application's 19:11:54 UTC startup. Combined with the startup cache-hit
  line, this establishes reuse of a persisted generation in a later process.
  The earlier cold-creation process's log was not retained in this inspection.
- Native buffer and PSB requests both complete through the verified cache at
  approximately 20:11:57 and again at 20:12:15. These are two pair-load cycles
  within the recorded process, not two additional cross-process cache tests.
  Their trigger is not inferred as a specific reset/title-return operation.
- No Ketchup transaction rejection or logged error/critical appears in the
  inspected log.

The user reports that **Dawn plays fine**. Rendering/gameplay acceptance is
therefore user-observed, not inferred from file hashes or request-completion
logs. The proof intentionally changes no visible resource content.

This closes the first DRA01 relocation/native-load and persisted-cache smoke
milestone only. Specific reset/state round trips, package/backend disable
isolation, visible content changes, individual resource growth and DRA02/03
support have not been certified by this run. No installed files, settings,
caches or saves were changed during evidence inspection.

## Recorded multi-title live smoke acceptance: 2026-10-24

Read-only inspection of `MGSM2Fix-1st.log`, `MGSM2Fix-2nd.log`, the installed
ASI and all three installed cache generations confirmed:

- The installed x64 ASI matches the multi-title handoff build:
  `a096dc0e9be598aa7b64345a625a864a820c15d34899046ebedfbdb8cd4132d2`.
- The first application startup is 20:36:45.854 local time (BST / UTC+1);
  the second is 20:39:47.144. Both have `NativeDS=true`, the expected
  source-pair identities, successful host-hook installation, and one package /
  one relocated resource per title.

| Title | First run | Second run | Completed buffer/PSB pairs in each run |
|---|---|---|---|
| Dawn / DRA01 | Cache hit, 27.4 ms | Cache hit, 28.6 ms | 3 |
| Portrait / DRA02 | Cache created, 528.2 ms | Cache hit, 55.8 ms | 2 |
| Order / DRA03 | Cache created, 418.1 ms | Cache hit, 52.8 ms | 2 |

These are the backend's timed package/cache preparation intervals, not
end-to-end application or title-loading times. Source/module verification
and other startup work are outside these intervals.

- Independent complete-file SHA-256 checks of all six cached payloads match
  the exact proof goldens above. Each receipt's version, key, source identity
  and output identities also agree. Dawn still uses its original cache key.
- Dawn's generation retains its 19:10:08 UTC timestamps. Portrait's payloads
  and receipt were created/written at 19:36:46 UTC; Order's were created at
  19:36:46 UTC and finished by 19:36:47 UTC. All predate the second startup
  at 19:39:47 UTC. Together with the cold-creation and later cache-hit lines,
  this establishes persisted-generation reuse across the two application
  runs, without rewriting the generations on warm reuse.
- In each recorded process, native requests follow the sequence Dawn,
  Order twice, Portrait twice, then Dawn twice. Every buffer request has
  its matching native PSB completion through that title's verified cache.
  This exercises all three routes and return to Dawn within one process,
  not just offline preparation or startup cache creation.
- Neither supplied log contains a warning/error/critical severity entry or
  Ketchup rejection. State-slot inventory messages are not evidence of a
  successful save-state round trip; repeated pair loads are not identified
  as particular reset events.

The user reports **all seems working**. Normal visual/gameplay behavior is
user-observed, not inferred from matching hashes or callback completions.
The proofs intentionally change no visible resource content.

This closes the current three-title native-load, cold/warm-cache and scoped
cross-title routing smoke milestone. It does not certify specific soft
resets, save-state round trips, package/backend disable or selected-package
rejection isolation, clean shutdown, visible content edits or individual
resource growth. Installed game files, settings, mods, caches and saves were
not changed during evidence inspection.

## Recorded lifecycle and disable-isolation acceptance: 2026-10-24

Eight further logs were inspected read-only. The installed ASI still matches
the multi-title handoff SHA-256 above. The matrix below was checked against
each log's configuration, enabled-title reports, original-loading messages,
host-hook presence, native request completions and title-visit markers:

| Log | NativeDS | Routed titles | Completed buffer/PSB pairs: DRA01 / DRA02 / DRA03 |
|---|---|---|---|
| `MGSM2Fix-A-lifecycle.log` | true | All three | 3 / 2 / 2 |
| `MGSM2Fix-A-relaunch.log` | true | All three | 3 / 2 / 2 |
| `MGSM2Fix-B-portrait-off.log` | true | DRA01, DRA03 | 3 / 0 / 2 |
| `MGSM2Fix-B-order-off.log` | true | DRA01, DRA02 | 3 / 2 / 0 |
| `MGSM2Fix-B-dawn-off.log` | true | DRA02, DRA03 | 0 / 2 / 2 |
| `MGSM2Fix-C-all-off.log` | true | None | 0 / 0 / 0 |
| `MGSM2Fix-D-backend-off.log` | false | None | 0 / 0 / 0 |
| `MGSM2Fix-D-backend-on.log` | true | All three | 3 / 2 / 2 |

- Every enabled-title report is a cache hit for one package / one relocated
  resource, with the exact expected bundle size and both complete-file hashes.
  Every reported buffer completion has a matching PSB completion. Every run
  contains title-visit markers for all three titles, including disabled ones;
  missing routes are not inferred merely from never visiting those titles.
- Each individually disabled title logs `has no enabled packages; original
  loading is unchanged`, has no prepared route or native-cache completions,
  and leaves the other two routes active.
- The all-packages-disabled log contains exactly the three original-loading
  messages and no DS host-hook installation or cache-completion lines.
- The backend-disabled log reports `NativeDS: false` and contains no
  `[Ketchup] [DS]` lines at all.
- All eight logs have no warning/error/critical severity entries or Ketchup
  rejection. This is a check of recorded diagnostics, not proof of every
  possible runtime condition or normal process termination.

The lifecycle run starts at 20:49:17.716 local time (BST / UTC+1), and the
unchanged-package relaunch starts at 20:53:35.938. In title order DRA03,
DRA02, DRA01, the first log records `Save completed.` and subsequent
`onMachineRestart()` callbacks for each title. Each explicit reset-confirmation
message is followed by a restart callback. The relaunch also records restart
callbacks for each title. These callbacks are shared by lifecycle operations:
neither their count, state-slot inventory nor menu-reset messages alone prove
that the expected game position and controls were restored.

The user reports that **all checks worked flawlessly**, covering the prescribed
soft reset, same-package state restoration before/after reset and after
application relaunch, continued gameplay, and normal original loading during
the isolation runs. Those visual and behavioral results are user-observed;
the route/configuration and diagnostic results above are log-verified.

The restored run starts at 21:02:13.217 and returns to all three verified
warm-cache routes. Its measured preparation intervals are 28.1 ms / 54.5 ms /
46.1 ms for DRA01 / DRA02 / DRA03, not total launch times. Read-only inspection
also confirms that the installed INI has `NativeDS=true` and all three proof
manifests have `enabled=true` after testing.

This closes the scoped lifecycle and package/backend disable/re-enable smoke
gates for this build and proof stack. Selected invalid-package rejection
isolation, state compatibility across different package sets, arbitrary mods,
visible content edits, individual resource growth and explicit clean-shutdown
verification are not established by these runs. No installed files, settings,
mods, caches or saves were changed during evidence inspection.

## Manual Portrait/Order and title-switching acceptance checklist

The cold/warm, lifecycle and normal disable-isolation smoke results are
recorded above, as are the five Dawn-targeted rejection-isolation passes.
Invalid-package rejection originating in Portrait/Order is not separately
live-tested; retain this checklist for those directions and future regressions.

Back up the installed ASI/INI and saves with the collection closed. Manually
install the current **x64** ASI and copy only the new proof's `DRA02` and
`DRA03` folders under `mods\DOMINUS`. The already installed Dawn proof and
its cache can remain unchanged; the exported Dawn copy is byte-compatible.
Keep `[Ketchup] Enabled = true` without overwriting personal INI settings.

1. **First process:** boot Portrait, inspect menus and gameplay, return to the
   collection selector and do the same in Order, then Dawn. Re-enter Portrait
   or Order once. Preserve this run's log before the next launch.
   - Require successful per-title preparation with the exact identities and
     output hashes above. On new generations, DRA02/03 report `cache created`;
     Dawn's existing generation should report `cache hit`.
   - Both new caches are prepared at application startup, even before the
     corresponding title is selected. A creation line alone is not proof of
     title consumption.
   - Each visited title must have completed native buffer and native PSB
     requests for its own `draXX/data/files.bin` and `files_info.psb`.
   - Expect no intentional visual change; report actual rendering, gameplay,
     transition and re-entry behavior separately.
2. **Second process:** fully quit and relaunch without changing packages.
   Visit both new titles again. Require the same hashes, `cache hit` for
   their generations, and their own native request-completion lines.
3. **Per-title isolation:** with the collection closed, disable only the
   Portrait proof. In the next run it must have no prepared route or
   request-completion lines, while enabled Dawn/Order remain patched.
   Repeat with the other title disabled when testing that direction.
   A selected invalid package should likewise log a rejection only for its
   title, with original loading for that title and valid others still routed.
4. **Backend isolation:** close the collection, set `[Ketchup] Enabled = false`
   (this also turns off the collection's Haunted Castle arcade adapter), and
   confirm original loading for all titles with no DS hook/preparation/routes.
   Keep the cache directories; their existence must not activate the backend.

The separate lifecycle follow-up above covers user-observed reset and
same-package state round trips, including application relaunch. Rejections
originating in Portrait/Order and arbitrary resource growth remain
uncertified. Preserve logs and matching ASI/PDB/dumps for failures; neither
the supplied proof's successful smoke results nor the automated tests certify
arbitrary package content or package-set changes.

# MGS1 official patch catalogue

> Developer catalogue. For the player settings see
> [MGS 1 official patches](../MGS1-official-patches.md). At runtime,
> `BrightnessText` applies to MGS1 (USA) only: the regional table in
> [mgs1_brightness.h](../../src/games/mgs1/generated/mgs1_brightness.h) is
> generated and tested but not used by the game.

This maps Konami/M2's RAM and CD-ROM patch descriptors to functional families
across **all 19 original MGS1 collection images**, not just Integral.
The catalogue supplies the vocabulary for runtime overlap diagnostics and
the settings below. The original investigation itself did not change
installed game files.

## Settings

The `[Official Patches]` section of [MGSM2Fix.ini](../../MGSM2Fix.ini) provides
seven settings, all **`true` by default**. Set a group to `false` to skip its
patches. Restart the game after changing them.

| Key | Eligible descriptors | Scope |
|---|---:|---|
| `ControllerIcons` | 2,732 | Button icons/names in Codec/subtitle instructions, item help, Codec UI and title/torture artwork, including bundled wording/layout changes. |
| `StorageText` | 1,415 | Storage labels and memory-card prompt adaptations. |
| `DiscPromptText` | 82 | Disc-change prompt wording, not the disc-change handshake. |
| `Achievements` | 89 | Dedicated photo and VR achievement hooks, not the shared integration bridge. |
| `CutsceneEffects` | 85 | Explosion/smoke lifetime edits. |
| `BitmapWidths` | 8 | Correctly targeted bitmap `e`/`p` width edits, not HD font rendering or Menu/View glyph artwork. |
| `ControllerFontIcons` | 58 | Menu/View bitmap font-cell replacements, independent of `ControllerIcons` and the HD font. Six wrong-target writes remain outside this selector. |

These are **4,469 unique selectable descriptors**, not a per-image count.
Logging reports each key once. The separate Menu/View
font-cell writes have their own `ControllerFontIcons` control. Disable that
separate control for font/translation mods that reuse those bitmap cells.

Groups span RAM and CD-ROM and apply whether or not `[Ketchup] Enabled` is set. Default values
preserve existing selection; they do not force a patch that another control
already excludes. Existing `DisableRAM`, `DisableCDROM`, cosmetic and font
settings retain precedence. In particular, `DisableFont` keeps its
bitmap-width compatibility filter even with `BitmapWidths=true`.

The shared input/configuration/disc-change bridge and KEY CONFIG redirections
are not selectable here. Neither are uncertain artwork, result-flow changes,
French line-wrap changes, unavailable payloads, or **any descriptor with a
catalogue issue flag**. Anomalous records are preserved by these new controls,
not silently repaired or relocated to an inferred intended target. Existing
master/cosmetic controls still apply to them.

The descriptor mapping is embedded in the DLL; the CSV is not a runtime
dependency. Before attribution or selection, the loader verifies the decoded
source patch-table SHA-256. A changed table produces a warning and no guessed
attribution with all seven defaults enabled. If any group is disabled, an
unrecognized table fails explicitly instead of silently applying only part of
the requested policy. Present nonboolean setting values also fail explicitly.

## Brightness text modes

`[Patches] BrightnessText` covers **all 54 official replacement fragments**:
the `option` stage's `2fbd.p` (`sc_text`) texture on both story discs of USA,
UK, Germany, France, Italy and Spain. No additional brightness toggle is needed.

- **`fixed` (default):** retain the original-position help, removing only the
  obsolete return-button instruction. Header, canvas size, palette, VRAM
  placement and retained encoded rows stay byte-for-byte original.
- **`original`:** suppress the collection's replacement and retain the complete
  original help, including the return-button instruction.
- **`collection`:** apply the collection's replacement without a built-in fix.

The return instruction occupies different rows in each locale. Row numbers
below are zero-based; the blank tail preserves the English backdrop edges.

| Release | Canvas | Retained rows | Blanked rows | Blank-only payload per disc |
|---|---|---|---|---:|
| USA | 232 x 70 | 0-45 | 46-69 | 426 bytes |
| UK | 232 x 70 | 0-45 | 46-69 | 426 bytes |
| Germany | 232 x 110 | 0-80 | 81-109 | 116 bytes |
| France | 232 x 110 | 0-75 | 76-109 | 136 bytes |
| Italy | 232 x 110 | 0-76 | 77-109 | 132 bytes |
| Spain | 232 x 110 | 0-80 | 81-109 | 116 bytes |

USA's existing payload and two destinations are unchanged. Keeping its original
top filler also avoids the collection's black band over the grey ramp. Other
locales are not forced onto USA's height, palette, offsets or text boundary.
Japanese, Integral and VR tables contain no matching official brightness
replacement and remain untouched by all three modes.

The generated [runtime table](../../src/games/mgs1/generated/mgs1_brightness.h) contains only
blank/background pixels and exact title/version/disc routes. The twelve fixed
writes total **2,704 bytes**; all fit inside individual sector payloads. Their
resource extents are unchanged: shorter row encodings leave unused original
tail bytes after the decoder has completed the declared number of rows.
The existing built-in pipeline is shared by native and legacy Ketchup, retaining
**official patches -> built-ins -> user mods** precedence and semantic relocation.

[The verifier](../../tools/integral-english/verify_official_brightness.py) checks the
header without game data. Its `--game` mode validates original texture hashes,
all 54 official fragments, exact retained pixels and complete blank tails.
The native test can dump the compiled mode/range/route/payload table:

```powershell
x64\tests\test_mgs1_official.exe x64\tests\brightness-x64.csv
python tools\integral-english\verify_official_brightness.py --game "<game-directory>" --compiled x64\tests\brightness-x64.csv --asi x64\Release\MGSM2Fix.asi
```

`--asi` checks payload presence, not execution inside the game. The compiled
table comes from the same header and mode helpers used by production; neither
check substitutes for a live gameplay test. The older
`verify_usa_brightness.py` entry point now forwards to the regional verifier,
retaining installed-game/build auto-detection without requiring cached stage dumps.

## Runtime overlap diagnostics

Ketchup v2 reports official/mod overlaps after successful semantic package or
legacy composition, on both cache creation and cache hits. Messages include
the functional bucket, logical resource or ISO path, bounded descriptor IDs
and selected mod/group/package names. Input names describe the selected set;
they do not claim to identify which individual input caused an overlap.

- **Baseline bytes at official target overridden**: final bytes differ from
  the effective official/built-in baseline at an official target whose
  baseline also differs from the original.
- **Shared/restructured resource**: the same resource changed elsewhere or
  changed size/layout. This is conservative co-ownership evidence, **not
  proof of incompatible intent**.
- Pure resource relocation, unchanged targets and unchanged official
  fragments are not reported as conflicts.
- Target anomalies and unattributed native writes are reported separately,
  without guessing their intent or bucket.

Original, effective-baseline and final resources are compared by logical
ownership rather than old raw addresses. Ordinary RAM writes use the same
boot-disc mapping as composition. Diagnostics do not alter
**official patches -> built-ins -> user mods** precedence or reject an
otherwise successful build. They are not a new v1 conflict analyser.
Failures before composition completes retain the existing preparation errors;
the post-build overlap report is not available for those failures.

## Deliverables and scope

- [Complete descriptor mapping](../MGS1-official-patches.csv): **5,974 rows**,
  one for each unique table/version/zero-based ordinal.
- [Provenance and bucket definitions](../MGS1-official-patches.json): source
  hashes, table counts, image identities, selection scope and anomaly counts.
- [Read-only verifier](../../tools/integral-english/verify_official_catalogue.py)
  and [game-data-free tests](../../tools/integral-english/test_official_catalogue.py).
- [Player-facing text and glyph analysis](MGS1-official-patch-details.md),
  with full-preimage word/glyph deltas, changed item slots, decoded Menu/View
  artwork identities, unchanged variants and a complete companion mapping.
  This deeper sidecar refines the original conservative descriptions without
  changing this source catalogue.

There are **11 tables**, **167 RAM descriptors** and **5,807 CD descriptors**.
Applying the common RAM descriptors to both applicable story images produces
**6,085 per-image observations**. Those are not 6,085 distinct features.

The inventory includes every descriptor, even one whose selected payload is
unavailable. Payload hashes and byte comparisons describe the installed
**Windows, STEAM, non-swapped controller-suffix selection**. Other controller
artwork, swapped confirm/cancel variants and other platform binaries have not
been exhaustively decoded. The installed DLC archives contain no patch
payload members.

There are **64 unavailable payload references**, all CD descriptors:
52 target VOX.DAT and 12 target RADIO.DAT. They are real table entries, not
extra patches introduced by a game update. The shipped Squirrel loader skips
an unresolved named-file binary. Consequently, the previous selected-payload
fixtures contained 6,021 observations, whereas this complete inventory contains
6,085. No payload size, hash or preimage is invented for an unavailable entry.

### Source table coverage

`default` below means that the PSB's root table is used; it is not an invented
version key.

| Title | Table version | Region/release | Descriptors | RAM |
|---|---|---|---:|---:|
| 099 | INTEGRAL | Integral story | 895 | 12 |
| 099 | VR-DISK | Integral VR | 137 | 10 |
| 101 | default | USA VR Missions | 182 | 23 |
| 102 | default | European Special Missions | 181 | 23 |
| 980 | default | Japan | 613 | 12 |
| 981 | default | USA | 693 | 13 |
| 982 | default | UK/English PAL | 688 | 13 |
| 983 | default | Germany | 624 | 15 |
| 984 | default | France | 618 | 15 |
| 985 | default | Italy | 683 | 15 |
| 986 | default | Spain | 660 | 16 |
| **Total** | | | **5,974** | **167** |

## Buckets

Counts are unique descriptors, not changed bytes, independent operations or
per-image repetitions. Every descriptor has exactly one **primary** bucket.
A payload can serve more than one purpose: a dialogue replacement may mention
both storage and controller buttons, and the integration bridge is compound.

| Bucket | Count | Purpose / important qualification |
|---|---:|---|
| `integration.bridge` | 11 | Shared mailbox, input/configuration bridge and achievement helper code. |
| `controls.codec-dialogue` | 2,615 | Codec instruction and button-glyph adaptations. Includes one misdirected German write. |
| `controls.cutscene-dialogue` | 85 | Controller instructions in embedded VOX subtitle text; these are not automatically audio replacements. |
| `controls.codec-ui` | 16 | RAM codec SELECT/Menu/View prompts, including unchanged STEAM variants. |
| `controls.item-descriptions` | 11 | RAM item-description button glyphs. |
| `controls.font-glyphs` | 64 | Three-bar Menu and overlapping-rectangle View bitmap payloads; six actual owners are anomalous. Separate from `ControllerIcons`. |
| `controls.start-prompt` | 20 | PRESS START artwork adapted to the controller/platform. |
| `controls.torture-prompt` | 26 | Torture-screen Circle/Select button instructions. |
| `controls.key-config-code` | 19 | Native guest option code opens collection controller settings. |
| `controls.key-config-script` | 3 | GCL KEY CONFIG redirection. |
| `storage.labels` | 1,416 | Memory Card -> Storage, slot labels, removed obsolete prompts, and split fragments. Includes 129 RAM descriptors. |
| `content.guard-clothing` | 686 | Guard/clothing texture replacement family; includes unchanged headers. |
| `content.medical-palettes` | 348 | Medical-symbol palette operation, also applied to unrelated/unused palette entries. |
| `content.ghost-photos` | 190 | Replacement ghost photographs in BRF.DAT. |
| `display.brightness-help` | 54 | SCREEN help artwork removes return-button instructions and rearranges text. |
| `display.texture-edge` | 64 | One-column grey-border edit in `2559.p`; motivation unproved. |
| `display.font-width` | 14 | Intended `e`/`p` bitmap-font width edits; six target the wrong declared disc. |
| `discs.prompts` | 90 | Disc-change wording and removal of physical-tray instructions; eight actual owners require investigation. |
| `achievements.photo` | 17 | PHOTO_EXORCISE guest hooks. |
| `achievements.vr-start` | 69 | VR_START guest hooks. |
| `achievements.vr-complete` | 3 | VR_COMPLETE guest hooks. |
| `cutscenes.effect-lifetimes` | 85 | Explosion/smoke emission and path-interpolation lifetimes in DEMO streams. |
| `text.french-line-wrap` | 2 | French opening narration redistributed between two GCL strings. |
| `ui.result-bypass` | 2 | Original rank/result procedure redirected to an existing fade/exit path. |
| `dialogue.codec-unavailable` | 12 | Missing external RADIO payload references; actual edits unknown. |
| `dialogue.voice-unavailable` | 52 | Missing numbered VOX payload references; audio/subtitle intent unknown. |
| **Total** | **5,974** | |

### Reading the CSV

Example ID: `099:INTEGRAL:0889`. Ordinals and `disc` are **zero-based**;
`disc=0` is the first story disc. An empty version is the default/root table.

- `kind`, `disc`, `offset`: the original descriptor's address space and
  selection. RAM offsets are PSX memory offsets; CD offsets are **raw-image**
  offsets, not ISO file offsets.
- `bucket`, `confidence`, `evidence`: primary purpose and the basis for it.
- `file`, `member`, `payload_sha256`, `size`: original file reference and
  resolved STEAM payload identity. Inline data has no member name.
- `ignore_spec`, `highp`: actual conditions, preserved as JSON. The observed
  corpus has no `highp=true` entries and no `ignore_spec.win=true` entries.
  Merely containing either field does not enable it.
- `existing_controls`: relevant existing M2Fix settings, not new options.
  Broad RAM/CD controls can cover only one part of a cross-address-space
  family. Availability and the caveats below still apply.
- `observations`: JSON array of applicable images, original ISO/stage/resource
  ownership, relative offsets, preimage hashes, changed-byte counts and issues.
  Ordinary RAM preimages come from the decoded boot snapshots, not washed
  executable bytes. The bridge at `0x200000` has no ordinary 2 MiB preimage.
- `notes`: compound-operation, measured-effect and anomaly details.

Confidence labels:

- **confirmed**: the mechanism is traced, such as a mailbox command, trophy
  flag, parsed GCL redirect or specific DMO effect field.
- **family**: the replacement family is established by source ownership,
  byte comparisons, controller variants, asset inspection or related
  fragments. This is not a claim that every blob changes only that feature,
  or that its declared target is correct.
- **effect-only**: the byte/pixel effect is measured but its authorial
  motivation is unresolved.
- **unavailable**: the referenced payload cannot be inspected in this install.

There are 211 confirmed, 5,635 family, 64 effect-only and 64 unavailable
descriptors. Classification completeness must not be mistaken for complete
knowledge of every patch author's intent.

## Evidence

The catalogue contains independently written descriptions and metadata, not
extracted game scripts, dialogue payloads, snapshots or artwork.
Archive-member hashes in the manifest pin the private source evidence.

### E1: loader and host integration

The original archived Squirrel sources establish:

- `_get_patch_path` uses an explicit `.bin` filename as-is, otherwise the
  current controller suffix followed by the non-swapped fallback.
- Missing named-file payloads are skipped rather than registered as empty
  patches.
- `ignore_spec` excludes a platform only when its corresponding value is true.
- RAM patches are accumulated for initialization; CD patches are selected for
  the current disc.
- The host polls command/achievement memory and writes controller/keyboard
  bridge fields.

The `patch.bin` record at `0x200000` is 2,108 bytes of shared data and executable
helpers, not one ordinary RAM-string edit. Mailbox command 1 opens collection
controller settings; commands 2/3 drive the automatic disc-change handshake.
This is why `DisableRAM` deliberately retains this descriptor.

### E2/E3: RAM and dialogue changes

Original ordinary RAM comes from the 2 MiB boot image in each release's LZ4A
snapshot. The profile, stored snapshot and decoded RAM identities are pinned.
The original disc executable's washed SDK area is not substituted for this
preimage.

RAM changes fall into storage wording, codec button prompts and item
descriptions, alongside the shared bridge. RADIO and some VOX payloads contain
the corresponding controller/storage dialogue adaptations. VOX.DAT is not
exclusively audio: some available replacements edit embedded subtitle text.
Storage wording includes localized replacements and small strings/padding
split into adjacent records.

### E4: artwork and palette comparisons

Original and officially patched resources were reconstructed privately and
compared with the existing game-specific PCX decoder:

- `ab42.p` (`op_p_start`) and `177b.p` (`goumon`) are controller-button artwork.
- The guard/clothing family contains `46a5`, `46a6`, `57c3`, `57c4`, `57c5`,
  `99fb`, `99fc` and `99fd` resources in the relevant early-game stages.
- The medical palette fingerprint matches the existing `RestoreMedicine`
  blacklist. `346a.p` visibly changes a red-cross medical crate. The same
  palette operation is also applied to walls, weapons and clothing; not every
  target uses the edited entries.
- Ghost photographs are segmented BRF.DAT replacements, ten records per image.
- `2fbd.p` is SCREEN/brightness help. The replacement removes the
  return-button instruction and recentres the retained text.
- `2559.p` changes one vertical column of 64 pixels to grey palette index 9,
  moving/widening its right-edge border by one pixel. The compared old and new
  CLUT entries both retain STP: **a transparency fix is not established**.

The 36-byte `font_menu`/`font_view` payloads have now been independently decoded
as 12x12, 2-bpp images: respectively the three-bar Menu symbol and the
overlapping-rectangle View symbol. The
[deeper analysis](MGS1-official-patch-details.md#menu-and-view-font-artwork)
identifies verified original kana/symbol preimages and retains uncertainty for
other original font artwork. Six writes actually target non-font resources.

### E5: guest MIPS achievement/configuration hooks

Guest overlay instructions and the bridge helper bodies establish:

| Guest target | Function |
|---|---|
| `0x80200600` | PHOTO_EXORCISE, achievement index 17 |
| `0x80200680` | VR_START, index 11 |
| `0x80200700` / `0x80200780` / `0x80200800` | Integral/USA/European VR_COMPLETE, index 16 |

The European helper explicitly writes a byte to `0x80200080 + 0x10`.
These are achievement hooks, not generic input/gameplay fixes. The helpers
also preserve displaced operations. The separate option-menu injection
writes command 1 to the host mailbox and skips the original guest panel.

### E6: DEMO effects, not camera or playback timing

Every one of the 85 genuine parameter records was located in a bounded
type-5 DMO packet, with its frame, character count, character index, effect
type and field checked:

| Count | Effect and field | Change |
|---:|---|---|
| 3 | Blast-line `0x2D`, field `0x1C` | 303 -> 500 |
| 2 | Blast-line `0x2D`, field `0x1C` | 250 -> 500 |
| 50 | Smoke-line `0x2E`, field `0x20` | 1250 -> 1706 |
| 30 | Smoke-line `0x2E`, field `0x20` | 1515 -> 2048 |

The local guest-code reference's `demoexec.c`, `blst_ln.c` and `smke_ln.c`
trace those fields to the actor lifetime and its path-interpolation
denominator. These extend emission and interpolation duration; they are not
camera clipping values or general PAL playback fixes. Per-record frame/index
details are in the CSV notes. The reason these particular scenes needed
longer-lived effects has not been demonstrated in gameplay.

### E8: GCL control flow and text layout

The two Integral rank records change a **procedure-table offset**, not a
command hash: procedure `0x3E0A`'s body changes from offset `0x123F` to
`0x08CA`, aliasing the existing procedure `0x943E`. The old body contains the
RESULT/ranking flow, including the ranking actor. The replacement initiates
fade/exit handling and schedules cleanup procedure `0x94AE`. This establishes
a result-flow bypass; it does not establish every host UI consequence.

The two French `preope` records redistribute the same encoded narration
between adjacent GCL strings, changing their lengths from 51/38 to 48/41.
Nonspacing text is preserved; a word/preposition fragment moves across the
string boundary. This is a layout change rather than a translation rewrite.

## E7: target anomalies and existing controls

These are separate from purpose. A descriptor can have a recognizable intended
family and still land in unrelated original data.

| Issue | Descriptors | Finding |
|---|---:|---|
| `wrong-disc-font-target` | 6 | Integral `0889`-`0894` are declared for disc 0, but their raw addresses match the intended `e`/`p` descriptors on disc 1. On their declared image they hit DEMO data, credits data and an `s02a` overlay. |
| `wrong-disc-codec-text-target` | 1 | German `0234` writes ASCII `Dr` into first-disc DEMO animation data. The same raw offset on the second disc is RADIO.DAT offset 288766, adjacent to the associated codec fragments. |
| `controller-glyph-nonfont-owner` | 6 | USA/Italy/Spain second-disc Menu/View records map to `.s` resources in `init_tux`, rather than the font resource. |
| `disc-prompt-non-GCL-owner` | 8 | USA/Italy second-disc prompt records map to wave data, an overlay or stage padding rather than the expected GCL. |
| `raw-record-enters-sector-trailer` | 41 | Small records extend past the current sector's cooked payload into the raw trailer. Under the native reader's small-record semantics these are not continued in the next cooked payload. |

These counts can overlap and are not counts of independently reproduced
gameplay failures. The CSV retains actual ownership and issue flags. No
descriptor was silently readdressed, removed or assigned a fabricated preimage.

The German outlier is particularly concrete: it changes model-adjustment 3,
joint 10's Z rotation in DEMO frame 1374 from -23 to 29252. That is the
**actual target**, not a plausible intentional animation fix. Its neighboring
second-disc codec fragments and matching second-disc address provide the
evidence for the primary codec bucket. The missing companion binary is still
marked unavailable.

Preimage comparisons follow the native rule: records of at most 2,048 bytes
are contiguous raw writes; larger native blocks continue through cooked
payloads. Treating every patch as a cooked string would hide the 41 trailer
cases and give incorrect hashes.

### Existing M2Fix settings

| Setting | Actual coverage / limitation |
|---|---|
| `DisableRAM` | Ordinary RAM descriptors; intentionally **not** the shared bridge. Does not disable a family's CD records. |
| `DisableCDROM` | Broad CD patch control, not a purpose-specific compatibility policy. |
| `RemoveUnderpants` | Seven filename families in the guard/clothing bucket. **Does not include `0099fb`**, despite it belonging to the broader replacement family. |
| `RestoreGhosts` | `shinrei` filename family. |
| `RestoreMedicine` | Exact palette-data fingerprint; some matching targets have no visible medicine change. |
| `BrightnessText` | All 54 replacement fragments across USA/UK/Germany/France/Italy/Spain, both story discs; locale-specific fixed/original/collection modes as above. |
| `DisableFont` | Includes the source-verified `font.res` width filter: eight of the 14 width-family records have the expected original font target. It does not blindly block the six wrong-disc records or all Menu/View named-file glyph payloads. It also disables the native high-resolution font system, but no longer filters unrelated `entryTexturePatch` registrations; those use the independent `[Official Textures]` buckets. |

There are **338 descriptors / 354 per-image observations** whose available
payload is unchanged against the original source. They remain assigned to
their asset operation. Unchanged headers and STEAM variants are not necessarily
safe to discard: they may be parts of a replacement or overwrite earlier layers.

## Verification and limitations

From the repository root, with Python and the installed collection:

```powershell
python tools\integral-english\verify_official_catalogue.py --game "<game-directory>" --images
python -m unittest discover -s tools\integral-english -p test_official_catalogue.py -v
python tools\integral-english\generate_official_catalogue.py --check
```

The full verification passed against the installed corpus:

- 5,974 exact unique identities; no missing, duplicate or unassigned rows.
- 6,085 applicable per-image observations.
- All 11 table identities, title profiles, selected payload sizes/hashes,
  actual conditions, stored boot snapshots and referenced integration scripts.
- All **19 complete original raw-image SHA-256 hashes**, freshly recomputed,
  including the Japanese/USA DLC images.
- 64 unavailable references accounted for, with no invented payload/preimage.
- Ten game-data-free tests covering coverage/applicability, unavailable
  preimages, exact filename selection and table/payload/condition/profile/
  snapshot/image drift rejection.
- Both verifier/test files passed editor syntax/diagnostic checks.

The runtime integration also passed x64 and x86 Release builds and native
regressions for all regional descriptor lookups, all seven selectors, protected
records, mapped RAM ownership, relocated resources, unchanged fragments and
CD continuations beyond the first sector. Archive, package, legacy-import,
resource, source, inventory and bitmap-font regression suites passed.
The native archive reader verified every embedded patch-table identity
against the installed collection. The embedded generator passed its freshness
check and editor syntax/diagnostic checks.

Without `--images`, full image hashing is omitted. The verifier does not
re-decode the boot snapshots, reconstruct resource ownership or re-establish
semantic intent; those are recorded research results tied to the pinned
sources. It rejects unexpected DLC patch payload archives instead of guessing
overlay precedence. There was no new live gameplay test for this catalogue.

Remaining uncertainty is explicit: the 64 missing payloads, the identity of 21
original font cells replaced by Menu/View artwork, the motivation for the measured texture-edge edit, the gameplay
reason for the effect lifetime changes, and the cause/consequences of the
nonfont/non-GCL target anomalies. These do not prevent assigning a structural
family, but they do prevent claiming every patch's intent is fully known.

## Extension policy

Do not turn every bucket into an independent checkbox. The verified-group
controls deliberately preserve compound bridge dependencies, group split
asset replacements, keep unavailable payloads distinct from disabled ones,
and leave wrong-target descriptors diagnostic-only. Additional selectors need
their dependencies, selection boundaries and anomalies verified and tested
before becoming runtime policy.

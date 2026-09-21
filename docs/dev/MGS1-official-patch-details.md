# MGS1 official patches: what players actually see

This refines the [original functional catalogue](MGS1-official-patch-catalogue.md)
using **complete payloads and complete original preimages**, not its old
64-byte inspection previews. It covers all **5,974 descriptors**, **6,085
per-image observations** and **19 original collection images**. The selection
is Windows, STEAM, non-swapped payloads; it is not an inventory of every
platform-specific artwork variant.

- [Player-facing descriptor mapping](../MGS1-official-patch-details.csv)
- [Categories, button-code legend, source identity and checksum](../MGS1-official-patch-details.json)
- [Read-only verifier/regenerator](../../tools/integral-english/verify_official_patch_details.py)
- [Game-data-free tests](../../tools/integral-english/test_official_patch_details.py)

The mapping has two useful classification axes: **where players encounter
the change**, and **which button/action references actually change**. The
second is extracted from the changed glyph codes, not guessed from the
resource filename. Item-help changes are additionally attributed to their
individual heading slots. Word/glyph deltas distinguish substitutions from
spacing, framing, unchanged payloads and bad targets.

## ControllerIcons, not just text

`ControllerIcons` is the `[Official Patches]` key for this group.

Its earlier text-only name was not entirely inaccurate, but did not describe the group well:

- Literal button names and PlayStation face-button glyphs become embedded
  controller-aware placeholders.
- Those placeholders can render **icons or button names**, depending on the
  controller type, confirm/cancel swap and configured action mapping.
- Some surrounding dialogue is rephrased or rewrapped as part of the same
  replacement. Disabling only an icon byte would not safely undo that change.
- The group also contains rasterized title-screen and torture-screen prompts.

The rename deliberately preserves **exactly the same 2,732 descriptors**.
It does not change input bindings, disable the integration bridge, split
bundled patches, or include the separate Menu/View font artwork.

## Player-facing groups

Counts are unique descriptors, not unique lines of dialogue or distinct visual
features. A line can have many copies on disc.

| What the player sees | Descriptors | Eligible for the existing group control | What changes |
|---|---:|---:|---|
| Button instructions during Codec calls | 2,615 | 2,574 | Calling/answering Codec, face/action buttons and shoulder-button references; sometimes accompanying wording and wrapping. |
| Button instructions in cutscene subtitles | 85 | 85 | Corresponding embedded subtitle instructions, including Codec and action prompts; not evidence of replaced speech audio. |
| Codec interface hints | 16 | 16 | All 16 selected payloads are byte-identical to the original in this STEAM corpus. These are not 16 visible UI changes. |
| Item and weapon use-button help | 11 blobs | 11 | Individual use, discard, zoom and weapon-action references; see the entry breakdown below. |
| Title-screen start-button artwork | 20 | 20 | The printed START designation becomes controller-button artwork. The inspected STEAM example uses the Menu symbol. |
| Torture recovery/surrender artwork | 26 | 26 | The recovery face-button and surrender SELECT references change to platform button artwork. The inspected STEAM example shows B and View. |
| Menu/View font artwork | 64 | 58 | `ControllerFontIcons`: two bitmap symbols, with 58 verified font-resource targets and six protected anomalous non-font targets. |
| Saving/loading and storage terminology | 1,416 | 1,415 | Memory-card terminology becomes storage terminology; obsolete hints are blanked and spacing adjusted. |
| Disc-change instructions | 90 | 82 | Physical-media/tray instructions are removed or adapted; the remaining start-button wording is adjusted. Seven descriptors are unchanged. |
| Bitmap letter spacing | 14 | 8 | Correctly targeted `e`/`p` metrics; six descriptors target the wrong disc data. This is not HD font rendering. |
| Screen-brightness help | 54 | `BrightnessText`, all six applicable regions | Collection artwork removes the return-button instruction and repositions the help; `fixed` instead preserves each original layout. These are raster text changes, not dialogue glyph codes. |
| French briefing subtitle wrapping | 2 | 0 | A boundary moves between two GCL strings; the word and glyph inventories do not change. |

The full mapping also retains the non-text categories: guard clothing,
medical packaging palettes, ghost photographs, texture edges, achievement
signals, cutscene effect duration, results flow and host integration.
Classifying those records does not turn them into text/glyph patches.

## Exactly which button references change

These are **font-index/control placeholders, not Shift-JIS characters**.
Style bits are stripped for comparison. The `80xx` and `81xx` variants are
regional encodings; neither prefix alone identifies the button.

| Changed reference | Codes appearing in replacements | Meaning |
|---|---|---|
| Confirm/use face button | `8080`, `8180` | Circle-role reference, with native confirm/cancel-swap handling. Not invariably Xbox B. |
| Cancel face button | `8081`, `8181` | Cross-role reference, also swap-aware. |
| Square-role face button | `8083`, `8183` | Square-role reference; distinct from the configured weapon-action placeholder. |
| Left/right shoulder | `8084`, `8184`; `8085`, `8185` | L1 and R1 references. Some Codec instructions describe leaning/stepping, not opening an inventory menu. |
| Right trigger | `8087`, `8187` | R2 references. |
| Codec/SELECT, inline | `8088`, `8188`, `8190` | Controller-specific Codec-button designation. |
| Codec/SELECT, encoded line break | `8089`, `8189`, `8191` | A format variant of that same designation, not START. |
| Codec/SELECT, carriage return | `8086`, `8186`, `8192` | Another format variant, **not L2**. |
| Configured actions | `818A`, `818C` | Configured Circle-role and Square-role actions rather than fixed physical button pictures. |
| Abbreviated shoulder labels | `818D`, `818E`, `818F` | L1, R1 and R2 short forms. |

The manifest also names helper-supported Triangle/Cross-action codes that are
not added by the selected corpus. Its legend should not be interpreted as a
claim that every supported code is written by a patch.

Examples of exact, bounded attribution:

- `981:default:0077` removes the word tokens `L1` and `R1` and adds
  `8084` and `8085`; it has no added word tokens.
- `983:default:0074` adds `8188` but also rephrases the Codec instruction,
  changes line layout and adds encoded spacer units. It is not a pure icon swap.
- `981:default:0118` and `984:default:0116` replace SELECT references using
  `8086`/`8186`. Reading their numeric suffix as a shoulder-button number
  would misclassify them.
- Original Japanese `901B` and `9024` are both circle-shaped glyphs, with
  different original drawings. They must not be decoded as arbitrary SJIS.
  The original Japanese `9018`, `901D` and `901E` draw Cross, Square and
  Triangle respectively.

Native evidence comes from the version-scoped glyph helpers inventoried in
the [accelerator catalogue](MGS1-native-accelerators.md): Integral RVA
`0026D5F0`, USA `004D8530`, France `0040A810`, and their regional peers.
Their tables include actual button-name expansions such as Touch pad and BACK,
as well as glyph codes; the choice depends on the bridge's controller state.
Consequently, a placeholder is not a promise of a particular Xbox/PlayStation
picture on every configuration.

## Item and weapon help: not one huge undifferentiated patch

The eleven RAM blobs are parsed using their styled heading delimiters.
Encoded `8000` spacers are **not** treated as string terminators. This avoids
the false entry matching caused by splitting on every zero byte.

For each Western story version, **14 entries** change:

- The unnamed `?` item: discard/use-button reference.
- Medicine and rations: use-button reference.
- Magnifying scope: the two zoom-button references.
- PSG1, chaff grenade, stun grenade, C4, claymore, Stinger, remote-controlled
  missile, grenade, FAMAS and SOCOM: configured weapon-action references.
  C4 also has the configured action/detonate reference.

The Japanese story and Integral VR blobs have **17 changed entries**:
the corresponding entries plus Diazepam, Camera and Ketchup. Integral story
has **18**, adding its MP5 SD entry. These are real regional content
differences, not an Integral-specific classifier.

USA VR Missions and European Special Missions each have **70 changed heading
slots** across their five Western-language blocks. The mapping records the
actual slot and heading in each full blob, rather than reporting only the
first language or first 64 bytes.

The French ration entry also moves the menu-use condition onto a new line
after the button reference. Its larger byte-difference count is not evidence
of a different healing effect. Most of the remaining text in each large blob
is unchanged; selecting the descriptor still selects the whole bundled blob.

## Menu and View font artwork

All 36-byte replacement cells were decoded as **12x12, 2-bpp, MSB-first**
images. The names can now be tied to actual shapes:

- **Menu:** three horizontal bars.
- **View:** two overlapping rectangles.

Original bitmap identities, counted per descriptor:

| Original contents | Records | Confidence |
|---|---:|---|
| Hiragana WI, U+3090 | 8 | Exact bitmap identity, checked against the original Japanese/Integral font. |
| Hiragana WE, U+3091 | 8 | Same method. |
| Filled diamond | 20 | Direct bitmap inspection. |
| Blank | 1 | Original cell is all zero bytes. |
| Other original font artwork | 21 | Replacement shape is verified; original character/function remains unverified. |
| Non-font bytes | 6 | Wrong owners, not six more decoded glyphs. |

For the inspected Japanese/Integral fonts, the WI/WE cells are addressed by
font codes `8150`/`8151`. Other regional font headers/bank offsets differ:
do not project those character-code assignments onto every Western font.
The companion mapping records each actual stage/resource offset and preimage
hash, and explicitly labels unresolved original artwork.

The six non-font writes are the already documented USA/Italy/Spain second-disc
`init_tux` anomalies. Recognizing their intended replacement artwork does not
make their actual targets valid. None of these 64 writes was silently added
to `ControllerIcons`.

`ControllerFontIcons=true` is a separate enabled-by-default setting selecting
the **58 verified font-cell writes**. Set it to `false` for font/translation
mods that reuse those cells. It neither changes button instructions controlled
by `ControllerIcons` nor disables the HD font. The six non-font anomalies are
not filtered or repaired by this switch.

Brightness modes now cover all 54 fragments on both story discs of USA, UK,
Germany, France, Italy and Spain. The [regional brightness table](MGS1-official-patch-catalogue.md#brightness-text-modes)
records the different canvas heights and exact retained/blanked row boundaries.

## Saving, disc changes and layout

The saving/loading family includes precise interface changes such as:

- `MEMORY CARD 1/2` to `STORAGE 1/2`.
- `SELECT MEMORY CARD` to `SELECT STORAGE`.
- `MEMORY CARD SLOT 1/2` to `STORAGE SLOT 1/2`.
- Removal of obsolete exit/card-selection button hints.
- Corresponding storage terminology in localized dialogue.

Some labels are split across adjacent small writes. **34 descriptor rows**
have joined-fragment context in the sidecar, so fragments such as `STOR` and
`AGE` can be read as one replacement word. Groups never cross image or
address-space boundaries, gaps or sector metadata. The individual descriptor
facts remain available; a fragment is not misrepresented as an entire sentence.

Disc prompts adapt physical-media instructions; they do not implement the
automatic disc-change handshake. Eight actual owners are non-GCL resources
and remain flagged. Seven selected payloads are already identical to their
original bytes.

The two French briefing records, `984:default:0482` and `984:default:0483`,
move the GCL string lengths from **51/38 to 48/41 bytes** and move the second
string start accordingly. The accent/word boundary moves with it. No word or
glyph is replaced. The length bytes must not be decoded as the digits `3`
and `0` and reported as a spelling edit.

## Reading and reproducing the mapping

Each CSV row keeps the original descriptor ID, source bucket, player category,
canonical eligible setting, changed button roles, changed item slots, effects,
related fragments and target issues. `changes` contains per-image JSON:

- Original/payload SHA-256 and measured changed-byte count.
- Case-sensitive **word-token count deltas**, not complete dialogue quotations.
- Style-stripped glyph-code count deltas.
- Encoded spacer, literal space, line-break and GCL framing changes.
- Individually changed item entries, or bitmap identity and actual ownership.
- Explicit `unchanged`, `unavailable`, anomalous-target and partial-unit cases.

These are inventories, not sentence alignments: rearranged words can have
zero net word-count delta. Encoded accents remain explicit `1F` escapes where
not independently decoded. Bank-1 glyph identities are context-dependent.
Fifteen text records expose partial code units; they are flagged rather than
given an invented character. Text interpretation is withheld for target-issue
records. The 64 unavailable payloads have no invented contents.

The source catalogue and embedded runtime catalogue remain unchanged. Earlier
conservative artwork descriptions in their metadata are superseded by this
sidecar, not rewritten into a different runtime policy. No game scripts,
complete dialogue payloads, extracted fonts or artwork are redistributed.

```powershell
# Data-free coverage, container/encoding regression tests and selector totals:
py -m unittest discover -s tools\integral-english -p "test_official*.py" -v
py tools\integral-english\verify_official_patch_details.py

# Read-only reproduction from the installed original assets (requires lz4):
py tools\integral-english\verify_official_patch_details.py --game F:\MGS1

# Explicit developer regeneration of the two sidecar catalogues:
py tools\integral-english\verify_official_patch_details.py --game F:\MGS1 --write
```

Source reproduction checks the pinned tables, title profiles, compressed and
decoded boot snapshots, selected payloads and every available original patch
preimage. Native small-write/raw-sector versus large-write/cooked-sector
semantics are retained. The existing
[base verifier](../../tools/integral-english/verify_official_catalogue.py) additionally
supports hashing all 19 complete original images with `--images`.

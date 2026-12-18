# Ketchup for MGS 1 in detail

How Ketchup loads MGS 1 mods, and the offline tools for making them.
For making packages, see [Making Ketchup mod packages](Ketchup-packages.md).

## Native PSX backend
Set `Enabled = true` under `[Ketchup]` in **MGSM2Fix.ini**, then restart, to
load MGS 1 mods through the native backend. It reads the same PPF3 folders as
the default script-based loader (used when `Enabled = false`), applies mods
after the Master Collection's own patches, and is needed for mod packages and
xdelta mods.

It only runs on known MGS 1 versions; on anything else, or if it can't start,
the log says so and the script-based loader is used instead. A malformed PPF is
reported and skipped, as with the script-based loader. PPF3 patches must be
made against the raw BIN image, not a GI image, and PPF image block checks are
not validated against the source disc. See the
[native backend developer notes](dev/Ketchup-MGS1-native-backend.md) for
internals and tests.

## Offline tools

The standalone [`ketchup_prepare_stage`](../tools/ketchup_prepare_stage.cpp)
command prepares MGS 1 disc mods without changing the source image or the
installed game. It reads a raw disc image (checked by SHA-256), inventories
its ISO files and stages, applies existing PPF patches in order and writes a
checked PPF3. Every existing disc patch must be supplied. See the
[source preparation workflow](dev/Ketchup-v2-verification.md#verified-source-preparation).

`--list-dar` lists the effective resident and file-resident DAR entries and
cached resources with their hashes,
`--export-resource --dar-entry 1:e625.p` exports an exact asset, and
`--resource edited.pcx --dar-entry 1:e625.p --expect-resource-sha256 HASH`
imports a replacement against that asset's original. Native 4-bit/8-bit PCX
and raw KMD models are supported. Texture geometry and VRAM/CLUT placement
stay fixed, as do model object/bone counts and hierarchy.
Advanced recipes/packages can explicitly use `pcx-native` to import an authored
native texture layout, including geometry and shared-palette bindings. This
does not allocate VRAM or relax ordinary PCX/PNG imports.
The tool rebuilds the archive/stage and emits a checked relocation PPF3.
Other resource types are read-only. See the
[resource workflow](dev/Ketchup-v2-verification.md#reusable-dar-resource-import).

PNG authoring is supported directly by the same command:
`--export-png` exports an editable indexed image, and
`--resource-png edited.png` rebuilds the original PCX using its effective
header as the template. Indexed PNGs preserve palette indices; opaque RGB
and RGBA images are mapped losslessly within the original 16/256-color
capacity. There is no automatic quantization, resizing or Python dependency.
See the [PNG workflow](dev/Ketchup-v2-verification.md#png-texture-authoring)
for commands and transparency restrictions.

Multi-asset builds use `--recipe build.json` with `-` as the stage argument.
The versioned JSON names the selected track and ordered baseline PPF hashes,
then lists PNG/PCX/KMD edits with their original resource hashes.
Each affected DAR/stage is rebuilt once and all stage relocations are
allocated together. The PPF is written only after every rebuilt stage reads
back correctly, so a failed edit never produces a partial build, and the order
of edits does not matter. See the
[recipe workflow](dev/Ketchup-v2-verification.md#multi-asset-build-recipes)
for the schema and limits. Recipes and package `resources` can also add or
remove DAR members with `"action": "add"` or `"remove"`, and binary
`g`/`r`/`b` replacements may change size.

`--export-package DIRECTORY` converts an ordered `--legacy-group` of PPFs
into a `ketchup.json` package of individual resource and file edits. The
package is reloaded and must rebuild exactly the same stages and files as the
PPFs before the command succeeds.

For mod development, `[Ketchup] InventoryDirectory` saves a snapshot of the
active native disc descriptors plus Ketchup's final overlay. The command
accepts that snapshot with `--inventory` and can relocate the exact effective
stage with `--compose`, including known payload edits and checksum updates.
See the [native inventory workflow](dev/Ketchup-v2-verification.md#native-disc-inventory-and-exact-stage-composition).

## Mod packages

The native backend also supports directory-based packages:
each child mod folder contains `ketchup.json`, resource assets, binary
patch actions and/or named ISO-file deltas. Package binary actions accept
**PPF3, IPS, IPS32, BPS and xdelta3/VCDIFF**. Enabled packages are
prepared together after the legacy baseline, with dependency/conflict
checks and an integrity-checked cache outside the mods tree.
Packages work with all **19 MGS 1 collection disc images**, using
region-specific hashes, geometry and boot paths. BC1 NES, Ghost Babel
and DS use their own backends; see [Ketchup collection notes](Ketchup-collections.md).

Whole-image BPS and xdelta actions read the effective baseline plus preceding
actions in the same package, so players do not need an external patching tool.
PSX package actions cannot change the disc layout. Resource packages can grow
and repack stage resources, so model and texture replacements do not need an
embedded disc image. The bundled xdelta3/liblzma/zlib licenses are in the
`licenses` folder; keep it when distributing the ASI or authoring tool.
See [Making Ketchup mod packages](Ketchup-packages.md) for the
`ketchup.json` format, and [native package loading](dev/Ketchup-v2-verification.md#native-mod-packages)
for resource and cache details.

## Whole-disc xdelta mods

With `[Ketchup] Enabled=true`, MGS 1 also accepts one loose `.xdelta`,
`.xdelta3` or `.vcdiff` for a supported disc. Moved data is stored as
references to the original disc rather than as byte patches, so caches stay
small, and the original game files are never rewritten. A single xdelta on its
own is applied as a whole-disc image. Mixed inputs, or an official/built-in CD
baseline, use the legacy importer below instead.

Whole-disc xdelta decoding skips the patch's own target checksums, because
Master Collection's disc images differ from retail discs in their executable
and SDK data. The source disc and cache are still checked by SHA-256, and this
exception is logged. Package, GB and DS checks stay strict.

Boot-file relocation or resizing, track shrinkage and growth beyond the
original disc layout are rejected. Stage archives and model tables are checked
before use, including on cache hits: misaligned or out-of-range data rejects
the mod with a message naming the stage, tag and key, instead of crashing the
game. Master Collection needs word-aligned stage data, so xdelta mods made for
the original discs may be rejected as whole-disc images; the legacy importer
can realign supported layouts. See the
[whole-disc workflow](dev/Ketchup-v2-verification.md#whole-disc-psx-xdelta-mods)
for installation and cache behavior.

## Combining legacy mods

A loose whole-disc xdelta can be combined with PPF3 patches. Each input is
decoded separately against the original disc; supported resource and file
edits are merged, rebuilt once and cached. Archive and model alignment is
corrected, boot RAM writes are kept, and incompatible edits or unknown
structural changes reject the whole selection. Legacy patches can also be
combined with resource/file packages, for example a translation PPF with a
model replacement package.

Identical edits from different inputs are merged; conflicting edits reject.
Package hashes stay strict, packages with positional binary actions cannot be
mixed this way, and other loose binary formats are rejected. A translation
package that replaces the whole `STAGE.DIR` cannot be combined with packages
that change stage contents; use a resource-level translation package instead.
See the [legacy import details](dev/Ketchup-v2-verification.md#legacy-xdelta-and-ppf-semantic-import).

## Patch order

Mods are applied in the order **official patches → built-in fixes → user mods**.
Ordered PPF families are identified by `ketchup-legacy.json` manifests, not
file names; older English translation bundles need matching manifests beside
their PPFs when upgrading. A package with the ID `integral-english` is
also skipped when `[Patches] IntegralEnglish = false`, together with any
package that requires it. Official RAM patches are folded into the same
baseline, and the combined boot RAM writes are reapplied whenever the game
resets its RAM. Unknown RAM ranges or mismatched allocations reject the mod;
MIPS code is not relocated. When a package made for the unpatched disc is
rebased onto the official patches, official changes to any STAGE.DIR resource
it changes are dropped, and so is any official write to another file that
overlaps the package's changes. Official fixes are never partly mixed into a
mod's text or data.
Restart the game after changing mods or patch
settings. See the [regional scope and developer notes](dev/Ketchup-v2-verification.md#current-regional-and-official-patch-scope-2026-10-26).

## Translation mods and the HD font

Translation mods that replace the game's character encoding or font routines
may also require `[Patches] DisableFont = true`, followed by a restart. This
uses the guest font routines instead of the collection's native HD font
implementation, which assumes the original encoding. Merely replacing disc
bytes does not update those native routines; unsupported character codes can
crash the HD font lookup. This compatibility constraint applies independently
of the selected Ketchup backend.

With `DisableFont = true`, width-only official `font.res`
edits are also filtered before registration. Changing a glyph's row width
without repacking its bitmap otherwise skews letters such as `e` and `p`.
Each filtered edit is logged once with its glyph, source image, raw offset
and original/replacement widths; other official CD/RAM patches remain enabled.

For Integral and its VR-DISK, a translation can keep the HD font instead: a
package's `mgs1_text` section can remap the resident glyph table onto a larger
replacement font, adjust HD widths, add glyphs and relabel button prompts per
controller style. See [MGS 1 text](Ketchup-packages.md#mgs-1-text). The
Simplified Chinese translation is packaged this way: a `chs` disc mod for each
disc, a `chs-hd` text mod per version, and an optional `chs-menus` asset mod in
`mods\ALL` for the collection's menus.

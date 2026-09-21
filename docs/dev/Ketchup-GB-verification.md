# Ketchup v2: Ghost Babel cartridge packages

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
The publication site is owned by its complete creator contract, including dispatch/index tables.
Build hashes/RVAs below are offline evidence; ROM/guest identities remain strict.

## Scope and activation

This experimental backend is opt-in and initially supports the inspected x64
**MGS MC2 Bonus Content.exe**:

`cf9d7004c9f8a5d3f38be32f4e0f24c97d648694e0f2ec71e1a53212b177bd0f`

With the game closed, deploy the current x64 ASI and set:

```ini
[Ketchup]
Enabled = true
```

Restart after changing the setting or packages. `Enabled = false` installs no
cartridge hooks and preserves the existing loading path. The same key enables
the native adapters of every other collection; there is no separate GB switch.
`InventoryDirectory` is still a PSX-only diagnostic.
An unsupported build or failed hook installation logs an error and leaves
original loading unchanged. No executable or installed ROM is rewritten.

Creation, publication and destruction hooks are prepared disabled, with
entry armed last only after all three are available. Partial installation
cannot publish a cartridge package. There is no GB per-frame patching or
per-read overlay.

## Installation and package targets

Each package is a directory containing `ketchup.json` and its patch assets:

```text
mods
  MGBC2_GhostBabel
    GhostBabel_EU
      my-mod
        ketchup.json
        changes.bps
    GhostBabel_JP
      another-mod
        ketchup.json
        changes.xdelta
```

Use the same strict version-1 package schema described in
[native mod packages](Ketchup-v2-verification.md#native-mod-packages), with:

| Field | EU | JP |
| --- | --- | --- |
| `target.backend` | `gb-rom` | `gb-rom` |
| `target.game` | `ghost-babel-gb-eu` | `ghost-babel-gb-jp` |
| Original length | 4,194,304 bytes | 2,097,152 bytes |
| Original native identifier | `0x7499` | `0x565E` |

`source_sha256` pins the original incoming cartridge before native edits.
`baseline_sha256` pins the complete cartridge after the game's built-in
edits and before any package actions. The runtime logs both hashes on
creation, even with no packages installed. An enabled package with the
wrong target or either wrong hash rejects the whole selected package
transaction. EU and JP have separate selection folders and cache keys.

Supported binary `format` names are `ppf3`, `ips`, `ips32`, `bps` and
`xdelta`. Every action still requires its relative `file` path and the
complete patch-file `sha256`. `resources` must be an empty array: PSX
stage/DAR/PCX recipes are not cartridge edits. Loose binary patches are not
automatically loaded by extension.

Dependencies control selection and order, not override permission.
Within a package, binary actions run in listed order. BPS/xdelta read
the effective built-in baseline plus that package's preceding actions.
They do not implicitly consume another package's output. Different final
values claimed for the same byte across packages reject; identical
overlaps are accepted. Explicit IPS/PPF writes claiming an unchanged
baseline byte still participate in conflict detection.

### Native trap relocation metadata

The inspected emulator substitutes native callback traps (`40`) at selected
guest instructions. Its recovery table is keyed by **physical bank and
guest address**, independently of MBC5's address mapping. Moving patched
code therefore also requires moving its trap metadata; otherwise the
native dispatcher can recursively interpret its own trap byte.

Version-1 GB manifests accept this optional top-level field:

```json
"native_trap_banks": [
  {"source": 6, "target": 134}
]
```

This example preserves bank 6's active banked trap sites in appended
JP bank 134, at the same guest addresses. It copies the original recovery
opcode and callback pointer, **not** a guessed replacement or a stripped
built-in edit. It does not change the guest's active physical bank.

Expanded packages must declare the field explicitly. Use `[]` only when
no native traps are relocated. Fixed-size packages can omit it. Older
growth manifests without the declaration reject before publication,
including warm-cache hits, rather than repeating the first proof's crash.

Mappings use integer banks `0..511`, with a nonzero target. Each source
must be an original bank, and each unique target an appended bank inside
the final image. At most 512 mappings are accepted; PSX/other backends
reject the field. Runtime preparation validates actual native source
entries and `40` markers in both images; missing markers, sources without
active banked traps and destination conflicts reject explicitly.
Only banked guest addresses `4000..7FFF` are copied. This is not arbitrary
guest-address relocation or automatic alias inference.

The runtime prepares an owned copy of the release descriptor and trap
table before committing the cartridge. It preserves all original entries
and primary replacement pointers, adds the declared banked entries, and
publishes the descriptor only after ROM ownership transfer succeeds.
Scoped creation owns it until a machine is returned; that machine then
owns its lifetime through native destruction at RVA `0x44450`. Restoration
occurs after teardown and never replaces a newer native descriptor.
Allocation/preparation failures leave the original descriptor unchanged.

## Publication, ownership and restrictions

The inspected machine creation path allocates and copies its incoming ROM,
then calls `GameBoy_CreateFromRom` at RVA `0x46510`. That function:

1. Validates size/mapper information and identifies the original release
   using the checksum field.
2. Applies its built-in replacement and conditional patch tables.
3. Reaches the verified publication boundary at RVA `0x46951`, with the
   cartridge pointer in RBX and its length in R15.
4. Retains that pointer and initializes the emulator banks, including its
   initial copies.

Ketchup captures original identity at entry, prepares against the actual
built-in baseline at step 3 and validates the complete output before publication.
Fixed-size output is copied into the **existing game-owned allocation**.
Growth allocates with the game's own malloc (RVA `0x1ABBF8`), prepares the
complete replacement, then transfers the global ROM owner (RVA `0x14D9EF0`),
RBX, R15 and cached declared size (`machine+456`) before releasing the old
allocation with the game's free (RVA `0x1ABBE4`). Native teardown frees the
transferred owner exactly once. The ASI's CRT never owns the native ROM.
The machine caller does not dereference its old ROM pointer afterward.
Ketchup retains no borrowed ROM pointer after creation returns, and the
host's original resource buffer is not modified.

The declared-size update is essential: the inspected MBC5 handler at
RVA `0x45A00` ignores ninth-bank-bit writes unless that field exceeds
4 MiB. Its mapping also uses the retained length at `machine+361608`
and pointer at `machine+361600`, which the native instructions immediately
after publication obtain from R15/RBX. Updating just the buffer or header
would therefore be insufficient.

This ordering allows checksum bytes `0x14D..0x14F` to change without changing
the release already selected by native initialization. Ketchup does not
automatically recalculate them for arbitrary mods.

The backend deliberately rejects:

- Shrinking, growth to a non-power-of-two size, output above 8 MiB or a
  ROM-size/header inconsistency. Growth is limited to the inspected MBC5
  cartridge type `0x1B` and **exactly one enabled package**; this restriction
  is also enforced on warm cache hits.
- Fixed-size changes to the boot/cartridge header at `0x100..0x14C`.
  Expanded output may change only ROM-size byte `0x148` in that range.
  Mapper, title, boot information and save-RAM layout remain unchanged.
  Expanded output must include correct header and global checksums;
  fixed-size checksum handling retains its previous behavior.
- PPF GI images and mismatched PPF source block checks. BIN-form PPF3
  block checks use byte offset `0x9320` in the current package source.
- PSX resource actions, missing dependencies, conflicts, bad asset hashes,
  malformed deltas and invalid cache files.

Existing shared asset, decoded-write and byte-expansion budgets apply.
BPS/xdelta output is bounded to 8 MiB during decoding. Each action sees
the current package-local size, allowing a later action to patch appended
data. BPS/xdelta and explicit IPS/IPS32 target sizes can grow the cartridge;
IPS/IPS32 gaps are deterministically zero-filled. PPF/IPS writes without
an explicit target size cannot extend it independently, but can edit an
already expanded package-local image. The final header/checksums must match.
Mapper changes, shrinking, hot reload and DS resource loading remain unsupported.

Preparation errors are explicitly logged as a rejected transaction; no
partial package output is copied and the game's built-in baseline remains
active. Check the log before treating a mod as successfully loaded.
Allocation failure leaves the old owner and bindings unchanged. An empty
or all-disabled selection keeps the stock baseline without a package error.
Logged preparation timing excludes the final native allocation/copy and
does not measure whole-game startup.

## Persistent cache

Verified full-cartridge outputs are stored outside the mods tree at:

```text
ketchup-cache\gb\<key>.ktrom
```

The key includes the shared input identity and cartridge compiler version:
target, original source, built-in baseline, ordered manifests and asset
digests. Inputs/assets are validated before a cache hit can be used.
The cache validates its magic, exact length, key, output SHA-256 and
protected header before publication.

A cold build is serialized and read back before it is published atomically
through a non-overwriting pending file. Corrupt entries reject explicitly;
they are not silently rebuilt. Close the game and remove the specific bad
entry before retrying. Disabling a package or changing a source, baseline,
manifest or asset selects a different key.

The compiler salt is `Ketchup gb-rom v3 native trap relocations`.
It intentionally changes keys even for unchanged fixed-size packages.
Earlier recorded live keys below belong to the previous compiler; their
presence on disk is harmless and does not mean those packages are selected.
The binary cache envelope remains `KTROM001`; expanded entries also validate
the permitted header changes and both cartridge checksums.

**Caches contain reconstructed game data. Do not distribute them.**
Distribute only manifests and authored patch assets, retaining the supplied
xdelta3/liblzma notices with redistributed ASI/tool builds.

## Offline verification and metadata-only proof

The [cartridge suite](../../tests/test_ketchup_rom.cpp) covers original identity,
all supported size-header encodings, protected headers, ordered BPS/xdelta
actions, all five formats, source isolation, same/different-value overlaps,
explicit unchanged-byte claims, bounds/resizing, stale hashes, cache
round-trips, actual cold/warm cache files, corruption and valid-checksum
invalid-header caches. It also verifies PSX resource actions cannot bypass validation through an otherwise valid
warm cache. Growth coverage includes sequential resized source views,
IPS/IPS32 gap filling, shrink/oversize rejection, protected-header/checksum
validation, single-package cold/warm rules and native owner transfer,
allocation failure and simulated teardown.

Build and run from a Visual Studio developer prompt:

```bat
cmake -S tools\ketchup-deps -B x64\ketchup-checks -A x64 -DKETCHUP_BUILD_CHECKS=ON
cmake --build x64\ketchup-checks --config Release --target test_ketchup_rom test_ketchup_delta test_ketchup_package --parallel
x64\ketchup-checks\Release\test_ketchup_rom.exe
x64\ketchup-checks\Release\test_ketchup_delta.exe
x64\ketchup-checks\Release\test_ketchup_package.exe
```

Use another build directory and `-A Win32` for the 32-bit core checks;
the injected GB adapter itself remains x64-only.

The optional real-source mode reads your local executable and cartridges:

```bat
x64\ketchup-checks\Release\test_ketchup_rom.exe --native ^
  "GAME\MGS MC2 Bonus Content.exe" ^
  "GAME\windata\alldata\system\roms\GhostBabel_eu.gb" ^
  "GAME\windata\alldata\system\roms\GhostBabel_jp.gb" ^
  "gb-proof"
```

Omit the final directory argument for verification without exporting a
fixture. These extracted ROM paths are local test inputs, not a required
runtime installation layout: native loading captures the actual incoming
cartridge.

This mode reconstructs built-in tables directly from the inspected PE,
including the loader's zero-filled virtual data tail. It does not launch
the game. On x64 it also runs the inspected MBC5 writer, native trap lookup
and special-opcode dispatcher in a private mapped copy. Recording shims
replace the memory-map sink, callback actions and final normal-instruction
decoder. That checks native addressing and trap recovery/routing, not full
emulator startup, callback side effects, native heap initialization or
arbitrary runtime changes to tables/source globals.
Runtime baseline hashing rejects any mismatch.

### Process-separated growth cache regression

The real-source harness can retain a **separate verification cache** between
invocations. Run these as two separate processes, with identical inputs:

```bat
x64\ketchup-checks\Release\test_ketchup_rom.exe --cache-cold ^
  "GAME\MGS MC2 Bonus Content.exe" ^
  "GAME\windata\alldata\system\roms\GhostBabel_eu.gb" ^
  "GAME\windata\alldata\system\roms\GhostBabel_jp.gb" ^
  "gb-growth-check-cache"
x64\ketchup-checks\Release\test_ketchup_rom.exe --cache-warm ^
  "GAME\MGS MC2 Bonus Content.exe" ^
  "GAME\windata\alldata\system\roms\GhostBabel_eu.gb" ^
  "GAME\windata\alldata\system\roms\GhostBabel_jp.gb" ^
  "gb-growth-check-cache"
```

`--cache-cold` requires a new directory, creates separate EU/JP caches and
requires initial misses. `--cache-warm` requires that directory and each
expected key to exist: a missing file fails rather than becoming a cold
fallback. Both modes reconstruct the real built-in baselines, compile
the growth proofs, require complete golden-image equality and rerun the
other cartridge tests. On x64 this includes the native MBC5 and trap
lookup/dispatch checks. Each release prints its first cache result,
process ID and full-image digest. Neither mode exports proof packages.

Do not point these commands at the installed game's cache. The generated
verification cache contains complete cartridge data; keep it local and
remove only the dedicated test directory when finished. It is not a
distributable fixture. These tests establish cross-process reuse through
the production cache reader, **not** a live application restart, reset,
save-state round trip or backend-disable pass.

### Metadata-only proof output

The exported fixture contains EU/JP `header-proof` packages with a BPS action
followed by xdelta. They recalculate only the two global checksum bytes
after the stock built-in edits, leaving all code, artwork and gameplay data
unchanged. **This is intentionally nonvisual**, proving original identity
can survive a changed checksum rather than guessing at a resource edit.
No original ROM or reconstructed cache is included in the fixture.

Recorded original and reconstructed identities:

| Identity | EU SHA-256 | JP SHA-256 |
| --- | --- | --- |
| Original source | `90d3bb23de52e642ce361f9688910f3dc3669427452de6290589e72b1f22311f` | `e2bd68276538c8eb939fc1d7a65c7caf54cab09ca3bbf9d819b94344582717f7` |
| Built-in baseline | `ac2c91a973aedcc25de894da1776e2867e4cd4b8ac53207103f79aa92246edd0` | `66420dfb2cb55ba09f64f838470a62c5efa6b2b0ab5e9de1c43442f091712444` |
| Proof output | `3b61009e0eacc15d218da34718ae191f6a9347ca058554185740e4b22443221b` | `21489075014ed14b816e5c63218ec89530b599a6da0144715d67fe864e435814` |

The EU assets total 71 bytes (33-byte BPS + 38-byte xdelta); JP assets
total 68 bytes (31 + 37). Both strict filesystem manifests reproduce their
expected complete cartridge exactly.

Recorded checks pass on x64 and Win32, including identical real EU/JP
outputs, and under fully instrumented x64 AddressSanitizer. Both Release
ASI builds pass; the Win32 build preserves the platform-disabled adapter.
The existing decoder/package suites pass, and the real PSX package
regression still reproduces its exact golden output, all 543 destination
payloads and cold/warm persistent cache. CI runs the decoder-linked suites
through CMake and gates preview/release publication on that matrix.

The broader standalone runner passes the Ketchup resource/source/PNG and
other preceding checks but is blocked at the unrelated
[`test_ram_patch.cpp`](../../tests/test_ram_patch.cpp), whose included
`src/m2fix/ram_patch.h` is absent from this worktree. This is not a full
standalone-suite pass. Its failure is returned explicitly; no missing
header or unrelated RAM implementation was recreated for this milestone.
Installed game files, INI, ROMs and mods were not changed by these checks.

## Live acceptance gates

Offline checks do **not** certify live native hook execution or gameplay.
With the game closed, copy the fixture's `MGBC2_GhostBabel` directory into `mods`,
deploy the new ASI and set `[Ketchup] Enabled = true`:

1. Cold-start EU. Require the native enabled message, matching source and
   baseline hashes, then `Prepared 1 packages` with `cache created`,
   `published before initial bank copies` and the expected output digest.
   Normal startup/gameplay is expected; the proof has no visual change.
2. Fully exit and restart the same selection. Require `cache hit` and
   the same digest. Returning only to the title screen is not evidence of
   cross-process cache reuse.
3. Repeat with JP, confirming its separate original identity/output.
4. With the game closed, remove or disable only the EU proof. Verify EU
   loads without its package publication while JP remains independently
   patched. Restore the package only while closed.
5. Exercise reset, title return and same-configuration save-state loading.
   Do not assume states made with different mod content are compatible.
6. Set `[Ketchup] Enabled = false`, restart and confirm stock loading/no native GB
   hooks. Record the EXE/ASI hashes, INI, package manifests and game log
   alongside each observation.

The next resource-authoring proof should be a separately verified visible
ROM edit. It must not be inferred from this metadata-only fixture.

## First live publication and cache pass: 2026-10-24

The user reported normal operation and supplied the installed game log and
`ketchup-cache` directory. The captured session runs from 15:53:31 to a
normal `Game Exit` at 15:54:36. The deployed ASI matches the verified build:

`a30c78235f69c315532a665dbf8cf8a61c7c701790755e6ca7cca0ab510fa2e6`

The native hook pair is enabled, both original source/built-in baseline
hashes match the recorded inputs above, and every logged publication
matches its expected complete proof output:

| Selection | Cache result | Logged package preparation |
| --- | --- | --- |
| EU, first creation | Created | 54.6 ms |
| EU, subsequent creation | Hit | 8.1 ms |
| JP, first creation | Created | 28.9 ms |

These timings measure the logged package-preparation phase, not total
startup time. Both EU creations occur within the same logged process.

A read-only verifier using the production package/cache readers checked
the actual installed manifests and assets, recomputed both expected cache
keys, and validated file magic, exact length, key, SHA-256, protected
header and global cartridge checksum. Both complete cached images match
the expected proof outputs above:

| Selection | Cache key | Cache bytes | Cartridge bytes |
| --- | --- | --- | --- |
| EU | `544096157c5abc190a53be2a395ddd46b909d8f3f7cbe2d09b751f754bdd085a` | 4,194,440 | 4,194,304 |
| JP | `b97e1bb4a379cc219a683c896d4e15eeecdf84f199e72e80b40331c147dbf62c` | 2,097,288 | 2,097,152 |

No pending cache files or logged error/critical entries were found.
The log records both EU and JP game-loop entry, restart callbacks, title
returns and normal exit. These observations, together with the user's
successful play report, establish the first live pre-bank publication
and same-process EU cache-reuse pass.

This capture alone does not establish cross-process cache reuse, JP warm
reuse, explicit save-state round trips, disabled-package/disabled-backend
isolation or read-back of every emulator bank after reset. Those remain
distinct acceptance gates; ordinary SRAM capture and restart messages
must not be treated as proof of all of them. A visible resource edit and
cartridge growth also remain unvalidated. Installed game files and caches
were inspected read-only, and the temporary verifier was removed.

## Visible menu proof

The optional `--menu` authoring mode produces a small, reversible text
edit for both inspected EU and JP cartridges. The guest main-menu
**OPTION** entry becomes **K2 MOD**, and the matching option-screen
heading changes to **K2 MOD**. The selection still opens the normal
options screen; no settings or menu handlers are changed.

This is a ROM text resource edit, not a host UI overlay or a compressed
script replacement. The menu uses its own tile-ID encoding. The six
replacement bytes are `14 02 3C 16 18 0D`; `3C` is the menu's blank.
The public [mgsgbLz character map](https://github.com/romhack/mgsgbLz)
provided an initial encoding hint, but its script-space code `2F` is not
the blank used by these inspected menu records.

### Verified layout and output

| ROM fact | EU | JP |
| --- | --- | --- |
| String pointer table | `0x6B6C` | `0x6B6D` |
| Guest table-indexing routine | `0x6B39` | `0x6B3A` |
| Main-menu label bytes, table index 5 | `0x6C50..0x6C55` | `0x6C51..0x6C56` |
| Option-screen heading bytes, table index 33 | `0x6D21..0x6D26` | `0x6D22..0x6D27` |
| Final global checksum | `D747` | `483B` |
| BPS / xdelta asset sizes | 50 / 39 bytes | 48 / 38 bytes |

The authoring check verifies the guest routine's instruction signature,
both pointers, original glyphs, padding and `FF` terminators before editing.
All record lengths, pointer bytes, surrounding padding, ROM geometry,
code and other resources are preserved. Exactly twelve cartridge bytes
differ from the native baseline: ten label bytes and both global-checksum
bytes. The unchanged `O` in each six-character label is not rewritten.

The BPS action changes the labels against the built-in baseline. The
following xdelta action reads that package-local result and recalculates
both global-checksum bytes. These patches contain only authored
replacements and delta references, not a ROM or full cached image.

| Identity | EU | JP |
| --- | --- | --- |
| Output SHA-256 | `c475070322802fe129b3637793942bce3bf4da061746c7dcca317914b9bc0d94` | `646a0e8a6f60ea6e4d9c5691e7cbc81031309ec9e599accb9ba9f9f4008f2dc9` |
| Exported package cache key | `228b2c1e73c1400138ae06bc40552206240b81f3af928f172239b71017839849` | `4d53d0857b2c74842ac53d3c92936a782c750a9029717cc627bee9b5140b3165` |

The complete output hashes were independently calculated from the
previously verified live metadata-proof images, then reproduced from
original ROMs plus the inspected executable's native edits. Both
architectures reproduce the same outputs, enforce the twelve-byte
footprint and protected header, and pass actual cold/warm cache checks.
Exported manifests and assets are reloaded through the production
package loader and must reproduce the exact golden cartridges.
The fully instrumented x64 AddressSanitizer pass also succeeds. Regenerating
the original metadata proof still produces all six original files
byte-for-byte. The compiler-version change above intentionally selects
new production cache keys without changing those package files.
Those offline checks alone are not an emulator-rendered screenshot or
live validation. The recorded live menu pass below supplies separate
evidence of actual guest-visible rendering.

### Exporting and installing

Use a fresh output directory; existing proof files are not overwritten:

```bat
x64\ketchup-checks\Release\test_ketchup_rom.exe --menu ^
  "GAME\MGS MC2 Bonus Content.exe" ^
  "GAME\windata\alldata\system\roms\GhostBabel_eu.gb" ^
  "GAME\windata\alldata\system\roms\GhostBabel_jp.gb" ^
  "gb-menu-proof"
```

All three real-source modes run metadata, visible-menu and growth checks.
Only the selected proof is exported: `--native` exports `header-proof`,
`--menu` exports `menu-proof`, and `--grow` exports `growth-proof`.
Omitting the final directory runs checks without exporting.

With the game closed:

1. Disable the previous **header-proof** package in both release folders
   (`"enabled": false`), or move those package directories outside the
   selection folders. Renaming a directory inside the selection folder
   does not disable it.
2. Copy the exported `MGBC2_GhostBabel` directory into the game's `mods`
   directory. Each release receives a `menu-proof` directory containing
   `ketchup.json`, `proof.bps` and `proof.xdelta`.
3. Keep `[Ketchup] Enabled = true`. The already validated ASI supports these packages;
   this authoring change requires no replacement ASI.
4. Start EU or JP, advance to the guest main menu and look for **K2 MOD**
   in the former **OPTION** slot. Open it and confirm the matching heading
   and normal settings behavior. Return to the title, retry, then test
   the other release. A complete application restart is also useful for
   checking cross-process cache reuse.
5. Check for one prepared package and the exact corresponding output hash
   above. Keep the log/cache capture for independent verification.

**Do not enable header-proof and menu-proof together.** They intentionally
claim different final checksum values, so the transaction correctly rejects
instead of choosing one silently. This combination is tested explicitly.
No cache deletion is needed when switching proofs; the new package
selects a different verified key.

To reverse the edit, close the game and disable/remove `menu-proof` from
both release folders, then restart. Installed ROMs and the executable are
never rewritten. Explicit reset/save-state behavior and disabled-package
isolation remain separate acceptance checks, not claims inferred from
the offline fixture or the live menu screenshots.

### Recorded live menu pass: 2026-10-24

The user reported success and supplied two screenshots showing **K2 MOD**
in the guest main menu and the matching option-screen heading. The options
screen retains its normal radar, text-flow and exit controls. This verifies
actual consumption and rendering of the edited ROM labels, not just
successful cache construction.

A read-only verifier loaded the actual installed EU/JP manifests/assets
through the production package loader. Both select exactly one enabled
`menu-proof` package and reproduce the documented cache keys. Both actual
cache files pass exact length, magic, key, protected-header and complete
output SHA-256 validation, contain both expected label byte sequences,
and have the correct recomputed global cartridge checksums. Their full
outputs match the golden identities above.

The retained log starts with module initialization at 16:42:18.304 and
records the JP source/baseline identities and exact golden publication:

| JP creation | Logged package preparation | Cache result |
| --- | --- | --- |
| 16:42:23 | 4.1 ms | Hit |
| 16:42:39 | 4.9 ms | Hit |

The JP cache was created at 16:40:48, before this application's captured
startup. Its first cartridge creation already hits that pre-existing
persistent entry, establishing reuse across startup as well as the later
same-process hit. These timings cover package preparation, not whole-game
startup. The retained log contains no EU publication or EU warm timing;
the EU prepared image is independently confirmed by its actual cache
and the user's successful report.

No error/critical log entries were found. The older metadata-proof cache
files remain present but are not selected packages; they need not be
deleted. This pass confirms visible menu rendering and JP persistent
reuse, not all reset/save-state, disabled-package/backend or ROM-growth
behavior. Installed game files/caches and the read-only screenshot
attachments were not modified. Temporary inspection images and the
cache verifier were removed after verification.

## Controlled cartridge growth: appended-bank proof

The `--grow` mode exports a separate **growth-proof** package for each
release. It doubles the effective native cartridge, mirrors the original
data into the appended half, and changes the main-menu label and options
heading to **K2GROW only in the appended copy**. The original bank-1
labels still say OPTION. This is not a host overlay: seeing K2GROW
requires guest consumption of data beyond the original ROM end.

| Proof fact | JP | EU |
| --- | --- | --- |
| Original / expanded length | 2 / 4 MiB | 4 / 8 MiB |
| ROM-size code | `06` to `07` | `07` to `08` |
| New label's physical bank | 129 (`0x81`) | 257 (`0x101`) |
| Authored BPS / xdelta bytes | 405 / 39 | 409 / 39 |
| Total patch bytes | **444** | **448** |
| Changed original-region bytes | 114 | 117 |
| Declared trap banks / relocated trap sites | 14 / 39 | 13 / 33 |
| Header / global checksum | `20` / `8B74` | `0C` / `A6CC` |
| Complete output SHA-256 | `00cc4b98e0b2337d3361a60d873a1409978d05b0f6d67cb9f78233a67114fdac` | `6c3b13f833abff2ccd0de329f678afe96cf04561d6f812469ce918af7caf662f` |
| Current package cache key | `d7d0f36e7c3d7b59c6943142d38d2e0e757bbc98be8af6ed22a0c7aeac27c440` | `773fd62476d325c41814972c6c50f3ccfcaa20254deff522734a34b711bb75c6` |

### Authored selector and compact reconstruction

The first BPS action uses source-copy references for the appended mirror;
it does not embed megabytes of original game data. It also changes the
ROM-size/header checksum and the appended labels. The following xdelta
action sees the enlarged package-local source and finishes the global
checksum. The authoring test enforces a combined patch budget below 1 KiB.
Only manifests and these authored deltas are exported, never a ROM/cache.
Corrected proof manifests use `mod_version` **1.1** and explicitly map
native trap banks; the BPS/xdelta assets and complete cartridge hashes
are unchanged from the first growth proof.

Each inspected fixed bank contains 51 `LD (2100h),A` bank-selector
instructions. The proof replaces each three-byte instruction with
`CALL 3000h`, preserving code lengths and branch targets. Verified FF
padding holds an eight-byte JP or eleven-byte EU trampoline:

- JP preserves AF, sets bit 7 of the requested low bank and writes it.
  The doubled 4 MiB cartridge selects the appended mirror while retaining
  the original cartridge's seven-bit logical mirroring.
- EU preserves AF, sets the MBC5 high bit, then writes the requested low
  byte. The first boot selection is under DI; thereafter the high bit
  remains set and each effective bank change uses the original low-byte
  write. Mirrored bank self-identifiers retain their logical values.

No unconditional DI/EI, mapper replacement or production bank-alias hook
is added. AF and the call stack are preserved. All original banked bytes
remain intact in the first half; only the two labels differ in the mirror.
This deliberately conservative proof is not an automatic relocator for
arbitrary guest resources.

### Verified offline coverage

The complete expanded images match golden hashes independently derived
from the previous live cache's verified baseline and the original source,
then reproduced from the inspected PE's native tables. Strict exported
manifest reload, full output comparison and actual cold/warm cache files
pass for EU and JP. Regenerating the older header/menu fixtures preserves
their six files each byte-for-byte; their versioned cache keys change.

On x64, the suite executes the pinned native MBC5 handler for both internal
mapper variants, all 256 logical low-bank values and all 16 valid flag
combinations. A tiny interpreter runs the authored selector and verifies
AF/stack preservation; a recording shim observes the actual native mapping.
The resulting pointers expose JP bank 129 and EU bank 257 and their new
labels. Keeping the original raw length demonstrably mirrors back to the
old bank; keeping EU's original declared size demonstrably disables bit 8.
These negative controls verify the exact native growth requirements.
The suite also executes the native trap lookup at RVA `0x47BB0` and
special-opcode dispatcher at `0x4DA60`. Without relocated metadata,
appended sites recover `40`, reproducing the dump's recursion condition.
With the owned table, every banked source and destination site recovers
its original opcode and invokes its callback once. JP bank 134/address
`7264` explicitly recovers **EA**, not **40**. Table preparation,
publication, failed preparation, unpublished destruction and restoration
without clobbering a newer descriptor are separately tested.

Strict x64/Win32 cartridge, decoder and package checks pass, as does the
fully instrumented x64 AddressSanitizer run. Win32 reproduces the same
full images but does not execute x64 native instructions; the native
adapter remains x64-only. The real PSX regression still matches its
543-payload golden output and cold/warm cache. Release ASIs are built
with deployment events disabled.

The corrected x64 Release ASI SHA-256 is
`e2fcb91eac708e96686d6ccf6ac48655e710c81e9d58029e369d64fa55e2d52c`.
The installed crashing growth ASI was independently checked and remains
`44f6b02507fd9c594bd1d77b0b584b12cda149cbf1a94858d9ed4b7ef4f373ec`.
These checks did not deploy the build or change installed configuration,
mods, ROMs or caches.

This does **not** certify a complete guest boot, rendered growth labels,
the live native heap hand-off, reset or save-state loading. Those require
the separate live gates below.

### Exporting and live acceptance

Use a fresh output directory:

```bat
x64\ketchup-checks\Release\test_ketchup_rom.exe --grow ^
  "GAME\MGS MC2 Bonus Content.exe" ^
  "GAME\windata\alldata\system\roms\GhostBabel_eu.gb" ^
  "GAME\windata\alldata\system\roms\GhostBabel_jp.gb" ^
  "gb-growth-proof"
```

With the game closed:

1. Back up saves before testing. Disable/move **both header-proof and
   menu-proof**, and any other packages in the tested release folder.
   Exactly one enabled growth package is required. Do not delete saves
   or old caches to switch packages.
2. Deploy the **new x64 ASI** and its dependency notices; the earlier
   fixed-size ASI cannot publish enlarged cartridges, and the first growth
   ASI does not relocate native traps. Replace the previous `growth-proof`
   manifests with the corrected **1.1** exports as well as replacing the
   ASI. Copy the exported `MGBC2_GhostBabel` directory into `mods`; do not add
   a second enabled copy of the same package. Keep `[Ketchup] Enabled = true`.
3. Start with JP, using a fresh guest boot/reset rather than resuming a
   pre-growth quick/suspend state. Look for **K2GROW** in the main menu,
   open it and confirm the matching options heading and working controls.
   Check `Prepared 1 packages`, **4,194,304 bytes**, and JP's exact digest.
   Require **39 relocated native traps** (EU requires **33**).
4. Fully exit and restart with the same selection. Require a persistent
   `cache hit`, unchanged output and visible labels. Repeat with EU,
   requiring **8,388,608 bytes** and EU's exact digest. EU's visible result
   specifically exercises the ninth MBC5 bit.
5. Exercise in-game reset/title return and a save-state round trip made
   **with this same growth package enabled**. Verify labels and ordinary
   gameplay afterward. Do not load states made with the stock cartridge,
   header/menu proofs or different mod content: layout-mismatched states
   are not certified or guaranteed to be rejected automatically.
6. Close the game, disable only JP's growth package and fresh-boot JP to
   check stock OPTION/no package publication while EU remains expanded.
   Finally set `[Ketchup] Enabled = false`, restart and confirm stock loading with no
   native GB hooks. Keep logs, selections and relevant cache files for
   read-only verification.

The state loader's serialized driver span includes bank state, but excludes
the initial fixed-ROM copy. That is useful evidence, not proof of full
state compatibility. Ordinary restart/SRAM log messages alone do not pass
these explicit reset, state or disable gates. Growth remains experimental
in scope; the later [live lifecycle acceptance](#live-lifecycle-acceptance-2026-10-24)
records those observations for this specific proof, not arbitrary mods or
layout-mismatched states.

For a reproducible live lifecycle pass, keep the following three sessions
separate. Preserve a copy of `MGSM2Fix.log` **after exiting each session and
before starting the next**, since a later launch can replace it. Keep the
matching settings/manifests with each log; do not redistribute cache payloads.

The packages in this checklist are the already installed
`mods\MGBC2_GhostBabel\GhostBabel_JP\growth-proof` and `mods\MGBC2_GhostBabel\GhostBabel_EU\growth-proof`,
both with `"mod_version": "1.1"` and `"enabled": true` in their respective
`ketchup.json`. Each folder retains its manifest, `proof.bps` and
`proof.xdelta` together. No new package download, header-proof or menu-proof
is needed. For session B, change only JP's `"enabled"` value to `false`;
for session C, restore it to `true` before setting `[Ketchup] Enabled = false` in the INI.
Make every selection/configuration edit with the game closed.

| Session | Selection before startup | Actions and required observations |
| --- | --- | --- |
| A: unchanged growth | `[Ketchup] Enabled = true`; corrected growth-proof 1.1 enabled for both releases | Fully restart the application. Fresh-boot both JP and EU rather than resuming an old state. Require K2GROW in both menus and headings, JP 4 MiB / 39 traps and EU 8 MiB / 33 traps, cache hits and the exact growth digests. For each release, exercise the actual reset/title-return controls and make/load a new state in a spare slot with this same growth selection; verify restored gameplay and labels. |
| B: independent package disable | Game closed; disable only JP growth; keep EU growth enabled | Fresh-boot JP: original OPTION and no JP package publication. Fresh-boot EU: K2GROW, 8 MiB, 33 traps and a cache hit. Do not load a growth JP state while its package is disabled. |
| C: backend disable | Game closed; restore JP's enabled flag, leave both packages present, set `[Ketchup] Enabled = false` | Restart and fresh-boot both releases: original OPTION and no native GB hook-installation or package-publication messages. Do not resume growth states. |

Back up saves before session A and do not overwrite existing state slots.
Record reset/title return and state-load observations explicitly, including
which region was tested; a preparation log cannot prove these actions.
Restore the desired package/backend settings only with the game closed.
The corrected installed ASI and 1.1 packages suffice for this checklist;
the process-separated test modes change no runtime code.

### First growth live failure and dump-driven correction: 2026-10-24

The user reported a white screen followed by a crash when loading JP.
The supplied full-memory dump records `C00000FD` (stack overflow), with
native frames repeatedly returning to RVA `0x4DA91`. Publication itself
succeeded twice: JP's complete 4 MiB output matches the golden hash,
first cold in 56.1 ms and then warm in 8.8 ms.

The dump's guest PC is `7265`, so the executing trap is at `7264`.
The active physical bank is **134 (`86`)**. The original native entry is
bank **6**, guest address `7264`, original opcode **EA**, callback RVA
`0x44740`. The first proof mirrored the `40` trap byte but not its banked
metadata. The unmatched lookup returns `40` with dispatch enabled, which
calls the same special-opcode handler recursively until the host stack
overflows. This was a missed native-consumer requirement, not evidence
that the allocation or cache failed.

The corrected manifests explicitly relocate 39 JP / 33 EU native trap
sites. Original callbacks and bank state are preserved; no fallback opcode,
bank masking or disabled native edit hides the failure. Native regression
tests now reproduce the exact missing-map condition and verify corrected
dispatch, including the dump's bank/address/opcode. The original dump,
installed ASI, selections and caches were left unchanged by the fix.
At the time of that correction, a successful live boot/rendering pass
still awaited user testing; the following capture supplies the first
successful live evidence. The previous banking-only offline pass was
insufficient.

### Corrected live growth pass: 2026-10-24

The user reported normal operation with the corrected build and supplied
the installed cache directory and a screenshot. The screenshot visibly
shows **K2GROW** in the guest main menu, alongside STAGE SELECT and
VR TRAINING. This confirms rendered consumption of the appended label,
not merely acceptance of a larger buffer. The image itself does not
identify the selected region or show the options-screen heading.

The installed ASI matches the corrected x64 build:

`e2fcb91eac708e96686d6ccf6ac48655e710c81e9d58029e369d64fa55e2d52c`

The retained log starts at 18:53:47 and ends with normal `Game Exit` at
18:55:04. All three native hooks are enabled. Both releases retain their
expected original source and effective baseline hashes, and every
publication has the expected full-image digest:

| Creation | Cartridge bytes | Relocated traps | Cache | Preparation |
| --- | --- | --- | --- | --- |
| JP, 18:53:52 | 4,194,304 | 39 | Created | 55.9 ms |
| JP, 18:53:59 | 4,194,304 | 39 | Hit | 10.5 ms |
| EU, 18:54:39 | 8,388,608 | 33 | Created | 105.5 ms |

These timings cover package preparation, not final native allocation/copy
or whole-game startup. The JP hit is within the same process; both new
caches were created after this application's startup.

A temporary read-only verifier using the production package/cache readers
checked the actual installed selections, not just exported fixtures.
Each release selects exactly one enabled **growth-proof 1.1** package,
with 14 JP / 13 EU explicit trap-bank mappings. Manifest/source pins,
asset hashes and recomputed cache keys match the corrected exports above.
The actual cache envelopes are 4,194,440 bytes for JP and 8,388,744 for EU.
Both pass magic, exact length, key, full payload digest, protected header
and header/global checksum validation.

Both complete cartridges match their golden images. The original bank-1
labels remain OPTION while both appended labels contain K2GROW.
Reconstructing the mirrored native baseline reproduces its expected
SHA-256; compiling the actual installed assets against it reproduces
each entire cached cartridge byte-for-byte. No error/critical log entries
or pending cache files were found. Older caches remain present but are
not the selected keys.

This establishes the first successful corrected live growth/publication
pass, visible appended-label rendering and same-process JP cache reuse,
including successive JP and EU creations and normal exit without the
earlier trap recursion. It does not by itself establish cross-process
growth-cache reuse, EU warm timing, independently region-labelled
screenshots for both appended menu/heading pairs, explicit reset and
same-package save-state round trips, or package/backend-disable isolation.
Those remain separate acceptance gates; ordinary restart/SRAM messages
are not substitutes.

Installed game files, selections, caches and the original read-only
screenshot were not changed by verification. The temporary verifier and
converted inspection image were removed afterward.

### Process-separated offline lifecycle checks: 2026-10-24

The new cold/warm verification modes passed for both real releases in
each build configuration below. Cold and warm invocations had distinct
process IDs, and both complete growth images matched the goldens above:

| Build | Cold process | Warm process | EU / JP first warm result |
| --- | --- | --- | --- |
| Strict x64 | 50984 | 35744 | Hit / hit |
| Strict Win32 | 50664 | 56088 | Hit / hit |
| x64 AddressSanitizer | 44284 | 50124 | Hit / hit |

The x64 runs also passed the actual native MBC5 writer, trap resolver and
special-opcode dispatch checks for all 33 EU / 39 JP relocated sites,
including the original JP dump site. Win32 checks the portable compiler,
metadata and complete images without executing x64 native instructions.
The ASan link retains its existing nonfatal `/DEBUG` recommendation.

Negative runs rejected an existing cold directory, a missing JP warm key
(after successfully reading EU) and a nonexistent warm directory. They
did not rebuild missing files or change either cached image. The original
no-export `--grow` mode also passed unchanged. Dedicated verification
caches were removed after testing; installed caches were never modified.

Only the standalone cartridge test and this guide changed for this
follow-up; the deployed corrected ASI and growth-proof 1.1 packages are
still current. This is offline cache/lifetime regression coverage, not
a claim that live reset, save states or disabled-backend sessions passed.

### Live lifecycle acceptance: 2026-10-24

The user completed sessions A/B/C above and reported that all behaved as
expected, supplying four preserved application logs. Read-only inspection
confirms separate application startups, exact growth identities, persistent
cache hits and the expected package/backend isolation:

| Session and log | Recorded application interval | Package observations |
| --- | --- | --- |
| A, EU: `MGSM2Fix-en.log` | 19:13:43 to 19:14:37 | Two 8,388,608-byte cache hits, 33 relocated traps each, 21.1 / 18.0 ms preparation. |
| A, JP: `MGSM2Fix-jp.log` | 19:15:49 to 19:16:17 | Two 4,194,304-byte cache hits, 39 relocated traps each, 12.6 / 10.4 ms preparation. |
| B: `MGSM2Fix-en-only.log` | 19:16:59 to 19:17:54 | JP baseline identified twice without package publication; the intervening EU creation retains its 8,388,608-byte cache hit, 33 traps and exact growth digest, in 17.9 ms. |
| C: `MGSM2Fix-none.log` | 19:19:13 to 19:20:01 | `NativeGB: false`; both EU and JP ROM selections recorded, with no native GB hook-installation or package-publication messages. |

Every growth publication retains the exact source/baseline/output hashes
recorded above. The persistent cache files still have their original
18:53:52 JP / 18:54:39 EU write times, before all four new application
startups. These are live cross-process growth-cache hits, not just the
offline two-process regression or reuse within the earlier application.
The second A creation in each release additionally shows same-process
reuse. Preparation timings exclude the final ownership transfer/copy.

Both A logs contain `play_standalone_try_reset_emulator(replay=0)`,
`onMachineRestart()` and `_exec_ReturnTo_MainMenu` events. The user's
confirmation supplies the successful visible menu/heading behavior,
continued operation after reset/title return and the same-growth-package
state round trips for both releases. The logs do not independently
identify a successful explicit state-save/load pair; ordinary SRAM
capture and restart lines are not treated as that proof. Stock OPTION
with JP disabled, continued EU K2GROW, and stock behavior with the
backend disabled are likewise user-observed outcomes, corroborated by
the publication/configuration evidence above.

All four logs end with normal `Game Exit`, with no error/critical entries
or Ketchup transaction rejections. Each retains the separate
`Sqrat::BindFunc pattern scan failed` warning, also present in the
backend-disabled control; it is not a GB package failure and was not
changed for this verification.

The installed ASI still matches the corrected x64 SHA-256
`e2fcb91eac708e96686d6ccf6ac48655e710c81e9d58029e369d64fa55e2d52c`.
This closes the scoped lifecycle acceptance gates for growth-proof 1.1
on the inspected JP/EU executable. It does not certify long gameplay,
arbitrary code/address relocation, automatic rejection of stock or
different-mod states, or other executable revisions. No new ASI,
package changes, deployment, configuration/save edits or commits were
made during this log verification.

# Current work — Integral English patches

This is the current contributor handoff. Installation is in [README.md](README.md),
build commands in [BUILDING.md](BUILDING.md), and test scope in [COVERAGE.md](COVERAGE.md).
The dated session record and prior local deployment details are preserved in
[HANDOFF-ARCHIVE.md](HANDOFF-ARCHIVE.md) and [HISTORY.md](HISTORY.md). They do not
describe the current installed state of any machine.

## Current source state

- The branch already contains upstream commit `97172f5`; the old instruction to
  rebase from 3.6.0 is obsolete. Read `resource.h` for the ASI version and use
  `git log`/`git merge-base` to assess any future upstream changes.
- `rebuild.py` is the supported asset builder. It builds from original inputs
  into a new directory, without installing anything. Collection packages include
  the English sets, both grenade addons, matching companions, and hash-pinned
  `ketchup-legacy.json` ordered-group manifests in the story/VR folders. Raw
  packages include their correction and sector parity, without these manifests.
- Package contents and counts come from the generated README, build report,
  and SHA256SUMS. A historical `reproNN` artifact is not the current release.
- Optional unlocks are off in the committed INI. Actual game settings are local
  state; inspect the user's installation rather than assuming a recorded state.

## Maintenance validation recorded 2026-09-12

Release x64 and x86 ASIs built successfully. All 52 data-free Python tests and
the native patch/range/RAM tests passed. A clean collection build produced its
English assets and both grenade layouts; all four English/grenade plans passed
against the real VR stages, including exact non-digit bytes and decoded textures.
Both USA discs passed the static brightness payload/texture check. The package
manifest, ZIP contents/integrity, and recorded source hashes were verified.

The tested collection ZIP has SHA-256
`a41a447222fb6fa2cc81c5737864ff20f5a9b0722178756ea784649f80a2248a`.
This identifies that test artifact, not a future release. No patches or ASIs
were installed into the game, and no gameplay or new raw-disc build was tested.

## Subsequent validation recorded 2026-10-26

The data-free Python suite now has 58 passing tests. Native option, RAM,
disc-change handshake and primitive-initialization tests pass. The user confirmed
silent opposite-disc save loading and the normal story disc-change prompt with
the collection handshake build; this replaces the corresponding outstanding
disc-switch item below, not the broader gameplay matrix. Protocol and recorded
live evidence are in
[MGS1 disc-change handshake](../../docs/dev/MGS1-disc-change-handshake.md).

The generic native importer now uses declared groups rather than recognizing
English filenames. Unchanged accepted story PPFs plus newly generated manifests
passed independent Mint/English comparisons on both discs: 95 complete stage
oracles, eight file oracles, all 3,763 boot RAM write values/masks, and identical
cold/warm output per disc. Older installed bundles require matching manifests
when upgrading the runtime; see [BUILDING.md](BUILDING.md).

VR's three nonempty English/grenade selections also passed all 105 canonical
complete-stage oracles each, with and without the real selected official CD
baseline. An English mission stage retained an unused zero-filled final
sector; the generic legacy normalizer now verifies and removes such tails
without accepting nonzero data or weakening strict package parsing.
These comparisons are offline evidence, not VR gameplay/toggle acceptance.

The generalization and official-patch integration are now deployed for an
authorized official-CD test. Both story manifests
match the unchanged installed PPFs. Only `DisableCDROM` changed to `false`;
RAM/font disables and unrelated settings were preserved. The first run exposed
duplicate Squirrel tail-return callbacks finishing the same RAM capture twice.
The dispatcher-level fix preserves strict RAM scope checks and passes native
regressions and Release x64/x86 builds. The corrected ASI/PDB were redeployed
without changing the current user-edited INI or mod payloads.

The live retry passes startup into title/opening; the log confirms cold/warm
disc-1 publication, disc-2 publication and a disc-change acknowledgement,
without MGSM2Fix critical/error entries or a new dump. The user subsequently
confirmed correct appearance/gameplay and the disc transition with ordinary
RAM still disabled. The runtime, symbols, INI and log were backed up with
a verified rollback script; the failed run and retry log are retained. See the
[deployment record](../../docs/dev/Ketchup-v2-verification.md#official-cd-test-deployment-2026-10-26).
The dated September results above remain historical evidence, not a description
of the installed package.

The newer source now projects selected ordinary RAM records into that same
official disc baseline using the existing per-disc RAM mapping, composes once,
then maps the final boot writes back to RAM at initialization/reset boundaries.
The control mailbox remains separate; official-only bytes are not periodically
repaired. All eight installed English/Mint RAM/highp combinations pass offline,
including exact final RAM values/write masks and cold/warm equality. The
RAM-enabled runtime is now installed. Its first startup exposed stale Japanese
RAM ownership during Integral initialization; the corrected scope-handoff
retirement passes startup, cold/warm publication and the logged disc-2
handshake. All mods/manifests and the authorized INI remain unchanged on retry.
Broader RAM-enabled gameplay and reset/save-state acceptance remain outstanding.

The subsequent item-description distortion was isolated to official CD font
metrics, not RAM string conflicts: lowercase `e`/`p` widths changed from eight
pixels to seven without repacking their bitmap rows. `DisableFont=true` now
filters those source-verified width-only writes at the shared registration
boundary. All 19 regional image selections were audited; six matching writes
on Integral disc 1 and two on Integral VR have unchanged glyph pixels.
The corrected x64/x86 runtime builds and strict font regressions pass.
With official CD and RAM enabled, the authorized live startup logged exactly
six filtered edits and successful English/Mint composition and RAM replay,
with no critical/error records or new dump. The user confirmed that the same
item-description text now renders correctly. All 517 mod files/manifests
remain unchanged; this is scoped visual acceptance, not the broader gameplay
matrix. See the
[font compatibility record](../../docs/dev/Ketchup-v2-verification.md#bitmap-fontcd-patch-compatibility-2026-10-26).

## Gameplay testing requested — still outstanding

The user will seek testers. Do not turn the following into completed checks
based on a successful build or static comparison:

- Regress the accepted opposite-disc save transition and normal story disc
  prompt after future runtime changes; do not infer continued correctness from
  direct stage selection. Broader story/text progression still needs coverage.
- Check the Psycho Mantis controller-port subtitle with a second controller.
- Inspect the four MISSION LOG location-name spellings on screen.
- Check VR mission RESULT, save/load, and PHOTOGRAPHING memory-card messages.
- Exercise the complete in-game English/grenade and optional-unlock toggle
  matrix, including restarts, and the Japanese grenade visual check.
- Keep the recorded raw-disc-specific visual gaps in the historical coverage
  record open until an actual test supplies evidence.
- After the scoped brightness filter and RAM repair changes, regress USA
  brightness modes and Integral text behavior with collection patches enabled.

For each report record source commit, package hashes, game version, disc,
collection/raw variant, relevant INI settings, exact route, and observed result.
Record fresh-boot and saved-game behavior separately when relevant. Do not
require testers to delete their saves.

## Maintenance rules

Preserve the port's scope: copy existing English counterparts without shortening
them; retain Japanese where no counterpart exists. Preserve original evidence
when correcting historical claims. Keep general MGSM2Fix changes documented in
[UPSTREAM.md](UPSTREAM.md), separate from the game-data build toolchain.
Run the Python and native tests before packaging. Verify packages against real
disc data using the commands in BUILDING.md. Do not infer release readiness from
file counts, matching hashes, or a tool's own success message alone.

There is no pending instruction to push, publish, deploy, or submit an upstream
PR. Those actions require the user's task authorization. Local work paths are
explicit environment/CLI settings, never public defaults.

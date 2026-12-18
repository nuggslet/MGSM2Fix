# Build and package the Integral patches

Run commands from `tools/integral-english` in PowerShell unless stated otherwise.
The builder writes only into a new output directory. Gameplay testing is separate.

## Prerequisites

- Master Collection MGS1 with Integral and USA story/VR images installed.
  Keep each `.bin` archive's companion `.psb.m` index. ROMs are found by name
  in the archive indices, not fixed offsets: depending on the installation's
  region, USA images may be in `windata/alldata.bin` or
  `windata/dlc/dlc_usa.bin`. Integral uses `windata/dlc/dlc_japan.bin`.
- Five retail executables in one directory: `int1.exe`, `int2.exe`, `us1.exe`,
  `us2.exe`, and `vrus.exe` (USA VR `SLUS-00957`). The collection's zero-filled
  ISO executable extents are not usable substitutes.
- The FoxdieTeam MGS decomp checkout containing commit `7964de7`, and the PSY-Q
  SDK tree accepted by that revision's `build/build.py --psyq_path`.
- Python 3.12+, Git, and packages from `requirements.txt` in this directory.
- For ASI/native tests: Visual Studio C++ build tools, initialized submodules,
  and root `requirements.txt`. CI uses toolset v143; local project defaults are
  inherited from upstream. Pass `/p:PlatformToolset=v143` if that is installed.

```powershell
git submodule update --init --recursive
py -m pip install -r requirements.txt
```

Supported executable SHA-256 values:

| Files | SHA-256 |
|---|---|
| `int1.exe`, `int2.exe` | `4b8252b65953a02021486406cfcdca1c7670d1d1a8f3cf6e750ef6e360dc3a2f` |
| `us1.exe`, `us2.exe` | `615e136083336957ed0b9b3805145bf5bbb35f7a16c2f160dba8f17bb71cc640` |
| `vrus.exe` | `8e8e59a97b5cc7cec137dd782fdeaa09097de1e53b1801c5617aa9132a2fb814` |

The Integral VR executable is built from the decomp and verified against the
hash in `rebuild.py`. All supplied executables are checked before compilation.
The repository's `roms/*.xdelta` restoration patches can recover retail images
from the corresponding installed washed ROM members. Apply them locally with
xdelta3's checksum verification enabled, then extract the PS-X executables.
Do not substitute another region or disable checksums to bypass a mismatch.
The collection's USA story images restore Rev 0, whereas this port's text
donor is Rev 1; supply its supported executable separately. The restored
Integral story and USA VR executables match the hashes above.

## Configure paths

`INTEGRAL_ENGLISH_WORK` names an existing root holding `work/`, not `work/`
itself. Without it, tools use `cwd/work`. Set it for standalone diagnostic tools.
The game is discovered via Steam; the decomp is searched for beside this repo.
Explicit invalid paths fail instead of silently selecting another installation.

```powershell
$env:INTEGRAL_ENGLISH_WORK = 'C:/mgs-work'
$env:INTEGRAL_ENGLISH_GAME = 'C:/Games/Steam/steamapps/common/MGS1'
$env:INTEGRAL_ENGLISH_DECOMP = 'C:/mgs-decomp'
py workdir.py
```

Replace these examples with existing local directories. The SDK defaults to
`<decomp>/../psyq`; use `--psyq` otherwise. Output must be a fresh path without
spaces and at most 65 characters because of the PSY-Q toolchain.
On Windows, use native Windows Git for the pinned-commit check. An MSYS Git
launched from Windows Python can alter `7964de7^{commit}`; if necessary prepend
`C:\Program Files\Git\cmd` to `PATH` for the build.

## Build assets

```powershell
py rebuild.py --output C:/mgs-build/collection --executables C:/mgs-inputs --psyq C:/psyq
py rebuild.py --output C:/mgs-build/raw --executables C:/mgs-inputs --psyq C:/psyq --variant raw
```

`--game` and `--decomp` override discovery. `--compare-deployed` is optional
for collection builds: it compares the generated English PPFs with the same
filenames in the installation. It is not needed for a clean build and is refused
for raw builds. It does not certify the state of arbitrary additional mods.

The collection package includes both grenade layouts built against its own
mission PPF. No installed mission PPF is used as a build input. JSON companions
are generated from the packaged bytes. Each story disc folder and the VR folder
also contains `ketchup-legacy.json`, declaring the ordered English group with
SHA-256-pinned members. The VR group includes the optional English grenade addon;
disabled members need not be selected. English patch ownership is checked;
grenade addons are alternatives and must not be applied together. Raw builds do
not emit these collection manifests.

Collection builds default to `--format package`, which ships each story disc
and the VR disc as an `integral-english` Ketchup package (`ketchup.json` plus
its assets) whose `mgs1_text` section selects English text for new games. The
VR disc also gets `integral-vr-grenade-fix` (the Japanese decal and briefing
digits) and `integral-vr-grenade-fix-english` (the decal only, since the
English briefings already say 4); `[Patches] GrenadeDelayFix` picks one.
Players need MGSM2Fix 4.0.5 or later and `[Ketchup] Enabled = true`. The PPFs
are still built, under `work/ppf`, and converted with `ketchup_prepare_stage
--export-package`, which refuses to finish unless the package rebuilds exactly
the same stages and files. Build the `ketchup_prepare_stage` target first, or
pass `--ketchup-tool`. Pass `--format ppf` for the PPF layout described above;
it is the default for raw builds and `--compare-deployed`, which is refused
for package builds.

Outputs are `Integral-English-<variant>.zip` (`-package` is added for package builds), `package/`, `build-report.json`,
logs, and retained inputs. The generated package README lists the actual PPFs
and counts; SHA256SUMS covers the packaged files including JSON companions.
The report records input, source and SDK hashes. Build environment details can
make ZIP hashes differ even when effective patch bytes are equal.
`requirements.txt` also includes Jinja2, required by the pinned decomp's linker
command-file generator; preflight checks it before creating the output.

### Collection disc-change compatibility

Collection builds require a runtime implementing the opt-in
[MGS1 disc-change handshake](../../docs/dev/MGS1-disc-change-handshake.md), with
either Ketchup backend. The rebuilt `abst` actor publishes its own state address
instead of relying on the collection accelerator's original function PC and
heap address. It waits for an idle command word and keeps that state alive until
acknowledgement. The separate story `change` overlay is untouched.

`ABST_MC_DISC_CHANGE` and `OPTION_MC_CONTROL_SETTINGS` are enabled together for
collection builds and disabled for raw builds. The report records these values
and the shared protocol header's hash. Raw builds retain the original logo and
disc-change flow and never publish a collection request. This protocol is
opt-in; it does not repair older binary-only mods automatically.

### Native composition with other mods

Keep all ten story English PPFs per disc and their matching
`ketchup-legacy.json`. The native importer loads this declared ordered group:
earlier edits to old stage allocations may be superseded by later relocations
into `DUMMY3M.DAT`. It composes the final live resources with other mods, not the
intermediate English steps as independent mods. No filenames receive an
implicit grouping privilege. Genuine conflicts between independent mods still
reject the transaction.

When upgrading an older collection package, install manifests generated from
those exact PPF bytes beside the story and VR sets. Do not copy a manifest for
another build: a stale selected-member hash rejects composition. This metadata
migration does not require changing any PPF payload. Preserve the older package
artifact instead of updating it in place.

Use MGSM2Fix 4.0.5 or later with `[Ketchup] Enabled=true`. PPF builds don't
select English text; choose it in the game's options. Preserve the native
DisableRAM/CDROM/Font settings of the working installation when replacing
the third-party translation. Select only one representation of each mod, and disable the translation
before installing English. Do not install an offline combined PPF alongside
its original inputs.

For offline inspection, the importer also loads adjacent group manifests.
Alternatively, `ketchup_prepare_stage.exe --legacy-group integral-english`
assigns subsequent `--legacy` PPFs to the ordered family. Supply them in filename
order, after any independent mod xdelta; `--legacy-group -` returns subsequent
inputs to independent mode. Grouped xdelta inputs are rejected. Group identity,
member order and byte overrides are included in the native cache key, while
independent-mod order does not affect it. The generic importer supports the
verified regional MGS1 profiles, not just Integral. Its official-patch priority,
RAM safety limits and current validation are described in
[Ketchup v2 verification](../../docs/dev/Ketchup-v2-verification.md).
Gameplay testing remains separate.

## Build the ASI and run tests

From a Visual Studio developer command prompt at the repository root:

```bat
py -m pip install -r requirements.txt
msbuild MGSM2Fix.sln /p:Configuration=Release /p:Platform=x64 /p:PostBuildEventUseInBuild=false
tools\integral-english\run_native_tests.cmd
```

Disabling the development post-build installer makes this a build-only command.
The ASI is `x64/Release/MGSM2Fix.asi`. Install with an ASI loader; upstream's
local M2Package script is not a complete first-install loader package.

From this tool directory:

```powershell
py selftest.py
py -m compileall -q .
py verify_patch_options.py ../../x64/tests/patch_options.exe C:/mgs-build/collection/package/mods/INTEGRAL/VR-DISK
py rawdisc.py C:/mgs-build/raw/package
```

Native tests cover synthetic patch selection/metadata, scoped ranges and the
runtime's shared [RAM normalization/repair helpers](../../src/m2fix/ram_patch.h)
without game data. The real-data verifier checks all English/grenade
plans against the original VR stages. Optional unlock selection is tested when
those assets are supplied. CI runs the data-free checks and gates publication
on their success.

`verify_usa_brightness.py` checks that the source-declared payload occurs in a
built ASI and decodes correctly at source-declared offsets. It does not inspect
the compiled destination table or prove runtime filtering. Set
`INTEGRAL_ENGLISH_ASI` to select an exact binary; invalid paths are rejected.

`optbright.py` is a historical reconstruction tool. It writes only into
`WORK/legacy-optbright/`; its output is not an input to the supported build.
Historical runs and low-level recipes remain in [BUILD-HISTORY.md](BUILD-HISTORY.md).

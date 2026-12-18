# BC1 NES native packages

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Build hashes/RVAs below are offline evidence, not live pins; guest source identities remain strict.

## Scope and build identity

`[Ketchup] Enabled=true` turns on the opt-in x64 NES adapter for Vol.1 Bonus Content,
detected by M2Fix as `MGSR`. It defaults off. The supported installed
`MGS MC1 Bonus Content.exe` SHA-256 is:

```text
d80e7c3a5973e51094332f00eab98c877897a9ec5a4c3831298d3544dfc0d672
```

The attached IDA database was created from an older executable with stored
SHA-256 `8372af5e97a6b4903dbd1b50d0486aca4b2694c238845d141834404abd5ddcde`.
Its current input-path file had since changed. The loader, peeker, exact reader,
mapper 1/2 handlers, reset/bank functions and mapper constructor were compared
against the installed build: their instruction bytes match after masking
relocation operands. **The adapter uses the installed build's addresses**, not
the old database's RVAs, and requires both its file hash and loader/reader signatures.

| Contract | Installed RVA | Older IDA RVA |
|---|---:|---:|
| `NES_Machine_LoadINes` | `0x7B4C0` | `0x7B300` |
| `MArchiveReader_Peek` | `0x77E20` | `0x77C60` |
| `MArchive_ReadExact` | `0x78AA0` | `0x788E0` |
| `NES_Mapper2_UxROM_Command` | `0x7D060` | `0x7CEA0` |
| `NES_Mapper1_MMC1_Command` | `0x7D3C0` | `0x7D200` |
| `NES_ResetPRGBanks` | `0x7C270` | `0x7C0B0` |
| `NES_SetPRGBank16K` | `0x7C570` | `0x7C3B0` |
| `NES_Mapper4_MMC3_Command` | `0x7D890` | — |

The MMC3 command's reset events (3 and 5) set R6/R7 but leave the six CHR bank
registers (state `+0x20`) zeroed, and its CHR update banks CHR RAM too. The
adapter hooks it and starts R0 to R5 at 0, 2, 4, 5, 6, 7, as common emulators
do, so MMC3 conversions that keep 8 KiB of CHR RAM and never program those
registers (e.g. the Metal Gear MMC3 beta) see unbanked pattern memory. No
collection NES game uses MMC3, so only mods reach it.

The verified functions were named in IDA for subsequent investigation. No game
executable bytes or archive files were modified.

## Source and package identities

Read the current `windata/alldata.psb.m`, not a previously unpacked
`alldata.psb`: the latter can describe an older archive. The native adapter
does not extract from disk itself; it observes the game's decompressed source
reader at the NES load boundary.

| `mods\BC1` subfolder | Manifest game | Original PRG / CHR | Source and baseline SHA-256 |
|---|---|---|---|
| `MetalGearBonus\MetalGear_fc` | `metal-gear-nes-jp` | 128 KiB / CHR RAM | `bd3dad68cbca73e4413673882a3cb9603a9b8f1569ef403097e49530aad994eb` |
| `MetalGearBonus\MetalGear_nes` | `metal-gear-nes-us` | 128 KiB / CHR RAM | `cd97b0b05f6bd287dc15f1475fc85b39cee07e1f501c7377454603ca3b3b1a5a` |
| `MetalGearBonus\SnakeRev_nes` | `snakes-revenge-nes` | 128 KiB / 128 KiB | `247af5dfce6941877e3a8d8a4c8e0f39d19496c886d6b9586021bd2a898c9327` |

Use backend `nes-rom`, a version-1 manifest, and source/baseline pins from the
same row. A package directory contains `ketchup.json` and its hash-pinned
patch assets, just like GB packages. Dependencies and selection use the shared
package mechanism. There is no bulk Squirrel byte transfer.

For example, `mods\MetalGearBonus\MetalGear_nes\my-mod\ketchup.json`:

```json
{
  "version": 1,
  "id": "my-mod",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "nes-rom",
    "game": "metal-gear-nes-us",
    "source_sha256": "cd97b0b05f6bd287dc15f1475fc85b39cee07e1f501c7377454603ca3b3b1a5a",
    "baseline_sha256": "cd97b0b05f6bd287dc15f1475fc85b39cee07e1f501c7377454603ca3b3b1a5a"
  },
  "requires": [],
  "patches": [
    { "format": "bps", "file": "my-mod.bps", "sha256": "<patch SHA-256>" }
  ],
  "resources": []
}
```

Replace the placeholder with the actual patch hash. Offsets and source
checksums cover the entire decompressed NES image, including its 16-byte header.
Japanese Metal Gear has NES 2.0 metadata which this native loader ignores;
that metadata is nevertheless protected and must remain byte-identical.

## Publication and lifetime

The NES archive contains the header, PRG and then CHR. At this boundary:

1. The native peeker obtains a contiguous, immutable source without changing
   the reader's logical position. The complete cartridge hash selects one
   of the three exact profiles.
2. Enabled packages are loaded and compiled, or a cache is validated, before
   any mod bytes become visible to the native loader.
3. A scoped reader supplies the complete prepared image. The original source
   is advanced by its original length, not the expanded image length.
4. The original loader parses the prepared header and allocates/copies PRG
   and CHR through the game's own heap, before creating the mapper and setting
   initial bank pointers.
5. The original archive reader is restored before returning. The temporary
   prepared image is released; retained bank pointers refer only to native
   allocations. Normal native teardown remains responsible for those allocations.

No persistent replacement-ROM owner, shutdown hook or manual bank-pointer
repair is needed. The inspected load path has no per-title native trap table
to relocate. Normal `setMemoryPatch`, `setOriginalBugData` and `setDefaultPatch`
script handling uses `setRamValue` and remains unchanged. Sound-mode-specific
ROM writes are not redefined by this adapter.

Errors before publication leave the original logical input available and
call the original loader. A failure returned by the native loader after
publication is logged and propagated; it does not trigger a second load into
a partially initialized machine.

## Supported edits and growth

- Binary PPF3, IPS, IPS32, BPS and xdelta/VCDIFF actions.
- Independent packages decode against the same source baseline; actions within
  one package are ordered. Compatible writes coalesce; differing claims reject.
- Exactly one enabled package may expand PRG from 128 to 256 KiB or change
  the mapper.
- The target mapper must be 1 to 4 (MMC1, UxROM, CNROM, MMC3); mapper 2 still
  requires CHR RAM. The native loader also accepts other mappers, but only
  these are bounded by this adapter.
- Header byte 4, the PRG bank count, may change. When the mapper changes, the
  mapper nibbles, mirroring and battery bits of byte 6 and the NES 2.0
  submapper nibble of byte 8 may change too. A mirroring/battery change without
  a mapper change, four-screen, trainer, the NES 2.0 marker, CHR size and all
  other header bytes must obey the original layout. Without the battery bit the
  native loader simply allocates no SRAM. CHR contents may be patched but CHR
  may not grow.
- The target must include correctly relocated CHR bytes after its expanded PRG,
  and valid guest code/fixed-bank vectors. Ketchup does not infer a code relocation.
- No ROM shrinkage, trainers, other mappers, DS/PSX resource actions or GB
  trap metadata. No claim of support for other NES collections.

The bounded expansion fixture inserts 128 KiB through BPS source-copy commands,
including moving Snake's Revenge's CHR tail. Its patch is **under 64 bytes**,
not hundreds of thousands of positional byte patches.

Prepared caches are stored under `ketchup-cache\nes`. Keys include shared
package/source/baseline/asset identities plus the NES compiler version.
Cache magic, key, full-image SHA-256, bounds, protected header and growth policy
are checked on every load. Invalid caches reject rather than silently rebuilding
or publishing partially verified data. Restart after changing packages or config.

## Reproducible checks

Data-free checks are part of the existing CMake/CI cartridge job:

```powershell
cmake -S tools\ketchup-deps -B patch-checks -A x64 -DKETCHUP_BUILD_CHECKS=ON
cmake --build patch-checks --config Release --target test_ketchup_nes test_ketchup_rom
.\patch-checks\Release\test_ketchup_nes.exe
.\patch-checks\Release\test_ketchup_rom.exe
```

Repeat with a separate Win32 build directory. Native reader ABI tests run only
on x64; format/compiler/cache checks run on both architectures. Existing GB
tests cover the shared binary compiler extraction and retain existing cache keys.

With the existing Python/Unicorn test dependency and a local supported game:

```powershell
python -B tools\nes\verify_native.py `
  --game "F:\Steam\steamapps\common\MGS Master Collection Bonus Content" `
  --compiler .\patch-checks\Release\test_ketchup_nes.exe
```

The executable-backed verifier reads all three source cartridges from the
current archive. Each source passes the **actual C++ source identification and
package compiler**, then its output is replayed through the original installed
x64 loader and mapper code. Baseline, fixed-size and PRG-expanded cases verify:

- Streaming peek/coalescing without consuming the source position.
- Exact PRG/CHR bytes and game-owned allocation lengths.
- Complete consumption of the prepared image.
- Initial fixed-bank placement and selection of an appended bank.
- Retained ROM contents after temporary prepared storage is overwritten.

Allocator/copy operations are instrumented; rendering-only CHR refresh and CPU
bus/cache notifications are isolated. The loader, header parsing, source reads,
mapper creation/commands and bank-pointer selection execute original code.
This is not a full emulator boot or live hook/load test.

Both x64/Win32 data-free suites and Release builds pass. Twelve executable-backed
loads pass (three originals times baseline/fixed/grown/MMC3). The MMC3 case
converts each original to battery-less mapper 4, checks the native MMC3 command
(RVA `0x7D890`) and switches both PRG windows through R6/R7. The x64 suite and
verifier were re-run for the mapper change; Win32 was not.

## Live acceptance still required

No files have been installed and no game has been launched for these checks.
Before calling this adapter gameplay-certified, test each source with a visible
fixed-size proof and a valid appended-bank proof, cold/warm caches, title
switching, soft reset, same-package save-state save/load and application relaunch.
Also check disabled packages/backend and invalid-package rejection. Existing
save states are not promised compatible after changing a cartridge or its size.
Retain the original disabled configuration as the comparison baseline.

# Castlevania Anniversary native cartridge contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Build hashes/RVAs below are offline evidence, not live pins; guest source identities remain strict.

## Status and scope

Experimental and default off. The pinned Windows x86 host supports all 15
distinct shipped NES, classic GB, SNES and Mega Drive sources. Both menu
regions for Simon's Quest select the same US cartridge. Japanese first
Castlevania is an NES cartridge, not FDS. No Haunted Castle route is added.

This is a collection-specific adapter, not permission to reuse Anniversary
offsets, mappers or ownership rules in Contra, Advance or another host.
The [package compiler](../../src/ketchup/backends/ketchup_cartridge.h) and archive-reader
binding are shared; native entry points and release policies are separate.

## Verified executable and routing

`game.exe`, PE machine `0x14C`, preferred base `0x400000`:

```text
22ef972177d3aaddfbaa8c6185463be174b04a09ccb5de43412d0c36a498225f
```

The IDB's stored input SHA-256 and the current installed executable's digest
match. Production installation requires this full digest and unique entry
signatures at the expected RVAs.

| Selected route | Entry RVA | ABI / input | Native ownership |
|---|---|---|---|
| NES | `0x82FC0` | cdecl `(machine, archive)` | Copies PRG and CHR; creates mapper afterward |
| GB / `gameboy` | `0x89160` | cdecl `(context, source, size)` | Allocates/copies source; matching destroy frees that copy |
| SNES / `sfc_cga` | `0xD1CB0` | cdecl `(context, source, size, flags)` | Detects header/layout; allocates/copies ROM before bank mapping |
| Mega Drive / `md` | `0x7A5B0` | cdecl `(machine, archive, size)` | Allocates ROM, copies with native 16-bit byte swap, maps banks |

The `sfc_cga` registration at RVA `0xD1E80` passes descriptor VA `0x95ECB0`,
whose create member is VA `0x4D1CB0`. The nearby `dracula` registration instead
passes VA `0x95ECF8` and selects VA `0x4D1F20`: that is an unrelated compiled-in
arcade route with embedded ROM arrays. Inferring the descriptor from the next
string/table would incorrectly conclude that SNES ignores its source image.

Useful verified lower-level RVAs:

| Function | RVA |
|---|---|
| Archive reader peek | `0x74C50` |
| NES mapper creation / reset PRG banks | `0x85380` / `0x83580` |
| NES 16 KiB PRG bank selection | `0x837E0` |
| GB native core construction / source destroy | `0x8A930` / `0x89220` |
| SNES core construction / ROM destruction | `0x9BD40` / `0x9C1E0` |
| SNES header probe / layout detection | `0x96A60` / `0x96AE0` |
| SNES ROM copy / native bank-map construction | `0x9BBD0` / `0x9AEC0` |
| MD ROM construction / address-to-ROM mapping | `0x78720` / `0x78960` |

## Source, baseline and package contract

[The profile table](../../src/ketchup/backends/ketchup_anniversary_rom.h) contains the
authoritative source lengths, full SHA-256 pins, release folders and manifest
game identifiers. Read the current `windata\alldata.psb.m` index rather than
assuming an old plaintext index still describes the current archive.

Patch offsets address the complete decompressed source:

- NES: iNES header plus PRG and CHR.
- GB: the complete cartridge, not Ghost Babel's larger MBC5 layout.
- SNES: raw non-interleaved LoROM, no 512-byte copier header.
- Mega Drive: linear big-endian ROM bytes, before M2's native word swap.

At the intercepted boundaries, these bytes are both source and baseline.
The collection's normal `setMemoryPatch`, `setOriginalBugData` and
`setDefaultPatch` boot routines write RAM. Sound-mode ROM writes remain a
separate original collection feature, not part of this package baseline.

Enable `[Ketchup] Enabled = true`; it covers the NES, GB, SNES and
Mega Drive adapters together. Package location:

```text
mods\<title>\<version>\<package>\ketchup.json
```

For example, the US Bloodlines target is:

```json
{
  "backend": "md-rom",
  "game": "bloodlines-md-us",
  "source_sha256": "2261380fe1b254cef772db3dd2fe4481dab7b1757f13e7bd73b742ecc1814648",
  "baseline_sha256": "2261380fe1b254cef772db3dd2fe4481dab7b1757f13e7bd73b742ecc1814648"
}
```

This is the `target` member of the ordinary version-1 manifest, not a second
manifest format. Existing dependencies, asset hashes, conflict detection and
PPF3/IPS/IPS32/BPS/xdelta actions are reused. Resource/file/DS-text actions and
Ghost Babel's `native_trap_banks` do not apply here and are rejected.

### Growth boundaries

Fixed-size packages compose; growth requires exactly one enabled package.
Each action must preserve geometry or produce the verified doubled geometry.
Shrinking, arbitrary capacities, new mappers and save-hardware changes reject.

| Console / source | Accepted growth |
|---|---|
| NES Castlevania I, II, Kid Dracula | 128 to 256 KiB PRG, original CHR retained/moved |
| NES Castlevania III | 256 to 512 KiB PRG, original CHR retained/moved |
| GB Adventure | 64 to 128 KiB, original MBC1 layout |
| GB Belmont's Revenge | 128 to 256 KiB, original MBC1 layout |
| SNES Super Castlevania IV | 1 to 2 MiB non-interleaved LoROM |
| MD Bloodlines | 1 to 2 MiB linear ROM |

Protected header data remains unchanged, except capacity/end fields and the
existing checksum fields. Expanded GB, SNES and MD targets require correct
checksums. Ketchup validates the author's final image; it does not silently
rewrite patch output or relocate guest instructions, fixed banks or vectors.

The SNES native detector tests a printable title, mapping mode, reset vector
and SRAM size at LoROM, HiROM and half-image/interleaving candidates. A plain
ROM duplication can introduce a valid second candidate. In the native proof
this made creation fail, and the collection wrapper then dereferenced its
null result. Output validation now rejects ambiguous images before entering
native code, including on cache hits. The compact fixture invalidates the
duplicate title in its appended data and recomputes checksums; this is fixture
authoring, not an automatic production rewrite.

### Lifetime and failure behavior

NES and MD archive objects hold their reader at offset 28. The verified x86
reader is 48 bytes: buffer at 16, capacity at 20, buffered count at 24,
buffer offset at 28, block at 32, remaining block bytes at 36, block offset
at 40 and logical position at 44. Its callbacks/state occupy offsets 0-12.

Preparation completes before reader substitution. The scoped binding advances
the original reader by the original source length and supplies prepared bytes
to the native loader, then restores the original reader pointer. Native
allocation sizes derive from the prepared NES header or forwarded MD length.
The shared x64 BC1 reader remains 88 bytes and retains its previous ABI.

GB and SNES constructors receive a temporary prepared source and its new
length, then copy it into their own allocations. SNES flags are forwarded
unchanged. Native destruction remains responsible for retained storage;
there is no persistent replacement owner or new shutdown hook.

Native calls are outside preparation catches: a failure after publication
is not retried on a partially initialized machine. Package/cache/preparation
errors are logged explicitly and leave the original native input selected.
Disabled adapters and absent mod roots do not inspect or alter input readers.

Cache namespace: `ketchup-cache\anniversary`, extension `.ktcart`, magic
`KTANN001`. Entries contain the compiler-key hash and complete image digest.
Warm loads repeat size, protected-header, geometry and native-format checks.
Corrupt entries reject the transaction rather than silently rebuilding.
BC1's cache magic, extension and compiler key remain unchanged.

## Reproducible verification

Data-free checks on both Win32 and x64:

```powershell
cmake --build <existing-ketchup-build> --config Release `
  --target test_ketchup_anniversary test_ketchup_nes test_ketchup_rom --parallel 2
```

Run all three resulting executables. Anniversary checks cover every profile's
fixed-size composition/conflicts, compact doubling below **64 BPS bytes**,
wrong pins/backends, malformed geometry/checksums, ambiguous SNES headers,
cache corruption and both archive-reader ABIs/lifetimes.

Executable-backed checks require the installed pinned game, existing Unicorn
dependency and the built Anniversary test compiler:

```powershell
python -B tools\anniversary\verify_native.py `
  --game "<Castlevania Anniversary Collection>" `
  --compiler "<existing-ketchup-build>\Release\test_ketchup_anniversary.exe"
```

The verifier reads all 15 actual decompressed sources and sends each through
the C++ package compiler in baseline, fixed-size and expanded modes. It then
executes original x86 loader/header/mapper/memory-bus code, checking:

- Exact native retained bytes, native allocation sizes and reader consumption.
- NES PRG/CHR separation, original mapper initialization and physical PRG
  bank selection within the new allocation.
- GB guest bank writes and reads resolving to the actual appended allocation.
- SNES real header detection and LoROM mapping to actual appended storage.
- MD native byte swap and physical ROM-address mapping.
- Retained storage surviving erasure of the temporary input image.
- GB's original destructor freeing the matching copied ROM allocation.

All **45** cases pass. Expanded native proof patches are **33 bytes NES,
41 bytes GB/MD, and 52 bytes SNES**, even when adding a full MiB. The existing
nine BC1 executable-backed cases also pass after reader/cache sharing.
Both Release architectures build with deployment events disabled.

Rendering/audio/scheduler/collection services are isolated by explicit
verifier stubs. The proof does not run a full emulator boot, install the live
detours, certify every game state or exercise full peripheral teardown.

## Live acceptance still required

Nothing was installed or launched during this work. Before removing the
experimental label, check all enabled consoles with visible fixed-size and
appended-bank proof mods, cold/warm caches, title/region switches, soft reset,
same-package-stack save/load states, relaunch, sound mode and disabled/rejected
package comparisons. No compatibility is promised for states made with a
different ROM/package stack.

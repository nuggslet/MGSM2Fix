# Ketchup v2: Castlevania Advance cartridges

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
This supersedes the build gates below. Hashes/RVAs remain offline evidence; guest source identities stay strict.

## Status and scope

Experimental, default-off Win32 adapters for the collection's nine GBA and
three SNES sources. Live/gameplay acceptance and the native execution matrix
are deferred to the final multi-console verification pass. This does not claim
that a mod, reset, title switch, save state or gadget has been gameplay-tested.
No executable, archive, ROM or proprietary image is redistributed.

The supported executable SHA-256 is:

```text
4a8c3f812cdb874eed4ff8a37da16d3901f3772687f82e879dbff33f9ae31b9e
```

The IDB's stored input digest matches the installed original executable.
Its current image base is `0xB20000`, versus the PE's preferred `0x400000`.
Entrypoint metadata is inconsistent with the rebased sections; hook RVAs are
derived from the actual sections and checked against original PE bytes, not
from that entrypoint. Runtime installation requires the full executable pin
and exact signature/RVA matches. Other builds, including `gamep.exe`, are not
implicitly supported.

## Selected registrations and native ownership

| Native operation | RVA | Contract |
|---|---:|---|
| GBA registration | `0x3A510` | Registers `gba` using descriptor RVA `0x226C14` |
| GBA collection constructor | `0x39DC0` | cdecl `(context, source, uint32 length, uint32 flags)` |
| GBA core constructor | `0x3D7C0` | Copies source before bus/CPU publication |
| GBA length/save probe | `0x3AB20` | Power-of-two 512 KiB..32 MiB; aligned FLASH1M scan in save mode 7 |
| GBA core destruction | `0x3DEB0` | Frees native-owned ROM |
| Native ARM instruction optimization | `0x7C780` | Original conditional whole-ROM transformation |
| SNES registration | `0xB9050` | Registers `sfc_cga` using descriptor RVA `0x27BAFC` |
| SNES collection constructor | `0xB8EE0` | cdecl `(context, source, uint32 length, uint32 flags)` |
| SNES core constructor | `0x83C00` | Detects layout, copies ROM, builds native maps |
| SNES header probe | `0x7E8E0` | Title/mapping/reset/SRAM checks |
| SNES layout detector | `0x7E960` | LoROM, HiROM and half-image candidates |
| SNES ROM copy | `0x83A90` | Native allocation; no retained prepared pointer |
| SNES core destruction | `0x84090` | Releases core-owned storage |

Registration ownership is established from the descriptor argument in the
actual registering function, not an adjacent string or table.

GBA's native ROM pointer and length are at host offsets `0x1A0558` and
`0x1A055C`. Construction allocates exactly the input length, copies all words,
then builds wait-state windows from that owned allocation. Their ROM masks
derive from `length - 1`; the first/second 16 MiB window pointers and masks
admit the supported 8-to-16 MiB expansion without an external retained owner.
The CPU is created after these maps. Destruction frees the copied allocation.
The original wrapper can create two native cores; the prepared image survives
both synchronous copies and is then released.

Native GBA flags are forwarded untouched. In particular, when the relevant
`0x3000` mode is selected, the original constructor performs its ARM instruction
optimization on the copied image, including appended data. Ketchup does not
replace this with a speculative transform, patch live CPU caches, or publish a
pointer after CPU creation. Source/baseline and prepared-input hashes describe
the constructor input, not the subsequent native optimized allocation.

The default save-mode path scans four-byte-aligned positions for `FLASH1M_V`,
stopping before the final 16 bytes. All nine shipped GBA sources lack a marker
recognized by that exact scan. Output validation preserves the detector result
on both cold preparation and cache hits. Save mode flags and save callbacks
are unchanged; arbitrary save-hardware conversion is not supported.

Advance SNES uses the same verified header predicate as Anniversary, but has
its own registrations, constructor signatures and profiles. Its output policy
shares the LoROM detector/checksum helper, not Anniversary's hooks or size
limit. Both constructors retain native allocation and destruction ownership.
No manual shutdown or persistent replacement-resource owner is introduced.

Preparation errors are logged and call the untouched original constructor
once. Native construction is outside the preparation catches: an exception or
null result is never retried against partially initialized native state.

## Packages, identity and growth

Enable `[Ketchup] Enabled = true`, then restart.
Use:

```text
mods\<title>\<version>\<package>\ketchup.json
```

The complete release/game/backend table is in the
[collection notes](../Ketchup-collections.md#castlevania-advance-cartridge-packages).
[Profiles](../../src/ketchup/backends/ketchup_advance_rom.h) pin all 12 exact source hashes.
Use complete decompressed archive images: the nine `.patch_*.bin` GBA assets
are 8 MiB ROMs, while each SNES image is a headerless 2 MiB LoROM image.
MDF containers and unmodified retail dumps are not the package baseline.

Version-1 manifests, dependency/conflict resolution and PPF3/IPS/IPS32/BPS/xdelta
decoding are shared. Source and baseline SHA-256 are identical at the selected
input boundary. Only binary cartridge patch actions are accepted. PSX/DS
resource actions and Ghost Babel's `native_trap_banks` are rejected.

Fixed-size packages compose. Growth requires exactly one enabled package:

| Backend | Original | Supported output | Protected layout |
|---|---:|---:|---|
| `gba-rom` | 8 MiB | 8 or 16 MiB | Bytes `0x04..0xBF`, native FLASH1M detection |
| `snes-rom` | 2 MiB | 2 or 4 MiB | LoROM cartridge/save/region header, except capacity/checksum fields |

GBA's first entry-branch word may change; its preserved header already has a
valid header checksum. There is no GBA ROM-capacity header byte to update.
The broader native 32 MiB limit is not exposed as package growth.

SNES growth needs the correct ROM-size code and complete-image checksum and
complement. The output must probe as LoROM, not HiROM or half-image interleaved
data. Blind duplication also duplicates a valid half-image header and is
rejected. The author must invalidate that alternative header in the target
image and recompute checksums; production does not silently rewrite the mod.

Mods remain responsible for executable guest code, branch targets, RAM and
save compatibility. The collection's original scripts, sound mode and
title-specific gadget reads remain active; no relocation of those guest
addresses is inferred from a ROM patch.

## Cache and focused checks

Cache namespace: `ketchup-cache\advance`, extension `.ktcart`, magic `KTADV001`.
The compiler key includes `Ketchup Advance cartridges v1` and the complete
package input key. Cache publication is atomic; header/key/length/digest,
output geometry, protected headers, save detection and growth package count
are checked before native publication. Corrupt caches reject explicitly.
Anniversary and BC1 cache namespaces and keys are unchanged.

Data-free checks build with `/W4 /WX` for both architectures:

```powershell
cmake --build x64\ketchup-deps-v145 --config Release --target test_ketchup_advance test_ketchup_anniversary --parallel 2
.\x64\ketchup-deps-v145\Release\test_ketchup_advance.exe
.\x64\ketchup-deps-v145\Release\test_ketchup_anniversary.exe
```

Repeat with `Win32`. Checks cover all profiles, fixed composition/conflicts,
sub-64-byte source-copy BPS doubling, invalid geometry/header/save changes,
SNES layout ambiguity, digest-valid invalid cache contents and cold/warm cache
equivalence. Shared constructor tests cover no-package and rejected-package
paths, synchronous copying, native exceptions and null results without retry.

At implementation, both architectures' Advance and Anniversary checks passed,
as did both Release builds with deployment disabled. All 12 production source
pins match the installed decompressed archive, and both hook signatures are
unique at their expected PE RVAs. Native execution and live acceptance remain
pending; these focused checks do not substitute for them.

For the deferred actual-source/native execution pass, the C++ test executable
also accepts binary stdin/stdout:

```text
test_ketchup_advance.exe --compile-proof gba-rom baseline|fixed|grown
test_ketchup_advance.exe --compile-proof snes-rom baseline|fixed|grown
```

This identifies the real source and compiles a compact source-copy package.
It is a compiler interface, not a claim that original native code has executed.
The final pass must additionally exercise the original GBA allocation/map/
optimization/save path and SNES map, then the live detours, both title/region
switching directions, reset, save/load, rewind/save states and gadgets.

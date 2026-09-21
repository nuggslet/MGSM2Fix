# G-Darius HD native contracts

The experimental Win32 adapters cover title `070`: consumer PSX and the
arcade/V2/exhibition `fx_101` routes described separately below.
Original-native execution and gameplay acceptance remain deferred. No installed
executable, DLL, configuration or log was replaced, and the game was not launched.

## Executable and native-image identity

Installed executable:
`F:\Steam\steamapps\common\G-Darius HD\gdarahd.exe`

SHA-256:
`768feb58bef84ff892c84b9afc938e8c4b20e2f923f85c8e0cfac16541750fff`

File size: 4,877,312 bytes; preferred PE base `0x400000`; supplied IDA base
`0xCC0000`. Production RVAs subtract the IDA base, not the preferred base.

After normalizing IDA's `0x8C0000` rebase:

- All 3,759,919 native code bytes match the installed executable exactly,
  including 33,020 32-bit code fixups.
- Initialized data matches: 84,992 bytes, 1,275 fixups.
- Read-only data matches except 1,184 bytes confined to the IAT at RVAs
  `0x397000..0x3974DB`, inside the declared 1,248-byte IAT.
- `.gfids`, `.tls`, `_RDATA` and `.bind` match. Unmapped resource/relocation
  sections are not claimed as IDA image proofs.

All six production entry signatures occur exactly once in the raw executable.
They contain no relocated absolute operands. Loaded-entry checks remain mandatory.
This is an offline identity/signature proof, not a claim of live hook activation.

## Authoritative archive and sources

Every source read uses the current decoded `windata\alldata.psb.m` index,
not the adjacent plaintext snapshot. The index contains 398 entries and uses
the existing collection MDF prefix `25G/xpvTbsb+6`.

The native title profile separates these machines:

| Version | Machine | Source |
|---|---|---|
| `ARCADE` | `fx_101` | `gdarius-20200713.zip` |
| `ARCADEV2` | `fx_101` | `gdarius-2.03J-20210104.zip` |
| `EXHIBITION` | `fx_101` | Arcade source, separate split/view settings |
| `CONSUMER` | `psx` | Separate boot ZIP and raw disc |

Consumer country, SPU preamp/filter defaults,
SRAM support/encryption, controller, view and save-state handling remain native.
The base profile's arcade ZIP names are overridden by the current
`070/config/title_prof_specdepend.psb.m` LZ4A sources. The new arcade adapter
pins those actual sources; it does not interpret the obsolete names as aliases.

### Boot RAM

Raw archive member: `system/roms/psgdarius-20210927.zip`.
ZIP size: 215,434 bytes; SHA-256:
`bee076dcf38d7d6baa10f7a0cc9e97183c56853d6afd2f44f9ab6d10902ecef9`.

ZIP members: `arch` is the three bytes `psx`; `ram.le32.bin` is 2,097,152 bytes.
Decoded RAM source/baseline SHA-256:
`bef40eaff191191aaf08a18c31e16b2583eaa8fad16051ff814ab5b39621a672`.

Package root `mods\GDarius\CONSUMER\<package>\ketchup.json`;
backend `psx-memory`, game `g-darius-psx-jp-memory`. Binary patches retain exactly 2 MiB.
No ZIP/header/architecture replacement, physical-RAM growth or trap override.

### Raw disc

Member: `system/roms/g_darius_ps_ripped_washed-20210927.bin`.
Current archive extent: offset 94,205,952, length 714,260,064 bytes.
Geometry: 303,682 raw sectors of 2,352 bytes.

Source/baseline SHA-256:
`082a249d4b789d098057bdeaf0f1eaa9360ee0895410ecb84346e72f86f7a608`.

Package root `mods\GDarius\CONSUMER\<package>\ketchup.json`;
backend `psx-disc`, game `g-darius-psx-jp`. RAM and disc packages share this
folder, so each package must name its backend or game.

The Mode 2 ISO contains 351 files. Its PVD advertises 317,557 blocks, but the
actual rip stops at sector 303,682, exactly after `/MOV/GDROLL.STR;1`.
The sole absent allocation, `/BGM/DUMMY.WAV;1`, starts at 303,982 and has size
27,801,600 bytes, ending at the advertised volume limit. It is not available
growth space. Existing out-of-track records may remain unchanged; new/changed
out-of-track allocations reject. Metadata reads remain bounded by physical
geometry. The shared ISO catalog's default MGS1 policy stays strict.

`/SLPS_013.48;1` starts at sector 24, size 636,928; its boot header is stripped
in the washed source. `/SYSTEM.CNF;1` starts at 23, size 67. Both files must
retain placement, length and payload. Program changes use the separate RAM
snapshot; automatic boot-file-to-RAM reconstruction is not supported.

Disc PPF3/IPS/IPS32/BPS use fixed-size binary plans. Whole-track xdelta uses
one enabled package with one patch and the shared lazy `CopyImage`/`DiscView`.
Strict target-window checksums are retained; the legacy washed-retail checksum
exception is not used for these packages. Track length cannot grow or shrink.
Data-file relocation/resizing within the track requires correctly authored ISO
records and guest references, not MGS1-specific resource or `files` recipes.

## Native ownership, ABI and entry guards

| Role | IDA VA | RVA | ABI |
|---|---|---|---|
| Normal PSX construction | `0xD06AA0` | `0x46AA0` | cdecl, parsed input |
| Owned ZIP member lookup | `0xD01CF0` | `0x41CF0` | fastcall, ECX list / EDX name |
| CD destructor | `0xD22CE0` | `0x62CE0` | cdecl, CD device |
| CD sector publication | `0xD22D90` | `0x62D90` | cdecl, CD device |
| Source read callback | `0xCE1620` | `0x21620` | cdecl, manager / LBA |
| Source prefetch callback | `0xCE1760` | `0x21760` | cdecl, manager / LBA |

The ZIP loader allocates owned member buffers. A member has name/data/size at
offsets 0/4/8. The adapter prepares and validates RAM completely before copying
into the existing allocation; it never changes pointers or allocators.
The constructor retains the RAM member at core+16 and copies its bytes into
owned DRAM at core+20 before CPU command 6. Reset at `0xD06E00` copies that
same retained member again, preserving modded reset behavior.

Core+36 selects the 116-byte CD device. PSX command `0x9004`, verified directly
at `0xD07571..0xD0758E`, installs read/prefetch/context at CD+28/+32/+36.
The second callback is prefetch positioning, **not a TOC callback**. Hex-Rays
currently truncates the command dispatcher; its disassembly is authoritative.

The CD reader subtracts 150 from absolute readloc at +96, invokes the original
callback once, stores its persistent returned pointer at +104 and returns it.
The native manager supplies four ring buffers at manager+104, selected in
2,352-byte steps. Its source string is at +72, length+88, capacity+92.
The adapter verifies the original callbacks, configured source name and slot;
native readiness, prefetch and cache-hit behavior remain unchanged.

Each prepared CD device owns four replacement buffers and a verified read-only
source lease. The original device destructor releases RTC/memento state and
frees the device; adapter ownership retires only after that call returns.
No borrowed native buffer is patched in place or returned as temporary storage.
Failure after sector publication is explicit and fatal, not an unmodded fallback
halfway through a modified disc. Preparation errors log a rejection and do not
retry native calls. RAM and disc are independent target transactions.

## Cache and automated checks

Compiler identity: `Ketchup G-Darius consumer PSX v1`; RAM/disc identities are
separated. RAM cache magic `KTGDR001`; disc codecs are shared `KTPLAN02` and
`KTCOPY01`, under `ketchup-cache\gdarius`. Cache keys include manifest/assets,
source/baseline and the adapter compiler identity. Checksums, output geometry,
protected boot files and catalog policy are revalidated before publication.
Corruption rejects rather than silently rebuilding; new caches publish atomically.

Both Win32 and x64 data-free suites passed, compiled with `/W4 /WX`:

- Fixed RAM, source identity, growth/conflict/trap rejection and cache corruption.
- Native four-slot buffer retention and independence between CD owners.
- Native baseline precedence for disc overlays.
- Relocation and file growth within the original track: a 67-byte xdelta,
  2,087 cached literal bytes, with updated ISO extent/length read back.
- Preserved omitted-dummy metadata, rejected new out-of-track allocations.
- Protected boot/CNF rejection, exclusive whole-track policy, corrupt copy-cache rejection.
- Shared copy-image, package/cache and archive regressions.

Both architectures passed actual-source proofs:

- The source-pinned 2 MiB RAM snapshot produced a 32-byte fixed-edit BPS;
  IPS/xdelta, warm cache and expected rejection cases agreed.
- The full 714,260,064-byte disc compiled from a 17,487-byte checksummed
  source-copy xdelta into **three extents and one literal byte**. Cold and
  warm read-back matched. No full-disc target allocation or expanded shifted
  tail was needed.

Non-deploying Release builds passed with build events disabled: Win32 had two
warnings, x64 had 102 warnings, and both had zero errors. Original-native
execution, gameplay and genuine guest file-growth acceptance remain deferred:
consumer startup, title switching/reset, CD/DMA streaming, audio/movie reads,
controllers, SRAM and save-state save/load must be checked in the final pass.
The test-created caches were cleaned up; no proprietary fixtures were committed
or exported. Seventeen verified functions were named and eight comments appended
in the saved IDA database.

## Arcade/V2/exhibition fx_101 contract

Enable `[Ketchup] Enabled = true`, the same default-off switch as the consumer
adapter; this separate native adapter is Win32-only and does not alter the
consumer PSX hooks or package targets.
Restart after changes. Native/gameplay acceptance remains deferred.

### Current sources and routing

Both profiles were decoded from the current archive index. Spec-dependent
overrides replace the base profile's ZIP names:

| Native route | Actual member under `system/roms/` | Stored bytes | SHA-256 |
|---|---|---:|---|
| Arcade / exhibition | `gdarius-opus128k-20220224.lz4a` | 34,136,834 | `1c2bd87b97b762c70e612a7fe8a79dd06d08b75b6b5aa8b60059be6a77da1f81` |
| V2 | `gdarius-2.03J-opus128k-20220313.lz4a` | 34,285,190 | `fd739336df70af3d6cb4056a9bc7763141b2b3c43db33f494b3ae336f6a99745` |

Each LZ4A decodes to 41,081,144 bytes: `arch=fx`, the two regions below and
`zoom01.opus` through `zoom16.opus`. All sixteen audio members match across
the two archives and remain untouched in native-owned storage.

The native host architecture is `fx_101`, despite the archive's `fx` metadata.
Source identity distinguishes arcade from V2; `extra_info=2` selects exhibition
on the original source. Native modes 0/1 retain their original version-specific
selection. Unsupported sources/modes and a V2/exhibition combination reject.
Do not infer V2 from `extra_info=1`.

| Source | Region | Exact bytes | Decoded SHA-256 |
|---|---|---:|---|
| Arcade / exhibition | `ram.le32.bin` | 4,194,304 | `85cf9c3694c1bbe027e2c5754ff32f6c746a489a2b5dff7c0b35da543a0a06bd` |
| Arcade / exhibition | `rom.le32.bin` | 16,777,216 | `5aad116231d72394ed943ce5c602eeec97e4296bc0ba868fd604cfc4e7e8c6c4` |
| V2 | `ram.le32.bin` | 4,194,304 | `b04295416f036eaff9909db385738f312aaa6c90360ac92a74c258b1687f4583` |
| V2 | `rom.le32.bin` | 16,777,216 | `83138ff38e414cf9723bc55f3f7912ce74b64f480c6e1e5f5d88e6e1051349f4` |

### Package contract

| Folder under `mods\GDarius\` | Manifest game | Source/baseline SHA-256 |
|---|---|---|
| `ARCADE` | `g-darius-arcade` | `9c92ffc9e3ea5daa0c41ed56ee48856b6b2c420f64534600ae8d030dab70e77d` |
| `ARCADEV2` | `g-darius-arcade-v2` | `a6dcadee390d8a093aaee5a88b13fee0937abfa999f00d5b489107460d93e354` |
| `EXHIBITION` | `g-darius-arcade-exhibition` | `ddd629202f1e3da7eb6d4c8728fbc9a7e0873fb75280ce9ade0f9e764f3a9bd6` |

Source/baseline pins use the shared, versioned region metadata identity, not an
individual file hash or the compressed archive hash. Arcade and exhibition
have distinct package identities despite sharing bytes. Example
`mods\GDarius\ARCADE\example\ketchup.json`:

```json
{
  "version": 1,
  "id": "gdarius-example",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "arcade-roms",
    "game": "g-darius-arcade",
    "source_sha256": "9c92ffc9e3ea5daa0c41ed56ee48856b6b2c420f64534600ae8d030dab70e77d",
    "baseline_sha256": "9c92ffc9e3ea5daa0c41ed56ee48856b6b2c420f64534600ae8d030dab70e77d"
  },
  "requires": [],
  "patches": [],
  "resources": [
    {
      "path": "/ram.le32.bin",
      "patches": [
        { "format": "bps", "file": "program.bps", "sha256": "<actual patch SHA-256>" }
      ]
    }
  ]
}
```

Replace the patch-hash placeholder. Resource-local BPS, xdelta, IPS/IPS32 and
raw PPF3 actions target decoded region bytes before native endian conversion.
Every intermediate/final output preserves its exact length. No region growth,
whole-archive, BIOS, audio, trap or DS-resource actions are supported.
Compatible independent-baseline edits compose; conflicts reject.

Shared checked/atomic `KTRAY001` region caches live under
`ketchup-cache\gdarius\<manifest-game>\<key>.ktarc`. The fixed-region compiler
and CPU-lifetime helpers were extracted from Rayz into shared arcade headers.
Their initial `Ketchup Rayz regions v1` / compiler identifiers are deliberately
retained, preserving all existing Rayz package and cache identities.

### Verified native ownership and generic execution

Addresses use the supplied IDA base `0xCC0000`; subtract it for production RVAs.
The executable hash and addresses above/below now identify offline fixtures.
Activation uses eight relocation-aware local contracts; constructor/selector
ownership disambiguates the CPU destructor and accelerator implementation.
Unrelated executable changes no longer block the adapter.

| Role | IDA VA | ABI / boundary |
|---|---|---|
| Owning wrapper creation | `0xD42460` | fastcall: arch/bytes in ECX/EDX, length/extra_info on stack |
| Native unpack | `0xD41B70` | thiscall archive; returns owned descriptor/list allocations |
| CPU creation | `0xD3D3A0` | cdecl args; creates the custom `r3000_101`, not consumer R3000 |
| CPU destruction | `0xD3D540` | cdecl CPU; removes policy before native freeing/address reuse |
| Accelerator installation | `0xD3D6F0` | fastcall CPU/descriptor |
| Accelerator selection | `0xD3D760` | thiscall CPU; checksum probe at guest `0x10000`, 1,024 bytes |
| Owning wrapper destruction | `0xCFEC80` | cdecl wrapper; frees view/FFT, owned board, then wrapper |

The board creator `0xD3B350` allocates its CPU before unpacking. The adapter
associates that real CPU with a conservative generic policy, then validates
both complete source regions and prepares the entire transaction before any
copy. Only targeted regions are copied, at exact size, inside the existing native allocations;
no pointer, descriptor, archive ownership or audio member is replaced.

The retained member list is core+8, boot RAM core+16, ROM core+20, working RAM
core+24 and CPU core+44. Native destruction `0xD3B710` releases the owned list
and board resources. Ordinary reset `0xD3B750` recopies the retained patched
boot snapshot, then invokes native CPU command 6.

Actual final byte differences select generic execution; no-op outputs restore
normal accelerator eligibility before boot copying/selection. Both regions
are conservatively code-bearing. Selection/installation are gated for that CPU
through reset `0xD3D630`, command 6 and cache-control write `0xD3DB00`; all
selection callers and installer dependencies were traced. Suppressed selection
sets the native no-table marker at CPU+52, not a forged checksum.

Native invalidation `0xD3D650` restores generic slots; `0xD3E650` decodes/caches
them and `0xD3E580` dispatches real guest opcodes. These handlers themselves
are not hooked, so there is no per-instruction policy lookup. Generic execution
may be slower and game/library accelerator features may differ; this is not
evidence of playable code mods or unchanged training/replay/timing behavior.

Failures during selected creation are explicitly logged. Native creation runs
once, and the completed owning wrapper is destroyed/rejected if CPU association,
unpack, source validation, cache or publication failed. It is never retried or
returned as a mixed original/modded machine. Missing/disabled package roots and
known unselected routes retain original loading.

### Automated evidence and deferred acceptance

Win32/x64 shared arcade, consumer G-Darius, package/cache, DS and asset-overlay
suites passed. Shared arcade tests cover composition/conflicts, size/source/
cache rejection, no-op CPU eligibility, repeated accelerator attempts,
CPU destruction/address reuse, incomplete creation and cross-route rejection.

Six real-source region/cache proofs passed: arcade, V2 and exhibition on each
architecture. A 34-byte BPS changes one RAM byte at `0x11000`, outside the
native checksum probe, produces exactly 20,971,520 bytes and selects generic
R3000. Independent comparisons verify exact expected bytes, unchanged ROM
and identical outputs across architectures. All eight raw-image guards match.

Initial non-deploying Release builds passed: Win32 two warnings, x64 85 warnings,
zero errors; warning origins were not classified. The final Win32 publication
rebuild passed with zero warnings/errors. No new dependencies were
installed. No game was launched or installed executable/DLL/configuration/log
replaced.

Remaining acceptance: loaded guards/ABI, original-native baselines, cold/warm
publication, all three native modes/title switching, real generic code mods,
reset/cache-control behavior, music/zoom audio, timing, two-view exhibition
and save-state/replay/training compatibility. These remain for the final pass.

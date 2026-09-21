# Namco Museum Archives Vol.1 native cartridge contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Build hashes/RVAs below are offline evidence, not live pins; guest source identities remain strict.

The experimental Win32 adapter covers all eleven decoded NES cartridges,
including Pac-Man Championship Edition. Original-native execution and live
acceptance remain deferred. [Vol.2 was audited independently](Ketchup-Namco2-verification.md).
The volumes now share native glue in `src\ketchup\backends\ketchup_namco.cpp` after
proving native text and mapper-table equality, while retaining separate
executable hashes, source policies, package roots and compiler/cache identities.

## Executable and archive identity

Installed input:
`I:\Steam\steamapps\common\NAMCO MUSEUM ARCHIVES Vol 1\NMA1.exe`

SHA-256:
`48724f755c2835858b05fea7c36152e64c8efcfbc7e380aa6db167235db6a776`

Architecture: Win32; preferred/IDA base: `0x400000`; file size: 2,840,720 bytes.
The attached database and installed executable hashes match exactly.

The authoritative index is decoded from `windata\alldata.psb.m`, containing
317 entries, with members in `windata\alldata.bin`. Its decoded contents matched
the installed plaintext index. Native task setup at `0x402540` supplies a
collection-specific MDF filename prefix; task construction at `0x501BB0`,
decryption at `0x502840` and MDF/zlib decoding at `0x5050F0` were traced rather
than assuming another collection's archive salt. The existing archive helper
was not modified. Production consumes already-decoded native archive input.

Source and baseline hashes below identify the complete original decoded iNES
files, before native PRG/CHR separation. Each member was independently decoded
using its own basename. No proprietary cartridge fixtures were exported.

## Exact sources

All source members are under `system/roms`; the MDF suffix `.m` is omitted.

| Folder under `mods\` | Source member | Bytes | SHA-256 |
|---|---|---:|---|
| `Namcot\GAME000` | `Galaxian_jp.NES` | 24592 | `d3074c8be3267dc93e959d66da323ac0e199735d736d2a7fc3b4cef93d80d350` |
| `Namcot\GAME001` | `Pac_Man_jp.NES` | 24592 | `4e9e26cca0573d77ed9c79f421146d233661aeafdbd1f3b9ce8499253d6d2c44` |
| `Namcot\GAME002` | `Xevious_jp.NES` | 40976 | `c4f3d3b3d16d4ad5d8ae0d122e0d73a64f68b08dc9883157650049701cea5d28` |
| `Namcot\GAME003` | `Mappy_jp.NES` | 24592 | `d57df4d3a86e86a985577440acd327f29787214747898368e8fda0bd25c11359` |
| `Namcot\GAME004` | `Dig_Dug_jp.NES` | 24592 | `fdb54bcc884b90048b7c26b6f3a28917ea912f38017e88f16f7a4c0d03c7c0da` |
| `Namcot\GAME005` | `Druaga_no_tou_jp.NES` | 40976 | `94950180d2f5fa118621e506abbbffa6e9db0bde9bb465faf174a73aac5f1927` |
| `Namcot\GAME006` | `Sky_Kid_jp.NES` | 65552 | `65eea9d37e30ae3e07098a0d89bfc9cc4373064a855effac37b27a9493249b53` |
| `Namcot\GAME007` | `Dragon_Buster_jp.NES` | 163856 | `f67b0e50a639a9d00c08748ed47520013bdb05ef1c58fb34a1db80e3d0128cec` |
| `Namcot\GAME008` | `Dragon_Spirit_us.NES` | 262160 | `c8d38a140a9f12e888cddec90a51b6f2fbb3575f3e4ef7f348ab5f9021fd6a16` |
| `Namcot\GAME009` | `Splatter_House_jp.NES` | 262160 | `0d4c65ffe86f8822ba7ecf02640236c9bda3c437e0b356a29d83ec23f4f509ff` |
| `Namcot\GAME010` | `pacman_ce.nes` | 262160 | `b5f72f34aea1c9d7ccdc9058580a2dfe795aaec26a67a1c0f5b333647891bbb0` |

## Native boundaries and ownership

Addresses are VAs; subtract `0x400000` for RVA.

| Entry | VA | Contract |
|---|---|---|
| NES registration | `0x46DAB0` | Registers the collection's `nes` M2EPI descriptor |
| Collection constructor | `0x472390` | cdecl `(context, source, length, extraInfo)`; forwards original options |
| Machine creation | `0x4724A0` | Registers NES, VRC6 and Namcot163 sound devices |
| Archive load | `0x472A70` | cdecl `(machine, archive)`; iNES-header-derived PRG/CHR lengths |
| Machine destruction | `0x472610` | Frees native-owned PRG, mapper, copied CHR/core and remaining allocations |
| Archive peek | `0x46F1C0` | ECX reader, EDX count, caller-cleaned stack output pointer |
| Mapper creation | `0x4754B0` | Selects the native mapper through the table at `0x5E5850` |
| PRG reset/bank setters | `0x4730A0`, `0x473310`, `0x4732E0` | Fixed banks and masks derive from native-owned PRG length |
| Mapper 95 command | `0x473900` | Original Dragon Buster mapper |
| Mapper 19 command | `0x474570` | Original Namcot163 mapper, audio and save paths |
| Mapper 4 command | `0x473ED0` | Original MMC3 banking |

The 48-byte Win32 reader is published through archive offset 28. Native peek
returns with plain `ret`; callers clean its stack argument with `add esp,4`.
The shared `CartridgeHost::PeekCallerClean` bridge preserves that convention,
unlike a three-declared-argument Microsoft `__fastcall`.

The original loader allocates and synchronously copies owned PRG and CHR, then
creates the original mapper and resets its banks. Ketchup's prepared vector and
replacement reader exist only through that load. The original reader advances
by the original cartridge length; the replacement exposes the prepared length.
Native code retains ownership and frees its own copies. Native load remains
outside preparation catches and is never retried.

## Growth and preserved semantics

| Sources | Mapper | PRG policy | CHR |
|---|---:|---|---:|
| Galaxian, Pac-Man, Mappy, Dig Dug | 0 / NROM | 16 to 32 KiB | 8 KiB |
| Xevious, Tower of Druaga | 0 / NROM | Fixed 32 KiB only | 8 KiB |
| Sky Kid | 4 / MMC3 | 32 to 64 KiB | 32 KiB |
| Dragon Buster | 95 | 128 to 256 KiB | 32 KiB |
| Dragon Spirit | 4 / MMC3 | 128 to 256 KiB | 128 KiB |
| Splatterhouse, Pac-Man CE | 19 / Namcot163 | 128 to 256 KiB | 128 KiB |

All eleven support fixed-size edits. Nine additionally admit the listed PRG
doubling, within their verified native mapper capacities. Xevious and Druaga
already fill NROM's 32 KiB CPU window: allocating more memory does not make
extra banks reachable, so their profiles explicitly reject growth.

Growth inserts PRG before the original CHR and updates iNES byte 4. CHR geometry,
mapper, mirroring, trainer/save and other protected header bytes remain
unchanged. Shrinking and unsupported geometry reject. Independent packages
start from the same baseline, conflicting writes reject, and growth requires
exactly one enabled package. The shared fixed-size capability defaults off for
other collections, preserving their previous growth policy.

Menu `012/config/title_prof.psb.m` maps GAME000 through GAME010 to the source
table in order. Its country fields all say `jp`, including Dragon Spirit's
actual US cartridge; package identity follows source bytes, not menu labels.
Sky Kid's `extra_info=216` becomes the native low-12-bit scanline offset and is
untouched by the archive hook. Pac-Man CE's `sram_support=false` remains native,
despite its iNES battery flag. Namcot163 audio, original sound filters/preamp,
controller options, post-reset memory patches and SRAM capture/apply are not
replaced.

Packages: `mods\Namcot\GAMExxx\<package>\ketchup.json`, backend `nes-rom`.
Game slugs and setup are in the [collection notes](../Ketchup-collections.md#namco-museum-archives-vol1-packages).
The existing `[Ketchup] Enabled` option defaults off; restart after package changes.
Unsupported executable hashes or architectures do not activate this hook.
Missing roots, no packages and disabled packages retain original loading.
Invalid roots, source/package mismatches and preparation failures log explicit
rejections and retain original native loading.

Cache: `ketchup-cache\namco1\<key>.ktcart`; magic `KTNM1001`; compiler version
`Ketchup Namco Archives Vol.1 cartridges v1`. Cache key, payload digest and final
image policy are checked; atomic publication and explicit corruption rejection
use the shared collection implementation.

## Completed automated verification

- Win32 and x64 Namco, Anniversary and Contra suites all passed, including
  package composition/conflicts, growth limits, cache validation and scoped
  reader lifetime. Win32 also exercises the caller-cleaned peek stub.
- All eleven actual source digests and lengths match the production profiles.
- Both native signatures are unique in the installed executable's `.text` and
  match loader RVA `0x72A70` and peek RVA `0x6F1C0`.
- Both architecture compilers passed 22 baseline, 22 fixed-edit and 18 grown
  actual-source package cases: 62 successes total. Four additional Xevious/
  Druaga growth attempts rejected with the expected unsupported-target-size
  error.
- Actual compiled bytes matched independent expected images: header byte 4,
  original PRG, inserted PRG, unchanged CHR and final length were checked.
  Outputs were identical across architectures. Every tested doubling used a
  **33-byte BPS patch**, rather than positional patches over displaced CHR.
- Both Release DLL builds passed with deployment events disabled: Win32 had
  2 warnings, x64 had 75 warnings, and both had zero errors. Warning origins
  were not classified.
- Eighteen verified native functions were named/annotated and the active
  database saved in place. No installed DLL/configuration/log was overwritten.

## Deferred acceptance

Still required in the final cross-console pass: original-native execution of
the generated cartridges, actual hook/cold-cache/warm-cache loading, gameplay
on every title, reachable grown banks, title switching/reset, controllers,
Sky Kid scanline behavior, Namcot163 audio, SRAM/save-state compatibility and
disabled/no-package/error paths in the running collection.

Compiler proofs do not establish original-native execution or live acceptance.

# Contra Anniversary native cartridge contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Build hashes/RVAs below are offline evidence, not live pins; guest source identities remain strict.

Experimental Win32 adapters are implemented for the fifteen decoded cartridges
below. Original-native execution and live acceptance remain deferred. The arcade
`contra` and `scontra` routes are outside this cartridge adapter.
They have a separate [arcade region contract](Ketchup-Contra-arcade-verification.md).

## Executable and archive identity

Installed input:
`I:\Steam\steamapps\common\Contra Anniversary Collection\game.exe`

SHA-256:
`92a08d082db4f2176fc9db59d18caf91cf01a5808f9ed544309764be2cd8a28d`

Preferred/IDA base: `0x400000`; architecture: Win32.

The attached database retains an older input path/hash:
`18b483ba0310b55e58f859cb0344115cf5225aee4c6804d34dd17877070fd93d`.
This was not assumed compatible: all 2,513,723 native text bytes matched the
installed PE exactly. Read-only bytes also matched except 1,126 differences
confined to IDA's import slots at `0x667000..0x6674AF`. Initialized `.data`,
`.gfids` and `.tls` matched. Production installation pins the current executable,
not the older database hash.

The authoritative index is the decoded `windata\alldata.psb.m`, not an extracted
plaintext snapshot. Its 555 entries refer to `windata\alldata.bin`; each source
below was decoded from its own MDF-wrapped archive member under `system/roms`.
Source and baseline package hashes both refer to these decoded original bytes,
before native copying, NES PRG/CHR separation or MD byte swapping.

## Exact sources

| Folder under `mods\` | Source member, excluding `.m` | Bytes | SHA-256 |
|---|---|---:|---|
| `ContraFcJAPAN` | `famicom_Contra.nes` | 262160 | `b1bf9ab82ed7bf5e12375fa764552dea58771314f8aa0deed4fdf8aed10e0ac9` |
| `ContraFcUSA` | `nes_Contra.nes` | 131088 | `b7390984c8a2a542d9eeed368a96866900b32b51a198de5689cfadd2e3e8618b` |
| `SuperContraFc\JAPAN` | `famicom_SuperContra.nes` | 262160 | `c2824867a484c0f9f938f8d83c914f88c58747e03958753386b047d919f38b20` |
| `SuperContraFc\USA` | `nes_SuperC.nes` | 262160 | `86a2770cc83dcd81ecbbc6e57da6c6718c7de323214f22afc34070b745f58675` |
| `SuperContraFc\EUROPE` | `nes_ProbotectorII.nes` | 262160 | `097da9313df921ed336febd58a142c69bffc542a0e284bb969e70b6c52cbe344` |
| `ContraGb\JAPAN` | `boy_Contra.gb` | 131072 | `1f35e2a662b9379ad9bdae8b7495e4b58d12d3c29206bb6e1e461a4d8b5f994e` |
| `ContraGb\USA` | `boy_OperationC.gb` | 131072 | `04f8df3ccd70e8c45f73e6c28c42e4f1ddb9c31e737c476f1a05fbb8971ec727` |
| `ContraGb\EUROPE` | `boy_Probotector.gb` | 131072 | `682755bfcfa57d5c0cbe2e87091bdf0a2d321aac2dfaea349280457b7c9b5603` |
| `ContraSpiritsSfc\JAPAN` | `sufami_ContraSpirits.smc` | 1048576 | `c1ef49b641c899fb1aa7cffcae2058886758bbac07c3f4a5a54962bd34bc31df` |
| `ContraSpiritsSfc\USA` | `snes_ContraIII.smc` | 1048576 | `26c8e1009c39122217e45f4691dc6adf316baea0ea845ffdbcb08d9ad5618162` |
| `ContraSpiritsSfc\EUROPE` | `snes_SuperProbotector.smc` | 1048576 | `785e49cb4644472cf02e4d95e615cc632fed9911050de5df093e6c17c25dc696` |
| `ContraTheHardcoreMd\JAPAN` | `sega_ContraTheHardCore.BIN` | 2097152 | `e5c876df871675bb86bd5a74917f046c60b3726ff422730f50a62617ad994c6b` |
| `ContraTheHardcoreMd\USA` | `sega_ContraHardCorps.bin` | 2097152 | `9e478ceb8f22a62194d4792b4febc80c644e7afe1a533b5d346f9868bbfa6353` |
| `ContraTheHardcoreMd\EUROPE` | `sega_Probotector.BIN` | 2097152 | `cdc632a9c3eb3f0371f66edecc87dbe57cf1bf6f080224b4d3ed7b935e8b8783` |
| `ProbotectorMd\USA` | `sega_Probotector_hacked_WW.BIN` | 2097152 | `631a274b7fb187f04f30c86947459c161a6c8b68172f1e518cdb1e68735c1ec6` |

Menu `053` uses the JP NES image for both labels; `054` uses the US NES image.
Menu `048` reuses the EU SNES image even for its `country=us` alias. Menu `049`
uses ordinary EU MD bytes for JAPAN and the distinct hacked-WW bytes for USA.
These labels do not create additional package identities.

## Native boundaries and ownership

Addresses below are VAs; subtract `0x400000` for RVA.

| Entry | VA | Contract |
|---|---|---|
| NES registration | `0x482AF0` | `nes` archive host |
| NES archive load | `0x482FC0` | cdecl `(machine, archive)`; header-derived PRG/CHR sizes |
| NES destruction | `0x482CB0` | Frees native-owned PRG, mapper and remaining machine allocations |
| GB registration | `0x489340` | `gameboy` direct-cartridge host |
| GB copied-ROM creation | `0x489160` | cdecl `(context, source, length)`; synchronous allocation/copy |
| GB copied-ROM destruction | `0x489220` | Frees the owned `B8AAB4` allocation and core |
| SNES registration | `0x4D1E70` | `sfc_cga`, not the other registered `sfc` implementation |
| SNES creation | `0x4D1CA0` | cdecl `(context, source, length, flags)` |
| SNES core/copy/destruction | `0x49BD40`, `0x49BBD0`, `0x49C1E0` | Synchronous owned copy; core frees ROM at offset `0x16C` |
| MD registration | `0x478200` | `md` archive host |
| MD archive load | `0x47A5B0` | cdecl `(machine, archive, byte length)` |
| MD copied-ROM creation | `0x478720` | Rounds allocation; native `0x4758D0` consumes guest words and swaps bytes |
| MD destruction | `0x479190` | Frees header, ROM, optional shadow and native owner at machine offset 68 |
| Archive peek | `0x474C50` | ECX reader, EDX byte count, caller-cleaned stack output pointer |

The 48-byte Win32 reader and archive slot at offset 28 match the shared scoped
binding contract. Replacement readers live only through synchronous native
loads. The original reader advances by its original length, while the replacement
contains the prepared length. No prepared ROM is retained by Ketchup.

Archive peek has plain `ret`, and native callers perform `add esp,4`. It is
**not** Microsoft's three-argument `__fastcall`. The same ABI was independently
verified in the pinned Castlevania Anniversary executable and its adapter was
corrected to use the shared explicit register/stack bridge. Win32 tests exercise
the bridge repeatedly with a caller-cleaned native stub.

## Growth and preserved semantics

- NES: all five sources have 128 KiB PRG. JP Contra is mapper 23/VRC2, US Contra
  mapper 2/UxROM, and Super Contra/Super C/Probotector II mapper 4/MMC3. PRG may
  grow to 256 KiB; CHR geometry and all other iNES header bytes remain unchanged.
  VRC registers retain five-bit selectors; MMC3 fixed banks derive from owned
  length; the native 16 KiB bank helper masks against the allocated PRG size.
- GB: all three are type-1 MBC1, ROM-size code 2, RAM-size code 0. Growth to
  256 KiB requires the matching size code and both checksums. Mapper and save
  identity remain unchanged.
- SNES: 1 MiB to 2 MiB, non-interleaved LoROM. JP/EU use automatic layout 0.
  US Contra III has the unusual original mapping byte `0x53` at `0x7FD5`; menu
  `045/USA` supplies `extra_info=1`, forcing LoROM without autodetection. Keep
  this byte, validate the actual constructor's low-byte flag against the pinned
  profile, and forward all higher feature/controller flags unchanged. Do not
  "repair" the original header or relax autodetection for JP/EU/Anniversary.
- MD: 2 MiB to 4 MiB, with updated big-endian ROM-end and checksum. Native
  address resolution at `0x478960` admits the upper ROM when allocated size
  exceeds 2 MiB and native SRAM selection is inactive. These sources declare
  no SRAM. Protected headers preserve region, save hardware and native
  product-based special-case selection; byte swapping remains native.

All images may preserve their original size. Packages independently start from
the same baseline; conflicting writes reject. Growth requires exactly one
enabled package. Shrinking, partial geometry and changed boot/mapper/save
headers reject. Preparation errors log explicitly and preserve original native
loading; native calls stay outside preparation catches and are never retried.

Packages: `mods\<title>\<version>\<package>\ketchup.json`; see [the folder table](../Ketchup-packages.md#where-packages-go).
Backends/game slugs are listed in the [collection notes](../Ketchup-collections.md#contra-anniversary-packages).
Use the existing default-off `[Ketchup] Enabled`
key. Unsupported executable hashes/architectures do not activate hooks.

Cache: `ketchup-cache\contra\<key>.ktcart`, magic `KTCON001`, compiler version
`Ketchup Contra cartridges v1`. Shared collection policies do not change
Anniversary's compiler version, cache key construction or `KTANN001` magic.
Corrupt caches reject explicitly, rather than silently rebuilding.

## Verification completed

- Win32 and x64 data-free Contra and Anniversary suites passed under `/W4 /WX`.
  They cover all profiles, composition/conflicts, compact doubled geometry,
  protected headers, checksums, source pins, cold/warm/corrupt caches and reader
  lifetime. Forced-LoROM policy, mismatched native layout flags, retained upper
  flags and truncated forced inputs are covered.
- Advance and Night Strikers shared SNES/host regressions passed on both
  architectures.
- All fifteen actual sources passed baseline, fixed-byte and grown version-1
  package/compiler proofs on both architectures: **90 cases** with identical
  outputs. Independent comparisons verified original bytes, PRG insertion/CHR
  preservation, appended data and final lengths. Growth BPS sizes: NES **33**,
  GB **41**, SNES **52**, MD **42** bytes.
- Five relocation-safe signatures were unique at their exact expected RVAs.
  The SNES signature retains its relative call displacement to distinguish it
  from another constructor with the same generic prologue; relative calls are
  unaffected by ASLR.
- Twenty-seven verified native functions were named, ABI/ownership exceptions
  were annotated, and the active Contra database was saved.
- Final Release DLL builds passed without deployment: Win32 0 warnings/errors;
  x64 8 warnings, 0 errors. Earlier broader builds reported 2 and 73 warnings
  respectively; warning origins were not classified.

No proprietary cartridge fixtures were exported, and no game was deployed or
launched. These compiler proofs do not certify that an arbitrary expanded mod
uses newly allocated banks correctly.

## Deferred acceptance

- Execute baseline/fixed/grown images through original native loaders/cores.
- Launch each source and each alias, including forced-LoROM US Contra III and
  both MD Probotector variants.
- Check controller options, region/timing, mapper switching and reachable
  appended banks; verify native save/reset and destruction behavior.
- Exercise disabled adapters, no packages, rejected packages, cache hits,
  repeated loads, title/region switching and save-state/replay round trips.
- Confirm no Squirrel bulk-patch work occurs on the enabled native path.

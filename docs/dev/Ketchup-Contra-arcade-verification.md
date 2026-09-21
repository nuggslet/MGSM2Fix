# Contra Anniversary arcade region contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Only selected boards/sources are required. Palette pointers come from their native table, not fixed neighbouring RVAs.
Build hashes/RVAs below are offline evidence; ROM/source identities remain strict.

Experimental **Win32** support covers Contra Japan/USA, Gryzor Europe and
Super Contra Japan/USA. Fixed-size guest program, graphics, lookup and chip-audio
sources use the shared native region compiler/cache. The independent
[fifteen-cartridge adapter](Ketchup-Contra-verification.md) is unchanged.

Offline preparation proofs pass. Installed-native execution, graphics/audio
playback and gameplay acceptance remain deferred. No game was launched and no
installed executable, DLL or configuration was replaced. This does not add
ROM growth, new menu versions, image/audio import or saved-state compatibility.

## Executable and authoritative inventory

Installed `Contra Anniversary Collection\game.exe`: 8,375,296 bytes, Win32,
preferred/IDA base `0x400000`, SHA-256:
`92a08d082db4f2176fc9db59d18caf91cf01a5808f9ed544309764be2cd8a28d`.

The database retains the older input hash
`18b483ba0310b55e58f859cb0344115cf5225aee4c6804d34dd17877070fd93d`.
Compatibility was not assumed: all twenty source extents and thirty-eight
complete native functions were compared independently with the installed PE.
Their bytes match IDA exactly. No source intersects a host relocation.

Loaded-function guards normalize the 194 verified Win32 `HIGHLOW` relocation
sites inside those functions to the preferred image base before SHA-256.
The sites are pinned, not read from a potentially discarded loaded `.reloc`
section. The executable on disk is independently pinned before hook installation.
All addresses below are RVAs unless explicitly marked VA.

Inventory uses the current decoded MDF index, not an extracted plaintext PSB
snapshot: 555 members; `windata\alldata.bin` is 681,830,400 bytes.
`040/config/title_prof.psb.m` selects `contra` with `extra_info` 0/1/2 for
Japan/USA/Europe; `041/config/title_prof.psb.m` selects `scontra` with 0/1 for
Japan/USA. These routes create embedded native boards, not startup ROM members.

## Packages, routes and identities

Enable default-off `[Ketchup] Enabled = true`, then restart. Packages:
`mods\ContraAc\<version>\<package>\ketchup.json` or
`mods\SuperContraAc\<version>\<package>\ketchup.json`.
Caches: `ketchup-cache\contra-arcade\<manifest-game>\<key>.ktarc`.
Restart after changing options or packages. x64 builds validate portable code
and guarded startup; the installed collection needs the Win32 adapter.

Use backend `arcade-roms`. Both target hashes are the route identity below,
covering the manifest game and ordered region name/length/source-digest list.

| Directory | Manifest game | Source/baseline SHA-256 |
|---|---|---|
| `ContraAc\JAPAN` | `contra-arcade-jp` | `5c385064b94a78d334b3812dfe1972650169ffa235042b4a2788be9a462c075b` |
| `ContraAc\USA` | `contra-arcade-us` | `fe4ee74b24aee8d58de637e22d761fe18e9a8d92a16c1eda860bee40f9e007fb` |
| `ContraAc\EUROPE` | `gryzor-arcade-eu` | `fac3cfc7d6f883a25369fe9d1ef8ba0c656a005799aa355932d6cf97598732a4` |
| `SuperContraAc\JAPAN` | `super-contra-arcade-jp` | `9fd5c43ab4597c6814e1d48c4bac03cd903a399a47513b2c36cfa0b7e2d9cbd7` |
| `SuperContraAc\USA` | `super-contra-arcade-us` | `bdb47ea469c3cf168a0dbd8826c9e1b4ba59d4b3f914391bbcf6564f6701a284` |

Example `CONTRA_ARCADE_JP` manifest:

```json
{
  "version": 1,
  "id": "contra-jp-example",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "arcade-roms",
    "game": "contra-arcade-jp",
    "source_sha256": "5c385064b94a78d334b3812dfe1972650169ffa235042b4a2788be9a462c075b",
    "baseline_sha256": "5c385064b94a78d334b3812dfe1972650169ffa235042b4a2788be9a462c075b"
  },
  "requires": [],
  "patches": [],
  "resources": [
    {
      "path": "/main-banks.bin",
      "patches": [
        { "format": "bps", "file": "banks.bps", "sha256": "<actual patch SHA-256>" }
      ]
    }
  ]
}
```

Replace the placeholder with the actual patch digest. Resource-local BPS,
xdelta, IPS/IPS32 and raw PPF3 use the shared dependency/conflict-aware
compiler. Top-level patches stay empty. Every intermediate and final region
keeps its exact length. Unknown regions, growth/shrinkage, trap, DS-resource,
ISO and whole-archive actions reject. The existing shared region identity seed,
compiler identity and `KTRAY001` cache magic are unchanged.

## Canonical representations

Prefix these names with `/` in package resources. Author against the pinned
embedded source bytes, not arbitrary concatenations of board ROM dumps.
Exact per-route mappings, source RVAs and SHA-256 pins are authoritative in
[the ROM contract](../../src/ketchup/backends/ketchup_contra_arcade_rom.h).

| Routes | Canonical regions and exact byte lengths |
|---|---|
| Contra/Gryzor | `main-banks.bin` 98,304; `main-fixed.bin` 32,768; `sound.bin` 32,768; `gfx-a.bin` 524,288; `gfx-b.bin` 524,288; `lookup-0.bin` through `lookup-3.bin` 256 each |
| Super Contra | `main.bin` 131,072; `sound.bin` 32,768; `pcm.bin` 524,288; `tiles.bin` 1,048,576; `sprites.bin` 1,048,576 |

Contra's banked and fixed programs are physically separate embedded arrays,
with other regions' data between them. There is deliberately no fabricated
contiguous `/main.bin`. Its native bank handler masks to four bits and selects
8 KiB pages; the exposed banked source backs pages 0 through 11, not arbitrary
out-of-range bank selections. The separate fixed mapping is retained.

Japan/USA share graphics A; Gryzor has a different A. Graphics B and four
lookup arrays are shared. The lookup resources are the four actual byte
tables in native pointer-table order, not the relocated pointer table itself.
Initialization derives the 4,096-entry native palette lookup from those bytes;
source values contribute their low nibbles.

Super Contra maps its full main program and a fixed window beginning at
program offset `0x8000`; all sixteen 8 KiB banks fit its main source.
Graphics remain in the native embedded representations; there is no PNG
conversion or automatic board-ROM deinterleaving. PCM remains chip-encoded,
not a WAV/sample-file import.

## Publication, ownership and execution

Descriptor registration is `0x73740`, copying sixty bytes. Owning create and
destroy are descriptor fields +28/+32. Creation is cdecl
`(arch, startupBytes, startupLength, extraInfo)`; destruction is cdecl
`(machine)`. Do not substitute other collections' descriptor layouts.

| Family | Create | Destroy | Initializer | Inner board | Inner destruction |
|---|---:|---:|---:|---:|---:|
| Contra | `0xD26B0` | `0xD1FF0` | `0xD1F10` | `0xD2DD0` | `0xD32D0` |
| Super Contra | `0xD4CD0` | `0xD46F0` | `0xD4620` | `0xD54A0` | `0xD5930` |

The constructors borrow embedded program/audio/graphics sources. They are
not synchronous copy-owning cartridge constructors. Selected data is published
before complete owning creation, retained while the machine is alive and
restored only after complete owning destruction returns. Shared protected-data
publication validates the expected bytes and non-executable image pages before
writing; it restores original page protections. No installed file or executable
code page is patched for ROM publication.

The post-create witness checks the selected main base, fixed and sound
mappings, an aligned in-range bank window and both CPU devices. Super Contra
also checks PCM/tile/sprite source pointers and exact extents, plus an absent
Z80 breakpoint callback. Contra's graphics are read through guarded native
source references; lookup generation occurs after selecting the source view.

Frontend replacement `0x104D0` destroys the previous console before constructing
the next. Frontend destruction `0x1F950` calls the owning descriptor destructor;
creation `0x1FBE0` calls the owning creator. These functions are also guarded.
An unexpected live owner cannot lose its borrowed data.

Contra's two HD6309-compatible cores run the generic opcode interpreter at
`0xEF3E0`; Super Contra uses generic Konami and Z80 interpreters at
`0xFB9C0`/`0x107D00`. The Z80 constructor `0x107B30` zeroes its entire 8,316-byte
allocation, including its optional breakpoint callback. The board does not
install a title-specific callback. No translated-code or idle-shortcut
replacement hooks are needed or installed; native memory, scheduling,
interrupt and audio callbacks remain intact. No startup ROM-byte fixups or
program-specific quick-start source were found in these owning creation paths.

Without enabled arcade packages, no arcade hooks are installed. Installation
errors are logged and leave original loading unchanged. Once hooked, preparation
or publication failure is explicit; native creation is never retried. Because
the frontend has no safe null-machine branch, rejected creation terminates
after critical logging rather than returning a null machine or silently
substituting an unmodified board. Correct the reported error before restarting.
Restoration failure poisons subsequent hooked creation until restart.

## Verification and remaining acceptance

- Shared arcade, existing Contra cartridge, archive overlay and package suites
  passed on Win32 and x64.
- Focused tests cover split-program target rejection, every valid bank window,
  wrong program/graphics/audio bindings, extent mismatches, unexpected Z80
  callbacks, ASLR normalization, changed instructions and truncated/straddling
  guard inputs.
- Actual-source proofs cover every route/resource pair: 37 cases per
  architecture, all five routes and twenty distinct source extents. Every case
  requires cold miss/warm hit, independently compares the entire packed output
  and untouched regions, and compares Win32/x64 outputs.
- All thirty-eight actual function guards pass at three simulated image bases
  on both architectures. The 194 guarded relocation sites match the independently
  parsed installed PE; source extents contain none.
- Non-deploying Win32/x64 production builds pass. Temporary proprietary source,
  native-function and cache fixtures were removed after verification.

Live acceptance still needs stock/no-package boots, program/graphics/audio mods
for each route, title switching and destruction, bank switching, reset,
save/load states, collection features, audio continuity and gameplay/replay
timing. Saved states made with another ROM revision are not promised compatible.

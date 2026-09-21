# Dominus Haunted Castle and Revisited scope

Current executable/module admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Build hashes/RVAs below are offline evidence. Sources/callbacks are recovered within the title-module lease.
ROM/source identities remain strict.

Experimental **x64** native support covers original Haunted Castle's fixed-size
program, graphics, lookup and chip-audio regions. Japan/USA/Europe frontend
choices use the same embedded board and one package identity. The independent
[three-title DS adapter](../Ketchup-collections.md#dominus-ds-resource-packages) is unchanged.

Haunted Castle Revisited is a native C++ implementation, not another ROM
emulator. Its archive assets use the existing independent JSON/raw overlays;
this does not expose Revisited's native program as a patchable guest ROM.

Offline proofs and non-deploying builds pass. Native execution, title switching,
state/replay compatibility and gameplay acceptance remain deferred. No game was
launched and no installed executable, DLL or configuration was replaced.

## Installed identities and authoritative inventory

All three inspected modules are x64:

| Module | Bytes | Preferred/IDA base | SHA-256 |
|---|---:|---|---|
| `game.exe` | 6,281,800 | `0x140000000` | `e6fa885f560c8a47640ff8df4de3ce4a938c8053eb11a90a7b65f5ebf1ab6b64` |
| `emu_integration.dll` | 368,128 | `0x180000000` | `9c9122b0ef26fc9cb0d53ddb859d340a5f42e50021d793169119fc99a073894f` |
| `ac_dracula.dll` | 2,949,632 | `0x180000000` | `f85083ffd6c16ac9696842690505cdfce426df1322fcb517a1b54eb41b2ca89b` |

DLL addresses must be interpreted within the named module: the two DLLs share
a preferred base. All addresses below are RVAs unless explicitly marked VA.
Seven complete source extents and 32 complete native functions match both IDA
and the installed PE files byte-for-byte. None intersects a host relocation,
so these function hashes do not need ASLR normalization.

The current decoded MDF index contains 1,389 members. Installed
`windata\alldata.bin` is 1,279,606,784 bytes; the authoritative
`alldata.psb.m` is 74,340 bytes and inflates to 96,418 bytes. Do not inventory
from the adjacent plaintext PSB snapshot. The native archive configuration
uses prefix `Illegal function call` and a **92-byte** keystream; the investigation
overrode the archive helper's defaults without changing its production policy.

`098/config/title_prof.psb.m` selects `ac_dracula` with an empty ROM path for
all three countries. `099/config/title_prof.psb.m` similarly selects
`remake_dracula`, not the original arcade DLL. Neither declares `extra_info`.
The original owning creator selects one embedded source set and does not
branch on country. These are not three distinct ROM revisions.

## Original Haunted Castle packages

Enable default-off `[Ketchup] Enabled = true`, then restart:

```text
mods\DraculaAc\<package>\ketchup.json
ketchup-cache\dominus-arcade\<key>.ktarc
```

Use backend `arcade-roms`, manifest game `haunted-castle-arcade`, and this
same value for both `source_sha256` and `baseline_sha256`:

```text
ccf98c678fe788331df8fdea753ef9d4d975cc3e0c0049faefa292c7fc3b97a1
```

The identity covers the game and ordered region name/length/source-digest
list, not the executable or main program alone. Win32 builds exercise the
portable contract; the native collection requires the x64 adapter.

Example manifest:

```json
{
  "version": 1,
  "id": "haunted-castle-example",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "arcade-roms",
    "game": "haunted-castle-arcade",
    "source_sha256": "ccf98c678fe788331df8fdea753ef9d4d975cc3e0c0049faefa292c7fc3b97a1",
    "baseline_sha256": "ccf98c678fe788331df8fdea753ef9d4d975cc3e0c0049faefa292c7fc3b97a1"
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

Replace the placeholder with the patch's actual digest. Resource-local BPS,
xdelta, IPS/IPS32 and raw PPF3 use the shared dependency/conflict-aware
compiler and checked cache. Top-level patches remain empty. Every intermediate
and final region keeps its exact length. Unknown regions, growth/shrinkage,
trap, ISO, DS-resource and whole-archive actions reject. The existing shared
region identity seed, compiler identity and `KTRAY001` cache magic are unchanged.

### Canonical source representations

Prefix resource names with `/` in manifests. Author against the pinned embedded
bytes, not an arbitrary concatenation of board dumps. Complete source hashes,
function guards and the descriptor contract are authoritative in
[the ROM header](../../src/ketchup/backends/ketchup_dominus_arcade_rom.h).

| Resource | Bytes | `ac_dracula.dll` source RVA |
|---|---:|---:|
| `main-banks.bin` | 131,072 | `0x1AC90` |
| `main-fixed.bin` | 32,768 | `0x3AC90` |
| `sound.bin` | 32,768 | `0x42C90` |
| `gfx-a.bin` | 1,048,576 | `0x4AC90` |
| `gfx-b.bin` | 1,048,576 | `0x14AC90` |
| `pcm.bin` | 524,288 | `0x24AC90` |
| `lookup.bin` | 1,024 | `0x2CAC90` |

The native program bank handler masks to five bits and selects 8 KiB windows.
The banked source backs **banks 0 through 15**, not arbitrary 0..31 selections.
Fixed and sound mappings remain separate; no fabricated contiguous `/main.bin`
or extra address space is exposed. Graphics are native nibble-packed 8x8 tiles,
not decoded one-byte-per-pixel imports. The four contiguous 256-byte lookup
tables generate the native 4,096-entry lookup; source values contribute their
low nibbles. PCM retains K007232 chip encoding, not WAV data.

## Registration, ownership and execution

`game.exe` statically imports `emu_integration.dll`; the title DLL also imports
it. The integration registry is therefore resident while the executable runs,
even though the frontend additionally uses `LoadLibrary`/`FreeLibrary`.
The single inline hook is integration registration `0x1BF0`, not a function
inside unloadable `ac_dracula.dll` and not the DS-owned frontend loader hook.
Other architecture registrations, including DS and Revisited, pass unchanged.

Registration synchronously copies the complete **96-byte** descriptor into a
104-byte registry node. The wrapper validates its four metadata QWORDs and all
eight original callback addresses, copies it locally and replaces only owning
create/destroy at **+32/+40**. All command, dimensions, snapshot, restart, run and
extra callbacks remain native. Unregister `0x1D70` validates required callbacks
and removes by architecture name, not descriptor-byte equality; replacing the
owning callbacks does not prevent subsequent unregister/re-register.

| Original title-DLL operation | RVA |
|---|---:|
| Module initialization / descriptor | `0x1920` / `0x2CFA00` |
| Complete owning create / destroy | `0x13C0` / `0x14A0` |
| Inner board create / destroy | `0x2000` / `0x26A0` |
| Program bank handler | `0x1F10` |
| Restore / save state | `0x28E0` / `0x2CC0` |
| Layer A / layer B / sprite rendering | `0x3080` / `0x33E0` / `0x3770` |

Creation uses the x64 `(arch, media, length, extraInfo)` ABI. For this empty-ROM
profile, `media` is the host callback, not a byte buffer. The original owner
uses its first two arguments and constructs the entire board, palette lookup,
input, initial memento and sound before returning.

Each selected machine owns a counted title-DLL reference and an embedded-image
view. Protected, non-executable image data is selected **before** complete
native creation and remains selected through complete native destruction.
Only after destruction returns are original bytes restored, the view discarded
and the counted DLL reference released. No saved view or detour addresses
unmapped title-DLL memory on reload. There is deliberately no competing title
loader hook or process-lifetime title-DLL pin.

The post-create witness checks main/fixed/banked/sound mappings, the bank index
against its actual mapped pointer and backed extent, both CPU memory buses,
the PCM source and explicit length, and an absent Z80 breakpoint callback.
Graphics/rendering references and lookup construction are guarded native code.
The native main and Z80 CPUs already execute fetched guest opcodes; no
title-specific acceleration callback is installed in the verified constructor.
Hardware memory/IRQ/IO callbacks remain intact. No CPU bypass hooks are added.

Native restart restores the initial selected-source memento. State restoration
remaps the restored program bank from the same embedded source; it does not
replace ROM bytes. This is not a promise that stock saves, replays or arbitrary
out-of-range guest bank writes are compatible with a changed program.

Initial host guards run before the independent DS adapter installs any literal
text loader hook. This keeps both features compatible without changing DS
preparation or routing. Unsupported discovery/signatures reject before enabling
the registry hook and leave original loading unchanged. Once a hooked machine
is requested, failures log and terminate rather than silently launching stock
data: the native frontend has no safe null-machine creation-failure branch.
Native creation is outside preparation catches and is never retried. A failed
post-create witness destroys the created owner before restoring data. Failed
restoration retains the module/view and rejects later arcade creation.

## Revisited assets, not a ROM-code backend

`game.exe` initializes `remake_dracula` at `0x49DD0` with descriptor `0x58D3F0`.
Unlike the original arcade's DLL, this architecture is implemented directly
in the executable. Native code refers to `remake/map/%s.psb.m`,
`remake/%s` and `remake/sound/sound_steam.psb`; the current archive contains
111 members under `remake/`, including configuration, maps, motions, fonts
and sound banks.

Use the independent default-off `[Ketchup] AssetOverlays` system:

```text
mods\ASSETS\<package>\json\099\config\title_prof.psb.json
mods\ASSETS\<package>\raw\remake\motion\player01.psb
mods\ASSETS\<package>\raw\remake\sound\ac_se.psb
```

JSON replaces a complete JSON-compatible decoded root for Squirrel consumers,
such as the `099/...` frontend profile. JSON decodability alone does not make
a native engine asset a JSON-overlay consumer. Native PSB objects, methods and
chunks are not recreated by a Squirrel table: use complete **raw
decoded-member bytes** for native `remake/...` assets, not MDF-wrapped `.m`
files. Do not replace the entire `alldata.bin`.
Raw replacement size may change within the asset's own format constraints;
this does not repair internal offsets or alter native engine code.
The Dominus archive resolver hook is `0x1966B0`; no second archive adapter
or decoder-key change was added.
New live Revisited JSON/raw overlay acceptance remains deferred.

## Validation and remaining acceptance

- Shared arcade, DS, asset and package suites pass on Win32 and x64.
- Descriptor redirection checks preserve all non-owning fields and reject
  mismatched records at three simulated image bases. Witness tests cover all
  sixteen backed banks, mismatched mappings/indices, PCM extents and unexpected
  Z80 callbacks. Shared protected-image/owner tests still pass.
- Seven actual-source cases **per architecture** exercise every region:
  required cold miss/warm hit, complete independent output comparison,
  unchanged-region comparison and identical Win32/x64 packed outputs.
- All 32 complete native function guards pass independently on both
  architectures; every source/function span was checked against installed PE,
  IDA and PE relocation metadata. No copyrighted source fixtures are retained
  in the repository; generated proprietary proof fixtures are removed.
- Non-deploying production builds pass on both architectures. Final x64
  compilation reports only the two existing shared-header narrowing warnings.

Still required: native title switching/unload/reload with DS and Revisited;
modified program execution and bank changes; graphics/lookup and chip-audio
playback; native restart, state/rewind/replay compatibility; selected Revisited
asset JSON/raw loading; disabled/no-package controls and gameplay acceptance.
Restart after changing options or packages. No ROM growth, native C++ code
patching, image/audio import or additional UI versions are included.

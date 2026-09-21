# Darius Cozmic Arcade region adapter contract

The experimental Win32 adapter covers nine native title routes through two
ownership families: embedded classic program buffers and Gaiden's F3 archive.
Focused tests, real-source proofs and non-deploying builds pass. Native ABI,
loaded-image and gameplay acceptance remain deferred. No game was launched and
no installed executable, DLL or configuration was replaced.

Classic Darius exposes program regions only, not its separate graphics/audio
sources. Gaiden exposes all five verified F3 regions. This is not arbitrary ROM
growth, a whole-container replacement, or complete coverage of every classic
board asset.

## Executable and inventory

Inspected image: `Darius Cozmic Collection Arcade\game.exe`, Win32, preferred
and IDA base `0x400000`. SHA-256:
`66b0c5c4af6e1040ec9c9e3ed614369cd9f7cd626e658b43d79b0903599a2c3b`.
Subtract `0x400000` from the VAs below to obtain production RVAs.

The current decoded `windata\alldata.psb.m` index contains 416 members;
`alldata.bin` is 186,306,560 bytes. Inventory used the decoded MDF index, not
the potentially stale plaintext `alldata.psb` snapshot. The verified native
MDF key prefix is `25G/xpvTbsb+6`.

Profiles `050`, `051`, `052`, `053` route Darius, Darius II, Sagaia and Gaiden.
Profile `010` is the collection shell, not an emulator mod target.
Spec-dependent profiles reorder controls rather than select different ROMs.

## Packages and title identities

Enable the default-off `[Ketchup] Enabled = true` option. Native integration
is Win32 only; the x64 build verifies guarded startup/shared-header compatibility,
not an x64 Darius emulator adapter. Restart before changing packages or options.

Package root:
`mods\<title>\<version>\<package>\ketchup.json`.
Cache root: `ketchup-cache\darius\<manifest-game>\<key>.ktarc`.

| Folder under `mods\` | Manifest game | Native arch | extra_info | Source/baseline SHA-256 |
|---|---|---|---:|---|
| `Darius\ARCADE_OLD` | `darius-arcade-old` | `darius` | 0 | `7b05d30ad561d2a6d2b469511a1204f325fa600b3db1577d7fd0f126df009ece` |
| `Darius\ARCADE_NEW` | `darius-arcade-new` | `darius` | 1 | `0d64e69e59f4f7697a99497b467c1057b8a75cf65e4a81939db3c8cd30bd18c6` |
| `Darius\ARCADE_EX` | `darius-arcade-extra` | `darius` | 2 | `e913d67a7fc52599a5998ba32ddbb5953ec3129139a60c1cbf0465cd29e50b14` |
| `Darius2\ARCADE2V1` | `darius-ii-arcade-v1` | `darius2` | 0 | `4c1d8dc204271ee047476274711fc163c7e72bc46c610bddbb213bd982aa2ae2` |
| `Darius2\ARCADE2V2` | `darius-ii-arcade-v2` | `darius2` | 1 | `120bf37c3aad04f7e1542c41df8fba86b11b81c2d7ee2e74ad3780c69062e28f` |
| `Darius2\ARCADE2V2INV` | `darius-ii-arcade-invincible` | `darius2` | 5 | `f1a6e8c82e26d39456e932167fb9d9faafaef4fe86c55b9418851a233c9a7830` |
| `Darius2OverSea\ARCADE2_UEV1` | `sagaia-arcade-v1` | `darius2` | 2 | `138f25b110a5ccc45a6a44185d8a4536fab891bded264a8ba500aa7e42a30c64` |
| `Darius2OverSea\ARCADE2_UEV2` | `sagaia-arcade-v2` | `darius2` | 3 | `b8644937065a8c2fbb1f561184892513401870175eba4588d75330305fa95f4e` |
| `DariusGaiden\F3` | `darius-gaiden-arcade` | `f3` | archive route | `6d69e74d1c57bf8c5e30397acd5db5e191d6e6072d32a8793d5f77046c6b8509` |

Darius II V1 and invincibility are native profile/hidden routes; not all entries
are exposed by the normal UI's `game_versions`. The adapter does not add UI
options. Darius II V1/V2 share source bytes but have distinct title identities.

Source/baseline identities hash the versioned title and ordered region
name/length/digest list, not an archive or individual program. Every actual
region must also match its own pin. The shared compiler intentionally preserves
the existing `Ketchup Rayz regions v1` identity seed, compiler identity
`Ketchup Rayz fixed regions v1 generic CPUs`, and `KTRAY001` cache magic.

Example: `mods\Darius\ARCADE_NEW\example\ketchup.json`:

```json
{
  "version": 1,
  "id": "darius-new-example",
  "mod_version": "1.0",
  "enabled": true,
  "target": {
    "backend": "arcade-roms",
    "game": "darius-arcade-new",
    "source_sha256": "0d64e69e59f4f7697a99497b467c1057b8a75cf65e4a81939db3c8cd30bd18c6",
    "baseline_sha256": "0d64e69e59f4f7697a99497b467c1057b8a75cf65e4a81939db3c8cd30bd18c6"
  },
  "requires": [],
  "patches": [],
  "resources": [
    {
      "path": "/main.bin",
      "patches": [
        { "format": "bps", "file": "program.bps", "sha256": "<actual patch SHA-256>" }
      ]
    }
  ]
}
```

Replace the placeholder with the real patch digest. Top-level `patches` remains
empty. Resource-local BPS, xdelta, IPS/IPS32 and raw PPF3 reuse the shared binary
compiler; every intermediate/final region must preserve its exact length.
No growth/shrink, trap, DS-resource, ISO or whole-archive action is admitted.

## Canonical region pins

Classic sources are embedded executable bytes **before native adjacent-byte
swapping**. Do not author against compressed archives, native swapped buffers,
or the post-construction boot-fixup result.

| Title/source | Region | VA | Bytes | SHA-256 |
|---|---|---:|---:|---|
| Darius old | `main.bin` | `0x744270` | 393,216 | `0eec7341ef29f6c403c8c3b4717b308570458c7dfe965757b86e154f35ea90c1` |
| Darius old | `sub.bin` | `0x6A3E70` | 262,144 | `595beac58eac99df44ed812445f7f0c9393b0bcbfa85023ea64a5f36b985ce4c` |
| Darius new | `main.bin` | `0x844270` | 393,216 | `1c85e552c99a6be006f18b22b8556b496c925a865609ad6fd039ecbf5ed5b62e` |
| Darius new | `sub.bin` | `0x7E4270` | 262,144 | `6b6faf5244c56b0b01ee8c10ac188bc16e0d97005f89d208861fbe14adf34567` |
| Darius extra | `main.bin` | `0x6E4270` | 393,216 | `b998ad6cd2146c73829e4e847c6b21e0e977f0db3ace3a479eb9404719200b96` |
| Darius extra | `sub.bin` | `0x7A4270` | 262,144 | `f63666d2997596ba03d719b0c33b0ac4a8d24840348d9654202f3ee87d0a87b9` |
| Darius II V1/V2 | `main.bin` | `0xAD05E0` | 524,288 | `ed4d37ae1a595a63ac72b2eb84573b8ff723c07a64ab98bd8239fd05d04da2da` |
| Darius II invincibility | `main.bin` | `0xD909E0` | 524,288 | `54bb9bd649c15c15e669a28146bddc4f7cb755481e3554b518bda57aa49ef127` |
| Sagaia V1 | `main.bin` | `0xBD09E0` | 524,288 | `e7222d28f8e91a2f48f93757778ddf5fdb6c7370d7d8613db5dbf769f3121f29` |
| Sagaia V2 | `main.bin` | `0xC909E0` | 524,288 | `87a8da21507c293f7f3976fea950bdf258508a171b29387a66eefbdf2d20ef75` |

Gaiden's authoritative member is `system/roms/DariusGaiden.zip.m`, current
index extent `[125218816, 8000459]`. Its MDF-decoded ZIP is 9,505,804 bytes,
SHA-256 `e786806670503d40ef1c5d558d1b58ab406a3c32d4e018157ca99c8146e945ee`.
Original member order is `arch`, `cpu.bin`, `pcm.bin`, `spr1.bin`, `spr2.bin`,
`sub.bin`; `arch` contains exactly `f3`. This archive has no Opus/audio-track
extras. Hashes below refer to decoded bytes before native conversion.

| Region | Bytes | SHA-256 | Code CPU |
|---|---:|---|---|
| `cpu.bin` | 2,097,152 | `eeb6c8103ddc167a64cb9cb663e5534309dc488ce408699da7a58d294d630c39` | M68020 |
| `sub.bin` | 524,288 | `2e532abde16155499e89f647b5fece503bf583f01691346d1bdc96f0307ae360` | M68k |
| `spr1.bin` | 6,291,456 | `c8fe54ee9ced1bf09a304790fe1c5f010b08950c182136b5691f39631078e67d` | data |
| `spr2.bin` | 6,291,456 | `b01da752ea37e33f378044d4aa5d042e0bbcceb7306ede6cde7440d96c2d6045` | data |
| `pcm.bin` | 4,194,304 | `4148ca07826fc1236df9b212c01662ac63ceba5f5729bcfcc2d07f652ec2c189` | data |

Gaiden package paths are these five names prefixed with `/`. Unlike excluded
classic audio sources, Gaiden's verified `pcm.bin` is a supported data region.

## Native ownership and execution

### Classic program publication

| Role | Darius VA | Darius II/Sagaia VA |
|---|---:|---:|
| Owning M2EPI creation callback, cdecl four args | `0x46BDF0` | `0x4759E0` |
| Owning destruction callback | `0x46B980` | `0x4755C0` |
| Board constructor | `0x471400` | `0x47ED00` |
| Copy-completion/video-construction boundary | `0x474F80` | `0x480D80` |

Native constructors copy fresh sources into process-lifetime writable program
buffers using `destination[i ^ 1] = source[i]`. Darius destinations are
`0x20715A0` (main, 393,216 bytes) and `0x20D15A0` (sub, 262,144 bytes);
Darius II/Sagaia uses `0x22599B0` (main, 524,288 bytes).

Preparation completes before native creation. At the verified copy boundary,
the adapter reverses the swap to verify **all** destination source pins and
checks fixup conflicts before copying any targeted output. It neither changes
static executable source arrays nor substitutes temporary program pointers.
Construction must publish once and associate two Darius CPUs or one Darius II
CPU. Failed publication finishes native construction once, destroys the owning
object and rejects; preparation failure rejects before construction, without
retrying or silently falling back to an unmodded machine.

The custom M68k constructor at `0x526630` receives memory interface in ECX and
owner in EDX, with no stack arguments. Command dispatcher `0x533320` is
cdecl `(cpu, command, args)`. Command 13 registers code-dependent idle hints in
the bitset at CPU+2444. Changed programs suppress this command for affected
CPUs, preserving command 12 callback/context and all functional commands.
Either Darius program change conservatively affects both same-role CPUs.
No-op output retains native hints; no per-instruction registry hook is added.

Policy is keyed by CPU pointer and cleared before native destruction at
`0x526860`. Destroying one CPU does not clear its live peer. The inspected
reset/state-load path `0x5331E0` serializes registers/flags rather than this hint
bitset; runtime save-state and timing compatibility still need acceptance.

#### Required Darius II boot fixes

The native write block at `0x47F0DF..0x47F14A` remains in control after
publication. Protected canonical half-open byte ranges are:

| extra_info | Protected ranges |
|---|---|
| All supported modes | `[0x11C0, 0x11C2)` |
| 0, 1, 5 | `[0xBA0A, 0xBA0E)`, `[0xBA64, 0xBA68)` |
| 2 | `[0xB9DC, 0xB9E0)`, `[0xBA36, 0xBA3A)` |
| 3 | `[0xB9E0, 0xB9E4)`, `[0xBA4A, 0xBA4E)` |

Outputs changing these source bytes reject **before any destination write**.
The decompiler's `FF0250` offset label denotes a guest literal, not evidence
of a host-pointer relocation. Proof hashes below describe canonical prepared
bytes before these native fixes, not a final post-fixup native RAM dump.

### Gaiden F3 publication

Owning creation/destruction are `0x64FBD0`/`0x64FD30`; creation is
cdecl `(arch, archive)`. The destructor releases board +4, quartz +0, optional
surface +20 and the wrapper. Inner core creation/destruction at
`0x481550`/`0x481670` are not replacements for this ownership boundary.

The shared stored-ZIP publisher retains original member order and unedited
members. The native borrowed-memory archive and its input vector live through
synchronous import and archive destruction. Native ROM/graphics/PCM allocations
remain native-owned. Successful import through `0x482650` requires both CPU
associations, all ordered members, exact complete content-reader consumption
before iteration frees each reader, and no outstanding final witness.
Failure destroys/rejects the completed owning wrapper.

Native archive creation `0x466E00` uses ECX=bytes, EDX=length; destruction
`0x469450` uses ECX=archive. Iterator `0x4696A0` uses ECX=archive and EDX=entry
output; the entry is a name pointer plus uint32 length. Current reader is
archive+28; Win32 reader size is 48 bytes, position +44.

Peek `0x468C80` uses ECX=reader, EDX=count and a **caller-cleaned stack output
pointer**. The adapter uses `CartridgeHost::PeekCallerClean`, not ordinary
three-argument `__fastcall`.

F3 accelerator installers `0x43D580`/`0x43F840` likewise receive CPU/id in
ECX/EDX and checksum/count on a **caller-cleaned** stack. Ordinary four-argument
`__fastcall` detours would corrupt cleanup. Instead, guarded midhooks at
`0x43D5CC`/`0x43F88C` find CPU in EBX before EBP is pushed. Affected CPUs set
EAX=0 and resume original native no-acc epilogues `0x43D768`/`0x43FA28`,
without adjusting ESP. Epilogue bytes are `5F 5E 5B 83 C4 0C C3`.

Full-output comparison selects M68020 for changed `cpu.bin`, M68k for changed
`sub.bin`, and neither for graphics/PCM-only changes. The source opcode decoder
at `0x43DB40` remains native. Main/sound selector probes cover only 4,096/32,768
bytes; no checksums are forged. CPU creation/destruction and later accelerator
installation retain pointer-keyed policy through reset and clear it before free.
Unchanged CPUs retain their native accelerators.

Production now resolves 35 local native contracts, with named classic-game
registrations, recovered ROM/mirror addresses and two explicit F3 accelerator
owners. Whole-executable pins and fixed guard RVAs are no longer admission gates.
The earlier six relocated operands remain fixture evidence. Only enabled game
families require hooks; loaded-runtime/midhook execution remains deferred.

## Verification results

Focused Win32 and x64 suites passed: shared arcade/Ray'z, G-Darius, package and
asset tests. The updated arcade runner adds classic endian/atomic publication,
all supported fixup modes and boundary conflicts, invalid route rejection, and
independent two-CPU policy destruction/address reuse.

All nine real-source cold/warm proofs passed on both architectures. Embedded
regions were extracted independently from raw PE file-backed sections; Gaiden
came from the current indexed MDF archive. Each proof makes **exactly one
XOR-1 byte change at canonical program offset `0x11000`**, preserving every
other byte, then verifies the exact generic CPU-role array.

| Title | BPS bytes | Prepared bytes | Prepared SHA-256, identical Win32/x64 |
|---|---:|---:|---|
| `Darius\ARCADE_OLD` | 31 | 655,360 | `019c5a0b37045f14d867b79f6f8eeb8be92dc00fa649804588baccbeb48bf0f9` |
| `Darius\ARCADE_NEW` | 31 | 655,360 | `f2c899fb921254db7dcaf14319989a3eec50d7e30570f799633803078a619c6c` |
| `Darius\ARCADE_EX` | 31 | 655,360 | `a76f09acb08bc88e93cea333b85820880591465cc15bd53dafb2f63af5e6f76b` |
| `Darius2\ARCADE2V1` | 31 | 524,288 | `54725530f1eb11a0a967e3adbdc84684ce635d38f70ac5dbba0686dffc78873f` |
| `Darius2\ARCADE2V2` | 31 | 524,288 | `54725530f1eb11a0a967e3adbdc84684ce635d38f70ac5dbba0686dffc78873f` |
| `Darius2\ARCADE2V2INV` | 31 | 524,288 | `ba88e1feb0786ea7e2e5e8d6d0445a5a1e9073bdd2a4e9fddd208507d900ab11` |
| `Darius2OverSea\ARCADE2_UEV1` | 31 | 524,288 | `b6bfdfc54a8f280f80312cecf36de3a87fa53301506f2a2bdc8c25da18917348` |
| `Darius2OverSea\ARCADE2_UEV2` | 31 | 524,288 | `ce9fd1070b3c323f39b72d5d675b36f530bbe38303f95f080c13e3f257a274a0` |
| `DariusGaiden\F3` | 32 | 19,398,656 | `7681364756cb2e4ef74e3ffcee21eea0a2ced996dd7be500f78eff03d3d29d0f` |

Prepared order is main/sub for Darius, main for Darius II/Sagaia, and
cpu/sub/spr1/spr2/pcm for Gaiden. Classic proofs also validate native swapped
publication. Independent complete-byte comparisons verify sole-edit output and
architecture equality, not merely matching output hashes.

Gaiden stored ZIPs match exactly between architectures: 19,399,218 bytes,
SHA-256 `fce36e623833a4150667e2eb30740547872bff00196c8b2cc7c43573f75563d2`.
All six original members, order, complete bytes and CRCs were independently
checked; only the selected CPU byte differs.

Non-deploying Release builds passed: Win32 with zero warnings/errors; x64 with
87 warnings and zero errors. Project/filter XML is valid and each new Darius
source/header is included exactly once. Task-specific proprietary proof
fixtures are removed after verification; none are committed.

Verified function names and ownership/ABI comments are saved in the attached
Darius database, including five ABI declarations. Executable bytes are not
patched in IDA.

## Deferred native acceptance

- Loaded-image guards, original-native baseline and ABI/midhook resume behavior.
- Actual cold/warm package creation, repeated title changes and owner cleanup.
- No-op, main/sub program and Gaiden graphics/PCM edits.
- Darius II boot-fixup rejection without partial publication.
- Generic CPU speed, timing, audio and collection gadgets/callbacks.
- Reset, save-state loading, address reuse and original/hidden native routes.

Keep the adapter experimental and default-off until this final pass. Archive
JSON/raw member overlays are separate and do not expand the classic ROM scope.

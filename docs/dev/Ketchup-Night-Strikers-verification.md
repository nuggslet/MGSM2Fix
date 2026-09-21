# Night Strikers CS Pack: native Ketchup contract

Current executable admission uses [local native contracts](Ketchup-v2-verification.md#native-update-portability).
Build hashes/RVAs below are offline evidence, not live pins; guest source identities remain strict.

## Executable and scope

The Win32 adapter pins `OperationNightStrikers.exe` SHA-256
`a43d132c8c365367c0353cdfd88d53eec4200d1334db6e4b88920b1055dcc5e2`.
The initially attached IDB represented a different executable. Investigation
resumed only after reanalysis and matching its stored input hash to disk.
All addresses below refer to the refreshed image, preferred base `0x400000`.
No offsets from the stale IDB are used.

CS Pack sources are under `windata\dlc\3380600`, not the base PSB archive.
Cartridge identity hashes use the decoded shipped `.m` payloads. The collection
uses both MDF/zlib and MZS/Zstandard wrappers. Plain extracted copies are not
authoritative. This CS Pack contract excludes arcade boards and absent
alternate/muteki sources. The four base arcade boards have a separate
[program/graphics/audio ROM contract](Ketchup-Night-Strikers-arcade-verification.md);
their adapter does not change the CS Pack boundaries below.

## Cartridge boundaries

| Console | Native entry RVA | Ownership/geometry |
|---|---:|---|
| SMS | `0x8F1D0` | Copies complete archive entry into rounded native ROM allocation; Sega bank bytes mask against allocated size |
| NES | `0x93AB0` | Copies PRG and CHR into native allocations; mapper 33 JP and mapper 1 US retain normal bank/reset behaviour |
| SNES | `0xB5010` | Synchronous collection constructor; core `0xBB750` detects layout and copies input before mapping |
| Reader peek | `0x3C070` | Buffers without logical consumption; x86 reader ABI matches the shared 48-byte reader |

SMS and peek use **ECX/EDX register arguments with caller-cleaned stack
arguments**, not ordinary Microsoft `__fastcall`. Both return with plain `ret`.
The SMS detour declares only its two register arguments and reads the third
native argument through `_AddressOfReturnAddress`; native calls use explicit
register/stack bridges. No double stack pop is permitted.

Shared scoped reader publication advances the original reader by its original
source length, supplies prepared bytes and the new length where required, and
restores reader identity after the native call. Preparation exceptions reject
once; native creation/loading is outside those catches and is never retried.
There is no retained prepared-cartridge owner or manual resource shutdown.

SMS frees the copied ROM through its machine-owned contexts. Bank rebuilding
retains the fixed first 2 KiB and three 16 KiB windows, including native SRAM
selection. Operation Wolf supports 256 to 512 KiB; Space Gun 512 KiB to 1 MiB.
Space Gun ships with a 256 KiB capacity declaration despite containing 512 KiB.
Fixed-size output may retain that shipped nibble; growth requires the corrected
capacity and checksum. Country/product/boot identity remains protected.

NES permits only 128 to 256 KiB PRG growth, retaining 128 KiB CHR, the existing
mapper and all other header bytes. Mapper 33 uses six-bit 8 KiB selectors;
MMC1's four-bit PRG selectors cover the admitted 256 KiB. Reset/fixed-bank
selection derives from owned PRG capacity. Guest fixed-bank code/vectors must
be placed correctly by the author.

Thunderbolt is **1,310,720 bytes, non-interleaved HiROM, mapping `0x31`**.
Its ROM header already declares 2 MiB. Preserve actual baseline length or
expand to 2 MiB; reject LoROM/half-image ambiguity and require correct HiROM
checksums on growth. The script's `country=jp` is not a claim about ROM region:
the shipped cartridge's region byte is 1. Controller flags are forwarded unchanged.

## Mega-CD representation and ownership

Both original containers contain ordered `arch`, `info`, `bios`, `offs`, `audz`
members and a zero terminator, followed by a separate compressed stream.
`info` supplies its CMWC seed in the final unencrypted word. Native metadata
decryption uses member length as nonce; data blocks use `blockIndex | 0x10000`.
CDDA's compressed-block/pair readers use audio-local `blockIndex | 0x20000`;
moving physical offsets or adding data blocks does not change audio nonces.
The multiplier is `0xFFFFFF4E`; the native remainder helper establishes initial
carry. Native data blocks are ordinary Zstandard frames.

Each original has 39 tracks: one 6,635-sector data track and 38 audio tracks.
Data sectors are 2,048 bytes, grouped by 128 into **52 blocks**. The offset
table also describes 3,055 audio blocks, including zero-length gaps.
All 104 original data blocks were decoded with matching expected lengths.

Packages target **`megacd-disc`**, the decoded data track, not encrypted
container offsets. Maximum admitted data length is twice the original; shrinkage,
partial sectors, additional tracks, changed audio/BIOS and other layouts reject.
Fixed-size packages compose; growth requires exactly one enabled package.

Rebuilding preserves unchanged encrypted data frames. Changed/new frames use
valid raw Zstandard blocks, avoiding another encoder dependency. The block
table, stream start, audio offsets and audio-track starting LBAs are rebuilt;
BIOS, audio parameters, track flags/lengths and encoded audio remain intact.
The existing native decoder and drive still handle playback.

Publication is at the native **disk reader**, not an archive-member pointer:

| Entry | RVA | ABI |
|---|---:|---|
| `MDiskFileReadTask::GetOriginalFileSize` | `0x1D7290` | stdcall; 24-byte string at argument pointer; returns EDX:EAX |
| `MDiskFileReadTask::ReadRequest` | `0x1D6CC0` | thiscall; 116-byte read-only request, string at offset 4 |
| Private Zstandard wrapper | `0x1FE840` | ECX destination, EDX capacity, caller-cleaned source/length stack arguments |

The size query uses a local filename record; the read uses a local request copy.
Original caller filenames and logical source identity are never changed.
ReadRequest opens the selected physical file, obtains native handle-derived
length, allocates native result storage and retains its own handle/buffer for
overlapped reads. Neither filename/request copy is retained. Range reads use the
rebuilt absolute block offsets; they do not address the original file layout.

The two logical source routes are resolved once per process, so size and read
requests cannot select different mod revisions. Restart before changing mods.
The cache stores a native `.mcd` under a compiler-key directory and a separate
136-byte key/digest sidecar, without duplicating the full image in another cache.
Native files are immutable once published. Missing halves, corrupt sidecars,
digest failures, invalid metadata or undecodable frames reject explicitly.
Do not delete or modify these cache files while the game is running.

## Package identities

See the [release/backend/game table](../Ketchup-collections.md#operation-night-strikers-cs-pack-packages).
All nine releases use `mods\<title>\<version>\<package>\ketchup.json`; both Operation Wolf NES
releases share `OpWolfFC`, so packages there must name their game.
Cartridges have equal source and baseline pins:

| Release | Bytes | SHA-256 |
|---|---:|---|
| `OpWolfSMS\NORMAL` | 262144 | `8c6354ccf5d638bdf74118525b37f9ae7df90f44c08330b4c9d7caed74048f2e` |
| `OpWolfSMS\ANALOG` | 262144 | `e400e19181080eae1003164eb2a7025a459d8df5f4b0dbeb8ef0c334e0aaf998` |
| `SpaceGunSMS\NORMAL` | 524288 | `119fb95699b92773815b0e03adf6939ceeba44e1a15e0db1c7525eb00373d433` |
| `SpaceGunSMS\ANALOG` | 524288 | `29541fba73bcccc1421791d997746423c4c049e3a0b96edf5527d9bbfbb4ae3d` |
| `OpWolfFC` | 262160 | `7e8e2452826899023ca8b1fac18583372e4f1b65159479298226ac8a327097c5` |
| `OpWolfFC` | 262160 | `e474c7b592e48df62cdc6c053dbcc864c60be56b8186fb44b93f2dd2cb4abe9e` |
| `OpThunderSFC` | 1310720 | `5f00be905ef0d08aacab380d6c17e98e270b9cb7254ca282e2053407bf97585d` |

| Mega-CD release | Original `.mcd` source SHA-256 | Decoded data-track baseline SHA-256 |
|---|---|---|
| `NightStrikerMCD\NORMAL` | `02ddde38b3357b4d124dc48e863fb0f43dab23bfde98cde5bb26935ef312217c` | `638bcd15a4474a8b38523d13d09cb75a2c38164ec73af1134037822906906c9a` |
| `NightStrikerMCD\ANALOG` | `3733667524ce9fa97bba8611a944dc3bb1cccca2feff3fafa9ea1e3e8ef54c27` | `ac9f400b7f023071356d289beb4e1c506776afbe2e8e9b95e8974db3b0af2767` |

Decoded baseline length is **13,588,480 bytes**. Authors must maintain valid
guest filesystem/volume metadata when extending it; automatic ISO-file
relocation and audio/BIN/CUE authoring are not provided.

## Verification and deferred gates

The data-free `test_ketchup_night_strikers` target covers cartridge policies,
compact growth, conflicts, caches, partial HiROM, encrypted metadata, Zstandard
stored frames, changed/new disc blocks, relocated audio, source lifetimes and
failure propagation. Advance/Anniversary regressions cover shared-helper changes.

The `--mcd-proof` test interface accepts original container and externally
decoded baseline bytes through binary stdin, rebuilds a fixed change plus
129 new sectors, and returns the result through binary stdout for independent
Zstandard/TOC/audio checks. It creates no proprietary fixture files.
`--cartridge-proof sms|nes|snes` similarly verifies an original source pin,
compiles a compact growth package and returns the expanded cartridge.

Verified outcomes:

- Win32/x64 data-free Night Strikers, Advance and Anniversary checks passed
  with `/W4 /WX`; both Release DLL builds passed with deployment disabled.
- All seven actual cartridges passed source identification and growth
  compilation with both architecture binaries. BPS growth assets were
  **33 bytes NES, 40 bytes SMS, 48 bytes HiROM**.
- Both actual Mega-CD sources passed package compilation and independent
  rebuilding checks with both binaries: **38-byte BPS assets**, 129 additional
  sectors, all 53 resulting data blocks decoded correctly, BIOS/audio preserved,
  38 audio-track LBAs and every audio offset adjusted consistently.
- Audio-local decryption samples matched after physical relocation.
- All seven native signatures are unique at their expected executable RVAs;
  relocated absolute operands are wildcarded.
- Thirty-eight verified native functions were named and ABI/ownership
  annotations saved in the refreshed IDB.

Still deferred: original-native execution matrices, installed-game acceptance,
all controller/gadget modes, data/audio seeks, reset, title switching, save-state
restore and repeated loading. No game deployment or launch is automatic.

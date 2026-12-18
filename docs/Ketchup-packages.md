# Making Ketchup mod packages

A Ketchup mod package is a folder containing a `ketchup.json` file and the
patch or asset files it lists. MGSM2Fix applies every enabled package when the
game starts, checks that they don't conflict, and never changes the installed
game files. `[Ketchup] Enabled=true` must be set in `MGSM2Fix.ini`.

## Where packages go

Put each package in its own folder inside the game's mod folder,
`mods\<title>\<version>\MyMod\`. The folder names are the ones each collection
uses internally for its games and versions, the same scheme MGS1 mods already
use. When all of a title's versions run the same game data (they differ only in
region settings or controls), the title has no version folder. Each supported
game's folder is created when the game starts, so you only need to add your
package folder inside it.

**METAL GEAR SOLID: Master Collection**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| MGS1 Integral, disc 1 | `INTEGRAL\INTEGRAL\0` | `mgs1-psx-integral-disc1` |
| MGS1 Integral, disc 2 | `INTEGRAL\INTEGRAL\1` | `mgs1-psx-integral-disc2` |
| MGS1 Japanese, disc 1 | `MGS1_JP\0` | `mgs1-psx-jp-disc1` |
| MGS1 Japanese, disc 2 | `MGS1_JP\1` | `mgs1-psx-jp-disc2` |
| MGS1 US, disc 1 | `MGS1_US\0` | `mgs1-psx-us-disc1` |
| MGS1 US, disc 2 | `MGS1_US\1` | `mgs1-psx-us-disc2` |
| MGS1 UK, disc 1 | `MGS1_UK\0` | `mgs1-psx-uk-disc1` |
| MGS1 UK, disc 2 | `MGS1_UK\1` | `mgs1-psx-uk-disc2` |
| MGS1 German, disc 1 | `MGS1_DE\0` | `mgs1-psx-de-disc1` |
| MGS1 German, disc 2 | `MGS1_DE\1` | `mgs1-psx-de-disc2` |
| MGS1 French, disc 1 | `MGS1_FR\0` | `mgs1-psx-fr-disc1` |
| MGS1 French, disc 2 | `MGS1_FR\1` | `mgs1-psx-fr-disc2` |
| MGS1 Italian, disc 1 | `MGS1_IT\0` | `mgs1-psx-it-disc1` |
| MGS1 Italian, disc 2 | `MGS1_IT\1` | `mgs1-psx-it-disc2` |
| MGS1 Spanish, disc 1 | `MGS1_ES\0` | `mgs1-psx-es-disc1` |
| MGS1 Spanish, disc 2 | `MGS1_ES\1` | `mgs1-psx-es-disc2` |
| MGS1 VR Missions, US | `VR-DISK_US` | `mgs1-psx-us-vr` |
| MGS1 VR Missions, EU | `VR-DISK_EU` | `mgs1-psx-eu-vr` |
| MGS1 VR Missions | `INTEGRAL\VR-DISK` | `mgs1-psx-integral-vr` |
| Metal Gear (Famicom / NES), Snake's Revenge | `MetalGearBonus\MetalGear_fc` | `metal-gear-nes-jp` |
|  | `MetalGearBonus\MetalGear_nes` | `metal-gear-nes-us` |
|  | `MetalGearBonus\SnakeRev_nes` | `snakes-revenge-nes` |
| Metal Gear Solid (Game Boy Color) | `MGBC2_GhostBabel\GhostBabel_JP` | `ghost-babel-gb-jp` |
|  | `MGBC2_GhostBabel\GhostBabel_EU` | `ghost-babel-gb-eu` |

**Castlevania Anniversary Collection**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Castlevania | `AkumajouDraculaFc\JAPAN` | `castlevania-nes-jp` |
|  | `AkumajouDraculaFc\USA` | `castlevania-nes-us` |
| Castlevania II: Simon's Quest | `AkumajouDracula2Fc` | `simons-quest-nes-us` |
| Castlevania III: Dracula's Curse | `AkumajouDensetsuFc\JAPAN` | `castlevania-iii-nes-jp` |
|  | `AkumajouDensetsuFc\USA` | `castlevania-iii-nes-us` |
| Kid Dracula | `BokuDraculaKunFc\JAPAN` | `kid-dracula-nes-jp` |
|  | `BokuDraculaKunFc\USA` | `kid-dracula-nes-us` |
| Castlevania: The Adventure | `DraculaDensetsuGb\JAPAN` | `castlevania-adventure-gb-jp` |
|  | `DraculaDensetsuGb\USA` | `castlevania-adventure-gb-us` |
| Castlevania II: Belmont's Revenge | `DraculaDensetsu2Gb\JAPAN` | `belmonts-revenge-gb-jp` |
|  | `DraculaDensetsu2Gb\USA` | `belmonts-revenge-gb-us` |
| Super Castlevania IV | `AkumajouDraculaSfc\JAPAN` | `super-castlevania-iv-snes-jp` |
|  | `AkumajouDraculaSfc\USA` | `super-castlevania-iv-snes-us` |
| Castlevania: Bloodlines | `VampireKillerMd\JAPAN` | `bloodlines-md-jp` |
|  | `VampireKillerMd\USA` | `bloodlines-md-us` |

**Castlevania Advance Collection**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Circle of the Moon | `DracuraCircleofMoonGba\JAPAN` | `circle-of-the-moon-gba-jp` |
|  | `DracuraCircleofMoonGba\USA` | `circle-of-the-moon-gba-us` |
|  | `DracuraCircleofMoonGba\EUROPE` | `circle-of-the-moon-gba-eu` |
| Harmony of Dissonance | `CastleVaniaByakuyaGba\JAPAN` | `harmony-of-dissonance-gba-jp` |
|  | `CastleVaniaByakuyaGba\USA` | `harmony-of-dissonance-gba-us` |
|  | `CastleVaniaByakuyaGba\EUROPE` | `harmony-of-dissonance-gba-eu` |
| Aria of Sorrow | `CastleVaniaAkatsukiGba\JAPAN` | `aria-of-sorrow-gba-jp` |
|  | `CastleVaniaAkatsukiGba\USA` | `aria-of-sorrow-gba-us` |
|  | `CastleVaniaAkatsukiGba\EUROPE` | `aria-of-sorrow-gba-eu` |
| Dracula X | `DracuraXXSfc\JAPAN` | `dracula-x-snes-jp` |
|  | `DracuraXXSfc\USA` | `dracula-x-snes-us` |
|  | `DracuraXXSfc\EUROPE` | `dracula-x-snes-eu` |

**Castlevania Dominus Collection**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Dawn of Sorrow | `DRA01DS` | `dawn-of-sorrow-ds` |
| Portrait of Ruin | `DRA02DS` | `portrait-of-ruin-ds` |
| Order of Ecclesia | `DRA03DS` | `order-of-ecclesia-ds` |
| Haunted Castle (arcade, all regions) | `DraculaAc` | `haunted-castle-arcade` |

**Contra Anniversary Collection**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Contra (NES) | `ContraFcJAPAN` | `contra-nes-jp` |
|  | `ContraFcUSA` | `contra-nes-us` |
| Super Contra / Super C / Probotector II | `SuperContraFc\JAPAN` | `super-contra-nes-jp` |
|  | `SuperContraFc\USA` | `super-c-nes-us` |
|  | `SuperContraFc\EUROPE` | `probotector-ii-nes-eu` |
| Contra / Operation C / Probotector (GB) | `ContraGb\JAPAN` | `contra-gb-jp` |
|  | `ContraGb\USA` | `operation-c-gb-us` |
|  | `ContraGb\EUROPE` | `probotector-gb-eu` |
| Contra Spirits / Contra III / Super Probotector | `ContraSpiritsSfc\JAPAN` | `contra-spirits-snes-jp` |
|  | `ContraSpiritsSfc\USA` | `contra-iii-snes-us` |
|  | `ContraSpiritsSfc\EUROPE` | `super-probotector-snes-eu` |
| Contra: Hard Corps / Probotector | `ContraTheHardcoreMd\JAPAN` | `contra-hard-corps-md-jp` |
|  | `ContraTheHardcoreMd\USA` | `contra-hard-corps-md-us` |
|  | `ContraTheHardcoreMd\EUROPE` | `probotector-md-eu` |
| Probotector (60 Hz) | `ProbotectorMd\USA` | `probotector-md-60hz` |
| Contra / Gryzor (arcade) | `ContraAc\JAPAN` | `contra-arcade-jp` |
|  | `ContraAc\USA` | `contra-arcade-us` |
|  | `ContraAc\EUROPE` | `gryzor-arcade-eu` |
| Super Contra (arcade) | `SuperContraAc\JAPAN` | `super-contra-arcade-jp` |
|  | `SuperContraAc\USA` | `super-contra-arcade-us` |

**Darius Cozmic Collection Arcade**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Darius | `Darius\ARCADE_OLD` | `darius-arcade-old` |
|  | `Darius\ARCADE_NEW` | `darius-arcade-new` |
|  | `Darius\ARCADE_EX` | `darius-arcade-extra` |
| Darius II | `Darius2\ARCADE2V1` | `darius-ii-arcade-v1` |
|  | `Darius2\ARCADE2V2` | `darius-ii-arcade-v2` |
|  | `Darius2\ARCADE2V2INV` | `darius-ii-arcade-invincible` |
| Sagaia | `Darius2OverSea\ARCADE2_UEV1` | `sagaia-arcade-v1` |
|  | `Darius2OverSea\ARCADE2_UEV2` | `sagaia-arcade-v2` |
| Darius Gaiden | `DariusGaiden\F3` | `darius-gaiden-arcade` |

**G-Darius HD**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| G-Darius (arcade) | `GDarius\ARCADE` | `g-darius-arcade` |
|  | `GDarius\ARCADEV2` | `g-darius-arcade-v2` |
|  | `GDarius\EXHIBITION` | `g-darius-arcade-exhibition` |
| G-Darius (PlayStation; boot RAM and disc share one folder) | `GDarius\CONSUMER` | `g-darius-psx-jp-memory` (backend `psx-memory`), `g-darius-psx-jp` (backend `psx-disc`) |

**GRADIUS ORIGINS**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Gradius | `Gradius\ARCADE` | `gradius-arcade-jp` |
|  | `Gradius\ARCADEBB` | `gradius-arcade-bubble` |
|  | `Gradius\ARCADEUS` | `gradius-arcade-us` |
|  | `Gradius\ARCADEUS2` | `gradius-arcade-us2` |
|  | `Gradius\ARCADEEU` | `gradius-arcade-eu` |
| Gradius II | `Gradius2\ARCADE` | `gradius-ii-arcade-jp` |
|  | `Gradius2\ARCADEOLD` | `gradius-ii-arcade-old` |
|  | `Gradius2\ARCADEOLDER` | `gradius-ii-arcade-older` |
|  | `Gradius2\ARCADEVV` | `gradius-ii-arcade-vulcan` |
| Gradius III | `Gradius3\ARCADEOLD` | `gradius-iii-arcade-old` |
|  | `Gradius3\ARCADENEW` | `gradius-iii-arcade-new` |
|  | `Gradius3\ARCADEASIA` | `gradius-iii-arcade-asia` |
|  | `Gradius3\ARCADEAMS` | `gradius-iii-arcade-ams` |
| Salamander / Life Force | `Salamander\ARCADE` | `salamander-arcade-jp` |
|  | `Salamander\ARCADELFU` | `lifeforce-arcade-us` |
|  | `LifeForce\ARCADELFJ` | `lifeforce-arcade-jp` |
| Salamander (SalaForce) | `SalaForce\SALAFORCE` | `salaforce-arcade` |
| Salamander II | `Salamander2\ARCADE` | `salamander-ii-arcade` |
|  | `Salamander2\ARCADECNV` | `salamander-ii-arcade-converted` |
| VS Gradius | `VsGradius\ARCADEVS` | `vs-gradius-nes-us` |

**NAMCO MUSEUM ARCHIVES Vol 1**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Galaxian | `Namcot\GAME000` | `galaxian-nes-jp` |
| Pac-Man | `Namcot\GAME001` | `pac-man-nes-jp` |
| Xevious | `Namcot\GAME002` | `xevious-nes-jp` |
| Mappy | `Namcot\GAME003` | `mappy-nes-jp` |
| Dig Dug | `Namcot\GAME004` | `dig-dug-nes-jp` |
| The Tower of Druaga | `Namcot\GAME005` | `tower-of-druaga-nes-jp` |
| Sky Kid | `Namcot\GAME006` | `sky-kid-nes-jp` |
| Dragon Buster | `Namcot\GAME007` | `dragon-buster-nes-jp` |
| Dragon Spirit | `Namcot\GAME008` | `dragon-spirit-nes-us` |
| Splatterhouse: Wanpaku Graffiti | `Namcot\GAME009` | `splatterhouse-wanpaku-graffiti-nes-jp` |
| Pac-Man Championship Edition | `Namcot\GAME010` | `pac-man-championship-edition-nes` |

**NAMCO MUSEUM ARCHIVES Vol 2**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Galaga | `Namcot\GAME000` | `galaga-nes-jp` |
| Battle City | `Namcot\GAME001` | `battle-city-nes-jp` |
| Pac-Land | `Namcot\GAME002` | `pac-land-nes-jp` |
| Dig Dug II | `Namcot\GAME003` | `dig-dug-ii-nes-jp` |
| Super Xevious | `Namcot\GAME004` | `super-xevious-nes-jp` |
| Mappy-Land | `Namcot\GAME005` | `mappy-land-nes-jp` |
| Legacy of the Wizard | `Namcot\GAME006` | `legacy-of-the-wizard-nes-us` |
| Rolling Thunder | `Namcot\GAME007` | `rolling-thunder-nes-jp` |
| Dragon Buster II | `Namcot\GAME008` | `dragon-buster-ii-nes-jp` |
| Mendel Palace | `Namcot\GAME009` | `mendel-palace-nes-us` |
| Gaplus | `Namcot\GAME010` | `gaplus-nes` |

**Operation Night Strikers**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| Night Striker (arcade) | `NightStriker\NIGHTSTRJ` | `night-striker-arcade-jp` |
|  | `NightStriker\NIGHTSTRU` | `night-striker-arcade-us` |
|  | `NightStriker\NIGHTSTRW` | `night-striker-arcade-world` |
|  | `NightStriker\NIGHTSTRE` | `night-striker-arcade-eu` |
| Night Striker (Mega-CD) | `NightStrikerMCD\NORMAL` | `night-striker-megacd-pad` |
|  | `NightStrikerMCD\ANALOG` | `night-striker-megacd-analog` |
| Space Gun (arcade) | `SpaceGun\ARCADE` | `space-gun-arcade-jp` |
|  | `SpaceGun\ARCADEUS` | `space-gun-arcade-us` |
|  | `SpaceGun\ARCADEEASY` | `space-gun-arcade-easy-jp` |
|  | `SpaceGun\ARCADEUSEASY` | `space-gun-arcade-easy-us` |
| Space Gun (Master System) | `SpaceGunSMS\NORMAL` | `space-gun-sms-pad` |
|  | `SpaceGunSMS\ANALOG` | `space-gun-sms-analog` |
| Operation Wolf (arcade) | `OpWolf\ARCADEJ` | `operation-wolf-arcade-jp` |
|  | `OpWolf\ARCADEU` | `operation-wolf-arcade-us` |
|  | `OpWolf\ARCADEEASY` | `operation-wolf-arcade-easy-jp` |
|  | `OpWolf\ARCADEEASYU` | `operation-wolf-arcade-easy-us` |
| Operation Wolf (Master System) | `OpWolfSMS\NORMAL` | `operation-wolf-sms-pad` |
|  | `OpWolfSMS\ANALOG` | `operation-wolf-sms-analog` |
| Operation Wolf (NES; JP and US share one folder) | `OpWolfFC` | `operation-wolf-nes-jp`, `operation-wolf-nes-us` |
| Operation Thunderbolt (arcade) | `OpThunder\ARCADE` | `operation-thunderbolt-arcade-jp` |
|  | `OpThunder\ARCADEU` | `operation-thunderbolt-arcade-us` |
|  | `OpThunder\ARCADEC` | `operation-thunderbolt-arcade-custom-jp` |
|  | `OpThunder\ARCADECU` | `operation-thunderbolt-arcade-custom-us` |
|  | `OpThunder\ARCADEEASY` | `operation-thunderbolt-arcade-easy-jp` |
|  | `OpThunder\ARCADEEASYU` | `operation-thunderbolt-arcade-easy-us` |
| Operation Thunderbolt (SNES) | `OpThunderSFC` | `operation-thunderbolt-snes` |

**Ray'z Arcade Chronology**

| Game | Folder below `mods\` | Game ID |
|---|---|---|
| RayForce | `RayForce\ARCADERF` | `rayforce-arcade` |
| RayStorm (original and arrange) | `RayStorm` | `raystorm-arcade` |
| RayCrisis (original and arrange) | `RayCrisis` | `raycrisis-arcade` |

The folder you put the package in decides which game it applies to. Subfolders
inside a package are not scanned for more packages. Restart the game after
adding, removing or changing a package.

You don't need a game ID in most packages: the folder already says which game
the package is for. The IDs follow `<title>-<console>[-variant][-region]` and
appear in errors, so a package installed in the wrong folder is easy to spot.

Two folders hold more than one game, because the collection treats them as one
title:

- `GDarius\CONSUMER` holds boot RAM and disc packages. Set `target.backend` to
  `psx-memory` or `psx-disc`.
- `OpWolfFC` holds the Japanese and American releases. Set `target.game` to
  `operation-wolf-nes-jp` or `operation-wolf-nes-us`.

Mods for every game in the collection go in `mods\ALL`, which is also created
when the game starts. It holds [scripts](#scripts) and [assets](#assets), but
not patches, which always target one game: a package there with patches is
logged and its patches are ignored.

## The smallest package

```json
{
  "version": 1,
  "patches": ["translation.ips"]
}
```

That's a complete package: `translation.ips` sits beside `ketchup.json`, the
package ID comes from the folder name, and the game and backend come from the
folder it's installed in.

A friendlier version with a name and author:

```json
{
  "version": 1,
  "name": "Fan Translation",
  "author": "Someone",
  "mod_version": "1.2",
  "description": "Translates all menus and dialogue.",
  "patches": ["translation.ips"]
}
```

The log shows `[Ketchup] Mod package: Fan Translation 1.2 by Someone.` when the
package loads.

## Patches without a ketchup.json

For cartridge games (NES, Game Boy, SNES and so on) and the Night Strikers
Mega-CD data track, `ketchup.json` is optional. MGSM2Fix also loads:

- a folder of patch files, e.g. `mods\MetalGearBonus\MetalGear_nes\MetalGearDX\MetalGearDX.ips`,
  which works like a package with a `"patches"` list of every patch file in it;
- patch files placed directly in the game's folder, e.g.
  `mods\MetalGearBonus\MetalGear_nes\MetalGearDX.ips`, as MGS1 PPF mods are.

Patch files are recognised by their extension (`.ppf`, `.ips`, `.ips32`, `.bps`,
`.xdelta`, `.xdelta3` or `.vcdiff`); other files are ignored. Several patches in
one place apply in file-name order. Add a `ketchup.json` when you need a name,
an author, a dependency, a pinned `sha256`, or one of the two shared folders
above. MGS1 discs, DS games and arcade games still need one, apart from MGS1's
own loose PPF and xdelta mods.

## Fields

Only `version` is required.

| Field | Default | Meaning |
|---|---|---|
| `version` | required | Always `1` |
| `id` | folder name, lowercased | Used by `requires`. 1–80 lowercase letters, digits, `.`, `_` or `-` |
| `name` | the ID | Display name shown in the log (up to 80 bytes) |
| `author` | none | Shown in the log (up to 80 bytes) |
| `description` | none | Free text for people reading the file (up to 4096 bytes) |
| `mod_version` | none | Your package's version, shown in the log (up to 80 bytes) |
| `enabled` | `true` | Set to `false` to switch the package off without deleting it |
| `requires` | `[]` | IDs of packages that must also be enabled and are applied first |
| `target` | from the folder | Restricts which game/version the package accepts; see below |
| `patches` | `[]` | Binary patches applied to the whole game image or ROM |
| `resources` | `[]` | Individual asset replacements (MGS1 textures/models/binaries, DS files); MGS1 can also add or remove stage archive members |
| `files` | none | MGS1 only: patches for individual files on the disc |
| `scripts` | none | Squirrel scripts run inside the collection; see [Scripts](#scripts) |
| `script_api` | `1` | The script API version `scripts` are written for |
| `assets` | none | A folder of archive asset replacements; see [Assets](#assets) |

A package must do something: at least one of `patches`, `resources`,
`files`, `scripts` or `assets` must have an entry.

Unknown fields are rejected, so a typo such as `"patchs"` is reported rather
than silently ignored.

## Patch entries

Each patch can be just a file name; the format comes from its extension:

| Extension | Format |
|---|---|
| `.ips` | IPS |
| `.ips32` | IPS32 |
| `.bps` | BPS |
| `.ppf` | PPF3 |
| `.xdelta`, `.xdelta3`, `.vcdiff` | xdelta3/VCDIFF |

Use the long form to choose a format for another extension, or to lock the
patch to one exact file:

```json
"patches": [
  "main.bps",
  { "file": "extra.dat", "format": "ips" },
  { "file": "fix.ips", "sha256": "<64 hex digits>" }
]
```

With `sha256`, a damaged or replaced patch file is refused. On PowerShell,
`(Get-FileHash .\fix.ips -Algorithm SHA256).Hash.ToLowerInvariant()` prints it.

Patches in one package apply in order. If two packages write different values
to the same byte, the game refuses to load either rather than guess.

## Target

Every field in `target` is optional. Leave it out entirely unless you want to
restrict where your package can be used.

| Field | Meaning |
|---|---|
| `backend` | The kind of game data, e.g. `psx-disc`, `gb-rom`, `nes-rom`, `ds-files`, `arcade-roms` |
| `game` | The game ID from [the folder table](#where-packages-go), e.g. `mgs1-psx-integral-disc1` |
| `source_sha256` | The original game data the package was made for |
| `baseline_sha256` | The game data after official patches and other non-package changes |

If you set `source_sha256` and a player has a different release, they get a
clear error instead of a broken game. When a value doesn't match, the error
shows the value it found, so you can copy it from the log.

### MGS1 packages need a baseline

For MGS1 discs, what your package is applied on top of depends on the player's
settings (official patches, built-in fixes and loose PPF files). MGS1 packages
therefore need `target.baseline_sha256`. Leave it out at first; the log then
shows the current value:

```text
my-mod: this game requires target.baseline_sha256; the current baseline is 3050a2...
```

Copy it into the manifest:

```json
{
  "version": 1,
  "target": { "baseline_sha256": "3050a2..." },
  "resources": [ ... ]
}
```

Make that measurement with your own packages disabled.

## Scripts

With `Scripts = true` under `[Ketchup]` (off by default), a package can run
Squirrel scripts in the collection's own script engine, in every collection
except MGS 4's MGS 1 flashback. Scripts are plain `.nut` source files; MGSM2Fix
compiles them itself, so no external compiler is needed. Scripts are not
sandboxed: they can do anything the collection's own scripts can. When
`Scripts` is off and script mods are installed, the log says how many were
found.

```json
{
  "version": 1,
  "name": "My Script Mod",
  "script_api": 1,
  "scripts": ["main.nut", { "file": "lib/util.nut", "sha256": "…" }]
}
```

Scripts run in the order listed, after the scripts of any packages named in
`requires`. There are two places for them:

- `mods\ALL\<mod>\ketchup.json`: loaded when the collection starts and kept
  until it closes.
- A game's own mod folder (the same folders as other packages): loaded when
  that game starts and unloaded when you return to the menu. A package there
  may carry both patches and scripts.

A package with only scripts doesn't change the game image, so it does not
invalidate the patch cache.

### The M2Fix table

Scripts share the game's root table, so give your own globals a distinctive
prefix. The collections use Squirrel 2.2, where a nested function cannot see
the enclosing function's locals: use globals, or pass them in with
`function(x) : (name) { … }`. MGSM2Fix adds one global, `M2Fix`:

| Member | Meaning |
|---|---|
| `M2Fix.version`, `M2Fix.api` | MGSM2Fix's version string and script API number |
| `M2Fix.log(x)`, `.warn(x)`, `.error(x)` | Write to the MGSM2Fix log, tagged with your mod's name |
| `M2Fix.on(event, function)` | Run `function` on an event (below) |
| `M2Fix.wrap("name", function)` | Wrap a game function; see below |
| `M2Fix.replace("name", function)` | Replace a game function; see below |
| `M2Fix.game()` | `{ title, id, version, disc }` for the game being played; `title` is its mod-folder name, and `title`/`version` are `null` in the menus |
| `M2Fix.mod()` | `{ id, name, folder }` for the calling mod; `folder` is relative to `mods\` |
| `M2Fix.read8/16/32(address)` | Read the emulated machine's RAM while a game runs |
| `M2Fix.write8/16/32(address, value)` | Write the emulated machine's RAM while a game runs |
| `M2Fix.readText("file")`, `M2Fix.readJson("file")` | Read a file from your package's folder (up to 16 MiB) |

Events:

| Event | Arguments | When |
|---|---|---|
| `"start"` | the `M2Fix.game()` table | A game starts (after its mod scripts load) |
| `"end"` | none | A game ends, just before its mod scripts unload |
| `"update"` | none | Every frame of the collection's script loop |
| `"script"` | array of script names | The collection has loaded more of its own scripts |

Handlers may take fewer arguments than offered. Handlers run outside the
game's script threads, so they cannot call `wait()`.

### Wrapping and replacing functions

Names are a global function (`"play_title"`), a function in a table
(`"g_menu.open"`) or a class method (`"MenuScene.update"`), up to 8 parts.
Class methods are changed on the class, so every instance and every subclass
that does not override the method sees the change.

```squirrel
M2Fix.wrap("MenuScene.update", function(original, delta) {
    // `this` is the instance, as for the method itself.
    local result = original(delta);
    M2Fix.log("menu updated");
    return result;
});

M2Fix.replace("show_warning_screen", function() { });
```

- `wrap` passes the previous function as the first argument; call it to keep
  the game's behaviour. Several mods can wrap the same function; the last one
  loaded runs first.
- `replace` stops the previous function from running at all.
- Default parameters and `...` work: the wrapper takes the same arguments
  as the original.
- Wrappers and replacements run on the game's own script thread, so they and
  the original may call `wait()`, as many menu functions do.
- Functions loaded later, when the collection loads more scripts, are changed
  as soon as they appear; a name that never appears is not an error.
- Replacing a function that MGSM2Fix changes itself turns off that MGSM2Fix
  feature, and is logged as a warning.

### Example

[examples/pause-greeting](examples/pause-greeting) is a small script mod for
the MGS collections. Copy the folder to `mods\ALL\pause-greeting` and set
`Scripts = true`; the
first time you pause a game, a dialog greets you and names the game. It wraps
`MenuPauseMain.open`, reads its text from `message.json` and resets on the
`"start"` event.

### Errors and ranking modes

If a script fails to compile, or a script, wrapper or handler raises an error
that it doesn't catch, the error and its file and line are logged and that mod
is switched off: its handlers are removed and every function it changed goes
back to what it was. Other mods keep running.

In ranking (leaderboard) modes, a game's own mod scripts are not loaded, and
every wrapped or replaced function and every event handler is skipped, so runs
stay unmodified.

## Assets

With `AssetOverlays = true` under `[Ketchup]`, a package can bring its own
archive files, the same kinds as a plain asset folder in `mods\ALL` (see
[Archive asset overlays](Ketchup-collections.md#archive-asset-overlays)).
Name a folder in the package:

```json
{
  "version": 1,
  "name": "My Mod",
  "scripts": ["main.nut"],
  "assets": "assets"
}
```

```text
my-mod\ketchup.json
my-mod\main.nut
my-mod\assets\json\system\config\system_prof.psb.json
my-mod\assets\raw\my-mod\logo.png
```

Inside it, `json\` and `raw\` work exactly as in a plain asset folder: they
may replace the game's own files or, for `raw\`, add new ones. A script can
load a file it added by its path, for example `"my-mod/logo.png"`; give added
files a folder named after your mod so they can't collide with another mod's.

- In a game's own mod folder, the assets are used while that game runs,
  including ranking modes, and switched off when you return to the menu. They
  are read when the game starts, so edits take effect the next time you start
  it. Files the collection has already loaded by then, such as the title menu,
  can only be replaced from `mods\ALL`. A replaced file the collection keeps
  loaded may stay replaced after you leave the game.
- In `mods\ALL`, the assets are used for the whole session, like the plain
  asset folders there.

Two mods replacing the same file is an error. In a game's mod folder, the
error is logged and the game starts without that folder's assets; in
`mods\ALL`, the assets of the packages in `mods\ALL` are left out. A package with only
assets doesn't change the game image, so it does not invalidate the patch
cache.

[examples/pause-assets](examples/pause-assets) is a small MGS 1 game mod with
both kinds of asset. Copy the folder to a game's mod folder, such as
`mods\MGS1_US\pause-assets`, and set `AssetOverlays = true` and
`Scripts = true`. Its JSON asset replaces the pause menu's config with different text for its first
item (the MGS pause menu draws its items as images, so it doesn't change on
screen), and it adds a raw file, `pause-assets/message.psb`. The first time you pause, its script shows a dialog with text
from both.

## MGS 1 text

A translation of MGS 1 Integral or its VR-DISK can bring the extra font
support it needs in an `mgs1_text` section. Put the package in the version's
mod folder (`mods\INTEGRAL\INTEGRAL` or `mods\INTEGRAL\VR-DISK`), not a disc
folder, so it applies to every disc. It needs `[Ketchup] Enabled = true` and
the 64-bit game. Only one text mod can be enabled at a time.

```json
{
  "version": 1,
  "name": "My Translation (HD text)",
  "assets": "assets",
  "mgs1_text": {
    "text_track": "japanese",
    "resident_glyphs": { "first": 5461, "count": 800 },
    "hd_advances": [ { "glyph": 69, "from": 8, "to": 7 } ],
    "glyph_banks": [
      { "first_code": "0x9ff0", "count": 6, "hd": "text/select.hd.bin", "low": "text/select.low.bin" }
    ],
    "dynamic_codes": [
      {
        "code": "0x8186",
        "slot_bytes": 16,
        "labels": {
          "PS": ["0x9ff0", "0x9ff1"], "PS_SWAP": ["0x9ff0", "0x9ff1"], "NX": ["0x9ff5"],
          "XBOX": ["0x9ff4"], "STEAM": ["0x8053", "0x8054"], "PS5": ["0x9ff0", "0x9ff1"]
        }
      }
    ]
  }
}
```

Every part is optional. Numbers may be written as numbers or `"0x"` hex
strings.

- `text_track`: which of Integral's two text languages new games start with:
  `"english"` for a translation that replaces the English text, or
  `"japanese"` for one that replaces the Japanese text. It's held while the
  title screen sets up, and the in-game language option can still change it.
  Leave it out to keep the game's own choice. This is the only part that may
  also go in a disc folder's package (a disc translation can use it without
  the rest of the section); if you do, declare the same value on every disc.
- `resident_glyphs`: the game keeps a small table of commonly used glyphs in
  memory. With a larger font, the mod's resident glyphs `0..count-1` are drawn
  from font glyphs `first..first+count-1` instead. The mod must also replace
  `system/patch/fontall.bin` and `system/patch/kanji_4x.bin` with fonts that
  have those glyphs, usually through its `assets` folder (which needs
  `AssetOverlays = true`). If they don't fit, the error is logged and the game
  uses its own table.
- `hd_advances`: changes the HD text spacing of a single-byte glyph (`0..111`)
  from one width (`from`, `1..15`) to another (`to`).
- `glyph_banks`: extra glyphs for two-byte codes in `0x8100..0x9fff`, up to
  4096 in total. `hd` holds 576 bytes (48x48, 2bpp) per glyph and `low` 36
  bytes (12x12, 2bpp), both relative to the package folder.
- `dynamic_codes`: the button codes `0x8180..0x8192` normally show a button
  name that depends on the controller style. Each entry replaces one with a
  label for each style (`PS`, `PS_SWAP`, `NX`, `XBOX`, `STEAM`, `PS5`), as
  1 to `slot_bytes / 2` glyph codes. `slot_bytes` is the room the mod's text
  leaves for the label, including the code; the rest is padded. A label is
  only written over that padding or another style's label, never over other
  text.

The section applies while the game runs, including ranking modes, and is
switched off when you return to the menu.

## Errors

Errors name the file and the field, for example:

```text
mods\MGBC2_GhostBabel\GhostBabel_EU\MyMod\ketchup.json: patches[0] has an unknown field "formatt"
```

A package that names a game in its `target` and is put in another game's
folder is reported with both:

```text
my-mod is for castlevania-nes-us, but this folder (AkumajouDraculaFc\JAPAN) is for castlevania-nes-jp
```

A broken package stops all packages from loading, so the game never runs with
only part of a mod set applied.

## More detail

- [Ketchup for MGS 1](Ketchup-MGS1.md): resources, files and the offline tools
- [Ketchup collection notes](Ketchup-collections.md): what each collection
  supports, including Ghost Babel, BC1 NES and the DS games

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
| `resources` | `[]` | Individual asset replacements (MGS1 textures/models, DS files) |
| `files` | none | MGS1 only: patches for individual files on the disc |

A package must do something: at least one of `patches`, `resources` or
`files` must have an entry.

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

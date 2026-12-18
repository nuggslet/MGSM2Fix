# Metal Gear Solid Master Collection Fix (M2Fix)
[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/Z8Z7S6BTK)</br>
[![MGSM2Fix](https://github.com/nuggslet/MGSM2Fix/actions/workflows/ci.yml/badge.svg)](https://github.com/nuggslet/MGSM2Fix/actions/workflows/ci.yml)[![Github All Releases](https://img.shields.io/github/downloads/nuggslet/MGSM2Fix/total.svg)](https://github.com/nuggslet/MGSM2Fix/releases)

This is a fix that adds custom resolutions, mod support and more to Metal Gear Solid in the Master Collection, and many more M2ENGAGE titles.<br />

## Games Supported
- [Metal Gear Solid](https://store.steampowered.com/app/2131630/METAL_GEAR_SOLID__Master_Collection_Version/)
- [Metal Gear / Snake's Revenge (Vol.1 Bonus Content)](https://store.steampowered.com/app/2306740/METAL_GEAR_SOLID_MASTER_COLLECTION_Vol1_BONUS_CONTENT/)
- [Metal Gear Solid 4 (Metal Gear Solid flashback)](https://store.steampowered.com/app/2492670/METAL_GEAR_SOLID_4_Guns_of_the_Patriots__Master_Collection_Version/)
- [Metal Gear Solid: Ghost Babel (Vol.2 Bonus Content)](https://store.steampowered.com/app/3036720/METAL_GEAR_SOLID_MASTER_COLLECTION_Vol2_BONUS_CONTENT/)
- [Contra Anniversary Collection](https://store.steampowered.com/app/1018020/Contra_Anniversary_Collection/)
- Castlevania Anniversary Collection: [Steam](https://store.steampowered.com/app/1018010/Castlevania_Anniversary_Collection/) / [Epic Games](https://store.epicgames.com/p/castlevania-anniversary-collection-a61f94)
- [Castlevania Advance Collection](https://store.steampowered.com/app/1552550/Castlevania_Advance_Collection/)
- [Castlevania Dominus Collection](https://store.steampowered.com/app/2369900/Castlevania_Dominus_Collection/)
- [Ray’z Arcade Chronology](https://store.steampowered.com/app/2478020/Rayz_Arcade_Chronology/)
- [Darius Cozmic Collection Arcade](https://store.steampowered.com/app/1638330/Darius_Cozmic_Collection_Arcade/)
- [G-Darius HD](https://store.steampowered.com/app/1640160/GDarius_HD/)
- [Gradius Origins](https://store.steampowered.com/app/2897590/GRADIUS_ORIGINS/)
- [Operation Night Strikers](https://store.steampowered.com/app/3099790/Operation_Night_Strikers/)
- Namco Museum Archives: [(Vol. 1)](https://store.steampowered.com/app/1250250/NAMCO_MUSEUM_ARCHIVES_Vol_1/) / [(Vol. 2)](https://store.steampowered.com/app/1254620/NAMCO_MUSEUM_ARCHIVES_Vol_2/)

See [MGSHDFix](https://github.com/ShizCalev/MGSHDFix) for games in the MGS Master Collection (Vol. 1).

See [MGSPatriotFix](https://github.com/ShizCalev/MGSPatriotFix) for games in the MGS Master Collection (Vol. 2).

## Bugfixes
- Fixes audio distortion in Castlevania Anniversary Collection & Contra Anniversary Collection on stereo audio devices/headphones.
- Fixes G-Darius HD launching partially offscreen in mixed resolution multi-monitor environments.
- Fixes MGS 1 movies (e.g. Liquid's, Naomi's and the credits) showing a black screen at high resolutions.
- Fixes Alt-F4 sometimes leaving the game stuck running in the background & needing to use task manager to actually exit.

## Shared Features
- Borderless/windowed mode.
- CRT gamma correction.
- Corrects the monitor going to sleep during long periods with no input (e.g. during cutscenes).
- Skip intro logos / legal notices.
- Modding / romhack loading support (via Ketchup - see below).
- Debug features

## MGS1 Specific Features
- Widescreen support, drawn at full detail across the screen, including a widescreen HUD fix.
- Supersampling: smooths high resolution modes down to fit your screen for cleaner edges.
- 60 FPS rendering.
- PAL versions at 60 Hz.
- First-person gameplay.
- Freecam.
- Original PlayStation dithering, with an adjustable pattern size for high resolutions (also in MGS 4's flashback).
- Original PlayStation reverb, fixing sounds such as the chaff grenade (also in MGS 4's flashback).
- Restores original PlayStation content changed by the Master Collection (Johnny's mosaic and underpants, ghosts and medicine).
- Fixes thin textured lines (e.g. on the briefing screen) and the USA brightness help text.
- Control over Master Collection game patches and high-resolution textures.
- English text for MGS Integral (see below).
- Cheats for unlocking VR missions, extras and title screen bonuses, and for giving items and weapons.
- Developer Stage Select
- Fixes analog input range / deadzone
- Launcher skip (boots last launched game version)

## Installation
- Grab the latest release of MGSM2Fix from [here](https://github.com/nuggslet/MGSM2Fix/releases) - or the preview release if you're feeling adventurous.
- Extract the contents of the release into the game folder.<br />(e.g. "**steamapps\common\MGS1**" or "**steamapps\common\METAL GEAR SOLID 4\MGS1**" for Steam games).
- If you're updating from 4.0.5 or earlier, delete **dinput8.dll** from the game folder.

### Steam Deck/Linux additional instructions
- Open up the Steam game properties and put `WINEDLLOVERRIDES="d3d11=n,b;winmm=n,b" %command%` in the launch options.
- If you're updating from MGSM2Fix 4.0.5 or earlier, delete **dinput8.dll** from the game folder and remove `dinput8=n,b` from your launch options. That override isn't needed any more, and it could stop some controllers from working.

## Configuration
- See **MGSM2Fix.ini** to adjust settings for the fix.
- **MGSM2Fix.ini** is read once when the game starts, so restart the game after changing any setting.

## MGS 1 Settings
The settings below are in **MGSM2Fix.ini**. See [MGS 1 features in detail](docs/MGS1-features.md) for how they work.

### 60 FPS
Set `RenderFPS = 60` under `[Game]`. The game still runs at its original speed; camera and character movement are smoothed in between.
The HUD, movies and some effects stay at their original frame rate.
PAL versions also need `PAL60` (below).

### PAL 60 Hz
Set `PAL60 = true` under `[Game]` to run the PAL versions of the main game (UK, DE, FR, IT and ES) and PAL Special Missions at 60 Hz instead of 50 Hz.
Gameplay runs at about 30 FPS instead of 25 FPS. Cutscenes, movies and subtitles keep their original timing, and memory card saves are unaffected.

### First-person
Set `FirstPerson = true` under `[Game]`, then double-tap the first-person button (**Triangle** by default) to enter or leave first-person mode.
Forward/back moves Snake and left/right turns him; hold the first-person button to aim.
It works in the main game of every version, including Integral, but not the VR missions.

### Freecam
Set `Enabled = true` under `[Freecam]`, then press **F9** (or click both sticks, **L3 + R3**) in game to toggle the camera.
Hold the **left mouse** button to aim, use **WASD** to move, **Q/E** to move down/up, and hold **Shift** to move faster.
On a controller, the **right stick** aims, **R2/L2** move forward/back, **Square/Circle** move left/right, **R1/L1** move up/down, hold **Cross** to move faster, and **Triangle** returns to the game's camera.
The game keeps running while the freecam is on. Those keys and buttons don't reach the game; arrow keys, the left stick, the d-pad and Start still control the game.

### Official patches and textures
`[Official Patches]` and `[Official Textures]` turn groups of the Master Collection's own patches and high-resolution textures on or off.
Changing the in-game controller icon setting applies the matching patches and textures straight away.
See [MGS 1 official patches](docs/MGS1-official-patches.md) for what each group contains.

## Modding (Ketchup)
'Ketchup' is a mod loader for MGS 1 and the other games in the supported collections.

### MGS 1 PPF mods
It supports PPF3 format mods to each ISO under the following folders in the "**steamapps\common\MGS1**" directory:
```
  mods\INTEGRAL\INTEGRAL\0\
  mods\INTEGRAL\INTEGRAL\1\
  mods\INTEGRAL\VR-DISK\
  mods\VR-DISK_US\
  mods\VR-DISK_EU\
  mods\MGS1_JP\0\
  mods\MGS1_JP\1\
  mods\MGS1_US\0\
  mods\MGS1_US\1\
  mods\MGS1_UK\0\
  mods\MGS1_UK\1\
  mods\MGS1_DE\0\
  mods\MGS1_DE\1\
  mods\MGS1_FR\0\
  mods\MGS1_FR\1\
  mods\MGS1_IT\0\
  mods\MGS1_IT\1\
  mods\MGS1_ES\0\
  mods\MGS1_ES\1\
```
Where `0` and `1` refer to disk 1 and disk 2 respectively.

See [makeppf](https://github.com/meunierd/ppf) for creating PPF3 patches/mods. PPF3 mods derived from original PSX CD releases should work correctly with Master Collection.

With `Enabled = true` under `[Ketchup]`, a whole-disc `.xdelta` mod can also be placed in these folders, on its own or together with PPF3 mods.

If your mods conflict with the built-in Master Collection patches, it may be useful to turn off the matching group under `[Official Patches]`, or as a last resort to enable the `DisableRAM` and `DisableCDROM` settings in **MGSM2Fix.ini**.

Translation mods that change the game's font or character encoding may also need `DisableFont = true`.

See [Ketchup for MGS 1 in detail](docs/Ketchup-MGS1.md) for how these mods are loaded.

### Mod packages
With `Enabled = true` under `[Ketchup]`, mod packages can be loaded for MGS 1 and the games in the other supported collections (except MGS 4's MGS 1 flashback).
A package is a folder containing a `ketchup.json` file and its patches (PPF3, IPS, IPS32, BPS or xdelta), placed in the game's folder under `mods\`, e.g.:
```
  mods\AkumajouDraculaFc\USA\MyMod\ketchup.json
```
The game folders use each collection's own internal names, and are created when the game starts.
For cartridge games (NES, Game Boy, SNES and so on), a `ketchup.json` is optional: patch files on their own, either in a mod folder or directly in the game's folder, are applied in file-name order, e.g.:
```
  mods\MetalGearBonus\MetalGear_nes\MetalGearDX.ips
```
See [Making Ketchup mod packages](docs/Ketchup-packages.md) for the folder of each game and how to write `ketchup.json`,
and the [Ketchup collection notes](docs/Ketchup-collections.md) for what each collection supports.

Arcade mods that change program code run on a generic CPU core and may be slower.

### Script mods
Packages can also list Squirrel scripts (`.nut`) in `ketchup.json`, which run in every collection (except MGS 4's MGS 1 flashback) and can wrap or replace the collection's own script functions through an `M2Fix` table.
Put script mods for every game in `mods\ALL\<mod name>\` (created when the game starts), or in a game's folder to run only while that game is played.
Script mods are off by default: set `Scripts = true` under `[Ketchup]` to run them. A script can do anything the collection's own scripts can, so only install script mods you trust.
Script mods are skipped in ranking modes.
See [Scripts](docs/Ketchup-packages.md#scripts) for the details.

### Asset overlays
With `AssetOverlays = true` under `[Ketchup]`, replacement game assets can be loaded from `mods\ALL\<mod name>\json\` or `mods\ALL\<mod name>\raw\`.
A mod with a `ketchup.json` can also bring its own assets: in `mods\ALL` they apply to every game, and in a game's folder only while that game is played (for example, files for its scripts to load); see [Assets](docs/Ketchup-packages.md#assets).
See [archive asset overlays](docs/Ketchup-collections.md#archive-asset-overlays) for the details.

## Integral English text
MGSM2Fix includes a port of MGS1 (USA)'s English text into **MGS Integral** (the
Japanese-only version bundled as MGS1's Integral DLC). Nothing is translated —
every string is copied verbatim from the USA disc, and Integral-only material
with no English counterpart stays Japanese.

It ships as Ketchup mod packages, built from your own game data rather than
distributed here - the tooling and instructions are in the source repository,
under [`tools/integral-english/`](tools/integral-english/README.md).
With the packages in the `mods` folder and `[Ketchup] Enabled = true`, the
translation is on and new games start with English text; the in-game language
option can still change it. `GrenadeDelayFix` in **MGSM2Fix.ini** corrects the
VR grenade decal.

### Patched PlayStation disc images
The same port can also produce an English Integral disc image for real
hardware or other emulators, built from either a 1:1 (Redump.org) dump of the
original discs or the disc data inside your Master Collection installation —
no Master Collection or MGSM2Fix needed to play the result. That tooling ships
with the source rather than with releases: download the source and read
[`tools/integral-english/PACKAGE-README-raw.txt`](tools/integral-english/PACKAGE-README-raw.txt).

## Building
See [Building](docs/Building.md).

## Known Issues
Please report any issues you see on [GitHub](https://github.com/nuggslet/MGSM2Fix/issues).
This list will contain bugs which may or may not be fixed.

## Screenshots

| ![MGS 1](https://github.com/user-attachments/assets/e8c0f73b-24df-4264-a86a-0f20a87e3dd8) <br /> ![MGS 1](https://github.com/user-attachments/assets/65d14662-95f4-49e4-9aad-2f2cdeaaaa06) |
|:--:|
| Metal Gear Solid |

## Credits
Many thanks to [@Lyall](https://github.com/Lyall) and co. for MGSHDFix, from which this project derives its general structure; <br />
[@ShizCalev/Afevis](https://github.com/shizcalev), [@TideGear](https://github.com/TideGear), [@Bud11](https://github.com/bud11) and [@orzcode](https://github.com/orzcode) for contributing fixes and being generally helpful; <br />
Countless people in the MGN Discord for testing and encouraging the project along; <br />
[Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) for ASI loading; <br />
[inipp](https://github.com/mcmtroffaes/inipp) for **MGSM2Fix.ini** reading; <br />
[spdlog](https://github.com/gabime/spdlog) for logging; <br />
[safetyhook](https://github.com/cursey/safetyhook) for hooking; <br />
[Squirrel](http://squirrel-lang.org/) for at least two virtual machines this project tinkers with; <br />
[Sqrat](https://scrat.sourceforge.net/index.html) for Squirrel bindings in C++; <br />
[FunctionTraits](https://github.com/HexadigmSystems/FunctionTraits) for improving the safetyhook calling convention experience; <br />
[xdelta3](https://github.com/jmacd/xdelta), [XZ Utils](https://github.com/tukaani-project/xz) and [zlib](https://github.com/madler/zlib) for Ketchup patch decoding; <br />
[webmdshow](https://github.com/webmproject/webmdshow) for VP9 video decoding. <br />
Gamma correction ported from MGSHDFix & based off [SweetFX Shader Suite by CeeJay.dk](https://github.com/CeeJayDK/SweetFX). <br />

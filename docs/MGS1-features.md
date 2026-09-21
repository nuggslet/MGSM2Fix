# MGS 1 features in detail

How the MGS 1 options in **MGSM2Fix.ini** work and what they change.
The [README](../README.md#mgs-1-settings) covers how to turn them on.

## Widescreen HUD

With `[Internal Resolution] Widescreen = true`, also set
`[Internal Resolution] WidescreenHUD = true` and restart to fix the stretched
radar, LIFE bars and item/weapon panels in standalone MGS 1. It also draws
the HUD at 4x density, so it looks sharper. Both
options are off by default, and the in-game display setting must be
Fullscreen.

`[Tracing] HUDCapture = true` lets F11 save a one-off HUD capture
(`MGSM2Fix-hud.json`) for bug reports; leave it off for normal play. See the
[widescreen HUD developer notes](dev/MGS1-HUD.md) for implementation details.

## 60 FPS rendering

For standalone MGS1, set `[Game] RenderFPS = 60` and restart to enable
camera/model interpolation. The default is `30` (original
rendering); other explicit rates are rejected. It works in the main game and
VR missions. PAL versions also require `[Game] PAL60 = true`.

The game itself still runs at its original speed (normally 30 updates per
second). Only the camera and 3D world are smoothed, by blending between the
game's own frames; nothing is predicted and game timing, input, audio and
movies are unchanged. Displayed motion trails the game by about two to three
frames (roughly 50 ms) so there is always a known next frame to blend towards.

The HUD, menus, Codec screens, movies and some special effects keep their
original frame rate. Camera cuts and scene changes restart the
smoothing, so the first frame after a cut is shown as normal. If 60 FPS
cannot start, the log says why and the game renders at 30 FPS.

For bug reports, `[Tracing] RenderCapture = true` lets F10 save render and
timing captures beside the executable. Leave it off for normal play: it is
not needed for 60 FPS and can briefly stall rendering when saving. See the
[60 FPS developer notes](dev/MGS1-60fps.md) for how interpolation works and
what the captures contain.

## PAL 60 Hz

Set `[Game] PAL60 = true` and restart to run the PAL versions of the main game
(UK, DE, FR, IT and ES) and PAL Special Missions at 60 Hz instead of 50 Hz.
Gameplay runs at about **30 fps instead of 25**, not 60 fps; add
`RenderFPS = 60` for [60 FPS rendering](#60-fps-rendering). NTSC versions are
unchanged.

Cutscenes, movies and subtitles keep their original PAL timing, so cutscene
animation still updates about 25 times per second. Country, language and screen
geometry stay as they were, and memory card saves remain compatible. This
changes timing only; it is not a full NTSC conversion. If the game data isn't
what MGSM2Fix expects, the log says so rather than running with mismatched
timing.

Start the game fresh after changing this setting, and only load emulator save
states made with the same setting and MGSM2Fix version. See the
[PAL 60 Hz developer notes](dev/MGS1-PAL60.md) for how it works and how it is
tested.

## First-person

Set `[Game] FirstPerson = true` and restart. Double-tap the game's first-person
button (**Triangle** by default) to enter or leave first-person mode; the normal
hold-to-look still works. While it's on, forward/back moves Snake and left/right
turns him; hold the first-person button to aim with the game's usual controls.
Collision, weapons and auto-aim work as normal.

It works in the main game of every version, including Integral (whose own
first-person New Game mode is kept), but not in the VR missions. Crawling into a
vent or crawl space turns it off; double-tap again afterwards. Disc changes and
memory card saves are unaffected. If it can't be installed, the log says why and
the game runs normally.

Start the game fresh after changing this setting, and only load emulator save
states made with the same setting and MGSM2Fix version. See the
[first-person developer notes](dev/MGS1-first-person.md) for how it works and
how it is tested.

## Freecam

Set `[Freecam] Enabled = true` and restart. Press **F9** to toggle the camera,
hold **left mouse** in the game window to aim, use **WASD** to move and **Q/E**
to move down/up, and hold **Shift** to move four times faster. `Speed` (world
units per second) and `MouseSensitivity` (degrees per mouse pixel) adjust it.
It works in the main game and the VR missions.

The game keeps running. While freecam is on, WASD, Q/E, Shift and left mouse go
to the camera only; arrow keys and controllers still control the game. Turning
freecam off returns to the game's current camera. Freecam only moves the view:
it doesn't pause the game, turn off collision or load more of the level, so
areas the game hasn't loaded or is hiding stay hidden. Resetting the game turns
it off.

Turn freecam off before saving or loading an emulator state. See the
[freecam developer notes](dev/MGS1-freecam.md) for details.

## Sharper world geometry

Standalone MGS 1 extends the game's own PGXP setting to more of the world's
flat textured surfaces, such as the light panels on card-key doors, so they get
the same sub-pixel precision as the rest of the scene. There is no extra
setting, and it works with or without 60 FPS rendering. Screen-space effects
and special-purpose geometry are left unchanged. See the
[PGXP developer notes](dev/MGS1-PGXP.md) for details.

## Official patches and textures

`[Official Patches]` has seven switches, all on by default, for groups of the
Master Collection's own changes: controller icons and button names, the menu
font's button icons, storage and memory card text, disc-change prompts,
achievements, cutscene effects and bitmap font widths. Turn a group off to keep
the original PlayStation version of it. See
[MGS 1 official patches](MGS1-official-patches.md) for what each group
contains.

`[Official Textures]` does the same for Konami's high-resolution texture
replacements: `Text` (labels, captions, credits and story artwork),
`MenuArtwork` (title and main menu logos, backgrounds and character art) and
`ControllerPrompts` (controller-dependent start, torture and in-world prompts).

Changing the in-game controller icon setting switches the matching patches and
textures straight away, without a restart.

`[Patches] BrightnessText` fixes the help text on the Option -> SCREEN menu in
MGS1 (USA); see [brightness help text](MGS1-official-patches.md#brightness-help-text).

# MGS 1 official patches

The Master Collection applies its own patches to MGS 1 when the game starts:
controller icons and button names, "Storage" in place of "Memory Card",
disc-change prompts, achievement hooks and more. MGSM2Fix lets you turn groups
of them off. The [full patch catalogue](dev/MGS1-official-patch-catalogue.md)
lists every patch and how it was identified.

## Settings

The `[Official Patches]` section of **MGSM2Fix.ini** has seven settings, all
`true` by default. Set one to `false` to skip that group, then restart. They
apply whether or not Ketchup is enabled.

| Key | What it covers |
|---|---|
| `ControllerIcons` | Button icons and names in Codec calls, subtitles, item help and the Codec screen, plus controller-dependent title and torture-screen artwork |
| `StorageText` | "Storage" labels and memory card prompts |
| `DiscPromptText` | Disc-change prompt wording |
| `Achievements` | Photo and VR mission achievement hooks |
| `CutsceneEffects` | Explosion and smoke timing in cutscenes |
| `BitmapWidths` | Width fixes for the bitmap font's `e` and `p` |
| `ControllerFontIcons` | Menu and View button icons drawn into the bitmap font, separate from `ControllerIcons` |

Turn off `ControllerFontIcons` for font or translation mods that reuse those
font cells. `DisableRAM`, `DisableCDROM` and `DisableFont` still take priority;
with `DisableFont = true`, width-only font edits that would skew letters are
skipped even if `BitmapWidths = true`.

Some changes can't be switched off here, including the Master Collection's
controller, configuration and disc-change integration and its KEY CONFIG
changes.

If the game's patch table isn't the one MGSM2Fix expects (for example after a
game update), the patches apply as normal with a warning. If you have turned a
group off, MGSM2Fix reports an error instead of applying only part of what you
asked for.

## Brightness help text

`[Patches] BrightnessText` controls the help text on the Option -> SCREEN menu
in MGS1 (USA):

- **`fixed`** (default): the original help text, without the outdated
  instruction for the return button.
- **`original`**: the complete original PlayStation text.
- **`collection`**: the Master Collection's replacement, unchanged.

## Mods and official patches

Official patches are applied first, then MGSM2Fix's built-in fixes, then your
mods. With `[Ketchup] Enabled = true`, the log notes when a mod changes
something an official patch also changed. If a mod conflicts with an official
patch, turning off the matching group may help.

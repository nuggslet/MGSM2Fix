Integral English text - Master Collection build (collection variant)

Copy the mods folder into your MGS1 game folder. The generated inventory at
the end of this README lists the exact files. Replace the previous package as
a complete set, removing its files using its SHA256SUMS manifest first
(including any loose .ppf and .ppf.json files an older build put in
mods\INTEGRAL\VR-DISK). Retain unrelated mods and your settings. Do not mix
collection/raw variants or older experimental patches such as en_menu3.

This package requires MGSM2Fix 4.0.5 or later with Enabled = true in
[Ketchup]. It does not include MGSM2Fix itself. Each story disc folder and the
VR disc folder get an integral-english folder (a Ketchup mod package), and
installing them selects English text for new games; the in-game language
option can still change it. To turn the translation off, remove those folders.
Keep your established DisableRAM, DisableCDROM and DisableFont settings when
replacing another translation. The English patches do not themselves require
changing these settings.

Builds made with --format ppf put the English PPFs in the same folders
instead. Those don't select English text; choose it in the game's options.

This is the collection variant: four brightness-help lines, KEY CONFIG handed to
the collection's Control Settings panel, and no en_menu3 (the collection patches
the title screen's disc-swap block itself, and the two layouts do not mix). It is
not the raw-PSX variant. Do not apply this package to an original PlayStation
disc; that needs a build made with --variant raw.

The rebuilt save-load disc-change actor uses the generic MGSM2Fix handshake
instead of the collection's fixed-address accelerator hook. This requires the
matching current runtime, with either Ketchup backend. It does not suppress the
separate story-progression disc-change screen. Main-menu captions without a USA
counterpart are unchanged. Newly built assets still need gameplay acceptance
for opposite-disc save loading and normal story progression.

Historical gameplay coverage (NextSteps.md in the repository has the current list;
this is not a gameplay certification of each newly generated build):
every main-disc family has been seen on screen on disc 1 except the game's own
disc-swap prompts, which only the story's disc change can reach; the controller-
port subtitle in the Psycho Mantis room, which needs a second controller in port
2; and the four MISSION LOG location names that now read USA's spelling
(Tank Hangar, Medi room, Cmnder room, Cmnd room). Disc 2 is
byte-identical wherever the patches touch it but has not been played across
that change. On the VR disc the option screen, KEY CONFIG, mission windows, item
and weapon descriptions and the MOVIE captions have been seen; a mission RESULT
window, the save and load messages and the PHOTOGRAPHING memory-card messages
have not. Some Japanese is retained on purpose because USA provides no English
counterpart; no new translation has been made, and USA's spelling is kept.

Of the text this port covers - menus, screens and the executable's own strings
- nothing with a USA counterpart is still Japanese. This is not a complete
translation of the disc: several megabytes of Integral-exclusive developer
commentary and story narration (in RADIO.DAT, DEMO.DAT and VOX.DAT) have no
English source and remain in Japanese by design. Producing English for them
would be new translation, which this port does not do.


CREDITS

The option screen, Previous Operations and the MISSION LOG contain code
compiled from the MGS1 decompilation by FoxdieTeam:

    https://github.com/FoxdieTeam/mgs_reversing   (commit 7964de7)

That work is theirs and this port would not exist without it. The mod loader
and the fix this port targets are MGSM2Fix by nuggslet:

    https://github.com/nuggslet/MGSM2Fix

Every English string is copied verbatim from Konami's USA release. Nothing has
been translated, and no game data is redistributed with these patches.

Uninstall: remove this package's mods files listed in SHA256SUMS.txt, including
JSON companions. Leave unrelated mods and saves alone.
SHA256SUMS.txt and build-report.json identify the packaged build and validation.

OPTIONAL PATCH CONTROLS
[Patches] GrenadeDelayFix (default true) corrects the VR grenade decal from 5
to 4 seconds. The VR disc folder has two packages for it:
integral-vr-grenade-fix-english, used with this translation, and
integral-vr-grenade-fix, used for the Japanese text when the translation isn't
installed. MGSM2Fix picks the matching one. With GrenadeDelayFix = false the
decal reads 5 again; the English briefings keep USA's text, which says 4.
Restart after INI changes.
UnlockVRMissions, UnlockVRExtras, UnlockVRMovies and UnlockTitleBonuses default
false and gate separately installed test-aid PPFs. They are not in this package.

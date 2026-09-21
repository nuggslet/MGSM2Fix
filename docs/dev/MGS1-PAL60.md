# MGS1 PAL 60 Hz internals

Developer notes for `[Game] PAL60 = true`.
For the player-facing summary see [MGS 1 features](../MGS1-features.md#pal-60-hz).

The conversion removes the frontend's every-sixth-tick PAL skip and changes
the native RTC scanline interval and SPU frame size together, before guest
instructions are decoded. At 60 Hz the SPU produces 735 stereo sample frames
per update, retaining its 44.1 kHz rate. Overriding `rtc.framerate` and
`spu.framerate` alone leaves the frontend skip in place.

Country, language, ROM/disc selection and PAL screen geometry remain original.
An in-place guest play-clock correction counts five PAL time units per six
VBlanks, retaining the original 50-unit memory-card save format. Its fractional
phase comes from the game's existing tick counter, not additional host state
or a guest heap allocation. Verified-image, instruction and native timing
conflicts stop startup explicitly rather than starting with mismatched clocks.

Streamed cutscenes retain their original PAL audio and metadata timebase.
The guest stream clock converts VBlank-based intervals to 50 Hz before audio
starts and after it ends. The demo actor leaves future-dated picture packets
queued rather than consuming them at the faster gameplay update rate, releasing
the acquisition's in-use mark so they can be fetched again when due.
PAL cutscenes therefore retain approximately 25 fps content; repeats when
presenting that content at 30 fps are expected. This does not interpolate
animation.

FMV audio and video retain their original playback rates. Movie activation
corrects the dynamically loaded movie actor's subtitle clock from
`elapsed * 630 / 1280` to `elapsed * 630 / 1536`, keeping the original subtitle
timebase at 60 Hz rather than advancing captions 20% too fast. Only three
instruction immediates change. The lookup is restricted to the activating
actor's code neighborhood, not cached copies of other overlays; missing,
ambiguous or conflicting instructions stop movie activation explicitly.
This applies to both original and high-resolution FMV presentation. HD-only
credits started by the separate roll actor are left untouched.

This changes timing only; it is not a full conversion of the PAL
content. Boot the game fresh
after changing the setting; emulator states must be created and restored with
the same setting and MGSM2Fix version. Ordinary memory-card play-time units remain compatible.

## PAL Special Missions

PAL Special Missions (`SLES_021.36`) uses the same conversions with its own
code layout. Its play clock addresses the hour/second globals through a
different base register. Its stream actor keeps the actor in `s2` and the result
in `s1`, and every offset after the actor's first 0x40 bytes moves by four,
including the corrected stream code. Its stream tick has a shorter epilogue.
Record acquisition is fully interpreted here, with no native scanning accelerators.

Its single movie actor already counts 60 Hz units, scaling 50 Hz VBlanks by
6/5. The correction changes two shift instructions so the actor uses VBlanks
unscaled at 60 Hz, as the NTSC VR movie does. Activation writes movie flag 1
for stage `movie`; there is no HD-only credits movie.

Mission timers count game updates, as in the main game, so at 60 Hz they
follow NTSC timing. Only the real-time play clock keeps 50-unit PAL timing.

## Testing

From a Visual Studio developer prompt, run
`tests\run_pal60.cmd "<original-RAM-directory>" "<test-plans.json>"`.
The original RAM directory contains all eleven regional boot images.
The native timing/guest-clock execution regression additionally requires
Python's `unicorn` package and the original game executable:

```powershell
python tools\pal60\test_native.py --exe "<game-executable>" --ram-directory "<original-RAM-directory>" --plans "<test-plans.json>"
python tools\pal60\test_cutscene.py --exe "<game-executable>" --ram-directory "<original-RAM-directory>" --plans "<test-plans.json>"
python tools\pal60\test_fmv.py --exe "<game-executable>" --ram-directory "<original-RAM-directory>" --plans "<test-plans.json>"
```

The cutscene regression runs the original and corrected stream clock/actor
against deterministic burst-delivered picture data, using both MIPS emulation
and the executable's actual native R3000 interpreter. Record acquisition and
clearing execute the original guest routines, with their registered scanning
accelerators in the native run, not queue stubs. Tests check
startup before audio is ready, packet leases and ring wrap, buffer starvation,
frame deadlines, audio-clock transitions and actor cleanup.

The FMV regression also reads the original discs from the executable's game
directory (all five PAL region packs and PAL Special Missions must be
installed). It verifies all 45 original story movie-clock instances and the
Special Missions movie clock, executes original and corrected arithmetic
under both interpreters, checks 50/60-Hz timing parity and counter rollover,
and runs the actual native movie activation handlers and byte-bus
writer, with HD/SD settings for the story discs. No extracted game code is included in the repository.

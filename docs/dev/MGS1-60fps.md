# MGS1 60 FPS rendering internals

Developer notes for `[Game] RenderFPS = 60` and its timing/render captures.
For the player-facing summary see [MGS 1 features](../MGS1-features.md#60-fps-rendering).

## Interpolation design

The original simulation and input cadence is preserved (normally 30 Hz). Intermediate scenes use
render-owned geometry, including extended models, parent-linked vertices, and
verified world-space FT4/GT4 meshes, camera-facing FT4 rectangles such as
ceiling-light glows, FT2/GT2 ribbons such as lasers and Baker's C4 wires,
fixed-pixel TILE particles and native LINE_F2 geometry,
without rerunning actors or modifying guest RAM, frame divisors, RTC, SPU or
movie clocks. Line endpoints share the camera/model timeline while native
corner residuals retain their screen-space thickness, shading and texture data.
Primitive ONESIDE culling follows the native first-triangle rule; rectangle
expansion keeps its native precedence. Known katana trail slots receive fresh
identities when overwritten, rather than interpolating unrelated segments.
Source-verified adapters also handle individual-radius FT4 particles,
compound spark lines, inverse-light lens effects, stun effects, and named
sphere/sphere2 panoramas. Panorama identities follow image cells, not recycled
grid slots. Camera yaw/pitch is sampled while scrolling stays at the source
actor's cadence. Exposed cells reuse emitted native material data; if that
material or the visibility buffer budget cannot cover the panorama, the whole
panorama stays native for that submission instead of opening black gaps.
Completed, emission-owned poses are sampled on the native RTC's
emulated VBlank timeline, not host presents or fixed 30/20/15-FPS modes.
The verified guest scheduler timestamps each pose at its active task's accepted
VBlank wake, rather than geometry completion or the earlier GV daemon update.
Only the verified actor frame caller publishes poses; startup/reset passes that
prime both frame banks clear pose history without sampling the gameplay clock.
Camera cuts and other timeline discontinuities discard the old history and
submit the first replacement pose natively. Sample selection belongs to that
replacement frame; interpolation resumes only after a fresh pair is available.
If the camera's projection distance is zero during a transition, or no eligible
model supplies an invertible world-projection basis, that pose retains native
rendering and clears interpolation history (`no-projection-distance` or
`no-projection-basis` in timing captures). A collapsed character before the VR
stage becomes visible is one such case.
Interpolation resumes from fresh, calibrated poses instead of disabling permanently.
Native scene resets and rectangle-sequence rewinds can discard model vertices
before submission. Their native cursor writes retire any affected pending model
bindings and pose history (`native-vertices-retired`); the untouched native scene
is submitted until fresh poses arrive. Ordinary resets after submission and rewinds
that retain all tracked model vertices preserve the existing interpolation buffer.
Stopping the guest world renderer retires packet-address ownership independently
of the model queue, before Codec or photography can reuse its packet heaps.
Restarting waits for a fresh actor-owned pose (`renderer-stopped` /
`renderer-restarted`). An indirect face whose parent packet bank has legitimately
been freed stays native, along with dependent faces and subdivisions; malformed
references still stop interpolation. Historical visibility replacements are
admitted as complete groups within the vertex and expanded-command allocations.
Groups that do not fit retain current geometry and increment the timing capture's
rejected-visibility counter. If native draw-range splitting alone cannot fit,
that submission keeps its canonical draw ranges.
Rendering work crossing a VBlank therefore does not invent a source-cadence
change. The native RTC remains the submission timeline; guest timestamps are
aligned once, then advanced using their actual elapsed VBlanks.
An eight-pose buffer allows one less VBlank than the longest observed source
interval still in its history: the final discrete presentation can display the
already-known endpoint before the next source arrives. Sampling also accounts
for the observed delay from source wake to native submission. A two-VBlank
source interval and two-VBlank arrival delay therefore produce a three-VBlank
pose age (approximately 50 ms), rather than four VBlanks; slower sources retain
their larger buffering allowance. This is pose age, not input-to-display latency.
Unexpectedly late source frames can briefly hold the last known pose;
interpolation never predicts unknown motion or rewinds presentation time.
Buffer reduction can advance presentation when faster source frames replace
older, slower intervals. Screen-space HUD, unrecognized camera-space owners,
callbacks and custom packet formats retain their original cadence;
this is not full high-rate simulation or support for custom rates above 60.
Movies, clock resets, scene ownership changes and large camera discontinuities
reset interpolation. One-unit catch-up passes do not publish incomplete poses;
the last complete owned pose remains available for buffered rendering.
Newly exposed geometry
uses its previous 3D pose even without a visible native packet in that frame,
keeping neighboring tiles at the same presentation phase. New lifetimes,
teleports, incompatible topology and near-plane crossings retain original coordinates.
This also applies when a missing buffered packet requires recovering a residual
from a newer pose: a clipped owner defers only that face, not the whole scene.
Model transforms and source vertices remain in pose history even while their
render packets are unallocated, including model extensions; packet allocation
controls submitted geometry, not model lifetime.
Visibility is also render-owned: faces emitted at the buffered interval's endpoints
can survive a newer native camera's culling, provided their resident owner, model,
texture layout and current draw state still agree. Their source shading is retained;
a culled packet bank may contain unshaded initialization colors. Recovered faces
are inserted next to surviving world faces in their historical painter-order relation,
then screen-clipped and backface-tested at the displayed pose. Native HUD ranges,
framebuffer swaps/copies, scissor state and semitransparent passes are preserved.
Explicit invisible/group changes and destroyed or reused owners cannot resurrect
geometry. Recovery requires resident packets and a compatible current world-pass
anchor; wholly unavailable geometry is not generated. A partly culled subdivision
group can be replaced by a single historical group only when its non-overlapping
local tile domains cover every current tile under the same draw state. The more
complete compatible buffered group wins; different adaptive grids are never
overlaid. Replacements reuse the retired group's native vertex slots where
possible, preserving the vertex budget and native buffers. Incomparable coverage
or an unsafe projection retains the current group.
Model collections are bounded by their guest storage, not a fixed model-count ceiling.
World FT4 quads retain native affine-zero depth, texture/color metadata and
semitransparent passes, including the guest GTE's screen-coordinate saturation.
World FT4 billboards project their 3D anchor before expanding an unrotated
camera-facing rectangle. Their anchors and sizes follow the same presentation
phase as the world, without rotating the glow with its parent. Original
bank-specific color/brightness changes are preserved. Camera-space,
sort-only and custom-callback effects remain excluded.
Their primitive-queue lifetimes are observed through
both mapped guest stores and the active CPU's typed `Write16` callback, not a
shared byte/halfword instruction signature; reused packet addresses
are not source identities. Queue lifetime observation starts with the first
complete render pose, not the channel's partial startup initialization.
These quads require the verified model-derived
projection basis; primitive-only scenes retain original rendering.
Temporary engine-subdivided model tiles are tracked from their parent packet and
3D construction vertices, not their reused heap addresses; their original edge
overlap offsets and fractional construction coordinates are preserved. Tile ownership
is retained across all seven render stages until the completed pose is captured.
Hook/ownership failures are logged and disable 60 FPS mode.
Render callbacks retain their hook registry for its process lifetime rather than
repeating module and named-registry lookups on every emulated memory access.

## Diagnostic captures

For normal gameplay and performance measurements, disable `[Tracing] RenderCapture`
and `HUDCapture`. Keep the desired `[Internal Resolution] WidescreenHUD`
setting: it enables the HUD corrections and 4x HUD density, not diagnostic
capture.

With `RenderCapture = true` and `RenderFPS = 60`, F10 also saves the preceding 240 submission timings to
`MGSM2Fix-timing-*.json`, including emulated VBlank/source/presentation times,
actual interpolation phases, source generations, render-unit counts and
fallback reasons. Version 4 retains the scheduler-source and geometry-completion
VBlanks, includes the observed guest/wake/actor clocks, and counts owned/deferred
billboards plus missing-history, discontinuity, near-plane and output-range
deferrals, plus restored/culled face passes and rejected visibility candidates.
It adds elapsed host nanoseconds for pose construction, preparation, HAL commit
and native submission. Pose time and call counts accrue only since the previous
submission, not once per replayed pose. Preparation includes resampling and HUD
tag binding; commit includes visibility reconstruction and final header binding.
Native submission includes commit, and `submit_work_host_ns` includes both
preparation and native submission: these nested values must not be added together.
Submission work starts after the hook's registry lookup/mutex acquisition and
ends before timing-ring recording, detailed scene capture and borrowed-scene
restoration. Per-polygon, queue and subdivision callbacks are not individually timed.
These are steady-clock elapsed durations, not exclusive CPU time, GPU time or
input-to-display latency. Unexecuted stages report zero. Capture settings and
per-row detailed-capture activity identify runs affected by heavy diagnostics.
`presented_pose_age_vblanks` measures native submission VBlank minus the sampled
pose's presentation VBlank. Its components are `buffer_delay_vblanks`,
`source_to_completion_vblanks` and `completion_to_submission_vblanks`;
`sample_interval_vblanks` records the sampled source interval. Multiply by
`vblank_step_ns` to express these ages in host-independent emulated time.
The native RTC advances 263 scanlines per submission: `scanline_step_ns` and
the legacy `source_step_ns` both describe one scanline, not one VBlank.
Version 4 exposes `scanlines_per_vblank` and the correctly scaled
`vblank_step_ns`; existing version 2/3 captures need the same 263-fold conversion.
Original-rendering rows have null ages rather than pretending to own a sampled
pose. These measurements do not change the buffering policy.
An on-time newest endpoint remains `buffered`; `waiting-for-source` identifies
a requested presentation time beyond the newest known pose.
This bounded in-memory trace performs no file I/O or RAM
snapshots during sampling; serialization starts only after F10 is pressed.
It works with `RenderCapture = false`. Timing/phase records alone do not prove
60 distinct visible world poses. F10 remains available after interpolation is
disabled and records `interpolation_enabled` and `interpolation_error`, even
when normal logging is off.

For standalone MGS1, `[Tracing] RenderCapture = true` arms a one-shot
ownership capture after restarting. Press F10 in gameplay to save eight guest
render-boundary RAM snapshots, sixteen native scene submissions, and linked-list
DMA source-to-polygon records into a new `MGSM2Fix-render-*` directory beside
the executable. Saving can briefly stall rendering. The diagnostic alone does
not enable 60 FPS. With detailed capture enabled, an interpolation error while
completing a pose also starts a capture automatically, retaining that failing
pose's RAM before the next render update. The manifest includes the interpolation
error. It records whether interpolation is enabled and the phase
of each submission, native subdivision producer/publication counts, and per-pose
tile ownership; it does not change simulation or media timing. Both
the native and presented pre-HAL draw streams are retained, including the presented
vertices needed to inspect recovered faces. If the bounded polygon-event budget
fills first, a clearly marked partial manifest is saved with the completed scene
count and truncation reason, rather than losing the capture. Both
settings are disabled by default. Native replay/display behavior still needs
live acceptance testing before treating this as a supported FPS feature.

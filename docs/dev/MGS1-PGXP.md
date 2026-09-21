# MGS1 PGXP world primitives

Developer notes for the extended PGXP world-primitive precision.
For the player-facing summary see [MGS 1 features](../MGS1-features.md#sharper-world-geometry).

Standalone MGS1 extends the game's PGXP setting to ordinary world-space
FT4 primitives, including access-card door light panels. No additional INI
option is required; it works at native 30 FPS with tracing disabled and before
60 FPS interpolation captures its source vertices.

Precision comes from the actual native GTE matrix and input vertices, not a
reconstructed camera or patched guest SXY. Only matching, render-owned source
packets receive corrected XY; texture, color, dithering and depth metadata stay
native. Ambiguous or missing projection witnesses, custom callbacks,
camera-facing rectangles and screen-space effects are left unchanged. Renderer
stops, queue changes, initialization and movies retire the precision sources.
Detailed render captures include the projection witnesses for verification.

`tests\run_render_capture.cmd` tests the bounded projection/packet handoff.
Passing the standalone game executable additionally compares the x64 helper
directly with the game's native PGXP projection implementation.
Add `--capture "<capture directory>"` to replay captured post-render RAM,
projection witnesses and emitted FT4s, checking both banks and fractional XY.
Ordinary FT4 eligibility does not depend on `DG_PRIM::n_prims`, which is the
projection batch count for custom FREEPACKS primitives, not an active count.

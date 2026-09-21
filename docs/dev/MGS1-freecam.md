# MGS1 freecam internals

Developer notes for `[Freecam] Enabled = true`.
For the player-facing summary see [MGS 1 features](../MGS1-features.md#freecam).

The view override is limited to building a frame's geometry and is restored
before game simulation resumes. It does not replace camera scripts, pause
the game, disable collisions or load additional rooms. Unloaded geometry and
objects hidden by the game's visibility rules remain unavailable. Boot/reset
disables the detached view. The native machine session owns the camera and
retires its override before RAM reload or machine destruction. Input hooks
hold only a weak input token, not the CPU, RAM or camera. Render-capture
discovery failure does not discard a working freecam.
Initialization follows the native CPU image-load
callback rather than relying on guest main-function acceleration. The log
confirms both a recognized render boundary and the first native render-hook call;
F9 activation then logs `Enabled`. Both original render-loop layouts are checked
from guest code, covering the collection's story and VR releases;
unrecognized code logs an error and receives no camera writes.
Guest context discovery, first-person installation and non-template frame
ownership/clock discovery use compiled implementations shared with the native
test runners. Native diagnostic hooks have a separate failure boundary from
the machine lifetime hook.

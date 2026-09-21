# MGS1 native PSX backend internals

Developer notes for `[Ketchup] Enabled = true` on MGS 1.
For the player-facing summary see [Ketchup for MGS 1](../Ketchup-MGS1.md#native-psx-backend).

The native backend prepares ordered writes in native code, compiles them into
per-sector runs and applies them after the collection's native patches.
Ketchup payloads no longer pass through Squirrel arrays or enter the game's
linear patch-descriptor list. Each PPF is read once and its complete record
chain is validated in memory before applying it. A separate four-slot output buffer set leaves
the native reader's cache untouched. Disc setup replaces the overlay;
native patch release clears it. No per-record CD-ROM write logging is emitted
by this backend; the log reports the published byte and sector totals.
Output buffers are released when their native disc manager is destroyed.

Hook resolution is deliberately restricted to known MGS 1 versions.
An unsupported game version or failed hook installation logs an error and falls back
to the script-based loader.
Invalid native write ranges reject the prepared overlay rather than
publishing a partial native plan. As with the script-based loader, a malformed PPF is reported and
skipped; PPF image block checks are **not** validated against the source disc.
The native backend accepts raw BIN-image PPF3, not GI-image patches. Raw
records crossing a sector boundary are split across the affected sectors.

For a standalone core check, run the following from an x64 Visual Studio
developer command prompt at the repository root (with CMake available):

```bat
cmake -S tools\ketchup-deps -B x64\ketchup-checks -A x64 -DKETCHUP_BUILD_CHECKS=ON
if errorlevel 1 exit /b 1
cmake --build x64\ketchup-checks --config Release --target test_ketchup_sector
if errorlevel 1 exit /b 1
x64\ketchup-checks\Release\test_ketchup_sector.exe
```

The test covers PPF headers, undo data and trailers, ordered overlapping
writes, raw/cooked boundaries, rejected ranges and four-slot output reuse.
It also compares indexed reads with a synthetic linear descriptor scan.
Optional PPF file arguments check locally installed mods against an ordered
raw-write reference; no source-disc contents are required for that check.

Runtime checks and further test cases are in the [developer notes](Ketchup-v2-verification.md).

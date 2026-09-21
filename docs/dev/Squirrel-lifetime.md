# Squirrel lifetime internals

Developer notes for Squirrel resource shutdown. Capture steps for
`MGSM2FIX_SQ_LIFETIME_LOG` are in [Building](../Building.md#debugging-squirrel-lifetime-tracing).

## Shutdown dispatch contract

`SQHook` uniquely owns one ordinary `SQResource` per shared state. `FixScript` creates it lazily on the first live dispatch, using the existing VM-selection behavior. Coroutine VMs in that shared state reuse the owner; independent shared states have independent resources.

The MGS1 x64 pre-finalization hook calls `SQHook::Shutdown`. This marks the shared state as closing **before** extracting its resource owner from the map, even if no resource was ever created. The extracted owner is destroyed immediately while the VM is still valid. Normal member/base destruction releases the pending-load data and Sqrat handle; there is no resource-specific `Shutdown`, manual object reset, or VM-pointer nulling. Extraction removes discoverability before destructors can reenter. Repeated or reentrant shutdown does not repeat cleanup.

`FixScript` rejects closing states before initializing hook data, creating/polling resources, or dispatching call/return handlers. Coroutine VMs share the marker through their shared-state address; unrelated shared states remain active. It checks again after polling in case a callback initiated shutdown. The game's own teardown still runs normally.

`SQResource` has no singleton, inactive-state bookkeeping, or shutdown guards. Its only operational caller in the repository is the guarded `FixScript` path; no resource-load callbacks or external resource references are currently registered. Teardown calling back into script dispatch is blocked. Closing a VM synchronously from inside a still-executing resource constructor, `Poll`, or resource callback is not supported: doing so would invalidate the active resource and Squirrel stack. Deferring ownership with a `shared_ptr` would instead release handles after VM teardown and is not a solution to that separate lifetime violation.

This is process-teardown handling, not VM restart support. Closed-state markers remain until process exit and are not reset by child-VM creation. The verified native teardown hook remains limited to MGS1 x64, and the owner map and gate use the same serialized VM-thread access as the surrounding Squirrel integration.

Run `tests\run_native_tests.cmd` from a Native Tools command prompt to exercise the standalone gate and ownership-order regressions. They test the gate and an RAII ownership model, not the game integration. Also reproduce Alt+F4 with the rebuilt plugin: expect `resource.shutdown.begin/end` from `SQHook` around destruction of an existing resource, no later static release of that instance, and no teardown callback attempting `getLoading` on a destroyed resource. Normal resource operation must still work before shutdown. No resource trace markers are expected if no resource was created.

## Writer smoke test

From an x64 Native Tools command prompt at the repository root, create `x64\tests` if needed, then compile with `cl /nologo /std:c++20 /EHsc /Zi tests\sq_lifetime_trace_smoke.cpp src\m2fix\sq_lifetime_trace.cpp /Fox64\tests\ /Fdx64\tests\sq_lifetime_trace_smoke.pdb /Fex64\tests\sq_lifetime_trace_smoke.exe`.

Run `x64\tests\sq_lifetime_trace_smoke.exe disabled` and then `x64\tests\sq_lifetime_trace_smoke.exe enabled`. These separate processes verify opt-in behavior, concurrent event writes, native frame/module output, LastError preservation, and that raw pointer metadata is not dereferenced. The enabled test leaves `x64\tests\sq-lifetime-smoke.log`. This tests the writer, not the in-game Squirrel lifetime bug.

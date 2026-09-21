# Building

Use Visual Studio's C++ tools and CMake. Normal MSBuild builds prepare the
pinned Ketchup decoder dependencies in `<Platform>\ketchup-deps-<PlatformToolset>`,
link the native adapters and copy their licenses beside the build output.
`KetchupDependenciesDir` can select an existing matching CMake build instead.
The build uses the CMake installed with Visual Studio ("C++ CMake tools for
Windows") when present and otherwise `cmake` from `PATH`; `KetchupCMake` can
name another executable.
For builds without dependency preparation or game deployment, first prepare
Zydis and the Ketchup dependencies, then set both
`PreBuildEventUseInBuild=false` and `PostBuildEventUseInBuild=false`.

## Developer notes

Implementation notes, test records and verification contracts for each
feature and Ketchup backend are in [dev/](dev/). Data files read by the tools
(`MGS1-*.csv`/`.json`) stay in this folder.

## Debugging: Squirrel lifetime tracing

This opt-in diagnostic records native call stacks around instance lifetime operations in MGSM2Fix. It does not change reference ownership or suppress a crash.

### Capture a reproduction

1. Stop the game, build the plugin, and deploy the rebuilt `.asi` using the normal workflow. Keep its exact matching PDB and binary; rebuilding later can change all offsets.
2. Before launching the game, set `MGSM2FIX_SQ_LIFETIME_LOG` to an absolute path in an existing writable directory, for example `C:\Temp\squirrel-lifetime.log`.
   - When Visual Studio launches the executable, add `MGSM2FIX_SQ_LIFETIME_LOG=C:\Temp\squirrel-lifetime.log` under **Project Properties > Configuration Properties > Debugging > Environment**.
   - When attaching, set the variable in the environment of the launcher that actually starts the game. Attaching Visual Studio does not modify the game's environment. An already-running Steam process may need to be restarted with that environment.
3. Start a fresh game process and reproduce the exception. The debugger Output window reports whether the trace file was opened successfully.
4. Save the log, matching `.asi`/PDB, and exception call stack before another traced launch: the log is overwritten when tracing initializes.
5. Remove the variable and restart to disable tracing. The environment setting is read only once per plugin load.

The trace flushes each event and may substantially slow the game or create a large file. Use it only for a short reproduction. No new INI setting is required.

### Read the log

Each event has a serialized sequence number, monotonic tick count, process/thread IDs, Squirrel variant `Q`, pointers, and up to 32 native frames. The sequence orders log writes, not every operation across threads. Each frame has an absolute program counter, module base, relative virtual address (RVA), and module path. Resolve addresses with the matching binary/PDB; optimized code may omit inline frames. During the same process, Visual Studio's Disassembly window can navigate to a recorded PC with symbols loaded. In a later process, use that module's new base plus the recorded RVA.

- `instance.create`: identifies a new lifetime at an address; `context` is the shared state.
- `instance.release` / `instance.release.destroy`: entry to release and immediately before it invokes the instance destructor.
- `instance.finalize.begin/end`: surrounds finalization, including the release hook.
- `instance.destroy.begin/end`: surrounds the derived destructor body. The `end` event is **before** member/base destructors and freeing memory.
- `api.addref.begin/end` / `api.release.begin/end`: instance-only external ownership operations. `context` is the VM and `handle` is the caller's `HSQOBJECT` address. These events do not dereference the target instance or VM; `refs=-1` means not sampled. The caller may itself use temporary handles, so handle addresses are not stable ownership IDs.
- `vm.close.begin/sharedstate/end`: records closure of a VM and maps its address to its shared state.
- `sharedstate.destroy.begin/end`: surrounds the shared-state destructor body, before subsequent member destruction.

For the `_purecall` failure, locate the last `api.release.begin` without completion on the failing thread. Search backward for the same `object` address and `Q`. Find the most recent `instance.create`, then examine any intervening `instance.destroy` or `instance.finalize` stack. Do not combine unrelated lifetimes when addresses are reused. API events may also nest through callbacks; compare their stacks and thread IDs rather than pairing solely by adjacency.

The destruction stack identifies who ended the instance's lifetime; the later API release stack identifies the caller still holding the handle. Shutdown markers can show whether cleanup was delayed until after VM/shared-state teardown. The recorded instance `refs` value is the raw internal reference-count field, not the external reference-table count.

### Coverage limits

Only the Squirrel implementation compiled into MGSM2Fix is instrumented. The game's own unhooked implementations can create, release, or destroy objects without producing lifecycle events. Absence of a destruction record therefore does not prove the instance is live. If only the failing API release is captured, use its caller stack and instance address to place a debugger breakpoint in the corresponding game-owned destruction path on the next reproduction.

The trace does not enumerate script-level stacks, inspect stale objects, install a purecall handler, or bypass failed releases. It logs directly through Windows file APIs instead of relying on the application logger during shutdown.

The shutdown ownership contract and the trace writer's smoke test are in
the [Squirrel lifetime developer notes](dev/Squirrel-lifetime.md).

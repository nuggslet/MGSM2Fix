# MGS1 collection disc-change handshake

This is an **address-aware guest/host ABI**, not an English-patch filename rule
or a Ketchup v2 feature. Any MGS1 mod can opt in with either Ketchup backend.
The retail adapter below always uses it for the eight original story releases,
independently of first-person mode, PAL60 or installed mods.
It does not automatically repair arbitrary rebuilt overlays that omit the
request. Original collection commands 1, 2 and 3 retain their existing behavior.

The collection's original accelerator hooks can depend on both a function PC
and a fixed heap address. Rebuilding an overlay can invalidate either. For
example, Integral English moved `NewMetalGearLogo` from `0x800CE34C` to
`0x800CE724`; the original hook also requires its argument to be `0x8012DEA4`.
The handshake avoids both dependencies.

## Retail save-load adapter

The original eight story `NewMetalGearLogo` registrations now use
[mgs1_disc_change.h](../../src/games/mgs1/mgs1_disc_change.h). The same header contains
the guest ABI, host acknowledgement bridge and unconditional retail adapter.
All host-only code and includes are guarded by `__cplusplus`, so guest C builds
do not depend on the native emulator headers. At the
verified original call site, register `s2` owns the `ab_ch.c` work and `a0`
points to its logo-enable field. The adapter verifies its name, reciprocal
active actor-list links, requested disc and one of the two original layouts
before publishing slot 0 with the state address four bytes before that field.
It skips the logo and returns to the original caller, as the original native
intervention did. Other callers execute the original guest logo code.

No expected heap address, cached CPU pointer or pending host-owned actor is
needed. This keeps opposite-disc memory-card loading silent when first-person
mode reserves 16 KiB at the heap base. The captured UK failure had a live actor
at `0x8012E848` and logo-enable pointer `0x8012F114`, while the original native
hook required `0x8012B114`. The acknowledgement must reach `0x12F110`, not the
old `0x12B110`.

If another frontend command occupies the doorbell, the adapter yields at the
same call entry and retries after that command is consumed, without allocating
a logo or overwriting the command. No request is published twice. Once it is
published, the existing frontend still owns image mounting and patch setup;
the bridge below redirects only its matching acknowledgement. The normal
story `change.c` prompt is not claimed. Integral English's explicit producer
continues to use the unchanged opt-in ABI and does not call this retail entry.

## Guest producer

Use [mgs1_disc_change.h](../../src/games/mgs1/mgs1_disc_change.h), which is also compatible
with the PSY-Q C compiler. Only collection builds may write its doorbell:

```c
volatile unsigned int *doorbell = (volatile unsigned int *)MGS1_DISC_CHANGE_DOORBELL;
if (*doorbell == 0)
{
    *doorbell = MGS1_DISC_CHANGE_REQUEST(&work->disc_change_state, 0);
}
```

- Publish **once per transition**, waiting for an idle doorbell rather than
  overwriting another command. Do not retry an already published request.
- The low 21 bits carry the physical address of the state byte. It must be in
  application RAM, `[0x10000, 0x200000)`. A KSEG0/1 pointer is masked by the macro.
- Bit 21 selects legacy command 2 (slot 0) or 3 (slot 1). Bits 22..31 are the tag
  `0x4B000000`, checked with mask `0xFFC00000`. Unknown tags are not claimed.
- Keep the actor and its state byte alive until the host writes **5** there.
  In the retail disc-change state machine, that resumes disc checking without
  requiring a physical tray operation or a Start-button confirmation.
- This toggles between the collection's two story disc images. It is not an
  arbitrary-image mount API. No neighboring extended-RAM slots are reserved.

The English `ab_ch.c` producer waits for the doorbell in its actor update, omits
the logo that the original accelerator would skip, and retains the ordinary
disc-check/completion states. Its raw-disc build compiles out the producer,
extra actor field and logo bypass. The separate story `change` overlay is not
modified.

## Host consumer and ownership

Immediately before Squirrel polls physical `0x200000`, MGSM2Fix validates the
tagged request and replaces it with command 2 or 3. The existing collection
controller still mounts the next disc and reapplies its patches.

Only the corresponding `setRamValue(8, legacy_state, 5)` is redirected to the
published actor state. The legacy address comes from the running profile's
`disc_change_state`, accepting either a scalar or a two-entry array; no regional
heap address is compiled into the bridge. Other writes remain untouched. The
pending actor address is consumed by that acknowledgement, cancelled when a
request is cleared without acknowledgement, and reset with the memory profile.
No Squirrel object or guest actor pointer is retained beyond that transaction.

Invalid addresses, unavailable profile acknowledgements and overlapping
requests are logged as errors, not silently accepted. Mods must not destroy or
reuse the actor before acknowledgement. A current MGSM2Fix build implementing
this ABI is required; older builds do not interpret the tagged command.

## Validation

`tests/test_mgs1_disc_change.cpp` covers relocated states, both command slots,
scalar profiles, rejection, unrelated writes, acknowledgement consumption and
cancellation. The Integral English builder records the shared header hash and
the `ABST_MC_DISC_CHANGE` variant constant. Runtime acceptance must additionally
check an opposite-disc save load and the normal story disc-change screen.

`tests/test_mgs1_disc_change_retail.cpp` executes the production retail callback
with isolated CPU I/O, covering both layouts, original and relocated actors,
both destination discs, guest aliases, busy-command retry, acknowledgement
ownership, unrelated story logos and invalid/stale owners. It also checks that
all eight production story hook tables register the callback, even when the
optional native-executable tests are not run. Keeping the adapter compiled but
omitting those registrations restores the collection's fixed-address behavior
and breaks silent switching for relocated actors.
`tests/test_mgs1_disc_change_guest.c` also checks that the combined header can
be included repeatedly by C code and retains the exact doorbell, request-slot
and tag encodings. Run the C check and both C++ suites
from an x64 or x86 Visual Studio developer prompt:

```bat
tests\run_disc_change.cmd
```

With the original x64 collection executable and installed regional discs,
the runner can also verify all eight regional registrations, reproduce each
fixed-address failure, execute the original caller's argument setup and state
initialization under the actual R3000 interpreter, run the compiled production
callback and bridge, and exercise the real native 32-bit doorbell and byte
acknowledgement accessors:

```bat
tests\run_disc_change.cmd "F:\MGS1\METAL GEAR SOLID.exe"
```

Both original discs and both heap layouts are tested per region. Disc mounting
and full menu progression remain live-game acceptance checks; this isolated
test does not launch or write to the installed game.

The retail adapter passed the C++ suites on x64/x86, all 32 regional
disc/layout cases with both compiled helpers, and recognition/redirection of
the captured UK failure. First-person installation, PAL60 timing/stream/movie
conversion and the 45 original PAL movie-clock/native activation regressions
also passed. The user subsequently confirmed the UK opposite-disc save-load
switch was fixed.

The `collection-v4` Integral English/Mint build passed those gameplay checks:
an opposite-disc save loaded silently, and the normal story prompt remained.
The captured transaction translated command 2 and redirected its acknowledgement
from `0x12DEA0` to the live actor state at `0x131498`. These are observations,
not protocol constants. Both runtime architectures, all 57 builder selftests,
both complete mixed-disc composition checks and the raw package build passed.
The raw `abst` overlay remained byte-identical to the pre-handshake build.

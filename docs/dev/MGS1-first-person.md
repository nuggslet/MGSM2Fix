# MGS1 first-person internals

Developer notes for `[Game] FirstPerson = true`.
For the player-facing summary see [MGS 1 features](../MGS1-features.md#first-person).

The native loader installs a freestanding MIPS-I extension for the eight
story releases (US, UK, DE, ES, FR, IT, JP and Integral); VR releases are not
modified. Player state is appended to the existing actor allocation and
freed with it. Code reserves 16 KiB from the normal guest heap, respecting
Japan's different heap boundary. All instruction edits and the reservation
are checked before anything is written; conflicts log an error and leave
the image untouched. The disabled default performs no guest writes.
Integral's existing first-person New Game mode is preserved.
Leaving a crawl space or vent releases the first-person movement latch and
returns to the normal camera and controls, matching the old PC port. Double-tap
again to re-enable it; the vent's own camera and exit animation remain original.
CD initialization's temporary disc-table buffer moves with the normal heap
start so it cannot overwrite the reserved extension code.
Opposite-disc memory-card loading uses the live disc-change actor address,
so the heap reservation does not defeat the collection's silent switch or
send its acknowledgement to the old heap address. The normal story disc-change
prompt is preserved; see the [disc-change handshake](MGS1-disc-change-handshake.md).

Extension code and state reside in guest RAM, not host callbacks. Use a
fresh game boot when enabling or disabling it. Live gameplay and scripted
scenes still require in-game validation. Ordinary memory-card saves are not
modified.

To regenerate the checked-in payload, use a MIPS-capable Clang and `ld.lld`
on PATH. The RAM directory must contain the eight original
`mgs_r3000_<region>.bin` boot images. Normal x64/x86 builds do not need a
MIPS compiler. The guest execution tests additionally require the Python
`unicorn` package:

```powershell
python tools\first-person\build.py --ram-directory "<original-RAM-directory>" --plans "<test-plans.json>"
python tools\first-person\test_guest.py --ram-directory "<original-RAM-directory>" --plans "<test-plans.json>"
python tools\first-person\test_pc.py --exe "<original-PC-mgsi.exe>"
```

The fixture executes original regional input and movement routines, with
sound I/O and object-resource setup isolated. It also executes the CD
initializer's real scratch-pointer setup and checks that disc-table writes
leave the entire payload intact. Lifecycle and SDK adapters
use stubbed dependencies; the snapshot test restores guest RAM and CPU
state into a fresh emulator instance. Integral retains its native movement
and laser implementation rather than exercising the replacement adapters.
Vent tests execute the original trigger scanner, camera helpers and appended
latch cleanup, covering normal crawling, toggled first-person and Integral's
persistent mode. The optional PC reference test executes its original toggle,
vent scanner and prone movement callback with only sound I/O isolated.
Run `tests\run_first_person.cmd "<original-RAM-directory>"` from an x64 or
x86 Visual Studio developer prompt to test the native installer, including
atomic conflict rejection and disabled-mode identity.

The [MGS1 native accelerator catalogue](MGS1-native-accelerators.md)
separately inventories the executable's x64 guest-code replacements and
collection-specific interventions, with explicit confidence and unresolved
attributions. It does not add runtime controls.

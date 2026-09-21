#include "mgs1_disc_change.h"
#include <iostream>
#include <stdexcept>

static void Check(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

int main()
{
    using namespace MGS1DiscChange;
    Check(Doorbell == 0x200000, "Guest/host doorbell mismatch");
    for (unsigned word : { 0u, 1u, 2u, 3u, 0x4A123456u, 0x4B400000u }) {
        Bridge bridge {{ 0x12DEA0, 0x11B190 }};
        Check(bridge.Receive(word) == Reception::Unrecognized, "Legacy/foreign command claimed");
        Check(bridge.State == 0, "Unrecognized command created a pending acknowledgement");
    }
    for (unsigned slot : { 0u, 1u }) {
        for (unsigned target : { 0x10000u, 0x137A28u, 0x1FFFFFu }) {
            Bridge bridge {{ 0x12DEA0, 0x11B190 }};
            auto request = MGS1_DISC_CHANGE_REQUEST(0x80000000u | target, slot);
            Check(bridge.Receive(request) == Reception::Accepted, "Valid relocated actor rejected");
            Check(bridge.State == target && bridge.Command == 2 + slot, "Request decoded incorrectly");
            Check(bridge.Receive(request) == Reception::Busy, "Outstanding actor was replaced");
            unsigned wrong = bridge.Legacy[slot ^ 1];
            Check(!bridge.Redirect(8, wrong, 5), "Other legacy actor acknowledgement redirected");
            unsigned offset = bridge.Legacy[slot];
            Check(!bridge.Redirect(32, offset, 5), "Non-byte write redirected");
            Check(!bridge.Redirect(8, offset, 4), "Non-acknowledgement value redirected");
            Check(bridge.Redirect(8, offset, 5) && offset == target, "Acknowledgement missed actual actor");
            offset = bridge.Legacy[slot];
            Check(!bridge.Redirect(8, offset, 5), "Completed acknowledgement remained live");
            Check(bridge.State == 0 && bridge.Command == 0, "Completed request not cleared");
        }
    }
    Bridge scalar {{ 0x123450, 0x123450 }};
    Check(scalar.Receive(MGS1_DISC_CHANGE_REQUEST(0x1ABCD0, 1)) == Reception::Accepted,
        "Scalar profile not supported");
    scalar.Cancel();
    Check(scalar.Receive(MGS1_DISC_CHANGE_REQUEST(0x1ABCD4, 0)) == Reception::Accepted,
        "Cancelled request retained its actor");
    unsigned offset = scalar.Acknowledgement;
    Check(scalar.Redirect(8, offset, 5) && offset == 0x1ABCD4, "New actor used stale state");
    for (unsigned target : { 0u, 0xFFFFu }) {
        Check(scalar.Receive(MGS1_DISC_CHANGE_REQUEST(target, 0)) == Reception::InvalidState,
            "Invalid guest state accepted");
    }
    Bridge unavailable;
    Check(unavailable.Receive(MGS1_DISC_CHANGE_REQUEST(0x123450, 0)) == Reception::InvalidLegacy,
        "Missing collection acknowledgement accepted");
    std::cout << "MGS1 disc-change handshake tests passed\n";
}

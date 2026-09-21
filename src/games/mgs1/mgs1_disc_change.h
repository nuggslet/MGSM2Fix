#ifndef MGSM2FIX_MGS1_DISC_CHANGE_H
#define MGSM2FIX_MGS1_DISC_CHANGE_H

/* Guest ABI: publish once, then keep the state byte alive until it becomes 5. */
#define MGS1_DISC_CHANGE_DOORBELL 0x80200000u
#define MGS1_DISC_CHANGE_TAG 0x4B000000u
#define MGS1_DISC_CHANGE_TAG_MASK 0xFFC00000u
#define MGS1_DISC_CHANGE_ADDRESS_MASK 0x001FFFFFu
#define MGS1_DISC_CHANGE_REQUEST(state_address, slot) \
    (MGS1_DISC_CHANGE_TAG | (((unsigned int)(slot) & 1u) << 21) | \
        ((unsigned int)(state_address) & MGS1_DISC_CHANGE_ADDRESS_MASK))

#ifdef __cplusplus
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include "../../m2/psx.h"

namespace MGS1DiscChange
{
    inline constexpr unsigned Doorbell = MGS1_DISC_CHANGE_DOORBELL & 0x1FFFFFFFu;

    constexpr bool IsRequest(uint32_t word)
    {
        return (word & MGS1_DISC_CHANGE_TAG_MASK) == MGS1_DISC_CHANGE_TAG;
    }

    constexpr bool IsStateAddress(unsigned address)
    {
        return address >= 0x10000 && address < 0x200000;
    }

    enum class Reception { Accepted, Unrecognized, InvalidState, InvalidLegacy, Busy };

    struct Bridge
    {
        std::array<unsigned, 2> Legacy {};
        unsigned State = 0;
        unsigned Acknowledgement = 0;
        unsigned Command = 0;

        Reception Receive(uint32_t word)
        {
            if (!IsRequest(word)) return Reception::Unrecognized;
            const unsigned state = word & MGS1_DISC_CHANGE_ADDRESS_MASK;
            const unsigned slot = (word >> 21) & 1;
            if (!IsStateAddress(state)) return Reception::InvalidState;
            if (!IsStateAddress(Legacy[slot])) return Reception::InvalidLegacy;
            if (State != 0) return Reception::Busy;
            State = state;
            Acknowledgement = Legacy[slot];
            Command = 2 + slot;
            return Reception::Accepted;
        }

        bool Redirect(unsigned width, unsigned &offset, unsigned value)
        {
            if (State == 0 || width != 8 || offset != Acknowledgement || value != 5) return false;
            offset = State;
            Cancel();
            return true;
        }

        void Cancel()
        {
            State = Acknowledgement = Command = 0;
        }
    };

    inline std::optional<uint32_t> RetailRequest(std::span<const unsigned char> ram,
        unsigned actorPointer, unsigned logoPointer)
    {
        if (ram.size() != 0x200000) return {};
        const auto address = [&](unsigned pointer, size_t size) -> std::optional<size_t> {
            const auto segment = pointer & 0xE0000000u;
            const auto offset = pointer & 0x1FFFFFFFu;
            if ((segment != 0 && segment != 0x80000000 && segment != 0xA0000000)
                || offset < 0x10000 || offset > ram.size() || size > ram.size() - offset)
                return {};
            return offset;
        };
        const auto word = [&](size_t offset) {
            uint32_t value;
            std::memcpy(&value, ram.data() + offset, sizeof(value));
            return value;
        };
        const auto actor = address(actorPointer, 0x20);
        const auto logo = address(logoPointer, 0x10);
        if (!actor || !logo || (*actor & 3) || (*logo & 3) || *logo < *actor) return {};
        const auto enableOffset = *logo - *actor;
        if (enableOffset != 0x8CC && enableOffset != 0x9D8) return {};

        const auto name = address(word(*actor + 0x14), sizeof("ab_ch.c"));
        if (!name || std::memcmp(ram.data() + *name, "ab_ch.c", sizeof("ab_ch.c"))) return {};
        const auto next = address(word(*actor), 8);
        const auto previous = address(word(*actor + 4), 8);
        if (!next || !previous || (*next & 3) || (*previous & 3)
            || (word(*next + 4) & 0x1FFFFFFF) != *actor
            || (word(*previous) & 0x1FFFFFFF) != *actor)
            return {};
        const auto disc = word(*logo + 8);
        if (disc != 1 && disc != 2) return {};
        return MGS1_DISC_CHANGE_REQUEST(*logo - 4, 0);
    }

    inline int RetailLogo(M2_EmuR3000 *cpu, int cycle, unsigned)
    {
        const auto address = cpu->PC0;
        const auto request = RetailRequest(std::span(cpu->BufferDRAM, 0x200000),
            cpu->Reg[18], cpu->Reg[4]);
        if (!request) return cpu->Execute(cpu, cycle, address);

        // Stay at the call entry until the frontend has consumed any older command.
        if (cpu->Read32(cpu, Doorbell) != 0)
            return cpu->Step(cpu, cycle + 1, address);
        cpu->Write32(cpu, Doorbell, *request);
        return cpu->Step(cpu, cycle + 1, cpu->Reg[31]);
    }
}
#endif
#endif

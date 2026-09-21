#pragma once

#include "ketchup_sha256.h"
#include <cstdint>
#include <cstring>

namespace MGS1PrimitiveInit
{
    inline constexpr size_t CodeOffset = 0x1BABC;
    inline constexpr size_t CodeSize = 0x148;
    inline constexpr char OriginalHash[] = "76de9cde17d7398e233eba6ab4557c7f3fe83d45807f29788a9e423ca2083f9f";
    inline constexpr char InitializedHash[] = "c31de0ff8f02c00f5c468f72c50f390ee88c26f7cd01744733c5e646fffb0a6c";

    struct Change
    {
        size_t Offset;
        uint32_t Before;
        uint32_t After;
    };

    inline constexpr std::array<Change, 5> Changes { {
        // Retain the combined packet size through allocation and initialization.
        { 0x54, 0x00122040, 0x00129040 },
        { 0x5C, 0x24840054, 0x26440054 },
        { 0x70, 0x24050054, 0x26450054 },
        // Restore the per-buffer size and derive packs[1] from packs[0].
        { 0x108, 0x26430054, 0x00129042 },
        { 0x10C, 0x00431821, 0x00721821 },
    } };

    enum class Result
    {
        Applied,
        AlreadyApplied,
        Unsupported
    };

    inline std::array<unsigned char, CodeSize> PrepareCode(std::span<const unsigned char, CodeSize> code)
    {
        std::array<unsigned char, CodeSize> result;
        std::copy(code.begin(), code.end(), result.begin());
        for (const auto & change : Changes) {
            uint32_t word;
            std::memcpy(&word, code.data() + change.Offset, sizeof(word));
            if (word != change.Before) {
                throw std::invalid_argument("DG_MakePrim initialization instruction does not match");
            }
            std::memcpy(result.data() + change.Offset, &change.After, sizeof(change.After));
        }
        return result;
    }

    inline Result Apply(std::span<unsigned char> ram)
    {
        if (ram.size() < CodeOffset + CodeSize) {
            throw std::invalid_argument("Guest RAM does not contain the DG_MakePrim code range");
        }
        const auto code = ram.subspan<CodeOffset, CodeSize>();
        const auto hash = Ketchup::Sha256Of(code);
        if (hash == InitializedHash) {
            return Result::AlreadyApplied;
        }
        if (hash != OriginalHash) {
            return Result::Unsupported;
        }
        const auto initialized = PrepareCode(code);
        if (Ketchup::Sha256Of(initialized) != InitializedHash) {
            throw std::logic_error("DG_MakePrim initialized code fingerprint does not match");
        }
        for (const auto & change : Changes) {
            std::memcpy(code.data() + change.Offset, initialized.data() + change.Offset, sizeof(uint32_t));
        }
        return Result::Applied;
    }
} // namespace MGS1PrimitiveInit

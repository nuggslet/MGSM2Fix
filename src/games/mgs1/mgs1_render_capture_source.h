#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace MGS1RenderCaptureSource
{
    enum class Status
    {
        Exact,
        Rewritten,
        NoHistory,
        InvalidLength,
        NonContiguous
    };

    struct Match
    {
        Status status;
        uint32_t address = 0;
        std::array<uint32_t, 16> words {};
    };

    class Window
    {
        struct Word
        {
            uint32_t address, value;
        };
        std::array<Word, 16> words {};
        unsigned next = 0, count = 0;

    public:
        void Reset() { next = count = 0; }

        void Read(uint32_t address, uint32_t value)
        {
            words[next] = { address, value };
            next = (next + 1) % words.size();
            if (count < words.size()) {
                ++count;
            }
        }

        Match Find(std::span<const uint32_t> packet) const
        {
            if (packet.empty() || packet.size() > words.size()) {
                return { Status::InvalidLength };
            }
            if (count < packet.size()) {
                return { Status::NoHistory };
            }
            const size_t first = (next + words.size() - packet.size()) % words.size();
            const auto address = words[first].address;
            bool exact = true;
            Match result { Status::Exact, address };
            for (size_t index = 0; index < packet.size(); ++index) {
                const auto & word = words[(first + index) % words.size()];
                const uint64_t expected = uint64_t { address } + uint64_t { index } * sizeof(uint32_t);
                if (expected > UINT32_MAX || word.address != expected) {
                    return { Status::NonContiguous };
                }
                exact &= word.value == packet[index];
                result.words[index] = word.value;
            }
            result.status = exact ? Status::Exact : Status::Rewritten;
            return result;
        }
    };
} // namespace MGS1RenderCaptureSource

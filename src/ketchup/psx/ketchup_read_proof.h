#pragma once

#include "ketchup_sector.h"
#include <bitset>

namespace Ketchup
{
    enum class ReadProofEvent
    {
        None,
        First,
        Complete,
        Mismatch
    };

    class SectorReadProof
    {
    public:
        size_t Include(const SectorPlan & plan) { return Include(plan, false); }

        size_t IncludeFullPayloads(const SectorPlan & plan) { return Include(plan, true); }

        ReadProofEvent Observe(uint32_t sector, std::span<const unsigned char, RawSectorSize> bytes)
        {
            if (rejected) {
                return ReadProofEvent::None;
            }
            const auto found = expected.find(sector);
            if (found == expected.end() || found->second.seen) {
                return ReadProofEvent::None;
            }
            auto & entry = found->second;
            for (size_t i = 0; i < PayloadSize; ++i) {
                if (entry.written.test(i) && entry.payload[i] != bytes[PayloadOffset + i]) {
                    rejected = true;
                    return ReadProofEvent::Mismatch;
                }
            }
            entry.seen = true;
            ++matched;
            if (matched == expected.size()) {
                return ReadProofEvent::Complete;
            }
            return matched == 1 ? ReadProofEvent::First : ReadProofEvent::None;
        }

        size_t ExpectedCount() const { return expected.size(); }
        size_t MatchedCount() const { return matched; }

    private:
        struct Entry
        {
            std::array<unsigned char, PayloadSize> payload {};
            std::bitset<PayloadSize> written;
            bool seen = false;
        };
        size_t Include(const SectorPlan & plan, bool fullPayloadsOnly)
        {
            if (matched || rejected) {
                throw std::logic_error("Cannot change a read proof after observation");
            }
            size_t included = 0;
            uint64_t previous = std::numeric_limits<uint64_t>::max();
            plan.ForEachWrite([&](uint64_t offset, std::span<const unsigned char> bytes) {
                const auto within = static_cast<size_t>(offset % RawSectorSize);
                if (fullPayloadsOnly && (within != PayloadOffset || bytes.size() != PayloadSize)) {
                    return;
                }
                const auto first = (std::max)(within, PayloadOffset);
                const auto last = (std::min)(within + bytes.size(), PayloadOffset + PayloadSize);
                if (first >= last) {
                    return;
                }
                const auto sector = offset / RawSectorSize;
                auto & entry = expected[static_cast<uint32_t>(sector)];
                std::copy_n(
                    bytes.begin() + first - within, last - first, entry.payload.begin() + first - PayloadOffset);
                for (size_t i = first; i < last; ++i) {
                    entry.written.set(i - PayloadOffset);
                }
                if (sector != previous) {
                    ++included;
                    previous = sector;
                }
            });
            return included;
        }
        std::unordered_map<uint32_t, Entry> expected;
        size_t matched = 0;
        bool rejected = false;
    };
} // namespace Ketchup

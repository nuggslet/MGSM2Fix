#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Ketchup
{
    struct SectorExtent
    {
        uint32_t first;
        uint32_t count;

        uint64_t End() const { return uint64_t { first } + count; }
    };

    inline bool Overlaps(SectorExtent a, SectorExtent b)
    {
        return a.first < b.End() && b.first < a.End();
    }

    class SectorAllocator
    {
    public:
        SectorAllocator(
            uint32_t sectorCount, std::span<const SectorExtent> arenas, std::span<const SectorExtent> occupied)
            : sectorCount(sectorCount), arenas(arenas.begin(), arenas.end())
        {
            if (sectorCount == 0) {
                throw std::invalid_argument("Empty disc geometry");
            }
            for (const auto extent : this->arenas) {
                Validate(extent);
            }
            Sort(this->arenas);
            for (size_t i = 1; i < this->arenas.size(); ++i) {
                if (Overlaps(this->arenas[i - 1], this->arenas[i])) {
                    throw std::invalid_argument("Overlapping free-space arenas");
                }
            }
            ReserveAll(occupied);
        }

        void Reserve(SectorExtent extent) { ReserveAll(std::span(&extent, 1)); }

        void ReserveAll(std::span<const SectorExtent> extents)
        {
            for (const auto extent : extents) {
                Validate(extent);
            }
            auto merged = occupied;
            merged.insert(merged.end(), extents.begin(), extents.end());
            Sort(merged);
            std::vector<SectorExtent> result;
            for (const auto next : merged) {
                if (result.empty() || result.back().End() < next.first) {
                    result.push_back(next);
                } else {
                    result.back().count =
                        static_cast<uint32_t>((std::max)(result.back().End(), next.End()) - result.back().first);
                }
            }
            occupied = std::move(result);
        }

        SectorExtent Allocate(uint32_t count, uint32_t alignment = 1, bool preferLargestGap = false)
        {
            if (count == 0 || alignment == 0) {
                throw std::invalid_argument("Empty allocation or zero sector alignment");
            }
            const auto align = [alignment](uint64_t position) {
                const auto remainder = position % alignment;
                return remainder ? position + alignment - remainder : position;
            };
            SectorExtent result {};
            uint64_t largest = 0;
            const auto consider = [&](uint64_t candidate, uint64_t end) {
                if (end >= candidate && count <= end - candidate
                    && (!result.count || (preferLargestGap && end - candidate > largest))) {
                    result = { static_cast<uint32_t>(candidate), count };
                    largest = end - candidate;
                }
            };
            for (const auto arena : arenas) {
                uint64_t candidate = align(arena.first);
                for (const auto used : occupied) {
                    if (used.End() <= candidate) {
                        continue;
                    }
                    if (used.first >= arena.End()) {
                        break;
                    }
                    consider(candidate, used.first);
                    if (result.count && !preferLargestGap) {
                        break;
                    }
                    candidate = align(used.End());
                }
                if (!result.count || preferLargestGap) {
                    consider(candidate, arena.End());
                }
                if (result.count && !preferLargestGap) {
                    break;
                }
            }
            if (result.count) {
                Reserve(result);
                return result;
            }
            throw std::out_of_range("No approved free extent fits the replacement");
        }

    private:
        void Validate(SectorExtent extent) const
        {
            if (extent.count == 0) {
                throw std::invalid_argument("Empty sector extent");
            }
            if (extent.End() > sectorCount) {
                throw std::out_of_range("Extent exceeds disc geometry");
            }
        }

        static void Sort(std::vector<SectorExtent> & extents)
        {
            std::sort(extents.begin(), extents.end(), [](SectorExtent a, SectorExtent b) { return a.first < b.first; });
        }

        uint32_t sectorCount;
        std::vector<SectorExtent> arenas;
        std::vector<SectorExtent> occupied;
    };
} // namespace Ketchup

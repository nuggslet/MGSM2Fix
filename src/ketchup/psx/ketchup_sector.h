#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace Ketchup
{
    inline constexpr size_t RawSectorSize = 2352;
    inline constexpr size_t PayloadOffset = 24;
    inline constexpr size_t PayloadSize = 2048;

    class SectorBuilder;

    class SectorPlan
    {
    public:
        bool Apply(uint32_t sector, std::span<unsigned char, RawSectorSize> destination) const
        {
            const auto found = RunsOf(sector);
            if (found.empty()) {
                return false;
            }
            for (const auto & run : found) {
                std::memcpy(destination.data() + run.offset, data.data() + run.at, run.size);
            }
            return true;
        }

        size_t SectorCount() const { return index.size(); }
        size_t ByteCount() const { return byteCount; }

        void ApplyRange(uint64_t offset, std::span<unsigned char> destination) const
        {
            while (!destination.empty()) {
                if (offset / RawSectorSize > (std::numeric_limits<uint32_t>::max)()) {
                    throw std::out_of_range("Overlay read exceeds its sector address space");
                }
                const auto within = static_cast<size_t>(offset % RawSectorSize);
                const auto count = (std::min)(RawSectorSize - within, destination.size());
                for (const auto & run : RunsOf(static_cast<uint32_t>(offset / RawSectorSize))) {
                    const auto first = (std::max)(within, size_t { run.offset });
                    const auto last = (std::min)(within + count, size_t { run.offset } + run.size);
                    if (first < last) {
                        std::memcpy(destination.data() + first - within, data.data() + run.at + first - run.offset,
                            last - first);
                    }
                }
                destination = destination.subspan(count);
                offset += count;
            }
        }

        template<class Write>
        void ForEachWrite(Write write) const
        {
            for (size_t entry = 0; entry < index.size(); ++entry) {
                const auto end = entry + 1 < index.size() ? index[entry + 1].first : runs.size();
                for (auto i = index[entry].first; i < end; ++i) {
                    const auto & run = runs[i];
                    write(uint64_t { index[entry].sector } * RawSectorSize + run.offset,
                        std::span<const unsigned char>(data.data() + run.at, run.size));
                }
            }
        }

        template<class Write>
        bool ForEachNativeBlock(Write write) const
        {
            // Larger native blocks use cooked continuation, not contiguous raw offsets.
            bool applied = true;
            ForEachWrite([&](uint64_t offset, std::span<const unsigned char> bytes) {
                while (applied && !bytes.empty()) {
                    const auto count = (std::min)(PayloadSize, bytes.size());
                    applied = write(offset, bytes.first(count));
                    offset += count;
                    bytes = bytes.subspan(count);
                }
            });
            return applied;
        }

        void Reserve(size_t bytes, size_t writes)
        {
            data.reserve(bytes);
            runs.reserve(writes);
        }

        // Appends a write that starts after every earlier one and stays within one sector.
        void AppendOrdered(uint64_t offset, std::span<const unsigned char> bytes)
        {
            const auto sector = offset / RawSectorSize;
            const auto within = static_cast<size_t>(offset % RawSectorSize);
            if (bytes.empty() || bytes.size() > RawSectorSize - within
                || sector > (std::numeric_limits<uint32_t>::max)()) {
                throw std::invalid_argument("Invalid ordered sector plan write");
            }
            if (!index.empty()) {
                const auto & last = runs.back();
                if (offset < uint64_t { index.back().sector } * RawSectorSize + last.offset + last.size) {
                    throw std::invalid_argument("Unordered or overlapping sector plan write");
                }
            }
            if (index.empty() || index.back().sector != sector) {
                index.push_back({ static_cast<uint32_t>(sector), runs.size() });
            }
            if (runs.size() > index.back().first && size_t { runs.back().offset } + runs.back().size == within) {
                runs.back().size = static_cast<uint16_t>(runs.back().size + bytes.size());
            } else {
                runs.push_back({ data.size(), static_cast<uint16_t>(within), static_cast<uint16_t>(bytes.size()) });
            }
            data.insert(data.end(), bytes.begin(), bytes.end());
            byteCount += bytes.size();
        }

    private:
        // Writes are kept flat and ordered by offset, so a plan copies and frees cheaply.
        struct Run
        {
            size_t at;
            uint16_t offset, size;
        };
        struct Entry
        {
            uint32_t sector;
            size_t first;
        };

        std::span<const Run> RunsOf(uint32_t sector) const
        {
            const auto found = std::lower_bound(index.begin(), index.end(), sector,
                [](const Entry & entry, uint32_t value) { return entry.sector < value; });
            if (found == index.end() || found->sector != sector) {
                return {};
            }
            const auto end = found + 1 == index.end() ? runs.size() : (found + 1)->first;
            return std::span(runs).subspan(found->first, end - found->first);
        }

        std::vector<Entry> index;
        std::vector<Run> runs;
        std::vector<unsigned char> data;
        size_t byteCount = 0;
    };

    class SectorBuilder
    {
    public:
        bool HasConflictingWrite(uint64_t offset, std::span<const unsigned char> bytes) const
        {
            ValidateRange(offset, bytes.size());
            while (!bytes.empty()) {
                const auto within = static_cast<size_t>(offset % RawSectorSize);
                const auto count = (std::min)(RawSectorSize - within, bytes.size());
                const auto found = sectors.find(static_cast<uint32_t>(offset / RawSectorSize));
                if (found != sectors.end()) {
                    for (size_t i = 0; i < count; ++i) {
                        if (Written(found->second, within + i) && found->second.bytes[within + i] != bytes[i]) {
                            return true;
                        }
                    }
                }
                offset += count;
                bytes = bytes.subspan(count);
            }
            return false;
        }

        void AddRaw(uint64_t offset, std::span<const unsigned char> bytes)
        {
            ValidateRange(offset, bytes.size());
            while (!bytes.empty()) {
                const auto position = static_cast<size_t>(offset % RawSectorSize);
                const auto count = (std::min)(RawSectorSize - position, bytes.size());
                auto & sector = sectors[static_cast<uint32_t>(offset / RawSectorSize)];
                std::memcpy(sector.bytes.data() + position, bytes.data(), count);
                for (auto first = position; first < position + count;) {
                    const auto bit = first % 64;
                    const auto span = (std::min)(64 - bit, position + count - first);
                    sector.written[first / 64] |= (span == 64 ? ~uint64_t {} : (uint64_t { 1 } << span) - 1) << bit;
                    first += span;
                }
                bytes = bytes.subspan(count);
                offset += count;
            }
        }

        // Native blocks over 2048 bytes continue through cooked payloads,
        // unlike PPF records, which always address contiguous raw-image bytes.
        void AddNativeBlock(uint64_t offset, std::span<const unsigned char> bytes)
        {
            ValidateRange(offset, bytes.size());
            if (bytes.size() <= PayloadSize) {
                AddRaw(offset, bytes);
                return;
            }
            const auto position = static_cast<size_t>(offset % RawSectorSize);
            if (position >= PayloadOffset + PayloadSize) {
                throw std::invalid_argument("Cooked continuation starts outside the sector payload");
            }
            const auto first = (std::min)(PayloadOffset + PayloadSize - position, bytes.size());
            const auto remaining = bytes.size() - first;
            const uint64_t continuations = (remaining + PayloadSize - 1) / PayloadSize;
            if (continuations) {
                const auto finalCount = (remaining - 1) % PayloadSize + 1;
                ValidateRange((offset / RawSectorSize + continuations) * RawSectorSize + PayloadOffset, finalCount);
            }
            AddRaw(offset, bytes.first(first));
            bytes = bytes.subspan(first);
            offset = (offset / RawSectorSize + 1) * RawSectorSize + PayloadOffset;
            while (!bytes.empty()) {
                const auto count = (std::min)(PayloadSize, bytes.size());
                AddRaw(offset, bytes.first(count));
                bytes = bytes.subspan(count);
                offset += RawSectorSize;
            }
        }

        SectorPlan Finish() const
        {
            std::vector<uint32_t> order;
            order.reserve(sectors.size());
            for (const auto & [number, sector] : sectors) {
                order.push_back(number);
            }
            std::sort(order.begin(), order.end());
            SectorPlan plan;
            for (const auto number : order) {
                const auto & sector = sectors.at(number);
                size_t position = 0;
                while (position < RawSectorSize) {
                    const auto start = Next(sector, position, true);
                    if (start == RawSectorSize) {
                        break;
                    }
                    position = Next(sector, start, false);
                    plan.AppendOrdered(uint64_t { number } * RawSectorSize + start,
                        std::span(sector.bytes).subspan(start, position - start));
                }
            }
            return plan;
        }

    private:
        static void ValidateRange(uint64_t offset, size_t size)
        {
            constexpr uint64_t limit = uint64_t { std::numeric_limits<uint32_t>::max() } + 1;
            if (size == 0) {
                throw std::invalid_argument("Empty disc write");
            }
            if (offset >= limit || size > limit - offset) {
                throw std::out_of_range("Disc write exceeds the native 32-bit image address space");
            }
        }

        struct Sector
        {
            std::array<unsigned char, RawSectorSize> bytes {};
            std::array<uint64_t, (RawSectorSize + 63) / 64> written {};
        };

        static bool Written(const Sector & sector, size_t position)
        {
            return (sector.written[position / 64] >> (position % 64)) & 1;
        }

        // The first position at or after `from` whose written flag equals `value`, or RawSectorSize.
        static size_t Next(const Sector & sector, size_t from, bool value)
        {
            for (auto word = from / 64; word < sector.written.size(); ++word) {
                auto bits = value ? sector.written[word] : ~sector.written[word];
                if (word == from / 64) {
                    bits &= ~uint64_t {} << (from % 64);
                }
                if (bits) {
                    return (std::min)(RawSectorSize, word * 64 + std::countr_zero(bits));
                }
            }
            return RawSectorSize;
        }
        std::unordered_map<uint32_t, Sector> sectors;
    };

    class SectorBuffers
    {
    public:
        unsigned char *Read(size_t slot, uint32_t sector, std::span<const unsigned char, RawSectorSize> original,
            const SectorPlan & plan)
        {
            if (slot >= buffers.size()) {
                throw std::out_of_range("Invalid native sector cache slot");
            }
            auto & destination = buffers[slot];
            std::memcpy(destination.data(), original.data(), RawSectorSize);
            plan.Apply(sector, destination);
            return destination.data();
        }

    private:
        std::array<std::array<unsigned char, RawSectorSize>, 4> buffers {};
    };
} // namespace Ketchup

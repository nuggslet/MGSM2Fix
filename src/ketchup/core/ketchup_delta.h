#pragma once

#include "ketchup_checksum.h"
#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Ketchup
{
    inline constexpr size_t PatchWriteLimit = 1024 * 1024;
    inline constexpr size_t PatchByteLimit = 256 * 1024 * 1024;
    inline constexpr uint64_t DeltaImageLimit = uint64_t { 4 } << 30;
    inline constexpr size_t DeltaBufferSize = 64 * 1024;
    inline constexpr uint64_t DeltaMergeGap = 16;

    struct PatchWrite
    {
        uint64_t offset;
        std::vector<unsigned char> bytes;
    };

    struct DecodedPatch
    {
        std::vector<PatchWrite> writes;
        std::vector<unsigned char> blockCheck;
        std::optional<uint64_t> targetSize;
        bool rawImage = true;
        bool mergedGaps = false;
    };

    struct PatchSource
    {
        uint64_t size;
        std::function<void(uint64_t, std::span<unsigned char>)> read;

        void Read(uint64_t offset, std::span<unsigned char> bytes) const
        {
            if (offset > size || bytes.size() > size - offset || (!bytes.empty() && !read)) {
                throw std::out_of_range("Patch source read exceeds its image or has no reader");
            }
            if (!bytes.empty()) {
                read(offset, bytes);
            }
        }
    };

    // Sequential targets retain only changed bytes; target-copy history falls
    // through to the immutable source where an earlier output was unchanged.
    class DeltaTarget
    {
    public:
        explicit DeltaTarget(const PatchSource & source, uint64_t limit = DeltaImageLimit)
            : source(source), limit(limit)
        {
            if (limit > DeltaImageLimit || source.size > DeltaImageLimit || (source.size && !source.read)) {
                throw std::invalid_argument("Invalid delta source or image exceeds 4 GiB");
            }
        }

        uint64_t Position() const { return position; }
        uint32_t Checksum() const { return checksum.Finish(); }

        void Append(std::span<const unsigned char> bytes)
        {
            if (bytes.size() > limit - position) {
                throw std::out_of_range("Delta target exceeds the backend image limit");
            }
            while (!bytes.empty()) {
                const auto part = bytes.first((std::min)(bytes.size(), DeltaBufferSize));
                std::array<unsigned char, DeltaBufferSize> original;
                const auto available = position < source.size
                    ? static_cast<size_t>((std::min)(uint64_t { part.size() }, source.size - position))
                    : 0;
                source.Read((std::min)(position, source.size), std::span(original).first(available));
                for (size_t at = 0; at < part.size();) {
                    if (at < available && part[at] == original[at]) {
                        ++at;
                        continue;
                    }
                    const auto start = at++;
                    while (at < part.size() && (at >= available || part[at] != original[at])) {
                        ++at;
                    }
                    const auto offset = position + start;
                    auto * last = result.writes.empty() ? nullptr : &result.writes.back();
                    const auto gap = last ? offset - (last->offset + last->bytes.size()) : 0;
                    if (!last || gap > DeltaMergeGap) {
                        last = nullptr;
                    }
                    const auto count = at - start + static_cast<size_t>(last ? gap : 0);
                    if (count > PatchByteLimit - expanded) {
                        throw std::out_of_range("Delta exceeds the 256 MiB changed-byte budget");
                    }
                    if (last) {
                        // Short unchanged gaps (e.g. shifted streams) are folded in to bound the write count;
                        // ForEachChange drops them again when the writes are published.
                        const auto size = last->bytes.size();
                        if (gap) {
                            last->bytes.resize(size + static_cast<size_t>(gap));
                            source.Read(offset - gap, std::span(last->bytes).subspan(size));
                        }
                        last->bytes.insert(last->bytes.end(), part.begin() + start, part.begin() + at);
                    } else {
                        if (result.writes.size() >= PatchWriteLimit) {
                            throw std::out_of_range("Delta exceeds the decoded write-count budget");
                        }
                        result.writes.push_back({ offset, { part.begin() + start, part.begin() + at } });
                    }
                    expanded += count;
                }
                checksum.Update(part);
                position += part.size();
                bytes = bytes.subspan(part.size());
            }
        }

        void Read(uint64_t offset, std::span<unsigned char> bytes) const
        {
            if (offset > position || bytes.size() > position - offset) {
                throw std::out_of_range("Delta target copy reads unwritten bytes");
            }
            std::fill(bytes.begin(), bytes.end(), uint8_t { 0 });
            if (offset < source.size) {
                source.Read(offset,
                    bytes.first(static_cast<size_t>((std::min)(uint64_t { bytes.size() }, source.size - offset))));
            }
            const auto end = offset + bytes.size();
            auto run = std::lower_bound(result.writes.begin(), result.writes.end(), offset,
                [](const auto & write, uint64_t address) { return write.offset + write.bytes.size() <= address; });
            for (; run != result.writes.end() && run->offset < end; ++run) {
                const auto first = (std::max)(offset, run->offset);
                const auto last = (std::min)(end, run->offset + run->bytes.size());
                std::copy_n(run->bytes.begin() + static_cast<size_t>(first - run->offset),
                    static_cast<size_t>(last - first), bytes.begin() + static_cast<size_t>(first - offset));
            }
        }

        DecodedPatch Finish()
        {
            result.targetSize = position;
            result.mergedGaps = true;
            return std::move(result);
        }

    private:
        const PatchSource & source;
        DecodedPatch result;
        Crc32Hasher checksum;
        uint64_t position = 0;
        uint64_t limit;
        size_t expanded = 0;
    };

    // Delta writes can carry short unchanged gaps (see DeltaMergeGap). Those bytes must not land on top of
    // official patches or other packages, so consumers publish only the bytes that differ from the source.
    template<class Publish>
    void ForEachChange(
        const DecodedPatch & patch, const PatchWrite & write, const PatchSource & source, Publish && publish)
    {
        if (!patch.mergedGaps || !source.read || write.offset >= source.size) {
            publish(write.offset, std::span<const unsigned char>(write.bytes));
            return;
        }
        std::array<unsigned char, DeltaBufferSize> original;
        const auto covered = static_cast<size_t>((std::min)(uint64_t { write.bytes.size() }, source.size - write.offset));
        size_t start = 0;
        bool changed = false;
        for (size_t at = 0; at < write.bytes.size(); ++at) {
            if (at < covered && at % DeltaBufferSize == 0) {
                source.Read(write.offset + at,
                    std::span(original).first((std::min)(covered - at, DeltaBufferSize)));
            }
            const bool differs = at >= covered || write.bytes[at] != original[at % DeltaBufferSize];
            if (differs && !changed) {
                start = at;
            } else if (!differs && changed) {
                publish(write.offset + start, std::span(write.bytes).subspan(start, at - start));
            }
            changed = differs;
        }
        if (changed) {
            publish(write.offset + start, std::span(write.bytes).subspan(start));
        }
    }

    DecodedPatch DecodeXdelta(std::span<const unsigned char> bytes, const PatchSource & source,
        std::optional<uint64_t> expectedSize, uint64_t targetLimit = DeltaImageLimit);
} // namespace Ketchup

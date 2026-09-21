#pragma once

#include "ketchup_delta.h"

namespace Ketchup
{
    inline DecodedPatch DecodeBps(std::span<const unsigned char> bytes, const PatchSource & source,
        std::optional<uint64_t> expectedSize, uint64_t targetLimit = DeltaImageLimit)
    {
        constexpr std::array<unsigned char, 4> magic { 'B', 'P', 'S', '1' };
        if (bytes.size() < 19 || bytes.size() > PatchByteLimit
            || !std::equal(magic.begin(), magic.end(), bytes.begin())) {
            throw std::invalid_argument("Invalid BPS header or patch size");
        }
        const auto little = [&](size_t at) {
            uint32_t value = 0;
            for (size_t i = 0; i < 4; ++i) {
                value |= uint32_t { bytes[at + i] } << (i * 8);
            }
            return value;
        };
        const size_t end = bytes.size() - 12;
        if (Crc32(bytes.first(bytes.size() - 4)) != little(bytes.size() - 4)) {
            throw std::invalid_argument("BPS patch CRC32 mismatch");
        }
        size_t at = 4;
        const auto number = [&] {
            uint64_t value = 0, shift = 1;
            for (;;) {
                if (at == end) {
                    throw std::invalid_argument("Truncated BPS integer");
                }
                const auto byte = bytes[at++];
                const uint64_t low = byte & 127;
                if (low > ((std::numeric_limits<uint64_t>::max)() - value) / shift) {
                    throw std::out_of_range("BPS integer overflows");
                }
                value += low * shift;
                if (byte & 128) {
                    return value;
                }
                if (shift > (std::numeric_limits<uint64_t>::max)() >> 7) {
                    throw std::out_of_range("BPS integer shift overflows");
                }
                shift <<= 7;
                if (value > (std::numeric_limits<uint64_t>::max)() - shift) {
                    throw std::out_of_range("BPS integer overflows");
                }
                value += shift;
            }
        };
        const auto sourceSize = number(), targetSize = number(), metadata = number();
        DeltaTarget target(source, targetLimit);
        if (sourceSize != source.size) {
            throw std::invalid_argument("BPS source size mismatch");
        }
        if (targetSize > targetLimit || (expectedSize && targetSize != *expectedSize)) {
            throw std::invalid_argument("BPS target size is unsupported by this backend");
        }
        if (metadata > end - at) {
            throw std::invalid_argument("Truncated BPS metadata");
        }
        at += static_cast<size_t>(metadata);
        std::array<unsigned char, DeltaBufferSize> buffer {};
        Crc32Hasher sourceChecksum;
        for (uint64_t offset = 0; offset < source.size;) {
            const auto count = static_cast<size_t>((std::min)(uint64_t { buffer.size() }, source.size - offset));
            source.Read(offset, std::span(buffer).first(count));
            sourceChecksum.Update(std::span(buffer).first(count));
            offset += count;
        }
        if (sourceChecksum.Finish() != little(end)) {
            throw std::invalid_argument("BPS source CRC32 mismatch");
        }
        uint64_t sourceRelative = 0, targetRelative = 0;
        const auto relative = [&](uint64_t & position) {
            const auto value = number(), distance = value >> 1;
            if (value & 1) {
                if (distance > position) {
                    throw std::out_of_range("BPS relative copy precedes its image");
                }
                position -= distance;
            } else {
                if (distance > DeltaImageLimit - position) {
                    throw std::out_of_range("BPS relative copy overflows its image");
                }
                position += distance;
            }
        };
        size_t actions = 0;
        while (target.Position() < targetSize) {
            if (++actions > PatchWriteLimit) {
                throw std::out_of_range("BPS action-count budget exceeded");
            }
            const auto action = number();
            const auto mode = action & 3;
            auto remaining = (action >> 2) + 1;
            if (remaining > targetSize - target.Position()) {
                throw std::invalid_argument("BPS action exceeds the target");
            }
            if (mode == 1) {
                if (remaining > end - at) {
                    throw std::invalid_argument("Truncated BPS literal");
                }
                target.Append(bytes.subspan(at, static_cast<size_t>(remaining)));
                at += static_cast<size_t>(remaining);
                continue;
            }
            auto from = target.Position();
            if (mode == 2) {
                relative(sourceRelative);
                from = sourceRelative;
            }
            if (mode == 3) {
                relative(targetRelative);
                from = targetRelative;
                if (from >= target.Position()) {
                    throw std::invalid_argument("BPS target copy reads unwritten bytes");
                }
            }
            if (mode != 3 && (from > source.size || remaining > source.size - from)) {
                throw std::out_of_range("BPS source copy exceeds its image");
            }
            while (remaining) {
                const auto count = static_cast<size_t>((std::min)(uint64_t { buffer.size() }, remaining));
                auto part = std::span(buffer).first(count);
                if (mode == 3) {
                    const auto distance = target.Position() - from;
                    const auto initial = static_cast<size_t>((std::min)(uint64_t { count }, distance));
                    target.Read(from, part.first(initial));
                    for (size_t copied = initial; copied < count;) {
                        const auto more = (std::min)(copied, count - copied);
                        std::copy_n(part.begin(), more, part.begin() + copied);
                        copied += more;
                    }
                } else {
                    source.Read(from, part);
                }
                target.Append(part);
                from += count;
                remaining -= count;
            }
            if (mode == 2) {
                sourceRelative = from;
            }
            if (mode == 3) {
                targetRelative = from;
            }
        }
        if (at != end) {
            throw std::invalid_argument("Trailing BPS actions");
        }
        if (target.Checksum() != little(end + 4)) {
            throw std::invalid_argument("BPS target CRC32 mismatch");
        }
        return target.Finish();
    }
} // namespace Ketchup

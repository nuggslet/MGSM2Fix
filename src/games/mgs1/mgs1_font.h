#pragma once

#include "ketchup_source.h"
#include <optional>

namespace MGS1Font
{
    struct WidthEdit
    {
        char character;
        unsigned before, after;
    };

    inline std::optional<WidthEdit> BitmapWidthEdit(
        uint64_t offset, std::span<const unsigned char> patch, const Ketchup::RawSectorReader & read)
    {
        using namespace Ketchup;
        if (patch.size() != 1) {
            return {};
        }
        const auto within = offset % RawSectorSize;
        if (within < PayloadOffset || within >= PayloadOffset + PayloadSize) {
            return {};
        }
        if (offset / RawSectorSize > UINT32_MAX) {
            throw std::out_of_range("Font patch exceeds raw sector addressing");
        }

        // 96 ASCII descriptors follow the two big-endian font.res header words.
        constexpr std::array<unsigned char, 8> header { 0, 0, 1, 0x88, 0, 0, 9, 2 };
        constexpr uint64_t lastDescriptor = 8 + 95 * 4;
        const uint64_t target = offset / RawSectorSize * PayloadSize + within - PayloadOffset;
        const uint64_t first = target > lastDescriptor ? target - lastDescriptor : 0;
        std::vector<unsigned char> window(static_cast<size_t>(target - first + 1));
        for (size_t done = 0; done < window.size();) {
            const auto position = first + done;
            const auto sector = read(static_cast<uint32_t>(position / PayloadSize));
            const auto start = static_cast<size_t>(position % PayloadSize);
            const auto count = (std::min)(window.size() - done, PayloadSize - start);
            std::copy_n(sector.begin() + PayloadOffset + start, count, window.begin() + done);
            done += count;
        }
        for (size_t at = 0; at + header.size() <= window.size(); ++at) {
            if (!std::equal(header.begin(), header.end(), window.begin() + at)) {
                continue;
            }
            const auto relative = window.size() - 1 - at;
            if (relative < 8 || relative > lastDescriptor || (relative - 8) % 4) {
                continue;
            }
            const unsigned before = window.back() & 15, after = patch[0] & 15;
            if (before != after) {
                return WidthEdit { static_cast<char>(32 + (relative - 8) / 4), before, after };
            }
        }
        return {};
    }
} // namespace MGS1Font

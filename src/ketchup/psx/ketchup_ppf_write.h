#pragma once

#include "ketchup_ppf.h"
#include "ketchup_sector.h"

#include <string_view>

namespace Ketchup
{
    inline std::vector<unsigned char> EncodePpf3(const SectorPlan & plan, std::span<const unsigned char> sourceBlock,
        std::string_view description = RelocationDescription)
    {
        if (sourceBlock.size() != 1024) {
            throw std::invalid_argument("PPF3 output requires an original source block check");
        }
        if (description.size() > 50) {
            throw std::invalid_argument("PPF3 description exceeds 50 bytes");
        }
        std::vector<unsigned char> bytes(60);
        constexpr std::string_view magic = "PPF30";
        std::copy(magic.begin(), magic.end(), bytes.begin());
        bytes[5] = 2;
        std::copy(description.begin(), description.end(), bytes.begin() + 6);
        bytes[57] = 1;
        bytes.insert(bytes.end(), sourceBlock.begin(), sourceBlock.end());
        plan.ForEachWrite([&](uint64_t offset, std::span<const unsigned char> data) {
            while (!data.empty()) {
                const auto count = (std::min)(size_t { 255 }, data.size());
                for (size_t i = 0; i < 8; ++i) {
                    bytes.push_back(static_cast<unsigned char>(offset >> (8 * i)));
                }
                bytes.push_back(static_cast<unsigned char>(count));
                bytes.insert(bytes.end(), data.begin(), data.begin() + count);
                offset += count;
                data = data.subspan(count);
            }
        });
        return bytes;
    }
} // namespace Ketchup

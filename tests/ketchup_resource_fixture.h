#pragma once

#include "ketchup_resource.h"

namespace KetchupTests
{
    using namespace Ketchup;
    using Resources::Put;
    using Resources::Padded;

    inline std::vector<unsigned char> Cover()
    {
        std::vector<unsigned char> pcx(128);
        Put(pcx, 0, 0x0801050A);
        Put(pcx, 8, 159, 2);
        Put(pcx, 10, 163, 2);
        pcx[65] = 1;
        Put(pcx, 66, 160, 2);
        Put(pcx, 74, 12345, 2);
        Put(pcx, 76, 9, 2);
        for (size_t left = 160 * 164; left;)
        {
            const auto count = (std::min)(left, size_t{62});
            pcx.push_back(static_cast<unsigned char>(0xC0 + count));
            pcx.push_back(32);
            left -= count;
        }
        pcx.push_back(12);
        for (size_t i = 0; i < 256; ++i)
            for (size_t channel = 0; channel < 3; ++channel) pcx.push_back(static_cast<unsigned char>(i));
        pcx.resize((pcx.size() + 3) / 4 * 4);
        return pcx;
    }

    inline std::vector<unsigned char> FourBit()
    {
        std::vector<unsigned char> pcx(128);
        Put(pcx, 0, 0x0101050A);
        Put(pcx, 8, 7, 2);
        Put(pcx, 10, 1, 2);
        pcx[65] = 4;
        Put(pcx, 66, 2, 2);
        Put(pcx, 74, 12345, 2);
        Put(pcx, 76, 8, 2);
        pcx.insert(pcx.end(), {0xC8, 0, 0xC8, 0});
        return pcx;
    }

    inline void Append(std::vector<unsigned char> &dar, uint32_t id, std::span<const unsigned char> bytes)
    {
        const auto at = dar.size();
        dar.resize(at + 8);
        Put(dar, at, id, 2);
        Put(dar, at + 2, 'p', 2);
        Put(dar, at + 4, static_cast<uint32_t>(bytes.size()));
        dar.insert(dar.end(), bytes.begin(), bytes.end());
    }

    inline std::vector<unsigned char> Kmd(size_t faces = 1)
    {
        std::vector<unsigned char> bytes(152 + 18 * faces + (faces % 2 ? 2 : 0));
        Put(bytes, 0, 1);
        Put(bytes, 4, 1);
        Put(bytes, 36, static_cast<uint32_t>(faces));
        Put(bytes, 76, UINT32_MAX);
        Put(bytes, 84, 3);
        Put(bytes, 88, 120);
        Put(bytes, 92, 144);
        Put(bytes, 96, 1);
        const auto normal = 144 + 4 * faces;
        Put(bytes, 100, static_cast<uint32_t>(normal));
        Put(bytes, 104, static_cast<uint32_t>(normal + 8));
        Put(bytes, 108, static_cast<uint32_t>(normal + 8 + 4 * faces));
        Put(bytes, 112, static_cast<uint32_t>(normal + 8 + 12 * faces));
        for (size_t i = 0; i < faces; ++i) Put(bytes, 144 + i * 4, 0x02020100);
        return bytes;
    }

    inline std::vector<unsigned char> Fixture()
    {
        std::vector<unsigned char> dar;
        const std::array<unsigned char, 4> before {1, 2, 3, 4}, after {5, 6, 7, 8};
        Append(dar, 0x1234, before);
        Append(dar, 0xE625, Cover());
        Append(dar, 0x5678, after);
        std::vector<unsigned char> stage(PayloadSize);
        stage[0] = 1;
        constexpr std::array<unsigned char, 9> modes {'s', 'n', 'c', 'c', 'c', 'c', 'c', 's', 's'};
        constexpr std::array<unsigned char, 9> extensions {'b', 'd', 'k', 'l', 'h', 'g', 0xFF, 'w', 'e'};
        constexpr std::array<uint32_t, 9> sizes {31, 0, 0, 4, 8, 16, 32, 64, 13};
        for (size_t i = 0; i < modes.size(); ++i)
        {
            stage[4 + i * 8 + 2] = modes[i];
            stage[4 + i * 8 + 3] = extensions[i];
            Put(stage, 4 + i * 8 + 4, sizes[i]);
        }
        Put(stage, 16, static_cast<uint32_t>(dar.size()));
        for (const auto i : {0u, 1u, 6u, 7u, 8u})
        {
            const auto offset = stage.size();
            const size_t size = i == 1 ? dar.size() : sizes[i];
            stage.resize(offset + Padded(size), i == 1 ? 0 : static_cast<unsigned char>(0xA0 + i));
            if (i == 1) std::copy(dar.begin(), dar.end(), stage.begin() + offset);
        }
        Put(stage, 2, static_cast<uint32_t>(stage.size() / PayloadSize), 2);
        return stage;
    }
}

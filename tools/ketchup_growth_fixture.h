#pragma once

#include "ketchup_resource.h"

namespace Ketchup::GrowthFixture
{
    using Resources::Read;
    using Resources::Put;
    using Resources::Padded;

    inline std::vector<unsigned char> GrowCover(std::span<const unsigned char> pcx)
    {
        constexpr size_t width = 160, height = 164, pixels = width * height;
        const auto layout = Resources::InspectPcx(pcx);
        if (!layout.eightBit || Read(pcx, 4) != 0 || layout.width != width || layout.height != height)
            throw std::invalid_argument("G02 requires the expected 160x164 8-bit MG1 cover PCX");
        std::vector<unsigned char> raster;
        raster.reserve(pixels);
        size_t at = 128;
        while (at < layout.dataEnd)
        {
            const auto run = Resources::ReadPcxRun(pcx, at);
            raster.insert(raster.end(), run.count, run.value);
        }
        const auto palette = pcx.subspan(at, 769);
        std::vector<unsigned char> gray;
        for (size_t i = 0; i < 256; ++i)
        {
            const auto rgb = palette.subspan(1 + i * 3, 3);
            if (rgb[0] == rgb[1] && rgb[1] == rgb[2]
                && std::none_of(gray.begin(), gray.end(), [&](auto index) {
                    return palette[1 + size_t{index} * 3] == rgb[0];
                }))
                gray.push_back(static_cast<unsigned char>(i));
        }
        std::sort(gray.begin(), gray.end(), [&](auto a, auto b) {
            return palette[1 + size_t{a} * 3] < palette[1 + size_t{b} * 3];
        });
        if (gray.size() < 16)
            throw std::invalid_argument("G02 cover needs sixteen distinct grayscale palette colors");
        std::array<unsigned char, 16> ramp;
        for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = gray[i * (gray.size() - 1) / 15];
        uint32_t state = 0x4B325632;
        for (size_t y = 80; y < 156; ++y)
            for (size_t x = 8; x < 152; ++x)
            {
                state ^= state << 13;
                state ^= state >> 17;
                state ^= state << 5;
                raster[y * width + x] = y >= 100 ? ramp[state & 15] : ramp[0];
                if (x == 8 || x == 151 || y == 80 || y == 155)
                    raster[y * width + x] = ramp[15];
            }
        constexpr std::array<std::array<unsigned char, 7>, 7> label {{
            {{17, 18, 20, 24, 20, 18, 17}}, // K
            {{14, 17, 1, 2, 4, 8, 31}},     // 2
            {{0, 0, 0, 0, 0, 0, 0}},
            {{14, 17, 16, 23, 17, 17, 14}}, // G
            {{30, 17, 17, 30, 20, 18, 17}}, // R
            {{14, 17, 17, 17, 17, 17, 14}}, // O
            {{17, 17, 17, 21, 21, 21, 10}}  // W
        }};
        for (size_t letter = 0; letter < label.size(); ++letter)
            for (size_t y = 0; y < 7; ++y)
                for (size_t x = 0; x < 5; ++x)
                    if (label[letter][y] & (16 >> x))
                        for (size_t dy = 0; dy < 2; ++dy)
                            for (size_t dx = 0; dx < 2; ++dx)
                                raster[(84 + y * 2 + dy) * width + 38 + letter * 12 + x * 2 + dx] = ramp[15];
        std::vector<unsigned char> output(pcx.begin(), pcx.begin() + 128);
        Resources::AppendPcxRle(output, raster);
        output.insert(output.end(), palette.begin(), palette.end());
        output.resize((output.size() + 3) / 4 * 4);
        if (output.size() <= pcx.size())
            throw std::invalid_argument("G02 texture edit did not grow the resource");
        return output;
    }

    inline std::vector<unsigned char> GrowDar(std::span<const unsigned char> dar)
    {
        constexpr Resources::ResourceKey key {0xE625, 'p'};
        const auto entry = Resources::FindDar(dar, key);
        const auto original = dar.subspan(entry.header + 8, entry.size);
        return Resources::ReplaceDar(dar, key, Sha256Of(original), GrowCover(original));
    }

    inline std::vector<unsigned char> Build(std::span<const unsigned char> stage)
    {
        const Resources::StageResources source({stage.begin(), stage.end()});
        constexpr std::array<std::array<unsigned char, 2>, 9> tags {{
            {{'s', 'b'}}, {{'n', 'd'}}, {{'c', 'k'}}, {{'c', 'l'}}, {{'c', 'h'}},
            {{'c', 'g'}}, {{'c', 0xFF}}, {{'s', 'w'}}, {{'s', 'e'}}
        }};
        if (source.Tags().size() != tags.size())
            throw std::invalid_argument("Unexpected G02 stage tag count");
        for (size_t i = 0; i < tags.size(); ++i)
        {
            if (source.Tags()[i].mode != tags[i][0] || source.Tags()[i].extension != tags[i][1])
                throw std::invalid_argument("G02 requires the known Previous Operations tag layout");
        }
        constexpr Resources::DarSelector selector {1, {0xE625, 'p'}};
        const auto original = source.Export(selector);
        const auto output = source.Replace(selector, Sha256Of(original), GrowCover(original));
        if (output.size() <= stage.size())
            throw std::invalid_argument("G02 did not genuinely grow the stage");
        return output;
    }
}

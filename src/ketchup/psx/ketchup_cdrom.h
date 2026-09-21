#pragma once

#include "ketchup_sector.h"

namespace Ketchup
{
    // Mode 2 Form 1 algebra shared with tools/integral-english/cdecc.py.
    inline std::array<unsigned char, RawSectorSize - PayloadOffset - PayloadSize> Mode2Form1Parity(
        std::span<const unsigned char, RawSectorSize> input)
    {
        if (input[15] != 2 || (input[18] & 0x20)) {
            throw std::invalid_argument("Parity recognition requires a Mode 2 Form 1 sector");
        }
        struct Tables
        {
            std::array<unsigned char, 256> forward {}, backward {};
            std::array<uint32_t, 256> edc {};
            Tables()
            {
                for (uint32_t i = 0; i < 256; ++i) {
                    const auto next = static_cast<unsigned char>((i << 1) ^ (i & 0x80 ? 0x11D : 0));
                    forward[i] = next;
                    backward[i ^ next] = static_cast<unsigned char>(i);
                    auto value = i;
                    for (int bit = 0; bit < 8; ++bit) {
                        value = (value >> 1) ^ (value & 1 ? 0xD8018001u : 0);
                    }
                    edc[i] = value;
                }
            }
        };
        static const Tables tables;
        std::array<unsigned char, RawSectorSize> bytes;
        std::copy(input.begin(), input.end(), bytes.begin());
        uint32_t edc = 0;
        for (size_t i = 16; i < PayloadOffset + PayloadSize; ++i) {
            edc = (edc >> 8) ^ tables.edc[(edc ^ bytes[i]) & 0xFF];
        }
        for (size_t i = 0; i < 4; ++i) {
            bytes[2072 + i] = static_cast<unsigned char>(edc >> (8 * i));
        }
        std::fill(bytes.begin() + 12, bytes.begin() + 16, static_cast<unsigned char>(0));
        const auto parity = [&](size_t majorCount, size_t minorCount, size_t majorMult, size_t minorInc,
                                size_t destination) {
            const auto size = majorCount * minorCount;
            for (size_t major = 0; major < majorCount; ++major) {
                auto index = (major >> 1) * majorMult + (major & 1);
                unsigned char a = 0, b = 0;
                for (size_t minor = 0; minor < minorCount; ++minor) {
                    const auto value = bytes[12 + index];
                    a = tables.forward[a ^ value];
                    b ^= value;
                    index = (index + minorInc) % size;
                }
                a = tables.backward[tables.forward[a] ^ b];
                bytes[destination + major] = a;
                bytes[destination + major + majorCount] = a ^ b;
            }
        };
        parity(86, 24, 2, 86, 2076);
        parity(52, 43, 86, 88, 2248);
        std::array<unsigned char, RawSectorSize - PayloadOffset - PayloadSize> result;
        std::copy(bytes.begin() + PayloadOffset + PayloadSize, bytes.end(), result.begin());
        return result;
    }
} // namespace Ketchup

#pragma once

#include "ketchup_package.h"

namespace KetchupCartridgeTests
{
    using Bytes = std::vector<unsigned char>;

    inline void Number(Bytes &bytes, uint64_t value)
    {
        for (;;)
        {
            const auto low = static_cast<unsigned char>(value & 127);
            value >>= 7;
            bytes.push_back(static_cast<unsigned char>(low | (value ? 0 : 128)));
            if (!value) return;
            --value;
        }
    }

    inline void Little(Bytes &bytes, uint32_t value)
    {
        for (size_t at = 0; at < 4; ++at) bytes.push_back(static_cast<unsigned char>(value >> (at * 8)));
    }

    template<class Map>
    Bytes Bps(const Bytes &source, const Bytes &target, Map mapped)
    {
        Bytes bytes {'B', 'P', 'S', '1'};
        Number(bytes, source.size());
        Number(bytes, target.size());
        Number(bytes, 0);
        int64_t cursor = 0;
        for (size_t at = 0; at < target.size();)
        {
            size_t from = mapped(at), length = 0;
            while (at + length < target.size() && mapped(at + length) == from + length
                && from + length < source.size() && source[from + length] == target[at + length]) ++length;
            if (!length)
            {
                Number(bytes, 1);
                bytes.push_back(target[at++]);
                continue;
            }
            Number(bytes, (uint64_t{length - 1} << 2) | (from == at ? 0 : 2));
            if (from != at)
            {
                const auto delta = static_cast<int64_t>(from) - cursor;
                Number(bytes, static_cast<uint64_t>(delta < 0 ? -delta : delta) * 2 + (delta < 0 ? 1 : 0));
                cursor = static_cast<int64_t>(from + length);
            }
            at += length;
        }
        Little(bytes, Ketchup::Crc32(source));
        Little(bytes, Ketchup::Crc32(target));
        Little(bytes, Ketchup::Crc32(bytes));
        return bytes;
    }

    inline Bytes Ips(uint32_t offset, unsigned char value)
    {
        return {'P', 'A', 'T', 'C', 'H', static_cast<unsigned char>(offset >> 16),
            static_cast<unsigned char>(offset >> 8), static_cast<unsigned char>(offset),
            0, 1, value, 'E', 'O', 'F'};
    }
}

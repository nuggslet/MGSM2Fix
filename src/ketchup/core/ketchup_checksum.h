#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Ketchup
{
    class Crc32Hasher
    {
    public:
        void Update(std::span<const unsigned char> bytes)
        {
            static constexpr auto table = [] {
                std::array<uint32_t, 256> result {};
                for (uint32_t i = 0; i < result.size(); ++i) {
                    auto value = i;
                    for (size_t bit = 0; bit < 8; ++bit) {
                        value = (value >> 1) ^ (0xEDB88320u & (0u - (value & 1)));
                    }
                    result[i] = value;
                }
                return result;
            }();
            for (const auto byte : bytes) {
                value = table[(value ^ byte) & 255] ^ (value >> 8);
            }
        }

        uint32_t Finish() const { return ~value; }

    private:
        uint32_t value = 0xFFFFFFFF;
    };

    inline uint32_t Crc32(std::span<const unsigned char> bytes)
    {
        Crc32Hasher hash;
        hash.Update(bytes);
        return hash.Finish();
    }
} // namespace Ketchup

#pragma once

#include "m2hook.h"
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <string>
#include <string_view>
#include <cstring>
#include <charconv>
#include <cmath>
#include <spdlog/spdlog.h>

namespace PSXDither
{
    constexpr uint32_t ControlFlag = 0x04000000;

    inline uintptr_t Find(const M2Hook &hooks, const char *signature, ptrdiff_t offset, const char *label)
    {
        const auto address = hooks.Find(signature, offset, label);
        if (!address) throw std::exception {};
        return address;
    }

    inline uintptr_t Relative(const M2Hook &hooks, uintptr_t instruction, size_t displacement, size_t length)
    {
        if (!hooks.Contains(instruction, length)) {
            spdlog::debug("[PSX] [Dithering] Shader instruction is outside the game executable.");
            throw std::exception {};
        }

        int32_t value;
        std::memcpy(&value, reinterpret_cast<const void *>(instruction + displacement), sizeof(value));
        const auto address = instruction + length + value;
        if (!hooks.Contains(address, 1)) {
            spdlog::debug("[PSX] [Dithering] Shader reference is outside the game executable.");
            throw std::exception {};
        }

        return address;
    }

    inline std::string_view Source(const M2Hook &hooks, uintptr_t address)
    {
        if (!hooks.Contains(address, 1)) {
            spdlog::debug("[PSX] [Dithering] Shader source is outside the game executable.");
            throw std::exception {};
        }

        const auto remaining = hooks.ModuleSize() - (address - reinterpret_cast<uintptr_t>(hooks.ModuleAddress()));
        const auto *text = reinterpret_cast<const char *>(address);
        const auto *end = static_cast<const char *>(std::memchr(text, 0, remaining));
        if (!end) {
            spdlog::debug("[PSX] [Dithering] Shader source is unterminated.");
            throw std::exception {};
        }

        return { text, static_cast<size_t>(end - text) };
    }

    constexpr uint32_t PackPhase(uint32_t clut, uint32_t drawOffset)
    {
        return (clut & ~0x3C00) | ((drawOffset & 3) << 10) | (((drawOffset >> 11) & 3) << 12);
    }

    inline void ReplaceOnce(std::string &source, std::string_view anchor, std::string_view replacement)
    {
        const auto position = source.find(anchor);
        if (position == std::string::npos || source.find(anchor, position + anchor.size()) != std::string::npos)
        {
            spdlog::debug("[PSX] [Dithering] Shader source does not match the expected code: `{}`.", anchor);
            throw std::exception {};
        }
        source.replace(position, anchor.size(), replacement);
    }

    inline std::string ScaleLiteral(float scale)
    {
        if (!std::isfinite(scale) || scale <= 0.0f || scale > 4.0f)
        {
            throw std::runtime_error("DitheringScale must be greater than 0 and at most 4");
        }

        char buffer[64];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), scale, std::chars_format::scientific);
        if (result.ec != std::errc {}) {
            throw std::runtime_error("DitheringScale could not be read");
        }

        return { buffer, result.ptr };
    }

    constexpr uint16_t MergeDrawMode(uint16_t previous, uint16_t page)
    {
        return (previous & ~0x09FF) | (page & 0x09FF);
    }

    constexpr bool Eligible(uint32_t command)
    {
        const auto primitive = command >> 29;
        switch (primitive)
        {
            case 2: return true;
		    case 1:
                if (command & 0x10000000) return true;
                return (command & 0x05000000) == 0x04000000;
            default: return false;
        }
    }

    constexpr int Matrix[4][4] = {
        { -4,  0, -3,  1 },
        {  2, -2,  3, -1 },
        { -3,  1, -4,  0 },
        {  3, -1,  2, -2 }
    };

    constexpr int Quantize(int channel, unsigned x, unsigned y, bool enabled)
    {
        const int value = channel + (enabled ? Matrix[y & 3][x & 3] : 0);
        return (value < 0 ? 0 : value > 255 ? 255 : value) >> 3;
    }

    static_assert(MergeDrawMode(0x3600, 0xFFFF) == 0x3FFF);
    static_assert(MergeDrawMode(0x0200, 0)      == 0x0200);
    static_assert(!Eligible(0x20000000) &&  Eligible(0x30000000));
    static_assert( Eligible(0x24000000) && !Eligible(0x25000000));
    static_assert( Eligible(0x40000000) &&  Eligible(0x50000000));
    static_assert(!Eligible(0x64000000) && !Eligible(0x02000000));
    static_assert(Quantize(128, 0, 0, true) == 15);
    static_assert(Quantize(128, 1, 0, true) == 16);
    static_assert(Quantize(0,   0, 0, true) == 0);
    static_assert(Quantize(255, 2, 1, true) == 31);
}

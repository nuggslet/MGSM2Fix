#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace Ketchup::SNES
{
    inline uint16_t Checksum(std::span<const unsigned char> bytes, size_t headerStart = 0x7FC0)
    {
        if (headerStart > bytes.size() || bytes.size() - headerStart < 0x20 || !std::has_single_bit(bytes.size())) {
            throw std::invalid_argument("SNES checksum requires a power-of-two image with a complete header");
        }
        uint16_t sum = 0x1FE;
        for (size_t at = 0; at < bytes.size(); ++at) {
            if (at < headerStart + 0x1C || at > headerStart + 0x1F) {
                sum = static_cast<uint16_t>(sum + bytes[at]);
            }
        }
        return sum;
    }

    inline bool Header(std::span<const unsigned char> bytes, size_t base)
    {
        if (base > bytes.size() || bytes.size() - base < 0x8000) {
            return false;
        }
        const auto header = bytes.subspan(base + 0x7FC0, 0x40);
        for (size_t at = 0; at < 20; ++at) {
            if (header[at] < 0x20 || (header[at] > 0x7E && header[at] < 0xA1) || header[at] >= 0xE0) {
                return false;
            }
        }
        const auto mode = header[0x15] & 0xF0;
        return (mode == 0x20 || mode == 0x30 || !header[0x15]) && header[0x3D] >= 0x80 && header[0x18] < 8;
    }

    inline void ValidateLoROM(std::span<const unsigned char> bytes, bool checkChecksum, bool forceLoROM = false)
    {
        if (bytes.size() < 0x8000 || !std::has_single_bit(bytes.size())) {
            throw std::invalid_argument("SNES LoROM requires a power-of-two image with a complete header");
        }
        // M2 also probes HiROM and half-image interleaving headers.
        if (!forceLoROM && (!Header(bytes, 0) || Header(bytes, 0x8000) || Header(bytes, bytes.size() / 2))) {
            throw std::invalid_argument("SNES output must identify unambiguously as non-interleaved LoROM");
        }
        if (bytes[0x7FD7] != std::countr_zero(bytes.size()) - 10) {
            throw std::invalid_argument("SNES ROM-size header does not match the image");
        }
        if (checkChecksum) {
            const auto sum = Checksum(bytes);
            const auto complement = static_cast<uint16_t>(sum ^ 0xFFFF);
            if ((bytes[0x7FDC] | (unsigned { bytes[0x7FDD] } << 8)) != complement
                || (bytes[0x7FDE] | (unsigned { bytes[0x7FDF] } << 8)) != sum) {
                throw std::invalid_argument("Expanded SNES image requires valid checksums");
            }
        }
    }
} // namespace Ketchup::SNES

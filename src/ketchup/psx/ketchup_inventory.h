#pragma once

#include "ketchup_sector.h"
#include "ketchup_sha256.h"
#include "ketchup_ppf_write.h"
#include <string_view>

namespace Ketchup
{
    inline constexpr std::string_view InventoryDescription = "Ketchup native inventory highp=";
    inline constexpr size_t InventoryByteLimit = 256 * 1024 * 1024;

    inline std::array<std::string, 2> UnpatchedInventoryHashes(std::span<const unsigned char> block)
    {
        return { Sha256Of(EncodePpf3({}, block, std::string(InventoryDescription) + "0")),
            Sha256Of(EncodePpf3({}, block, std::string(InventoryDescription) + "1")) };
    }

    struct NativePatchView
    {
        uint32_t offset;
        uint32_t firstSector;
        uint32_t firstSpan;
        uint32_t sectorCount;
        bool highp;
        std::span<const unsigned char> bytes;
    };

    inline std::string NativeInventoryIdentity(
        std::span<const NativePatchView> patches, bool highp, const std::string & ramIdentity)
    {
        Sha256Hasher hash;
        hash.Update(std::span(reinterpret_cast<const unsigned char *>(ramIdentity.data()), ramIdentity.size()));
        const std::array<unsigned char, 1> condition { static_cast<unsigned char>(highp) };
        hash.Update(condition);
        for (const auto & patch : patches) {
            const std::array<uint64_t, 6> values { patch.offset, patch.firstSector, patch.firstSpan, patch.sectorCount,
                patch.highp, patch.bytes.size() };
            std::array<unsigned char, 48> fields;
            for (size_t field = 0; field < values.size(); ++field) {
                for (size_t byte = 0; byte < 8; ++byte) {
                    fields[field * 8 + byte] = static_cast<unsigned char>(values[field] >> (byte * 8));
                }
            }
            hash.Update(fields);
            hash.Update(patch.bytes);
        }
        return hash.Finish();
    }

    inline SectorPlan CompileNativeInventory(
        std::span<const NativePatchView> patches, bool highp, const SectorPlan & overlay)
    {
        SectorBuilder builder;
        size_t total = 0;
        for (const auto & patch : patches) {
            if (patch.bytes.empty() || patch.bytes.size() > InventoryByteLimit - total) {
                throw std::invalid_argument("Native inventory exceeds its byte budget or has an empty patch");
            }
            total += patch.bytes.size();
            const auto within = patch.offset % RawSectorSize;
            size_t first = patch.bytes.size();
            uint64_t count = 1;
            if (first > PayloadSize) {
                if (within >= PayloadOffset + PayloadSize) {
                    throw std::invalid_argument("Native cooked patch starts outside its payload");
                }
                first = (std::min)(first, PayloadOffset + PayloadSize - within);
                count += (patch.bytes.size() - first + PayloadSize - 1) / PayloadSize;
            }
            if (first > RawSectorSize - within || patch.firstSector != patch.offset / RawSectorSize
                || patch.firstSpan != first || patch.sectorCount != count) {
                throw std::invalid_argument("Native descriptor layout does not match the inspected reader");
            }
            if (patch.highp && !highp) {
                continue;
            }
            builder.AddNativeBlock(patch.offset, patch.bytes);
        }
        if (overlay.ByteCount() > InventoryByteLimit - total) {
            throw std::invalid_argument("Combined native inventory exceeds its byte budget");
        }
        overlay.ForEachWrite(
            [&](uint64_t offset, std::span<const unsigned char> bytes) { builder.AddRaw(offset, bytes); });
        return builder.Finish();
    }
} // namespace Ketchup

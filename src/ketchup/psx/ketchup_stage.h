#pragma once

#include "ketchup_layout.h"
#include "ketchup_sector.h"
#include "ketchup_types.h"

#include <set>

namespace Ketchup
{
    struct StageReplacement
    {
        size_t directoryField;
        uint32_t expectedRelativeSector;
        uint32_t originalSectorCount;
        std::vector<unsigned char> bytes;
    };

    struct StagePlacement
    {
        size_t directoryField;
        SectorExtent original;
        SectorExtent replacement;
    };

    struct StageRelocationPlan
    {
        SectorPlan sectors;
        std::vector<StagePlacement> placements;
    };

    // Inputs are a caller-verified directory-table snapshot (not its stage
    // payloads) and complete usage inventory, including allocated zero sectors.
    // This compiler neither opens an image nor publishes an active runtime plan.
    inline StageRelocationPlan CompileStageRelocations(uint32_t imageSectors, uint32_t directoryLba,
        std::span<const unsigned char> directory, std::span<const SectorExtent> approvedArenas,
        std::span<const SectorExtent> occupied, std::span<const RawWriteRange> existingWrites,
        std::span<const StageReplacement> stages, bool reclaimSources = false)
    {
        constexpr uint64_t nativeLimit = uint64_t { 1 } << 32;
        if (imageSectors == 0 || imageSectors > nativeLimit / RawSectorSize) {
            throw std::out_of_range("Disc geometry exceeds complete native raw sectors");
        }
        const uint64_t imageBytes = uint64_t { imageSectors } * RawSectorSize;
        const auto read32 = [](std::span<const unsigned char> bytes, size_t position) {
            uint32_t value = 0;
            for (size_t i = 0; i < 4; ++i) {
                value |= uint32_t { bytes[position + i] } << (8 * i);
            }
            return value;
        };
        if (directory.size() < 16) {
            throw std::invalid_argument("Truncated stage directory");
        }
        const uint64_t tableEnd = uint64_t { read32(directory, 0) } + 12;
        if (tableEnd < 16 || tableEnd > directory.size()) {
            throw std::invalid_argument("Invalid stage-directory table size");
        }
        const uint64_t directorySectors = directory.size() / PayloadSize + (directory.size() % PayloadSize != 0);
        if (directoryLba >= imageSectors || directorySectors > imageSectors - directoryLba) {
            throw std::out_of_range("Stage-directory snapshot exceeds disc geometry");
        }

        SectorAllocator allocator(imageSectors, approvedArenas, occupied);
        if (directoryLba) {
            allocator.Reserve({ 0, directoryLba });
        }
        const SectorExtent directoryExtent { directoryLba, static_cast<uint32_t>(directorySectors) };
        allocator.Reserve(directoryExtent);
        std::vector<SectorExtent> writtenSectors;
        for (const auto write : existingWrites) {
            if (write.size == 0) {
                throw std::invalid_argument("Empty existing write range");
            }
            if (write.offset >= imageBytes || write.size > imageBytes - write.offset) {
                throw std::out_of_range("Existing write exceeds disc geometry");
            }
            const auto first = write.offset / RawSectorSize;
            const auto last = (write.offset + write.size - 1) / RawSectorSize;
            const SectorExtent extent { static_cast<uint32_t>(first), static_cast<uint32_t>(last - first + 1) };
            writtenSectors.push_back(extent);
        }
        allocator.ReserveAll(writtenSectors);

        StageRelocationPlan result;
        std::set<size_t> fields;
        for (const auto & stage : stages) {
            if (stage.directoryField < 12 || stage.directoryField % 12 != 0
                || stage.directoryField > directory.size() - 4 || stage.directoryField - 8 >= tableEnd) {
                throw std::invalid_argument("Invalid stage-directory entry field");
            }
            if (!fields.insert(stage.directoryField).second) {
                throw std::invalid_argument("Duplicate stage replacement");
            }
            const auto name = directory.subspan(stage.directoryField - 8, 8);
            if (std::all_of(name.begin(), name.end(), [](unsigned char byte) { return byte == 0; })) {
                throw std::invalid_argument("Empty stage-directory entry");
            }
            if (read32(directory, stage.directoryField) != stage.expectedRelativeSector) {
                throw std::invalid_argument("Stage-directory source entry does not match");
            }
            if (stage.originalSectorCount == 0 || stage.originalSectorCount > 0x7FFF) {
                throw std::invalid_argument("Invalid original stage sector count");
            }
            const uint64_t originalLba = uint64_t { directoryLba } + stage.expectedRelativeSector;
            if (originalLba >= imageSectors || stage.originalSectorCount > imageSectors - originalLba) {
                throw std::out_of_range("Original stage exceeds disc geometry");
            }
            const SectorExtent source { static_cast<uint32_t>(originalLba), stage.originalSectorCount };
            if (Overlaps(source, directoryExtent)) {
                throw std::invalid_argument("Original stage overlaps the directory snapshot");
            }
            for (const auto & placement : result.placements) {
                if (Overlaps(source, placement.original)) {
                    throw std::invalid_argument("Original replacement stages overlap");
                }
            }
            for (const auto extent : writtenSectors) {
                if (Overlaps(source, extent)) {
                    throw std::invalid_argument("Existing source-stage writes require resource-level composition");
                }
            }

            const auto count = stage.bytes.size() / PayloadSize;
            if (stage.bytes.empty() || stage.bytes.size() % PayloadSize != 0 || count > 0x7FFF) {
                throw std::invalid_argument("Stage must contain 1..32767 complete cooked sectors");
            }
            const auto headerCount = uint32_t { stage.bytes[2] } | (uint32_t { stage.bytes[3] } << 8);
            if (headerCount != count) {
                throw std::invalid_argument("Stage header sector count does not match replacement size");
            }
            if (!reclaimSources) {
                allocator.Reserve(source);
            }
            result.placements.push_back({ stage.directoryField, source, {} });
        }

        if (reclaimSources) {
            std::vector<size_t> order;
            for (size_t i = 0; i < stages.size(); ++i) {
                order.push_back(i);
            }
            std::stable_sort(order.begin(), order.end(),
                [&](size_t a, size_t b) { return stages[a].bytes.size() > stages[b].bytes.size(); });
            for (const auto i : order) {
                result.placements[i].replacement =
                    allocator.Allocate(static_cast<uint32_t>(stages[i].bytes.size() / PayloadSize), 1, true);
            }
        }

        SectorBuilder builder;
        const auto writeCooked = [&](uint32_t lba, size_t offset, std::span<const unsigned char> bytes,
                                     std::span<const RawWriteRange> conflicts) {
            while (!bytes.empty()) {
                const auto within = offset % PayloadSize;
                const auto count = (std::min)(PayloadSize - within, bytes.size());
                const uint64_t raw = (uint64_t { lba } + offset / PayloadSize) * RawSectorSize + PayloadOffset + within;
                for (const auto existing : conflicts) {
                    if (raw < existing.offset + existing.size && existing.offset < raw + count) {
                        throw std::invalid_argument("Existing writes conflict with relocation output");
                    }
                }
                builder.AddRaw(raw, bytes.first(count));
                bytes = bytes.subspan(count);
                offset += count;
            }
        };
        for (size_t i = 0; i < stages.size(); ++i) {
            const auto & stage = stages[i];
            auto & placement = result.placements[i];
            if (!reclaimSources) {
                placement.replacement = allocator.Allocate(static_cast<uint32_t>(stage.bytes.size() / PayloadSize));
            }
            if (placement.replacement.first < directoryLba) {
                throw std::out_of_range("Stage destination precedes its unsigned directory base");
            }
            const auto relative = placement.replacement.first - directoryLba;
            std::array<unsigned char, 4> field;
            for (size_t byte = 0; byte < field.size(); ++byte) {
                field[byte] = static_cast<unsigned char>(relative >> (8 * byte));
            }
            writeCooked(placement.replacement.first, 0, stage.bytes, {});
            writeCooked(directoryLba, stage.directoryField, field, existingWrites);
        }
        result.sectors = builder.Finish();
        return result;
    }
} // namespace Ketchup

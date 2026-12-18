#pragma once

#include "ketchup_ppf.h"
#include "ketchup_stage.h"
#include "ketchup_cdrom.h"

#include <functional>
#include <map>
#include <string>

namespace Ketchup
{
    using RawSector = std::array<unsigned char, RawSectorSize>;
    using RawSectorReader = std::function<RawSector(uint32_t)>;
    struct StageResourceEdit
    {
        std::string name;
        std::function<std::vector<unsigned char>(std::span<const unsigned char>)> rebuild;
    };

    struct SourceStage
    {
        std::string name;
        size_t directoryField;
        uint32_t relativeSector;
        SectorExtent extent;
    };

    struct SourceFile
    {
        uint32_t first, size;
    };

    struct SourceCatalog
    {
        std::map<std::string, SourceFile> files;
        std::vector<SectorExtent> metadata;
        std::vector<RawWriteRange> layoutFields;
    };

    // The reader must own or outlive its source and return an immutable,
    // identity-verified image. The file adapter below supplies that contract.
    class StageSource
    {
    public:
        StageSource(uint32_t imageSectors, RawSectorReader reader, std::span<Ppf3> selected)
            : StageSource(true, imageSectors, std::move(reader))
        {
            const auto stageFile = files.at("/MGS/STAGE.DIR;1");
            const auto dummyFile = files.at("/DUMMY3M.DAT;1");
            directoryLba = stageFile.first;
            if (dummyFile.size < PayloadSize) {
                throw std::invalid_argument("DUMMY3M contains no complete cooked sectors");
            }
            arena = { dummyFile.first, dummyFile.size / static_cast<uint32_t>(PayloadSize) };
            for (const auto & [path, file] : files) {
                if (!file.size || path == "/DUMMY3M.DAT;1") {
                    continue;
                }
                const auto extent = file.Extent();
                if (Overlaps(extent, arena)) {
                    throw std::invalid_argument("DUMMY3M aliases another ISO allocation");
                }
                occupied.push_back(extent);
            }
            for (const auto extent : metadata) {
                if (Overlaps(extent, arena)) {
                    throw std::invalid_argument("DUMMY3M aliases ISO metadata");
                }
            }
            for (uint32_t i = 0; i < arena.count; ++i) {
                const auto sector = Read(arena.first + i, false);
                if (std::any_of(sector.begin() + PayloadOffset, sector.begin() + PayloadOffset + PayloadSize,
                        [](auto byte) { return byte != 0; })) {
                    throw std::invalid_argument("Original DUMMY3M payload is not blank");
                }
            }
            originalDirectory = ReadTable(stageFile, false);
            originalStages = ParseStages(originalDirectory, stageFile, false);
            SectorBuilder builder;
            const auto block = ReadRawBytes(0x9320, 1024);
            for (auto & patch : selected) {
                if (!patch.IsRawImage() || !patch.HasBlockCheck()) {
                    throw std::invalid_argument("Imported PPF needs a raw-image source block check");
                }
                if (!std::equal(block.begin(), block.end(), patch.BlockCheck().begin())) {
                    throw std::invalid_argument("Imported PPF source block check does not match the original image");
                }
                patch.ForEach([&](uint64_t offset, std::span<unsigned char> bytes) {
                    const uint64_t imageBytes = uint64_t { geometry } * RawSectorSize;
                    if (offset >= imageBytes || bytes.size() > imageBytes - offset) {
                        throw std::out_of_range("Imported PPF write exceeds the source image");
                    }
                    const SectorExtent extent { static_cast<uint32_t>(offset / RawSectorSize),
                        static_cast<uint32_t>(
                            (offset + bytes.size() - 1) / RawSectorSize - offset / RawSectorSize + 1) };
                    for (const auto reserved : metadata) {
                        if (Overlaps(extent, reserved)) {
                            throw std::invalid_argument("Imported PPF modifies ISO metadata");
                        }
                    }
                    writes.push_back({ offset, bytes.size() });
                    builder.AddRaw(offset, bytes);
                    return true;
                });
            }
            effective = builder.Finish();
            directory = ReadTable(stageFile, true);
            if (directory.size() != originalDirectory.size()
                || !std::equal(directory.begin(), directory.begin() + 4, originalDirectory.begin())) {
                throw std::invalid_argument("Imported PPF changes stage-table structure");
            }
            stages = ParseStages(directory, stageFile, true);
            if (stages.size() != originalStages.size()) {
                throw std::invalid_argument("Imported PPF changes stage-table membership");
            }
            for (size_t i = 0; i < stages.size(); ++i) {
                if (stages[i].name != originalStages[i].name
                    || stages[i].directoryField != originalStages[i].directoryField) {
                    throw std::invalid_argument("Imported PPF changes stage-table names");
                }
                occupied.push_back(originalStages[i].extent);
                occupied.push_back(stages[i].extent);
            }
        }

        const std::vector<SourceStage> & Stages() const { return stages; }
        SectorExtent Arena() const { return arena; }
        uint32_t DirectoryLba() const { return directoryLba; }

        static SourceCatalog ReadIso(uint32_t geometry, RawSectorReader read, bool requireMgsFiles = true)
        {
            const StageSource source(requireMgsFiles, geometry, std::move(read));
            return { source.Files(), source.metadata, source.layoutFields };
        }

        std::map<std::string, SourceFile> Files() const
        {
            std::map<std::string, SourceFile> result;
            for (const auto & [path, file] : files) {
                if (!directories.contains(path)) {
                    result.emplace(path, SourceFile { file.first, file.size });
                }
            }
            return result;
        }

        SourceFile File(const std::string & path) const
        {
            const auto found = files.find(path);
            if (found == files.end() || !found->second.size || path == "/DUMMY3M.DAT;1") {
                throw std::invalid_argument("Requested editable ISO file is absent, empty or reserved: " + path);
            }
            const auto extent = found->second.Extent();
            for (const auto reserved : metadata) {
                if (Overlaps(extent, reserved)) {
                    throw std::invalid_argument("ISO file aliases metadata: " + path);
                }
            }
            for (const auto & [other, file] : files) {
                if (other != path && file.size && Overlaps(extent, file.Extent())) {
                    throw std::invalid_argument("ISO file aliases another allocation: " + path);
                }
            }
            return { found->second.first, found->second.size };
        }

        void ReadFile(SourceFile file, uint64_t offset, std::span<unsigned char> bytes) const
        {
            if (file.first >= geometry || uint64_t { file.size } > uint64_t { geometry - file.first } * PayloadSize
                || offset > file.size || bytes.size() > file.size - offset) {
                throw std::out_of_range("ISO file read exceeds its allocation");
            }
            while (!bytes.empty()) {
                const auto raw = Read(file.first + static_cast<uint32_t>(offset / PayloadSize), true);
                const auto within = static_cast<size_t>(offset % PayloadSize);
                const auto count = (std::min)(PayloadSize - within, bytes.size());
                std::copy_n(raw.begin() + PayloadOffset + within, count, bytes.begin());
                offset += count;
                bytes = bytes.subspan(count);
            }
        }

        // The selected patches' writes, as raw-image ranges.
        const std::vector<RawWriteRange> & Writes() const { return writes; }

        std::vector<unsigned char> ReadStage(const std::string & name) const
        {
            const auto & stage = Find(name);
            return Cooked(stage.extent.first, uint64_t { stage.extent.count } * PayloadSize, true);
        }

        StageRelocationPlan Compile(const std::string & name, std::vector<unsigned char> replacement) const
        {
            const auto & stage = Find(name);
            const StageReplacement request { stage.directoryField, stage.relativeSector, stage.extent.count,
                std::move(replacement) };
            return CompileStageRelocations(
                geometry, directoryLba, directory, std::span(&arena, 1), occupied, writes, std::span(&request, 1));
        }

        StageRelocationPlan CompileEffective(const std::string & name) const
        {
            return CompileResource(name, [](std::span<const unsigned char> bytes) {
                return std::vector<unsigned char>(bytes.begin(), bytes.end());
            });
        }

        // The editor validates/rebuilds its resource layout from the complete
        // effective stage, including existing edits, rather than old raw offsets.
        StageRelocationPlan CompileResource(const std::string & name,
            const std::function<std::vector<unsigned char>(std::span<const unsigned char>)> & rebuild) const
        {
            const StageResourceEdit edit { name, rebuild };
            return CompileResources(std::span(&edit, 1));
        }

        StageRelocationPlan CompileResources(std::span<const StageResourceEdit> edits) const
        {
            if (edits.empty()) {
                throw std::invalid_argument("At least one resource-aware stage editor is required");
            }
            std::set<std::string> names;
            for (const auto & edit : edits) {
                if (!edit.rebuild) {
                    throw std::invalid_argument("A resource-aware stage editor is required");
                }
                if (!names.insert(edit.name).second) {
                    throw std::invalid_argument("Duplicate stage editor");
                }
                Find(edit.name);
            }
            std::vector<RawWriteRange> remaining = writes;
            const auto consume = [&](uint64_t begin, uint64_t limit) {
                std::vector<RawWriteRange> next;
                for (const auto write : remaining) {
                    const auto writeEnd = write.offset + write.size;
                    if (writeEnd <= begin || write.offset >= limit) {
                        next.push_back(write);
                    } else {
                        if (write.offset < begin) {
                            next.push_back({ write.offset, begin - write.offset });
                        }
                        if (writeEnd > limit) {
                            next.push_back({ limit, writeEnd - limit });
                        }
                    }
                }
                remaining = std::move(next);
            };
            std::vector<StageReplacement> requests;
            uint64_t sectors = 0;
            for (const auto & edit : edits) {
                const auto & stage = Find(edit.name);
                const uint64_t first = uint64_t { stage.extent.first } * RawSectorSize;
                const uint64_t end = stage.extent.End() * RawSectorSize;
                const uint64_t field = (uint64_t { directoryLba } + stage.directoryField / PayloadSize) * RawSectorSize
                    + PayloadOffset + stage.directoryField % PayloadSize;
                std::set<uint32_t> touched;
                for (const auto write : writes) {
                    const auto writeEnd = write.offset + write.size;
                    if (write.offset < end && first < writeEnd) {
                        const auto low = (std::max)(first, write.offset) / RawSectorSize;
                        const auto high = ((std::min)(end, writeEnd) - 1) / RawSectorSize;
                        for (auto lba = low; lba <= high; ++lba) {
                            touched.insert(static_cast<uint32_t>(lba));
                        }
                    }
                }
                for (const auto lba : touched) {
                    const auto original = Read(lba, false);
                    const auto patched = Read(lba, true);
                    if (!std::equal(original.begin(), original.begin() + PayloadOffset, patched.begin())) {
                        throw std::invalid_argument(
                            "Stage composition cannot consume header/subheader edits at LBA " + std::to_string(lba));
                    }
                    const auto tail = PayloadOffset + PayloadSize;
                    if (!std::equal(original.begin() + tail, original.end(), patched.begin() + tail)) {
                        const auto expected = Mode2Form1Parity(patched);
                        if (!std::equal(expected.begin(), expected.end(), patched.begin() + tail)) {
                            throw std::invalid_argument(
                                "Stage composition found non-derived EDC/ECC edits at LBA " + std::to_string(lba));
                        }
                    }
                }
                // Editors always read the immutable effective baseline. Only
                // validated source ranges and their pointer fields are consumed.
                consume(first, end);
                consume(field, field + 4);
                const auto payload = ReadStage(edit.name);
                auto replacement = edit.rebuild(payload);
                sectors += replacement.size() / PayloadSize;
                if (sectors > 256 * 1024 * 1024 / PayloadSize) {
                    throw std::out_of_range("Stage batch exceeds the 256 MiB prepared payload budget");
                }
                requests.push_back(
                    { stage.directoryField, stage.relativeSector, stage.extent.count, std::move(replacement) });
            }
            if (sectors <= arena.count) {
                return CompileStageRelocations(
                    geometry, directoryLba, directory, std::span(&arena, 1), occupied, remaining, requests);
            }

            // All editors have finished against immutable inputs before any selected
            // source allocation becomes reusable in the single published transaction.
            std::vector<SectorExtent> protectedExtents = metadata;
            for (const auto & [path, file] : files) {
                if (file.size && path != "/MGS/STAGE.DIR;1" && path != "/DUMMY3M.DAT;1") {
                    protectedExtents.push_back(file.Extent());
                }
            }
            for (const auto *catalog : { &originalStages, &stages }) {
                for (const auto & stage : *catalog) {
                    if (!names.contains(stage.name)) {
                        protectedExtents.push_back(stage.extent);
                    }
                }
            }
            std::vector<SectorExtent> arenas { arena };
            for (const auto & edit : edits) {
                const auto extent = Find(edit.name).extent;
                for (const auto reserved : protectedExtents) {
                    if (Overlaps(extent, reserved)) {
                        throw std::invalid_argument("Selected stage aliases an unselected allocation: " + edit.name);
                    }
                }
                arenas.push_back(extent);
            }
            std::sort(arenas.begin(), arenas.end(), [](auto a, auto b) { return a.first < b.first; });
            std::vector<SectorExtent> merged;
            for (const auto extent : arenas) {
                if (!merged.empty() && merged.back().End() >= extent.first) {
                    merged.back().count =
                        static_cast<uint32_t>((std::max)(merged.back().End(), extent.End()) - merged.back().first);
                } else {
                    merged.push_back(extent);
                }
            }
            return CompileStageRelocations(
                geometry, directoryLba, directory, merged, protectedExtents, remaining, requests, true);
        }

        std::vector<unsigned char> BlockCheck() const { return ReadRawBytes(0x9320, 1024); }

    private:
        StageSource(bool requireMgsFiles, uint32_t imageSectors, RawSectorReader reader)
            : geometry(imageSectors), reader(std::move(reader))
        {
            if (!geometry || geometry > (uint64_t { 1 } << 32) / RawSectorSize || !this->reader) {
                throw std::invalid_argument("Invalid raw-image source");
            }
            ParseIso(requireMgsFiles);
        }

        struct IsoFile
        {
            uint32_t first;
            uint32_t size;
            SectorExtent Extent() const
            {
                return { first, static_cast<uint32_t>(size / PayloadSize + (size % PayloadSize != 0)) };
            }
        };

        static uint32_t Le(std::span<const unsigned char> bytes, size_t at, size_t count = 4)
        {
            if (at > bytes.size() || count > bytes.size() - at) {
                throw std::invalid_argument("Truncated source integer");
            }
            uint32_t value = 0;
            for (size_t i = 0; i < count; ++i) {
                value |= uint32_t { bytes[at + i] } << (8 * i);
            }
            return value;
        }

        static uint32_t Both(std::span<const unsigned char> bytes, size_t at, size_t count = 4)
        {
            const auto value = Le(bytes, at, count);
            uint32_t big = 0;
            if (at + count * 2 > bytes.size()) {
                throw std::invalid_argument("Truncated ISO integer");
            }
            for (size_t i = 0; i < count; ++i) {
                big = (big << 8) | bytes[at + count + i];
            }
            if (value != big) {
                throw std::invalid_argument("Inconsistent ISO endian fields");
            }
            return value;
        }

        static uint32_t Be(std::span<const unsigned char> bytes, size_t at)
        {
            if (at > bytes.size() || bytes.size() - at < 4) {
                throw std::invalid_argument("Truncated ISO integer");
            }
            uint32_t value = 0;
            for (size_t i = 0; i < 4; ++i) {
                value = (value << 8) | bytes[at + i];
            }
            return value;
        }

        RawSector Read(uint32_t sector, bool patched) const
        {
            if (sector >= geometry) {
                throw std::out_of_range("Read exceeds raw-image geometry");
            }
            auto bytes = reader(sector);
            if (patched) {
                effective.Apply(sector, bytes);
            }
            return bytes;
        }

        std::vector<unsigned char> Cooked(uint32_t first, uint64_t size, bool patched) const
        {
            if (first >= geometry || size > uint64_t { geometry - first } * PayloadSize) {
                throw std::out_of_range("Cooked extent exceeds source geometry");
            }
            std::vector<unsigned char> bytes(static_cast<size_t>(size));
            size_t position = 0;
            while (position < bytes.size()) {
                const auto raw = Read(first++, patched);
                const auto count = (std::min)(PayloadSize, bytes.size() - position);
                std::memcpy(bytes.data() + position, raw.data() + PayloadOffset, count);
                position += count;
            }
            return bytes;
        }

        std::vector<unsigned char> ReadRawBytes(uint64_t offset, size_t size) const
        {
            if (offset > uint64_t { geometry } * RawSectorSize
                || size > uint64_t { geometry } * RawSectorSize - offset) {
                throw std::out_of_range("Raw source check exceeds image");
            }
            std::vector<unsigned char> bytes(size);
            for (size_t position = 0; position < size;) {
                const auto raw = Read(static_cast<uint32_t>(offset / RawSectorSize), false);
                const auto within = static_cast<size_t>(offset % RawSectorSize);
                const auto count = (std::min)(RawSectorSize - within, size - position);
                std::memcpy(bytes.data() + position, raw.data() + within, count);
                offset += count;
                position += count;
            }
            return bytes;
        }

        IsoFile Record(std::span<const unsigned char> bytes) const
        {
            if (bytes.size() < 34 || bytes[0] != bytes.size() || bytes[32] > bytes.size() - 33 || !bytes[32] || bytes[1]
                || bytes[26] || bytes[27] || (bytes[25] & 0x80)) {
                throw std::invalid_argument("Unsupported or truncated ISO directory record");
            }
            const IsoFile file { Both(bytes, 2), Both(bytes, 10) };
            if (file.first >= volumeSectors || file.Extent().End() > volumeSectors) {
                throw std::out_of_range("ISO allocation exceeds volume");
            }
            if (Both(bytes, 28, 2) != 1) {
                throw std::invalid_argument("Unsupported ISO volume sequence");
            }
            return file;
        }

        void ParseIso(bool requireMgsFiles)
        {
            const auto raw = Read(16, false);
            const std::span<const unsigned char> pvd(raw.data() + PayloadOffset, PayloadSize);
            if (raw[15] != 2 || (raw[18] & 0x20) || pvd[0] != 1 || pvd[6] != 1
                || std::string(pvd.begin() + 1, pvd.begin() + 6) != "CD001") {
                throw std::invalid_argument("Expected a Mode 2 Form 1 ISO9660 primary volume");
            }
            volumeSectors = Both(pvd, 80);
            if (!volumeSectors || (requireMgsFiles && volumeSectors > geometry) || Both(pvd, 128, 2) != PayloadSize) {
                throw std::invalid_argument("Invalid ISO volume geometry");
            }
            layoutFields.push_back({ uint64_t { 16 } * RawSectorSize + PayloadOffset + 80, 8 });
            layoutFields.push_back({ uint64_t { 16 } * RawSectorSize + PayloadOffset + 158, 16 });
            layoutFields.push_back({ uint64_t { 16 } * RawSectorSize + PayloadOffset + 174, 7 });
            uint32_t descriptor = 17;
            for (;; ++descriptor) {
                if (descriptor >= 80) {
                    throw std::invalid_argument("Unterminated ISO descriptor sequence");
                }
                const auto next = Read(descriptor, false);
                const auto *data = next.data() + PayloadOffset;
                if (std::string(data + 1, data + 6) != "CD001" || data[6] != 1) {
                    throw std::invalid_argument("Invalid ISO volume descriptor");
                }
                if (data[0] == 255) {
                    break;
                }
            }
            metadata.push_back({ 0, descriptor + 1 });
            const auto pathBytes = Both(pvd, 132);
            if (pathBytes) {
                const std::array<uint32_t, 4> paths { Le(pvd, 140), Le(pvd, 144), Be(pvd, 148), Be(pvd, 152) };
                if (!paths[0] || !paths[2]) {
                    throw std::invalid_argument("Missing ISO path table");
                }
                for (const auto lba : paths) {
                    if (!lba) {
                        continue;
                    }
                    const SectorExtent extent { lba,
                        static_cast<uint32_t>(pathBytes / PayloadSize + (pathBytes % PayloadSize != 0)) };
                    if (extent.End() > volumeSectors) {
                        throw std::out_of_range("ISO path table exceeds volume");
                    }
                    metadata.push_back(extent);
                }
            }
            struct Directory
            {
                IsoFile file;
                std::string path;
            };
            const auto root = Record(pvd.subspan(156, 34));
            if (!(pvd[181] & 2)) {
                throw std::invalid_argument("ISO root is not a directory");
            }
            std::vector<Directory> pending { { root, "" } };
            std::set<uint32_t> visited;
            for (size_t index = 0; index < pending.size(); ++index) {
                const auto current = pending[index];
                if (index >= 1024 || !visited.insert(current.file.first).second) {
                    throw std::invalid_argument("Cyclic or oversized ISO directory tree");
                }
                if (!current.file.size || current.file.size > 16 * 1024 * 1024) {
                    throw std::invalid_argument("Invalid ISO directory size");
                }
                metadata.push_back(current.file.Extent());
                const auto bytes = Cooked(current.file.first, current.file.size, false);
                for (size_t position = 0; position < bytes.size();) {
                    const size_t length = bytes[position];
                    if (!length) {
                        position += PayloadSize - position % PayloadSize;
                        continue;
                    }
                    if (length > bytes.size() - position || length > PayloadSize - position % PayloadSize) {
                        throw std::invalid_argument("ISO directory record crosses its sector");
                    }
                    const auto record = std::span(bytes).subspan(position, length);
                    const auto file = Record(record);
                    layoutFields.push_back({ (uint64_t { current.file.first } + position / PayloadSize) * RawSectorSize
                            + PayloadOffset + position % PayloadSize + 2,
                        16 });
                    layoutFields.push_back({ (uint64_t { current.file.first } + position / PayloadSize) * RawSectorSize
                            + PayloadOffset + position % PayloadSize + 18,
                        7 });
                    position += length;
                    if (record[32] == 1 && record[33] <= 1) {
                        continue;
                    }
                    const std::string name(record.begin() + 33, record.begin() + 33 + record[32]);
                    if (name.find_first_of("/\\") != std::string::npos || name.find('\0') != std::string::npos) {
                        throw std::invalid_argument("Invalid ISO file name");
                    }
                    const auto path = current.path + "/" + name;
                    if (files.size() >= 100000 || !files.emplace(path, file).second) {
                        throw std::invalid_argument("Duplicate or excessive ISO entries");
                    }
                    if (record[25] & 2) {
                        directories.insert(path);
                        pending.push_back({ file, path });
                    }
                }
            }
            if (requireMgsFiles && (!files.contains("/MGS/STAGE.DIR;1") || !files.contains("/DUMMY3M.DAT;1"))) {
                throw std::invalid_argument("Required MGS stage/relocation files are absent");
            }
        }

        std::vector<unsigned char> ReadTable(IsoFile file, bool patched) const
        {
            if (file.size < 16) {
                throw std::invalid_argument("Truncated STAGE.DIR");
            }
            const auto first = Cooked(file.first, 4, patched);
            const uint64_t end = uint64_t { Le(first, 0) } + 12;
            // The guest tests entry starts against end; the last complete
            // 12-byte entry may extend beyond that bound.
            const uint64_t size = 4 + ((end - 4 + 11) / 12) * 12;
            if (end < 16 || size > file.size || size > 16 * 1024 * 1024) {
                throw std::invalid_argument("Invalid stage-directory table length " + std::to_string(size)
                    + " for file size " + std::to_string(file.size));
            }
            return Cooked(file.first, size, patched);
        }

        std::vector<SourceStage> ParseStages(std::span<const unsigned char> table, IsoFile file, bool patched) const
        {
            std::vector<SourceStage> result;
            std::set<std::string> names;
            for (size_t at = 4; at < table.size(); at += 12) {
                auto name = table.subspan(at, 8);
                const auto zero = std::find(name.begin(), name.end(), 0);
                if (std::any_of(zero, name.end(), [](auto byte) { return byte != 0; })) {
                    throw std::invalid_argument("Invalid stage-name padding");
                }
                const std::string text(name.begin(), zero);
                if (text.empty()) {
                    continue;
                }
                if (!names.insert(text).second) {
                    throw std::invalid_argument("Duplicate stage name: " + text);
                }
                const auto relative = Le(table, at + 8);
                const uint64_t lba = uint64_t { file.first } + relative;
                if (lba >= geometry) {
                    throw std::out_of_range("Stage address exceeds geometry");
                }
                const auto header = Cooked(static_cast<uint32_t>(lba), 4, patched);
                const auto count = Le(header, 2, 2);
                if (!count || count > 0x7FFF || count > geometry - lba) {
                    throw std::invalid_argument("Invalid source-stage sector count");
                }
                const SectorExtent extent { static_cast<uint32_t>(lba), count };
                const auto container = file.Extent();
                const bool inFile = extent.first >= container.first && extent.End() <= container.End();
                const bool inArena = extent.first >= arena.first && extent.End() <= arena.End();
                if (!(inFile || (patched && inArena))) {
                    throw std::invalid_argument("Stage lies outside its known containers");
                }
                if (extent.first < uint64_t { file.first } + (table.size() + PayloadSize - 1) / PayloadSize) {
                    throw std::invalid_argument("Stage overlaps its directory table");
                }
                result.push_back({ text, at + 8, relative, extent });
            }
            if (result.empty()) {
                throw std::invalid_argument("Empty stage catalog");
            }
            return result;
        }

        const SourceStage & Find(const std::string & name) const
        {
            const auto found = std::find_if(
                stages.begin(), stages.end(), [&](const SourceStage & stage) { return stage.name == name; });
            if (found == stages.end()) {
                throw std::invalid_argument("Requested stage is absent");
            }
            return *found;
        }

        uint32_t geometry;
        RawSectorReader reader;
        uint32_t volumeSectors = 0;
        uint32_t directoryLba = 0;
        SectorExtent arena {};
        std::map<std::string, IsoFile> files;
        std::set<std::string> directories;
        std::vector<RawWriteRange> layoutFields;
        std::vector<SectorExtent> metadata;
        std::vector<unsigned char> originalDirectory, directory;
        std::vector<SourceStage> originalStages, stages;
        std::vector<SectorExtent> occupied;
        std::vector<RawWriteRange> writes;
        SectorPlan effective;
    };
} // namespace Ketchup

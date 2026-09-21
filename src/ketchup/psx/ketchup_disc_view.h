#pragma once

#include "ketchup_copy_image.h"
#include "ketchup_sector.h"
#include "ketchup_resource.h"

namespace Ketchup
{
    class DiscView
    {
    public:
        struct Buffers
        {
            std::array<std::array<unsigned char, RawSectorSize>, 4> bytes {};
        };

        DiscView(CopyImage image, PatchSource source) : image(std::move(image)), source(std::move(source))
        {
            if (!this->source.size || !this->source.read || this->source.size % RawSectorSize
                || this->image.SourceSize() != this->source.size || this->image.Size() < this->source.size
                || this->image.Size() % RawSectorSize) {
                throw std::invalid_argument(
                    "Whole-disc xdelta requires complete raw sectors and cannot shrink the track");
            }
            // Native TOC is unchanged. Extra raw sectors may only be blank payload padding.
            std::array<unsigned char, PayloadSize> payload;
            for (auto at = this->source.size; at < this->image.Size(); at += RawSectorSize) {
                this->image.Read(this->source, at + PayloadOffset, payload);
                if (std::any_of(payload.begin(), payload.end(), [](auto byte) { return byte != 0; })) {
                    throw std::invalid_argument("Whole-disc growth beyond the native TOC contains nonblank payload");
                }
            }
        }

        uint64_t Size() const { return image.Size(); }
        uint64_t SourceSize() const { return source.size; }

        unsigned char *Read(size_t slot, uint32_t sector, std::span<const unsigned char, RawSectorSize> native,
            const SectorPlan & overlay, Buffers & storage) const
        {
            if (slot >= storage.bytes.size()) {
                throw std::out_of_range("Invalid native whole-disc cache slot");
            }
            if (uint64_t { sector } >= image.Size() / RawSectorSize) {
                return nullptr;
            }
            auto & buffer = storage.bytes[slot];
            image.Read(source, uint64_t { sector } * RawSectorSize, buffer);
            if (uint64_t { sector } < source.size / RawSectorSize) {
                std::array<unsigned char, RawSectorSize> original;
                source.Read(uint64_t { sector } * RawSectorSize, original);
                std::array<unsigned char, RawSectorSize> baseline;
                std::copy(native.begin(), native.end(), baseline.begin());
                overlay.Apply(sector, baseline);
                // Equivalent to applying the reconstructed positional delta last,
                // without materializing its moved source data as literal writes.
                for (size_t i = 0; i < buffer.size(); ++i) {
                    if (buffer[i] == original[i]) {
                        buffer[i] = baseline[i];
                    }
                }
            }
            return buffer.data();
        }

        void RequireUnmovedBoot(const std::string & name) const
        {
            const PatchSource target { image.Size(),
                [&](uint64_t offset, std::span<unsigned char> bytes) { image.Read(source, offset, bytes); } };
            if (IsoFile(source, name) != IsoFile(target, name)) {
                throw std::invalid_argument(
                    "Whole-disc xdelta moves/resizes the boot executable; RAM mapping is unsupported");
            }
        }

        size_t RequireAlignedResources() const
        {
            const PatchSource target { image.Size(),
                [&](uint64_t offset, std::span<unsigned char> bytes) { image.Read(source, offset, bytes); } };
            const auto [directoryLba, fileSize] = IsoFile(target, "STAGE.DIR;1");
            const auto cookedLimit = (target.size / RawSectorSize - directoryLba) * PayloadSize;
            const auto cooked = [&](uint64_t offset, std::span<unsigned char> bytes) {
                if (offset > cookedLimit || bytes.size() > cookedLimit - offset) {
                    throw std::out_of_range("Whole-disc stage read exceeds the target track");
                }
                while (!bytes.empty()) {
                    const auto within = static_cast<size_t>(offset % PayloadSize);
                    const auto count = (std::min)(PayloadSize - within, bytes.size());
                    target.Read(
                        (uint64_t { directoryLba } + offset / PayloadSize) * RawSectorSize + PayloadOffset + within,
                        bytes.first(count));
                    bytes = bytes.subspan(count);
                    offset += count;
                }
            };
            std::array<unsigned char, PayloadSize> header;
            cooked(0, header);
            const auto end = uint64_t { Resources::Read(header, 0) } + 12;
            // Match the guest's entry-start bound, including its final complete entry.
            const auto tableSize = 4 + ((end - 4 + 11) / 12) * 12;
            if (end < 16 || tableSize > fileSize || tableSize > 16 * 1024 * 1024) {
                throw std::invalid_argument("Invalid whole-disc stage directory length");
            }
            std::vector<unsigned char> table(static_cast<size_t>(tableSize));
            cooked(0, table);
            size_t archives = 0, reads = 0, stages = 0;
            for (size_t at = 4; at < table.size(); at += 12) {
                if (++reads > 1024 * 1024) {
                    throw std::invalid_argument("Whole-disc archive validation exceeds its header budget");
                }
                const auto nameBytes = std::span(table).subspan(at, 8);
                const auto zero = std::find(nameBytes.begin(), nameBytes.end(), 0);
                if (std::any_of(zero, nameBytes.end(), [](auto byte) { return byte != 0; })) {
                    throw std::invalid_argument("Invalid whole-disc stage-name padding");
                }
                const std::string name(nameBytes.begin(), zero);
                if (name.empty()) {
                    continue;
                }
                const auto offset = uint64_t { Resources::Read(table, at + 8) } * PayloadSize;
                if (offset < Resources::Padded(table.size())) {
                    throw std::invalid_argument("Whole-disc stage overlaps its directory");
                }
                cooked(offset, header);
                // The known order entry is an eight-byte-name/CRLF text manifest, not a stage.
                if (name == "order" && header[0] >= 0x20 && header[0] <= 0x7E && header[8] == '\r' && header[9] == '\n'
                    && std::all_of(header.begin(), header.begin() + 8,
                        [](auto byte) { return byte == 0 || (byte >= 0x20 && byte <= 0x7E); })) {
                    continue;
                }
                const auto stageSize = size_t { Resources::Read(header, 2, 2) } * PayloadSize;
                if (offset > cookedLimit || stageSize > cookedLimit - offset) {
                    throw std::out_of_range("Whole-disc stage '" + name + "' exceeds the target track");
                }
                std::vector<Resources::StageTag> tags;
                try {
                    tags = Resources::ParseStageHeader(header, stageSize);
                }
                catch (const std::invalid_argument & error) {
                    throw std::invalid_argument("Whole-disc stage '" + name + "': " + error.what());
                }
                ++stages;
                for (size_t tagIndex = 0; tagIndex < tags.size(); ++tagIndex) {
                    const auto & tag = tags[tagIndex];
                    const auto model = [&](uint16_t key, size_t start, size_t size) {
                        try {
                            if (start % 4) {
                                throw std::invalid_argument("Unaligned KMD resource base");
                            }
                            if (++reads > 1024 * 1024) {
                                throw std::invalid_argument("Whole-disc resource validation exceeds its header budget");
                            }
                            std::array<unsigned char, 32> modelHeader {};
                            cooked(offset + start, std::span(modelHeader).first((std::min)(size, modelHeader.size())));
                            const auto count = Resources::KmdObjectCount(modelHeader, size);
                            if (count > 1024 * 1024 - reads) {
                                throw std::invalid_argument("Whole-disc resource validation exceeds its header budget");
                            }
                            reads += count;
                            for (size_t objectIndex = 0; objectIndex < count; ++objectIndex) {
                                std::array<unsigned char, 88> object {};
                                cooked(offset + start + 32 + 88 * objectIndex, object);
                                try {
                                    Resources::RequireAlignedKmdObject(object, size, 32 + 88 * count);
                                }
                                catch (const std::invalid_argument & error) {
                                    throw std::invalid_argument(
                                        "object " + std::to_string(objectIndex) + ": " + error.what());
                                }
                            }
                        }
                        catch (const std::invalid_argument & error) {
                            std::ostringstream message;
                            message << "KMD key 0x" << std::hex << key << ": " << error.what();
                            throw std::invalid_argument(message.str());
                        }
                    };
                    try {
                        if (tag.mode == 'c' && tag.extension == 'k') {
                            if (tagIndex + 1 >= tags.size()) {
                                throw std::invalid_argument("Missing KMD cache boundary");
                            }
                            model(static_cast<uint16_t>(Resources::Read(header, 4 + tagIndex * 8, 2)),
                                tag.offset + tag.size, tags[tagIndex + 1].size - tag.size);
                        }
                        if ((tag.mode != 'r' && tag.mode != 'n') || tag.extension != 'd') {
                            continue;
                        }
                        ++archives;
                        for (size_t entryAt = 0; entryAt < tag.size;) {
                            if (++reads > 1024 * 1024) {
                                throw std::invalid_argument("Whole-disc resource validation exceeds its header budget");
                            }
                            std::array<unsigned char, 8> entryHeader {};
                            cooked(offset + tag.offset + entryAt,
                                std::span(entryHeader).first((std::min)(entryHeader.size(), tag.size - entryAt)));
                            const auto entry = Resources::ReadDarEntry(entryHeader, entryAt, tag.size - entryAt);
                            if (entry.key.extension == 'k') {
                                model(entry.key.id, tag.offset + entryAt + 8, entry.size);
                            }
                            entryAt += 8 + entry.size;
                        }
                    }
                    catch (const std::invalid_argument & error) {
                        throw std::invalid_argument("Whole-disc stage '" + name + "', "
                            + std::string(1, static_cast<char>(tag.mode))
                            + std::string(1, static_cast<char>(tag.extension)) + " tag " + std::to_string(tagIndex)
                            + ": " + error.what());
                    }
                }
            }
            if (!stages) {
                throw std::invalid_argument("Whole-disc stage directory is empty");
            }
            return archives;
        }

        SectorPlan BootWrites(uint64_t base, uint64_t range) const
        {
            if (base > source.size || range > source.size - base) {
                throw std::out_of_range("Boot RAM mapping exceeds the original track");
            }
            SectorBuilder writes;
            std::array<unsigned char, RawSectorSize> before, after;
            const auto end = base + range;
            for (auto sector = base / RawSectorSize; sector * RawSectorSize < end; ++sector) {
                const auto offset = sector * RawSectorSize;
                source.Read(offset, before);
                image.Read(source, offset, after);
                const auto first = static_cast<size_t>((std::max)(base, offset + PayloadOffset) - offset);
                const auto last = static_cast<size_t>((std::min)(end, offset + PayloadOffset + PayloadSize) - offset);
                for (auto at = first; at < last;) {
                    if (before[at] == after[at]) {
                        ++at;
                        continue;
                    }
                    const auto start = at++;
                    while (at < last && before[at] != after[at]) {
                        ++at;
                    }
                    writes.AddRaw(offset + start, std::span(after).subspan(start, at - start));
                }
            }
            return writes.Finish();
        }

    private:
        CopyImage image;
        PatchSource source;

        static uint32_t Both(std::span<const unsigned char> bytes, size_t at)
        {
            if (at > bytes.size() || bytes.size() - at < 8) {
                throw std::invalid_argument("Truncated whole-disc ISO field");
            }
            uint32_t little = 0, big = 0;
            for (unsigned i = 0; i < 4; ++i) {
                little |= uint32_t { bytes[at + i] } << (i * 8);
                big = (big << 8) | bytes[at + 4 + i];
            }
            if (little != big) {
                throw std::invalid_argument("Whole-disc ISO endian fields disagree");
            }
            return little;
        }

        static std::pair<uint32_t, uint32_t> IsoFile(const PatchSource & read, const std::string & name)
        {
            std::array<unsigned char, RawSectorSize> raw;
            read.Read(16 * RawSectorSize, raw);
            const auto pvd = std::span(raw).subspan(PayloadOffset, PayloadSize);
            if (raw[15] != 2 || (raw[18] & 0x20) || pvd[0] != 1 || pvd[6] != 1
                || std::string(pvd.begin() + 1, pvd.begin() + 6) != "CD001") {
                throw std::invalid_argument("Whole-disc xdelta target is not an ISO9660 primary volume");
            }
            if (pvd[128] != 0 || pvd[129] != 8 || pvd[130] != 8 || pvd[131] != 0 || !(pvd[181] & 2)) {
                throw std::invalid_argument("Whole-disc ISO root or logical block size is unsupported");
            }
            const auto geometry = Both(pvd, 80);
            if (!geometry || geometry > read.size / RawSectorSize) {
                throw std::invalid_argument("Whole-disc ISO volume exceeds raw track");
            }
            const auto location = [&](std::span<const unsigned char> record) {
                if (record.size() < 34 || record[0] != record.size() || !record[32] || record[32] > record.size() - 33
                    || record[1] || record[26] || record[27] || (record[25] & 0x80) || record[28] != 1
                    || record[29] != 0 || record[30] != 0 || record[31] != 1) {
                    throw std::invalid_argument("Unsupported whole-disc ISO record");
                }
                const auto lba = Both(record, 2), size = Both(record, 10);
                if (lba >= geometry || (uint64_t { size } + PayloadSize - 1) / PayloadSize > geometry - lba) {
                    throw std::out_of_range("Whole-disc ISO allocation exceeds volume");
                }
                return std::pair { lba, size };
            };
            auto directory = location(std::span(pvd).subspan(156, 34));
            std::vector<std::string> components;
            if (name.empty()) {
                throw std::invalid_argument("Empty whole-disc ISO path");
            }
            if (name.front() != '/') {
                components.emplace_back("MGS");
            }
            for (size_t at = name.front() == '/' ? 1 : 0; at < name.size();) {
                const auto end = name.find('/', at);
                const auto component = name.substr(at, end == std::string::npos ? end : end - at);
                if (component.empty() || component == "." || component == "..") {
                    throw std::invalid_argument("Invalid whole-disc ISO path");
                }
                components.push_back(component);
                if (end == std::string::npos) {
                    break;
                }
                at = end + 1;
            }
            if (components.empty()) {
                throw std::invalid_argument("Empty whole-disc ISO path");
            }
            for (size_t componentIndex = 0; componentIndex < components.size(); ++componentIndex) {
                const auto & component = components[componentIndex];
                const bool isDirectory = componentIndex + 1 < components.size();
                if (!directory.second || directory.second > 16 * 1024 * 1024) {
                    throw std::invalid_argument("Whole-disc ISO directory size is unsupported");
                }
                std::vector<unsigned char> bytes(directory.second);
                for (size_t at = 0; at < bytes.size();) {
                    const auto count = (std::min)(PayloadSize, bytes.size() - at);
                    read.Read((uint64_t { directory.first } + at / PayloadSize) * RawSectorSize + PayloadOffset,
                        std::span(bytes).subspan(at, count));
                    at += count;
                }
                bool found = false;
                for (size_t at = 0; at < bytes.size();) {
                    const size_t length = bytes[at];
                    if (!length) {
                        at += PayloadSize - at % PayloadSize;
                        continue;
                    }
                    if (length > bytes.size() - at || length > PayloadSize - at % PayloadSize) {
                        throw std::invalid_argument("Whole-disc ISO record crosses a sector");
                    }
                    const auto record = std::span(bytes).subspan(at, length);
                    const auto entry = location(record);
                    const std::string entryName(record.begin() + 33, record.begin() + 33 + record[32]);
                    if (entryName == component) {
                        if (found || isDirectory != ((record[25] & 2) != 0)) {
                            throw std::invalid_argument("Ambiguous whole-disc ISO path");
                        }
                        directory = entry;
                        found = true;
                    }
                    at += length;
                }
                if (!found) {
                    throw std::invalid_argument("Whole-disc ISO path component is absent: " + component);
                }
            }
            return directory;
        }
    };
} // namespace Ketchup

#pragma once

#include "ketchup_sector.h"
#include "ketchup_sha256.h"
#include "ketchup_resource_types.h"

#include <algorithm>
#include <optional>
#include <map>
#include <compare>
#include <set>
#include <sstream>

namespace Ketchup::Resources
{
    inline uint32_t Read(std::span<const unsigned char> bytes, size_t at, size_t count = 4)
    {
        if (!count || count > sizeof(uint32_t) || at > bytes.size() || count > bytes.size() - at) {
            throw std::invalid_argument("Truncated stage/archive resource");
        }
        uint32_t result = 0;
        for (size_t i = 0; i < count; ++i) {
            result |= uint32_t { bytes[at + i] } << (8 * i);
        }
        return result;
    }

    inline void Put(std::span<unsigned char> bytes, size_t at, uint32_t value, size_t count = 4)
    {
        if (!count || count > sizeof(value) || at > bytes.size() || count > bytes.size() - at) {
            throw std::invalid_argument("Truncated stage/archive output");
        }
        for (size_t i = 0; i < count; ++i) {
            bytes[at + i] = static_cast<unsigned char>(value >> (8 * i));
        }
    }

    inline size_t Padded(size_t size)
    {
        if (size > (std::numeric_limits<size_t>::max)() - PayloadSize + 1) {
            throw std::out_of_range("Resource alignment overflows");
        }
        return (size + PayloadSize - 1) / PayloadSize * PayloadSize;
    }

    struct DarEntry
    {
        ResourceKey key;
        size_t header;
        size_t size;
    };

    inline DarEntry ReadDarEntry(std::span<const unsigned char> header, size_t at, size_t remaining)
    {
        if (header.size() < 8 || remaining < 8) {
            throw std::invalid_argument("Truncated DAR header");
        }
        const size_t size = Read(header, 4);
        const ResourceKey key { static_cast<uint16_t>(Read(header, 0, 2)), static_cast<uint16_t>(Read(header, 2, 2)) };
        if (!size || size % 4 || size > remaining - 8) {
            std::ostringstream message;
            message << "Invalid or unaligned DAR entry (key 0x" << std::hex << key.id << "/0x" << key.extension
                    << ", offset 0x" << at << ", size 0x" << size
                    << "); PSX payloads must be nonempty, 4-byte aligned and within the archive";
            throw std::invalid_argument(message.str());
        }
        return { key, at, size };
    }

    // Some translations shrink DAR members in place and zero the rest of the
    // block; no entry can be all zero, so such a tail ends the archive.
    inline bool DarTail(std::span<const unsigned char> dar, size_t at)
    {
        return at && at < dar.size()
            && std::all_of(dar.begin() + at, dar.end(), [](unsigned char byte) { return byte == 0; });
    }

    inline std::vector<DarEntry> ParseDar(std::span<const unsigned char> dar)
    {
        std::vector<DarEntry> result;
        for (size_t at = 0; at < dar.size() && !DarTail(dar, at);) {
            const auto entry = ReadDarEntry(dar.subspan(at), at, dar.size() - at);
            result.push_back(entry);
            at += 8 + entry.size;
        }
        return result;
    }

    inline DarEntry FindDar(std::span<const unsigned char> dar, ResourceKey key)
    {
        std::optional<DarEntry> found;
        for (const auto entry : ParseDar(dar)) {
            if (entry.key == key) {
                if (found) {
                    throw std::invalid_argument("Ambiguous duplicate DAR resource key");
                }
                found = entry;
            }
        }
        if (!found) {
            throw std::invalid_argument("DAR resource key is absent");
        }
        return *found;
    }

    inline size_t KmdObjectCount(std::span<const unsigned char> header, size_t size)
    {
        if (header.size() < 32 || size < 32) {
            throw std::invalid_argument("Truncated KMD header");
        }
        const size_t count = Read(header, 4);
        if (Read(header, 0) > count || count > (size - 32) / 88) {
            throw std::invalid_argument("KMD object headers exceed the model");
        }
        return count;
    }

    inline void RequireAlignedKmdObject(std::span<const unsigned char> object, size_t size, size_t dataStart)
    {
        if (object.size() < 88) {
            throw std::invalid_argument("Truncated KMD object header");
        }
        struct Table
        {
            size_t pointer, count, stride, alignment;
            const char *name;
        };
        constexpr Table tables[] {
            { 56, 52, 8, 4, "vertices" },
            { 60, 4, 4, 4, "vertex indices" },
            { 68, 64, 8, 4, "normals" },
            { 72, 4, 4, 4, "normal indices" },
            { 76, 4, 8, 4, "UVs" },
            { 80, 4, 2, 2, "texture IDs" },
        };
        for (const auto & table : tables) {
            const size_t count = Read(object, table.count), offset = Read(object, table.pointer);
            if (!count) {
                continue;
            }
            if (offset % table.alignment || offset < dataStart || offset > size
                || count > (size - offset) / table.stride) {
                std::ostringstream message;
                message << "Invalid or unaligned KMD " << table.name << " (offset 0x" << std::hex << offset
                        << ", count 0x" << count << "); table must be " << std::dec << table.alignment
                        << "-byte aligned and within the model data";
                throw std::invalid_argument(message.str());
            }
        }
    }

    struct PcxLayout
    {
        uint32_t width;
        uint32_t height;
        bool eightBit;
        size_t dataEnd;
    };
    struct PcxRun
    {
        size_t count;
        unsigned char value;
    };

    inline PcxRun ReadPcxRun(std::span<const unsigned char> pcx, size_t & at)
    {
        const auto code = Read(pcx, at++, 1);
        const auto value = code > 0xC0 ? Read(pcx, at++, 1) : code;
        return { code > 0xC0 ? size_t { code - 0xC0 } : 1, static_cast<unsigned char>(value) };
    }

    inline PcxLayout InspectPcx(std::span<const unsigned char> pcx)
    {
        if (pcx.size() < 128 || (Read(pcx, 0) & 0xFFFFFF) != 0x01050A || Read(pcx, 74, 2) != 12345) {
            throw std::invalid_argument("Unsupported MGS PCX header/PCXINFO");
        }
        const auto x = Read(pcx, 4, 2), y = Read(pcx, 6, 2);
        const auto right = Read(pcx, 8, 2), bottom = Read(pcx, 10, 2);
        if (right < x || bottom < y) {
            throw std::invalid_argument("Invalid PCX dimensions");
        }
        const auto width = right - x + 1, height = bottom - y + 1;
        const bool eight = (Read(pcx, 76, 2) & 1) != 0;
        const auto stride = Read(pcx, 66, 2);
        if ((eight && (pcx[3] != 8 || pcx[65] != 1 || stride != width))
            || (!eight && (pcx[3] != 1 || pcx[65] != 4 || !stride || width > stride * 8 || stride * 4 > 128))) {
            throw std::invalid_argument("Unsupported PCX planes/stride or native row-buffer overflow");
        }
        size_t at = 128;
        const auto decode = [&](uint64_t needed) {
            while (needed) {
                const auto run = ReadPcxRun(pcx, at);
                if (run.count > needed) {
                    throw std::invalid_argument("PCX run exceeds its image/row boundary");
                }
                needed -= run.count;
            }
        };
        if (eight) {
            decode(uint64_t { width } * height);
        } else {
            for (uint32_t row = 0; row < height; ++row) {
                decode(uint64_t { stride } * 4);
            }
        }
        const auto dataEnd = at;
        if (eight) {
            if (at > pcx.size() || pcx.size() - at < 769 || pcx[at] != 12) {
                throw std::invalid_argument("Missing PCX 256-color palette");
            }
            at += 769;
        }
        if (std::any_of(pcx.begin() + at, pcx.end(), [](auto byte) { return byte != 0; })) {
            throw std::invalid_argument("Unsupported PCX trailing data");
        }
        return { width, height, eight, dataEnd };
    }

    inline void CheckNativePcx(std::span<const unsigned char> pcx)
    {
        const auto incoming = InspectPcx(pcx);
        const auto words = incoming.width / (incoming.eightBit ? 2 : 4);
        const auto colors = Read(pcx, 86, 2);
        if (!words || words > 1024 || incoming.height > 512 || Read(pcx, 78, 2) >= 1024 || Read(pcx, 80, 2) >= 512
            || Read(pcx, 82, 2) >= 1024 || Read(pcx, 82, 2) % 16 || Read(pcx, 84, 2) >= 512 || !colors
            || colors > (incoming.eightBit ? 256u : 16u)) {
            throw std::invalid_argument("Native PCX layout exceeds PSX VRAM/CLUT transfer limits");
        }
    }

    inline void CheckPcxReplacement(std::span<const unsigned char> before, std::span<const unsigned char> replacement,
        PcxImport policy = PcxImport::PreserveLayout)
    {
        const auto original = InspectPcx(before);
        if (policy == PcxImport::NativeLayout) {
            CheckNativePcx(replacement);
            return;
        }
        InspectPcx(replacement);
        if (policy != PcxImport::PreserveLayout) {
            throw std::invalid_argument("Unknown PCX import policy");
        }
        for (size_t i = 0; i < 128; ++i) {
            if ((original.eightBit || i < 16 || i >= 64) && before[i] != replacement[i]) {
                throw std::invalid_argument(
                    "Replacement must preserve PCX geometry, format and PCXINFO/VRAM placement");
            }
        }
    }

    struct PcxImage
    {
        uint32_t width, height;
        std::vector<unsigned char> pixels;
        std::vector<uint32_t> palette;
    };

    inline PcxImage DecodePcx(std::span<const unsigned char> pcx)
    {
        const auto layout = InspectPcx(pcx);
        // Bound the decoded raster independently of the compressed entry size.
        if (uint64_t { layout.width } * layout.height > 16 * 1024 * 1024) {
            throw std::out_of_range("Texture exceeds the offline image pixel budget");
        }
        PcxImage image { layout.width, layout.height, {}, {} };
        image.pixels.reserve(size_t { layout.width } * layout.height);
        const size_t colors = layout.eightBit ? 256 : 16;
        const auto palette = layout.eightBit ? layout.dataEnd + 1 : 16;
        for (size_t i = 0; i < colors; ++i) {
            image.palette.push_back(uint32_t { pcx[palette + i * 3] } << 16 | uint32_t { pcx[palette + i * 3 + 1] } << 8
                | pcx[palette + i * 3 + 2]);
        }
        size_t at = 128;
        if (layout.eightBit) {
            while (at < layout.dataEnd) {
                const auto run = ReadPcxRun(pcx, at);
                image.pixels.insert(image.pixels.end(), run.count, run.value);
            }
        } else {
            const auto stride = Read(pcx, 66, 2);
            for (uint32_t y = 0; y < layout.height; ++y) {
                std::array<unsigned char, 128> row {};
                for (size_t i = 0; i < stride * 4;) {
                    const auto run = ReadPcxRun(pcx, at);
                    std::fill_n(row.begin() + i, run.count, run.value);
                    i += run.count;
                }
                for (uint32_t x = 0; x < layout.width; ++x) {
                    unsigned char pixel = 0;
                    for (size_t plane = 0; plane < 4; ++plane) {
                        pixel |=
                            static_cast<unsigned char>(((row[plane * stride + x / 8] >> (7 - x % 8)) & 1) << plane);
                    }
                    image.pixels.push_back(pixel);
                }
            }
        }
        return image;
    }

    inline void AppendPcxRle(std::vector<unsigned char> & output, std::span<const unsigned char> bytes)
    {
        for (size_t i = 0; i < bytes.size();) {
            const auto value = bytes[i];
            size_t count = 1;
            while (count < 62 && count < bytes.size() - i && bytes[i + count] == value) {
                ++count;
            }
            if (count > 1 || value > 0xC0) {
                output.push_back(static_cast<unsigned char>(0xC0 + count));
                output.push_back(value);
            } else {
                output.push_back(value);
            }
            i += count;
        }
    }

    inline std::vector<unsigned char> EncodePcx(std::span<const unsigned char> before, const PcxImage & image)
    {
        const auto original = DecodePcx(before);
        if (image.width != original.width || image.height != original.height
            || image.pixels.size() != original.pixels.size() || image.palette.size() != original.palette.size()) {
            throw std::invalid_argument("Image must preserve the template dimensions and palette capacity");
        }
        if (std::any_of(
                image.pixels.begin(), image.pixels.end(), [&](auto pixel) { return pixel >= image.palette.size(); })
            || std::any_of(image.palette.begin(), image.palette.end(), [](auto color) { return color > 0xFFFFFF; })) {
            throw std::invalid_argument("Invalid texture palette index or RGB color");
        }
        if (image.pixels == original.pixels && image.palette == original.palette) {
            return { before.begin(), before.end() };
        }
        std::vector<unsigned char> output(before.begin(), before.begin() + 128);
        const bool eight = image.palette.size() == 256;
        if (eight) {
            AppendPcxRle(output, image.pixels);
        } else {
            const auto stride = Read(before, 66, 2);
            size_t at = 128;
            for (uint32_t y = 0; y < image.height; ++y) {
                std::array<unsigned char, 128> row {};
                for (size_t i = 0; i < stride * 4;) {
                    const auto run = ReadPcxRun(before, at);
                    std::fill_n(row.begin() + i, run.count, run.value);
                    i += run.count;
                }
                for (uint32_t x = 0; x < image.width; ++x) {
                    for (size_t plane = 0; plane < 4; ++plane) {
                        const auto bit = static_cast<unsigned char>(1 << (7 - x % 8));
                        auto & byte = row[plane * stride + x / 8];
                        byte = static_cast<unsigned char>(
                            (byte & ~bit) | ((image.pixels[size_t { y } * image.width + x] >> plane & 1) ? bit : 0));
                    }
                }
                AppendPcxRle(output, std::span(row).first(stride * 4));
            }
        }
        if (eight) {
            output.push_back(12);
        }
        const size_t palette = eight ? output.size() : 16;
        if (eight) {
            output.resize(output.size() + 768);
        }
        for (size_t i = 0; i < image.palette.size(); ++i) {
            for (size_t channel = 0; channel < 3; ++channel) {
                output[palette + i * 3 + channel] = static_cast<unsigned char>(image.palette[i] >> (16 - channel * 8));
            }
        }
        output.resize((output.size() + 3) / 4 * 4);
        CheckPcxReplacement(before, output);
        return output;
    }

    inline PcxImage MapRgb(const PcxImage & original, std::span<const uint32_t> rgb)
    {
        if (rgb.size() != original.pixels.size()) {
            throw std::invalid_argument("RGB raster does not match the template dimensions");
        }
        std::map<uint32_t, size_t> colors;
        for (const auto color : rgb) {
            if (color > 0xFFFFFF) {
                throw std::invalid_argument("Invalid RGB color");
            }
            colors.emplace(color, SIZE_MAX);
            if (colors.size() > original.palette.size()) {
                throw std::invalid_argument("PNG exceeds the texture's " + std::to_string(original.palette.size())
                    + "-color budget; reduce colors explicitly (no automatic quantization)");
            }
        }
        auto result = original;
        std::vector<bool> used(original.palette.size());
        for (size_t i = 0; i < original.palette.size(); ++i) {
            const auto found = colors.find(original.palette[i]);
            if (found != colors.end() && found->second == SIZE_MAX) {
                found->second = i;
                used[i] = true;
            }
        }
        size_t free = 0;
        for (auto & [color, index] : colors) {
            if (index == SIZE_MAX) {
                while (used.at(free)) {
                    ++free;
                }
                index = free;
                used[free] = true;
                result.palette[free] = color;
            }
        }
        for (size_t i = 0; i < rgb.size(); ++i) {
            if (result.palette[original.pixels[i]] != rgb[i]) {
                result.pixels[i] = static_cast<unsigned char>(colors.at(rgb[i]));
            }
        }
        return result;
    }

    inline void CheckResourceSha256(std::span<const unsigned char> bytes, std::string expectedSha256)
    {
        const auto actual = Sha256Of(bytes);
        if (NormalizeSha256(std::move(expectedSha256)) != actual) {
            throw std::invalid_argument("Effective DAR resource SHA-256 mismatch: actual " + actual);
        }
    }

    struct DarReplacement
    {
        ResourceKey key;
        std::string expectedSha256;
        std::span<const unsigned char> bytes;
        PcxImport pcxImport = PcxImport::PreserveLayout;
        ResourceAction action = ResourceAction::Replace;
        std::optional<ResourceKey> after;
    };

    inline void CheckKmdReplacement(std::span<const unsigned char> before, std::span<const unsigned char> replacement)
    {
        const auto count = KmdObjectCount(before, before.size());
        if (KmdObjectCount(replacement, replacement.size()) != count || Read(before, 0) != Read(replacement, 0)) {
            throw std::invalid_argument("KMD replacement must preserve bone and object counts");
        }
        for (size_t i = 0; i < count; ++i) {
            const auto oldObject = before.subspan(32 + i * 88, 88);
            const auto object = replacement.subspan(32 + i * 88, 88);
            RequireAlignedKmdObject(oldObject, before.size(), 32 + count * 88);
            RequireAlignedKmdObject(object, replacement.size(), 32 + count * 88);
            if (Read(oldObject, 44) != Read(object, 44) || Read(oldObject, 48) != Read(object, 48)) {
                throw std::invalid_argument("KMD replacement must preserve the parent/extension hierarchy");
            }
        }
    }

    inline void CheckReplacement(ResourceKey key, std::span<const unsigned char> before,
        std::span<const unsigned char> replacement, PcxImport policy = PcxImport::PreserveLayout)
    {
        if (key.extension == 'p') {
            CheckPcxReplacement(before, replacement, policy);
        } else if (key.extension == 'k') {
            if (policy != PcxImport::PreserveLayout) {
                throw std::invalid_argument("Native PCX import policy cannot be used for KMD resources");
            }
            CheckKmdReplacement(before, replacement);
        } else if (IsFixedBinary(key)) {
            if (policy != PcxImport::PreserveLayout) {
                throw std::invalid_argument("Native PCX import policy cannot be used for binary resources");
            }
            if (before.empty() || replacement.empty()) {
                throw std::invalid_argument("Binary g/r/b resources must be nonempty");
            }
        } else {
            throw std::invalid_argument("Only PCX p, KMD k and binary g/r/b resources can be replaced");
        }
    }

    // A member with no original to preserve: PCX must carry a native layout, KMD must be self-consistent.
    inline void CheckNewResource(ResourceKey key, std::span<const unsigned char> bytes, PcxImport policy)
    {
        if (key.extension == 'p') {
            if (policy != PcxImport::NativeLayout) {
                throw std::invalid_argument("Added PCX resources must use the pcx-native format");
            }
            CheckNativePcx(bytes);
        } else if (key.extension == 'k') {
            if (policy != PcxImport::PreserveLayout) {
                throw std::invalid_argument("Native PCX import policy cannot be used for KMD resources");
            }
            const auto count = KmdObjectCount(bytes, bytes.size());
            for (size_t i = 0; i < count; ++i) {
                RequireAlignedKmdObject(bytes.subspan(32 + i * 88, 88), bytes.size(), 32 + count * 88);
            }
        } else if (IsFixedBinary(key)) {
            if (policy != PcxImport::PreserveLayout || bytes.empty()) {
                throw std::invalid_argument("Added binary g/r/b resources must be nonempty raw data");
            }
        } else {
            throw std::invalid_argument("Only PCX p, KMD k and binary g/r/b resources can be added");
        }
    }

    inline std::vector<unsigned char> ReplaceDarMany(
        std::span<const unsigned char> dar, std::span<const DarReplacement> replacements)
    {
        if (replacements.empty()) {
            throw std::invalid_argument("At least one DAR replacement is required");
        }
        std::map<ResourceKey, const DarReplacement *> selected;
        for (const auto & replacement : replacements) {
            if (!selected.emplace(replacement.key, &replacement).second) {
                throw std::invalid_argument("Duplicate DAR replacement key");
            }
        }
        const auto entries = ParseDar(dar);
        std::set<ResourceKey> present, duplicated;
        for (const auto & entry : entries) {
            if (!present.insert(entry.key).second) {
                duplicated.insert(entry.key);
            }
        }
        struct Member
        {
            ResourceKey key;
            const DarEntry *entry;
            std::span<const unsigned char> bytes;
        };
        std::vector<Member> members;
        std::vector<const DarReplacement *> pending;
        for (const auto & replacement : replacements) {
            if (duplicated.contains(replacement.key)
                || (replacement.after && duplicated.contains(*replacement.after))) {
                throw std::invalid_argument("Ambiguous duplicate DAR resource key");
            }
            if (replacement.action == ResourceAction::Add) {
                if (present.contains(replacement.key)) {
                    throw std::invalid_argument("Added DAR resource key is already present");
                }
                CheckNewResource(replacement.key, replacement.bytes, replacement.pcxImport);
                pending.push_back(&replacement);
            } else if (!present.contains(replacement.key)) {
                throw std::invalid_argument("DAR resource key is absent");
            }
        }
        uint64_t size = 0;
        for (const auto & entry : entries) {
            auto bytes = dar.subspan(entry.header + 8, entry.size);
            if (const auto match = selected.find(entry.key); match != selected.end()) {
                const auto & replacement = *match->second;
                CheckResourceSha256(bytes, replacement.expectedSha256);
                if (replacement.action == ResourceAction::Remove) {
                    continue;
                }
                CheckReplacement(entry.key, bytes, replacement.bytes, replacement.pcxImport);
                bytes = replacement.bytes;
            }
            members.push_back({ entry.key, &entry, bytes });
        }
        // Anchors may name members added by the same batch, so place additions until none resolve.
        while (!pending.empty()) {
            const auto remaining = pending.size();
            std::erase_if(pending, [&](const DarReplacement * add) {
                auto at = members.end();
                if (add->after) {
                    at = std::find_if(
                        members.begin(), members.end(), [&](const Member & member) { return member.key == *add->after; });
                    if (at == members.end()) {
                        return false;
                    }
                    ++at;
                }
                members.insert(at, { add->key, nullptr, add->bytes });
                return true;
            });
            if (pending.size() == remaining) {
                throw std::invalid_argument("Added DAR resource anchor is absent");
            }
        }
        if (members.empty()) {
            throw std::invalid_argument("A DAR must keep at least one resource");
        }
        for (const auto & member : members) {
            size += 8 + member.bytes.size() + (4 - member.bytes.size() % 4) % 4;
        }
        if (size > 0x7FFF * PayloadSize) {
            throw std::out_of_range("Replacement DAR exceeds the stage sector limit");
        }
        std::vector<unsigned char> output;
        output.reserve(static_cast<size_t>(size));
        for (const auto & member : members) {
            const auto header = output.size();
            const auto count = member.bytes.size() + (4 - member.bytes.size() % 4) % 4;
            if (member.entry) {
                output.insert(output.end(), dar.begin() + member.entry->header, dar.begin() + member.entry->header + 8);
            } else {
                output.resize(header + 8);
                Put(output, header, member.key.id, 2);
                Put(output, header + 2, member.key.extension, 2);
            }
            Put(output, header + 4, static_cast<uint32_t>(count));
            output.insert(output.end(), member.bytes.begin(), member.bytes.end());
            output.resize(header + 8 + count);
        }
        return output;
    }

    inline std::vector<unsigned char> ReplaceDar(std::span<const unsigned char> dar, ResourceKey key,
        std::string expectedSha256, std::span<const unsigned char> replacement,
        PcxImport policy = PcxImport::PreserveLayout)
    {
        const DarReplacement request { key, std::move(expectedSha256), replacement, policy };
        return ReplaceDarMany(dar, std::span(&request, 1));
    }

    struct StageTag
    {
        unsigned char mode;
        unsigned char extension;
        size_t size;
        size_t offset;
    };

    inline std::vector<StageTag> ParseStageHeader(
        std::span<const unsigned char> stage, size_t stageSize, bool allowZeroTail = false)
    {
        if (stage.size() < PayloadSize || stageSize < PayloadSize || stageSize % PayloadSize || stage[0] != 1
            || stageSize / PayloadSize > 0x7FFF || Read(stage, 2, 2) != stageSize / PayloadSize) {
            throw std::invalid_argument("Invalid resource stage header/sector count");
        }
        std::vector<StageTag> tags;
        size_t offset = PayloadSize;
        bool cache = false;
        uint32_t previous = 0;
        for (size_t at = 4;; at += 8) {
            if (at + 8 > PayloadSize) {
                throw std::invalid_argument("Unterminated stage tag table");
            }
            const auto mode = stage[at + 2], ext = stage[at + 3];
            if (!mode) {
                break;
            }
            if ((mode != 'n' && mode != 's' && mode != 'r' && mode != 'c') || !ext) {
                throw std::invalid_argument("Unsupported stage resource tag");
            }
            const auto size = Read(stage, at + 4);
            if (size > INT32_MAX) {
                throw std::invalid_argument("Negative stage resource size/offset");
            }
            tags.push_back({ mode, ext, size, offset });
            if (mode == 'c' && ext != 0xFF) {
                if (cache && size < previous) {
                    throw std::invalid_argument("Nonmonotonic stage cache offsets");
                }
                cache = true;
                previous = size;
                continue;
            }
            if (cache && (mode != 'c' || ext != 0xFF || previous > size)) {
                throw std::invalid_argument("Invalid stage cache group boundary");
            }
            cache = false;
            if (offset > stageSize || size > stageSize - offset || Padded(size) > stageSize - offset) {
                throw std::invalid_argument("Stage resource exceeds its allocation");
            }
            offset += Padded(size);
        }
        if (cache
            || (offset != stageSize
                && (!allowZeroTail || stage.size() != stageSize
                    || std::any_of(stage.begin() + offset, stage.end(), [](auto byte) { return byte != 0; })))) {
            throw std::invalid_argument("Stage resource layout does not close");
        }
        return tags;
    }

    inline std::vector<StageTag> ParseStage(std::span<const unsigned char> stage)
    {
        return ParseStageHeader(stage, stage.size());
    }

    struct ResourceInfo
    {
        DarSelector selector;
        size_t size;
        std::string sha256;
    };
    struct ResourceReplacement
    {
        DarSelector selector;
        std::string expectedSha256;
        std::span<const unsigned char> bytes;
        PcxImport pcxImport = PcxImport::PreserveLayout;
        ResourceAction action = ResourceAction::Replace;
        std::optional<ResourceKey> after;
    };

    class StageResources
    {
    public:
        explicit StageResources(std::vector<unsigned char> stage) : bytes(std::move(stage)), tags(ParseStage(bytes)) {}

        const std::vector<StageTag> & Tags() const { return tags; }

        size_t ResourceOffset(DarSelector selector) const
        {
            if (IsDirect(selector.tag)) {
                if (DirectKey(selector.tag) != selector.entry) {
                    throw std::invalid_argument("Direct resource key does not match its tag");
                }
                return static_cast<size_t>(DirectResource(selector.tag).data() - bytes.data());
            }
            const auto dar = Archive(selector.tag);
            return static_cast<size_t>(dar.data() - bytes.data()) + FindDar(dar, selector.entry).header + 8;
        }

        std::optional<DarSelector> SelectorAt(size_t offset) const
        {
            for (size_t i = 0; i < tags.size(); ++i) {
                if ((tags[i].mode == 'n' || tags[i].mode == 'r') && tags[i].extension == 'd') {
                    const auto dar = Archive(i);
                    for (const auto & entry : ParseDar(dar)) {
                        const auto start = static_cast<size_t>(dar.data() - bytes.data()) + entry.header + 8;
                        if (offset >= start && offset - start < entry.size) {
                            return DarSelector { i, entry.key };
                        }
                    }
                } else if (IsDirect(i)) {
                    const auto resource = DirectResource(i);
                    const auto start = static_cast<size_t>(resource.data() - bytes.data());
                    if (offset >= start && offset - start < resource.size()) {
                        return DarSelector { i, DirectKey(i) };
                    }
                }
            }
            return {};
        }

        std::vector<ResourceInfo> Catalog() const
        {
            std::vector<ResourceInfo> result;
            for (size_t i = 0; i < tags.size(); ++i) {
                if ((tags[i].mode == 'n' || tags[i].mode == 'r') && tags[i].extension == 'd') {
                    const auto dar = Archive(i);
                    for (const auto entry : ParseDar(dar)) {
                        result.push_back(
                            { { i, entry.key }, entry.size, Sha256Of(dar.subspan(entry.header + 8, entry.size)) });
                    }
                } else if (IsDirect(i)) {
                    const auto key = DirectKey(i);
                    const auto resource = DirectResource(i);
                    result.push_back({ { i, key }, resource.size(), Sha256Of(resource) });
                }
            }
            if (result.empty()) {
                throw std::invalid_argument("Stage has no DAR, cached or sb binary resources");
            }
            return result;
        }

        std::vector<unsigned char> Export(DarSelector selector) const
        {
            if (IsDirect(selector.tag)) {
                if (DirectKey(selector.tag) != selector.entry) {
                    throw std::invalid_argument("Direct resource key does not match its tag");
                }
                const auto resource = DirectResource(selector.tag);
                return { resource.begin(), resource.end() };
            }
            const auto dar = Archive(selector.tag);
            const auto entry = FindDar(dar, selector.entry);
            return { dar.begin() + entry.header + 8, dar.begin() + entry.header + 8 + entry.size };
        }

        std::vector<unsigned char> Replace(DarSelector selector, std::string expectedSha256,
            std::span<const unsigned char> replacement, PcxImport policy = PcxImport::PreserveLayout) const
        {
            const ResourceReplacement request { selector, std::move(expectedSha256), replacement, policy };
            return ReplaceMany(std::span(&request, 1));
        }

        std::vector<unsigned char> ReplaceMany(std::span<const ResourceReplacement> replacements) const
        {
            if (replacements.empty()) {
                throw std::invalid_argument("At least one resource replacement is required");
            }
            std::map<size_t, std::vector<DarReplacement>> groups;
            for (const auto & replacement : replacements) {
                groups[replacement.selector.tag].push_back({ replacement.selector.entry, replacement.expectedSha256,
                    replacement.bytes, replacement.pcxImport, replacement.action, replacement.after });
            }
            std::map<size_t, std::vector<unsigned char>> changed;
            for (const auto & [index, requests] : groups) {
                if (IsDirect(index)) {
                    if (std::any_of(requests.begin(), requests.end(),
                            [](const auto & request) { return request.action != ResourceAction::Replace; })) {
                        throw std::invalid_argument("Cached and sb binary resources can only be replaced");
                    }
                    if (requests.size() != 1 || DirectKey(index) != requests.front().key) {
                        throw std::invalid_argument("Direct resource requires one matching key per tag");
                    }
                    const auto before = DirectResource(index);
                    const auto & request = requests.front();
                    CheckResourceSha256(before, request.expectedSha256);
                    CheckReplacement(request.key, before, request.bytes, request.pcxImport);
                    if (!std::equal(before.begin(), before.end(), request.bytes.begin(), request.bytes.end())) {
                        changed.emplace(index, std::vector<unsigned char>(request.bytes.begin(), request.bytes.end()));
                    }
                    continue;
                }
                const auto dar = Archive(index);
                auto updated = ReplaceDarMany(dar, requests);
                if (std::equal(updated.begin(), updated.end(), dar.begin(), dar.end())) {
                    continue;
                }
                const auto & tag = tags.at(index);
                const auto padding = std::span(bytes).subspan(tag.offset + tag.size, Padded(tag.size) - tag.size);
                if (std::any_of(padding.begin(), padding.end(), [](auto byte) { return byte != 0; })) {
                    throw std::invalid_argument("Cannot consume nonzero DAR alignment padding");
                }
                changed.emplace(index, std::move(updated));
            }
            if (changed.empty()) {
                return bytes;
            }
            std::vector<unsigned char> output(bytes.begin(), bytes.begin() + PayloadSize);
            const auto append = [&](std::span<const unsigned char> data) {
                if (Padded(data.size()) > 0x7FFF * PayloadSize - output.size()) {
                    throw std::out_of_range("Rebuilt stage exceeds the signed sector count");
                }
                const auto start = output.size();
                output.insert(output.end(), data.begin(), data.end());
                output.resize(start + Padded(data.size()));
            };
            for (size_t i = 0; i < tags.size(); ++i) {
                const auto & tag = tags[i];
                if (tag.mode == 'c' && tag.extension != 0xFF) {
                    size_t end = i;
                    bool edited = false;
                    while (end < tags.size() && tags[end].mode == 'c' && tags[end].extension != 0xFF) {
                        edited = changed.contains(end++) || edited;
                    }
                    if (end == tags.size()) {
                        throw std::invalid_argument("Missing cache group boundary");
                    }
                    const auto & boundary = tags[end];
                    if (edited) {
                        const auto padding = std::span(bytes).subspan(
                            boundary.offset + boundary.size, Padded(boundary.size) - boundary.size);
                        if (std::any_of(padding.begin(), padding.end(), [](auto byte) { return byte != 0; })) {
                            throw std::invalid_argument("Cannot consume nonzero cache alignment padding");
                        }
                        std::vector<unsigned char> cache(
                            bytes.begin() + tag.offset, bytes.begin() + tag.offset + tag.size);
                        for (size_t j = i; j < end; ++j) {
                            Put(output, 4 + j * 8 + 4, static_cast<uint32_t>(cache.size()));
                            const auto original = DirectResource(j);
                            const std::span<const unsigned char> resource =
                                changed.contains(j) ? std::span<const unsigned char>(changed.at(j)) : original;
                            const auto size = resource.size() + (4 - resource.size() % 4) % 4;
                            if (cache.size() > 0x7FFF * PayloadSize || size > 0x7FFF * PayloadSize - cache.size()) {
                                throw std::out_of_range("Rebuilt cache exceeds the stage sector limit");
                            }
                            cache.insert(cache.end(), resource.begin(), resource.end());
                            cache.resize(cache.size() + (4 - cache.size() % 4) % 4);
                        }
                        Put(output, 4 + end * 8 + 4, static_cast<uint32_t>(cache.size()));
                        append(cache);
                    } else {
                        append(std::span(bytes).subspan(tag.offset, Padded(boundary.size)));
                    }
                    i = end;
                    continue;
                }
                if (const auto updated = changed.find(i); updated != changed.end()) {
                    Put(output, 4 + i * 8 + 4, static_cast<uint32_t>(updated->second.size()));
                    if (tag.mode == 's' && tag.extension == 'b' && updated->second.size() == tag.size) {
                        const auto start = output.size();
                        append(std::span(bytes).subspan(tag.offset, Padded(tag.size)));
                        std::copy(updated->second.begin(), updated->second.end(), output.begin() + start);
                    } else {
                        append(updated->second);
                    }
                } else {
                    append(std::span(bytes).subspan(tag.offset, Padded(tag.size)));
                }
            }
            Put(output, 2, static_cast<uint32_t>(output.size() / PayloadSize), 2);
            ParseStage(output);
            return output;
        }

    private:
        bool IsDirect(size_t index) const
        {
            return index < tags.size()
                && ((tags[index].mode == 'c' && tags[index].extension != 0xFF)
                    || (tags[index].mode == 's' && tags[index].extension == 'b'));
        }

        ResourceKey DirectKey(size_t index) const
        {
            if (!IsDirect(index)) {
                throw std::invalid_argument("Select a cached resource or sb binary tag, not a cache boundary");
            }
            return { static_cast<uint16_t>(Read(bytes, 4 + index * 8, 2)), tags[index].extension };
        }

        std::span<const unsigned char> DirectResource(size_t index) const
        {
            DirectKey(index);
            if (tags[index].mode == 's') {
                return std::span(bytes).subspan(tags[index].offset, tags[index].size);
            }
            if (index + 1 >= tags.size() || tags[index + 1].mode != 'c') {
                throw std::invalid_argument("Missing cached resource boundary");
            }
            return std::span(bytes).subspan(
                tags[index].offset + tags[index].size, tags[index + 1].size - tags[index].size);
        }

        std::span<const unsigned char> Archive(size_t tagIndex) const
        {
            if (tagIndex >= tags.size() || (tags[tagIndex].mode != 'n' && tags[tagIndex].mode != 'r')
                || tags[tagIndex].extension != 'd') {
                throw std::invalid_argument("Select a resident rd or file-resident nd/DAR tag index");
            }
            const auto & tag = tags[tagIndex];
            return std::span(bytes).subspan(tag.offset, tag.size);
        }
        std::vector<unsigned char> bytes;
        std::vector<StageTag> tags;
    };
} // namespace Ketchup::Resources

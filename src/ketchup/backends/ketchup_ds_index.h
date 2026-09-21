#pragma once

#include "ketchup_package.h"

namespace Ketchup::DS
{
    using Bytes = std::vector<unsigned char>;
    inline constexpr size_t IndexLimit = 4 * 1024 * 1024;
    inline constexpr size_t EntryLimit = 16384;

    inline uint32_t Read(std::span<const unsigned char> bytes, size_t at, size_t count)
    {
        if (count > 4 || at > bytes.size() || count > bytes.size() - at) {
            throw std::out_of_range("DS index read exceeds its input");
        }
        uint32_t value = 0;
        for (size_t i = 0; i < count; ++i) {
            value |= uint32_t { bytes[at + i] } << (i * 8);
        }
        return value;
    }

    inline void Write32(Bytes & bytes, size_t at, uint32_t value)
    {
        if (at > bytes.size() || 4 > bytes.size() - at) {
            throw std::out_of_range("DS index write exceeds its output");
        }
        for (size_t i = 0; i < 4; ++i) {
            bytes[at + i] = static_cast<unsigned char>(value >> (i * 8));
        }
    }

    inline size_t Offset(std::span<const unsigned char> bytes, size_t base, uint32_t relative)
    {
        if (base > bytes.size() || relative > bytes.size() - base) {
            throw std::out_of_range("DS PSB offset exceeds its input");
        }
        return base + relative;
    }

    inline uint32_t HeaderChecksum(std::span<const unsigned char> bytes)
    {
        if (bytes.size() < 44) {
            throw std::invalid_argument("Truncated DS PSB header");
        }
        uint32_t a = 1, b = 0;
        for (const auto byte : bytes.subspan(8, 32)) {
            a = (a + byte) % 65521;
            b = (b + a) % 65521;
        }
        return (b << 16) | a;
    }

    struct Array
    {
        std::vector<uint32_t> values;
        size_t end;
    };

    inline Array ReadArray(std::span<const unsigned char> bytes, size_t at)
    {
        const auto countWidth = Read(bytes, at, 1);
        if (countWidth < 13 || countWidth > 16) {
            throw std::invalid_argument("Invalid PSB array count");
        }
        const auto count = Read(bytes, at + 1, countWidth - 12);
        at += countWidth - 10;
        const auto width = Read(bytes, at - 1, 1);
        if (width < 13 || width > 16 || count > 65536) {
            throw std::invalid_argument("Invalid or excessive PSB array");
        }
        const auto size = static_cast<size_t>(count) * (width - 12);
        if (at > bytes.size() || size > bytes.size() - at) {
            throw std::out_of_range("Truncated PSB array");
        }
        Array result { {}, at + size };
        result.values.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            result.values.push_back(Read(bytes, at + i * (width - 12), width - 12));
        }
        return result;
    }

    struct Entry
    {
        std::string path;
        uint32_t offset, bytes, stringId;
        bool operator==(const Entry &) const = default;
    };

    class Index
    {
    public:
        explicit Index(std::span<const unsigned char> input, size_t bundleSize)
        {
            if (input.size() < 44 || input.size() > IndexLimit || Read(input, 0, 4) != 0x00425350
                || Read(input, 4, 2) != 3 || Read(input, 6, 2) != 0 || Read(input, 8, 4) != 44
                || HeaderChecksum(input) != Read(input, 40, 4)) {
                throw std::invalid_argument("DS index requires an unencrypted, checksummed PSB v3");
            }
            original.assign(input.begin(), input.end());
            for (size_t at = 12; at <= 36; at += 4) {
                if (Read(input, at, 4) < 44 || Read(input, at, 4) > input.size()) {
                    throw std::invalid_argument("Invalid DS PSB section offset");
                }
            }
            const auto names = ReadArray(input, Read(input, 12, 4));
            const auto parents = ReadArray(input, names.end);
            if (names.values.size() != parents.values.size()) {
                throw std::invalid_argument("Invalid DS PSB name trie");
            }
            const auto key = [&](std::string_view name) {
                uint32_t node = 0;
                for (size_t i = 0; i <= name.size(); ++i) {
                    if (node >= names.values.size()) {
                        throw std::invalid_argument("Invalid DS PSB name node");
                    }
                    const auto next =
                        uint64_t { names.values[node] } + (i == name.size() ? 0 : static_cast<unsigned char>(name[i]));
                    if (next >= parents.values.size() || parents.values[static_cast<size_t>(next)] != node) {
                        throw std::invalid_argument("Required DS PSB property is missing");
                    }
                    if (i == name.size()) {
                        return names.values[static_cast<size_t>(next)];
                    }
                    node = static_cast<uint32_t>(next);
                }
                throw std::logic_error("Unreachable PSB key lookup");
            };
            listKey = key("list");
            pathKey = key("path");
            offsetKey = key("offset");
            bytesKey = key("bytes");
            const auto root = Dictionary(Read(input, 36, 4));
            if (root.size() != 1 || !root.contains(listKey)) {
                throw std::invalid_argument("Unsupported DS index root");
            }
            const auto list = root.at(listKey);
            if (Read(input, list, 1) != 32) {
                throw std::invalid_argument("DS index list is not an array");
            }
            const auto elements = ReadArray(input, list + 1);
            if (elements.values.empty() || elements.values.size() > EntryLimit) {
                throw std::out_of_range("Invalid DS resource count");
            }
            const auto strings = ReadArray(input, Read(input, 16, 4));
            std::set<std::string> paths;
            for (const auto offset : elements.values) {
                const auto item = Dictionary(Offset(input, elements.end, offset));
                if (item.size() != 3 || !item.contains(pathKey) || !item.contains(offsetKey)
                    || !item.contains(bytesKey)) {
                    throw std::invalid_argument("Unsupported DS index entry");
                }
                const auto text = item.at(pathKey);
                const auto tag = Read(input, text, 1);
                if (tag < 21 || tag > 24) {
                    throw std::invalid_argument("DS resource path is not a PSB string");
                }
                const auto id = Read(input, text + 1, tag - 20);
                if (id >= strings.values.size()) {
                    throw std::invalid_argument("Invalid DS PSB string ID");
                }
                const auto start = Offset(input, Read(input, 20, 4), strings.values[id]);
                if (start >= input.size()) {
                    throw std::out_of_range("DS PSB string exceeds its input");
                }
                const auto end = std::find(input.begin() + start, input.begin() + (std::min)(input.size(), start + 242),
                    static_cast<unsigned char>(0));
                if (end == input.begin() + (std::min)(input.size(), start + 242)) {
                    throw std::invalid_argument("Unterminated DS resource path");
                }
                std::string path(input.begin() + start, end);
                const auto from = Integer(item.at(offsetKey)), count = Integer(item.at(bytesKey));
                if (!Packages::ValidResourcePath(path) || !paths.insert(path).second || from > bundleSize
                    || count > bundleSize - from) {
                    throw std::invalid_argument("Invalid, duplicate or out-of-bounds DS resource");
                }
                entries.push_back({ std::move(path), from, count, id });
            }
        }

        const std::vector<Entry> & Entries() const { return entries; }
        const Entry & Find(const std::string & path) const
        {
            const auto found =
                std::find_if(entries.begin(), entries.end(), [&](const auto & entry) { return entry.path == path; });
            if (found == entries.end()) {
                throw std::invalid_argument("Unknown DS resource: " + path);
            }
            return *found;
        }

        Bytes Encode(const std::vector<Entry> & updated) const
        {
            if (updated.size() != entries.size()) {
                throw std::invalid_argument("DS resource IDs cannot be added or removed");
            }
            std::vector<Bytes> items;
            for (size_t i = 0; i < updated.size(); ++i) {
                const auto & entry = updated[i];
                if (entry.path != entries[i].path || entry.stringId != entries[i].stringId) {
                    throw std::invalid_argument("DS index paths and string IDs must remain unchanged");
                }
                std::map<uint32_t, Bytes> fields { { bytesKey, Number(entry.bytes, 8) },
                    { offsetKey, Number(entry.offset, 8) }, { pathKey, Number(entry.stringId, 24) } };
                items.push_back(Dict(fields));
            }
            const auto tree = Dict({ { listKey, List(items) } });
            if (tree.size() > IndexLimit - original.size()) {
                throw std::out_of_range("Compiled DS index exceeds its budget");
            }
            auto output = original;
            // Preserve all original name/string/chunk tables; only the root points at the new tree.
            Write32(output, 36, static_cast<uint32_t>(output.size()));
            output.insert(output.end(), tree.begin(), tree.end());
            Write32(output, 40, HeaderChecksum(output));
            return output;
        }

    private:
        std::map<uint32_t, size_t> Dictionary(size_t at) const
        {
            if (Read(original, at, 1) != 33) {
                throw std::invalid_argument("DS index value is not a dictionary");
            }
            const auto keys = ReadArray(original, at + 1), offsets = ReadArray(original, keys.end);
            if (keys.values.size() != offsets.values.size() || keys.values.size() > 4) {
                throw std::invalid_argument("Invalid DS index dictionary");
            }
            std::map<uint32_t, size_t> result;
            for (size_t i = 0; i < keys.values.size(); ++i) {
                if ((i && keys.values[i] <= keys.values[i - 1])
                    || !result.emplace(keys.values[i], Offset(original, offsets.end, offsets.values[i])).second) {
                    throw std::invalid_argument("Unsorted or duplicate DS PSB property");
                }
            }
            return result;
        }
        uint32_t Integer(size_t at) const
        {
            const auto tag = Read(original, at, 1);
            if (tag < 4 || tag > 8) {
                throw std::invalid_argument("DS index requires bounded integer offsets and lengths");
            }
            const auto width = tag - 4, value = Read(original, at + 1, width);
            if (width && (value & (uint32_t { 0x80 } << ((width - 1) * 8)))) {
                throw std::invalid_argument("Negative DS index offset or length");
            }
            return value;
        }
        static Bytes Number(uint32_t value, unsigned char tag)
        {
            Bytes result(5);
            result[0] = tag;
            Write32(result, 1, value);
            return result;
        }
        static Bytes ArrayBytes(const std::vector<uint32_t> & values)
        {
            Bytes bytes(6 + values.size() * 4);
            bytes[0] = bytes[5] = 16;
            Write32(bytes, 1, static_cast<uint32_t>(values.size()));
            for (size_t i = 0; i < values.size(); ++i) {
                Write32(bytes, 6 + i * 4, values[i]);
            }
            return bytes;
        }
        static Bytes List(const std::vector<Bytes> & items, const std::vector<uint32_t> *keys = nullptr)
        {
            Bytes payload;
            std::vector<uint32_t> offsets;
            for (const auto & item : items) {
                offsets.push_back(static_cast<uint32_t>(payload.size()));
                payload.insert(payload.end(), item.begin(), item.end());
            }
            Bytes bytes { static_cast<unsigned char>(keys ? 33 : 32) };
            if (keys) {
                const auto encoded = ArrayBytes(*keys);
                bytes.insert(bytes.end(), encoded.begin(), encoded.end());
            }
            const auto encoded = ArrayBytes(offsets);
            bytes.insert(bytes.end(), encoded.begin(), encoded.end());
            bytes.insert(bytes.end(), payload.begin(), payload.end());
            return bytes;
        }
        static Bytes Dict(const std::map<uint32_t, Bytes> & fields)
        {
            std::vector<uint32_t> keys;
            std::vector<Bytes> values;
            for (const auto & [key, value] : fields) {
                keys.push_back(key);
                values.push_back(value);
            }
            return List(values, &keys);
        }
        Bytes original;
        std::vector<Entry> entries;
        uint32_t listKey = 0, pathKey = 0, offsetKey = 0, bytesKey = 0;
    };
} // namespace Ketchup::DS

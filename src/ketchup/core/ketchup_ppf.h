#pragma once

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace Ketchup
{
    inline constexpr std::string_view RelocationDescription = "Ketchup v2 controlled stage relocation";

    class Ppf3
    {
    public:
        explicit Ppf3(std::vector<unsigned char> input) : bytes(std::move(input))
        {
            if (bytes.size() < 60 || !Matches(0, "PPF30") || bytes[5] != 2) {
                throw std::invalid_argument("Invalid or truncated PPF3 header");
            }
            if (bytes[56] > 1 || bytes[57] > 1 || bytes[58] > 1) {
                throw std::invalid_argument("Unsupported PPF3 image type or flags");
            }
            begin = bytes[57] ? 1084 : 60;
            end = bytes.size();
            if (end >= 18 && Matches(end - 18, "@END_FILE_ID.DIZ")) {
                const size_t length = bytes[end - 2] | (size_t { bytes[end - 1] } << 8);
                if (end < length + 36 || !Matches(end - length - 36, "@BEGIN_FILE_ID.DIZ")) {
                    throw std::invalid_argument("Invalid PPF3 FILE_ID.DIZ trailer");
                }
                end -= length + 36;
            }
            if (end < begin) {
                throw std::invalid_argument("Truncated PPF3 block check or trailer");
            }
            size_t position = begin;
            while (position < end) {
                if (end - position < 9) {
                    throw std::invalid_argument("Truncated PPF3 record header");
                }
                const size_t count = bytes[position + 8];
                if (count == 0) {
                    throw std::invalid_argument("Empty PPF3 record");
                }
                const size_t length = 9 + count * (HasUndo() ? 2 : 1);
                if (length > end - position) {
                    throw std::invalid_argument("Truncated PPF3 record data");
                }
                position += length;
                ++recordCount;
            }
        }

        bool IsRawImage() const { return bytes[56] == 0; }
        bool HasBlockCheck() const { return bytes[57] != 0; }
        bool HasUndo() const { return bytes[58] != 0; }
        size_t RecordCount() const { return recordCount; }
        std::string_view Description() const
        {
            return std::string_view(reinterpret_cast<const char *>(bytes.data() + 6), 50);
        }
        std::span<const unsigned char> BlockCheck() const
        {
            return HasBlockCheck() ? std::span<const unsigned char>(bytes).subspan(60, 1024)
                                   : std::span<const unsigned char> {};
        }

        template<class Apply>
        bool ForEach(Apply apply)
        {
            for (size_t position = begin; position < end;) {
                uint64_t offset = 0;
                for (size_t i = 0; i < 8; ++i) {
                    offset |= uint64_t { bytes[position + i] } << (8 * i);
                }
                const size_t count = bytes[position + 8];
                if (!apply(offset, std::span<unsigned char>(bytes).subspan(position + 9, count))) {
                    return false;
                }
                position += 9 + count * (HasUndo() ? 2 : 1);
            }
            return true;
        }

    private:
        bool Matches(size_t offset, std::string_view text) const
        {
            if (offset > bytes.size() || text.size() > bytes.size() - offset) {
                return false;
            }
            for (size_t i = 0; i < text.size(); ++i) {
                if (bytes[offset + i] != static_cast<unsigned char>(text[i])) {
                    return false;
                }
            }
            return true;
        }

        std::vector<unsigned char> bytes;
        size_t begin = 0;
        size_t end = 0;
        size_t recordCount = 0;
    };
} // namespace Ketchup

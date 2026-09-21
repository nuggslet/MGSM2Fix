#pragma once

#include "ketchup_delta.h"
#include "ketchup_sha256.h"

namespace Ketchup
{
    // A complete raw image, with immutable source references instead of shifted-tail writes.
    class CopyImage
    {
    public:
        explicit CopyImage(uint64_t sourceSize) : sourceSize(sourceSize)
        {
            if (sourceSize > DeltaImageLimit) {
                throw std::out_of_range("Copy-image source exceeds 4 GiB");
            }
        }

        uint64_t Size() const { return size; }
        uint64_t SourceSize() const { return sourceSize; }
        size_t ExtentCount() const { return extents.size(); }
        size_t LiteralBytes() const { return literals.size(); }

        void AppendSource(uint64_t offset, uint64_t count)
        {
            if (offset > sourceSize || count > sourceSize - offset) {
                throw std::out_of_range("Copy-image reference exceeds its source");
            }
            Append(false, offset, count);
        }

        void AppendLiteral(std::span<const unsigned char> bytes)
        {
            if (bytes.size() > PatchByteLimit - literals.size()) {
                throw std::out_of_range("Copy-image literal budget exceeded");
            }
            Append(true, literals.size(), bytes.size());
            literals.insert(literals.end(), bytes.begin(), bytes.end());
        }

        bool TryAppendTarget(uint64_t offset, uint64_t count)
        {
            if (offset >= size || count > DeltaImageLimit - size) {
                throw std::out_of_range("Copy-image target reference is unwritten or exceeds 4 GiB");
            }
            // Repeated/fragmented target copies are cheaper as a single literal than
            // thousands of flattened references. The decoder already has their bytes.
            if (count > size - offset) {
                return false;
            }
            std::array<Extent, 8> parts;
            size_t used = 0;
            while (count) {
                if (used == parts.size()) {
                    return false;
                }
                const auto found = std::lower_bound(extents.begin(), extents.end(), offset,
                    [](const Extent & entry, uint64_t address) { return entry.target + entry.size <= address; });
                const auto extent = *found;
                const auto within = offset - extent.target;
                const auto take = (std::min)(count, extent.size - within);
                parts[used++] = { 0, extent.offset + within, take, extent.literal };
                offset += take;
                count -= take;
            }
            for (size_t i = 0; i < used; ++i) {
                Append(parts[i].literal, parts[i].offset, parts[i].size);
            }
            return true;
        }

        void Read(const PatchSource & source, uint64_t offset, std::span<unsigned char> bytes) const
        {
            if (source.size != sourceSize || offset > size || bytes.size() > size - offset) {
                throw std::out_of_range("Copy-image read exceeds its image or source identity");
            }
            auto extent = std::lower_bound(extents.begin(), extents.end(), offset,
                [](const Extent & entry, uint64_t address) { return entry.target + entry.size <= address; });
            while (!bytes.empty()) {
                if (extent == extents.end()) {
                    throw std::logic_error("Incomplete copy-image coverage");
                }
                const auto within = offset - extent->target;
                const auto count = static_cast<size_t>((std::min)(uint64_t { bytes.size() }, extent->size - within));
                const auto address = extent->offset + within;
                if (extent->literal) {
                    std::copy_n(literals.begin() + static_cast<size_t>(address), count, bytes.begin());
                } else {
                    source.Read(address, bytes.first(count));
                }
                offset += count;
                bytes = bytes.subspan(count);
                ++extent;
            }
        }

        std::vector<unsigned char> Encode(const std::string & key) const
        {
            const auto normalized = NormalizeSha256(key);
            std::vector<unsigned char> body;
            Number(body, sourceSize);
            Number(body, size);
            Number(body, extents.size());
            Number(body, literals.size());
            for (const auto & extent : extents) {
                body.push_back(extent.literal ? 1 : 0);
                Number(body, extent.offset);
                Number(body, extent.size);
            }
            body.insert(body.end(), literals.begin(), literals.end());
            if (body.size() > PatchByteLimit - 136) {
                throw std::out_of_range("Copy-image cache budget exceeded");
            }
            constexpr std::string_view magic = "KTCOPY01";
            const auto digest = Sha256Of(body);
            std::vector<unsigned char> output(magic.begin(), magic.end());
            output.insert(output.end(), normalized.begin(), normalized.end());
            output.insert(output.end(), digest.begin(), digest.end());
            output.insert(output.end(), body.begin(), body.end());
            return output;
        }

        static CopyImage Decode(std::span<const unsigned char> bytes, const std::string & key, uint64_t sourceSize)
        {
            constexpr std::string_view magic = "KTCOPY01";
            const auto normalized = NormalizeSha256(key);
            if (bytes.size() < 168 || bytes.size() > PatchByteLimit
                || !std::equal(magic.begin(), magic.end(), bytes.begin())
                || !std::equal(normalized.begin(), normalized.end(), bytes.begin() + 8)
                || Sha256Of(bytes.subspan(136)) != std::string(bytes.begin() + 72, bytes.begin() + 136)) {
                throw std::invalid_argument("Copy-image cache header/key/checksum mismatch");
            }
            size_t at = 136;
            const auto number = [&]() {
                if (bytes.size() - at < 8) {
                    throw std::invalid_argument("Truncated copy-image cache");
                }
                uint64_t value = 0;
                for (unsigned i = 0; i < 8; ++i) {
                    value |= uint64_t { bytes[at++] } << (i * 8);
                }
                return value;
            };
            if (number() != sourceSize) {
                throw std::invalid_argument("Copy-image cache source size mismatch");
            }
            const auto targetSize = number(), count = number(), literalSize = number();
            if (count > PatchWriteLimit || literalSize > PatchByteLimit || count > (bytes.size() - at) / 17) {
                throw std::out_of_range("Copy-image cache extent budget exceeded");
            }
            CopyImage result(sourceSize);
            for (uint64_t i = 0; i < count; ++i) {
                const auto kind = bytes[at++];
                const auto offset = number(), length = number();
                if (kind > 1 || !length) {
                    throw std::invalid_argument("Invalid copy-image cache extent");
                }
                if (!kind) {
                    result.AppendSource(offset, length);
                } else {
                    if (offset > literalSize || length > literalSize - offset) {
                        throw std::invalid_argument("Invalid copy-image literal range");
                    }
                    result.Append(true, offset, length);
                }
            }
            if (result.Size() != targetSize || literalSize != bytes.size() - at) {
                throw std::invalid_argument("Copy-image cache coverage/trailing data mismatch");
            }
            result.literals.assign(bytes.begin() + at, bytes.end());
            return result;
        }

    private:
        struct Extent
        {
            uint64_t target, offset, size;
            bool literal;
        };
        std::vector<Extent> extents;
        std::vector<unsigned char> literals;
        uint64_t sourceSize, size = 0;

        static void Number(std::vector<unsigned char> & bytes, uint64_t number)
        {
            for (unsigned i = 0; i < 8; ++i) {
                bytes.push_back(static_cast<unsigned char>(number >> (i * 8)));
            }
        }

        void Append(bool literal, uint64_t offset, uint64_t count)
        {
            if (count > DeltaImageLimit - size) {
                throw std::out_of_range("Copy-image target exceeds 4 GiB");
            }
            if (!count) {
                return;
            }
            if (!extents.empty() && extents.back().literal == literal
                && extents.back().offset + extents.back().size == offset) {
                extents.back().size += count;
            } else {
                if (extents.size() >= PatchWriteLimit) {
                    throw std::out_of_range("Copy-image extent budget exceeded");
                }
                extents.push_back({ size, offset, count, literal });
            }
            size += count;
        }
    };

    enum class DiscXdeltaChecksum
    {
        Strict,
        WashedPsx
    };

    CopyImage DecodeDiscXdelta(std::span<const unsigned char> bytes, const PatchSource & source,
        DiscXdeltaChecksum checksum = DiscXdeltaChecksum::Strict);
} // namespace Ketchup

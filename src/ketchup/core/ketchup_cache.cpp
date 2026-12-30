#include "ketchup_cache.h"

namespace Ketchup::Packages
{
    void AppendNumber(std::vector<unsigned char> & bytes, uint64_t value, size_t count)
    {
        while (count--) {
            bytes.push_back(static_cast<unsigned char>(value));
            value >>= 8;
        }
    }

    std::vector<unsigned char> EncodeCache(const Prepared & prepared, const std::string & key)
    {
        const auto normalizedKey = NormalizeSha256(key);
        std::vector<unsigned char> body;
        AppendNumber(body, prepared.stages.size(), 4);
        for (const auto & [name, digest] : prepared.stages) {
            if (name.empty() || name.size() > 8) {
                throw std::invalid_argument("Invalid cached stage name");
            }
            const auto normalizedDigest = NormalizeSha256(digest);
            AppendNumber(body, name.size(), 1);
            body.insert(body.end(), name.begin(), name.end());
            body.insert(body.end(), normalizedDigest.begin(), normalizedDigest.end());
        }
        AppendNumber(body, prepared.files.size(), 4);
        for (const auto & [path, digest] : prepared.files) {
            if (!ValidResourcePath(path)) {
                throw std::invalid_argument("Invalid cached ISO file path");
            }
            const auto normalizedDigest = NormalizeSha256(digest);
            AppendNumber(body, path.size(), 1);
            body.insert(body.end(), path.begin(), path.end());
            body.insert(body.end(), normalizedDigest.begin(), normalizedDigest.end());
        }
        std::vector<unsigned char> records;
        uint32_t count = 0;
        prepared.plan.ForEachWrite([&](uint64_t offset, std::span<const unsigned char> bytes) {
            AppendNumber(records, offset, 8);
            AppendNumber(records, bytes.size(), 4);
            records.insert(records.end(), bytes.begin(), bytes.end());
            if (records.size() > AssetLimit) {
                throw std::out_of_range("Prepared cache exceeds 256 MiB");
            }
            ++count;
        });
        AppendNumber(body, count, 4);
        body.insert(body.end(), records.begin(), records.end());
        const auto digest = Sha256Of(body);
        constexpr std::string_view magic = "KTPLAN02";
        std::vector<unsigned char> output(magic.begin(), magic.end());
        output.insert(output.end(), normalizedKey.begin(), normalizedKey.end());
        output.insert(output.end(), digest.begin(), digest.end());
        output.insert(output.end(), body.begin(), body.end());
        if (output.size() > AssetLimit) {
            throw std::out_of_range("Prepared cache exceeds 256 MiB");
        }
        return output;
    }

    Prepared DecodeCache(std::span<const unsigned char> bytes, const std::string & expectedKey, uint64_t imageBytes)
    {
        constexpr std::string_view magic = "KTPLAN02";
        if (bytes.size() < 148 || bytes.size() > AssetLimit || !std::equal(magic.begin(), magic.end(), bytes.begin())) {
            throw std::invalid_argument("Invalid prepared cache header");
        }
        const std::string key(bytes.begin() + 8, bytes.begin() + 72);
        const std::string digest(bytes.begin() + 72, bytes.begin() + 136);
        if (key != NormalizeSha256(expectedKey) || Sha256Of(bytes.subspan(136)) != digest) {
            throw std::invalid_argument("Prepared cache key/checksum mismatch");
        }
        size_t at = 136;
        const auto number = [&](size_t count) {
            if (count > bytes.size() - at) {
                throw std::invalid_argument("Truncated prepared cache");
            }
            uint64_t value = 0;
            for (size_t i = 0; i < count; ++i) {
                value |= uint64_t { bytes[at++] } << (i * 8);
            }
            return value;
        };
        const auto text = [&](size_t count) {
            if (count > bytes.size() - at) {
                throw std::invalid_argument("Truncated prepared cache text");
            }
            std::string value(bytes.begin() + at, bytes.begin() + at + count);
            at += count;
            return value;
        };
        Prepared result;
        const auto stages = number(4);
        if (stages > 1024) {
            throw std::out_of_range("Excessive cached stage count");
        }
        for (uint64_t i = 0; i < stages; ++i) {
            const auto length = number(1);
            if (!length || length > 8) {
                throw std::invalid_argument("Invalid cached stage name");
            }
            const auto name = text(static_cast<size_t>(length));
            const auto stageHash = NormalizeSha256(text(64));
            if (!result.stages.emplace(name, stageHash).second) {
                throw std::invalid_argument("Duplicate cached stage name");
            }
        }
        const auto files = number(4);
        if (files > 1024) {
            throw std::out_of_range("Excessive cached ISO file count");
        }
        for (uint64_t i = 0; i < files; ++i) {
            const auto length = number(1);
            const auto path = text(static_cast<size_t>(length));
            const auto fileHash = NormalizeSha256(text(64));
            if (!ValidResourcePath(path) || !result.files.emplace(path, fileHash).second) {
                throw std::invalid_argument("Invalid or duplicate cached ISO file path");
            }
        }
        const auto records = number(4);
        if (records > (bytes.size() - at) / 13) {
            throw std::out_of_range("Excessive cached write count");
        }
        result.plan.Reserve(bytes.size() - at - static_cast<size_t>(records) * 12, static_cast<size_t>(records));
        uint64_t previousEnd = 0;
        for (uint64_t i = 0; i < records; ++i) {
            const auto offset = number(8), size = number(4);
            if (!size || size > bytes.size() - at || offset < previousEnd || offset >= imageBytes
                || size > imageBytes - offset || size > RawSectorSize - offset % RawSectorSize) {
                throw std::invalid_argument("Invalid prepared cache write range");
            }
            result.plan.AppendOrdered(offset, bytes.subspan(at, static_cast<size_t>(size)));
            at += static_cast<size_t>(size);
            previousEnd = offset + size;
        }
        if (at != bytes.size()) {
            throw std::invalid_argument("Trailing prepared cache data");
        }
        return result;
    }

} // namespace Ketchup::Packages

#pragma once

#include "ketchup_ppf.h"
#include "ketchup_bps.h"
#include <optional>
#include <string_view>

namespace Ketchup
{
    enum class PatchFormat
    {
        Ppf3,
        Ips,
        Ips32,
        Bps,
        Xdelta
    };

    inline PatchFormat ParsePatchFormat(std::string_view name)
    {
        if (name == "ppf3") {
            return PatchFormat::Ppf3;
        }
        if (name == "ips") {
            return PatchFormat::Ips;
        }
        if (name == "ips32") {
            return PatchFormat::Ips32;
        }
        if (name == "bps") {
            return PatchFormat::Bps;
        }
        if (name == "xdelta") {
            return PatchFormat::Xdelta;
        }
        throw std::invalid_argument("Unsupported patch format: " + std::string(name));
    }

    // Formats describe byte-addressed writes, not sectors or emulator calls.
    // A backend decides whether its source supports resizing and these addresses.
    inline DecodedPatch DecodePatch(PatchFormat format, std::vector<unsigned char> bytes,
        const PatchSource *source = nullptr, std::optional<uint64_t> expectedSize = {},
        uint64_t targetLimit = DeltaImageLimit)
    {
        constexpr size_t limit = PatchByteLimit;
        if (bytes.size() > limit) {
            throw std::out_of_range("Patch exceeds the input budget");
        }
        if (format == PatchFormat::Bps || format == PatchFormat::Xdelta) {
            if (!source) {
                throw std::invalid_argument("Source-aware patch requires an immutable byte source");
            }
            return format == PatchFormat::Bps ? DecodeBps(bytes, *source, expectedSize, targetLimit)
                                              : DecodeXdelta(bytes, *source, expectedSize, targetLimit);
        }
        if (format != PatchFormat::Ppf3 && format != PatchFormat::Ips && format != PatchFormat::Ips32) {
            throw std::invalid_argument("Invalid patch format");
        }
        DecodedPatch result;
        size_t expanded = 0;
        const auto append = [&](uint64_t offset, std::vector<unsigned char> data) {
            if (result.writes.size() >= PatchWriteLimit) {
                throw std::out_of_range("Patch exceeds the decoded write-count budget");
            }
            if (data.empty() || data.size() > limit - expanded) {
                throw std::out_of_range("Patch exceeds the expanded byte budget or has an empty write");
            }
            if (data.size() > (std::numeric_limits<uint64_t>::max)() - offset) {
                throw std::out_of_range("Patch write address overflows");
            }
            expanded += data.size();
            result.writes.push_back({ offset, std::move(data) });
        };
        if (format == PatchFormat::Ppf3) {
            Ppf3 patch(std::move(bytes));
            result.rawImage = patch.IsRawImage();
            if (patch.HasBlockCheck()) {
                result.blockCheck.assign(patch.BlockCheck().begin(), patch.BlockCheck().end());
            }
            patch.ForEach([&](uint64_t offset, std::span<unsigned char> data) {
                append(offset, { data.begin(), data.end() });
                return true;
            });
            return result;
        }
        const bool wide = format == PatchFormat::Ips32;
        const std::string_view magic = wide ? "IPS32" : "PATCH";
        const std::string_view end = wide ? "EEOF" : "EOF";
        if (bytes.size() < magic.size() + end.size() || !std::equal(magic.begin(), magic.end(), bytes.begin())) {
            throw std::invalid_argument("Invalid IPS/IPS32 signature");
        }
        size_t at = magic.size();
        const auto number = [&](size_t count) {
            if (count > bytes.size() - at) {
                throw std::invalid_argument("Truncated IPS/IPS32 field");
            }
            uint64_t value = 0;
            while (count--) {
                value = value << 8 | bytes[at++];
            }
            return value;
        };
        for (;;) {
            if (end.size() > bytes.size() - at) {
                throw std::invalid_argument("Missing IPS/IPS32 terminator");
            }
            if (std::equal(end.begin(), end.end(), bytes.begin() + at)) {
                at += end.size();
                if (at != bytes.size()) {
                    result.targetSize = number(end.size());
                }
                if (at != bytes.size()) {
                    throw std::invalid_argument("Trailing IPS/IPS32 data");
                }
                return result;
            }
            const auto offset = number(end.size());
            const auto count = static_cast<size_t>(number(2));
            if (count) {
                if (count > bytes.size() - at) {
                    throw std::invalid_argument("Truncated IPS/IPS32 payload");
                }
                append(offset, { bytes.begin() + at, bytes.begin() + at + count });
                at += count;
            } else {
                const auto repeats = static_cast<size_t>(number(2));
                const auto value = static_cast<unsigned char>(number(1));
                append(offset, std::vector<unsigned char>(repeats, value));
            }
        }
    }
} // namespace Ketchup

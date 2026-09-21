#pragma once

#include "ketchup_ds_index.h"

namespace Ketchup::DS
{
    inline constexpr std::string_view MessageRequest = "dra01/data/message.psb";
    inline constexpr std::string_view MessageSourceSha256 =
        "856787a8e1a172cc1d9eb14a6961416cc1e015c580d3a61cde1b67d5090531c0";
    inline constexpr size_t EnglishMessageOffset = 240220, EnglishMessageBytes = 160875;

    inline const Packages::DawnText *LiteralText(const Packages::Inputs & inputs)
    {
        const Packages::DawnText *result = nullptr;
        for (const auto & package : inputs.packages) {
            if (package.dsText) {
                if (result || package.backend != "ds-files" || package.game != "dawn-of-sorrow-ds") {
                    throw std::invalid_argument("DS literal text requires one verified Dawn owner");
                }
                result = &*package.dsText;
            }
        }
        return result;
    }

    inline uint16_t LiteralCharacter(uint16_t code, uint32_t region)
    {
        return region && code >= 0x100 && code <= 0x117 ? static_cast<uint16_t>(232 + code - 0x100) : code;
    }

    inline size_t MessageCharacter(std::span<const unsigned char> table, uint32_t id, uint32_t character)
    {
        const auto count = Read(table, 0, 4);
        if (!count || count > EntryLimit || id >= count || character >= 4096) {
            throw std::invalid_argument("DS literal text string/character exceeds its table");
        }
        const auto start = Read(table, 4 + size_t { id } * 4, 4);
        const auto end = id + 1 < count ? Read(table, 8 + size_t { id } * 4, 4) : table.size();
        if (start < 4 + size_t { count } * 4 || start > end || end > table.size()
            || 4 + size_t { character } * 2 > end - start || Read(table, start, 2) != 1) {
            throw std::invalid_argument("DS literal text requires a complete normal-font string");
        }
        for (size_t word = 0; word <= character; ++word) {
            if (Read(table, start + 2 + word * 2, 2) >= 192) {
                throw std::invalid_argument(
                    "DS literal text may only replace a plain literal prefix, not controls or their arguments");
            }
        }
        return start + 2 + size_t { character } * 2;
    }

    inline Bytes CompileMessages(const Packages::Inputs & inputs, std::span<const unsigned char> source)
    {
        const auto text = LiteralText(inputs);
        if (!text) {
            return {};
        }
        if (text->sourceSha256 != MessageSourceSha256 || Sha256Of(source) != MessageSourceSha256) {
            throw std::invalid_argument("Unsupported Dawn message source SHA-256");
        }
        if (text->edits.empty() || text->edits.size() > 128 || source.size() != 907312) {
            throw std::invalid_argument("Invalid Dawn literal text action count or source size");
        }
        const auto table = source.subspan(EnglishMessageOffset, EnglishMessageBytes);
        Bytes output(source.begin(), source.end());
        std::set<size_t> targets;
        for (const auto & edit : text->edits) {
            if (edit.string < 1138 || edit.string > 1142 || edit.glyph < 232 || edit.glyph > 255) {
                throw std::invalid_argument(
                    "DS literal text requires a verified language-menu label and appended glyph");
            }
            const auto at = EnglishMessageOffset + MessageCharacter(table, edit.string, edit.character);
            if (!targets.insert(at).second) {
                throw std::invalid_argument("Overlapping DS literal text edits");
            }
            const auto code = static_cast<uint16_t>(0x100 + edit.glyph - 232);
            output[at] = static_cast<unsigned char>(code);
            output[at + 1] = static_cast<unsigned char>(code >> 8);
        }
        return output;
    }
} // namespace Ketchup::DS

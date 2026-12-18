#pragma once

#include "ketchup_package.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// MGS1 Integral/VR-DISK text extensions carried by a package's "mgs1_text" section: a linear resident
// glyph bank for larger HD fonts, HD advance overrides, extra glyphs and per-platform button labels.
namespace Ketchup::MGS1Text
{
    using Json = Packages::Json;

    // Guest address range the low-resolution rasterizer reads custom glyphs from.
    inline constexpr uint32_t LowGlyphBase = 0x1f700000;
    inline constexpr size_t HDGlyphBytes = 576, LowGlyphBytes = 36, GlyphLimit = 4096, CodeLimit = 19;
    // Button style order of the guest's style byte.
    inline constexpr std::array<std::string_view, 6> Styles { "PS", "PS_SWAP", "NX", "XBOX", "STEAM", "PS5" };

    inline bool IsDynamic(unsigned code) { return code >= 0x8180 && code <= 0x8192; }

    struct ResidentGlyphs
    {
        uint32_t first = 0, count = 0;
        bool Fits(size_t glyphs) const { return count && first < glyphs && count <= glyphs - first; }
    };

    struct Glyph
    {
        std::array<uint8_t, HDGlyphBytes> hd {}, dot {};
        std::array<uint8_t, LowGlyphBytes> low {};
    };

    struct DynamicCode
    {
        unsigned slotBytes = 0;
        // Each label is padded with 80 00 to slotBytes.
        std::array<std::vector<uint8_t>, Styles.size()> labels;
    };

    // The 2bpp 12x12 low-resolution glyph scaled 4x into the 48x48 HD layout.
    inline std::array<uint8_t, HDGlyphBytes> Dot(const std::array<uint8_t, LowGlyphBytes> & low)
    {
        std::array<uint8_t, HDGlyphBytes> dot {};
        for (unsigned y = 0; y < 48; ++y) {
            for (unsigned x = 0; x < 48; ++x) {
                const auto pixel = (low[(y / 4) * 3 + x / 16] >> (6 - 2 * ((x / 4) % 4))) & 3;
                dot[y * 12 + x / 4] |= static_cast<uint8_t>(pixel << (6 - 2 * (x % 4)));
            }
        }
        return dot;
    }

    struct Text
    {
        std::optional<ResidentGlyphs> resident;
        // advances[glyph][from] = to, or 0 when unchanged.
        std::array<std::array<uint8_t, 16>, 112> advances {};
        bool hasAdvances = false;
        // Integral's text language to select at startup: true for English, false for Japanese, unset to leave it.
        std::optional<bool> englishTrack;
        std::vector<Glyph> glyphs;
        std::map<unsigned, unsigned> glyphIndices;
        std::map<unsigned, DynamicCode> codes;

        // Whether the mod changes how text is drawn, rather than only choosing the language.
        bool Draws() const
        {
            return resident || hasAdvances || !glyphs.empty() || !codes.empty();
        }

        std::optional<unsigned> GlyphIndex(unsigned code) const
        {
            const auto found = glyphIndices.find(code & 0x9fff);
            return found == glyphIndices.end() ? std::nullopt : std::optional(found->second);
        }

        bool ReadLow(uint32_t offset, uint8_t & value) const
        {
            if (offset >= glyphs.size() * LowGlyphBytes) {
                return false;
            }
            value = glyphs[offset / LowGlyphBytes].low[offset % LowGlyphBytes];
            return true;
        }

        // Writes the style's label over the slot after `address` and returns its first glyph. The slot tail
        // must still be the 80 00 padding or another label's tail, so unrelated text is never overwritten.
        template <class Read, class Write>
        std::optional<unsigned> Expand(unsigned code, unsigned style, uint32_t address, Read read, Write write) const
        {
            const auto found = codes.find(code);
            if (found == codes.end() || style >= Styles.size()) {
                return std::nullopt;
            }
            const auto & rule = found->second;
            if (address > UINT32_MAX - rule.slotBytes) {
                return std::nullopt;
            }
            std::vector<uint8_t> tail(rule.slotBytes - 2);
            bool padding = true;
            for (uint32_t i = 0; i < tail.size(); ++i) {
                tail[i] = read(address + 2 + i);
                padding = padding && tail[i] == (i % 2 ? 0 : 0x80);
            }
            const auto matches = [&](const std::vector<uint8_t> & label) {
                return std::equal(tail.begin(), tail.end(), label.begin() + 2);
            };
            if (!padding && std::none_of(rule.labels.begin(), rule.labels.end(), matches)) {
                return std::nullopt;
            }
            const auto & label = rule.labels[style];
            for (uint32_t i = 0; i < tail.size(); ++i) {
                write(address + 2 + i, label[i + 2]);
            }
            return (unsigned(label[0]) << 8) | label[1];
        }

        unsigned AdjustIndex(unsigned index, unsigned width) const
        {
            if (index >= advances.size() || width >= 16) {
                return width;
            }
            const auto replaced = advances[index][width];
            return replaced ? replaced : width;
        }

        // Normalizes a half-width character code the way the guest's get_hantable does.
        unsigned AdjustCode(unsigned code, unsigned width) const
        {
            if (code > 128) {
                code -= 34;
            }
            if (code > 0) {
                code -= 32;
            }
            return AdjustIndex(code, width);
        }
    };

    inline unsigned Number(const Json & value, std::string_view where)
    {
        if (value.is_number_integer() && value.get<int64_t>() >= 0 && value.get<uint64_t>() <= UINT32_MAX) {
            return value.get<unsigned>();
        }
        if (value.is_string()) {
            const auto text = value.get<std::string>();
            if (text.size() > 2 && text.size() <= 10 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')
                && text.find_first_not_of("0123456789abcdefABCDEF", 2) == std::string::npos) {
                return static_cast<unsigned>(std::stoul(text.substr(2), nullptr, 16));
            }
        }
        throw std::invalid_argument(std::string(where) + " must be a nonnegative number or a \"0x\" hex string");
    }

    // `read` returns a package file's bytes; it throws if the file is missing.
    template <class Read>
    Text Parse(const Json & section, const std::filesystem::path & manifest, Read read)
    {
        using Packages::JsonFields;
        JsonFields(section, {}, { "text_track", "resident_glyphs", "hd_advances", "glyph_banks", "dynamic_codes" },
            "\"mgs1_text\"");
        Text text;
        if (section.contains("text_track")) {
            const auto & track = section.at("text_track");
            if (track != "japanese" && track != "english") {
                throw std::invalid_argument("mgs1_text.text_track must be \"japanese\" or \"english\"");
            }
            text.englishTrack = track == "english";
        }
        const auto list = [&](const char *field, size_t limit) -> const Json & {
            static const Json empty = Json::array();
            if (!section.contains(field)) {
                return empty;
            }
            const auto & value = section.at(field);
            if (!value.is_array() || value.empty() || value.size() > limit) {
                throw std::invalid_argument(
                    std::string("mgs1_text.") + field + " must list 1.." + std::to_string(limit) + " entries");
            }
            return value;
        };
        if (section.contains("resident_glyphs")) {
            const auto & resident = section.at("resident_glyphs");
            JsonFields(resident, { "first", "count" }, {}, "mgs1_text.resident_glyphs");
            text.resident = ResidentGlyphs { Number(resident.at("first"), "mgs1_text.resident_glyphs.first"),
                Number(resident.at("count"), "mgs1_text.resident_glyphs.count") };
            if (!text.resident->count || text.resident->first >= 65535 || text.resident->count > 65535) {
                throw std::invalid_argument("mgs1_text.resident_glyphs needs a first glyph below 65535 and a count of 1..65535");
            }
        }
        const auto & advances = list("hd_advances", 112 * 15);
        for (size_t i = 0; i < advances.size(); ++i) {
            const auto where = "mgs1_text.hd_advances[" + std::to_string(i) + "]";
            JsonFields(advances[i], { "glyph", "from", "to" }, {}, where);
            const auto glyph = Number(advances[i].at("glyph"), where + ".glyph"),
                       from = Number(advances[i].at("from"), where + ".from"),
                       to = Number(advances[i].at("to"), where + ".to");
            if (glyph > 111 || from < 1 || from > 15 || to < 1 || to > 15) {
                throw std::invalid_argument(where + " needs glyph 0..111 and widths 1..15");
            }
            if (text.advances[glyph][from]) {
                throw std::invalid_argument(where + " repeats an earlier glyph and width");
            }
            text.advances[glyph][from] = static_cast<uint8_t>(to);
            text.hasAdvances = true;
        }
        const auto & banks = list("glyph_banks", 64);
        for (size_t i = 0; i < banks.size(); ++i) {
            const auto where = "mgs1_text.glyph_banks[" + std::to_string(i) + "]";
            const auto & bank = banks[i];
            JsonFields(bank, { "first_code", "count", "hd", "low" }, {}, where);
            const auto first = Number(bank.at("first_code"), where + ".first_code"),
                       count = Number(bank.at("count"), where + ".count");
            if (!count || count > GlyphLimit - text.glyphs.size() || first < 0x8100 || first > 0x9fff
                || count - 1 > 0x9fff - first) {
                throw std::invalid_argument(where + " needs codes in 0x8100..0x9fff and at most "
                    + std::to_string(GlyphLimit) + " glyphs in total");
            }
            const auto hd = read(Packages::AssetPath(manifest, Packages::JsonText(bank.at("hd"), where + ".hd")));
            const auto low = read(Packages::AssetPath(manifest, Packages::JsonText(bank.at("low"), where + ".low")));
            if (hd.size() != count * HDGlyphBytes || low.size() != count * LowGlyphBytes) {
                throw std::invalid_argument(where + " needs " + std::to_string(HDGlyphBytes) + " HD and "
                    + std::to_string(LowGlyphBytes) + " low-resolution bytes per glyph");
            }
            for (unsigned g = 0; g < count; ++g) {
                const auto code = first + g;
                if (IsDynamic(code) || !text.glyphIndices.emplace(code, unsigned(text.glyphs.size())).second) {
                    throw std::invalid_argument(where + " overlaps another bank or a button code");
                }
                Glyph glyph;
                std::copy_n(hd.begin() + g * HDGlyphBytes, HDGlyphBytes, glyph.hd.begin());
                std::copy_n(low.begin() + g * LowGlyphBytes, LowGlyphBytes, glyph.low.begin());
                glyph.dot = Dot(glyph.low);
                text.glyphs.push_back(glyph);
            }
        }
        const auto & codes = list("dynamic_codes", CodeLimit);
        for (size_t i = 0; i < codes.size(); ++i) {
            const auto where = "mgs1_text.dynamic_codes[" + std::to_string(i) + "]";
            const auto & entry = codes[i];
            JsonFields(entry, { "code", "slot_bytes", "labels" }, {}, where);
            const auto code = Number(entry.at("code"), where + ".code");
            DynamicCode rule { Number(entry.at("slot_bytes"), where + ".slot_bytes"), {} };
            if (!IsDynamic(code) || rule.slotBytes < 2 || rule.slotBytes > 254 || rule.slotBytes % 2) {
                throw std::invalid_argument(where + " needs a code in 0x8180..0x8192 and even slot_bytes 2..254");
            }
            const auto & labels = entry.at("labels");
            if (!labels.is_object() || labels.size() != Styles.size()) {
                throw std::invalid_argument(where + ".labels needs exactly PS, PS_SWAP, NX, XBOX, STEAM and PS5");
            }
            for (size_t s = 0; s < Styles.size(); ++s) {
                const auto labelWhere = where + ".labels." + std::string(Styles[s]);
                const auto found = labels.find(std::string(Styles[s]));
                if (found == labels.end()) {
                    throw std::invalid_argument(where + ".labels needs exactly PS, PS_SWAP, NX, XBOX, STEAM and PS5");
                }
                if (!found->is_array() || found->empty() || found->size() * 2 > rule.slotBytes) {
                    throw std::invalid_argument(labelWhere + " needs 1..slot_bytes/2 glyph codes");
                }
                auto & bytes = rule.labels[s];
                for (const auto & token : *found) {
                    const auto glyph = Number(token, labelWhere);
                    if (glyph < 0x8020 || glyph > 0x9fff || IsDynamic(glyph)) {
                        throw std::invalid_argument(labelWhere + " needs glyph codes in 0x8020..0x9fff, not button codes");
                    }
                    bytes.push_back(static_cast<uint8_t>(glyph >> 8));
                    bytes.push_back(static_cast<uint8_t>(glyph));
                }
                while (bytes.size() < rule.slotBytes) {
                    bytes.push_back(0x80);
                    bytes.push_back(0);
                }
            }
            if (!text.codes.emplace(code, std::move(rule)).second) {
                throw std::invalid_argument(where + " repeats an earlier code");
            }
        }
        return text;
    }
} // namespace Ketchup::MGS1Text

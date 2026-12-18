#include "ketchup_mgs1_text.h"

#include <iostream>

using namespace Ketchup;
using Json = MGS1Text::Json;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

static std::vector<unsigned char> Bytes(const std::filesystem::path &path)
{
    const auto name = path.filename().string();
    if (name == "glyph.hd") return std::vector<unsigned char>(MGS1Text::HDGlyphBytes * 2, 0x11);
    if (name == "glyph.low") {
        std::vector<unsigned char> low(MGS1Text::LowGlyphBytes * 2, 0);
        low[0] = 0x80; // top-left pixel of glyph 0 at level 2
        return low;
    }
    throw std::runtime_error("missing " + name);
}

static MGS1Text::Text Parse(const Json &section)
{
    return MGS1Text::Parse(section, "C:/mods/test/ketchup.json", Bytes);
}

static void Reject(const Json &section, const char *message)
{
    try { Parse(section); }
    catch (const std::invalid_argument &) { return; }
    throw std::runtime_error(message);
}

static Json Labels()
{
    return {
        {"PS", {"0x9ff0", "0x9ff1"}}, {"PS_SWAP", {"0x9ff1"}}, {"NX", {"0x9ff0"}},
        {"XBOX", {"0x9ff0"}}, {"STEAM", {"0x9ff0"}}, {"PS5", {"0x9ff0"}},
    };
}

static Json Section()
{
    return {
        {"resident_glyphs", {{"first", 5461}, {"count", 800}}},
        {"hd_advances", {{{"glyph", 69}, {"from", 8}, {"to", 7}}}},
        {"glyph_banks", {{{"first_code", "0x9ff0"}, {"count", 2}, {"hd", "glyph.hd"}, {"low", "glyph.low"}}}},
        {"dynamic_codes", {{{"code", "0x8186"}, {"slot_bytes", 6}, {"labels", Labels()}}}},
    };
}

int main()
{
    try
    {
        const auto text = Parse(Section());
        Require(text.resident && text.resident->first == 5461 && text.resident->count == 800, "Resident bank lost");
        Require(text.resident->Fits(6261) && !text.resident->Fits(6260) && !text.resident->Fits(100),
            "Resident bank bounds are wrong");
        Require(text.glyphs.size() == 2 && *text.GlyphIndex(0x9ff1) == 1 && *text.GlyphIndex(0xbff0) == 0
            && !text.GlyphIndex(0x9ff2), "Glyph bank codes are wrong");
        // The low pixel scales to a 4x4 block in the HD layout.
        const auto &dot = text.glyphs[0].dot;
        Require(dot[0] == 0xaa && dot[36] == 0xaa && dot[48] == 0 && dot[1] == 0, "Low glyph scaling is wrong");
        uint8_t value = 0;
        Require(text.ReadLow(0, value) && value == 0x80 && !text.ReadLow(72, value), "Low glyph reads are wrong");

        // "E" (glyph 69) is code 101; codes above 128 skip the guest's 34-code gap.
        Require(text.AdjustCode(101, 8) == 7 && text.AdjustCode(101, 9) == 9 && text.AdjustCode(102, 8) == 8,
            "Half-width advance is wrong");
        Require(text.AdjustCode(69 + 32 + 34, 8) == 7 && text.AdjustCode(68 + 32 + 34, 8) == 8,
            "High half-width codes are misplaced");
        Require(text.AdjustIndex(500, 8) == 8, "Out-of-range glyphs changed");

        std::vector<uint8_t> memory(16, 0);
        const auto read = [&](uint32_t at) { return memory[at]; };
        const auto write = [&](uint32_t at, uint8_t byte) { memory[at] = byte; };
        // Padded slot: PS writes 9ff1 then padding; returns 9ff0.
        memory = { 0x81, 0x86, 0x80, 0x00, 0x80, 0x00, 0x41, 0 };
        Require(text.Expand(0x8186, 0, 0, read, write) == 0x9ff0u && memory[2] == 0x9f && memory[3] == 0xf1
            && memory[6] == 0x41, "Padded slot expansion is wrong");
        // A slot already holding another style's label switches style.
        Require(text.Expand(0x8186, 1, 0, read, write) == 0x9ff1u && memory[2] == 0x80 && memory[3] == 0,
            "Relabelling an expanded slot failed");
        // Unrelated text is never overwritten.
        memory = { 0x81, 0x86, 0x41, 0x42, 0x80, 0x00 };
        Require(!text.Expand(0x8186, 0, 0, read, write) && memory[2] == 0x41, "Unpadded text was overwritten");
        Require(!text.Expand(0x8186, 6, 0, read, write) && !text.Expand(0x8189, 0, 0, read, write),
            "Unknown style or code expanded");

        auto section = Section();
        Require(!text.englishTrack && text.Draws(), "Text track defaults to unset");
        section["text_track"] = "japanese";
        Require(Parse(section).englishTrack == false, "Japanese text track lost");
        section["text_track"] = "english";
        Require(Parse(section).englishTrack == true, "English text track lost");
        Require(!Parse(Json { { "text_track", "english" } }).Draws(), "A language-only section draws text");
        section["text_track"] = "chinese";
        Reject(section, "Unknown text track accepted");
        section = Section();
        section["extra"] = 1;
        Reject(section, "Unknown field accepted");
        section = Section();
        section["hd_advances"].push_back({{"glyph", 69}, {"from", 8}, {"to", 6}});
        Reject(section, "Repeated advance accepted");
        section = Section();
        section["glyph_banks"][0]["count"] = 3;
        Reject(section, "Short glyph bank accepted");
        section = Section();
        section["glyph_banks"][0]["first_code"] = "0x8185";
        Reject(section, "Glyph bank over button codes accepted");
        section = Section();
        section["dynamic_codes"][0]["slot_bytes"] = 2;
        Reject(section, "Label longer than its slot accepted");
        section = Section();
        section["dynamic_codes"][0]["labels"].erase("PS5");
        Reject(section, "Missing style accepted");
        section = Section();
        section["dynamic_codes"][0]["labels"]["PS"] = {"0x8189"};
        Reject(section, "Button code inside a label accepted");
        section = Section();
        section["resident_glyphs"]["count"] = 0;
        Reject(section, "Empty resident bank accepted");
        section = Section();
        section["resident_glyphs"]["first"] = "5461";
        Reject(section, "Decimal string accepted");

        std::cout << "MGS1 text tests passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

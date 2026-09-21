#include "ketchup_official_conflicts.h"
#include "ketchup_source_fixture.h"
#include "ketchup_resource_fixture.h"
#include "inipp.h"
#include "mgs1_brightness.h"
#include "mgs1_official_textures.h"
#include <fstream>
#include <iomanip>
#include <iostream>

using namespace Ketchup;
using Bytes = std::vector<unsigned char>;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

static void Catalogue()
{
    using namespace MGS1Official;
    const Settings defaults;
    Settings off;
    off.enabled.fill(false);
    std::array<size_t, 7> counts {};
    size_t observations = 0, available = 0, protectedFontIcons = 0;
    for (const auto &record : Records)
    {
        Require(Enabled(defaults, record), "Defaults changed official selection");
        const auto group = SelectableGroup(record);
        if (group) ++counts.at(static_cast<size_t>(*group));
        if (Bucket(record) == "controls.font-glyphs" && !group) ++protectedFontIcons;
        Require(Enabled(off, record) == !group.has_value(), "Protected or selected group policy differs");
        if (!record.issues.empty() || !record.available)
            Require(!group, "Unverified descriptor was made selectable");
        for (const auto &scope : Scopes)
        {
            if (!(scope.mask & record.images)) continue;
            ++observations;
            if (!record.available) continue;
            ++available;
            const auto *found = Find(scope, record.ram, record.offset,
                record.ram ? std::optional<std::string_view>{} : record.file, record.size);
            Require(found == &record, "Per-image descriptor lookup is ambiguous or incorrect");
        }
        for (size_t i = 0; i < Keys.size(); ++i) {
            auto setting = defaults;
            setting.enabled[i] = false;
            Require(Enabled(setting, record) == (!group || static_cast<size_t>(*group) != i),
                "A selector changed another functional group");
        }
    }
    Require(observations == 6085 && available == 6021, "Regional catalogue coverage changed");
    Require(counts == std::array<size_t, 7>{2732, 1415, 82, 89, 85, 8, 58}, "Verified selector coverage changed");
    Require(protectedFontIcons == 6, "Wrong-target font icons were made selectable");
    const auto *integral = FindScope("mgs1-psx-integral-disc1");
    Require(integral && !FindScope("unknown"), "Unknown image received a catalogue scope");
    Require(!Find(*integral, false, 0x138CE4EC, "wrong-file", 1), "Filename mismatch was guessed");
    const auto *bridge = Find(*integral, true, 0x200000, {}, 2108);
    Require(bridge && Enabled(off, *bridge), "Shared bridge can be disabled");
    Require(!Find(*integral, false, 0xFFFFFFFF, {}, 1), "Unknown offset received a bucket");
}

static void Configuration()
{
    auto parse = [](std::string_view text) {
        inipp::Ini<char> ini;
        std::istringstream input{std::string(text)};
        ini.parse(input);
        Require(ini.errors.empty(), "Invalid test INI");
        MGS1Official::Settings settings;
        MGS1Official::ReadSettings(settings, [&](std::string_view name, bool &value) {
            const std::string key(name);
            const auto &section = ini.sections["Official Patches"];
            if (section.contains(key) && !inipp::get_value(section, key, value))
                throw std::runtime_error("Invalid official setting: " + key);
        });
        return settings;
    };
    Require(MGS1Official::Keys[0] == "ControllerIcons", "Canonical icon setting name differs");
    Require(parse("").AllEnabled(), "Absent settings changed defaults");
    {
        const auto settings = parse("[Official Patches]\nControllerIcons = false\n");
        Require(!settings.enabled[0] && settings.enabled[1], "Icon setting lost its scope");
    }
    Require(parse("[Official Patches]\nControllerText=false\n").AllEnabled(), "Removed alias is still read");
    const auto fonts = parse("[Official Patches]\nControllerFontIcons=false\n");
    Require(!fonts.enabled[static_cast<size_t>(MGS1Official::Group::ControllerFontIcons)]
        && fonts.enabled[0], "Font icons are not independent of instruction icons");
    for (std::string_view text : {"ControllerIcons=invalid", "ControllerFontIcons=invalid"}) {
        bool rejected = false;
        try { parse("[Official Patches]\n" + std::string(text)); }
        catch (const std::runtime_error &) { rejected = true; }
        Require(rejected, "Malformed recognized icon setting was accepted");
    }
}

static void TextureConfiguration()
{
    using namespace MGS1OfficialTextures;
    Require(ObservedIds == MenuArtworkIds.size() + ControllerPromptIds.size() + 547,
        "Official texture inventory count changed");
    for (const auto id : MenuArtworkIds)
        Require(Classify(id) == Group::MenuArtwork, "Menu artwork entered the text bucket");
    for (const auto id : ControllerPromptIds)
        Require(Classify(id) == Group::ControllerPrompts, "Controller prompt entered the text bucket");
    for (const auto id : {0u, 0x0100u, 0x52E0u, 0xFFFFu})
        Require(Classify(id) == Group::Text, "Text/future texture bucket changed");

    Settings defaults;
    Require(defaults.AllEnabled(), "Official texture defaults are not enabled");
    for (size_t disabled = 0; disabled < Keys.size(); ++disabled) {
        auto settings = defaults;
        settings.enabled[disabled] = false;
        for (size_t group = 0; group < Keys.size(); ++group) {
            const uint32_t representative = group == static_cast<size_t>(Group::MenuArtwork)
                ? MenuArtworkIds.front()
                : group == static_cast<size_t>(Group::ControllerPrompts)
                    ? ControllerPromptIds.front() : 0xFFFFu;
            Require(Enabled(settings, representative) == (group != disabled),
                "An official texture selector changed another bucket");
        }
    }

    inipp::Ini<char> ini;
    std::istringstream source("[Official Textures]\nText=false\nMenuArtwork=false\n");
    ini.parse(source);
    Require(ini.errors.empty(), "Invalid texture test INI");
    ReadSettings(defaults, [&](std::string_view name, bool &value) {
        const std::string key(name);
        const auto &section = ini.sections["Official Textures"];
        if (section.contains(key) && !inipp::get_value(section, key, value))
            throw std::runtime_error("Invalid texture setting: " + key);
    });
    Require(!defaults.enabled[0] && !defaults.enabled[1] && defaults.enabled[2],
        "Texture INI groups were not read independently");
}

static void Brightness()
{
    using namespace MGS1Brightness;
    Require(Ranges(Mode::Collection).empty() && Patches(Mode::Collection).empty(),
        "Collection brightness mode modifies official artwork");
    Require(Ranges(Mode::Original).size() == 12 && Patches(Mode::Original).empty(),
        "Original brightness mode does not retain original artwork");
    Require(Ranges(Mode::Fixed).size() == 12 && Patches(Mode::Fixed).size() == 12,
        "Fixed brightness regional coverage changed");
    const std::array<std::string_view, 6> versions {"USA", "UK", "GERMANY", "FRANCE", "ITALY", "SPAIN"};
    std::set<std::pair<unsigned, unsigned>> routes;
    size_t bytes = 0;
    for (const auto &patch : Patches(Mode::Fixed)) {
        Require(patch.title >= 981 && patch.title <= 986 && patch.disk < 2, "Brightness targets an unrelated release");
        Require(patch.version == versions.at(patch.title - 981), "Brightness runtime version name differs");
        Require(patch.offset % RawSectorSize >= PayloadOffset
            && patch.offset % RawSectorSize + patch.data.size() <= PayloadOffset + PayloadSize,
            "Brightness write crosses raw sector metadata");
        Require(std::count_if(SourceRanges.begin(), SourceRanges.end(), [&](const auto &range) {
            return range.matches(patch.title, patch.disk, patch.offset);
        }) == 1, "Brightness write is outside its original texture");
        routes.emplace(patch.title, patch.disk);
        bytes += patch.data.size();
    }
    Require(routes.size() == 12 && bytes == 2704, "Brightness payload coverage changed");
    for (const auto &range : SourceRanges) {
        Require(range.matches(range.title, range.disk, range.start)
            && range.matches(range.title, range.disk, range.end - 1)
            && !range.matches(range.title, range.disk, range.end)
            && !range.matches(range.title, 1 - range.disk, range.start),
            "Brightness range scope differs");
        for (unsigned title : {99u, 980u, 101u, 102u})
            Require(!range.matches(title, range.disk, range.start), "Brightness filters an unaffected release");
    }
}

static void DumpBrightness(std::ostream &out)
{
    using namespace MGS1Brightness;
    out << "mode,kind,title,version,disc,start,end,data\n";
    for (const auto &[name, mode] : {std::pair{"collection", Mode::Collection},
             std::pair{"fixed", Mode::Fixed}, std::pair{"original", Mode::Original}}) {
        for (const auto &range : Ranges(mode))
            out << name << ",range," << range.title << ",," << range.disk << ','
                << range.start << ',' << range.end << ",\n";
        for (const auto &patch : Patches(mode)) {
            out << name << ",patch," << patch.title << ',' << patch.version << ',' << patch.disk
                << ',' << patch.offset << ",0," << std::hex << std::setfill('0');
            for (unsigned char byte : patch.data) out << std::setw(2) << static_cast<unsigned>(byte);
            out << std::dec << '\n';
        }
    }
}

static Bytes Stage()
{
    Bytes stage(PayloadSize);
    stage[0] = 1; stage[6] = 'n'; stage[7] = 'd';
    Resources::Put(stage, 2, 2, 2); Resources::Put(stage, 8, 12);
    stage.resize(PayloadSize * 2);
    Resources::Put(stage, PayloadSize, 0xCA68, 2);
    Resources::Put(stage, PayloadSize + 2, 'r', 2);
    Resources::Put(stage, PayloadSize + 4, 4);
    std::copy_n(Bytes{1, 2, 3, 4}.begin(), 4, stage.begin() + PayloadSize + 8);
    return stage;
}

static void Diagnostics()
{
    KetchupSourceTests::Image image;
    const auto stage = Stage();
    for (uint32_t first : {31u, 34u})
        for (size_t i = 0; i < 2; ++i)
            std::copy_n(stage.begin() + i * PayloadSize, PayloadSize, image.Data(first + static_cast<uint32_t>(i)).begin());
    const auto offset = uint64_t{32} * RawSectorSize + PayloadOffset + 8;
    MGS1Official::Record record {"test", "", "/MGS/STAGE.DIR;1", "a", "ca68.r", "",
        static_cast<uint32_t>(offset), 4, 1, 0, PayloadSize + 8, 0, false, true};
    const std::array writes {OfficialWrite{&record, offset, 4}};
    SectorBuilder native, mod;
    native.AddRaw(offset + 1, Bytes{9}); mod.AddRaw(offset + 1, Bytes{7});
    const auto baseline = native.Finish(), output = mod.Finish();
    for (unsigned cache = 0; cache < 2; ++cache) {
        const auto overlaps = OfficialOverlaps(writes, 128, image.Reader(), baseline, output, image.Block(), {"a"}, {});
        Require(overlaps.size() == 1 && overlaps[0].record == &record
            && overlaps[0].kind == MGS1Official::Overlap::ChangedBytes
            && overlaps[0].owner == "a/ca68.r", "Official resource conflict lost its identity");
    }
    Require(OfficialOverlaps(writes, 128, image.Reader(), baseline, {}, image.Block(), {"a"}, {}).empty(),
        "Preserved official values reported a conflict");
    Require(OfficialOverlaps(writes, 128, image.Reader(), baseline, output, image.Block(), {"b"}, {}).empty(),
        "Unrelated stage was reported as a conflict");

    auto relocated = stage;
    relocated[PayloadSize + 9] = 9;
    SectorBuilder moved;
    moved.AddRaw(uint64_t{30} * RawSectorSize + PayloadOffset + 12, Bytes{30, 0, 0, 0});
    for (size_t i = 0; i < 2; ++i)
        moved.AddRaw((60 + i) * RawSectorSize + PayloadOffset,
            std::span(relocated).subspan(i * PayloadSize, PayloadSize));
    Require(OfficialOverlaps(writes, 128, image.Reader(), baseline, moved.Finish(), image.Block(), {"a"}, {}).empty(),
        "Pure resource relocation reported a byte conflict");
    moved.AddRaw(uint64_t{61} * RawSectorSize + PayloadOffset + 9, Bytes{7});
    Require(OfficialOverlaps(writes, 128, image.Reader(), baseline, moved.Finish(), image.Block(), {"a"}, {}).size() == 1,
        "Relocated resource conflict was missed");

    const auto fileOffset = uint64_t{110} * RawSectorSize + PayloadOffset;
    auto ram = record;
    ram.ram = true; ram.stage = ""; ram.iso = "PSX RAM";
    SectorBuilder ramBase, ramMod;
    ramBase.AddRaw(fileOffset + 1, Bytes{9}); ramMod.AddRaw(fileOffset + 1, Bytes{7});
    const std::array ramWrites {OfficialWrite{&ram, fileOffset, 4}};
    const auto overlaps = OfficialOverlaps(ramWrites, 128, image.Reader(), ramBase.Finish(),
        ramMod.Finish(), image.Block(), {}, {"/OTHER.BIN;1"});
    Require(overlaps.size() == 1 && overlaps[0].record->ram && overlaps[0].owner == "/OTHER.BIN;1",
        "Mapped RAM conflict lost file ownership");

    KetchupSourceTests::Image largeFile(PayloadSize * 2);
    auto cd = ram;
    cd.ram = false;
    cd.size = PayloadSize + 4;
    Bytes payload(cd.size);
    payload[1] = payload[PayloadSize + 1] = 9;
    SectorBuilder fileBase, fileMod;
    fileBase.AddNativeBlock(fileOffset, payload);
    fileMod.AddRaw(uint64_t{111} * RawSectorSize + PayloadOffset + 1, Bytes{7});
    const std::array fileWrites {OfficialWrite{&cd, fileOffset, payload.size()}};
    const auto later = OfficialOverlaps(fileWrites, 128, largeFile.Reader(), fileBase.Finish(),
        fileMod.Finish(), largeFile.Block(), {}, {"/OTHER.BIN;1"});
    Require(later.size() == 1 && later[0].kind == MGS1Official::Overlap::ChangedBytes,
        "Cooked CD continuation conflict after the first sector was missed");
}

int main(int argc, char **argv)
{
    try
    {
        Catalogue();
        Configuration();
        TextureConfiguration();
        Brightness();
        const Resources::StageResources resources(KetchupTests::Fixture());
        for (const auto &entry : resources.Catalog()) {
            const auto start = resources.ResourceOffset(entry.selector);
            Require(resources.SelectorAt(start) == entry.selector, "Resource start lookup failed");
            Require(resources.SelectorAt(start + entry.size - 1) == entry.selector, "Resource extent lookup failed");
        }
        using MGS1Official::Compare;
        using MGS1Official::Overlap;
        Require(Compare(Bytes{1,2}, Bytes{1,9}, Bytes{1,9}, 0, 2) == Overlap::None, "Identical values conflict");
        Require(Compare(Bytes{1,2}, Bytes{1,9}, Bytes{1,7}, 0, 2) == Overlap::ChangedBytes, "Byte conflict missed");
        Require(Compare(Bytes{1,2}, Bytes{1,9}, Bytes{1,9,3}, 0, 2) == Overlap::SharedResource, "Restructure called byte conflict");
        Require(Compare(Bytes{1,2}, Bytes{1,2}, Bytes{1,7}, 0, 2) == Overlap::None, "No-op official record conflicts");
        Require(Compare(Bytes{1,2,3}, Bytes{1,9,3}, Bytes{7,9,3}, 0, 1) == Overlap::None,
            "Unchanged official fragment conflicts because another fragment changed");
        Diagnostics();
        Require(argc <= 2, "Usage: test_mgs1_official [brightness-table.csv]");
        if (argc == 2) {
            std::ofstream dump(argv[1]);
            Require(static_cast<bool>(dump), "Cannot open brightness table output");
            DumpBrightness(dump);
            dump.flush();
            Require(static_cast<bool>(dump), "Cannot write brightness table output");
        }
        std::cout << "Official catalogue, seven selectors, brightness modes and logical conflict diagnostics passed.\n";
        return 0;
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}

#include "ketchup_recipe.h"
#include "../tools/ketchup_growth_fixture.h"
#include "ketchup_resource_fixture.h"

#include <iostream>

using namespace Ketchup;
using namespace Ketchup::Resources;
using namespace Ketchup::Authoring;
using namespace KetchupTests;
using Json = nlohmann::json;

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    catch (const Json::exception &) { return; }
    throw std::runtime_error("Invalid recipe operation accepted");
}

static BuildRecipe ParseText(const std::string &text)
{
    return ParseRecipe(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()),
        std::filesystem::absolute(L"recipe directory\\build.json"));
}

static Json Valid()
{
    return {{"version", 1}, {"source_sha256", std::string(64, 'a')},
        {"patches_sha256", {std::string(64, 'b'), std::string(64, 'c')}},
        {"edits", {{{"stage", "preope"}, {"entry", "1:e625.p"}, {"expect_sha256", std::string(64, 'd')},
            {"file", "assets\\cover.png"}, {"format", "png"}}}}};
}

static void TestParsing()
{
    auto json = Valid();
    auto recipe = ParseText(json.dump());
    Require(recipe.edits.size() == 1 && recipe.edits[0].png
        && recipe.edits[0].selector == ParseSelector("1:E625.0070"), "Recipe selector differs from CLI selector");
    Require(recipe.edits[0].file == std::filesystem::absolute(L"recipe directory\\assets\\cover.png"),
        "Recipe paths depend on the working directory rather than the recipe directory");
    recipe.VerifyBaseline(std::string(64, 'A'), std::array<std::string, 2> {std::string(64, 'B'), std::string(64, 'C')});
    Reject([&] { recipe.VerifyBaseline(std::string(64, '0'), recipe.patchesSha256); });
    Reject([&] { recipe.VerifyBaseline(recipe.sourceSha256, {}); });
    Reject([&] { recipe.VerifyBaseline(recipe.sourceSha256,
        std::array<std::string, 2> {std::string(64, 'c'), std::string(64, 'b')}); });
    auto second = json["edits"][0];
    second["stage"] = "s03b";
    second["file"] = "art.pcx";
    second["format"] = "pcx";
    json["edits"].push_back(second);
    const auto forward = ParseText(json.dump());
    std::reverse(json["edits"].begin(), json["edits"].end());
    const auto reverse = ParseText(json.dump());
    Require(forward.edits[0].stage == reverse.edits[0].stage
        && forward.edits[1].selector == reverse.edits[1].selector && !forward.edits[1].png,
        "Recipe ordering is not canonical");
    json = Valid();
    json["edits"][0]["file"] = "..\\shared\\texture.png";
    Require(ParseText(json.dump()).edits[0].file == std::filesystem::absolute(L"shared\\texture.png"),
        "Parent-relative asset paths were not resolved");
    json["edits"][0]["file"] = "assets\\\xC3\xA9.png";
    Require(ParseText(json.dump()).edits[0].file.filename() == L"\u00E9.png", "UTF-8 recipe paths were corrupted");
    json = Valid();
    json["edits"][0]["entry"] = "0:992d.k";
    json["edits"][0]["format"] = "kmd";
    json["edits"][0]["file"] = "snake.k";
    Require(ParseText(json.dump()).edits[0].selector.entry.extension == 'k'
        && !ParseText(json.dump()).edits[0].png, "Raw KMD recipe was not accepted");
    json = Valid();
    json["edits"][0]["format"] = "pcx-native";
    Require(!ParseText(json.dump()).edits[0].png
        && ParseText(json.dump()).edits[0].pcxImport == PcxImport::NativeLayout,
        "Native PCX recipe lost its explicit import policy");
    json["edits"][0]["entry"] = "0:992d.k";
    Reject([&] { ParseText(json.dump()); });
    for (const auto type : {'g', 'r', 'b'})
    {
        json = Valid();
        json["edits"][0]["entry"] = "0:eee9." + std::string(1, type);
        json["edits"][0]["format"] = "raw";
        const auto binary = ParseText(json.dump());
        Require(!binary.edits[0].png && binary.edits[0].pcxImport == PcxImport::PreserveLayout,
            "Fixed binary recipe changed import policy");
        json["edits"][0]["format"] = "pcx";
        Reject([&] { ParseText(json.dump()); });
    }
    json = Valid();
    json["edits"] = {
        {{"stage", "abst"}, {"entry", "1:9cc2.p"}, {"action", "add"}, {"file", "a.pcx"}, {"format", "pcx-native"},
            {"after", "1:8cde.p"}},
        {{"stage", "abst"}, {"entry", "1:8ce4.p"}, {"action", "remove"}, {"expect_sha256", std::string(64, 'e')}},
        {{"stage", "abst"}, {"entry", "1:2fbd.g"}, {"action", "replace"}, {"expect_sha256", std::string(64, 'f')},
            {"file", "b.g"}, {"format", "raw"}}};
    const auto structural = ParseText(json.dump()).edits;
    Require(structural.size() == 3 && structural[0].action == ResourceAction::Replace
        && structural[2].action == ResourceAction::Add && structural[2].after == ParseSelector("1:8cde.p")
        && structural[2].expectedSha256.empty() && structural[1].action == ResourceAction::Remove
        && structural[1].file.empty() && structural[1].expectedSha256 == std::string(64, 'e'),
        "Recipe add/remove actions were not parsed");
    const auto reject = [&](const auto &mutate) {
        auto copy = json;
        mutate(copy);
        Reject([&] { ParseText(copy.dump()); });
    };
    reject([](auto &j) { j["edits"][0]["action"] = "move"; });
    reject([](auto &j) { j["edits"][0]["expect_sha256"] = std::string(64, 'e'); });
    reject([](auto &j) { j["edits"][0]["format"] = "pcx"; });
    reject([](auto &j) { j["edits"][0]["after"] = "2:8cde.p"; });
    reject([](auto &j) { j["edits"][0]["after"] = "1:9cc2.p"; });
    reject([](auto &j) { j["edits"][1]["file"] = "a.pcx"; });
    reject([](auto &j) { j["edits"][1]["after"] = "1:8cde.p"; });
    reject([](auto &j) { j["edits"][2]["after"] = "1:8cde.p"; });
    reject([](auto &j) { j["edits"][1]["entry"] = "1:9cc2.p"; });
}

static void TestSchema()
{
    const auto reject = [](const auto &mutate) {
        auto json = Valid();
        mutate(json);
        Reject([&] { ParseText(json.dump()); });
    };
    reject([](auto &j) { j["version"] = 2; });
    reject([](auto &j) { j["version"] = 1.0; });
    reject([](auto &j) { j["version"] = true; });
    reject([](auto &j) { j["typo"] = 1; });
    reject([](auto &j) { j.erase("source_sha256"); });
    reject([](auto &j) { j["source_sha256"] = std::string(64, 'z'); });
    reject([](auto &j) { j["patches_sha256"] = "hash"; });
    reject([](auto &j) { j["patches_sha256"][0] = 1; });
    reject([](auto &j) { j["edits"] = Json::array(); });
    reject([](auto &j) { j["edits"][0]["unknown"] = true; });
    reject([](auto &j) { j["edits"][0]["stage"] = "too_long_stage"; });
    reject([](auto &j) { j["edits"][0]["stage"] = "pre\n"; });
    reject([](auto &j) { j["edits"][0]["entry"] = "1:e625.k"; });
    reject([](auto &j) { j["edits"][0]["entry"] = "999:e625.p"; });
    reject([](auto &j) { j["edits"][0]["format"] = "jpg"; });
    reject([](auto &j) { j["edits"][0]["format"] = "raw"; });
    reject([](auto &j) { j["edits"][0]["entry"] = "1:e625.k"; j["edits"][0]["format"] = "raw"; });
    reject([](auto &j) { j["edits"][0]["entry"] = "1:e625.x"; j["edits"][0]["format"] = "raw"; });
    reject([](auto &j) { j["edits"][0]["expect_sha256"] = "bad"; });
    reject([](auto &j) { j["edits"][0]["file"] = "C:\\absolute.png"; });
    reject([](auto &j) { j["edits"][0]["file"] = "C:relative.png"; });
    reject([](auto &j) { j["edits"][0]["file"] = "\\rooted.png"; });
    reject([](auto &j) { j["edits"][0]["file"] = std::string("nul\0file", 8); });
    reject([](auto &j) { j["edits"].push_back(j["edits"][0]); j["edits"][1]["entry"] = "01:E625.0070"; });
    auto duplicate = Valid().dump();
    duplicate.insert(1, "\"\\u0076ersion\":1,");
    Reject([&] { ParseText(duplicate); });
    Reject([&] { ParseText("{} garbage"); });
    Reject([&] { ParseText(""); });
    auto sizeLimit = Valid().dump();
    sizeLimit.resize(1024 * 1024, ' ');
    Require(ParseText(sizeLimit).edits.size() == 1, "Exact recipe byte budget rejected");
    sizeLimit.push_back(' ');
    Reject([&] { ParseText(sizeLimit); });
    auto hashes = Valid();
    hashes["patches_sha256"] = std::vector<std::string>(1024, std::string(64, 'b'));
    Require(ParseText(hashes.dump()).patchesSha256.size() == 1024, "Exact baseline hash budget rejected");
    hashes["patches_sha256"].push_back(std::string(64, 'c'));
    Reject([&] { ParseText(hashes.dump()); });
    auto many = Valid();
    const auto edit = many["edits"][0];
    many["edits"] = Json::array();
    for (uint16_t id = 0; id < 1024; ++id)
    {
        auto next = edit;
        next["entry"] = SelectorText({1, {id, 'p'}});
        many["edits"].push_back(next);
    }
    Require(ParseText(many.dump()).edits.size() == 1024, "Exact recipe edit budget rejected");
    many["edits"].push_back(edit);
    Reject([&] { ParseText(many.dump()); });
}

static std::vector<unsigned char> BatchStage()
{
    const auto old = Fixture(), cover = Cover(), grown = GrowthFixture::GrowCover(cover);
    std::vector<unsigned char> dar;
    Append(dar, 0xE625, cover);
    Append(dar, 0xE62B, grown);
    auto stage = std::vector<unsigned char>(old.begin(), old.begin() + 2 * PayloadSize);
    Put(stage, 16, static_cast<uint32_t>(dar.size()));
    stage.insert(stage.end(), dar.begin(), dar.end());
    stage.resize(Padded(stage.size()));
    stage.insert(stage.end(), old.begin() + 3 * PayloadSize, old.end());
    dar.clear();
    Append(dar, 0xE625, FourBit());
    stage[4 + 9 * 8 + 2] = 'n';
    stage[4 + 9 * 8 + 3] = 'd';
    Put(stage, 4 + 9 * 8 + 4, static_cast<uint32_t>(dar.size()));
    stage.insert(stage.end(), dar.begin(), dar.end());
    stage.resize(Padded(stage.size()));
    Put(stage, 2, static_cast<uint32_t>(stage.size() / PayloadSize), 2);
    return stage;
}

static void TestArchiveBatch()
{
    const auto original = BatchStage(), cover = Cover(), grown = GrowthFixture::GrowCover(cover), four = FourBit();
    auto palette = four;
    palette[16] = 12;
    const StageResources source(original);
    std::array<ResourceReplacement, 3> edits {{
        {{1, {0xE625, 'p'}}, Sha256Of(cover), grown},
        {{1, {0xE62B, 'p'}}, Sha256Of(grown), cover},
        {{9, {0xE625, 'p'}}, Sha256Of(four), palette}
    }};
    const auto result = source.ReplaceMany(edits);
    const StageResources rebuilt(result);
    Require(rebuilt.Export(edits[0].selector) == grown && rebuilt.Export(edits[1].selector) == cover
        && rebuilt.Export(edits[2].selector) == palette, "Batch failed growth/shrink or multiple archives");
    auto sequential = source.Replace(edits[0].selector, edits[0].expectedSha256, edits[0].bytes);
    sequential = StageResources(sequential).Replace(edits[1].selector, edits[1].expectedSha256, edits[1].bytes);
    sequential = StageResources(sequential).Replace(edits[2].selector, edits[2].expectedSha256, edits[2].bytes);
    Require(result == sequential, "Single-pass batch differs from independent sequential rebuilding");
    auto nonzeroPadding = original;
    nonzeroPadding.back() = 0xA5;
    const StageResources padded(nonzeroPadding);
    Require(padded.ReplaceMany(std::span(edits).first(2)).back() == 0xA5,
        "Editing another archive discarded unselected archive padding");
    Reject([&] { padded.ReplaceMany(edits); });
    std::reverse(edits.begin(), edits.end());
    Require(source.ReplaceMany(edits) == result, "Archive batch output depends on recipe ordering");
    edits[0].expectedSha256 = std::string(64, '0');
    Reject([&] { source.ReplaceMany(edits); });
    Require(source.Export({1, {0xE625, 'p'}}) == cover, "Rejected archive batch mutated its baseline");
    Reject([&] { source.ReplaceMany({}); });
    const ResourceReplacement entry {{1, {0xE625, 'p'}}, Sha256Of(cover), grown};
    Reject([&] { source.ReplaceMany(std::array<ResourceReplacement, 2> {entry, entry}); });
}

int main()
{
    try
    {
        TestParsing();
        TestSchema();
        TestArchiveBatch();
        std::cout << "Ketchup strict recipe schema, baseline pins, canonical targets and batched DAR rebuilding tests passed\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

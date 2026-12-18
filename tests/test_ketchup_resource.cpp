#include "ketchup_resource_fixture.h"
#include "../tools/ketchup_growth_fixture.h"
#include "ketchup_image.h"

#include <fstream>
#include <iostream>
#include <memory>

using namespace Ketchup;
using namespace Ketchup::Resources;
using namespace KetchupTests;

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    throw std::runtime_error("Invalid resource operation accepted");
}

static void TestHash()
{
    Require(Sha256Of({}) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        "Empty SHA-256 differs");
    const std::array<unsigned char, 3> abc {'a', 'b', 'c'};
    const std::string expected = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    Sha256Hasher hash;
    hash.Update(std::span(abc).first(1));
    hash.Update(std::span(abc).subspan(1));
    Require(hash.Finish() == expected && Sha256Of(abc) == expected, "Incremental SHA-256 differs");
    Require(NormalizeSha256(std::string(64, 'A')) == std::string(64, 'a'), "SHA-256 case normalization differs");
    Reject([] { NormalizeSha256("bad"); });
    Reject([] { NormalizeSha256(std::string(64, 'g')); });
}

static void TestRoundTripAndGrowth()
{
    auto original = Fixture();
    const auto pristine = original;
    const StageResources source(original);
    original.back() ^= 1;
    constexpr DarSelector selector {1, {0xE625, 'p'}};
    const auto asset = source.Export(selector);
    const auto digest = Sha256Of(asset);
    Require(asset == Cover(), "Wrong effective DAR entry exported");
    const auto catalog = source.Catalog();
    Require(catalog.size() == 8 && catalog[2].selector.tag == 1 && catalog[2].selector.entry == selector.entry
        && catalog[2].size == asset.size() && catalog[2].sha256 == digest, "Catalog identity differs");
    Require(source.Replace(selector, digest, asset) == pristine, "Unchanged import failed exact stage round-trip");
    auto unpadded = asset;
    unpadded.resize(unpadded.size() - 3);
    Require(source.Replace(selector, digest, unpadded) == pristine, "Asset alignment was not canonicalized");
    const auto edited = GrowthFixture::GrowCover(asset);
    const auto grown = source.Replace(selector, digest, edited);
    Require(grown == GrowthFixture::Build(pristine), "Generic resource import differs from validated G02 path");
    const StageResources rebuilt(grown);
    Require(rebuilt.Export(selector) == edited && source.Export(selector) == asset,
        "Rebuilt entry differs or source ownership leaked");
    Require(rebuilt.Replace(selector, Sha256Of(edited), asset) == pristine, "Resource shrink failed exact stage reconstruction");
    for (const auto &entry : catalog)
        if (!(entry.selector.entry == selector.entry))
            Require(rebuilt.Export(entry.selector) == source.Export(entry.selector), "Unrelated DAR entry changed");
    auto nonzero = pristine;
    nonzero[2 * PayloadSize + Read(nonzero, 16)] = 0xCC;
    const StageResources padded(nonzero);
    Require(padded.Replace(selector, digest, asset) == nonzero, "No-op import discarded unowned padding");
    Reject([&] { padded.Replace(selector, digest, edited); });
    Reject([&] { source.Replace(selector, std::string(64, '0'), edited); });
    Reject([&] { source.Export({0, selector.entry}); });
    Reject([&] { source.Export({99, selector.entry}); });
    Reject([&] { source.Export({1, {0xFFFF, 'p'}}); });
    auto changedPlacement = edited;
    changedPlacement[78] ^= 1;
    Reject([&] { source.Replace(selector, digest, changedPlacement); });
}

static void TestMultipleArchives()
{
    auto stage = Fixture();
    const auto asset = Cover();
    std::vector<unsigned char> dar;
    Append(dar, 0xE625, asset);
    constexpr size_t index = 9, field = 4 + index * 8;
    stage[field + 2] = 'n';
    stage[field + 3] = 'd';
    Put(stage, field + 4, static_cast<uint32_t>(dar.size()));
    stage.insert(stage.end(), dar.begin(), dar.end());
    stage.resize(Padded(stage.size()));
    Put(stage, 2, static_cast<uint32_t>(stage.size() / PayloadSize), 2);
    const StageResources source(stage);
    const auto grown = source.Replace({index, {0xE625, 'p'}}, Sha256Of(asset), GrowthFixture::GrowCover(asset));
    const StageResources updated(grown);
    Require(source.Catalog().size() == 9 && updated.Export({1, {0xE625, 'p'}}) == asset
        && updated.Export({index, {0xE625, 'p'}}) != asset, "Archive index did not disambiguate repeated ids");
    auto resident = stage;
    resident[field + 2] = 'r';
    const StageResources withResident(resident);
    Require(withResident.Catalog().size() == 9
        && withResident.Export({index, {0xE625, 'p'}}) == asset, "Resident archive was not cataloged/exported");
    const auto residentEdited = withResident.Replace({index, {0xE625, 'p'}}, Sha256Of(asset),
        GrowthFixture::GrowCover(asset));
    Require(StageResources(residentEdited).Export({index, {0xE625, 'p'}}) == GrowthFixture::GrowCover(asset),
        "Resident archive growth was not rebuilt");
    Require(withResident.Replace({1, {0xE625, 'p'}}, Sha256Of(asset), asset) == resident,
        "Unselected resident archive changed");
    const auto residentGrowth = withResident.Replace({1, {0xE625, 'p'}}, Sha256Of(asset),
        GrowthFixture::GrowCover(asset));
    const StageResources changed(residentGrowth);
    Require(std::equal(resident.begin() + withResident.Tags().back().offset, resident.end(),
        residentGrowth.begin() + changed.Tags().back().offset, residentGrowth.end()),
        "Unselected resident block or its padding changed during growth");
}

static void TestModelsAndCache()
{
    const auto model = Kmd(), grown = Kmd(200), texture = FourBit();
    std::vector<unsigned char> stage(PayloadSize);
    stage[0] = 1;
    constexpr std::array<unsigned char, 6> modes {'r','c','c','c','c','s'};
    constexpr std::array<unsigned char, 6> types {'d','k','p','g',0xFF,'e'};
    const std::array<size_t, 6> sizes {8 + model.size(), 0, model.size(),
        model.size() + texture.size(), model.size() + texture.size() + 4, 4};
    for (size_t i = 0; i < modes.size(); ++i)
    {
        Put(stage, 4 + i * 8, static_cast<uint32_t>(i), 2);
        stage[6 + i * 8] = modes[i]; stage[7 + i * 8] = types[i];
        Put(stage, 8 + i * 8, static_cast<uint32_t>(sizes[i]));
    }
    Put(stage, PayloadSize - 4, 0x12345678);
    std::vector<unsigned char> dar(8);
    Put(dar, 0, 0x992d, 2); Put(dar, 2, 'k', 2);
    Put(dar, 4, static_cast<uint32_t>(model.size()));
    dar.insert(dar.end(), model.begin(), model.end());
    stage.insert(stage.end(), dar.begin(), dar.end()); stage.resize(Padded(stage.size()));
    stage.insert(stage.end(), model.begin(), model.end());
    stage.insert(stage.end(), texture.begin(), texture.end());
    stage.insert(stage.end(), {1,2,3,4}); stage.resize(Padded(stage.size()));
    stage.resize(stage.size() + PayloadSize);
    Put(stage, 2, static_cast<uint32_t>(stage.size() / PayloadSize), 2);
    const StageResources source(stage);
    const DarSelector resident {0,{0x992d,'k'}}, cached {1,{1,'k'}}, pcx {2,{2,'p'}}, other {3,{3,'g'}};
    Require(source.Export(resident) == model && source.Export(cached) == model, "KMD export differs");
    Require(source.Replace(cached, Sha256Of(model), model) == stage, "Cached no-op changed the stage");
    const std::array<ResourceReplacement, 2> edits {{
        {resident, Sha256Of(model), grown}, {cached, Sha256Of(model), grown}
    }};
    const auto rebuilt = source.ReplaceMany(edits);
    const StageResources result(rebuilt);
    Require(result.Export(resident) == grown && result.Export(cached) == grown
        && result.Export(pcx) == texture && result.Export(other) == source.Export(other)
        && result.Tags()[2].size == grown.size() && Read(rebuilt, PayloadSize - 4) == 0x12345678,
        "Resident/cache growth changed another resource, offsets or header metadata");
    Require(result.ReplaceMany(std::array<ResourceReplacement,2> {{
        {resident,Sha256Of(grown),model}, {cached,Sha256Of(grown),model}
    }}) == stage, "Resident/cache shrink did not round-trip");
    Reject([&] { source.Export({1,{2,'k'}}); });
    Reject([&] { source.Export({4,{4,0xFF}}); });
    Reject([&] { source.Replace(cached,std::string(64,'0'),grown); });
    auto broken = grown;
    Put(broken, 92, Read(broken,92) + 2);
    Reject([&] { source.Replace(cached,Sha256Of(model),broken); });
    broken = grown; Put(broken,76,0);
    Reject([&] { source.Replace(resident,Sha256Of(model),broken); });
    auto padded = stage;
    padded[source.Tags()[4].offset + source.Tags()[4].size] = 1;
    Reject([&] { StageResources(padded).Replace(cached,Sha256Of(model),grown); });
    auto native = Cover();
    Put(native, 78, 960, 2);
    Put(native, 80, 500, 2);
    Put(native, 82, 16, 2);
    Put(native, 84, 226, 2);
    Put(native, 86, 256, 2);
    Reject([&] { source.Replace(pcx, Sha256Of(texture), native); });
    const StageResources imported(source.Replace(pcx, Sha256Of(texture), native, PcxImport::NativeLayout));
    Require(imported.Export(pcx) == native && imported.Export(cached) == model
        && imported.Export(resident) == model && imported.Export(other) == source.Export(other),
        "Native cached-PCX import changed another resource");
    Reject([&] { source.Replace(cached, Sha256Of(model), grown, PcxImport::NativeLayout); });
    for (const auto [offset, value] : std::array<std::pair<size_t, uint32_t>, 7> {{
        {78, 1024}, {80, 512}, {82, 1024}, {82, 17}, {84, 512}, {86, 0}, {86, 257}
    }})
    {
        auto invalid = native;
        Put(invalid, offset, value, 2);
        Reject([&] { source.Replace(pcx, Sha256Of(texture), invalid, PcxImport::NativeLayout); });
    }
    std::vector<unsigned char> textureDar;
    Append(textureDar, 123, texture);
    const auto nativeDar = ReplaceDar(textureDar, {123, 'p'}, Sha256Of(texture), native, PcxImport::NativeLayout);
    Require(std::equal(nativeDar.begin() + 8, nativeDar.end(), native.begin(), native.end()),
        "Native DAR-PCX import lost its layout or policy");
}

static void TestFixedBinary()
{
    auto original = Fixture();
    const StageResources layout(original);
    const auto &cache = layout.Tags()[6];
    std::fill(original.begin() + cache.offset + cache.size,
        original.begin() + cache.offset + Padded(cache.size), static_cast<unsigned char>(0));
    Put(original, layout.Tags()[1].offset + 2, 'r', 2);
    Put(original, 4, 0xEEE9, 2);
    const StageResources source(original);
    const DarSelector stream {0, {0xEEE9, 'b'}}, font {1, {0x1234, 'r'}}, script {5, {0, 'g'}};
    const std::array selectors {stream, font, script};
    std::vector<std::vector<unsigned char>> assets;
    std::vector<ResourceReplacement> replacements;
    for (const auto selector : selectors)
    {
        const auto before = source.Export(selector);
        Require(source.Replace(selector, Sha256Of(before), before) == original, "Binary no-op changed stage bytes");
        auto after = before;
        after[after.size() / 2] ^= 0x55;
        assets.push_back(std::move(after));
        replacements.push_back({selector, Sha256Of(before), assets.back()});
        Reject([&] { source.Replace(selector, std::string(64, '0'), before); });
        auto grown = before; grown.insert(grown.end(), 5, 0x77);
        auto shorted = before; shorted.pop_back();
        for (const auto &resized : {grown, shorted})
        {
            const auto read = StageResources(source.Replace(selector, Sha256Of(before), resized)).Export(selector);
            Require(read.size() >= resized.size() && read.size() - resized.size() < 4
                && std::equal(resized.begin(), resized.end(), read.begin())
                && std::all_of(read.begin() + resized.size(), read.end(), [](auto byte) { return byte == 0; }),
                "Resized binary resource read-back differs");
        }
        Reject([&] { source.Replace(selector, Sha256Of(before), {}); });
        Reject([&] { source.Replace(selector, Sha256Of(before), before, PcxImport::NativeLayout); });
    }
    const auto output = source.ReplaceMany(replacements);
    const StageResources rebuilt(output);
    for (size_t i = 0; i < selectors.size(); ++i)
        Require(rebuilt.Export(selectors[i]) == assets[i], "Binary resource read-back differs");
    const auto &streamTag = source.Tags()[0];
    Require(std::equal(original.begin() + streamTag.offset + streamTag.size,
        original.begin() + streamTag.offset + Padded(streamTag.size),
        output.begin() + rebuilt.Tags()[0].offset + streamTag.size),
        "Fixed binary stream discarded nonzero unowned padding");
    Require(rebuilt.Export({1, {0xE625, 'p'}}) == source.Export({1, {0xE625, 'p'}}),
        "Binary import changed an unrelated texture");
    std::reverse(replacements.begin(), replacements.end());
    Require(source.ReplaceMany(replacements) == output, "Binary batch depends on edit ordering");
    auto growth = GrowthFixture::GrowCover(Cover());
    replacements.push_back({{1, {0xE625, 'p'}}, Sha256Of(Cover()), growth});
    const StageResources combined(source.ReplaceMany(replacements));
    Require(combined.Export(stream) == assets[0] && combined.Export(font) == assets[1]
        && combined.Export(script) == assets[2] && combined.Export({1, {0xE625, 'p'}}) == growth,
        "Image growth and fixed binary edits did not compose in one stage");
    Reject([&] { source.Export({0, {0, 'b'}}); });
    Reject([&] { source.Export({7, {0, 'w'}}); });
    auto wrong = replacements.front(); wrong.selector.entry.id ^= 1;
    Reject([&] { source.ReplaceMany(std::span(&wrong, 1)); });
    replacements.push_back(replacements.front());
    Reject([&] { source.ReplaceMany(replacements); });
    Require(source.Export(stream) == StageResources(original).Export(stream), "Binary import mutated its source");
}

static void TestStructuralDar()
{
    const auto original = Fixture();
    const StageResources source(original);
    std::vector<ResourceInfo> dar;
    for (const auto &entry : source.Catalog())
        if (entry.selector.tag == 1) dar.push_back(entry);
    Require(dar.size() >= 2, "Fixture DAR needs two members");
    const auto keys = [](const StageResources &stage) {
        std::vector<ResourceKey> result;
        for (const auto &entry : stage.Catalog())
            if (entry.selector.tag == 1) result.push_back(entry.selector.entry);
        return result;
    };
    const ResourceKey first {0x4321, 'r'}, second {0x4322, 'g'}, tail {0x4323, 'b'};
    const std::vector<unsigned char> payload {1, 2, 3, 4, 5, 6}, other {7, 8, 9, 10};
    const auto removed = dar.front().selector;
    // The chained anchor names a member added in the same batch, listed before its own anchor.
    const std::array edits {
        ResourceReplacement {{1, second}, {}, other, PcxImport::PreserveLayout, ResourceAction::Add, first},
        ResourceReplacement {{1, tail}, {}, payload, PcxImport::PreserveLayout, ResourceAction::Add},
        ResourceReplacement {removed, dar.front().sha256, {}, PcxImport::PreserveLayout, ResourceAction::Remove},
        ResourceReplacement {{1, first}, {}, payload, PcxImport::PreserveLayout, ResourceAction::Add,
            dar[1].selector.entry},
    };
    const StageResources rebuilt(source.ReplaceMany(edits));
    auto expected = keys(source);
    expected.erase(expected.begin());
    expected.insert(expected.begin() + 1, {first, second});
    expected.push_back(tail);
    Require(keys(rebuilt) == expected, "DAR additions/removal landed in the wrong order");
    auto padded = payload; padded.resize(8);
    Require(rebuilt.Export({1, first}) == padded && rebuilt.Export({1, second}) == other
        && rebuilt.Export(dar[1].selector) == source.Export(dar[1].selector),
        "DAR structural edit changed member bytes");
    for (size_t i = 0; i < source.Tags().size(); ++i)
        if (i != 1)
            for (const auto &entry : source.Catalog())
                if (entry.selector.tag == i)
                    Require(rebuilt.Export(entry.selector) == source.Export(entry.selector),
                        "DAR structural edit changed another tag");
    const auto add = [&](ResourceKey key, std::optional<ResourceKey> after = {},
                         std::span<const unsigned char> bytes = {}) {
        const ResourceReplacement edit {{1, key}, {}, bytes.empty() ? std::span<const unsigned char>(payload) : bytes,
            PcxImport::PreserveLayout, ResourceAction::Add, after};
        return source.ReplaceMany(std::span(&edit, 1));
    };
    Reject([&] { add(dar[1].selector.entry); });
    Reject([&] { add(first, tail); });
    Reject([&] { add({0x4324, 'p'}, {}, Cover()); });
    Reject([&] { add({0x4325, 'w'}); });
    const auto remove = [&](DarSelector selector, std::string sha256) {
        const ResourceReplacement edit {selector, std::move(sha256), {}, PcxImport::PreserveLayout,
            ResourceAction::Remove};
        return source.ReplaceMany(std::span(&edit, 1));
    };
    Reject([&] { remove(removed, std::string(64, '0')); });
    Reject([&] { remove({1, first}, dar.front().sha256); });
    const auto stream = source.Catalog().front();
    Require(stream.selector.tag != 1, "Fixture first resource should be outside the DAR");
    Reject([&] { remove(stream.selector, stream.sha256); });
    std::vector<ResourceReplacement> everything;
    for (const auto &entry : dar)
        everything.push_back({entry.selector, entry.sha256, {}, PcxImport::PreserveLayout, ResourceAction::Remove});
    Reject([&] { source.ReplaceMany(everything); });
    Require(StageResources(original).Catalog().size() == source.Catalog().size(), "Structural edit mutated its source");
}

static void TestNativePcxLimits()
{
    const auto original = FourBit();
    const auto make = [](uint32_t width, uint32_t height) {
        auto bytes = Cover();
        bytes.resize(128);
        Put(bytes, 8, width - 1, 2);
        Put(bytes, 10, height - 1, 2);
        Put(bytes, 66, width, 2);
        Put(bytes, 78, 1023, 2);
        Put(bytes, 80, 511, 2);
        Put(bytes, 82, 1008, 2);
        Put(bytes, 84, 511, 2);
        Put(bytes, 86, 256, 2);
        const std::vector<unsigned char> raster(size_t{width} * height);
        AppendPcxRle(bytes, raster);
        bytes.push_back(12);
        bytes.resize(bytes.size() + 768);
        bytes.resize((bytes.size() + 3) / 4 * 4);
        return bytes;
    };
    CheckPcxReplacement(original, make(2048, 512), PcxImport::NativeLayout);
    Reject([&] { CheckPcxReplacement(original, make(2050, 1), PcxImport::NativeLayout); });
    Reject([&] { CheckPcxReplacement(original, make(2048, 513), PcxImport::NativeLayout); });
    auto tiny = original;
    Put(tiny, 8, 2, 2);
    Put(tiny, 86, 16, 2);
    Reject([&] { CheckPcxReplacement(original, tiny, PcxImport::NativeLayout); });
}

static void TestPcx()
{
    const auto four = FourBit();
    Require(!InspectPcx(four).eightBit && InspectPcx(four).dataEnd == four.size(), "4-bit PCX parsing failed");
    auto slack = four;
    slack.resize(four.size() + 32);
    CheckPcxReplacement(slack, slack);
    CheckPcxReplacement(slack, four);
    auto modified = four;
    modified[16] = 10;
    modified[129] = 255;
    CheckPcxReplacement(four, modified);
    std::vector<unsigned char> dar;
    Append(dar, 123, four);
    const auto replaced = ReplaceDar(dar, {123, 'p'}, Sha256Of(four), modified);
    Require(std::equal(replaced.begin() + 8, replaced.end(), modified.begin(), modified.end()),
        "4-bit image/palette import differs");
    modified[128] = 0xC9;
    Reject([&] { InspectPcx(modified); });
    modified = four;
    Put(modified, 66, 34, 2);
    Reject([&] { InspectPcx(modified); });
    modified = four;
    modified[78] = 1;
    Reject([&] { CheckPcxReplacement(four, modified); });
    modified = four;
    modified.resize(129);
    Reject([&] { InspectPcx(modified); });
    auto eight = Cover();
    const auto layout = InspectPcx(eight);
    eight[layout.dataEnd + 1] = 33;
    CheckPcxReplacement(Cover(), eight);
    eight[layout.dataEnd] = 0;
    Reject([&] { InspectPcx(eight); });
    eight = Cover();
    eight.push_back(1);
    Reject([&] { InspectPcx(eight); });
}

static void TestLayoutRejections()
{
    std::array<unsigned char, 8> storage {};
    Reject([&] { Read(storage, 0, 5); });
    Reject([&] { Put(storage, 0, 1, 5); });
    auto stage = Fixture();
    Put(stage, 4 + 3 * 8 + 4, 33);
    Reject([&] { StageResources invalid(stage); });
    stage = Fixture();
    stage[6] = 'x';
    Reject([&] { StageResources invalid(stage); });
    stage = Fixture();
    Put(stage, 16, UINT32_MAX);
    Reject([&] { StageResources invalid(stage); });
    stage = Fixture();
    stage.pop_back();
    Reject([&] { StageResources invalid(stage); });
    auto pcx = Cover();
    std::vector<unsigned char> duplicate;
    Append(duplicate, 0xE625, pcx);
    Append(duplicate, 0xE625, pcx);
    Reject([&] { FindDar(duplicate, {0xE625, 'p'}); });
    std::vector<unsigned char> other;
    Append(other, 123, pcx);
    Put(other, 2, 'k', 2);
    Reject([&] { ReplaceDar(other, {123, 'k'}, Sha256Of(pcx), pcx); });
    other.pop_back();
    Reject([&] { ParseDar(other); });
}

static void TestRealSources(const wchar_t *imagePath, const wchar_t *inventoryPath)
{
    auto image = std::make_shared<VerifiedRawImage>(imagePath,
        "df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea", 0, 305981);
    std::ifstream file(std::filesystem::path(inventoryPath), std::ios::binary | std::ios::ate);
    if (!file || file.tellg() != 2999174) throw std::invalid_argument("Expected frozen pre-G01 inventory");
    std::vector<unsigned char> bytes(2999174);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot read frozen inventory");
    Require(Sha256Of(bytes) == "f42e2fce823eec9dfb97cbb04d420eeb20211ab19038e24aef29091183739b42",
        "Frozen inventory hash differs");
    for (const bool effective : {false, true})
    {
        std::vector<Ppf3> patches;
        if (effective) patches.emplace_back(bytes);
        const StageSource source(image->SectorCount(), [image](uint32_t sector) { return image->Read(sector); }, patches);
        size_t archives = 0, textures = 0, fourBit = 0, eightBit = 0;
        Require(source.Stages().size() == 95, "Real stage count differs");
        for (const auto &stage : source.Stages())
        {
            const StageResources resources(source.ReadStage(stage.name));
            const auto count = std::count_if(resources.Tags().begin(), resources.Tags().end(),
                [](const auto &tag) { return tag.mode == 'n' && tag.extension == 'd'; });
            archives += static_cast<size_t>(count);
            if (!count) continue;
            for (const auto &entry : resources.Catalog())
                if (entry.selector.entry.extension == 'p')
                {
                    const auto asset = resources.Export(entry.selector);
                    try { CheckPcxReplacement(asset, asset); }
                    catch (const std::invalid_argument &error)
                    {
                        throw std::invalid_argument(stage.name + " tag " + std::to_string(entry.selector.tag)
                            + " id " + std::to_string(entry.selector.entry.id) + ": " + error.what());
                    }
                    Require(EncodePcx(asset, DecodePcx(asset)) == asset, "Real PCX decode/encode changed its baseline");
                    if (InspectPcx(asset).eightBit) ++eightBit;
                    else ++fourBit;
                    ++textures;
                }
        }
        std::cout << (effective ? "Effective" : "Original") << " real source: 95 stages, " << archives
            << " nd archives, " << textures << " PCX resources (" << fourBit << " 4-bit, "
            << eightBit << " 8-bit) validated\n";
    }
}

int wmain(int argc, wchar_t **argv)
{
    try
    {
        TestHash();
        TestRoundTripAndGrowth();
        TestMultipleArchives();
        TestModelsAndCache();
        TestFixedBinary();
        TestStructuralDar();
        TestNativePcxLimits();
        TestPcx();
        TestLayoutRejections();
        if (argc == 3) TestRealSources(argv[1], argv[2]);
        else if (argc != 1) throw std::invalid_argument("Optional arguments: Integral container and frozen pre-G01 inventory");
        std::cout << "Ketchup resource catalog, baseline binding, PCX validation and archive replacement tests passed\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

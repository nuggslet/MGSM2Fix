#include "ketchup_cache.h"
#include "ketchup_image.h"
#include "ketchup_read_proof.h"
#include "ketchup_png.h"
#include "../tools/ketchup_growth_fixture.h"
#include "ketchup_source_fixture.h"
#include "ketchup_resource_fixture.h"
#include <iostream>

using namespace Ketchup;
using namespace Ketchup::Packages;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    catch (const Json::exception &) { return; }
    catch (const std::system_error &) { return; }
    throw std::runtime_error("Invalid package operation accepted");
}

static std::vector<unsigned char> TextBytes(const std::string &text)
{
    return {text.begin(), text.end()};
}

static Json Manifest(std::string id, const std::string &baseline)
{
    return {{"version", 1}, {"id", std::move(id)}, {"mod_version", "1.0"}, {"enabled", true},
        {"target", {{"backend", "psx-disc"}, {"game", "mgs1-psx-integral-disc1"},
            {"source_sha256", std::string(64, 'a')}, {"baseline_sha256", baseline}}},
        {"requires", Json::array()}, {"patches", Json::array()}, {"resources", Json::array()}};
}

static Json Resource(const std::string &stage, const std::string &entry, const std::string &hash,
    const std::string &file, const std::string &format)
{
    return {{"stage", stage}, {"entry", entry}, {"expect_sha256", hash}, {"file", file}, {"format", format}};
}

static Package ParseJson(const Json &json)
{
    return Parse(TextBytes(json.dump()), std::filesystem::absolute(
        std::filesystem::path(L"package-fixtures") / json.at("id").get<std::string>() / L"ketchup.json"));
}

static std::vector<unsigned char> Ips(bool wide, uint32_t offset, std::span<const unsigned char> data, bool rle = false)
{
    auto bytes = TextBytes(wide ? "IPS32" : "PATCH");
    const auto big = [&](uint32_t value, size_t count) {
        for (size_t i = count; i; --i) bytes.push_back(static_cast<unsigned char>(value >> ((i - 1) * 8)));
    };
    big(offset, wide ? 4 : 3);
    big(rle ? 0 : static_cast<uint32_t>(data.size()), 2);
    if (rle) { big(static_cast<uint32_t>(data.size()), 2); bytes.push_back(data.front()); }
    else bytes.insert(bytes.end(), data.begin(), data.end());
    const auto end = TextBytes(wide ? "EEOF" : "EOF");
    bytes.insert(bytes.end(), end.begin(), end.end());
    return bytes;
}

static void TestFormats()
{
    for (const bool wide : {false, true})
    {
        const auto format = ParsePatchFormat(wide ? "ips32" : "ips");
        const uint32_t offset = wide ? 0x81234567u : 0x123456u;
        const std::array<unsigned char, 3> data {0x42, 0x23, 0x11};
        const auto bytes = Ips(wide, offset, data);
        const auto patch = DecodePatch(format, bytes);
        Require(patch.writes.size() == 1 && patch.writes[0].offset == offset
            && patch.writes[0].bytes == std::vector<unsigned char>(data.begin(), data.end()),
            "IPS format changed its address or literal bytes");
        const std::vector<unsigned char> repeated(65535, 0xA5);
        Require(DecodePatch(format, Ips(wide, offset, repeated, true)).writes[0].bytes == repeated,
            "IPS RLE maximum length failed");
        for (size_t length = 0; length < bytes.size(); ++length)
            Reject([&] { DecodePatch(format, {bytes.begin(), bytes.begin() + length}); });
        auto footer = bytes;
        footer.insert(footer.end(), wide ? 4 : 3, 0);
        Require(DecodePatch(format, footer).targetSize == 0, "IPS resize footer was lost");
        footer.push_back(0);
        Reject([&] { DecodePatch(format, footer); });
        auto emptyRun = Ips(wide, offset, std::array<unsigned char, 1>{1}, true);
        const size_t at = 5 + (wide ? 4 : 3) + 2;
        emptyRun[at] = emptyRun[at + 1] = 0;
        Reject([&] { DecodePatch(format, emptyRun); });
    }
    Reject([] { ParsePatchFormat("ups"); });
    Require(DecodePatch(PatchFormat::Ips32,
        Ips(true, 0xFFFFFFFF, std::array<unsigned char, 2>{1, 2})).writes[0].offset == 0xFFFFFFFF,
        "Format decoding incorrectly imposed a backend's image-size limit");
    SectorBuilder builder;
    const std::array<unsigned char, 3> data {1, 2, 3};
    const uint64_t address = RawSectorSize - 1;
    Require(!builder.HasConflictingWrite(address, data), "Unwritten range conflicts");
    builder.AddRaw(address, data);
    Require(!builder.HasConflictingWrite(address, data), "Identical cross-sector write conflicts");
    const std::array<unsigned char, 3> changed {1, 9, 3};
    Require(builder.HasConflictingWrite(address, changed), "Differing cross-sector write was not detected");
    const auto block = std::vector<unsigned char>(1024);
    const auto ppf = DecodePatch(PatchFormat::Ppf3, EncodePpf3(builder.Finish(), block));
    Require(ppf.rawImage && ppf.blockCheck == block && ppf.writes.size() == 2, "PPF adapter changed raw writes");
    SectorBuilder rawWrites, published;
    std::vector<unsigned char> rawRun(2 * RawSectorSize);
    for (size_t i = 0; i < rawRun.size(); ++i) rawRun[i] = static_cast<unsigned char>(i);
    rawWrites.AddRaw(10 * RawSectorSize, rawRun);
    const auto rawPlan = rawWrites.Finish();
    Require(rawPlan.ForEachNativeBlock([&](uint64_t offset, std::span<const unsigned char> part) {
        Require(part.size() <= PayloadSize, "Raw publication accidentally requests cooked continuation");
        published.AddNativeBlock(offset, part);
        return true;
    }) && EncodePpf3(rawPlan, block) == EncodePpf3(published.Finish(), block),
        "Native publication changed raw headers, tails or cross-sector writes");
    size_t attempted = 0;
    Require(!rawPlan.ForEachNativeBlock([&](uint64_t, auto) { ++attempted; return false; }) && attempted == 1,
        "Native publication continued after a failed write");
    const auto backend = [&](const char *format, const std::vector<unsigned char> &bytes) {
        auto manifest = Manifest("binary", std::string(64, 'b'));
        manifest["patches"].push_back({{"format", format}, {"file", "binary.patch"}, {"sha256", Sha256Of(bytes)}});
        const auto inputs = Load({ParseJson(manifest)}, {"psx-disc", "mgs1-psx-integral-disc1",
            std::string(64, 'a'), std::string(64, 'b')}, [&](const auto &) { return bytes; });
        return BinaryWrites(inputs, 128 * RawSectorSize, block);
    };
    const auto encoded = EncodePpf3(builder.Finish(), block);
    Require(EncodePpf3(backend("ppf3", encoded), block) == encoded, "PSX backend changed a valid PPF");
    Reject([&] { backend("ips32", Ips(true, 0xFFFFFFFF, std::array<unsigned char, 2>{1, 2})); });
    Reject([&] { backend("ips", Ips(false, 128 * RawSectorSize - 1, data)); });
    auto resize = Ips(false, 32, data);
    resize.insert(resize.end(), 3, 0);
    Reject([&] { backend("ips", resize); });
    auto gi = encoded;
    gi[56] = 1;
    Require(!DecodePatch(PatchFormat::Ppf3, gi).rawImage, "PPF decoder lost the GI-image marker");
    Reject([&] { backend("ppf3", gi); });
    auto wrongBlock = encoded;
    wrongBlock[60] ^= 1;
    Reject([&] { backend("ppf3", wrongBlock); });
}

static std::string RejectMessage(const std::function<void()> &function)
{
    try { function(); }
    catch (const std::invalid_argument &error) { return error.what(); }
    throw std::runtime_error("Invalid package operation accepted");
}

static void TestMinimalManifest()
{
    const auto folder = std::filesystem::absolute(std::filesystem::path(L"package-fixtures") / L"My-Mod" / L"ketchup.json");
    const auto parse = [&](const Json &json) { return Parse(TextBytes(json.dump()), folder); };
    const auto ips = Ips(false, 32, std::array<unsigned char, 2>{1, 2});
    const Target gb {"gb-rom", "ghost-babel", std::string(64, 'a'), std::string(64, 'b')};
    const Json minimal {{"version", 1}, {"name", "My Mod"}, {"patches", {"translation.IPS"}}};
    const auto package = parse(minimal);
    Require(package.id == "my-mod" && package.enabled && package.backend.empty()
        && package.patches[0].sha256.empty(), "Minimal manifest defaults changed");
    Require(package.patches[0].format == PatchFormat::Ips, "Patch format was not inferred from its extension");
    const auto loaded = Load({package}, gb, [&](const auto &) { return ips; });
    const auto &resolved = loaded.packages[0];
    Require(resolved.backend == "gb-rom" && resolved.game == "ghost-babel"
        && resolved.sourceSha256 == gb.sourceSha256 && resolved.baselineSha256 == gb.baselineSha256,
        "Omitted target fields were not taken from the folder target");
    Require(Describe(resolved) == "My Mod", "Package display name changed");
    const auto psx = RejectMessage([&] { Load({package}, {"psx-disc", "mgs1-psx-integral-disc1",
        std::string(64, 'a'), std::string(64, 'c')}, [&](const auto &) { return ips; }); });
    Require(psx.find("baseline_sha256") != std::string::npos && psx.find(std::string(64, 'c')) != std::string::npos,
        "psx-disc packages without a baseline did not report the current baseline");
    auto files = minimal;
    files["patches"] = Json::array();
    files["files"] = Json::array({{{"path", "/MGS/A.BIN;1"}, {"expect_sha256", std::string(64, 'a')},
        {"target_sha256", std::string(64, 'b')}, {"patch", "a.bps"}}});
    Reject([&] { Load({parse(files)}, gb, [&](const auto &) { return ips; }); });
    auto unknown = minimal;
    unknown["patches"] = Json::array({{{"file", "a.ips"}, {"formatt", "ips"}}});
    const auto message = RejectMessage([&] { parse(unknown); });
    Require(message.find("ketchup.json") != std::string::npos && message.find("patches[0]") != std::string::npos
        && message.find("\"formatt\"") != std::string::npos, "Manifest errors do not name the file and field");
    unknown["patches"] = Json::array({"a.patch"});
    Reject([&] { parse(unknown); });
    auto pinned = minimal;
    pinned["patches"] = Json::array({{{"file", "translation.ips"}, {"sha256", std::string(64, '0')}}});
    Reject([&] { Load({parse(pinned)}, gb, [&](const auto &) { return ips; }); });
    Reject([&] { Parse(TextBytes(Json {{"version", 1}, {"patches", {"a.ips"}}}.dump()),
        std::filesystem::absolute(std::filesystem::path(L"package-fixtures") / L"My Mod" / L"ketchup.json")); });

    const std::array<Target, 2> shared {Target {"nes-rom", "wolf-jp"}, Target {"nes-rom", "wolf-us"}};
    auto forUs = minimal;
    forUs["target"] = {{"game", "wolf-us"}};
    const auto us = parse(forUs);
    Require(ForGame({us}, shared[0], shared).empty() && ForGame({us}, shared[1], shared).size() == 1,
        "A shared folder did not route a package to the game it names");
    const auto ambiguous = RejectMessage([&] { ForGame({package}, shared[1], shared); });
    Require(ambiguous.find("target.game") != std::string::npos && ambiguous.find("wolf-jp, wolf-us") != std::string::npos,
        "A shared folder accepted a package that does not name its game");
    Require(ForGame({package}, gb, {}).size() == 1, "An unshared folder filtered its packages");

    const auto root = std::filesystem::temp_directory_path() / (L"ketchup-folder-" + std::to_wstring(GetCurrentProcessId()));
    const auto mods = root / L"mods" / L"OpWolfFC";
    std::filesystem::create_directories(mods / L"my-mod");
    {
        const auto text = forUs.dump();
        std::ofstream(mods / L"my-mod" / L"ketchup.json", std::ios::binary).write(text.data(), text.size());
    }
    const auto discovered = Discover(mods);
    std::filesystem::create_directories(mods / L"Metal Gear DX");
    for (const auto & file : {mods / L"b.ips", mods / L"A.ips", mods / L"readme.txt", mods / L"Metal Gear DX" / L"dx.bps"}) {
        std::ofstream(file, std::ios::binary).write("x", 1);
    }
    Require(Discover(mods).size() == 1, "Patch files without a manifest were loaded where they are not supported");
    const auto loose = Discover(mods, true);
    std::filesystem::remove_all(root);
    const auto found = [&](std::string_view id) {
        return std::find_if(loose.begin(), loose.end(), [&](const auto & p) { return p.id == id; });
    };
    Require(loose.size() == 3 && found("metal-gear-dx") != loose.end() && found("loose-patches") != loose.end(),
        "Patch files without a manifest were not discovered");
    const auto & direct = *found("loose-patches");
    Require(direct.patches.size() == 2 && direct.patches[0].file.filename() == L"A.ips"
        && direct.patches[1].file.filename() == L"b.ips" && direct.patches[0].format == PatchFormat::Ips,
        "Loose patch files were not applied in file-name order");
    Require(Load({*found("metal-gear-dx")}, gb, [&](const auto &) { return ips; }).packages[0].backend == "gb-rom",
        "A folder of patch files did not take its target from the game folder");
    const auto sharedLoose = RejectMessage([&] { ForGame({direct}, shared[0], shared); });
    Require(sharedLoose.find("ketchup.json") != std::string::npos && sharedLoose.find("wolf-jp, wolf-us") != std::string::npos,
        "A shared folder accepted patch files that cannot say which game they are for");
    const auto wrong = RejectMessage([&] { Load(discovered, {"nes-rom", "wolf-jp", gb.sourceSha256, gb.baselineSha256}, [&](const auto &) { return ips; }); });
    Require(wrong.find("is for wolf-us, but this folder (OpWolfFC) is for wolf-jp") != std::string::npos,
        "Game mismatches do not name the mod folder");
}

static void TestScripts()
{
    const auto manifest = std::filesystem::absolute(std::filesystem::path(L"package-fixtures") / L"scripted" / L"ketchup.json");
    const auto parse = [&](const Json &json) { return Parse(TextBytes(json.dump()), manifest); };
    const Json scripted {{"version", 1}, {"id", "scripted"}, {"script_api", 1},
        {"scripts", Json::array({"main.nut", {{"file", "lib/Util.NUT"}, {"sha256", std::string(64, 'c')}}})}};
    const auto package = parse(scripted);
    Require(package.scripts.size() == 2 && package.scripts[0].file.filename() == L"main.nut"
        && package.scripts[0].sha256.empty() && package.scripts[1].sha256 == std::string(64, 'c')
        && !HasData(package), "Script entries were not parsed");
    const auto reject = [&](const auto &mutate) {
        auto json = scripted;
        mutate(json);
        Reject([&] { parse(json); });
    };
    reject([](auto &j) { j["scripts"] = Json::array(); });
    reject([](auto &j) { j["scripts"] = {"main.lua"}; });
    reject([](auto &j) { j["scripts"] = {"main.nut", "./main.nut"}; });
    reject([](auto &j) { j["scripts"] = {"..\\main.nut"}; });
    reject([](auto &j) { j["scripts"] = Json::array({{{"file", "main.nut"}, {"hash", "x"}}}); });
    reject([](auto &j) { j["script_api"] = 2; });
    reject([](auto &j) { j["script_api"] = 0; });
    reject([](auto &j) { j.erase("scripts"); j["patches"] = {"a.ips"}; });
    reject([](auto &j) { j["assets"] = "..\\assets"; });
    reject([](auto &j) { j["assets"] = true; });

    const auto root = std::filesystem::temp_directory_path() / (L"ketchup-scripts-" + std::to_wstring(GetCurrentProcessId()));
    const auto write = [&](const std::filesystem::path &folder, const Json &json) {
        std::filesystem::create_directories(folder);
        const auto text = json.dump();
        std::ofstream(folder / L"ketchup.json", std::ios::binary).write(text.data(), text.size());
    };
    auto data = scripted;
    data["id"] = "data";
    data["patches"] = {"a.ips"};
    data["requires"] = {"scripted"};
    write(root / L"game" / L"scripted", scripted);
    write(root / L"game" / L"data", data);
    auto disabled = scripted;
    disabled["id"] = "disabled";
    disabled["enabled"] = false;
    write(root / L"common" / L"disabled", disabled);
    const Json assets {{"version", 1}, {"id", "assets"}, {"assets", "files"}};
    write(root / L"game" / L"assets", assets);
    const auto found = Discover(root / L"game");
    const std::array<std::filesystem::path, 3> roots {root / L"game", root / L"missing", root / L"common"};
    const auto scripts = DiscoverScripts(roots);
    const auto assetPackages = DiscoverAssets(roots);
    std::filesystem::remove_all(root);
    Require(found.size() == 1 && found[0].id == "data" && found[0].dependencies.empty(),
        "A package with only scripts or assets was treated as changing game data");
    Require(assetPackages.size() == 1 && assetPackages[0].assets == (root / L"game" / L"assets" / L"files").lexically_normal()
        && !HasData(assetPackages[0]), "Asset packages were not discovered");
    Require(scripts.size() == 2 && scripts[0].id == "scripted" && scripts[1].id == "data"
        && scripts[0].directory.filename() == L"scripted", "Script packages were not discovered in dependency order");
}

static void TestSchema()
{
    auto valid = Manifest("one", std::string(64, 'b'));
    valid["resources"].push_back(Resource("preope", "1:e625.p", std::string(64, 'c'), "art.png", "png"));
    const auto reject = [&](const auto &mutate) {
        auto json = valid;
        mutate(json);
        Reject([&] { ParseJson(json); });
    };
    Require(ParseJson(valid).resources.size() == 1, "Valid manifest rejected");
    reject([](auto &j) { j["version"] = 1.0; });
    reject([](auto &j) { j["unknown"] = true; });
    reject([](auto &j) { j["native_trap_banks"] = Json::array(); });
    reject([](auto &j) { j["enabled"] = 1; });
    reject([](auto &j) { j["id"] = "Bad ID"; });
    reject([](auto &j) { j["target"]["source_sha256"] = "bad"; });
    reject([](auto &j) { j["requires"] = {"one"}; });
    reject([](auto &j) { j["requires"] = {"other", "other"}; });
    reject([](auto &j) { j["resources"] = Json::array(); });
    reject([](auto &j) { j["resources"][0]["file"] = "..\\outside.png"; });
    reject([](auto &j) { j["resources"][0]["file"] = "C:\\outside.png"; });
    reject([](auto &j) { j["patches"].push_back({{"format", "ups"}, {"file", "x"}, {"sha256", std::string(64, 'c')}}); });
    auto duplicate = valid.dump();
    duplicate.insert(1, "\"\\u0069d\":\"two\",");
    Reject([&] { Parse(TextBytes(duplicate), L"ketchup.json"); });
    auto first = ParseJson(valid), second = first;
    second.id = "two";
    second.dependencies = {"one"};
    Require(Select({second, first})[0].id == "one", "Dependency order was not respected");
    Reject([&] { Select({first, first}); });
    Reject([&] { Select({second}); });
    first.dependencies = {"two"};
    Reject([&] { Select({first, second}); });
    first.dependencies.clear();
    second.enabled = false;
    Require(Select({first, second}).size() == 1, "Disabled package remained selected");
    auto gb = Manifest("ghost-babel", std::string(64, 'b'));
    gb["target"]["backend"] = "gb-rom";
    gb["target"]["game"] = "ghost-babel";
    const auto ips = Ips(false, 32, std::array<unsigned char, 2>{1, 2});
    gb["patches"].push_back({{"format", "ips"}, {"file", "translation.ips"}, {"sha256", Sha256Of(ips)}});
    const auto generic = Load({ParseJson(gb)}, {"gb-rom", "ghost-babel", std::string(64, 'a'), std::string(64, 'b')},
        [&](const auto &) { return ips; });
    Require(generic.packages.size() == 1, "Shared manifest/input loading incorrectly depends on the PSX backend");
    gb["native_trap_banks"] = Json::array({{{"source", 6}, {"target", 134}}});
    Require(ParseJson(gb).nativeTrapBanks->size() == 1, "GB native trap-bank metadata rejected");
    TestMinimalManifest();
    TestScripts();
}

static void TestWriteBudget()
{
    auto bytes = TextBytes("PATCH");
    constexpr std::array<unsigned char, 6> record {0, 0, 0, 0, 1, 42};
    bytes.reserve(5 + PatchWriteLimit * record.size() + 9);
    for (size_t i = 0; i < PatchWriteLimit; ++i) bytes.insert(bytes.end(), record.begin(), record.end());
    const auto end = TextBytes("EOF");
    bytes.insert(bytes.end(), end.begin(), end.end());
    Require(DecodePatch(PatchFormat::Ips, bytes).writes.size() == PatchWriteLimit,
        "Exact decoded write budget rejected");
    auto manifest = Manifest("many", std::string(64, 'b'));
    manifest["patches"].push_back({{"format", "ips"}, {"file", "many.ips"}, {"sha256", Sha256Of(bytes)}});
    auto inputs = Load({ParseJson(manifest)}, {"psx-disc", "mgs1-psx-integral-disc1",
        std::string(64, 'a'), std::string(64, 'b')}, [&](const auto &) { return bytes; });
    BinaryWrites(inputs, 128 * RawSectorSize, {});
    const auto one = Ips(false, 32, std::array<unsigned char, 1>{42});
    auto other = Manifest("other", std::string(64, 'b'));
    other["patches"].push_back({{"format", "ips"}, {"file", "one.ips"}, {"sha256", Sha256Of(one)}});
    auto package = ParseJson(other);
    inputs.assets.emplace(package.patches.front().file, one);
    inputs.packages.push_back(std::move(package));
    Reject([&] { BinaryWrites(inputs, 128 * RawSectorSize, {}); });
    bytes.insert(bytes.end() - 3, record.begin(), record.end());
    Reject([&] { DecodePatch(PatchFormat::Ips, bytes); });
}

static KetchupSourceTests::Image ResourceImage()
{
    KetchupSourceTests::Image image;
    const auto pcx = KetchupTests::FourBit();
    std::vector<unsigned char> dar;
    KetchupTests::Append(dar, 0xE625, pcx);
    KetchupTests::Append(dar, 0xE62B, pcx);
    std::vector<unsigned char> stage(2 * PayloadSize);
    stage[0] = 1;
    KetchupSourceTests::Put(stage, 2, 2, 2);
    stage[6] = 'n'; stage[7] = 'd';
    KetchupSourceTests::Put(stage, 8, static_cast<uint32_t>(dar.size()));
    std::copy(dar.begin(), dar.end(), stage.begin() + PayloadSize);
    for (const auto start : {31u, 34u})
        for (uint32_t i = 0; i < 2; ++i)
            std::copy_n(stage.begin() + i * PayloadSize, PayloadSize, image.Data(start + i).begin());
    return image;
}

struct TemporaryCache
{
    std::filesystem::path path;
    TemporaryCache()
    {
        wchar_t directory[MAX_PATH], file[MAX_PATH];
        const auto size = GetTempPathW(MAX_PATH, directory);
        if (!size || size >= MAX_PATH || !GetTempFileNameW(directory, L"kch", 0, file))
            throw std::runtime_error("Cannot reserve temporary cache directory");
        path = file;
        if (!DeleteFileW(file) || !CreateDirectoryW(file, nullptr))
            throw std::runtime_error("Cannot create temporary cache directory");
    }
    ~TemporaryCache()
    {
        std::error_code error;
        for (const auto &entry : std::filesystem::directory_iterator(path))
        {
            std::filesystem::remove(entry.path(), error);
            if (error) std::cerr << "Temporary cache file cleanup failed: " << error.message() << '\n';
        }
        std::filesystem::remove(path, error);
        if (error) std::cerr << "Temporary cache directory cleanup failed: " << error.message() << '\n';
    }
};

static void TestPersistentCache(const Inputs &inputs, uint32_t geometry, const RawSectorReader &read,
    std::span<const unsigned char> baseline, std::span<const unsigned char> block)
{
    TemporaryCache directory;
    const auto cleanup = [](DWORD error) { std::cerr << "Pending cache cleanup failed: " << error << '\n'; };
    const auto first = BuildOrLoad(inputs, geometry, read, baseline, block, directory.path, cleanup);
    const auto second = BuildOrLoad(inputs, geometry, read, baseline, block, directory.path, cleanup);
    Require(!first.hit && second.hit, "Persistent cache did not transition from miss to hit");
    Require(EncodeCache(first.prepared, inputs.key) == EncodeCache(second.prepared, inputs.key),
        "Persistent cache changed a prepared plan");
    const auto unproven = BuildOrLoad(inputs, geometry, read, baseline, block, directory.path, cleanup, false);
    Require(unproven.hit && !unproven.proof.SectorCount()
            && EncodeCache(unproven.prepared, inputs.key) == EncodeCache(first.prepared, inputs.key),
        "Unproven cache hit changed the plan or still built a read proof");
    for (const auto *build : {&first, &second})
    {
        SectorReadProof proof;
        Require(proof.Include(build->proof) == build->proof.SectorCount(),
            "Cold/warm package proof could not arm every published payload sector");
        for (uint32_t sector = 0; sector < geometry; ++sector)
        {
            auto returned = read(sector);
            build->prepared.plan.Apply(sector, returned);
            Require(proof.Observe(sector, returned) != ReadProofEvent::Mismatch,
                "Cold/warm package read proof rejected published bytes");
        }
        Require(proof.MatchedCount() == proof.ExpectedCount(),
            "Cold/warm package read proof did not complete");
    }
    const auto path = directory.path / (inputs.key + ".ktplan");
    auto missingStage = first.prepared;
    if (!missingStage.stages.empty()) missingStage.stages.erase(missingStage.stages.begin());
    else missingStage.files.erase(missingStage.files.begin());
    const auto missing = EncodeCache(missingStage, inputs.key);
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char *>(missing.data()), static_cast<std::streamsize>(missing.size()));
        Require(static_cast<bool>(output), "Cannot write cache stage-table fixture");
    }
    Reject([&] { BuildOrLoad(inputs, geometry, read, baseline, block, directory.path, cleanup); });
    Require(ReadBytes(path) == missing, "Invalid cache stage table was silently replaced");
    std::filesystem::remove(path);
    BuildOrLoad(inputs, geometry, read, baseline, block, directory.path, cleanup);
    auto corrupt = ReadBytes(path);
    corrupt.back() ^= 1;
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char *>(corrupt.data()), static_cast<std::streamsize>(corrupt.size()));
        Require(static_cast<bool>(output), "Cannot write cache corruption fixture");
    }
    Reject([&] { BuildOrLoad(inputs, geometry, read, baseline, block, directory.path, cleanup); });
    Reject([&] { BuildOrLoad(inputs, geometry, read, baseline, block, directory.path, cleanup, false); });
    Require(ReadBytes(path) == corrupt, "Corrupt cache was silently replaced");
    std::filesystem::remove(path);
    const std::filesystem::path pending(path.wstring() + L".pending");
    const auto sentinel = TextBytes("preserve pending");
    {
        std::ofstream output(pending, std::ios::binary);
        output.write(reinterpret_cast<const char *>(sentinel.data()), static_cast<std::streamsize>(sentinel.size()));
        Require(static_cast<bool>(output), "Cannot write existing pending fixture");
    }
    Reject([&] { BuildOrLoad(inputs, geometry, read, baseline, block, directory.path, cleanup); });
    Require(!std::filesystem::exists(path) && ReadBytes(pending) == sentinel,
        "Failed cache publication replaced pending data or published a partial plan");
}

static void TestCombinedBuild()
{
    const auto image = ResourceImage();
    const auto before = *image.sectors;
    const auto baseline = EncodePpf3(SectorBuilder().Finish(), image.Block());
    const auto baselineHash = Sha256Of(baseline), sourceHash = std::string(64, 'a');
    const Target target {"psx-disc", "mgs1-psx-integral-disc1", sourceHash, baselineHash};
    const auto original = KetchupTests::FourBit();
    auto art = original, label = original;
    art[16] = 12; label[16] = 33;
    const auto png = PngCodec().Export(art);
    auto a = Manifest("art", baselineHash), b = Manifest("label", baselineHash);
    a["resources"].push_back(Resource("a", "0:e625.p", Sha256Of(original), "art.png", "png"));
    b["requires"] = {"art"};
    b["resources"].push_back(Resource("a", "0:e62b.p", Sha256Of(original), "label.pcx", "pcx"));
    b["resources"].push_back(Resource("b", "0:e625.p", Sha256Of(original), "art.png", "png"));
    const std::array<unsigned char, 3> bytes {1, 2, 3};
    const auto ips = Ips(true, 110 * static_cast<uint32_t>(RawSectorSize) + PayloadOffset, bytes);
    a["patches"].push_back({{"format", "ips32"}, {"file", "edit.ips"}, {"sha256", Sha256Of(ips)}});
    const auto pa = ParseJson(a), pb = ParseJson(b);
    const auto read = [&](const std::filesystem::path &path) {
        if (path.extension() == L".png") return png;
        if (path.extension() == L".ips") return ips;
        return label;
    };
    auto inputs = Load({pb, pa}, target, read);
    Require(inputs.key == Load({pa, pb}, target, read).key, "Discovery order changed cache identity");
    const auto prepared = Compile(inputs, 128, image.Reader(), baseline, image.Block());
    const auto proof = Verify(prepared, 128, image.Reader(), baseline, image.Block());
    Require(prepared.stages.size() == 2 && proof.ByteCount() == 4 * PayloadSize,
        "Combined build did not rebuild both stages");
    std::vector<Ppf3> output {Ppf3(EncodePpf3(prepared.plan, image.Block()))};
    const auto result = image.Source(output);
    const Resources::StageResources stageA(result.ReadStage("a")), stageB(result.ReadStage("b"));
    Require(stageA.Export({0, {0xE625, 'p'}}) == art && stageA.Export({0, {0xE62B, 'p'}}) == label
        && stageB.Export({0, {0xE625, 'p'}}) == art && stageB.Export({0, {0xE62B, 'p'}}) == original,
        "Independent packages clobbered another resource");
    auto raw = image.Reader()(110);
    prepared.plan.Apply(110, raw);
    Require(std::equal(bytes.begin(), bytes.end(), raw.begin() + PayloadOffset), "IPS32 package was not composed");
    const auto cache = EncodeCache(prepared, inputs.key);
    const auto decoded = DecodeCache(cache, inputs.key, 128 * RawSectorSize);
    Require(EncodeCache(decoded, inputs.key) == cache, "Prepared cache is not deterministic");
    Verify(decoded, 128, image.Reader(), baseline, image.Block());
    TestPersistentCache(inputs, 128, image.Reader(), baseline, image.Block());
    auto corrupt = cache; corrupt.back() ^= 1;
    Reject([&] { DecodeCache(corrupt, inputs.key, 128 * RawSectorSize); });
    Reject([&] { DecodeCache(cache, std::string(64, '0'), 128 * RawSectorSize); });
    for (const auto length : {size_t{0}, size_t{135}, cache.size() - 1})
        Reject([&] { DecodeCache(std::span(cache).first(length), inputs.key, 128 * RawSectorSize); });
    size_t firstRecord = 144;
    for (const auto &[name, digest] : decoded.stages) firstRecord += 1 + name.size() + 64;
    firstRecord += 4;
    const auto rehash = [](auto &data) {
        const auto hash = Sha256Of(std::span(data).subspan(136));
        std::copy(hash.begin(), hash.end(), data.begin() + 72);
    };
    auto badRange = cache;
    std::fill_n(badRange.begin() + firstRecord, 8, uint8_t{0xFF});
    rehash(badRange);
    Reject([&] { DecodeCache(badRange, inputs.key, 128 * RawSectorSize); });
    badRange = cache;
    std::fill_n(badRange.begin() + firstRecord + 8, 4, uint8_t{0});
    rehash(badRange);
    Reject([&] { DecodeCache(badRange, inputs.key, 128 * RawSectorSize); });
    auto wrongStage = decoded;
    wrongStage.stages.begin()->second = std::string(64, '0');
    Reject([&] { Verify(wrongStage, 128, image.Reader(), baseline, image.Block()); });
    auto conflict = pb;
    conflict.resources.push_back(pa.resources.front());
    Reject([&] { Load({pa, conflict}, target, read); });
    auto missingBaseline = pa; missingBaseline.baselineSha256 = std::string(64, '0');
    Reject([&] { Load({missingBaseline}, target, read); });
    auto stalePatch = pa; stalePatch.patches[0].sha256 = std::string(64, '0');
    Reject([&] { Load({stalePatch}, target, read); });
    auto staleResource = inputs;
    staleResource.packages.back().resources.back().expectedSha256 = std::string(64, '0');
    Reject([&] { Compile(staleResource, 128, image.Reader(), baseline, image.Block()); });
    auto changedAsset = Load({pa, pb}, target, [&](const auto &path) {
        auto data = read(path);
        if (path.extension() == L".pcx") data[16] ^= 1;
        return data;
    });
    Require(changedAsset.key != inputs.key, "Edited asset failed to invalidate the cache");
    auto rawConflict = pb;
    rawConflict.resources.clear();
    rawConflict.patches = pa.patches;
    const auto different = Ips(true, 110 * static_cast<uint32_t>(RawSectorSize) + PayloadOffset,
        std::array<unsigned char, 3>{3, 2, 1});
    rawConflict.patches[0].file = std::filesystem::absolute(L"different.ips");
    rawConflict.patches[0].sha256 = Sha256Of(different);
    auto rawInputs = Load({pa, rawConflict}, target, [&](const auto &path) {
        return path == rawConflict.patches[0].file ? different : read(path);
    });
    Reject([&] { BinaryWrites(rawInputs, 128 * RawSectorSize, image.Block()); });
    rawConflict.patches = pa.patches;
    auto agreeing = Load({pa, rawConflict}, target, read);
    Require(BinaryWrites(agreeing, 128 * RawSectorSize, image.Block()).ByteCount() == 3,
        "Identical binary overlaps were not coalesced");
    Require(*image.sectors == before, "Package compilation changed its source");
}

static std::vector<unsigned char> FileBps(std::span<const unsigned char> source,
    std::span<const unsigned char> target)
{
    auto bytes = TextBytes("BPS1");
    const auto number = [&](uint64_t value) {
        for (;;)
        {
            const auto low = static_cast<unsigned char>(value & 127);
            value >>= 7;
            bytes.push_back(static_cast<unsigned char>(low | (value ? 0 : 128)));
            if (!value) break;
            --value;
        }
    };
    number(source.size()); number(target.size()); number(0);
    if (!target.empty())
    {
        number((target.size() - 1) * 4 + 1);
        bytes.insert(bytes.end(), target.begin(), target.end());
    }
    AppendNumber(bytes, Crc32(source), 4);
    AppendNumber(bytes, Crc32(target), 4);
    AppendNumber(bytes, Crc32(bytes), 4);
    return bytes;
}

static void TestBinaryComposition()
{
    auto image = ResourceImage();
    const auto darSize = Resources::Read(image.Data(31), 8);
    auto dar = image.Data(32);
    Resources::Put(dar, darSize, 0xCA68, 2);
    Resources::Put(dar, darSize + 2, 'r', 2);
    Resources::Put(dar, darSize + 4, 4);
    const std::vector<unsigned char> font {1, 2, 3, 4}, translated {5, 6, 7, 8};
    std::copy(font.begin(), font.end(), dar.begin() + darSize + 8);
    Resources::Put(image.Data(31), 8, darSize + 12);
    const auto pristine = *image.sectors;
    const auto baseline = EncodePpf3({}, image.Block());
    auto cn = Manifest("translation", Sha256Of(baseline)), snake = Manifest("snake", Sha256Of(baseline));
    cn["resources"].push_back(Resource("a", "0:ca68.r", Sha256Of(font), "font.bin", "raw"));
    auto texture = KetchupTests::FourBit();
    texture[16] ^= 1;
    Resources::Put(texture, 86, 16, 2);
    snake["resources"].push_back(Resource("a", "0:e625.p", Sha256Of(KetchupTests::FourBit()),
        "snake.pcx", "pcx-native"));
    const std::vector<unsigned char> fileBefore(PayloadSize);
    auto fileAfter = fileBefore; fileAfter[77] = 0xAB;
    const auto patch = FileBps(fileBefore, fileAfter);
    cn["files"] = Json::array({{{"path", "/OTHER.BIN;1"}, {"expect_sha256", Sha256Of(fileBefore)},
        {"target_sha256", Sha256Of(fileAfter)}, {"patch", {{"format", "bps"}, {"file", "other.bps"},
            {"sha256", Sha256Of(patch)}}}}});
    const auto translation = ParseJson(cn), model = ParseJson(snake);
    const Target target {"psx-disc", "mgs1-psx-integral-disc1", std::string(64, 'a'), Sha256Of(baseline)};
    const auto assets = [&](const std::filesystem::path &path) {
        if (path.extension() == L".bin") return translated;
        if (path.extension() == L".bps") return patch;
        return texture;
    };
    const auto inputs = Load({translation, model}, target, assets);
    const auto prepared = Compile(inputs, 128, image.Reader(), baseline, image.Block());
    Require(prepared.stages.size() == 1 && prepared.files.size() == 1,
        "Disjoint binary/image edits rebuilt a stage more than once or lost a file action");
    std::vector<Ppf3> patches {Ppf3(baseline), Ppf3(EncodePpf3(prepared.plan, image.Block()))};
    const auto result = image.Source(patches);
    const Resources::StageResources stage(result.ReadStage("a"));
    Require(stage.Export({0, {0xCA68, 'r'}}) == translated && stage.Export({0, {0xE625, 'p'}}) == texture,
        "Translation and native texture resource did not compose");
    Require(stage.Export({0, {0xE62B, 'p'}}) == KetchupTests::FourBit()
        && result.ReadStage("b") == image.Source().ReadStage("b"),
        "Combined binary/image edits changed unrelated resources or stages");
    Require(FileHash(result, result.File("/OTHER.BIN;1")) == Sha256Of(fileAfter),
        "Resource composition lost a disjoint ISO file edit");
    const auto reordered = Load({model, translation}, target, assets);
    Require(inputs.key == reordered.key
        && EncodeCache(prepared, inputs.key) == EncodeCache(
            Compile(reordered, 128, image.Reader(), baseline, image.Block()), reordered.key),
        "Binary/image composition depends on package order");
    TestPersistentCache(inputs, 128, image.Reader(), baseline, image.Block());
    for (const auto &selection : {std::vector<Package>{translation}, std::vector<Package>{model}})
    {
        const auto independent = Load(selection, target, assets);
        const auto separate = Compile(independent, 128, image.Reader(), baseline, image.Block());
        Require(separate.stages.size() == 1, "A composed mod cannot be enabled independently");
        Verify(separate, 128, image.Reader(), baseline, image.Block());
    }
    auto duplicate = translation; duplicate.id = "duplicate"; duplicate.files.clear();
    Reject([&] { Load({translation, duplicate}, target, assets); });
    auto stale = inputs; stale.packages.back().resources.front().expectedSha256 = std::string(64, '0');
    Reject([&] { Compile(stale, 128, image.Reader(), baseline, image.Block()); });
    Require(*image.sectors == pristine, "Binary composition mutated source sectors");
}

static void TestIsoFiles()
{
    KetchupSourceTests::Image image;
    image.Directory(20, {KetchupSourceTests::Record(21, 2048, "MGS", true),
        KetchupSourceTests::Record(60, 40 * 2048, "DUMMY3M.DAT;1", false),
        KetchupSourceTests::Record(110, 2048 + 19, "OTHER.BIN;1", false)});
    const auto pristine = *image.sectors;
    SectorBuilder baselineWrites;
    const std::array<unsigned char, 1> official {0x91};
    baselineWrites.AddRaw(110 * RawSectorSize + PayloadOffset + 17, official);
    const auto baseline = EncodePpf3(baselineWrites.Finish(), image.Block());
    std::vector<Ppf3> selected {Ppf3(baseline)};
    const auto source = image.Source(selected);
    const auto file = source.File("/OTHER.BIN;1");
    std::vector<unsigned char> before(file.size);
    source.ReadFile(file, 0, before);
    Require(before[17] == 0x91, "ISO file source omitted the effective baseline");
    auto after = before;
    after[2047] = 0x12; after[2048] = 0x34; after.back() = 0x56;
    const auto patch = FileBps(before, after);
    auto manifest = Manifest("files", Sha256Of(baseline));
    manifest["files"] = Json::array({{{"path", "/OTHER.BIN;1"}, {"expect_sha256", Sha256Of(before)},
        {"target_sha256", Sha256Of(after)}, {"patch", {{"format", "bps"}, {"file", "other.bps"},
            {"sha256", Sha256Of(patch)}}}, {"write_ranges", Json::array({
                {{"offset", 17}, {"size", 2}}, {{"offset", 2047}, {"size", 2}}})}}});
    const auto package = ParseJson(manifest);
    const Target target {"psx-disc", "mgs1-psx-integral-disc1", std::string(64, 'a'), Sha256Of(baseline)};
    const auto inputs = Load({package}, target, [&](const auto &) { return patch; });
    const auto prepared = Compile(inputs, 128, image.Reader(), baseline, image.Block());
    const auto payloadProof = Verify(prepared, 128, image.Reader(), baseline, image.Block());
    Require(prepared.files.size() == 1 && prepared.stages.empty()
        && payloadProof.ByteCount() == 5,
        "ISO file read-back proof omitted or widened the changed payload bytes");
    SectorReadProof readProof;
    Require(readProof.Include(payloadProof) == 2 && readProof.ExpectedCount() == 2,
        "Sparse ISO file read proof could not be armed for native publication");
    for (const auto sector : {110u, 111u})
    {
        auto actual = image.Reader()(sector);
        baselineWrites.Finish().Apply(sector, actual);
        prepared.plan.Apply(sector, actual);
        Require(readProof.Observe(sector, actual)
            == (sector == 110 ? ReadProofEvent::First : ReadProofEvent::Complete),
            "Sparse ISO file read proof rejected the native publication");
        const auto start = size_t{sector - 110} * PayloadSize;
        const auto count = (std::min)(PayloadSize, after.size() - start);
        Require(std::equal(after.begin() + start, after.begin() + start + count, actual.begin() + PayloadOffset),
            "ISO file writes were not split at cooked sector boundaries");
        const auto parity = Mode2Form1Parity(actual);
        Require(std::equal(parity.begin(), parity.end(), actual.begin() + PayloadOffset + PayloadSize),
            "ISO file output parity was not regenerated");
        Require(std::equal(actual.begin(), actual.begin() + PayloadOffset, image.Reader()(sector).begin()),
            "ISO file import changed a raw sector header");
        if (sector == 111)
            Require(std::all_of(actual.begin() + PayloadOffset + 19,
                actual.begin() + PayloadOffset + PayloadSize, [](auto byte) { return byte == 0; }),
                "ISO file import modified final-sector allocation slack");
    }
    TestPersistentCache(inputs, 128, image.Reader(), baseline, image.Block());
    auto stale = inputs;
    stale.packages[0].files[0].expectedSha256 = std::string(64, '0');
    Reject([&] { Compile(stale, 128, image.Reader(), baseline, image.Block()); });
    auto wrongResult = prepared;
    wrongResult.files.begin()->second = std::string(64, '0');
    Reject([&] { Verify(wrongResult, 128, image.Reader(), baseline, image.Block()); });
    auto resized = after; resized.push_back(1);
    const auto growth = FileBps(before, resized);
    auto resizedInputs = inputs;
    resizedInputs.assets[package.files[0].patch.file] = growth;
    Reject([&] { Compile(resizedInputs, 128, image.Reader(), baseline, image.Block()); });
    auto duplicate = package; duplicate.id = "duplicate";
    Reject([&] { Load({package, duplicate}, target, [&](const auto &) { return patch; }); });
    auto badAsset = package; badAsset.files[0].patch.sha256 = std::string(64, '0');
    Reject([&] { Load({badAsset}, target, [&](const auto &) { return patch; }); });
    auto bad = manifest;
    bad["files"][0]["path"] = "/MGS/../OTHER.BIN;1";
    Reject([&] { ParseJson(bad); });
    bad = manifest; bad["target"]["backend"] = "gb-rom";
    Reject([&] { ParseJson(bad); });
    bad = manifest; bad["files"][0]["patch"]["format"] = "ips32";
    Reject([&] { ParseJson(bad); });
    bad = manifest; bad["files"][0]["write_ranges"][1]["offset"] = 18;
    Reject([&] { ParseJson(bad); });
    bad = manifest; bad["files"][0]["write_ranges"][0]["size"] = 0;
    Reject([&] { ParseJson(bad); });
    auto outside = inputs;
    outside.packages[0].files[0].writeRanges = {{file.size, 1}};
    Reject([&] { Compile(outside, 128, image.Reader(), baseline, image.Block()); });
    for (const auto &path : {"/MISSING.BIN;1", "/MGS", "/DUMMY3M.DAT;1"})
        Reject([&] { source.File(path); });
    std::array<unsigned char, 1> byte;
    Reject([&] { source.ReadFile(file, file.size, byte); });
    source.ReadFile(file, file.size, {});
    auto stagePackage = package;
    stagePackage.files[0].path = "/MGS/STAGE.DIR;1";
    auto resourcePackage = package;
    resourcePackage.id = "resource";
    resourcePackage.files.clear();
    resourcePackage.resources.push_back({"a", {0, {0xE625, 'p'}}, Sha256Of(before),
        package.files[0].patch.file, false});
    Reject([&] { Load({stagePackage, resourcePackage}, target, [&](const auto &) { return patch; }); });
    const auto stageFile = source.File("/MGS/STAGE.DIR;1");
    std::vector<unsigned char> stageBefore(stageFile.size);
    source.ReadFile(stageFile, 0, stageBefore);
    auto stageAfter = stageBefore; stageAfter.back() ^= 1;
    const auto stagePatch = FileBps(stageBefore, stageAfter);
    bad = manifest;
    bad["files"][0]["path"] = "/MGS/STAGE.DIR;1";
    bad["files"][0]["expect_sha256"] = Sha256Of(stageBefore);
    bad["files"][0]["target_sha256"] = Sha256Of(stageAfter);
    bad["files"][0]["patch"]["sha256"] = Sha256Of(stagePatch);
    bad["files"][0].erase("write_ranges");
    const auto stageInputs = Load({ParseJson(bad)}, target, [&](const auto &) { return stagePatch; });
    Verify(Compile(stageInputs, 128, image.Reader(), baseline, image.Block()),
        128, image.Reader(), baseline, image.Block());
    Require(*image.sectors == pristine, "ISO file import changed its immutable source");
    image.sectors->at(110)[18] |= 0x20;
    Reject([&] { Compile(inputs, 128, image.Reader(), baseline, image.Block()); });
    image.sectors->at(110)[18] &= ~0x20;
    image.Directory(20, {KetchupSourceTests::Record(21, 2048, "MGS", true),
        KetchupSourceTests::Record(60, 40 * 2048, "DUMMY3M.DAT;1", false),
        KetchupSourceTests::Record(110, 2048 + 19, "OTHER.BIN;1", false),
        KetchupSourceTests::Record(110, 2048, "ALIAS.BIN;1", false)});
    Reject([&] { image.Source().File("/OTHER.BIN;1"); });
}

static void TestModelRepacking()
{
    using Resources::Put;
    KetchupSourceTests::Image image;
    std::fill(image.Data(20).begin(), image.Data(20).end(), uint8_t{0});
    const auto root = KetchupSourceTests::Record(20, 2048, std::string(1, '\0'), true);
    image.Directory(20, {root, KetchupSourceTests::Record(20, 2048, std::string(1, '\1'), true),
        KetchupSourceTests::Record(21, 2048, "MGS", true),
        KetchupSourceTests::Record(60, 4 * 2048, "DUMMY3M.DAT;1", false),
        KetchupSourceTests::Record(110, 2048, "OTHER.BIN;1", false)});
    const auto model = KetchupTests::Kmd(), grown = KetchupTests::Kmd(200);
    auto pcx = KetchupTests::FourBit();
    Put(pcx, 82, 768, 2);
    Put(pcx, 84, 226, 2);
    Put(pcx, 86, 16, 2);
    auto texture = KetchupTests::Cover();
    texture[16] = 42;
    Put(texture, 78, 960, 2);
    Put(texture, 80, 500, 2);
    Put(texture, 82, 16, 2);
    Put(texture, 84, 226, 2);
    Put(texture, 86, 256, 2);
    Reject([&] { Resources::CheckPcxReplacement(pcx, texture); });
    std::vector<unsigned char> stage(3 * PayloadSize);
    stage[0] = 1;
    Put(stage, 2, 3, 2);
    constexpr std::array<unsigned char, 4> modes {'r', 'c', 'c', 'c'};
    constexpr std::array<unsigned char, 4> types {'d', 'k', 'p', 0xFF};
    const std::array<size_t, 4> sizes {8 + model.size(), 0, model.size(), model.size() + pcx.size()};
    for (size_t i = 0; i < modes.size(); ++i)
    {
        stage[6 + i * 8] = modes[i];
        stage[7 + i * 8] = types[i];
        Put(stage, 8 + i * 8, static_cast<uint32_t>(sizes[i]));
    }
    Put(stage, 12, 0x7696, 2);
    Put(stage, 20, 0xE625, 2);
    Put(stage, PayloadSize, 0x992D, 2);
    Put(stage, PayloadSize + 2, 'k', 2);
    Put(stage, PayloadSize + 4, static_cast<uint32_t>(model.size()));
    std::copy(model.begin(), model.end(), stage.begin() + PayloadSize + 8);
    std::copy(model.begin(), model.end(), stage.begin() + 2 * PayloadSize);
    std::copy(pcx.begin(), pcx.end(), stage.begin() + 2 * PayloadSize + model.size());
    for (const auto lba : {31u, 34u})
        for (uint32_t i = 0; i < 3; ++i)
            std::copy_n(stage.begin() + i * PayloadSize, PayloadSize, image.Data(lba + i).begin());
    const auto pristine = *image.sectors;
    const auto baseline = EncodePpf3({}, image.Block());
    std::string previousKey;
    for (const auto &profile : MGS1Discs)
    {
        const Target target {"psx-disc", profile.game, profile.hash, Sha256Of(baseline)};
        auto manifest = Manifest("snake", target.baselineSha256);
        manifest["target"]["game"] = profile.game;
        manifest["target"]["source_sha256"] = profile.hash;
        manifest["resources"].push_back(Resource("a", "0:992d.k", Sha256Of(model), "snake.k", "kmd"));
        manifest["resources"].push_back(Resource("b", "1:7696.k", Sha256Of(model), "snake.k", "kmd"));
        manifest["resources"].push_back(Resource("a", "2:e625.p", Sha256Of(pcx), "snake.pcx", "pcx-native"));
        const auto package = ParseJson(manifest);
        const auto read = [&](const std::filesystem::path &path) {
            return path.extension() == L".k" ? grown : texture;
        };
        const auto inputs = Load({package}, target, read);
        Require(inputs.key != previousKey, "Disc targets shared a prepared-cache identity");
        previousKey = inputs.key;
        const auto prepared = Compile(inputs, 128, image.Reader(), baseline, image.Block());
        Verify(prepared, 128, image.Reader(), baseline, image.Block());
        Require(prepared.stages.size() == 2 && prepared.plan.ByteCount() == 8 * PayloadSize + 8,
            "Model repacking did not grow both stages beyond the dummy arena");
        std::vector<Ppf3> patches {Ppf3(baseline), Ppf3(EncodePpf3(prepared.plan, image.Block()))};
        const auto result = image.Source(patches);
        const Resources::StageResources a(result.ReadStage("a")), b(result.ReadStage("b"));
        Require(a.Export({0, {0x992D, 'k'}}) == grown && a.Export({1, {0x7696, 'k'}}) == model
            && b.Export({0, {0x992D, 'k'}}) == model && b.Export({1, {0x7696, 'k'}}) == grown
            && a.Export({2, {0xE625, 'p'}}) == texture && b.Export({2, {0xE625, 'p'}}) == pcx,
            "Repacked resident/cache models or textures changed another resource");
        TestPersistentCache(inputs, 128, image.Reader(), baseline, image.Block());
        auto strict = manifest;
        strict["resources"].back()["format"] = "pcx";
        const auto strictInputs = Load({ParseJson(strict)}, target, read);
        Require(strictInputs.key != inputs.key, "Native PCX opt-in did not change the cache identity");
        Reject([&] { Compile(strictInputs, 128, image.Reader(), baseline, image.Block()); });
        auto wrong = target;
        wrong.game = "mgs1-unsupported";
        Reject([&] { Load({package}, wrong, read); });
        wrong = target;
        wrong.sourceSha256 = std::string(64, '0');
        Reject([&] { Load({package}, wrong, read); });
        wrong = target;
        wrong.baselineSha256 = std::string(64, '0');
        Reject([&] { Load({package}, wrong, read); });
        auto malformed = inputs;
        auto badModel = grown;
        Put(badModel, 92, 146);
        for (auto &[path, bytes] : malformed.assets)
            if (path.extension() == L".k") bytes = badModel;
        Reject([&] { Compile(malformed, 128, image.Reader(), baseline, image.Block()); });
        Require(*image.sectors == pristine, "Model package preparation mutated its source image");
    }
}

static void TestRealPackages(const std::filesystem::path &container, const std::filesystem::path &snapshot)
{
    constexpr auto sourceHash = "df9a0a66d54dd52434e4880a7ea376642f2ec43afd7049ba100514fb9dc94bea";
    auto image = std::make_shared<VerifiedRawImage>(container, sourceHash, 0, 305981);
    const auto baseline = ReadBytes(snapshot);
    std::vector<Ppf3> patches {Ppf3(baseline)};
    const RawSectorReader read = [image](uint32_t lba) { return image->Read(lba); };
    const StageSource source(image->SectorCount(), read, patches);
    const Resources::StageResources preope(source.ReadStage("preope")), s03b(source.ReadStage("s03b"));
    const auto cover = preope.Export({1, {0xE625, 'p'}});
    const auto right = preope.Export({1, {0xE62B, 'p'}});
    const auto four = s03b.Export({2, {0x177B, 'p'}});
    const auto grown = GrowthFixture::GrowCover(cover);
    PngCodec png;
    const auto coverPng = png.Export(grown);
    auto editedRight = right;
    editedRight[Resources::InspectPcx(right).dataEnd + 7] ^= 8;
    auto fourImage = Resources::DecodePcx(four);
    fourImage.palette[1] ^= 0x080000;
    fourImage.pixels[0] = 1;
    const auto editedFour = Resources::EncodePcx(four, fourImage);
    const auto fourPng = png.Export(editedFour);
    auto a = Manifest("cover", Sha256Of(baseline)), b = Manifest("labels", Sha256Of(baseline));
    a["target"]["source_sha256"] = b["target"]["source_sha256"] = sourceHash;
    a["resources"].push_back(Resource("preope", "1:e625.p", Sha256Of(cover), "cover.png", "png"));
    b["resources"].push_back(Resource("preope", "1:e62b.p", Sha256Of(right), "right.pcx", "pcx"));
    b["resources"].push_back(Resource("s03b", "2:177b.p", Sha256Of(four), "four.png", "png"));
    const auto asset = [&](const std::filesystem::path &path) {
        if (path.filename() == L"cover.png") return coverPng;
        if (path.filename() == L"four.png") return fourPng;
        return editedRight;
    };
    const auto inputs = Load({ParseJson(b), ParseJson(a)},
        {"psx-disc", "mgs1-psx-integral-disc1", sourceHash, Sha256Of(baseline)}, asset);
    const auto prepared = Compile(inputs, image->SectorCount(), read, baseline, source.BlockCheck());
    const auto proof = Verify(prepared, image->SectorCount(), read, baseline, source.BlockCheck());
    Require(prepared.stages.size() == 2 && proof.SectorCount() == 543
        && prepared.plan.ByteCount() == 543 * PayloadSize + 8,
        "Real independent packages changed combined allocation or footprint");
    const auto output = EncodePpf3(prepared.plan, source.BlockCheck());
    Require(Sha256Of(output) == "1d3ba9d9f8f898007b501445237fec1eb5505581d3513e22171a961c9f99f749",
        "Independent real packages did not reproduce the verified three-edit recipe");
    TestPersistentCache(inputs, image->SectorCount(), read, baseline, source.BlockCheck());
    std::cout << "Real independent packages reproduce the verified two-stage recipe exactly; "
        "543 destination payloads, exact footprint, cold/warm persistent cache verified\n";
}

int wmain(int argc, wchar_t **argv)
{
    try
    {
        TestFormats();
        TestWriteBudget();
        TestSchema();
        TestCombinedBuild();
        TestIsoFiles();
        TestBinaryComposition();
        TestModelRepacking();
        if (argc == 3) TestRealPackages(argv[1], argv[2]);
        else if (argc != 1) throw std::invalid_argument("Optional arguments: Integral container and frozen pre-G01 inventory");
        std::cout << "Ketchup package schemas, dependency order, IPS/IPS32/PPF adapters, combined edits and verified cache tests passed\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

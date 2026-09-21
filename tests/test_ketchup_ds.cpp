#include "ketchup_ds_host.h"
#include <xdelta3.h>
#include <cstring>
#include <iostream>
#ifdef _WIN64
#include "ketchup_ds_glyph.h"
#endif

using namespace Ketchup;
namespace DS = Ketchup::DS;
using DS::Bytes;
using Json = Packages::Json;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

// The title's mods folder, below mods\.
static std::filesystem::path Folder(const DS::Title &title)
{
    return std::string(title.id) + "DS";
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    catch (const Json::exception &) { return; }
    throw std::runtime_error("Invalid DS operation accepted");
}

struct TemporaryDirectory
{
    std::filesystem::path path;
    ~TemporaryDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
        if (error) std::cerr << "DS test cleanup failed: " << error.message() << '\n';
    }
};

static void Add(Bytes &to, std::span<const unsigned char> bytes) { to.insert(to.end(), bytes.begin(), bytes.end()); }
static void Little(Bytes &bytes, uint32_t value)
{
    for (size_t i = 0; i < 4; ++i) bytes.push_back(static_cast<unsigned char>(value >> (i * 8)));
}
static void Big(Bytes &bytes, uint32_t value, size_t width)
{
    for (size_t i = width; i; --i) bytes.push_back(static_cast<unsigned char>(value >> ((i - 1) * 8)));
}
static Bytes Number(uint32_t value, unsigned char tag = 8)
{
    Bytes bytes {tag};
    Little(bytes, value);
    return bytes;
}
static Bytes Array(const std::vector<uint32_t> &values)
{
    Bytes bytes {16};
    Little(bytes, static_cast<uint32_t>(values.size()));
    bytes.push_back(16);
    for (const auto value : values) Little(bytes, value);
    return bytes;
}
static Bytes Container(const std::vector<Bytes> &values, const std::vector<uint32_t> *keys = nullptr)
{
    Bytes payload, output {static_cast<unsigned char>(keys ? 33 : 32)};
    std::vector<uint32_t> offsets;
    for (const auto &value : values) { offsets.push_back(static_cast<uint32_t>(payload.size())); Add(payload, value); }
    if (keys) Add(output, Array(*keys));
    Add(output, Array(offsets));
    Add(output, payload);
    return output;
}
static Bytes Dict(std::initializer_list<std::pair<uint32_t, Bytes>> fields)
{
    std::map<uint32_t, Bytes> sorted(fields.begin(), fields.end());
    std::vector<uint32_t> keys;
    std::vector<Bytes> values;
    for (const auto &[key, value] : sorted) { keys.push_back(key); values.push_back(value); }
    return Container(values, &keys);
}

static DS::Bundle Fixture(const std::string &firstPath = "/test/a.bin", uint32_t firstBytes = 64,
    const std::string &secondPath = "/test/b.bin")
{
    std::vector<uint32_t> names(256), parents(256), terminals;
    const std::array<std::string, 4> keys {"bytes", "list", "offset", "path"};
    uint32_t block = 1;
    for (uint32_t id = 0; id < keys.size(); ++id)
    {
        uint32_t node = 0;
        for (size_t i = 0; i <= keys[id].size(); ++i)
        {
            if (!names[node])
            {
                names[node] = block++ * 256;
                names.resize(static_cast<size_t>(block) * 256);
                parents.resize(names.size());
            }
            const auto next = names[node] + (i == keys[id].size() ? 0 : static_cast<unsigned char>(keys[id][i]));
            parents[next] = node;
            if (i == keys[id].size()) { names[next] = id; terminals.push_back(next); }
            else node = next;
        }
    }
    DS::Bundle source {Bytes(static_cast<size_t>(firstBytes) + 64), Bytes(44)};
    for (size_t i = 0; i < source.data.size(); ++i) source.data[i] = static_cast<unsigned char>(i * 37);
    auto &index = source.index;
    DS::Write32(index, 0, 0x00425350);
    DS::Write32(index, 4, 3);
    DS::Write32(index, 8, 44);
    DS::Write32(index, 12, 44);
    Add(index, Array(names)); Add(index, Array(parents)); Add(index, Array(terminals));
    DS::Write32(index, 36, static_cast<uint32_t>(index.size()));
    Add(index, Dict({{1, Container({Dict({{0, Number(firstBytes)}, {2, Number(0)}, {3, Number(0, 24)}}),
        Dict({{0, Number(64)}, {2, Number(firstBytes)}, {3, Number(1, 24)}})})}}));
    DS::Write32(index, 16, static_cast<uint32_t>(index.size()));
    Add(index, Array({0, static_cast<uint32_t>(firstPath.size() + 1)}));
    DS::Write32(index, 20, static_cast<uint32_t>(index.size()));
    for (const std::string &path : {firstPath, secondPath})
    {
        index.insert(index.end(), path.begin(), path.end());
        index.push_back(0);
    }
    for (size_t at = 24; at <= 32; at += 4)
    {
        DS::Write32(index, at, static_cast<uint32_t>(index.size()));
        Add(index, Array({}));
    }
    DS::Write32(index, 40, DS::HeaderChecksum(index));
    return source;
}

static void BpsNumber(Bytes &bytes, uint64_t value)
{
    for (;;)
    {
        const auto low = static_cast<unsigned char>(value & 127);
        value >>= 7;
        bytes.push_back(static_cast<unsigned char>(low | (value ? 0 : 128)));
        if (!value) return;
        --value;
    }
}
static Bytes Bps(const Bytes &source, const Bytes &target)
{
    Bytes bytes {'B', 'P', 'S', '1'};
    BpsNumber(bytes, source.size()); BpsNumber(bytes, target.size()); BpsNumber(bytes, 0);
    Require(!target.empty(), "DS BPS fixture requires nonempty output");
    size_t prefix = 0;
    while (prefix < source.size() && prefix < target.size() && source[prefix] == target[prefix]) ++prefix;
    if (prefix) BpsNumber(bytes, (prefix - 1) << 2);
    if (prefix < target.size())
    {
        BpsNumber(bytes, ((target.size() - prefix - 1) << 2) | 1);
        Add(bytes, std::span(target).subspan(prefix));
    }
    Little(bytes, Crc32(source)); Little(bytes, Crc32(target)); Little(bytes, Crc32(bytes));
    return bytes;
}
static Bytes Xdelta(const Bytes &source, const Bytes &target)
{
    Bytes bytes(source.size() + target.size() + 65536);
    usize_t count = 0;
    Require(xd3_encode_memory(target.data(), static_cast<usize_t>(target.size()),
        source.data(), static_cast<usize_t>(source.size()), bytes.data(), &count,
        static_cast<usize_t>(bytes.size()), XD3_SEC_LZMA) == 0, "Could not encode DS test delta");
    bytes.resize(static_cast<size_t>(count));
    return bytes;
}
static Bytes Ips(unsigned char value, bool wide = false)
{
    Bytes bytes;
    const std::string magic = wide ? "IPS32" : "PATCH", end = wide ? "EEOF" : "EOF";
    bytes.insert(bytes.end(), magic.begin(), magic.end());
    if (wide) bytes.push_back(0);
    Add(bytes, std::array<unsigned char, 6>{0, 0, 3, 0, 1, value});
    bytes.insert(bytes.end(), end.begin(), end.end());
    return bytes;
}
static Bytes Ppf(unsigned char value)
{
    Bytes bytes(60);
    std::copy_n("PPF30", 5, bytes.begin());
    bytes[5] = 2;
    for (size_t i = 0; i < 8; ++i) bytes.push_back(i == 0 ? 5 : 0);
    bytes.push_back(1); bytes.push_back(value);
    return bytes;
}
static Json Manifest(const DS::Bundle &source, const std::string &id = "ds-proof", std::string_view game = "dawn-of-sorrow-ds")
{
    const auto identity = DS::Identity(source);
    return {{"version", 1}, {"id", id}, {"mod_version", "1.0"}, {"enabled", true},
        {"target", {{"backend", "ds-files"}, {"game", std::string(game)},
            {"source_sha256", identity}, {"baseline_sha256", identity}}},
        {"requires", Json::array()}, {"patches", Json::array()}, {"resources", Json::array()}};
}
static Packages::Package Parse(const Json &manifest, const std::filesystem::path &path)
{
    const auto text = manifest.dump();
    return Packages::Parse(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), path);
}
static Json Action(const std::string &format, const std::string &name, const Bytes &bytes)
{
    return {{"format", format}, {"file", name}, {"sha256", Sha256Of(bytes)}};
}
static Packages::Inputs Load(const DS::Bundle &source, const std::vector<Packages::Package> &packages,
    const std::map<std::filesystem::path, Bytes> &assets, std::string_view game = "dawn-of-sorrow-ds")
{
    const auto identity = DS::Identity(source);
    return Packages::Load(packages, {"ds-files", std::string(game), identity, identity},
        [&](const auto &path) { return assets.at(path); });
}

static Bytes ExpandedLatinFont(const Bytes &original)
{
    Require(original.size() == DS::Latin12OriginalBytes, "Unexpected original Latin12 font length");
    auto font = original;
    font.resize(DS::Latin12ExpandedBytes);
    for (size_t glyph = original.size() / DS::Latin12RecordBytes; glyph < 256; ++glyph)
    {
        const auto at = glyph * DS::Latin12RecordBytes;
        font[at + 1] = static_cast<unsigned char>(glyph);
        if (glyph == 255)
            for (size_t row = 0; row < 12; ++row)
            {
                const auto bits = (0x8000u >> row) | (0x8000u >> (11 - row));
                font[at + 2 + row * 2] = static_cast<unsigned char>(bits >> 8);
                font[at + 3 + row * 2] = static_cast<unsigned char>(bits);
            }
    }
    return font;
}

static void TestGrowth()
{
    const auto source = Fixture(std::string(DS::Latin12Path), static_cast<uint32_t>(DS::Latin12OriginalBytes));
    const Bytes original(source.data.begin(), source.data.begin() + DS::Latin12OriginalBytes);
    const auto font = ExpandedLatinFont(original), patch = Bps(original, font);
    const auto root = std::filesystem::absolute(L"ds-growth-fixture");
    auto manifest = Manifest(source, "latin12-growth-proof");
    manifest["resources"].push_back({{"path", DS::Latin12Path}, {"growth", "dra01-latin12-256"},
        {"patches", Json::array({Action("bps", "growth.bps", patch)})}});
    const auto package = Parse(manifest, root / L"ketchup.json");
    const std::map<std::filesystem::path, Bytes> assets {{root / L"growth.bps", patch}};
    const auto inputs = Load(source, {package}, assets);
    const auto built = DS::Compile(inputs, source);
    const DS::Index index(built.index, built.data.size());
    const auto &entry = index.Find(std::string(DS::Latin12Path));
    Require(entry.bytes == DS::Latin12ExpandedBytes && entry.offset == 6096
        && built.data.size() == entry.offset + font.size()
        && std::equal(font.begin(), font.end(), built.data.begin() + entry.offset), "Bounded Latin12 growth differs");
    for (const std::string format : {"xdelta", "ips", "ips32"})
    {
        Bytes resize;
        if (format == "xdelta") resize = Xdelta(original, font);
        else
        {
            const bool wide = format == "ips32";
            const std::string magic = wide ? "IPS32" : "PATCH", end = wide ? "EEOF" : "EOF";
            resize.insert(resize.end(), magic.begin(), magic.end());
            Big(resize, static_cast<uint32_t>(original.size()), wide ? 4 : 3);
            Big(resize, static_cast<uint32_t>(font.size() - original.size()), 2);
            Add(resize, std::span(font).subspan(original.size()));
            resize.insert(resize.end(), end.begin(), end.end());
            Big(resize, static_cast<uint32_t>(font.size()), wide ? 4 : 3);
        }
        auto resizeManifest = manifest;
        resizeManifest["resources"][0]["patches"] = Json::array({Action(format, "resize.patch", resize)});
        const auto resized = DS::Compile(Load(source, {Parse(resizeManifest, root / L"ketchup.json")},
            {{root / L"resize.patch", resize}}), source);
        Require(resized.data == built.data && resized.index == built.index, "Alternative growth format differs");
    }
    auto fixed = package; fixed.bundleResources[0].growth = Packages::BundleGrowth::Fixed;
    Reject([&] { DS::Compile(Load(source, {fixed}, assets), source); });
    auto fixedKey = inputs; fixedKey.packages[0].bundleResources[0].growth = Packages::BundleGrowth::Fixed;
    Require(DS::CacheKey(fixedKey) != DS::CacheKey(inputs), "Growth compiler namespace aliases fixed-size cache");
    auto invalid = manifest; invalid["resources"][0]["growth"] = "arbitrary";
    Reject([&] { Parse(invalid, root / L"ketchup.json"); });
    invalid["resources"][0]["growth"] = true;
    Reject([&] { Parse(invalid, root / L"ketchup.json"); });
    for (const auto &title : DS::Titles)
        if (title.game != DS::Titles[0].game)
        {
            auto other = package; other.game = title.game;
            Reject([&] { DS::Compile(Load(source, {other}, assets, title.game), source); });
        }
    auto wrongPath = package; wrongPath.bundleResources[0].path = "/test/b.bin";
    Reject([&] { DS::Compile(Load(source, {wrongPath}, assets), source); });
    Reject([&] { DS::ResourceLimit(Packages::BundleGrowth::DawnLatin12, DS::Latin12OriginalBytes - 1); });
    for (const size_t size : {size_t{0}, DS::Latin12OriginalBytes - 1, DS::Latin12OriginalBytes + 1,
        DS::Latin12ExpandedBytes - 1, DS::Latin12ExpandedBytes + 1})
    {
        auto bad = font; bad.resize(size);
        Reject([&] { DS::CheckResource(Packages::BundleGrowth::DawnLatin12, original, bad, true); });
    }
    Reject([&] { DS::CheckResource(Packages::BundleGrowth::DawnLatin12, original, original, true); });
    for (const auto size : {DS::Latin12OriginalBytes - 1, DS::Latin12OriginalBytes,
        DS::Latin12OriginalBytes + 1, DS::Latin12ExpandedBytes - 1, DS::Latin12ExpandedBytes + 1})
    {
        auto bad = font; bad.resize(size);
        const auto badPatch = Bps(original, bad);
        auto badManifest = manifest;
        badManifest["resources"][0]["patches"] = Json::array({Action("bps", "bad.bps", badPatch)});
        Reject([&] { DS::Compile(Load(source, {Parse(badManifest, root / L"ketchup.json")},
            {{root / L"bad.bps", badPatch}}), source); });
    }
    for (const auto at : {size_t{0}, size_t{1}, DS::Latin12OriginalBytes, DS::Latin12OriginalBytes + 1})
    {
        auto bad = font; bad[at] ^= 1;
        Reject([&] { DS::CheckResource(Packages::BundleGrowth::DawnLatin12, original, bad, true); });
        auto badOutput = built; badOutput.data[entry.offset + at] ^= 1;
        Reject([&] { DS::Verify(source, badOutput, inputs); });
    }
    auto changed = font; changed[DS::Latin12OriginalBytes + 2] = 0x80;
    const auto delta = Xdelta(font, changed), ips = Ips(0x77), wide = Ips(0x88, true), ppf = Ppf(0x99);
    auto chainManifest = manifest;
    auto &actions = chainManifest["resources"][0]["patches"];
    actions.push_back(Action("xdelta", "chain.xdelta", delta));
    actions.push_back(Action("ips", "chain.ips", ips));
    actions.push_back(Action("ips32", "chain.ips32", wide));
    actions.push_back(Action("ppf3", "chain.ppf", ppf));
    auto chainAssets = assets;
    chainAssets.emplace(root / L"chain.xdelta", delta); chainAssets.emplace(root / L"chain.ips", ips);
    chainAssets.emplace(root / L"chain.ips32", wide); chainAssets.emplace(root / L"chain.ppf", ppf);
    const auto chained = DS::Compile(Load(source, {Parse(chainManifest, root / L"ketchup.json")}, chainAssets), source);
    changed[3] = 0x88; changed[5] = 0x99;
    Require(std::equal(changed.begin(), changed.end(), chained.data.begin() + entry.offset), "Expanded font patch chain differs");
    const auto shrink = Xdelta(font, original);
    auto shrinkManifest = manifest;
    shrinkManifest["resources"][0]["patches"].push_back(Action("xdelta", "shrink.xdelta", shrink));
    auto shrinkAssets = assets; shrinkAssets.emplace(root / L"shrink.xdelta", shrink);
    Reject([&] { DS::Compile(Load(source, {Parse(shrinkManifest, root / L"ketchup.json")}, shrinkAssets), source); });
    auto entries = index.Entries(); entries[0].bytes = static_cast<uint32_t>(DS::Latin12OriginalBytes);
    auto badIndex = built; badIndex.index = index.Encode(entries);
    Reject([&] { DS::Verify(source, badIndex, inputs); });
    const auto temporary = std::filesystem::temp_directory_path() / (L"ketchup-ds-growth-" + std::to_wstring(GetCurrentProcessId()));
    Require(std::filesystem::create_directory(temporary), "Growth test cache already exists");
    const TemporaryDirectory directory {temporary};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD error) { ++cleanupErrors; std::cerr << "Growth test cleanup failed: " << error << '\n'; };
    const auto cold = DS::BuildOrLoad(inputs, source, temporary, cleanup), warm = DS::BuildOrLoad(inputs, source, temporary, cleanup);
    Require(!cold.hit && warm.hit && cold.output.data == warm.output.data && cold.output.index == warm.output.index && !cleanupErrors,
        "Growth coherent cache differs");
    auto corrupt = built; corrupt.data[entry.offset + DS::Latin12OriginalBytes + 1] ^= 1;
    const Json receipt {{"version", 1}, {"key", DS::CacheKey(inputs)}, {"source_sha256", DS::Identity(source)},
        {"bundle_sha256", Sha256Of(corrupt.data)}, {"index_sha256", Sha256Of(corrupt.index)}};
    const auto text = receipt.dump();
    Require(std::filesystem::remove(cold.directory / L"files.bin")
        && std::filesystem::remove(cold.directory / L"receipt.json"), "Cannot prepare malformed growth cache");
    WriteNewFile(cold.directory / L"files.bin", corrupt.data, cleanup);
    WriteNewFile(cold.directory / L"receipt.json", std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), cleanup);
    Reject([&] { DS::BuildOrLoad(inputs, source, temporary, cleanup); });
    Require(Packages::ReadBytes(cold.directory / L"files.bin") == corrupt.data, "Invalid growth cache was silently replaced");
}

static void TestIndex()
{
    const auto source = Fixture();
    const DS::Index index(source.index, source.data.size());
    Require(index.Entries().size() == 2 && index.Find("/test/a.bin").offset == 0
        && index.Find("/test/b.bin").offset == 64, "Synthetic DS index differs");
    auto entries = index.Entries();
    entries[0].offset = 128;
    const auto updated = index.Encode(entries);
    Require(DS::Index(updated, 192).Entries() == entries, "DS PSB rewrite did not round-trip");
    Reject([&] { DS::Index(updated, 191); });
    for (size_t count = 0; count < 44; ++count)
        Reject([&] { DS::Index(std::span(source.index).first(count), source.data.size()); });
    for (const size_t at : {size_t{0}, size_t{4}, size_t{6}, size_t{8}, size_t{40}, size_t{12}})
    {
        auto invalid = source.index;
        invalid[at] ^= 0xFF;
        Reject([&] { DS::Index(invalid, source.data.size()); });
    }
    auto invalid = updated;
    DS::Write32(invalid, 36, UINT32_MAX);
    DS::Write32(invalid, 40, DS::HeaderChecksum(invalid));
    Reject([&] { DS::Index(invalid, 192); });
    const auto rootKeys = DS::ReadArray(source.index, DS::Read(source.index, 36, 4) + 1);
    const auto rootValues = DS::ReadArray(source.index, rootKeys.end);
    const auto list = rootValues.end + rootValues.values[0];
    const auto elements = DS::ReadArray(source.index, list + 1);
    const auto itemKeys = DS::ReadArray(source.index, elements.end + elements.values[0] + 1);
    const auto itemValues = DS::ReadArray(source.index, itemKeys.end);
    for (const auto [field, value] : {std::pair<size_t, uint32_t>{0, UINT32_MAX}, {1, 129}, {2, 2}})
    {
        invalid = source.index;
        DS::Write32(invalid, itemValues.end + itemValues.values[field] + 1, value);
        Reject([&] { DS::Index(invalid, source.data.size()); });
    }
    invalid = source.index;
    DS::Write32(invalid, itemValues.end + itemValues.values[2] + 1, 1);
    Reject([&] { DS::Index(invalid, source.data.size()); });
    invalid = source.index;
    DS::Write32(invalid, list + 2, 65537);
    Reject([&] { DS::Index(invalid, source.data.size()); });
    invalid = source.index;
    DS::Write32(invalid, elements.end - elements.values.size() * 4, UINT32_MAX);
    Reject([&] { DS::Index(invalid, source.data.size()); });
    entries[1].path = entries[0].path;
    Reject([&] { index.Encode(entries); });
    Reject([&] { index.Find("/unknown"); });
    for (const auto path : {"", "/", "/test//x", "/../x", "/./x", "/test\\x", "/a:", "a/b", "/a/"})
        Require(!Packages::ValidResourcePath(path), "Unsafe logical DS resource path accepted");
}

static void TestCompiler()
{
    const auto source = Fixture();
    const auto root = std::filesystem::absolute(L"ds-fixtures");
    const Bytes original(source.data.begin(), source.data.begin() + 64);
    auto first = original; first[1] ^= 1;
    auto second = first; second[2] ^= 1;
    const auto bps = Bps(original, first), delta = Xdelta(first, second), ips = Ips(0x77), wide = Ips(0x88, true), ppf = Ppf(0x99);
    const std::map<std::filesystem::path, Bytes> assets {{root / L"a.bps", bps}, {root / L"b.xdelta", delta},
        {root / L"c.ips", ips}, {root / L"d.ips32", wide}, {root / L"e.ppf", ppf}};
    auto manifest = Manifest(source);
    manifest["resources"].push_back({{"path", "/test/a.bin"}, {"patches", Json::array({
        Action("bps", "a.bps", bps), Action("xdelta", "b.xdelta", delta), Action("ips", "c.ips", ips),
        Action("ips32", "d.ips32", wide), Action("ppf3", "e.ppf", ppf)})}});
    const auto package = Parse(manifest, root / L"ketchup.json");
    const auto inputs = Load(source, {package}, assets);
    const auto built = DS::Compile(inputs, source);
    second[3] = 0x88; second[5] = 0x99;
    const DS::Index index(built.index, built.data.size());
    Require(built.data.size() == 192 && index.Find("/test/a.bin").offset == 128
        && index.Find("/test/a.bin").bytes == 64 && index.Find("/test/b.bin").offset == 64
        && std::equal(second.begin(), second.end(), built.data.begin() + 128), "DS resource-local patch chain differs");
    std::set<std::string> titleKeys;
    for (const auto &title : DS::Titles)
    {
        auto otherManifest = manifest;
        otherManifest["target"]["game"] = title.game;
        const auto other = Parse(otherManifest, root / L"ketchup.json");
        const auto selected = Load(source, {other}, assets, title.game);
        const auto output = DS::Compile(selected, source);
        Require(output.data == built.data && output.index == built.index
            && titleKeys.insert(DS::CacheKey(selected)).second, "DS title compilation or cache isolation differs");
        if (title.game != package.game) Reject([&] { Load(source, {other}, assets); });
    }
    auto unsupported = inputs; unsupported.packages[0].game = "unsupported";
    Reject([&] { DS::Compile(unsupported, source); });
    auto disabled = package; disabled.enabled = false;
    Reject([&] { Load(source, {disabled}, assets); });
    auto conflict = package; conflict.id = "other";
    Reject([&] { Load(source, {package, conflict}, assets); });
    auto wrong = package; wrong.sourceSha256[0] ^= 1;
    Reject([&] { Load(source, {wrong}, assets); });
    wrong = package; wrong.bundleResources[0].path = "/unknown";
    Reject([&] { DS::Compile(Load(source, {wrong}, assets), source); });
    wrong = package; wrong.nativeTrapBanks.emplace();
    Reject([&] { DS::Compile(Load(source, {wrong}, assets), source); });
    auto corruptAssets = assets; corruptAssets.begin()->second[0] ^= 1;
    Reject([&] { Load(source, {package}, corruptAssets); });
    auto growth = original; growth.push_back(0);
    auto growthManifest = Manifest(source, "grow");
    const auto patch = Bps(original, growth);
    growthManifest["resources"].push_back({{"path", "/test/a.bin"},
        {"patches", Json::array({Action("bps", "growth.bps", patch)})}});
    Reject([&] { DS::Compile(Load(source, {Parse(growthManifest, root / L"ketchup.json")},
        {{root / L"growth.bps", patch}}), source); });
    auto invalid = manifest; invalid["patches"].push_back(Action("bps", "a.bps", bps));
    Reject([&] { Parse(invalid, root / L"ketchup.json"); });
    invalid = manifest; invalid["resources"].push_back(manifest["resources"][0]);
    Reject([&] { Parse(invalid, root / L"ketchup.json"); });
    invalid = manifest; invalid["resources"][0]["path"] = "/../outside";
    Reject([&] { Parse(invalid, root / L"ketchup.json"); });
    invalid = manifest; invalid["target"]["backend"] = "psx-disc";
    Reject([&] { Parse(invalid, root / L"ketchup.json"); });

    const auto path = std::filesystem::temp_directory_path() / (L"ketchup-ds-" + std::to_wstring(GetCurrentProcessId()));
    Require(std::filesystem::create_directory(path), "DS test cache directory already exists");
    const TemporaryDirectory directory {path};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD) { ++cleanupErrors; };
    const auto cold = DS::BuildOrLoad(inputs, source, path, cleanup), warm = DS::BuildOrLoad(inputs, source, path, cleanup);
    Require(!cold.hit && warm.hit && cold.output.data == built.data && warm.output.index == built.index && !cleanupErrors,
        "DS coherent cache cold/warm preparation differs");
    {
        DS::ReadLock locked(cold.directory / L"files.bin");
        Require(locked.Read(Packages::AssetLimit) == built.data, "Locked DS cache bytes differ");
        const auto writer = CreateFileW((cold.directory / L"files.bin").c_str(), GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (writer != INVALID_HANDLE_VALUE) CloseHandle(writer);
        Require(writer == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION,
            "Published DS cache can be modified while native loading may use it");
    }
    const auto nativePath = DS::NativePath(cold.directory / L"files.bin");
    const auto native = CreateFileA(nativePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    Require(native != INVALID_HANDLE_VALUE, "Native ANSI file API cannot open DS cache path");
    CloseHandle(native);
    Require(nativePath.find('\\') == std::string::npos, "DS cache path still requires byte-wise native separator normalization");
    try { DS::NativePath(cold.directory / L"missing"); throw std::logic_error("Missing native DS cache path accepted"); }
    catch (const std::system_error &error)
    {
        Require(error.code().value() == ERROR_FILE_NOT_FOUND, "Native DS path failure was not surfaced explicitly");
    }
    std::filesystem::remove(cold.directory / L"files_info.psb");
    try { DS::BuildOrLoad(inputs, source, path, cleanup); throw std::logic_error("Partial DS cache accepted"); }
    catch (const std::runtime_error &error)
    {
        Require(std::string_view(error.what()).find("Cannot open package input") != std::string_view::npos,
            "Partial DS cache was not rejected explicitly");
    }
    Require(!std::filesystem::exists(cold.directory / L"files_info.psb"), "Partial DS cache was silently rebuilt");
    WriteNewFile(cold.directory / L"files_info.psb", built.index, cleanup);
    std::filesystem::remove(cold.directory / L"files.bin");
    auto corrupt = built.data; corrupt.back() ^= 1;
    WriteNewFile(cold.directory / L"files.bin", corrupt, cleanup);
    Reject([&] { DS::BuildOrLoad(inputs, source, path, cleanup); });
    Require(Packages::ReadBytes(cold.directory / L"files.bin") == corrupt, "Corrupt DS cache was silently replaced");
    auto next = inputs; next.key[0] = next.key[0] == '0' ? '1' : '0';
    const auto pending = path / (DS::CacheKey(next) + ".pending");
    Require(std::filesystem::create_directory(pending), "Could not create competing DS cache writer");
    const Bytes sentinel {1, 2, 3};
    WriteNewFile(pending / L"writer", sentinel, cleanup);
    try { DS::BuildOrLoad(next, source, path, cleanup); throw std::logic_error("Competing DS writer accepted"); }
    catch (const std::runtime_error &error)
    {
        Require(std::string_view(error.what()).find("pending writer") != std::string_view::npos,
            "Competing DS cache writer did not reject explicitly");
    }
    Require(Packages::ReadBytes(pending / L"writer") == sentinel
        && !std::filesystem::exists(path / DS::CacheKey(next)) && !cleanupErrors,
        "Rejected DS cache transaction touched another writer or published a partial pair");
}

static void TestRouting()
{
    const std::array<const char *, 3> data {"data-dra01", "data-dra02", "data-dra03"};
    const std::array<const char *, 3> indexes {"index-dra01", "index-dra02", "index-dra03"};
    for (unsigned mask = 0; mask < 8; ++mask)
    {
        std::vector<DS::Route> routes;
        for (size_t i = 0; i < DS::Titles.size(); ++i)
            if (mask & (1u << i))
                routes.push_back({DS::Titles[i].dataRequest, DS::Titles[i].indexRequest, data[i], indexes[i]});
        for (size_t i = 0; i < DS::Titles.size(); ++i)
            for (const bool isIndex : {false, true})
                for (uint32_t operation = 0; operation < 10; ++operation)
                {
                    const auto request = isIndex ? DS::Titles[i].indexRequest : DS::Titles[i].dataRequest;
                    const std::array<uintptr_t, 6> arguments {reinterpret_cast<uintptr_t>(request.data()), 1, 2, 3, 4, 5};
                    const auto before = arguments;
                    const auto result = DS::Redirect(operation, arguments.data(), routes);
                    const bool expected = (mask & (1u << i)) && operation >= 4 && operation <= 7;
                    Require(result.has_value() == expected && arguments == before,
                        "DS host routing intercepted a disabled title/non-content operation or changed its caller's slots");
                    if (result)
                    {
                        Require(std::string_view(reinterpret_cast<const char *>((*result)[0])) == (isIndex ? indexes[i] : data[i]),
                            "DS native content request routed to another title or payload kind");
                        const size_t count = operation == 4 ? 5 : operation == 5 ? 4 : operation == 6 ? 3 : 6;
                        for (size_t slot = 1; slot < count; ++slot)
                            Require((*result)[slot] == arguments[slot], "DS host output/decompression/status slot changed");
                    }
                }
        for (const auto path : {"dra01/data/bindata.psb", "dra02/data/message.psb", "dra03/data/sound.sdat",
            "dra04/data/files.bin", "dra01/data/files.bin.extra", "backup.dat"})
        {
            const std::array<uintptr_t, 6> arguments {reinterpret_cast<uintptr_t>(path)};
            Require(!DS::Redirect(4, arguments.data(), routes), "Unrelated DS host resource was routed");
        }
        Require(!DS::Redirect(4, nullptr, routes), "Null host argument list routed");
        const std::array<uintptr_t, 6> null {};
        Require(!DS::Redirect(4, null.data(), routes), "Null host request path routed");
    }
}

static void TestLiteralText()
{
    Bytes table;
    Little(table, 2); Little(table, 12); Little(table, 20);
    Add(table, std::array<unsigned char, 14>{1, 0, 0x33, 0, 0x54, 0, 0xEA, 0, 1, 0, 0, 0, 0xEA, 0});
    Require(DS::MessageCharacter(table, 0, 0) == 14 && DS::MessageCharacter(table, 0, 1) == 16
        && DS::MessageCharacter(table, 1, 0) == 22, "Literal message prefix lookup differs");
    for (const auto [id, character] : {std::pair<uint32_t, uint32_t>{2, 0}, {0, 2}, {1, 1}, {0, 4096}})
        Reject([&] { DS::MessageCharacter(table, id, character); });
    auto invalid = table;
    DS::Write32(invalid, 4, 0);
    Reject([&] { DS::MessageCharacter(invalid, 0, 0); });
    invalid = table; invalid[14] = 0xE8;
    Reject([&] { DS::MessageCharacter(invalid, 0, 1); });
    for (uint32_t code = 0; code <= UINT16_MAX; ++code)
    {
        const auto word = static_cast<uint16_t>(code);
        Require(DS::LiteralCharacter(word, 0) == word, "Japanese character interpretation changed");
        const auto expected = code >= 0x100 && code <= 0x117 ? 232 + code - 0x100 : code;
        Require(DS::LiteralCharacter(word, 1) == expected, "Literal selector changed another code");
        if (code >= 0x100 && code <= 0x117)
            Require((code & 0xE0) != 0xE0 && (code & 0xF000) != 0xF000,
                "Literal selector collides with stock Latin/dialogue controls");
    }
    const auto source = Fixture(std::string(DS::Latin12Path), static_cast<uint32_t>(DS::Latin12OriginalBytes));
    const auto root = std::filesystem::absolute(L"ds-text-fixture");
    auto manifest = Manifest(source);
    manifest["resources"].push_back({{"path", DS::Latin12Path}, {"growth", "dra01-latin12-256"},
        {"patches", Json::array({Action("bps", "font.bps", Bytes{1})})}});
    manifest["ds_text"] = {{"contract", "dra01-latin12-literals-v1"}, {"source_sha256", DS::MessageSourceSha256},
        {"edits", Json::array({{{"string", 1138}, {"character", 0}, {"glyph", 255}}})}};
    const auto package = Parse(manifest, root / L"ketchup.json");
    Require(package.dsText && package.dsText->edits.size() == 1, "Literal contract did not parse");
    for (const auto field : {"contract", "source_sha256", "extra"})
    {
        auto bad = manifest; bad["ds_text"][field] = "unsupported";
        Reject([&] { Parse(bad, root / L"ketchup.json"); });
    }
    for (const auto [field, value] : {std::pair<const char *, int>{"string", -1}, {"string", 1054},
        {"character", 4096}, {"glyph", 231}, {"glyph", 256}})
    {
        auto bad = manifest; bad["ds_text"]["edits"][0][field] = value;
        Reject([&] { Parse(bad, root / L"ketchup.json"); });
    }
    auto bad = manifest; bad["target"]["game"] = DS::Titles[1].game;
    Reject([&] { Parse(bad, root / L"ketchup.json"); });
    bad = manifest; bad["ds_text"]["edits"].push_back(bad["ds_text"]["edits"][0]);
    Reject([&] { Parse(bad, root / L"ketchup.json"); });
    Packages::Inputs inputs {{package}, {}, std::string(64, '1')};
    Reject([&] { DS::CompileMessages(inputs, {}); });
    inputs.packages[0].bundleResources[0].growth = Packages::BundleGrowth::Fixed;
    Reject([&] { DS::Targets(inputs); });
    const std::array<DS::Route, 1> routes {{{DS::Titles[0].dataRequest, DS::Titles[0].indexRequest, "data", "index", "messages"}}};
    for (uint32_t operation = 4; operation <= 7; ++operation)
    {
        const std::array<uintptr_t, 6> arguments {reinterpret_cast<uintptr_t>(DS::MessageRequest.data()), 1, 2, 3, 4, 5};
        const auto routed = DS::Redirect(operation, arguments.data(), routes);
        Require(routed && std::string_view(reinterpret_cast<const char *>((*routed)[0])) == "messages",
            "Bounded message request was not routed");
        const size_t count = operation == 4 ? 5 : operation == 5 ? 4 : operation == 6 ? 3 : 6;
        for (size_t i = 1; i < count; ++i) Require((*routed)[i] == arguments[i], "Message routing changed native ownership arguments");
    }
}

struct RealCase
{
    size_t title;
    const char *resource;
    uint32_t originalOffset;
    size_t entryCount, bundleBytes, indexBytes;
    std::string_view bundleSha256, indexSha256, patchSha256;
    std::array<size_t, 4> getters;
};

static constexpr std::array<RealCase, 3> RealCases {{
    {0, "/sc/f_maf00.dat", 7223856, 1523, 12396080, 152637,
        "1e4fe5d3a6d0974adbf49279fabb9b8c507eb8b9718237a40cbdda9aba1e4397",
        "78447dee58e8591d6e6aad44cc8b3dc64c87b6ea1ee89455600aff85bac4a97a",
        "e920ca64568f1700ce1ac1be1291b88127ff24994077fd4d23c7dca8a3d21be9",
        {0x55B0, 0x4FE0, 0x4BF0, 0x4B10}},
    {1, "/sc/f_com00.dat", 8099280, 2968, 24474416, 301871,
        "727056e86afba3ed840d6c492519be144d8b061c1d832f78e7e1dd952c24fc2e",
        "362cafc8fbbe0ac083dd195fc7f3c6eacd7706fd6ef06537fca4887572a6a487",
        "4a67bab1e4371c84a0a055c842c90e6b7daa3c1e77a3f57d28a798e4036a5274",
        {0x5AF0, 0x5520, 0x5130, 0x5050}},
    {2, "/sc/f_com00.dat", 8633584, 2607, 20820672, 262731,
        "262ec6486ac96bd1d564057a66d3a4b2552694bd143d0f3f81e28bacef54c6f8",
        "24f05e2d26de8feb6c05070e2a6a7ee0fc54ae77457b30b983f6159dfe4341c6",
        "929bb267719b2ac5a34cfba2fa48049a5fb741798aae1ffea342441e75156458",
        {0x5580, 0x4FB0, 0x4BC0, 0x4AE0}}
}};

#ifdef _WIN64
static DS::DawnGlyph *activeNativeGlyph = nullptr;
static size_t nativeGlyphCalls = 0;
static int16_t __fastcall NativeLiteral(uint16_t code, int style, int32_t *pixels, int forced)
{
    ++nativeGlyphCalls;
    return activeNativeGlyph->DrawCharacter(code, style, pixels, forced);
}

class NativeIndex
{
    struct Release { void operator()(unsigned char *pointer) const { if (pointer) VirtualFree(pointer, 0, MEM_RELEASE); } };
    std::unique_ptr<unsigned char, Release> code;
    std::array<size_t, 4> getters;
public:
    NativeIndex(const std::filesystem::path &path, const DS::Title &title, std::array<size_t, 4> offsets)
        : getters(offsets)
    {
        const auto image = Packages::ReadBytes(path);
        Require(Sha256Of(image) == title.moduleSha256, "Uninspected native DS DLL");
        const auto nt = DS::Read(image, 60, 4), size = DS::Read(image, nt + 80, 4);
        Require(DS::Read(image, nt, 4) == IMAGE_NT_SIGNATURE && size < 32 * 1024 * 1024, "Invalid native DS image");
        code.reset(static_cast<unsigned char *>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)));
        Require(code != nullptr, "Could not map native DS PSB getters");
        const auto sections = DS::Read(image, nt + 6, 2), table = nt + 24 + DS::Read(image, nt + 20, 2);
        for (size_t i = 0; i < sections; ++i)
        {
            const auto at = table + i * 40;
            const auto to = DS::Read(image, at + 12, 4), count = DS::Read(image, at + 16, 4), from = DS::Read(image, at + 20, 4);
            Require(to <= size && count <= size - to && from <= image.size() && count <= image.size() - from, "Bad native DS section");
            std::copy_n(image.begin() + from, count, code.get() + to);
        }
        DWORD previous = 0;
        Require(VirtualProtect(code.get(), size, PAGE_EXECUTE_READ, &previous) != 0
            && FlushInstructionCache(GetCurrentProcess(), code.get(), size) != 0, "Cannot activate native DS PSB getters");
    }
    void Check(const Bytes &bytes, const DS::Index &expected) const
    {
        std::array<uintptr_t, 18> object {};
        object[6] = 3;
        object[8] = reinterpret_cast<uintptr_t>(bytes.data() + DS::Read(bytes, 12, 4));
        object[9] = reinterpret_cast<uintptr_t>(bytes.data() + DS::Read(bytes, 16, 4));
        object[10] = reinterpret_cast<uintptr_t>(bytes.data() + DS::Read(bytes, 20, 4));
        object[17] = reinterpret_cast<uintptr_t>(bytes.data() + DS::Read(bytes, 36, 4));
        using Value = std::array<uintptr_t, 2>;
        using Lookup = char (__fastcall *)(const Value *, const char *, Value *, uint64_t);
        using Element = Value *(__fastcall *)(const Value *, Value *, uint32_t);
        using Integer = uint32_t (__fastcall *)(const Value *);
        using String = const char *(__fastcall *)(const Value *);
        const auto lookup = reinterpret_cast<Lookup>(code.get() + getters[0]);
        const Value root {reinterpret_cast<uintptr_t>(object.data()), object[17]};
        Value list {};
        Require(lookup(&root, "list", &list, 0) != 0, "Native PSB getter rejected list");
        const auto count = DS::ReadArray(bytes, static_cast<size_t>(list[1] - reinterpret_cast<uintptr_t>(bytes.data())) + 1).values.size();
        Require(count == expected.Entries().size(), "Native PSB list count differs");
        for (uint32_t i = 0; i < count; ++i)
        {
            Value item {}, path {}, offset {}, length {};
            reinterpret_cast<Element>(code.get() + getters[1])(&list, &item, i);
            Require(lookup(&item, "path", &path, 0) && lookup(&item, "offset", &offset, 0)
                && lookup(&item, "bytes", &length, 0), "Native PSB getter rejected resource fields");
            const auto &entry = expected.Entries()[i];
            Require(std::string_view(reinterpret_cast<String>(code.get() + getters[2])(&path)) == entry.path
                && reinterpret_cast<Integer>(code.get() + getters[3])(&offset) == entry.offset
                && reinterpret_cast<Integer>(code.get() + getters[3])(&length) == entry.bytes, "Native PSB getters disagree with compiled DS index");
        }
    }
    void CheckMessages(const Bytes &bytes) const
    {
        std::array<uintptr_t, 18> object {};
        object[6] = 3;
        for (size_t slot = 8; slot <= 13; ++slot)
            object[slot] = reinterpret_cast<uintptr_t>(bytes.data() + DS::Read(bytes, 12 + (slot - 8) * 4, 4));
        object[17] = reinterpret_cast<uintptr_t>(bytes.data() + DS::Read(bytes, 36, 4));
        using Value = std::array<uintptr_t, 2>;
        using Lookup = char (__fastcall *)(const Value *, const char *, Value *, uint64_t);
        using Size = uint32_t (__fastcall *)(const Value *);
        const Value root {reinterpret_cast<uintptr_t>(object.data()), object[17]};
        for (const auto key : {"eu_en", "us_en"})
        {
            Value value {};
            Require(reinterpret_cast<Lookup>(code.get() + getters[0])(&root, key, &value, 0)
                && *reinterpret_cast<const unsigned char *>(value[1]) == 25
                && *reinterpret_cast<const unsigned char *>(value[1] + 1) == 2
                && reinterpret_cast<Size>(code.get() + 0x4D60)(&value) == DS::EnglishMessageBytes,
                "Native PSB getters disagree with the shared English message chunk");
        }
    }
    void CheckLatinFont(const Bytes &font, bool literals = false) const
    {
        Require(getters == RealCases[0].getters && font.size() == DS::Latin12ExpandedBytes, "Wrong native Latin12 contract");
        const auto write = [&](size_t at, const void *bytes, size_t count) {
            DWORD previous = 0, unused = 0;
            Require(VirtualProtect(code.get() + at, count, PAGE_READWRITE, &previous) != 0, "Cannot prepare native font globals");
            std::memcpy(code.get() + at, bytes, count);
            Require(VirtualProtect(code.get() + at, count, previous, &unused) != 0, "Cannot restore native font globals");
        };
        constexpr size_t end = 0x9AA000, begin = end - DS::Latin12ExpandedBytes;
        DWORD previous = 0;
        Require(VirtualProtect(code.get() + 0x9A8000, 0x2000, PAGE_READWRITE, &previous) != 0, "Cannot prepare native font bytes");
        std::copy(font.begin(), font.end(), code.get() + begin);
        Require(VirtualProtect(code.get() + 0x9A7000, 0x1000, PAGE_NOACCESS, &previous) != 0
            && VirtualProtect(code.get() + end, 0x1000, PAGE_NOACCESS, &previous) != 0, "Cannot guard native font pages");
        const uint64_t handle = 0x80000000000000ULL | (begin - 0x39BF20);
        const uint32_t latin = 1;
        const std::array<unsigned char, 2> colors {3, 1};
        write(0x2C26F8, &handle, sizeof(handle)); write(0x96EC8C, &latin, sizeof(latin));
        write(0x2C2646, colors.data(), colors.size());
        using Draw = int16_t (__fastcall *)(uint16_t, int, int32_t *, int);
        const auto draw = reinterpret_cast<Draw>(code.get() + 0x279F0);
        for (uint16_t glyph = 0; glyph < 256; ++glyph)
        {
            std::array<int32_t, 26> pixels {};
            pixels.front() = pixels.back() = 0x12345678;
            Require(draw(glyph, 0, pixels.data() + 1, 1) == 12, "Native Latin12 glyph width differs");
            Require(pixels.front() == 0x12345678 && pixels.back() == 0x12345678, "Native glyph overran destination");
            std::array<uint32_t, 24> expected;
            expected.fill(0x11111111);
            for (size_t row = 0; row < 12; ++row)
                for (size_t column = 0; column < 12; ++column)
                {
                    const auto byte = font[glyph * DS::Latin12RecordBytes + 2 + row * 2 + column / 8];
                    const auto color = (byte & (0x80 >> (column % 8))) ? 3u : 0u;
                    const auto shift = static_cast<unsigned>((column % 8) * 4);
                    auto &word = expected[row * 2 + column / 8];
                    word = (word & ~(15u << shift)) | (color << shift);
                }
            for (size_t i = 0; i < expected.size(); ++i)
                if (static_cast<uint32_t>(pixels[i + 1]) != expected[i])
                    throw std::runtime_error("Native Latin12 glyph " + std::to_string(glyph) + " word " + std::to_string(i)
                        + " is " + std::to_string(static_cast<uint32_t>(pixels[i + 1]))
                        + ", expected " + std::to_string(expected[i]));
        }
        std::cout << "Stock Dawn renderer verified all 256 Latin12 slots, including 24 added glyphs, with guard pages/canaries.\n";
        if (!literals) return;
        DS::DawnGlyph hook(code.get(), NativeLiteral);
        struct Active
        {
            explicit Active(DS::DawnGlyph &value) { activeNativeGlyph = &value; }
            ~Active() { activeNativeGlyph = nullptr; }
        } active(hook);
        Require(hook.reader.enable().has_value(), "Cannot enable the real literal-reader hook");
        for (const size_t page : {size_t{0x2C2000}, size_t{0x422000}, size_t{0x9A3000}, size_t{0x9A4000}})
            Require(VirtualProtect(code.get() + page, 0x1000, PAGE_READWRITE, &previous) != 0, "Cannot prepare native text tile buffers");
        constexpr size_t tile = 0x9A3000;
        const uint64_t tileHandle = 0x0F000000 | (tile - 0x394E40);
        write(0x2C2608, &tileHandle, sizeof(tileHandle));
        using Dispatch = int32_t (__fastcall *)(uint16_t, int16_t *, int, int);
        using Measure = int64_t (__fastcall *)(const uint16_t *, int, int);
        const auto dispatch = reinterpret_cast<Dispatch>(code.get() + 0x27DE0);
        const auto measure = reinterpret_cast<Measure>(code.get() + 0x28B30);
        const auto reset = [&] {
            std::fill_n(code.get() + tile, 8192, static_cast<unsigned char>(0xA5));
            const std::array<uint16_t, 8> position {0, 0, 0, 0, 127, 127, 0, 0};
            write(0x2C2632, position.data(), sizeof(position));
        };
        for (const int forced : {0, 1})
        for (uint16_t slot = 232; slot < 256; ++slot)
        {
            int16_t baselineWidth = 0, selectedWidth = 0;
            reset();
            Require(dispatch(slot, &baselineWidth, forced, 0x80) == -1, "Native literal baseline did not draw");
            const Bytes baseline(code.get() + tile, code.get() + tile + 8192);
            reset();
            const auto beforeCalls = nativeGlyphCalls;
            const auto token = static_cast<uint16_t>(0x100 + slot - 232);
            Require(dispatch(token, &selectedWidth, forced, 0) == -1 && selectedWidth >= 0 && selectedWidth <= 12
                && selectedWidth == baselineWidth && nativeGlyphCalls == beforeCalls + 1
                && std::equal(baseline.begin(), baseline.end(), code.get() + tile),
                "Ordinary stock dispatch did not select exactly one appended glyph with identical tile output");
            const std::array<uint16_t, 3> text {1, token, 0xEA};
            Require(measure(text.data(), 0, forced) == baselineWidth, "Stock text measurement disagrees with appended-glyph rendering");
        }
        for (const uint16_t control : {uint16_t{0xE8}, uint16_t{0xEA}, uint16_t{0xFF}})
        {
            int16_t width = -1;
            const auto beforeCalls = nativeGlyphCalls;
            Require(dispatch(control, &width, 1, 0) == control && width == 0 && nativeGlyphCalls == beforeCalls,
                "Literal extension changed a stock text control");
        }
        Require(hook.reader.disable().has_value(), "Cannot disable the native literal-reader hook");
        std::cout << "Stock dispatcher and width reader selected all 24 appended glyphs through ordinary-mode tokens, with identical native tile output; controls preserved.\n";
    }
};
#endif

static void TestReal(const std::filesystem::path &game, const std::filesystem::path &output, const RealCase &test)
{
    const auto &title = DS::Titles[test.title];
    const auto data = game / L"windata" / L"alldata" / title.directory / L"data";
    const DS::Bundle source {Packages::ReadBytes(data / L"files.bin"), Packages::ReadBytes(data / L"files_info.psb")};
    Require(DS::Identity(source) == title.sourceSha256, "Uninspected DS source pair");
    const DS::Index index(source.index, source.data.size());
    Require(index.Entries().size() == test.entryCount, "Real DS resource count differs");
    const auto &entry = index.Find(test.resource);
    const Bytes original(source.data.begin() + entry.offset, source.data.begin() + entry.offset + entry.bytes);
    const auto patch = Bps(original, original);
    const auto root = std::filesystem::absolute(L"ds-real-fixture") / title.directory;
    auto manifest = Manifest(source, "relocation-proof", title.game);
    manifest["resources"].push_back({{"path", entry.path}, {"patches", Json::array({Action("bps", "proof.bps", patch)})}});
    const auto package = Parse(manifest, root / L"ketchup.json");
    const auto inputs = Load(source, {package}, {{root / L"proof.bps", patch}}, title.game);
    const auto built = DS::Compile(inputs, source);
    const DS::Index rewritten(built.index, built.data.size());
    const auto &relocated = rewritten.Find(entry.path);
    Require(entry.offset == test.originalOffset && entry.bytes == 8192
        && relocated.offset == ((source.data.size() + 15) & ~size_t{15})
        && relocated.bytes == entry.bytes && built.data.size() == test.bundleBytes && built.index.size() == test.indexBytes
        && std::equal(source.data.begin(), source.data.end(), built.data.begin())
        && std::equal(original.begin(), original.end(), built.data.begin() + relocated.offset),
        "Real DS proof did not preserve and append its existing resource");
    Require(Sha256Of(built.data) == test.bundleSha256 && Sha256Of(built.index) == test.indexSha256
        && patch.size() == 24 && Sha256Of(patch) == test.patchSha256,
        "Real DS output differs from independent Node goldens");
    for (size_t i = 0; i < index.Entries().size(); ++i)
        if (index.Entries()[i].path != entry.path)
            Require(index.Entries()[i] == rewritten.Entries()[i], "Real DS proof changed an unrelated entry");
#ifdef _WIN64
    const NativeIndex native(game / (std::string(title.directory) + ".dll"), title, test.getters);
    native.Check(source.index, index);
    native.Check(built.index, rewritten);
    std::cout << "Native " << title.id << " PSB getters verified all " << test.entryCount << " original and compiled entries.\n";
#endif
    const auto temporary = std::filesystem::temp_directory_path() / (L"ketchup-ds-real-" + std::to_wstring(GetCurrentProcessId()));
    Require(std::filesystem::create_directory(temporary), "Real DS cache directory already exists");
    const TemporaryDirectory directory {temporary};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD error) { ++cleanupErrors; std::cerr << "Real DS cache cleanup failed: " << error << '\n'; };
    const auto cold = DS::BuildOrLoad(inputs, source, temporary, cleanup), warm = DS::BuildOrLoad(inputs, source, temporary, cleanup);
    Require(!cold.hit && warm.hit && cold.output.data == warm.output.data && cold.output.index == warm.output.index && !cleanupErrors,
        "Real DS coherent cache differs");
    const auto text = manifest.dump(2) + "\n";
    const auto serialized = Packages::Parse(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()),
        root / L"ketchup.json");
    const auto serializedInputs = Load(source, {serialized}, {{root / L"proof.bps", patch}}, title.game);
    if (test.title == 0)
        Require(DS::CacheKey(serializedInputs) == "38bcfa66eb7571ce9441d1207ff6a4ffe3539923032a9c88b196c5fa89cdb91c",
            "Existing installed DRA01 proof cache key changed");
    if (!output.empty())
    {
        const auto folder = output / Folder(title) / L"relocation-proof";
        std::filesystem::create_directories(folder);
        WriteNewFile(folder / L"ketchup.json", std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), cleanup);
        WriteNewFile(folder / L"proof.bps", patch, cleanup);
        const auto identity = DS::Identity(source);
        const auto exported = Packages::Load(Packages::Discover(output / Folder(title)),
            {"ds-files", std::string(title.game), identity, identity},
            [](const auto &path) { return Packages::ReadBytes(path); });
        const auto rebuilt = DS::Compile(exported, source);
        Require(rebuilt.data == built.data && rebuilt.index == built.index, "Exported DS package differs from verified proof");
    }
    std::cout << title.id << " source pair " << DS::Identity(source) << "\nresource " << entry.path << ", " << entry.bytes
        << " bytes, old offset " << entry.offset << ", appended offset " << relocated.offset
        << "\nbundle bytes " << built.data.size() << ", bundle SHA-256 " << Sha256Of(built.data)
        << "\nindex bytes " << built.index.size() << ", index SHA-256 " << Sha256Of(built.index)
        << "\nproof BPS bytes " << patch.size() << ", installed package cache key " << DS::CacheKey(serializedInputs) << '\n';
}

static void TestRealGrowth(const std::filesystem::path &game, const std::filesystem::path &output)
{
    const auto &title = DS::Titles[0];
    const auto data = game / L"windata" / L"alldata" / L"dra01" / L"data";
    const DS::Bundle source {Packages::ReadBytes(data / L"files.bin"), Packages::ReadBytes(data / L"files_info.psb")};
    Require(DS::Identity(source) == title.sourceSha256, "Uninspected Dawn growth source");
    const DS::Index index(source.index, source.data.size());
    const auto &entry = index.Find(std::string(DS::Latin12Path));
    const Bytes original(source.data.begin() + entry.offset, source.data.begin() + entry.offset + entry.bytes);
    Require(entry.offset == 3449536 && entry.bytes == DS::Latin12OriginalBytes
        && Sha256Of(original) == "f40db48fdc28635ea91a3cf3149a3304611a8ae69929ab87bae0b9851b0c9f68", "Wrong original Latin12 font");
    const auto font = ExpandedLatinFont(original), patch = Bps(original, font);
    const auto root = std::filesystem::absolute(L"ds-real-growth-fixture");
    auto manifest = Manifest(source, "latin12-growth-proof");
    manifest["resources"].push_back({{"path", DS::Latin12Path}, {"growth", "dra01-latin12-256"},
        {"patches", Json::array({Action("bps", "growth.bps", patch)})}});
    const auto package = Parse(manifest, root / L"ketchup.json");
    const auto inputs = Load(source, {package}, {{root / L"growth.bps", patch}});
    const auto built = DS::Compile(inputs, source);
    const DS::Index rewritten(built.index, built.data.size());
    const auto &relocated = rewritten.Find(entry.path);
    Require(relocated.offset == source.data.size() && relocated.bytes == DS::Latin12ExpandedBytes
        && built.data.size() == source.data.size() + font.size()
        && std::equal(font.begin(), font.end(), built.data.begin() + relocated.offset)
        && std::equal(source.data.begin(), source.data.end(), built.data.begin()), "Real font growth relocation differs");
    Require(built.data.size() == 12394544 && built.index.size() == 152637 && patch.size() == 650
        && Sha256Of(built.data) == "1f5a4dc0c8ef9cd5cd3e6ed44786df5269a947df153075cc232e086e27e63917"
        && Sha256Of(built.index) == "e13ce0f3c56528f7c15a195536ab9df4f9ef9a7f78ba2dff772da048f9fa64dd"
        && Sha256Of(font) == "d7db1c37d3bfd2c38483ca8411510acac9f7dc9466270db99f60711023b39ae3"
        && Sha256Of(patch) == "53e71e56dbd550a83bb8f6831537c7db4a4994d8f2d09289da48bd80e4b46e94",
        "Real font growth differs from independent Node goldens");
    const auto &ui = index.Find(RealCases[0].resource);
    const Bytes uiBytes(source.data.begin() + ui.offset, source.data.begin() + ui.offset + ui.bytes);
    const auto uiPatch = Bps(uiBytes, uiBytes);
    auto uiManifest = Manifest(source, "relocation-proof");
    uiManifest["resources"].push_back({{"path", ui.path}, {"patches", Json::array({Action("bps", "proof.bps", uiPatch)})}});
    const auto stackedInputs = Load(source, {package, Parse(uiManifest, root / L"ketchup.json")},
        {{root / L"growth.bps", patch}, {root / L"proof.bps", uiPatch}});
    const auto stacked = DS::Compile(stackedInputs, source);
    const DS::Index stackedIndex(stacked.index, stacked.data.size());
    Require(stacked.data.size() == 12402736 && stacked.index.size() == 152637
        && stackedIndex.Find(ui.path).offset == 12394544 && stackedIndex.Find(ui.path).bytes == ui.bytes
        && stackedIndex.Find(entry.path).bytes == font.size()
        && Sha256Of(stacked.data) == "ebf4b6c84dab3329aafe79865301b6fe159120a82454905b121b19912921a8b7"
        && Sha256Of(stacked.index) == "a053715b0390477ca71ee347cb5221fec06a861ef95d27ee063877fed3b88d78",
        "Growth plus existing relocation proof differs from independent goldens");
    for (size_t i = 0; i < index.Entries().size(); ++i)
        if (index.Entries()[i].path != entry.path)
            Require(index.Entries()[i] == rewritten.Entries()[i], "Font growth changed an unrelated entry");
#ifdef _WIN64
    const NativeIndex native(game / L"dra01.dll", title, RealCases[0].getters);
    native.Check(built.index, rewritten);
    native.Check(stacked.index, stackedIndex);
    native.CheckLatinFont(font);
#endif
    const auto temporary = std::filesystem::temp_directory_path() / (L"ketchup-ds-real-growth-" + std::to_wstring(GetCurrentProcessId()));
    Require(std::filesystem::create_directory(temporary), "Real growth cache already exists");
    const TemporaryDirectory directory {temporary};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD error) { ++cleanupErrors; std::cerr << "Growth cache cleanup failed: " << error << '\n'; };
    const auto cold = DS::BuildOrLoad(inputs, source, temporary, cleanup), warm = DS::BuildOrLoad(inputs, source, temporary, cleanup);
    Require(!cold.hit && warm.hit && cold.output.data == warm.output.data && cold.output.index == warm.output.index && !cleanupErrors,
        "Real growth cache differs");
    const auto text = manifest.dump(2) + "\n";
    if (!output.empty())
    {
        const auto folder = output / Folder(title) / L"latin12-growth-proof";
        std::filesystem::create_directories(folder);
        WriteNewFile(folder / L"ketchup.json", std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), cleanup);
        WriteNewFile(folder / L"growth.bps", patch, cleanup);
        const auto exported = Packages::Load(Packages::Discover(output / Folder(title)),
            {"ds-files", std::string(title.game), std::string(title.sourceSha256), std::string(title.sourceSha256)},
            [](const auto &path) { return Packages::ReadBytes(path); });
        const auto rebuilt = DS::Compile(exported, source);
        Require(rebuilt.data == built.data && rebuilt.index == built.index, "Exported growth proof differs");
        std::cout << "Exported growth cache key " << DS::CacheKey(exported) << '\n';
    }
    std::cout << "Dawn Latin12 " << original.size() << " -> " << font.size()
        << " bytes; bundle " << built.data.size() << " / " << Sha256Of(built.data)
        << "; index " << built.index.size() << " / " << Sha256Of(built.index)
        << "; BPS " << patch.size() << " / " << Sha256Of(patch) << '\n';
}

static void TestRealLiterals(const std::filesystem::path &game, const std::filesystem::path &output)
{
    const auto data = game / L"windata" / L"alldata" / L"dra01" / L"data";
    const DS::Bundle source {Packages::ReadBytes(data / L"files.bin"), Packages::ReadBytes(data / L"files_info.psb"),
        Packages::ReadBytes(data / L"message.psb")};
    Require(DS::Identity(source) == DS::Titles[0].sourceSha256 && Sha256Of(source.messages) == DS::MessageSourceSha256,
        "Uninspected Dawn literal sources");
    const DS::Index index(source.index, source.data.size());
    const auto &entry = index.Find(std::string(DS::Latin12Path));
    const Bytes original(source.data.begin() + entry.offset, source.data.begin() + entry.offset + entry.bytes);
    const auto font = ExpandedLatinFont(original), patch = Bps(original, font);
    const auto root = std::filesystem::absolute(L"ds-real-literal-fixture");
    auto manifest = Manifest(source, "latin12-visible-proof");
    manifest["resources"].push_back({{"path", DS::Latin12Path}, {"growth", "dra01-latin12-256"},
        {"patches", Json::array({Action("bps", "growth.bps", patch)})}});
    manifest["ds_text"] = {{"contract", "dra01-latin12-literals-v1"}, {"source_sha256", DS::MessageSourceSha256},
        {"edits", Json::array({{{"string", 1138}, {"character", 0}, {"glyph", 255}}})}};
    const auto inputs = Load(source, {Parse(manifest, root / L"ketchup.json")}, {{root / L"growth.bps", patch}});
    const auto built = DS::Compile(inputs, source);
    Require(built.messages.size() == source.messages.size() && built.data.size() == 12394544
        && Sha256Of(built.data) == "1f5a4dc0c8ef9cd5cd3e6ed44786df5269a947df153075cc232e086e27e63917"
        && Sha256Of(built.index) == "e13ce0f3c56528f7c15a195536ab9df4f9ef9a7f78ba2dff772da048f9fa64dd",
        "Visible proof changed its accepted font/bundle output");
    const auto &ui = index.Find(RealCases[0].resource);
    const Bytes uiBytes(source.data.begin() + ui.offset, source.data.begin() + ui.offset + ui.bytes);
    const auto uiPatch = Bps(uiBytes, uiBytes);
    auto uiManifest = Manifest(source, "relocation-proof");
    uiManifest["resources"].push_back({{"path", ui.path}, {"patches", Json::array({Action("bps", "ui.bps", uiPatch)})}});
    const auto stackedInputs = Load(source, {inputs.packages[0], Parse(uiManifest, root / L"ketchup.json")},
        {{root / L"growth.bps", patch}, {root / L"ui.bps", uiPatch}});
    const auto stacked = DS::Compile(stackedInputs, source);
    Require(stacked.messages == built.messages
        && Sha256Of(stacked.data) == "ebf4b6c84dab3329aafe79865301b6fe159120a82454905b121b19912921a8b7"
        && Sha256Of(stacked.index) == "a053715b0390477ca71ee347cb5221fec06a861ef95d27ee063877fed3b88d78",
        "Visible text plus the existing UI package changed unrelated outputs");
    size_t changes = 0;
    for (size_t at = 0; at < source.messages.size(); ++at)
        if (built.messages[at] != source.messages[at])
        {
            Require(at == 301630 || at == 301631, "Unrelated message byte changed");
            ++changes;
        }
    Require(changes == 2 && DS::Read(built.messages, 301630, 2) == 0x117,
        "Visible proof did not select slot 255 at the exact menu message word");
    Require(Sha256Of(built.messages) == "42ff67f96839a19e8d1e9ecb6c73fe8a70c9f71f307479957ef274a81c608a91",
        "Visible message output differs from the independent Node golden");
    for (const auto [at, count] : {std::pair<size_t, size_t>{80459, 159761}, {240220, 160875},
        {401095, 161149}, {562244, 171529}, {733773, 173539}})
    {
        const auto table = std::span(source.messages).subspan(at, count);
        for (uint32_t id = 0; id < DS::Read(table, 0, 4); ++id)
        {
            const auto start = DS::Read(table, 4 + size_t{id} * 4, 4);
            const auto end = id + 1 < DS::Read(table, 0, 4) ? DS::Read(table, 8 + size_t{id} * 4, 4) : table.size();
            for (size_t word = start + 2; word + 1 < end; word += 2)
            {
                const auto value = DS::Read(table, word, 2);
                Require(value < 0x100 || value > 0x117, "Literal tokens collide with pinned Latin text");
            }
        }
    }
#ifdef _WIN64
    const NativeIndex native(game / L"dra01.dll", DS::Titles[0], RealCases[0].getters);
    native.Check(built.index, DS::Index(built.index, built.data.size()));
    native.CheckMessages(source.messages);
    native.CheckMessages(built.messages);
    native.CheckLatinFont(font, true);
    auto distinct = font;
    for (size_t slot = 232; slot < 255; ++slot)
        distinct[slot * DS::Latin12RecordBytes + 2 + 2 * ((slot - 232) / 8)] = static_cast<unsigned char>(0x80 >> ((slot - 232) % 8));
    native.CheckLatinFont(distinct, true);
#endif
    const auto temporary = std::filesystem::temp_directory_path() / (L"ketchup-ds-real-literal-" + std::to_wstring(GetCurrentProcessId()));
    Require(std::filesystem::create_directory(temporary), "Literal cache test directory exists");
    const TemporaryDirectory directory {temporary};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD error) { ++cleanupErrors; std::cerr << "Literal cache cleanup failed: " << error << '\n'; };
    const auto cold = DS::BuildOrLoad(inputs, source, temporary, cleanup), warm = DS::BuildOrLoad(inputs, source, temporary, cleanup);
    Require(!cold.hit && warm.hit && cold.output.messages == built.messages && warm.output.messages == built.messages && !cleanupErrors,
        "Literal cache cold/warm output differs");
    const auto stackedCold = DS::BuildOrLoad(stackedInputs, source, temporary, cleanup);
    const auto stackedWarm = DS::BuildOrLoad(stackedInputs, source, temporary, cleanup);
    Require(!stackedCold.hit && stackedWarm.hit && stackedWarm.output.messages == built.messages
        && stackedCold.directory != cold.directory && stackedWarm.output.data == stacked.data, "Stacked literal cache differs");
    {
        DS::ReadLock locked(cold.directory / L"message.psb");
        Require(locked.Read(DS::IndexLimit) == built.messages, "Locked literal messages differ");
        const auto writer = CreateFileW((cold.directory / L"message.psb").c_str(), GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (writer != INVALID_HANDLE_VALUE) CloseHandle(writer);
        Require(writer == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION, "Published messages remain writable");
    }
    auto corrupt = built; corrupt.messages[301630] ^= 1;
    Reject([&] { DS::Verify(source, corrupt, inputs); });
    auto wrong = inputs; wrong.packages[0].dsText->sourceSha256[0] ^= 1;
    Reject([&] { DS::Compile(wrong, source); });
    wrong = inputs; wrong.packages[0].dsText->edits[0].character = 7;
    Reject([&] { DS::Compile(wrong, source); });
    auto invalidSource = source; invalidSource.messages[0] ^= 1;
    Reject([&] { DS::BuildOrLoad(inputs, invalidSource, temporary, cleanup); });
    auto receipt = Authoring::ParseManifestJson(Packages::ReadBytes(cold.directory / L"receipt.json"));
    receipt["message_sha256"] = Sha256Of(corrupt.messages);
    Require(DeleteFileW((cold.directory / L"message.psb").c_str()) && DeleteFileW((cold.directory / L"receipt.json").c_str()),
        "Could not prepare receipt-correct corrupt-message fixture");
    WriteNewFile(cold.directory / L"message.psb", corrupt.messages, cleanup);
    const auto receiptText = receipt.dump();
    WriteNewFile(cold.directory / L"receipt.json",
        std::span(reinterpret_cast<const unsigned char *>(receiptText.data()), receiptText.size()), cleanup);
    Reject([&] { DS::BuildOrLoad(inputs, source, temporary, cleanup); });
    if (!output.empty())
    {
        const auto folder = output / L"DRA01DS" / L"latin12-visible-proof";
        std::filesystem::create_directories(folder);
        const auto text = manifest.dump(2) + "\n";
        WriteNewFile(folder / L"ketchup.json", std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), cleanup);
        WriteNewFile(folder / L"growth.bps", patch, cleanup);
        const auto exported = Packages::Load(Packages::Discover(output / L"DRA01DS"),
            {"ds-files", std::string(DS::Titles[0].game), DS::Identity(source), DS::Identity(source)},
            [](const auto &path) { return Packages::ReadBytes(path); });
        const auto rebuilt = DS::Compile(exported, source);
        Require(rebuilt.data == built.data && rebuilt.index == built.index && rebuilt.messages == built.messages,
            "Rediscovered visible package differs from verified output");
        std::cout << "Visible package cache key " << DS::CacheKey(exported) << '\n';
    }
    std::cout << "Dawn visible text: two changed bytes, 0x0117 -> glyph 255; message SHA-256 " << Sha256Of(built.messages)
        << "; data-free patch " << patch.size() << " bytes.\n";
}

struct RejectionCase
{
    std::string name, stage, error;
    Json manifest;
    Bytes patch;
};

static Bytes ResourceBytes(const DS::Bundle &source, const std::string &path)
{
    const DS::Index index(source.index, source.data.size());
    const auto &entry = index.Find(path);
    return Bytes(source.data.begin() + entry.offset, source.data.begin() + entry.offset + entry.bytes);
}

static std::array<RejectionCase, 5> RejectionCases(const DS::Bundle &source)
{
    const auto original = ResourceBytes(source, std::string(DS::Latin12Path)), font = ExpandedLatinFont(original);
    auto manifest = Manifest(source, "rejection-proof");
    manifest["requires"].push_back("relocation-proof");
    manifest["resources"].push_back({{"path", DS::Latin12Path}, {"growth", "dra01-latin12-256"},
        {"patches", Json::array({Action("bps", "rejection.bps", Bps(original, font))})}});
    std::array<RejectionCase, 5> cases {{
        {"wrong-source", "load", "rejection-proof was made for a different version of dawn-of-sorrow-ds", manifest, Bps(original, font)},
        {"wrong-asset-sha", "load", "does not match its sha256", manifest, Bps(original, font)},
        {"invalid-growth-size", "compile", "Dawn Latin12 growth must produce exactly 256 complete bitmap records", manifest, {}},
        {"invalid-glyph-id", "compile", "Dawn Latin12 growth must preserve original glyph IDs and label added slots", manifest, {}},
        {"resource-conflict", "load", "DS resource target conflict: rejection-proof at " + std::string(RealCases[0].resource), manifest, {}}
    }};
    cases[0].manifest["target"]["source_sha256"] = std::string(64, '0');
    cases[1].manifest["resources"][0]["patches"][0]["sha256"] = std::string(64, '0');
    auto partial = font; partial.resize(font.size() - DS::Latin12RecordBytes);
    cases[2].patch = Bps(original, partial);
    auto wrongId = font; wrongId[DS::Latin12OriginalBytes + 1] ^= 1;
    cases[3].patch = Bps(original, wrongId);
    const auto ui = ResourceBytes(source, RealCases[0].resource);
    cases[4].patch = Bps(ui, ui);
    cases[4].manifest["resources"][0].erase("growth");
    cases[4].manifest["resources"][0]["path"] = RealCases[0].resource;
    for (size_t i = 2; i < cases.size(); ++i)
        cases[i].manifest["resources"][0]["patches"][0] = Action("bps", "rejection.bps", cases[i].patch);
    return cases;
}

template<class CleanupError>
static void WriteJson(const std::filesystem::path &path, const Json &json, CleanupError cleanup)
{
    const auto text = json.dump(2) + "\n";
    WriteNewFile(path, std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), cleanup);
}

template<class CleanupError>
static void WriteProof(const std::filesystem::path &folder, const Json &manifest,
    const std::string &name, const Bytes &patch, CleanupError cleanup)
{
    Require(std::filesystem::create_directories(folder), "DS fixture package directory already exists");
    WriteJson(folder / L"ketchup.json", manifest, cleanup);
    WriteNewFile(folder / name, patch, cleanup);
}

static std::map<std::filesystem::path, std::string> CacheSnapshot(const std::filesystem::path &root)
{
    std::map<std::filesystem::path, std::string> snapshot;
    for (const auto &entry : std::filesystem::recursive_directory_iterator(root))
        snapshot.emplace(entry.path().lexically_relative(root),
            entry.is_directory() ? "directory" : Sha256Of(Packages::ReadBytes(entry.path())));
    return snapshot;
}

static void TestRejections(const std::array<DS::Bundle, 3> &sources, const std::filesystem::path &output = {}, bool real = false)
{
    const auto temporary = std::filesystem::temp_directory_path() / (L"ketchup-ds-rejections-" + std::to_wstring(GetCurrentProcessId()));
    Require(std::filesystem::create_directory(temporary), "DS rejection test directory already exists");
    const TemporaryDirectory directory {temporary};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD error) { ++cleanupErrors; std::cerr << "Rejection test cleanup failed: " << error << '\n'; };
    const auto mods = temporary / L"mods", cache = temporary / L"cache";
    const auto prepare = [&](size_t i) {
        const auto &title = DS::Titles[i];
        const auto identity = DS::Identity(sources[i]);
        const auto inputs = Packages::Load(Packages::Discover(mods / Folder(title)),
            {"ds-files", std::string(title.game), identity, identity},
            [](const auto &path) { return Packages::ReadBytes(path); });
        return DS::BuildOrLoad(inputs, sources[i], cache / title.directory, cleanup);
    };
    std::vector<DS::CachedBundle> baseline;
    std::array<std::string, 3> dataPaths, indexPaths;
    for (size_t i = 0; i < sources.size(); ++i)
    {
        const auto &title = DS::Titles[i];
        if (real) Require(DS::Identity(sources[i]) == title.sourceSha256, "Uninspected DS rejection source");
        const auto ui = ResourceBytes(sources[i], RealCases[i].resource), patch = Bps(ui, ui);
        auto manifest = Manifest(sources[i], "relocation-proof", title.game);
        manifest["resources"].push_back({{"path", RealCases[i].resource},
            {"patches", Json::array({Action("bps", "proof.bps", patch)})}});
        WriteProof(mods / Folder(title) / L"relocation-proof", manifest, "proof.bps", patch, cleanup);
        baseline.push_back(prepare(i));
        const auto &built = baseline.back();
        Require(!built.hit, "DS rejection baseline was not cold");
        if (real)
            Require(Sha256Of(built.output.data) == RealCases[i].bundleSha256
                && Sha256Of(built.output.index) == RealCases[i].indexSha256, "DS rejection control differs from real goldens");
        dataPaths[i] = DS::NativePath(built.directory / L"files.bin");
        indexPaths[i] = DS::NativePath(built.directory / L"files_info.psb");
    }
    const auto original = ResourceBytes(sources[0], std::string(DS::Latin12Path)), font = ExpandedLatinFont(original);
    const auto growthPatch = Bps(original, font);
    auto growth = Manifest(sources[0], "latin12-growth-proof");
    growth["resources"].push_back({{"path", DS::Latin12Path}, {"growth", "dra01-latin12-256"},
        {"patches", Json::array({Action("bps", "growth.bps", growthPatch)})}});
    const auto growthFolder = mods / Folder(DS::Titles[0]) / L"latin12-growth-proof";
    WriteProof(growthFolder, growth, "growth.bps", growthPatch, cleanup);
    const auto grown = prepare(0);
    Require(!grown.hit && grown.directory != baseline[0].directory, "Growth control aliases the UI-only cache");
    if (real)
        Require(grown.directory.filename() == L"6f2fa7f53e9920beaa6653b322bbd70e0446622eb2537f5366eea56945431543"
            && Sha256Of(grown.output.data) == "ebf4b6c84dab3329aafe79865301b6fe159120a82454905b121b19912921a8b7"
            && Sha256Of(grown.output.index) == "a053715b0390477ca71ee347cb5221fec06a861ef95d27ee063877fed3b88d78",
            "Rejection growth control differs from accepted stack");
    const auto setEnabled = [&](const std::filesystem::path &folder, Json manifest, bool enabled) {
        manifest["enabled"] = enabled;
        Require(std::filesystem::remove(folder / L"ketchup.json"), "Cannot replace owned fixture manifest");
        WriteJson(folder / L"ketchup.json", manifest, cleanup);
    };
    setEnabled(growthFolder, growth, false);
    const auto before = CacheSnapshot(cache);
    const auto checkWarm = [&](size_t i) {
        const auto built = prepare(i);
        Require(built.hit && built.directory == baseline[i].directory && built.output.data == baseline[i].output.data
            && built.output.index == baseline[i].output.index, "Unaffected/disabled rejection control changed or missed its cache");
    };
    const auto cases = RejectionCases(sources[0]);
    Json matrix = Json::array();
    for (const auto &test : cases)
    {
        const auto exported = (output.empty() ? temporary / L"cases" : output) / test.name / Folder(DS::Titles[0])
            / L"rejection-proof";
        WriteProof(exported, test.manifest, "rejection.bps", test.patch, cleanup);
        const auto package = Packages::Parse(Packages::ReadBytes(exported / L"ketchup.json"), exported / L"ketchup.json");
        Require(package.enabled && package.id == "rejection-proof", "Exported rejection fixture identity differs");
        const auto installed = mods / Folder(DS::Titles[0]) / L"rejection-proof";
        const auto &action = package.bundleResources.at(0).patches.at(0);
        WriteProof(installed, Authoring::ParseManifestJson(Packages::ReadBytes(exported / L"ketchup.json")),
            "rejection.bps", Packages::ReadBytes(action.file), cleanup);
        for (unsigned attempt = 0; attempt < 2; ++attempt)
        {
            bool loaded = false, rejected = false;
            try
            {
                const auto selected = Packages::Discover(mods / Folder(DS::Titles[0]));
                Require(selected.size() == 2 && selected[0].id == "relocation-proof" && selected[1].id == "rejection-proof",
                    "Rejection fixture did not follow its valid UI dependency");
                const auto identity = DS::Identity(sources[0]);
                const auto inputs = Packages::Load(selected, {"ds-files", std::string(DS::Titles[0].game), identity, identity},
                    [](const auto &path) { return Packages::ReadBytes(path); });
                loaded = true;
                Require(!std::filesystem::exists(cache / DS::Titles[0].directory / DS::CacheKey(inputs)),
                    "Invalid selection aliases an existing warm generation");
                DS::BuildOrLoad(inputs, sources[0], cache / DS::Titles[0].directory, cleanup);
            }
            catch (const std::invalid_argument &error)
            {
                if (std::string_view(error.what()).find(test.error) == std::string_view::npos)
                    throw std::runtime_error(test.name + " rejected for the wrong reason: " + error.what());
                rejected = true;
            }
            Require(rejected && loaded == (test.stage == "compile"), "Rejection fixture succeeded or failed at the wrong stage");
            Require(CacheSnapshot(cache) == before, "Repeated rejection changed an existing cache or published a generation");
        }
        std::vector<DS::Route> routes;
        for (size_t i = 1; i < sources.size(); ++i)
        {
            checkWarm(i);
            routes.push_back({DS::Titles[i].dataRequest, DS::Titles[i].indexRequest, dataPaths[i].c_str(), indexPaths[i].c_str()});
        }
        for (size_t i = 0; i < sources.size(); ++i)
            for (const bool index : {false, true})
                for (uint32_t operation = 4; operation <= 7; ++operation)
                {
                    const auto request = index ? DS::Titles[i].indexRequest : DS::Titles[i].dataRequest;
                    const std::array<uintptr_t, 6> arguments {reinterpret_cast<uintptr_t>(request.data()), 1, 2, 3, 4, 5};
                    const auto redirected = DS::Redirect(operation, arguments.data(), routes);
                    Require(redirected.has_value() == (i != 0), "Rejected title retained a stale native route");
                    if (redirected)
                        Require(std::string_view(reinterpret_cast<const char *>((*redirected)[0])) == (index ? indexPaths[i] : dataPaths[i]),
                            "Unaffected title routes to the wrong cached payload");
                }
        Require(CacheSnapshot(cache) == before, "Rejected stack modified a valid cache or published a partial generation");
        setEnabled(installed, test.manifest, false);
        for (size_t i = 0; i < sources.size(); ++i) checkWarm(i);
        Require(CacheSnapshot(cache) == before, "Disabled fixture changed existing cache generations");
        std::filesystem::remove_all(installed);
        matrix.push_back({{"case", test.name}, {"package", test.name + "\\DRA01DS\\rejection-proof"},
            {"stage", test.stage}, {"expected_error", test.error}, {"patch_bytes", test.patch.size()},
            {"patch_sha256", Sha256Of(test.patch)}});
    }
    setEnabled(growthFolder, growth, true);
    const auto restored = prepare(0);
    Require(restored.hit && restored.directory == grown.directory && restored.output.data == grown.output.data
        && restored.output.index == grown.output.index && CacheSnapshot(cache) == before && !cleanupErrors,
        "Restored growth stack did not return to its unchanged warm generation");
    if (!output.empty())
        WriteJson(output / L"cases.json", Json{{"version", 1}, {"game", DS::Titles[0].game},
            {"requires_enabled", Json::array({"relocation-proof"})}, {"requires_disabled", Json::array({"latin12-growth-proof"})},
            {"cases", matrix}}, cleanup);
    std::cout << "DS rejection fixtures: five cases rejected twice at the exact reason/stage, unaffected warm titles, no stale routes or cache changes,"
        " disabled controls and restored growth passed" << (real ? " on pinned game sources.\n" : " on synthetic sources.\n");
}

int main(int argc, char **argv)
{
    try
    {
        TestIndex(); TestCompiler(); TestGrowth(); TestRouting(); TestLiteralText();
        TestRejections({Fixture(std::string(DS::Latin12Path), static_cast<uint32_t>(DS::Latin12OriginalBytes), RealCases[0].resource),
            Fixture(RealCases[1].resource), Fixture(RealCases[2].resource)});
        if (argc == 3 || argc == 4)
        {
            const std::string_view mode = argv[1];
            Require(mode == "--native" || mode == "--growth-native" || mode == "--rejection-native"
                || mode == "--literal-native", "Unknown DS verification mode");
            const auto output = argc == 4 ? std::filesystem::path(argv[3]) : std::filesystem::path{};
            if (!output.empty()) Require(std::filesystem::create_directories(output), "DS proof export directory already exists");
            if (mode == "--native")
                for (const auto &test : RealCases) TestReal(argv[2], output, test);
            else if (mode == "--growth-native") TestRealGrowth(argv[2], output);
            else if (mode == "--literal-native") TestRealLiterals(argv[2], output);
            else
            {
                std::array<DS::Bundle, 3> sources;
                for (size_t i = 0; i < sources.size(); ++i)
                {
                    const auto data = std::filesystem::path(argv[2]) / L"windata" / L"alldata" / DS::Titles[i].directory / L"data";
                    sources[i] = {Packages::ReadBytes(data / L"files.bin"), Packages::ReadBytes(data / L"files_info.psb")};
                }
                TestRejections(sources, output, true);
            }
        }
        else Require(argc == 1, "Usage: test_ketchup_ds [--native|--growth-native|--rejection-native|--literal-native GAME_DIRECTORY [PROOF_DIRECTORY]]");
        std::cout << "DS index, resource-local formats, relocation, coherent cache and host-routing checks passed.\n";
        return 0;
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}

#include "ketchup_rom.h"
#include "ketchup_gb_memory.h"
#include "ketchup_gb_traps.h"
#include <xdelta3.h>
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace Ketchup;
using Bytes = std::vector<unsigned char>;
using Json = Ketchup::Packages::Json;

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
    throw std::runtime_error("Invalid cartridge operation accepted");
}

static Bytes Rom(bool japanese = false)
{
    Bytes bytes(0x10000);
    for (size_t at = 0; at < bytes.size(); ++at) bytes[at] = static_cast<unsigned char>(at * 37);
    bytes[0x147] = 0x1B;
    bytes[0x148] = 1;
    bytes[0x14E] = japanese ? 0x5E : 0x99;
    bytes[0x14F] = japanese ? 0x56 : 0x74;
    return bytes;
}

static void Number(Bytes &bytes, uint64_t value)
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

static void Little(Bytes &bytes, uint32_t value)
{
    for (size_t at = 0; at < 4; ++at) bytes.push_back(static_cast<unsigned char>(value >> (at * 8)));
}

static Bytes Bps(const Bytes &source, const Bytes &target, bool mirrored = false)
{
    Require(!mirrored || target.size() == source.size() * 2, "Mirrored BPS fixture must double its source");
    Bytes bytes {'B', 'P', 'S', '1'};
    Number(bytes, source.size());
    Number(bytes, target.size());
    Number(bytes, 0);
    const auto prefix = (std::min)(source.size(), target.size());
    for (size_t at = 0; at < prefix;)
    {
        const auto start = at;
        const bool same = at < source.size() && source[at] == target[at];
        do { ++at; }
        while (at < prefix && (source[at] == target[at]) == same);
        Number(bytes, (uint64_t{at - start - 1} << 2) | (same ? 0 : 1));
        if (!same) bytes.insert(bytes.end(), target.begin() + start, target.begin() + at);
    }
    uint64_t relative = 0;
    for (size_t at = prefix; at < target.size();)
    {
        const auto start = at;
        const bool copy = mirrored && target[at] == source[at - prefix];
        do { ++at; }
        while (at < target.size() && (mirrored && target[at] == source[at - prefix]) == copy);
        Number(bytes, (uint64_t{at - start - 1} << 2) | (copy ? 2 : 1));
        if (copy)
        {
            const uint64_t from = start - prefix;
            Number(bytes, from >= relative ? (from - relative) << 1 : ((relative - from) << 1) | 1);
            relative = at - prefix;
        }
        else bytes.insert(bytes.end(), target.begin() + start, target.begin() + at);
    }
    Little(bytes, Crc32(source));
    Little(bytes, Crc32(target));
    Little(bytes, Crc32(bytes));
    return bytes;
}

static Bytes Xdelta(const Bytes &source, const Bytes &target)
{
    Bytes output(source.size() + target.size() + 65536);
    usize_t count = 0;
    const auto status = xd3_encode_memory(target.data(), static_cast<usize_t>(target.size()),
        source.data(), static_cast<usize_t>(source.size()), output.data(), &count,
        static_cast<usize_t>(output.size()), XD3_SEC_LZMA);
    Require(status == 0, "Could not encode test xdelta");
    output.resize(static_cast<size_t>(count));
    return output;
}

static Bytes Ips(uint32_t offset, std::span<const unsigned char> data, bool wide = false)
{
    const std::string magic = wide ? "IPS32" : "PATCH", end = wide ? "EEOF" : "EOF";
    Bytes bytes(magic.begin(), magic.end());
    for (size_t at = wide ? 4 : 3; at; --at)
        bytes.push_back(static_cast<unsigned char>(offset >> ((at - 1) * 8)));
    bytes.push_back(static_cast<unsigned char>(data.size() >> 8));
    bytes.push_back(static_cast<unsigned char>(data.size()));
    bytes.insert(bytes.end(), data.begin(), data.end());
    bytes.insert(bytes.end(), end.begin(), end.end());
    return bytes;
}

static Packages::Package Package(const std::string &id, const Cartridges::Identity &identity,
    const Bytes &baseline, std::initializer_list<std::pair<std::string, Bytes>> patches,
    std::map<std::filesystem::path, Bytes> &assets, const std::vector<std::string> &requiresIds = {},
    std::optional<Json> trapBanks = {})
{
    const auto root = std::filesystem::absolute(std::filesystem::path(L"cartridge-fixtures") / id);
    Json manifest {{"version", 1}, {"id", id}, {"mod_version", "1.0"}, {"enabled", true},
        {"target", {{"backend", "gb-rom"}, {"game", identity.game},
            {"source_sha256", identity.sourceSha256}, {"baseline_sha256", Sha256Of(baseline)}}},
        {"requires", requiresIds}, {"patches", Json::array()}, {"resources", Json::array()}};
    if (trapBanks) manifest["native_trap_banks"] = *trapBanks;
    for (const auto &[format, bytes] : patches)
    {
        const auto name = std::to_string(assets.size()) + "." + format;
        assets.emplace(root / name, bytes);
        manifest["patches"].push_back({{"format", format}, {"file", name}, {"sha256", Sha256Of(bytes)}});
    }
    const auto text = manifest.dump();
    return Packages::Parse(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()),
        root / L"ketchup.json");
}

static Packages::Inputs Inputs(std::vector<Packages::Package> packages, const Cartridges::Identity &identity,
    const Bytes &baseline, const std::map<std::filesystem::path, Bytes> &assets)
{
    return Packages::Load(std::move(packages), {"gb-rom", identity.game, identity.sourceSha256, Sha256Of(baseline)},
        [&](const auto &path) { return assets.at(path); });
}

static void TestIdentity()
{
    for (const bool japanese : {false, true})
    {
        const auto source = Rom(japanese);
        const auto identity = Cartridges::Identify(source);
        Require(identity.game == (japanese ? "ghost-babel-gb-jp" : "ghost-babel-gb-eu")
            && identity.game == (japanese ? "ghost-babel-gb-jp" : "ghost-babel-gb-eu")
            && identity.sourceSha256 == Sha256Of(source), "Original cartridge identity changed");
        identity.Check(source);
        auto changed = source;
        changed[0x14D] ^= 1;
        changed[0x14E] ^= 1;
        changed[0x14F] ^= 1;
        identity.Check(changed);
        Require(identity.sourceSha256 == Sha256Of(source), "Patched checksum replaced original identity");
        for (size_t at = Cartridges::HeaderStart; at < Cartridges::HeaderEnd; ++at)
        {
            auto invalid = source;
            invalid[at] ^= 1;
            Reject([&] { identity.Check(invalid); });
        }
        changed.push_back(0);
        Reject([&] { identity.Check(changed); });
        changed = source;
        changed[0x147] = 0;
        Reject([&] { Cartridges::Identify(changed); });
        changed = source;
        changed[0x14E] ^= 1;
        Reject([&] { Cartridges::Identify(changed); });
    }
    for (unsigned code = 0; code <= 8; ++code)
    {
        Bytes bytes(size_t{0x8000} << code);
        bytes[0x148] = static_cast<unsigned char>(code);
        Cartridges::ValidateImage(bytes);
        bytes.push_back(0);
        Reject([&] { Cartridges::ValidateImage(bytes); });
    }
    for (const auto code : {0x52, 0x53, 0x54})
    {
        Bytes bytes(static_cast<size_t>(code == 0x52 ? 72 : code == 0x53 ? 80 : 96) * 0x4000);
        bytes[0x148] = static_cast<unsigned char>(code);
        Cartridges::ValidateImage(bytes);
    }
    Reject([] { Cartridges::ValidateImage({}); });
}

static void TestCompilation()
{
    const auto original = Rom();
    const auto identity = Cartridges::Identify(original);
    auto baseline = original;
    baseline[0x2020] ^= 0x40;
    auto first = baseline;
    first[0x14E] ^= 1;
    first[0x4000] ^= 2;
    auto second = first;
    second[0x14F] ^= 3;
    second[0xFFFF] ^= 4;
    std::map<std::filesystem::path, Bytes> assets;
    const auto package = Package("mixed", identity, baseline,
        {{"bps", Bps(baseline, first)}, {"xdelta", Xdelta(first, second)}}, assets);
    const auto inputs = Inputs({package}, identity, baseline, assets);
    Require(Cartridges::Compile(inputs, baseline) == second, "Ordered source-aware cartridge actions failed");
    Require(original != baseline && baseline[0x2020] == second[0x2020], "Built-in baseline edit was lost");
    identity.Check(second);
    Require(Sha256Of(original) == identity.sourceSha256, "Original input was modified");

    auto grown = baseline;
    grown.push_back(0);
    auto shrunk = baseline;
    shrunk.pop_back();
    for (const auto &target : {grown, shrunk})
        for (const bool delta : {false, true})
        {
            assets.clear();
            const auto invalid = Package("resize", identity, baseline,
                {{delta ? "xdelta" : "bps", delta ? Xdelta(baseline, target) : Bps(baseline, target)}}, assets);
            Reject([&] { Cartridges::Compile(Inputs({invalid}, identity, baseline, assets), baseline); });
        }
    for (const bool wide : {false, true})
    {
        assets.clear();
        const auto patch = Ips(0xFFFF, std::array<unsigned char, 1>{0x42}, wide);
        const auto item = Package("flat", identity, baseline, {{wide ? "ips32" : "ips", patch}}, assets);
        const auto result = Cartridges::Compile(Inputs({item}, identity, baseline, assets), baseline);
        Require(result.back() == 0x42 && result.size() == baseline.size(), "Flat patch address changed");
        auto outside = item;
        const auto bytes = Ips(0x10000, std::array<unsigned char, 1>{1}, wide);
        outside.patches[0].sha256 = Sha256Of(bytes);
        assets[outside.patches[0].file] = bytes;
        Reject([&] { Cartridges::Compile(Inputs({outside}, identity, baseline, assets), baseline); });
    }

    assets.clear();
    auto different = baseline;
    different[0x8000] ^= 1;
    auto a = Package("a", identity, baseline, {{"bps", Bps(baseline, different)}}, assets);
    auto independent = baseline;
    independent[0x9000] ^= 2;
    auto b = Package("b", identity, baseline, {{"bps", Bps(baseline, independent)}}, assets, {"a"});
    auto expected = different;
    expected[0x9000] = independent[0x9000];
    Require(Cartridges::Compile(Inputs({b, a}, identity, baseline, assets), baseline) == expected,
        "Independent package did not use the canonical baseline");
    auto conflicting = Package("conflict", identity, baseline,
        {{"ips", Ips(0x8000, std::array<unsigned char, 1>{static_cast<unsigned char>(different[0x8000] ^ 4)})}},
        assets, {"a"});
    Reject([&] { Cartridges::Compile(Inputs({a, conflicting}, identity, baseline, assets), baseline); });
    auto identical = Package("same", identity, baseline, {{"bps", Bps(baseline, different)}}, assets);
    Require(Cartridges::Compile(Inputs({a, identical}, identity, baseline, assets), baseline) == different,
        "Identical overlaps were rejected");
    auto restoresOriginal = Package("0-original", identity, baseline,
        {{"ips", Ips(0x8000, std::span(baseline).subspan(0x8000, 1))}}, assets);
    Reject([&] { Cartridges::Compile(Inputs({restoresOriginal, a}, identity, baseline, assets), baseline); });
    auto stacked = Package("wrong-source", identity, baseline, {{"bps", Bps(different, expected)}}, assets, {"a"});
    Reject([&] { Cartridges::Compile(Inputs({a, stacked}, identity, baseline, assets), baseline); });
    auto mismatch = a;
    mismatch.sourceSha256 = std::string(64, 'a');
    Reject([&] { Inputs({mismatch}, identity, baseline, assets); });
    mismatch = a;
    mismatch.baselineSha256 = std::string(64, 'a');
    Reject([&] { Inputs({mismatch}, identity, baseline, assets); });
    assets[a.patches.front().file].back() ^= 1;
    Reject([&] { Inputs({a}, identity, baseline, assets); });

    Bytes ppf(60);
    std::copy_n("PPF30", 5, ppf.begin());
    ppf[5] = 2;
    ppf[57] = 1;
    ppf.insert(ppf.end(), baseline.begin() + 0x9320, baseline.begin() + 0x9720);
    for (size_t at = 0; at < 8; ++at) ppf.push_back(static_cast<unsigned char>(uint64_t{0xFFFF} >> (at * 8)));
    ppf.insert(ppf.end(), {1, 0x42});
    assets.clear();
    const auto flat = Package("ppf", identity, baseline, {{"ppf3", ppf}}, assets);
    Require(Cartridges::Compile(Inputs({flat}, identity, baseline, assets), baseline).back() == 0x42,
        "Cartridge PPF block-checked write failed");
    ppf[60] ^= 1;
    const auto wrongBlock = Package("bad-block", identity, baseline, {{"ppf3", ppf}}, assets);
    Reject([&] { Cartridges::Compile(Inputs({wrongBlock}, identity, baseline, assets), baseline); });
    ppf[60] ^= 1;
    ppf[56] = 1;
    const auto gi = Package("gi", identity, baseline, {{"ppf3", ppf}}, assets);
    Reject([&] { Cartridges::Compile(Inputs({gi}, identity, baseline, assets), baseline); });
}

struct TemporaryDirectory
{
    std::filesystem::path path;
    ~TemporaryDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
        if (error) std::cerr << "Temporary cache cleanup failed: " << error.message() << '\n';
    }
};

static void FinishChecksums(Bytes &bytes)
{
    bytes[0x14D] = Cartridges::HeaderChecksum(bytes);
    const auto checksum = Cartridges::GlobalChecksum(bytes);
    bytes[0x14E] = static_cast<unsigned char>(checksum >> 8);
    bytes[0x14F] = static_cast<unsigned char>(checksum);
}

static void TestOwnership()
{
    const auto baseline = Rom();
    auto grown = baseline;
    grown.resize(baseline.size() * 2, 0x42);
    unsigned allocations = 0, releases = 0;
    struct Owner
    {
        unsigned char *pointer;
        unsigned &releases;
        ~Owner() { std::free(pointer); ++releases; }
    };
    {
        const auto allocate = [&](size_t size) { ++allocations; return std::malloc(size); };
        Owner owned {static_cast<unsigned char *>(allocate(baseline.size())), releases};
        Require(owned.pointer != nullptr, "Could not allocate simulated native cartridge");
        std::copy(baseline.begin(), baseline.end(), owned.pointer);
        auto *const original = owned.pointer;
        uint64_t address = reinterpret_cast<uintptr_t>(original), length = baseline.size();
        uint32_t declared = static_cast<uint32_t>(baseline.size());
        const GB::Memory::Binding binding {owned.pointer, address, length, declared};
        const auto release = [&](void *pointer) {
            Require(pointer == original && owned.pointer != original && address == reinterpret_cast<uintptr_t>(owned.pointer)
                && length == grown.size() && declared == grown.size(), "Old allocation freed before binding transfer");
            ++releases;
            std::free(pointer);
        };
        auto fixed = baseline;
        fixed[0x2222] ^= 1;
        GB::Memory::Publish(fixed, {owned.pointer, baseline.size()}, binding, allocate, release);
        Require(owned.pointer == original && allocations == 1 && !releases
            && std::equal(fixed.begin(), fixed.end(), original), "Fixed-size publication changed ownership");
        owned.pointer = nullptr;
        Reject([&] { GB::Memory::Publish(grown, {original, baseline.size()}, binding, allocate, release); });
        owned.pointer = original;
        ++declared;
        Reject([&] { GB::Memory::Publish(grown, {original, baseline.size()}, binding, allocate, release); });
        --declared;
        ++address;
        Reject([&] { GB::Memory::Publish(grown, {original, baseline.size()}, binding, allocate, release); });
        --address;
        ++length;
        Reject([&] { GB::Memory::Publish(grown, {original, baseline.size()}, binding, allocate, release); });
        --length;
        Reject([&] { GB::Memory::Publish(std::span(grown).first(baseline.size() - 1),
            {original, baseline.size()}, binding, allocate, release); });
        try
        {
            GB::Memory::Publish(grown, {original, baseline.size()}, binding,
                [](size_t) -> void * { return nullptr; }, release);
            throw std::runtime_error("Failed native allocation accepted");
        }
        catch (const std::bad_alloc &) {}
        Require(owned.pointer == original && address == reinterpret_cast<uintptr_t>(original)
            && length == baseline.size() && declared == baseline.size() && !releases
            && std::equal(fixed.begin(), fixed.end(), original), "Failed allocation modified the baseline/owner");
        GB::Memory::Publish(grown, {original, baseline.size()}, binding, allocate, release);
        Require(allocations == 2 && releases == 1 && std::equal(grown.begin(), grown.end(), owned.pointer),
            "Expanded native publication differs or leaks its old allocation");
    }
    Require(releases == 2, "Native teardown did not release the transferred allocation exactly once");
    unsigned char *emptyOwner = nullptr;
    uint64_t address = 0, length = 0;
    uint32_t declared = 0;
    Reject([&] { GB::Memory::Publish({}, {}, {emptyOwner, address, length, declared},
        [](size_t) -> void * { throw std::runtime_error("Empty publication allocated memory"); },
        [](void *) { throw std::runtime_error("Empty publication released memory"); }); });
}

static void TestExpansion()
{
    Reject([] { Cartridges::HeaderChecksum({}); });
    Reject([] { Cartridges::GlobalChecksum({}); });
    const auto baseline = Rom();
    const auto identity = Cartridges::Identify(baseline);
    auto first = baseline;
    first.resize(baseline.size() * 2, 0);
    first[0x148] = 2;
    first[baseline.size() + 17] = 0x42;
    FinishChecksums(first);
    auto target = first;
    target.resize(first.size() * 2, 0x5A);
    target[0x148] = 3;
    FinishChecksums(target);
    identity.CheckOutput(first);
    identity.CheckOutput(target);
    Reject([&] { identity.Check(target); });
    std::map<std::filesystem::path, Bytes> assets;
    const auto package = Package("grow", identity, baseline,
        {{"bps", Bps(baseline, first)}, {"xdelta", Xdelta(first, target)}}, assets, {}, Json::array());
    const auto inputs = Inputs({package}, identity, baseline, assets);
    Require(Cartridges::Compile(inputs, baseline) == target, "Ordered growth did not update the next action's source");
    auto unchanged = baseline;
    unchanged[0x2000] ^= 1;
    const auto other = Package("other", identity, baseline, {{"bps", Bps(baseline, unchanged)}}, assets);
    const auto mixed = Inputs({package, other}, identity, baseline, assets);
    Reject([&] { Cartridges::Compile(mixed, baseline); });
    auto shrink = Package("shrink", identity, baseline, {{"bps", Bps(target, first)}}, assets, {}, Json::array());
    shrink.patches.insert(shrink.patches.begin(), package.patches.begin(), package.patches.end());
    Reject([&] { Cartridges::Compile(Inputs({shrink}, identity, baseline, assets), baseline); });
    for (size_t at = Cartridges::HeaderStart; at < Cartridges::HeaderEnd; ++at)
    {
        if (at == 0x148) continue;
        auto invalid = target;
        invalid[at] ^= 1;
        FinishChecksums(invalid);
        Reject([&] { identity.CheckOutput(invalid); });
    }
    for (const size_t at : {size_t{0x14D}, size_t{0x14E}, size_t{0x14F}})
    {
        auto invalid = target;
        invalid[at] ^= 1;
        Reject([&] { identity.CheckOutput(invalid); });
        Reject([&] { Cartridges::DecodeCache(Cartridges::EncodeCache(invalid, inputs.key), inputs.key, identity); });
    }
    auto badHeader = target;
    badHeader[0x148] = 2;
    Reject([&] { identity.CheckOutput(badHeader); });
    for (const bool wide : {false, true})
    {
        auto resize = Ips(static_cast<uint32_t>(baseline.size() + 17), std::array<unsigned char, 1>{0x42}, wide);
        for (size_t count = wide ? 4 : 3; count; --count)
            resize.push_back(static_cast<unsigned char>(first.size() >> ((count - 1) * 8)));
        auto header = Ips(0x148, std::span(first).subspan(0x148, 1), wide);
        header.resize(header.size() - (wide ? 4 : 3));
        const auto checksums = Ips(0x14D, std::span(first).subspan(0x14D, 3), wide);
        header.insert(header.end(), checksums.begin() + 5, checksums.end());
        const std::string format = wide ? "ips32" : "ips";
        const auto flat = Package("flat-growth", identity, baseline, {{format, resize}, {format, header}},
            assets, {}, Json::array());
        Require(Cartridges::Compile(Inputs({flat}, identity, baseline, assets), baseline) == first,
            "Explicit IPS/IPS32 size did not produce deterministic zero-filled growth");
    }
    const auto path = std::filesystem::temp_directory_path()
        / (L"ketchup-expansion-" + std::to_wstring(GetCurrentProcessId()));
    Require(std::filesystem::create_directory(path), "Temporary expansion cache directory already exists");
    const TemporaryDirectory directory {path};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD) { ++cleanupErrors; };
    const auto cold = Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup);
    const auto warm = Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup);
    Require(!cold.hit && warm.hit && cold.image == target && warm.image == target && !cleanupErrors,
        "Expanded cartridge cold/warm cache failed");
    const auto mixedKey = Cartridges::CacheKey(mixed);
    WriteNewFile(path / (mixedKey + ".ktrom"), Cartridges::EncodeCache(target, mixedKey), cleanup);
    Reject([&] { Cartridges::BuildOrLoad(mixed, baseline, identity, path, cleanup); });
    auto legacy = package;
    legacy.nativeTrapBanks.reset();
    Reject([&] { Cartridges::Compile(Inputs({legacy}, identity, baseline, assets), baseline); });
    Reject([&] { Cartridges::BuildOrLoad(Inputs({legacy}, identity, baseline, assets),
        baseline, identity, path, cleanup); });
    Reject([&] { Inputs({}, identity, baseline, assets); });
    Bytes excessive {'B', 'P', 'S', '1'};
    Number(excessive, baseline.size()); Number(excessive, Cartridges::ImageLimit * 2); Number(excessive, 0);
    Little(excessive, Crc32(baseline)); Little(excessive, 0); Little(excessive, Crc32(excessive));
    const auto oversized = Package("excessive", identity, baseline, {{"bps", excessive}}, assets);
    Reject([&] { Cartridges::Compile(Inputs({oversized}, identity, baseline, assets), baseline); });
}

static void TestCache()
{
    const auto baseline = Rom();
    const auto identity = Cartridges::Identify(baseline);
    auto target = baseline;
    target[0x4000] ^= 1;
    std::map<std::filesystem::path, Bytes> assets;
    const auto package = Package("cache", identity, baseline, {{"bps", Bps(baseline, target)}}, assets);
    const auto inputs = Inputs({package}, identity, baseline, assets);
    const auto key = Cartridges::CacheKey(inputs);
    const auto encoded = Cartridges::EncodeCache(target, key);
    Require(Cartridges::DecodeCache(encoded, key, identity) == target, "Cartridge cache round trip failed");
    for (size_t count = 0; count < 136; ++count)
        Reject([&] { Cartridges::DecodeCache(std::span(encoded).first(count), key, identity); });
    Reject([&] { Cartridges::DecodeCache(encoded, std::string(64, 'a'), identity); });
    auto corrupt = encoded;
    corrupt.back() ^= 1;
    Reject([&] { Cartridges::DecodeCache(corrupt, key, identity); });
    corrupt.push_back(0);
    Reject([&] { Cartridges::DecodeCache(corrupt, key, identity); });
    for (const size_t at : {size_t{0x100}, size_t{0x147}, size_t{0x148}, size_t{0x149}})
    {
        auto wrong = target;
        wrong[at] ^= 1;
        if (at == 0x148) Reject([&] { Cartridges::EncodeCache(wrong, key); });
        else Reject([&] { Cartridges::DecodeCache(Cartridges::EncodeCache(wrong, key), key, identity); });
    }
    auto badIdentity = identity;
    badIdentity.size = (std::numeric_limits<size_t>::max)();
    Reject([&] { Cartridges::DecodeCache({}, key, badIdentity); });

    const auto path = std::filesystem::temp_directory_path()
        / (L"ketchup-rom-" + std::to_wstring(GetCurrentProcessId()));
    Require(std::filesystem::create_directory(path), "Temporary cartridge cache directory already exists");
    const TemporaryDirectory directory {path};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD) { ++cleanupErrors; };
    const auto first = Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup);
    const auto second = Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup);
    Require(!first.hit && second.hit && first.image == target && second.image == target && !cleanupErrors,
        "Persistent cartridge cache cold/warm preparation failed");
    const auto cachePath = path / (key + ".ktrom");
    Require(Packages::ReadBytes(cachePath) == encoded, "Published cache changed its serialized bytes");
    std::filesystem::remove(cachePath);
    corrupt = encoded;
    corrupt.back() ^= 1;
    WriteNewFile(cachePath, corrupt, cleanup);
    Reject([&] { Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup); });
    Require(Packages::ReadBytes(cachePath) == corrupt, "Corrupt cache was silently rebuilt");
    auto protectedTarget = baseline;
    protectedTarget[0x147] ^= 1;
    assets.clear();
    const auto protectedPatch = Package("header", identity, baseline,
        {{"bps", Bps(baseline, protectedTarget)}}, assets);
    const auto badInputs = Inputs({protectedPatch}, identity, baseline, assets);
    Reject([&] { Cartridges::BuildOrLoad(badInputs, baseline, identity, path, cleanup); });
    Require(!std::filesystem::exists(path / (Cartridges::CacheKey(badInputs) + ".ktrom")),
        "Invalid header published a persistent cache");
    std::filesystem::remove(cachePath);
    WriteNewFile(cachePath, encoded, cleanup);
    auto resourceInputs = inputs;
    resourceInputs.packages.front().resources.emplace_back();
    Reject([&] { Cartridges::BuildOrLoad(resourceInputs, baseline, identity, path, cleanup); });
}

class NativeImage
{
public:
    explicit NativeImage(const std::filesystem::path &path) : bytes(Packages::ReadBytes(path))
    {
        Require(Sha256Of(bytes) == "cf9d7004c9f8a5d3f38be32f4e0f24c97d648694e0f2ec71e1a53212b177bd0f",
            "Offline native check requires the inspected BC2 executable");
        nt = static_cast<size_t>(Read(0x3C, 4));
        Require(Read(0, 2) == IMAGE_DOS_SIGNATURE && Read(nt, 4) == IMAGE_NT_SIGNATURE
            && Read(nt + 24, 2) == IMAGE_NT_OPTIONAL_HDR64_MAGIC, "Invalid inspected PE image");
        base = Read(nt + 48, 8);
        Require(base == 0x140000000, "Unexpected inspected image base");
        const auto size = static_cast<size_t>(Read(nt + 80, 4));
        Require(size && size <= 32 * 1024 * 1024, "Unexpected inspected PE image size");
        mapped.resize(size);
        const auto sections = static_cast<size_t>(Read(nt + 6, 2));
        const auto table = nt + 24 + static_cast<size_t>(Read(nt + 20, 2));
        for (size_t at = 0; at < sections; ++at)
        {
            const auto section = table + at * 40;
            const auto start = static_cast<size_t>(Read(section + 12, 4));
            const auto length = static_cast<size_t>(Read(section + 16, 4));
            Require(start <= mapped.size() && length <= mapped.size() - start, "Invalid inspected PE section");
            const auto part = Slice(static_cast<size_t>(Read(section + 20, 4)), length);
            std::copy(part.begin(), part.end(), mapped.begin() + start);
        }
    }

    uint64_t Read(size_t offset, size_t count) const
    {
        const auto part = Slice(offset, count);
        uint64_t value = 0;
        for (size_t at = 0; at < count; ++at) value |= uint64_t{part[at]} << (at * 8);
        return value;
    }

    std::span<const unsigned char> At(uint64_t address, size_t count) const
    {
        Require(address >= base, "Native address precedes PE image");
        const auto rva = address - base;
        if (rva > mapped.size() || count > mapped.size() - rva)
            throw std::out_of_range("Native range is outside the mapped PE image");
        // The loader zero-fills .data's virtual tail, also used by replacement tables.
        return std::span(mapped).subspan(static_cast<size_t>(rva), count);
    }

    std::span<const unsigned char> Mapping() const { return mapped; }

    uint64_t Value(uint64_t address, size_t count) const
    {
        const auto part = At(address, count);
        uint64_t value = 0;
        for (size_t at = 0; at < count; ++at) value |= uint64_t{part[at]} << (at * 8);
        return value;
    }

private:
    std::span<const unsigned char> Slice(size_t offset, size_t count) const
    {
        if (offset > bytes.size() || count > bytes.size() - offset)
            throw std::out_of_range("Native PE file read outside its bytes");
        return std::span(bytes).subspan(offset, count);
    }
    Bytes bytes, mapped;
    size_t nt = 0;
    uint64_t base = 0;
};

static std::vector<GB::Traps::Entry> NativeTrapEntries(const NativeImage &image, bool japanese)
{
    const auto table = image.Value(0x1404B9070 + (japanese ? 0 : uint64_t{24}), 8);
    std::vector<GB::Traps::Entry> entries;
    for (size_t at = 0; at < 4096; ++at)
    {
        GB::Traps::Entry entry {};
        std::memcpy(&entry, image.At(table + at * 16, 16).data(), 16);
        if (!entry.callback) return entries;
        entries.push_back(entry);
    }
    throw std::runtime_error("Missing inspected native trap-table terminator");
}

#ifdef _WIN64
class NativeMapper
{
    struct ReleaseImage
    {
        void operator()(unsigned char *pointer) const
        {
            if (pointer && !VirtualFree(pointer, 0, MEM_RELEASE))
                std::cerr << "Native mapping cleanup failed: " << GetLastError() << '\n';
        }
    };
    struct Mapping { const unsigned char *rom; bool invalid = false; };
    std::unique_ptr<unsigned char, ReleaseImage> code;
    Bytes machine = Bytes(361644), driver = Bytes(180560);
    Mapping mapping {};
    Bytes cpu = Bytes(224);
    GB::Traps::Descriptor release {};
    std::vector<GB::Traps::Entry> originalTraps;
    static inline thread_local NativeMapper *observing = nullptr;
    unsigned callbacks = 0;
    unsigned char recovered = 0;

    static int __fastcall TrapAction() { ++observing->callbacks; return 1; }
    static char __fastcall Decode(void *, unsigned char opcode) { observing->recovered = opcode; return 0; }

    static uintptr_t __fastcall Map(void *opaque, unsigned region, const unsigned char *pointer)
    {
        auto &mapping = *static_cast<Mapping *>(opaque);
        if (region == 2) mapping.rom = pointer;
        else mapping.invalid = true;
        return 0;
    }

    template<class T> static void Store(Bytes &bytes, size_t at, T value)
    {
        std::memcpy(bytes.data() + at, &value, sizeof(value));
    }

public:
    explicit NativeMapper(const NativeImage &image, bool japanese)
    {
        const auto mapped = image.Mapping();
        code.reset(static_cast<unsigned char *>(VirtualAlloc(nullptr, mapped.size(), MEM_RESERVE | MEM_COMMIT,
            PAGE_READWRITE)));
        Require(code != nullptr, "Could not map inspected native mapper code");
        std::copy(mapped.begin(), mapped.end(), code.get());
        // Keep the pinned mapper instructions; replace only its final memory-map sink with a recording shim.
        const auto patch = [&](size_t at, uintptr_t destination) {
            const std::array<unsigned char, 2> load {0x48, 0xB8}, jump {0xFF, 0xE0};
            std::copy(load.begin(), load.end(), code.get() + at);
            std::memcpy(code.get() + at + 2, &destination, sizeof(destination));
            std::copy(jump.begin(), jump.end(), code.get() + at + 10);
        };
        patch(0x55C00, reinterpret_cast<uintptr_t>(&Map));
        patch(0x47D50, reinterpret_cast<uintptr_t>(&Decode));
        originalTraps = NativeTrapEntries(image, japanese);
        for (auto &entry : originalTraps)
            entry.callback = reinterpret_cast<uintptr_t>(&TrapAction);
        originalTraps.push_back({});
        release.conditionals = reinterpret_cast<uintptr_t>(originalTraps.data());
        const auto descriptor = reinterpret_cast<uintptr_t>(&release);
        std::memcpy(code.get() + 0x14E46B0, &descriptor, sizeof(descriptor));
        DWORD previous = 0;
        Require(VirtualProtect(code.get(), mapped.size(), PAGE_EXECUTE_READ, &previous) != 0
            && FlushInstructionCache(GetCurrentProcess(), code.get(), mapped.size()) != 0,
            "Could not activate isolated native mapper code");
    }
    NativeMapper(const NativeMapper &) = delete;
    NativeMapper &operator=(const NativeMapper &) = delete;

    void Reset(const Bytes &rom, uint32_t declared, uint32_t length, uint32_t kind = 4)
    {
        std::fill(machine.begin(), machine.end(), static_cast<unsigned char>(0));
        std::fill(driver.begin(), driver.end(), static_cast<unsigned char>(0));
        mapping = {rom.data() + 0x4000};
        Store(machine, 456, declared);
        Store(machine, 464, kind);
        Store(machine, 361600, rom.data());
        Store(machine, 361608, length);
        Store(driver, 8, &mapping);
        Store(driver, 32, machine.data());
        Store(driver, 16, cpu.data());
        Store(driver, 180540, uint32_t{1});
    }

    void Write(uint16_t address, unsigned char value)
    {
        using Handler = uintptr_t (__fastcall *)(void *, uint32_t, uint32_t);
        reinterpret_cast<Handler>(code.get() + 0x45A00)(driver.data(), address, value);
        Require(!mapping.invalid, "Native mapper touched an unexpected memory-map region");
    }

    const unsigned char *Selected() const { return mapping.rom; }

    std::span<const GB::Traps::Entry> TrapEntries() const
    {
        return std::span(originalTraps).first(originalTraps.size() - 1);
    }

    void SetTraps(const GB::Traps::Descriptor &descriptor) { release = descriptor; }
    const GB::Traps::Descriptor &Descriptor() const { return release; }

    unsigned char Trap(uint16_t bank, uint16_t address)
    {
        Store(driver, 180540, uint32_t{bank});
        Store(cpu, 80, static_cast<uint16_t>(address + 1));
        Store(cpu, 192, code.get() + 0x47BB0);
        Store(cpu, 200, driver.data());
        callbacks = 0;
        recovered = 0;
        auto *previous = observing;
        observing = this;
        using Dispatch = char (__fastcall *)(void *);
        reinterpret_cast<Dispatch>(code.get() + 0x4DA60)(cpu.data());
        observing = previous;
        Require(callbacks <= 1, "Native trap dispatch invoked multiple callbacks");
        Require((recovered == 0x40) == (callbacks == 0), "Native trap dispatch did not recover the original opcode");
        return recovered;
    }
};
#endif

static Bytes GrowthSelector(bool japanese)
{
    return japanese ? Bytes {0xF5, 0xF6, 0x80, 0xEA, 0x00, 0x21, 0xF1, 0xC9}
        : Bytes {0xF5, 0x3E, 0x01, 0xEA, 0x00, 0x31, 0xF1, 0xEA, 0x00, 0x21, 0xC9};
}

template<class Write> static void RunSelector(const Bytes &rom, unsigned char input, unsigned char flags, Write write)
{
    size_t pc = 0x3000;
    unsigned char a = input, f = flags;
    std::vector<uint16_t> stack {0x1234};
    for (unsigned step = 0; step < 16; ++step)
    {
        switch (rom[pc++])
        {
        case 0xF5: stack.push_back(static_cast<uint16_t>(unsigned{a} << 8 | f)); break;
        case 0x3E: a = rom[pc++]; break;
        case 0xF6: a |= rom[pc++]; f = a ? 0 : 0x80; break;
        case 0xEA:
        {
            const auto address = static_cast<uint16_t>(unsigned{rom[pc]} | (unsigned{rom[pc + 1]} << 8));
            pc += 2;
            write(address, a);
            break;
        }
        case 0xF1:
            Require(stack.size() == 2, "Guest selector stack underflow");
            a = static_cast<unsigned char>(stack.back() >> 8);
            f = static_cast<unsigned char>(stack.back());
            stack.pop_back();
            break;
        case 0xC9:
            Require(stack == std::vector<uint16_t>{0x1234} && a == input && f == flags,
                "Guest selector changed AF or its caller's stack");
            return;
        default: throw std::runtime_error("Unexpected authored guest selector opcode");
        }
    }
    throw std::runtime_error("Guest selector did not return");
}

static void TestSelectors()
{
    for (const bool japanese : {false, true})
    {
        auto rom = Rom(japanese);
        const auto selector = GrowthSelector(japanese);
        std::copy(selector.begin(), selector.end(), rom.begin() + 0x3000);
        uint16_t selected = 1;
        for (unsigned value = 0; value < 256; ++value)
            for (unsigned flags = 0; flags <= 0xF0; flags += 0x10)
            {
                RunSelector(rom, static_cast<unsigned char>(value), static_cast<unsigned char>(flags),
                    [&](uint16_t address, unsigned char data) {
                        if (address == 0x2100) selected = static_cast<uint16_t>((selected & 0x100) | data);
                        else if (address == 0x3100 && !japanese)
                            selected = static_cast<uint16_t>((selected & 0xFF) | ((data & 1) << 8));
                        else throw std::runtime_error("Guest selector wrote an unexpected mapper register");
                    });
                Require(selected == (japanese ? (value | 0x80) : (value | 0x100)),
                    "Guest selector lost the physical expansion-bank bit");
            }
    }
}

static void TestTrapMetadata()
{
    using GB::Traps::Descriptor;
    using GB::Traps::Entry;
    auto baseline = Rom();
    baseline[0xC100] = 0x40;
    auto target = baseline;
    target.insert(target.end(), baseline.begin(), baseline.end());
    target[0x148] = 2;
    FinishChecksums(target);
    const auto identity = Cartridges::Identify(baseline);
    std::map<std::filesystem::path, Bytes> assets;
    const auto patch = Bps(baseline, target);
    const Json valid = Json::array({{{"source", 3}, {"target", 7}}});
    const auto package = Package("traps", identity, baseline, {{"bps", patch}}, assets, {}, valid);
    Require(Cartridges::Compile(Inputs({package}, identity, baseline, assets), baseline) == target,
        "Explicit native trap metadata changed cartridge bytes");
    for (const Json invalid : {Json::object(), Json::array({{{"source", -1}, {"target", 7}}}),
        Json::array({{{"source", 3.0}, {"target", 7}}}), Json::array({{{"source", 3}, {"target", 512}}}),
        Json::array({{{"source", 3}, {"target", 3}}}), Json::array({{{"source", 3}, {"target", 7}, {"extra", 1}}}),
        Json::array({{{"source", 3}, {"target", 7}}, {{"source", 2}, {"target", 7}}})})
        Reject([&] { Package("invalid-traps", identity, baseline, {{"bps", patch}}, assets, {}, invalid); });
    for (const auto [source, destination] : {std::pair{4, 7}, std::pair{3, 2}, std::pair{3, 8}})
    {
        const auto invalid = Package("trap-bounds", identity, baseline, {{"bps", patch}}, assets, {},
            Json::array({{{"source", source}, {"target", destination}}}));
        Reject([&] { Cartridges::Compile(Inputs({invalid}, identity, baseline, assets), baseline); });
    }
    const std::array<Entry, 2> original {{{3, 0x4100, 0xEA, {}, 0x11223344}, {0, 0x200, 0xAF, {}, 0x55667788}}};
    const Descriptor descriptor {7, 0x1234, reinterpret_cast<uintptr_t>(original.data())};
    const Descriptor *slot = &descriptor;
    {
        GB::Traps::Binding binding(slot, original, *package.nativeTrapBanks, baseline, target);
        Require(slot == &descriptor && binding.RelocatedCount() == 1, "Trap preparation changed the native descriptor");
        binding.Publish();
        const auto *entries = reinterpret_cast<const Entry *>(static_cast<uintptr_t>(slot->conditionals));
        Require(slot->release == descriptor.release && slot->replacements == descriptor.replacements
            && entries[2].bank == 7 && entries[2].address == 0x4100 && entries[2].opcode == 0xEA
            && entries[2].callback == original[0].callback && !entries[3].callback,
            "Trap publication lost original recovery/callback metadata or its terminator");
    }
    Require(slot == &descriptor, "Machine-owned trap destruction did not restore the original descriptor");
    {
        GB::Traps::Binding unpublished(slot, original, *package.nativeTrapBanks, baseline, target);
    }
    Require(slot == &descriptor, "Unpublished trap destruction changed the descriptor");
    const Descriptor next {8, 0x5678, descriptor.conditionals};
    {
        GB::Traps::Binding binding(slot, original, *package.nativeTrapBanks, baseline, target);
        binding.Publish();
        slot = &next;
    }
    Require(slot == &next, "Old trap destruction replaced a newer native release descriptor");
    slot = &descriptor;
    auto invalid = target;
    invalid[0x1C100] = 0;
    Reject([&] { GB::Traps::Binding binding(slot, original, *package.nativeTrapBanks, baseline, invalid); });
    Require(slot == &descriptor, "Failed trap preparation changed the descriptor");
    const std::array<Packages::NativeTrapBank, 1> missing {{{2, 6}}};
    Reject([&] { GB::Traps::Binding binding(slot, original, missing, baseline, target); });
    const Descriptor *empty = nullptr;
    Reject([&] { GB::Traps::Binding binding(empty, original, missing, baseline, target); });
}

static Bytes NativeBaseline(const NativeImage &image, const Bytes &original, bool japanese)
{
    auto baseline = original;
    const uint64_t title = 0x1404B9060 + (japanese ? 0 : 24);
    const auto replacements = image.Value(title + 8, 8), conditional = image.Value(title + 16, 8);
    size_t at = 0;
    for (; at < 4096; ++at)
    {
        const auto entry = replacements + at * 24;
        const auto data = image.Value(entry + 8, 8);
        if (!data) break;
        const auto offset = image.Value(entry, 4), size = image.Value(entry + 16, 4);
        Require(offset < baseline.size() && size <= baseline.size() - offset, "Native replacement exceeds cartridge");
        const auto bytes = image.At(data, static_cast<size_t>(size));
        std::copy(bytes.begin(), bytes.end(), baseline.begin() + static_cast<size_t>(offset));
    }
    Require(at < 4096, "Missing native replacement-table terminator");
    for (at = 0; at < 4096; ++at)
    {
        const auto entry = conditional + at * 16;
        if (!image.Value(entry + 8, 8)) break;
        auto offset = image.Value(entry + 2, 2);
        if (offset >= 0x4000) offset = (image.Value(entry, 2) << 14) + offset - 0x4000;
        Require(offset < baseline.size(), "Native conditional replacement exceeds cartridge");
        if (baseline[static_cast<size_t>(offset)] == image.Value(entry + 4, 1))
            baseline[static_cast<size_t>(offset)] = 0x40;
    }
    Require(at < 4096, "Missing native conditional-table terminator");
    return baseline;
}

static void Write(const std::filesystem::path &path, std::span<const unsigned char> bytes)
{
    WriteNewFile(path, bytes, [](DWORD error) { std::cerr << "Fixture cleanup failed: " << error << '\n'; });
}

static void ExportProof(const std::filesystem::path &output, const Cartridges::Identity &identity,
    const Bytes &baseline, const std::string &id,
    std::initializer_list<std::pair<std::string, Bytes>> patches, const Bytes &target,
    std::optional<Json> trapBanks = {})
{
    if (output.empty()) return;
    const auto root = output / identity.release;
    const auto directory = root / id;
    std::filesystem::create_directories(directory);
    Json manifest {{"version", 1}, {"id", id}, {"mod_version", "1.0"}, {"enabled", true},
        {"target", {{"backend", "gb-rom"}, {"game", identity.game},
            {"source_sha256", identity.sourceSha256}, {"baseline_sha256", Sha256Of(baseline)}}},
        {"requires", Json::array()}, {"resources", Json::array()}, {"patches", Json::array()}};
    if (trapBanks)
    {
        manifest["native_trap_banks"] = *trapBanks;
        manifest["mod_version"] = "1.1";
    }
    for (const auto &[format, bytes] : patches)
    {
        const auto name = "proof." + format;
        Write(directory / name, bytes);
        manifest["patches"].push_back({{"format", format}, {"file", name}, {"sha256", Sha256Of(bytes)}});
    }
    const auto text = manifest.dump(2) + "\n";
    Write(directory / L"ketchup.json", std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    const auto loaded = Packages::Load(Packages::Discover(root),
        {"gb-rom", identity.game, identity.sourceSha256, Sha256Of(baseline)},
        [](const auto &path) { return Packages::ReadBytes(path); });
    Require(Cartridges::Compile(loaded, baseline) == target, "Filesystem cartridge proof differs");
    std::cout << id << " exported cache key " << Cartridges::CacheKey(loaded) << '\n';
}

static void TestMenuProof(const Cartridges::Identity &identity, const Bytes &baseline, bool japanese,
    const Packages::Package &headerPackage, std::map<std::filesystem::path, Bytes> &assets,
    const std::filesystem::path &output)
{
    const size_t shift = japanese ? 1 : 0;
    const size_t table = 0x6B6C + shift, draw = 0x6B39 + shift;
    const Bytes indexer {0xD5, 0xC5, 0x87, 0x4F, 0x06, 0x00, 0x21,
        static_cast<unsigned char>(table), static_cast<unsigned char>(table >> 8), 0x09, 0x2A, 0x66, 0x6F};
    Require(std::equal(indexer.begin(), indexer.end(), baseline.begin() + draw),
        "Menu renderer no longer indexes the inspected string table");
    const std::array<size_t, 2> offsets {0x6C50 + shift, 0x6D21 + shift}, indexes {5, 33};
    const std::array<unsigned char, 6> before {0x18, 0x19, 0x1D, 0x12, 0x18, 0x17};
    // Menu tile IDs use 0x3C for a blank, unlike the script's character map.
    const std::array<unsigned char, 6> label {0x14, 0x02, 0x3C, 0x16, 0x18, 0x0D};
    auto first = baseline;
    for (size_t i = 0; i < offsets.size(); ++i)
    {
        const auto offset = offsets[i], pointer = table + indexes[i] * 2;
        const auto address = size_t{baseline[pointer]} | (size_t{baseline[pointer + 1]} << 8);
        const size_t padding = i ? 1 : 3;
        const auto pad = i ? 0x3E : 0x3C;
        Require(address == offset - padding, "Menu label pointer changed");
        Require(std::equal(before.begin(), before.end(), baseline.begin() + offset),
            "Menu label no longer contains the expected original glyphs");
        for (size_t at = 0; at < padding; ++at)
            Require(baseline[offset - padding + at] == pad && baseline[offset + label.size() + at] == pad,
                "Menu label padding changed");
        Require(baseline[offset + label.size() + padding] == 0xFF, "Menu label terminator changed");
        std::copy(label.begin(), label.end(), first.begin() + offset);
    }
    auto target = first;
    uint16_t checksum = 0;
    for (size_t at = 0; at < target.size(); ++at)
        if (at != 0x14E && at != 0x14F) checksum = static_cast<uint16_t>(checksum + target[at]);
    target[0x14E] = static_cast<unsigned char>(checksum >> 8);
    target[0x14F] = static_cast<unsigned char>(checksum);
    size_t changed = 0;
    for (size_t at = 0; at < target.size(); ++at)
    {
        if (target[at] == baseline[at]) continue;
        ++changed;
        Require(at == 0x14E || at == 0x14F
            || (at >= offsets[0] && at < offsets[0] + label.size())
            || (at >= offsets[1] && at < offsets[1] + label.size()),
            "Visible proof changed bytes outside its two labels and checksum");
    }
    Require(changed == 12, "Visible proof does not have its exact twelve-byte footprint");
    Require(Sha256Of(target) == (japanese
        ? "646a0e8a6f60ea6e4d9c5691e7cbc81031309ec9e599accb9ba9f9f4008f2dc9"
        : "c475070322802fe129b3637793942bce3bf4da061746c7dcca317914b9bc0d94"),
        "Visible proof differs from the independently computed golden image");
    identity.Check(target);
    const auto bps = Bps(baseline, first), delta = Xdelta(first, target);
    const auto package = Package("menu-proof", identity, baseline, {{"bps", bps}, {"xdelta", delta}}, assets);
    const auto inputs = Inputs({package}, identity, baseline, assets);
    Require(Cartridges::Compile(inputs, baseline) == target, "Visible cartridge preparation differs");
    Reject([&] { Cartridges::Compile(Inputs({headerPackage, package}, identity, baseline, assets), baseline); });
    const auto path = std::filesystem::temp_directory_path()
        / (L"ketchup-menu-" + std::to_wstring(GetCurrentProcessId()) + (japanese ? L"-JP" : L"-EU"));
    Require(std::filesystem::create_directory(path), "Temporary menu cache directory already exists");
    const TemporaryDirectory directory {path};
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD) { ++cleanupErrors; };
    const auto cold = Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup);
    const auto warm = Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup);
    Require(!cold.hit && warm.hit && cold.image == target && warm.image == target && !cleanupErrors,
        "Visible proof persistent cache differs from the exact golden image");
    ExportProof(output, identity, baseline, "menu-proof", {{"bps", bps}, {"xdelta", delta}}, target);
    std::cout << identity.release << " visible K2 MOD: output " << Sha256Of(target)
        << "\nBPS " << bps.size() << " bytes, xdelta " << delta.size() << " bytes, "
        << changed << " changed bytes; table/renderer signature, conflict and cold/warm cache checks passed\n";
}

static void TestGrowthProof(const NativeImage &image, const Cartridges::Identity &identity,
    const Bytes &baseline, bool japanese, std::map<std::filesystem::path, Bytes> &assets,
    const std::filesystem::path &output, std::string_view mode)
{
    auto first = baseline;
    first.insert(first.end(), baseline.begin(), baseline.end());
    size_t selectors = 0;
    for (size_t at = 0; at < 0x2C00; ++at)
        if (baseline[at] == 0xEA && baseline[at + 1] == 0 && baseline[at + 2] == 0x21)
        {
            first[at] = 0xCD;
            first[at + 2] = 0x30;
            ++selectors;
        }
    Require(selectors == 51 && baseline[0x150] == 0xF3
        && baseline[0x17B] == 0x3E && baseline[0x17C] == 1 && baseline[0x17D] == 0xEA,
        "Guest boot/selector layout differs from the inspected source");
    const auto selector = GrowthSelector(japanese);
    Require(std::all_of(baseline.begin() + 0x3000, baseline.begin() + 0x3000 + selector.size(),
        [](unsigned char byte) { return byte == 0xFF; }), "Guest selector padding is occupied");
    std::copy(selector.begin(), selector.end(), first.begin() + 0x3000);
    const size_t shift = japanese ? 1 : 0;
    const std::array<unsigned char, 6> label {0x14, 0x02, 0x10, 0x1B, 0x18, 0x20};
    for (const size_t offset : {size_t{0x6C50} + shift, size_t{0x6D21} + shift})
        std::copy(label.begin(), label.end(), first.begin() + baseline.size() + offset);
    ++first[0x148];
    first[0x14D] = Cartridges::HeaderChecksum(first);
    auto target = first;
    FinishChecksums(target);
    Require(std::equal(baseline.begin() + 0x4000, baseline.end(), target.begin() + 0x4000),
        "Growth proof changed the original banked data instead of consuming the appended copy");
    size_t changed = 0;
    for (size_t at = 0; at < baseline.size(); ++at) changed += target[at] != baseline[at];
    Require(changed == (japanese ? size_t{114} : size_t{117}), "Growth proof changed unexpected original-region bytes");
    Require(Sha256Of(target) == (japanese
        ? "00cc4b98e0b2337d3361a60d873a1409978d05b0f6d67cb9f78233a67114fdac"
        : "6c3b13f833abff2ccd0de329f678afe96cf04561d6f812469ce918af7caf662f"),
        "Growth proof differs from the independent full-image golden");
    identity.CheckOutput(target);
    const auto bps = Bps(baseline, first, true), delta = Xdelta(first, target);
    Require(bps.size() + delta.size() < 1024, "Growth proof assets must total less than 1 KiB");
    const auto sourceTraps = NativeTrapEntries(image, japanese);
    std::set<uint16_t> trapSources;
    for (const auto &entry : sourceTraps)
        if (entry.address >= 0x4000 && entry.address < 0x8000) trapSources.insert(entry.bank);
    Json trapBanks = Json::array();
    for (const auto source : trapSources)
        trapBanks.push_back({{"source", source}, {"target", source + baseline.size() / 0x4000}});
    const auto package = Package("growth-proof", identity, baseline, {{"bps", bps}, {"xdelta", delta}},
        assets, {}, trapBanks);
    const auto inputs = Inputs({package}, identity, baseline, assets);
    Require(Cartridges::Compile(inputs, baseline) == target, "Expanded real cartridge compilation differs");
    const bool persistent = mode == "--cache-cold" || mode == "--cache-warm";
    const bool expectHit = mode == "--cache-warm";
    const auto path = persistent ? output / identity.release : std::filesystem::temp_directory_path()
        / (L"ketchup-growth-" + std::to_wstring(GetCurrentProcessId()) + (japanese ? L"-JP" : L"-EU"));
    std::optional<TemporaryDirectory> directory;
    if (!persistent)
    {
        Require(std::filesystem::create_directory(path), "Temporary growth cache directory already exists");
        directory.emplace(path);
    }
    const auto cachePath = path / (Cartridges::CacheKey(inputs) + ".ktrom");
    Require(std::filesystem::exists(cachePath) == expectHit, "Growth cache does not match the requested cold/warm run");
    unsigned cleanupErrors = 0;
    const auto cleanup = [&](DWORD) { ++cleanupErrors; };
    const auto firstBuild = Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup);
    const auto warm = Cartridges::BuildOrLoad(inputs, baseline, identity, path, cleanup);
    Require(firstBuild.hit == expectHit && warm.hit && firstBuild.image == target && warm.image == target && !cleanupErrors,
        "Expanded real cartridge cold/warm cache or full image differs");
    if (persistent)
        std::cout << identity.release << " growth cache " << (firstBuild.hit ? "hit" : "created")
            << " in process " << GetCurrentProcessId() << ": " << Sha256Of(firstBuild.image) << '\n';
#ifdef _WIN64
    NativeMapper mapper(image, japanese);
    const auto length = static_cast<uint32_t>(target.size()), originalLength = static_cast<uint32_t>(baseline.size());
    mapper.Reset(target, length, length);
    for (const auto &entry : mapper.TrapEntries())
        if (entry.address >= 0x4000 && entry.address < 0x8000)
        {
            Require(mapper.Trap(entry.bank, entry.address) == entry.opcode, "Original native trap recovery differs");
            Require(mapper.Trap(static_cast<uint16_t>(entry.bank + baseline.size() / 0x4000), entry.address) == 0x40,
                "Missing-relocation negative control no longer reproduces the recursive trap opcode");
        }
    if (japanese)
        Require(mapper.Trap(0x86, 0x7264) == 0x40, "JP dump-site negative control differs");
    GB::Traps::Table relocated(mapper.Descriptor(), mapper.TrapEntries(),
        *package.nativeTrapBanks, baseline, target);
    mapper.SetTraps(relocated.View());
    for (const auto &entry : mapper.TrapEntries())
        if (entry.address >= 0x4000 && entry.address < 0x8000)
        {
            Require(mapper.Trap(entry.bank, entry.address) == entry.opcode, "Original trap changed after relocation");
            Require(mapper.Trap(static_cast<uint16_t>(entry.bank + baseline.size() / 0x4000), entry.address)
                == entry.opcode, "Relocated native special-opcode dispatch did not recover the original instruction");
        }
    if (japanese)
        Require(mapper.Trap(0x86, 0x7264) == 0xEA, "JP dump-site native dispatch still recovers its own trap opcode");
    std::cout << identity.release << " native special-opcode dispatch passed for "
        << relocated.RelocatedCount() << " relocated traps; missing-map recursion negative control reproduced\n";
    for (const uint32_t kind : {uint32_t{4}, uint32_t{5}})
    {
        mapper.Reset(target, length, length, kind);
        for (unsigned logical = 0; logical < 256; ++logical)
            for (unsigned flags = 0; flags <= 0xF0; flags += 0x10)
            {
                RunSelector(target, static_cast<unsigned char>(logical), static_cast<unsigned char>(flags),
                    [&](uint16_t address, unsigned char data) { mapper.Write(address, data); });
                const auto physical = japanese ? (logical | 0x80) : (logical | 0x100);
                Require(mapper.Selected() == target.data() + size_t{physical} * 0x4000,
                    "Actual native MBC5 handler did not select the appended physical bank");
            }
    }
    mapper.Reset(target, length, originalLength);
    RunSelector(target, 1, 0, [&](uint16_t address, unsigned char data) { mapper.Write(address, data); });
    Require(mapper.Selected() == target.data() + 0x4000, "Raw-length negative control did not expose bank mirroring");
    if (!japanese)
    {
        mapper.Reset(target, originalLength, length);
        RunSelector(target, 1, 0, [&](uint16_t address, unsigned char data) { mapper.Write(address, data); });
        Require(mapper.Selected() == target.data() + 0x4000,
            "Declared-size negative control did not expose the disabled ninth bank bit");
    }
    mapper.Reset(target, length, length);
    RunSelector(target, 1, 0, [&](uint16_t address, unsigned char data) { mapper.Write(address, data); });
    Require(std::equal(label.begin(), label.end(), mapper.Selected() + 0x2C50 + shift),
        "Actual native bank mapping did not expose the appended menu label");
    std::cout << identity.release << " native MBC5 executable checks passed, menu bank "
        << (japanese ? 129 : 257) << '\n';
#else
    const auto root = 0x1404B9060 + (japanese ? 0 : uint64_t{24});
    GB::Traps::Descriptor descriptor {};
    std::memcpy(&descriptor, image.At(root, sizeof(descriptor)).data(), sizeof(descriptor));
    const GB::Traps::Table relocated(descriptor, sourceTraps, *package.nativeTrapBanks, baseline, target);
#endif
    ExportProof(mode == "--grow" ? output : std::filesystem::path{}, identity, baseline,
        "growth-proof", {{"bps", bps}, {"xdelta", delta}}, target, trapBanks);
    std::cout << identity.release << " expanded K2GROW: " << target.size() << " bytes, output " << Sha256Of(target)
        << "\nBPS " << bps.size() << " bytes, xdelta " << delta.size()
        << " bytes; original banked bytes preserved, appended data/cache checks passed\n";
}

static void TestNative(const NativeImage &image, const std::filesystem::path &rom, bool japanese,
    const std::filesystem::path &output, std::string_view mode)
{
    const auto original = Packages::ReadBytes(rom, Cartridges::ImageLimit);
    const auto identity = Cartridges::Identify(original);
    Require(identity.game == (japanese ? "ghost-babel-gb-jp" : "ghost-babel-gb-eu"), "Native cartridge region mismatch");
    Require(identity.sourceSha256 == (japanese
        ? "e2bd68276538c8eb939fc1d7a65c7caf54cab09ca3bbf9d819b94344582717f7"
        : "90d3bb23de52e642ce361f9688910f3dc3669427452de6290589e72b1f22311f"),
        "Native source differs from the inspected cartridge");
    const auto baseline = NativeBaseline(image, original, japanese);
    identity.Check(baseline);
    Require(original != baseline, "Native built-in transformations were not reconstructed");
    Require(Sha256Of(baseline) == (japanese
        ? "66420dfb2cb55ba09f64f838470a62c5efa6b2b0ab5e9de1c43442f091712444"
        : "ac2c91a973aedcc25de894da1776e2867e4cd4b8ac53207103f79aa92246edd0"),
        "Reconstructed native baseline differs from the verified live baseline");
    uint16_t checksum = 0;
    for (size_t at = 0; at < baseline.size(); ++at)
        if (at != 0x14E && at != 0x14F) checksum = static_cast<uint16_t>(checksum + baseline[at]);
    auto first = baseline;
    first[0x14E] = static_cast<unsigned char>(checksum >> 8);
    auto target = first;
    target[0x14F] = static_cast<unsigned char>(checksum);
    Require(target != baseline, "Native baseline already has the proof checksum");
    std::map<std::filesystem::path, Bytes> assets;
    const auto bps = Bps(baseline, first), delta = Xdelta(first, target);
    const auto package = Package("header-proof", identity, baseline, {{"bps", bps}, {"xdelta", delta}}, assets);
    const auto inputs = Inputs({package}, identity, baseline, assets);
    Require(Cartridges::Compile(inputs, baseline) == target, "Real cartridge source-aware preparation differs");
    identity.Check(target);
    Require(Cartridges::DecodeCache(Cartridges::EncodeCache(target, Cartridges::CacheKey(inputs)),
        Cartridges::CacheKey(inputs), identity) == target, "Real cartridge cache round trip differs");
    Require(std::equal(target.begin(), target.begin() + 0x14E, baseline.begin())
        && std::equal(target.begin() + 0x150, target.end(), baseline.begin() + 0x150),
        "Metadata-only proof changed cartridge code/artwork");
    ExportProof(mode == "--native" ? output : std::filesystem::path{}, identity, baseline,
        "header-proof", {{"bps", bps}, {"xdelta", delta}}, target);
    std::cout << identity.release << ": source " << identity.sourceSha256 << "\nbaseline " << Sha256Of(baseline)
        << "\noutput " << Sha256Of(target) << "\nBPS " << bps.size() << " bytes, xdelta " << delta.size() << " bytes\n";
    TestMenuProof(identity, baseline, japanese, package, assets, mode == "--menu" ? output : std::filesystem::path{});
    TestGrowthProof(image, identity, baseline, japanese, assets, output, mode);
}

int main(int argc, char **argv)
{
    try
    {
        TestIdentity();
        TestCompilation();
        TestCache();
        TestOwnership();
        TestExpansion();
        TestSelectors();
        TestTrapMetadata();
        if (argc == 5 || argc == 6)
        {
            const std::string_view mode(argv[1]);
            const bool persistent = mode == "--cache-cold" || mode == "--cache-warm";
            Require(mode == "--native" || mode == "--menu" || mode == "--grow" || persistent,
                "Unknown cartridge test mode");
            Require(!persistent || argc == 6, "Cold/warm growth verification requires a separate test cache directory");
            const std::filesystem::path output = argc == 6 ? argv[5] : "";
            const NativeImage image(argv[2]);
            if (mode == "--cache-cold")
                Require(std::filesystem::create_directories(output), "Cold verification requires a new test cache directory");
            else if (mode == "--cache-warm")
                Require(std::filesystem::is_directory(output), "Warm verification requires the earlier test cache directory");
            TestNative(image, argv[3], false, output, mode);
            TestNative(image, argv[4], true, output, mode);
        }
        else Require(argc == 1, "Usage: test_ketchup_rom [--native|--menu|--grow EXE EU_ROM JP_ROM [FIXTURE_DIRECTORY]]"
            " or test_ketchup_rom --cache-cold|--cache-warm EXE EU_ROM JP_ROM TEST_CACHE_DIRECTORY");
        std::cout << "Cartridge identity, composition, source isolation and persistent cache checks passed.\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#include "ketchup_advance_rom.h"
#include "ketchup_cartridge_host.h"
#include "ketchup_cartridge_fixture.h"
#include <fcntl.h>
#include <io.h>
#include <fstream>
#include <iostream>

using namespace Ketchup;
using Bytes = std::vector<unsigned char>;
using Console = Advance::Console;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    throw std::runtime_error("Invalid Advance operation accepted");
}

static Advance::Identity Identity(const Advance::Profile &profile, const Bytes &source)
{
    const bool gba = profile.console == Console::GBA;
    const size_t start = gba ? 4 : 0x7FC0, length = gba ? 0xBC : 0x20;
    return {profile, start, {source.begin() + start, source.begin() + start + length},
        gba && Advance::Flash1M(source)};
}

static void Checksums(Bytes &bytes)
{
    bytes[0x7FD7] = static_cast<unsigned char>(std::countr_zero(bytes.size()) - 10);
    const auto sum = SNES::Checksum(bytes);
    bytes[0x7FDC] = static_cast<unsigned char>(sum ^ 0xFF);
    bytes[0x7FDD] = static_cast<unsigned char>((sum >> 8) ^ 0xFF);
    bytes[0x7FDE] = static_cast<unsigned char>(sum);
    bytes[0x7FDF] = static_cast<unsigned char>(sum >> 8);
}

static Bytes Source(const Advance::Profile &profile)
{
    Bytes bytes(profile.size);
    for (size_t at = 0; at < bytes.size(); ++at) bytes[at] = static_cast<unsigned char>(at * 37 + at / 4096);
    if (profile.console == Console::SNES)
    {
        std::fill_n(bytes.begin() + 0x7FC0, 0x40, static_cast<unsigned char>(0));
        std::fill_n(bytes.begin() + 0x7FC0, 20, static_cast<unsigned char>(' '));
        bytes[0x7FD5] = 0x30;
        bytes[0x7FFD] = 0x80;
        bytes[0xFFC0] = 0;
        bytes[bytes.size() / 2 + 0x7FC0] = 0;
        Checksums(bytes);
    }
    return bytes;
}

static Bytes Grow(const Bytes &source, Console console)
{
    auto target = source;
    target.insert(target.end(), source.begin(), source.end());
    if (console == Console::SNES)
    {
        target[source.size() + 0x7FC0] = 0;
        Checksums(target);
    }
    return target;
}

static Bytes Bps(const Bytes &source, const Bytes &target)
{
    return KetchupCartridgeTests::Bps(source, target, [&](size_t at) { return at % source.size(); });
}

struct Fixture
{
    Bytes source;
    Advance::Identity identity;
    std::map<std::filesystem::path, Bytes> assets;

    explicit Fixture(const Advance::Profile &profile) : source(Source(profile)), identity(Identity(profile, source)) {}

    Packages::Package Package(const std::string &id, Bytes patch, const std::string &format = "bps")
    {
        const auto root = std::filesystem::absolute(std::filesystem::path("advance-fixtures") / id);
        const auto file = id + "." + format;
        const auto hash = Sha256Of(source);
        Packages::Json manifest {{"version", 1}, {"id", id}, {"mod_version", "1.0"}, {"enabled", true},
            {"target", {{"backend", identity.profile.Backend()}, {"game", identity.profile.game},
                {"source_sha256", hash}, {"baseline_sha256", hash}}},
            {"requires", Packages::Json::array()}, {"resources", Packages::Json::array()},
            {"patches", Packages::Json::array({{{"format", format}, {"file", file}, {"sha256", Sha256Of(patch)}}})}};
        assets[root / file] = std::move(patch);
        const auto text = manifest.dump();
        return Packages::Parse(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()),
            root / "ketchup.json");
    }

    Packages::Inputs Inputs(std::vector<Packages::Package> packages)
    {
        const auto hash = Sha256Of(source);
        return Packages::Load(std::move(packages),
            {std::string(identity.profile.Backend()), std::string(identity.profile.game), hash, hash},
            [&](const auto &path) { return assets.at(path); });
    }
};

static void TestProfiles()
{
    for (const auto &profile : Advance::Profiles)
    {
        Require(NormalizeSha256(std::string(profile.sourceSha256)).size() == 64, "Invalid profile SHA-256");
        Fixture fixture(profile);
        const auto &source = fixture.source;
        const auto &identity = fixture.identity;
        identity.CheckOutput(source);
        Reject([&] { Advance::Identify(source, profile.console); });
        auto fixed = source;
        fixed[0x4010] ^= 0x40;
        const auto a = fixture.Package("fixed", Bps(source, fixed));
        const auto b = fixture.Package("other", KetchupCartridgeTests::Ips(0x4011, 0x5A), "ips");
        auto expected = fixed;
        expected[0x4011] = 0x5A;
        Require(Advance::Compile(fixture.Inputs({a, b}), source, identity) == expected, "Fixed-size composition changed");
        const auto conflict = fixture.Package("conflict", KetchupCartridgeTests::Ips(0x4010, fixed[0x4010] ^ 1), "ips");
        Reject([&] { Advance::Compile(fixture.Inputs({a, conflict}), source, identity); });
        const auto grown = Grow(source, profile.console);
        const auto patch = Bps(source, grown);
        Require(patch.size() < 64, "Doubled cartridge requires 64 or more BPS bytes");
        const auto growth = fixture.Package("growth", patch);
        Require(Advance::Compile(fixture.Inputs({growth}), source, identity) == grown, "Cartridge doubling changed");
        Reject([&] { Advance::Compile(fixture.Inputs({growth, b}), source, identity); });
        auto invalid = grown;
        invalid.pop_back();
        Reject([&] { identity.CheckOutput(invalid); });
        invalid = grown;
        invalid.resize(identity.Limit() + 4);
        Reject([&] { identity.CheckOutput(invalid); });
        invalid = grown;
        invalid.resize(source.size() / 2);
        Reject([&] { identity.CheckOutput(invalid); });
        invalid = grown;
        invalid[identity.headerStart] ^= 1;
        Reject([&] { identity.CheckOutput(invalid); });
        if (profile.console == Console::SNES)
        {
            invalid = grown;
            invalid[0x4000] ^= 1;
            Reject([&] { identity.CheckOutput(invalid); });
            invalid = grown;
            std::copy_n(source.begin() + 0x7FC0, 0x40, invalid.begin() + source.size() + 0x7FC0);
            Checksums(invalid);
            Reject([&] { identity.CheckOutput(invalid); });
            invalid = grown;
            std::copy_n(source.begin() + 0x7FC0, 0x40, invalid.begin() + 0xFFC0);
            Checksums(invalid);
            Reject([&] { identity.CheckOutput(invalid); });
        }
        else
        {
            invalid = grown;
            std::copy_n("FLASH1M_V", 9, invalid.begin() + source.size());
            Reject([&] { identity.CheckOutput(invalid); });
            const auto saveChange = fixture.Package("save-change", Bps(source, invalid));
            Reject([&] { Advance::Compile(fixture.Inputs({saveChange}), source, identity); });
            auto entry = source;
            entry[0] ^= 1;
            identity.CheckOutput(entry);
        }
        auto inputs = fixture.Inputs({a});
        inputs.packages[0].backend = "wrong-backend";
        Reject([&] { Advance::Compile(inputs, source, identity); });
        inputs = fixture.Inputs({a});
        inputs.packages[0].nativeTrapBanks.emplace();
        Reject([&] { Advance::Compile(inputs, source, identity); });
        auto mismatch = a;
        mismatch.baselineSha256 = std::string(64, '0');
        Reject([&] { fixture.Inputs({mismatch}); });
    }
}

static void TestFlashDetection()
{
    Bytes bytes(64);
    std::copy_n("FLASH1M_V", 9, bytes.begin() + 1);
    Require(!Advance::Flash1M(bytes), "Unaligned FLASH1M marker detected");
    std::fill(bytes.begin(), bytes.end(), static_cast<unsigned char>(0));
    std::copy_n("FLASH1M_V", 9, bytes.begin() + 48);
    Require(!Advance::Flash1M(bytes), "Unscanned FLASH1M tail detected");
    std::copy_n("FLASH1M_V", 9, bytes.begin() + 44);
    Require(Advance::Flash1M(bytes), "Last native FLASH1M candidate was missed");
}

static void Write(const std::filesystem::path &path, const Bytes &bytes)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    Require(static_cast<bool>(file), "Could not write cache fixture");
}

static void TestCache()
{
    for (const auto console : {Console::GBA, Console::SNES})
    {
        const auto profile = std::find_if(Advance::Profiles.begin(), Advance::Profiles.end(),
            [&](const auto &entry) { return entry.console == console; });
        Fixture fixture(*profile);
        const auto grown = Grow(fixture.source, console);
        const auto inputs = fixture.Inputs({fixture.Package("cache", Bps(fixture.source, grown))});
        const auto directory = std::filesystem::temp_directory_path()
            / ("ketchup-advance-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
        auto cleanup = [](DWORD) { throw std::runtime_error("Cache cleanup failed"); };
        const auto cold = Advance::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup);
        const auto warm = Advance::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup);
        Require(!cold.hit && warm.hit && cold.image == grown && warm.image == grown, "Cold/warm cache differs");
        const auto path = directory / (Advance::CacheKey(inputs) + ".ktcart");
        auto bytes = Packages::ReadBytes(path);
        bytes.back() ^= 1;
        Write(path, bytes);
        Reject([&] { Advance::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup); });
        auto invalid = grown;
        if (console == Console::GBA) std::copy_n("FLASH1M_V", 9, invalid.begin() + fixture.source.size());
        else
        {
            std::copy_n(invalid.begin() + 0x7FC0, 0x40, invalid.begin() + fixture.source.size() + 0x7FC0);
            Checksums(invalid);
        }
        const auto digest = Sha256Of(invalid);
        std::copy(digest.begin(), digest.end(), bytes.begin() + 72);
        std::copy(invalid.begin(), invalid.end(), bytes.begin() + 136);
        Write(path, bytes);
        Reject([&] { Advance::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup); });
        std::filesystem::remove(path);
        std::filesystem::remove(directory);
    }
}

static void TestConstruction()
{
    using Prepared = CartridgeHost::Prepared;
    Bytes source(16, 0x33), retained;
    int calls = 0, rejected = 0, reported = 0, machine = 0;
    auto reject = [&](const char *) { ++rejected; };
    auto report = [&](void *result, const Prepared &prepared) {
        Require(result == &machine && prepared.image.size() == 32, "Publication report changed");
        ++reported;
    };
    auto create = [&](const unsigned char *image, uint32_t length) -> void * {
        ++calls;
        retained.assign(image, image + length);
        return &machine;
    };
    auto prepare = []() -> std::optional<Prepared> { return Prepared {Bytes(32, 0x55), "prepared", 16}; };
    Require(CartridgeHost::Construct(source.data(), 16, prepare, create, reject, report) == &machine
        && calls == 1 && !rejected && reported == 1 && retained == Bytes(32, 0x55),
        "Prepared image did not survive native copying");
    auto original = [&](const unsigned char *image, uint32_t length) -> void * {
        Require(image == source.data() && length == source.size(), "Original source/length changed");
        return create(image, length);
    };
    CartridgeHost::Construct(source.data(), 16, [] { return std::optional<Prepared> {}; }, original, reject, report);
    Require(calls == 2 && reported == 1, "No-package path did not call the original exactly once");
    for (int kind = 0; kind < 5; ++kind)
    {
        auto fail = [&]() -> std::optional<Prepared> {
            switch (kind)
            {
                case 0: throw std::invalid_argument("Invalid package");
                case 1: throw std::runtime_error("Preparation failed");
                case 2: throw std::bad_alloc();
                case 3: (void)Packages::Json::parse("{"); return {};
                default: throw std::out_of_range("Bad geometry");
            }
        };
        CartridgeHost::Construct(source.data(), 16, fail, original, reject, report);
    }
    Require(calls == 7 && rejected == 5 && reported == 1, "Rejected preparation did not preserve original loading");
    bool propagated = false;
    try
    {
        CartridgeHost::Construct(source.data(), 16, prepare,
            [&](const unsigned char *, uint32_t) -> void * { ++calls; throw std::runtime_error("Native failure"); },
            reject, report);
    }
    catch (const std::runtime_error &error) { propagated = std::string_view(error.what()) == "Native failure"; }
    Require(propagated && calls == 8 && rejected == 5 && reported == 1, "Native failure was caught or retried");
    CartridgeHost::Construct(source.data(), 16, prepare,
        [&](const unsigned char *, uint32_t) -> void * { ++calls; return nullptr; }, reject,
        [&](void *result, const Prepared &) { Require(!result, "Native null result changed"); ++reported; });
    Require(calls == 9 && rejected == 5 && reported == 2, "Native null result was retried or not reported");
}

static void CompileProof(std::string_view backend, std::string_view mode)
{
    Require(mode == "baseline" || mode == "fixed" || mode == "grown", "Unknown proof mode");
    const auto profile = std::find_if(Advance::Profiles.begin(), Advance::Profiles.end(),
        [&](const auto &entry) { return entry.Backend() == backend; });
    Require(profile != Advance::Profiles.end(), "Unknown proof backend");
    Require(_setmode(_fileno(stdin), _O_BINARY) != -1 && _setmode(_fileno(stdout), _O_BINARY) != -1,
        "Could not select binary proof pipes");
    Fixture fixture(*profile);
    fixture.source.resize(Advance::ImageLimit + 1);
    std::cin.read(reinterpret_cast<char *>(fixture.source.data()), static_cast<std::streamsize>(fixture.source.size()));
    Require(std::cin.eof() && !std::cin.bad(), "Proof input exceeds the limit or could not be read");
    fixture.source.resize(static_cast<size_t>(std::cin.gcount()));
    fixture.identity = Advance::Identify(fixture.source, profile->console);
    auto target = fixture.source;
    if (mode == "fixed") target[0x4010] ^= 0x40;
    if (mode == "grown") target = Grow(fixture.source, profile->console);
    const auto patch = Bps(fixture.source, target);
    Require(patch.size() < 64, "Actual-source patch exceeds the compact proof bound");
    const auto inputs = fixture.Inputs({fixture.Package("compile-proof", patch)});
    const auto image = Advance::Compile(inputs, fixture.source, fixture.identity);
    Require(image == target, "Actual-source compiler output differs");
    std::cout.write(reinterpret_cast<const char *>(image.data()), static_cast<std::streamsize>(image.size()));
    Require(static_cast<bool>(std::cout), "Could not write compiled proof");
    std::cerr << patch.size() << " BPS bytes\n";
}

int main(int argc, char **argv) try
{
    if (argc == 4 && std::string_view(argv[1]) == "--compile-proof")
    {
        CompileProof(argv[2], argv[3]);
        return 0;
    }
    Require(argc == 1, "Use no arguments or --compile-proof backend baseline|fixed|grown");
    TestProfiles();
    TestFlashDetection();
    TestCache();
    TestConstruction();
    std::cout << "All 12 Advance profiles: composition, conflicts, compact doubling, save policy, cache and construction passed.\n";
    return 0;
}
catch (const std::exception &error)
{
    std::cerr << "Advance test failure: " << error.what() << '\n';
    return 1;
}

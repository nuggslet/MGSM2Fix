#pragma once

#include "ketchup_cartridge_host.h"
#include "ketchup_cartridge_memory.h"
#include "ketchup_cartridge_fixture.h"
#include <fcntl.h>
#include <io.h>
#include <fstream>
#include <iostream>

using namespace Ketchup;
namespace Ann = TestedCollection;
using Bytes = std::vector<unsigned char>;
using Console = Ann::Console;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    throw std::runtime_error("Invalid Anniversary operation accepted");
}

static Ann::Identity Identity(const Ann::Profile &profile, const Bytes &source)
{
    const auto console = profile.console;
    const size_t start = console == Console::NES ? 0 : console == Console::GB ? 0x100
        : console == Console::SNES ? 0x7FC0 : 0x100;
    const size_t size = console == Console::NES ? 16 : console == Console::GB ? 0x50
        : console == Console::SNES ? 0x20 : 0x100;
    return {profile, start, {source.begin() + start, source.begin() + start + size}};
}

static void Checksums(Bytes &bytes, Console console)
{
    if (console == Console::GB)
    {
        bytes[0x148] = static_cast<unsigned char>(std::countr_zero(bytes.size()) - 15);
        bytes[0x14D] = Cartridges::HeaderChecksum(bytes);
        const auto sum = Cartridges::GlobalChecksum(bytes);
        bytes[0x14E] = static_cast<unsigned char>(sum >> 8);
        bytes[0x14F] = static_cast<unsigned char>(sum);
    }
    if (console == Console::SNES)
    {
        bytes[0x7FD7] = static_cast<unsigned char>(std::countr_zero(bytes.size()) - 10);
        const auto sum = SNES::Checksum(bytes);
        bytes[0x7FDC] = static_cast<unsigned char>(sum ^ 0xFF);
        bytes[0x7FDD] = static_cast<unsigned char>((sum >> 8) ^ 0xFF);
        bytes[0x7FDE] = static_cast<unsigned char>(sum);
        bytes[0x7FDF] = static_cast<unsigned char>(sum >> 8);
    }
    if (console == Console::MD)
    {
        const auto end = bytes.size() - 1;
        for (size_t at = 0; at < 4; ++at) bytes[0x1A4 + at] = static_cast<unsigned char>(end >> (24 - at * 8));
        const auto sum = CollectionCartridges::MDChecksum(bytes);
        bytes[0x18E] = static_cast<unsigned char>(sum >> 8);
        bytes[0x18F] = static_cast<unsigned char>(sum);
    }
}

static Bytes Source(const Ann::Profile &profile)
{
    Bytes bytes(profile.size);
    for (size_t at = 0; at < bytes.size(); ++at) bytes[at] = static_cast<unsigned char>(at * 37 + at / 4096);
    const auto identity = Identity(profile, bytes);
    std::fill_n(bytes.begin() + identity.headerStart, identity.header.size(), static_cast<unsigned char>(0));
    if (profile.console == Console::NES)
    {
#ifdef KETCHUP_CUSTOM_NES_HEADER
        KETCHUP_CUSTOM_NES_HEADER(bytes, profile);
#else
        std::copy_n("NES\x1A", 4, bytes.begin());
        const bool large = profile.size == 393232, chr = profile.size != 131088;
        bytes[4] = large ? 16 : 8;
        bytes[5] = chr ? 16 : 0;
        const unsigned mapper = profile.game == "simons-quest-nes-us" ? 1
            : profile.game == "super-contra-nes-jp" || profile.game == "super-c-nes-us"
                || profile.game == "probotector-ii-nes-eu" ? 4
            : large ? (profile.game.ends_with("-jp") ? 24 : 5) : chr ? 23 : 2;
        bytes[6] = static_cast<unsigned char>(mapper << 4);
        bytes[7] = static_cast<unsigned char>(mapper & 0xF0);
#endif
    }
    if (profile.console == Console::GB) bytes[0x147] = 1;
    if (profile.console == Console::SNES)
    {
        std::fill_n(bytes.begin() + 0x7FC0, 20, static_cast<unsigned char>(' '));
        bytes[0x7FFC] = 0;
        bytes[0x7FFD] = 0x80;
        bytes[0xFFC0] = 0;
        bytes[bytes.size() / 2 + 0x7FC0] = 0;
        bytes[0x7FD5] = profile.forceLoROM ? 0x53 : 0;
    }
    if (profile.console == Console::MD) std::copy_n("SEGA", 4, bytes.begin() + 0x100);
    Checksums(bytes, profile.console);
    return bytes;
}

static Bytes Grow(const Bytes &source, const Ann::Identity &identity)
{
    auto target = source;
    if (identity.profile.console == Console::NES)
    {
        const size_t prg = size_t{source[4]} * 0x4000;
        target.insert(target.begin() + 16 + prg, source.begin() + 16, source.begin() + 16 + prg);
        target[4] *= 2;
    }
    else
    {
        target.insert(target.end(), source.begin(), source.end());
        if (identity.profile.console == Console::SNES) target[source.size() + 0x7FC0] = 0;
        Checksums(target, identity.profile.console);
    }
    return target;
}

static Bytes Bps(const Bytes &source, const Bytes &target, Console console)
{
    const size_t prg = console == Console::NES ? size_t{source[4]} * 0x4000 : 0;
    auto mapped = [&](size_t at) {
        if (target.size() == source.size()) return at;
        if (console != Console::NES) return at % source.size();
        return at < 16 + prg ? at : at - prg;
    };
    return KetchupCartridgeTests::Bps(source, target, mapped);
}

static Bytes Ips(uint32_t offset, unsigned char value)
{
    return KetchupCartridgeTests::Ips(offset, value);
}

struct Fixture
{
    Bytes source;
    Ann::Identity identity;
    std::map<std::filesystem::path, Bytes> assets;

    explicit Fixture(const Ann::Profile &profile) : source(Source(profile)), identity(Identity(profile, source)) {}

    Packages::Package Package(const std::string &id, Bytes patch, const std::string &format = "bps")
    {
        const auto root = std::filesystem::absolute(std::filesystem::path("anniversary-fixtures") / id);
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
    for (const auto &profile : Ann::Profiles)
    {
        Fixture fixture(profile);
        const auto &source = fixture.source;
        const auto &identity = fixture.identity;
        identity.CheckOutput(source);
        Reject([&] { Ann::Identify(source, profile.console); });
        auto fixed = source;
        fixed[0x4010] ^= 0x40;
        const auto a = fixture.Package("fixed", Bps(source, fixed, profile.console));
        const auto b = fixture.Package("other", Ips(0x4011, 0x5A), "ips");
        auto expected = fixed;
        expected[0x4011] = 0x5A;
        Require(Ann::Compile(fixture.Inputs({a, b}), source, identity) == expected, "Fixed-size composition changed");
        const auto conflict = fixture.Package("conflict", Ips(0x4010, fixed[0x4010] ^ 1), "ips");
        Reject([&] { Ann::Compile(fixture.Inputs({a, conflict}), source, identity); });
        const auto grown = Grow(source, identity);
        const auto patch = Bps(source, grown, profile.console);
        Require(patch.size() < 64, "Doubled cartridge requires 64 or more BPS bytes");
        const auto growth = fixture.Package("growth", patch);
        if (profile.fixedSize)
            Reject([&] { Ann::Compile(fixture.Inputs({growth}), source, identity); });
        else
            Require(Ann::Compile(fixture.Inputs({growth}), source, identity) == grown, "Cartridge doubling changed");
        Reject([&] { Ann::Compile(fixture.Inputs({growth, b}), source, identity); });
        auto invalid = grown;
        invalid.pop_back();
        Reject([&] { identity.CheckOutput(invalid); });
        invalid = grown;
        invalid[identity.headerStart + (profile.console == Console::NES ? 6 : 0)] ^= 1;
        Reject([&] { identity.CheckOutput(invalid); });
        if (profile.console != Console::NES)
        {
            invalid = grown;
            invalid[0x4000] ^= 1;
            Reject([&] { identity.CheckOutput(invalid); });
        }
        if (profile.console == Console::SNES)
        {
            invalid = grown;
            std::copy_n(source.begin() + 0x7FC0, 0x40, invalid.begin() + source.size() + 0x7FC0);
            Checksums(invalid, Console::SNES);
            const auto ambiguous = fixture.Package("ambiguous", Bps(source, invalid, Console::SNES));
            if (profile.forceLoROM)
            {
                identity.CheckOutput(invalid);
                Require(Ann::Compile(fixture.Inputs({ambiguous}), source, identity) == invalid,
                    "Forced LoROM publication was incorrectly autodetected");
            }
            else
            {
                Reject([&] { identity.CheckOutput(invalid); });
                Reject([&] { Ann::Compile(fixture.Inputs({ambiguous}), source, identity); });
            }
        }
        auto badAction = a;
        badAction.backend = "wrong-backend";
        auto inputs = fixture.Inputs({a});
        inputs.packages = {badAction};
        Reject([&] { Ann::Compile(inputs, source, identity); });
        auto mismatch = a;
        mismatch.sourceSha256 = std::string(64, '0');
        Reject([&] { fixture.Inputs({mismatch}); });
    }
}

static void TestCache()
{
    Fixture fixture(Ann::Profiles[0]);
    const auto grown = Grow(fixture.source, fixture.identity);
    const auto inputs = fixture.Inputs({fixture.Package("cache", Bps(fixture.source, grown, Console::NES))});
    const auto directory = std::filesystem::temp_directory_path()
        / ("ketchup-anniversary-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    auto cleanup = [](DWORD) { throw std::runtime_error("Cache cleanup failed"); };
    const auto cold = Ann::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup);
    const auto warm = Ann::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup);
    Require(!cold.hit && warm.hit && cold.image == grown && warm.image == grown, "Cold/warm cache differs");
    const auto path = directory / (Ann::CacheKey(inputs) + ".ktcart");
    auto bytes = Packages::ReadBytes(path);
    bytes.back() ^= 1;
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        Require(static_cast<bool>(file), "Could not write corrupt cache fixture");
    }
    Reject([&] { Ann::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup); });
    std::filesystem::remove(path);
    std::filesystem::remove(directory);
}

static void TestReader()
{
    using namespace CartridgeMemory;
    Bytes source(4096), image(8192);
    for (size_t buffered : {size_t{0}, size_t{1024}, source.size()})
    {
        Reader original {};
        original.buffer = source.data();
        original.capacity = source.size();
        original.available = buffered;
        original.block = source.data();
        original.remaining = source.size() - buffered;
        auto *slot = &original;
        {
            Binding binding(slot, image, source.size());
            Require(slot != &original && slot->available == image.size() && original.position == source.size()
                && !original.available && !original.remaining, "Source reader was not consumed exactly once");
            Require(!binding.Consumed(), "Unread replacement reported consumed");
            slot->available = 0;
            Require(binding.Consumed(), "Complete load reported incomplete");
        }
        Require(slot == &original, "Reader identity was not restored");
    }
    Reader invalid {};
    auto *slot = &invalid;
    Reject([&] { Binding binding(slot, image, source.size()); });
    Require(slot == &invalid && invalid.position == 0, "Invalid binding changed the source reader");
    invalid.buffer = source.data();
    invalid.capacity = invalid.available = source.size();
    try
    {
        Binding binding(slot, image, source.size());
        throw std::runtime_error("Injected native failure");
    }
    catch (const std::runtime_error &) {}
    Require(slot == &invalid, "Native exception left a dangling replacement reader");
}

#if defined(_MSC_VER) && defined(_M_IX86)
static __declspec(naked) int PeekStub()
{
    __asm
    {
        mov eax, [esp + 4]
        mov [eax], ecx
        mov eax, edx
        ret
    }
}

static void TestPeekABI()
{
    CartridgeMemory::Reader reader {};
    const unsigned char *output = nullptr;
    for (int count = 1; count <= 64; ++count)
        Require(CartridgeHost::PeekCallerClean(reinterpret_cast<uintptr_t>(&PeekStub),
            &reader, static_cast<uint32_t>(count), &output) == count
            && output == reinterpret_cast<const unsigned char *>(&reader),
            "Private archive peek corrupted its registers or caller stack");
}
#endif

static void NativeProof(std::string_view backend, std::string_view mode)
{
    Require(mode == "baseline" || mode == "fixed" || mode == "grown", "Unknown proof mode");
    const auto profile = std::find_if(Ann::Profiles.begin(), Ann::Profiles.end(),
        [&](const auto &entry) { return entry.Backend() == backend; });
    Require(profile != Ann::Profiles.end(), "Unknown proof backend");
    Require(_setmode(_fileno(stdin), _O_BINARY) != -1 && _setmode(_fileno(stdout), _O_BINARY) != -1,
        "Could not select binary proof pipes");
    Fixture fixture(*profile);
    fixture.source.resize(Ann::ImageLimit + 1);
    std::cin.read(reinterpret_cast<char *>(fixture.source.data()), static_cast<std::streamsize>(fixture.source.size()));
    Require(std::cin.eof() && !std::cin.bad(), "Native proof input exceeds the limit or could not be read");
    fixture.source.resize(static_cast<size_t>(std::cin.gcount()));
    fixture.identity = Ann::Identify(fixture.source, profile->console);
    auto target = fixture.source;
    if (mode == "fixed") target[0x4010] ^= 0x40;
    if (mode == "grown") target = Grow(fixture.source, fixture.identity);
    const auto patch = Bps(fixture.source, target, profile->console);
    Require(patch.size() < 64, "Real-source patch exceeds the compact proof bound");
    const auto inputs = fixture.Inputs({fixture.Package("native-proof", patch)});
    const auto image = Ann::Compile(inputs, fixture.source, fixture.identity);
    Require(image == target, "Real-source compiler output differs");
    std::cout.write(reinterpret_cast<const char *>(image.data()), static_cast<std::streamsize>(image.size()));
    Require(static_cast<bool>(std::cout), "Could not write compiled proof");
    std::cerr << patch.size() << " BPS bytes\n";
}

int main(int argc, char **argv) try
{
    if (argc == 4 && std::string_view(argv[1]) == "--compile-proof")
    {
        NativeProof(argv[2], argv[3]);
        return 0;
    }
    Require(argc == 1, "Use no arguments or --compile-proof backend baseline|fixed|grown");
#ifdef KETCHUP_EXTRA_COLLECTION_CHECKS
    KETCHUP_EXTRA_COLLECTION_CHECKS;
#endif
#if defined(_MSC_VER) && defined(_M_IX86)
    TestPeekABI();
#endif
    TestProfiles();
    TestCache();
    TestReader();
    std::cout << Ann::CompilerVersion << ": all " << Ann::Profiles.size()
        << " profiles passed composition, conflicts, compact doubling, cache and reader lifetime checks.\n";
    return 0;
}
catch (const std::exception &error)
{
    std::cerr << Ann::CompilerVersion << " test failure: " << error.what() << '\n';
    return 1;
}

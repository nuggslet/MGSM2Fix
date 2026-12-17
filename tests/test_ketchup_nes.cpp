#include "ketchup_nes_rom.h"
#include "ketchup_cartridge_memory.h"
#include <xdelta3.h>
#include <fstream>
#include <fcntl.h>
#include <io.h>
#include <iostream>

using namespace Ketchup;
using Bytes = std::vector<unsigned char>;
using Json = Packages::Json;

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
    throw std::runtime_error("Invalid NES operation accepted");
}

static Bytes Rom(bool chr = false)
{
    Bytes bytes(16 + 0x20000 + (chr ? 0x20000 : 0));
    for (size_t at = 16; at < bytes.size(); ++at) bytes[at] = static_cast<unsigned char>(at * 37 + at / 4096);
    std::copy_n("NES\x1A", 4, bytes.begin());
    bytes[4] = 8;
    bytes[5] = chr ? 16 : 0;
    bytes[6] = chr ? 0x12 : 0x23;
    return bytes;
}

static NES::Identity Identity(const Bytes &source)
{
    NES::Identity identity {NES::Profiles[0], {}};
    std::copy_n(source.begin(), 16, identity.header.begin());
    return identity;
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

static Bytes Bps(const Bytes &source, const Bytes &target, bool growth = false)
{
    Bytes bytes {'B', 'P', 'S', '1'};
    Number(bytes, source.size());
    Number(bytes, target.size());
    Number(bytes, 0);
    if (growth)
    {
        Number(bytes, (15 << 2) | 1);
        bytes.insert(bytes.end(), target.begin(), target.begin() + 16);
        Number(bytes, (uint64_t{0x20000 - 1} << 2) | 0);
        Number(bytes, (uint64_t{0x20000 - 1} << 2) | 2);
        Number(bytes, 16 << 1);
        if (source.size() > 0x20010)
        {
            Number(bytes, (uint64_t{source.size() - 0x20010 - 1} << 2) | 2);
            Number(bytes, 0);
        }
    }
    else
    {
        Number(bytes, (uint64_t{target.size() - 1} << 2) | 1);
        bytes.insert(bytes.end(), target.begin(), target.end());
    }
    Little(bytes, Crc32(source));
    Little(bytes, Crc32(target));
    Little(bytes, Crc32(bytes));
    return bytes;
}

static Bytes Flat(uint32_t offset, unsigned char value, bool wide = false)
{
    const std::string magic = wide ? "IPS32" : "PATCH", end = wide ? "EEOF" : "EOF";
    Bytes bytes(magic.begin(), magic.end());
    for (size_t at = wide ? 4 : 3; at; --at)
        bytes.push_back(static_cast<unsigned char>(offset >> ((at - 1) * 8)));
    bytes.insert(bytes.end(), {0, 1, value});
    bytes.insert(bytes.end(), end.begin(), end.end());
    return bytes;
}

static Bytes Ppf(uint32_t offset, unsigned char value)
{
    Bytes bytes(60);
    std::copy_n("PPF30", 5, bytes.begin());
    bytes[5] = 2;
    Little(bytes, offset);
    Little(bytes, 0);
    bytes.insert(bytes.end(), {1, value});
    return bytes;
}

static Bytes Xdelta(const Bytes &source, const Bytes &target)
{
    Bytes bytes(source.size() + target.size() + 65536);
    usize_t size = 0;
    Require(xd3_encode_memory(target.data(), static_cast<usize_t>(target.size()), source.data(),
        static_cast<usize_t>(source.size()), bytes.data(), &size, static_cast<usize_t>(bytes.size()),
        XD3_SEC_LZMA) == 0, "NES xdelta fixture encoding failed");
    bytes.resize(static_cast<size_t>(size));
    return bytes;
}

struct Fixture
{
    Bytes source = Rom();
    NES::Identity identity = Identity(source);
    std::map<std::filesystem::path, Bytes> assets;

    Packages::Package Package(const std::string &id, const std::string &format, Bytes patch)
    {
        const auto root = std::filesystem::absolute(std::filesystem::path("nes-fixtures") / id);
        const auto file = id + "." + format;
        Json manifest {{"version", 1}, {"id", id}, {"mod_version", "1.0"}, {"enabled", true},
            {"target", {{"backend", "nes-rom"}, {"game", identity.profile.game},
                {"source_sha256", Sha256Of(source)}, {"baseline_sha256", Sha256Of(source)}}},
            {"requires", Json::array()}, {"resources", Json::array()},
            {"patches", Json::array({{{"format", format}, {"file", file}, {"sha256", Sha256Of(patch)}}})}};
        assets[root / file] = std::move(patch);
        const auto text = manifest.dump();
        return Packages::Parse(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()),
            root / "ketchup.json");
    }

    Packages::Inputs Inputs(std::vector<Packages::Package> packages)
    {
        return Packages::Load(std::move(packages),
            {"nes-rom", std::string(identity.profile.game), Sha256Of(source), Sha256Of(source)},
            [&](const auto &path) { return assets.at(path); });
    }
};

static void TestLayout()
{
    for (const bool chr : {false, true})
    {
        const auto source = Rom(chr);
        const auto identity = Identity(source);
        const auto layout = NES::ValidateImage(source);
        Require(layout.prg == 0x20000 && layout.chr == (chr ? 0x20000u : 0), "NES layout decoded incorrectly");
        identity.CheckOutput(source);
        Reject([&] { NES::Identify(source); });
        for (size_t at = 0; at < 16; ++at)
        {
            auto invalid = source;
            invalid[at] ^= 1;
            Reject([&] { identity.CheckOutput(invalid); });
        }
        auto invalid = source;
        invalid.push_back(0);
        Reject([&] { NES::ValidateImage(invalid); });
        invalid.resize(15);
        Reject([&] { NES::ValidateImage(invalid); });
    }
    auto jp = Rom();
    jp[7] = 8;
    jp[8] = 0x20;
    jp[11] = 7;
    jp[15] = 1;
    NES::ValidateImage(jp);
    jp[9] = 1;
    Reject([&] { NES::ValidateImage(jp); });
}

static void TestMapperChange()
{
    for (const bool chr : {false, true})
    {
        const auto source = Rom(chr);
        const auto identity = Identity(source);
        auto mmc3 = source;
        mmc3[6] = 0x41;
        identity.CheckOutput(mmc3);
        auto invalid = mmc3;
        invalid[6] |= 0x08;
        Reject([&] { identity.CheckOutput(invalid); });
        invalid = mmc3;
        invalid[5] ^= 1;
        Reject([&] { identity.CheckOutput(invalid); });
        for (const int mapper : {0x01, 0x51, 0x71})
        {
            invalid = source;
            invalid[6] = static_cast<unsigned char>(mapper);
            Reject([&] { identity.CheckOutput(invalid); });
        }
        invalid = source;
        invalid[6] ^= 0x01;
        Reject([&] { identity.CheckOutput(invalid); });
        invalid = source;
        invalid[6] = chr ? 0x21 : 0x11;
        if (chr) Reject([&] { identity.CheckOutput(invalid); });
        else identity.CheckOutput(invalid);
    }

    auto jp = Rom();
    jp[7] = 8;
    jp[8] = 0x20;
    const auto identity = Identity(jp);
    auto mmc3 = jp;
    mmc3[6] = 0x41;
    mmc3[8] = 0x00;
    identity.CheckOutput(mmc3);
    mmc3[7] = 0;
    Reject([&] { identity.CheckOutput(mmc3); });

    Fixture fixture;
    const auto mapper = fixture.Package("mmc3", "ips", Flat(6, 0x41));
    auto target = fixture.source;
    target[6] = 0x41;
    Require(NES::Compile(fixture.Inputs({mapper}), fixture.source, fixture.identity) == target,
        "NES mapper-changing package was not compiled");
    const auto other = fixture.Package("other", "ips", Flat(0x4000, fixture.source[0x4000]));
    Reject([&] { NES::Compile(fixture.Inputs({mapper, other}), fixture.source, fixture.identity); });
    Require(NES::Compile(fixture.Inputs({other}), fixture.source, fixture.identity) == fixture.source,
        "Unchanged NES mapper package was rejected");
}

static void TestCompilation()
{
    Fixture fixture;
    auto first = fixture.source;
    first[0x4000] ^= 1;
    auto second = first;
    second.back() ^= 2;
    const auto bps = fixture.Package("first", "bps", Bps(fixture.source, first));
    auto sequence = bps;
    const auto delta = fixture.Package("second", "xdelta", Xdelta(first, second));
    sequence.patches.push_back(delta.patches[0]);
    Require(NES::Compile(fixture.Inputs({sequence}), fixture.source, fixture.identity) == second,
        "NES actions did not decode in order");
    for (const auto &format : {"ips", "ips32", "ppf3"})
    {
        const auto patch = fixture.Package(format, format, std::string_view(format) == "ppf3"
            ? Ppf(0x4000, first[0x4000]) : Flat(0x4000, first[0x4000], std::string_view(format) == "ips32"));
        Require(NES::Compile(fixture.Inputs({patch}), fixture.source, fixture.identity) == first,
            "NES flat patch format changed its byte offsets");
    }
    const auto same = fixture.Package("same", "ips", Flat(0x4000, first[0x4000]));
    const auto other = fixture.Package("other", "ips", Flat(0x4000, static_cast<unsigned char>(first[0x4000] ^ 3)));
    const auto independent = fixture.Package("independent", "ips", Flat(
        static_cast<uint32_t>(second.size() - 1), second.back()));
    Require(NES::Compile(fixture.Inputs({bps, same, independent}), fixture.source, fixture.identity) == second,
        "NES compatible packages did not compose");
    Reject([&] { NES::Compile(fixture.Inputs({bps, other}), fixture.source, fixture.identity); });
    auto bad = bps;
    bad.sourceSha256 = std::string(64, '0');
    Reject([&] { fixture.Inputs({bad}); });
    bad = bps;
    bad.baselineSha256 = std::string(64, '0');
    Reject([&] { fixture.Inputs({bad}); });
    bad = bps;
    bad.backend = "gb-rom";
    Reject([&] { fixture.Inputs({bad}); });
    auto inputs = fixture.Inputs({bps});
    inputs.packages[0].nativeTrapBanks.emplace();
    Reject([&] { NES::Compile(inputs, fixture.source, fixture.identity); });
    for (const auto &target : {Bytes(first.begin(), first.end() - 1), Bytes(first.size() + 1)})
    {
        const auto resize = fixture.Package("resize", "bps", Bps(fixture.source, target));
        Reject([&] { NES::Compile(fixture.Inputs({resize}), fixture.source, fixture.identity); });
    }
}

static void TestGrowth()
{
    for (const bool chr : {false, true})
    {
        Fixture fixture;
        fixture.source = Rom(chr);
        fixture.identity = Identity(fixture.source);
        auto grown = fixture.source;
        grown.insert(grown.begin() + 0x20010, fixture.source.begin() + 16, fixture.source.begin() + 0x20010);
        grown[4] = 16;
        const auto bytes = Bps(fixture.source, grown, true);
        Require(bytes.size() < 64 && grown.size() - fixture.source.size() == 0x20000,
            "128 KiB PRG growth was not represented by a compact source-copy patch");
        const auto package = fixture.Package("growth", "bps", bytes);
        const auto output = NES::Compile(fixture.Inputs({package}), fixture.source, fixture.identity);
        Require(output == grown, "NES PRG growth did not preserve the shifted CHR region");
        const auto other = fixture.Package("other", "ips", Flat(0x4000, fixture.source[0x4000]));
        Reject([&] { NES::Compile(fixture.Inputs({package, other}), fixture.source, fixture.identity); });
        auto tooBig = grown;
        tooBig.insert(tooBig.begin() + 0x40010, 0x40000, 0);
        tooBig[4] = 32;
        const auto invalid = fixture.Package("too-big", "bps", Bps(fixture.source, tooBig));
        Reject([&] { NES::Compile(fixture.Inputs({invalid}), fixture.source, fixture.identity); });
        if (!chr)
        {
            // IPS writes past the end grow the image, zero-filling any gap, as other IPS patchers do.
            Bytes ips {'P', 'A', 'T', 'C', 'H', 0, 0, 4, 0, 1, 16, 0x04, 0x00, 0x0F, 0, 1, 0xA5, 'E', 'O', 'F'};
            auto expected = fixture.source;
            expected.resize(0x40010);
            expected[4] = 16;
            expected.back() = 0xA5;
            const auto loose = fixture.Package("ips-growth", "ips", ips);
            Require(NES::Compile(fixture.Inputs({loose}), fixture.source, fixture.identity) == expected,
                "IPS writes past the end did not grow the NES image");
        }
    }
}

static void TestCache()
{
    Fixture fixture;
    auto target = fixture.source;
    target[0x4000] ^= 1;
    const auto package = fixture.Package("cache", "bps", Bps(fixture.source, target));
    const auto inputs = fixture.Inputs({package});
    const auto directory = std::filesystem::temp_directory_path()
        / ("ketchup-nes-test-" + std::to_string(GetCurrentProcessId()));
    Require(!std::filesystem::exists(directory), "NES test cache already exists");
    const auto cleanup = [](DWORD) { throw std::runtime_error("NES pending-cache cleanup failed"); };
    const auto cold = NES::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup);
    const auto warm = NES::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup);
    Require(!cold.hit && warm.hit && cold.image == target && warm.image == target, "NES cold/warm cache differs");
    const auto path = directory / (NES::CacheKey(inputs) + ".ktnes");
    auto bytes = Packages::ReadBytes(path);
    bytes.back() ^= 1;
    const auto write = [&] {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    };
    write();
    Reject([&] { NES::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup); });
    bytes.back() ^= 1;
    bytes[136 + 6] ^= 0x01;
    const auto hash = Sha256Of(std::span<const unsigned char>(bytes).subspan(136));
    std::copy(hash.begin(), hash.end(), bytes.begin() + 72);
    write();
    Reject([&] { NES::BuildOrLoad(inputs, fixture.source, fixture.identity, directory, cleanup); });
    std::filesystem::remove(path);
    std::filesystem::remove(directory);
}

#ifdef _WIN64
static void TestReader()
{
    using namespace Ketchup::CartridgeMemory;
    const auto source = Rom();
    auto image = source;
    image.insert(image.end(), 0x20000, 0);
    for (const bool buffered : {false, true})
    {
        Reader original {};
        original.buffer = source.data();
        original.capacity = source.size();
        original.available = buffered ? source.size() : 0;
        original.block = source.data();
        original.remaining = buffered ? 0 : source.size();
        auto *slot = &original;
        {
            Binding binding(slot, image, source.size());
            Require(slot != &original && slot->buffer == image.data() && slot->available == image.size()
                && original.position == source.size(), "Native reader binding lost the original stream position");
            Require(!binding.Consumed(), "Unread NES image reported consumed");
            slot->available = 0;
            Require(binding.Consumed(), "Complete NES load was not observed");
        }
        Require(slot == &original && original.available == 0 && original.remaining == 0,
            "Native reader was not restored/consumed exactly once");
    }
    Reader invalid {};
    auto *slot = &invalid;
    Reject([&] { Binding binding(slot, image, source.size()); });
    Require(slot == &invalid && invalid.position == 0, "Rejected binding mutated the original reader");
    invalid.buffer = source.data();
    invalid.capacity = invalid.available = source.size();
    try
    {
        Binding binding(slot, image, source.size());
        throw std::runtime_error("Injected native loader failure");
    }
    catch (const std::runtime_error &) {}
    Require(slot == &invalid, "Native reader restoration failed during exception unwinding");
}
#endif

static void CompileNativeProof(std::string_view mode)
{
    Require(mode == "baseline" || mode == "fixed" || mode == "grown" || mode == "mmc3", "Unknown native proof mode");
    Require(_setmode(_fileno(stdin), _O_BINARY) != -1 && _setmode(_fileno(stdout), _O_BINARY) != -1,
        "Could not select binary proof pipes");
    Fixture fixture;
    fixture.source.resize(NES::ImageLimit + 1);
    std::cin.read(reinterpret_cast<char *>(fixture.source.data()), static_cast<std::streamsize>(fixture.source.size()));
    Require(std::cin.eof() && !std::cin.bad(), "Native proof input exceeds the NES limit or could not be read");
    fixture.source.resize(static_cast<size_t>(std::cin.gcount()));
    fixture.identity = NES::Identify(fixture.source);
    auto target = fixture.source;
    if (mode == "fixed") target[0x4010] ^= 0x40;
    if (mode == "mmc3") target[6] = static_cast<unsigned char>((target[6] & 0x01) | 0x40);
    if (mode == "grown")
    {
        target.insert(target.begin() + 0x20010, fixture.source.begin() + 16, fixture.source.begin() + 0x20010);
        target[4] = 16;
    }
    const auto package = fixture.Package("native-proof", "bps", Bps(fixture.source, target, mode == "grown"));
    const auto output = NES::Compile(fixture.Inputs({package}), fixture.source, fixture.identity);
    Require(output == target, "Native proof compiler output differs from the intended cartridge");
    std::cout.write(reinterpret_cast<const char *>(output.data()), static_cast<std::streamsize>(output.size()));
    Require(static_cast<bool>(std::cout), "Could not write the compiled native proof");
}

int main(int argc, char **argv) try
{
    if (argc == 3 && std::string_view(argv[1]) == "--compile-proof")
    {
        CompileNativeProof(argv[2]);
        return 0;
    }
    Require(argc == 1, "Use no arguments for data-free checks or --compile-proof baseline|fixed|grown|mmc3");
    TestLayout();
    TestMapperChange();
    TestCompilation();
    TestGrowth();
    TestCache();
#ifdef _WIN64
    TestReader();
    std::cout << "Native x64 archive reader ownership and restoration passed.\n";
#endif
    std::cout << "NES cartridge formats, composition, mapper changes, compact PRG growth and cache passed.\n";
    return 0;
}
catch (const std::exception &error)
{
    std::cerr << "NES test failure: " << error.what() << '\n';
    return 1;
}

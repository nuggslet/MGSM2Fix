#include "ketchup_gdarius_rom.h"
#include "ketchup_image.h"
#include "ketchup_source_fixture.h"
#include "ketchup_cartridge_fixture.h"
#include <zlib.h>
#include <xdelta3.h>
#include <fcntl.h>
#include <io.h>
#include <fstream>
#include <iostream>

using namespace Ketchup;
using Bytes = std::vector<unsigned char>;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    throw std::runtime_error("Invalid G-Darius transaction accepted");
}

static PatchSource Source(const Bytes &bytes)
{
    return {bytes.size(), [&bytes](uint64_t offset, std::span<unsigned char> part) {
        std::copy_n(bytes.begin() + static_cast<size_t>(offset), part.size(), part.begin());
    }};
}

struct Fixture
{
    std::filesystem::path directory;
    std::string backend, hash;
    std::map<std::filesystem::path, Bytes> assets;

    Packages::Package Package(std::string id, Bytes bytes, std::string format = "ips")
    {
        const auto file = id + "." + format;
        const auto root = directory / id;
        const Packages::Json manifest {{"version", 1}, {"id", id}, {"mod_version", "1"}, {"enabled", true},
            {"target", {{"backend", backend}, {"game", "gdarius-fixture"},
                {"source_sha256", hash}, {"baseline_sha256", hash}}},
            {"requires", Packages::Json::array()}, {"resources", Packages::Json::array()},
            {"patches", Packages::Json::array({{{"file", file}, {"format", format}, {"sha256", Sha256Of(bytes)}}})}};
        assets[root / file] = std::move(bytes);
        const auto text = manifest.dump();
        return Packages::Parse(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()),
            root / "ketchup.json");
    }

    Packages::Inputs Inputs(std::vector<Packages::Package> packages)
    {
        return Packages::Load(std::move(packages), {backend, "gdarius-fixture", hash, hash},
            [&](const auto &path) { return assets.at(path); });
    }
};

static void Number(Bytes &bytes, uint64_t value)
{
    std::array<unsigned char, 10> parts;
    size_t count = 0;
    do { parts[count++] = static_cast<unsigned char>(value & 127); value >>= 7; } while (value);
    while (count)
    {
        --count;
        bytes.push_back(static_cast<unsigned char>(parts[count] | (count ? 128 : 0)));
    }
}

// RFC 3284 source-copy windows, with the target checksum checked by the production decoder.
static Bytes CopyPatch(const PatchSource &source, uint64_t change, unsigned char value)
{
    Bytes patch {0xD6, 0xC3, 0xC4, 0, 0};
    for (uint64_t at = 0; at < source.size;)
    {
        const auto size = (std::min)(uint64_t{1024 * 1024}, source.size - at);
        Bytes target(static_cast<size_t>(size)), data, instructions, addresses, delta;
        source.Read(at, target);
        const auto copy = [&](uint64_t offset, uint64_t count) {
            if (!count) return;
            instructions.push_back(19); Number(instructions, count); Number(addresses, offset);
        };
        if (change >= at && change - at < size)
        {
            const auto offset = change - at;
            copy(0, offset);
            instructions.insert(instructions.end(), {1, 1});
            data.push_back(value);
            target[static_cast<size_t>(offset)] = value;
            copy(offset + 1, size - offset - 1);
        }
        else copy(0, size);
        Number(delta, size); delta.push_back(0);
        Number(delta, data.size()); Number(delta, instructions.size()); Number(delta, addresses.size());
        const auto adler = static_cast<uint32_t>(adler32(1, target.data(), static_cast<uInt>(target.size())));
        for (int shift = 24; shift >= 0; shift -= 8) delta.push_back(static_cast<unsigned char>(adler >> shift));
        delta.insert(delta.end(), data.begin(), data.end());
        delta.insert(delta.end(), instructions.begin(), instructions.end());
        delta.insert(delta.end(), addresses.begin(), addresses.end());
        patch.push_back(5); Number(patch, size); Number(patch, at); Number(patch, delta.size());
        patch.insert(patch.end(), delta.begin(), delta.end());
        at += size;
    }
    return patch;
}

static void RamTests(const std::filesystem::path &directory, const Bytes &source)
{
    Fixture fixture {directory, "psx-memory", Sha256Of(source), {}};
    auto target = source;
    target[0x12345] ^= 0x5A;
    const auto patch = KetchupCartridgeTests::Bps(source, target, [](size_t at) { return at; });
    Require(patch.size() < 64, "Fixed boot-RAM BPS was not compact");
    auto inputs = fixture.Inputs({fixture.Package("ram", patch, "bps")});
    auto cold = GDarius::BuildRam(inputs, source, directory, [](DWORD) {});
    auto warm = GDarius::BuildRam(inputs, source, directory, [](DWORD) {});
    Require(!cold.hit && warm.hit && cold.image == target && warm.image == target, "RAM cache round trip failed");
    const auto key = GDarius::CacheKey(inputs, "ram");
    Require(key != GDarius::CacheKey(inputs, "disc"), "RAM/disc cache identities overlap");
    auto cache = Packages::ReadBytes(directory / (key + ".ktram"));
    cache.back() ^= 1;
    std::filesystem::remove(directory / (key + ".ktram"));
    WriteNewFile(directory / (key + ".ktram"), cache, [](DWORD) {});
    Reject([&] { GDarius::BuildRam(inputs, source, directory, [](DWORD) {}); });
    auto grown = source; grown.push_back(1);
    auto growth = fixture.Inputs({fixture.Package("growth",
        KetchupCartridgeTests::Bps(source, grown, [](size_t at) { return at; }), "bps")});
    Reject([&] { GDarius::BuildRam(growth, source, directory, [](DWORD) {}); });
    auto conflict = fixture.Inputs({fixture.Package("first", KetchupCartridgeTests::Ips(16, 1)),
        fixture.Package("second", KetchupCartridgeTests::Ips(16, 2))});
    Reject([&] { GDarius::BuildRam(conflict, source, directory, [](DWORD) {}); });
    auto unsupported = inputs;
    unsupported.packages.front().nativeTrapBanks.emplace();
    Reject([&] { GDarius::BuildRam(unsupported, source, directory, [](DWORD) {}); });
    auto ips = fixture.Inputs({fixture.Package("ips", KetchupCartridgeTests::Ips(0x12345, target[0x12345]))});
    Require(GDarius::BuildRam(ips, source, directory, [](DWORD) {}).image == target, "RAM IPS differs from BPS");
    auto xdelta = fixture.Inputs({fixture.Package("xdelta", CopyPatch(Source(source), 0x12345, target[0x12345]), "xdelta")});
    Require(GDarius::BuildRam(xdelta, source, directory, [](DWORD) {}).image == target, "RAM xdelta differs from BPS");
    std::cout << "RAM: source " << source.size() << " bytes, BPS " << patch.size() << " bytes; cache/rejections passed\n";
}

static Bytes DiscFixture()
{
    KetchupSourceTests::Image image;
    uint32_t random = 7;
    for (uint32_t sector = 0; sector < image.sectors->size(); ++sector)
        if (sector != 16 && sector != 17 && sector != 20)
        {
            for (auto &byte : image.sectors->at(sector))
            {
                random = random * 1664525 + 1013904223;
                byte = static_cast<unsigned char>(random >> 24);
            }
            image.sectors->at(sector)[15] = 2;
        }
    using KetchupSourceTests::Record;
    image.Directory(20, {Record(20, 2048, std::string(1, '\0'), true),
        Record(20, 2048, std::string(1, '\1'), true), Record(24, 2048, "SLPS_013.48;1", false),
        Record(23, 67, "SYSTEM.CNF;1", false), Record(30, 8 * 2048, "TEST.DAT;1", false),
        Record(130, 2 * 2048, "DUMMY.WAV;1", false)});
    KetchupSourceTests::Both(image.Data(16), 80, 140);
    for (uint32_t sector = 30; sector < 38; ++sector)
        for (size_t at = 0; at < PayloadSize; ++at)
            image.Data(sector)[at] = static_cast<unsigned char>((at * 17 + at / 7 + sector * 31) & 255);
    const auto *bytes = reinterpret_cast<const unsigned char *>(image.sectors->data());
    return {bytes, bytes + image.sectors->size() * RawSectorSize};
}

static void DiscTests(const std::filesystem::path &directory)
{
    const auto original = DiscFixture();
    const auto source = Source(original);
    Fixture fixture {directory, "psx-disc", Sha256Of(original), {}};
    constexpr uint32_t offset = 30 * RawSectorSize + PayloadOffset + 7;
    auto inputs = fixture.Inputs({fixture.Package("fixed", KetchupCartridgeTests::Ips(offset, 0xA5))});
    auto disc = GDarius::BuildDisc(inputs, source, directory, [](DWORD) {});
    auto warm = GDarius::BuildDisc(inputs, source, directory, [](DWORD) {});
    Require(!disc.hit && warm.hit, "Disc cache did not hit");
    auto native = GDarius::ReadRaw(source, 30);
    native[PayloadOffset + 6] ^= 1;
    const auto *retained = disc.Read(0, 30, native);
    Require(retained[PayloadOffset + 7] == 0xA5 && retained[PayloadOffset + 6] == native[PayloadOffset + 6],
        "Disc overlay changed native baseline precedence");
    const auto saved = retained[PayloadOffset + 6];
    std::fill(native.begin(), native.end(), static_cast<unsigned char>(0));
    Require(retained[PayloadOffset + 6] == saved, "Disc returned borrowed native memory");
    auto second = GDarius::ReadRaw(source, 31);
    Require(disc.Read(1, 31, second) != retained && retained[PayloadOffset + 6] == saved,
        "Native four-slot retention was lost");
    Require(warm.Read(0, 31, second) != retained, "Two CD owners share sector storage");
    Reject([&] { disc.Read(4, 31, second); });

    auto target = original;
    const auto record = KetchupSourceTests::Record(40, 10 * 2048, "TEST.DAT;1", false);
    Reject([&] { StageSource::ReadIso(128, [&](uint32_t s) { return GDarius::ReadRaw(source, s); }); });
    const auto catalog = StageSource::ReadIso(128, [&](uint32_t s) { return GDarius::ReadRaw(source, s); }, false);
    const auto field = std::search(target.begin() + 20 * RawSectorSize + PayloadOffset,
        target.begin() + 20 * RawSectorSize + PayloadOffset + PayloadSize,
        record.begin() + 33, record.begin() + 43);
    Require(field != target.begin() + 20 * RawSectorSize + PayloadOffset + PayloadSize,
        "Cannot find synthetic file record");
    std::copy(record.begin(), record.end(), field - 33);
    std::copy_n(original.begin() + 30 * RawSectorSize, 8 * RawSectorSize, target.begin() + 40 * RawSectorSize);
    std::fill_n(target.begin() + 48 * RawSectorSize + PayloadOffset, PayloadSize, static_cast<unsigned char>(0x42));
    Bytes patch(target.size() * 2 + 65536);
    usize_t length = 0;
    Require(!xd3_encode_memory(target.data(), target.size(), original.data(), original.size(),
        patch.data(), &length, patch.size(), XD3_ADLER32), "Cannot encode relocation fixture");
    patch.resize(static_cast<size_t>(length));
    Require(patch.size() < 16384, "Relocation patch materialized the shifted source data");
    auto movedInputs = fixture.Inputs({fixture.Package("relocated", patch, "xdelta")});
    auto moved = GDarius::BuildDisc(movedInputs, source, directory, [](DWORD) {});
    if (!moved.view || moved.literals >= 16384 || moved.extents >= 300)
        throw std::runtime_error("Relocation cache lost source references: " + std::to_string(moved.literals)
            + " literal bytes, " + std::to_string(moved.extents) + " extents");
    const auto movedCatalog = StageSource::ReadIso(128, [&](uint32_t sector) {
        const auto raw = GDarius::ReadRaw(source, sector);
        RawSector output;
        std::copy_n(moved.Read(0, sector, raw), RawSectorSize, output.begin());
        return output;
    }, false);
    Require(catalog.files.at("/TEST.DAT;1").size == 8 * 2048
        && movedCatalog.files.at("/TEST.DAT;1").first == 40
        && movedCatalog.files.at("/TEST.DAT;1").size == 10 * 2048, "Grown file directory was not published");
    auto movedWarm = GDarius::BuildDisc(movedInputs, source, directory, [](DWORD) {});
    Require(movedWarm.hit, "Source-copy cache did not hit");
    auto mixed = movedInputs;
    mixed.packages.push_back(inputs.packages.front());
    Reject([&] { GDarius::BuildDisc(mixed, source, directory, [](DWORD) {}); });
    const auto cachedKey = GDarius::CacheKey(movedInputs, "disc");
    auto cache = Packages::ReadBytes(directory / (cachedKey + ".ktcopy"));
    cache.back() ^= 1;
    std::filesystem::remove(directory / (cachedKey + ".ktcopy"));
    WriteNewFile(directory / (cachedKey + ".ktcopy"), cache, [](DWORD) {});
    Reject([&] { GDarius::BuildDisc(movedInputs, source, directory, [](DWORD) {}); });
    auto badDummy = original;
    const auto dummy = KetchupSourceTests::Record(132, 3 * 2048, "DUMMY.WAV;1", false);
    const auto dummyName = std::search(badDummy.begin() + 20 * RawSectorSize + PayloadOffset,
        badDummy.begin() + 20 * RawSectorSize + PayloadOffset + PayloadSize,
        dummy.begin() + 33, dummy.begin() + 44);
    Require(dummyName != badDummy.begin() + 20 * RawSectorSize + PayloadOffset + PayloadSize,
        "Cannot find the omitted dummy allocation");
    std::copy(dummy.begin(), dummy.end(), dummyName - 33);
    auto unmapped = fixture.Inputs({fixture.Package("unmapped",
        KetchupCartridgeTests::Bps(original, badDummy, [](size_t at) { return at; }), "bps")});
    Reject([&] { GDarius::BuildDisc(unmapped, source, directory, [](DWORD) {}); });
    for (const auto badOffset : {uint32_t{24 * RawSectorSize + PayloadOffset},
        uint32_t{23 * RawSectorSize + PayloadOffset}})
    {
        auto bad = fixture.Inputs({fixture.Package("boot-" + std::to_string(badOffset),
            KetchupCartridgeTests::Ips(badOffset, 0x42))});
        Reject([&] { GDarius::BuildDisc(bad, source, directory, [](DWORD) {}); });
    }
    Reject([&] { GDarius::CheckDisc(source, source.size + RawSectorSize,
        [&](uint32_t sector) { return GDarius::ReadRaw(source, sector); }); });
    std::cout << "Disc: relocated/grown file, " << patch.size() << " patch bytes, "
        << moved.literals << " literal bytes; ownership/cache/rejections passed\n";
}

static void DiscProof(const std::filesystem::path &directory, const std::filesystem::path &path, uint64_t offset)
{
    const auto file = std::make_shared<VerifiedRawImage>(path, std::string(GDarius::DiscHash), offset, GDarius::DiscSectors);
    const PatchSource source {uint64_t{GDarius::DiscSectors} * RawSectorSize,
        [file](uint64_t at, std::span<unsigned char> bytes) { file->ReadBytes(at, bytes); }};
    const auto catalog = StageSource::ReadIso(GDarius::DiscSectors, [&](uint32_t sector) { return file->Read(sector); }, false);
    const auto found = std::find_if(catalog.files.begin(), catalog.files.end(),
        [](const auto &entry) { return entry.first != GDarius::Boot && entry.first != "/SYSTEM.CNF;1"; });
    Require(found != catalog.files.end(), "No consumer data file found");
    const auto at = uint64_t{found->second.first} * RawSectorSize + PayloadOffset + 8;
    std::array<unsigned char, 1> original;
    source.Read(at, original);
    const auto value = static_cast<unsigned char>(original[0] ^ 0x5A);
    Fixture fixture {directory, "psx-disc", std::string(GDarius::DiscHash), {}};
    const auto patch = CopyPatch(source, at, value);
    Require(patch.size() < 65536, "Real-disc source-copy patch exceeds 64 KiB");
    auto inputs = fixture.Inputs({fixture.Package("real-disc", patch, "xdelta")});
    auto cold = GDarius::BuildDisc(inputs, source, directory, [](DWORD) {});
    auto warm = GDarius::BuildDisc(inputs, source, directory, [](DWORD) {});
    const auto raw = file->Read(found->second.first);
    Require(!cold.hit && warm.hit && cold.extents <= 3 && cold.literals == 1
        && cold.Read(0, found->second.first, raw)[PayloadOffset + 8] == value
        && warm.Read(0, found->second.first, raw)[PayloadOffset + 8] == value, "Real-disc read-back/cache failed");
    std::cout << "Real disc: " << source.size << " bytes, " << catalog.files.size() << " files, "
        << patch.size() << " patch bytes, " << cold.extents << " extents, " << cold.literals << " literal byte\n";
}

int main(int argc, char **argv)
{
    const auto directory = std::filesystem::temp_directory_path()
        / ("ketchup-gdarius-check-" + std::to_string(GetCurrentProcessId()));
    bool created = false;
    try
    {
        created = std::filesystem::create_directory(directory);
        Require(created, "Test directory already exists");
        if (argc == 2 && std::string_view(argv[1]) == "--ram-proof")
        {
            if (_setmode(_fileno(stdin), _O_BINARY) == -1) throw std::runtime_error("Cannot set binary input");
            const Bytes source(std::istreambuf_iterator<char>(std::cin), {});
            GDarius::IdentifyRam(source);
            RamTests(directory, source);
        }
        else if (argc == 4 && std::string_view(argv[1]) == "--disc-proof")
            DiscProof(directory, argv[2], std::stoull(argv[3]));
        else if (argc == 1)
        {
            Bytes ram(GDarius::RamSize, 0x37);
            Reject([&] { GDarius::IdentifyRam(ram); });
            RamTests(directory, ram);
            DiscTests(directory);
            std::cout << "G-Darius data-free checks passed\n";
        }
        else throw std::invalid_argument("Usage: test_ketchup_gdarius [--ram-proof | --disc-proof archive offset]");
        if (created) std::filesystem::remove_all(directory);
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        if (created) std::filesystem::remove_all(directory);
        return 1;
    }
}

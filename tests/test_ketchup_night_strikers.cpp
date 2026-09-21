#include "ketchup_night_strikers_rom.h"
#include "ketchup_megacd.h"
#include "ketchup_disk_file.h"
#include "ketchup_cartridge_host.h"
#include "ketchup_cartridge_fixture.h"
#include <fcntl.h>
#include <io.h>
#include <fstream>
#include <iostream>

using namespace Ketchup;
using Bytes = std::vector<unsigned char>;
using Console = NightStrikers::Console;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    throw std::runtime_error("Invalid Night Strikers transaction accepted");
}

static void SNESChecksum(Bytes &bytes)
{
    const auto sum = SNES::Checksum(bytes, 0xFFC0);
    MegaCD::Put(bytes, 0xFFDC, (uint32_t{sum} << 16) | (sum ^ 0xFFFF));
}

static Bytes Source(const NightStrikers::Profile &profile)
{
    Bytes bytes(profile.size);
    for (size_t at = 0; at < bytes.size(); ++at) bytes[at] = static_cast<unsigned char>(at * 37 + at / 4096);
    if (profile.console == Console::SMS)
    {
        std::copy_n("TMR SEGA", 8, bytes.begin() + 0x7FF0);
        bytes[0x7FFF] = 0x40;
    }
    else if (profile.console == Console::NES)
    {
        std::fill_n(bytes.begin(), 16, static_cast<unsigned char>(0));
        std::copy_n("NES\x1a", 4, bytes.begin());
        bytes[4] = 8; bytes[5] = 16; bytes[6] = 0x10;
        bytes[7] = profile.game.ends_with("-jp") ? 0x20 : 0;
    }
    else
    {
        std::fill_n(bytes.begin() + 0xFFC0, 64, static_cast<unsigned char>(0));
        std::copy_n("OPERATION THUNDERBOLT", 20, bytes.begin() + 0xFFC0);
        bytes[0xFFD5] = 0x31; bytes[0xFFD7] = 11; bytes[0xFFFD] = 0x80;
        bytes[0x7FC0] = 0; bytes[bytes.size() / 2 + 0x7FC0] = 0;
    }
    return bytes;
}

static NightStrikers::Identity Identity(const NightStrikers::Profile &profile, const Bytes &source)
{
    const size_t start = profile.console == Console::SMS ? 0x7FF0 : profile.console == Console::SNES ? 0xFFC0 : 0;
    const size_t length = profile.console == Console::SNES ? 32 : 16;
    return {profile, {source.begin() + start, source.begin() + start + length}};
}

static Bytes Grow(const Bytes &source, const NightStrikers::Identity &identity)
{
    auto bytes = source;
    if (identity.profile.console == Console::NES)
    {
        bytes.insert(bytes.begin() + 16 + 0x20000, source.begin() + 16, source.begin() + 16 + 0x20000);
        bytes[4] = 16;
    }
    else
    {
        bytes.resize(identity.Limit());
        std::copy_n(source.begin(), bytes.size() - source.size(), bytes.begin() + source.size());
        if (identity.profile.console == Console::SMS)
        {
            bytes[0x7FFF] = static_cast<unsigned char>(0x40 | (std::countr_zero(bytes.size()) - 18));
            const auto sum = NightStrikers::SMSChecksum(bytes);
            bytes[0x7FFA] = static_cast<unsigned char>(sum); bytes[0x7FFB] = static_cast<unsigned char>(sum >> 8);
        }
        else { bytes[bytes.size() / 2 + 0x7FC0] = 0; SNESChecksum(bytes); }
    }
    return bytes;
}

struct PackagesFixture
{
    std::string backend, game;
    Bytes source;
    std::map<std::filesystem::path, Bytes> assets;
    std::string sourceHash;

    Packages::Package Package(std::string id, Bytes patch, std::string format = "bps")
    {
        const auto directory = std::filesystem::absolute(std::filesystem::path("night-fixtures") / id);
        const auto file = id + "." + format;
        const auto hash = Sha256Of(source);
        const Packages::Json manifest {{"version", 1}, {"id", id}, {"mod_version", "1.0"}, {"enabled", true},
            {"target", {{"backend", backend}, {"game", game},
                {"source_sha256", sourceHash.empty() ? hash : sourceHash}, {"baseline_sha256", hash}}},
            {"requires", Packages::Json::array()}, {"resources", Packages::Json::array()},
            {"patches", Packages::Json::array({{{"format", format}, {"file", file}, {"sha256", Sha256Of(patch)}}})}};
        assets[directory / file] = std::move(patch);
        const auto text = manifest.dump();
        return Packages::Parse(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), directory / "ketchup.json");
    }

    Packages::Inputs Inputs(std::vector<Packages::Package> packages)
    {
        const auto hash = Sha256Of(source);
        return Packages::Load(std::move(packages), {backend, game, sourceHash.empty() ? hash : sourceHash, hash},
            [&](const auto &path) { return assets.at(path); });
    }
};

static void TestCartridges(const std::filesystem::path &directory)
{
    for (const auto &profile : NightStrikers::Profiles)
    {
        Require(NormalizeSha256(std::string(profile.sourceSha256)).size() == 64, "Invalid cartridge source pin");
        const auto source = Source(profile);
        const auto identity = Identity(profile, source);
        identity.CheckOutput(source);
        Reject([&] { NightStrikers::Identify(source, profile.console); });
        const auto grown = Grow(source, identity);
        identity.CheckOutput(grown);
        auto patch = KetchupCartridgeTests::Bps(source, grown, [&](size_t at) {
            if (profile.console != Console::NES) return at % source.size();
            if (at < 16) return at;
            if (at < 16 + 0x40000) return 16 + (at - 16) % 0x20000;
            return at - 0x20000;
        });
        Require(patch.size() < 256, "Compact cartridge growth exceeded 255 BPS bytes");
        PackagesFixture fixture {std::string(profile.Backend()), std::string(profile.game), source, {}, {}};
        auto growth = fixture.Package("growth", patch);
        auto other = fixture.Package("other", KetchupCartridgeTests::Ips(0x4010, 0x5A), "ips");
        auto inputs = fixture.Inputs({growth});
        Require(NightStrikers::Compile(inputs, source, identity) == grown, "Cartridge growth mismatch");
        Reject([&] { NightStrikers::Compile(fixture.Inputs({growth, other}), source, identity); });
        const auto cache = directory / profile.release;
        const auto cleanup = [](DWORD) { throw std::runtime_error("Cache cleanup failed"); };
        Require(!NightStrikers::BuildOrLoad(inputs, source, identity, cache, cleanup).hit, "First cartridge cache hit");
        Require(NightStrikers::BuildOrLoad(inputs, source, identity, cache, cleanup).image == grown, "Cartridge cache replay mismatch");
        auto invalid = grown;
        invalid.pop_back(); Reject([&] { identity.CheckOutput(invalid); });
        invalid = grown;
        if (profile.console == Console::NES) invalid[5] ^= 1;
        else if (profile.console == Console::SMS) invalid[0x7FFF] ^= 0x10;
        else invalid[0xFFD5] = 0x30;
        Reject([&] { identity.CheckOutput(invalid); });
        if (profile.console != Console::NES)
        {
            invalid = grown; invalid[0x4000] ^= 1;
            Reject([&] { identity.CheckOutput(invalid); });
        }
        if (profile.console == Console::SNES)
        {
            invalid = grown;
            std::copy_n(grown.begin() + 0xFFC0, 64, invalid.begin() + 0x7FC0);
            SNESChecksum(invalid); Reject([&] { identity.CheckOutput(invalid); });
            invalid = grown;
            std::copy_n(grown.begin() + 0xFFC0, 64, invalid.begin() + grown.size() / 2 + 0x7FC0);
            SNESChecksum(invalid); Reject([&] { identity.CheckOutput(invalid); });
        }
        auto wrong = inputs;
        wrong.packages[0].backend = "other"; Reject([&] { NightStrikers::Compile(wrong, source, identity); });
        wrong = inputs;
        wrong.packages[0].nativeTrapBanks.emplace(); Reject([&] { NightStrikers::Compile(wrong, source, identity); });
        auto fixed = source; fixed[0x4010] = 0x5A; fixed[0x4011] = 0x7E;
        auto first = fixture.Package("fixed-one", KetchupCartridgeTests::Ips(0x4010, 0x5A), "ips");
        auto second = fixture.Package("fixed-two", KetchupCartridgeTests::Ips(0x4011, 0x7E), "ips");
        Require(NightStrikers::Compile(fixture.Inputs({first, second}), source, identity) == fixed, "Fixed composition mismatch");
        auto conflict = fixture.Package("conflict", KetchupCartridgeTests::Ips(0x4010, 0x6A), "ips");
        Reject([&] { NightStrikers::Compile(fixture.Inputs({first, conflict}), source, identity); });
    }
}

static size_t StoredDecode(std::span<const unsigned char> frame, std::span<unsigned char> output)
{
    Require(MegaCD::Word(frame, 0) == 0xFD2FB528 && frame[4] == 0xA0
        && MegaCD::Word(frame, 5) == output.size(), "Invalid stored Zstandard frame");
    size_t at = 9, copied = 0;
    for (;;)
    {
        Require(at <= frame.size() && frame.size() - at >= 3, "Truncated Zstandard block");
        const uint32_t header = frame[at] | (uint32_t{frame[at + 1]} << 8) | (uint32_t{frame[at + 2]} << 16);
        at += 3;
        const size_t size = header >> 3;
        Require(!(header & 6) && size <= 0x20000 && size <= frame.size() - at && size <= output.size() - copied,
            "Invalid raw Zstandard block");
        std::copy_n(frame.begin() + at, size, output.begin() + copied); at += size; copied += size;
        if (header & 1) break;
    }
    Require(at == frame.size() && copied == output.size(), "Zstandard frame end mismatch");
    return copied;
}

static Bytes DiscSource(const Bytes &data)
{
    constexpr uint32_t key = 0x12345678;
    const auto sectors = static_cast<uint32_t>(data.size() / MegaCD::SectorSize), blocks = (sectors + 127) / 128;
    Bytes info(32);
    MegaCD::Put(info, 0, 2); MegaCD::Put(info, 12, sectors);
    MegaCD::Put(info, 16, 0x80000000); MegaCD::Put(info, 20, sectors); MegaCD::Put(info, 24, 4);
    MegaCD::Crypt(info, key, static_cast<uint32_t>(info.size())); MegaCD::Put(info, 28, key);
    Bytes offs(20 + 4 * (size_t{blocks} + 2));
    MegaCD::Put(offs, 0, sectors); MegaCD::Put(offs, 4, 128); MegaCD::Put(offs, 8, blocks); MegaCD::Put(offs, 12, 2);
    Bytes image {0, 0, 0, 0, 'M', 'E', 'C', 'D'};
    const std::array<Bytes, 5> members {Bytes {'m', 'e', 'g', 'a', 'c', 'd', 0}, info, Bytes(0x20000), offs, Bytes {1, 2, 3}};
    constexpr std::array<std::string_view, 5> names {"arch", "info", "bios", "offs", "audz"};
    size_t offsAt = 0;
    for (size_t i = 0; i < members.size(); ++i)
    {
        image.insert(image.end(), names[i].begin(), names[i].end());
        KetchupCartridgeTests::Little(image, static_cast<uint32_t>(members[i].size()));
        if (i == 3) offsAt = image.size();
        image.insert(image.end(), members[i].begin(), members[i].end());
    }
    image.resize(image.size() + 4);
    MegaCD::Put(offs, 16, static_cast<uint32_t>(image.size()));
    for (uint32_t i = 0; i < blocks; ++i)
    {
        const size_t at = size_t{i} * 128 * MegaCD::SectorSize;
        auto frame = MegaCD::StoreFrame(std::span(data).subspan(at, (std::min)(size_t{128} * MegaCD::SectorSize, data.size() - at)));
        MegaCD::Crypt(frame, key, i | 0x10000);
        image.insert(image.end(), frame.begin(), frame.end());
        MegaCD::Put(offs, 20 + size_t{i} * 4, static_cast<uint32_t>(image.size()));
    }
    MegaCD::Put(offs, 20 + size_t{blocks} * 4, static_cast<uint32_t>(image.size()));
    image.insert(image.end(), {11, 22, 33, 44});
    MegaCD::Put(offs, 24 + size_t{blocks} * 4, static_cast<uint32_t>(image.size()));
    MegaCD::Crypt(offs, key, static_cast<uint32_t>(offs.size()));
    std::copy(offs.begin(), offs.end(), image.begin() + offsAt);
    return image;
}

static void TestDisc(const std::filesystem::path &directory)
{
    Bytes baseline(263 * MegaCD::SectorSize);
    for (size_t at = 0; at < baseline.size(); ++at) baseline[at] = static_cast<unsigned char>(at / 2048 + at * 17);
    const auto source = DiscSource(baseline);
    const auto layout = MegaCD::Parse(source);
    Require(MegaCD::Decode(source, layout, StoredDecode) == baseline, "Disc baseline decode mismatch");
    Require(MegaCD::Rebuild(source, layout, baseline, baseline) == source, "Unchanged disc was re-encoded");
    auto data = baseline;
    data.insert(data.end(), baseline.begin(), baseline.begin() + 129 * MegaCD::SectorSize);
    data[0x4010] ^= 1;
    auto patch = KetchupCartridgeTests::Bps(baseline, data, [&](size_t at) { return at % baseline.size(); });
    Require(patch.size() < 64, "Data-track growth exceeded 63 BPS bytes");
    const auto output = MegaCD::Rebuild(source, layout, baseline, data);
    const auto after = MegaCD::Parse(output);
    Require(MegaCD::Decode(output, after, StoredDecode) == data && after.sectors == 392, "Disc growth decode mismatch");
    Require(MegaCD::Word(after.info, 20) == 392, "Audio TOC did not move after data-track growth");
    MegaCD::CheckPreserved(source, layout, output, after);
    auto malformed = output;
    MegaCD::Put(malformed, 4, 0); Reject([&] { MegaCD::Parse(malformed); });
    malformed = output; malformed.resize(malformed.size() - 1); Reject([&] { MegaCD::Parse(malformed); });
    malformed = output; malformed[31 + 12] ^= 1; Reject([&] { MegaCD::Parse(malformed); });
    malformed = output; malformed.back() ^= 1;
    Reject([&] { MegaCD::CheckPreserved(source, layout, malformed, MegaCD::Parse(malformed)); });
    auto partial = data; partial.pop_back(); Reject([&] { MegaCD::Rebuild(source, layout, baseline, partial); });
    partial = baseline; partial.resize(baseline.size() - MegaCD::SectorSize);
    Reject([&] { MegaCD::Rebuild(source, layout, baseline, partial); });
    PackagesFixture fixture {"megacd-disc", "night-striker-megacd-pad", baseline, {}, {}};
    const auto growth = fixture.Package("disc-growth", patch);
    auto inputs = fixture.Inputs({growth});
    Require(MegaCD::Compile(inputs, baseline) == data, "Disc package mismatch");
    auto fixed = fixture.Package("disc-fixed", KetchupCartridgeTests::Ips(0x4000, 0x55), "ips");
    Reject([&] { MegaCD::Compile(fixture.Inputs({growth, fixed}), baseline); });
    auto wrong = inputs; wrong.packages[0].backend = "megacd-archive";
    Reject([&] { MegaCD::Compile(wrong, baseline); });
    auto cleanup = [](DWORD) { throw std::runtime_error("Disc cache cleanup failed"); };
    const auto &profile = MegaCD::Profiles[0];
    auto cache = MegaCD::BuildOrLoad(inputs, source, layout, baseline, profile, directory, StoredDecode, cleanup);
    Require(!cache.hit, "First disc cache hit");
    Require(Packages::ReadBytes(cache.path) == output, "Native disc cache contains a private cache header");
    Require(MegaCD::BuildOrLoad(inputs, source, layout, baseline, profile, directory, StoredDecode, cleanup).hit, "Disc cache did not replay");
    {
        std::fstream file(cache.path, std::ios::in | std::ios::out | std::ios::binary);
        file.seekp(4); file.put(0);
    }
    Reject([&] { MegaCD::BuildOrLoad(inputs, source, layout, baseline, profile, directory, StoredDecode, cleanup); });
    for (const auto &p : MegaCD::Profiles)
    {
        Require(NormalizeSha256(std::string(p.sourceSha256)).size() == 64
            && NormalizeSha256(std::string(p.baselineSha256)).size() == 64, "Invalid disc identity");
        Reject([&] { MegaCD::Identify(source, p.filename); });
    }
}

static void TestHost()
{
    Bytes source(32, 0x55), image(64, 0xAA);
    CartridgeMemory::Reader original {};
    original.buffer = source.data(); original.capacity = original.available = source.size();
    auto *slot = &original;
    int calls = 0, errors = 0, reports = 0;
    auto reject = [&](const char *) { ++errors; };
    auto report = [&](bool completed, const CartridgeHost::Prepared &) {
        Require(completed, "Native consumption was not checked"); ++reports;
    };
    auto prepare = [&](std::optional<CartridgeHost::Prepared> &p, std::optional<CartridgeMemory::Binding> &b) {
        p = CartridgeHost::Prepared {image, "prepared", source.size()};
        b.emplace(slot, p->image, p->sourceSize);
    };
    Require(CartridgeHost::LoadArchive(source.size(), prepare, [&](size_t size) {
        ++calls; Require(size == image.size() && slot != &original, "Native input/length not replaced");
        slot->available = 0; return 7;
    }, reject, report) == 7, "Native result changed");
    Require(slot == &original && original.position == source.size() && calls == 1 && reports == 1 && !errors,
        "Reader lifetime/consumption changed");
    volatile bool preparationFailure = true;
    auto fail = [&](auto &, auto &) { if (preparationFailure) throw std::invalid_argument("rejected"); };
    CartridgeHost::LoadArchive(source.size(), fail, [&](size_t size) { ++calls; Require(size == source.size(), "Original size changed"); return 1; }, reject, report);
    Require(calls == 2 && errors == 1 && reports == 1, "Rejected transaction retried native loading");
    original.available = original.capacity = source.size(); original.position = original.offset = 0;
    bool thrown = false;
    volatile bool nativeFailure = true;
    try
    {
        CartridgeHost::LoadArchive(source.size(), prepare, [&](size_t) -> int {
            ++calls;
            if (nativeFailure) throw std::runtime_error("native");
            return 1;
        }, reject, report);
    }
    catch (const std::runtime_error &) { thrown = true; }
    Require(thrown && slot == &original && calls == 3 && errors == 1, "Native exception was swallowed/retried");
    DiskFile::String name {};
    std::copy_n("disc.mcd", 9, name.storage.inlineBytes); name.size = 8; name.capacity = 15;
    const std::string path = "F:\\prepared\\disc.mcd";
    try { DiskFile::Redirect redirect(name, path); Require(name.View() == path, "Disk filename not redirected"); throw std::runtime_error("native"); }
    catch (const std::runtime_error &) {}
    Require(name.View() == "disc.mcd" && name.capacity == 15, "Disk filename not restored on exception");
}

static int Proof()
{
    _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY);
    uint32_t sizes[2] {};
    std::cin.read(reinterpret_cast<char *>(sizes), sizeof(sizes));
    if (!std::cin || sizes[0] > MegaCD::ArchiveLimit || sizes[1] < 129 * MegaCD::SectorSize
        || sizes[1] > 32 * 1024 * 1024)
        throw std::invalid_argument("Invalid proof input sizes");
    Bytes source(sizes[0]), baseline(sizes[1]);
    std::cin.read(reinterpret_cast<char *>(source.data()), source.size());
    std::cin.read(reinterpret_cast<char *>(baseline.data()), baseline.size());
    if (!std::cin) throw std::invalid_argument("Incomplete proof input");
    const auto hash = Sha256Of(source);
    const auto profile = std::find_if(MegaCD::Profiles.begin(), MegaCD::Profiles.end(), [&](const auto &p) {
        return p.sourceSha256 == hash && p.size == source.size();
    });
    if (profile == MegaCD::Profiles.end() || Sha256Of(baseline) != profile->baselineSha256)
        throw std::invalid_argument("Proof source/baseline pins do not match an original disc");
    const auto layout = MegaCD::Parse(source);
    auto data = baseline;
    data.insert(data.end(), baseline.begin(), baseline.begin() + 129 * MegaCD::SectorSize);
    data[0x4010] ^= 1;
    const auto patch = KetchupCartridgeTests::Bps(baseline, data, [&](size_t at) { return at % baseline.size(); });
    Require(patch.size() < 64, "Actual data-track growth exceeds 63 BPS bytes");
    PackagesFixture fixture {"megacd-disc", std::string(profile->game), baseline, {}, hash};
    const auto compiled = MegaCD::Compile(fixture.Inputs({fixture.Package("proof", patch)}), baseline);
    Require(compiled == data, "Actual data-track package compilation mismatch");
    auto output = MegaCD::Rebuild(source, layout, baseline, compiled);
    std::cerr << "Data-track growth BPS: " << patch.size() << " bytes.\n";
    std::cout.write(reinterpret_cast<const char *>(output.data()), output.size());
    return std::cout ? 0 : 1;
}

static int CartridgeProof(std::string_view name)
{
    const auto console = name == "sms" ? Console::SMS : name == "nes" ? Console::NES : Console::SNES;
    if (name != "sms" && name != "nes" && name != "snes") throw std::invalid_argument("Unknown proof console");
    _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY);
    uint32_t size = 0;
    std::cin.read(reinterpret_cast<char *>(&size), sizeof(size));
    if (!std::cin || !size || size > NightStrikers::ImageLimit) throw std::invalid_argument("Invalid cartridge proof length");
    Bytes source(size);
    std::cin.read(reinterpret_cast<char *>(source.data()), size);
    if (!std::cin) throw std::invalid_argument("Incomplete cartridge proof source");
    const auto identity = NightStrikers::Identify(source, console);
    const auto grown = Grow(source, identity);
    PackagesFixture fixture {std::string(identity.profile.Backend()), std::string(identity.profile.game), source, {}, {}};
    const auto patch = KetchupCartridgeTests::Bps(source, grown, [&](size_t at) {
        if (console != Console::NES) return at % source.size();
        if (at < 16) return at;
        if (at < 16 + 0x40000) return 16 + (at - 16) % 0x20000;
        return at - 0x20000;
    });
    Require(patch.size() < 256, "Actual-source growth exceeds 255 BPS bytes");
    const auto output = NightStrikers::Compile(fixture.Inputs({fixture.Package("proof", patch)}), source, identity);
    Require(output == grown, "Actual-source compilation mismatch");
    std::cerr << "Cartridge growth BPS: " << patch.size() << " bytes.\n";
    std::cout.write(reinterpret_cast<const char *>(output.data()), output.size());
    return std::cout ? 0 : 1;
}

int main(int argc, char **argv)
{
    try
    {
        if (argc == 2 && std::string_view(argv[1]) == "--mcd-proof") return Proof();
        if (argc == 3 && std::string_view(argv[1]) == "--cartridge-proof") return CartridgeProof(argv[2]);
        const auto directory = std::filesystem::temp_directory_path() / ("ketchup-night-check-" + std::to_string(GetCurrentProcessId()));
        if (std::filesystem::exists(directory)) throw std::runtime_error("Test directory already exists");
        std::filesystem::create_directories(directory);
        TestCartridges(directory / "cartridge");
        TestDisc(directory / "disc");
        TestHost();
        std::filesystem::remove_all(directory);
        std::cout << "Night Strikers cartridge, disc and ownership checks passed.\n";
        return 0;
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}

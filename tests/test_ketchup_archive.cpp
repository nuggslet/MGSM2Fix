#include "ketchup_archive.h"
#include "ketchup_image.h"
#include "ketchup_legacy.h"
#include "ketchup_disc_view.h"
#include "mgs1_official_patches.h"
#include <zlib.h>
#include <iostream>
#include <set>

using namespace Ketchup;
using Bytes = std::vector<unsigned char>;

static void Require(bool pass, const char *message)
{
    if (!pass) throw std::runtime_error(message);
}

template <typename F>
static void Reject(F operation)
{
    try { operation(); }
    catch (const std::invalid_argument &) { return; }
    throw std::runtime_error("Malformed collection index was accepted");
}

static void Array(Bytes &bytes, std::span<const uint64_t> values)
{
    bytes.push_back(16);
    for (size_t i = 0; i < 4; ++i) bytes.push_back(static_cast<unsigned char>(values.size() >> (8 * i)));
    bytes.push_back(20);
    for (const auto value : values)
        for (size_t i = 0; i < 8; ++i) bytes.push_back(static_cast<unsigned char>(value >> (8 * i)));
}

static Bytes IndexFixture(uint64_t offset = 0x100000001, uint64_t size = 2352,
    const std::string &member = "system/roms/example.bin")
{
    std::vector<uint64_t> offsets(1), tree(1), starts;
    for (const std::string &name : std::array{std::string("file_info"), member})
    {
        size_t node = 0;
        for (const unsigned char c : name)
        {
            if (!offsets[node])
            {
                offsets[node] = tree.size();
                tree.resize(tree.size() + 256);
                offsets.resize(tree.size());
            }
            const auto child = static_cast<size_t>(offsets[node]) + c;
            tree[child] = node;
            node = child;
        }
        starts.push_back(tree.size());
        tree.push_back(node);
        offsets.resize(tree.size());
    }
    Bytes bytes(40);
    bytes[0] = 'P'; bytes[1] = 'S'; bytes[2] = 'B'; bytes[4] = 3;
    bytes[8] = 40;
    const auto store = [&](size_t at, size_t value) {
        for (size_t i = 0; i < 4; ++i) bytes[at + i] = static_cast<unsigned char>(value >> (8 * i));
    };
    store(12, bytes.size());
    Array(bytes, offsets); Array(bytes, tree); Array(bytes, starts);
    store(36, bytes.size());
    const auto dict = [&](uint64_t name) {
        bytes.push_back(33);
        const std::array names {name}, values {uint64_t{0}};
        Array(bytes, names); Array(bytes, values);
    };
    dict(0); dict(1);
    bytes.push_back(32);
    const std::array locations {uint64_t{0}, uint64_t{9}};
    Array(bytes, locations);
    for (const auto value : {offset, size})
    {
        bytes.push_back(12);
        for (size_t i = 0; i < 8; ++i) bytes.push_back(static_cast<unsigned char>(value >> (8 * i)));
    }
    return bytes;
}

static Bytes EncodeIndex(const Bytes &bytes)
{
    constexpr std::array<unsigned char, 64> key {
        0xba,0x0e,0x89,0x74,0x11,0x65,0x26,0x67,0x36,0xcd,0x8d,0x09,0x52,0xf9,0xda,0xc9,
        0xc4,0xcf,0xd2,0xe9,0xa0,0xc5,0x2e,0x58,0xf2,0x40,0x44,0x0c,0xf2,0xa3,0xf5,0x0e,
        0x67,0x64,0x87,0xdc,0x6c,0x2e,0xfc,0xd3,0x1c,0x85,0xb6,0x9c,0x82,0xe2,0x37,0x11,
        0x91,0xe5,0x17,0x7f,0x02,0xff,0x26,0xe8,0xec,0xb2,0x9e,0xac,0x08,0xa2,0x33,0xc0};
    auto size = compressBound(static_cast<uLong>(bytes.size()));
    Bytes result(8 + size);
    Require(compress2(result.data() + 8, &size, bytes.data(), static_cast<uLong>(bytes.size()), 1) == Z_OK,
        "Cannot compress synthetic archive fixture");
    result.resize(8 + size);
    result[0] = 'm'; result[1] = 'd'; result[2] = 'f';
    for (size_t i = 0; i < 4; ++i) result[4 + i] = static_cast<unsigned char>(bytes.size() >> (8 * i));
    for (size_t i = 8; i < result.size(); ++i) result[i] ^= key[(i - 8) % key.size()];
    return result;
}

static void TestResolver(const Bytes &known)
{
    const auto game = std::filesystem::temp_directory_path()
        / ("mgsm2fix-archive-test-" + std::to_string(GetCurrentProcessId()));
    Require(!std::filesystem::exists(game), "Archive test directory already exists");
    const auto windata = game / L"windata", dlc = windata / L"dlc";
    const auto main = windata / L"alldata.bin", extra = dlc / L"alldata.BIN";
    const auto index = windata / L"alldata.psb.m", extraIndex = dlc / L"alldata.psb.m";
    std::filesystem::create_directories(dlc);
    struct Cleanup
    {
        std::filesystem::path game, windata, dlc, main, extra, index, extraIndex;
        ~Cleanup()
        {
            for (const auto &path : {main, extra, index, extraIndex, dlc, windata, game}) std::filesystem::remove(path);
        }
    } cleanup {game, windata, dlc, main, extra, index, extraIndex};
    const auto write = [](const auto &path, const Bytes &bytes) {
        std::ofstream file(path, std::ios::binary);
        Require(bool(file.write(reinterpret_cast<const char *>(bytes.data()), bytes.size())), "Cannot write archive fixture");
    };
    write(main, Bytes(2352)); write(index, EncodeIndex(IndexFixture(0)));
    Require(FindCollectionMember(game, "SYSTEM/ROMS/EXAMPLE.BIN").container == main, "Case-normalized member lookup failed");
    std::filesystem::rename(main, extra); std::filesystem::rename(index, extraIndex);
    Require(FindCollectionMember(game, "system/roms/example.bin").container == extra, "Disc source cannot move between archives");
    Reject([&] { FindCollectionMember(game, "missing"); });
    write(main, Bytes(2352)); write(index, EncodeIndex(IndexFixture(0)));
    Reject([&] { FindCollectionMember(game, "system/roms/example.bin"); });
    std::filesystem::remove(main); std::filesystem::remove(index);
    write(extraIndex, EncodeIndex(IndexFixture(1)));
    Reject([&] { FindCollectionMember(game, "system/roms/example.bin"); });
    write(extra, known);
    write(extraIndex, EncodeIndex(IndexFixture(0, known.size(), "example.psb.m")));
    const auto decoded = ReadCollectionMember(game, "example.psb.m");
    Require(std::string(decoded.begin(), decoded.end()) == "Ketchup collection archive fixture",
        "Bounded metadata member read or MDF decoding failed");
}

int main(int argc, char **argv)
{
    try
    {
        const Bytes known {
            0x6d,0x64,0x66,0x00,0x22,0x00,0x00,0x00,0xd3,0x5e,0x91,0x85,0xe2,0xfb,
            0x5b,0xd9,0x36,0xb4,0x2c,0xab,0xab,0xfb,0x96,0x8a,0x19,0xc2,0x7f,0x66,
            0x1f,0x8b,0xbd,0x80,0x0d,0x4e,0x90,0xc7,0x08,0xdc,0xe6,0xd3,0x0f,0xa8,
            0x65,0x2c,0x6a,0xd4,0x6b,0xeb,0x51,0xe2};
        const auto decoded = DecodeCollectionMdf(known, "ExAmPlE.PsB.M");
        Require(std::string(decoded.begin(), decoded.end()) == "Ketchup collection archive fixture",
            "MDF name-derived keystream or decompression differs from independent fixture");
        Reject([&] { DecodeCollectionMdf(known, "wrong.psb.m"); });
        auto corrupt = known; corrupt.back() ^= 1;
        Reject([&] { DecodeCollectionMdf(corrupt, "example.psb.m"); });
        for (size_t i = 0; i < known.size(); ++i)
            Reject([&] { DecodeCollectionMdf(std::span(known).first(i), "example.psb.m"); });
        const auto index = IndexFixture();
        const auto files = DecodeCollectionIndex(index);
        Require(files.size() == 1 && files.at("system/roms/example.bin").offset == 0x100000001
            && files.at("system/roms/example.bin").size == 2352, "PSB index lost its 64-bit extent");
        for (const auto i : {size_t{0}, size_t{4}, size_t{39}, size_t{40}, index.size() / 2,
            index.size() - 9, index.size() - 1})
            Reject([&] { DecodeCollectionIndex(std::span(index).first(i)); });
        Require(MGS1Discs.size() == 19, "Collection disc profile coverage changed");
        std::set<std::string> hashes, games;
        for (const auto &profile : MGS1Discs)
        {
            Require(hashes.insert(NormalizeSha256(profile.hash)).second && games.insert(profile.game).second,
                "Duplicate collection disc identity");
            Require(FindMGS1Disc(profile.filename) == &profile, "Profile filename lookup failed");
        }
        Require(FindMGS1Disc(L"mgs_us_disc1-WASHED.bin") == &MGS1Discs[5], "Filename lookup is case-sensitive");
        Require(!FindMGS1Disc(L"unknown.bin"), "Unknown disc filename was admitted");
        TestResolver(known);
        if (argc > 1)
        {
            std::set<std::string> members;
            for (const auto &scope : MGS1Official::Scopes) {
                if (!members.insert(std::string(scope.table)).second) continue;
                const auto bytes = ReadCollectionMember(argv[1], std::string(scope.table));
                Require(Sha256Of(bytes) == scope.sha256, "Embedded source table identity differs from installed data");
            }
            std::cout << "All embedded official patch table identities verified.\n";
            if (argc > 2 && std::string_view(argv[2]) == "--official-tables") return 0;
            for (const auto &profile : MGS1Discs)
            {
                std::cout << "Checking " << profile.game << "...\n" << std::flush;
                const auto member = FindCollectionMember(argv[1],
                    "system/roms/" + std::filesystem::path(profile.filename).string());
                Require(member.extent.size == uint64_t{profile.sectors} * RawSectorSize, "Archive geometry mismatch");
                VerifiedRawImage image(member.container, profile.hash, member.extent.offset, profile.sectors);
                const RawSectorReader read = [&](uint32_t sector) { return image.Read(sector); };
                const auto rawSource = Legacy::RawSource(profile.sectors, read);
                Ketchup::CopyImage identity(rawSource.size); identity.AppendSource(0, rawSource.size);
                DiscView view(std::move(identity), rawSource);
                view.RequireUnmovedBoot(profile.boot);
                std::vector<Ppf3> patches;
                StageSource source(profile.sectors, read, patches);
                Require(source.Files().contains(profile.boot), "Verified boot path is absent from the ISO");
                const auto layout = Legacy::ReadLayout(profile.sectors, read);
                Require(layout.stages.size() == source.Stages().size(), "Regional stage catalogs disagree");
                std::cout << profile.game << ": verified source, boot path, "
                    << layout.stages.size() << " stages and growth arena\n";
            }
        }
        std::cout << "Collection archive and disc profile tests passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

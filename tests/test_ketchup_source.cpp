#include "ketchup_image.h"
#include "ketchup_ppf_write.h"
#include "ketchup_recipe.h"
#include "ketchup_resource_fixture.h"
#include "ketchup_source_fixture.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <memory>

using namespace Ketchup;
using namespace KetchupSourceTests;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Exception, class Function>
static void Reject(Function function)
{
    try { function(); }
    catch (const Exception &) { return; }
    throw std::runtime_error("Invalid source was accepted");
}

static void TestSourceAndOutput()
{
    Image image;
    const auto before = *image.sectors;
    const auto source = image.Source();
    Require(source.Stages().size() == 2 && source.DirectoryLba() == 30
        && source.Arena().first == 60 && source.Arena().count == 40, "Incorrect source catalog");
    const auto iso = StageSource::ReadIso(128, image.Reader());
    Require(iso.files.size() == 3 && !iso.files.contains("/MGS")
        && iso.files.at("/MGS/STAGE.DIR;1").first == source.DirectoryLba()
        && source.Files().size() == iso.files.size() && !iso.layoutFields.empty(),
        "Read-only ISO catalog included directories or lost allocation metadata");
    auto stage = source.ReadStage("a");
    const auto original = stage;
    stage.resize(3 * PayloadSize, 0xAB);
    Put(stage, 2, 3, 2);
    const auto plan = source.Compile("a", stage);
    Require(plan.placements.at(0).replacement.first == 60
        && plan.placements[0].replacement.count == 3, "Incorrect grown placement");
    Require(plan.sectors.ByteCount() == stage.size() + 4, "Output includes an unchanged disc tail");
    const auto encoded = EncodePpf3(plan.sectors, source.BlockCheck());
    Ppf3 patch(encoded);
    Require(patch.HasBlockCheck() && patch.RecordCount() == 28, "Unexpected PPF output shape");
    SectorBuilder decoded;
    uint64_t previous = 0;
    patch.ForEach([&](uint64_t offset, std::span<unsigned char> bytes) {
        Require(offset >= previous, "Serialized output is nondeterministic");
        previous = offset + bytes.size();
        decoded.AddRaw(offset, bytes);
        return true;
    });
    const auto roundTrip = decoded.Finish();
    for (uint32_t lba = 0; lba < 128; ++lba)
    {
        auto actual = image.sectors->at(lba);
        const auto native = actual;
        roundTrip.Apply(lba, actual);
        auto expected = native;
        if (lba >= 60 && lba < 63)
            std::copy_n(stage.begin() + (lba - 60) * PayloadSize, PayloadSize,
                expected.begin() + PayloadOffset);
        if (lba == 30) Put(expected, PayloadOffset + 12, 30);
        Require(actual == expected, "Source-to-PPF output byte oracle differs");
    }
    Require(*image.sectors == before && source.ReadStage("a") == original, "Preparation changed source bytes");
    auto imported = std::vector<Ppf3>{ Ppf3(encoded) };
    const auto effective = image.Source(imported);
    Require(effective.Stages()[0].extent.first == 60
        && effective.ReadStage("a") == stage, "Output cannot be imported into the effective catalog");
}

static void TestOccupancyAndConflicts()
{
    Image image;
    SectorBuilder existing;
    const std::array<unsigned char, 4> pointer { 30, 0, 0, 0 };
    const std::array<unsigned char, 4> header { 1, 0, 4, 0 };
    existing.AddRaw(30 * RawSectorSize + PayloadOffset + 24, pointer);
    existing.AddRaw(60 * RawSectorSize + PayloadOffset, header);
    std::vector<Ppf3> patches { Ppf3(EncodePpf3(existing.Finish(), image.Block())) };
    const auto source = image.Source(patches);
    const auto plan = source.Compile("a", source.ReadStage("a"));
    Require(plan.placements[0].replacement.first == 64,
        "Unwritten zero pages of an existing relocated stage were reused");
    Reject<std::invalid_argument>([&] { source.Compile("b", source.ReadStage("b")); });

    SectorBuilder later;
    const std::array<unsigned char, 4> largerHeader { 1, 0, 6, 0 };
    later.AddRaw(60 * RawSectorSize + PayloadOffset, largerHeader);
    patches.emplace_back(EncodePpf3(later.Finish(), image.Block()));
    const auto ordered = image.Source(patches);
    Require(ordered.Compile("a", ordered.ReadStage("a")).placements[0].replacement.first == 66,
        "Later PPF stage-size edits were not included in occupancy");
    std::reverse(patches.begin(), patches.end());
    const auto reversed = image.Source(patches);
    Require(reversed.Compile("a", reversed.ReadStage("a")).placements[0].replacement.first == 64,
        "Selected PPF order was not preserved");

    SectorBuilder edit;
    const std::array<unsigned char, 1> byte { 0xCC };
    edit.AddRaw(31 * RawSectorSize + PayloadOffset + 100, byte);
    patches = { Ppf3(EncodePpf3(edit.Finish(), image.Block())) };
    const auto edited = image.Source(patches);
    Reject<std::invalid_argument>([&] { edited.Compile("a", edited.ReadStage("a")); });

    Image partial;
    std::fill(partial.Data(20).begin(), partial.Data(20).end(), static_cast<unsigned char>(0));
    const auto root = Record(20, 2048, std::string(1, '\0'), true);
    partial.Directory(20, { root, Record(20, 2048, std::string(1, '\1'), true),
        Record(21, 2048, "MGS", true), Record(60, 40 * 2048 + 17, "DUMMY3M.DAT;1", false) });
    partial.Data(100)[0] = 0xCC;
    Require(partial.Source().Arena().count == 40, "Partial DUMMY3M tail became allocatable");
}

static void TestTableBounds()
{
    Image image;
    Put(image.Data(30), 0, 16);
    Require(image.Source().Stages().size() == 2, "Aligned table bound was rejected");
    Put(image.Data(30), 0, 1140);
    image.Data(30)[1144] = 'z';
    Put(image.Data(30), 1152, 8);
    image.Data(38)[0] = 1;
    Put(image.Data(38), 2, 1, 2);
    const auto source = image.Source();
    Require(source.Stages().size() == 3 && source.Stages().back().directoryField == 1152,
        "Final entry extending beyond the guest loop bound was lost");
    Require(source.Compile("z", source.ReadStage("z")).sectors.ByteCount() == PayloadSize + 4,
        "Final entry cannot be relocated");

    image = {};
    SectorBuilder changed;
    const std::array<unsigned char, 4> header { 13, 0, 0, 0 };
    changed.AddRaw(30 * RawSectorSize + PayloadOffset, header);
    std::vector<Ppf3> patches { Ppf3(EncodePpf3(changed.Finish(), image.Block())) };
    Reject<std::invalid_argument>([&] { image.Source(patches); });
}

static void TestAtomicRepacking()
{
    Image image;
    std::fill(image.Data(20).begin(), image.Data(20).end(), uint8_t{0});
    const auto root = Record(20, 2048, std::string(1, '\0'), true);
    image.Directory(20, {root, Record(20,2048,std::string(1,'\1'),true),
        Record(21,2048,"MGS",true), Record(60,3*2048,"DUMMY3M.DAT;1",false),
        Record(110,2048,"OTHER.BIN;1",false)});
    Put(image.Data(30),24,3);
    image.Data(33)[0]=1;
    Put(image.Data(33),2,3,2);
    const auto pristine = *image.sectors;
    const auto source = image.Source();
    auto a=source.ReadStage("a"), b=source.ReadStage("b");
    a.resize(3*PayloadSize,0xAB); Put(a,2,3,2);
    b.resize(4*PayloadSize,0xCD); Put(b,2,4,2);
    std::vector<std::string> invoked;
    const std::array<StageResourceEdit,2> edits {{
        {"a",[&](auto bytes) { Require(std::equal(bytes.begin(),bytes.end(),source.ReadStage("a").begin()),
            "First editor did not see its immutable baseline"); invoked.push_back("a"); return a; }},
        {"b",[&](auto bytes) { Require(std::equal(bytes.begin(),bytes.end(),source.ReadStage("b").begin()),
            "Later editor saw repacked output rather than its baseline"); invoked.push_back("b"); return b; }}
    }};
    const auto plan = source.CompileResources(edits);
    Require(invoked == std::vector<std::string>({"a","b"})
        && plan.placements[0].replacement.first==60 && plan.placements[1].replacement.first==31,
        "Atomic repacking did not allocate largest-first in reclaimed source space");
    std::vector<Ppf3> patches {Ppf3(EncodePpf3(plan.sectors,source.BlockCheck()))};
    const auto rebuilt=image.Source(patches);
    Require(rebuilt.ReadStage("a")==a && rebuilt.ReadStage("b")==b && *image.sectors==pristine,
        "Atomic repacking lost a stage or mutated the source");
    auto failing=edits;
    failing[1].rebuild=[](auto) -> std::vector<unsigned char> { throw std::invalid_argument("editor failed"); };
    Reject<std::invalid_argument>([&] { source.CompileResources(failing); });
    Require(*image.sectors==pristine,"Failed atomic preparation mutated the source");
    auto huge=edits;
    huge[1].rebuild=[](auto) { std::vector<unsigned char> bytes(20*PayloadSize); bytes[0]=1; Put(bytes,2,20,2); return bytes; };
    Reject<std::out_of_range>([&] { source.CompileResources(huge); });
    image.Directory(20, {root, Record(20,2048,std::string(1,'\1'),true),
        Record(21,2048,"MGS",true), Record(60,3*2048,"DUMMY3M.DAT;1",false),
        Record(31,2048,"ALIAS.BIN;1",false)});
    Reject<std::invalid_argument>([&] { image.Source().CompileResources(edits); });
    *image.sectors=pristine;
    Put(image.Data(30),0,24);
    image.Data(30)[28]='c'; Put(image.Data(30),36,2);
    image.Data(32)[0]=1; Put(image.Data(32),2,1,2);
    Reject<std::invalid_argument>([&] { image.Source().CompileResources(edits); });
}

static void TestBatchComposition()
{
    Image image;
    const auto original = *image.sectors;
    SectorBuilder edits;
    const std::array<unsigned char, 1> value {0xDA};
    edits.AddRaw(31 * RawSectorSize + PayloadOffset + 100, value);
    edits.AddRaw(34 * RawSectorSize + PayloadOffset + 200, value);
    edits.AddRaw(61 * RawSectorSize + PayloadOffset, value);
    std::vector<Ppf3> patches {Ppf3(EncodePpf3(edits.Finish(), image.Block()))};
    const auto source = image.Source(patches);
    const auto a = source.ReadStage("a"), b = source.ReadStage("b");
    const std::array<StageResourceEdit, 2> requests {{
        {"a", [&](std::span<const unsigned char> bytes) {
            Require(std::equal(bytes.begin(), bytes.end(), a.begin(), a.end()), "Batch editor lost baseline A edits");
            auto grown = a;
            grown.resize(3 * PayloadSize, 0xA1);
            Put(grown, 2, 3, 2);
            return grown;
        }},
        {"b", [&](std::span<const unsigned char> bytes) {
            Require(std::equal(bytes.begin(), bytes.end(), b.begin(), b.end()), "Batch editor read another stage's output");
            return b;
        }}
    }};
    const auto plan = source.CompileResources(requests);
    Require(plan.placements.size() == 2 && plan.placements[0].replacement.first == 62
        && plan.placements[1].replacement.first == 65
        && plan.sectors.ByteCount() == 6 * PayloadSize + 8, "Batch destinations overlap or ignored occupied sectors");
    auto combined = patches;
    const auto output = EncodePpf3(plan.sectors, image.Block());
    combined.emplace_back(output);
    const auto restored = image.Source(combined);
    auto grownA = a;
    grownA.resize(3 * PayloadSize, 0xA1);
    Put(grownA, 2, 3, 2);
    Require(restored.ReadStage("a") == grownA && restored.ReadStage("b") == b,
        "Serialized batch lost a rebuilt stage");
    Require(source.ReadStage("a") == a && source.ReadStage("b") == b && *image.sectors == original,
        "Batch mutated its baseline or source image");
    auto invalid = requests;
    invalid[1].rebuild = [](auto) { return std::vector<unsigned char>(PayloadSize); };
    Reject<std::invalid_argument>([&] { source.CompileResources(invalid); });
    Require(EncodePpf3(source.CompileResources(requests).sectors, image.Block()) == output,
        "Failed batch affected the next allocation");
    size_t calls = 0;
    const StageResourceEdit counting {"a", [&](auto) { ++calls; return a; }};
    const std::array<StageResourceEdit, 2> duplicate {counting, counting};
    Reject<std::invalid_argument>([&] { source.CompileResources(duplicate); });
    Require(calls == 0, "Duplicate stage editors were not rejected before execution");
    Reject<std::invalid_argument>([&] { source.CompileResources({}); });
    const StageResourceEdit exhausted {"a", [](auto) {
        std::vector<unsigned char> bytes(41 * PayloadSize);
        Put(bytes, 2, 41, 2);
        return bytes;
    }};
    Reject<std::out_of_range>([&] { source.CompileResources(std::span(&exhausted, 1)); });
}

static void TestEffectiveComposition()
{
    Image image;
    SectorBuilder edits;
    const std::array<unsigned char, 3> first { 0xAA, 0xBB, 0xCC };
    const std::array<unsigned char, 1> last { 0xDD };
    edits.AddRaw(31 * RawSectorSize + PayloadOffset + 100, first);
    std::vector<Ppf3> patches {Ppf3(EncodePpf3(edits.Finish(), image.Block()))};
    SectorBuilder later;
    later.AddRaw(31 * RawSectorSize + PayloadOffset + 101, last);
    patches.emplace_back(EncodePpf3(later.Finish(), image.Block()));
    const auto source = image.Source(patches);
    const auto payload = source.ReadStage("a");
    Require(payload[100] == 0xAA && payload[101] == 0xDD && payload[102] == 0xCC,
        "Effective stage did not preserve ordered source edits");
    Reject<std::invalid_argument>([&] { source.Compile("a", payload); });
    std::vector<unsigned char> grownPayload;
    const auto grown = source.CompileResource("a", [&](std::span<const unsigned char> effective) {
        Require(std::equal(effective.begin(), effective.end(), payload.begin(), payload.end()),
            "Resource editor received the unpatched source instead of the effective stage");
        grownPayload.assign(effective.begin(), effective.end());
        grownPayload.resize(3 * PayloadSize, 0x5A);
        Put(grownPayload, 2, 3, 2);
        return grownPayload;
    });
    Require(grown.placements[0].replacement.count == 3 && grown.sectors.ByteCount() == grownPayload.size() + 4,
        "Edited effective stage was not genuinely grown");
    auto grownPatches = patches;
    grownPatches.emplace_back(EncodePpf3(grown.sectors, image.Block()));
    Require(image.Source(grownPatches).ReadStage("a") == grownPayload && source.ReadStage("a") == payload,
        "Resource growth lost effective edits or changed the source");
    Reject<std::invalid_argument>([&] { source.CompileResource("a", {}); });
    Reject<std::invalid_argument>([&] { source.CompileResource("a", [](auto) {
        return std::vector<unsigned char>(PayloadSize, 0);
    }); });
    const auto plan = source.CompileEffective("a");
    Require(plan.sectors.ByteCount() == payload.size() + 4,
        "Composition copied unrelated writes or shifted a disc tail");
    auto baseline = *image.sectors;
    for (auto &patch : patches)
        patch.ForEach([&](uint64_t offset, std::span<unsigned char> bytes) {
            for (const auto byte : bytes)
            {
                baseline.at(static_cast<size_t>(offset / RawSectorSize))[offset % RawSectorSize] = byte;
                ++offset;
            }
            return true;
        });
    for (uint32_t lba = 0; lba < 128; ++lba)
    {
        auto actual = baseline[lba], expected = actual;
        plan.sectors.Apply(lba, actual);
        if (lba >= 60 && lba < 62)
            std::copy_n(payload.begin() + (lba - 60) * PayloadSize, PayloadSize,
                expected.begin() + PayloadOffset);
        if (lba == 30) Put(expected, PayloadOffset + 12, 30);
        Require(actual == expected, "Composed output changed unrelated raw bytes");
    }
    patches.emplace_back(EncodePpf3(plan.sectors, image.Block()));
    const auto effective = image.Source(patches);
    Require(effective.ReadStage("a") == payload && effective.ReadStage("b") == source.ReadStage("b"),
        "Composition changed effective stage content");
    const auto again = effective.CompileEffective("a");
    Require(again.placements[0].replacement.first == 62,
        "Composition reused the source allocation of an already-relocated stage");

    edits.AddRaw(31 * RawSectorSize + PayloadOffset + PayloadSize, last);
    patches = {Ppf3(EncodePpf3(edits.Finish(), image.Block()))};
    const auto envelope = image.Source(patches);
    Reject<std::invalid_argument>([&] { envelope.CompileEffective("a"); });

    SectorBuilder mixed;
    const std::array<unsigned char, 5> table {1, 0, 0, 0, 'b'};
    mixed.AddRaw(30 * RawSectorSize + PayloadOffset + 12, table);
    patches = {Ppf3(EncodePpf3(mixed.Finish(), image.Block()))};
    const auto directory = image.Source(patches);
    Require(directory.CompileEffective("a").sectors.ByteCount() == 2 * PayloadSize + 4,
        "Mixed directory records were not split by field ownership");

    auto patched = image.sectors->at(31);
    patched[PayloadOffset + 10] ^= 1;
    const auto parity = Mode2Form1Parity(patched);
    SectorBuilder derived;
    derived.AddRaw(31 * RawSectorSize + PayloadOffset, std::span(patched).subspan(PayloadOffset, PayloadSize));
    derived.AddRaw(31 * RawSectorSize + PayloadOffset + PayloadSize, parity);
    patches = {Ppf3(EncodePpf3(derived.Finish(), image.Block()))};
    const auto checksummed = image.Source(patches);
    const auto checksumPlan = checksummed.CompileEffective("a");
    patches.emplace_back(EncodePpf3(checksumPlan.sectors, image.Block()));
    Require(image.Source(patches).ReadStage("a") == checksummed.ReadStage("a"),
        "Recognized checksum updates prevented exact payload composition");

    const std::array<unsigned char, 1> header {3};
    derived.AddRaw(31 * RawSectorSize + 15, header);
    patches = {Ppf3(EncodePpf3(derived.Finish(), image.Block()))};
    const auto unsupported = image.Source(patches);
    Reject<std::invalid_argument>([&] { unsupported.CompileEffective("a"); });
}

static void TestParityRecognition()
{
    RawSector raw{};
    raw[15] = 2;
    for (size_t i = 0; i < PayloadSize; ++i) raw[PayloadOffset + i] = static_cast<unsigned char>(i);
    const auto expected = Mode2Form1Parity(raw);
    uint64_t fingerprint = 14695981039346656037ull;
    for (const auto byte : expected) fingerprint = (fingerprint ^ byte) * 1099511628211ull;
    // Independently computed by the existing cdecc.py reference.
    Require(fingerprint == 0x781B31303B2D9B2Dull, "Parity differs from the reference fixture");
    raw[12] = 0x12;
    Require(Mode2Form1Parity(raw) == expected, "Mode 2 address leaked into parity");
    raw[16] = raw[20] = 0x55;
    Require(Mode2Form1Parity(raw) != expected, "Mode 2 subheaders were omitted from parity");
    raw[18] |= 0x20;
    Reject<std::invalid_argument>([&] { Mode2Form1Parity(raw); });
    raw[18] = 0;
    raw[15] = 1;
    Reject<std::invalid_argument>([&] { Mode2Form1Parity(raw); });
}

static void TestRejections()
{
    Image image;
    image.Data(16)[84] ^= 1;
    Reject<std::invalid_argument>([&] { image.Source(); });
    image = {};
    image.Data(17)[0] = 1;
    Reject<std::invalid_argument>([&] { image.Source(); });
    image = {};
    image.Data(60)[17] = 1;
    Reject<std::invalid_argument>([&] { image.Source(); });
    image = {};
    Put(image.Data(30), 12, UINT32_MAX);
    Reject<std::out_of_range>([&] { image.Source(); });
    image = {};
    Put(image.Data(31), 2, 0x8000, 2);
    Reject<std::invalid_argument>([&] { image.Source(); });
    image = {};
    SectorBuilder write;
    const std::array<unsigned char, 1> byte { 1 };
    write.AddRaw(20 * RawSectorSize + PayloadOffset, byte);
    auto bytes = EncodePpf3(write.Finish(), image.Block());
    std::vector<Ppf3> patches { Ppf3(bytes) };
    Reject<std::invalid_argument>([&] { image.Source(patches); });
    bytes[60] ^= 1;
    patches = { Ppf3(bytes) };
    Reject<std::invalid_argument>([&] { image.Source(patches); });
    bytes.erase(bytes.begin() + 60, bytes.begin() + 1084);
    bytes[57] = 0;
    patches = { Ppf3(bytes) };
    Reject<std::invalid_argument>([&] { image.Source(patches); });
    Reject<std::invalid_argument>([&] { image.Source().ReadStage("absent"); });
}

static void TestVerifiedFile()
{
    struct Temporary
    {
        wchar_t path[MAX_PATH] {};
        Temporary()
        {
            wchar_t directory[MAX_PATH];
            if (!GetTempPathW(MAX_PATH, directory) || !GetTempFileNameW(directory, L"ktv", 0, path))
                throw std::runtime_error("Cannot create test temporary file");
        }
        ~Temporary() { if (!DeleteFileW(path)) std::cerr << "Cannot clean up image test file\n"; }
    } temporary;
    {
        const auto file = CreateFileW(temporary.path, GENERIC_WRITE, 0, nullptr,
            TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Require(file != INVALID_HANDLE_VALUE, "Cannot open temporary image");
        const std::array<unsigned char, RawSectorSize> zero {};
        DWORD written = 0;
        const auto success = WriteFile(file, zero.data(), static_cast<DWORD>(zero.size()), &written, nullptr);
        CloseHandle(file);
        Require(success && written == zero.size(), "Cannot write temporary image");
    }
    const std::string expected = "f81c4fa3aa1ad49efe00502d9d9a92330a660f1b0325d9184f23bf478e96e22e";
    {
        VerifiedRawImage image(temporary.path, expected);
        Require(image.SectorCount() == 1 && image.Read(0) == RawSector{}, "Verified file reader differs");
        const auto writable = CreateFileW(temporary.path, GENERIC_WRITE, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (writable != INVALID_HANDLE_VALUE) CloseHandle(writable);
        Require(writable == INVALID_HANDLE_VALUE, "Source can be modified while verified reader is alive");
        Reject<std::out_of_range>([&] { image.Read(1); });
    }
    {
        const auto stamp = std::filesystem::temp_directory_path() / L"ketchup-image-test.verified";
        std::filesystem::remove(stamp);
        { VerifiedRawImage image(temporary.path, expected, 0, {}, stamp); }
        Require(std::filesystem::exists(stamp), "Verified image stamp was not written");
        const auto written = std::filesystem::last_write_time(temporary.path);
        const auto poke = [&](char value) {
            std::fstream file(temporary.path, std::ios::in | std::ios::out | std::ios::binary);
            file.put(value);
        };
        poke(1);
        std::filesystem::last_write_time(temporary.path, written);
        {
            VerifiedRawImage image(temporary.path, expected, 0, {}, stamp);
            Require(image.Read(0)[0] == 1, "Unchanged image identity was hashed again");
        }
        std::filesystem::last_write_time(temporary.path, written + std::chrono::seconds(1));
        Reject<std::invalid_argument>([&] { VerifiedRawImage image(temporary.path, expected, 0, {}, stamp); });
        poke(0);
        std::filesystem::remove(stamp);
    }
    Reject<std::invalid_argument>([&] { VerifiedRawImage image(temporary.path, std::string(64, '0')); });
    Reject<std::invalid_argument>([&] { VerifiedRawImage image(temporary.path, "invalid"); });
    Reject<std::out_of_range>([&] { VerifiedRawImage image(temporary.path, expected, RawSectorSize); });
    Reject<std::invalid_argument>([&] { VerifiedRawImage image(temporary.path, expected, 1); });
    Reject<std::invalid_argument>([&] { VerifiedRawImage image(temporary.path, expected, 0, 2); });
    {
        std::vector<unsigned char> container(7 + RawSectorSize + 5);
        container[0] = container.back() = 0xAB;
        const auto file = CreateFileW(temporary.path, GENERIC_WRITE, 0, nullptr,
            TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Require(file != INVALID_HANDLE_VALUE, "Cannot open temporary container");
        DWORD written = 0;
        const auto success = WriteFile(file, container.data(), static_cast<DWORD>(container.size()), &written, nullptr);
        CloseHandle(file);
        Require(success && written == container.size(), "Cannot write temporary container");
    }
    {
        VerifiedRawImage slice(temporary.path, expected, 7, 1);
        Require(slice.Read(0) == RawSector{}, "Bounded image offsets were not applied to reads");
        Reject<std::invalid_argument>([&] { VerifiedRawImage image(temporary.path, expected); });
    }
    {
        constexpr uint32_t sectors = 70;
        std::vector<unsigned char> container(7 + size_t { sectors } * RawSectorSize);
        for (uint32_t i = 0; i < sectors; ++i)
            std::fill_n(container.begin() + 7 + size_t { i } * RawSectorSize, RawSectorSize, static_cast<unsigned char>(i + 1));
        const auto file = CreateFileW(temporary.path, GENERIC_WRITE, 0, nullptr,
            TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Require(file != INVALID_HANDLE_VALUE, "Cannot open temporary windowed image");
        DWORD written = 0;
        const auto success = WriteFile(file, container.data(), static_cast<DWORD>(container.size()), &written, nullptr);
        CloseHandle(file);
        Require(success && written == container.size(), "Cannot write temporary windowed image");
        VerifiedRawImage image(temporary.path, Sha256Of(std::span(container).subspan(7)), 7, sectors);
        for (const uint32_t sector : { 69u, 0u, 33u, 32u, 31u, 0u, 1u, 64u, 63u, 69u }) {
            RawSector expectedSector;
            expectedSector.fill(static_cast<unsigned char>(sector + 1));
            Require(image.Read(sector) == expectedSector, "Read-ahead returned the wrong sector");
        }
        Reject<std::out_of_range>([&] { image.Read(sectors); });
    }
}

static void TestRecipeTransaction()
{
    using namespace Ketchup::Authoring;
    const auto original = KetchupTests::FourBit();
    auto edited = original;
    edited[16] = 12;
    std::vector<unsigned char> dar;
    KetchupTests::Append(dar, 0xE625, original);
    KetchupTests::Append(dar, 0xE62B, original);
    std::vector<unsigned char> stage(2 * PayloadSize);
    stage[0] = 1;
    Put(stage, 2, 2, 2);
    stage[6] = 'n';
    stage[7] = 'd';
    Put(stage, 8, static_cast<uint32_t>(dar.size()));
    std::copy(dar.begin(), dar.end(), stage.begin() + PayloadSize);
    Image image;
    for (const auto lba : {31u, 34u})
        for (uint32_t i = 0; i < 2; ++i)
            std::copy_n(stage.begin() + i * PayloadSize, PayloadSize, image.Data(lba + i).begin());
    const auto source = image.Source();
    const auto before = *image.sectors;
    BuildRecipe recipe {std::string(64, 'a'), {}, {}};
    const auto pngPath = std::filesystem::absolute(L"shared.png");
    const auto pcxPath = std::filesystem::absolute(L"shared.pcx");
    for (const std::string name : {"a", "b"})
        for (const uint16_t id : std::array<uint16_t, 2>{0xE625, 0xE62B})
        {
            const bool png = name == "a" || id == 0xE62B;
            recipe.edits.push_back({name, {0, {id, 'p'}}, Sha256Of(original), png ? pngPath : pcxPath, png});
        }
    const auto png = PngCodec().Export(edited);
    std::map<std::filesystem::path, size_t> reads;
    const auto read = [&](const std::filesystem::path &path) {
        ++reads[path];
        return path == pngPath ? png : edited;
    };
    const auto build = PrepareRecipe(recipe, source, read);
    Require(reads.size() == 2 && reads.at(pngPath) == 1 && reads.at(pcxPath) == 1,
        "Recipe did not cache a shared input across stages and entries");
    Require(build.stages.size() == 2 && build.stages.at("a") == build.stages.at("b"),
        "Recipe stage grouping changed equivalent inputs");
    for (const auto &[name, payload] : build.stages)
    {
        const Resources::StageResources rebuilt(payload);
        Require(rebuilt.Export({0, {0xE625, 'p'}}) == edited
            && rebuilt.Export({0, {0xE62B, 'p'}}) == edited,
            "Recipe lost raw or converted PNG storage before archive rebuilding");
    }
    Require(build.plan.sectors.ByteCount() == 4 * PayloadSize + 8,
        "Recipe output includes bytes outside its stages and pointer fields");
    auto patches = std::vector<Ppf3>{Ppf3(EncodePpf3(build.plan.sectors, source.BlockCheck()))};
    const auto verification = image.Source(patches);
    for (const auto &[name, payload] : build.stages)
        Require(verification.ReadStage(name) == payload, "Recipe serialized stage read-back failed");
    auto invalid = recipe;
    invalid.edits.back().expectedSha256 = std::string(64, '0');
    Reject<std::invalid_argument>([&] { PrepareRecipe(invalid, source, read); });
    Require(*image.sectors == before && source.ReadStage("a") == stage && source.ReadStage("b") == stage,
        "Failed recipe mutated its source after preparing an earlier stage");
    const auto unchangedPng = PngCodec().Export(original);
    const auto unchanged = PrepareRecipe(recipe, source, [&](const std::filesystem::path &path) {
        return path == pngPath ? unchangedPng : original;
    });
    Require(unchanged.stages.at("a") == stage && unchanged.stages.at("b") == stage,
        "No-op recipe changed original PCX, DAR or stage bytes");
}

int main()
{
    TestSourceAndOutput();
    TestOccupancyAndConflicts();
    TestTableBounds();
    TestEffectiveComposition();
    TestBatchComposition();
    TestAtomicRepacking();
    TestRecipeTransaction();
    TestParityRecognition();
    TestRejections();
    TestVerifiedFile();
    std::cout << "Ketchup source identity, inventory and PPF preparation tests passed\n";
}

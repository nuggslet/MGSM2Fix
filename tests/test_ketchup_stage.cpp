#include "ketchup_stage.h"

#include <iostream>
#include <random>

using namespace Ketchup;

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class Exception, class Function>
static void Reject(Function function)
{
    try { function(); }
    catch (const Exception &) { return; }
    throw std::runtime_error("Invalid relocation was accepted");
}

static void Put32(std::vector<unsigned char> &bytes, size_t at, uint32_t value)
{
    for (size_t i = 0; i < 4; ++i) bytes[at + i] = static_cast<unsigned char>(value >> (8 * i));
}

static std::vector<unsigned char> Stage(size_t count, unsigned char fill)
{
    std::vector<unsigned char> bytes(count * PayloadSize, fill);
    bytes[0] = 1;
    bytes[1] = 0;
    bytes[2] = static_cast<unsigned char>(count);
    bytes[3] = static_cast<unsigned char>(count >> 8);
    return bytes;
}

struct Fixture
{
    uint32_t geometry = 64;
    uint32_t directoryLba = 2;
    std::vector<unsigned char> directory = std::vector<unsigned char>(PayloadSize);
    std::vector<SectorExtent> arenas { {20, 30} };
    std::vector<SectorExtent> occupied;
    std::vector<RawWriteRange> writes;
    std::vector<StageReplacement> replacements;

    Fixture()
    {
        Put32(directory, 0, 16);
        directory[4] = 'a';
        directory[16] = 'b';
        Put32(directory, 12, 6);
        Put32(directory, 24, 10);
        replacements.push_back({ 12, 6, 2, Stage(4, 0x31) });
        replacements.push_back({ 24, 10, 1, Stage(3, 0x72) });
    }

    StageRelocationPlan Compile() const
    {
        return CompileStageRelocations(geometry, directoryLba, directory,
            arenas, occupied, writes, replacements);
    }
};

static void TestAllocator()
{
    const std::array<SectorExtent, 2> arenas { SectorExtent{40, 10}, SectorExtent{10, 20} };
    const std::array<SectorExtent, 3> used { SectorExtent{12, 2}, SectorExtent{13, 3}, SectorExtent{18, 1} };
    SectorAllocator allocator(64, arenas, used);
    Require(allocator.Allocate(2).first == 10, "Allocation did not use the first gap");
    Require(allocator.Allocate(2, 4).first == 16, "Allocation alignment differs");
    Reject<std::out_of_range>([&] { allocator.Allocate(40); });
    Require(allocator.Allocate(3).first == 19, "Failed allocation consumed space");
    Reject<std::invalid_argument>([&] { allocator.Allocate(0); });
    Reject<std::invalid_argument>([&] { allocator.Allocate(1, 0); });
    Reject<std::invalid_argument>([&] { allocator.Reserve({ 2, 0 }); });
    Reject<std::out_of_range>([&] { allocator.Reserve({ 63, 2 }); });
    Reject<std::out_of_range>([&] { allocator.Reserve({ UINT32_MAX, UINT32_MAX }); });
    const std::array<SectorExtent, 2> overlapping { SectorExtent{4, 4}, SectorExtent{7, 4} };
    Reject<std::invalid_argument>([&] { SectorAllocator invalid(64, overlapping, {}); });
}

static void TestAllocatorReference()
{
    std::mt19937 random(0x4C41594F);
    for (size_t trial = 0; trial < 100; ++trial)
    {
        const std::array<SectorExtent, 1> arenas { SectorExtent{20, 180} };
        SectorAllocator allocator(256, arenas, {});
        std::array<bool, 256> occupied {};
        for (size_t i = 0; i < 30; ++i)
        {
            const uint32_t first = random() % 250;
            const uint32_t count = random() % 6 + 1;
            allocator.Reserve({ first, count });
            for (uint32_t j = first; j < first + count; ++j) occupied[j] = true;
        }
        for (size_t i = 0; i < 60; ++i)
        {
            const uint32_t count = random() % 12 + 1;
            const uint32_t alignment = random() % 7 + 1;
            uint32_t expected = 256;
            for (uint32_t first = 20; first + count <= 200; ++first)
            {
                if (first % alignment) continue;
                bool free = true;
                for (uint32_t j = first; j < first + count; ++j) free &= !occupied[j];
                if (free) { expected = first; break; }
            }
            if (expected == 256)
                Reject<std::out_of_range>([&] { allocator.Allocate(count, alignment); });
            else
            {
                const auto actual = allocator.Allocate(count, alignment);
                Require(actual.first == expected && actual.count == count, "Bitmap placement oracle differs");
                for (uint32_t j = expected; j < expected + count; ++j) occupied[j] = true;
            }
        }
    }
}

static void TestCompiledOutput()
{
    Fixture fixture;
    // Fully allocated zero pages and writes spanning a raw-sector boundary
    // must both exclude their sectors, even without any backing-image edits.
    fixture.occupied = { {21, 3} };
    fixture.writes = { {30 * RawSectorSize + RawSectorSize - 1, 2} };
    const auto plan = fixture.Compile();
    Require(plan.placements.size() == 2, "Missing stage placement");
    Require(plan.placements[0].replacement.first == 24
        && plan.placements[1].replacement.first == 32, "Occupied overlay space was reused");
    Require(plan.placements[0].original.first == 8
        && plan.placements[1].original.first == 12, "Original extents differ");
    Require(plan.sectors.ByteCount() == 7 * PayloadSize + 8
        && plan.sectors.SectorCount() == 8, "Unexpected relocation write footprint");

    std::vector<unsigned char> original(fixture.geometry * RawSectorSize);
    for (size_t i = 0; i < original.size(); ++i)
        original[i] = static_cast<unsigned char>((i * 29 + i / RawSectorSize) % 251);
    std::memcpy(original.data() + fixture.directoryLba * RawSectorSize + PayloadOffset,
        fixture.directory.data(), fixture.directory.size());
    auto expected = original;
    for (size_t i = 0; i < plan.placements.size(); ++i)
    {
        const auto &placement = plan.placements[i];
        const auto &stage = fixture.replacements[i];
        for (size_t byte = 0; byte < stage.bytes.size(); ++byte)
        {
            const size_t address = (placement.replacement.first + byte / PayloadSize) * RawSectorSize
                + PayloadOffset + byte % PayloadSize;
            expected[address] = stage.bytes[byte];
        }
        const auto relative = placement.replacement.first - fixture.directoryLba;
        for (size_t byte = 0; byte < 4; ++byte)
            expected[fixture.directoryLba * RawSectorSize + PayloadOffset + stage.directoryField + byte]
                = static_cast<unsigned char>(relative >> (8 * byte));
    }
    auto actual = original;
    for (uint32_t sector = 0; sector < fixture.geometry; ++sector)
        plan.sectors.Apply(sector, std::span<unsigned char, RawSectorSize>(
            actual.data() + sector * RawSectorSize, RawSectorSize));
    Require(actual == expected,
        "Compiled bytes differ: check old extents, headers/tails, directory and enlarged payload");

    const auto repeated = fixture.Compile();
    auto repeatBytes = original;
    for (uint32_t sector = 0; sector < fixture.geometry; ++sector)
        repeated.sectors.Apply(sector, std::span<unsigned char, RawSectorSize>(
            repeatBytes.data() + sector * RawSectorSize, RawSectorSize));
    Require(repeatBytes == actual, "Repeated compilation is nondeterministic");
}

static void TestAllSourcesReserved()
{
    Fixture fixture;
    fixture.arenas = { {0, 2}, {8, 20} };
    const auto plan = fixture.Compile();
    Require(plan.placements[0].replacement.first == 13, "A later source stage was overwritten");
    Require(plan.placements[1].replacement.first == 17, "Batch destinations overlap");
}

static void TestRejections()
{
    Fixture fixture;
    fixture.replacements[0].bytes[2] = 3;
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.replacements[0].bytes.push_back(0);
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.replacements[0].bytes.clear();
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.replacements[0].bytes = Stage(32768, 0);
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.replacements[0].expectedRelativeSector = 7;
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.replacements.push_back(fixture.replacements[0]);
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.replacements[0].directoryField = SIZE_MAX;
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.directory[4] = 0;
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    Put32(fixture.directory, 0, UINT32_MAX);
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.replacements[0].originalSectorCount = 0x8000;
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.replacements[0].originalSectorCount = 6;
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.occupied = fixture.arenas;
    Reject<std::out_of_range>([&] { fixture.Compile(); });
    fixture = {};
    fixture.geometry = 0;
    Reject<std::out_of_range>([&] { fixture.Compile(); });
    fixture = {};
    fixture.geometry = static_cast<uint32_t>((uint64_t{1} << 32) / RawSectorSize + 1);
    Reject<std::out_of_range>([&] { fixture.Compile(); });
    fixture = {};
    fixture.directoryLba = fixture.geometry;
    Reject<std::out_of_range>([&] { fixture.Compile(); });
    fixture = {};
    fixture.writes = { {0, UINT64_MAX} };
    Reject<std::out_of_range>([&] { fixture.Compile(); });
    fixture = {};
    fixture.writes = { {0, 0} };
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.writes = { {8 * RawSectorSize + 24, 1} };
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
    fixture = {};
    fixture.writes = { {2 * RawSectorSize + PayloadOffset + 12, 1} };
    Reject<std::invalid_argument>([&] { fixture.Compile(); });
}

static void TestNoPartialResult()
{
    Fixture fixture;
    fixture.arenas = { {20, 5} };
    const auto directory = fixture.directory;
    const auto first = fixture.replacements[0].bytes;
    Reject<std::out_of_range>([&] { fixture.Compile(); });
    Require(fixture.directory == directory && fixture.replacements[0].bytes == first,
        "Failed compilation mutated caller-owned input");
    fixture.replacements.pop_back();
    const auto plan = fixture.Compile();
    Require(plan.placements[0].replacement.first == 20, "Failed batch retained an allocation");

    Fixture zero;
    zero.replacements.resize(1);
    zero.replacements[0].bytes = Stage(4, 0);
    const auto zeroPlan = zero.Compile();
    std::array<unsigned char, RawSectorSize> sector;
    sector.fill(0xFF);
    zeroPlan.sectors.Apply(zeroPlan.placements[0].replacement.first + 3, sector);
    for (size_t i = PayloadOffset; i < PayloadOffset + PayloadSize; ++i)
        Require(sector[i] == 0, "Zero replacement pages were incorrectly skipped");
    Require(sector[0] == 0xFF && sector.back() == 0xFF, "Raw-sector envelope was changed");
}

static void TestLargeWriteInventory()
{
    Fixture fixture;
    for (size_t i = 0; i < 100000; ++i)
        fixture.writes.push_back({ 20 * RawSectorSize + PayloadOffset + i % 2000, 1 });
    const auto plan = fixture.Compile();
    Require(plan.placements[0].replacement.first == 21
        && plan.placements[1].replacement.first == 25, "Large write inventory was not reserved");
}

static void TestDirectoryPayloadMapping()
{
    Fixture fixture;
    fixture.directory.assign(PayloadSize * 2, 0);
    Put32(fixture.directory, 0, 2056);
    fixture.directory[2044] = 'a';
    fixture.directory[2056] = 'b';
    Put32(fixture.directory, 2052, 6);
    Put32(fixture.directory, 2064, 10);
    fixture.replacements[0].directoryField = 2052;
    fixture.replacements[1].directoryField = 2064;
    const auto plan = fixture.Compile();
    std::array<unsigned char, RawSectorSize> sector;
    sector.fill(0xAA);
    Require(!plan.sectors.Apply(2, sector), "Unmodified directory sector was written");
    plan.sectors.Apply(3, sector);
    for (size_t byte = 0; byte < sector.size(); ++byte)
    {
        unsigned char expected = 0xAA;
        if (byte >= PayloadOffset + 4 && byte < PayloadOffset + 8)
            expected = byte == PayloadOffset + 4 ? 18 : 0;
        if (byte >= PayloadOffset + 16 && byte < PayloadOffset + 20)
            expected = byte == PayloadOffset + 16 ? 22 : 0;
        Require(sector[byte] == expected, "Directory field used a raw rather than cooked offset");
    }
}

int main()
{
    TestAllocator();
    TestAllocatorReference();
    TestCompiledOutput();
    TestAllSourcesReserved();
    TestRejections();
    TestNoPartialResult();
    TestLargeWriteInventory();
    TestDirectoryPayloadMapping();
    std::cout << "Ketchup offline stage relocation tests passed\n";
}

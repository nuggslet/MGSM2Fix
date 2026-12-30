#include "ketchup_sector.h"
#include "ketchup_ppf.h"
#include "ketchup_disc_session.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <random>

using namespace Ketchup;
using RawSector = std::array<unsigned char, RawSectorSize>;

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class Exception, class Function>
static void Reject(Function function)
{
    try { function(); }
    catch (const Exception &) { return; }
    throw std::runtime_error("Invalid write was accepted");
}

static void TestRawWrites()
{
    SectorBuilder builder;
    RawSector sector {};
    Require(!builder.Finish().Apply(0, sector), "Empty plan changed a sector");

    const std::array<unsigned char, 4> first { 1, 2, 3, 4 };
    const std::array<unsigned char, 2> last { 8, 9 };
    builder.AddRaw(RawSectorSize - 2, first);
    builder.AddRaw(RawSectorSize - 1, last);
    const auto plan = builder.Finish();
    Require(plan.SectorCount() == 2 && plan.ByteCount() == 4, "Unique byte totals differ");
    sector.fill(0xCC);
    Require(plan.Apply(0, sector), "Missing first sector");
    Require(sector[RawSectorSize - 2] == 1 && sector.back() == 8
        && sector[RawSectorSize - 3] == 0xCC, "First sector boundary differs");
    sector.fill(0xCC);
    plan.Apply(1, sector);
    Require(sector[0] == 9 && sector[1] == 4 && sector[2] == 0xCC,
        "Raw continuation or last-writer precedence differs");
    const auto before = sector;
    Require(!plan.Apply(2, sector) && before == sector, "Unpatched sector changed");

    builder.AddRaw(0, last);
    Require(!plan.Apply(2, sector) && plan.ByteCount() == 4,
        "Published plan changed with its builder");
}

static void TestRandomParity()
{
    constexpr size_t count = 32;
    std::vector<unsigned char> expected(count * RawSectorSize, 0xA5);
    SectorBuilder builder;
    std::mt19937 random(0x4B455443);
    std::array<unsigned char, 255> bytes;
    for (size_t record = 0; record < 20000; ++record)
    {
        const size_t size = random() % bytes.size() + 1;
        const size_t offset = random() % (expected.size() - size + 1);
        for (auto &byte : bytes) byte = static_cast<unsigned char>(random());
        builder.AddRaw(offset, std::span(bytes).first(size));
        std::memcpy(expected.data() + offset, bytes.data(), size);
    }
    const auto plan = builder.Finish();
    for (uint32_t number = 0; number < count; ++number)
    {
        RawSector sector;
        sector.fill(0xA5);
        plan.Apply(number, sector);
        Require(std::equal(sector.begin(), sector.end(), expected.begin() + number * RawSectorSize),
            "Random PPF-sized writes differ from ordered raw-image writes");
    }
}

static void TestNativeContinuation()
{
    for (size_t position : { size_t{0}, size_t{24}, size_t{2040}, size_t{2071} })
    for (size_t size : { size_t{2049}, size_t{4096}, size_t{8193} })
    {
        std::vector<unsigned char> bytes(size);
        for (size_t i = 0; i < size; ++i) bytes[i] = static_cast<unsigned char>(i * 17);
        SectorBuilder builder;
        builder.AddNativeBlock(3 * RawSectorSize + position, bytes);
        const auto plan = builder.Finish();
        const size_t first = (std::min)(PayloadOffset + PayloadSize - position, size);
        for (uint32_t number = 0; number < 12; ++number)
        {
            RawSector expected, actual;
            expected.fill(0xCC);
            actual = expected;
            // Independent transcription of the native descriptor's read logic.
            if (number == 3)
                std::memcpy(expected.data() + position, bytes.data(), first);
            else if (number > 3)
            {
                const size_t source = first + (number - 4) * PayloadSize;
                if (source < size)
                    std::memcpy(expected.data() + PayloadOffset, bytes.data() + source,
                        (std::min)(PayloadSize, size - source));
            }
            plan.Apply(number, actual);
            Require(actual == expected, "Native cooked continuation differs");
        }
    }
}

static void TestValidation()
{
    SectorBuilder builder;
    const std::array<unsigned char, 2> bytes { 1, 2 };
    Reject<std::invalid_argument>([&] { builder.AddRaw(0, {}); });
    Reject<std::out_of_range>([&] { builder.AddRaw(uint64_t{1} << 32, bytes); });
    Reject<std::out_of_range>([&] { builder.AddRaw(UINT32_MAX, bytes); });
    builder.AddRaw(UINT32_MAX, std::span(bytes).first(1));
    const auto before = builder.Finish().ByteCount();
    const std::vector<unsigned char> large(4096);
    Reject<std::invalid_argument>([&] { builder.AddNativeBlock(2072, large); });
    Reject<std::out_of_range>([&] { builder.AddNativeBlock(UINT32_MAX - 4095ull, large); });
    Require(builder.Finish().ByteCount() == before, "Rejected write partially changed builder");
    RawSector sector {};
    const auto number = UINT32_MAX / RawSectorSize;
    builder.Finish().Apply(number, sector);
    Require(sector[UINT32_MAX % RawSectorSize] == 1, "Last 32-bit byte was lost");
}

static void TestOrderedAppend()
{
    SectorPlan plan;
    const std::array<unsigned char, 2> bytes { 1, 2 };
    plan.AppendOrdered(10, bytes);
    plan.AppendOrdered(12, bytes);
    plan.AppendOrdered(RawSectorSize + 4, bytes);
    Reject<std::invalid_argument>([&] { plan.AppendOrdered(RawSectorSize + 5, bytes); });
    Reject<std::invalid_argument>([&] { plan.AppendOrdered(3, bytes); });
    Reject<std::invalid_argument>([&] { plan.AppendOrdered(2 * RawSectorSize - 1, bytes); });
    Reject<std::invalid_argument>([&] { plan.AppendOrdered(2 * RawSectorSize, {}); });
    std::vector<std::pair<uint64_t, size_t>> writes;
    plan.ForEachWrite([&](uint64_t offset, auto data) { writes.push_back({ offset, data.size() }); });
    Require(writes == std::vector<std::pair<uint64_t, size_t>> { { 10, 4 }, { RawSectorSize + 4, 2 } }
        && plan.SectorCount() == 2 && plan.ByteCount() == 6, "Ordered writes were not merged into runs");
    const auto copy = plan;
    RawSector sector {};
    Require(copy.Apply(0, sector) && sector[10] == 1 && sector[13] == 2 && sector[14] == 0,
        "Copied plan differs");
}

static void TestCacheLifetime()
{
    SectorBuilder builder;
    const std::array<unsigned char, 1> value { 42 };
    builder.AddRaw(24, value);
    const auto plan = builder.Finish();
    SectorBuffers buffers;
    RawSector original;
    original.fill(0xAA);
    auto *first = buffers.Read(0, 0, original, plan);
    Require(first[24] == 42 && original[24] == 0xAA, "Native cache was modified");
    for (size_t slot = 1; slot < 4; ++slot)
        buffers.Read(slot, static_cast<uint32_t>(slot), original, plan);
    Require(first[24] == 42, "Another cache slot invalidated returned bytes");
    auto *again = buffers.Read(0, 0, original, plan);
    Require(again == first && again[24] == 42, "Repeated cached read differs");
    SectorPlan empty;
    auto *released = buffers.Read(0, 0, original, empty);
    Require(released == first && released[24] == 0xAA, "Old overlay survived release");
    auto *switched = buffers.Read(0, 7, original, plan);
    Require(switched[24] == 0xAA, "Cache reuse leaked a prior sector's bytes");
    Reject<std::out_of_range>([&] { buffers.Read(4, 0, original, plan); });
}

static std::vector<unsigned char> Header(bool blockCheck = false, bool undo = false)
{
    std::vector<unsigned char> bytes(blockCheck ? 1084 : 60);
    const std::string_view magic = "PPF30";
    std::copy(magic.begin(), magic.end(), bytes.begin());
    bytes[5] = 2;
    bytes[57] = blockCheck;
    bytes[58] = undo;
    return bytes;
}

static void TestDiscSessions()
{
    int firstManager = 0, secondManager = 0;
    DiscSession first(&firstManager, "first.bin"), second(&secondManager, "second.bin");
    const std::array<unsigned char, 1> edit {42};
    first.Begin("first-ram");
    first.Pending()->builder.AddRaw(PayloadOffset, edit);
    Reject<std::logic_error>([&] { second.Publish({}, {}, {}); });
    first.Reject();
    second.Begin("second-ram");
    Reject<std::logic_error>([&] { first.Publish(first.Pending()->builder.Finish(), {}, {}); });
    second.Publish(second.Pending()->builder.Finish(), {}, {});
    Require(second.plan.ByteCount() == 0, "An outgoing preparation leaked into a new disc owner");

    first.Begin("first-ram");
    first.Pending()->builder.AddRaw(PayloadOffset, edit);
    first.Publish(first.Pending()->builder.Finish(), {}, {});
    RawSector original {};
    auto *returned = first.buffers.Read(0, 0, original, first.plan);
    first.sourceCheckUntouched = false;
    first.inventoryExported = true;
    first.Release();
    Require(returned[PayloadOffset] == 42, "Releasing patches invalidated a returned native slot");
    first.Begin("new-ram");
    Require(first.Pending()->builder.Finish().ByteCount() == 0
        && !first.sourceCheckUntouched && first.inventoryExported,
        "Restarting preparation leaked writes or forgot manager-lifetime source guards");
    first.InvalidateBaseline();
    Reject<std::logic_error>([&] { first.Publish({}, {}, {}); });
    first.Abandon();
    Reject<std::logic_error>([&] { first.Publish({}, {}, {}); });
}

static void Record(std::vector<unsigned char> &file, uint64_t offset,
    std::span<const unsigned char> bytes, bool undo = false)
{
    for (size_t i = 0; i < 8; ++i) file.push_back(static_cast<unsigned char>(offset >> (8 * i)));
    file.push_back(static_cast<unsigned char>(bytes.size()));
    file.insert(file.end(), bytes.begin(), bytes.end());
    if (undo) file.insert(file.end(), bytes.size(), 0xFF);
}

static void Trailer(std::vector<unsigned char> &file, std::string_view text)
{
    for (const auto part : { std::string_view{"@BEGIN_FILE_ID.DIZ"}, text,
        std::string_view{"@END_FILE_ID.DIZ"} })
        file.insert(file.end(), part.begin(), part.end());
    file.push_back(static_cast<unsigned char>(text.size()));
    file.push_back(static_cast<unsigned char>(text.size() >> 8));
}

static void TestPpf()
{
    const std::array<unsigned char, 3> bytes { 10, 20, 30 };
    for (bool blockCheck : { false, true })
    for (bool undo : { false, true })
    for (bool trailer : { false, true })
    for (auto description : { std::string_view{}, std::string_view{"test description"} })
    {
        auto file = Header(blockCheck, undo);
        Record(file, 24, bytes, undo);
        Record(file, uint64_t{1} << 40, bytes, undo);
        if (trailer) Trailer(file, description);
        Ppf3 patch(std::move(file));
        Require(patch.IsRawImage() && patch.RecordCount() == 2
            && patch.HasBlockCheck() == blockCheck && patch.HasUndo() == undo,
            "PPF3 header/trailer interpretation differs");
        size_t calls = 0;
        patch.ForEach([&](uint64_t offset, std::span<unsigned char> record) {
            Require(offset == (calls == 0 ? 24 : uint64_t{1} << 40)
                && std::equal(record.begin(), record.end(), bytes.begin(), bytes.end()),
                "PPF3 offset/data/undo decoding differs");
            ++calls;
            return true;
        });
        Require(calls == 2, "PPF3 lost a record");
        calls = 0;
        Require(!patch.ForEach([&](auto, auto) { ++calls; return false; }) && calls == 1,
            "PPF3 ignored application failure");
    }
    auto valid = Header();
    Record(valid, 24, bytes);
    for (size_t length = 0; length < 60; ++length)
        Reject<std::invalid_argument>([&] { Ppf3 patch({valid.begin(), valid.begin() + length}); });
    for (size_t length = 61; length < valid.size(); ++length)
        Reject<std::invalid_argument>([&] { Ppf3 patch({valid.begin(), valid.begin() + length}); });
    auto zero = Header();
    Record(zero, 0, {});
    Reject<std::invalid_argument>([&] { Ppf3 patch(zero); });
    auto invalidFlags = valid;
    invalidFlags[58] = 2;
    Reject<std::invalid_argument>([&] { Ppf3 patch(invalidFlags); });
    auto truncatedCheck = Header();
    truncatedCheck[57] = 1;
    Reject<std::invalid_argument>([&] { Ppf3 patch(truncatedCheck); });
    auto invalidTrailer = valid;
    Trailer(invalidTrailer, "test");
    invalidTrailer[valid.size()] = '!';
    Reject<std::invalid_argument>([&] { Ppf3 patch(invalidTrailer); });
    auto malformedTail = valid;
    malformedTail.push_back(0);
    Reject<std::invalid_argument>([&] { Ppf3 patch(malformedTail); });

    const std::vector<unsigned char> longest(255, 0xAB);
    auto pipeline = Header(true, true);
    Record(pipeline, RawSectorSize - 1, longest, true);
    Record(pipeline, RawSectorSize, bytes, true);
    Ppf3 patch(std::move(pipeline));
    SectorBuilder builder;
    patch.ForEach([&](uint64_t offset, std::span<unsigned char> record) {
        if (offset == RawSectorSize) record[1] = 99;
        builder.AddNativeBlock(offset, record);
        return true;
    });
    RawSector sector {};
    builder.Finish().Apply(1, sector);
    Require(sector[0] == 10 && sector[1] == 99 && sector[2] == 30
        && sector[3] == 0xAB && sector[254] == 0,
        "PPF decoding, configured overrides and ordered native preparation disagree");
}

static void TestFile(const char *path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    Require(static_cast<bool>(input), "Cannot open fixture PPF3");
    const auto size = input.tellg();
    Require(size >= 0, "Cannot size fixture PPF3");
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    input.seekg(0);
    Require(static_cast<bool>(input.read(reinterpret_cast<char *>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()))), "Cannot read fixture PPF3");
    Ppf3 patch(std::move(bytes));
    Require(patch.IsRawImage(), "Fixture is not a raw-image PPF3");
    SectorBuilder builder;
    std::map<uint32_t, RawSector> reference;
    patch.ForEach([&](uint64_t offset, std::span<unsigned char> record) {
        builder.AddNativeBlock(offset, record);
        for (size_t i = 0; i < record.size(); ++i)
            reference[static_cast<uint32_t>((offset + i) / RawSectorSize)][(offset + i) % RawSectorSize] = record[i];
        return true;
    });
    const auto plan = builder.Finish();
    Require(plan.SectorCount() == reference.size(), "Fixture sector totals differ");
    for (const auto &[number, expected] : reference)
    {
        RawSector actual {};
        plan.Apply(number, actual);
        Require(actual == expected, "Fixture differs from ordered raw writes");
    }
    std::cout << "Fixture passed: " << patch.RecordCount() << " records, "
        << plan.ByteCount() << " bytes, " << plan.SectorCount() << " sectors\n";
}

static void Benchmark()
{
    struct Record { uint32_t sector; size_t offset; std::array<unsigned char, 32> bytes; };
    std::vector<Record> records;
    SectorBuilder builder;
    const auto start = std::chrono::steady_clock::now();
    for (uint32_t i = 0; i < 100000; ++i)
    {
        Record record { i % 8192, PayloadOffset + (i * 37 % (PayloadSize - 32)), {} };
        record.bytes.fill(static_cast<unsigned char>(i));
        builder.AddRaw(record.sector * RawSectorSize + record.offset, record.bytes);
        records.push_back(record);
    }
    const auto plan = builder.Finish();
    const auto prepared = std::chrono::steady_clock::now();
    std::vector<RawSector> indexed(1024), linear(1024);
    const auto indexedStart = std::chrono::steady_clock::now();
    for (uint32_t i = 0; i < indexed.size(); ++i) plan.Apply(i * 7, indexed[i]);
    const auto indexedEnd = std::chrono::steady_clock::now();
    for (uint32_t i = 0; i < linear.size(); ++i)
        for (const auto &record : records)
            if (record.sector == i * 7)
                std::memcpy(linear[i].data() + record.offset, record.bytes.data(), record.bytes.size());
    const auto linearEnd = std::chrono::steady_clock::now();
    Require(indexed == linear, "Indexed reader differs from full descriptor scan");
    const auto milliseconds = [](auto elapsed) {
        return std::chrono::duration<double, std::milli>(elapsed).count();
    };
    std::cout << "100000 records, " << plan.SectorCount() << " sectors: prepare "
        << milliseconds(prepared - start) << " ms; 1024 reads indexed "
        << milliseconds(indexedEnd - indexedStart) << " ms, linear "
        << milliseconds(linearEnd - indexedEnd) << " ms\n";
}

int main(int argc, char **argv)
{
    TestRawWrites();
    TestRandomParity();
    TestNativeContinuation();
    TestValidation();
    TestOrderedAppend();
    TestCacheLifetime();
    TestDiscSessions();
    TestPpf();
    for (int i = 1; i < argc; ++i) TestFile(argv[i]);
    Benchmark();
    std::cout << "Ketchup sector tests passed\n";
}

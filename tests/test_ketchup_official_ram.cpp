#include "ketchup_official_ram.h"
#include "sq_dispatch_gate.h"
#include "ketchup_source_fixture.h"
#include <iostream>

using namespace Ketchup;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class F> static void Reject(F operation)
{
    try { operation(); }
    catch (const std::invalid_argument &) { return; }
    throw std::runtime_error("Invalid official RAM ownership or mapping accepted");
}

static void TestMapping()
{
    const uint64_t base = 51 * RawSectorSize + PayloadOffset;
    const BootRamMapping mapping(base, 4 * RawSectorSize);
    Require(mapping.DiscOffset(0x10000) == base, "First RAM byte mapped to the wrong disc offset");
    Require(mapping.DiscOffset(0x10000 + PayloadSize - 1) == base + PayloadSize - 1,
        "Last payload byte crossed a cooked-sector boundary");
    Require(mapping.DiscOffset(0x10000 + PayloadSize) == base + RawSectorSize,
        "Next RAM payload sector did not skip the raw-sector tail");
    mapping.RequireFile(50, 5 * PayloadSize, 128);
    KetchupSourceTests::Image image;
    using KetchupSourceTests::Record;
    image.Directory(20, {Record(20, 2048, std::string(1, '\0'), true),
        Record(20, 2048, std::string(1, '\1'), true), Record(21, 2048, "MGS", true),
        Record(60, 40 * 2048, "DUMMY3M.DAT;1", false), Record(110, 2048, "BOOT.EXE;1", false),
        Record(50, 5 * 2048, "MAIN.EXE;1", false)});
    Require(mapping.RequireSource(image.Source(), 128) == "/MAIN.EXE;1",
        "RAM mapping selected a bootstrap instead of the preloaded game executable");
    Reject([&] { BootRamMapping(base, 3 * RawSectorSize).RequireSource(image.Source(), 128); });
    Reject([&] { mapping.RequireFile(49, 5 * PayloadSize, 128); });
    Reject([&] { mapping.RequireFile(50, 4 * PayloadSize, 128); });
    Reject([&] { mapping.RequireFile(50, 5 * PayloadSize, 54); });
    Reject([&] { BootRamMapping(base + 1, RawSectorSize); });
    Reject([&] { BootRamMapping(base, 0); });
    Reject([&] { BootRamMapping(base, RawSectorSize - 1); });
    Reject([&] { BootRamMapping(base, 0x200000 / PayloadSize * RawSectorSize); });
    std::vector<unsigned char> bytes(6000);
    for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = static_cast<unsigned char>(i);
    OfficialRamSnapshot snapshot {"mapped", {
        {0x200000, true, {7}}, {0x107FC, true, bytes}, {0x10802, true, {9, 0}},
        {0x20, false, {6}}}};
    auto expected = bytes;
    expected[6] = 9; expected[7] = 0;
    const auto plan = snapshot.DiscWrites(mapping);
    Require(plan.ByteCount() == bytes.size(), "RAM mapping added a mailbox or duplicated overlapping records");
    const auto roundTrip = mapping.RamWrites(plan);
    Require(roundTrip.size() == 1 && roundTrip[0].address == 0x107FC && roundTrip[0].data == expected,
        "RAM/disc mapping lost bytes, zeros, record priority or cooked-sector boundaries");
    plan.ForEachWrite([&](uint64_t offset, auto data) {
        Require(offset % RawSectorSize >= PayloadOffset
            && offset % RawSectorSize + data.size() <= PayloadOffset + PayloadSize,
            "Projected RAM touched a raw-sector header or tail");
    });
    SectorBuilder final;
    plan.ForEachWrite([&](uint64_t offset, auto data) { final.AddRaw(offset, data); });
    mapping.Add(final, 0x10802, std::array<unsigned char, 1>{0});
    final.AddRaw(base + PayloadSize, std::vector<unsigned char>(RawSectorSize - PayloadSize, 0xFF));
    final.AddRaw(2 * RawSectorSize, std::array<unsigned char, 1>{1});
    expected[6] = 0;
    const auto composed = mapping.RamWrites(final.Finish());
    Require(composed.size() == 1 && composed[0].data == expected,
        "Final RAM mapping lost an explicit zero override or included raw-sector metadata");
    snapshot.records.push_back({0x20, true, {6}});
    Reject([&] { snapshot.DiscWrites(mapping); });
    snapshot.records.back() = {0x11FFF, true, {1, 2}};
    Reject([&] { snapshot.DiscWrites(mapping); });
}

static void TestImageTransition()
{
    using Change = OfficialRamSnapshot::Change;
    const OfficialRamSnapshot japanese {"980/JAPAN", {{0x11000, true, {1, 2}}}};
    Require(japanese.ChangeFrom(japanese) == Change::None, "Unchanged reset invalidated RAM composition");
    OfficialRamCapture capture;
    capture.Begin("99/INTEGRAL", {});
    const auto initializing = capture.Finish();
    Require(initializing.ChangeFrom(japanese) == Change::Scope,
        "New image's empty RAM initialization was mistaken for a late patch mutation");
    const OfficialRamSnapshot integral {"99/INTEGRAL", {{0x11000, true, {3, 4}}}};
    Require(integral.ChangeFrom(initializing) == Change::Contents,
        "New image's populated RAM table lost its own selection identity");
    Require(integral.ChangeFrom(japanese) == Change::Scope,
        "Populated image transition was mistaken for a late patch mutation");
    Require(integral.ChangeFrom(integral) == Change::None, "Same-image reset changed selection identity");
    auto changed = integral;
    changed.records[0].bytes[0] = 0;
    Require(changed.ChangeFrom(integral) == Change::Contents, "Same-image late byte change escaped detection");
    changed = integral;
    changed.records[0].enabled = false;
    Require(changed.ChangeFrom(integral) == Change::Contents, "Same-image late condition change escaped detection");
    Require(initializing.ChangeFrom(integral) == Change::Contents, "Same-image table removal escaped detection");
}

int main()
{
    try
    {
        OfficialRamCapture capture;
        const std::array spans {OfficialRamSpan{0x200000, 2, true}, OfficialRamSpan{0x11000, 2, false}};
        Require(!capture.Observe(8, 0x200000, 2), "Unscoped doorbell traffic was captured");
        capture.Begin("release", spans);
        Require(!capture.Observe(8, 0x200000, 0) && !capture.Observe(8, 0x200001, 1), "Fixed ABI was filtered");
        Require(capture.Observe(8, 0x11000, 2) && capture.Observe(8, 0x11001, 3), "DisableRAM was not preserved");
        Require(!capture.Observe(32, 0x200000, 2), "Controller traffic following initialization was captured");
        const auto snapshot = capture.Finish();
        Require(snapshot.records.size() == 2 && snapshot.records[0].bytes == std::vector<unsigned char>({0, 1})
            && snapshot.records[1].bytes == std::vector<unsigned char>({2, 3}), "Selected RAM bytes were not owned");
        const BootRamMapping mapping(51 * RawSectorSize + PayloadOffset, 4 * RawSectorSize);
        Require(!snapshot.DiscWrites(mapping).ByteCount(), "Disabled RAM or mailbox was projected onto disc");
        auto enabled = snapshot; enabled.records[1].enabled = true;
        const auto mapped = mapping.RamWrites(enabled.DiscWrites(mapping));
        Require(mapped.size() == 1 && mapped[0].address == 0x11000
            && mapped[0].data == std::vector<unsigned char>({2, 3}), "Enabled RAM was not mapped into the boot file");
        Require(enabled.Identity() != snapshot.Identity(), "RAM selection conditions are absent from cache identity");
        enabled = snapshot; enabled.scope += "2";
        Require(enabled.Identity() != snapshot.Identity(), "RAM release scope is absent from cache identity");
        enabled = snapshot; enabled.records[0].bytes[0] ^= 1;
        Require(enabled.Identity() != snapshot.Identity(), "RAM contents are absent from cache identity");
        capture.Begin("again", spans);
        Reject([&] { capture.Begin("nested", spans); });
        Reject([&] { capture.Observe(8, 0x11000, 2); });
        Reject([&] { capture.Finish(); });
        OfficialRamCapture empty;
        empty.Begin("empty", {});
        Require(empty.Finish().records.empty(), "Empty patch-table reset retained old RAM records");
        SQReturnGate returns;
        for (const bool populated : {false, true})
        {
            OfficialRamCapture scoped;
            const std::array selected {OfficialRamSpan{0x200000, 1, true}};
            scoped.Begin("tail-called", populated ? std::span(selected) : std::span<const OfficialRamSpan>{});
            if (populated) scoped.Observe(8, 0x200000, 7);
            unsigned publications = 0;
            for (unsigned event = 0; event < 2; ++event)
                if (returns.ShouldDispatch(2, 2)) {
                    const auto completed = scoped.Finish();
                    Require(completed.records.size() == (populated ? 1u : 0u), "Tail capture lost selected records");
                    ++publications;
                }
            Require(publications == 1, "Tail-called initialization must publish exactly once");
            Reject([&] { scoped.Finish(); });
        }
        TestMapping();
        TestImageTransition();
        std::cout << "Official RAM ownership, filtering, ABI and disc mapping passed\n";
        return 0;
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}

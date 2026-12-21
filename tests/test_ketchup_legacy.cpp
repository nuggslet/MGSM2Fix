#include "ketchup_legacy.h"
#include "ketchup_read_proof.h"
#include "ketchup_official_ram.h"
#include "ketchup_source_fixture.h"
#include "ketchup_resource_fixture.h"
#include <xdelta3.h>
#include <iostream>

using namespace Ketchup;
using Bytes = std::vector<unsigned char>;
using Resources::Put;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function, std::string_view message = {})
{
    try { function(); }
    catch (const std::logic_error &error)
    {
        if (!message.empty() && std::string_view(error.what()).find(message) == std::string_view::npos)
            throw std::runtime_error("Expected rejection containing '" + std::string(message) + "', got: " + error.what());
        return;
    }
    throw std::runtime_error("Invalid legacy import accepted");
}

static Bytes Flat(const KetchupSourceTests::Image &image)
{
    Bytes bytes(image.sectors->size() * RawSectorSize);
    for (size_t i = 0; i < image.sectors->size(); ++i)
        std::copy(image.sectors->at(i).begin(), image.sectors->at(i).end(), bytes.begin() + i * RawSectorSize);
    return bytes;
}

static Bytes Xdelta(const Bytes &source, const Bytes &target)
{
    Bytes bytes(target.size() * 2 + 65536);
    usize_t size = 0;
    Require(!xd3_encode_memory(target.data(), target.size(), source.data(), source.size(),
        bytes.data(), &size, bytes.size(), XD3_ADLER32), "Cannot encode legacy xdelta fixture");
    bytes.resize(static_cast<size_t>(size));
    return bytes;
}

static Bytes Stage(const Bytes &model, size_t overlaySize = 31, bool extra = false)
{
    Bytes dar;
    auto pcx = KetchupTests::FourBit();
    Put(pcx, 86, 16, 2);
    const auto append = [&](uint16_t id, uint16_t type, const Bytes &bytes) {
        const auto at = dar.size();
        dar.resize(at + 8);
        Put(dar, at, id, 2); Put(dar, at + 2, type, 2);
        Put(dar, at + 4, static_cast<uint32_t>(bytes.size()));
        dar.insert(dar.end(), bytes.begin(), bytes.end());
    };
    append(0x1234, 'k', model); append(0xE625, 'p', pcx); append(0xCA68, 'r', Bytes(8, 4));
    if (extra) append(0xCA69, 'r', Bytes(8, 7));
    Bytes stage(PayloadSize);
    stage[0] = 1; stage[6] = 'n'; stage[7] = 'd';
    Put(stage, 8, static_cast<uint32_t>(dar.size()));
    stage[14] = 's'; stage[15] = 'b'; Put(stage, 16, static_cast<uint32_t>(overlaySize));
    stage.insert(stage.end(), dar.begin(), dar.end()); stage.resize(PayloadSize + Resources::Padded(dar.size()));
    stage.resize(stage.size() + Resources::Padded(overlaySize));
    Put(stage, 2, static_cast<uint32_t>(stage.size() / PayloadSize), 2);
    return stage;
}

static void Store(KetchupSourceTests::Image &image, uint32_t lba, const Bytes &stage)
{
    for (size_t i = 0; i < stage.size() / PayloadSize; ++i)
        std::copy_n(stage.begin() + i * PayloadSize, PayloadSize, image.Data(lba + static_cast<uint32_t>(i)).begin());
}

struct Fixture
{
    KetchupSourceTests::Image image;
    Bytes stage = Stage(KetchupTests::Kmd()), grown = Stage(KetchupTests::Kmd(100));
    Bytes original, delta, baseline, translation;
    uint64_t font = 0;

    Fixture()
    {
        Store(image, 31, stage); Store(image, 34, stage);
        original = Flat(image);
        KetchupSourceTests::Image target;
        *target.sectors = *image.sectors;
        Store(target, 40, grown);
        Put(target.Data(30), 12, 10);
        delta = Xdelta(original, Flat(target));
        baseline = EncodePpf3({}, image.Block(), std::string(InventoryDescription) + "0");
        const auto dar = std::span(stage).subspan(PayloadSize, Resources::Read(stage, 8));
        const auto entry = Resources::FindDar(dar, {0xCA68, 'r'});
        const auto offset = PayloadSize + entry.header + 8;
        font = uint64_t{31 + offset / PayloadSize} * RawSectorSize + PayloadOffset + offset % PayloadSize;
        SectorBuilder writes;
        writes.AddRaw(font, Bytes{9});
        writes.AddRaw(uint64_t{110} * RawSectorSize + PayloadOffset + 3, Bytes{0x77});
        writes.AddRaw(uint64_t{110} * RawSectorSize + PayloadOffset + 8, Bytes{0});
        translation = EncodePpf3(writes.Finish(), image.Block());
    }

    std::vector<Legacy::Input> Inputs() const
    {
        return {{PatchFormat::Xdelta, delta, "model", {}}, {PatchFormat::Ppf3, translation, "translation", {}}};
    }

    Packages::Prepared Compile(std::vector<Legacy::Input> inputs) const
    {
        const auto key = Legacy::Key(inputs, Sha256Of(original), baseline);
        const auto inferred = Legacy::Infer(inputs, 128, image.Reader(), baseline, key);
        return Packages::Compile(inferred, 128, image.Reader(), baseline, image.Block());
    }
};

static Legacy::Input DummyStage(const Fixture &fixture, const Bytes &stage, uint32_t lba = 60)
{
    SectorBuilder writes;
    for (size_t i = 0; i < stage.size() / PayloadSize; ++i)
        writes.AddRaw(uint64_t{lba + i} * RawSectorSize + PayloadOffset,
            std::span(stage).subspan(i * PayloadSize, PayloadSize));
    Bytes pointer(4); Put(pointer, 0, lba - 30);
    writes.AddRaw(uint64_t{30} * RawSectorSize + PayloadOffset + 24, pointer);
    return {PatchFormat::Ppf3, EncodePpf3(writes.Finish(), fixture.image.Block()), "dummy stage", {}};
}

static void TestMappedOfficialRam()
{
    Fixture fixture;
    using namespace KetchupSourceTests;
    fixture.image.Directory(20, {Record(20, 2048, std::string(1, '\0'), true),
        Record(20, 2048, std::string(1, '\1'), true), Record(21, 2048, "MGS", true),
        Record(60, 40 * 2048, "DUMMY3M.DAT;1", false), Record(110, 2048, "OTHER.BIN;1", false),
        Record(112, 3 * 2048, "BOOT.EXE;1", false)});
    const uint64_t base = 113 * RawSectorSize + PayloadOffset;
    const BootRamMapping mapping(base, 2 * RawSectorSize);
    mapping.RequireFile(112, 3 * PayloadSize, 128);
    const OfficialRamSnapshot ram {"regional", {
        {0x200000, true, {7}}, {0x107FE, true, {1, 2, 3, 4, 5, 6}},
        {0x10020, true, {7, 8}}, {0x10050, false, {9}}}};
    SectorBuilder baseline;
    baseline.AddRaw(base + 0x20, Bytes{0x10, 0x11, 0x12});
    ram.DiscWrites(mapping).ForEachWrite([&](uint64_t offset, auto bytes) { baseline.AddRaw(offset, bytes); });
    mapping.Add(baseline, 0x10801, Bytes{0x55});
    fixture.baseline = EncodePpf3(baseline.Finish(), fixture.image.Block(), std::string(InventoryDescription) + "1");
    SectorBuilder user;
    mapping.Add(user, 0x10800, Bytes{0});
    const Legacy::Input patch {PatchFormat::Ppf3, EncodePpf3(user.Finish(), fixture.image.Block()),
        "boot zero override", {}};
    fixture.original = Flat(fixture.image);
    Image target;
    *target.sectors = *fixture.image.sectors;
    Store(target, 40, fixture.grown); Resources::Put(target.Data(30), 12, 10);
    const Legacy::Input model {PatchFormat::Xdelta, Xdelta(fixture.original, Flat(target)), "model", {}};
    const auto prepared = fixture.Compile({model, patch});
    SectorBuilder final;
    baseline.Finish().ForEachWrite([&](uint64_t offset, auto bytes) { final.AddRaw(offset, bytes); });
    prepared.plan.ForEachWrite([&](uint64_t offset, auto bytes) { final.AddRaw(offset, bytes); });
    const auto writes = mapping.RamWrites(final.Finish());
    const auto value = [&](uint32_t address) {
        for (const auto &write : writes)
            if (address >= write.address && address - write.address < write.data.size())
                return int{write.data[address - write.address]};
        return -1;
    };
    Require(value(0x107FE) == 1 && value(0x107FF) == 2 && value(0x10800) == 0
        && value(0x10801) == 0x55 && value(0x10802) == 5 && value(0x10803) == 6,
        "Semantic composition lost mapped RAM, built-in priority or an explicit user zero");
    Require(value(0x10020) == 7 && value(0x10021) == 8 && value(0x10022) == 0x12
        && value(0x10050) == -1 && value(0x200000) == -1,
        "Official CD/RAM priority, DisableRAM or mailbox isolation changed");
    Require(prepared.stages.size() == 1 && prepared.files.size() == 1,
        "Mapped RAM did not compose alongside an independent structural disc mod");
    const auto reversed = fixture.Compile({patch, model});
    Require(EncodePpf3(prepared.plan, fixture.image.Block())
        == EncodePpf3(reversed.plan, fixture.image.Block()), "Mapped RAM composition depends on independent mod order");
}

static void TestStructuralStages()
{
    Fixture fixture;
    for (const auto &payload : {Stage(KetchupTests::Kmd(), 31, true),
        Stage(KetchupTests::Kmd(), 2050), Stage(KetchupTests::Kmd(), 2050, true)})
    {
        auto inputs = fixture.Inputs();
        inputs.push_back(DummyStage(fixture, payload));
        const auto prepared = fixture.Compile(inputs);
        const auto proof = Packages::Verify(prepared, 128, fixture.image.Reader(), fixture.baseline, fixture.image.Block());
        std::vector<Ppf3> patches {Ppf3(EncodePpf3(prepared.plan, fixture.image.Block()))};
        const auto source = fixture.image.Source(patches);
        Require(source.ReadStage("b") == Legacy::AlignStage(payload), "Structural stage bytes changed during native rebuilding");
        const Resources::StageResources other(source.ReadStage("a"));
        Require(other.Export({0, {0x1234, 'k'}}) == KetchupTests::Kmd(100)
            && other.Export({0, {0xCA68, 'r'}}).front() == 9, "Structural stage lost independent legacy edits");
        Require(proof.ByteCount() && prepared.stages.size() == 2, "Structural stage has no native read proof");
        auto reversed = inputs; std::reverse(reversed.begin(), reversed.end());
        Require(EncodePpf3(fixture.Compile(reversed).plan, fixture.image.Block())
            == EncodePpf3(prepared.plan, fixture.image.Block()), "Structural stage composition depends on input order");
        inputs.push_back(inputs.back());
        Require(EncodePpf3(fixture.Compile(inputs).plan, fixture.image.Block())
            == EncodePpf3(prepared.plan, fixture.image.Block()), "Identical structural stages did not coalesce");
    }
    const auto payload = Stage(KetchupTests::Kmd(), 2050, true);
    auto inputs = fixture.Inputs();
    inputs.push_back(DummyStage(fixture, payload));
    SectorBuilder writes;
    writes.AddRaw(fixture.font + 3 * RawSectorSize, Bytes{8});
    inputs.push_back({PatchFormat::Ppf3, EncodePpf3(writes.Finish(), fixture.image.Block()), "independent resource", {}});
    const auto merged = fixture.Compile(inputs);
    std::vector<Ppf3> mergedPatches {Ppf3(EncodePpf3(merged.plan, fixture.image.Block()))};
    const Resources::StageResources mergedStage(fixture.image.Source(mergedPatches).ReadStage("b"));
    Require(mergedStage.Export({0, {0xCA68, 'r'}}).front() == 8
        && mergedStage.Export({0, {0xCA69, 'r'}}) == Bytes(8, 7), "Structural stage lost a disjoint resource edit");
    std::reverse(inputs.begin(), inputs.end());
    Require(EncodePpf3(fixture.Compile(inputs).plan, fixture.image.Block())
        == EncodePpf3(merged.plan, fixture.image.Block()), "Structural/resource merge depends on input order");
    const Resources::StageResources original(fixture.stage);
    const auto offset = original.Tags().at(1).offset;
    SectorBuilder conflict;
    conflict.AddRaw(uint64_t{34 + offset / PayloadSize} * RawSectorSize + PayloadOffset + offset % PayloadSize, Bytes{1});
    inputs.push_back({PatchFormat::Ppf3, EncodePpf3(conflict.Finish(), fixture.image.Block()), "overlay conflict", {}});
    Reject([&] { fixture.Compile(inputs); }, "structural resource");
    std::reverse(inputs.begin(), inputs.end());
    Reject([&] { fixture.Compile(inputs); }, "structural resource");
    inputs = fixture.Inputs();
    inputs.push_back(DummyStage(fixture, payload));
    inputs.push_back(DummyStage(fixture, Stage(KetchupTests::Kmd(), 2051, true)));
    Reject([&] { fixture.Compile(inputs); }, "whole-stage");
    fixture.baseline = EncodePpf3(writes.Finish(), fixture.image.Block());
    inputs.pop_back();
    const auto carried = fixture.Compile(inputs);
    std::vector<Ppf3> carriedPatches {Ppf3(fixture.baseline), Ppf3(EncodePpf3(carried.plan, fixture.image.Block()))};
    const Resources::StageResources carriedStage(fixture.image.Source(carriedPatches).ReadStage("b"));
    Require(carriedStage.Export({0, {0xCA68, 'r'}}).front() == 8,
        "Structural edit did not carry the selected lower-priority resource patch");
    SectorBuilder unowned;
    unowned.AddRaw(uint64_t{34} * RawSectorSize + PayloadOffset + 4, Bytes{1});
    fixture.baseline = EncodePpf3(unowned.Finish(), fixture.image.Block());
    Reject([&] { fixture.Compile(inputs); }, "unowned stage data");
}

static void TestDummyBounds()
{
    Fixture fixture;
    const auto payload = Stage(KetchupTests::Kmd(), 2050, true);
    const auto compile = [&](Legacy::Input patch) {
        auto inputs = fixture.Inputs(); inputs.push_back(std::move(patch)); return fixture.Compile(inputs);
    };
    Reject([&] { compile(DummyStage(fixture, payload, 59)); }, "known containers");
    Reject([&] { compile(DummyStage(fixture, payload, 98)); }, "allocation");
    Reject([&] { compile(DummyStage(fixture, payload, 110)); }, "known containers");
    auto patch = DummyStage(fixture, payload);
    Ppf3 parsed(patch.bytes);
    SectorBuilder writes;
    parsed.ForEach([&](uint64_t at, auto bytes) { writes.AddRaw(at, bytes); return true; });
    writes.AddRaw(uint64_t{30} * RawSectorSize + PayloadOffset + 24, Bytes(4));
    auto table = patch; table.bytes = EncodePpf3(writes.Finish(), fixture.image.Block());
    Reject([&] { compile(table); }, "table");
    auto pointer = Bytes(4); Put(pointer, 0, 30);
    writes.AddRaw(uint64_t{30} * RawSectorSize + PayloadOffset + 24, pointer);
    writes.AddRaw(uint64_t{30} * RawSectorSize + PayloadOffset + 12, pointer);
    auto overlap = patch; overlap.bytes = EncodePpf3(writes.Finish(), fixture.image.Block());
    Reject([&] { compile(overlap); }, "Overlapping");
    SectorBuilder garbage;
    parsed.ForEach([&](uint64_t at, auto bytes) { garbage.AddRaw(at, bytes); return true; });
    garbage.AddRaw(uint64_t{99} * RawSectorSize + PayloadOffset, Bytes{1});
    patch.bytes = EncodePpf3(garbage.Finish(), fixture.image.Block());
    Reject([&] { compile(patch); }, "reserved DUMMY3M");
    auto bad = payload; bad[1] = 1;
    Reject([&] { compile(DummyStage(fixture, bad)); }, "header");
}

static void TestOrderedGroups()
{
    Fixture fixture;
    auto inputs = fixture.Inputs();
    const auto payload = Stage(KetchupTests::Kmd(), 2050, true);
    SectorBuilder old;
    old.AddRaw(fixture.font + 3 * RawSectorSize, Bytes{7});
    inputs.push_back({PatchFormat::Ppf3, EncodePpf3(old.Finish(), fixture.image.Block()), "earlier step", {}, "english"});
    auto moved = DummyStage(fixture, payload); moved.group = "english";
    inputs.push_back(moved);
    SectorBuilder tail;
    tail.AddRaw(fixture.font + (60 - 31) * RawSectorSize, Bytes{8});
    inputs.push_back({PatchFormat::Ppf3, EncodePpf3(tail.Finish(), fixture.image.Block()), "later step", {}, "english"});
    const auto prepared = fixture.Compile(inputs);
    std::vector<Ppf3> patches {Ppf3(EncodePpf3(prepared.plan, fixture.image.Block()))};
    const Resources::StageResources stage(fixture.image.Source(patches).ReadStage("b"));
    Require(stage.Export({0, {0xCA68, 'r'}}).front() == 8, "Ordered mod lost its final active resource");
    auto interleaved = inputs;
    std::rotate(interleaved.begin(), interleaved.begin() + 1, interleaved.end());
    Require(Legacy::Key(inputs, Sha256Of(fixture.original), fixture.baseline)
        == Legacy::Key(interleaved, Sha256Of(fixture.original), fixture.baseline),
        "Independent input placement changed ordered-group identity");
    Require(EncodePpf3(fixture.Compile(interleaved).plan, fixture.image.Block())
        == EncodePpf3(prepared.plan, fixture.image.Block()), "Independent inputs changed the ordered mod result");
    std::swap(interleaved[2], interleaved[3]);
    Require(Legacy::Key(inputs, Sha256Of(fixture.original), fixture.baseline)
        != Legacy::Key(interleaved, Sha256Of(fixture.original), fixture.baseline),
        "Ordered-group member order is missing from the cache key");
    std::vector<Ppf3> reversed {Ppf3(EncodePpf3(fixture.Compile(interleaved).plan, fixture.image.Block()))};
    const Resources::StageResources reversedStage(fixture.image.Source(reversed).ReadStage("b"));
    Require(reversedStage.Export({0, {0xCA68, 'r'}}).front() == 4, "Ordered mod ignored member ordering");
    auto overridden = inputs;
    overridden.back().overrides.emplace(fixture.font + (60 - 31) * RawSectorSize, uint8_t{6});
    Require(Legacy::Key(inputs, Sha256Of(fixture.original), fixture.baseline)
        != Legacy::Key(overridden, Sha256Of(fixture.original), fixture.baseline), "Grouped overrides are missing from cache identity");
    std::vector<Ppf3> overrides {Ppf3(EncodePpf3(fixture.Compile(overridden).plan, fixture.image.Block()))};
    const Resources::StageResources overrideStage(fixture.image.Source(overrides).ReadStage("b"));
    Require(overrideStage.Export({0, {0xCA68, 'r'}}).front() == 6, "Grouped byte override was lost");
    auto unowned = inputs;
    SectorBuilder stray;
    stray.AddRaw(uint64_t{37} * RawSectorSize + PayloadOffset, Bytes{1});
    unowned.push_back({PatchFormat::Ppf3, EncodePpf3(stray.Finish(), fixture.image.Block()), "unowned", {}, "english"});
    Reject([&] { fixture.Compile(unowned); }, "unowned");
    auto conflict = DummyStage(fixture, payload);
    inputs.push_back(conflict);
    Reject([&] { fixture.Compile(inputs); }, "whole-stage");
    auto invalid = fixture.Inputs(); invalid.front().group = "english";
    Reject([&] { fixture.Compile(invalid); }, "groups");
    invalid = fixture.Inputs(); invalid.back().group = "invalid:group";
    Reject([&] { fixture.Compile(invalid); }, "groups");
}

static void TestComposition()
{
    Fixture fixture;
    const auto inputs = fixture.Inputs(), originalInputs = inputs;
    const auto key = Legacy::Key(inputs, Sha256Of(fixture.original), fixture.baseline);
    auto inferredInputs = inputs;
    const auto inferred = Legacy::Infer(inferredInputs, 128, fixture.image.Reader(), fixture.baseline, key);
    Require(inferred.packages.front().resources.size() == 2 && inferred.packages.front().files.size() == 1,
        "Legacy logical inference lost or added edits");
    const auto prepared = fixture.Compile(inputs);
    const auto proofPlan = Packages::Verify(prepared, 128, fixture.image.Reader(), fixture.baseline, fixture.image.Block());
    std::vector<Ppf3> patches {Ppf3(EncodePpf3(prepared.plan, fixture.image.Block()))};
    const auto result = fixture.image.Source(patches);
    const Resources::StageResources actual(result.ReadStage("a"));
    Require(actual.Export({0, {0x1234, 'k'}}) == KetchupTests::Kmd(100),
        "Moved/grown whole-disc resource did not survive import");
    Require(actual.Export({0, {0xCA68, 'r'}}).front() == 9, "Source-relative translation missed relocated resource");
    auto file = fixture.image.Reader()(110);
    prepared.plan.Apply(110, file);
    Require(file[PayloadOffset + 3] == 0x77, "Named-file legacy change was lost");
    bool explicitEqual = false, paddedGap = false;
    prepared.plan.ForEachWrite([&](uint64_t offset, auto bytes) {
        const auto base = uint64_t{110} * RawSectorSize + PayloadOffset;
        const auto equal = base + 8;
        if (offset <= equal && equal - offset < bytes.size()) explicitEqual = bytes[static_cast<size_t>(equal - offset)] == 0;
        paddedGap = paddedGap || (offset < base + 8 && offset + bytes.size() > base + 4);
    });
    Require(explicitEqual, "Source-equal PPF executable write intent was lost");
    Require(!paddedGap, "Inferred file patch published unwritten gap bytes");
    auto reversed = inputs;
    std::reverse(reversed.begin(), reversed.end());
    Require(Legacy::Key(reversed, Sha256Of(fixture.original), fixture.baseline) == key,
        "Independent legacy selection order changed cache identity");
    Require(Packages::EncodeCache(fixture.Compile(reversed), key) == Packages::EncodeCache(prepared, key),
        "Legacy composition depends on raw patch ordering");
    Require(inputs[0].bytes == originalInputs[0].bytes && inputs[1].bytes == originalInputs[1].bytes
        && Flat(fixture.image) == fixture.original, "Legacy import mutated original inputs");
    SectorBuilder published;
    Require(prepared.plan.ForEachNativeBlock([&](uint64_t offset, auto bytes) {
        published.AddNativeBlock(offset, bytes); return true;
    }), "Native publication failed");
    Require(EncodePpf3(published.Finish(), fixture.image.Block()) == EncodePpf3(prepared.plan, fixture.image.Block()),
        "Native publication changed raw byte addressing");
    SectorReadProof proof;
    Require(proof.Include(proofPlan) != 0, "Legacy sparse runtime proof did not arm");
    const auto publishedPlan = published.Finish();
    for (uint32_t lba = 0; lba < 128; ++lba)
    {
        auto bytes = fixture.image.Reader()(lba); publishedPlan.Apply(lba, bytes);
        Require(proof.Observe(lba, bytes) != ReadProofEvent::Mismatch, "Legacy runtime proof mismatch");
    }
    Require(proof.MatchedCount() == proof.ExpectedCount(), "Legacy native returned-byte proof failed");
    auto identical = inputs; identical.push_back(inputs[1]);
    Require(Packages::EncodeCache(fixture.Compile(identical), key) == Packages::EncodeCache(prepared, key),
        "Identical logical changes did not coalesce");
    auto overrides = inputs;
    overrides[1].overrides.emplace(uint64_t{110} * RawSectorSize + PayloadOffset + 3, static_cast<unsigned char>(0x88));
    auto changed = fixture.image.Reader()(110);
    fixture.Compile(overrides).plan.Apply(110, changed);
    Require(changed[PayloadOffset + 3] == 0x88
        && Legacy::Key(overrides, Sha256Of(fixture.original), fixture.baseline) != key,
        "Configured PPF byte override was not preserved in output/key");
}

static void TestRejections()
{
    Fixture fixture;
    auto inputs = fixture.Inputs();
    SectorBuilder different;
    different.AddRaw(uint64_t{110} * RawSectorSize + PayloadOffset + 3, Bytes{0x66});
    inputs.push_back({PatchFormat::Ppf3, EncodePpf3(different.Finish(), fixture.image.Block()), "conflict", {}});
    Reject([&] { fixture.Compile(inputs); }, "/OTHER.BIN;1");
    inputs = fixture.Inputs();
    SectorBuilder model;
    model.AddRaw(uint64_t{32} * RawSectorSize + PayloadOffset + 8 + 120, Bytes{1});
    inputs.push_back({PatchFormat::Ppf3, EncodePpf3(model.Finish(), fixture.image.Block()), "model conflict", {}});
    Reject([&] { fixture.Compile(inputs); }, "a/0:1234.k");
    inputs = fixture.Inputs();
    SectorBuilder metadata;
    metadata.AddRaw(uint64_t{16} * RawSectorSize + PayloadOffset + 40, Bytes{1});
    inputs[1].bytes = EncodePpf3(metadata.Finish(), fixture.image.Block());
    Reject([&] { fixture.Compile(inputs); }, "metadata");
    inputs = fixture.Inputs();
    auto wrongBlock = fixture.image.Block(); wrongBlock.front() ^= 1;
    inputs[1].bytes = EncodePpf3({}, wrongBlock);
    Reject([&] { fixture.Compile(inputs); }, "block check");
    inputs = fixture.Inputs();
    auto target = fixture.original;
    target[uint64_t{115} * RawSectorSize + PayloadOffset] = 1;
    inputs[0].bytes = Xdelta(fixture.original, target);
    Reject([&] { fixture.Compile(inputs); }, "unowned");
    inputs = fixture.Inputs();
    target = fixture.original;
    target[uint64_t{31} * RawSectorSize + PayloadOffset + 4] = 1;
    inputs[0].bytes = Xdelta(fixture.original, target);
    Reject([&] { fixture.Compile(inputs); }, "header");
    target = fixture.original;
    target[uint64_t{30} * RawSectorSize + PayloadOffset + 100] = 1;
    inputs[0].bytes = Xdelta(fixture.original, target);
    Reject([&] { fixture.Compile(inputs); }, "padding");
    inputs = fixture.Inputs();
    inputs[0].overrides.emplace(uint64_t{1}, static_cast<unsigned char>(2));
    Reject([&] { fixture.Compile(inputs); }, "overrides");
    inputs = fixture.Inputs();
    inputs[1].format = PatchFormat::Ips32;
    Reject([&] { fixture.Compile(inputs); }, "only");
    inputs = fixture.Inputs();
    inputs.push_back(inputs.front());
    Reject([&] { fixture.Compile(inputs); }, "at most one");
    inputs = fixture.Inputs();
    inputs.erase(inputs.begin());
    const auto ppfOnly = fixture.Compile(inputs);
    Require(ppfOnly.stages.size() == 1 && ppfOnly.files.size() == 1,
        "PPF-only official composition requires an unnecessary whole-disc xdelta");
}

static void TestOfficialPriority()
{
    Fixture fixture;
    SectorBuilder writes;
    writes.AddRaw(fixture.font, Bytes{7});
    writes.AddRaw(fixture.font + 3 * RawSectorSize, Bytes{6});
    fixture.baseline = EncodePpf3(writes.Finish(), fixture.image.Block());
    const auto prepared = fixture.Compile(fixture.Inputs());
    std::vector<Ppf3> patches {Ppf3(fixture.baseline), Ppf3(EncodePpf3(prepared.plan, fixture.image.Block()))};
    const auto source = fixture.image.Source(patches);
    const Resources::StageResources a(source.ReadStage("a")), b(source.ReadStage("b"));
    Require(a.Export({0, {0xCA68, 'r'}}).front() == 9 && b.Export({0, {0xCA68, 'r'}}).front() == 6,
        "User resource priority discarded an unrelated selected official resource");
    Require(a.Export({0, {0x1234, 'k'}}) == KetchupTests::Kmd(100),
        "Official baseline prevented the user model from growing");
    const auto inputs = fixture.Inputs();
    Require(Legacy::Key(inputs, Sha256Of(fixture.original), fixture.baseline, {}, std::string(64, 'a'))
        != Legacy::Key(inputs, Sha256Of(fixture.original), fixture.baseline, {}, std::string(64, 'b')),
        "Official input provenance is absent from the legacy cache identity");
}

static void TestDeclaredGroups()
{
    Fixture fixture;
    const auto directory = std::filesystem::temp_directory_path()
        / ("mgsm2fix-declared-groups-" + std::to_string(GetCurrentProcessId()));
    Require(!std::filesystem::exists(directory), "Declared-group test directory already exists");
    std::filesystem::create_directory(directory);
    struct Cleanup
    {
        std::filesystem::path path;
        ~Cleanup()
        {
            for (const auto &entry : std::filesystem::directory_iterator(path)) std::filesystem::remove(entry.path());
            std::filesystem::remove(path);
        }
    } cleanup {directory};
    for (const auto *name : {"a.ppf", "z.ppf"})
    {
        std::ofstream file(directory / name, std::ios::binary);
        file.write(reinterpret_cast<const char *>(fixture.translation.data()), fixture.translation.size());
    }
    nlohmann::json manifest = {{"schema", 1}, {"ordered_groups", nlohmann::json::array({
        {{"id", "arbitrary-mod"}, {"patches", nlohmann::json::array({
            {{"file", "a.ppf"}, {"sha256", Sha256Of(fixture.translation)}},
            {{"file", "z.ppf"}, {"sha256", Sha256Of(fixture.translation)}}})}}})}};
    const auto save = [&] { std::ofstream file(directory / L"ketchup-legacy.json"); file << manifest; };
    save();
    const std::vector<Legacy::Selection> selected {
        {PatchFormat::Ppf3, directory / L"z.ppf", {}, {}}, {PatchFormat::Ppf3, directory / L"a.ppf", {}, {}}};
    const auto inputs = Legacy::LoadSelections(selected);
    Require(inputs[0].label == "a.ppf" && inputs[1].label == "z.ppf"
        && inputs[0].group == "arbitrary-mod" && inputs[1].group == "arbitrary-mod",
        "Declared group order still depends on a recognized game or filename");
    auto &member = manifest["ordered_groups"][0]["patches"][0];
    member["sha256"] = std::string(64, 'a'); save();
    Reject([&] { Legacy::LoadSelections(selected); }, "mismatch");
    member["sha256"] = Sha256Of(fixture.translation);
    member["file"] = "../a.ppf"; save();
    Reject([&] { Legacy::LoadSelections(selected); }, "filename");
}

static void TestAlignment()
{
    const auto original = KetchupTests::Kmd();
    Bytes packed(original.begin(), original.begin() + 120);
    packed.resize(122);
    packed.insert(packed.end(), original.begin() + 120, original.end());
    for (const auto field : {88u, 92u, 100u, 104u, 108u, 112u})
        Put(packed, field, Resources::Read(packed, field) + 2);
    auto expected = original; expected.resize(packed.size());
    Require(Legacy::AlignModel(packed) == expected, "KMD word-table normalization changed table bytes");
    auto invalid = packed; invalid[120] = 1;
    Reject([&] { Legacy::AlignModel(invalid); }, "gaps");
    invalid = packed; Put(invalid, 108, Resources::Read(invalid, 88) + 2);
    Reject([&] { Legacy::AlignModel(invalid); }, "overlapping");
    const auto stage = Stage(packed);
    const auto aligned = Legacy::AlignStage(stage);
    const Resources::StageResources result(aligned);
    expected.resize((expected.size() + 3) / 4 * 4);
    Require(result.Export({0, {0x1234, 'k'}}) == expected,
        "Packed DAR/KMD import lost model bytes or alignment");
    Require(Legacy::AlignStage(aligned) == aligned, "Legacy alignment is not idempotent");
    auto padded = stage;
    padded.resize(stage.size() + PayloadSize);
    Put(padded, 2, static_cast<uint32_t>(padded.size() / PayloadSize), 2);
    Require(Legacy::AlignStage(padded) == aligned, "Verified empty stage tail was not canonicalized");
    Reject([&] { Resources::ParseStage(padded); }, "does not close");
    Reject([&] { Resources::ParseStageHeader(std::span(padded).first(PayloadSize), padded.size(), true); },
        "does not close");
    padded.back() = 1;
    Reject([&] { Legacy::AlignStage(padded); }, "does not close");
    auto tiny = stage;
    Put(tiny, PayloadSize + 4, UINT32_MAX);
    Reject([&] { Legacy::AlignStage(tiny); }, "DAR");
}

static void TestCache(bool structural = false)
{
    Fixture fixture;
    const auto directory = std::filesystem::temp_directory_path()
        / ("mgsm2fix-legacy-test-" + std::to_string(GetCurrentProcessId()));
    Require(!std::filesystem::exists(directory), "Legacy test directory already exists");
    struct Cleanup
    {
        std::filesystem::path path;
        ~Cleanup()
        {
            if (!std::filesystem::exists(path)) return;
            for (const auto &file : std::filesystem::directory_iterator(path)) std::filesystem::remove(file.path());
            std::filesystem::remove(path);
        }
    } cleanup {directory};
    const auto build = [&](const auto &inputs) {
        return Legacy::BuildOrLoad(inputs, 128, fixture.image.Reader(), Sha256Of(fixture.original),
            fixture.baseline, fixture.image.Block(), directory, [](DWORD error) { std::cerr << error << '\n'; });
    };
    auto inputs = fixture.Inputs();
    if (structural) inputs.push_back(DummyStage(fixture, Stage(KetchupTests::Kmd(), 2050, true)));
    const auto cold = build(inputs), warm = build(inputs);
    const auto key = Legacy::Key(inputs, Sha256Of(fixture.original), fixture.baseline);
    Require(!cold.hit && warm.hit && Packages::EncodeCache(cold.prepared, key) == Packages::EncodeCache(warm.prepared, key),
        "Legacy native plan did not persist or round-trip");
    const auto path = directory / (key + ".ktlegacy");
    auto corrupt = Packages::ReadBytes(path); corrupt.back() ^= 1;
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char *>(corrupt.data()), static_cast<std::streamsize>(corrupt.size()));
    output.close();
    Reject([&] { build(inputs); }, "checksum");
    Require(Legacy::Key(inputs, std::string(64, 'a'), fixture.baseline) != key, "Source identity missing from cache key");
    auto baseline = fixture.baseline; baseline[6] ^= 1;
    Require(Legacy::Key(inputs, Sha256Of(fixture.original), baseline) != key, "Native baseline missing from cache key");
}

static void TestPackingMetadata()
{
    Fixture fixture;
    KetchupSourceTests::Image target;
    *target.sectors = *fixture.image.sectors;
    const auto compile = [&] {
        return fixture.Compile({{PatchFormat::Xdelta, Xdelta(fixture.original, Flat(target)), "packing", {}}});
    };
    Put(target.Data(30), 0, 24);
    constexpr std::string_view order = "order";
    std::copy(order.begin(), order.end(), target.Data(30).begin() + 28);
    Put(target.Data(30), 36, 15);
    target.Data(45)[0] = 'a'; target.Data(45)[8] = '\r'; target.Data(45)[9] = '\n';
    target.Data(45)[10] = 'b'; target.Data(45)[18] = '\r'; target.Data(45)[19] = '\n';
    Require(!compile().plan.ByteCount(), "Build-order metadata was treated as a runtime resource");
    Put(target.Data(30), 0, 36);
    std::copy(order.begin(), order.end(), target.Data(30).begin() + 40);
    Put(target.Data(30), 48, 16);
    std::copy(target.Data(45).begin(), target.Data(45).end(), target.Data(46).begin());
    Require(!compile().plan.ByteCount(), "Identical duplicate build-order metadata rejected");
    for (const auto sector : {45u, 46u})
        for (const auto at : {20u, 30u})
        {
            std::copy(order.begin(), order.end(), target.Data(sector).begin() + at);
            target.Data(sector)[at + 8] = '\r'; target.Data(sector)[at + 9] = '\n';
        }
    Require(!compile().plan.ByteCount(), "Build-list self references were treated as runtime stages");
    target.Data(46)[10] = 'c';
    Reject(compile, "build-order");
    target.Data(46)[10] = 'b'; target.Data(45)[10] = target.Data(46)[10] = 'c';
    Reject(compile, "build-order");

    for (uint32_t i = 30; i < 50; ++i)
        fixture.image.sectors->at(i)[18] = fixture.image.sectors->at(i)[22] = 8;
    fixture.image.sectors->at(49)[18] = fixture.image.sectors->at(49)[22] = 0x89;
    fixture.original = Flat(fixture.image);
    *target.sectors = *fixture.image.sectors;
    KetchupSourceTests::Both(target.Data(21), 68 + 10, 22 * PayloadSize);
    for (uint32_t i = 49; i < 52; ++i) target.sectors->at(i)[18] = target.sectors->at(i)[22] = 8;
    target.sectors->at(51)[18] = target.sectors->at(51)[22] = 0x89;
    const std::array<unsigned char, 7> date {124, 1, 2, 3, 4, 5, 0};
    std::copy(date.begin(), date.end(), target.Data(21).begin() + 68 + 18);
    Require(!compile().plan.ByteCount(), "Physical ISO recording dates/container EOF were not normalized");
    target.sectors->at(50)[18] = target.sectors->at(50)[22] = 0x89;
    Reject(compile, "subheader");
}

static Packages::Json MixedManifest(const Fixture &fixture)
{
    return {{"version", 1}, {"id", "mixed-test"}, {"mod_version", "1"}, {"enabled", true},
        {"target", {{"backend", "psx-disc"}, {"game", "mgs1-psx-integral-disc1"},
            {"source_sha256", Sha256Of(fixture.original)}, {"baseline_sha256", Sha256Of(fixture.baseline)}}},
        {"requires", Packages::Json::array()}, {"patches", Packages::Json::array()},
        {"resources", Packages::Json::array()}};
}

static Packages::Inputs LoadMixed(const Fixture &fixture, const Packages::Json &manifest,
    const std::map<std::string, Bytes> &assets, const Bytes &baseline, bool verifiedRebase = false)
{
    const auto text = manifest.dump();
    const auto package = Packages::Parse(Bytes(text.begin(), text.end()),
        std::filesystem::absolute(L"mixed-package-fixture\\ketchup.json"));
    return Packages::Load({package}, {"psx-disc", "mgs1-psx-integral-disc1", Sha256Of(fixture.original), Sha256Of(baseline)},
        [&](const auto &path) { return assets.at(path.filename().string()); },
        verifiedRebase ? std::span<const std::string>(UnpatchedInventoryHashes(fixture.image.Block()))
            : std::span<const std::string>{});
}

static Packages::Json MixedResource(const Fixture &fixture, const std::string &selector, const std::string &file)
{
    const Resources::StageResources stage(fixture.stage);
    return {{"stage", "a"}, {"entry", selector},
        {"expect_sha256", Sha256Of(stage.Export(Authoring::ParseSelector(selector)))},
        {"file", file}, {"format", selector.back() == 'k' ? "kmd" : "raw"}};
}

static void TestVerifiedPackageRebase()
{
    Fixture fixture;
    auto manifest = MixedManifest(fixture);
    manifest["resources"].push_back(MixedResource(fixture, "0:ca68.r", "font"));
    Bytes font(8, 4); font[0] = 9;
    Bytes file(PayloadSize), target = file; target[3] = 0x77;
    const auto patch = Xdelta(file, target);
    manifest["files"].push_back({{"path", "/OTHER.BIN;1"}, {"expect_sha256", Sha256Of(file)},
        {"target_sha256", Sha256Of(target)}, {"patch", {{"file", "file"}, {"format", "xdelta"},
            {"sha256", Sha256Of(patch)}}}});
    SectorBuilder official;
    official.AddRaw(fixture.font, Bytes{7});
    official.AddRaw(fixture.font + 3 * RawSectorSize, Bytes{6});
    official.AddRaw(uint64_t{110} * RawSectorSize + PayloadOffset + 3, Bytes{0x55, 0x44});
    const auto baseline = EncodePpf3(official.Finish(), fixture.image.Block(), std::string(InventoryDescription) + "0");
    const std::map<std::string, Bytes> assets {{"font", font}, {"file", patch}};
    Reject([&] { LoadMixed(fixture, manifest, assets, baseline); }, "was made for different game settings or patches");
    const auto packages = LoadMixed(fixture, manifest, assets, baseline, true);
    const auto key = Legacy::Key({}, Sha256Of(fixture.original), baseline, packages.key);
    const auto inferred = Legacy::Infer({}, 128, fixture.image.Reader(), baseline, key, packages);
    const auto prepared = Packages::Compile(inferred, 128, fixture.image.Reader(), baseline, fixture.image.Block());
    Packages::Verify(prepared, 128, fixture.image.Reader(), baseline, fixture.image.Block());
    std::vector<Ppf3> selected {Ppf3(baseline), Ppf3(EncodePpf3(prepared.plan, fixture.image.Block()))};
    const auto source = fixture.image.Source(selected);
    const Resources::StageResources a(source.ReadStage("a")), b(source.ReadStage("b"));
    Require(a.Export({0, {0xCA68, 'r'}}).front() == 9 && b.Export({0, {0xCA68, 'r'}}).front() == 6,
        "Verified raw-baseline package lost resource priority or unrelated official bytes");
    Bytes output(PayloadSize); source.ReadFile(source.File("/OTHER.BIN;1"), 0, output);
    Require(output[3] == 0x77 && output[4] == 0x44, "Rebased file patch discarded a disjoint official write");
    auto forged = packages; forged.packages.front().baselineSha256 = std::string(64, 'a');
    Reject([&] { Legacy::Infer({}, 128, fixture.image.Reader(), baseline, key, forged); }, "Unverified");
    const auto unpatched = UnpatchedInventoryHashes(fixture.image.Block());
    Require(!Legacy::UsesPpfBaseline(fixture.Inputs(), packages.packages, Sha256Of(baseline), unpatched),
        "A verified unpatched baseline was treated as a positional PPF dependency");
}

static void TestMixedComposition()
{
    Fixture fixture;
    const auto all = fixture.Inputs();
    const auto model = KetchupTests::Kmd(100);
    Bytes font(8, 4); font[0] = 9;
    auto manifest = MixedManifest(fixture);
    manifest["resources"].push_back(MixedResource(fixture, "0:1234.k", "model"));
    const auto models = LoadMixed(fixture, manifest, {{"model", model}}, fixture.baseline);
    const auto compile = [&](std::vector<Legacy::Input> legacy, const Packages::Inputs &packages) {
        const auto key = Legacy::Key(legacy, Sha256Of(fixture.original), fixture.baseline, packages.key);
        const auto inferred = Legacy::Infer(legacy, 128, fixture.image.Reader(), fixture.baseline, key, packages);
        auto prepared = Packages::Compile(inferred, 128, fixture.image.Reader(), fixture.baseline, fixture.image.Block());
        Packages::Verify(prepared, 128, fixture.image.Reader(), fixture.baseline, fixture.image.Block());
        return prepared;
    };
    const auto expected = fixture.Compile(all);
    const auto equal = [&](const auto &prepared) {
        Require(Packages::EncodeCache(prepared, std::string(64, 'a'))
            == Packages::EncodeCache(expected, std::string(64, 'a')), "Mixed mode differs from independent legacy composition");
    };
    equal(compile({all[1]}, models));
    Require(!Legacy::UsesPpfBaseline({&all[1], 1}, models.packages, Sha256Of(fixture.baseline)),
        "A source-baseline package was misclassified as a positional PPF dependency");
    auto fontsManifest = MixedManifest(fixture);
    fontsManifest["resources"].push_back(MixedResource(fixture, "0:ca68.r", "font"));
    Bytes file(PayloadSize), changed = file; changed[3] = 0x77;
    auto filePatch = Xdelta(file, changed);
    fontsManifest["files"].push_back({{"path", "/OTHER.BIN;1"}, {"expect_sha256", Sha256Of(file)},
        {"target_sha256", Sha256Of(changed)}, {"patch", {{"file", "file"}, {"format", "xdelta"},
            {"sha256", Sha256Of(filePatch)}}}, {"write_ranges", {{{"offset", 8}, {"size", 1}}}}});
    const auto fonts = LoadMixed(fixture, fontsManifest, {{"font", font}, {"file", filePatch}}, fixture.baseline);
    equal(compile({all[0]}, fonts));
    equal(compile(all, fonts));

    auto disjointManifest = fontsManifest;
    changed[3] = 0; changed[4] = 0x66;
    filePatch = Xdelta(file, changed);
    disjointManifest["files"][0]["target_sha256"] = Sha256Of(changed);
    disjointManifest["files"][0]["patch"]["sha256"] = Sha256Of(filePatch);
    const auto disjoint = LoadMixed(fixture, disjointManifest, {{"font", font}, {"file", filePatch}}, fixture.baseline);
    const auto merged = compile(all, disjoint);
    auto raw = fixture.image.Reader()(110); merged.plan.Apply(110, raw);
    Require(raw[PayloadOffset + 3] == 0x77 && raw[PayloadOffset + 4] == 0x66,
        "Disjoint file edits did not merge against the immutable baseline");

    auto equalClaimManifest = fontsManifest;
    filePatch = Xdelta(file, file);
    equalClaimManifest["files"][0]["target_sha256"] = Sha256Of(file);
    equalClaimManifest["files"][0]["patch"]["sha256"] = Sha256Of(filePatch);
    equalClaimManifest["files"][0]["write_ranges"][0]["offset"] = 3;
    const auto equalClaim = LoadMixed(fixture, equalClaimManifest, {{"font", font}, {"file", filePatch}}, fixture.baseline);
    Reject([&] { compile(all, equalClaim); }, "/OTHER.BIN;1");

    const Resources::StageResources sourceStage(fixture.stage);
    const auto pcx = sourceStage.Export({0, {0xE625, 'p'}});
    auto recolored = pcx; recolored[16] ^= 1;
    PngCodec codec;
    const auto png = codec.Export(recolored);
    auto pngManifest = MixedManifest(fixture);
    pngManifest["resources"].push_back({{"stage", "a"}, {"entry", "0:e625.p"}, {"expect_sha256", Sha256Of(pcx)},
        {"file", "png"}, {"format", "png"}});
    const auto pngInputs = LoadMixed(fixture, pngManifest, {{"png", png}}, fixture.baseline);
    const auto pngPrepared = compile({all[1]}, pngInputs);
    std::vector<Ppf3> pngPatches {Ppf3(EncodePpf3(pngPrepared.plan, fixture.image.Block()))};
    const Resources::StageResources pngStage(fixture.image.Source(pngPatches).ReadStage("a"));
    Require(pngStage.Export({0, {0xE625, 'p'}}) == codec.Import(pcx, png), "Mixed PNG conversion changed native PCX bytes");

    auto conflictManifest = manifest;
    const auto conflict = LoadMixed(fixture, conflictManifest, {{"model", KetchupTests::Kmd(101)}}, fixture.baseline);
    Reject([&] { compile(all, conflict); }, "a/0:1234.k");
    changed[3] = 0x88;
    filePatch = Xdelta(file, changed);
    disjointManifest["files"][0]["target_sha256"] = Sha256Of(changed);
    disjointManifest["files"][0]["patch"]["sha256"] = Sha256Of(filePatch);
    const auto fileConflict = LoadMixed(fixture, disjointManifest, {{"font", font}, {"file", filePatch}}, fixture.baseline);
    Reject([&] { compile(all, fileConflict); }, "/OTHER.BIN;1");
    disjointManifest["files"][0]["target_sha256"] = std::string(64, 'a');
    const auto badTarget = LoadMixed(fixture, disjointManifest, {{"font", font}, {"file", filePatch}}, fixture.baseline);
    Reject([&] { compile(all, badTarget); }, "target SHA-256");
    conflictManifest["resources"][0]["expect_sha256"] = std::string(64, 'a');
    const auto badSource = LoadMixed(fixture, conflictManifest, {{"model", model}}, fixture.baseline);
    Reject([&] { compile(all, badSource); }, "SHA-256");
    auto positional = models; positional.packages[0].patches.push_back({PatchFormat::Ppf3, {}, {}});
    Reject([&] { compile(all, positional); }, "without positional patches");

    const auto rawSource = Legacy::RawSource(128, fixture.image.Reader());
    const auto ppf = Legacy::PpfWrites(all[1], rawSource);
    const auto patchedBaseline = EncodePpf3(ppf, fixture.image.Block());
    manifest["target"]["baseline_sha256"] = Sha256Of(patchedBaseline);
    Reject([&] { LoadMixed(fixture, manifest, {{"model", model}}, fixture.baseline); }, "was made for different game settings or patches");
    const auto dependent = LoadMixed(fixture, manifest, {{"model", model}}, patchedBaseline);
    Require(Legacy::UsesPpfBaseline({&all[1], 1}, dependent.packages, Sha256Of(fixture.baseline)),
        "An intentional PPF-baseline package lost its positional route");
    Require(!Legacy::UsesPpfBaseline(all, dependent.packages, Sha256Of(fixture.baseline)),
        "Xdelta bypassed a package baseline mismatch");
    const auto prepared = Packages::Compile(dependent, 128, fixture.image.Reader(), patchedBaseline, fixture.image.Block());
    SectorBuilder combined;
    ppf.ForEachWrite([&](uint64_t offset, auto bytes) { combined.AddRaw(offset, bytes); });
    prepared.plan.ForEachWrite([&](uint64_t offset, auto bytes) { combined.AddRaw(offset, bytes); });
    auto published = prepared; published.plan = combined.Finish();
    std::vector<Ppf3> positionalPatches {Ppf3(EncodePpf3(published.plan, fixture.image.Block()))},
        semanticPatches {Ppf3(EncodePpf3(expected.plan, fixture.image.Block()))};
    const auto positionalSource = fixture.image.Source(positionalPatches), semanticSource = fixture.image.Source(semanticPatches);
    Require(positionalSource.ReadStage("a") == semanticSource.ReadStage("a")
        && Packages::FileHash(positionalSource, positionalSource.File("/OTHER.BIN;1"))
            == Packages::FileHash(semanticSource, semanticSource.File("/OTHER.BIN;1")),
        "Intentional positional PPF-baseline composition changed logical output");

    const auto directory = std::filesystem::temp_directory_path()
        / ("mgsm2fix-mixed-test-" + std::to_string(GetCurrentProcessId()));
    Require(!std::filesystem::exists(directory), "Mixed test cache directory already exists");
    const auto build = [&] {
        return Legacy::BuildOrLoad({all[1]}, 128, fixture.image.Reader(), Sha256Of(fixture.original),
            fixture.baseline, fixture.image.Block(), directory,
            [](DWORD error) { std::cerr << error << '\n'; }, models);
    };
    const auto cold = build(), warm = build();
    Require(!cold.hit && warm.hit, "Mixed composition cache did not hit");
    equal(cold.prepared); equal(warm.prepared);
    Require(Legacy::Key(all, Sha256Of(fixture.original), fixture.baseline, models.key)
        != Legacy::Key(all, Sha256Of(fixture.original), fixture.baseline, conflict.key),
        "Package assets are missing from mixed cache identity");
    auto changedManifest = manifest;
    changedManifest["target"]["baseline_sha256"] = Sha256Of(fixture.baseline);
    changedManifest["mod_version"] = "2";
    const auto changedPackage = LoadMixed(fixture, changedManifest, {{"model", model}}, fixture.baseline);
    Require(Legacy::Key(all, Sha256Of(fixture.original), fixture.baseline, models.key)
        != Legacy::Key(all, Sha256Of(fixture.original), fixture.baseline, changedPackage.key),
        "Package manifest identity is missing from mixed cache key");
    for (const auto &entry : std::filesystem::directory_iterator(directory)) std::filesystem::remove(entry.path());
    std::filesystem::remove(directory);
}

static void TestMixedActionLimit()
{
    Fixture fixture;
    Bytes stage(PayloadSize);
    stage[0] = 1; stage[6] = 'n'; stage[7] = 'd';
    for (uint32_t id = 0; id < 1025; ++id)
    {
        const auto at = stage.size();
        stage.resize(at + 16, 4);
        Put(stage, at, id, 2); Put(stage, at + 2, 'r', 2); Put(stage, at + 4, 8);
    }
    Put(stage, 8, static_cast<uint32_t>(stage.size() - PayloadSize));
    stage.resize(Resources::Padded(stage.size()));
    Put(stage, 2, static_cast<uint32_t>(stage.size() / PayloadSize), 2);
    fixture.stage = stage;
    Store(fixture.image, 31, stage); Store(fixture.image, 44, Stage(KetchupTests::Kmd()));
    Put(fixture.image.Data(30), 24, 14);
    fixture.original = Flat(fixture.image);
    fixture.baseline = EncodePpf3({}, fixture.image.Block());
    auto manifest = MixedManifest(fixture);
    manifest["resources"].push_back(MixedResource(fixture, "0:0400.r", "last"));
    const auto packages = LoadMixed(fixture, manifest, {{"last", Bytes(8, 6)}}, fixture.baseline);
    const auto infer = [&](size_t count) {
        SectorBuilder writes;
        for (size_t id = 0; id < count; ++id)
        {
            const auto offset = PayloadSize + id * 16 + 8;
            writes.AddRaw(uint64_t{31 + offset / PayloadSize} * RawSectorSize + PayloadOffset + offset % PayloadSize, Bytes{5});
        }
        std::vector<Legacy::Input> inputs {{PatchFormat::Ppf3, EncodePpf3(writes.Finish(), fixture.image.Block()), "many", {}}};
        const auto key = Legacy::Key(inputs, Sha256Of(fixture.original), fixture.baseline, packages.key);
        return Legacy::Infer(inputs, 128, fixture.image.Reader(), fixture.baseline, key, packages);
    };
    Require(infer(1023).packages.front().resources.size() == 1024, "Exactly 1024 combined actions were rejected");
    Reject([&] { infer(1024); }, "action limit");
}

int main()
{
    try
    {
        TestComposition(); TestRejections(); TestAlignment(); TestCache(); TestPackingMetadata();
        TestMixedComposition(); TestMixedActionLimit();
        TestStructuralStages(); TestDummyBounds(); TestCache(true);
        TestOfficialPriority(); TestMappedOfficialRam(); TestDeclaredGroups();
        TestVerifiedPackageRebase();
        TestOrderedGroups();
        std::cout << "Ketchup legacy import tests passed\n";
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}

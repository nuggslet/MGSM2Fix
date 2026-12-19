#include "ketchup_cache.h"
#include "ketchup_inventory.h"
#include "ketchup_source_fixture.h"
#include <xdelta3.h>
#include <iostream>

using namespace Ketchup;
using namespace Ketchup::Packages;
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
    throw std::runtime_error("Invalid delta accepted");
}

static PatchSource Source(const Bytes &bytes)
{
    return {bytes.size(), [&bytes](uint64_t offset, std::span<unsigned char> part) {
        std::copy_n(bytes.begin() + static_cast<size_t>(offset), part.size(), part.begin());
    }};
}

static Bytes Apply(const Bytes &source, const DecodedPatch &patch)
{
    auto target = source;
    if (patch.targetSize) target.resize(static_cast<size_t>(*patch.targetSize));
    for (const auto &write : patch.writes)
    {
        Require(write.offset <= target.size() && write.bytes.size() <= target.size() - write.offset,
            "Decoded delta write outside target");
        std::copy(write.bytes.begin(), write.bytes.end(), target.begin() + static_cast<size_t>(write.offset));
    }
    return target;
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
    for (size_t i = 0; i < 4; ++i) bytes.push_back(static_cast<unsigned char>(value >> (i * 8)));
}

static void Rehash(Bytes &bytes)
{
    bytes.resize(bytes.size() - 4);
    Little(bytes, Crc32(bytes));
}

static Bytes Bps(const Bytes &source, const Bytes &target, const Bytes &actions, const Bytes &metadata = {})
{
    Bytes patch {'B', 'P', 'S', '1'};
    Number(patch, source.size());
    Number(patch, target.size());
    Number(patch, metadata.size());
    patch.insert(patch.end(), metadata.begin(), metadata.end());
    patch.insert(patch.end(), actions.begin(), actions.end());
    Little(patch, Crc32(source));
    Little(patch, Crc32(target));
    Little(patch, Crc32(patch));
    return patch;
}

static void Action(Bytes &bytes, unsigned mode, uint64_t count)
{
    Number(bytes, ((count - 1) << 2) | mode);
}

static Bytes LiteralBps(const Bytes &source, const Bytes &target)
{
    Bytes actions;
    if (!target.empty())
    {
        Action(actions, 1, target.size());
        actions.insert(actions.end(), target.begin(), target.end());
    }
    return Bps(source, target, actions);
}

static void Write(const std::filesystem::path &path, std::span<const unsigned char> bytes)
{
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!output) throw std::runtime_error("Cannot write authored interoperability fixture");
}

static std::array<Bytes, 3> BpsFixture()
{
    const Bytes original {'a','b','c','d','e','f','g','h'};
    const Bytes target {'a','b','X','Y','e','f','c','d','a','b','a','b','a','b','a'};
    Bytes actions;
    Action(actions, 0, 2);
    Action(actions, 1, 2); actions.insert(actions.end(), {'X','Y'});
    Action(actions, 2, 2); Number(actions, 8);
    Action(actions, 2, 2); Number(actions, 9);
    Action(actions, 3, 2); Number(actions, 0);
    Action(actions, 3, 5); Number(actions, 12);
    const auto patch = Bps(original, target, actions, Bytes{0, 255, 42});
    return {original, target, patch};
}

static void TestBps()
{
    Require(ParsePatchFormat("bps") == PatchFormat::Bps && Crc32(Bytes{'1','2','3','4','5','6','7','8','9'}) == 0xCBF43926,
        "BPS format or CRC32 known vector failed");
    const auto fixture = BpsFixture();
    const auto &original = fixture[0], &target = fixture[1], &patch = fixture[2];
    const auto source = Source(original);
    Require(Apply(original, DecodePatch(PatchFormat::Bps, patch, &source)) == target,
        "BPS actions, negative source seek or overlapping target-copy failed");
    Reject([&] { DecodePatch(PatchFormat::Bps, patch); });
    Reject([&] { DecodePatch(PatchFormat::Bps, patch, &source, original.size()); });
    for (size_t length = 0; length < patch.size(); ++length)
        Reject([&] { DecodePatch(PatchFormat::Bps, {patch.begin(), patch.begin() + length}, &source); });
    for (const auto field : {patch.size() - 12, patch.size() - 8, patch.size() - 4})
    {
        auto bad = patch;
        bad[field] ^= 1;
        if (field != patch.size() - 4) Rehash(bad);
        Reject([&] { DecodePatch(PatchFormat::Bps, bad, &source); });
    }
    Bytes invalid;
    Action(invalid, 3, 1); Number(invalid, 0);
    Reject([&] { DecodePatch(PatchFormat::Bps, Bps(original, Bytes{0}, invalid), &source); });
    invalid.clear(); Action(invalid, 2, 1); Number(invalid, 3);
    Reject([&] { DecodePatch(PatchFormat::Bps, Bps(original, Bytes{0}, invalid), &source); });
    invalid.clear(); Action(invalid, 0, 9);
    Reject([&] { DecodePatch(PatchFormat::Bps, Bps(original, Bytes(9), invalid), &source); });
    invalid.clear(); Action(invalid, 1, 1); invalid.push_back(0); invalid.push_back(0x80);
    Reject([&] { DecodePatch(PatchFormat::Bps, Bps(original, Bytes{0}, invalid), &source); });
    const Bytes empty;
    const auto emptySource = Source(empty);
    Require(Apply(empty, DecodePatch(PatchFormat::Bps, LiteralBps(empty, empty), &emptySource)).empty(),
        "Empty BPS target failed");
    Require(Apply(original, DecodePatch(PatchFormat::Bps, LiteralBps(original, Bytes{'z'}), &source)) == Bytes{'z'},
        "BPS shrink failed");
    Bytes large(3 * DeltaBufferSize + 9, 'q'), repeated;
    Action(repeated, 1, 1); repeated.push_back('q');
    Action(repeated, 3, large.size() - 1); Number(repeated, 0);
    Require(Apply(empty, DecodePatch(PatchFormat::Bps, Bps(empty, large, repeated), &emptySource)) == large,
        "BPS target-copy across chunk boundaries failed");
    Bytes overflow {'B','P','S','1'};
    overflow.insert(overflow.end(), 12, 0x7F);
    overflow.insert(overflow.end(), 12, 0);
    Little(overflow, Crc32(overflow));
    Reject([&] { DecodePatch(PatchFormat::Bps, overflow, &source); });
    for (const auto gap : { DeltaMergeGap, DeltaMergeGap + 1 }) {
        const Bytes base(DeltaBufferSize + 64, 0x11);
        auto edited = base;
        const auto first = DeltaBufferSize - 4;
        edited[first] = 0x22;
        edited[first + 1 + static_cast<size_t>(gap)] = 0x33;
        const auto baseSource = Source(base);
        const auto merged = DecodePatch(PatchFormat::Bps, LiteralBps(base, edited), &baseSource);
        Require(Apply(base, merged) == edited && merged.writes.size() == (gap == DeltaMergeGap ? 1u : 2u)
            && merged.writes[0].offset == first,
            "BPS short unchanged gaps were not merged into one write");
        std::vector<std::pair<uint64_t, Bytes>> changes;
        for (const auto & write : merged.writes) {
            ForEachChange(merged, write, baseSource, [&](uint64_t offset, std::span<const unsigned char> bytes) {
                changes.push_back({ offset, Bytes(bytes.begin(), bytes.end()) });
            });
        }
        Require(changes.size() == 2 && changes[0] == std::pair { uint64_t { first }, Bytes { 0x22 } }
                && changes[1] == std::pair { uint64_t { first + 1 + gap }, Bytes { 0x33 } },
            "Merged unchanged gap bytes were published as changes");
    }
    Bytes noops;
    Action(noops, 0, original.size());
    const auto unchanged = DecodePatch(PatchFormat::Bps, Bps(original, original, noops), &source);
    Require(unchanged.writes.empty(), "BPS no-op materialized unchanged source bytes");
}

static void TestBounds()
{
    PatchSource virtualSource {DeltaImageLimit, [](uint64_t, std::span<unsigned char> bytes) {
        std::fill(bytes.begin(), bytes.end(), uint8_t{0});
    }};
    DeltaTarget sparse(virtualSource);
    sparse.Append(Bytes(17));
    Require(sparse.Finish().writes.empty(), "Large logical source was materialized or changed");
    ++virtualSource.size;
    Reject([&] { DeltaTarget invalid(virtualSource); });
    const Bytes empty;
    const auto emptySource = Source(empty);
    Bytes excessive {'B','P','S','1'};
    Number(excessive, 0); Number(excessive, DeltaImageLimit + 1); Number(excessive, 0);
    Little(excessive, 0); Little(excessive, 0); Little(excessive, Crc32(excessive));
    Reject([&] { DecodePatch(PatchFormat::Bps, excessive, &emptySource); });
    const Bytes bounded(19, 0x42);
    const auto boundedBps = LiteralBps(empty, bounded);
    Require(Apply(empty, DecodePatch(PatchFormat::Bps, boundedBps, &emptySource, {}, bounded.size())) == bounded,
        "Exact backend BPS target limit rejected");
    Reject([&] { DecodePatch(PatchFormat::Bps, boundedBps, &emptySource, {}, bounded.size() - 1); });
    Reject([&] { DeltaTarget invalid(emptySource, DeltaImageLimit + 1); });
    Bytes ones(PatchWriteLimit, 1), actions(PatchWriteLimit, 0x80);
    const auto source = Source(ones);
    Require(DecodePatch(PatchFormat::Bps, Bps(ones, ones, actions), &source).writes.empty(),
        "Exact BPS action budget rejected");
    ones.push_back(1); actions.push_back(0x80);
    const auto biggerSource = Source(ones);
    Reject([&] { DecodePatch(PatchFormat::Bps, Bps(ones, ones, actions), &biggerSource); });
}

static Bytes Xdelta(const Bytes &source, const Bytes &target, int flags)
{
    Bytes patch(target.size() * 2 + 65536);
    usize_t size = 0;
    const auto status = xd3_encode_memory(target.data(), target.size(), source.data(), source.size(),
        patch.data(), &size, patch.size(), flags | XD3_ADLER32);
    Require(status == 0, "Independent upstream xdelta encoder failed");
    patch.resize(static_cast<size_t>(size));
    return patch;
}

static void VcdNumber(Bytes &bytes, uint64_t value)
{
    std::array<unsigned char, 10> groups {};
    size_t count = 0;
    do { groups[count++] = static_cast<unsigned char>(value & 127); value >>= 7; } while (value);
    while (count)
    {
        --count;
        bytes.push_back(static_cast<unsigned char>(groups[count] | (count ? 128 : 0)));
    }
}

static Bytes VcdRun(uint64_t size)
{
    Bytes instructions {0};
    VcdNumber(instructions, size);
    Bytes window;
    VcdNumber(window, size);
    window.push_back(0);
    VcdNumber(window, 1); VcdNumber(window, instructions.size()); VcdNumber(window, 0);
    window.push_back(0x5A);
    window.insert(window.end(), instructions.begin(), instructions.end());
    Bytes patch {0xD6, 0xC3, 0xC4, 0, 0, 0};
    VcdNumber(patch, window.size());
    patch.insert(patch.end(), window.begin(), window.end());
    return patch;
}

static void TestXdelta()
{
    Require(ParsePatchFormat("xdelta") == PatchFormat::Xdelta, "xdelta format rejected");
    Bytes original(3 * DeltaBufferSize + 19);
    uint32_t random = 7;
    for (auto &byte : original)
    {
        random = random * 1664525 + 1013904223;
        byte = static_cast<unsigned char>(random >> 24);
    }
    auto changed = original;
    for (size_t i = 513; i < 57000; ++i) changed[i] = 'x';
    std::copy_n(original.begin() + 2 * DeltaBufferSize, 30000, changed.begin() + 70000);
    changed.insert(changed.end(), 1000, 'z');
    const auto source = Source(original);
    for (const int flags : {0, int(XD3_SEC_DJW), int(XD3_SEC_FGK), int(XD3_SEC_LZMA)})
    {
        const auto patch = Xdelta(original, changed, flags);
        Require(Apply(original, DecodePatch(PatchFormat::Xdelta, patch, &source)) == changed,
            "xdelta literal/source/target copies or secondary decompression failed");
        Require(Apply(original, DecodePatch(PatchFormat::Xdelta, patch, &source, {}, changed.size())) == changed,
            "Exact backend xdelta target limit rejected");
        Reject([&] { DecodePatch(PatchFormat::Xdelta, patch, &source, {}, changed.size() - 1); });
        Reject([&] { DecodePatch(PatchFormat::Xdelta, patch); });
        Reject([&] { DecodePatch(PatchFormat::Xdelta, patch, &source, original.size()); });
        auto corrupt = patch;
        corrupt.back() ^= 1;
        Reject([&] { DecodePatch(PatchFormat::Xdelta, corrupt, &source, changed.size()); });
        for (const auto length : {size_t{0}, size_t{4}, patch.size() - 1})
            Reject([&] { DecodePatch(PatchFormat::Xdelta, {patch.begin(), patch.begin() + length},
                &source, changed.size()); });
    }
    auto wrong = original; wrong[0] ^= 1;
    const auto wrongSource = Source(wrong);
    Reject([&] { DecodePatch(PatchFormat::Xdelta, Xdelta(original, changed, 0), &wrongSource, changed.size()); });
    const Bytes empty;
    const auto emptySource = Source(empty);
    {
        constexpr uint64_t windowLimit = uint64_t{64} << 20;
        const auto boundary = DecodePatch(PatchFormat::Xdelta, VcdRun(windowLimit), &emptySource, windowLimit);
        Require(boundary.targetSize == windowLimit && boundary.writes.size() == 1
            && boundary.writes[0].bytes.size() == windowLimit
            && boundary.writes[0].bytes.front() == 0x5A && boundary.writes[0].bytes.back() == 0x5A,
            "Exact VCDIFF window budget rejected or reconstructed incorrectly");
        Reject([&] { DecodePatch(PatchFormat::Xdelta, VcdRun(windowLimit + 1), &emptySource); });
    }
    Require(Apply(empty, DecodePatch(PatchFormat::Xdelta, Xdelta(empty, Bytes{'a','b'}, 0), &emptySource))
        == Bytes({'a','b'}), "xdelta empty source failed");
    Require(DecodePatch(PatchFormat::Xdelta, Xdelta(original, original, 0), &source).writes.empty(),
        "xdelta no-op materialized unchanged bytes");
    Require(Apply(original, DecodePatch(PatchFormat::Xdelta, Xdelta(original, Bytes{'a'}, 0), &source))
        == Bytes{'a'}, "xdelta shrink failed");
}

static void TestPackageSources()
{
    Bytes original(128 * RawSectorSize, 0x31), first = original, second = original;
    first[50000] = 0x41;
    second = first; second[50001] = 0x42;
    const auto bps = LiteralBps(original, first), delta = Xdelta(first, second, XD3_SEC_LZMA);
    Inputs inputs;
    Package package {};
    package.id = "ordered";
    package.patches = {{PatchFormat::Bps, L"first", {}}, {PatchFormat::Xdelta, L"second", {}}};
    inputs.packages = {package};
    inputs.assets = {{L"first", bps}, {L"second", delta}};
    const auto source = Source(original);
    auto plan = BinaryWrites(inputs, original.size(), {}, &source);
    auto actual = original;
    plan.ApplyRange(0, actual);
    Require(actual == second && plan.ByteCount() == 2, "Source-aware package action ordering failed");
    std::swap(inputs.packages.front().patches[0], inputs.packages.front().patches[1]);
    Reject([&] { BinaryWrites(inputs, original.size(), {}, &source); });
    inputs.packages = {package};
    inputs.packages.front().patches.resize(1);
    auto independent = package;
    independent.id = "independent";
    independent.patches = {{PatchFormat::Bps, L"independent", {}}};
    auto different = original; different[50000] = 0x45;
    inputs.assets[L"independent"] = LiteralBps(original, different);
    inputs.packages.push_back(independent);
    Reject([&] { BinaryWrites(inputs, original.size(), {}, &source); });
    different = original; different[50002] = 0x45;
    inputs.assets[L"independent"] = LiteralBps(original, different);
    Require(BinaryWrites(inputs, original.size(), {}, &source).ByteCount() == 2,
        "Independent source-aware packages incorrectly consumed each other's writes");
    auto resized = original; resized.push_back(0);
    inputs.packages.resize(1);
    inputs.assets[L"first"] = LiteralBps(original, resized);
    Reject([&] { BinaryWrites(inputs, original.size(), {}, &source); });
}

static void TestCompiledBaseline(const std::filesystem::path &directory = {})
{
    KetchupSourceTests::Image image;
    Bytes effective;
    for (const auto &sector : *image.sectors) effective.insert(effective.end(), sector.begin(), sector.end());
    const auto original = effective;
    constexpr uint64_t address = 110 * RawSectorSize + PayloadOffset;
    SectorBuilder baselineBuilder;
    baselineBuilder.AddRaw(address, std::array<unsigned char, 1>{0x11});
    const auto baseline = EncodePpf3(baselineBuilder.Finish(), image.Block(), std::string(InventoryDescription) + "1");
    effective[static_cast<size_t>(address)] = 0x11;
    auto target = effective;
    target[static_cast<size_t>(address + 1)] = 0x22;
    for (const auto format : {PatchFormat::Bps, PatchFormat::Xdelta})
    {
        Inputs inputs;
        Package package {};
        package.id = "baseline";
        package.patches = {{format, L"patch", {}}};
        inputs.packages = {package};
        inputs.assets[L"patch"] = format == PatchFormat::Bps ? LiteralBps(effective, target)
            : Xdelta(effective, target, XD3_SEC_LZMA);
        const auto prepared = Compile(inputs, 128, image.Reader(), baseline, image.Block());
        Verify(prepared, 128, image.Reader(), baseline, image.Block());
        inputs.key = std::string(64, 'a');
        const auto restored = DecodeCache(EncodeCache(prepared, inputs.key), inputs.key, original.size());
        Verify(restored, 128, image.Reader(), baseline, image.Block());
        Require(EncodePpf3(restored.plan, image.Block()) == EncodePpf3(prepared.plan, image.Block()),
            "Source-aware binary-only cache round-trip changed output");
        Require(prepared.plan.ByteCount() == 1, "Source-aware compiler lost the effective baseline");
        auto actual = effective;
        prepared.plan.ApplyRange(0, actual);
        Require(actual == target, "Source-aware compiler changed unrelated raw bytes");
        if (format == PatchFormat::Bps)
        {
            inputs.assets[L"patch"] = LiteralBps(Bytes(effective.size()), target);
            Reject([&] { Compile(inputs, 128, image.Reader(), baseline, image.Block()); });
        }
    }
    std::vector<Ppf3> selected {Ppf3(baseline)};
    const auto iso = image.Source(selected);
    const auto file = iso.File("/OTHER.BIN;1");
    Bytes fileBefore(file.size);
    iso.ReadFile(file, 0, fileBefore);
    auto fileAfter = fileBefore;
    fileAfter[1] = 0x22;
    for (const auto format : {PatchFormat::Bps, PatchFormat::Xdelta})
    {
        Inputs inputs;
        Package package {};
        package.files.push_back({"/OTHER.BIN;1", Sha256Of(fileBefore), Sha256Of(fileAfter),
            {format, L"file-delta", {}}, {{0, 1}}});
        inputs.packages = {package};
        inputs.assets[L"file-delta"] = format == PatchFormat::Bps ? LiteralBps(fileBefore, fileAfter)
            : Xdelta(fileBefore, fileAfter, XD3_SEC_LZMA);
        const auto prepared = Compile(inputs, 128, image.Reader(), baseline, image.Block());
        Require(Verify(prepared, 128, image.Reader(), baseline, image.Block()).ByteCount() == 2,
            "File-relative source-aware delta lost its baseline or explicit no-op write");
        inputs.key = std::string(64, 'b');
        const auto restored = DecodeCache(EncodeCache(prepared, inputs.key), inputs.key, original.size());
        Verify(restored, 128, image.Reader(), baseline, image.Block());
    }
    if (!directory.empty())
    {
        const auto packageDirectory = directory / L"packages" / L"mixed";
        std::filesystem::create_directories(packageDirectory);
        const auto bps = LiteralBps(effective, target);
        auto final = target;
        final[static_cast<size_t>(address + 2)] = 0x33;
        const auto xdelta = Xdelta(target, final, XD3_SEC_LZMA);
        const Json manifest {{"version", 1}, {"id", "mixed"}, {"mod_version", "1"}, {"enabled", true},
            {"target", {{"backend", "psx-disc"}, {"game", "mgs1-psx-integral-disc1"},
                {"source_sha256", Sha256Of(original)}, {"baseline_sha256", Sha256Of(baseline)}}},
            {"requires", Json::array()}, {"resources", Json::array()},
            {"patches", {{{"format", "bps"}, {"file", "first.bps"}, {"sha256", Sha256Of(bps)}},
                {{"format", "xdelta"}, {"file", "second.xdelta"}, {"sha256", Sha256Of(xdelta)}}}}};
        Write(directory / L"source.bin", original);
        Write(directory / L"baseline.ppf", baseline);
        Write(packageDirectory / L"first.bps", bps);
        Write(packageDirectory / L"second.xdelta", xdelta);
        const auto text = manifest.dump();
        Write(packageDirectory / L"ketchup.json",
            std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
        SectorBuilder expected;
        expected.AddRaw(address + 1, std::array<unsigned char, 2>{0x22, 0x33});
        Write(directory / L"expected.ppf", EncodePpf3(expected.Finish(), image.Block()));
    }
}

int wmain(int argc, wchar_t **argv)
{
    try
    {
        if (argc == 3 && std::wstring_view(argv[1]) == L"--emit-bps")
        {
            const auto fixture = BpsFixture();
            const std::array<const wchar_t *, 3> names {L"source.bin", L"target.bin", L"patch.bps"};
            for (size_t i = 0; i < names.size(); ++i)
                Write(std::filesystem::path(argv[2]) / names[i], fixture[i]);
            return 0;
        }
        if (argc == 3 && std::wstring_view(argv[1]) == L"--emit-psx")
        {
            TestCompiledBaseline(argv[2]);
            return 0;
        }
        if (argc == 5)
        {
            const auto original = ReadBytes(argv[2]), patch = ReadBytes(argv[3]), expected = ReadBytes(argv[4]);
            const auto source = Source(original);
            const auto name = std::filesystem::path(argv[1]).string();
            Require(Apply(original, DecodePatch(ParsePatchFormat(name), patch, &source, expected.size())) == expected,
                "Independent tool interoperability output mismatch");
            std::cout << name << " external fixture decoded byte-for-byte\n";
            return 0;
        }
        if (argc != 1) throw std::invalid_argument("Optional arguments: FORMAT SOURCE PATCH TARGET or --emit-bps/--emit-psx DIRECTORY");
        TestBps();
        TestBounds();
        TestXdelta();
        TestPackageSources();
        TestCompiledBaseline();
        std::cout << "BPS actions/CRCs/resizing, native xdelta secondary codecs and package source semantics passed\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

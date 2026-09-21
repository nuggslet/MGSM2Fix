#include "ketchup_copy_image.h"
#include "ketchup_image.h"
#include "ketchup_disc_view.h"
#include "ketchup_package.h"
#include "ketchup_output.h"
#include "ketchup_source_fixture.h"
#include <xdelta3.h>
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
    throw std::runtime_error("Invalid copy image accepted");
}

static PatchSource Source(const Bytes &bytes)
{
    return {bytes.size(), [&bytes](uint64_t offset, std::span<unsigned char> part) {
        std::copy_n(bytes.begin() + static_cast<size_t>(offset), part.size(), part.begin());
    }};
}

static Bytes Patch(const Bytes &source, const Bytes &target, int flags)
{
    Bytes patch(target.size() * 2 + 65536);
    usize_t size = 0;
    Require(!xd3_encode_memory(target.data(), target.size(), source.data(), source.size(),
        patch.data(), &size, patch.size(), flags | XD3_ADLER32), "Cannot encode xdelta fixture");
    patch.resize(static_cast<size_t>(size));
    return patch;
}

static void Tests()
{
    Bytes original(4 * 1024 * 1024);
    uint32_t random = 7;
    for (auto &byte : original)
    {
        random = random * 1664525 + 1013904223;
        byte = static_cast<unsigned char>(random >> 24);
    }
    auto target = original;
    target.insert(target.begin() + 4096, 2352, 0x42);
    const auto source = Source(original);
    const auto key = Sha256Of(original);
    for (int flags : {0, int(XD3_SEC_FGK), int(XD3_SEC_LZMA)})
    {
        const auto patch = Patch(original, target, flags);
        const auto image = DecodeDiscXdelta(patch, source);
        Require(image.LiteralBytes() < 32768 && image.ExtentCount() < 1000,
            "Shifted source tail was materialized as literals");
        Bytes actual(target.size());
        image.Read(source, 0, actual);
        Require(actual == target, "Copy image reconstruction differs from encoder target");
        const auto cache = image.Encode(key);
        Require(cache.size() < 65536, "Copy image cache contains the shifted tail");
        const auto restored = CopyImage::Decode(cache, key, original.size());
        restored.Read(source, 0, actual);
        Require(actual == target, "Copy image cache round trip changed output");
        Reject([&] { CopyImage::Decode(cache, std::string(64, '0'), original.size()); });
        Reject([&] { CopyImage::Decode(cache, key, original.size() + 1); });
        auto corrupt = cache; corrupt.back() ^= 1;
        Reject([&] { CopyImage::Decode(corrupt, key, original.size()); });
        for (auto length : {size_t{0}, size_t{167}, cache.size() - 1})
            Reject([&] { CopyImage::Decode(std::span(cache).first(length), key, original.size()); });
        auto wrong = original;
        std::fill(wrong.begin(), wrong.end(), uint8_t{0});
        const auto washed = Source(wrong);
        Reject([&] { DecodeDiscXdelta(patch, washed); });
        const auto compatible = DecodeDiscXdelta(patch, washed, DiscXdeltaChecksum::WashedPsx);
        Require(compatible.Size() == target.size(), "Explicit washed-image checksum policy did not decode");
        Reject([&] { DecodeXdelta(patch, washed, {}); });
        Reject([&] { DecodeDiscXdelta(std::span(patch).first(patch.size() - 1), source,
            DiscXdeltaChecksum::WashedPsx); });
    }
    Ketchup::CopyImage map(original.size());
    map.AppendSource(100, 13);
    map.AppendSource(113, 17);
    map.AppendLiteral(Bytes{1,2,3});
    map.AppendLiteral(Bytes{4,5,6});
    map.AppendSource(0, 12);
    Require(map.ExtentCount() == 3 && map.Size() == 48, "Adjacent copy image extents did not coalesce");
    Bytes expected(original.begin() + 100, original.begin() + 130);
    expected.insert(expected.end(), {1,2,3,4,5,6});
    expected.insert(expected.end(), original.begin(), original.begin() + 12);
    for (size_t start = 0; start <= expected.size(); ++start)
    {
        Bytes part(expected.size() - start);
        map.Read(source, start, part);
        Require(std::equal(part.begin(), part.end(), expected.begin() + start), "Unaligned extent read failed");
    }
    Reject([&] { map.AppendSource(original.size(), 1); });
    Reject([&] { map.Read(source, map.Size(), std::span(original).first(1)); });
    Ketchup::CopyImage boundary(DeltaImageLimit);
    boundary.AppendSource(0, DeltaImageLimit);
    Reject([&] { boundary.AppendSource(0, 1); });
    Ketchup::CopyImage empty(0);
    Require(CopyImage::Decode(empty.Encode(key), key, 0).Size() == 0, "Empty cache failed");

    Ketchup::CopyImage aliases(original.size());
    aliases.AppendLiteral(Bytes{1,2,3,4});
    Require(aliases.TryAppendTarget(0, 4), "Literal target alias was not retained");
    Require(!aliases.TryAppendTarget(0, 100), "Overlapping copy should use the bounded literal fallback");
    Bytes aliased(8);
    CopyImage::Decode(aliases.Encode(key), key, original.size()).Read(source, 0, aliased);
    Require(aliased == Bytes({1,2,3,4,1,2,3,4}) && aliases.LiteralBytes() == 4,
        "Aliased target-copy cache/read failed");
    const auto aliasCache = aliases.Encode(key);
    const auto malformed = [&](size_t at, unsigned char value) {
        auto bad = aliasCache;
        bad[at] = value;
        const auto checksum = Sha256Of(std::span(bad).subspan(136));
        std::copy(checksum.begin(), checksum.end(), bad.begin() + 72);
        return bad;
    };
    for (const auto &bad : {malformed(144, 9), malformed(152, 255),
        malformed(168, 2), malformed(169, 255), malformed(177, 0)})
        Reject([&] { CopyImage::Decode(bad, key, original.size()); });
}

static Bytes ModelFixture(bool unaligned)
{
    Bytes model(860);
    Resources::Put(model, 0, 1);
    Resources::Put(model, 4, 1);
    Resources::Put(model, 32 + 4, 1);
    Resources::Put(model, 32 + 52, 89);
    Resources::Put(model, 32 + 64, 1);
    const std::array<size_t, 6> fields {56, 60, 68, 72, 76, 80};
    const std::array<uint32_t, 6> bad {122, 842, 834, 846, 850, 858};
    const std::array<uint32_t, 6> good {120, 832, 836, 844, 848, 856};
    const auto &offsets = unaligned ? bad : good;
    for (size_t i = 0; i < fields.size(); ++i) Resources::Put(model, 32 + fields[i], offsets[i]);
    Resources::Put(model, offsets[1], 0x03020100);
    Resources::Put(model, offsets[2] + 6, 0xFFFF, 2);
    Resources::Put(model, offsets[5], 0x1234, 2);
    return model;
}

static void ModelTests()
{
    const auto good = ModelFixture(false), bad = ModelFixture(true);
    const auto validate = [](const Bytes &model) {
        const auto count = Resources::KmdObjectCount(model, model.size());
        for (size_t i = 0; i < count; ++i)
            Resources::RequireAlignedKmdObject(std::span(model).subspan(32 + 88 * i, 88),
                model.size(), 32 + 88 * count);
    };
    validate(good);
    Reject([&] { validate(bad); });
    const auto indices = Resources::Read(bad, 32 + 60);
    const auto actual = Resources::Read(bad, indices & ~size_t{3});
    Require(Resources::Read(bad, indices) == 0x03020100 && actual == 0x0100FFFF
        && (actual & 0x80808080) != 0,
        "Misaligned face did not reproduce the erroneous parent-vertex branch");
    const auto fixed = Resources::Read(good, 32 + 60);
    Require(Resources::Read(good, fixed & ~size_t{3}) == 0x03020100,
        "Aligned face does not preserve the intended native word read");
    for (size_t field : {56u, 60u, 68u, 72u, 76u, 80u})
    {
        for (uint32_t offset : {0u, 119u, 859u, UINT32_MAX})
        {
            auto broken = good;
            Resources::Put(broken, 32 + field, offset);
            Reject([&] { validate(broken); });
        }
        const auto offset = Resources::Read(good, 32 + field);
        for (uint32_t remainder : {1u, 2u, 3u})
        {
            auto changed = good;
            Resources::Put(changed, 32 + field, offset + remainder);
            if (field == 80 && remainder == 2) validate(changed);
            else Reject([&] { validate(changed); });
        }
    }
    for (size_t field : {4u, 32u + 4, 32u + 52, 32u + 64})
    {
        auto broken = good;
        Resources::Put(broken, field, UINT32_MAX);
        Reject([&] { validate(broken); });
    }
    Reject([&] { Resources::KmdObjectCount(std::span(good).first(31), good.size()); });
    Reject([&] { Resources::KmdObjectCount(good, 31); });
    Reject([&] { Resources::RequireAlignedKmdObject(std::span(good).first(87), good.size(), 120); });
    Require(Resources::KmdObjectCount(Bytes(32), 32) == 0, "Empty KMD object list was rejected");
    Resources::RequireAlignedKmdObject(Bytes(88), 120, 120);
}

static void ArchiveTests()
{
    const auto fixture = [](size_t meshSize) {
        KetchupSourceTests::Image image;
        for (uint32_t lba = 31; lba <= 40; ++lba)
            std::fill(image.Data(lba).begin(), image.Data(lba).end(), uint8_t{0});
        KetchupSourceTests::Put(image.Data(30), 24, 8);
        Bytes dar(8 + meshSize + 8 + 0xCFC);
        KetchupSourceTests::Put(dar, 0, 0xE1D2, 2);
        KetchupSourceTests::Put(dar, 2, 'k', 2);
        KetchupSourceTests::Put(dar, 4, static_cast<uint32_t>(meshSize));
        KetchupSourceTests::Put(dar, 8 + meshSize, 0x1303, 2);
        KetchupSourceTests::Put(dar, 10 + meshSize, 's', 2);
        KetchupSourceTests::Put(dar, 12 + meshSize, 0xCFC);
        auto header = image.Data(31);
        header[0] = 1;
        KetchupSourceTests::Put(header, 2, 5, 2);
        header[6] = 'r'; header[7] = 'd';
        KetchupSourceTests::Put(header, 8, static_cast<uint32_t>(dar.size()));
        for (size_t at = 0; at < dar.size(); ++at)
            image.Data(32 + static_cast<uint32_t>(at / PayloadSize))[at % PayloadSize] = dar[at];
        header = image.Data(38);
        header[0] = 1;
        KetchupSourceTests::Put(header, 2, 3, 2);
        header[6] = 'n'; header[7] = 'd';
        KetchupSourceTests::Put(header, 8, 12);
        header[14] = 's'; header[15] = 'e';
        KetchupSourceTests::Put(header, 16, 4);
        KetchupSourceTests::Put(image.Data(39), 0, 0x00731234);
        KetchupSourceTests::Put(image.Data(39), 4, 4);
        KetchupSourceTests::Put(image.Data(30), 0, 24);
        constexpr std::string_view manifest = "order";
        std::copy(manifest.begin(), manifest.end(), image.Data(30).begin() + 28);
        KetchupSourceTests::Put(image.Data(30), 36, 12);
        const Bytes order {'b','r','f',0,0,0,0,0,'\r','\n'};
        std::copy(order.begin(), order.end(), image.Data(42).begin());
        const auto *bytes = reinterpret_cast<const unsigned char *>(image.sectors->data());
        return Bytes(bytes, bytes + image.sectors->size() * RawSectorSize);
    };
    auto original = fixture(0xDF8);
    const auto source = Source(original);
    const auto viewOf = [&](const Bytes &bytes) {
            Ketchup::CopyImage map(original.size());
        map.AppendLiteral(bytes);
        return DiscView(std::move(map), source);
    };
    Require(viewOf(original).RequireAlignedResources() == 2, "Aligned rd/nd archives were not validated");
    const auto bad = fixture(0xDF6);
    const size_t alignedSize = ((8 + 0xDF6 + 4) & ~size_t{3});
    const auto badSize = Resources::Read(bad,
        (32 + alignedSize / PayloadSize) * RawSectorSize + PayloadOffset + alignedSize % PayloadSize);
    const auto destination = uint32_t{0x800F3EC8} - ((badSize + 3) & ~uint32_t{3});
    Require(badSize == 0x0CFC0073 && destination == 0x73133E54
        && (destination & 0x1FFFFFFF) == 0x13133E54, "Misaligned fixture did not reproduce the live crash values");
    for (bool warm : {false, true})
    {
        Ketchup::CopyImage map(original.size());
        map.AppendLiteral(bad);
        if (warm) map = CopyImage::Decode(map.Encode(Sha256Of(original)), Sha256Of(original), original.size());
        try { DiscView(std::move(map), source).RequireAlignedResources(); }
        catch (const std::invalid_argument &error)
        {
            const std::string message = error.what();
            Require(message.find("stage 'a', rd tag 0") != std::string::npos
                && message.find("0xe1d2/0x6b") != std::string::npos
                && message.find("size 0xdf6") != std::string::npos, "Archive rejection lost resource context");
            continue;
        }
        throw std::runtime_error("Misaligned resident archive was accepted");
    }
    auto broken = original;
    const auto raw = [](uint32_t lba, size_t offset) { return lba * RawSectorSize + PayloadOffset + offset; };
    for (uint32_t size : {0u, 1u, 2u, 3u, 0x100000u})
    {
        KetchupSourceTests::Put(broken, raw(39, 4), size);
        Reject([&] { viewOf(broken).RequireAlignedResources(); });
    }
    broken = original;
    KetchupSourceTests::Put(broken, raw(31, 2), 0x7FFF, 2);
    Reject([&] { viewOf(broken).RequireAlignedResources(); });
    broken = original;
    KetchupSourceTests::Put(broken, raw(30, 0), UINT32_MAX);
    Reject([&] { viewOf(broken).RequireAlignedResources(); });
    broken = original;
    broken[raw(42, 8)] = 0;
    Reject([&] { viewOf(broken).RequireAlignedResources(); });
    broken = original;
    constexpr std::array<unsigned char, 8> alternateOrder {'a','b','s','t',0,0,0,0};
    std::copy(alternateOrder.begin(), alternateOrder.end(), broken.begin() + raw(42, 0));
    Require(viewOf(broken).RequireAlignedResources() == 2, "Disc-2 order manifest was mistaken for a binary stage");
    broken = original;
    std::copy_n(original.begin() + 38 * RawSectorSize, 3 * RawSectorSize,
        broken.begin() + 110 * RawSectorSize);
    KetchupSourceTests::Put(broken, raw(30, 24), 80);
    Require(viewOf(broken).RequireAlignedResources() == 2, "Stage relocation outside its ISO file was rejected");
    KetchupSourceTests::Put(broken, raw(30, 24), UINT32_MAX);
    Reject([&] { viewOf(broken).RequireAlignedResources(); });
    for (char mode : {'r', 'n', 'c'})
    {
        const bool cached = mode == 'c';
        broken = original;
        const auto good = ModelFixture(false), badModel = ModelFixture(true);
        if (cached)
        {
            std::fill_n(broken.begin() + raw(38, 4), 32, uint8_t{0});
            Resources::Put(broken, raw(38, 4), 0x1234, 2);
            broken[raw(38, 6)] = 'c'; broken[raw(38, 7)] = 'k';
            broken[raw(38, 14)] = 'c'; broken[raw(38, 15)] = 0xFF;
            Resources::Put(broken, raw(38, 16), static_cast<uint32_t>(good.size()));
            broken[raw(38, 22)] = 's'; broken[raw(38, 23)] = 'e';
            Resources::Put(broken, raw(38, 24), 4);
        }
        else
        {
            broken[raw(38, 6)] = static_cast<unsigned char>(mode);
            Resources::Put(broken, raw(39, 0), 0x006B1234);
            Resources::Put(broken, raw(38, 8), static_cast<uint32_t>(8 + good.size()));
            Resources::Put(broken, raw(39, 4), static_cast<uint32_t>(good.size()));
        }
        const auto start = raw(39, cached ? 0 : 8);
        std::copy(good.begin(), good.end(), broken.begin() + start);
        Require(viewOf(broken).RequireAlignedResources() == (cached ? 1u : 2u),
            "Valid normal/cache KMD was rejected");
        std::copy(badModel.begin(), badModel.end(), broken.begin() + start);
        for (bool warm : {false, true})
        {
            Ketchup::CopyImage map(original.size());
            map.AppendLiteral(broken);
            if (warm) map = CopyImage::Decode(map.Encode(Sha256Of(original)), Sha256Of(original), original.size());
            try { DiscView(std::move(map), source).RequireAlignedResources(); }
            catch (const std::invalid_argument &error)
            {
                const std::string message = error.what();
                Require(message.find(std::string(1, mode) + (cached ? "k tag 0" : "d tag 0")) != std::string::npos
                    && message.find("KMD key 0x1234: object 0:") != std::string::npos
                    && message.find("offset 0x7a") != std::string::npos,
                    "KMD rejection lost stage/tag/key/object/table context");
                continue;
            }
            throw std::runtime_error("Unaligned normal/cache KMD was accepted");
        }
        if (cached)
        {
            std::copy(good.begin(), good.end(), broken.begin() + start + 2);
            Resources::Put(broken, raw(38, 8), 2);
            Resources::Put(broken, raw(38, 16), static_cast<uint32_t>(good.size() + 2));
            Reject([&] { viewOf(broken).RequireAlignedResources(); });
        }
    }
}

static void DiscTests()
{
    Bytes original(8 * RawSectorSize, 0x11);
    const auto source = Source(original);
    auto make = [&] {
            Ketchup::CopyImage map(original.size());
        map.AppendSource(0, original.size());
        return map;
    };
    Reject([&] { Ketchup::CopyImage map(original.size()); map.AppendSource(0, original.size() - 1);
        DiscView view(std::move(map), source); });
    {
        auto map = make();
        map.AppendLiteral(Bytes(RawSectorSize, 0));
        DiscView view(std::move(map), source);
        DiscView::Buffers buffers;
        const std::array<unsigned char, RawSectorSize> blank {};
        Require(view.Read(0, 8, blank, {}, buffers) != nullptr && view.Read(1, 9, blank, {}, buffers) == nullptr,
            "Virtual padding read or view EOF failed");
    }
    Reject([&] { auto map = make(); map.AppendLiteral(Bytes(RawSectorSize, 1));
        DiscView view(std::move(map), source); });
    auto changed = original;
    changed[2 * RawSectorSize + PayloadOffset + 7] = 0x22;
    changed[2 * RawSectorSize + 5] = 0x23;
        Ketchup::CopyImage map(original.size());
    map.AppendLiteral(changed);
    DiscView view(std::move(map), source);
    const auto boot = view.BootWrites(2 * RawSectorSize + PayloadOffset, RawSectorSize);
    Require(boot.ByteCount() == 1, "Raw headers/parity entered boot RAM writes");
    std::array<unsigned char, RawSectorSize> native;
    source.Read(2 * RawSectorSize, native);
    native[PayloadOffset + 7] = 0x33;
    native[PayloadOffset + 8] = 0x44;
    native[PayloadOffset + 9] = 0x66;
    SectorBuilder overlay;
    overlay.AddRaw(2 * RawSectorSize + PayloadOffset + 8, Bytes{0x55});
    DiscView::Buffers storage;
    auto *first = view.Read(3, 2, native, overlay.Finish(), storage);
    Require(first[PayloadOffset + 7] == 0x22 && first[PayloadOffset + 8] == 0x55
        && first[PayloadOffset + 9] == 0x66,
        "Whole-disc official/selected overlay order failed");
    Require(view.Read(3, 2, native, overlay.Finish(), storage) == first,
        "Repeated native sector read changed the returned cache slot");
    for (uint32_t sector : {3u,4u,5u})
    {
        source.Read(uint64_t{sector} * RawSectorSize, native);
        Require(view.Read(sector - 3, sector, native, {}, storage) != first,
            "Four-slot read lifetime was shortened");
    }
    Require(first[PayloadOffset + 8] == 0x55, "Earlier returned sector changed before slot reuse");
    source.Read(6 * RawSectorSize, native);
    Require(view.Read(3, 6, native, {}, storage) == first, "Native-selected slot was not reused");
    const auto saved = storage.bytes[3];
    { DiscView replacement(make(), source); }
    Require(storage.bytes[3] == saved, "View destruction invalidated disc-owned output buffers");
    Reject([&] { view.Read(4, 0, native, {}, storage); });
    bool mirrored = false;
    Require(boot.ForEachNativeBlock([&](uint64_t offset, std::span<const unsigned char> bytes) {
        mirrored = offset == 2 * RawSectorSize + PayloadOffset + 7 && bytes.size() == 1 && bytes[0] == 0x22;
        return mirrored;
    }) && mirrored, "Changed executable payload did not reach the native-block RAM mirror bridge");
    Reject([&] { view.BootWrites(original.size(), 1); });

    KetchupSourceTests::Image iso;
    iso.Directory(21, {KetchupSourceTests::Record(21, 2048, std::string(1, '\0'), true),
        KetchupSourceTests::Record(20, 2048, std::string(1, '\1'), true),
        KetchupSourceTests::Record(30, 20 * 2048, "STAGE.DIR;1", false),
        KetchupSourceTests::Record(110, 2048, "BOOT.EXE;1", false)});
    Bytes raw;
    for (const auto &sector : *iso.sectors) raw.insert(raw.end(), sector.begin(), sector.end());
    const auto isoSource = Source(raw);
    Ketchup::CopyImage isoMap(raw.size());
    isoMap.AppendSource(0, raw.size());
    DiscView isoView(std::move(isoMap), isoSource);
    isoView.RequireUnmovedBoot("BOOT.EXE;1");
    Reject([&] { isoView.RequireUnmovedBoot("MISSING;1"); });
    for (const auto &[lba, size] : {std::pair{111u, 2048u}, std::pair{110u, 4096u}})
    {
        iso.Directory(21, {KetchupSourceTests::Record(21, 2048, std::string(1, '\0'), true),
            KetchupSourceTests::Record(20, 2048, std::string(1, '\1'), true),
            KetchupSourceTests::Record(30, 20 * 2048, "STAGE.DIR;1", false),
            KetchupSourceTests::Record(lba, size, "BOOT.EXE;1", false)});
        Bytes modified;
        for (const auto &sector : *iso.sectors) modified.insert(modified.end(), sector.begin(), sector.end());
        Ketchup::CopyImage modifiedMap(raw.size());
        modifiedMap.AppendLiteral(modified);
        DiscView modifiedView(std::move(modifiedMap), isoSource);
        Reject([&] { modifiedView.RequireUnmovedBoot("BOOT.EXE;1"); });
    }
}

static void PersistentCacheTests()
{
    struct Directory
    {
        std::filesystem::path path = std::filesystem::temp_directory_path()
            / ("ketchup-copy-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
        Directory()
        {
            Require(std::filesystem::create_directory(path), "Cannot create isolated copy-cache test directory");
        }
        ~Directory()
        {
            for (const auto &name : {L"disc.ktcopy", L"disc.ktcopy.pending"})
            {
                std::error_code error;
                std::filesystem::remove(path / name, error);
                if (error) std::cerr << "Copy-cache file cleanup failed: " << error.message() << "\n";
            }
            std::error_code error;
            std::filesystem::remove(path, error);
            if (error) std::cerr << "Copy-cache directory cleanup failed: " << error.message() << "\n";
        }
    } directory;
    const Bytes original(1024, 0x33);
    const auto source = Source(original);
    const auto key = Sha256Of(original);
        Ketchup::CopyImage map(original.size());
    map.AppendSource(256, 512);
    map.AppendLiteral(Bytes{1,2,3});
    const auto encoded = map.Encode(key);
    const auto path = directory.path / L"disc.ktcopy";
    const auto pending = directory.path / L"disc.ktcopy.pending";
    bool cleanupOk = true;
    const auto cleanup = [&](DWORD) { cleanupOk = false; };
    WriteNewFile(path, encoded, cleanup);
    const auto warm = CopyImage::Decode(Packages::ReadBytes(path), key, original.size());
    Bytes actual(static_cast<size_t>(warm.Size()));
    warm.Read(source, 0, actual);
    Bytes expected(512, 0x33);
    expected.insert(expected.end(), {1,2,3});
    Require(actual == expected, "Persistent warm copy-cache changed output");
    const auto rejectIo = [&](auto action) {
        bool rejected = false;
        try { action(); }
        catch (const std::runtime_error &) { rejected = true; }
        Require(rejected, "Copy-cache output/pending collision was accepted");
    };
    rejectIo([&] { WriteNewFile(path, encoded, cleanup); });
    Require(cleanupOk && !std::filesystem::exists(pending) && Packages::ReadBytes(path) == encoded,
        "Existing copy-cache was overwritten or failed publication leaked a pending file");
    WriteNewFile(pending, Bytes{9}, cleanup);
    rejectIo([&] { WriteNewFile(path, encoded, cleanup); });
    Require(cleanupOk && Packages::ReadBytes(pending) == Bytes{9} && Packages::ReadBytes(path) == encoded,
        "Pending collision removed or modified existing files");
}

int wmain(int argc, wchar_t **argv)
{
    try
    {
        if (argc == 7 || argc == 8)
        {
            // File-backed oracle mode: container, track offset, sectors, SHA-256, patch, target.
            const auto offset = std::stoull(argv[2], nullptr, 0);
            const auto sectors = std::stoul(argv[3]);
            const std::wstring wideHash(argv[4]);
            std::string sourceHash;
            for (const auto digit : wideHash)
            {
                Require(digit <= 127, "Non-ASCII source hash");
                sourceHash.push_back(static_cast<char>(digit));
            }
            VerifiedRawImage file(argv[1], sourceHash, offset, sectors);
            const PatchSource source {uint64_t{sectors} * RawSectorSize,
                [&](uint64_t at, std::span<unsigned char> bytes) { file.ReadBytes(at, bytes); }};
            const auto patch = Packages::ReadBytes(argv[5]);
            const auto image = DecodeDiscXdelta(patch, source, DiscXdeltaChecksum::WashedPsx);
            const auto key = Sha256Of(patch);
            const auto cache = image.Encode(key);
            const auto restored = CopyImage::Decode(cache, key, source.size);
            DiscView runtime(restored, source);
            runtime.RequireUnmovedBoot(offset ? "SLPM_862.48;1" : "SLPM_862.47;1");
            if (argc == 8)
            {
                Require(std::wstring_view(argv[7]) == L"--reject-archives", "Unknown oracle-mode option");
                try { runtime.RequireAlignedResources(); }
                catch (const std::invalid_argument &error)
                {
                    std::cout << "Archive rejected before publication: " << error.what() << "\n";
                    return 0;
                }
                throw std::runtime_error("Expected malformed real archive was accepted");
            }
            const auto archives = runtime.RequireAlignedResources();
            const auto targetArgument = std::filesystem::path(argv[6]).string();
            const bool byHash = targetArgument.starts_with("sha256:");
            const auto expectedHash = byHash ? NormalizeSha256(targetArgument.substr(7)) : std::string{};
            std::ifstream oracle;
            if (!byHash)
            {
                oracle.open(argv[6], std::ios::binary | std::ios::ate);
                Require(oracle && static_cast<uint64_t>(oracle.tellg()) == image.Size(), "Oracle size mismatch");
                oracle.seekg(0);
            }
            std::array<unsigned char, DeltaBufferSize> actual, expected, cached;
            Sha256Hasher hash;
            for (uint64_t at = 0; at < image.Size();)
            {
                const auto count = static_cast<size_t>((std::min)(uint64_t{actual.size()}, image.Size() - at));
                image.Read(source, at, std::span(actual).first(count));
                restored.Read(source, at, std::span(cached).first(count));
                Require(std::equal(cached.begin(), cached.begin() + count, actual.begin()), "Cache bytes differ");
                if (!byHash)
                {
                    oracle.read(reinterpret_cast<char *>(expected.data()), count);
                    Require(oracle && std::equal(actual.begin(), actual.begin() + count, expected.begin()),
                        "Oracle bytes differ");
                }
                hash.Update(std::span(actual).first(count));
                at += count;
            }
            DiscView::Buffers buffers;
            std::array<unsigned char, RawSectorSize> expectedSector;
            std::array<unsigned char, RawSectorSize> nativeSector {};
            for (uint32_t sector = 0; sector < image.Size() / RawSectorSize; ++sector)
            {
                restored.Read(source, uint64_t{sector} * RawSectorSize, expectedSector);
                if (sector < sectors) source.Read(uint64_t{sector} * RawSectorSize, nativeSector);
                const auto *actualSector = runtime.Read(sector % 4, sector, nativeSector, {}, buffers);
                Require(actualSector
                    && std::equal(expectedSector.begin(), expectedSector.end(), actualSector),
                    "Native runtime sector view differs from oracle");
            }
            const auto digest = hash.Finish();
            Require(!byHash || digest == expectedHash, "Reconstruction differs from recorded oracle SHA-256");
            std::cout << "Oracle matched " << image.Size() << " bytes; " << image.ExtentCount()
                << " extents, " << image.LiteralBytes() << " literal bytes, " << cache.size()
                << " cache bytes; " << archives << " aligned archives; SHA-256 " << digest << "\n";
            return 0;
        }
        Require(argc == 1, "Unexpected test arguments");
        Tests();
        DiscTests();
        ModelTests();
        ArchiveTests();
        PersistentCacheTests();
        std::cout << "Copy-image checks passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << "\n";
        return 1;
    }
}

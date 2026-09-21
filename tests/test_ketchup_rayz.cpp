#include "ketchup_rayz_rom.h"
#include "ketchup_arcade_host.h"
#include "ketchup_gdarius_rom.h"
#include "ketchup_darius_rom.h"
#include "ketchup_night_strikers_arcade_rom.h"
#include "ketchup_gradius_arcade_rom.h"
#include "ketchup_contra_arcade_rom.h"
#include "ketchup_dominus_arcade_rom.h"
#include "ketchup_embedded_image.h"
#include "ketchup_cartridge_fixture.h"
#include <iostream>

using namespace Ketchup;
namespace Rayz = Ketchup::Rayz;
using Rayz::Bytes;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    throw std::runtime_error("Invalid Rayz transaction accepted");
}

static Packages::Inputs Inputs(const Rayz::Title &title, const Rayz::Regions &source,
    const std::vector<std::pair<std::string, Rayz::Regions>> &edits)
{
    std::vector<Packages::Package> packages;
    std::map<std::filesystem::path, Bytes> assets;
    const auto identity = Rayz::Identity(title);
    for (const auto &[id, targets] : edits)
    {
        Packages::Json resources = Packages::Json::array();
        for (const auto &[name, target] : targets)
        {
            const auto patch = KetchupCartridgeTests::Bps(source.at(name), target, [](size_t at) { return at; });
            const auto file = name + ".bps";
            const auto manifest = std::filesystem::absolute(id) / L"ketchup.json";
            assets.emplace(Packages::AssetPath(manifest, file), patch);
            resources.push_back({{"path", "/" + name}, {"patches", {
                {{"format", "bps"}, {"file", file}, {"sha256", Sha256Of(patch)}}}}});
        }
        const Packages::Json json {
            {"version", 1}, {"id", id}, {"mod_version", "1"}, {"enabled", true},
            {"target", {{"backend", "arcade-roms"}, {"game", title.game},
                {"source_sha256", identity}, {"baseline_sha256", identity}}},
            {"requires", Packages::Json::array()}, {"patches", Packages::Json::array()}, {"resources", resources}
        };
        const auto text = json.dump();
        packages.push_back(Packages::Parse(
            std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()),
            std::filesystem::absolute(id) / L"ketchup.json"));
    }
    return Packages::Load(std::move(packages), {"arcade-roms", std::string(title.game), identity, identity},
        [&](const auto &path) { return assets.at(path); });
}

struct Fixture
{
    Rayz::Regions source;
    std::array<std::string, 3> hashes;
    std::array<Rayz::Region, 3> regions;
    Rayz::Title title {"TEST", "rayforce-arcade", "f3", regions};

    Fixture()
    {
        const std::array<std::string_view, 3> names {"cpu.bin", "sub.bin", "pcm.bin"};
        for (size_t i = 0; i < names.size(); ++i)
        {
            Bytes bytes(64 >> i);
            for (size_t at = 0; at < bytes.size(); ++at) bytes[at] = static_cast<unsigned char>(at * 11 + i);
            hashes[i] = Sha256Of(bytes);
            regions[i] = {names[i], hashes[i], bytes.size(), i == 0 ? Rayz::Cpu::M68020
                : i == 1 ? Rayz::Cpu::M68k : Rayz::Cpu::Count};
            source.emplace(names[i], std::move(bytes));
        }
    }
};

static void Write(const std::filesystem::path &path, const Bytes &bytes)
{
    std::ofstream output(path, std::ios::binary);
    if (!output.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot write Rayz test output");
}

struct Temporary
{
    std::filesystem::path path = std::filesystem::current_path()
        / ("mgsm2fix-rayz-" + std::to_string(GetCurrentProcessId()));
    Temporary()
    {
        Require(!std::filesystem::exists(path), "Rayz fixture directory already exists");
        std::filesystem::create_directory(path);
    }
    ~Temporary()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
        if (error) { std::cerr << "Rayz fixture cleanup failed: " << error.message() << '\n'; std::terminate(); }
    }
};

static void TestTransactions()
{
    Fixture fixture;
    auto a = fixture.source.at("cpu.bin"), b = a, conflict = a;
    a[3] ^= 1; b[5] ^= 1; conflict[3] ^= 2;
    const auto inputs = Inputs(fixture.title, fixture.source,
        {{"a", {{"cpu.bin", a}}}, {"b", {{"cpu.bin", b}}}});
    auto expected = fixture.source;
    expected["cpu.bin"][3] = a[3]; expected["cpu.bin"][5] = b[5];
    Require(Rayz::Unpack(fixture.title, Rayz::Compile(inputs, fixture.title, fixture.source)) == expected,
        "Region-local BPS composition lost independent edits or changed another region");
    Reject([&] {
        Rayz::Compile(Inputs(fixture.title, fixture.source,
            {{"a", {{"cpu.bin", a}}}, {"conflict", {{"cpu.bin", conflict}}}}), fixture.title, fixture.source);
    });
    auto grown = a; grown.push_back(0);
    auto shrunk = a; shrunk.pop_back();
    for (const auto &invalid : {grown, shrunk})
        Reject([&] {
            Rayz::Compile(Inputs(fixture.title, fixture.source, {{"size", {{"cpu.bin", invalid}}}}),
                fixture.title, fixture.source);
        });
    auto badSource = fixture.source; badSource["sub.bin"][0] ^= 1;
    Reject([&] { Rayz::Compile(inputs, fixture.title, badSource); });
    badSource.erase("sub.bin");
    Reject([&] { Rayz::Compile(inputs, fixture.title, badSource); });
    auto badInputs = inputs;
    badInputs.packages[0].bundleResources[0].path = "/arch";
    Reject([&] { Rayz::Compile(badInputs, fixture.title, fixture.source); });
    badInputs = inputs;
    badInputs.packages[0].bundleResources[0].growth = Packages::BundleGrowth::DawnLatin12;
    Reject([&] { Rayz::Compile(badInputs, fixture.title, fixture.source); });
    badInputs = inputs;
    badInputs.packages[0].backend = "ds-files";
    Reject([&] { Rayz::Compile(badInputs, fixture.title, fixture.source); });

    Temporary temporary;
    const auto cleanup = [](DWORD) { throw std::runtime_error("Cache cleanup failed"); };
    size_t coldPolicyChecks = 0;
    const auto cold = Rayz::BuildOrLoad(inputs, fixture.title, fixture.source, temporary.path, cleanup,
        [&](const Rayz::Regions &output) {
            ++coldPolicyChecks;
            Require(output == expected, "Cold policy received a different region output");
        });
    const auto warm = Rayz::BuildOrLoad(inputs, fixture.title, fixture.source, temporary.path, cleanup);
    Require(!cold.hit && warm.hit && coldPolicyChecks == 1 && cold.regions == expected && warm.regions == expected
        && cold.generic[0] && !cold.generic[1] && !cold.generic[2],
        "Cold/warm region publication or code CPU selection changed");
    const auto primaryPath = std::filesystem::directory_iterator(temporary.path)->path();
    const auto originalCache = Packages::ReadBytes(primaryPath);
    size_t offset = 136;
    for (const auto &region : fixture.title.regions)
    {
        if (region.name != "cpu.bin")
        {
            auto tampered = originalCache;
            tampered.at(offset) ^= 1;
            const auto digest = Sha256Of(std::span(tampered).subspan(136));
            std::copy(digest.begin(), digest.end(), tampered.begin() + 72);
            Write(primaryPath, tampered);
            Reject([&] { Rayz::BuildOrLoad(inputs, fixture.title, fixture.source, temporary.path, cleanup); });
            Write(primaryPath, originalCache);
            auto wrongSource = fixture.source;
            wrongSource.at(std::string(region.name))[0] ^= 1;
            Reject([&] { Rayz::BuildOrLoad(inputs, fixture.title, wrongSource, temporary.path, cleanup); });
        }
        offset += region.bytes;
    }
    size_t policyChecks = 0;
    const auto checked = Rayz::BuildOrLoad(inputs, fixture.title, fixture.source, temporary.path, cleanup,
        [&](const Rayz::Regions &output) {
            ++policyChecks;
            Require(output == expected, "Warm backend policy received a different region output");
        });
    Require(checked.hit && policyChecks == 1 && checked.regions == expected,
        "Warm cache skipped backend policy or changed validated publication");
    Reject([&] {
        Rayz::BuildOrLoad(inputs, fixture.title, fixture.source, temporary.path, cleanup,
            [](const Rayz::Regions &) { throw std::invalid_argument("Rejected by backend policy"); });
    });
    Require(Packages::ReadBytes(primaryPath) == originalCache, "Rejected warm policy rewrote its cache");
    const auto noop = Rayz::BuildOrLoad(
        Inputs(fixture.title, fixture.source, {{"noop", {{"cpu.bin", fixture.source.at("cpu.bin")}}}}),
        fixture.title, fixture.source, temporary.path, cleanup);
    Require(std::none_of(noop.generic.begin(), noop.generic.end(), [](bool value) { return value; }),
        "No-op code patch disabled native acceleration");
    auto sound = fixture.source.at("sub.bin"); sound[4] ^= 1;
    const auto sub = Rayz::BuildOrLoad(Inputs(fixture.title, fixture.source, {{"sound", {{"sub.bin", sound}}}}),
        fixture.title, fixture.source, temporary.path, cleanup);
    Require(!sub.generic[0] && sub.generic[1], "Sound program patch changed the main CPU policy");
    const auto path = std::filesystem::directory_iterator(temporary.path)->path();
    auto cache = Packages::ReadBytes(path); cache.back() ^= 1; Write(path, cache);
    Reject([&] {
        // Validate whichever of the three independently keyed transactions was damaged.
        for (const auto &candidate : {inputs,
            Inputs(fixture.title, fixture.source, {{"noop", {{"cpu.bin", fixture.source.at("cpu.bin")}}}}),
            Inputs(fixture.title, fixture.source, {{"sound", {{"sub.bin", sound}}}})})
            Rayz::BuildOrLoad(candidate, fixture.title, fixture.source, temporary.path, cleanup);
    });
}

static void TestExecutionLifetime()
{
    Arcade::ExecutionPolicy policy;
    int affected = 0, peer = 0, untouched = 0, calls = 0;
    policy.Set(&affected, true);
    policy.Set(&peer, true);
    for (size_t reset = 0; reset < 4; ++reset)
    {
        policy.WithAcceleration(&affected, [&] { ++calls; });
        Require(policy.WithAcceleration(&affected, [&]() -> const void * { ++calls; return &affected; }) == nullptr,
            "Reset/cache invalidation reinstalled an affected CPU accelerator");
    }
    Require(calls == 0, "A dependency accelerator escaped the generic CPU policy");
    policy.WithAcceleration(&untouched, [&] { ++calls; });
    Require(calls == 1, "Unselected native CPU acceleration was disabled");
    policy.DestroyCpu(&affected, [&] {
        policy.WithAcceleration(&affected, [&] { ++calls; });
        Require(calls == 2, "CPU policy survived into native destruction/address reuse");
        policy.WithAcceleration(&peer, [&] { ++calls; });
        Require(calls == 2, "Destroying one CPU cleared its live peer's generic execution policy");
    });
    policy.WithAcceleration(&affected, [&] { ++calls; });
    Require(calls == 3, "A reused CPU address inherited generic execution");
    policy.Set(&affected, true);
    policy.Set(&affected, false);
    policy.WithAcceleration(&affected, [&] { ++calls; });
    Require(calls == 4, "No-op publication did not restore original acceleration eligibility");
    policy.DestroyCpu(&peer, [] {});
    policy.WithAcceleration(&peer, [&] { ++calls; });
    Require(calls == 5, "A reused peer CPU address inherited generic execution");
}

static void TestStoredArchive()
{
    Fixture fixture;
    auto output = fixture.source;
    output["cpu.bin"][3] ^= 1;
    const std::vector<Rayz::ArchiveMember> members {
        {"arch", {'f', '3'}}, {"cpu.bin", {}}, {"pcm.bin", {}}, {"sub.bin", {}},
        {"tr01.opus", {1, 3, 5, 7}}, {"tr02.opus", {2, 4, 6}}, {"metadata/", {}}
    };
    const auto zip = Rayz::StoredArchive(fixture.title, output, members);
    const auto number = [&](size_t at, size_t size) {
        Require(at <= zip.size() && size <= zip.size() - at, "Truncated ZIP field");
        uint32_t value = 0;
        for (size_t i = 0; i < size; ++i) value |= uint32_t(zip[at + i]) << (8 * i);
        return value;
    };
    size_t at = 0;
    std::vector<size_t> offsets;
    for (const auto &entry : members)
    {
        offsets.push_back(at);
        const auto &expected = output.contains(entry.name) ? output.at(entry.name) : entry.bytes;
        Require(number(at, 4) == 0x04034B50 && number(at + 6, 2) == 0 && number(at + 8, 2) == 0
            && number(at + 18, 4) == expected.size() && number(at + 22, 4) == expected.size()
            && number(at + 14, 4) == Crc32(expected), "Stored ZIP local header, length or CRC changed");
        const auto nameSize = number(at + 26, 2), extra = number(at + 28, 2);
        Require(nameSize == entry.name.size() && extra == 0
            && std::string(zip.begin() + at + 30, zip.begin() + at + 30 + nameSize) == entry.name,
            "F3 publication lost original archive ordering");
        at += 30 + nameSize;
        Require(expected.size() <= zip.size() - at
            && std::equal(expected.begin(), expected.end(), zip.begin() + at),
            "F3 publication dropped or changed a track/metadata member or ROM edit");
        at += expected.size();
    }
    const auto index = at;
    for (size_t i = 0; i < members.size(); ++i)
    {
        Require(number(at, 4) == 0x02014B50 && number(at + 42, 4) == offsets[i]
            && number(at + 28, 2) == members[i].name.size(), "ZIP central directory offset changed");
        at += 46 + members[i].name.size();
    }
    Require(number(at, 4) == 0x06054B50 && number(at + 8, 2) == members.size()
        && number(at + 10, 2) == members.size() && number(at + 12, 4) == at - index
        && number(at + 16, 4) == index && at + 22 == zip.size(), "ZIP termination/count changed");
    auto invalid = members; invalid.erase(invalid.begin() + 1);
    Reject([&] { Rayz::StoredArchive(fixture.title, output, invalid); });
    invalid = members; invalid.push_back({"cpu.bin", {}});
    Reject([&] { Rayz::StoredArchive(fixture.title, output, invalid); });
}

static void TestCreationOwnership()
{
    int machine = 0, creates = 0, destroys = 0, rejects = 0;
    const auto create = [&]() -> void * { ++creates; return &machine; };
    const auto destroy = [&](void *owned) { Require(owned == &machine, "Wrong native owner destroyed"); ++destroys; };
    const auto reject = [&](const char *) { ++rejects; };
    Require(Arcade::FinishCreation(create(), [] { return false; }, destroy, reject) == nullptr
        && creates == 1 && destroys == 1 && rejects == 1,
        "Failed F3 import exposed a mixed machine or retried creation");
    Require(Arcade::FinishCreation(create(), [] { return true; }, destroy, reject) == &machine
        && creates == 2 && destroys == 1 && rejects == 1,
        "Complete publication lost native ownership");
    Require(Arcade::FinishCreation(nullptr, [] { return true; }, destroy, reject) == nullptr
        && destroys == 1 && rejects == 2, "Null native creation was destroyed or silently accepted");
}

static int Proof(std::string_view name, const std::filesystem::path &directory, std::string_view requested = {})
{
    const Arcade::Title *title = nullptr;
    const GradiusArcade::Profile *gradius = nullptr;
    bool night = false;
    size_t darius = Ketchup::Darius::Titles.size();
    for (const auto &item : Rayz::Titles) if (item.directory == name) title = &item;
    for (const auto &item : GDarius::ArcadeTitles) if (item.directory == name) title = &item;
    for (const auto &item : NightArcade::Profiles)
        if (item.title.directory == name) { title = &item.title; night = true; }
    for (const auto &item : GradiusArcade::Profiles)
        if (item.title.directory == name) { title = &item.title; gradius = &item; }
    for (const auto &item : ContraArcade::Profiles) if (item.title.directory == name) title = &item.title;
    if (DominusArcade::Title.directory == name) title = &DominusArcade::Title;
    for (size_t i = 0; i < Ketchup::Darius::Titles.size(); ++i)
        if (Ketchup::Darius::Titles[i].directory == name)
        {
            title = &Ketchup::Darius::Titles[i];
            darius = i;
        }
    if (!title) throw std::invalid_argument("Unknown arcade proof title");
    Rayz::Regions source;
    for (const auto &region : title->regions)
        source.emplace(region.name, Packages::ReadBytes(directory / region.name, region.bytes));
    Rayz::CheckSources(*title, source);
    const auto resource = requested.empty() ? (night ? std::string("main.bin") : source.begin()->first)
        : std::string(requested);
    auto target = source.at(resource);
    target[std::min(size_t{0x11000}, target.size() - 1)] ^= 1;
    const auto inputs = Inputs(*title, source, {{"proof", {{resource, target}}}});
    const auto cache = directory / (sizeof(void *) == 8 ? L"cache-x64" : L"cache-win32");
    const auto cleanup = [](DWORD) { throw std::runtime_error("Proof cache cleanup failed"); };
    const auto policy = [&](const Rayz::Regions &output) {
        if (night) NightArcade::CheckOutput(*title, source, output);
        if (gradius) GradiusArcade::CheckOutput(*gradius, source, output);
    };
    const auto cold = Rayz::BuildOrLoad(inputs, *title, source, cache, cleanup, policy);
    const auto warm = Rayz::BuildOrLoad(inputs, *title, source, cache, cleanup, policy);
    Require(!cold.hit && warm.hit && cold.regions == warm.regions && cold.regions.at(resource) == target,
        "Real-source cold/warm cache proof failed");
    for (const auto &[region, bytes] : source)
        if (region != resource) Require(warm.regions.at(region) == bytes, "Proof changed an unrelated region");
    const auto filename = std::string(sizeof(void *) == 8 ? "output-x64" : "output-win32")
        + (requested.empty() ? ".bin" : "-" + resource);
    Write(directory / filename, Rayz::Pack(*title, warm.regions));
    if (name == "RayForce\\ARCADERF" || name == "DariusGaiden\\F3")
    {
        std::vector<Rayz::ArchiveMember> members;
        const auto index = directory / L"archive-members.json";
        if (std::filesystem::exists(index))
            for (const auto &entry : Packages::Json::parse(Packages::ReadBytes(index)))
            {
                const auto member = entry.get<std::string>();
                members.push_back({member, source.contains(member) ? Bytes {}
                    : Packages::ReadBytes(directory / member)});
            }
        Write(directory / L"published.zip", Rayz::StoredArchive(*title, warm.regions, members));
    }
    std::array<bool, Arcade::CpuCount> expectedGeneric {};
    const auto edited = std::find_if(title->regions.begin(), title->regions.end(),
        [&](const auto &region) { return region.name == resource; });
    Require(edited != title->regions.end(), "Proof did not select a known region");
    if (edited->cpu != Arcade::Cpu::Count) expectedGeneric[static_cast<size_t>(edited->cpu)] = true;
    Require(warm.generic == expectedGeneric, "Real code edit selected the wrong generic CPU policy");
    if (gradius)
    {
        Require(GradiusArcade::SoundChanged(*gradius, source, warm.regions)
            == (gradius->family < 4 && resource == "sound.bin"), "Real-source Gradius Z80 policy changed");
        Require(GradiusArcade::ColdBoot(*gradius, warm)
            == (gradius->family < 2 && edited->cpu == Arcade::Cpu::M68k), "Real-source Gradius cold-boot policy changed");
    }
    if (darius < Ketchup::Darius::Gaiden)
    {
        Rayz::Regions native;
        Ketchup::Darius::Buffers buffers;
        for (const auto &[region, bytes] : source)
        {
            const auto [entry, inserted] = native.emplace(region, Ketchup::Darius::SwapWords(bytes));
            Require(inserted, "Duplicate proof native region");
            buffers.emplace(region, std::span(entry->second));
        }
        Ketchup::Darius::Publish(*title, Ketchup::Darius::ExtraInfo[darius], warm.regions,
            Arcade::Targets(inputs, *title), buffers);
        for (const auto &[region, bytes] : warm.regions)
            Require(native.at(region) == Ketchup::Darius::SwapWords(bytes),
                "Real-source native word-order publication differs");
    }
    std::cout << name << " identity " << Rayz::Identity(*title) << "; region " << resource
        << "; patch " << inputs.assets.begin()->second.size() << " bytes; output "
        << Sha256Of(Rayz::Pack(*title, warm.regions)) << '\n';
    return 0;
}

static void TestEmbeddedOwnership()
{
    Bytes program {1, 2, 3, 4}, samples {5, 6, 7, 8};
    const auto originalProgram = program, originalSamples = samples;
    EmbeddedImage::View view({{program, program}, {samples, samples}});
    const auto write = [](std::span<const EmbeddedImage::Change> changes) {
        for (const auto &change : changes)
            std::copy(change.replacement.begin(), change.replacement.end(), change.destination.begin());
    };
    view.Select({{1, {9, 8, 7, 6}}}, write);
    int owner = 0;
    view.Attach(&owner);
    int other = 0;
    view.DestroyOwner(&other, [] {}, write);
    Require(samples == Bytes({9, 8, 7, 6}), "Unrelated destruction restored a live borrowed ROM view");
    Reject([&] { view.Select({{0, {4, 3, 2, 1}}}, write); });
    Require(view.DestroyOwner(&owner, [&] {
        Require(samples == Bytes({9, 8, 7, 6}), "Borrowed sample ROM restored before native destruction finished");
        return 17;
    }, write) == 17, "Native owner destruction result changed");
    Require(samples == originalSamples && program == originalProgram, "ROM view leaked into a later native title");
    bool refused = false;
    try
    {
        view.Select({{0, {4, 3, 2, 1}}}, [](auto) {
            throw std::system_error(ERROR_ACCESS_DENIED, std::system_category(), "ROM page lease acquisition failed");
        });
    }
    catch (const std::system_error &error) { refused = error.code().value() == ERROR_ACCESS_DENIED; }
    Require(refused, "ROM page lease failure was not propagated");
    view.Select({}, write);
    Require(program == originalProgram, "Failed ROM publication changed tracked baseline state");
    Reject([&] { view.Select({{0, {1}}, {1, {4, 3, 2, 1}}}, write); });
    Require(samples == originalSamples, "Invalid source geometry partially published ROM data");
    program[0] ^= 1;
    Reject([&] { view.Select({{1, {4, 3, 2, 1}}}, write); });
    Require(samples == originalSamples, "Foreign source mutation exposed a partial ROM view");
}

static void TestImageProtection()
{
    struct Mapping
    {
        HANDLE file = INVALID_HANDLE_VALUE, mapping = nullptr;
        void *base = nullptr;
        ~Mapping()
        {
            if (base) UnmapViewOfFile(base);
            if (mapping) CloseHandle(mapping);
            if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        }
    } mapped;
    wchar_t path[MAX_PATH];
    const auto length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    Require(length && length < MAX_PATH, "Could not resolve native test image");
    mapped.file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    Require(mapped.file != INVALID_HANDLE_VALUE, "Could not open native test image");
    mapped.mapping = CreateFileMappingW(mapped.file, nullptr, PAGE_READONLY | SEC_IMAGE, 0, 0, nullptr);
    Require(mapped.mapping != nullptr, "Could not map native test image");
    mapped.base = MapViewOfFile(mapped.mapping, FILE_MAP_READ, 0, 0, 0);
    Require(mapped.base != nullptr, "Could not access native test image");
    auto *base = static_cast<unsigned char *>(mapped.base);
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    const auto *section = IMAGE_FIRST_SECTION(nt);
    const IMAGE_SECTION_HEADER *data = nullptr, *code = nullptr;
    for (size_t i = 0; i < nt->FileHeader.NumberOfSections; ++i)
    {
        if (!std::memcmp(section[i].Name, ".rdata", 6)) data = &section[i];
        if (!std::memcmp(section[i].Name, ".text", 5)) code = &section[i];
    }
    Require(data && code && data->Misc.VirtualSize > 8192, "Native test image lacks required mapped sections");
    auto destination = std::span(base + data->VirtualAddress, size_t{8192});
    Bytes original(destination.begin(), destination.end()), replacement = original;
    replacement[4096] ^= 1;
    const EmbeddedImage::Change change {destination, original, replacement};
    const auto fatal = [](DWORD) { throw std::runtime_error("Native ROM page protection restoration failed"); };
    MEMORY_BASIC_INFORMATION before {}, after {};
    Require(VirtualQuery(destination.data(), &before, sizeof(before)) != 0, "Could not inspect mapped data protection");
    EmbeddedImage::WriteProtected(std::span(&change, 1), mapped.base, fatal);
    Require(std::equal(replacement.begin(), replacement.end(), destination.begin()), "Mapped image ROM write failed");
    Require(VirtualQuery(destination.data(), &after, sizeof(after)) != 0 && before.Protect == after.Protect,
        "Mapped image data protection was not restored");
    auto executable = std::span(base + code->VirtualAddress, size_t{16});
    Bytes codeOriginal(executable.begin(), executable.end()), codeOutput = codeOriginal;
    codeOutput[0] ^= 1;
    const std::array invalid {EmbeddedImage::Change {destination, replacement, original},
        EmbeddedImage::Change {executable, codeOriginal, codeOutput}};
    Reject([&] { EmbeddedImage::WriteProtected(invalid, mapped.base, fatal); });
    Require(std::equal(replacement.begin(), replacement.end(), destination.begin()),
        "Executable-range rejection partially restored ROM data");
    const EmbeddedImage::Change restore {destination, replacement, original};
    EmbeddedImage::WriteProtected(std::span(&restore, 1), mapped.base, fatal);
    Bytes privateData {1, 2}, privateOriginal = privateData, privateOutput {3, 4};
    const EmbeddedImage::Change privateChange {privateData, privateOriginal, privateOutput};
    Reject([&] { EmbeddedImage::WriteProtected(std::span(&privateChange, 1), mapped.base, fatal); });
    Require(privateData == privateOriginal, "Non-image rejection mutated a private allocation");
}

static void TestNightPolicy()
{
    for (const auto arch : {"nightstr", "spacegun", "opwolf", "opthunder"})
    {
        Arcade::Regions source {{"main.bin", Bytes(arch == std::string_view("opwolf") ? 262144 : 524288, 0x31)}};
        if (arch == std::string_view("opthunder"))
        {
            source.emplace("sprites.bin", Bytes(2097152, 0));
            source.emplace("sprite-map.bin", Bytes {0xFF, 0x7F, 0xFF, 0xFF});
        }
        std::vector<std::string> hashes;
        std::vector<Arcade::Region> regions;
        hashes.reserve(source.size());
        for (const auto &[name, bytes] : source)
        {
            hashes.push_back(Sha256Of(bytes));
            regions.push_back({name, hashes.back(), bytes.size()});
        }
        const Arcade::Title title {"TEST", "test", arch, regions};
        auto output = source;
        output["main.bin"][0x11000] ^= 1;
        NightArcade::CheckOutput(title, source, output);
        const std::vector<size_t> reserved = arch == std::string_view("opwolf")
            ? std::vector<size_t> {0x1134, 0x1137, 0xBB66, 0xBB6B, 0x3FFAF, 0x3FFB1, 0x3FFB5, 0x3FFFF}
            : arch == std::string_view("opthunder") ? std::vector<size_t> {0x3FFFE, 0x3FFFF}
            : std::vector<size_t> {0x7FFFE, 0x7FFFF};
        for (const auto at : reserved)
        {
            auto conflict = source;
            conflict["main.bin"][at] ^= 1;
            Reject([&] { NightArcade::CheckOutput(title, source, conflict); });
        }
        if (arch == std::string_view("opthunder"))
        {
            output["main.bin"][0x7FFFF] ^= 1;
            NightArcade::CheckOutput(title, source, output);
            output["sprite-map.bin"][0] = 0;
            output["sprite-map.bin"][1] = 0x80;
            Reject([&] { NightArcade::CheckOutput(title, source, output); });
        }
        if (arch == std::string_view("opwolf"))
        {
            for (const size_t at : {0x3FFAE, 0x3FFB0, 0x3FFB4, 0x3FFFE}) output["main.bin"][at] ^= 1;
            NightArcade::CheckOutput(title, source, output);
        }
    }
    Fixture fixture;
    auto output = fixture.source;
    output["cpu.bin"][3] ^= 1;
    const auto inputs = Inputs(fixture.title, fixture.source, {{"policy", {{"cpu.bin", output.at("cpu.bin")}}}});
    Temporary temporary;
    const auto cleanup = [](DWORD) {};
    const auto rejectOutput = [](const Arcade::Regions &) { throw std::invalid_argument("Rejected native output policy"); };
    Reject([&] { Arcade::BuildOrLoad(inputs, fixture.title, fixture.source, temporary.path, cleanup, rejectOutput); });
    Require(std::filesystem::is_empty(temporary.path), "Rejected native output was persisted to the cache");
    Arcade::BuildOrLoad(inputs, fixture.title, fixture.source, temporary.path, cleanup);
    Reject([&] { Arcade::BuildOrLoad(inputs, fixture.title, fixture.source, temporary.path, cleanup, rejectOutput); });
    Reject([] { NightArcade::Route("opwolf", 4); });
}

static void TestClassicPublication()
{
    Fixture fixture;
    fixture.title.arch = "darius";
    auto output = fixture.source;
    output["cpu.bin"][3] ^= 1;
    Rayz::Regions native;
    Ketchup::Darius::Buffers buffers;
    for (const auto &[region, bytes] : fixture.source)
    {
        const auto [entry, inserted] = native.emplace(region, Ketchup::Darius::SwapWords(bytes));
        Require(inserted, "Duplicate native fixture region");
        buffers.emplace(region, std::span(entry->second));
    }
    Ketchup::Darius::Publish(fixture.title, 0, output, {"/cpu.bin"}, buffers);
    Require(native.at("cpu.bin") == Ketchup::Darius::SwapWords(output.at("cpu.bin"))
        && native.at("sub.bin") == Ketchup::Darius::SwapWords(fixture.source.at("sub.bin")),
        "Classic publication lost native word order or changed an unselected program");
    native["cpu.bin"][2] ^= 1;
    native["sub.bin"][0] ^= 1;
    const auto before = native;
    Reject([&] { Ketchup::Darius::Publish(fixture.title, 0, output, {"/cpu.bin"}, buffers); });
    Require(native == before, "Invalid native source exposed a partially published classic board");
}

static void TestGradiusPublication()
{
    for (const auto &profile : GradiusArcade::Profiles)
    {
        if (profile.family >= GradiusArcade::Copies.size()) continue;
        Arcade::Regions regions;
        std::map<uintptr_t, Bytes> native;
        for (const auto &mirror : GradiusArcade::Copies[profile.family])
        {
            Bytes bytes(32);
            for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = static_cast<unsigned char>(i * 3);
            regions.emplace(mirror.name, bytes);
            if (mirror.swapped)
                for (size_t i = 0; i < bytes.size(); i += 2) std::swap(bytes[i], bytes[i + 1]);
            native.emplace(mirror.rva, std::move(bytes));
        }
        const auto read = [&](uintptr_t rva, size_t) { return std::span<const unsigned char>(native.at(rva)); };
        GradiusArcade::CheckCopies(profile, regions, read);
        if (profile.family == 0 && profile.extraInfo == 1)
        {
            GradiusArcade::CheckCopies(profile, {}, [](uintptr_t, size_t) -> std::span<const unsigned char> {
                throw std::runtime_error("Bubble System consulted an unused ROM copy");
            });
        }
        else
        {
            native.begin()->second[3] ^= 1;
            Reject([&] { GradiusArcade::CheckCopies(profile, regions, read); });
            native.begin()->second[3] ^= 1;
            native.begin()->second.pop_back();
            Reject([&] { GradiusArcade::CheckCopies(profile, regions, read); });
        }
    }
    Arcade::Prepared prepared {};
    for (const auto &profile : GradiusArcade::Profiles)
    {
        Arcade::Regions source, output;
        if (profile.family < 4) source.emplace("sound.bin", Bytes {1, 2});
        output = source;
        Require(!GradiusArcade::SoundChanged(profile, source, output), "Unchanged sound selected generic Z80");
        if (profile.family < 4)
        {
            output["sound.bin"][0] ^= 1;
            Require(GradiusArcade::SoundChanged(profile, source, output), "Sound program edit retained native shortcuts");
        }
        prepared.generic.fill(false);
        Require(!GradiusArcade::ColdBoot(profile, prepared), "No-op package discarded a native startup state");
        prepared.generic[static_cast<size_t>(Arcade::Cpu::M68k)] = true;
        Require(GradiusArcade::ColdBoot(profile, prepared) == (profile.family < 2),
            "Program modification selected the wrong quick-start-state policy");
    }
    const Arcade::Regions program {{"main.bin", Bytes(65536, 0x31)}};
    const auto hash = Sha256Of(program.at("main.bin"));
    const std::array region {Arcade::Region {"main.bin", hash, 65536, Arcade::Cpu::M68k}};
    for (int mode = 0; mode < 4; ++mode)
    {
        auto profile = GradiusArcade::Profiles[GradiusArcade::Route(1, mode)];
        profile.title = {"TEST", "test-gradius2", "gradius2", region};
        auto output = program;
        output["main.bin"][0x1100] ^= 1;
        GradiusArcade::CheckOutput(profile, program, output);
        for (const size_t at : {0x18F2, 0x18F3, 0x193C, 0x193D, 0x1B80, 0x1B81,
            0xFC36, 0xFC37, 0xFC46, 0xFC47})
        {
            output = program;
            output["main.bin"][at] ^= 1;
            if (mode == 3 || (mode == 0 ? at >= 0xFC46 : at == 0xFC36 || at == 0xFC37))
                GradiusArcade::CheckOutput(profile, program, output);
            else Reject([&] { GradiusArcade::CheckOutput(profile, program, output); });
        }
        if (mode == 0)
        {
            output = program;
            output["main.bin"][0x18F2] ^= 1;
            const auto fixupInputs = Inputs(profile.title, program, {{"fixup", {{"main.bin", output.at("main.bin")}}}});
            Temporary temporary;
            const auto cleanup = [](DWORD) { throw std::runtime_error("Gradius policy cache cleanup failed"); };
            const auto policy = [&](const Arcade::Regions &bytes) { GradiusArcade::CheckOutput(profile, program, bytes); };
            Reject([&] { Arcade::BuildOrLoad(fixupInputs, profile.title, program, temporary.path, cleanup, policy); });
            Require(std::filesystem::is_empty(temporary.path), "Gradius native fixup conflict entered the cache");
            Arcade::BuildOrLoad(fixupInputs, profile.title, program, temporary.path, cleanup);
            Reject([&] { Arcade::BuildOrLoad(fixupInputs, profile.title, program, temporary.path, cleanup, policy); });
        }
    }
    Reject([] { GradiusArcade::Route(0, 5); });
    const auto &converted = GradiusArcade::Profiles[GradiusArcade::Route(5, 0)].title;
    Arcade::Regions fake {{"main.bin", Bytes {1, 2}}};
    const auto inputs = Inputs(converted, fake, {{"invalid", {{"main.bin", Bytes {2, 1}}}}});
    Reject([&] { Arcade::Targets(inputs, converted); });
    const auto &bubble = GradiusArcade::Profiles[GradiusArcade::Route(0, 1)].title;
    Reject([&] { Arcade::Targets(Inputs(bubble, fake, {{"invalid", {{"main.bin", Bytes {2, 1}}}}}), bubble); });
}

static void TestContraBindings()
{
    constexpr uintptr_t base = 0x14000000;
    std::array<uintptr_t, ContraArcade::Sources.size()> sources;
    for (size_t i = 0; i < sources.size(); ++i)
        sources[i] = base + ContraArcade::Sources[i].rva + 0x10000;
    for (const auto &profile : ContraArcade::Profiles)
    {
        const auto address = [&](size_t i) { return sources[profile.mapping[i].source]; };
        const auto size = ContraArcade::Sources[profile.mapping[0].source].bytes;
        ContraArcade::Bindings native {address(0), profile.family ? address(0) + 0x8000 : address(1),
            address(0), address(profile.family ? 1 : 2)};
        if (profile.family)
        {
            native.pcm = address(2);
            native.tiles = address(3);
            native.sprites = address(4);
            native.pcmSize = 0x80000;
            native.tilesSize = native.spritesSize = 0x100000;
        }
        for (size_t offset = 0; offset < size; offset += 0x2000)
        {
            native.bank = native.main + offset;
            ContraArcade::CheckBindings(profile, sources, native);
        }
        const auto valid = native;
        for (const auto offset : {uintptr_t {1}, uintptr_t {size}, UINTPTR_MAX})
        {
            native.bank = native.main + offset;
            Reject([&] { ContraArcade::CheckBindings(profile, sources, native); });
        }
        native = valid;
        for (const auto member : {&ContraArcade::Bindings::main, &ContraArcade::Bindings::fixed,
            &ContraArcade::Bindings::sound})
        {
            native.*member += 0x2000;
            Reject([&] { ContraArcade::CheckBindings(profile, sources, native); });
            native = valid;
        }
        if (profile.family)
        {
            for (const auto member : {&ContraArcade::Bindings::pcm, &ContraArcade::Bindings::tiles,
                &ContraArcade::Bindings::sprites, &ContraArcade::Bindings::soundCallback})
            {
                ++(native.*member);
                Reject([&] { ContraArcade::CheckBindings(profile, sources, native); });
                native = valid;
            }
            for (const auto member : {&ContraArcade::Bindings::pcmSize, &ContraArcade::Bindings::tilesSize,
                &ContraArcade::Bindings::spritesSize})
            {
                --(native.*member);
                Reject([&] { ContraArcade::CheckBindings(profile, sources, native); });
                native = valid;
            }
        }
    }
    Reject([] { ContraArcade::Route(0, 3); });
    Reject([] { ContraArcade::Route(1, 2); });
    const auto &profile = ContraArcade::Profiles[0];
    Arcade::Regions fake {{"main.bin", Bytes {1, 2}}};
    Reject([&] { Arcade::Targets(Inputs(profile.title, fake, {{"split", {{"main.bin", Bytes {2, 1}}}}}),
        profile.title); });
}

static void TestContraNativeGuards()
{
    const ContraArcade::Source entry {0x100, 8, {}};
    const std::array<uint32_t, 1> relocations {0x102};
    const Bytes original {1, 2, 0x34, 0x12, 0x40, 0, 7, 8};
    for (const auto base : {uint32_t {0x400000}, uint32_t {0x14000000}, uint32_t {0x10000}})
    {
        auto loaded = original;
        uint32_t address;
        std::memcpy(&address, loaded.data() + 2, 4);
        address += base - uint32_t {0x400000};
        std::memcpy(loaded.data() + 2, &address, 4);
        Require(ContraArcade::NativeDigest(entry, loaded, relocations, base) == Sha256Of(original),
            "ASLR changed a Contra full-function guard");
        loaded[7] ^= 1;
        Require(ContraArcade::NativeDigest(entry, loaded, relocations, base) != Sha256Of(original),
            "Contra native guard accepted a changed instruction");
    }
    Reject([&] { ContraArcade::NativeDigest(entry, Bytes(7), relocations, 0x400000); });
    for (const auto offset : {uint32_t {0xFF}, uint32_t {0x105}})
    {
        const std::array<uint32_t, 1> split {offset};
        Reject([&] { ContraArcade::NativeDigest(entry, original, split, 0x400000); });
    }
}

static int ContraNativeProof(const std::filesystem::path &directory)
{
    for (const auto &entry : ContraArcade::NativeEntries)
    {
        const auto original = Packages::ReadBytes(directory / (std::to_string(entry.rva) + ".bin"), entry.bytes);
        for (const auto base : {uint32_t {0x400000}, uint32_t {0x14000000}, uint32_t {0x10000}})
        {
            auto loaded = original;
            for (const auto rva : ContraArcade::NativeRelocations)
            {
                if (rva < entry.rva || rva >= entry.rva + entry.bytes) continue;
                Require(entry.rva + entry.bytes - rva >= 4, "Proof guard splits a host relocation");
                uint32_t address;
                std::memcpy(&address, loaded.data() + rva - entry.rva, 4);
                address += base - uint32_t {0x400000};
                std::memcpy(loaded.data() + rva - entry.rva, &address, 4);
                Require(address != 0, "Invalid native proof address");
            }
            Require(ContraArcade::NativeDigest(entry, loaded, ContraArcade::NativeRelocations, base) == entry.sha256,
                "Actual-source Contra native ASLR guard failed");
        }
    }
    std::cout << "Contra native guards passed at three image bases\n";
    return 0;
}

static void TestDominusOwnership()
{
    for (const uint64_t base : {0x180000000ULL, 0x7FFB12340000ULL, 0x10000000ULL})
    {
        DominusArcade::Descriptor native {6, 0, 0x200000000, 1};
        std::array<uint64_t, DominusArcade::Callbacks.size()> callbacks;
        for (size_t i = 0; i < DominusArcade::Callbacks.size(); ++i)
            native[i + 4] = callbacks[i] = base + DominusArcade::Callbacks[i] + 0x2000;
        const auto selected = DominusArcade::Redirect(native, callbacks, 0x1234, 0x5678);
        Require(selected[4] == 0x1234 && selected[5] == 0x5678, "Dominus owner callbacks were not replaced");
        for (size_t i = 0; i < native.size(); ++i)
        {
            if (i != 4 && i != 5)
                Require(selected[i] == native[i], "Dominus changed a non-owning callback or descriptor field");
            auto invalid = native;
            invalid[i] ^= 1;
            Reject([&] { DominusArcade::Redirect(invalid, callbacks, 0x1234, 0x5678); });
        }
        Reject([&] { DominusArcade::Redirect(std::span(native).first(11), callbacks, 0x1234, 0x5678); });
        Reject([&] { DominusArcade::Redirect(native, callbacks, 0, 0x5678); });
        std::array<uintptr_t, DominusArcade::Sources.size()> sources;
        for (size_t i = 0; i < sources.size(); ++i)
            sources[i] = static_cast<uintptr_t>(base + DominusArcade::Sources[i].rva + 0x4000);
        DominusArcade::Bindings bound {sources[1], sources[0], sources[2], sources[5], 0, 0, 0x80000};
        for (uint32_t bank = 0; bank < 16; ++bank)
        {
            bound.bankIndex = bank;
            bound.bank = sources[0] + uint64_t {bank} * 0x2000;
            DominusArcade::CheckBindings(sources, bound);
        }
        const auto valid = bound;
        for (const auto member : {&DominusArcade::Bindings::fixed, &DominusArcade::Bindings::bank,
            &DominusArcade::Bindings::sound, &DominusArcade::Bindings::pcm, &DominusArcade::Bindings::soundCallback})
        {
            ++(bound.*member);
            Reject([&] { DominusArcade::CheckBindings(sources, bound); });
            bound = valid;
        }
        bound.bankIndex = 16;
        bound.bank = sources[0] + 0x20000;
        Reject([&] { DominusArcade::CheckBindings(sources, bound); });
        bound = valid;
        --bound.pcmSize;
        Reject([&] { DominusArcade::CheckBindings(sources, bound); });
    }
}

static int DominusNativeProof(const std::filesystem::path &directory)
{
    using Guards = std::pair<std::string_view, std::span<const DominusArcade::Source>>;
    for (const auto &[part, entries] : std::array {
        Guards {"host", DominusArcade::HostEntries}, Guards {"integration", DominusArcade::IntegrationEntries},
        Guards {"arcade", DominusArcade::ModuleEntries}})
        for (const auto &entry : entries)
        {
            const auto bytes = Packages::ReadBytes(directory / part / (std::to_string(entry.rva) + ".bin"), entry.bytes);
            Require(Sha256Of(bytes) == entry.sha256, "Actual Dominus function guard did not match the complete PE bytes");
        }
    std::cout << "Dominus complete native guards passed\n";
    return 0;
}

static void TestNativeFixupProtection()
{
    Rayz::Regions source {{"main.bin", Bytes(524288, 0x31)}};
    const auto hash = Sha256Of(source.at("main.bin"));
    const std::array regions {Arcade::Region {"main.bin", hash, 524288, Arcade::Cpu::M68k}};
    const Arcade::Title title {"TEST", "darius-ii-arcade-v2", "darius2", regions};
    for (const int mode : {0, 1, 2, 3, 5})
    {
        auto native = Ketchup::Darius::SwapWords(source.at("main.bin"));
        auto output = source;
        output["main.bin"][0x11000] ^= 1;
        Ketchup::Darius::Publish(title, mode, output, {"/main.bin"}, {{"main.bin", std::span(native)}});
        Require(native == Ketchup::Darius::SwapWords(output.at("main.bin")),
            "Safe Darius II program edit was not published");
        for (const auto &[offset, length] : Ketchup::Darius::NativeFixups(mode))
            for (const auto byte : {offset, offset + length - 1})
            {
                native = Ketchup::Darius::SwapWords(source.at("main.bin"));
                auto conflict = source;
                conflict["main.bin"][byte] ^= 1;
                const auto before = native;
                Reject([&] { Ketchup::Darius::Publish(title, mode, conflict, {"/main.bin"},
                    {{"main.bin", std::span(native)}}); });
                Require(native == before, "Native boot-fixup conflict changed the retained program");
            }
    }
    Reject([&] { Ketchup::Darius::Route("darius2", 4); });
    Reject([&] { Ketchup::Darius::Route("darius", 5); });
}

int main(int argc, char **argv)
{
    try
    {
        if ((argc == 4 || argc == 5) && std::string_view(argv[1]) == "--proof")
            return Proof(argv[2], argv[3], argc == 5 ? argv[4] : std::string_view {});
        if (argc == 3 && std::string_view(argv[1]) == "--contra-guards") return ContraNativeProof(argv[2]);
        if (argc == 3 && std::string_view(argv[1]) == "--dominus-guards") return DominusNativeProof(argv[2]);
        TestDominusOwnership();
        TestContraBindings();
        TestContraNativeGuards();
        TestTransactions();
        TestStoredArchive();
        TestExecutionLifetime();
        TestCreationOwnership();
        TestClassicPublication();
        TestNativeFixupProtection();
        TestEmbeddedOwnership();
        TestImageProtection();
        TestNightPolicy();
        TestGradiusPublication();
        Require(GDarius::ArcadeRoute(GDarius::ArcadeArchiveHashes[0], 0) == 0
            && GDarius::ArcadeRoute(GDarius::ArcadeArchiveHashes[1], 0) == 1
            && GDarius::ArcadeRoute(GDarius::ArcadeArchiveHashes[0], 2) == 2,
            "Arcade source identity or exhibition selection crossed native routes");
        Reject([] { GDarius::ArcadeRoute(GDarius::ArcadeArchiveHashes[1], 2); });
        Reject([] { GDarius::ArcadeRoute(std::string(64, '0'), 0); });
        Reject([] { GDarius::ArcadeRoute(GDarius::ArcadeArchiveHashes[0], 3); });
        std::cout << "Arcade region composition, output policies, mapped ROM ownership/protection and CPU lifetimes passed\n";
        return 0;
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}

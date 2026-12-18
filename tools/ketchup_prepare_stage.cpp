#include "ketchup_image.h"
#include "ketchup_ppf_write.h"
#include "ketchup_inventory.h"
#include "ketchup_output.h"
#include "ketchup_resource.h"
#include "ketchup_growth_fixture.h"
#include "ketchup_png.h"
#include "ketchup_recipe.h"
#include "ketchup_package.h"
#include "ketchup_legacy.h"
#include "ketchup_package_export.h"

#include <fstream>
#include <charconv>
#include <iostream>
#include <memory>
#include <optional>

using namespace Ketchup;
using Authoring::SelectorText;

static std::vector<unsigned char> ReadFileBytes(const std::filesystem::path &path,
    std::streamoff limit = 256 * 1024 * 1024)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open input: " + path.string());
    const auto size = file.tellg();
    if (size < 0 || size > limit)
        throw std::invalid_argument("Invalid or excessive input size: " + path.string());
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot read input: " + path.string());
    return bytes;
}

static uint64_t Number(const wchar_t *argument)
{
    std::string text;
    for (const auto *p = argument; *p; ++p)
    {
        if (*p < L'0' || *p > L'9') throw std::invalid_argument("Numeric arguments must be decimal integers");
        text.push_back(static_cast<char>(*p));
    }
    uint64_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
        throw std::invalid_argument("Invalid decimal integer");
    return value;
}

static std::string Ascii(std::wstring_view text)
{
    std::string result;
    for (const auto c : text)
    {
        if (c > 127) throw std::invalid_argument("Resource selectors and hashes must be ASCII");
        result.push_back(static_cast<char>(c));
    }
    return result;
}

static Resources::DarSelector Selector(const wchar_t *argument)
{
    return Authoring::ParseSelector(Ascii(argument));
}

int wmain(int argc, wchar_t **argv)
{
    if (argc < 5)
    {
        std::cerr << "Usage: ketchup_prepare_stage IMAGE.bin EXPECTED_SHA256 STAGE OUTPUT\n"
            "       [--replacement STAGE.bin | --compose | --g02-preope]\n"
            "       [--patch SELECTED.ppf ... | --inventory SNAPSHOT.ppf]\n"
            "       [--image-offset BYTES] [--image-sectors COUNT]\n"
            "       [--list-dar | --export-resource | --export-png | --resource ASSET.pcx/ASSET.k/ASSET.bin | --resource-png ASSET.png]\n"
            "       [--dar-entry TAG:HHHH.TYPE] [--expect-resource-sha256 SHA256]\n"
            "       [--recipe BUILD.json] (use '-' as STAGE; pins the selected baseline)\n"
            "       [--packages DIRECTORY] (use '-' as STAGE and --inventory; offline package verification/export)\n"
            "       [--legacy MOD.xdelta --legacy MOD.ppf ...] (may combine with --packages; Integral story discs)\n"
            "       [--legacy-group ID] (subsequent PPFs form one ordered mod; '-' resets)\n"
            "       [--export-package DIRECTORY] (with --legacy only; writes and re-verifies an equivalent ketchup.json)\n"
            "Use '-' as OUTPUT for --list-dar; --export-resource writes raw bytes; --export-png writes an indexed PNG.\n"
            "Select only one operation; without one, prepare a strict unchanged-stage relocation.\n"
            "Import/export require --dar-entry; import also requires the effective resource hash.\n"
            "No installed files are changed. Include every existing disc patch.\n";
        return 2;
    }
    try
    {
        const std::wstring wideHash(argv[2]), wideStage(argv[3]);
        if (std::any_of(wideHash.begin(), wideHash.end(), [](auto c) { return c > 127; })
            || std::any_of(wideStage.begin(), wideStage.end(), [](auto c) { return c > 127; }))
            throw std::invalid_argument("Hash and stage name must be ASCII");
        std::string hash, name;
        for (const auto c : wideHash) hash.push_back(static_cast<char>(c));
        for (const auto c : wideStage) name.push_back(static_cast<char>(c));
        std::optional<std::filesystem::path> replacement;
        std::optional<std::filesystem::path> resource;
        std::optional<std::filesystem::path> recipePath;
        std::optional<std::filesystem::path> packageRoot;
        std::optional<std::filesystem::path> exportRoot;
        std::vector<Legacy::Input> legacy;
        std::vector<Legacy::Selection> legacySelected;
        std::string legacyGroup;
        std::vector<unsigned char> inventoryBytes;
        std::optional<Resources::DarSelector> selector;
        std::optional<std::string> resourceHash;
        std::optional<uint32_t> imageSectors;
        std::optional<uint64_t> imageOffset;
        std::vector<Ppf3> patches;
        std::vector<std::string> patchHashes;
        const auto addPatch = [&](const std::filesystem::path &path, bool snapshot = false) {
            auto bytes = ReadFileBytes(path);
            patchHashes.push_back(Sha256Of(bytes));
            if (snapshot) inventoryBytes = bytes;
            patches.emplace_back(std::move(bytes));
        };
        bool compose = false, inventory = false, growth = false;
        bool list = false, exportResource = false, exportPng = false, resourcePng = false;
        for (int i = 5; i < argc; ++i)
        {
            const std::wstring option(argv[i]);
            if (option == L"--compose" && !compose)
            {
                compose = true;
                continue;
            }
            if (option == L"--g02-preope" && !growth)
            {
                growth = true;
                continue;
            }
            if (option == L"--list-dar" && !list)
            {
                list = true;
                continue;
            }
            if (option == L"--export-resource" && !exportResource)
            {
                exportResource = true;
                continue;
            }
            if (option == L"--export-png" && !exportPng)
            {
                exportPng = true;
                continue;
            }
            if (++i == argc) throw std::invalid_argument("Missing option argument");
            if (option == L"--patch" && !inventory) addPatch(argv[i]);
            else if (option == L"--inventory" && patches.empty())
            {
                addPatch(argv[i], true);
                const auto description = patches.back().Description();
                if (!description.starts_with(InventoryDescription)
                    || (description[InventoryDescription.size()] != '0'
                        && description[InventoryDescription.size()] != '1'))
                    throw std::invalid_argument("Input is not a native inventory snapshot");
                inventory = true;
            }
            else if (option == L"--replacement" && !replacement) replacement = argv[i];
            else if (option == L"--recipe" && !recipePath) recipePath = argv[i];
            else if (option == L"--packages" && !packageRoot) packageRoot = argv[i];
            else if (option == L"--export-package" && !exportRoot) exportRoot = argv[i];
            else if (option == L"--legacy-group")
            {
                legacyGroup = Ascii(argv[i]);
                if (legacyGroup == "-") legacyGroup.clear();
                else if (!Packages::ValidId(legacyGroup)) throw std::invalid_argument("Invalid legacy group id");
            }
            else if (option == L"--legacy")
            {
                const std::filesystem::path path(argv[i]);
                auto ext = path.extension().wstring();
                for (auto &c : ext) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
                if (ext != L".ppf" && ext != L".xdelta" && ext != L".xdelta3" && ext != L".vcdiff")
                    throw std::invalid_argument("--legacy accepts only whole-disc xdelta and PPF3");
                legacySelected.push_back({ext == L".ppf" ? PatchFormat::Ppf3 : PatchFormat::Xdelta,
                    path, {}, legacyGroup});
            }
            else if ((option == L"--resource" || option == L"--resource-png") && !resource)
            {
                resource = argv[i];
                resourcePng = option == L"--resource-png";
            }
            else if (option == L"--dar-entry" && !selector) selector = Selector(argv[i]);
            else if (option == L"--expect-resource-sha256" && !resourceHash)
                resourceHash = NormalizeSha256(Ascii(argv[i]));
            else if (option == L"--image-offset" && !imageOffset) imageOffset = Number(argv[i]);
            else if (option == L"--image-sectors" && !imageSectors)
            {
                const auto count = Number(argv[i]);
                if (count > UINT32_MAX) throw std::out_of_range("Image sector count is too large");
                imageSectors = static_cast<uint32_t>(count);
            }
            else throw std::invalid_argument("Unknown or repeated option");
        }
        if (!legacySelected.empty()) legacy = Legacy::LoadSelections(legacySelected);
        if (compose && replacement)
            throw std::invalid_argument("--compose relocates the exact effective stage; it cannot rebuild a replacement");
        if (growth && (compose || replacement || name != "preope"))
            throw std::invalid_argument("--g02-preope requires preope without --compose or --replacement");
        if (static_cast<unsigned>(compose) + static_cast<unsigned>(growth)
            + static_cast<unsigned>(replacement.has_value()) + static_cast<unsigned>(resource.has_value())
            + static_cast<unsigned>(list) + static_cast<unsigned>(exportResource) + static_cast<unsigned>(exportPng)
            + static_cast<unsigned>(recipePath.has_value())
            + static_cast<unsigned>(packageRoot.has_value() || !legacy.empty()) > 1)
            throw std::invalid_argument("Select only one preparation/list/export operation");
        if ((resource.has_value() || exportResource || exportPng) != selector.has_value())
            throw std::invalid_argument("Resource import/export requires --dar-entry, which is invalid for other operations");
        if (resource.has_value() != resourceHash.has_value())
            throw std::invalid_argument("Resource import requires --expect-resource-sha256, which is invalid for other operations");
        if ((resourcePng || exportPng) && selector->entry.extension != 'p')
            throw std::invalid_argument("PNG conversion supports only PCX 'p' resources");
        if (list != (std::wstring_view(argv[4]) == L"-"))
            throw std::invalid_argument("Only --list-dar uses '-' as its OUTPUT");
        if ((recipePath.has_value() || packageRoot.has_value() || !legacy.empty()) != (name == "-"))
            throw std::invalid_argument("Only --recipe/--packages/--legacy use '-' as their STAGE");
        if ((packageRoot || !legacy.empty()) && !inventory)
            throw std::invalid_argument("Offline package/legacy builds require one complete --inventory baseline");
        if (exportRoot && (legacySelected.empty() || packageRoot))
            throw std::invalid_argument("--export-package requires --legacy without --packages");
        std::optional<Authoring::BuildRecipe> recipe;
        if (recipePath)
        {
            recipe = Authoring::ParseRecipe(ReadFileBytes(*recipePath, 1024 * 1024), *recipePath);
            recipe->VerifyBaseline(hash, patchHashes);
        }
        auto image = std::make_shared<VerifiedRawImage>(argv[1], hash, imageOffset.value_or(0), imageSectors);
        StageSource source(image->SectorCount(), [image](uint32_t sector) { return image->Read(sector); }, patches);
        if (!legacy.empty())
        {
            if (std::none_of(MGS1Discs.begin(), MGS1Discs.end(),
                [&](const auto &entry) { return image->Sha256() == entry.hash; }))
                throw std::invalid_argument("Legacy import requires a verified MGS1 collection disc source");
            const RawSectorReader read = [image](uint32_t lba) { return image->Read(lba); };
            Packages::Inputs packages;
            if (packageRoot)
            {
                const auto profile = std::find_if(MGS1Discs.begin(), MGS1Discs.end(),
                    [&](const auto &entry) { return image->Sha256() == entry.hash; });
                packages = Packages::Load(Packages::Discover(*packageRoot),
                    {"psx-disc", profile->game, image->Sha256(), Sha256Of(inventoryBytes)},
                    [](const auto &path) { return Packages::ReadBytes(path); }, UnpatchedInventoryHashes(source.BlockCheck()));
            }
            const auto key = Legacy::Key(legacy, image->Sha256(), inventoryBytes, packages.key);
            const auto inputs = Legacy::Infer(legacy, image->SectorCount(), read, inventoryBytes, key, packages);
            const auto prepared = Packages::Compile(inputs, image->SectorCount(), read, inventoryBytes, source.BlockCheck());
            Packages::Verify(prepared, image->SectorCount(), read, inventoryBytes, source.BlockCheck());
            const auto output = EncodePpf3(prepared.plan, source.BlockCheck());
            if (exportRoot)
            {
                std::set<std::string> groups;
                for (const auto &input : legacy) groups.insert(input.group);
                if (groups.size() != 1 || groups.begin()->empty())
                    throw std::invalid_argument("--export-package requires every legacy input in one --legacy-group");
                const auto profile = std::find_if(MGS1Discs.begin(), MGS1Discs.end(),
                    [&](const auto &entry) { return image->Sha256() == entry.hash; });
                KetchupExport::ExportPackage(*exportRoot, {*groups.begin(), *groups.begin(),
                    "Exported from " + std::to_string(legacy.size()) + " legacy patches.", std::string(profile->game),
                    image->Sha256(), Sha256Of(inventoryBytes)}, inputs, source);
                const auto manifest = *exportRoot / "ketchup.json";
                const auto exported = Packages::Load({Packages::Parse(Packages::ReadBytes(manifest), manifest)},
                    {"psx-disc", profile->game, image->Sha256(), Sha256Of(inventoryBytes)},
                    [](const auto &path) { return Packages::ReadBytes(path); });
                const auto again = Packages::Compile(exported, image->SectorCount(), read, inventoryBytes, source.BlockCheck());
                Packages::Verify(again, image->SectorCount(), read, inventoryBytes, source.BlockCheck());
                if (again.stages != prepared.stages || again.files != prepared.files)
                {
                    for (const auto &[stage, digest] : prepared.stages)
                        if (!again.stages.contains(stage) || again.stages.at(stage) != digest)
                            std::cerr << "Stage differs: " << stage << '\n';
                    throw std::runtime_error("Exported package does not reproduce the legacy stages/files");
                }
                std::cout << "Exported package " << exported.packages.front().resources.size() << " resources, "
                    << exported.packages.front().files.size() << " files; "
                    << (EncodePpf3(again.plan, source.BlockCheck()) == output ? "PPF output identical"
                                                                              : "PPF output differs (same stages/files)")
                    << '\n';
            }
            WriteNewFile(argv[4], output, [](DWORD error) {
                std::cerr << "Could not remove incomplete legacy output, error " << error << '\n';
            });
            std::cout << "Verified source " << image->Sha256() << "\nLegacy import key " << key
                << "\nLegacy inputs: " << legacy.size() << ", packages: " << packages.packages.size()
                << ", inferred resources: " << inputs.packages.front().resources.size()
                << ", whole stages: " << inputs.packages.front().wholeStages.size();
            for (const auto &whole : inputs.packages.front().wholeStages) std::cout << ' ' << whole.stage;
            std::cout << ", rebuilt stages: " << prepared.stages.size() << ", patched ISO files: " << prepared.files.size()
                << "\nAll logical output read-back verified; offline PPF export only. Runtime caches the native plan.\n";
            return 0;
        }
        if (packageRoot)
        {
            const auto profile = std::find_if(MGS1Discs.begin(), MGS1Discs.end(),
                [&](const auto &entry) { return image->Sha256() == entry.hash; });
            if (profile == MGS1Discs.end())
                throw std::invalid_argument("PSX package verification requires a known MGS1 collection disc source");
            const auto inputs = Packages::Load(Packages::Discover(*packageRoot),
                {"psx-disc", profile->game, image->Sha256(), patchHashes.at(0)},
                [](const auto &path) { return Packages::ReadBytes(path); }, UnpatchedInventoryHashes(source.BlockCheck()));
            const RawSectorReader read = [image](uint32_t lba) { return image->Read(lba); };
            const bool rebase = std::any_of(inputs.packages.begin(), inputs.packages.end(),
                [&](const auto &package) { return package.baselineSha256 != Sha256Of(inventoryBytes); });
            const auto key = rebase ? Legacy::Key({}, image->Sha256(), inventoryBytes, inputs.key) : inputs.key;
            const auto inferred = rebase
                ? Legacy::Infer({}, image->SectorCount(), read, inventoryBytes, key, inputs) : inputs;
            const auto prepared = Packages::Compile(inferred, image->SectorCount(), read, inventoryBytes, source.BlockCheck());
            Packages::Verify(prepared, image->SectorCount(), read, inventoryBytes, source.BlockCheck());
            const auto output = EncodePpf3(prepared.plan, source.BlockCheck());
            WriteNewFile(argv[4], output, [](DWORD error) {
                std::cerr << "Could not remove incomplete package output, error " << error << '\n';
            });
            std::cout << "Verified source " << image->Sha256() << "\nPackage baseline SHA-256 " << patchHashes.at(0)
                << "\nPackages: " << inputs.packages.size() << ", rebuilt stages: " << prepared.stages.size()
                << ", patched ISO files: " << prepared.files.size()
                << "\nOutput " << output.size() << " bytes; all package stages/files read-back verified.\n"
                << "Offline export only; runtime packages use a native prepared-plan cache, not this PPF.\n";
            return 0;
        }
        if (list || exportResource || exportPng)
        {
            const Resources::StageResources resources(source.ReadStage(name));
            if (list)
            {
                const auto catalog = resources.Catalog();
                std::cout << "Verified source " << image->Sha256() << "\nStage " << name << '\n';
                for (const auto &entry : catalog)
                    std::cout << SelectorText(entry.selector) << "  " << entry.size << " bytes  " << entry.sha256 << '\n';
            }
            else
            {
                const auto asset = resources.Export(*selector);
                const auto digest = Sha256Of(asset);
                const auto output = exportPng ? PngCodec().Export(asset) : asset;
                WriteNewFile(argv[4], output, [](DWORD error) {
                    std::cerr << "Could not remove incomplete export, error " << error << '\n';
                });
                std::cout << "Verified source " << image->Sha256() << "\nResource "
                    << SelectorText(*selector) << ": " << asset.size() << " bytes, SHA-256 "
                    << digest << (exportPng ? "\nExported indexed PNG; hash identifies the original PCX template.\n"
                        : "\nExported exact effective DAR bytes; source unchanged.\n");
            }
            return 0;
        }
        std::vector<unsigned char> payload;
        std::map<std::string, std::vector<unsigned char>> payloads;
        StageRelocationPlan plan;
        if (recipe)
        {
            auto build = Authoring::PrepareRecipe(*recipe, source, [](const auto &path) { return ReadFileBytes(path); });
            plan = std::move(build.plan);
            payloads = std::move(build.stages);
        }
        else if (resource)
        {
            const auto asset = ReadFileBytes(*resource);
            plan = source.CompileResource(name, [&](std::span<const unsigned char> effective) {
                const Resources::StageResources resources({effective.begin(), effective.end()});
                if (resourcePng)
                {
                    const auto original = resources.Export(*selector);
                    Resources::CheckResourceSha256(original, *resourceHash);
                    const auto replacement = PngCodec().Import(original, asset);
                    payload = resources.Replace(*selector, *resourceHash, replacement);
                }
                else payload = resources.Replace(*selector, *resourceHash, asset);
                return payload;
            });
        }
        else if (growth)
            plan = source.CompileResource(name, [&](std::span<const unsigned char> effective) {
                payload = GrowthFixture::Build(effective);
                return payload;
            });
        else
        {
            payload = replacement ? ReadFileBytes(*replacement) : source.ReadStage(name);
            plan = compose ? source.CompileEffective(name) : source.Compile(name, payload);
        }
        if (!recipe) payloads.emplace(name, std::move(payload));
        const auto output = EncodePpf3(plan.sectors, source.BlockCheck());
        patches.emplace_back(output);
        const StageSource verification(image->SectorCount(),
            [image](uint32_t sector) { return image->Read(sector); }, patches);
        for (const auto &[stage, expected] : payloads)
            if (verification.ReadStage(stage) != expected)
                throw std::runtime_error("Serialized output did not reconstruct stage " + stage);
        WriteNewFile(argv[4], output, [](DWORD error) {
            std::cerr << "Could not remove incomplete output, error " << error << '\n';
        });
        std::cout << "Verified source " << image->Sha256() << '\n';
        size_t index = 0;
        for (const auto &[stage, expected] : payloads)
        {
            const auto &placement = plan.placements.at(index++);
            std::cout << "Stage " << stage << ": LBA " << placement.original.first << " -> "
                << placement.replacement.first << ", " << placement.replacement.count << " sectors\n";
        }
        if (recipe)
            std::cout << "Recipe v1: " << recipe->edits.size() << " resources, " << payloads.size() << " stages\n";
        if (resource)
            std::cout << "Resource " << SelectorText(*selector) << " baseline SHA-256 " << *resourceHash << '\n';
        std::cout << "Output " << output.size() << " bytes; stage read-back verified.\n"
            << "No shifted disc tail or installed-file changes.\n"
            << "Offline preparation only: resource validity, complete official-patch inventory,\n"
            << "native-accelerator compatibility and in-game behavior still require verification.\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << "Preparation failed: " << error.what() << '\n';
        return 1;
    }
}

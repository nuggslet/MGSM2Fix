#pragma once

#include "ketchup_manifest.h"
#include "ketchup_recipe_types.h"
#include "ketchup_patch.h"
#include "ketchup_sha256.h"
#include "ketchup_types.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <utility>

namespace Ketchup
{
    class StageSource;
    struct SourceFile;
} // namespace Ketchup

namespace Ketchup::Packages
{
    using ManifestJson::JsonFields;
    using ManifestJson::JsonText;
    using Json = nlohmann::json;
    inline constexpr size_t AssetLimit = 256 * 1024 * 1024;
    // Explicit file write ranges are cheap reads checked again by the write budget, so they have their own limit.
    inline constexpr size_t WriteRangeLimit = 65536;
    // Bump when preparation or validation changes could invalidate an existing plan.
    inline constexpr std::string_view CompilerVersion = "Ketchup packages psx-disc v6 fixed binary resources";

    std::vector<unsigned char> ReadBytes(const std::filesystem::path & path, size_t limit = AssetLimit);
    bool ValidId(std::string_view id);
    std::filesystem::path AssetPath(const std::filesystem::path & manifest, const std::string & text);
    bool ValidResourcePath(std::string_view path);

    struct BinaryPatch
    {
        PatchFormat format;
        std::filesystem::path file;
        std::string sha256; // Empty when the manifest does not pin the file.
    };

    struct FileEdit
    {
        std::string path, expectedSha256, targetSha256;
        BinaryPatch patch;
        std::vector<RawWriteRange> writeRanges;
        // Internal rebase patches pad short record gaps with source bytes; those bytes are not writes.
        bool sparse = false;
    };

    struct NativeTrapBank
    {
        uint16_t source, target;
    };
    enum class BundleGrowth
    {
        Fixed,
        DawnLatin12
    };

    struct BundleEdit
    {
        std::string path;
        std::vector<BinaryPatch> patches;
        BundleGrowth growth = BundleGrowth::Fixed;
    };

    struct LiteralGlyphEdit
    {
        uint32_t string, character;
        uint16_t glyph;
    };

    struct DawnText
    {
        std::string sourceSha256;
        std::vector<LiteralGlyphEdit> edits;
    };

    // Squirrel script API version a package's "scripts" are written against.
    inline constexpr int ScriptApi = 1;

    struct ScriptFile
    {
        std::filesystem::path file;
        std::string sha256; // Empty when the manifest does not pin the file.
    };

    struct Package
    {
        // Omitted target fields stay empty until Load fills them from the selected folder's target.
        std::string id, name, author, modVersion, backend, game, sourceSha256, baselineSha256, manifestSha256;
        // Mod folder the package was found in, relative to mods\; empty when not discovered.
        std::string folder;
        // The package's own folder; set by DiscoverScripts and DiscoverAssets.
        std::filesystem::path directory;
        bool enabled;
        // Patch files found without a ketchup.json; see Discover.
        bool loose = false;
        std::vector<std::string> dependencies;
        std::vector<BinaryPatch> patches;
        std::vector<Authoring::RecipeEdit> resources;
        std::optional<std::vector<NativeTrapBank>> nativeTrapBanks;
        std::vector<BundleEdit> bundleResources;
        std::optional<DawnText> dsText;
        std::vector<FileEdit> files;
        std::vector<Authoring::WholeStageEdit> wholeStages;
        // Run in the game's Squirrel VM; never part of a backend's image or cache key.
        std::vector<ScriptFile> scripts;
        // Folder of archive asset replacements (json\ and raw\), switched on while its game runs; empty when none.
        std::filesystem::path assets;
        // MGS1 Integral/VR-DISK text extensions, read by MGS1Text::Parse while the game runs.
        std::optional<Json> mgs1Text;
    };

    // Whether a package changes game data, as opposed to only carrying scripts or assets.
    bool HasData(const Package & package);

    BinaryPatch ParseBinaryPatch(
        const Json & patch, const std::filesystem::path & path, std::string_view where = "patch");
    Package Parse(std::span<const unsigned char> bytes, const std::filesystem::path & path);
    std::vector<Package> Select(std::vector<Package> packages);
    // Display label for logs: name (or id), version and author.
    std::string Describe(const Package & package);
    // Each subfolder of `root` with a ketchup.json is a package. With `loosePatches`, for games whose
    // patches apply to one whole image, so is a subfolder of patch files without one, and so are any
    // patch files directly in `root`; either way they apply in file-name order.
    // Packages that only carry scripts or assets are left out; DiscoverScripts and DiscoverAssets find those.
    std::vector<Package> Discover(const std::filesystem::path & root, bool loosePatches = false);
    // The enabled packages in any of `roots` that exist, in dependency order.
    std::vector<Package> DiscoverManifests(std::span<const std::filesystem::path> roots);
    // The enabled packages with scripts in any of `roots` that exist, in dependency order.
    std::vector<Package> DiscoverScripts(std::span<const std::filesystem::path> roots);
    // The enabled packages with assets in any of `roots` that exist, in dependency order.
    std::vector<Package> DiscoverAssets(std::span<const std::filesystem::path> roots);

    struct Inputs
    {
        std::vector<Package> packages;
        std::map<std::filesystem::path, std::vector<unsigned char>> assets;
        std::string key;
    };

    struct Target
    {
        std::string backend, game, sourceSha256, baselineSha256;
    };

    Inputs Load(std::vector<Package> packages, const Target & target,
        const std::function<std::vector<unsigned char>(const std::filesystem::path &)> & read,
        std::span<const std::string> verifiedBaselines = {});

    // Several games can share one mod folder when the collection gives them one internal
    // title. `sharers` lists every such game (backend and game only), including `game`.
    // Keeps the packages for `game`, leaves those naming another sharer for that game,
    // and rejects a package that does not say which of them it is for.
    std::vector<Package> ForGame(std::vector<Package> packages, const Target & game, std::span<const Target> sharers);

    struct Prepared
    {
        SectorPlan plan;
        std::map<std::string, std::string> stages;
        std::map<std::string, std::string> files;
    };

    struct BinaryBudget
    {
        size_t expanded = 0, records = 0;
        void Check(const DecodedPatch & patch, uint64_t imageBytes);
    };

    SectorPlan BinaryWrites(const Inputs & inputs, uint64_t imageBytes, std::span<const unsigned char> block,
        const PatchSource *baseline = nullptr, BinaryBudget *sharedBudget = nullptr);
    std::string FileHash(const StageSource & source, SourceFile file);
    Prepared Compile(const Inputs & inputs, uint32_t geometry, const RawSectorReader & read,
        std::span<const unsigned char> baseline, std::span<const unsigned char> block);
    SectorPlan Verify(const Prepared & prepared, uint32_t geometry, const RawSectorReader & read,
        std::span<const unsigned char> baseline, std::span<const unsigned char> block);
} // namespace Ketchup::Packages

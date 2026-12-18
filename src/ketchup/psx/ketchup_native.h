#pragma once

#include "ketchup_sector.h"
#include "ketchup_official_ram.h"
#include <filesystem>
#include <optional>

namespace Ketchup::Packages
{
    struct Package;
}
namespace Ketchup::Legacy
{
    struct Selection;
}
namespace MGS1Official
{
    struct Record;
}

// MGS1 x64 adapter. No game-owned allocations cross this API.
namespace KetchupNative
{
    void Load();
    const MGS1Official::Record *OfficialPatch(const std::filesystem::path & image, bool ram, uint32_t offset,
        std::optional<std::string_view> file, size_t size);
    // Immutable source access also supports configuration fixes without live v2 hooks.
    Ketchup::RawSector ReadOriginalSector(const std::filesystem::path & image, uint32_t sector);
    bool Begin(std::string ramScope);
    bool HasCompositionBaseline();
    bool RecordOfficialRam(Ketchup::OfficialRamSnapshot snapshot);
    // The collection resets its official RAM table and sets up the disc again.
    void RetireForReinit();
    std::optional<Ketchup::SectorPlan> PrepareOfficialRam(uint64_t ramBase, uint64_t ramRange);
    std::vector<Ketchup_RamPatch> ComposedRamWrites();
    // The collection's high-precision setting selects official disc patches.
    bool HighpChanged();
    bool Add(uint64_t offset, std::span<const unsigned char> bytes);
    std::optional<Ketchup::SectorPlan> PrepareDiscXdelta(
        const std::filesystem::path & path, uint64_t ramBase, uint64_t ramRange);
    std::optional<Ketchup::SectorPlan> PreparePackages(std::vector<Ketchup::Packages::Package> packages);
    std::optional<Ketchup::SectorPlan> PrepareLegacy(
        std::vector<Ketchup::Legacy::Selection> selected, std::vector<Ketchup::Packages::Package> packages);
    void Reject();
    void ObserveRelocation(const Ketchup::SectorPlan & plan);
    bool Publish(std::vector<Ketchup_RamPatch> & ramWrites);
} // namespace KetchupNative

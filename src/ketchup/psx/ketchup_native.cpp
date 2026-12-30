#include "m2fix.h"
#include "ketchup_native.h"
#include "m2config.h"
#include "m2hook.h"
#include "ketchup_inventory.h"
#include "ketchup_output.h"
#include "ketchup_ppf_write.h"
#include "ketchup_read_proof.h"
#include "ketchup_image.h"
#include "ketchup_archive.h"
#include "ketchup_cache.h"
#include "ketchup_disc_view.h"
#include "ketchup_disc_session.h"
#include "ketchup_legacy.h"
#include "mgs1_official_patches.h"
#include "ketchup_official_conflicts.h"
#include "ketchup_native_bindings_mgs1_disc.h"

#include <chrono>
#include <fstream>
#include <mutex>

namespace
{
    std::recursive_mutex Mutex;
    std::unique_ptr<Ketchup::DiscSession> Disc;
    bool Ready = false;
    bool InventoryReady = false;
    std::optional<Ketchup::OfficialRamSnapshot> OfficialRam;

    std::shared_ptr<Ketchup::VerifiedRawImage> CollectionImage(const Ketchup::MGS1DiscProfile & profile)
    {
        static std::map<std::wstring, std::shared_ptr<Ketchup::VerifiedRawImage>> images;
        auto & image = images[profile.filename];
        if (!image) {
            const auto member = Ketchup::FindCollectionMember(M2Hook::GetInstance().ModuleLocation().parent_path(),
                "system/roms/" + std::filesystem::path(profile.filename).string());
            if (member.extent.size != uint64_t { profile.sectors } * Ketchup::RawSectorSize) {
                throw std::invalid_argument("Collection disc extent does not match its verified profile");
            }
            const auto started = std::chrono::steady_clock::now();
            const auto stamp = M2Hook::GetInstance().ModuleLocation().parent_path() / L"ketchup-cache" / L"images"
                / (std::string(profile.hash) + ".verified");
            image = std::make_shared<Ketchup::VerifiedRawImage>(
                member.container, profile.hash, member.extent.offset, profile.sectors, stamp);
            spdlog::info("[Ketchup] Opened the original disc image {} in {:.0f} ms.",
                std::filesystem::path(profile.filename).string(),
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
        }
        return image;
    }

    // The emulator reloads each disc straight after its first load, so the last prepared mods are
    // kept for reuse. The key covers everything the result depends on, as it does for the cache file.
    struct RememberedBuild
    {
        std::string key;
        Ketchup::Packages::Prepared prepared;
    };
    std::optional<RememberedBuild> LastBuild;

    template<class Build>
    Ketchup::Packages::CachedBuild Remember(const std::string & key, bool prove, Build build)
    {
        if (!prove && LastBuild && LastBuild->key == key) {
            return { LastBuild->prepared, {}, true };
        }
        LastBuild.reset();
        auto result = build();
        if (!prove) {
            LastBuild = RememberedBuild { key, result.prepared };
        }
        return result;
    }

#ifdef _WIN64
    M2Hook & Hooks()
    {
        return M2Hook::GetInstance();
    }
    std::unique_ptr<Ketchup::NativeBindings::Image> Bindings;
    bool NativeHighp(void *manager);

    struct NativeDescriptor
    {
        uint32_t offset, size, firstSize;
        unsigned char highp, padding[3];
        uint32_t firstSector, firstSpan, sectorCount, reserved;
        const unsigned char *data;
    };
    static_assert(sizeof(NativeDescriptor) == 40 && offsetof(NativeDescriptor, data) == 32);

    std::span<NativeDescriptor *const> NativeDescriptors(void *manager)
    {
        std::array<uintptr_t, 3> range;
        std::memcpy(range.data(), static_cast<unsigned char *>(manager) + 9720, sizeof(range));
        if (range[1] < range[0] || range[2] < range[1] || (range[1] - range[0]) % sizeof(void *)
            || (range[2] - range[0]) % sizeof(void *) || (range[1] - range[0]) / sizeof(void *) > 1000000
            || (!range[0] && range[2])) {
            throw std::runtime_error("Invalid native patch vector");
        }
        return { reinterpret_cast<NativeDescriptor *const *>(range[0]), (range[1] - range[0]) / sizeof(void *) };
    }

    uintptr_t __fastcall RegisterPatch(
        void *manager, unsigned int offset, void *data, unsigned int size, unsigned char highp)
    {
        std::lock_guard lock(Mutex);
        const auto result = Hooks().Invoke<uintptr_t>(RegisterPatch, manager, offset, data, size, highp);
        if (Disc && Disc->manager == manager) {
            // The native cache is not invalidated on release, so remember any
            // PVD edit for the entire manager lifetime, even an inactive one.
            NativeDescriptor **end;
            std::memcpy(&end, static_cast<unsigned char *>(manager) + 9728, sizeof(end));
            const auto *entry = end[-1];
            if (entry->firstSector <= 16 && uint64_t { entry->firstSector } + entry->sectorCount > 16) {
                Disc->sourceCheckUntouched = false;
            }
            if (Disc->inventoryExported) {
                spdlog::warn("[Ketchup] Patches changed after the inventory file was written, so that file is out of "
                             "date. Capture a new one before using it.");
                Disc->inventoryExported = false;
            }
            if (Disc->packagePrepared) {
                Disc->InvalidateBaseline();
                spdlog::error("[Ketchup] Official patches changed after mods were applied; restart the game.");
            }
        }
        return result;
    }

    unsigned char *ReadView(size_t slot, uint32_t sector, std::span<const unsigned char, Ketchup::RawSectorSize> native)
    {
        try {
            return Disc->view->Read(slot, sector, native, Disc->plan, Disc->viewBuffers);
        }
        catch (const std::runtime_error & error) {
            spdlog::critical("[Ketchup] Could not read modded disc data at sector {}: {}. The game will now close.",
                sector, error.what());
            std::terminate();
        }
        catch (const std::logic_error & error) {
            spdlog::critical("[Ketchup] Could not read modded disc data at sector {}: {}. The game will now close.",
                sector, error.what());
            std::terminate();
        }
    }

    unsigned char *__fastcall ReadSector(void *manager, unsigned int sector)
    {
        std::lock_guard lock(Mutex);
        try {
            if (Disc && Disc->manager == manager && Disc->packagePrepared
                && (Disc->baselineInvalidated
                    || (Disc->preparedHighp && NativeHighp(manager) != *Disc->preparedHighp))) {
                throw std::runtime_error("Official patch selection/conditions changed; restart the disc to recompose");
            }
        }
        catch (const std::runtime_error & error) {
            spdlog::critical("[Ketchup] Mod data is out of date: {}. The game will now close.", error.what());
            std::terminate();
        }
        if (Disc && Disc->manager == manager && Disc->view
            && uint64_t { sector } >= Disc->view->SourceSize() / Ketchup::RawSectorSize) {
            // Only verified blank padding is virtual. In-track reads must retain
            // the native reader's readiness, patching and cache-slot selection.
            uint32_t first;
            uint8_t ring;
            std::memcpy(&first, static_cast<unsigned char *>(manager) + 220, sizeof(first));
            std::memcpy(&ring, static_cast<unsigned char *>(manager) + 9633, sizeof(ring));
            const auto slot = (sector - first + ring) & 3;
            static constexpr std::array<unsigned char, Ketchup::RawSectorSize> blank {};
            return ReadView(slot, sector, blank);
        }
        auto *original = Hooks().Invoke<unsigned char *>(ReadSector, manager, sector);
        if (!original || !Disc || Disc->manager != manager || (!Disc->view && Disc->plan.SectorCount() == 0)) {
            return original;
        }

        // The native reader returns one of four internal raw-sector buffers.
        const auto base = reinterpret_cast<uintptr_t>(manager) + 224;
        const auto address = reinterpret_cast<uintptr_t>(original);
        if (address < base || address - base >= 4 * Ketchup::RawSectorSize
            || (address - base) % Ketchup::RawSectorSize != 0) {
            spdlog::critical("[Ketchup] The game's disc reader returned unexpected data. The game will now close.");
            std::terminate();
        }
        const auto slot = (address - base) / Ketchup::RawSectorSize;
        if (Disc->view) {
            return ReadView(
                slot, sector, std::span<const unsigned char, Ketchup::RawSectorSize>(original, Ketchup::RawSectorSize));
        }
        auto *output = Disc->buffers.Read(slot, sector,
            std::span<const unsigned char, Ketchup::RawSectorSize>(original, Ketchup::RawSectorSize), Disc->plan);
        if (Disc->proof.ExpectedCount()) {
            const auto event = Disc->proof.Observe(
                sector, std::span<const unsigned char, Ketchup::RawSectorSize>(output, Ketchup::RawSectorSize));
            if (event == Ketchup::ReadProofEvent::First) {
                spdlog::debug("[Ketchup] Relocation read proof: first matched LBA {} ({}/{} payload sectors).", sector,
                    Disc->proof.MatchedCount(), Disc->proof.ExpectedCount());
            } else if (event == Ketchup::ReadProofEvent::Complete) {
                spdlog::debug("[Ketchup] Relocation read proof complete: all {} expected payload sectors "
                              "were returned and matched; final observed LBA {}.",
                    Disc->proof.ExpectedCount(), sector);
            } else if (event == Ketchup::ReadProofEvent::Mismatch) {
                spdlog::error("[Ketchup] Relocated data check failed: mismatch at sector {}.", sector);
            }
        }
        return output;
    }

    uintptr_t __fastcall ReleasePatches(void *manager)
    {
        std::lock_guard lock(Mutex);
        if (Disc && Disc->manager == manager) {
            Disc->Release();
        }
        return Hooks().Invoke<uintptr_t>(ReleasePatches, manager);
    }

    void *__fastcall Destroy(void *manager, unsigned char flags)
    {
        std::lock_guard lock(Mutex);
        auto *result = Hooks().Invoke<void *>(Destroy, manager, flags);
        if (Disc && Disc->manager == manager) {
            Disc.reset();
        }
        return result;
    }

    uintptr_t __fastcall Setup(void *task, const char *path)
    {
        std::lock_guard lock(Mutex);
        // Keep returned buffers alive until the original has destroyed the old manager.
        const auto result = Hooks().Invoke<uintptr_t>(Setup, task, path);
        void *manager = nullptr;
        std::memcpy(&manager, static_cast<unsigned char *>(task) + 1144, sizeof(manager));
        Disc = std::make_unique<Ketchup::DiscSession>(manager, path ? path : "");
        return result;
    }

    bool NativeHighp(void *manager)
    {
        using Command = intptr_t(__fastcall *)(void *, unsigned int, uintptr_t *);
        uintptr_t task = 0, receiver = 0;
        std::memcpy(&task, static_cast<unsigned char *>(manager) + 168, sizeof(task));
        if (!task) {
            throw std::runtime_error("Native inventory has no task");
        }
        std::memcpy(&receiver, reinterpret_cast<const unsigned char *>(task) + 432, sizeof(receiver));
        if (!receiver) {
            throw std::runtime_error("Native inventory has no info receiver");
        }
        std::array<uintptr_t, 3> info;
        std::memcpy(info.data(), reinterpret_cast<const void *>(receiver), sizeof(info));
        if (!info[1] || !info[2]) {
            throw std::runtime_error("Native inventory has no info provider");
        }
        Command command = nullptr;
        std::memcpy(&command, reinterpret_cast<const unsigned char *>(info[1]) + 48, sizeof(command));
        if (!command) {
            throw std::runtime_error("Native inventory cannot query highp");
        }
        struct NativeInfoKey
        {
            char text[16] = "highp";
            uint64_t size = 5, capacity = 15;
        } key;
        static_assert(sizeof(NativeInfoKey) == 32 && offsetof(NativeInfoKey, size) == 16);
        int value = (std::numeric_limits<int>::min)();
        std::array<uintptr_t, 2> arguments { reinterpret_cast<uintptr_t>(&key), reinterpret_cast<uintptr_t>(&value) };
        // Same command/varargs layout used by the inspected native reader.
        command(reinterpret_cast<void *>(info[2]), 0x19, arguments.data());
        if (value == (std::numeric_limits<int>::min)()) {
            throw std::runtime_error("Native highp query did not return a value");
        }
        return value != 0;
    }

    struct CapturedInventory
    {
        Ketchup::SectorPlan plan;
        size_t descriptors, conditional;
        bool highp;
        std::string identity;
    };

    CapturedInventory CaptureInventory(const Ketchup::SectorPlan & overlay)
    {
        using namespace Ketchup;
        const auto highp = NativeHighp(Disc->manager);
        const auto descriptors = NativeDescriptors(Disc->manager);
        std::vector<NativePatchView> views;
        views.reserve(descriptors.size());
        size_t total = 0, conditional = 0;
        for (const auto *entry : descriptors) {
            if (!entry) {
                continue;
            }
            if (!entry->data || !entry->size || entry->size > InventoryByteLimit - total
                || entry->firstSize != entry->firstSpan) {
                throw std::runtime_error("Invalid or excessive native descriptor data");
            }
            total += entry->size;
            conditional += entry->highp != 0;
            views.push_back({ entry->offset, entry->firstSector, entry->firstSpan, entry->sectorCount,
                entry->highp != 0, { entry->data, entry->size } });
        }
        const auto ramIdentity = OfficialRam ? OfficialRam->Identity() : Sha256Of({});
        return { CompileNativeInventory(views, highp, overlay), views.size(), conditional, highp,
            NativeInventoryIdentity(views, highp, ramIdentity) };
    }

    void RequireRamSelection()
    {
        if (!OfficialRam || OfficialRam->scope != Disc->ramScope) {
            throw std::runtime_error("Selected official RAM patch ownership was not captured for this release");
        }
    }

    std::string OfficialCacheKey(const std::string & key, const std::string & identity)
    {
        const auto value = key + ";" + identity;
        return Ketchup::Sha256Of(std::span(reinterpret_cast<const unsigned char *>(value.data()), value.size()));
    }

    void ExportInventory()
    {
        using namespace Ketchup;
        if (!Disc->sourceCheckUntouched) {
            throw std::runtime_error("Native PVD edits prevent an original source block check");
        }
        const auto inventory = CaptureInventory(Disc->plan);
        const auto *raw = Hooks().Invoke<unsigned char *>(ReadSector, Disc->manager, 16u);
        if (!raw) {
            throw std::runtime_error("Native source-check sector is not available; no inventory was exported");
        }
        const auto check = std::span(raw + 0x9320 % RawSectorSize, size_t { 1024 });
        const auto output =
            EncodePpf3(inventory.plan, check, std::string(InventoryDescription) + (inventory.highp ? "1" : "0"));
        if (output.size() > InventoryByteLimit) {
            throw std::runtime_error("Encoded inventory exceeds the offline input limit");
        }
        auto directory = std::filesystem::path(M2Config::sKetchupInventoryDirectory);
        if (directory.is_relative()) {
            directory = Hooks().ModuleLocation().parent_path() / directory;
        }
        std::filesystem::create_directories(directory);
        static uint64_t sequence = 0;
        const auto name = std::filesystem::path(Disc->sourcePath).filename().stem().wstring() + L"-"
            + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(++sequence) + L".ppf";
        const auto path = directory / name;
        WriteNewFile(path, output, [](DWORD error) {
            spdlog::error("[Ketchup] Could not remove incomplete inventory file (Windows error {}).", error);
        });
        Disc->inventoryExported = true;
        spdlog::info("[Ketchup] Inventory saved to {}.", path.string());
        spdlog::debug("[Ketchup] Inventory {}: source {}, {} native descriptors ({} conditional), "
                      "highp={}, {} effective bytes. Disc-view publication snapshot, including mapped RAM; not a mod.",
            path.string(), Disc->sourcePath, inventory.descriptors, inventory.conditional, inventory.highp,
            inventory.plan.ByteCount());
    }

    bool EnsureInventoryRegistration()
    {
        if (InventoryReady) {
            return true;
        }
        try {
            if (!Bindings) {
                throw std::logic_error("Native disc contracts have not been initialized");
            }
            const auto registration = Bindings->Address(0x2B7D0);
            InventoryReady =
                Hooks().Hook(reinterpret_cast<void *>(registration), RegisterPatch, "[Ketchup] Inventory registration");
        }
        catch (const std::runtime_error & error) {
            spdlog::error("[Ketchup] Could not set up patch tracking: {}.", error.what());
        }
        catch (const std::logic_error & error) {
            spdlog::error("[Ketchup] Could not set up patch tracking: {}.", error.what());
        }
        return InventoryReady;
    }

    // The comparison rebuilds the source, baseline and modded discs, so its result is kept beside the
    // prepared plan: both are fixed by the same cache key. Rebuilding MGSM2Fix invalidates it.
    constexpr std::string_view OverlapMemoHeader = "KTOVERLAP01 " __DATE__ " " __TIME__ "\n";

    std::optional<std::vector<Ketchup::OfficialOverlap>> LoadOverlaps(
        const std::filesystem::path & path, std::span<const Ketchup::OfficialWrite> writes)
    {
        std::error_code error;
        if (path.empty() || !std::filesystem::is_regular_file(path, error)) {
            return std::nullopt;
        }
        std::map<std::string_view, const MGS1Official::Record *> records;
        for (const auto & write : writes) {
            records.emplace(write.record->id, write.record);
        }
        try {
            const auto bytes = Ketchup::Packages::ReadBytes(path, 1024 * 1024);
            std::string_view text(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            if (!text.starts_with(OverlapMemoHeader)) {
                return std::nullopt;
            }
            text.remove_prefix(OverlapMemoHeader.size());
            std::vector<Ketchup::OfficialOverlap> result;
            while (!text.empty()) {
                const auto end = text.find('\n');
                const auto line = text.substr(0, end);
                text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
                const auto first = line.find('\t'), second = line.find('\t', first + 1);
                if (first != 1 || second == std::string_view::npos || (line[0] != '1' && line[0] != '2')) {
                    return std::nullopt;
                }
                const auto record = records.find(line.substr(second + 1));
                if (record == records.end()) {
                    return std::nullopt;
                }
                result.push_back({ record->second,
                    line[0] == '1' ? MGS1Official::Overlap::ChangedBytes : MGS1Official::Overlap::SharedResource,
                    std::string(line.substr(first + 1, second - first - 1)) });
            }
            return result;
        }
        catch (const std::exception &) {
            return std::nullopt;
        }
    }

    void SaveOverlaps(const std::filesystem::path & path, std::span<const Ketchup::OfficialOverlap> overlaps)
    {
        if (path.empty()) {
            return;
        }
        std::string text(OverlapMemoHeader);
        for (const auto & overlap : overlaps) {
            text += overlap.kind == MGS1Official::Overlap::ChangedBytes ? '1' : '2';
            text += '\t' + overlap.owner + '\t' + std::string(overlap.record->id) + '\n';
        }
        const std::filesystem::path pending(path.wstring() + L".pending");
        std::error_code error;
        {
            std::ofstream output(pending, std::ios::binary | std::ios::trunc);
            output.write(text.data(), static_cast<std::streamsize>(text.size()));
            if (!output) {
                std::filesystem::remove(pending, error);
                return;
            }
        }
        std::filesystem::rename(pending, path, error);
        if (error) {
            std::filesystem::remove(pending, error);
        }
    }

    void ReportOfficialOverlaps(const Ketchup::MGS1DiscProfile & profile,
        const std::shared_ptr<Ketchup::VerifiedRawImage> & image, const Ketchup::SectorPlan & baseline,
        const Ketchup::Packages::Prepared & prepared, std::span<const unsigned char> block,
        const std::set<std::string> & selectedNames, const std::filesystem::path & memo, bool hit)
    {
        using namespace Ketchup;
        std::vector<OfficialWrite> writes;
        std::map<std::string, std::set<std::string>> anomalies;
        size_t unknown = 0;
        const auto include = [&](const MGS1Official::Record *record, uint64_t offset, size_t size) {
            if (!record) {
                ++unknown;
                return;
            }
            writes.push_back({ record, offset, size });
            if (!record->issues.empty()) {
                anomalies[std::string(record->issues)].insert(std::string(record->id));
            }
        };
        const bool highp = NativeHighp(Disc->manager);
        for (const auto *entry : NativeDescriptors(Disc->manager)) {
            if (!entry || (entry->highp && !highp)) {
                continue;
            }
            include(KetchupNative::OfficialPatch(profile.filename, false, entry->offset, {}, entry->size),
                entry->offset, entry->size);
        }
        if (OfficialRam && Disc->bootRam) {
            for (const auto & record : OfficialRam->records) {
                if (!record.enabled || record.address == 0x200000 || record.bytes.empty()) {
                    continue;
                }
                const auto *known =
                    KetchupNative::OfficialPatch(profile.filename, true, record.address, {}, record.bytes.size());
                SectorBuilder builder;
                Disc->bootRam->Add(builder, record.address, record.bytes);
                builder.Finish().ForEachWrite(
                    [&](uint64_t offset, auto bytes) { include(known, offset, bytes.size()); });
            }
        }
        const auto ids = [](const std::set<std::string> & values) {
            std::string result;
            size_t count = 0;
            for (const auto & value : values) {
                if (count++ == 8) {
                    result += ", ... (" + std::to_string(values.size()) + " entries)";
                    break;
                }
                if (!result.empty()) {
                    result += ", ";
                }
                result += value;
            }
            return result;
        };
        for (const auto & [issue, records] : anomalies) {
            spdlog::debug(
                "[MGS 1] Official target anomaly {}: {}. Preserved; verified-group selectors do not filter these.",
                issue, ids(records));
        }
        if (unknown) {
            spdlog::debug(
                "[MGS 1] {} selected native writes have no catalogue attribution; no bucket is guessed.", unknown);
        }
        std::set<std::string> stages, files;
        for (const auto & [name, digest] : prepared.stages) {
            static_cast<void>(digest);
            stages.insert(name);
        }
        for (const auto & [name, digest] : prepared.files) {
            static_cast<void>(digest);
            files.insert(name);
        }
        const RawSectorReader read = [image](uint32_t lba) {
            return image->Read(lba);
        };
        auto remembered = hit ? LoadOverlaps(memo, writes) : std::nullopt;
        if (!remembered) {
            remembered =
                OfficialOverlaps(writes, image->SectorCount(), read, baseline, prepared.plan, block, stages, files);
            SaveOverlaps(memo, *remembered);
        }
        const auto & overlaps = *remembered;
        std::map<std::tuple<std::string, std::string, MGS1Official::Overlap>, std::set<std::string>> grouped;
        for (const auto & overlap : overlaps) {
            grouped[{ std::string(MGS1Official::Bucket(*overlap.record)), overlap.owner, overlap.kind }].insert(
                std::string(overlap.record->id));
        }
        for (const auto & [key, records] : grouped) {
            const auto & [bucket, owner, kind] = key;
            spdlog::debug(
                "[MGS 1] Official/mod overlap [{}] {}: {} ({}); selected inputs [{}]. Mod precedence is unchanged; "
                "resource overlap alone does not prove a conflict of intent.",
                bucket, owner, ids(records),
                kind == MGS1Official::Overlap::ChangedBytes ? "baseline bytes at official target overridden"
                                                            : "shared/restructured resource",
                ids(selectedNames));
        }
        if (!grouped.empty()) {
            spdlog::warn("[MGS 1] Your mods change {} areas also changed by official patches; the mods take priority.",
                grouped.size());
        }
    }
#endif
} // namespace

const MGS1Official::Record *KetchupNative::OfficialPatch(
    const std::filesystem::path & image, bool ram, uint32_t offset, std::optional<std::string_view> file, size_t size)
{
    std::lock_guard lock(Mutex);
    const auto *profile = Ketchup::FindMGS1Disc(image);
    if (!profile) {
        return nullptr;
    }
    const auto *scope = MGS1Official::FindScope(profile->game);
    if (!scope) {
        throw std::logic_error("MGS1 profile is missing its official patch catalogue scope");
    }
    static std::map<std::string, bool> verified;
    const std::string member(scope->table);
    auto found = verified.find(member);
    if (found == verified.end()) {
        const auto bytes = Ketchup::ReadCollectionMember(M2Hook::GetInstance().ModuleLocation().parent_path(), member);
        found = verified.emplace(member, Ketchup::Sha256Of(bytes) == scope->sha256).first;
        if (!found->second) {
            spdlog::warn("[MGS 1] Official patch list {} is not the expected version; official patch overlaps "
                         "with mods will not be reported.",
                member);
        }
    }
    if (!found->second) {
        if (!M2Config::mOfficialPatches.AllEnabled()) {
            throw std::runtime_error("Official patch selectors require the catalogued source table: " + member);
        }
        return nullptr;
    }
    return MGS1Official::Find(*scope, ram, offset, file, size);
}

Ketchup::RawSector KetchupNative::ReadOriginalSector(const std::filesystem::path & image, uint32_t sector)
{
    std::lock_guard lock(Mutex);
    const auto *profile = Ketchup::FindMGS1Disc(image);
    if (!profile) {
        throw std::invalid_argument("Original-sector read requires a verified MGS1 disc profile");
    }
    return CollectionImage(*profile)->Read(sector);
}

void KetchupNative::Load()
{
    if (!M2Config::bKetchupEnabled) {
        if (!M2Config::sKetchupInventoryDirectory.empty()) {
            spdlog::warn("[Ketchup] InventoryDirectory is ignored because [Ketchup] Enabled is off.");
        }
        return;
    }
    if (Ready) {
        return;
    }
    std::string reason;
#ifdef _WIN64
    try {
        auto & hooks = Hooks();
        const auto base = reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr));
        auto bindings = Ketchup::NativeBindings::Observe(base, Ketchup::NativeBindings::Profiles::MGS1Disc::profile);
        const auto read = bindings->Address(0x2B1A0);
        const auto setup = bindings->Address(0x2A4E0);
        const auto release = bindings->Address(0x2B730);
        const auto destroy = bindings->Address(0x2B0D0);
        Bindings = std::move(bindings);
        // Partial installation is inert until all four hooks succeed.
        Ready = hooks.Hook(reinterpret_cast<void *>(read), ReadSector, "[Ketchup] ReadSector")
            && hooks.Hook(reinterpret_cast<void *>(release), ReleasePatches, "[Ketchup] ReleasePatches")
            && hooks.Hook(reinterpret_cast<void *>(destroy), Destroy, "[Ketchup] Destroy")
            && hooks.Hook(reinterpret_cast<void *>(setup), Setup, "[Ketchup] Setup");
        if (Ready && !M2Config::sKetchupInventoryDirectory.empty()) {
            if (!EnsureInventoryRegistration()) {
                spdlog::error("[Ketchup] Inventory export is unavailable; mods will still load normally.");
            }
        }
    }
    catch (const std::runtime_error & error) {
        reason = error.what();
    }
    catch (const std::logic_error & error) {
        reason = error.what();
    }
    catch (const std::bad_alloc & error) {
        reason = error.what();
    }
#endif
    if (!Ready && reason.empty()) {
        spdlog::warn("[Ketchup] This game version is not supported by the new mod loader; using the legacy loader.");
    } else if (!Ready) {
        spdlog::warn("[Ketchup] This game version is not supported by the new mod loader ({}); using the legacy "
                     "loader.",
            reason);
    }
}

bool KetchupNative::Begin(std::string ramScope)
{
    std::lock_guard lock(Mutex);
    if (!M2Config::bKetchupEnabled || !Ready) {
        return false;
    }
    if (!Disc || !Disc->manager) {
        spdlog::warn("[Ketchup] The new mod loader could not find the game's disc reader; using the legacy loader.");
        return false;
    }
    Disc->Begin(std::move(ramScope));
    return true;
}

bool KetchupNative::HasCompositionBaseline()
{
    std::lock_guard lock(Mutex);
#ifdef _WIN64
    const auto *pending = Disc ? Disc->Pending() : nullptr;
    if (!pending || pending->Rejected()) {
        throw std::runtime_error("No valid native official-patch selection transaction");
    }
    if (!EnsureInventoryRegistration()) {
        throw std::runtime_error("Official patch registration tracking is unavailable");
    }
    const auto entries = NativeDescriptors(Disc->manager);
    return pending->builder.Finish().ByteCount()
        || std::any_of(entries.begin(), entries.end(), [](const auto *entry) { return entry != nullptr; });
#else
    throw std::runtime_error("Official disc composition requires the supported x64 native PSX backend");
#endif
}

bool KetchupNative::RecordOfficialRam(Ketchup::OfficialRamSnapshot snapshot)
{
    std::lock_guard lock(Mutex);
    using Change = Ketchup::OfficialRamSnapshot::Change;
    const auto change = OfficialRam ? snapshot.ChangeFrom(*OfficialRam) : Change::None;
    if (change == Change::Scope) {
        // Guest RAM can change images before the outgoing CD manager is released.
        // Retire its RAM output, but retain CD buffers for that manager's lifetime.
        if (Disc && !Disc->composedRam.empty()) {
            spdlog::debug(
                "[Ketchup] Retired composed boot RAM for {} before initializing {}.", Disc->ramScope, snapshot.scope);
            Disc->composedRam.clear();
        }
        if (Disc && Disc->Pending()) {
            Disc->Reject();
            spdlog::error("[Ketchup] The running game changed while mods were being prepared; mods were not applied.");
        }
    } else if (change == Change::Contents && Disc && Disc->packagePrepared && Disc->ramScope == snapshot.scope) {
        Disc->InvalidateBaseline();
        spdlog::error("[Ketchup] Official patches changed after mods were applied; restart the game.");
    }
    OfficialRam = std::move(snapshot);
    return change == Change::Scope;
}

void KetchupNative::RetireForReinit()
{
    std::lock_guard lock(Mutex);
    if (Disc && (Disc->packagePrepared || Disc->Pending())) {
        spdlog::debug("[Ketchup] Retired mods for {} while the emulator re-initializes.", Disc->ramScope);
    }
    if (Disc) {
        Disc->Retire();
    }
    OfficialRam.reset();
}

std::optional<Ketchup::SectorPlan> KetchupNative::PrepareOfficialRam(uint64_t ramBase, uint64_t ramRange)
{
    std::lock_guard lock(Mutex);
    try {
#ifdef _WIN64
        using namespace Ketchup;
        const auto *pending = Disc ? Disc->Pending() : nullptr;
        if (!pending || pending->Rejected() || Disc->bootRam) {
            throw std::runtime_error("No valid native boot RAM mapping transaction");
        }
        RequireRamSelection();
        const BootRamMapping mapping(ramBase, ramRange);
        const auto writes = OfficialRam->DiscWrites(mapping);
        if (writes.ByteCount()) {
            const auto *profile = FindMGS1Disc(std::filesystem::path(Disc->sourcePath).filename());
            if (!profile) {
                throw std::invalid_argument("Official RAM composition requires a verified MGS1 disc");
            }
            // The boot file's place on a verified disc never changes, so it is only located once.
            static std::set<std::tuple<std::string, uint64_t, uint64_t>> located;
            if (!located.contains({ profile->hash, ramBase, ramRange })) {
                const auto image = CollectionImage(*profile);
                const StageSource source(
                    image->SectorCount(), [image](uint32_t lba) { return image->Read(lba); }, {});
                mapping.RequireSource(source, image->SectorCount());
                located.insert({ profile->hash, ramBase, ramRange });
            }
            spdlog::debug(
                "[Ketchup] Mapped {} selected official RAM bytes into the boot-file baseline.", writes.ByteCount());
        }
        Disc->bootRam = mapping;
        return writes;
#else
        static_cast<void>(ramBase);
        static_cast<void>(ramRange);
        throw std::runtime_error("Official RAM composition requires the supported x64 native PSX backend");
#endif
    }
    catch (const std::runtime_error & error) {
        spdlog::error("[Ketchup] Could not combine official patches with mods: {}.", error.what());
    }
    catch (const std::logic_error & error) {
        spdlog::error("[Ketchup] Could not combine official patches with mods: {}.", error.what());
    }
    if (Disc) {
        Disc->Reject();
    }
    return {};
}

std::vector<Ketchup_RamPatch> KetchupNative::ComposedRamWrites()
{
    std::lock_guard lock(Mutex);
    if (!Disc || Disc->composedRam.empty()) {
        return {};
    }
    if (Disc->baselineInvalidated) {
        throw std::runtime_error("Official RAM selection changed; restart the disc to recompose boot RAM");
    }
#ifdef _WIN64
    if (Disc->preparedHighp && NativeHighp(Disc->manager) != *Disc->preparedHighp) {
        throw std::runtime_error("Official patch conditions changed; restart the disc to recompose boot RAM");
    }
#endif
    return Disc->composedRam;
}

bool KetchupNative::HighpChanged()
{
    std::lock_guard lock(Mutex);
#ifdef _WIN64
    return Disc && Disc->packagePrepared && Disc->preparedHighp
        && NativeHighp(Disc->manager) != *Disc->preparedHighp;
#else
    return false;
#endif
}

bool KetchupNative::Add(uint64_t offset, std::span<const unsigned char> bytes)
{
    std::lock_guard lock(Mutex);
    auto *pending = Disc ? Disc->Pending() : nullptr;
    if (!pending) {
        spdlog::error("[Ketchup] The disc changed while mods were being prepared; mods were not applied.");
        return false;
    }
    try {
        pending->builder.AddNativeBlock(offset, bytes);
        return true;
    }
    catch (const std::invalid_argument & error) {
        spdlog::error("[Ketchup] Invalid patch write at 0x{:x}: {}.", offset, error.what());
    }
    catch (const std::out_of_range & error) {
        spdlog::error("[Ketchup] Invalid patch write at 0x{:x}: {}.", offset, error.what());
    }
    Disc->Reject();
    return false;
}

bool KetchupNative::Publish(std::vector<Ketchup_RamPatch> & ramWrites)
{
    std::lock_guard lock(Mutex);
    Ketchup::SectorPlan plan;
    std::vector<Ketchup_RamPatch> composedRam;
    std::optional<bool> preparedHighp;
    auto *pending = Disc ? Disc->Pending() : nullptr;
    if (pending && !pending->Rejected()) {
        try {
            plan = pending->builder.Finish();
#ifdef _WIN64
            if (Disc->bootRam) {
                const auto inventory = CaptureInventory(plan);
                composedRam = Disc->bootRam->RamWrites(inventory.plan);
                if (!composedRam.empty()) {
                    if (!EnsureInventoryRegistration()) {
                        throw std::runtime_error("Composed boot RAM requires native registration tracking");
                    }
                    preparedHighp = inventory.conditional ? std::optional<bool>(inventory.highp) : std::nullopt;
                }
            }
#endif
        }
        catch (const std::runtime_error & error) {
            spdlog::error("[Ketchup] Could not prepare mod changes to game memory: {}.", error.what());
            Disc->Reject();
        }
        catch (const std::logic_error & error) {
            spdlog::error("[Ketchup] Could not prepare mod changes to game memory: {}.", error.what());
            Disc->Reject();
        }
    }
    if (!pending || pending->Rejected()) {
        spdlog::error("[Ketchup] Mods could not be prepared and were not applied.");
        if (Disc) {
            Disc->Abandon();
        }
        ramWrites.clear();
        return false;
    }
    const auto milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - pending->started).count();
    Disc->Publish(std::move(plan), std::move(composedRam), preparedHighp);
    spdlog::info("[Ketchup] Mods applied: {} patched bytes in {:.1f} ms.", Disc->plan.ByteCount(), milliseconds);
    spdlog::debug("[Ketchup] Published plan spans {} sectors.", Disc->plan.SectorCount());
    if (Disc->proof.ExpectedCount()) {
        spdlog::debug("[Ketchup] Relocation read proof armed for {} payload sectors.", Disc->proof.ExpectedCount());
    }
#ifdef _WIN64
    if (InventoryReady && !M2Config::sKetchupInventoryDirectory.empty() && !Disc->view) {
        try {
            ExportInventory();
        }
        catch (const std::runtime_error & error) {
            spdlog::error("[Ketchup] Inventory export failed: {}.", error.what());
        }

        catch (const std::logic_error & error) {
            spdlog::error("[Ketchup] Inventory export failed: {}.", error.what());
        }
    }
#endif
    return true;
}

void KetchupNative::ObserveRelocation(const Ketchup::SectorPlan & plan)
{
    std::lock_guard lock(Mutex);
    auto *pending = Disc ? Disc->Pending() : nullptr;
    if (!pending) {
        spdlog::warn("[Ketchup] Relocation check skipped: the disc changed while patches were loading.");
        return;
    }
    if (!pending->proof.IncludeFullPayloads(plan)) {
        spdlog::warn("[Ketchup] Relocation check skipped: the relocation patch has no full data sectors.");
    }
}

void KetchupNative::Reject()
{
    std::lock_guard lock(Mutex);
    if (Disc) {
        Disc->Reject();
    }
}

std::optional<Ketchup::SectorPlan> KetchupNative::PrepareDiscXdelta(
    const std::filesystem::path & path, uint64_t ramBase, uint64_t ramRange)
{
    std::lock_guard lock(Mutex);
    try {
#ifdef _WIN64
        using namespace Ketchup;
        auto *pending = Disc ? Disc->Pending() : nullptr;
        if (!pending || pending->Rejected() || pending->view || Disc->packagePrepared) {
            throw std::runtime_error("No valid exclusive whole-disc xdelta transaction");
        }
        const auto filename = std::filesystem::path(Disc->sourcePath).filename();
        const auto *profile = FindMGS1Disc(filename);
        if (!profile) {
            throw std::invalid_argument("Whole-disc xdelta requires a verified MGS1 collection disc");
        }
        const auto root = Hooks().ModuleLocation().parent_path();
        const auto image = CollectionImage(*profile);
        const PatchSource source { uint64_t { profile->sectors } * RawSectorSize,
            [file = image](uint64_t offset, std::span<unsigned char> bytes) { file->ReadBytes(offset, bytes); } };
        const auto patch = Packages::ReadBytes(path);
        const auto identity = std::string("ketchup-psx-copy-v1;washed-adler;baseline-before-delta;") + profile->hash
            + ";" + Sha256Of(patch);
        const auto key = Sha256Of(std::span(reinterpret_cast<const unsigned char *>(identity.data()), identity.size()));
        const auto directory = root / L"ketchup-cache" / L"psx";
        const auto cachePath = directory / (key + ".ktcopy");
        const bool hit = std::filesystem::exists(cachePath);
        spdlog::debug("[Ketchup] Whole-disc PSX xdelta: verified washed source {} ({}); "
                      "retail target-window checksums are intentionally not verified. "
                      "Package, GB and DS checksum verification remains strict.",
            filename.string(), image->Sha256());
        auto copy = hit ? Ketchup::CopyImage::Decode(Packages::ReadBytes(cachePath), key, source.size)
                        : DecodeDiscXdelta(patch, source, DiscXdeltaChecksum::WashedPsx);
        const auto extents = copy.ExtentCount(), literals = copy.LiteralBytes();
        const auto bytes = hit ? std::vector<unsigned char> {} : copy.Encode(key);
        auto view = std::make_unique<DiscView>(std::move(copy), source);
        view->RequireUnmovedBoot(profile->boot);
        const StageSource bootSource(image->SectorCount(), [image](uint32_t lba) { return image->Read(lba); }, {});
        view->RequireUnmovedBoot(BootRamMapping(ramBase, ramRange).RequireSource(bootSource, image->SectorCount()));
        const auto archives = view->RequireAlignedResources();
        auto boot = view->BootWrites(ramBase, ramRange);
        if (!hit) {
            std::filesystem::create_directories(directory);
            WriteNewFile(cachePath, bytes, [](DWORD error) {
                spdlog::error("[Ketchup] Could not remove incomplete disc cache file (Windows error {}).", error);
            });
        }
        spdlog::info("[Ketchup] Whole-disc xdelta patch prepared{}.", hit ? " from cache" : "");
        spdlog::debug("[Ketchup] Whole-disc xdelta prepared: {} raw sectors, {} extents, "
                      "{} literal bytes, {} boot payload bytes; cache {} ({}). "
                      "Native reader readiness/cache slots retained; {} stage archives and KMD tables validated; "
                      "extra sectors contain blank payload only; TOC unchanged.",
            view->Size() / RawSectorSize, extents, literals, boot.ByteCount(), hit ? "hit" : "created", key, archives);
        pending->view = std::move(view);
        return boot;
#else
        static_cast<void>(path);
        static_cast<void>(ramBase);
        static_cast<void>(ramRange);
        throw std::runtime_error("Whole-disc xdelta requires the supported x64 native PSX backend");
#endif
    }
    catch (const std::runtime_error & error) {
        spdlog::error("[Ketchup] Could not apply the whole-disc xdelta patch: {}.", error.what());
    }
    catch (const std::logic_error & error) {
        spdlog::error("[Ketchup] Could not apply the whole-disc xdelta patch: {}.", error.what());
    }
    if (Disc) {
        Disc->Reject();
    }
    return {};
}

std::optional<Ketchup::SectorPlan> KetchupNative::PreparePackages(std::vector<Ketchup::Packages::Package> packages)
{
    std::lock_guard lock(Mutex);
    try {
#ifdef _WIN64
        using namespace Ketchup;
        auto *pending = Disc ? Disc->Pending() : nullptr;
        if (!pending || pending->Rejected()) {
            throw std::runtime_error("No valid native package preparation transaction");
        }
        if (pending->view) {
            throw std::invalid_argument("Whole-disc xdelta cannot be combined with resource packages");
        }
        const auto filename = std::filesystem::path(Disc->sourcePath).filename();
        const auto *profile = FindMGS1Disc(filename);
        if (!profile) {
            throw std::invalid_argument("Resource packages require a verified MGS1 collection disc");
        }
        if (!EnsureInventoryRegistration()) {
            throw std::runtime_error("Native baseline registration tracking is unavailable");
        }
        RequireRamSelection();
        auto lap = std::chrono::steady_clock::now();
        const auto elapsed = [&lap] {
            const auto now = std::chrono::steady_clock::now();
            return std::chrono::duration<double, std::milli>(now - std::exchange(lap, now)).count();
        };
        const auto root = Hooks().ModuleLocation().parent_path();
        const auto image = CollectionImage(*profile);
        const auto imageTime = elapsed();
        const auto inventory = CaptureInventory(pending->builder.Finish());
        const auto raw = image->Read(16);
        const auto block = std::span(raw).subspan(0x9320 % RawSectorSize, 1024);
        const auto baseline =
            EncodePpf3(inventory.plan, block, std::string(InventoryDescription) + (inventory.highp ? "1" : "0"));
        const auto baselineHash = Sha256Of(baseline);
        const auto unpatched = UnpatchedInventoryHashes(block);
        spdlog::debug("[Ketchup] Package baseline SHA-256 {}.", baselineHash);
        auto inputs = Packages::Load(
            std::move(packages), { "psx-disc", profile->game, profile->hash, baselineHash },
            [](const auto & path) { return Packages::ReadBytes(path); }, unpatched);
        const auto loadTime = elapsed();
        inputs.key = OfficialCacheKey(inputs.key, inventory.identity);
        const bool rebase = std::any_of(inputs.packages.begin(), inputs.packages.end(),
            [&](const auto & package) { return package.baselineSha256 != baselineHash; });
        const auto cacheKey =
            rebase ? Legacy::Key({}, image->Sha256(), baseline, inputs.key, inventory.identity) : inputs.key;
        const RawSectorReader read = [source = image](uint32_t lba) {
            return source->Read(lba);
        };
        const auto cleanup = [](DWORD error) {
            spdlog::error("[Ketchup] Could not remove incomplete cache file (Windows error {}).", error);
        };
        const bool prove = !M2Config::sKetchupInventoryDirectory.empty();
        auto build = Remember((rebase ? "legacy " : "package ") + cacheKey, prove, [&] {
            return rebase ? Legacy::BuildOrLoad({}, image->SectorCount(), read, image->Sha256(), baseline, block,
                                root / L"ketchup-cache" / L"psx", cleanup, inputs, inventory.identity, prove)
                          : Packages::BuildOrLoad(inputs, image->SectorCount(), read, baseline, block,
                                root / L"ketchup-cache", cleanup, prove);
        });
        const auto buildTime = elapsed();
        std::set<std::string> selectedNames;
        for (const auto & package : inputs.packages) {
            selectedNames.insert(package.id);
        }
        ReportOfficialOverlaps(*profile, image, inventory.plan, build.prepared, block, selectedNames,
            (rebase ? root / L"ketchup-cache" / L"psx" : root / L"ketchup-cache") / (cacheKey + ".overlaps"), build.hit);
        spdlog::info("[Ketchup] Mod preparation took {:.0f} ms to open the disc, {:.0f} ms to read packages, "
                     "{:.0f} ms to {} and {:.0f} ms to compare with official patches.",
            imageTime, loadTime, buildTime, build.hit ? "load the cache" : "build", elapsed());
        if (!M2Config::sKetchupInventoryDirectory.empty() && build.proof.SectorCount()
            && !pending->proof.Include(build.proof)) {
            throw std::runtime_error("Package payload read proof could not be armed");
        }
        Disc->packagePrepared = true;
        Disc->preparedHighp = inventory.conditional ? std::optional<bool>(inventory.highp) : std::nullopt;
        for (const auto & package : inputs.packages) {
            spdlog::info("[Ketchup] Mod package: {}.", Packages::Describe(package));
        }
        spdlog::info("[Ketchup] Prepared {} mod packages{}.", inputs.packages.size(), build.hit ? " from cache" : "");
        spdlog::debug(
            "[Ketchup] Prepared {} packages, {} rebuilt stages, {} patched ISO files; cache {} ({}), {} bytes.",
            inputs.packages.size(), build.prepared.stages.size(), build.prepared.files.size(),
            build.hit ? "hit" : "created", cacheKey, build.prepared.plan.ByteCount());
        return std::move(build.prepared.plan);
#else
        static_cast<void>(packages);
        throw std::runtime_error("Native resource packages require the supported x64 MGS1 backend");
#endif
    }
    catch (const std::runtime_error & error) {
        spdlog::error("[Ketchup] Could not prepare mod packages: {}.", error.what());
    }
    catch (const std::logic_error & error) {
        spdlog::error("[Ketchup] Could not prepare mod packages: {}.", error.what());
    }
    if (Disc) {
        Disc->Reject();
    }
    return {};
}

std::optional<Ketchup::SectorPlan> KetchupNative::PrepareLegacy(
    std::vector<Ketchup::Legacy::Selection> selected, std::vector<Ketchup::Packages::Package> packages)
{
    std::lock_guard lock(Mutex);
    try {
#ifdef _WIN64
        using namespace Ketchup;
        auto *pending = Disc ? Disc->Pending() : nullptr;
        if (!pending || pending->Rejected() || pending->view || Disc->packagePrepared) {
            throw std::runtime_error("No valid native legacy-import transaction");
        }
        const auto filename = std::filesystem::path(Disc->sourcePath).filename();
        const auto *profile = FindMGS1Disc(filename);
        if (!profile) {
            throw std::invalid_argument("Legacy composition requires a verified MGS1 collection disc");
        }
        if (!EnsureInventoryRegistration()) {
            throw std::runtime_error("Native baseline registration tracking is unavailable");
        }
        RequireRamSelection();
        const auto image = CollectionImage(*profile);
        const auto inventory = CaptureInventory(pending->builder.Finish());
        const auto raw = image->Read(16);
        const auto block = std::span(raw).subspan(0x9320 % RawSectorSize, 1024);
        auto baseline =
            EncodePpf3(inventory.plan, block, std::string(InventoryDescription) + (inventory.highp ? "1" : "0"));
        auto inputs = selected.empty() ? std::vector<Legacy::Input> {} : Legacy::LoadSelections(selected);
        const bool xdelta = std::any_of(
            inputs.begin(), inputs.end(), [](const auto & input) { return input.format == PatchFormat::Xdelta; });
        const auto unpatched = UnpatchedInventoryHashes(block);
        const bool ppfBaseline =
            !packages.empty() && !xdelta && Legacy::UsesPpfBaseline(inputs, packages, Sha256Of(baseline), unpatched);
        const RawSectorReader read = [image](uint32_t lba) {
            return image->Read(lba);
        };
        SectorPlan baselineWrites;
        if (ppfBaseline) {
            SectorBuilder writes, overlay;
            pending->builder.Finish().ForEachWrite([&](uint64_t offset, auto bytes) { overlay.AddRaw(offset, bytes); });
            const auto source = Legacy::RawSource(image->SectorCount(), read);
            for (const auto & input : inputs) {
                Legacy::PpfWrites(input, source).ForEachWrite([&](uint64_t offset, auto bytes) {
                    writes.AddRaw(offset, bytes);
                    overlay.AddRaw(offset, bytes);
                });
            }
            baselineWrites = writes.Finish();
            const auto captured = CaptureInventory(overlay.Finish());
            baseline =
                EncodePpf3(captured.plan, block, std::string(InventoryDescription) + (captured.highp ? "1" : "0"));
            spdlog::debug(
                "[Ketchup] Selected PPFs supply the packages' declared baseline; positional baseline mode retained.");
        }
        Packages::Inputs packageInputs;
        if (!packages.empty()) {
            packageInputs = Packages::Load(
                std::move(packages), { "psx-disc", profile->game, image->Sha256(), Sha256Of(baseline) },
                [](const auto & path) { return Packages::ReadBytes(path); }, unpatched);
        }
        if (!packageInputs.key.empty()) {
            packageInputs.key = OfficialCacheKey(packageInputs.key, inventory.identity);
        }
        const auto key = ppfBaseline
            ? packageInputs.key
            : Legacy::Key(inputs, image->Sha256(), baseline, packageInputs.key, inventory.identity);
        if (xdelta) {
            spdlog::debug(
                "[Ketchup] Legacy PSX import uses verified washed source {}; retail xdelta "
                "target-window checksums are intentionally not verified. Logical layouts and rebuilt output are verified.",
                image->Sha256());
        }
        const auto directory = Hooks().ModuleLocation().parent_path() / L"ketchup-cache";
        const auto cleanup = [](DWORD error) {
            spdlog::error("[Ketchup] Could not remove incomplete cache file (Windows error {}).", error);
        };
        const bool prove = !M2Config::sKetchupInventoryDirectory.empty();
        auto build = Remember((ppfBaseline ? "package " : "legacy ") + key, prove, [&] {
            return ppfBaseline
                ? Packages::BuildOrLoad(
                      packageInputs, image->SectorCount(), read, baseline, block, directory, cleanup, prove)
                : Legacy::BuildOrLoad(inputs, image->SectorCount(), read, image->Sha256(), baseline, block,
                      directory / L"psx", cleanup, packageInputs, inventory.identity, prove);
        });
        if (ppfBaseline) {
            SectorBuilder output;
            baselineWrites.ForEachWrite([&](uint64_t offset, auto bytes) { output.AddRaw(offset, bytes); });
            build.prepared.plan.ForEachWrite([&](uint64_t offset, auto bytes) { output.AddRaw(offset, bytes); });
            build.prepared.plan = output.Finish();
        }
        std::set<std::string> selectedNames;
        for (const auto & patch : inputs) {
            selectedNames.insert(patch.group.empty() ? patch.label : patch.group);
        }
        for (const auto & package : packageInputs.packages) {
            selectedNames.insert(package.id);
        }
        ReportOfficialOverlaps(*profile, image, inventory.plan, build.prepared, block, selectedNames,
            (ppfBaseline ? directory : directory / L"psx") / (key + ".overlaps"), build.hit);
        if (!M2Config::sKetchupInventoryDirectory.empty() && build.proof.SectorCount()
            && !pending->proof.Include(build.proof)) {
            throw std::runtime_error("Legacy import payload read proof could not be armed");
        }
        Disc->packagePrepared = true;
        Disc->preparedHighp = inventory.conditional ? std::optional<bool>(inventory.highp) : std::nullopt;
        for (const auto & package : packageInputs.packages) {
            spdlog::info("[Ketchup] Mod package: {}.", Packages::Describe(package));
        }
        spdlog::info("[Ketchup] Prepared {} patches and {} mod packages{}.", selected.size(),
            packageInputs.packages.size(), build.hit ? " from cache" : "");
        spdlog::debug("[Ketchup] Prepared {} legacy patches, {} packages, {} rebuilt stages, {} patched ISO files; "
                      "cache {} ({}), {} bytes; {} mode, TOC unchanged.",
            selected.size(), packageInputs.packages.size(), build.prepared.stages.size(), build.prepared.files.size(),
            build.hit ? "hit" : "created", key, build.prepared.plan.ByteCount(),
            ppfBaseline ? "PPF baseline" : "semantic");
        return std::move(build.prepared.plan);
#else
        static_cast<void>(selected);
        static_cast<void>(packages);
        throw std::runtime_error("Legacy composition requires the supported x64 native PSX backend");
#endif
    }
    catch (const std::runtime_error & error) {
        spdlog::error("[Ketchup] Could not prepare the selected patches and mod packages: {}.", error.what());
    }
    catch (const std::logic_error & error) {
        spdlog::error("[Ketchup] Could not prepare the selected patches and mod packages: {}.", error.what());
    }
    if (Disc) {
        Disc->Reject();
    }
    return {};
}

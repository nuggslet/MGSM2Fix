#include "stdafx.h"
#include "ketchup_assets.h"
#include "ketchup_disk_file.h"
#include "m2fix.h"
#include "ketchup_native_bindings_mgs1_disc.h"
#include "ketchup_native_bindings_bc1.h"
#include "ketchup_native_bindings_gb.h"
#include "ketchup_native_bindings_gradius_assets.h"
#include "ketchup_native_bindings_dominus_host.h"
#include "ketchup_native_bindings_rayz_assets.h"
#include "ketchup_native_bindings_darius_assets.h"
#include "ketchup_native_bindings_gdarius_consumer.h"
#include "ketchup_native_bindings_night_cartridges.h"
#include "ketchup_native_bindings_advance.h"
#include "ketchup_native_bindings_anniversary.h"
#include "ketchup_native_bindings_contra.h"
#include "ketchup_native_bindings_namco1.h"
#include "ketchup_native_bindings_namco2.h"

namespace Ketchup::Assets
{
    namespace
    {
        // mods\ALL; set once before the resolver hook is installed.
        std::shared_ptr<const Catalog> SessionCatalog = std::make_shared<const Catalog>();
        // The running game's packages. The file worker reads it while the script thread swaps it.
        std::atomic<std::shared_ptr<const Catalog>> GameCatalog;
        size_t GameDepth = 0;
        bool ResolverHooked = false;
        // Why raw replacements cannot be served, when the resolver hook could not be installed.
        std::string ResolverError = "MGSM2Fix cannot replace raw assets in this collection";

        std::filesystem::path ModsRoot()
        {
            return M2Hook::GetInstance().ModuleLocation().parent_path() / L"mods";
        }

        std::shared_ptr<const Replacement> Hold(
            const std::shared_ptr<const Catalog> & catalog, const Replacement * replacement)
        {
            return replacement ? std::shared_ptr<const Replacement>(catalog, replacement) : nullptr;
        }

        std::shared_ptr<const Replacement> Lookup(const std::string & name, bool decompress)
        {
            if (auto found = Hold(SessionCatalog, SessionCatalog->Find(name, decompress))) {
                return found;
            }
            const auto game = GameCatalog.load();
            return game ? Hold(game, game->Find(name, decompress)) : nullptr;
        }

        std::shared_ptr<const Replacement> LookupRange(const std::string & name, uint64_t offset, uint64_t length)
        {
            if (auto found = Hold(SessionCatalog, SessionCatalog->FindRange(name, offset, length))) {
                return found;
            }
            const auto game = GameCatalog.load();
            return game ? Hold(game, game->FindRange(name, offset, length)) : nullptr;
        }

        // Package backends served by a native source adapter, all gated by [Ketchup] Enabled.
        constexpr std::string_view SourceBackends[] {
            "psx-disc",
            "psx-memory",
            "gb-rom",
            "ds-files",
            "nes-rom",
            "snes-rom",
            "md-rom",
            "gba-rom",
            "sms-rom",
            "megacd-disc",
            "arcade-roms",
        };

        // ROM, bundle and DLC sources belong to the console package backends while [Ketchup] Enabled is on.
        void CheckSources(const Catalog & catalog)
        {
            catalog.CheckSourceConflicts(ModsRoot(), [](const std::string & backend) {
                return M2Config::bKetchupEnabled
                    && (backend.empty()
                        || std::find(std::begin(SourceBackends), std::end(SourceBackends), backend)
                            != std::end(SourceBackends));
            });
        }

        void PrepareRaw(Catalog & catalog)
        {
            catalog.PrepareRaw(ModsRoot().parent_path() / L"ketchup-cache" / L"assets", [](DWORD error) {
                spdlog::warn("[Ketchup] [Assets] Could not delete an incomplete mod cache file (Windows error {}).", error);
            });
        }

        // mods\ALL applies to every game, so patches for one game's image or ROM belong in that game's folder.
        void ReportSharedPatches(const std::filesystem::path & all)
        {
            try {
                const std::filesystem::path roots[] { all };
                for (const auto & package : Packages::DiscoverManifests(roots)) {
                    if (Packages::HasData(package)) {
                        spdlog::error("[Ketchup] {} in mods\\ALL has patches, which are ignored there. "
                            "Put mods that patch a game in that game's mod folder.", package.name);
                    }
                }
            } catch (const std::exception &) {
                // Broken packages are reported when their scripts or assets load.
            }
        }

        // Each package's assets folder, combined; two packages replacing the same asset is an error.
        Catalog FromPackages(const std::vector<Packages::Package> & packages)
        {
            Catalog result;
            for (const auto & package : packages) {
                try {
                    result.Add(Catalog::FromPackage(package.assets));
                } catch (const std::exception & error) {
                    throw std::invalid_argument(package.id + ": " + error.what());
                }
            }
            return result;
        }

        namespace Native = NativeBindings::Profiles;
        struct Profile
        {
            M2FixGame game;
            const NativeBindings::Profile *bindings;
            uint32_t resolve;
        };
#ifdef _WIN64
        constexpr Profile Profiles[] {
            { M2FixGame::MGS1, &Native::MGS1Disc::profile, 0x687AA0 },
            { M2FixGame::MGSR, &Native::BC1::profile, 0x14BFB0 },
            { M2FixGame::MGSGB, &Native::GB::profile, 0xFE030 },
            { M2FixGame::Gradius, &Native::GradiusAssets::profile, 0x6374A0 },
            { M2FixGame::DraculaDominus, &Native::DominusHost::profile, 0x1966B0 },
            { M2FixGame::Ray, &Native::RayzAssets::profile, 0x6936F0 },
        };
#else
        constexpr Profile Profiles[] {
            { M2FixGame::Darius, &Native::DariusAssets::profile, 0x1BD1C0 },
            { M2FixGame::Darius101, &Native::GDariusConsumer::profile, 0x2CAAB0 },
            { M2FixGame::NightStrikers, &Native::NightCartridges::profile, 0x1D31C0 },
            { M2FixGame::DraculaAdvance, &Native::Advance::profile, 0x14E430 },
            { M2FixGame::Dracula, &Native::Anniversary::profile, 0x177E60 },
            { M2FixGame::Contra, &Native::Contra::profile, 0x198D10 },
            { M2FixGame::NMA1, &Native::Namco1::profile, 0x100910 },
            { M2FixGame::NMA2, &Native::Namco2::profile, 0x100910 },
        };
#endif

        // MFileReadTask fields. The worker's priority sort keys queued tasks by their requested name, so
        // replacements are redirected only once the archive resolver dequeues them.
        struct Task
        {
            uint32_t id;
            DiskFile::NativeString name, resolved, archive;
            void *output, *size, *status;
            bool decompress;
            int32_t format;
            uint64_t offset, length;
        };
#ifdef _WIN64
        static_assert(offsetof(Task, name) == 0x08 && offsetof(Task, resolved) == 0x28
            && offsetof(Task, decompress) == 0x80 && offsetof(Task, offset) == 0x88 && offsetof(Task, length) == 0x90);
#else
        static_assert(offsetof(Task, name) == 0x04 && offsetof(Task, resolved) == 0x1C
            && offsetof(Task, decompress) == 0x58 && offsetof(Task, offset) == 0x60 && offsetof(Task, length) == 0x68);
#endif

#ifdef _WIN64
        void Resolve(Task *task)
#else
        void __fastcall Resolve(Task *task, uintptr_t edx)
#endif
        {
            static auto & hooks = M2Hook::GetInstance("ketchup-assets");
#ifdef _WIN64
            const auto original = [&] { hooks.Invoke<void>(Resolve, task); };
#else
            const auto original = [&] { hooks.Invoke<void>(Resolve, task, edx); };
#endif
            try {
                std::shared_ptr<const Replacement> replacement;
                if (!task->resolved.size) {
                    // Archive existence and size queries leave decompress uninitialised, so match by suffix alone.
                    const auto name = std::string(task->name.View());
                    replacement = task->offset || task->length ? LookupRange(name, task->offset, task->length)
                                                               : Lookup(name, true);
                }
                if (!replacement || !replacement->raw) {
                    return original();
                }
                // The resolver copies the requested name into its own string; swapping afterwards leaves both
                // strings allocated by the game.
                const auto requested = task->name;
                task->name = {};
                task->name.storage.large = replacement->nativeFile.c_str();
                task->name.size = replacement->nativeFile.size();
                task->name.capacity = (std::max)(size_t { 16 }, task->name.size);
                original();
                task->name = task->resolved;
                task->resolved = requested;
                task->decompress = false;
                if (!task->offset && !task->length) {
                    task->length = replacement->size;
                }
            }
            catch (const std::exception & error) {
                spdlog::critical(
                    "[Ketchup] [Assets] Could not read a modded asset: {}. The game cannot continue.", error.what());
                std::terminate();
            }
        }
    } // namespace

    std::shared_ptr<const Replacement> Find(const std::string & name)
    {
        return Lookup(name, false);
    }

    void Load()
    {
        const auto mods = ModsRoot();
        const auto all = mods / L"ALL";
        if (M2Fix::Game() != M2FixGame::MGS1in4) {
            std::error_code error;
            std::filesystem::create_directories(all, error);
            if (error) {
                spdlog::warn("[Ketchup] Could not create the mod folder mods\\ALL: {}.", error.message());
            }
            ReportSharedPatches(all);
        }
        if (!M2Config::bKetchupAssets) {
            return;
        }
        try {
            auto prepared = Catalog::Discover(all);
            if (M2Fix::Game() == M2FixGame::MGS1in4) {
                if (!prepared.Files().empty()) {
                    throw std::invalid_argument("MGS1in4 is intentionally excluded from Ketchup modding");
                }
                return;
            }
            // A broken package should not stop the game, so the assets of mods\ALL packages are left out on their own.
            try {
                const std::filesystem::path roots[] { all };
                prepared.Add(FromPackages(Packages::DiscoverAssets(roots)));
            } catch (const std::exception & error) {
                spdlog::error("[Ketchup] [Assets] Assets from mod packages in mods\\ALL not applied: {}.", error.what());
            }
            CheckSources(prepared);
            uintptr_t resolve = 0;
            const auto profile = std::find_if(std::begin(Profiles), std::end(Profiles),
                [](const auto & entry) { return entry.game == M2Fix::Game(); });
            if (profile != std::end(Profiles)) {
                try {
                    const auto bindings = NativeBindings::Observe(
                        reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr)), *profile->bindings);
                    resolve = bindings->Address(profile->resolve, 16);
                } catch (const std::exception & error) {
                    ResolverError = error.what();
                }
            }
            if (prepared.HasRaw()) {
                if (!resolve) {
                    throw std::invalid_argument(ResolverError);
                }
                PrepareRaw(prepared);
            }
            SessionCatalog = std::make_shared<const Catalog>(std::move(prepared));
            // Hooked even without raw replacements here, for the raw assets of game mods.
            if (resolve) {
                if (M2Hook::GetInstance("ketchup-assets")
                        .Hook(reinterpret_cast<void *>(resolve), Resolve, "[Ketchup] [Assets] archive resolver")) {
                    ResolverHooked = true;
                } else if (SessionCatalog->HasRaw()) {
                    throw std::runtime_error("Could not install native archive resolver hook");
                } else {
                    ResolverError = "Could not install the archive resolver hook";
                }
            }
            for (const auto & [name, replacement] : SessionCatalog->Files()) {
                spdlog::debug("[Ketchup] [Assets] {} ({})", name, replacement.raw ? "raw" : "JSON");
            }
            spdlog::info("[Ketchup] [Assets] {} asset replacements loaded.", SessionCatalog->Files().size());
        }
        catch (const std::exception & error) {
            spdlog::critical(
                "[Ketchup] [Assets] Could not load asset mods: {}. Fix or remove the mods in mods\\ALL and restart.",
                error.what());
            std::terminate();
        }
    }

    void BeginGame(std::span<const std::filesystem::path> folders)
    {
        if (GameDepth++ || !M2Config::bKetchupAssets || M2Fix::Game() == M2FixGame::MGS1in4) {
            return;
        }
        try {
            const auto packages = Packages::DiscoverAssets(folders);
            if (packages.empty()) {
                return;
            }
            auto catalog = FromPackages(packages);
            SessionCatalog->RequireDisjoint(catalog);
            CheckSources(catalog);
            if (catalog.HasRaw()) {
                if (!ResolverHooked) {
                    throw std::invalid_argument(ResolverError);
                }
                PrepareRaw(catalog);
            }
            for (const auto & [name, replacement] : catalog.Files()) {
                spdlog::debug("[Ketchup] [Assets] {} ({})", name, replacement.raw ? "raw" : "JSON");
            }
            const auto count = catalog.Files().size();
            GameCatalog.store(std::make_shared<const Catalog>(std::move(catalog)));
            spdlog::info("[Ketchup] [Assets] {} asset replacement{} loaded from game mods.", count, count == 1 ? "" : "s");
        }
        catch (const std::exception & error) {
            spdlog::error(
                "[Ketchup] [Assets] Game asset mods not applied: {}. The game will load without them.", error.what());
        }
    }

    void EndGame()
    {
        if (!GameDepth || --GameDepth) {
            return;
        }
        if (GameCatalog.exchange(nullptr)) {
            spdlog::info("[Ketchup] [Assets] Game asset mods switched off.");
        }
    }
} // namespace Ketchup::Assets
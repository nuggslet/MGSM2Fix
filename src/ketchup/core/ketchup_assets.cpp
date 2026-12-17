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
        Catalog ActiveCatalog;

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
                const Replacement *replacement = nullptr;
                if (!task->resolved.size) {
                    // Archive existence and size queries leave decompress uninitialised, so match by suffix alone.
                    const auto name = std::string(task->name.View());
                    replacement = task->offset || task->length ? ActiveCatalog.FindRange(name, task->offset, task->length)
                                                               : ActiveCatalog.Find(name, true);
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

    const Catalog & Current()
    {
        return ActiveCatalog;
    }

    void Load()
    {
        if (M2Fix::Game() != M2FixGame::MGS1in4) {
            const auto mods = M2Hook::GetInstance().ModuleLocation().parent_path() / L"mods";
            for (const auto * folder : { L"ASSETS", L"SCRIPTS" }) {
                std::error_code error;
                std::filesystem::create_directories(mods / folder, error);
                if (error) {
                    spdlog::warn("[Ketchup] Could not create the mod folder mods\\{}: {}.",
                        std::filesystem::path(folder).string(), error.message());
                }
            }
        }
        if (!M2Config::bKetchupAssets) {
            return;
        }
        try {
            const auto game = M2Hook::GetInstance().ModuleLocation().parent_path();
            auto prepared = Catalog::Discover(game / L"mods" / L"ASSETS");
            if (prepared.Files().empty()) {
                return;
            }
            if (M2Fix::Game() == M2FixGame::MGS1in4) {
                throw std::invalid_argument("MGS1in4 is intentionally excluded from Ketchup modding");
            }
            // A package without a backend takes its folder's, which is always a source backend.
            prepared.CheckSourceConflicts(game / L"mods", [](const std::string & backend) {
                return M2Config::bKetchupEnabled
                    && (backend.empty()
                        || std::find(std::begin(SourceBackends), std::end(SourceBackends), backend)
                            != std::end(SourceBackends));
            });
            if (prepared.HasRaw()) {
                auto & hooks = M2Hook::GetInstance("ketchup-assets");
                const auto profile = std::find_if(std::begin(Profiles), std::end(Profiles),
                    [](const auto & entry) { return entry.game == M2Fix::Game(); });
                if (profile == std::end(Profiles)) {
                    throw std::invalid_argument("No verified native archive-reader contract for this title");
                }
                const auto bindings =
                    NativeBindings::Observe(reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr)), *profile->bindings);
                const auto resolve = bindings->Address(profile->resolve, 16);
                prepared.PrepareRaw(game / L"ketchup-cache" / L"assets", [](DWORD error) {
                    spdlog::warn(
                        "[Ketchup] [Assets] Could not delete an incomplete mod cache file (Windows error {}).", error);
                });
                ActiveCatalog = std::move(prepared);
                if (!hooks.Hook(reinterpret_cast<void *>(resolve), Resolve, "[Ketchup] [Assets] archive resolver")) {
                    throw std::runtime_error("Could not install native archive resolver hook");
                }
            } else {
                ActiveCatalog = std::move(prepared);
            }
            for (const auto & [name, replacement] : ActiveCatalog.Files()) {
                spdlog::debug("[Ketchup] [Assets] {} ({})", name, replacement.raw ? "raw" : "JSON");
            }
            spdlog::info("[Ketchup] [Assets] {} asset replacements loaded.", ActiveCatalog.Files().size());
        }
        catch (const std::exception & error) {
            spdlog::critical(
                "[Ketchup] [Assets] Could not load asset mods: {}. Fix or remove the mods in mods\\ASSETS and restart.",
                error.what());
            std::terminate();
        }
    }
} // namespace Ketchup::Assets

#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_ds_host.h"
#include "ketchup_ds_glyph.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_dominus_host.h"

namespace
{
    namespace DS = Ketchup::DS;
    namespace Packages = Ketchup::Packages;
    namespace Backend = Ketchup::Backend;
    namespace Cartridge = Ketchup::CartridgeHost;

    constexpr Backend::Target Target { "[DS]", L"ds" };

    // Offline binding identifiers; see ketchup_native_bindings_dominus_host.h.
    constexpr uint32_t HostServiceKey = 0x3FA10;
    constexpr uint32_t LoadTitleModuleKey = 0x299D0;

    // The frontend's title owner keeps the handle of its loaded title DLL here.
    constexpr size_t TitleModuleOffset = 1320;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_ds", GetModuleHandleW(nullptr));
        return hooks;
    }

    struct PreparedTitle
    {
        const DS::Title & title;
        DS::ReadLock data, index;
        std::unique_ptr<DS::ReadLock> messages;
        std::string dataPath, indexPath, messagePath, report;

        PreparedTitle(const DS::Title & item, const DS::CachedBundle & build)
            : title(item), data(build.directory / L"files.bin"), index(build.directory / L"files_info.psb"),
              dataPath(DS::NativePath(build.directory / L"files.bin")),
              indexPath(DS::NativePath(build.directory / L"files_info.psb"))
        {
            if (data.Read(Packages::AssetLimit) != build.output.data
                || index.Read(DS::IndexLimit) != build.output.index) {
                throw std::runtime_error("DS cache changed before native publication");
            }

            if (!build.output.messages.empty()) {
                messages = std::make_unique<DS::ReadLock>(build.directory / L"message.psb");
                messagePath = DS::NativePath(build.directory / L"message.psb");
                if (messages->Read(DS::IndexLimit) != build.output.messages) {
                    throw std::runtime_error("DS message cache changed before native publication");
                }
            }
        }
    };

    std::unique_ptr<PreparedTitle> BuildTitle(const DS::Title & title, const std::filesystem::path & game)
    {
        const auto mods = Backend::ModRoot() / (std::string(title.id) + "DS");
        if (!std::filesystem::exists(mods)) {
            return {};
        }

        auto packages = Packages::Discover(mods);
        if (packages.empty()) {
            spdlog::debug("[Ketchup] [DS] {}: no mods enabled.", title.id);
            return {};
        }

        const auto root = game / L"windata" / L"alldata" / title.directory / L"data";
        DS::Bundle source { Packages::ReadBytes(root / L"files.bin"),
            Packages::ReadBytes(root / L"files_info.psb", DS::IndexLimit) };
        if (std::any_of(
                packages.begin(), packages.end(), [](const auto & package) { return package.dsText.has_value(); })) {
            source.messages = Packages::ReadBytes(root / L"message.psb", DS::IndexLimit);
        }

        const auto identity = DS::Identity(source);
        if (identity != title.sourceSha256) {
            throw std::invalid_argument("Unsupported bundle/index identity");
        }

        const DS::Index index(source.index, source.data.size());
        spdlog::debug("[Ketchup] [DS] {} source: {} bundle bytes, {} indexed resources, pair SHA-256 {}.", title.id,
            source.data.size(), index.Entries().size(), identity);

        const auto start = std::chrono::steady_clock::now();
        const auto inputs =
            Packages::Load(std::move(packages), { "ds-files", std::string(title.game), identity, identity },
                [](const auto & path) { return Packages::ReadBytes(path); });
        const auto build =
            DS::BuildOrLoad(inputs, source, game / L"ketchup-cache" / Target.cache / title.directory, [](DWORD error) {
                spdlog::warn("[Ketchup] [DS] Could not delete an incomplete mod cache file (Windows error {}).", error);
            });
        auto prepared = std::make_unique<PreparedTitle>(title, build);
        const auto elapsed =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

        spdlog::debug("[Ketchup] [DS] {}: {} packages, {} relocated resources, {} bundle bytes, cache {} in {:.1f} ms; "
                      "bundle SHA-256 {}, index SHA-256 {}.",
            title.id, inputs.packages.size(), DS::Targets(inputs).size(), build.output.data.size(),
            build.hit ? "hit" : "created", elapsed, Ketchup::Sha256Of(build.output.data),
            Ketchup::Sha256Of(build.output.index));
        if (prepared->messages) {
            spdlog::debug("[Ketchup] [DS] {}: literal text enabled; message SHA-256 {}.", title.id,
                Ketchup::Sha256Of(build.output.messages));
        }
        prepared->report = fmt::format("[Ketchup] [DS] {}: {} mods applied.", title.id, inputs.packages.size());
        return prepared;
    }

    std::unique_ptr<PreparedTitle> PrepareTitle(const DS::Title & title, const std::filesystem::path & game)
    {
        return Cartridge::TryPrepare([&] { return BuildTitle(title, game); },
            [&](const char *error) {
                spdlog::error("[Ketchup] [DS] Mods not applied to {}: {}. It will load unmodified.", title.id, error);
            });
    }

    struct Interception
    {
        std::vector<std::unique_ptr<PreparedTitle>> titles;
        std::vector<DS::Route> routes;
        std::unique_ptr<DS::DawnGlyph> glyph;
        bool wantsLiterals = false;
        std::atomic<bool> literalReady { false }, literalRejected { false };
    };

    std::unique_ptr<Interception> State;

    // Each title is prepared and rejected on its own; this only fails when collecting them does.
    std::unique_ptr<Interception> CollectTitles()
    {
        const auto game = Backend::GameRoot();
        auto prepared = std::make_unique<Interception>();
        for (const auto & title : DS::Titles) {
            if (auto files = PrepareTitle(title, game)) {
                prepared->routes.push_back({ title.dataRequest, title.indexRequest, files->dataPath.c_str(),
                    files->indexPath.c_str(), files->messages ? files->messagePath.c_str() : nullptr });
                prepared->wantsLiterals = prepared->wantsLiterals || files->messages != nullptr;
                prepared->titles.push_back(std::move(files));
            }
        }
        return prepared;
    }

    int16_t __fastcall DrawLiteral(uint16_t code, int style, int32_t *pixels, int forcedWidth)
    {
        return State->glyph->DrawCharacter(code, style, pixels, forcedWidth);
    }

    void RejectLiterals(const char *error)
    {
        State->literalReady.store(false);
        if (!State->literalRejected.exchange(true)) {
            spdlog::error("[Ketchup] [DS] Mods not applied to DRA01: {}. It will load unmodified.", error);
        }
    }

    // The glyph reader lives in the unloadable Dawn title DLL, so DawnGlyph keeps owning that one hook
    // directly: it has to be removed before each unload and created again after each load.
    void PrepareGlyph(HMODULE module)
    {
        if (!module) {
            throw std::runtime_error("Dawn module is not loaded at the literal-reader boundary");
        }

        State->glyph = std::make_unique<DS::DawnGlyph>(module, DrawLiteral);
        if (!State->glyph->reader.enable()) {
            State->glyph.reset();
            throw std::runtime_error("Could not activate Dawn literal glyph-reader hook");
        }

        State->literalReady.store(true);
        spdlog::debug("[Ketchup] [DS] Dawn literal glyph reader active for tokens 0x0100-0x0117.");
    }

    bool TryPrepareGlyph(HMODULE module)
    {
        return Cartridge::TryPrepare(
            [&] {
                PrepareGlyph(module);
                return true;
            },
            RejectLiterals);
    }

    const char *__fastcall LoadTitleModule(uintptr_t owner, int title)
    {
        // The native loader frees its preceding DLL. Remove its hook while that DLL still exists.
        if (State->glyph
            && reinterpret_cast<void *>(*reinterpret_cast<const uintptr_t *>(owner + TitleModuleOffset))
                == State->glyph->image) {
            State->literalReady.store(false);
            State->glyph.reset();
        }

        const auto result = Hooks().Invoke<const char *>(LoadTitleModule, owner, title);
        if (title == 0 && !State->literalRejected.load() && !State->glyph) {
            TryPrepareGlyph(*reinterpret_cast<HMODULE *>(owner + TitleModuleOffset));
        }
        return result;
    }

    void __fastcall HostService(uint32_t operation, const uintptr_t *arguments)
    {
        if (State->wantsLiterals && operation >= 4 && operation <= 7 && arguments && arguments[0]) {
            const std::string_view path(reinterpret_cast<const char *>(arguments[0]));
            if ((path == DS::Titles[0].dataRequest || path == DS::Titles[0].indexRequest || path == DS::MessageRequest)
                && !State->literalReady.load()) {
                RejectLiterals("Native resource request preceded a ready literal glyph reader");
                Hooks().Invoke<void>(HostService, operation, arguments);
                return;
            }
        }

        const auto routed = DS::Redirect(operation, arguments, State->routes);
        Hooks().Invoke<void>(HostService, operation, routed ? routed->data() : arguments);
        if (routed && (operation == 4 || operation == 5)) {
            spdlog::debug("[Ketchup] [DS] Native {} request completed for {} through verified cache.",
                operation == 4 ? "buffer" : "PSB", reinterpret_cast<const char *>(arguments[0]));
        }
    }

    // A failure here rejects literal text only; resource routing still goes ahead.
    void InstallLiterals(const Ketchup::NativeBindings::Image & bindings)
    {
        Cartridge::TryPrepare(
            [&] {
                if (!Hooks().Hook(reinterpret_cast<void *>(bindings.Address(LoadTitleModuleKey)), LoadTitleModule,
                        "[Ketchup] [DS] Native title-module lifetime")) {
                    RejectLiterals("Could not activate the native title-module lifetime hook");
                } else if (const auto module = GetModuleHandleW(L"dra01.dll")) {
                    PrepareGlyph(module);
                }
                return true;
            },
            RejectLiterals);
    }
} // namespace

void KetchupDS::CreateFolders()
{
    Backend::CreateModFolders(Target, DS::Titles, [](const auto & title) { return std::string(title.id) + "DS"; });
}

void KetchupDS::Load()
{
    std::string failure;
    auto prepared = Cartridge::TryPrepare(CollectTitles, [&failure](const char *error) { failure = error; });
    if (!prepared) {
        spdlog::error("[Ketchup] [DS] Mod support unavailable: {}. Games will load unmodified.", failure);
        return;
    }
    if (prepared->titles.empty()) {
        return;
    }

    // The hooks read this as soon as they are armed.
    State = std::move(prepared);
    const bool installed = Backend::Install(
        Target, Hooks(), Ketchup::NativeBindings::Profiles::DominusHost::profile, [](const auto & bindings) {
            const auto host = bindings.Address(HostServiceKey);
            if (State->wantsLiterals) {
                InstallLiterals(bindings);
            }

            // Arm resource routing last, once literal text is either ready or rejected.
            if (!Hooks().Hook(reinterpret_cast<void *>(host), HostService, "[Ketchup] [DS] Host service")) {
                throw std::runtime_error("Could not activate DS host-service hook");
            }
        });
    if (!installed) {
        State.reset();
        return;
    }

    for (const auto & title : State->titles) {
        if (!title->messages || !State->literalRejected.load()) {
            spdlog::info("{}", title->report);
        }
    }
}

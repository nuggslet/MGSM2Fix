#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_dominus_arcade_rom.h"
#include "ketchup_embedded_image.h"
#include "ketchup_arcade_host.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_dominus_arcade.h"
#include "ketchup_native_bindings_dominus_registry.h"

namespace
{
    namespace Dominus = Ketchup::DominusArcade;
    namespace Arcade = Ketchup::Arcade;
    namespace Image = Ketchup::EmbeddedImage;
    namespace Host = Ketchup::CartridgeHost;
    namespace Packages = Ketchup::Packages;
    namespace Backend = Ketchup::Backend;

    constexpr Backend::Target Target { "[Dominus] [Arcade]", L"dominus-arcade" };

    // Offline binding identifiers in ac_dracula.dll; see ketchup_native_bindings_dominus_arcade.h.
    constexpr uint32_t CreateKey = 0x13C0;
    constexpr uint32_t DestroyKey = 0x14A0;

    // Offline binding identifiers in emu_integration.dll; see ketchup_native_bindings_dominus_registry.h.
    constexpr uint32_t RegisterKey = 0x1BF0;
    constexpr uint32_t UnregisterKey = 0x1D70;

    // The 96-byte machine descriptor: four metadata QWORDs, then eight callbacks led by create and destroy.
    constexpr size_t DescriptorWords = 12;
    constexpr size_t DescriptorCallbacks = 4;

    // Board fields: its two memory maps, both CPUs, the PCM chip and the selected program bank.
    constexpr size_t BoardMainMemory = 448;
    constexpr size_t BoardSoundMemory = 456;
    constexpr size_t BoardMainCpu = 464;
    constexpr size_t BoardSoundCpu = 472;
    constexpr size_t BoardPcm = 488;
    constexpr size_t BoardBankIndex = 544;

    // Each CPU's pointer back to the memory map it executes from.
    constexpr size_t MainCpuMemory = 96;
    constexpr size_t SoundCpuMemory = 104;

    // Memory-map fields: the fixed ROM mapping (program or sound) and the banked program window.
    constexpr size_t MemoryFixed = 88;
    constexpr size_t MemoryBank = 112;

    // PCM chip source and length, and the Z80's breakpoint callback, which must stay absent.
    constexpr size_t PcmSource = 24;
    constexpr size_t PcmSize = 32;
    constexpr size_t SoundCpuCallback = 8376;

    void Reject(const char *error)
    {
        spdlog::error("[Ketchup] [Dominus] [Arcade] Could not restore original game data: {}. "
                      "Restart before starting another game.",
            error);
    }

    // Keeps the first failure of a creation, which StopCreation reports.
    auto Failure(std::string & failure)
    {
        return [&failure](const char *error) {
            if (failure.empty()) {
                failure = error;
            }
        };
    }

    // The game has no way to recover from a failed creation.
    [[noreturn]] void StopCreation(const std::string & failure)
    {
        spdlog::critical("[Ketchup] [Dominus] [Arcade] Cannot start the selected game with these mods: {}. "
                         "Fix or remove the mods and restart.",
            failure);
        std::terminate();
    }

    std::unique_ptr<Ketchup::NativeBindings::Image> CheckModule(HMODULE module)
    {
        auto bindings = Ketchup::NativeBindings::Observe(
            reinterpret_cast<uintptr_t>(module), Ketchup::NativeBindings::Profiles::DominusArcadeModule::profile);
        for (const auto & entry : Dominus::ModuleEntries) {
            bindings->Address(static_cast<uint32_t>(entry.rva));
        }
        return bindings;
    }

    struct ModuleLease
    {
        HMODULE module = nullptr;

        ModuleLease()
        {
            if (!GetModuleHandleExW(0, L"ac_dracula.dll", &module)) {
                throw std::system_error(
                    GetLastError(), std::system_category(), "Cannot retain the Haunted Castle module");
            }
        }

        ~ModuleLease()
        {
            if (!FreeLibrary(module)) {
                spdlog::warn(
                    "[Ketchup] [Dominus] [Arcade] Could not release the Haunted Castle module (Windows error {}).",
                    GetLastError());
            }
        }

        ModuleLease(const ModuleLease &) = delete;
        ModuleLease & operator=(const ModuleLease &) = delete;

        uintptr_t Base() const { return reinterpret_cast<uintptr_t>(module); }
    };

    struct Owner
    {
        ModuleLease module;
        std::unique_ptr<Ketchup::NativeBindings::Image> bindings;
        std::array<uintptr_t, Dominus::Sources.size()> sources {};
        std::unique_ptr<Image::View> image;
        void *machine = nullptr;
        std::string report;
    };

    // The registration hook targets emu_integration.dll rather than the executable, so it keeps its own
    // inline hook instead of joining an executable-scoped registry.
    struct Interception
    {
        Packages::Inputs inputs;
        safetyhook::InlineHook registry;

        explicit Interception(Packages::Inputs packages) : inputs(std::move(packages)) {}
    };

    std::unique_ptr<Interception> Registration;
    std::unique_ptr<Owner> Retained;
    std::mutex Lifetime;
    bool Poisoned = false;

    void Write(std::span<const Image::Change> changes, uintptr_t base)
    {
        Image::WriteProtected(changes, reinterpret_cast<void *>(base), [](DWORD error) {
            spdlog::critical(
                "[Ketchup] [Dominus] [Arcade] Could not restore memory protection on game data (Windows error {}).",
                error);
        });
    }

    uintptr_t Pointer(uintptr_t object, size_t offset)
    {
        if (!object) {
            throw std::invalid_argument("Missing Haunted Castle native binding owner");
        }
        return *reinterpret_cast<const uintptr_t *>(object + offset);
    }

    void CheckBindings(void *machine, std::span<const uintptr_t> sources)
    {
        const auto board = reinterpret_cast<uintptr_t>(machine);
        const auto main = Pointer(board, BoardMainMemory);
        const auto sound = Pointer(board, BoardSoundMemory);
        const auto cpu = Pointer(board, BoardMainCpu);
        const auto z80 = Pointer(board, BoardSoundCpu);
        const auto pcm = Pointer(board, BoardPcm);
        if (Pointer(cpu, MainCpuMemory) != main || Pointer(z80, SoundCpuMemory) != sound) {
            throw std::invalid_argument("Haunted Castle CPU memory binding changed");
        }

        Dominus::CheckBindings(sources,
            { Pointer(main, MemoryFixed), Pointer(main, MemoryBank), Pointer(sound, MemoryFixed),
                Pointer(pcm, PcmSource), Pointer(z80, SoundCpuCallback),
                *reinterpret_cast<const uint32_t *>(board + BoardBankIndex),
                *reinterpret_cast<const uint32_t *>(pcm + PcmSize) });
    }

    std::unique_ptr<Owner> PrepareOwner()
    {
        if (Poisoned || Retained) {
            throw std::runtime_error("A preceding ROM view is still retained; restart is required");
        }

        auto prepared = std::make_unique<Owner>();
        prepared->bindings = CheckModule(prepared->module.module);
        const auto base = prepared->module.Base();

        Arcade::Regions source;
        std::vector<Image::Binding> bindings;
        for (size_t i = 0; i < Dominus::Sources.size(); ++i) {
            const auto & entry = Dominus::Sources[i];
            prepared->sources[i] = prepared->bindings->Address(static_cast<uint32_t>(entry.rva), entry.bytes);
            auto bytes = std::span(reinterpret_cast<unsigned char *>(prepared->sources[i]), entry.bytes);
            if (Ketchup::Sha256Of(bytes) != entry.sha256) {
                throw std::invalid_argument("Unsupported loaded Haunted Castle ROM source");
            }
            source.emplace(Dominus::Names[i], Arcade::Bytes(bytes.begin(), bytes.end()));
            bindings.push_back({ bytes, Arcade::Bytes(bytes.begin(), bytes.end()) });
        }
        prepared->image = std::make_unique<Image::View>(std::move(bindings));

        auto transaction = Arcade::BuildOrLoad(Registration->inputs, Dominus::Title, source,
            Backend::GameRoot() / L"ketchup-cache" / Target.cache, [](DWORD error) {
                spdlog::warn(
                    "[Ketchup] [Dominus] [Arcade] Could not delete an incomplete mod cache file (Windows error {}).",
                    error);
            });
        std::map<size_t, Arcade::Bytes> replacements;
        for (size_t i = 0; i < Dominus::Names.size(); ++i) {
            const auto name = std::string(Dominus::Names[i]);
            if (transaction.regions.at(name) != source.at(name)) {
                replacements.emplace(i, std::move(transaction.regions.at(name)));
            }
        }

        spdlog::debug("[Ketchup] [Dominus] [Arcade] {}: cache {}; "
                      "native program/graphics/audio view retained through complete destruction.",
            Dominus::Title.directory, transaction.hit ? "hit" : "created");
        prepared->report = fmt::format("[Ketchup] [Dominus] [Arcade] {}: {} mods applied.", Dominus::Title.directory,
            Registration->inputs.packages.size());
        prepared->image->Select(std::move(replacements), [&](auto changes) { Write(changes, base); });
        return prepared;
    }

    void *__fastcall Create(uintptr_t a, uintptr_t b, uint32_t c, uint32_t extraInfo)
    {
        std::lock_guard lock(Lifetime);
        std::string failure;
        auto candidate = Host::TryPrepare(PrepareOwner, Failure(failure));
        if (!candidate) {
            StopCreation(failure);
        }

        const auto base = candidate->module.Base();
        const auto create = reinterpret_cast<void *(__fastcall *)(uintptr_t, uintptr_t, uint32_t, uint32_t)>(
            candidate->bindings->Address(CreateKey));
        const auto destroy = reinterpret_cast<void(__fastcall *)(void *)>(candidate->bindings->Address(DestroyKey));

        auto *machine = create(a, b, c, extraInfo);
        machine = Arcade::FinishCreation(
            machine,
            [&] {
                return Host::TryPrepare(
                    [&] {
                        CheckBindings(machine, candidate->sources);
                        return true;
                    },
                    Failure(failure));
            },
            destroy, Failure(failure));
        if (!machine) {
            Host::TryPrepare(
                [&] {
                    candidate->image->Select({}, [&](auto changes) { Write(changes, base); });
                    return true;
                },
                Failure(failure));
            StopCreation(failure);
        }

        candidate->image->Attach(machine);
        candidate->machine = machine;
        Retained = std::move(candidate);
        spdlog::info("{}", Retained->report);
        return machine;
    }

    uintptr_t __fastcall Destroy(void *machine)
    {
        std::lock_guard lock(Lifetime);
        if (!Retained || Retained->machine != machine) {
            spdlog::critical("[Ketchup] [Dominus] [Arcade] Cannot safely close Haunted Castle: "
                             "the running game does not match the modded one. "
                             "Restart the game.");
            std::terminate();
        }

        const auto base = Retained->module.Base();
        const auto destroy = reinterpret_cast<uintptr_t(__fastcall *)(void *)>(Retained->bindings->Address(DestroyKey));
        uintptr_t result = 0;
        const auto complete = Host::TryPrepare(
            [&] {
                Retained->image->DestroyOwner(
                    machine, [&] { result = destroy(machine); }, [&](auto changes) { Write(changes, base); });
                return true;
            },
            Reject);

        if (complete) {
            Retained.reset();
        } else {
            Poisoned = true;
        }
        return result;
    }

    uintptr_t __fastcall Register(const char *arch, const uint64_t *record)
    {
        if (!arch || std::string_view(arch) != Dominus::Title.arch) {
            return Registration->registry.fastcall<uintptr_t>(arch, record);
        }

        std::lock_guard lock(Lifetime);
        Dominus::Descriptor selected;
        std::string failure;
        const auto ready = Host::TryPrepare(
            [&] {
                if (Poisoned || Retained) {
                    throw std::runtime_error("A preceding Haunted Castle machine is still retained");
                }

                const auto module = GetModuleHandleW(L"ac_dracula.dll");
                if (!module || !record) {
                    throw std::invalid_argument("Missing Haunted Castle registration module or descriptor");
                }

                const auto bindings = CheckModule(module);
                std::array<uint64_t, Dominus::Callbacks.size()> callbacks;
                std::copy_n(record + DescriptorCallbacks, callbacks.size(), callbacks.begin());
                callbacks[0] = bindings->Address(CreateKey);
                callbacks[1] = bindings->Address(DestroyKey);
                for (const auto callback : callbacks) {
                    if (!bindings->Contains(callback, 1, true)) {
                        throw std::invalid_argument("Haunted Castle callback is outside its loaded module");
                    }
                }

                selected = Dominus::Redirect({ record, DescriptorWords }, callbacks,
                    reinterpret_cast<uintptr_t>(Create), reinterpret_cast<uintptr_t>(Destroy));
                return true;
            },
            Failure(failure));
        if (!ready) {
            StopCreation(failure);
        }

        // The certified integration registry copies all 96 bytes before this call returns.
        return Registration->registry.fastcall<uintptr_t>(arch, selected.data());
    }

    // True once the registration hook is armed, false when there is nothing to publish.
    bool Prepare()
    {
        const auto path = Backend::ModRoot() / Dominus::Title.directory;
        if (!std::filesystem::exists(path)) {
            return false;
        }

        auto packages = Packages::Discover(path);
        if (std::none_of(packages.begin(), packages.end(), [](const auto & item) { return item.enabled; })) {
            return false;
        }

        const auto identity = Arcade::Identity(Dominus::Title);
        auto inputs = Packages::Load(std::move(packages),
            { "arcade-roms", std::string(Dominus::Title.game), identity, identity },
            [](const auto & file) { return Packages::ReadBytes(file); });
        Arcade::Targets(inputs, Dominus::Title);

        // The executable statically imports this module; the registry hook survives title-DLL reloads.
        const auto integration = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"emu_integration.dll"));
        const auto bindings = Ketchup::NativeBindings::Observe(
            integration, Ketchup::NativeBindings::Profiles::DominusArcadeRegistry::profile);
        const auto address = bindings->Address(RegisterKey);
        bindings->Address(UnregisterKey);

        auto prepared = std::make_unique<Interception>(std::move(inputs));
        auto hook = safetyhook::InlineHook::create(reinterpret_cast<void *>(address),
            reinterpret_cast<void *>(Register), safetyhook::InlineHook::StartDisabled);
        if (!hook) {
            throw std::runtime_error("Could not prepare Dominus arcade registration hook");
        }
        prepared->registry = std::move(*hook);

        Registration = std::move(prepared);
        if (!Registration->registry.enable()) {
            throw std::runtime_error("Could not enable Dominus arcade registration hook");
        }

        spdlog::info("[Ketchup] [Dominus] [Arcade] Mod support ready.");
        return true;
    }
} // namespace

void KetchupDominusArcade::CreateFolders()
{
    Backend::CreateModFolders(
        Target, std::array { Dominus::Title }, [](const auto & title) { return title.directory; });
}

void KetchupDominusArcade::Load()
{
    if (Registration) {
        return;
    }

    std::string failure;
    if (Host::TryPrepare([]() -> std::optional<bool> { return Prepare(); }, Failure(failure))) {
        return;
    }

    Registration.reset();
    spdlog::error("[Ketchup] [Dominus] [Arcade] Mod support unavailable: {}. Games will load unmodified.", failure);
}

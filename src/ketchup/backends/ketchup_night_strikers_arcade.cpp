#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_night_strikers_arcade_rom.h"
#include "ketchup_embedded_image.h"
#include "ketchup_arcade_host.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_night_arcade.h"

namespace
{
    namespace Night = Ketchup::NightArcade;
    namespace Arcade = Ketchup::Arcade;
    namespace Embedded = Ketchup::EmbeddedImage;
    namespace Backend = Ketchup::Backend;
    namespace Host = Ketchup::CartridgeHost;
    namespace Packages = Ketchup::Packages;

    constexpr Backend::Target Target { "[Night Strikers] [Arcade]", L"night-arcade" };

    // The four boards, in the order every per-board table below uses.
    constexpr std::array<std::string_view, 4> Arches { "nightstr", "spacegun", "opwolf", "opthunder" };

    // Offline binding identifiers; see ketchup_native_bindings_night_arcade.h.
    constexpr std::array<uint32_t, 4> CreateKeys { 0x710C0, 0x800D0, 0x85620, 0x8AAB0 };
    constexpr std::array<uint32_t, 4> DestroyKeys { 0x700B0, 0x7F330, 0x848A0, 0x89D30 };
    constexpr std::array<uint32_t, 4> WitnessKeys { 0x7ADB9, 0x8231A, 0x88433, 0x8CC57 };
    constexpr uint32_t CreateCpuKey = 0x11D810;
    constexpr uint32_t DestroyCpuKey = 0x11DBC0;
    constexpr uint32_t CpuCommandKey = 0x12AC90;

    // The converted program mirrors the witnesses compare; only the first two boards have a sub CPU.
    constexpr std::array<uint32_t, 4> MainCopyKeys { 0x3F761A0, 0x42401A0, 0x43891B0, 0x44C91B0 };
    constexpr std::array<size_t, 4> MainCopySizes { 0x80000, 0x80000, 0x40000, 0x80000 };
    constexpr std::array<uint32_t, 2> SubCopyKeys { 0x3FF61A0, 0x42C01A0 };
    constexpr size_t SubCopySize = 0x40000;

    // The M68k command that installs idle hints, which a changed program must not keep.
    constexpr int IdleHintCommand = 13;

    std::array<std::optional<Packages::Inputs>, Night::Profiles.size()> TitlePackages;
    std::unique_ptr<Embedded::View> RomView;
    std::array<std::optional<size_t>, Night::Sources.size()> SourceSlots;
    std::array<uintptr_t, 4> MainCopies {};
    std::array<uintptr_t, 2> SubCopies {};
    Arcade::ExecutionPolicy Execution;
    std::mutex Lifetime;
    bool Poisoned = false;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_night_strikers_arcade", GetModuleHandleW(nullptr));
        return hooks;
    }

    void Reject(const char *error)
    {
        spdlog::error(
            "[Ketchup] [Night Strikers] [Arcade] Could not apply mods: {}. The selected game could not be started.",
            error);
    }

    void Unrestored(const char *error)
    {
        spdlog::error("[Ketchup] [Night Strikers] [Arcade] Could not restore original game data: {}. "
                      "Restart before starting another game.",
            error);
    }

    void Write(std::span<const Embedded::Change> changes)
    {
        Embedded::WriteProtected(changes, GetModuleHandleW(nullptr), [](DWORD error) {
            spdlog::critical("[Ketchup] [Night Strikers] [Arcade] Could not restore memory protection on game data "
                             "(Windows error {}).",
                error);
        });
    }

    struct Creation
    {
        size_t profile;
        Arcade::Prepared prepared;
        unsigned cpus = 0;
        bool published = false, failed = false;
    };

    thread_local Creation *Creating = nullptr;

    struct Scope
    {
        Creation *previous;

        explicit Scope(Creation *value) : previous(Creating) { Creating = value; }

        ~Scope() { Creating = previous; }
    };

    void *__fastcall CreateM68k(void *memory, void *owner)
    {
        auto *cpu = Hooks().Invoke<void *>(CreateM68k, memory, owner);
        if (Creating && cpu) {
            ++Creating->cpus;
            Execution.Set(cpu, Creating->prepared.generic[static_cast<size_t>(Arcade::Cpu::M68k)]);
        }
        return cpu;
    }

    uintptr_t __cdecl DestroyM68k(void *cpu)
    {
        return Execution.DestroyCpu(cpu, [&] { return Hooks().Invoke<uintptr_t>(DestroyM68k, cpu); });
    }

    uintptr_t __cdecl CommandM68k(void *cpu, int command, void *args)
    {
        const auto call = [&] {
            return Hooks().Invoke<uintptr_t>(CommandM68k, cpu, command, args);
        };
        return command == IdleHintCommand ? Execution.WithAcceleration(cpu, call) : call();
    }

    template<size_t family>
    void Witness(safetyhook::Context &)
    {
        if (!Creating) {
            return;
        }

        const auto ready = Host::TryPrepare(
            [&] {
                const auto check = [&](std::string_view name, uintptr_t address) {
                    const auto & bytes = Creating->prepared.regions.at(std::string(name));
                    const auto *native = reinterpret_cast<const unsigned char *>(address);
                    for (size_t i = 0; i < bytes.size(); i += 2) {
                        if (native[i] != bytes[i + 1] || native[i + 1] != bytes[i]) {
                            throw std::invalid_argument("Native program copy does not match the selected ROM view");
                        }
                    }
                };

                if (Creating->published) {
                    throw std::invalid_argument("Repeated native program-copy witness");
                }
                check("main.bin", MainCopies[family]);
                if constexpr (family < 2) {
                    check("sub.bin", SubCopies[family]);
                }
                Creating->published = true;
                return true;
            },
            Reject);

        if (!ready) {
            Creating->failed = true;
        }
    }

    // The ROM view outlives the owning native machine: road rendering and the audio devices read or
    // retain the embedded source pointers, so it is restored only once this destructor has finished.
    template<size_t family>
    uintptr_t __cdecl Destroy(void *machine)
    {
        std::lock_guard lock(Lifetime);
        uintptr_t result = 0;
        const auto completed = Host::TryPrepare(
            [&] {
                RomView->DestroyOwner(
                    machine, [&] { result = Hooks().Invoke<uintptr_t>(Destroy<family>, machine); }, Write);
                return true;
            },
            Unrestored);

        if (!completed) {
            Poisoned = true;
        }
        return result;
    }

    template<size_t family>
    void *__cdecl Create(uintptr_t a, uintptr_t b, uintptr_t c, int extraInfo)
    {
        std::lock_guard lock(Lifetime);
        std::optional<Creation> transaction;
        const auto ready = Host::TryPrepare(
            [&] {
                if (Poisoned) {
                    throw std::runtime_error("ROM view restoration failed; restart is required");
                }

                bool selected = false;
                for (size_t i = 0; i < TitlePackages.size(); ++i) {
                    if (Night::Profiles[i].title.arch == Arches[family] && TitlePackages[i]) {
                        selected = true;
                    }
                }

                std::map<size_t, Arcade::Bytes> replacements;
                if (selected) {
                    const auto profile = Night::Route(Arches[family], extraInfo);
                    if (TitlePackages[profile]) {
                        const auto & title = Night::Profiles[profile].title;
                        Arcade::Regions source;
                        for (const auto & region : title.regions) {
                            source.emplace(
                                region.name, RomView->Original(SourceSlots[Night::SourceIndex(region)].value()));
                        }

                        auto prepared = Arcade::BuildOrLoad(
                            *TitlePackages[profile], title, source,
                            Backend::GameRoot() / L"ketchup-cache" / Target.cache / title.game,
                            [](DWORD error) {
                                spdlog::warn(
                                    "[Ketchup] [Night Strikers] [Arcade] Could not delete an incomplete mod cache file "
                                    "(Windows error {}).",
                                    error);
                            },
                            [&](const Arcade::Regions & output) { Night::CheckOutput(title, source, output); });

                        for (const auto & region : title.regions) {
                            if (prepared.regions.at(std::string(region.name)) != source.at(std::string(region.name))) {
                                replacements.emplace(SourceSlots[Night::SourceIndex(region)].value(),
                                    prepared.regions.at(std::string(region.name)));
                            }
                        }
                        transaction.emplace(Creation { profile, std::move(prepared) });
                    }
                }

                RomView->Select(std::move(replacements), Write);
                return true;
            },
            Reject);

        if (!ready) {
            return nullptr;
        }

        Scope scope(transaction ? &*transaction : nullptr);
        auto *machine = Hooks().Invoke<void *>(Create<family>, a, b, c, extraInfo);
        if (transaction) {
            machine = Arcade::FinishCreation(
                machine,
                [&] {
                    return transaction->published && !transaction->failed
                        && transaction->cpus == (family < 2 ? 2u : 1u);
                },
                [&](void *owner) { Hooks().Invoke<void>(Destroy<family>, owner); }, Reject);
        }

        if (!machine) {
            const auto restored = Host::TryPrepare(
                [&] {
                    RomView->Select({}, Write);
                    return true;
                },
                Unrestored);
            if (!restored) {
                Poisoned = true;
            }
            return nullptr;
        }

        RomView->Attach(machine);
        if (transaction) {
            const auto & title = Night::Profiles[transaction->profile].title;
            spdlog::info("[Ketchup] [Night Strikers] [Arcade] {}: {} mods applied.", title.directory,
                TitlePackages[transaction->profile]->packages.size());
            spdlog::debug(
                "[Ketchup] [Night Strikers] [Arcade] {}: cache {}; native ROM data view retained; generic M68k={}.",
                title.directory, transaction->prepared.hit ? "hit" : "created",
                transaction->prepared.generic[static_cast<size_t>(Arcade::Cpu::M68k)]);
        }
        return machine;
    }

    // Loads every title's enabled packages; false when no title has any.
    bool Discover()
    {
        bool selected = false;
        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            const auto & title = Night::Profiles[i].title;
            const auto directory = Backend::ModRoot() / title.directory;
            if (!Backend::HasDirectory(directory)) {
                continue;
            }

            auto discovered = Packages::Discover(directory);
            if (std::none_of(discovered.begin(), discovered.end(), [](const auto & item) { return item.enabled; })) {
                continue;
            }

            const auto identity = Arcade::Identity(title);
            TitlePackages[i] =
                Packages::Load(std::move(discovered), { "arcade-roms", std::string(title.game), identity, identity },
                    [](const auto & file) { return Packages::ReadBytes(file); });
            Arcade::Targets(*TitlePackages[i], title);
            selected = true;
        }
        return selected;
    }

    void Attach(const Ketchup::NativeBindings::Image & bindings)
    {
        std::array<bool, Arches.size()> families {};
        std::set<size_t> selectedSources;
        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            if (!TitlePackages[i]) {
                continue;
            }

            const auto & title = Night::Profiles[i].title;
            for (size_t family = 0; family < Arches.size(); ++family) {
                if (title.arch == Arches[family]) {
                    families[family] = true;
                }
            }
            for (const auto & region : title.regions) {
                selectedSources.insert(Night::SourceIndex(region));
            }
        }

        std::vector<Embedded::Binding> sources;
        for (const auto index : selectedSources) {
            const auto & source = Night::Sources[index];
            auto bytes = std::span(reinterpret_cast<unsigned char *>(
                                       bindings.Address(static_cast<uint32_t>(source.rva), source.region.bytes)),
                source.region.bytes);
            if (Ketchup::Sha256Of(bytes) != source.region.sha256) {
                throw std::invalid_argument("Unsupported loaded embedded Night Strikers ROM source");
            }
            SourceSlots[index] = sources.size();
            sources.push_back({ bytes, Arcade::Bytes(bytes.begin(), bytes.end()) });
        }

        for (size_t i = 0; i < Arches.size(); ++i) {
            if (!families[i]) {
                continue;
            }
            MainCopies[i] = bindings.Address(MainCopyKeys[i], MainCopySizes[i]);
            if (i < SubCopyKeys.size()) {
                SubCopies[i] = bindings.Address(SubCopyKeys[i], SubCopySize);
            }
        }
        RomView = std::make_unique<Embedded::View>(std::move(sources));

        // Each hook is live as soon as it is installed, so the factories go last: by then the view,
        // the witnesses, the destructors and the CPU hooks a creation relies on are all in place.
        const std::array witnesses { Witness<0>, Witness<1>, Witness<2>, Witness<3> };
        const std::array destroys { Destroy<0>, Destroy<1>, Destroy<2>, Destroy<3> };
        const std::array creates { Create<0>, Create<1>, Create<2>, Create<3> };

        for (size_t i = 0; i < Arches.size(); ++i) {
            if (!families[i]) {
                continue;
            }
            const auto label = fmt::format("[Ketchup] [Night Strikers] [Arcade] {} ROM-copy witness", Arches[i]);
            if (!Hooks().MidHook(
                    reinterpret_cast<void *>(bindings.Address(WitnessKeys[i])), witnesses[i], label.c_str())) {
                throw std::runtime_error("Could not prepare native ROM-copy witness");
            }
        }

        for (size_t i = 0; i < Arches.size(); ++i) {
            if (!families[i]) {
                continue;
            }
            const auto label = fmt::format("[Ketchup] [Night Strikers] [Arcade] {} destructor", Arches[i]);
            Backend::Hook(Hooks(), bindings, DestroyKeys[i], destroys[i], label.c_str());
        }

        Backend::Hook(Hooks(), bindings, CreateCpuKey, CreateM68k, "[Ketchup] [Night Strikers] [Arcade] M68k creation");
        Backend::Hook(
            Hooks(), bindings, DestroyCpuKey, DestroyM68k, "[Ketchup] [Night Strikers] [Arcade] M68k destruction");
        Backend::Hook(
            Hooks(), bindings, CpuCommandKey, CommandM68k, "[Ketchup] [Night Strikers] [Arcade] M68k command");

        for (size_t i = 0; i < Arches.size(); ++i) {
            if (!families[i]) {
                continue;
            }
            const auto label = fmt::format("[Ketchup] [Night Strikers] [Arcade] {} factory", Arches[i]);
            Backend::Hook(Hooks(), bindings, CreateKeys[i], creates[i], label.c_str());
        }
    }
} // namespace

void KetchupNightStrikersArcade::CreateFolders()
{
    Backend::CreateModFolders(Target, Night::Profiles, [](const auto & profile) { return profile.title.directory; });
}

void KetchupNightStrikersArcade::Load()
{
    // Packages come first: with none enabled the executable is not even inspected.
    std::string failure;
    const auto selected = Host::TryPrepare(
        []() -> std::optional<bool> { return Discover(); }, [&failure](const char *error) { failure = error; });
    if (!selected) {
        spdlog::error(
            "[Ketchup] [Night Strikers] [Arcade] Mod support unavailable: {}. Games will load unmodified.", failure);
        return;
    }
    if (!*selected) {
        return;
    }

    const bool installed = Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::NightArcade::profile,
        [](const auto & bindings) { Attach(bindings); });

    if (!installed) {
        RomView.reset();
        return;
    }

    spdlog::info("[Ketchup] [Night Strikers] [Arcade] Mod support ready.");
}

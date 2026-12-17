#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_contra_arcade_rom.h"
#include "ketchup_embedded_image.h"
#include "ketchup_arcade_host.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_contra_arcade.h"

namespace
{
    namespace Contra = Ketchup::ContraArcade;
    namespace Arcade = Ketchup::Arcade;
    namespace Embedded = Ketchup::EmbeddedImage;
    namespace Backend = Ketchup::Backend;
    namespace Host = Ketchup::CartridgeHost;
    namespace Packages = Ketchup::Packages;

    constexpr Backend::Target Target { "[Contra] [Arcade]", L"contra-arcade" };

    // The two boards, in the order every per-board table below uses.
    constexpr std::array<std::string_view, 2> Boards { "Contra", "Super Contra" };

    // Offline binding identifiers; see ketchup_native_bindings_contra_arcade.h.
    constexpr std::array<uint32_t, 2> CreateKeys { 0xD26B0, 0xD4CD0 };
    constexpr std::array<uint32_t, 2> DestroyKeys { 0xD1FF0, 0xD46F0 };

    // Native board: its device table, main and sound CPUs, two further CPU slots and PCM device.
    constexpr size_t BoardDevices = 312;
    constexpr size_t BoardMainCpu = 316;
    constexpr size_t BoardSoundCpu = 320;
    constexpr std::array<size_t, 2> BoardOtherCpus { 324, 328 };
    constexpr size_t BoardPcm = 336;
    // The board's main program pointer, which each board keeps in a different place.
    constexpr std::array<size_t, 2> BoardProgram { 340, 6512 };

    // Native CPU: the fixed program it maps and, for the main CPU, the current bank.
    constexpr size_t CpuProgram = 56;
    constexpr size_t CpuBank = 72;
    // The execution callback in the second of the other CPUs, which Super Contra must leave unset.
    constexpr size_t CpuSoundCallback = 8308;

    // Super Contra's device table holds its tile and sprite devices in its first two slots.
    constexpr size_t DevicesTiles = 0;
    constexpr size_t DevicesSprites = 4;
    // Each device keeps its ROM pointer directly followed by that ROM's length.
    constexpr size_t PcmRom = 16;
    constexpr size_t TilesRom = 16384;
    constexpr size_t SpritesRom = 1032;
    constexpr size_t RomLength = sizeof(uintptr_t);

    std::array<std::optional<Packages::Inputs>, Contra::Profiles.size()> TitlePackages;
    std::unique_ptr<Embedded::View> RomView;
    std::array<std::optional<size_t>, Contra::Sources.size()> SourceSlots;
    std::array<uintptr_t, Contra::Sources.size()> SourceAddresses {};
    std::mutex Lifetime;
    bool Poisoned = false;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_contra_arcade", GetModuleHandleW(nullptr));
        return hooks;
    }

    void Reject(const char *error)
    {
        spdlog::error("[Ketchup] [Contra] [Arcade] Could not restore original game data: {}. "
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
        spdlog::critical("[Ketchup] [Contra] [Arcade] Cannot start the selected game with these mods: {}. "
                         "Fix or remove the mods and restart.",
            failure);
        std::terminate();
    }

    void Write(std::span<const Embedded::Change> changes)
    {
        Embedded::WriteProtected(changes, GetModuleHandleW(nullptr), [](DWORD error) {
            spdlog::critical(
                "[Ketchup] [Contra] [Arcade] Could not restore memory protection on game data (Windows error {}).",
                error);
        });
    }

    uintptr_t Pointer(uintptr_t object, size_t offset)
    {
        if (!object) {
            throw std::invalid_argument("Missing Contra native binding owner");
        }
        return *reinterpret_cast<const uintptr_t *>(object + offset);
    }

    template<size_t family>
    void CheckBindings(void *machine, const Contra::Profile & profile)
    {
        const auto board = reinterpret_cast<uintptr_t>(machine);
        const auto main = Pointer(board, BoardMainCpu), sound = Pointer(board, BoardSoundCpu);
        if (!Pointer(board, BoardOtherCpus[0]) || !Pointer(board, BoardOtherCpus[1])) {
            throw std::invalid_argument("Missing Contra native CPU");
        }

        Contra::Bindings native { Pointer(board, BoardProgram[family]), Pointer(main, CpuProgram),
            Pointer(main, CpuBank), Pointer(sound, CpuProgram) };
        if constexpr (family == 1) {
            const auto devices = Pointer(board, BoardDevices), pcm = Pointer(board, BoardPcm);
            const auto tiles = Pointer(devices, DevicesTiles), sprites = Pointer(devices, DevicesSprites);
            native.pcm = Pointer(pcm, PcmRom);
            native.pcmSize = Pointer(pcm, PcmRom + RomLength);
            native.tiles = Pointer(tiles, TilesRom);
            native.tilesSize = Pointer(tiles, TilesRom + RomLength);
            native.sprites = Pointer(sprites, SpritesRom);
            native.spritesSize = Pointer(sprites, SpritesRom + RomLength);
            native.soundCallback = Pointer(Pointer(board, BoardOtherCpus[1]), CpuSoundCallback);
        }
        Contra::CheckBindings(profile, SourceAddresses, native);
    }

    // The ROM view stays published until the owning native machine has been destroyed.
    template<size_t family>
    uintptr_t __cdecl Destroy(void *machine)
    {
        std::lock_guard lock(Lifetime);
        uintptr_t result = 0;
        const auto complete = Host::TryPrepare(
            [&] {
                RomView->DestroyOwner(
                    machine, [&] { result = Hooks().Invoke<uintptr_t>(Destroy<family>, machine); }, Write);
                return true;
            },
            Reject);

        if (!complete) {
            Poisoned = true;
        }
        return result;
    }

    template<size_t family>
    void *__cdecl Create(uintptr_t a, uintptr_t b, uintptr_t c, int extraInfo)
    {
        std::lock_guard lock(Lifetime);
        std::optional<Arcade::Prepared> transaction;
        size_t profile = 0;
        std::string failure;
        const auto ready = Host::TryPrepare(
            [&] {
                if (Poisoned) {
                    throw std::runtime_error("ROM view restoration failed; restart is required");
                }

                std::map<size_t, Arcade::Bytes> replacements;
                bool selected = false;
                for (size_t i = 0; i < TitlePackages.size(); ++i) {
                    selected = selected || (Contra::Profiles[i].family == family && TitlePackages[i].has_value());
                }

                if (selected) {
                    profile = Contra::Route(family, extraInfo);
                    if (TitlePackages[profile]) {
                        const auto & item = Contra::Profiles[profile];
                        Arcade::Regions source;
                        for (const auto & mapping : item.mapping) {
                            source.emplace(mapping.name, RomView->Original(SourceSlots[mapping.source].value()));
                        }

                        transaction = Arcade::BuildOrLoad(*TitlePackages[profile], item.title, source,
                            Backend::GameRoot() / L"ketchup-cache" / Target.cache / item.title.game, [](DWORD error) {
                                spdlog::warn(
                                    "[Ketchup] [Contra] [Arcade] Could not delete an incomplete mod cache file "
                                    "(Windows error {}).",
                                    error);
                            });

                        for (const auto & mapping : item.mapping) {
                            const auto & bytes = transaction->regions.at(std::string(mapping.name));
                            if (bytes != source.at(std::string(mapping.name))) {
                                replacements.emplace(SourceSlots[mapping.source].value(), bytes);
                            }
                        }
                    }
                }

                RomView->Select(std::move(replacements), Write);
                return true;
            },
            Failure(failure));

        if (!ready) {
            StopCreation(failure);
        }

        auto *machine = Hooks().Invoke<void *>(Create<family>, a, b, c, extraInfo);
        if (transaction) {
            machine = Arcade::FinishCreation(
                machine,
                [&] {
                    return Host::TryPrepare(
                        [&] {
                            CheckBindings<family>(machine, Contra::Profiles[profile]);
                            return true;
                        },
                        Failure(failure));
                },
                [&](void *owner) { Hooks().Invoke<void>(Destroy<family>, owner); }, Failure(failure));
        }

        if (!machine) {
            const auto restored = Host::TryPrepare(
                [&] {
                    RomView->Select({}, Write);
                    return true;
                },
                Failure(failure));
            if (!restored) {
                Poisoned = true;
            }
            StopCreation(failure);
        }

        RomView->Attach(machine);
        if (transaction) {
            const auto & title = Contra::Profiles[profile].title;
            spdlog::info("[Ketchup] [Contra] [Arcade] {}: {} mods applied.", title.directory,
                TitlePackages[profile]->packages.size());
            spdlog::debug("[Ketchup] [Contra] [Arcade] {}: cache {}; native program/graphics/audio view retained.",
                title.directory, transaction->hit ? "hit" : "created");
        }
        return machine;
    }

    // Loads every title's enabled packages; false when no title has any.
    bool Discover()
    {
        bool selected = false;
        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            const auto & title = Contra::Profiles[i].title;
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
        std::array<bool, Boards.size()> families {};
        std::set<size_t> selectedSources;
        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            if (!TitlePackages[i]) {
                continue;
            }

            families[Contra::Profiles[i].family] = true;
            for (const auto & mapping : Contra::Profiles[i].mapping) {
                selectedSources.insert(mapping.source);
            }
        }

        std::vector<Embedded::Binding> sources;
        for (const auto index : selectedSources) {
            const auto & source = Contra::Sources[index];
            SourceAddresses[index] = bindings.Address(static_cast<uint32_t>(source.rva), source.bytes);
            auto bytes = std::span(reinterpret_cast<unsigned char *>(SourceAddresses[index]), source.bytes);
            if (Ketchup::Sha256Of(bytes) != source.sha256) {
                throw std::invalid_argument("Unsupported loaded Contra arcade ROM source");
            }
            SourceSlots[index] = sources.size();
            sources.push_back({ bytes, Arcade::Bytes(bytes.begin(), bytes.end()) });
        }
        RomView = std::make_unique<Embedded::View>(std::move(sources));

        // Each hook is live as soon as it is installed, so the factories go last: by then the view
        // and the destructors a creation relies on are in place.
        const std::array destroys { Destroy<0>, Destroy<1> };
        const std::array creates { Create<0>, Create<1> };

        for (size_t i = 0; i < Boards.size(); ++i) {
            if (!families[i]) {
                continue;
            }
            const auto label = fmt::format("[Ketchup] [Contra] [Arcade] {} destructor", Boards[i]);
            Backend::Hook(Hooks(), bindings, DestroyKeys[i], destroys[i], label.c_str());
        }

        for (size_t i = 0; i < Boards.size(); ++i) {
            if (!families[i]) {
                continue;
            }
            const auto label = fmt::format("[Ketchup] [Contra] [Arcade] {} factory", Boards[i]);
            Backend::Hook(Hooks(), bindings, CreateKeys[i], creates[i], label.c_str());
        }
    }
} // namespace

void KetchupContraArcade::CreateFolders()
{
    Backend::CreateModFolders(Target, Contra::Profiles, [](const auto & profile) { return profile.title.directory; });
}

void KetchupContraArcade::Load()
{
    // Packages come first: with none enabled the executable is not even inspected.
    std::string failure;
    const auto selected = Host::TryPrepare([]() -> std::optional<bool> { return Discover(); }, Failure(failure));
    if (!selected) {
        spdlog::error("[Ketchup] [Contra] [Arcade] Mod support unavailable: {}. Games will load unmodified.", failure);
        return;
    }
    if (!*selected) {
        return;
    }

    const bool installed = Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::ContraArcade::profile,
        [](const auto & bindings) { Attach(bindings); });

    if (!installed) {
        RomView.reset();
        return;
    }

    spdlog::info("[Ketchup] [Contra] [Arcade] Mod support ready.");
}

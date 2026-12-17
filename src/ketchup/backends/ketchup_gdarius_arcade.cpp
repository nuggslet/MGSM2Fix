#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_gdarius_rom.h"
#include "ketchup_arcade_host.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_gdarius_arcade.h"

namespace
{
    namespace Arcade = Ketchup::Arcade;
    namespace GDarius = Ketchup::GDarius;
    namespace Packages = Ketchup::Packages;
    namespace Host = Ketchup::CartridgeHost;
    namespace Backend = Ketchup::Backend;

    constexpr Backend::Target Target { "[G-Darius] [Arcade]", L"gdarius" };

    // Offline binding identifiers; see ketchup_native_bindings_gdarius_arcade.h.
    constexpr uint32_t CreateMachineKey = 0x82460;
    constexpr uint32_t DestroyMachineKey = 0x3EC80;
    constexpr uint32_t UnpackArchiveKey = 0x81B70;
    constexpr uint32_t CreateCpuKey = 0x7D3A0;
    constexpr uint32_t DestroyCpuKey = 0x7D540;
    constexpr uint32_t InstallAcceleratorKey = 0x7D6F0;
    constexpr uint32_t SelectAcceleratorKey = 0x7D760;

    // The r3000_101 accelerator selection; UINT32_MAX leaves the CPU on generic decoding.
    constexpr size_t CpuAcceleratorOffset = 52;

    using Destroy = uintptr_t(__cdecl *)(void *);

    std::array<std::optional<Packages::Inputs>, GDarius::ArcadeTitles.size()> TitlePackages;
    Arcade::ExecutionPolicy Execution;
    Destroy DestroyMachine = nullptr;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_gdarius_arcade", GetModuleHandleW(nullptr));
        return hooks;
    }

    struct Creation
    {
        size_t title;
        void *cpu = nullptr;
        std::optional<Arcade::Prepared> prepared;
        bool failed = false;
    };

    thread_local Creation *Current = nullptr;

    class Scope
    {
    public:
        explicit Scope(Creation & creation) : previous(Current) { Current = &creation; }

        ~Scope() { Current = previous; }

        Scope(const Scope &) = delete;
        Scope & operator=(const Scope &) = delete;

    private:
        Creation *previous;
    };

    void Rejected(const char *error)
    {
        if (Current) {
            Current->failed = true;
        }
        spdlog::error(
            "[Ketchup] [G-Darius] [Arcade] Could not apply mods: {}. The selected game could not be started.", error);
    }

    void DisableAccelerator(void *cpu)
    {
        *reinterpret_cast<uint32_t *>(static_cast<unsigned char *>(cpu) + CpuAcceleratorOffset) = UINT32_MAX;
    }

    void *__cdecl CreateCpu(void *args)
    {
        auto *cpu = Hooks().Invoke<void *>(CreateCpu, args);
        if (Current) {
            Host::TryPrepare(
                [&] {
                    if (!cpu) {
                        throw std::runtime_error("Native r3000_101 creation failed");
                    }
                    Current->cpu = cpu;
                    Execution.Set(cpu, true);
                    return true;
                },
                Rejected);
        }
        return cpu;
    }

    uintptr_t __cdecl DestroyCpu(void *cpu)
    {
        return Execution.DestroyCpu(cpu, [&] { return Hooks().Invoke<uintptr_t>(DestroyCpu, cpu); });
    }

    void __fastcall InstallAccelerator(void *cpu, void *descriptor)
    {
        if (Current && Current->failed) {
            return;
        }
        Execution.WithAcceleration(cpu, [&] { Hooks().Invoke<void>(InstallAccelerator, cpu, descriptor); });
    }

    void __fastcall SelectAccelerator(void *cpu, void *)
    {
        if (Current && Current->failed) {
            DisableAccelerator(cpu);
            return;
        }

        bool native = false;
        Execution.WithAcceleration(cpu, [&] {
            native = true;
            Hooks().InvokeThis<void>(SelectAccelerator, cpu);
        });
        if (!native) {
            DisableAccelerator(cpu);
        }
    }

    struct Member
    {
        const char *name;
        unsigned char *bytes;
        uint32_t size;
    };

    struct Node
    {
        Member *member;
        Node *next;
    };

    static_assert(sizeof(Member) == 12 && sizeof(Node) == 8);

    void *__fastcall UnpackArchive(void *archive, void *)
    {
        auto *list = Hooks().InvokeThis<void *>(UnpackArchive, archive);
        if (!Current || Current->failed) {
            return list;
        }

        Host::TryPrepare(
            [&] {
                if (!list || !Current->cpu || Current->prepared) {
                    throw std::invalid_argument("Incomplete or repeated native fx_101 construction");
                }

                const auto & title = GDarius::ArcadeTitles[Current->title];
                const auto targets = Arcade::Targets(*TitlePackages[Current->title], title);
                Arcade::Regions source;
                std::map<std::string, Member *> destinations;
                size_t count = 0;
                for (auto *node = *static_cast<Node **>(list); node; node = node->next) {
                    if (++count > 512 || !node->member || !node->member->name) {
                        throw std::invalid_argument("Invalid native fx_101 region list");
                    }

                    auto & member = *node->member;
                    const auto region = std::find_if(title.regions.begin(), title.regions.end(),
                        [&](const auto & item) { return item.name == member.name; });
                    if (region == title.regions.end()) {
                        continue;
                    }
                    if (!member.bytes || member.size != region->bytes
                        || !destinations.emplace(member.name, &member).second) {
                        throw std::invalid_argument("Duplicate or wrong-sized native fx_101 region");
                    }
                    source.emplace(member.name, Arcade::Bytes(member.bytes, member.bytes + member.size));
                }

                auto prepared = Arcade::BuildOrLoad(*TitlePackages[Current->title], title, source,
                    Backend::GameRoot() / L"ketchup-cache" / Target.cache / title.game, [](DWORD error) {
                        spdlog::warn("[Ketchup] [G-Darius] [Arcade] Could not delete an incomplete mod cache file "
                                     "(Windows error {}).",
                            error);
                    });
                Execution.Set(Current->cpu, prepared.generic[static_cast<size_t>(Arcade::Cpu::R3000)]);
                Current->prepared = std::move(prepared);

                for (const auto & region : title.regions) {
                    if (!targets.contains("/" + std::string(region.name))) {
                        continue;
                    }
                    auto *destination = destinations.at(std::string(region.name));
                    const auto & bytes = Current->prepared->regions.at(std::string(region.name));
                    std::copy(bytes.begin(), bytes.end(), destination->bytes);
                }
                return true;
            },
            Rejected);
        return list;
    }

    void *__fastcall CreateMachine(const char *arch, const unsigned char *bytes, int length, int extraInfo)
    {
        const auto create = [&] {
            return Hooks().Invoke<void *>(CreateMachine, arch, bytes, length, extraInfo);
        };
        if (!arch || std::strcmp(arch, "fx_101") != 0
            || (extraInfo == 2 ? !TitlePackages[2] : !TitlePackages[0] && !TitlePackages[1])) {
            return create();
        }

        // The archive's pinned SHA-256 tells original from V2; extra_info 2 is the exhibition of the original.
        size_t title = 0;
        const auto ready = Host::TryPrepare(
            [&] {
                if (!bytes || length <= 0 || static_cast<size_t>(length) > Packages::AssetLimit) {
                    throw std::invalid_argument("Invalid native fx_101 source buffer");
                }
                title =
                    GDarius::ArcadeRoute(Ketchup::Sha256Of(std::span(bytes, static_cast<size_t>(length))), extraInfo);
                return true;
            },
            Rejected);
        if (!ready) {
            return nullptr;
        }
        if (!TitlePackages[title]) {
            return create();
        }

        Creation creation { title };
        Scope scope(creation);
        auto *machine = Arcade::FinishCreation(
            create(), [&] { return !creation.failed && creation.prepared.has_value(); }, DestroyMachine, Rejected);
        if (machine) {
            const auto & directory = GDarius::ArcadeTitles[title].directory;
            spdlog::info(
                "[Ketchup] [G-Darius] [Arcade] {}: {} mods applied.", directory, TitlePackages[title]->packages.size());
            spdlog::debug("[Ketchup] [G-Darius] [Arcade] {}: cache {}; fixed retained regions; generic R3000={}.",
                directory, creation.prepared->hit ? "hit" : "created",
                creation.prepared->generic[static_cast<size_t>(Arcade::Cpu::R3000)]);
        }
        return machine;
    }

    bool LoadPackages()
    {
        const auto root = Backend::ModRoot();
        if (!Backend::HasDirectory(root)) {
            return false;
        }

        bool any = false;
        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            const auto & title = GDarius::ArcadeTitles[i];
            const auto path = root / title.directory;
            if (!Backend::HasDirectory(path)) {
                continue;
            }

            auto discovered = Packages::Discover(path);
            if (std::none_of(discovered.begin(), discovered.end(), [](const auto & p) { return p.enabled; })) {
                continue;
            }

            const auto identity = Arcade::Identity(title);
            TitlePackages[i] =
                Packages::Load(std::move(discovered), { "arcade-roms", std::string(title.game), identity, identity },
                    [](const auto & path) { return Packages::ReadBytes(path); });
            Arcade::Targets(*TitlePackages[i], title);
            any = true;
        }
        return any;
    }

    void InstallHooks(const Ketchup::NativeBindings::Image & bindings)
    {
        DestroyMachine = reinterpret_cast<Destroy>(bindings.Address(DestroyMachineKey));
        // Supporting hooks only act inside a creation, so every one of them is in place before
        // the creation hook that opens one.
        Backend::Hook(Hooks(), bindings, UnpackArchiveKey, UnpackArchive,
            "[Ketchup] [G-Darius] [Arcade] fx_101 archive unpacking");
        Backend::Hook(Hooks(), bindings, CreateCpuKey, CreateCpu, "[Ketchup] [G-Darius] [Arcade] R3000 creation");
        Backend::Hook(Hooks(), bindings, DestroyCpuKey, DestroyCpu, "[Ketchup] [G-Darius] [Arcade] R3000 destruction");
        Backend::Hook(Hooks(), bindings, InstallAcceleratorKey, InstallAccelerator,
            "[Ketchup] [G-Darius] [Arcade] R3000 accelerator installation");
        Backend::Hook(Hooks(), bindings, SelectAcceleratorKey, SelectAccelerator,
            "[Ketchup] [G-Darius] [Arcade] R3000 accelerator selection");

        Backend::Hook(Hooks(), bindings, CreateMachineKey, CreateMachine, "[Ketchup] [G-Darius] [Arcade] fx_101 board");
    }

    void Unavailable(const char *error)
    {
        spdlog::error("[Ketchup] [G-Darius] [Arcade] Mod support unavailable: {}. Games will load unmodified.", error);
    }
} // namespace

void KetchupGDariusArcade::CreateFolders()
{
    Backend::CreateModFolders(Target, GDarius::ArcadeTitles, [](const auto & title) { return title.directory; });
}

void KetchupGDariusArcade::Load()
{
    // Packages come first: a game without mods never has its native image observed.
    const auto requested = Host::TryPrepare([] { return std::optional(LoadPackages()); }, Unavailable);
    if (!requested.value_or(false)) {
        return;
    }

    const bool installed =
        Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::GDariusArcade::profile, InstallHooks);
    if (installed) {
        spdlog::info("[Ketchup] [G-Darius] [Arcade] Mod support ready.");
    }
}

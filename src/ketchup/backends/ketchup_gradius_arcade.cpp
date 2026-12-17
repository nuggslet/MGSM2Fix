#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_gradius_arcade_rom.h"
#include "ketchup_embedded_image.h"
#include "ketchup_arcade_host.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_gradius_arcade.h"

namespace
{
    namespace Gradius = Ketchup::GradiusArcade;
    namespace Arcade = Ketchup::Arcade;
    namespace Image = Ketchup::EmbeddedImage;
    namespace Host = Ketchup::CartridgeHost;
    namespace Backend = Ketchup::Backend;

    constexpr size_t FamilyCount = Gradius::Arches.size();

    constexpr Backend::Target Target { "[Gradius] [Arcade]", L"gradius-arcade" };

    // Offline binding identifiers; see ketchup_native_bindings_gradius_arcade.h. One per board family.
    constexpr std::array<uint32_t, FamilyCount> CreateKeys { 0x13B240, 0x1462B0, 0x150EC0, 0x1621D0, 0x16B5D0,
        0x172E60 };
    constexpr std::array<uint32_t, FamilyCount> DestroyKeys { 0x13B360, 0x1463C0, 0x1504B0, 0x1617C0, 0x16B6A0,
        0x172F20 };
    constexpr std::array<uint32_t, FamilyCount> BoardKeys { 0x142660, 0x14CFA0, 0x15E470, 0x169600, 0x16F240,
        0x1778E0 };
    // Sites inside the board constructors where the native program copies are complete.
    constexpr std::array<uint32_t, 5> WitnessKeys { 0x14283C, 0x14D14D, 0x15E666, 0x1697CC, 0x16F37B };
    constexpr uint32_t CreateM68kKey = 0x5727F0;
    constexpr uint32_t DestroyM68kKey = 0x572C40;
    constexpr uint32_t CommandM68kKey = 0x582500;
    constexpr uint32_t RunZ80Key = 0x552320;
    constexpr uint32_t SoundFixupsKey = 0x15B600;

    // M68k command that installs native acceleration.
    constexpr int AccelerateCommand = 13;
    // Z80 field cleared before each run of a sound CPU that must stay on generic decoding.
    constexpr size_t Z80AccelerationOffset = 8360;
    // Where each Z80-bearing board family keeps its sound CPU.
    constexpr std::array<size_t, 4> SoundCpuOffsets { 472, 488, 488, 472 };
    // M68k CPUs each board family creates.
    constexpr std::array<unsigned, FamilyCount> M68kCounts { 1, 2, 2, 1, 1, 0 };

    std::array<std::optional<Ketchup::Packages::Inputs>, Gradius::Profiles.size()> TitlePackages;
    std::unique_ptr<Image::View> RomView;
    std::array<std::optional<size_t>, Gradius::Sources.size()> SourceSlots;
    std::map<uintptr_t, uintptr_t> MirrorAddresses;
    Arcade::ExecutionPolicy Execution;
    std::mutex Lifetime;
    void *Owner = nullptr;
    void *SoundCpu = nullptr;
    bool Poisoned = false;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_gradius_arcade", GetModuleHandleW(nullptr));
        return hooks;
    }

    uintptr_t Base()
    {
        return reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr));
    }

    void Reject(const char *error)
    {
        spdlog::error("[Ketchup] [Gradius] [Arcade] Could not restore original game data: {}. "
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
        spdlog::critical("[Ketchup] [Gradius] [Arcade] Cannot start the selected game with these mods: {}. "
                         "Fix or remove the mods and restart.",
            failure);
        std::terminate();
    }

    void Write(std::span<const Image::Change> changes)
    {
        Image::WriteProtected(changes, reinterpret_cast<void *>(Base()), [](DWORD error) {
            spdlog::critical(
                "[Ketchup] [Gradius] [Arcade] Could not restore memory protection on game data (Windows error {}).",
                error);
        });
    }

    struct Creation
    {
        size_t profile;
        Arcade::Prepared prepared;
        bool soundChanged;
        unsigned cpus = 0, boards = 0;
        bool published = false, failed = false;
        void *z80 = nullptr;
        std::string failure;
    };

    thread_local Creation *Creating = nullptr;

    struct Scope
    {
        Creation *previous;

        explicit Scope(Creation *value) : previous(Creating) { Creating = value; }

        ~Scope() { Creating = previous; }
    };

    void *__fastcall CreateM68k(void *memory, void *device)
    {
        auto *cpu = Hooks().Invoke<void *>(CreateM68k, memory, device);
        if (Creating && cpu) {
            ++Creating->cpus;
            Execution.Set(cpu, Creating->prepared.generic[static_cast<size_t>(Arcade::Cpu::M68k)]);
        }
        return cpu;
    }

    uintptr_t __fastcall DestroyM68k(void *cpu)
    {
        return Execution.DestroyCpu(cpu, [&] { return Hooks().Invoke<uintptr_t>(DestroyM68k, cpu); });
    }

    uintptr_t __fastcall CommandM68k(void *cpu, int command, void *args)
    {
        const auto call = [&] {
            return Hooks().Invoke<uintptr_t>(CommandM68k, cpu, command, args);
        };
        return command == AccelerateCommand ? Execution.WithAcceleration(cpu, call) : call();
    }

    uintptr_t __fastcall RunSound(void *cpu, int cycles)
    {
        if (!Execution.WithAcceleration(cpu, [] { return true; })) {
            *reinterpret_cast<uintptr_t *>(static_cast<unsigned char *>(cpu) + Z80AccelerationOffset) = 0;
        }
        return Hooks().Invoke<uintptr_t>(RunSound, cpu, cycles);
    }

    uintptr_t __fastcall RegisterSoundFixups()
    {
        if (Creating && Creating->soundChanged) {
            return 0;
        }
        return Hooks().Invoke<uintptr_t>(RegisterSoundFixups);
    }

    template<size_t family>
    void Witness(safetyhook::Context &)
    {
        if (!Creating) {
            return;
        }

        const auto ready = Host::TryPrepare(
            [&] {
                if (Creating->published) {
                    throw std::invalid_argument("Repeated Gradius native copy witness");
                }
                Gradius::CheckCopies(
                    Gradius::Profiles[Creating->profile], Creating->prepared.regions, [](uintptr_t key, size_t size) {
                        return std::span(reinterpret_cast<const unsigned char *>(MirrorAddresses.at(key)), size);
                    });
                Creating->published = true;
                return true;
            },
            Failure(Creating->failure));
        if (!ready) {
            Creating->failed = true;
        }
    }

    template<size_t family>
    void *__fastcall Board(uintptr_t a, uintptr_t b)
    {
        auto *board = Hooks().Invoke<void *>(Board<family>, a, b);
        if (Creating && board) {
            ++Creating->boards;
            if constexpr (family < SoundCpuOffsets.size()) {
                Creating->z80 =
                    *reinterpret_cast<void **>(static_cast<unsigned char *>(board) + SoundCpuOffsets[family]);
                if (!Creating->z80) {
                    Creating->failed = true;
                } else {
                    Execution.Set(Creating->z80, Creating->soundChanged);
                }
            }
            if constexpr (family == 5) {
                Creating->published = true;
            }
        }
        return board;
    }

    template<size_t family>
    uintptr_t __fastcall Destroy(void *machine, uintptr_t b);

    template<size_t family>
    void *__fastcall Create(uintptr_t a, uintptr_t b, int c, int extraInfo)
    {
        std::lock_guard lock(Lifetime);
        std::optional<Creation> transaction;
        std::string failure;
        const auto ready = Host::TryPrepare(
            [&] {
                if (Poisoned) {
                    throw std::runtime_error("ROM view restoration failed; restart is required");
                }

                bool selected = false;
                for (size_t i = 0; i < TitlePackages.size(); ++i) {
                    if (Gradius::Profiles[i].family == family && TitlePackages[i]) {
                        selected = true;
                    }
                }

                std::map<size_t, Arcade::Bytes> replacements;
                if (selected) {
                    const auto profile = Gradius::Route(family, family < 4 ? extraInfo : 0);
                    if (TitlePackages[profile]) {
                        const auto & item = Gradius::Profiles[profile];
                        Arcade::Regions source;
                        for (const auto & mapping : item.mapping) {
                            source.emplace(mapping.name, RomView->Original(SourceSlots[mapping.source].value()));
                        }

                        auto prepared = Arcade::BuildOrLoad(
                            *TitlePackages[profile], item.title, source,
                            Backend::GameRoot() / L"ketchup-cache" / Target.cache / item.title.game,
                            [](DWORD error) {
                                spdlog::warn(
                                    "[Ketchup] [Gradius] [Arcade] Could not delete an incomplete mod cache file "
                                    "(Windows error {}).",
                                    error);
                            },
                            [&](const Arcade::Regions & output) { Gradius::CheckOutput(item, source, output); });
                        const auto soundChanged = Gradius::SoundChanged(item, source, prepared.regions);
                        for (const auto & mapping : item.mapping) {
                            const auto & bytes = prepared.regions.at(std::string(mapping.name));
                            if (bytes != source.at(std::string(mapping.name))) {
                                replacements.emplace(SourceSlots[mapping.source].value(), bytes);
                            }
                        }
                        transaction.emplace(Creation { profile, std::move(prepared), soundChanged });
                    }
                }

                RomView->Select(std::move(replacements), Write);
                return true;
            },
            Failure(failure));
        if (!ready) {
            StopCreation(failure);
        }

        Scope scope(transaction ? &*transaction : nullptr);
        const auto coldBoot =
            transaction && Gradius::ColdBoot(Gradius::Profiles[transaction->profile], transaction->prepared);
        auto *machine =
            Hooks().Invoke<void *>(Create<family>, a, coldBoot ? uintptr_t { 0 } : b, coldBoot ? 0 : c, extraInfo);
        if (transaction) {
            machine = Arcade::FinishCreation(
                machine,
                [&] {
                    return transaction->published && !transaction->failed && transaction->cpus == M68kCounts[family]
                        && transaction->boards == 1;
                },
                [&](void *native) {
                    if (transaction->z80) {
                        Execution.Set(transaction->z80, false);
                    }
                    Hooks().Invoke<void>(Destroy<family>, native);
                },
                Failure(failure));
            if (!transaction->failure.empty()) {
                failure = transaction->failure;
            }
        }

        if (!machine) {
            if (transaction && transaction->z80) {
                Execution.Set(transaction->z80, false);
            }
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
        Owner = machine;
        SoundCpu = transaction ? transaction->z80 : nullptr;
        if (transaction) {
            const auto & title = Gradius::Profiles[transaction->profile].title;
            spdlog::info("[Ketchup] [Gradius] [Arcade] {}: {} mods applied.", title.directory,
                TitlePackages[transaction->profile]->packages.size());
            spdlog::debug("[Ketchup] [Gradius] [Arcade] {}: cache {}; ROM data view retained; "
                          "generic M68k={}, Z80={}, cold boot={}.",
                title.directory, transaction->prepared.hit ? "hit" : "created",
                transaction->prepared.generic[static_cast<size_t>(Arcade::Cpu::M68k)], transaction->soundChanged,
                coldBoot);
        }
        return machine;
    }

    template<size_t family>
    uintptr_t __fastcall Destroy(void *machine, uintptr_t b)
    {
        std::lock_guard lock(Lifetime);
        uintptr_t result = 0;
        const auto completed = Host::TryPrepare(
            [&] {
                if (machine == Owner && SoundCpu) {
                    Execution.Set(SoundCpu, false);
                }
                RomView->DestroyOwner(
                    machine, [&] { result = Hooks().Invoke<uintptr_t>(Destroy<family>, machine, b); }, Write);
                if (machine == Owner) {
                    Owner = nullptr;
                    SoundCpu = nullptr;
                }
                return true;
            },
            Reject);
        if (!completed) {
            Poisoned = true;
        }
        return result;
    }

    // Offline seed inventory, not runtime admission or addresses.
    inline constexpr std::array NativeEntries {
        Gradius::Source { 0x13B240, 280, "edc11ea92b80a950d5a992b03292c62f2d41e6bb201523be06e46af74dfc258e" },
        Gradius::Source { 0x1462B0, 272, "19f428605a6fb1768ee69134175f3ba146f3a50e18c15a8cde1472fd7d532f14" },
        Gradius::Source { 0x150EC0, 205, "7287fb51be0f7b40898e5bf0d1d295948b4abeea3dbb8db20ff1ebeca0eb0989" },
        Gradius::Source { 0x1621D0, 326, "19b247b3062840896e294873fd0b8fd85ffd02756c91c033764eb12f63e374fd" },
        Gradius::Source { 0x16B5D0, 198, "560a917fef66585a70aa8c5cac31c847a7baa3c5710b70ccc9ef0adeef9ba076" },
        Gradius::Source { 0x172E60, 191, "299cd4deb98f6c46efebe5e2786a7d683c8ca5a82cdfebd7d7b64a39717e7621" },
        Gradius::Source { 0x13B360, 294, "7a89d33d1164fcb8e0ee4e63a4372e79195fd0b3160b4e685db4050f1d685e93" },
        Gradius::Source { 0x1463C0, 294, "dd156ae907dd0ebe0b0a3d9cf9a43d8e44578a35eca2f49083d1815d1fefd28d" },
        Gradius::Source { 0x1504B0, 270, "cbc542d3cf3e39d3fe83c1b4fe5bdb3ba881a55a464738df8c424c65b0a3ff56" },
        Gradius::Source { 0x1617C0, 270, "4154dc3d65d20d07f40d212c2828e9e5fb985373b49af25f662350e3a4cbb301" },
        Gradius::Source { 0x16B6A0, 270, "0752de7c772634f4e4fb5c2c6a1d07684062c251e3ff96778de03d44ebdb769b" },
        Gradius::Source { 0x172F20, 270, "b6cb1786a355f2eb9647bf027efcc623e105e8036d0aac1d904c691af2b4db2a" },
        Gradius::Source { 0x142660, 4741, "129e34d22449bb4ef1a9e7453ab28e2f645343c6ca79c3d8a454dca9819742c5" },
        Gradius::Source { 0x14CFA0, 4149, "f9e0578a7dfc9022ef32d140c4341f1adce5f6ae5fb8e07e6cb8b1790beb6520" },
        Gradius::Source { 0x15E470, 4000, "cbc8d7de7d0ef91bd81aed2179240e735e4950688e433986ec23e6060408d94a" },
        Gradius::Source { 0x169600, 2939, "9dcc122ec9b564e8a06a400c90fad9e85eb4ee4d05c4825954fbe2cc8ae1ed2a" },
        Gradius::Source { 0x16F240, 2761, "5b0295bd50dcb54b3ddb20b4833c93cf96d46dc82bb70078b7b5035287a72691" },
        Gradius::Source { 0x1778E0, 2225, "b0521e988ea8d7944c34500e00fc9403abe91d6055d811db72f1c9fe1d99d0a3" },
        Gradius::Source { 0x5727F0, 1101, "0df26ad3778cd20ee63078aed4ef9b3c5a7599ba829ad7d46a26088db53c93a8" },
        Gradius::Source { 0x572C40, 143, "d88160c32b7c27aaa20c0cd445add5f58c608f6a5835c75123726e1e49984790" },
        Gradius::Source { 0x582500, 1620, "176226910152eb8331fc5d3ef20b069586d029572a3fae92c3d5a5fcfc27077f" },
        Gradius::Source { 0x552320, 8284, "6d17d7a50a56f147926f3ddd9a2d8a1cf358872eb386491887b8d805c016d5e2" },
        Gradius::Source { 0x15B600, 482, "7515755d5a29d78d3740f6565662e526197112e1145a8e320f8697bdcfb70177" },
        Gradius::Source { 0x1608A0, 1049, "428cc058acdf75494e001269edda521534cdf04c9e5751ba8dc1a8ba80482315" },
        Gradius::Source { 0x160CC0, 455, "0b634be21f1f87c8c6ed9fdea6bf5ea5c651eb8c1e16d6c2bf448dfadab01879" },
        Gradius::Source { 0x171080, 1248, "23721ef3f021921a65c9b81083b3cf193a6cd298e9f9881c799b60f565f23d59" },
        Gradius::Source { 0x171E50, 940, "52da5d9346ae487091a7a3c3cae438363ba9ecc4be200fd005732491d8919475" },
        Gradius::Source { 0x172200, 785, "3853ccfbd7c56525306cf6890bccde43cdf307da9460df1f854ce7028de08025" },
        Gradius::Source { 0x179610, 1248, "7f4c5d259b1cd068efbce55960a3caf77700bb254f2747d1b83e8459f5821759" },
        Gradius::Source { 0x17A3E0, 940, "49b3cdfa04b9dc66cc5c1520d55a29583eeb77183b6821fe8f0e208adce2e8af" },
        Gradius::Source { 0x17A790, 785, "ad8c9191f8abcc571e32abcf32a55c595bb8a9aaea77ff6be6afc680f59b2dec" },
        Gradius::Source { 0x56D650, 794, "498e517544beb6b232182b184a1d36f72111afd36d6f4a8c9cfc3095d0694741" },
        Gradius::Source { 0x56D970, 519, "c3c6b18f6522920911cb219a7980fd09bb468eed08a3e20b371d029ab02b80aa" },
        Gradius::Source { 0x581FD0, 652, "4f196ce4ce527656bce4c8c1c46270835b585e9b152399601e58a89d3beeb83f" },
        Gradius::Source { 0x1423B0, 682, "b66241c7af3b7dfebeca930270ac4031d295d4748887ec94eea8800c1dd10061" },
        Gradius::Source { 0x149C70, 3780, "a893a59eef7f73f6f92b3c7d56e7fac1727f638c578ffb2bc701725fd2d35823" },
        Gradius::Source { 0x032B60, 1032, "707f19bbd554ead9843ad34ba554338e4635bb7ee8a98d5f28733a39099b52cf" },
        Gradius::Source { 0x017D70, 501, "0bab2a68140af7c1929b12231fe31731e837ad0a1a13f8798e1ed33f0b0ba9c8" },
        Gradius::Source { 0x017F70, 238, "77ec9df2958c6ceb67fbf88836c86f7dbb8d9b6a40785dbcc03b9dc30678902e" },
        Gradius::Source { 0x032A50, 265, "49b660ef50efce2f72a857ae0d957a88aea4e045b032ace2a8abea7bff024a5a" }
    };

    bool LoadPackages()
    {
        bool selected = false;
        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            const auto & title = Gradius::Profiles[i].title;
            const auto path = Backend::ModRoot() / title.directory;
            if (!Backend::HasDirectory(path)) {
                continue;
            }

            auto discovered = Ketchup::Packages::Discover(path);
            if (std::none_of(discovered.begin(), discovered.end(), [](const auto & item) { return item.enabled; })) {
                continue;
            }

            const auto identity = Arcade::Identity(title);
            TitlePackages[i] = Ketchup::Packages::Load(std::move(discovered),
                { "arcade-roms", std::string(title.game), identity, identity },
                [](const auto & file) { return Ketchup::Packages::ReadBytes(file); });
            Arcade::Targets(*TitlePackages[i], title);
            selected = true;
        }
        return selected;
    }

    // Binds the selected ROM sources and returns the board families that need hooks.
    std::array<bool, FamilyCount> BindSources(const Ketchup::NativeBindings::Image & bindings)
    {
        std::array<bool, FamilyCount> families {};
        std::set<size_t> selectedSources;
        MirrorAddresses.clear();
        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            if (!TitlePackages[i]) {
                continue;
            }

            const auto & profile = Gradius::Profiles[i];
            families[profile.family] = true;
            for (const auto & mapping : profile.mapping) {
                selectedSources.insert(mapping.source);
            }
            if (profile.family == 5 || (profile.family == 0 && profile.extraInfo == 1)) {
                continue;
            }

            auto copies = Gradius::Copies[profile.family];
            if (profile.family == 0 && profile.extraInfo >= 2) {
                copies = copies.first(1);
            }
            for (const auto & mirror : copies) {
                const auto region = std::find_if(profile.title.regions.begin(), profile.title.regions.end(),
                    [&](const auto & item) { return item.name == mirror.name; });
                if (region == profile.title.regions.end()) {
                    throw std::logic_error("Gradius copy witness has no source region");
                }
                MirrorAddresses.emplace(mirror.rva, bindings.Address(static_cast<uint32_t>(mirror.rva), region->bytes));
            }
        }

        std::vector<Image::Binding> views;
        for (const auto index : selectedSources) {
            const auto & source = Gradius::Sources[index];
            auto bytes = std::span(
                reinterpret_cast<unsigned char *>(bindings.Address(static_cast<uint32_t>(source.rva), source.bytes)),
                source.bytes);
            if (Ketchup::Sha256Of(bytes) != source.sha256) {
                throw std::invalid_argument("Unsupported loaded Gradius arcade ROM source");
            }
            SourceSlots[index] = views.size();
            views.push_back({ bytes, Arcade::Bytes(bytes.begin(), bytes.end()) });
        }
        RomView = std::make_unique<Image::View>(std::move(views));
        return families;
    }

    // Witnesses first, factories last: a factory must never run before everything it relies on is in place.
    void InstallHooks(const Ketchup::NativeBindings::Image & bindings, const std::array<bool, FamilyCount> & families)
    {
        const auto label = [](size_t family, std::string_view what) {
            return fmt::format("[Ketchup] [Gradius] [Arcade] {} {}", Gradius::Arches[family], what);
        };

        const std::array witnessCallbacks { Witness<0>, Witness<1>, Witness<2>, Witness<3>, Witness<4> };
        for (size_t i = 0; i < WitnessKeys.size(); ++i) {
            if (!families[i]) {
                continue;
            }
            if (!Hooks().MidHook(reinterpret_cast<void *>(bindings.Address(WitnessKeys[i])), witnessCallbacks[i],
                    label(i, "copy witness").c_str())) {
                throw std::runtime_error("Could not prepare Gradius native copy witness");
            }
        }

        const std::array destroyCallbacks { Destroy<0>, Destroy<1>, Destroy<2>, Destroy<3>, Destroy<4>, Destroy<5> };
        for (size_t i = 0; i < FamilyCount; ++i) {
            if (families[i]) {
                Backend::Hook(Hooks(), bindings, DestroyKeys[i], destroyCallbacks[i], label(i, "destructor").c_str());
            }
        }

        const std::array boardCallbacks { Board<0>, Board<1>, Board<2>, Board<3>, Board<4>, Board<5> };
        for (size_t i = 0; i < FamilyCount; ++i) {
            if (families[i]) {
                Backend::Hook(Hooks(), bindings, BoardKeys[i], boardCallbacks[i], label(i, "board").c_str());
            }
        }

        if (std::any_of(families.begin(), families.begin() + 5, [](bool enabled) { return enabled; })) {
            Backend::Hook(Hooks(), bindings, CreateM68kKey, CreateM68k, "[Ketchup] [Gradius] [Arcade] M68k creation");
            Backend::Hook(
                Hooks(), bindings, DestroyM68kKey, DestroyM68k, "[Ketchup] [Gradius] [Arcade] M68k destruction");
            Backend::Hook(Hooks(), bindings, CommandM68kKey, CommandM68k, "[Ketchup] [Gradius] [Arcade] M68k command");
        }
        if (std::any_of(families.begin(), families.begin() + 4, [](bool enabled) { return enabled; })) {
            Backend::Hook(Hooks(), bindings, RunZ80Key, RunSound, "[Ketchup] [Gradius] [Arcade] Z80 run");
        }
        if (families[2]) {
            Backend::Hook(
                Hooks(), bindings, SoundFixupsKey, RegisterSoundFixups, "[Ketchup] [Gradius] [Arcade] sound fixups");
        }

        const std::array createCallbacks { Create<0>, Create<1>, Create<2>, Create<3>, Create<4>, Create<5> };
        for (size_t i = 0; i < FamilyCount; ++i) {
            if (families[i]) {
                Backend::Hook(Hooks(), bindings, CreateKeys[i], createCallbacks[i], label(i, "factory").c_str());
            }
        }
    }
} // namespace

void KetchupGradiusArcade::CreateFolders()
{
    Backend::CreateModFolders(Target, Gradius::Profiles, [](const auto & profile) { return profile.title.directory; });
}

void KetchupGradiusArcade::Load()
{
    if (RomView) {
        return;
    }

    // Packages come first so that a game without mods is never inspected at all.
    std::string failure;
    const auto selected = Host::TryPrepare([] { return std::optional<bool>(LoadPackages()); }, Failure(failure));
    if (!selected) {
        spdlog::error("[Ketchup] [Gradius] [Arcade] Mod support unavailable: {}. Games will load unmodified.", failure);
        return;
    }
    if (!*selected) {
        return;
    }

    const bool installed = Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::GradiusArcade::profile,
        [](const auto & bindings) { InstallHooks(bindings, BindSources(bindings)); });
    if (!installed) {
        RomView.reset();
        return;
    }

    spdlog::info("[Ketchup] [Gradius] [Arcade] Mod support ready.");
}

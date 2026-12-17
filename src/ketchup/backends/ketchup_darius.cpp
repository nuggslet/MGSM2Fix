#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_darius_rom.h"
#include "ketchup_arcade_host.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_darius_arcade.h"

namespace
{
    namespace Arcade = Ketchup::Arcade;
    namespace Darius = Ketchup::Darius;
    namespace Packages = Ketchup::Packages;
    namespace Memory = Ketchup::CartridgeMemory;
    namespace Host = Ketchup::CartridgeHost;
    namespace Backend = Ketchup::Backend;

    constexpr Backend::Target Target { "[Darius]", L"darius" };

    // Offline binding identifiers; see ketchup_native_bindings_darius_arcade.h.
    constexpr uint32_t CreateDariusKey = 0x6BDF0;
    constexpr uint32_t CreateDarius2Key = 0x759E0;
    constexpr uint32_t DestroyDariusKey = 0x6B980;
    constexpr uint32_t DestroyDarius2Key = 0x755C0;
    constexpr uint32_t PublishDariusKey = 0x74F80;
    constexpr uint32_t PublishDarius2Key = 0x80D80;
    constexpr uint32_t CreateClassicCpuKey = 0x126630;
    constexpr uint32_t DestroyClassicCpuKey = 0x126860;
    constexpr uint32_t ClassicCommandKey = 0x133320;
    constexpr uint32_t CreateF3Key = 0x24FBD0;
    constexpr uint32_t DestroyF3Key = 0x24FD30;
    constexpr uint32_t ImportF3Key = 0x82650;
    constexpr uint32_t CreateArchiveKey = 0x66E00;
    constexpr uint32_t DestroyArchiveKey = 0x69450;
    constexpr uint32_t PeekArchiveKey = 0x68C80;
    constexpr uint32_t NextEntryKey = 0x696A0;
    constexpr uint32_t CreateM68kKey = 0x3D0C0;
    constexpr uint32_t CreateM68020Key = 0x3F490;
    constexpr uint32_t DestroyM68kKey = 0x3D330;
    constexpr uint32_t AcceleratorKey = 0x3D580;

    // The word-swapped program buffers the classic boards run from, and their lengths.
    constexpr uint32_t DariusMainKey = 0x1C715A0;
    constexpr uint32_t DariusSubKey = 0x1CD15A0;
    constexpr uint32_t Darius2MainKey = 0x1E599B0;
    constexpr size_t DariusMainSize = 393216;
    constexpr size_t DariusSubSize = 262144;
    constexpr size_t Darius2MainSize = 524288;

    // Extent of a certified F3 accelerator installer, the instruction inside it
    // that the boundary hook observes, and where a suppressed install resumes.
    constexpr size_t AcceleratorExtent = 495;
    constexpr size_t AcceleratorBoundaryOffset = 76;
    constexpr size_t AcceleratorResumeOffset = 488;

    // The classic M68k command that installs native acceleration.
    constexpr int AccelerateCommand = 13;

    enum class Board
    {
        Darius,
        Darius2,
        F3
    };

    constexpr std::string_view Arch(Board board)
    {
        return board == Board::Darius ? "darius" : "darius2";
    }

    using Destroy = uintptr_t(__cdecl *)(void *);
    using ArchiveCreate = void *(__fastcall *)(const unsigned char *, int);
    using ArchiveDestroy = uintptr_t(__thiscall *)(void *);

    std::array<std::optional<Packages::Inputs>, Darius::Titles.size()> TitlePackages;
    Arcade::ExecutionPolicy Execution;
    std::array<std::array<const unsigned char *, 2>, Darius::Gaiden> Sources {};
    unsigned char *DariusMain = nullptr;
    unsigned char *DariusSub = nullptr;
    unsigned char *Darius2Main = nullptr;
    std::array<Destroy, 2> DestroyClassic {};
    Destroy DestroyF3 = nullptr;
    ArchiveCreate CreateArchive = nullptr;
    ArchiveDestroy DestroyArchive = nullptr;
    uintptr_t PeekArchive = 0;
    std::array<uintptr_t, 2> AcceleratorResumes {};

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_darius", GetModuleHandleW(nullptr));
        return hooks;
    }

    struct Creation
    {
        size_t title;
        Arcade::Prepared prepared;
        std::set<std::string> targets;
        size_t cpus = 0;
        size_t entries = 0;
        std::vector<std::pair<std::string, size_t>> publication;
        void *archive = nullptr;
        std::optional<size_t> previousBytes;
        bool published = false;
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

    void Reject(const char *error)
    {
        if (Current) {
            Current->failed = true;
        }
        spdlog::error("[Ketchup] [Darius] Could not apply mods: {}. The selected game could not be started.", error);
    }

    Arcade::Prepared Prepare(size_t title, const Arcade::Regions & source)
    {
        return Arcade::BuildOrLoad(*TitlePackages[title], Darius::Titles[title], source,
            Backend::GameRoot() / L"ketchup-cache" / Target.cache / Darius::Titles[title].game, [](DWORD error) {
                spdlog::warn(
                    "[Ketchup] [Darius] Could not delete an incomplete mod cache file (Windows error {}).", error);
            });
    }

    void Associate(void *cpu, Arcade::Cpu role)
    {
        if (!Current) {
            return;
        }

        Host::TryPrepare(
            [&] {
                if (!cpu || ++Current->cpus > 2) {
                    throw std::runtime_error("Invalid native Darius CPU creation");
                }
                Execution.Set(cpu, Current->prepared.generic[static_cast<size_t>(role)]);
                return true;
            },
            Reject);
    }

    void *__fastcall ClassicCpu(void *memory, void *owner)
    {
        auto *cpu = Hooks().Invoke<void *>(ClassicCpu, memory, owner);
        Associate(cpu, Arcade::Cpu::M68k);
        return cpu;
    }

    template<Arcade::Cpu role>
    void *__cdecl CreateCpu(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
    {
        auto *cpu = Hooks().Invoke<void *>(CreateCpu<role>, a, b, c, d);
        Associate(cpu, role);
        return cpu;
    }

    template<Board board>
    uintptr_t __cdecl DestroyCpu(void *cpu)
    {
        return Execution.DestroyCpu(cpu, [&] { return Hooks().Invoke<uintptr_t>(DestroyCpu<board>, cpu); });
    }

    uintptr_t __cdecl CpuCommand(void *cpu, int command, void *args)
    {
        const auto call = [&] {
            return Hooks().Invoke<uintptr_t>(CpuCommand, cpu, command, args);
        };
        return command == AccelerateCommand ? Execution.WithAcceleration(cpu, call) : call();
    }

    template<size_t slot>
    void SuppressAccelerator(safetyhook::Context & context)
    {
        bool native = false;
        Execution.WithAcceleration(reinterpret_cast<void *>(context.ebx), [&] { native = true; });
        if (!native) {
            context.eax = 0;
            context.eip = AcceleratorResumes[slot];
        }
    }

    template<Board board>
    void *__cdecl PublishClassic()
    {
        if (Current && !Current->failed) {
            Host::TryPrepare(
                [&] {
                    const auto & title = Darius::Titles[Current->title];
                    if (Current->published || Current->title == Darius::Gaiden || title.arch != Arch(board)) {
                        throw std::invalid_argument("Repeated or mismatched Darius native publication");
                    }

                    Darius::Buffers destinations;
                    if (board == Board::Darius) {
                        destinations.emplace("main.bin", std::span(DariusMain, DariusMainSize));
                        destinations.emplace("sub.bin", std::span(DariusSub, DariusSubSize));
                    } else {
                        destinations.emplace("main.bin", std::span(Darius2Main, Darius2MainSize));
                    }

                    // Every native buffer and Darius II boot fixup is checked before any buffer is written.
                    Darius::Publish(title, Darius::ExtraInfo[Current->title], Current->prepared.regions,
                        Current->targets, destinations);
                    Current->published = true;
                    return true;
                },
                Reject);
        }
        return Hooks().Invoke<void *>(PublishClassic<board>);
    }

    void Report(const Creation & creation)
    {
        const auto & directory = Darius::Titles[creation.title].directory;
        spdlog::info(
            "[Ketchup] [Darius] {}: {} mods applied.", directory, TitlePackages[creation.title]->packages.size());
        spdlog::debug("[Ketchup] [Darius] {}: cache {}; fixed native-owned regions; generic M68020={}, M68k={}.",
            directory, creation.prepared.hit ? "hit" : "created", creation.prepared.generic[0],
            creation.prepared.generic[1]);
    }

    template<Board board>
    void *__cdecl CreateClassic(uintptr_t a, uintptr_t b, uintptr_t c, int extraInfo)
    {
        const auto create = [&] {
            return Hooks().Invoke<void *>(CreateClassic<board>, a, b, c, extraInfo);
        };
        const auto arch = Arch(board);

        bool enabled = false;
        for (size_t i = 0; i < Darius::Gaiden; ++i) {
            if (Darius::Titles[i].arch == arch && TitlePackages[i]) {
                enabled = true;
            }
        }
        if (!enabled) {
            return create();
        }

        size_t title = 0;
        const auto routed = Host::TryPrepare(
            [&] {
                title = Darius::Route(arch, extraInfo);
                return true;
            },
            Reject);
        if (!routed) {
            return nullptr;
        }
        if (!TitlePackages[title]) {
            return create();
        }

        Creation creation { title };
        const auto ready = Host::TryPrepare(
            [&] {
                // Mods are written against the embedded programs, before the native loader swaps their words.
                Arcade::Regions source;
                for (size_t i = 0; i < Darius::Titles[title].regions.size(); ++i) {
                    const auto & region = Darius::Titles[title].regions[i];
                    const auto *bytes = Sources[title][i];
                    source.emplace(region.name, Arcade::Bytes(bytes, bytes + region.bytes));
                }

                creation.prepared = Prepare(title, source);
                creation.targets = Arcade::Targets(*TitlePackages[title], Darius::Titles[title]);
                return true;
            },
            Reject);
        if (!ready) {
            return nullptr;
        }

        Scope scope(creation);
        auto *machine = Arcade::FinishCreation(
            create(),
            [&] {
                return !creation.failed && creation.published && creation.cpus == (board == Board::Darius ? 2u : 1u);
            },
            DestroyClassic[board == Board::Darius ? 0 : 1], Reject);
        if (machine) {
            Report(creation);
        }
        return machine;
    }

    struct Entry
    {
        const char *name;
        uint32_t bytes;
    };
    static_assert(sizeof(Entry) == 8);

    struct F3Source
    {
        Arcade::Regions regions;
        std::vector<Arcade::ArchiveMember> members;
    };

    int __fastcall NextEntry(void *archive, Entry **entry);

    F3Source ReadF3(void *archive)
    {
        if (!archive) {
            throw std::invalid_argument("Null native F3 archive");
        }

        F3Source source;
        Entry *entry = nullptr;
        size_t total = 0;
        for (;;) {
            if (!Hooks().Invoke<int>(NextEntry, archive, &entry)) {
                throw std::runtime_error("Native F3 source iteration failed");
            }
            if (!entry) {
                break;
            }
            if (!entry->name || !*entry->name || source.members.size() == 512
                || entry->bytes > Packages::AssetLimit - total) {
                throw std::invalid_argument("Invalid native F3 member");
            }
            total += entry->bytes;

            Arcade::Bytes bytes;
            if (entry->bytes) {
                auto *reader = Memory::ArchiveReader(archive);
                const unsigned char *data = nullptr;
                if (!reader || reader->position || !Host::PeekCallerClean(PeekArchive, reader, entry->bytes, &data)
                    || !data) {
                    throw std::runtime_error("Could not peek a complete native F3 member");
                }
                bytes.assign(data, data + entry->bytes);
            }

            if (std::string_view(entry->name) == "arch") {
                if (bytes != Arcade::Bytes { 'f', '3' }) {
                    throw std::invalid_argument("Unsupported F3 architecture metadata");
                }
            } else {
                const auto region = std::find_if(Darius::GaidenRegions.begin(), Darius::GaidenRegions.end(),
                    [&](const auto & item) { return item.name == entry->name; });
                if (region == Darius::GaidenRegions.end() || !source.regions.emplace(entry->name, bytes).second) {
                    throw std::invalid_argument("Unknown or duplicate Gaiden region");
                }
                bytes.clear();
            }
            source.members.push_back({ entry->name, std::move(bytes) });
        }

        if (source.members.size() != 6) {
            throw std::invalid_argument("Incomplete Gaiden archive");
        }
        Arcade::CheckSources(Darius::Titles[Darius::Gaiden], source.regions);
        return source;
    }

    int __fastcall NextEntry(void *archive, Entry **entry)
    {
        auto *creation = Current && Current->archive == archive ? Current : nullptr;
        if (creation && creation->previousBytes) {
            const auto *reader = Memory::ArchiveReader(archive);
            if (!reader || reader->position != *creation->previousBytes) {
                Reject("Native F3 loader did not consume the complete published region");
            }
            creation->previousBytes.reset();
        }

        const auto result = Hooks().Invoke<int>(NextEntry, archive, entry);
        if (!creation) {
            return result;
        }

        if (!result) {
            Reject("Native F3 publication iteration failed");
        } else if (entry && *entry) {
            if (!(*entry)->name || creation->entries == creation->publication.size()
                || creation->publication[creation->entries].first != (*entry)->name
                || creation->publication[creation->entries].second != (*entry)->bytes) {
                Reject("Invalid or out-of-order native F3 publication");
            } else {
                ++creation->entries;
                if (std::string_view((*entry)->name) != "arch") {
                    creation->previousBytes = (*entry)->bytes;
                }
            }
        }
        return result;
    }

    int __cdecl ImportArchive(void *machine, void *archive)
    {
        const auto result = Hooks().Invoke<int>(ImportArchive, machine, archive);
        if (Current && Current->archive == archive) {
            if (!result) {
                Reject("Native F3 import failed");
            } else {
                Current->published = true;
            }
        }
        return result;
    }

    void *__cdecl CreateF3Machine(const char *arch, void *archive)
    {
        if (!arch || std::strcmp(arch, "f3") != 0 || !TitlePackages[Darius::Gaiden]) {
            return Hooks().Invoke<void *>(CreateF3Machine, arch, archive);
        }

        Creation creation { Darius::Gaiden };
        Arcade::Bytes zip;
        const auto ready = Host::TryPrepare(
            [&] {
                const auto source = ReadF3(archive);
                creation.prepared = Prepare(Darius::Gaiden, source.regions);
                zip = Arcade::StoredArchive(Darius::Titles[Darius::Gaiden], creation.prepared.regions, source.members);
                for (const auto & member : source.members) {
                    creation.publication.emplace_back(member.name,
                        member.name == "arch" ? member.bytes.size() : source.regions.at(member.name).size());
                }
                return true;
            },
            Reject);
        if (!ready) {
            return nullptr;
        }

        std::unique_ptr<void, ArchiveDestroy> replacement(
            CreateArchive(zip.data(), static_cast<int>(zip.size())), DestroyArchive);
        if (!replacement) {
            Reject("Could not create the replacement native F3 archive");
            return nullptr;
        }
        creation.archive = replacement.get();

        Scope scope(creation);
        auto *machine = Arcade::FinishCreation(
            Hooks().Invoke<void *>(CreateF3Machine, arch, replacement.get()),
            [&] {
                return !creation.failed && creation.published && creation.cpus == 2
                    && creation.entries == creation.publication.size() && !creation.previousBytes;
            },
            DestroyF3, Reject);
        if (machine) {
            Report(creation);
        }
        return machine;
    }

    template<size_t slot>
    void HookAccelerator(uintptr_t entry)
    {
        AcceleratorResumes[slot] = entry + AcceleratorResumeOffset;
        if (!Hooks().MidHook(reinterpret_cast<void *>(entry + AcceleratorBoundaryOffset), SuppressAccelerator<slot>,
                "[Ketchup] [Darius] F3 CPU accelerator boundary")) {
            throw std::runtime_error("Could not prepare a Darius accelerator boundary");
        }
    }

    bool LoadPackages()
    {
        const auto root = Backend::ModRoot();
        if (!Backend::HasDirectory(root)) {
            return false;
        }

        bool any = false;
        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            const auto & title = Darius::Titles[i];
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
        bool first = false;
        bool second = false;
        for (size_t i = 0; i < Darius::Gaiden; ++i) {
            if (!TitlePackages[i]) {
                continue;
            }

            const auto & title = Darius::Titles[i];
            (title.arch == Arch(Board::Darius) ? first : second) = true;
            for (size_t region = 0; region < title.regions.size(); ++region) {
                Sources[i][region] = reinterpret_cast<const unsigned char *>(bindings.Address(
                    static_cast<uint32_t>(Darius::SourceRvas[i][region]), title.regions[region].bytes));
            }
        }
        const bool gaiden = TitlePackages[Darius::Gaiden].has_value();

        if (first) {
            DestroyClassic[0] = reinterpret_cast<Destroy>(bindings.Address(DestroyDariusKey));
            DariusMain = reinterpret_cast<unsigned char *>(bindings.Address(DariusMainKey, DariusMainSize));
            DariusSub = reinterpret_cast<unsigned char *>(bindings.Address(DariusSubKey, DariusSubSize));
        }
        if (second) {
            DestroyClassic[1] = reinterpret_cast<Destroy>(bindings.Address(DestroyDarius2Key));
            Darius2Main = reinterpret_cast<unsigned char *>(bindings.Address(Darius2MainKey, Darius2MainSize));
        }
        if (gaiden) {
            DestroyF3 = reinterpret_cast<Destroy>(bindings.Address(DestroyF3Key));
            CreateArchive = reinterpret_cast<ArchiveCreate>(bindings.Address(CreateArchiveKey));
            DestroyArchive = reinterpret_cast<ArchiveDestroy>(bindings.Address(DestroyArchiveKey));
            PeekArchive = bindings.Address(PeekArchiveKey);

            const auto owners = bindings.Owners(AcceleratorKey, AcceleratorExtent);
            if (owners.size() != AcceleratorResumes.size()) {
                throw std::runtime_error("Both selected F3 CPU accelerator owners must be certified");
            }
            HookAccelerator<0>(owners[0].first);
            HookAccelerator<1>(owners[1].first);
        }

        // Supporting hooks only act inside a creation, so every one of them is in place before
        // the creation hooks that open one.
        if (first) {
            Backend::Hook(Hooks(), bindings, PublishDariusKey, PublishClassic<Board::Darius>,
                "[Ketchup] [Darius] Darius program publication");
        }
        if (second) {
            Backend::Hook(Hooks(), bindings, PublishDarius2Key, PublishClassic<Board::Darius2>,
                "[Ketchup] [Darius] Darius II program publication");
        }
        if (first || second) {
            Backend::Hook(
                Hooks(), bindings, CreateClassicCpuKey, ClassicCpu, "[Ketchup] [Darius] Classic CPU creation");
            Backend::Hook(Hooks(), bindings, DestroyClassicCpuKey, DestroyCpu<Board::Darius>,
                "[Ketchup] [Darius] Classic CPU destruction");
            Backend::Hook(Hooks(), bindings, ClassicCommandKey, CpuCommand, "[Ketchup] [Darius] Classic CPU command");
        }
        if (gaiden) {
            Backend::Hook(Hooks(), bindings, ImportF3Key, ImportArchive, "[Ketchup] [Darius] F3 archive import");
            Backend::Hook(Hooks(), bindings, NextEntryKey, NextEntry, "[Ketchup] [Darius] F3 archive iteration");
            Backend::Hook(
                Hooks(), bindings, CreateM68kKey, CreateCpu<Arcade::Cpu::M68k>, "[Ketchup] [Darius] F3 M68k creation");
            Backend::Hook(Hooks(), bindings, CreateM68020Key, CreateCpu<Arcade::Cpu::M68020>,
                "[Ketchup] [Darius] F3 M68020 creation");
            Backend::Hook(
                Hooks(), bindings, DestroyM68kKey, DestroyCpu<Board::F3>, "[Ketchup] [Darius] F3 CPU destruction");
        }

        if (first) {
            Backend::Hook(
                Hooks(), bindings, CreateDariusKey, CreateClassic<Board::Darius>, "[Ketchup] [Darius] Darius board");
        }
        if (second) {
            Backend::Hook(Hooks(), bindings, CreateDarius2Key, CreateClassic<Board::Darius2>,
                "[Ketchup] [Darius] Darius II board");
        }
        if (gaiden) {
            Backend::Hook(Hooks(), bindings, CreateF3Key, CreateF3Machine, "[Ketchup] [Darius] F3 board");
        }
    }

    void Unavailable(const char *error)
    {
        spdlog::error("[Ketchup] [Darius] Mod support unavailable: {}. Games will load unmodified.", error);
    }
} // namespace

void KetchupDarius::CreateFolders()
{
    Backend::CreateModFolders(Target, Darius::Titles, [](const auto & title) { return title.directory; });
}

void KetchupDarius::Load()
{
    // Packages come first: a game without mods never has its native image observed.
    const auto requested = Host::TryPrepare([] { return std::optional(LoadPackages()); }, Unavailable);
    if (!requested.value_or(false)) {
        return;
    }

    const bool installed =
        Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::DariusArcade::profile, InstallHooks);
    if (installed) {
        spdlog::info("[Ketchup] [Darius] Mod support ready.");
    }
}

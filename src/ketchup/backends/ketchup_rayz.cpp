#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_rayz_rom.h"
#include "ketchup_arcade_host.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_rayz_arcade.h"

namespace
{
    namespace Rayz = Ketchup::Rayz;
    namespace Packages = Ketchup::Packages;
    namespace Memory = Ketchup::CartridgeMemory;
    namespace Host = Ketchup::CartridgeHost;
    namespace Backend = Ketchup::Backend;

    constexpr Backend::Target Target { "[Rayz]", L"rayz" };

    // Offline binding identifiers; see ketchup_native_bindings_rayz_arcade.h.
    constexpr uint32_t CreateArchiveKey = 0x45BC0;
    constexpr uint32_t DestroyArchiveKey = 0x479E0;
    constexpr uint32_t PeekArchiveKey = 0x470E0;
    constexpr uint32_t NextEntryKey = 0x47AF0;
    constexpr uint32_t CreateF3Key = 0x724A60;
    constexpr uint32_t DestroyF3Key = 0x724C30;
    constexpr uint32_t ImportF3Key = 0x8CFB0;
    constexpr uint32_t CreatePSXKey = 0x85FF0;
    constexpr uint32_t DestroyPSXKey = 0x86450;
    constexpr uint32_t UnpackKey = 0x889F0;
    constexpr uint32_t CreateM68kKey = 0x4CC30;
    constexpr uint32_t DestroyM68kKey = 0x4CF60;
    constexpr uint32_t AccelerateM68kKey = 0x4D530;
    constexpr uint32_t CreateM68020Key = 0x4F440;
    constexpr uint32_t AccelerateM68020Key = 0x4FC40;
    constexpr uint32_t CreateR3000Key = 0x809C0;
    constexpr uint32_t DestroyR3000Key = 0x80CD0;
    constexpr uint32_t AccelerateR3000Key = 0x80EB0;
    constexpr uint32_t SelectR3000Key = 0x81120;

    // R3000 field set to all ones when native selection is withheld from a generic CPU.
    constexpr size_t R3000SelectionOffset = 104;
    // Most members or regions a native archive may hold.
    constexpr size_t EntryLimit = 512;

    using ArchiveCreate = void *(__fastcall *)(const unsigned char *, int);
    using NativeDestroy = int64_t(__fastcall *)(void *);

    std::array<std::optional<Packages::Inputs>, 3> TitlePackages;
    Ketchup::Arcade::ExecutionPolicy Execution;
    ArchiveCreate CreateArchive;
    NativeDestroy DestroyArchive, DestroyF3, DestroyPSX;
    uintptr_t PeekArchive = 0;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_rayz", GetModuleHandleW(nullptr));
        return hooks;
    }

    struct Creation
    {
        size_t title;
        std::optional<Rayz::Prepared> prepared;
        std::array<void *, Rayz::CpuCount> cpus {};
        std::array<bool, Rayz::CpuCount> generic {};
        std::vector<std::pair<std::string, size_t>> publication;
        size_t entries = 0;
        void *archive = nullptr;
        std::optional<size_t> previousBytes;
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

    void Reject(Creation & creation, const char *error)
    {
        creation.failed = true;
        spdlog::error("[Ketchup] [Rayz] Could not apply mods to {}: {}. The game could not be started.",
            Rayz::Titles[creation.title].directory, error);
    }

    Rayz::Prepared Prepare(size_t title, const Rayz::Regions & source)
    {
        return Rayz::BuildOrLoad(*TitlePackages[title], Rayz::Titles[title], source,
            Backend::GameRoot() / L"ketchup-cache" / Target.cache / Rayz::Titles[title].game, [](DWORD error) {
                spdlog::warn(
                    "[Ketchup] [Rayz] Could not delete an incomplete mod cache file (Windows error {}).", error);
            });
    }

    void Report(const Creation & creation)
    {
        const auto & directory = Rayz::Titles[creation.title].directory;
        spdlog::info(
            "[Ketchup] [Rayz] {}: {} mods applied.", directory, TitlePackages[creation.title]->packages.size());
        spdlog::debug(
            "[Ketchup] [Rayz] {}: cache {}; fixed native-owned regions; generic M68020={}, M68k={}, R3000={}.",
            directory, creation.prepared->hit ? "hit" : "created", creation.generic[0], creation.generic[1],
            creation.generic[2]);
    }

    void Associate(void *cpu, Rayz::Cpu role)
    {
        if (!Current) {
            return;
        }

        auto & creation = *Current;
        Host::TryPrepare(
            [&] {
                if (!cpu) {
                    throw std::runtime_error("Native CPU creation failed");
                }
                const auto index = static_cast<size_t>(role);
                creation.cpus[index] = cpu;
                Execution.Set(cpu, creation.generic[index]);
                return true;
            },
            [&](const char *error) { Reject(creation, error); });
    }

    void *__fastcall M68kCpu(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
    {
        auto *cpu = Hooks().Invoke<void *>(M68kCpu, a, b, c, d);
        Associate(cpu, Rayz::Cpu::M68k);
        return cpu;
    }

    void *__fastcall M68020Cpu(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
    {
        auto *cpu = Hooks().Invoke<void *>(M68020Cpu, a, b, c, d);
        Associate(cpu, Rayz::Cpu::M68020);
        return cpu;
    }

    void *__fastcall R3000Cpu(void *args)
    {
        auto *cpu = Hooks().Invoke<void *>(R3000Cpu, args);
        Associate(cpu, Rayz::Cpu::R3000);
        return cpu;
    }

    int64_t __fastcall FreeM68k(void *cpu)
    {
        return Execution.DestroyCpu(cpu, [&] { return Hooks().Invoke<int64_t>(FreeM68k, cpu); });
    }

    int64_t __fastcall FreeR3000(void *cpu)
    {
        return Execution.DestroyCpu(cpu, [&] { return Hooks().Invoke<int64_t>(FreeR3000, cpu); });
    }

    template<class Install>
    const void *InstallM68k(void *cpu, Install install)
    {
        if (Current && Current->failed) {
            return nullptr;
        }
        return Execution.WithAcceleration(cpu, install);
    }

    const void *__fastcall InstallM68kCpu(void *cpu, const char *id, uint32_t checksum, uintptr_t count)
    {
        return InstallM68k(cpu, [&] { return Hooks().Invoke<const void *>(InstallM68kCpu, cpu, id, checksum, count); });
    }

    const void *__fastcall InstallM68020Cpu(void *cpu, const char *id, uint32_t checksum, uintptr_t count)
    {
        return InstallM68k(
            cpu, [&] { return Hooks().Invoke<const void *>(InstallM68020Cpu, cpu, id, checksum, count); });
    }

    void __fastcall InstallR3000(void *cpu, void *spec)
    {
        if (Current && Current->failed) {
            return;
        }
        Execution.WithAcceleration(cpu, [&] { Hooks().Invoke<void>(InstallR3000, cpu, spec); });
    }

    const void *__fastcall SelectR3000Cpu(void *cpu)
    {
        bool native = false;
        const auto *result = Execution.WithAcceleration(cpu, [&] {
            native = true;
            return Hooks().Invoke<const void *>(SelectR3000Cpu, cpu);
        });
        if (!native) {
            *reinterpret_cast<uint32_t *>(static_cast<unsigned char *>(cpu) + R3000SelectionOffset) = UINT32_MAX;
        }
        return result;
    }

    struct Entry
    {
        const char *name;
        size_t bytes;
    };

    int64_t __fastcall NextEntry(void *archive, Entry **entry);

    struct F3Source
    {
        Rayz::Regions regions;
        std::vector<Rayz::ArchiveMember> members;
    };

    F3Source ReadF3(void *archive)
    {
        if (!archive) {
            throw std::invalid_argument("Null F3 archive");
        }

        F3Source source;
        Entry *entry = nullptr;
        size_t total = 0;
        for (;;) {
            if (!Hooks().Invoke<int64_t>(NextEntry, archive, &entry)) {
                throw std::runtime_error("Native F3 archive iteration failed");
            }
            if (!entry) {
                break;
            }
            if (source.members.size() == EntryLimit || !entry->name || !*entry->name
                || entry->bytes > Packages::AssetLimit - total) {
                throw std::invalid_argument("Invalid or excessive F3 archive content");
            }
            total += entry->bytes;

            const auto found = std::find_if(Rayz::F3Regions.begin(), Rayz::F3Regions.end(),
                [&](const auto & region) { return region.name == entry->name; });
            if (found != Rayz::F3Regions.end()
                && (entry->bytes != found->bytes || source.regions.contains(std::string(found->name)))) {
                throw std::invalid_argument("Duplicate or wrong-sized F3 region");
            }

            Rayz::Bytes snapshot;
            if (entry->bytes) {
                auto *reader = Memory::ArchiveReader(archive);
                const auto *bytes =
                    reader && !reader->position ? Backend::Peek(PeekArchive, reader, entry->bytes) : nullptr;
                if (!bytes) {
                    throw std::runtime_error("Could not peek a complete native F3 member");
                }
                snapshot.assign(bytes, bytes + entry->bytes);
            }

            // Every member keeps its place; a ROM region's bytes are published from the prepared regions instead.
            if (found == Rayz::F3Regions.end()) {
                source.members.push_back({ entry->name, std::move(snapshot) });
            } else {
                source.regions.emplace(found->name, std::move(snapshot));
                source.members.push_back({ entry->name, {} });
            }
        }

        Rayz::CheckSources(Rayz::Titles[0], source.regions);
        return source;
    }

    int64_t __fastcall NextEntry(void *archive, Entry **entry)
    {
        auto *creation = Current && Current->archive == archive ? Current : nullptr;
        if (creation && creation->previousBytes) {
            auto *reader = Memory::ArchiveReader(archive);
            if (!reader || reader->position != *creation->previousBytes) {
                Reject(*creation, "Native F3 loader did not consume the complete ROM/track member");
            }
            creation->previousBytes.reset();
        }

        const auto result = Hooks().Invoke<int64_t>(NextEntry, archive, entry);
        if (creation && result && entry && *entry) {
            const auto *name = (*entry)->name;
            if (!name || creation->entries == creation->publication.size()
                || creation->publication[creation->entries].first != name
                || creation->publication[creation->entries].second != (*entry)->bytes) {
                Reject(*creation, "Invalid or out-of-order native F3 publication entry");
                return result;
            }
            ++creation->entries;

            const auto region = std::find_if(
                Rayz::F3Regions.begin(), Rayz::F3Regions.end(), [&](const auto & item) { return item.name == name; });
            const auto track = name[0] == 't' && name[1] == 'r' ? std::strtol(name + 2, nullptr, 10) : 0;
            if (region != Rayz::F3Regions.end() || (track >= 1 && track <= 99)) {
                creation->previousBytes = (*entry)->bytes;
            }
        }
        return result;
    }

    int64_t __fastcall ImportArchive(void *machine, void *archive)
    {
        const auto result = Hooks().Invoke<int64_t>(ImportArchive, machine, archive);
        if (Current && Current->archive == archive && !result) {
            Reject(*Current, "Native F3 import failed");
        }
        return result;
    }

    void *__fastcall CreateF3Machine(const char *arch, void *archive)
    {
        if (!arch || std::string_view(arch) != "f3" || !TitlePackages[0]) {
            return Hooks().Invoke<void *>(CreateF3Machine, arch, archive);
        }

        Creation creation { 0 };
        Rayz::Bytes zip;
        const auto ready = Host::TryPrepare(
            [&] {
                const auto source = ReadF3(archive);
                creation.prepared = Prepare(0, source.regions);
                zip = Rayz::StoredArchive(Rayz::Titles[0], creation.prepared->regions, source.members);
                for (const auto & member : source.members) {
                    const auto region = source.regions.find(member.name);
                    creation.publication.emplace_back(
                        member.name, region == source.regions.end() ? member.bytes.size() : region->second.size());
                }
                creation.generic = creation.prepared->generic;
                return true;
            },
            [&](const char *error) { Reject(creation, error); });
        if (!ready) {
            return nullptr;
        }

        std::unique_ptr<void, NativeDestroy> replacement(
            CreateArchive(zip.data(), static_cast<int>(zip.size())), DestroyArchive);
        if (!replacement) {
            Reject(creation, "Could not create the replacement native F3 archive");
            return nullptr;
        }
        creation.archive = replacement.get();

        Scope scope(creation);
        auto *machine = Ketchup::Arcade::FinishCreation(
            Hooks().Invoke<void *>(CreateF3Machine, arch, replacement.get()),
            [&] { return !creation.failed && creation.entries == creation.publication.size(); }, DestroyF3,
            [&](const char *error) { Reject(creation, error); });
        if (!machine) {
            return nullptr;
        }

        Report(creation);
        return machine;
    }

    struct Descriptor
    {
        const char *name;
        unsigned char *bytes;
        size_t size;
    };

    struct Node
    {
        Descriptor *region;
        Node *next;
    };

    void *__fastcall UnpackArchive(void *archive)
    {
        auto *list = Hooks().Invoke<void *>(UnpackArchive, archive);
        if (!Current || Current->title == 0) {
            return list;
        }

        auto & creation = *Current;
        Host::TryPrepare(
            [&] {
                if (!list) {
                    throw std::runtime_error("Native PSX archive unpack failed");
                }

                const auto & title = Rayz::Titles[creation.title];
                std::map<std::string, Descriptor *> destinations;
                Rayz::Regions source;
                size_t count = 0;
                for (auto *node = *static_cast<Node **>(list); node; node = node->next) {
                    if (++count > EntryLimit || !node->region || !node->region->name) {
                        throw std::invalid_argument("Invalid native PSX region list");
                    }

                    auto & descriptor = *node->region;
                    const auto found = std::find_if(title.regions.begin(), title.regions.end(),
                        [&](const auto & region) { return region.name == descriptor.name; });
                    if (found == title.regions.end()) {
                        continue;
                    }
                    if (!descriptor.bytes || descriptor.size != found->bytes
                        || !destinations.emplace(std::string(found->name), &descriptor).second) {
                        throw std::invalid_argument("Duplicate or wrong-sized native PSX region");
                    }
                    source.emplace(found->name, Rayz::Bytes(descriptor.bytes, descriptor.bytes + descriptor.size));
                }

                auto prepared = Prepare(creation.title, source);
                for (size_t i = 0; i < Rayz::CpuCount; ++i) {
                    if (creation.cpus[i]) {
                        Execution.Set(creation.cpus[i], prepared.generic[i]);
                    }
                }
                creation.generic = prepared.generic;
                creation.prepared = std::move(prepared);

                for (const auto & region : title.regions) {
                    auto *destination = destinations.at(std::string(region.name));
                    const auto & bytes = creation.prepared->regions.at(std::string(region.name));
                    std::copy(bytes.begin(), bytes.end(), destination->bytes);
                }
                return true;
            },
            [&](const char *error) { Reject(creation, error); });
        return list;
    }

    void *__fastcall CreatePSXMachine(const char *arch, const void *filename, int size)
    {
        size_t title = TitlePackages.size();
        if (arch) {
            for (size_t i = 1; i < TitlePackages.size(); ++i) {
                if (TitlePackages[i] && Rayz::Titles[i].arch == arch) {
                    title = i;
                }
            }
        }
        if (title == TitlePackages.size()) {
            return Hooks().Invoke<void *>(CreatePSXMachine, arch, filename, size);
        }

        Creation creation { title };
        creation.generic[static_cast<size_t>(Rayz::Cpu::R3000)] = true;

        Scope scope(creation);
        auto *machine = Ketchup::Arcade::FinishCreation(
            Hooks().Invoke<void *>(CreatePSXMachine, arch, filename, size),
            [&] { return !creation.failed && creation.prepared.has_value(); }, DestroyPSX,
            [&](const char *error) { Reject(creation, error); });
        if (!machine) {
            return nullptr;
        }

        Report(creation);
        return machine;
    }

    bool LoadPackages()
    {
        bool any = false;
        const auto root = Backend::ModRoot();
        if (!Backend::HasDirectory(root)) {
            return false;
        }

        for (size_t i = 0; i < TitlePackages.size(); ++i) {
            const auto path = root / Rayz::Titles[i].directory;
            if (!Backend::HasDirectory(path)) {
                continue;
            }

            auto discovered = Packages::Discover(path);
            if (discovered.empty()) {
                continue;
            }

            const auto identity = Rayz::Identity(Rayz::Titles[i]);
            TitlePackages[i] = Packages::Load(std::move(discovered),
                { "arcade-roms", std::string(Rayz::Titles[i].game), identity, identity },
                [](const auto & file) { return Packages::ReadBytes(file); });
            Rayz::Targets(*TitlePackages[i], Rayz::Titles[i]);
            any = true;
        }
        return any;
    }

    // Supporting hooks first, machine factories last: a factory must never run without the hooks it relies on.
    void InstallHooks(const Ketchup::NativeBindings::Image & bindings)
    {
        const bool f3 = TitlePackages[0].has_value();
        const bool psx = TitlePackages[1] || TitlePackages[2];

        if (f3) {
            CreateArchive = reinterpret_cast<ArchiveCreate>(bindings.Address(CreateArchiveKey));
            DestroyArchive = reinterpret_cast<NativeDestroy>(bindings.Address(DestroyArchiveKey));
            DestroyF3 = reinterpret_cast<NativeDestroy>(bindings.Address(DestroyF3Key));
            PeekArchive = bindings.Address(PeekArchiveKey);
        }
        if (psx) {
            DestroyPSX = reinterpret_cast<NativeDestroy>(bindings.Address(DestroyPSXKey));
        }

        if (f3) {
            Backend::Hook(Hooks(), bindings, ImportF3Key, ImportArchive, "[Ketchup] [Rayz] F3 archive import");
            Backend::Hook(Hooks(), bindings, NextEntryKey, NextEntry, "[Ketchup] [Rayz] F3 archive iteration");
        }
        if (psx) {
            Backend::Hook(Hooks(), bindings, UnpackKey, UnpackArchive, "[Ketchup] [Rayz] PSX archive unpack");
        }
        Backend::Hook(Hooks(), bindings, CreateM68kKey, M68kCpu, "[Ketchup] [Rayz] M68k creation");
        if (f3) {
            Backend::Hook(Hooks(), bindings, CreateM68020Key, M68020Cpu, "[Ketchup] [Rayz] M68020 creation");
        }
        Backend::Hook(Hooks(), bindings, DestroyM68kKey, FreeM68k, "[Ketchup] [Rayz] M68k destruction");
        if (psx) {
            Backend::Hook(Hooks(), bindings, CreateR3000Key, R3000Cpu, "[Ketchup] [Rayz] R3000 creation");
            Backend::Hook(Hooks(), bindings, DestroyR3000Key, FreeR3000, "[Ketchup] [Rayz] R3000 destruction");
        }
        Backend::Hook(Hooks(), bindings, AccelerateM68kKey, InstallM68kCpu, "[Ketchup] [Rayz] M68k acceleration");
        if (f3) {
            Backend::Hook(
                Hooks(), bindings, AccelerateM68020Key, InstallM68020Cpu, "[Ketchup] [Rayz] M68020 acceleration");
        }
        if (psx) {
            Backend::Hook(Hooks(), bindings, AccelerateR3000Key, InstallR3000, "[Ketchup] [Rayz] R3000 acceleration");
            Backend::Hook(Hooks(), bindings, SelectR3000Key, SelectR3000Cpu, "[Ketchup] [Rayz] R3000 selection");
        }

        if (f3) {
            Backend::Hook(Hooks(), bindings, CreateF3Key, CreateF3Machine, "[Ketchup] [Rayz] F3 machine");
        }
        if (psx) {
            Backend::Hook(Hooks(), bindings, CreatePSXKey, CreatePSXMachine, "[Ketchup] [Rayz] PSX machine");
        }
    }
} // namespace

void KetchupRayz::CreateFolders()
{
    Backend::CreateModFolders(Target, Rayz::Titles, [](const auto & title) { return title.directory; });
}

void KetchupRayz::Load()
{
    // Packages come first so that a game without mods is never inspected at all.
    std::string failure;
    const auto selected = Host::TryPrepare(
        [] { return std::optional<bool>(LoadPackages()); }, [&failure](const char *error) { failure = error; });
    if (!selected) {
        spdlog::error("[Ketchup] [Rayz] Mod support unavailable: {}. Games will load unmodified.", failure);
        return;
    }
    if (!*selected) {
        return;
    }

    if (!Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::RayzArcade::profile, InstallHooks)) {
        return;
    }

    spdlog::info("[Ketchup] [Rayz] Mod support ready.");
}

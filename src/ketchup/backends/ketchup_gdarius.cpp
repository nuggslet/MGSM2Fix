#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_gdarius_rom.h"
#include "ketchup_archive.h"
#include "ketchup_backend.h"
#include "ketchup_image.h"
#include "ketchup_native_bindings_gdarius_consumer.h"
#include <chrono>
#include <mutex>

namespace
{
    namespace GDarius = Ketchup::GDarius;
    namespace Packages = Ketchup::Packages;
    namespace Host = Ketchup::CartridgeHost;
    namespace Backend = Ketchup::Backend;

    constexpr Backend::Target Target { "[G-Darius]", L"gdarius" };

    // Offline binding identifiers; see ketchup_native_bindings_gdarius_consumer.h.
    constexpr uint32_t CreatePSXKey = 0x46AA0;
    constexpr uint32_t FindMemberKey = 0x41CF0;
    constexpr uint32_t ReadCDKey = 0x62D90;
    constexpr uint32_t DestroyCDKey = 0x62CE0;
    constexpr uint32_t SourceReadKey = 0x21620;
    constexpr uint32_t SourcePrefetchKey = 0x21760;

    // Where the native PSX core keeps its CD device.
    constexpr size_t CoreCDOffset = 36;
    // Sectors of lead-in before the first sector of the track.
    constexpr uint32_t PregapSectors = 150;
    // The CD source manager's std::string name, and its cache of raw sectors.
    constexpr size_t ManagerNameOffset = 72;
    constexpr size_t ManagerNameLengthOffset = 88;
    constexpr size_t ManagerNameCapacityOffset = 92;
    constexpr size_t ManagerCacheOffset = 104;
    constexpr size_t ManagerCacheSlots = 4;
    // A std::string of this capacity or more keeps its characters on the heap.
    constexpr uint32_t InlineNameCapacity = 16;

    // The consumer track inside the collection, and the same member as the native CD source may name it.
    constexpr std::string_view DiscMember = "system/roms/g_darius_ps_ripped_washed-20210927.bin";
    constexpr std::string_view RelativeDiscMember = "roms/g_darius_ps_ripped_washed-20210927.bin";

    struct Member
    {
        const char *name;
        unsigned char *bytes;
        uint32_t size;
    };

    struct CD
    {
        unsigned char beforeRead[28];
        void *read;
        void *prefetch;
        void *context;
        unsigned char beforeSector[56];
        uint32_t sector;
        uint32_t unused;
        unsigned char *data;
        unsigned char tail[8];
    };

    static_assert(sizeof(Member) == 12 && sizeof(CD) == 116);
    static_assert(offsetof(CD, read) == 28 && offsetof(CD, context) == 36 && offsetof(CD, sector) == 96
        && offsetof(CD, data) == 104);

    struct Creation
    {
        bool verified = false;
        std::string ramReport;
    };

    thread_local Creation *Creating = nullptr;

    struct CreationScope
    {
        Creation *previous = Creating;

        explicit CreationScope(Creation *current) { Creating = current; }

        ~CreationScope() { Creating = previous; }
    };

    struct Owner
    {
        GDarius::Disc disc;
        std::shared_ptr<Ketchup::VerifiedRawImage> source;
    };

    std::map<CD *, Owner> Owners;
    std::mutex OwnersMutex;
    uintptr_t SourceRead = 0;
    uintptr_t SourcePrefetch = 0;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_gdarius", GetModuleHandleW(nullptr));
        return hooks;
    }

    std::filesystem::path CacheRoot()
    {
        return Backend::GameRoot() / L"ketchup-cache" / Target.cache;
    }

    // Boot RAM and disc mods share the collection's single CONSUMER folder.
    constexpr std::array<std::string_view, 1> ConsumerFolder { "GDarius\\CONSUMER" };
    const std::array<Packages::Target, 2> Consumer { Packages::Target { "psx-memory", "g-darius-psx-jp-memory" },
        Packages::Target { "psx-disc", "g-darius-psx-jp" } };

    std::optional<Packages::Inputs> LoadInputs(const Packages::Target & target)
    {
        const auto path = Backend::ModRoot() / ConsumerFolder[0];
        if (!Backend::HasDirectory(path)) {
            return {};
        }

        auto packages = Packages::ForGame(Packages::Discover(path), target, Consumer);
        if (std::none_of(packages.begin(), packages.end(), [](const auto & p) { return p.enabled; })) {
            return {};
        }
        return Packages::Load(std::move(packages), target, [](const auto & file) { return Packages::ReadBytes(file); });
    }

    double Milliseconds(std::chrono::steady_clock::time_point start)
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }

    void CleanupError(DWORD error)
    {
        spdlog::warn("[Ketchup] [G-Darius] Could not delete an incomplete mod cache file (Windows error {}).", error);
    }

    void Rejected(const char *error)
    {
        spdlog::error("[Ketchup] [G-Darius] Mods not applied: {}. The game will load without them.", error);
    }

    [[noreturn]] void SectorFailed(const char *error)
    {
        spdlog::critical("[Ketchup] [G-Darius] Could not read modded disc data: {}. The game cannot continue.", error);
        std::terminate();
    }

    Member *__fastcall FindMember(void *archive, const char *name)
    {
        auto *member = Hooks().Invoke<Member *>(FindMember, archive, name);
        if (!Creating || !member || !name || std::strcmp(name, "ram.le32.bin") != 0) {
            return member;
        }

        Host::TryPrepare(
            [&] {
                if (!member->bytes) {
                    throw std::invalid_argument("Null native boot-RAM allocation");
                }
                const std::span<const unsigned char> source(member->bytes, member->size);
                GDarius::IdentifyRam(source);
                Creating->verified = true;

                const std::string hash(GDarius::RamHash);
                const auto inputs = LoadInputs({ "psx-memory", "g-darius-psx-jp-memory", hash, hash });
                if (!inputs) {
                    return true;
                }

                const auto start = std::chrono::steady_clock::now();
                auto build = GDarius::BuildRam(*inputs, source, CacheRoot(), CleanupError);
                const auto ms = Milliseconds(start);
                spdlog::debug("[Ketchup] [G-Darius] Boot RAM: {} packages, {} bytes, cache {} in {:.1f} ms; "
                              "native copying/reset ownership retained, output SHA-256 {}.",
                    inputs->packages.size(), build.image.size(), build.hit ? "hit" : "created", ms,
                    Ketchup::Sha256Of(build.image));
                auto report = fmt::format("[Ketchup] [G-Darius] Boot RAM: {} mods applied.", inputs->packages.size());
                std::copy(build.image.begin(), build.image.end(), member->bytes);
                Creating->ramReport = std::move(report);
                return true;
            },
            Rejected);
        return member;
    }

    void *__cdecl CreatePSX(void *archive)
    {
        Creation creation;
        const bool requested =
            Host::TryPrepare([] { return Backend::HasDirectory(Backend::ModRoot()); }, Rejected);

        CreationScope scope(requested ? &creation : nullptr);
        auto *core = Hooks().Invoke<void *>(CreatePSX, archive);
        if (!requested || !core) {
            return core;
        }
        if (!creation.verified) {
            Rejected("Consumer boot-RAM identity was not verified; disc publication refused");
            return core;
        }
        if (!creation.ramReport.empty()) {
            spdlog::info("{}", creation.ramReport);
        }

        Host::TryPrepare(
            [&] {
                const std::string hash(GDarius::DiscHash);
                const auto inputs = LoadInputs({ "psx-disc", "g-darius-psx-jp", hash, hash });
                if (!inputs) {
                    return true;
                }

                const auto start = std::chrono::steady_clock::now();
                const auto member = Ketchup::FindCollectionMember(Backend::GameRoot(), std::string(DiscMember));
                if (member.extent.size != uint64_t { GDarius::DiscSectors } * Ketchup::RawSectorSize) {
                    throw std::invalid_argument("Unsupported G-Darius consumer track geometry");
                }
                const auto file = std::make_shared<Ketchup::VerifiedRawImage>(
                    member.container, hash, member.extent.offset, GDarius::DiscSectors);
                Ketchup::PatchSource source { member.extent.size,
                    [file](uint64_t offset, std::span<unsigned char> bytes) { file->ReadBytes(offset, bytes); } };
                auto disc = GDarius::BuildDisc(*inputs, source, CacheRoot(), CleanupError);

                CD *cd;
                std::memcpy(&cd, static_cast<unsigned char *>(core) + CoreCDOffset, sizeof(cd));
                if (!cd) {
                    throw std::invalid_argument("Null native consumer CD device");
                }

                const auto ms = Milliseconds(start);
                auto report = fmt::format("[Ketchup] [G-Darius] Disc: {} packages, {} sectors, cache {} in {:.1f} ms; "
                                          "{} source-copy extents, {} literal bytes; native track/readiness retained.",
                    inputs->packages.size(), GDarius::DiscSectors, disc.hit ? "hit" : "created", ms, disc.extents,
                    disc.literals);
                {
                    std::lock_guard lock(OwnersMutex);
                    if (!Owners.emplace(cd, Owner { std::move(disc), file }).second) {
                        throw std::invalid_argument("Native CD owner already has a prepared disc");
                    }
                }
                spdlog::info("[Ketchup] [G-Darius] Disc: {} mods applied.", inputs->packages.size());
                spdlog::debug("{}", report);
                return true;
            },
            Rejected);
        return core;
    }

    uintptr_t __cdecl ReadCD(CD *cd)
    {
        std::lock_guard lock(OwnersMutex);
        const auto found = Owners.find(cd);
        if (found == Owners.end()) {
            return Hooks().Invoke<uintptr_t>(ReadCD, cd);
        }

        auto & owner = found->second;
        const auto original = Hooks().Invoke<uintptr_t>(ReadCD, cd);
        if (cd->sector < PregapSectors || !original) {
            return original;
        }

        return Host::TryPrepare(
            [&] {
                if (cd->read != reinterpret_cast<void *>(SourceRead)
                    || cd->prefetch != reinterpret_cast<void *>(SourcePrefetch) || !cd->context
                    || reinterpret_cast<uintptr_t>(cd->data) != original
                    || cd->sector - PregapSectors >= GDarius::DiscSectors) {
                    throw std::invalid_argument("Unexpected native consumer sector publication");
                }

                auto *manager = static_cast<unsigned char *>(cd->context);
                uint32_t length;
                uint32_t capacity;
                std::memcpy(&length, manager + ManagerNameLengthOffset, sizeof(length));
                std::memcpy(&capacity, manager + ManagerNameCapacityOffset, sizeof(capacity));
                const char *name = reinterpret_cast<const char *>(manager + ManagerNameOffset);
                if (capacity >= InlineNameCapacity) {
                    std::memcpy(&name, manager + ManagerNameOffset, sizeof(name));
                }
                if (!name || length > capacity || length > 128) {
                    throw std::invalid_argument("Invalid native CD source name");
                }

                const std::string_view sourceName(name, length);
                if (sourceName != RelativeDiscMember && sourceName != DiscMember) {
                    throw std::invalid_argument("Native CD source does not match the prepared consumer image");
                }

                const auto first = reinterpret_cast<uintptr_t>(manager + ManagerCacheOffset);
                if (original < first || original - first >= ManagerCacheSlots * Ketchup::RawSectorSize
                    || (original - first) % Ketchup::RawSectorSize) {
                    throw std::invalid_argument("Unexpected native CD cache slot");
                }

                cd->data = owner.disc.Read((original - first) / Ketchup::RawSectorSize, cd->sector - PregapSectors,
                    std::span<const unsigned char, Ketchup::RawSectorSize>(cd->data, Ketchup::RawSectorSize));
                return reinterpret_cast<uintptr_t>(cd->data);
            },
            SectorFailed);
    }

    uintptr_t __cdecl DestroyCD(CD *cd)
    {
        std::lock_guard lock(OwnersMutex);
        const auto result = Hooks().Invoke<uintptr_t>(DestroyCD, cd);
        Owners.erase(cd);
        return result;
    }
} // namespace

void KetchupGDarius::CreateFolders()
{
    Backend::CreateModFolders(Target, ConsumerFolder, [](std::string_view folder) { return folder; });
}

void KetchupGDarius::Load()
{
    const bool installed = Backend::Install(
        Target, Hooks(), Ketchup::NativeBindings::Profiles::GDariusConsumer::profile, [](const auto & bindings) {
            SourceRead = bindings.Address(SourceReadKey);
            SourcePrefetch = bindings.Address(SourcePrefetchKey);

            // Creation goes in last: it is the only hook that starts publishing through the others.
            Backend::Hook(Hooks(), bindings, DestroyCDKey, DestroyCD, "[Ketchup] [G-Darius] CD device destruction");
            Backend::Hook(Hooks(), bindings, ReadCDKey, ReadCD, "[Ketchup] [G-Darius] CD sector read");
            Backend::Hook(Hooks(), bindings, FindMemberKey, FindMember, "[Ketchup] [G-Darius] Boot RAM member");
            Backend::Hook(Hooks(), bindings, CreatePSXKey, CreatePSX, "[Ketchup] [G-Darius] Consumer PSX core");
        });
    if (installed) {
        spdlog::info("[Ketchup] [G-Darius] Mod support ready.");
    }
}

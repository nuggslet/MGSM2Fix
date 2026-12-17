#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_night_strikers_rom.h"
#include "ketchup_megacd.h"
#include "ketchup_disk_file.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_night_cartridges.h"
#include <chrono>
#include <map>
#include <mutex>
#include <intrin.h>
#include <cstring>

namespace
{
    namespace Night = Ketchup::NightStrikers;
    namespace MCD = Ketchup::MegaCD;
    namespace Backend = Ketchup::Backend;
    namespace Host = Ketchup::CartridgeHost;
    namespace Disk = Ketchup::DiskFile;
    namespace Packages = Ketchup::Packages;
    using Console = Night::Console;
    using Prepared = Host::Prepared;

    constexpr Backend::Target Target { "[Night Strikers]", L"night-strikers",
        "native cartridge ownership retained" };

    // Offline binding identifiers; see ketchup_native_bindings_night_cartridges.h.
    constexpr uint32_t LoadSMSKey = 0x8F1D0;
    constexpr uint32_t LoadNESKey = 0x93AB0;
    constexpr uint32_t CreateSNESKey = 0xB5010;
    constexpr uint32_t DiskSizeKey = 0x1D7290;
    constexpr uint32_t DiskReadKey = 0x1D6CC0;
    constexpr uint32_t ReaderPeekKey = 0x3C070;
    constexpr uint32_t DecompressKey = 0x1FE840;

    // The native read request carries its filename after its owner word.
    constexpr size_t RequestFilename = 4;
    // The read task's file handle; all ones when the read did not start.
    constexpr size_t TaskHandle = 260;

    uintptr_t ReaderPeek = 0, NativeDecompress = 0;

    std::mutex DiskMutex;
    std::map<std::string, std::optional<std::string>> DiskPaths;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_night_strikers", GetModuleHandleW(nullptr));
        return hooks;
    }

    void Rejected(const char *error)
    {
        Backend::Rejected(Target, error);
    }

    // Where the CS Pack keeps its Mega-CD archives, below windata\.
    std::filesystem::path DiskFolder()
    {
        return std::filesystem::path(L"dlc") / L"3380600";
    }

    std::optional<Prepared> Prepare(Console console, std::span<const unsigned char> image)
    {
        const auto identity = Night::Identify(image, console);
        // Both Operation Wolf NES releases are one internal title, so they share a folder.
        std::vector<Packages::Target> shared;
        for (const auto & profile : Night::Profiles) {
            if (profile.release == identity.profile.release) {
                shared.push_back({ std::string(profile.Backend()), std::string(profile.game) });
            }
        }

        return Backend::Publish(
            Target, identity.profile, image,
            [&](const auto & inputs, const auto & cache, auto cleanupError) {
                return Night::BuildOrLoad(inputs, image, identity, cache, cleanupError);
            },
            shared);
    }

    void *__fastcall LoadSMS(void *archive, uint32_t size);

    void *CallSMS(void *archive, uint32_t byteCount, void *z80)
    {
        const auto entry = Hooks().Trampoline(LoadSMS);
        void *result;
        __asm
        {
            mov ecx, archive
            mov edx, byteCount
            push z80
            call entry
            add esp, 4
            mov result, eax
        }
        return result;
    }

    void *__fastcall LoadSMS(void *archive, uint32_t size)
    {
        // The native third argument is caller-cleaned; declaring it __fastcall would pop it twice.
        auto *z80 =
            *reinterpret_cast<void **>(static_cast<unsigned char *>(_AddressOfReturnAddress()) + sizeof(void *));

        return Backend::LoadArchive(
            Target, archive, ReaderPeek, size, Night::ImageLimit,
            [](std::span<const unsigned char> image) { return Prepare(Console::SMS, image); },
            [&](size_t length) { return CallSMS(archive, static_cast<uint32_t>(length), z80); });
    }

    int __cdecl LoadNES(void *machine, void *archive)
    {
        return Backend::LoadINes(
            Target, archive, ReaderPeek, Night::ImageLimit,
            [](std::span<const unsigned char> image) { return Prepare(Console::NES, image); },
            [&](size_t) { return Hooks().Invoke<int>(LoadNES, machine, archive); });
    }

    void *__cdecl CreateSNES(void *context, const unsigned char *source, uint32_t size, uint32_t flags)
    {
        return Backend::Construct(
            Target, source, size, Night::ImageLimit,
            [](std::span<const unsigned char> image) { return Prepare(Console::SNES, image); },
            [&](const unsigned char *image, uint32_t length) {
                return Hooks().Invoke<void *>(CreateSNES, context, image, length, flags);
            });
    }

    size_t Decompress(std::span<const unsigned char> source, std::span<unsigned char> output)
    {
        const auto entry = NativeDecompress;
        const auto *bytes = source.data();
        const auto byteCount = source.size(), capacity = output.size();
        auto *destination = output.data();
        size_t result;
        // This private native wrapper uses ECX/EDX arguments with caller-cleaned stack arguments.
        __asm
        {
            mov ecx, destination
            mov edx, capacity
            push byteCount
            push bytes
            call entry
            add esp, 8
            mov result, eax
        }
        if (result > capacity)
        {
            throw std::runtime_error("Native Mega-CD Zstandard decoder rejected a data block");
        }
        return result;
    }

    // A data track is published as a prepared file the native disk reader opens in place of its
    // own, and its packages pin a decoded baseline, so it does not go through Backend::Publish.
    std::optional<std::string> PrepareDisk(const MCD::Profile & profile)
    {
        const auto directory = Backend::ModRoot() / profile.release;
        if (!Backend::HasDirectory(directory)) {
            return {};
        }

        auto packages = Packages::Discover(directory, true);
        if (std::none_of(packages.begin(), packages.end(), [](const auto & package) { return package.enabled; })) {
            return {};
        }

        const auto inputs = Packages::Load(std::move(packages),
            { "megacd-disc", std::string(profile.game), std::string(profile.sourceSha256),
                std::string(profile.baselineSha256) },
            [](const auto & file) { return Packages::ReadBytes(file); });

        const auto start = std::chrono::steady_clock::now();
        const auto source =
            Packages::ReadBytes(Backend::GameRoot() / L"windata" / DiskFolder() / profile.filename, MCD::ArchiveLimit);
        MCD::Identify(source, profile.filename);

        const auto layout = MCD::Parse(source);
        const auto baseline = MCD::Decode(source, layout, Decompress);
        if (Ketchup::Sha256Of(baseline) != profile.baselineSha256) {
            throw std::invalid_argument("Native Mega-CD decoded data-track baseline mismatch");
        }

        const auto build = MCD::BuildOrLoad(inputs, source, layout, baseline, profile,
            Backend::GameRoot() / L"ketchup-cache" / L"night-strikers-megacd", Decompress, [](DWORD error) {
                spdlog::warn(
                    "[Ketchup] [Night Strikers] Could not delete an incomplete mod cache file (Windows error {}).",
                    error);
            });
        const auto elapsed =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

        spdlog::info("[Ketchup] [Night Strikers] {}: {} mods applied.", profile.release, inputs.packages.size());
        spdlog::debug("[Ketchup] [Night Strikers] {}: {} packages, {} archive bytes, cache {} in {:.1f} ms; "
                      "native disc/file/audio ownership retained, output SHA-256 {}.",
            profile.release, inputs.packages.size(), build.size, build.hit ? "hit" : "created", elapsed, build.digest);
        return build.path.string();
    }

    std::optional<std::string> DiskPath(std::string_view name)
    {
        auto normalized = std::string(name);
        std::replace(normalized.begin(), normalized.end(), '/', '\\');

        for (const auto & profile : MCD::Profiles) {
            const auto relative = DiskFolder() / profile.filename;
            const auto absolute = Backend::GameRoot() / L"windata" / relative;
            if (std::filesystem::path(normalized) != relative && std::filesystem::path(normalized) != absolute) {
                continue;
            }

            std::lock_guard lock(DiskMutex);
            const auto key = std::string(profile.filename);
            if (const auto found = DiskPaths.find(key); found != DiskPaths.end()) {
                return found->second;
            }

            auto path = Host::TryPrepare(
                [&]() -> std::optional<std::string> {
                    if (!Backend::HasDirectory(Backend::ModRoot())) {
                        return {};
                    }
                    return PrepareDisk(profile);
                },
                Rejected);
            DiskPaths.emplace(key, path);
            return path;
        }
        return {};
    }

    uint64_t __stdcall DiskSize(Disk::String *name)
    {
        auto path = Host::TryPrepare(
            [&]() -> std::optional<std::string> {
                if (!name) {
                    throw std::invalid_argument("Null native disk filename");
                }
                return DiskPath(name->View());
            },
            Rejected);
        if (!path) {
            return Hooks().Invoke<uint64_t>(DiskSize, name);
        }

        auto local = *name;
        Disk::Redirect redirected(local, *path);
        const auto size = Hooks().Invoke<uint64_t>(DiskSize, &local);
        if (!size) {
            spdlog::error("[Ketchup] [Night Strikers] The game could not open the modded Mega-CD disc.");
        }
        return size;
    }

    char __fastcall DiskRead(void *task, void *, void *request)
    {
        auto *name = request ? reinterpret_cast<Disk::String *>(static_cast<unsigned char *>(request) + RequestFilename)
                             : nullptr;
        auto path = Host::TryPrepare(
            [&]() -> std::optional<std::string> {
                if (!name) {
                    throw std::invalid_argument("Null native disk read request");
                }
                return DiskPath(name->View());
            },
            Rejected);
        if (!path) {
            return Hooks().InvokeThis<char>(DiskRead, task, request);
        }

        Disk::Request local;
        std::memcpy(&local, request, sizeof(local));
        Disk::Redirect redirected(local.filename, *path);
        const auto result = Hooks().InvokeThis<char>(DiskRead, task, &local);

        const auto handle = *reinterpret_cast<uintptr_t *>(static_cast<unsigned char *>(task) + TaskHandle);
        if (handle == std::numeric_limits<uintptr_t>::max()) {
            spdlog::error("[Ketchup] [Night Strikers] The game could not read the modded Mega-CD disc.");
        }
        return result;
    }
} // namespace

void KetchupNightStrikers::CreateFolders()
{
    const auto release = [](const auto & profile) { return profile.release; };
    Backend::CreateModFolders(Target, Night::Profiles, release);
    Backend::CreateModFolders(Target, MCD::Profiles, release);
}

void KetchupNightStrikers::Load()
{
    const bool installed = Backend::Install(
        Target, Hooks(), Ketchup::NativeBindings::Profiles::NightCartridges::profile, [](const auto & bindings) {
            ReaderPeek = bindings.Address(ReaderPeekKey);
            NativeDecompress = bindings.Address(DecompressKey);

            Backend::Hook(Hooks(), bindings, LoadSMSKey, LoadSMS, "[Ketchup] [Night Strikers] SMS cartridge");
            Backend::Hook(Hooks(), bindings, LoadNESKey, LoadNES, "[Ketchup] [Night Strikers] NES cartridge");
            Backend::Hook(Hooks(), bindings, CreateSNESKey, CreateSNES, "[Ketchup] [Night Strikers] SNES cartridge");
            Backend::Hook(Hooks(), bindings, DiskSizeKey, DiskSize, "[Ketchup] [Night Strikers] Mega-CD disc size");
            Backend::Hook(Hooks(), bindings, DiskReadKey, DiskRead, "[Ketchup] [Night Strikers] Mega-CD disc read");
        });

    if (!installed) {
        return;
    }

    spdlog::info("[Ketchup] [Night Strikers] Mod support ready.");
}

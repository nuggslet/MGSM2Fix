#pragma once

#include "m2hook.h"
#include "ketchup_cartridge_host.h"
#include "ketchup_native_bindings.h"
#include <chrono>

// The parts every native backend shares: where its mods live, how a prepared
// image is published and reported, and how its hooks are installed.
namespace Ketchup::Backend
{
    struct Target
    {
        // Log tag after [Ketchup], e.g. "[Contra] [Arcade]".
        std::string_view tag;
        // Folder below ketchup-cache\.
        std::wstring_view cache;
        // What the native side keeps owning once the image is published.
        std::string_view ownership = "native ROM ownership retained";
    };

    inline std::filesystem::path GameRoot()
    {
        return M2Hook::GetInstance().ModuleLocation().parent_path();
    }

    // Each game's mods live in mods\<internal title>\<version>, the folder names the collection itself uses.
    inline std::filesystem::path ModRoot()
    {
        return GameRoot() / L"mods";
    }

    // Creates each title's mod folder up front, as MGS1 does, so players don't have to work out its name.
    // `folder` gives a title's path below mods\. An empty folder holds no mods, so nothing else changes.
    template<class Titles, class Folder>
    void CreateModFolders(const Target & target, const Titles & titles, Folder folder)
    {
        for (const auto & title : titles) {
            const auto name = folder(title);
            std::error_code error;
            std::filesystem::create_directories(ModRoot() / std::filesystem::path(name), error);
            if (error) {
                spdlog::warn("[Ketchup] {} Could not create the mod folder mods\\{}: {}.", target.tag, name,
                    error.message());
            }
        }
    }

    // An absent folder means no mods; anything else in its place is a mistake worth reporting.
    inline bool HasDirectory(const std::filesystem::path & path)
    {
        if (!std::filesystem::exists(path)) {
            return false;
        }
        if (!std::filesystem::is_directory(path)) {
            throw std::invalid_argument(path.filename().string() + " mod root is not a directory");
        }
        return true;
    }

    inline void Rejected(const Target & target, const char *error)
    {
        spdlog::error("[Ketchup] {} Mods not applied: {}. The game will load unmodified.", target.tag, error);
    }

    // `build` receives the loaded packages, the cache folder and a cache-cleanup
    // reporter, and returns the title's CachedBuild. `shared` lists every game whose
    // mods live in the same folder; see Packages::ForGame.
    template<class Profile, class Build>
    std::optional<CartridgeHost::Prepared> Publish(const Target & target, const Profile & profile,
        std::string_view backend, std::span<const unsigned char> source, Build build,
        std::span<const Packages::Target> shared = {})
    {
        const auto directory = ModRoot() / profile.release;
        if (!HasDirectory(directory)) {
            return {};
        }

        const std::string hash(profile.sourceSha256);
        const Packages::Target game { std::string(backend), std::string(profile.game), hash, hash };
        auto packages = Packages::ForGame(Packages::Discover(directory, true), game, shared);
        if (std::none_of(packages.begin(), packages.end(), [](const auto & package) { return package.enabled; })) {
            return {};
        }

        const auto start = std::chrono::steady_clock::now();
        const auto inputs =
            Packages::Load(std::move(packages), game, [](const auto & path) { return Packages::ReadBytes(path); });
        auto built = build(inputs, GameRoot() / L"ketchup-cache" / target.cache, [&target](DWORD error) {
            spdlog::warn(
                "[Ketchup] {} Could not delete an incomplete mod cache file (Windows error {}).", target.tag, error);
        });
        const auto elapsed =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

        spdlog::debug("[Ketchup] {} {}: {} packages, {} bytes, cache {} in {:.1f} ms; {}, output SHA-256 {}.",
            target.tag, profile.release, inputs.packages.size(), built.image.size(), built.hit ? "hit" : "created",
            elapsed, target.ownership, Sha256Of(built.image));
        auto report =
            fmt::format("[Ketchup] {} {}: {} mods applied.", target.tag, profile.release, inputs.packages.size());
        return CartridgeHost::Prepared { std::move(built.image), std::move(report), source.size() };
    }

    template<class Profile, class Build>
    std::optional<CartridgeHost::Prepared> Publish(const Target & target, const Profile & profile,
        std::span<const unsigned char> source, Build build, std::span<const Packages::Target> shared = {})
    {
        return Publish(target, profile, profile.Backend(), source, build, shared);
    }

    inline void Reported(const Target & target, bool complete, const CartridgeHost::Prepared & prepared)
    {
        if (!complete) {
            spdlog::error("[Ketchup] {} Mods were prepared, but the game did not load them.", target.tag);
        } else {
            spdlog::info("{}", prepared.report);
        }
    }

    // Constructors that copy the image they are handed; see CartridgeHost::Construct.
    template<class Prepare, class Create>
    void *Construct(
        const Target & target, const unsigned char *source, uint32_t size, size_t limit, Prepare prepare, Create create)
    {
        return CartridgeHost::Construct(
            source, size,
            [&]() -> std::optional<CartridgeHost::Prepared> {
                if (!HasDirectory(ModRoot())) {
                    return {};
                }
                if (!source || !size || size > limit) {
                    throw std::invalid_argument("Invalid native cartridge source/length");
                }
                return prepare(std::span<const unsigned char>(source, size));
            },
            create, [&](const char *error) { Rejected(target, error); },
            [&](void *machine, const CartridgeHost::Prepared & prepared) {
                Reported(target, machine != nullptr, prepared);
            });
    }

    inline const unsigned char *Peek(uintptr_t entry, CartridgeMemory::Reader *reader, size_t size)
    {
        const unsigned char *bytes = nullptr;
#ifdef _WIN64
        using Function = int64_t(__fastcall *)(CartridgeMemory::Reader *, uint64_t, const unsigned char **);
        const bool read = reinterpret_cast<Function>(entry)(reader, size, &bytes) != 0;
#else
        const bool read = CartridgeHost::PeekCallerClean(entry, reader, static_cast<uint32_t>(size), &bytes) != 0;
#endif
        return read ? bytes : nullptr;
    }

    // Loaders that pull the cartridge through the archive's reader. `sized`
    // returns the cartridge length, given a way to peek at the reader.
    template<class Sized, class Prepare, class Load>
    auto LoadReader(const Target & target, void *archive, uintptr_t peek, size_t originalSize, size_t limit,
        Sized sized, Prepare prepare, Load load)
    {
        return CartridgeHost::LoadArchive(
            originalSize,
            [&](std::optional<CartridgeHost::Prepared> & prepared, std::optional<CartridgeMemory::Binding> & binding) {
                if (!HasDirectory(ModRoot())) {
                    return;
                }
                if (!archive) {
                    throw std::invalid_argument("Null cartridge archive");
                }
                auto & reader = CartridgeMemory::ArchiveReader(archive);
                if (!reader || reader->position) {
                    throw std::invalid_argument("Cartridge reader is not at offset zero");
                }

                const size_t sourceSize = sized([&](size_t bytes) { return Peek(peek, reader, bytes); });
                const auto *bytes = sourceSize && sourceSize <= limit ? Peek(peek, reader, sourceSize) : nullptr;
                if (!bytes) {
                    throw std::runtime_error("Could not read the complete native cartridge");
                }

                prepared = prepare(std::span<const unsigned char>(bytes, sourceSize));
                if (prepared) {
                    binding.emplace(reader, prepared->image, prepared->sourceSize);
                }
            },
            load, [&](const char *error) { Rejected(target, error); },
            [&](bool complete, const CartridgeHost::Prepared & prepared) { Reported(target, complete, prepared); });
    }

    // The native loader is told the cartridge length.
    template<class Prepare, class Load>
    auto LoadArchive(
        const Target & target, void *archive, uintptr_t peek, size_t size, size_t limit, Prepare prepare, Load load)
    {
        return LoadReader(target, archive, peek, size, limit, [&](auto &&) { return size; }, prepare, load);
    }

    // An iNES image gives its own length in its header.
    template<class Prepare, class Load>
    auto LoadINes(const Target & target, void *archive, uintptr_t peek, size_t limit, Prepare prepare, Load load)
    {
        return LoadReader(
            target, archive, peek, 0, limit,
            [](auto && peekBytes) {
                const auto *header = peekBytes(CartridgeMemory::INesHeaderSize);
                if (!header) {
                    throw std::runtime_error("Could not read the native NES header");
                }
                return CartridgeMemory::INesSize(header);
            },
            prepare, load);
    }

    template<class Function>
    void Hook(
        M2Hook & hooks, const NativeBindings::Image & bindings, uint32_t key, Function function, const char *label)
    {
        if (!hooks.Hook(reinterpret_cast<void *>(bindings.Address(key)), function, label)) {
            throw std::runtime_error(std::string("Could not hook ") + label);
        }
    }

    // `install` resolves the backend's bindings and hooks them. A backend is all
    // or nothing: any failure removes whatever it had already hooked.
    template<class Installer>
    bool Install(const Target & target, M2Hook & hooks, const NativeBindings::Profile & profile, Installer install)
    {
        std::string reason;
        const bool installed = CartridgeHost::TryPrepare(
            [&] {
                const auto bindings =
                    NativeBindings::Observe(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), profile);
                install(*bindings);
                return true;
            },
            [&](const char *error) { reason = error; });

        if (!installed) {
            hooks.ClearHooks();
            spdlog::error("[Ketchup] {} Mod support unavailable: {}. Games will load unmodified.", target.tag, reason);
        }
        return installed;
    }
} // namespace Ketchup::Backend

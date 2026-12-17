#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_rom.h"
#include "ketchup_gb_memory.h"
#include "ketchup_gb_traps.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_gb.h"

namespace
{
    namespace Cartridges = Ketchup::Cartridges;
    namespace Packages = Ketchup::Packages;
    namespace Host = Ketchup::CartridgeHost;
    namespace Backend = Ketchup::Backend;
    namespace Traps = Ketchup::GB::Traps;
    namespace Memory = Ketchup::GB::Memory;

    constexpr Backend::Target Target { "[GB]", L"gb" };

    // Offline binding identifiers; see ketchup_native_bindings_gb.h.
    constexpr uint32_t CreateKey = 0x46510;
    constexpr uint32_t PublishKey = 0x46951;
    constexpr uint32_t DestroyKey = 0x44450;
    constexpr uint32_t DescriptorSlotKey = 0x14E46B0;
    constexpr uint32_t DescriptorsKey = 0x4B9060;
    constexpr uint32_t RomOwnerKey = 0x14D9EF0;
    constexpr uint32_t AllocateKey = 0x1ABBF8;
    constexpr uint32_t ReleaseKey = 0x1ABBE4;

    // The machine under construction (RDI at the publication boundary) keeps its declared ROM size here.
    constexpr size_t DeclaredSizeOffset = 456;

    struct NativeLocations
    {
        uintptr_t descriptorSlot, descriptors, romOwner, allocate, release;
    };

    NativeLocations Native {};

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_gb", GetModuleHandleW(nullptr));
        return hooks;
    }

    struct PublishedTraps
    {
        void *machine = nullptr;
        Traps::Binding binding;

        PublishedTraps(const Traps::Descriptor *& slot, std::span<const Traps::Entry> source,
            std::span<const Packages::NativeTrapBank> banks, std::span<const unsigned char> baseline,
            std::span<const unsigned char> image)
            : binding(slot, source, banks, baseline, image)
        {}
    };

    std::unique_ptr<PublishedTraps> Published;

    struct Creation;
    thread_local Creation *Creating = nullptr;

    struct Creation
    {
        uintptr_t originalAddress;
        Cartridges::Identity identity;
        Creation *previous;
        bool visited = false;
        std::unique_ptr<PublishedTraps> traps;

        Creation(unsigned char *rom, Cartridges::Identity identity)
            : originalAddress(reinterpret_cast<uintptr_t>(rom)), identity(std::move(identity)), previous(Creating)
        {
            Creating = this;
        }

        ~Creation() { Creating = previous; }
    };

    void Rejected(const char *error)
    {
        Backend::Rejected(Target, error);
    }

    std::span<const Traps::Entry> NativeTraps(uintptr_t base, const Traps::Descriptor & descriptor)
    {
        const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
        const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS64 *>(base + dos->e_lfanew);
        const auto end = base + nt->OptionalHeader.SizeOfImage;
        if (descriptor.conditionals < base || descriptor.conditionals >= end) {
            throw std::invalid_argument("Native GB trap table is outside the inspected module");
        }

        const auto *entries = reinterpret_cast<const Traps::Entry *>(descriptor.conditionals);
        const auto maximum =
            (std::min)(size_t { 4097 }, static_cast<size_t>((end - descriptor.conditionals) / sizeof(*entries)));
        for (size_t count = 0; count < maximum; ++count) {
            if (!entries[count].callback) {
                return { entries, count };
            }
            if (entries[count].callback < base || entries[count].callback >= end) {
                throw std::invalid_argument("Native GB trap callback is outside the inspected module");
            }
        }
        throw std::invalid_argument("Unterminated native GB trap table");
    }

    // Returns the publication report, or nothing when there is nothing to publish.
    std::optional<std::string> PublishCartridge(safetyhook::Context & context, Creation & creation)
    {
        const auto & identity = creation.identity;
        if (context.rbx != creation.originalAddress || context.r15 != identity.size) {
            throw std::runtime_error("Cartridge publication registers do not match the active creation");
        }

        const std::span<unsigned char> baseline(
            reinterpret_cast<unsigned char *>(creation.originalAddress), identity.size);
        identity.Check(baseline);
        const auto baselineHash = Ketchup::Sha256Of(baseline);
        spdlog::debug("[Ketchup] [GB] {} cartridge: {} bytes, source SHA-256 {}, baseline SHA-256 {}.",
            identity.release, identity.size, identity.sourceSha256, baselineHash);

        const auto root = Backend::ModRoot() / identity.release;
        if (!Backend::HasDirectory(root)) {
            return {};
        }

        auto packages = Packages::Discover(root, true);
        if (std::none_of(packages.begin(), packages.end(), [](const auto & package) { return package.enabled; })) {
            return {};
        }

        const auto start = std::chrono::steady_clock::now();
        const Packages::Target target { "gb-rom", identity.game, identity.sourceSha256, baselineHash };
        const auto inputs =
            Packages::Load(std::move(packages), target, [](const auto & path) { return Packages::ReadBytes(path); });
        const auto build = Cartridges::BuildOrLoad(
            inputs, baseline, identity, Backend::GameRoot() / L"ketchup-cache" / Target.cache, [](DWORD error) {
                spdlog::warn("[Ketchup] [GB] Could not delete an incomplete mod cache file (Windows error {}).", error);
            });
        const auto digest = Ketchup::Sha256Of(build.image);

        std::unique_ptr<PublishedTraps> traps;
        if (build.image.size() > baseline.size() && !inputs.packages[0].nativeTrapBanks->empty()) {
            if (Published) {
                throw std::logic_error("A preceding native GB machine still owns relocated trap metadata");
            }

            auto & slot = *reinterpret_cast<const Traps::Descriptor **>(Native.descriptorSlot);
            const auto *expected = reinterpret_cast<const Traps::Descriptor *>(
                Native.descriptors + (identity.game == "ghost-babel-gb-jp" ? 0 : sizeof(Traps::Descriptor)));
            if (slot != expected) {
                throw std::invalid_argument("Native GB release descriptor does not match creation");
            }

            const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
            traps = std::make_unique<PublishedTraps>(
                slot, NativeTraps(base, *slot), *inputs.packages[0].nativeTrapBanks, baseline, build.image);
        }

        const auto elapsed =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        spdlog::debug("[Ketchup] [GB] Prepared {} packages, {} bytes, cache {} in {:.1f} ms; "
                      "published before initial bank copies, {} relocated native traps, output SHA-256 {}.",
            inputs.packages.size(), build.image.size(), build.hit ? "hit" : "created", elapsed,
            traps ? traps->binding.RelocatedCount() : 0, digest);
        auto report = fmt::format("[Ketchup] [GB] {}: {} mods applied.", identity.release, inputs.packages.size());

        auto & owner = *reinterpret_cast<unsigned char **>(Native.romOwner);
        auto & declaredSize = *reinterpret_cast<uint32_t *>(context.rdi + DeclaredSizeOffset);
        using Allocate = void *(__cdecl *)(size_t);
        using Release = void(__cdecl *)(void *);
        // Transfer through the game's own heap and owner before any bank retains a ROM pointer.
        Memory::Publish(build.image, baseline, { owner, context.rbx, context.r15, declaredSize },
            reinterpret_cast<Allocate>(Native.allocate), reinterpret_cast<Release>(Native.release));
        if (traps) {
            traps->binding.Publish();
        }
        creation.traps = std::move(traps);

        return report;
    }

    void Publish(safetyhook::Context & context)
    {
        if (!Creating) {
            return;
        }
        Creating->visited = true;

        const auto report = Host::TryPrepare([&] { return PublishCartridge(context, *Creating); }, Rejected);
        if (report) {
            spdlog::info("{}", *report);
        }
    }

    void *__fastcall Create(unsigned char *rom, uint32_t size, uint32_t flags, uint32_t sampleRate)
    {
        auto identity = Host::TryPrepare(
            [&]() -> std::optional<Cartridges::Identity> {
                if (!rom) {
                    throw std::invalid_argument("Null original cartridge");
                }
                return Cartridges::Identify({ rom, size });
            },
            Rejected);
        if (!identity) {
            return Hooks().Invoke<void *>(Create, rom, size, flags, sampleRate);
        }

        Creation creation(rom, std::move(*identity));
        auto *machine = Hooks().Invoke<void *>(Create, rom, size, flags, sampleRate);
        if (!creation.visited) {
            spdlog::error("[Ketchup] [GB] Mods not applied: the game did not load the cartridge as expected.");
        }
        if (creation.traps) {
            if (machine) {
                creation.traps->machine = machine;
                Published = std::move(creation.traps);
            } else {
                spdlog::error("[Ketchup] [GB] The game could not start the modded cartridge.");
            }
        }
        return machine;
    }

    uintptr_t __fastcall Destroy(void *machine)
    {
        // Held until the native destructor returns, then the relocated trap table is unbound.
        std::unique_ptr<PublishedTraps> traps;
        if (Published && Published->machine == machine) {
            traps = std::move(Published);
        }
        return Hooks().Invoke<uintptr_t>(Destroy, machine);
    }
} // namespace

void KetchupGB::CreateFolders()
{
    Backend::CreateModFolders(Target, Cartridges::Releases, [](std::string_view folder) { return folder; });
}

void KetchupGB::Load()
{
    const bool installed =
        Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::GB::profile, [](const auto & bindings) {
            Native = { bindings.Address(DescriptorSlotKey, sizeof(void *)),
                bindings.Address(DescriptorsKey, sizeof(Traps::Descriptor) * 2),
                bindings.Address(RomOwnerKey, sizeof(void *)), bindings.Address(AllocateKey),
                bindings.Address(ReleaseKey) };

            // Arm entry last; publication without a scoped creation is inert.
            if (!Hooks().MidHook(reinterpret_cast<void *>(bindings.Address(PublishKey)), Publish,
                    "[Ketchup] [GB] Cartridge publication boundary")) {
                throw std::runtime_error("Could not hook [Ketchup] [GB] Cartridge publication boundary");
            }
            Backend::Hook(Hooks(), bindings, DestroyKey, Destroy, "[Ketchup] [GB] Cartridge destruction");
            Backend::Hook(Hooks(), bindings, CreateKey, Create, "[Ketchup] [GB] Cartridge creation");
        });

    if (installed) {
        spdlog::info("[Ketchup] [GB] Mod support ready.");
    }
}

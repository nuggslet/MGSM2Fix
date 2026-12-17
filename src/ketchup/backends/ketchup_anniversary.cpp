#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_anniversary_rom.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_anniversary.h"

namespace
{
    namespace Anniversary = Ketchup::Anniversary;
    namespace Backend = Ketchup::Backend;
    using Console = Anniversary::Console;

    constexpr Backend::Target Target { "[Anniversary]", L"anniversary" };

    // Offline binding identifiers; see ketchup_native_bindings_anniversary.h.
    constexpr uint32_t LoadNESKey = 0x82FC0;
    constexpr uint32_t CreateGBKey = 0x89160;
    constexpr uint32_t CreateSNESKey = 0xD1CB0;
    constexpr uint32_t LoadMDKey = 0x7A5B0;
    constexpr uint32_t ReaderPeekKey = 0x74C50;

    uintptr_t ReaderPeek = 0;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_anniversary", GetModuleHandleW(nullptr));
        return hooks;
    }

    std::optional<Ketchup::CartridgeHost::Prepared> Prepare(Console console, std::span<const unsigned char> image)
    {
        const auto identity = Anniversary::Identify(image, console);
        const auto & profile = identity.profile;
        spdlog::debug("[Ketchup] [Anniversary] {}: {} bytes, source/baseline SHA-256 {}.", profile.release,
            image.size(), profile.sourceSha256);

        return Backend::Publish(
            Target, profile, image, [&](const auto & inputs, const auto & cache, auto cleanupError) {
                return Anniversary::BuildOrLoad(inputs, image, identity, cache, cleanupError);
            });
    }

    int __cdecl LoadNES(void *machine, void *archive)
    {
        return Backend::LoadINes(
            Target, archive, ReaderPeek, Anniversary::ImageLimit,
            [](std::span<const unsigned char> image) { return Prepare(Console::NES, image); },
            [&](size_t) { return Hooks().Invoke<int>(LoadNES, machine, archive); });
    }

    int __cdecl LoadMD(void *machine, void *archive, uint32_t size)
    {
        return Backend::LoadArchive(
            Target, archive, ReaderPeek, size, Anniversary::ImageLimit,
            [](std::span<const unsigned char> image) { return Prepare(Console::MD, image); },
            [&](size_t length) {
                return Hooks().Invoke<int>(LoadMD, machine, archive, static_cast<uint32_t>(length));
            });
    }

    template<class Create>
    void *CreateROM(Console console, const unsigned char *source, uint32_t size, Create create)
    {
        return Backend::Construct(
            Target, source, size, Anniversary::ImageLimit,
            [&](std::span<const unsigned char> image) { return Prepare(console, image); }, create);
    }

    void *__cdecl CreateGB(void *context, const unsigned char *source, uint32_t size)
    {
        return CreateROM(Console::GB, source, size, [&](const unsigned char *image, uint32_t length) {
            return Hooks().Invoke<void *>(CreateGB, context, image, length);
        });
    }

    void *__cdecl CreateSNES(void *context, const unsigned char *source, uint32_t size, uint32_t flags)
    {
        return CreateROM(Console::SNES, source, size, [&](const unsigned char *image, uint32_t length) {
            return Hooks().Invoke<void *>(CreateSNES, context, image, length, flags);
        });
    }
} // namespace

void KetchupAnniversary::CreateFolders()
{
    Backend::CreateModFolders(
        Target, Ketchup::Anniversary::Profiles, [](const auto & profile) { return profile.release; });
}

void KetchupAnniversary::Load()
{
    Backend::Install(
        Target, Hooks(), Ketchup::NativeBindings::Profiles::Anniversary::profile, [](const auto & bindings) {
            ReaderPeek = bindings.Address(ReaderPeekKey);

            Backend::Hook(Hooks(), bindings, LoadNESKey, LoadNES, "[Ketchup] [Anniversary] NES cartridge");
            Backend::Hook(Hooks(), bindings, CreateGBKey, CreateGB, "[Ketchup] [Anniversary] GB cartridge");
            Backend::Hook(Hooks(), bindings, CreateSNESKey, CreateSNES, "[Ketchup] [Anniversary] SNES cartridge");
            Backend::Hook(Hooks(), bindings, LoadMDKey, LoadMD, "[Ketchup] [Anniversary] MD cartridge");
        });
}

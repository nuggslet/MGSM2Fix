#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_contra_rom.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_contra.h"

namespace
{
    namespace Contra = Ketchup::Contra;
    namespace Backend = Ketchup::Backend;
    using Console = Contra::Console;

    constexpr Backend::Target Target { "[Contra]", L"contra" };

    // Offline binding identifiers; see ketchup_native_bindings_contra.h.
    constexpr uint32_t LoadNESKey = 0x82FC0;
    constexpr uint32_t CreateGBKey = 0x89160;
    constexpr uint32_t CreateSNESKey = 0xD1CA0;
    constexpr uint32_t LoadMDKey = 0x7A5B0;
    constexpr uint32_t ReaderPeekKey = 0x74C50;

    uintptr_t ReaderPeek = 0;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_contra", GetModuleHandleW(nullptr));
        return hooks;
    }

    std::optional<Ketchup::CartridgeHost::Prepared> Prepare(
        Console console, std::span<const unsigned char> image, uint32_t flags = 0)
    {
        const auto identity = Contra::Identify(image, console);
        Contra::ValidateLayout(identity, flags);

        return Backend::Publish(
            Target, identity.profile, image, [&](const auto & inputs, const auto & cache, auto cleanupError) {
                return Contra::BuildOrLoad(inputs, image, identity, cache, cleanupError);
            });
    }

    int __cdecl LoadNES(void *machine, void *archive)
    {
        return Backend::LoadINes(
            Target, archive, ReaderPeek, Contra::ImageLimit,
            [](std::span<const unsigned char> image) { return Prepare(Console::NES, image); },
            [&](size_t) { return Hooks().Invoke<int>(LoadNES, machine, archive); });
    }

    int __cdecl LoadMD(void *machine, void *archive, uint32_t size)
    {
        return Backend::LoadArchive(
            Target, archive, ReaderPeek, size, Contra::ImageLimit,
            [](std::span<const unsigned char> image) { return Prepare(Console::MD, image); },
            [&](size_t length) {
                return Hooks().Invoke<int>(LoadMD, machine, archive, static_cast<uint32_t>(length));
            });
    }

    template<class Create>
    void *CreateROM(Console console, const unsigned char *source, uint32_t size, Create create, uint32_t flags = 0)
    {
        return Backend::Construct(
            Target, source, size, Contra::ImageLimit,
            [&](std::span<const unsigned char> image) { return Prepare(console, image, flags); }, create);
    }

    void *__cdecl CreateGB(void *context, const unsigned char *source, uint32_t size)
    {
        return CreateROM(Console::GB, source, size, [&](const unsigned char *image, uint32_t length) {
            return Hooks().Invoke<void *>(CreateGB, context, image, length);
        });
    }

    void *__cdecl CreateSNES(void *context, const unsigned char *source, uint32_t size, uint32_t flags)
    {
        return CreateROM(
            Console::SNES, source, size,
            [&](const unsigned char *image, uint32_t length) {
                return Hooks().Invoke<void *>(CreateSNES, context, image, length, flags);
            },
            flags);
    }
} // namespace

void KetchupContra::CreateFolders()
{
    Backend::CreateModFolders(Target, Contra::Profiles, [](const auto & profile) { return profile.release; });
}

void KetchupContra::Load()
{
    Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::Contra::profile, [](const auto & bindings) {
        ReaderPeek = bindings.Address(ReaderPeekKey);

        Backend::Hook(Hooks(), bindings, LoadNESKey, LoadNES, "[Ketchup] [Contra] NES cartridge");
        Backend::Hook(Hooks(), bindings, CreateGBKey, CreateGB, "[Ketchup] [Contra] GB cartridge");
        Backend::Hook(Hooks(), bindings, CreateSNESKey, CreateSNES, "[Ketchup] [Contra] SNES cartridge");
        Backend::Hook(Hooks(), bindings, LoadMDKey, LoadMD, "[Ketchup] [Contra] MD cartridge");
    });
}

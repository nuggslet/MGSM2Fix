#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_advance_rom.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_advance.h"

namespace
{
    namespace Advance = Ketchup::Advance;
    namespace Backend = Ketchup::Backend;
    using Console = Advance::Console;

    constexpr Backend::Target Target { "[Advance]", L"advance" };

    // Offline binding identifiers; see ketchup_native_bindings_advance.h.
    constexpr uint32_t CreateGBAKey = 0x39DC0;
    constexpr uint32_t CreateSNESKey = 0xB8EE0;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_advance", GetModuleHandleW(nullptr));
        return hooks;
    }

    template<class Create>
    void *CreateROM(Console console, const unsigned char *source, uint32_t size, Create create)
    {
        return Backend::Construct(
            Target, source, size, Advance::ImageLimit,
            [&](std::span<const unsigned char> image) {
                const auto identity = Advance::Identify(image, console);
                const auto & profile = identity.profile;
                spdlog::debug("[Ketchup] [Advance] {}: {} bytes, source/baseline SHA-256 {}.", profile.release,
                    image.size(), profile.sourceSha256);

                return Backend::Publish(
                    Target, profile, image, [&](const auto & inputs, const auto & cache, auto cleanupError) {
                        return Advance::BuildOrLoad(inputs, image, identity, cache, cleanupError);
                    });
            },
            create);
    }

    void *__cdecl CreateGBA(void *context, const unsigned char *source, uint32_t size, uint32_t flags)
    {
        return CreateROM(Console::GBA, source, size, [&](const unsigned char *image, uint32_t length) {
            return Hooks().Invoke<void *>(CreateGBA, context, image, length, flags);
        });
    }

    void *__cdecl CreateSNES(void *context, const unsigned char *source, uint32_t size, uint32_t flags)
    {
        return CreateROM(Console::SNES, source, size, [&](const unsigned char *image, uint32_t length) {
            return Hooks().Invoke<void *>(CreateSNES, context, image, length, flags);
        });
    }
} // namespace

void KetchupAdvance::CreateFolders()
{
    Backend::CreateModFolders(Target, Advance::Profiles, [](const auto & profile) { return profile.release; });
}

void KetchupAdvance::Load()
{
    Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::Advance::profile, [](const auto & bindings) {
        Backend::Hook(Hooks(), bindings, CreateGBAKey, CreateGBA, "[Ketchup] [Advance] GBA cartridge");
        Backend::Hook(Hooks(), bindings, CreateSNESKey, CreateSNES, "[Ketchup] [Advance] SNES cartridge");
    });
}

#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_gradius_rom.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_gradius.h"

namespace
{
    namespace Gradius = Ketchup::Gradius;
    namespace Backend = Ketchup::Backend;

    constexpr Backend::Target Target { "[Gradius]", L"gradius",
        "native ROM/mapper/VS ownership retained" };

    // Offline binding identifiers; see ketchup_native_bindings_gradius.h.
    constexpr uint32_t LoadNESKey = 0x528D90;
    constexpr uint32_t ReaderPeekKey = 0xF5BD0;

    uintptr_t ReaderPeek = 0;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_gradius", GetModuleHandleW(nullptr));
        return hooks;
    }

    int64_t __fastcall LoadNES(void *machine, void *archive)
    {
        return Backend::LoadINes(
            Target, archive, ReaderPeek, Gradius::ImageLimit,
            [](std::span<const unsigned char> image) {
                const auto identity = Gradius::Identify(image, Gradius::Console::NES);

                return Backend::Publish(
                    Target, identity.profile, image, [&](const auto & inputs, const auto & cache, auto cleanupError) {
                        return Gradius::BuildOrLoad(inputs, image, identity, cache, cleanupError);
                    });
            },
            [&](size_t) { return Hooks().Invoke<int64_t>(LoadNES, machine, archive); });
    }
} // namespace

void KetchupGradius::CreateFolders()
{
    Backend::CreateModFolders(Target, Gradius::Profiles, [](const auto & profile) { return profile.release; });
}

void KetchupGradius::Load()
{
    Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::Gradius::profile, [](const auto & bindings) {
        ReaderPeek = bindings.Address(ReaderPeekKey);
        Backend::Hook(Hooks(), bindings, LoadNESKey, LoadNES, "[Ketchup] [Gradius] VS Gradius NES cartridge");
    });
}

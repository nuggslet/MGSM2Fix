#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_namco1_rom.h"
#include "ketchup_namco2_rom.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_namco1.h"
#include "ketchup_native_bindings_namco2.h"

namespace
{
    namespace Namco = Ketchup::CollectionCartridges;
    namespace Backend = Ketchup::Backend;

    struct Collection
    {
        Backend::Target target;
        std::string_view compilerVersion, magic;
        const Ketchup::NativeBindings::Profile & nativeProfile;
        std::span<const Namco::Profile> profiles;
        size_t imageLimit;
        const char *label;
    };

    constexpr Collection Vol1 { { "[Namco Vol.1]", L"namco1", "native ROM/mapper ownership retained" },
        Ketchup::Namco1::CompilerVersion, "KTNM1001", Ketchup::NativeBindings::Profiles::Namco1::profile,
        Ketchup::Namco1::Profiles, Ketchup::Namco1::ImageLimit, "[Ketchup] [Namco Vol.1] NES cartridge" };

    constexpr Collection Vol2 { { "[Namco Vol.2]", L"namco2", "native ROM/mapper ownership retained" },
        Ketchup::Namco2::CompilerVersion, "KTNM2001", Ketchup::NativeBindings::Profiles::Namco2::profile,
        Ketchup::Namco2::Profiles, Ketchup::Namco2::ImageLimit, "[Ketchup] [Namco Vol.2] NES cartridge" };

    // Offline binding identifiers, common to both volumes; see ketchup_native_bindings_namco1.h
    // and ketchup_native_bindings_namco2.h.
    constexpr uint32_t LoadNESKey = 0x72A70;
    constexpr uint32_t ReaderPeekKey = 0x6F1C0;

    // The volume whose Load() installed the hook; set before the hook can run.
    const Collection *Current = nullptr;
    uintptr_t ReaderPeek = 0;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_namco", GetModuleHandleW(nullptr));
        return hooks;
    }

    int __cdecl LoadNES(void *machine, void *archive)
    {
        const auto & collection = *Current;

        return Backend::LoadINes(
            collection.target, archive, ReaderPeek, collection.imageLimit,
            [&](std::span<const unsigned char> image) {
                const auto identity = Namco::Identify(image, Namco::Console::NES, collection.profiles);

                return Backend::Publish(collection.target, identity.profile, image,
                    [&](const auto & inputs, const auto & cache, auto cleanupError) {
                        return Namco::BuildOrLoad(
                            inputs, image, identity, cache, collection.compilerVersion, collection.magic, cleanupError);
                    });
            },
            [&](size_t) { return Hooks().Invoke<int>(LoadNES, machine, archive); });
    }

    void Install(const Collection & collection)
    {
        Current = &collection;

        Backend::Install(collection.target, Hooks(), collection.nativeProfile, [&](const auto & bindings) {
            ReaderPeek = bindings.Address(ReaderPeekKey);
            Backend::Hook(Hooks(), bindings, LoadNESKey, LoadNES, collection.label);
        });
    }

    void CreateCollectionFolders(const Collection & collection)
    {
        Backend::CreateModFolders(
            collection.target, collection.profiles, [](const auto & profile) { return profile.release; });
    }
} // namespace

void KetchupNamco1::CreateFolders()
{
    CreateCollectionFolders(Vol1);
}

void KetchupNamco1::Load()
{
    Install(Vol1);
}

void KetchupNamco2::CreateFolders()
{
    CreateCollectionFolders(Vol2);
}

void KetchupNamco2::Load()
{
    Install(Vol2);
}

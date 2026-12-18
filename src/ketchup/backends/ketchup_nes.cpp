#include "ketchup_backends.h"

#include "m2fix.h"
#include "ketchup_nes_rom.h"
#include "ketchup_backend.h"
#include "ketchup_native_bindings_bc1.h"

namespace
{
    namespace NES = Ketchup::NES;
    namespace Backend = Ketchup::Backend;

    constexpr Backend::Target Target { "[NES]", L"nes", "native PRG/CHR ownership retained" };

    // Package manifests name this backend themselves; the BC1 profiles carry no backend of their own.
    constexpr std::string_view PackageBackend = "nes-rom";

    // This loader never capped the reader peek; the pinned source identity bounds the image afterwards.
    constexpr size_t PeekLimit = std::numeric_limits<size_t>::max();

    // Offline binding identifiers; see ketchup_native_bindings_bc1.h.
    constexpr uint32_t LoadINesKey = 0x7B4C0;
    constexpr uint32_t ReaderPeekKey = 0x77E20;
    constexpr uint32_t Mmc3Key = 0x7D890;

    // Native MMC3 handler events that reset the mapper, and where its eight bank registers start.
    constexpr int Mmc3Reset = 3;
    constexpr int Mmc3PowerOn = 5;
    constexpr size_t Mmc3BankRegisters = 0x20;

    uintptr_t ReaderPeek = 0;

    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("ketchup_nes", GetModuleHandleW(nullptr));
        return hooks;
    }

    int64_t __fastcall LoadINes(void *machine, void *archive)
    {
        // The native loader copies both ROM regions before retaining any mapper bank pointers.
        return Backend::LoadReader(
            Target, archive, ReaderPeek, 0, PeekLimit,
            [](auto && peekBytes) {
                const auto *header = peekBytes(NES::HeaderSize);
                if (!header) {
                    throw std::runtime_error("Could not read the native NES source header");
                }

                // Reject an unsupported header here, before the reader is asked to buffer a length taken from it.
                const auto layout = NES::ParseLayout({ header, NES::HeaderSize });
                return NES::HeaderSize + layout.prg + layout.chr;
            },
            [](std::span<const unsigned char> image) {
                const auto identity = NES::Identify(image);
                const auto & profile = identity.profile;
                spdlog::debug("[Ketchup] [NES] {}: {} bytes, source/baseline SHA-256 {}.", profile.release,
                    image.size(), profile.sourceSha256);

                return Backend::Publish(Target, profile, PackageBackend, image,
                    [&](const auto & inputs, const auto & cache, auto cleanupError) {
                        return NES::BuildOrLoad(inputs, image, identity, cache, cleanupError);
                    });
            },
            [&](size_t) { return Hooks().Invoke<int64_t>(LoadINes, machine, archive); });
    }

    // No Bonus Content game uses MMC3, so only mods reach this. The native reset sets the PRG banks but leaves the
    // CHR banks zeroed, which folds CHR-RAM onto one page for mods that never set them. Start them where other
    // emulators do (0, 2, 4, 5, 6, 7), so 8 KB of CHR-RAM maps straight through.
    int __fastcall Mmc3(unsigned char *mapper, int event, void *args)
    {
        if (event == Mmc3Reset || event == Mmc3PowerOn) {
            constexpr std::array<unsigned char, 6> chrBanks { 0, 2, 4, 5, 6, 7 };
            std::ranges::copy(chrBanks, mapper + Mmc3BankRegisters);
        }
        return Hooks().Invoke<int>(Mmc3, mapper, event, args);
    }
} // namespace

void KetchupNES::CreateFolders()
{
    Backend::CreateModFolders(Target, NES::Profiles, [](const auto & profile) { return profile.release; });
}

void KetchupNES::Load()
{
    const bool installed =
        Backend::Install(Target, Hooks(), Ketchup::NativeBindings::Profiles::BC1::profile, [](const auto & bindings) {
            ReaderPeek = bindings.Address(ReaderPeekKey);
            Backend::Hook(Hooks(), bindings, LoadINesKey, LoadINes, "[Ketchup] [NES] BC1 NES cartridge");
            Backend::Hook(Hooks(), bindings, Mmc3Key, Mmc3, "[Ketchup] [NES] BC1 MMC3 mapper");
        });

    if (installed) {
        spdlog::info("[Ketchup] [NES] Mod support ready.");
    }
}

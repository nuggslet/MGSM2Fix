#include "mgs1_text.h"
#include "ketchup_mgs1_text.h"
#include "m2config.h"
#include "m2hook.h"
#include "m2/psx.h"
#ifdef _WIN64
#include "ketchup_native_bindings_mgs1_text.h"
#endif
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <set>

namespace
{
    namespace Text = Ketchup::MGS1Text;

    struct Release
    {
        std::string_view version;
        // Guest low-resolution glyph calls (s0 = character code), then the HD half-width draw and measure returns.
        unsigned glyphCalls[2], draw, measure;
    };
    constexpr Release Releases[] {
        { "INTEGRAL", { 0x4659c, 0x4679c }, 0x456f8, 0x45768 },
        { "VR-DISK", { 0x46664, 0x46864 }, 0x457c0, 0x45830 },
    };

    struct Active
    {
        Text::Text text;
        const Release *release;
    };

    // Emulator hooks read the active text without locking, so every activation is kept until exit.
    std::mutex Mutex;
    std::vector<std::unique_ptr<const Active>> Activations;
    std::atomic<const Active *> Current = nullptr;
    // 1 English, 0 Japanese, -1 when no mod chooses Integral's text language.
    std::atomic<int> Track = -1;
    size_t KanjiGlyphs = 0;
    int GameDepth = 0;

#ifdef _WIN64
    namespace Profile = Ketchup::NativeBindings::Profiles::MGS1Text;
    constexpr uint32_t GlyphReaderKey = 0x107D60, DecoderKey = 0x26D5F0, BankSiteKey = 0x107EBE;
    constexpr size_t BankSiteBytes = 12;
    bool Installed = false, InstallFailed = false, BankApplied = false;
    unsigned char *BankSite = nullptr;
    std::array<unsigned char, BankSiteBytes> BankOriginal {};

    const unsigned char *GlyphReader(void *object, int type, unsigned code)
    {
        if (const auto *active = Current.load(); active && type == 1) {
            if (const auto index = active->text.GlyphIndex(code)) {
                const auto & glyph = active->text.glyphs[*index];
                return *static_cast<unsigned char *>(object) ? glyph.hd.data() : glyph.dot.data();
            }
        }
        return M2Hook::GetInstance().Invoke<const unsigned char *>(GlyphReader, object, type, code);
    }

    unsigned DecodeDynamicCode(M2_EmuR3000 *cpu, unsigned code, unsigned address)
    {
        const auto *active = Current.load();
        if (!active || !active->text.codes.contains(code)) {
            return M2Hook::GetInstance().Invoke<unsigned>(DecodeDynamicCode, cpu, code, address);
        }
        const auto first = active->text.Expand(code, cpu->Read8(cpu, 0x200008), address,
            [cpu](uint32_t at) { return cpu->Read8(cpu, at); },
            [cpu](uint32_t at, uint8_t value) { cpu->Write8(cpu, at, value); });
        if (first) {
            return *first;
        }
        static std::set<unsigned> reported;
        if (reported.insert(code).second) {
            spdlog::error("[Ketchup] [Text] Button label 0x{:04x} has no room in its text; check the mod's slot_bytes "
                          "and that the text is padded with 80 00. Leaving it unchanged.",
                code);
        }
        return code;
    }

    using CpuRead8 = unsigned char (*)(M2_EmuR3000 *, unsigned int);
    using BusRead8 = unsigned char(_cdecl *)(M2_EmuPSX *, unsigned int);
    // Touched only on the emulator thread.
    std::vector<std::pair<M2_EmuR3000 *, CpuRead8>> CpuReaders;
    std::vector<std::pair<M2_EmuPSX *, BusRead8>> BusReaders;

    template <class Key, class Read>
    Read Original(const std::vector<std::pair<Key *, Read>> & readers, Key *key)
    {
        for (const auto & [owner, read] : readers) {
            if (owner == key) {
                return read;
            }
        }
        return nullptr;
    }

    template <class Key, class Read>
    void Remember(std::vector<std::pair<Key *, Read>> & readers, Key *key, Read read)
    {
        for (auto & [owner, original] : readers) {
            if (owner == key) {
                original = read;
                return;
            }
        }
        readers.emplace_back(key, read);
    }

    unsigned char ReadLowGlyph(M2_EmuR3000 *cpu, unsigned int address)
    {
        uint8_t value = 0;
        if (const auto *active = Current.load(); active && active->text.ReadLow(address - Text::LowGlyphBase, value)) {
            return value;
        }
        const auto read = Original(CpuReaders, cpu);
        return read ? read(cpu, address) : 0;
    }

    unsigned char _cdecl ReadLowGlyphBus(M2_EmuPSX *machine, unsigned int address)
    {
        uint8_t value = 0;
        if (const auto *active = Current.load(); active && active->text.ReadLow(address - Text::LowGlyphBase, value)) {
            return value;
        }
        const auto read = Original(BusReaders, machine);
        return read ? read(machine, address) : 0;
    }

    void WriteBankSite(const unsigned char *bytes)
    {
        M2Hook::GetInstance().Patch(BankSite, const_cast<unsigned char *>(bytes), BankSiteBytes);
        FlushInstructionCache(GetCurrentProcess(), BankSite, BankSiteBytes);
    }

    void RestoreBank()
    {
        if (BankApplied) {
            WriteBankSite(BankOriginal.data());
            BankApplied = false;
        }
    }

    bool Install()
    {
        if (Installed || InstallFailed) {
            return Installed;
        }
        InstallFailed = true;
        try {
            const auto bindings = Ketchup::NativeBindings::Observe(
                reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), Profile::profile);
            // Resolve everything before hooking, since hooks change the certified bytes.
            const auto reader = bindings->Address(GlyphReaderKey), decoder = bindings->Address(DecoderKey);
            auto *site = reinterpret_cast<unsigned char *>(bindings->Address(BankSiteKey, BankSiteBytes));
            // lea rcx, [table]; movzx r8d, word ptr [rcx + r8 * 2]
            static constexpr unsigned char lea[] { 0x48, 0x8D, 0x0D }, load[] { 0x46, 0x0F, 0xB7, 0x04, 0x41 };
            if (std::memcmp(site, lea, sizeof(lea)) || std::memcmp(site + 7, load, sizeof(load))) {
                throw std::runtime_error("the glyph table lookup has changed");
            }
            BankSite = site;
            std::memcpy(BankOriginal.data(), site, BankSiteBytes);
            auto & hooks = M2Hook::GetInstance();
            if (!hooks.Hook(reinterpret_cast<void *>(reader), GlyphReader, "[Ketchup] [Text] Glyph reader")
                || !hooks.Hook(reinterpret_cast<void *>(decoder), DecodeDynamicCode, "[Ketchup] [Text] Button label decoder")) {
                throw std::runtime_error("the text hooks could not be installed");
            }
            Installed = true;
            InstallFailed = false;
        } catch (const std::exception & error) {
            spdlog::error("[Ketchup] [Text] This game version does not support text mods ({}).", error.what());
        }
        return Installed;
    }
#endif
} // namespace

namespace MGS1TextMods
{
    void BeginGame(std::span<const std::filesystem::path> folders, unsigned title, const std::string & version)
    {
        std::lock_guard lock(Mutex);
        if (GameDepth++ || !M2Config::bKetchupEnabled) {
            return;
        }
        try {
            auto packages = Ketchup::Packages::DiscoverManifests(folders);
            std::erase_if(packages, [](const auto & package) { return !package.mgs1Text; });
            if (packages.empty()) {
                return;
            }
            const Release *release = nullptr;
            for (const auto & candidate : Releases) {
                if (title == 99 && candidate.version == version) {
                    release = &candidate;
                }
            }
            if (!release) {
                throw std::invalid_argument("text mods only support the Integral and VR-DISK versions");
            }
            if (packages.size() > 1) {
                throw std::invalid_argument("only one text mod can be enabled at a time, but " + packages[0].id
                    + " and " + packages[1].id + " both are");
            }
            const auto & package = packages.front();
            auto parsed = Text::Parse(*package.mgs1Text, package.directory / L"ketchup.json",
                [](const std::filesystem::path & path) {
                    return Ketchup::Packages::ReadBytes(path, Text::GlyphLimit * Text::HDGlyphBytes);
                });
            if (parsed.englishTrack) {
                Track = *parsed.englishTrack;
                spdlog::info("[Ketchup] [Text] {} selects {} text; the in-game language option can still change it.",
                    Ketchup::Packages::Describe(package), *parsed.englishTrack ? "English" : "Japanese");
            }
            if (!parsed.Draws()) {
                return;
            }
#ifdef _WIN64
            if (!Install()) {
                return;
            }
            auto active = std::make_unique<Active>(Active { std::move(parsed), release });
            const auto & text = active->text;
            Current = active.get();
            Activations.push_back(std::move(active));
            KanjiGlyphs = 0;
            spdlog::info("[Ketchup] [Text] {} loaded: {} glyph{}, {} button label{}{}{}.",
                Ketchup::Packages::Describe(package), text.glyphs.size(), text.glyphs.size() == 1 ? "" : "s",
                text.codes.size(), text.codes.size() == 1 ? "" : "s", text.hasAdvances ? ", HD widths" : "",
                text.resident ? ", resident glyph bank" : "");
#else
            throw std::invalid_argument("text mods need the 64-bit game");
#endif
        } catch (const std::exception & error) {
            spdlog::error("[Ketchup] [Text] Text mod not applied: {}. The game will use its own text.", error.what());
        }
    }

    void EndGame()
    {
        std::lock_guard lock(Mutex);
        if (!GameDepth || --GameDepth) {
            return;
        }
        Track = -1;
        if (Current.exchange(nullptr)) {
            spdlog::info("[Ketchup] [Text] Text mod switched off.");
        }
#ifdef _WIN64
        RestoreBank();
#endif
    }

    std::optional<bool> TextTrack()
    {
        const auto track = Track.load();
        return track < 0 ? std::nullopt : std::optional(track != 0);
    }

    void RegisterFont(unsigned type, size_t bytes)
    {
#ifdef _WIN64
        std::lock_guard lock(Mutex);
        const auto *active = Current.load();
        if (!active || !active->text.resident) {
            return;
        }
        constexpr unsigned Zenkaku = 1, DataSource = 4;
        if (type == Zenkaku) {
            KanjiGlyphs = bytes / Text::HDGlyphBytes;
            return;
        }
        if (type != DataSource) {
            return;
        }
        const auto & resident = *active->text.resident;
        const auto glyphs = bytes / Text::LowGlyphBytes;
        RestoreBank();
        if (!resident.Fits(glyphs) || !resident.Fits(KanjiGlyphs)) {
            spdlog::error("[Ketchup] [Text] The mod's resident glyphs {}..{} do not fit its fonts ({} and {} glyphs); "
                          "check that the mod's font files are installed. The game will use its own glyph table.",
                resident.first, resident.first + resident.count - 1, glyphs, KanjiGlyphs);
            return;
        }
        // add r8d, first; nop x5 - resident glyph n is font glyph first + n.
        std::array<unsigned char, BankSiteBytes> bank { 0x41, 0x81, 0xC0 };
        std::memcpy(bank.data() + 3, &resident.first, sizeof(resident.first));
        std::fill(bank.begin() + 7, bank.end(), 0x90);
        WriteBankSite(bank.data());
        BankApplied = true;
        spdlog::info("[Ketchup] [Text] Resident glyphs use font glyphs {}..{}.", resident.first,
            resident.first + resident.count - 1);
#endif
    }

    void PrepareGuestGlyph(M2_EmuR3000 *cpu, unsigned address)
    {
#ifdef _WIN64
        const auto *active = Current.load();
        if (!active || active->text.glyphs.empty()) {
            return;
        }
        const auto pc = address & 0x1fffff;
        if (pc != active->release->glyphCalls[0] && pc != active->release->glyphCalls[1]) {
            return;
        }
        const auto index = active->text.GlyphIndex(cpu->Reg[16]);
        if (!index) {
            return;
        }
        if (cpu->Read8 != ReadLowGlyph) {
            Remember(CpuReaders, cpu, cpu->Read8);
            cpu->Read8 = ReadLowGlyph;
        }
        // Interpreted loads that miss RAM go straight to the bus.
        auto *bus = cpu->Bus;
        if (bus->Read8 != ReadLowGlyphBus) {
            Remember(BusReaders, bus->Machine, bus->Read8);
            bus->Read8 = ReadLowGlyphBus;
        }
        // The call's delay slot stores v0 as the glyph source; alignment and colour stay the guest's.
        cpu->Reg[2] = Text::LowGlyphBase + *index * Text::LowGlyphBytes;
#endif
    }

    int HDAdvance(M2_EmuR3000 *cpu, int cycle, unsigned int address)
    {
#ifdef _WIN64
        const auto *active = Current.load();
        const auto pc = address & 0x1fffff;
        if (active && active->text.hasAdvances && !M2Config::bPatchesDisableFont
            && cpu->Bus->Machine->DipSwitch.HighP != 0) {
            const bool draw = pc == active->release->draw;
            // Only act on the instructions this callback was written for.
            const bool verified = draw
                ? cpu->Read32(cpu, address) == 0x8fbf0024 && cpu->Read32(cpu, address + 4) == 0x8fb40020
                : pc == active->release->measure && cpu->Read32(cpu, address) == 0x00021602
                    && cpu->Read32(cpu, address + 8) == 0x3042000f;
            if (verified && draw) {
                // The character is the draw call's fifth argument, still at sp + 0x38.
                const auto code = cpu->Read32(cpu, cpu->Reg[29] + 0x38) & 0xff;
                cpu->Reg[2] = active->text.AdjustCode(code, cpu->Reg[2]);
            } else if (verified) {
                // a0 is already the half-width index; v0 packs the width in bits 24..27.
                const auto packed = cpu->Reg[2];
                const auto width = active->text.AdjustIndex(cpu->Reg[4], (packed >> 24) & 15);
                cpu->Reg[2] = (packed & ~0x0f000000u) | (width << 24);
            }
        }
#endif
        return cpu->Execute(cpu, cycle, address);
    }
} // namespace MGS1TextMods

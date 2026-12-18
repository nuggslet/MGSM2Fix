#include "mgs1.h"
#include "psx.h"
#include "sqhook.h"
#include "sqbinary.h"
#include "sqinput.h"
#include "sqinputhub.h"
#include "mgs1_patch_options.h"
#include "mgs1_font.h"
#include "ketchup_image.h"
#include "mgs1_official_patches.h"
#include "mgs1_first_person.h"

namespace MGS1PAL60
{
#ifdef _WIN64
    namespace
    {
        struct Console
        {
            void *methods;
            void *architecture;
            struct Wrapper { M2_EmuPSX *machine; } *emulator;
            unsigned char reserved[0xE8 - 3 * sizeof(void *)];
            unsigned char palPacing;
        };
        static_assert(offsetof(Console, emulator) == 0x10);
        static_assert(offsetof(Console, palPacing) == 0xE8);

        thread_local Console *Initializing = nullptr;

        void WriteByte(M2_EmuPSX *machine, unsigned address, unsigned char value)
        {
            if (address == MovieFlagAddress && value) {
                try {
                    const auto ram = std::span(static_cast<unsigned char *>(machine->MemoryDRAM), 0x200000);
                    if (const auto *profile = Find(ram)) {
                        const auto pc = machine->DevR3000->PC0;
                        // HD-only credits are owned by roll.c, not the movie subtitle actor.
                        if ((pc & 0x1FFFFFFF) != profile->creditsMovie)
                            ConvertMovieClock(ram, *profile, pc);
                    }
                } catch (const std::runtime_error &error) {
                    spdlog::critical("[MGS 1] [PAL60] Cannot apply 60 Hz timing to this movie: {}. The game will now close.", error.what());
                    std::terminate();
                }
            }
            M2Hook::GetInstance().Invoke<void>(WriteByte, machine, address, value);
        }

        void Initialize(Console *console, void *rom, unsigned size)
        {
            if (Initializing) {
                spdlog::critical("[MGS 1] [PAL60] Unexpected repeated game startup. The game will now close.");
                std::terminate();
            }
            Initializing = console;
            struct Scope {
                ~Scope() { Initializing = nullptr; }
            } scope;
            M2Hook::GetInstance().Invoke<void>(Initialize, console, rom, size);

            auto *machine = console->emulator->machine;
            const auto ram = std::span(static_cast<unsigned char *>(machine->MemoryDRAM), 0x200000);
            if (const auto *profile = Find(ram)) {
                try {
                    PreflightClock(ram, *profile);
                    PreflightStream(ram, *profile);
                } catch (const std::runtime_error &error) {
                    spdlog::critical("[MGS 1] [PAL60] Game timing changed unexpectedly during startup: {}. The game will now close.", error.what());
                    std::terminate();
                }
                const auto clock = ConvertedClock(*profile);
                if (std::memcmp(ram.data() + profile->clock, clock.data(), sizeof(clock))
                    || !MatchesStream(ram, *profile, true)
                    || console->palPacing || machine->DevRTC->SourceStep != NTSCSourceStep
                    || machine->DevSPU->FrameRateDenominator != 1000) {
                    spdlog::critical("[MGS 1] [PAL60] 60 Hz timing was lost during startup. The game will now close.");
                    std::terminate();
                }
                spdlog::info("[MGS 1] [PAL60] Enabled for {}: the game runs at 60 Hz.", profile->region);
                spdlog::debug("[MGS 1] [PAL60] 735 audio samples/frame; PAL content and save-clock units retained.");
            } else {
                spdlog::info("[MGS 1] [PAL60] Skipped: this disc is not a supported PAL release.");
            }
        }
    }
#endif

    void Load()
    {
        if (!M2Config::bGamePAL60) return;
#ifdef _WIN64
        const auto initialize = M2Hook::GetInstance().Find(
            "48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 "
            "81 EC ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 "
            "89 84 24 ?? ?? ?? ?? 48 83 B9 90 00 00 00 10",
            0, "[MGS 1] [PAL60] EmuConsole::Initialize");
        if (!initialize
            || !M2Hook::GetInstance().Hook(reinterpret_cast<void *>(initialize),
                Initialize, "[MGS 1] [PAL60] EmuConsole::Initialize")
            || !M2Hook::GetInstance().Hook(
                "40 57 48 83 EC 20 8D 82 00 00 80 E0 41 8B F8 4C "
                "8B C9 3D FF 03 00 00 77 14 48 8B 41 30",
                0, WriteByte, "[MGS 1] [PAL60] Movie activation")) {
            spdlog::critical("[MGS 1] [PAL60] Cannot enable: a required game hook was not found. The game will now close.");
            std::terminate();
        }
#else
        spdlog::critical("[MGS 1] [PAL60] Requires the 64-bit Master Collection game. The game will now close.");
        std::terminate();
#endif
    }

    void OnBoot(M2_EmuR3000 *cpu)
    {
        if (!M2Config::bGamePAL60) return;
#ifdef _WIN64
        auto *machine = cpu->Bus->Machine;
        try {
            const auto ram = std::span(static_cast<unsigned char *>(machine->MemoryDRAM),
                static_cast<size_t>(machine->ImageDRAM[2]));
            const auto *profile = Find(ram);
            if (!profile) return;
            unsigned char pacing = 0;
            if (!Initializing && (machine->DevRTC->SourceStep != NTSCSourceStep
                || machine->DevSPU->FrameRateDenominator != 1000))
                throw std::runtime_error("PAL60 boot occurred outside the timing initialization hook");
            Convert(ram, *profile, Initializing ? Initializing->palPacing : pacing,
                *machine->DevRTC, *machine->DevSPU);
        } catch (const std::runtime_error &error) {
            spdlog::critical("[MGS 1] [PAL60] Cannot start this disc with 60 Hz timing: {}. The game will now close.", error.what());
            std::terminate();
        }
#endif
    }
}

bool MGS1::EPIOnCommandCPU(std::any cpu, int cmd, unsigned int **)
{
    if (cmd == 6) MGS1PAL60::OnBoot(std::any_cast<M2_EmuR3000 *>(cpu));
    return true;
}

bool MGS1::SQFilterRamPatch(const std::filesystem::path &image, uint32_t offset, size_t size)
{
    try {
        const auto *record = KetchupNative::OfficialPatch(image, true, offset, {}, size);
        return record && !MGS1Official::Enabled(M2Config::mOfficialPatches, *record);
    } catch (const std::runtime_error &error) {
        spdlog::critical("[MGS 1] Cannot apply official patch settings: {}. The game will now close.", error.what());
        std::terminate();
    } catch (const std::logic_error &error) {
        spdlog::critical("[MGS 1] Cannot apply official patch settings: {}. The game will now close.", error.what());
        std::terminate();
    }
}

bool MGS1::SQFilterTexturePatch(unsigned id)
{
    if (MGS1OfficialTextures::Enabled(M2Config::mOfficialTextures, id)) return false;

    const auto group = MGS1OfficialTextures::Classify(id);
    static std::array<bool, MGS1OfficialTextures::Keys.size()> reported {};
    const auto index = static_cast<size_t>(group);
    if (!reported[index]) {
        reported[index] = true;
        spdlog::debug("[MGS 1] Filtering official texture group {} (first ID 0x{:x}).",
            MGS1OfficialTextures::Keys[index], id);
    }
    return true;
}

bool MGS1::SQFilterCdRomPatch(const std::filesystem::path &image, uint64_t offset,
    std::span<const unsigned char> bytes, std::string_view file)
{
    try
    {
        const auto *record = KetchupNative::OfficialPatch(image, false, static_cast<uint32_t>(offset), file, bytes.size());
        if (record && !MGS1Official::Enabled(M2Config::mOfficialPatches, *record)) return true;
        if (!M2Config::bPatchesDisableFont || bytes.size() != 1 || !Ketchup::FindMGS1Disc(image)) return false;
        const auto edit = MGS1Font::BitmapWidthEdit(offset, bytes,
            [&](uint32_t sector) { return KetchupNative::ReadOriginalSector(image, sector); });
        if (!edit) return false;
        static std::set<std::pair<std::filesystem::path, uint64_t>> reported;
        if (reported.emplace(image, offset).second)
            spdlog::debug("[MGS 1] DisableFont: filtered official font.res glyph '{}' width {} -> {} "
                "at {} raw 0x{:x}; retaining packed-bitmap row width {}.",
                edit->character, edit->before, edit->after, image.string(), offset, edit->before);
        return true;
    }
    catch (const std::runtime_error &error)
    {
        spdlog::critical("[MGS 1] Cannot apply official disc patch settings at 0x{:x}: {}. The game will now close.", offset, error.what());
        std::terminate();
    }
    catch (const std::logic_error &error)
    {
        spdlog::critical("[MGS 1] Cannot apply official disc patch settings at 0x{:x}: {}. The game will now close.", offset, error.what());
        std::terminate();
    }
}

void MGS1::AnalogLoop()
{
    auto *pad = Analog::GetPadState();
    if (!pad) return;

    SQInputHub<Squirk::Standard>::SetDirectionMerge(0);
    SQEmuTask<Squirk::Standard>::SetInputDirectionMerge(0);

    SQInputHub<Squirk::Standard>::SetDeadzone(0.0);
    SQEmuTask<Squirk::Standard>::SetInputDeadzone(0.0);

    SQFloat xL = SQInput<Squirk::Standard>::GetAnalogStickX();
    SQFloat yL = SQInput<Squirk::Standard>::GetAnalogStickY();

    SQFloat xR = SQInput<Squirk::Standard>::GetRightAnalogStickX();
    SQFloat yR = SQInput<Squirk::Standard>::GetRightAnalogStickY();

#ifndef _WIN64
    unsigned base = 0x44;
#else
    unsigned base = 0x58;
#endif

    // Normalize an axis from (-1, 1) to (0, 255) with 128 = center
    // https://github.com/grumpycoders/pcsx-redux/blob/a072e38d78c12a4ce1dadf951d9cdfd7ea59220b/src/core/pad.cc#L664-L673
    const auto axisToUint8 = [](float axis) {
        constexpr float scale = 1.3f;
        const float scaledValue = std::clamp<float>(axis * scale, -1.0f, 1.0f);
        return (uint8_t)(std::clamp<float>(std::round(((scaledValue + 1.0f) / 2.0f) * 255.0f), 0.0f, 255.0f));
    };

    if (SQSystemData<Squirk::Standard>::SettingPad::GetPlaySide_MGS1() == 0) {
        pad[base + 0] = axisToUint8(xL);
        pad[base + 1] = axisToUint8(yL);
        pad[base + 2] = axisToUint8(xR);
        pad[base + 3] = axisToUint8(yR);

        for (unsigned int index = base + 4; index < base + 16; index++) {
            pad[index] = 128;
        }
    }
    else
    {
        for (unsigned int index = base + 0; index < base + 8; index++) {
            pad[index] = 128;
        }

        pad[base + 8] = axisToUint8(xL);
        pad[base + 9] = axisToUint8(yL);
        pad[base + 10] = axisToUint8(xR);
        pad[base + 11] = axisToUint8(yR);

        for (unsigned int index = base + 12; index < base + 16; index++) {
            pad[index] = 128;
        }
    }
}

Ketchup_PatchPlan MGS1::SQKetchupPlan(const std::filesystem::path &root,
    const Ketchup_TitleInfo &title, const Ketchup_VersionInfo &version, const Ketchup_DiskInfo &disk,
    const std::set<std::string> &packages)
{
    const MGS1PatchOptions::Settings settings {
        M2Config::bPatchesGrenadeDelay, M2Config::bCheatsUnlockVRMissions,
        M2Config::bCheatsUnlockVRExtras, M2Config::bCheatsUnlockVRMovies,
        M2Config::bCheatsUnlockTitleBonuses
    };
    auto selected = MGS1PatchOptions::prepare(root, title.id, version.name, disk.id, settings, packages);
    Ketchup_PatchPlan plan;
    plan.messages = std::move(selected.messages);
    plan.disabledPackages = std::move(selected.disabledPackages);
    for (auto &patch : selected.patches) {
        plan.patches.push_back({ std::move(patch.path), std::move(patch.overrides), std::move(patch.group) });
    }
    return plan;
}

#ifdef _WIN64
#include <mfapi.h>
#include <wrl/client.h>
#include <libyuv/convert_argb.h>
#include "extern/webmdshow/common/cfactory.h"

namespace WebmMfVp8DecLib
{
    HRESULT CreateDecoder(IClassFactory*, IUnknown*, const IID&, void**);
}

namespace
{
    using Microsoft::WRL::ComPtr;

    struct MovieFrame {
        IMFSample* outputSample;
        IMFMediaBuffer* output;
        IMFSample* input;
        int width;
        int height;
    };

    void ConvertMovieFrame(safetyhook::Context& ctx)
    {
        const auto& frame = *reinterpret_cast<const MovieFrame*>(ctx.r14);
        if (!frame.input || !frame.output || frame.width <= 0 || frame.height <= 0 || (frame.width & 1) || (frame.height & 1))
            return;

        const uint64_t pixels = uint64_t(frame.width) * frame.height;
        if (pixels > MAXDWORD / 4)
            return;

        ComPtr<IMFMediaBuffer> input;
        if (FAILED(frame.input->ConvertToContiguousBuffer(&input)))
            return;

        BYTE* nv12;
        DWORD length;
        if (FAILED(input->Lock(&nv12, nullptr, &length)))
            return;
        BYTE* bgra;
        DWORD capacity;
        if (length == pixels * 3 / 2 && SUCCEEDED(frame.output->Lock(&bgra, &capacity, nullptr))) {
            const DWORD outputSize = static_cast<DWORD>(pixels * 4);
            if (capacity >= outputSize) {
                const int result = libyuv::NV12ToARGB(nv12, frame.width, nv12 + pixels, frame.width, bgra, frame.width * 4, frame.width, -frame.height);
                if (result == 0 && SUCCEEDED(frame.output->SetCurrentLength(outputSize))) {
                    ctx.rbx = 0;
                }
            }
            frame.output->Unlock();
        }
        input->Unlock();
    }
}

void MGS1::InstallVideoDecoder()
{
    M2Hook::GetInstance().MidHook(
        "48 85 DB 75 ?? 32 C0", 0,
        ConvertMovieFrame, "[MGS 1] FMV frame conversion"
    );
    static ULONG locks = 0;
    static CFactory factory(&locks, &WebmMfVp8DecLib::CreateDecoder);
    const MFT_REGISTER_TYPE_INFO input{ MFMediaType_Video, MFVideoFormat_VP90 };
    const MFT_REGISTER_TYPE_INFO outputs[]{
        { MFMediaType_Video, MFVideoFormat_NV12 },
        { MFMediaType_Video, MFVideoFormat_YV12 },
        { MFMediaType_Video, MFVideoFormat_IYUV },
    };
    const HRESULT hr = MFTRegisterLocal(
        &factory, MFT_CATEGORY_VIDEO_DECODER, L"MGSM2Fix VP9 decoder",
        MFT_ENUM_FLAG_SYNCMFT, 1, &input, ARRAYSIZE(outputs), outputs
    );
    if (FAILED(hr)) {
        spdlog::error(
            "[MGS 1] Failed to register the VP9 video decoder (HRESULT 0x{:08X}). Videos may show a black screen at High or Max resolution.", static_cast<DWORD>(hr)
        );
    } else {
        spdlog::info("[MGS 1] Registered the VP9 video decoder.");
    }
}
#endif

int MGS1::MGS1_main(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    PSX::main(cpu);
    unsigned int ra = cpu->Reg[31];
    spdlog::info("[MGS 1] __main: 0x{:08x} -> 0x{:08x}.", address, ra);

    PSXFUNCTION main = PSX::UserHandler(cpu, address);
    return main(cpu, cycle, address);
}

int MGS1::MGS1_s03a_disable_mosaic(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    static bool oneshot = false;
    if (!oneshot) {
        spdlog::info("[MGS 1] {} s03a_disable_mosaic().", M2Config::bPatchesEnableMosaic ? "Blocking" : "Allowing");
        oneshot = true;
    }
    if (!M2Config::bPatchesEnableMosaic) {
        PSXFUNCTION s03a_disable_mosaic = PSX::UserHandler(cpu, address);
        return s03a_disable_mosaic(cpu, cycle, address);
    }

    return cpu->Execute(cpu, cycle, address);
}

int MGS1::MGS1_s03d_disable_mosaic(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    static bool oneshot = false;
    if (!oneshot) {
        spdlog::info("[MGS 1] {} s03d_disable_mosaic().", M2Config::bPatchesEnableMosaic ? "Blocking" : "Allowing");
        oneshot = true;
    }
    if (!M2Config::bPatchesEnableMosaic) {
        PSXFUNCTION s03d_disable_mosaic = PSX::UserHandler(cpu, address);
        return s03d_disable_mosaic(cpu, cycle, address);
    }

    return cpu->Execute(cpu, cycle, address);
}

int MGS1::MGS1_font(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    static bool oneshot = false;
    if (!oneshot) {
        spdlog::info("[MGS 1] {} high resolution font system.", M2Config::bPatchesDisableFont ? "Blocking" : "Allowing");
        oneshot = true;
    }
    MGS1TextMods::PrepareGuestGlyph(cpu, address);
    if (!M2Config::bPatchesDisableFont) {
        PSXFUNCTION font = PSX::UserHandler(cpu, address);
        return font(cpu, cycle, address);
    }

    return cpu->Execute(cpu, cycle, address);
}

SQInteger MGS1::SQReturn_set_playside_mgs(HSQUIRRELVM<Squirk::Standard> v)
{
    spdlog::info("[MGS 1] Set play side to {}.", SQSystemData<Squirk::Standard>::SettingPad::GetPlaySide_MGS1());
    return 0;
}

SQInteger MGS1::SQNative_entryMGSFontData(HSQUIRRELVM<Squirk::Standard> v)
{
    // entryMGSFontData(type, binary): note the size, then let the game register it.
    try {
        const auto type = SQHelper<Squirk::Standard>::GetObject(2, v).Cast<unsigned>();
        auto binary = SQHelper<Squirk::Standard>::GetObject(3, v);
        if (binary.GetType() == OT_INSTANCE) {
            const auto size = SQBinary<Squirk::Standard>(binary.GetObject()).Size();
            MGS1TextMods::RegisterFont(type, size > 0 ? static_cast<size_t>(size) : 0);
        }
    } catch (const std::exception &error) {
        spdlog::error("[Ketchup] [Text] Could not read a font registration: {}.", error.what());
    }
    return 0;
}

void MGS1::SQOnMemoryDefine()
{
    MGS1_DiscChange = {};
    auto defines = SQTitleProf<Squirk::Standard>()["memory_define"];
    if (SQTitleProf<Squirk::Standard>::GetVersions() > 1) {
        defines = defines[SQSystemData<Squirk::Standard>::SettingETC::GetVersion()];
    }
    auto discState = defines["disc_change_state"];
    if (discState.GetType() == OT_INTEGER) {
        MGS1_DiscChange.Legacy.fill(discState.Cast<unsigned>());
    }
    else if (discState.GetType() == OT_ARRAY) {
        const auto count = static_cast<unsigned>(discState.GetSize());
        for (unsigned slot = 0; slot < MGS1_DiscChange.Legacy.size() && slot < count; ++slot) {
            auto address = discState[slot];
            if (address.GetType() == OT_INTEGER) MGS1_DiscChange.Legacy[slot] = address.Cast<unsigned>();
            else spdlog::error("[MGS 1] Disc change may not work: disc_change_state[{}] in the title profile is not an integer.", slot);
        }
    }
    else if (!discState.IsNull()) {
        spdlog::error("[MGS 1] Disc change may not work: disc_change_state in the title profile is neither an integer nor an array.");
    }

    MGS1_GlobalsPTR = SQTitleProf<Squirk::Standard>::GetMemoryDefine("scene_name");
    spdlog::info("[MGS 1] mgs_stage is 0x{:x}.", MGS1_GlobalsPTR);

    // Only Integral and the VR disk define these; everything else reads back 0.
    MGS1_LanguagePTR = SQTitleProf<Squirk::Standard>::GetMemoryDefine("language_setting");
    MGS1_LanguageMask = SQTitleProf<Squirk::Standard>::GetMemoryDefine("language_setting_mask");
    // Integral's mask is a single English bit. The PAL VR disk's is a language
    // index (UK is 0) that the collection already sets; OR-ing that mask in
    // selects a language that does not exist and stops missions loading.
    if (MGS1_LanguageMask & (MGS1_LanguageMask - 1)) MGS1_LanguageMask = 0;
    MGS1_LanguageDone = false;
    MGS1_LanguageHeld = 0;
    MGS1_LanguageLast = -1;
    MGS1_LanguageWanted = false;
    MGS1_LanguageLogs = 0;
    MGS1_LanguageWriteLogs = 0;
    MGS1_LanguageReadLogs = 0;

    if (MGS1_LanguagePTR != 0) {
        spdlog::debug("[MGS 1] language_setting is 0x{:x}, mask is 0x{:x}.",
            MGS1_LanguagePTR, MGS1_LanguageMask);
    }

    // GCL's variable buffer (libgcl/variable.c var_buf) is a static, not a memory
    // define, and its address moves between builds - the Master Collection's USA
    // executable has it 8 bytes below the retail disc's. What is stable is
    // variable.c's own layout: var_buf[1024 shorts], sv_linkvarbuf[96],
    // sv_var_buf[1024], stage_name[16], linkvarbuf[96], so var_buf sits 0x10D0
    // below linkvarbuf and the "scene_name" define is stage_name, 0x10 below
    // linkvarbuf. Read from RAM on Integral (0xB3CC8) and the collection's USA
    // (0xB6440), the relation holds in both. The VR disks have no briefing menu.
    MGS1_VarBufPTR = 0;
    MGS1_UnlockWrites = 0;
    MGS1_LastStageName[0] = 0;
    switch (SQGlobals<Squirk::Standard>::GetTitle()) {
        case 99:  // INTEGRAL (its VR-DISK version shares the title id)
            if (SQSystemData<Squirk::Standard>::SettingETC::GetVersion() != "INTEGRAL") break;
            [[fallthrough]];
        case 980: case 981: case 982: case 983: case 984: case 985: case 986: // MGS1 JP/US/UK/DE/FR/IT/ES
            if (MGS1_GlobalsPTR != 0) MGS1_VarBufPTR = MGS1_GlobalsPTR + 0x10 - 0x10D0;
            break;
    }
    if (MGS1_VarBufPTR != 0) {
        spdlog::debug("[MGS 1] GCL var_buf is 0x{:x}.", MGS1_VarBufPTR);
    }
}

void MGS1::SQOnUpdateGadgets()
{
    if (MGS1_GlobalsPTR != 0 && MGS1_LoaderPTR != 0) {
        SQInteger MGS1_StageNamePTR = MGS1_GlobalsPTR;

        char MGS1_StageName[8] = { 0 };
        char MGS1_LoaderName[8] = { 0 };
        SQEmuTask<Squirk::Standard>::RamCopy(MGS1_StageName, MGS1_StageNamePTR, sizeof(MGS1_StageName));
        SQEmuTask<Squirk::Standard>::RamCopy(MGS1_LoaderName, MGS1_LoaderPTR, sizeof(MGS1_LoaderName));

        if (strncmp(MGS1_StageName, MGS1_LastStageName, sizeof(MGS1_StageName)) != 0) {
            spdlog::debug("[MGS 1] scene_name \"{}\" -> \"{}\".", MGS1_LastStageName, MGS1_StageName);
            memcpy(MGS1_LastStageName, MGS1_StageName, sizeof(MGS1_StageName));
        }

        if (M2Config::bGameStageSelect) {
            // The retail developer menu ("select") offers only TITLE / DEMO ALL /
            // SOUND TEST; the four stage lists are their own menus - select1
            // (D00A..S04B), select2 (S05A..S09A), select3 (S11A..S14E, i.e.
            // disc 2), select4 (S15A..S20A) - which it never links to, so the
            // setting may name one of them to open it directly.
            const char *menu = M2Config::sGameStageSelect.empty() ? "select" : M2Config::sGameStageSelect.c_str();
            if (strcmp(MGS1_LoaderName, "title") == 0 && strncmp(MGS1_StageName, "select", 6) != 0) {
                strncpy(MGS1_LoaderName, menu, sizeof(MGS1_LoaderName) - 1);
                MGS1_LoaderName[sizeof(MGS1_LoaderName) - 1] = 0;
                SQEmuTask<Squirk::Standard>::RamCopy(MGS1_LoaderPTR, MGS1_LoaderName, sizeof(MGS1_LoaderName));
                spdlog::info("[MGS 1] Set mgs_loader_stage to \"{}\".", MGS1_LoaderName);
            }
        }

        // Integral selects Japanese text in its own option screen by default. A
        // mod can choose the language its text is in (mgs1_text.text_track):
        // hold the language bit that way until it survives on its own, then
        // stop, so that is what a new game starts with while the in-game option
        // stays free to choose the other afterwards.
        //
        // Waiting for the title screen specifically matters: the setting is
        // restored from the memory card as the title loads, which overwrites an
        // earlier write. Anything set during "init" is gone by the time a player
        // could see it, so the hold has to span every pre-gameplay stage and end
        // only once the value has stayed put for a while on the title itself.
        //
        // After that the bit is only guarded. The option screen (scene "option")
        // is the one place the player can change it, so a change seen there is
        // the player's choice and is followed; a change seen in any other scene
        // was made by something else and is undone. Every change is logged with
        // its scene, and Squirrel writes to the word are traced (SQOnRamWrite):
        // starting Integral's 1P MODE has been seen to leave English selected on
        // the title and yet play in Japanese, and neither the game's scripts nor
        // its code clear the bit on that path, so the writer is being looked for.
        if (MGS1_LanguagePTR != 0 && MGS1_LanguageMask != 0) {
            SQInteger setting = SQEmuTask<Squirk::Standard>::GetRamValue(CHAR_BIT, MGS1_LanguagePTR);
            int english = (setting & MGS1_LanguageMask) != 0;
            if (english != MGS1_LanguageLast) {
                if (MGS1_LanguageLast >= 0 && ++MGS1_LanguageLogs <= 64) {
                    spdlog::debug("[MGS 1] language_setting is now 0x{:02x} ({}) in scene \"{}\".",
                        setting, english ? "English" : "Japanese", MGS1_StageName);
                }
                MGS1_LanguageLast = english;
            }
            if (const auto track = MGS1TextMods::TextTrack()) {
                const SQInteger selected = *track ? setting | MGS1_LanguageMask : setting & ~MGS1_LanguageMask;
                const auto language = [](bool value) { return value ? "English" : "Japanese"; };
                if (!MGS1_LanguageDone) {
                    if (english != *track) {
                        SQEmuTask<Squirk::Standard>::SetRamValue(CHAR_BIT, MGS1_LanguagePTR, selected);
                        spdlog::debug("[MGS 1] Selected {} text (0x{:x}: 0x{:02x} -> 0x{:02x}).",
                            language(*track), MGS1_LanguagePTR, setting, selected);
                        MGS1_LanguageHeld = 0;
                        MGS1_LanguageLast = *track;
                    }
                    else if (!strcmp(MGS1_StageName, "title")
                        && ++MGS1_LanguageHeld >= MGS1_LanguageHoldFrames) {
                        MGS1_LanguageDone = true;
                        MGS1_LanguageWanted = *track;
                        spdlog::info("[MGS 1] {} text selected.", language(*track));
                    }
                }
                else if (!strcmp(MGS1_StageName, "option")) {
                    if (MGS1_LanguageWanted != (english != 0)) {
                        MGS1_LanguageWanted = english != 0;
                        spdlog::info("[MGS 1] Text language set to {} from the options screen.",
                            language(MGS1_LanguageWanted));
                    }
                }
                else if (MGS1_LanguageWanted != (english != 0)) {
                    const SQInteger wanted = MGS1_LanguageWanted ? setting | MGS1_LanguageMask
                                                                 : setting & ~MGS1_LanguageMask;
                    SQEmuTask<Squirk::Standard>::SetRamValue(CHAR_BIT, MGS1_LanguagePTR, wanted);
                    MGS1_LanguageLast = MGS1_LanguageWanted;
                    if (++MGS1_LanguageLogs <= 64) {
                        spdlog::debug("[MGS 1] Restored {} text: something changed it in scene \"{}\" (0x{:02x} -> 0x{:02x}).",
                            language(MGS1_LanguageWanted), MGS1_StageName, setting, wanted);
                    }
                }
            }
        }

        // The briefing menu shows an item only while its GCL `$f:` flag is set.
        // Those flags live in var_buf, which GCL_InitVar zeroes on boot and the
        // stage scripts set as the story advances, so a fresh boot shows 1 / 3 / 6
        // of the sixteen. Hold all of them set while the title screens and the
        // briefing itself are up - and never once a stage is running, because
        // var_buf is then the live game's flag memory.
        if (M2Config::bCheatsUnlockBriefing && MGS1_VarBufPTR != 0
            && (!strcmp(MGS1_StageName, "title") || !strcmp(MGS1_StageName, "brf"))) {
            bool changed = false;
            for (unsigned i = 0; i < sizeof(MGS1_BriefingFlagsMask); i++) {
                uintptr_t addr = MGS1_VarBufPTR + MGS1_BriefingFlagsOffset + i;
                SQInteger flags = SQEmuTask<Squirk::Standard>::GetRamValue(CHAR_BIT, addr) & 0xFF;
                if ((flags & MGS1_BriefingFlagsMask[i]) != MGS1_BriefingFlagsMask[i]) {
                    SQEmuTask<Squirk::Standard>::SetRamValue(CHAR_BIT, addr,
                        flags | MGS1_BriefingFlagsMask[i]);
                    changed = true;
                }
            }
            // Log the first few writes: more than one means something cleared the
            // flags again between the title and the briefing.
            if (changed && ++MGS1_UnlockWrites <= 8) {
                spdlog::debug("[MGS 1] Set the sixteen briefing flags (var_buf+0x{:x}, write {}, scene \"{}\").",
                    MGS1_BriefingFlagsOffset, MGS1_UnlockWrites, MGS1_StageName);
            }
        }
    }

    // [Cheats] GiveItems: a test aid. GM_Items is linkvarbuf[37..60], shorts
    // (include/linkvar.h "0x4a Items"), and linkvarbuf sits 0x10 above the
    // scene_name define - the same relation UnlockBriefing already relies on.
    // Granted once per gameplay stage, only while one is running (names are
    // sNNx / dNNx, read from the mirrored MGS1_LastStageName; the menus, title
    // and the developer select are left alone). linkvarbuf is saved with the
    // game, so a save made afterwards keeps the item.
    //
    // AN ITEM YOU DO NOT HAVE IS -1, NOT 0. game/g_define.h has it in one line,
    // `IT_None = -1`, and game/item.c tests `GM_Items[IT_Ketchup] == -1`. This
    // first granted nothing for exactly that reason: it looked for a count of
    // zero, every absent item read 0xFFFF, and the log dutifully reported
    // "count 65535 -> 65535" twenty-four times while the inventory stayed
    // empty. Owned-but-disabled is a separate state - disable_equipment() ORs
    // IT_TYPE_DISABLED (0x8000) into the entry - and 0x8001 is deliberately
    // left alone here, so a sequence that took an item away on purpose is not
    // quietly undone.
    //
    // Nothing writes GM_ItemsMax any more. It was being set to 1 wherever it
    // read 0, which helped nothing: for the three consumables the max the game
    // actually consults is GM_Items[id + 11] (item.c add_item), not
    // GM_ItemsMax[id], and for everything else add_item just assigns. Writing a
    // slot whose meaning is not established is not a safe default.
    if ((!M2Config::vCheatsGiveItems.empty() || !M2Config::vCheatsGiveWeapons.empty()) && MGS1_GlobalsPTR != 0
        && strlen(MGS1_LastStageName) == 4 && (MGS1_LastStageName[0] == 's' || MGS1_LastStageName[0] == 'd')
        && isdigit((unsigned char)MGS1_LastStageName[1]) && isdigit((unsigned char)MGS1_LastStageName[2])
        && strcmp(MGS1_GaveItemsIn, MGS1_LastStageName) != 0) {
        strcpy(MGS1_GaveItemsIn, MGS1_LastStageName);
        uintptr_t items = MGS1_GlobalsPTR + 0x10 + 0x4A;     // linkvarbuf + GM_Items
        for (int id : M2Config::vCheatsGiveItems) {
            SQInteger have = SQEmuTask<Squirk::Standard>::GetRamValue(16, items + id * 2) & 0xFFFF;
            bool absent = (have == 0xFFFF || have == 0);
            if (absent) SQEmuTask<Squirk::Standard>::SetRamValue(16, items + id * 2, 1);
            spdlog::debug("[MGS 1] GiveItems: item {} in stage \"{}\" - {} ({} -> {}).",
                id, MGS1_LastStageName, absent ? "granted" : "already held, left alone",
                have, absent ? 1 : have);
        }

        // [Cheats] GiveWeapons. A weapon is a different shape from an item: two
        // arrays, GM_Weapons at linkvarbuf[17..26] holding the CURRENT AMMO and
        // GM_WeaponsMax at [27..36] holding the capacity, ten of each. The
        // menu's own ownership test is `GM_Weapons[i] >= 0` (menu/weapon.c), so
        // -1 is "not carried" here exactly as it is for items.
        //
        // What to put in it is taken from the game rather than invented. Its
        // own add_weapon (game/item.c) lifts a negative entry to 0 and then
        // fills toward GM_WeaponsMax, so that is what happens here: a weapon
        // Snake does not have is given its recorded full magazine, and where
        // the capacity is not set it is granted empty rather than having a
        // number made up for it. Nothing writes GM_WeaponsMax - no capacity
        // table exists in the decompiled source to write a truthful one from.
        uintptr_t weapons = MGS1_GlobalsPTR + 0x10 + 0x22;   // linkvarbuf + GM_Weapons
        uintptr_t wmax    = MGS1_GlobalsPTR + 0x10 + 0x36;   // linkvarbuf + GM_WeaponsMax
        for (int id : M2Config::vCheatsGiveWeapons) {
            short ammo = (short)(SQEmuTask<Squirk::Standard>::GetRamValue(16, weapons + id * 2) & 0xFFFF);
            short cap  = (short)(SQEmuTask<Squirk::Standard>::GetRamValue(16, wmax    + id * 2) & 0xFFFF);
            if (ammo >= 0) {
                spdlog::debug("[MGS 1] GiveWeapons: weapon {} in stage \"{}\" - already carried,"
                    " left alone (ammo {} of {}).", id, MGS1_LastStageName, ammo, cap);
                continue;
            }
            short give = cap > 0 ? cap : 0;
            SQEmuTask<Squirk::Standard>::SetRamValue(16, weapons + id * 2, give);
            spdlog::debug("[MGS 1] GiveWeapons: weapon {} in stage \"{}\" - granted with {} of {}"
                " ammo ({} -> {}).", id, MGS1_LastStageName, give, cap, ammo, give);
        }
    }

    if (M2Config::bAnalog.has_value() && M2Config::bAnalog.value()) {
        AnalogLoop();
    }
}

bool MGS1::SQOnRamWrite(unsigned width, unsigned &offset, unsigned &value)
{
    const unsigned originalOffset = offset;
    if (MGS1_DiscChange.Redirect(width, offset, value)) {
        spdlog::debug("[MGS 1] Disc-change acknowledgement 0x{:x} -> actor state 0x{:x}.",
            originalOffset, offset);
    }
    else if (MGS1_DiscChange.State != 0 && width == 32
        && offset == MGS1DiscChange::Doorbell && value == 0) {
        spdlog::error("[MGS 1] Disc change was cancelled before the game acknowledged it (actor state 0x{:x}).",
            MGS1_DiscChange.State);
        MGS1_DiscChange.Cancel();
    }

    // GM_Configuration is the 16-bit word ending at the language_setting byte
    // (the English bit is bit 8, so the define points at its high byte). Report
    // any write, of any width, that overlaps that word.
    if (MGS1_LanguagePTR == 0) return false;
    unsigned bytes = width / CHAR_BIT;
    if (bytes == 0) bytes = 1;
    if (offset > MGS1_LanguagePTR || offset + bytes <= MGS1_LanguagePTR - 1) return false;
    // The collection rewrites this word every frame (see the header); a write
    // that leaves it as it is only counts, a write that changes it is reported.
    SQInteger current = SQEmuTask<Squirk::Standard>::GetRamValue(bytes * CHAR_BIT, offset);
    unsigned mask = bytes >= 4 ? 0xFFFFFFFFu : ((1u << (bytes * CHAR_BIT)) - 1);
    bool changes = ((unsigned)current & mask) != (value & mask);
    if (!changes && ++MGS1_LanguageWriteLogs > 4) return false;
    spdlog::debug("[MGS 1] Squirrel is writing the language word: setRamValue({}, 0x{:x}, 0x{:x}) over 0x{:x} in scene \"{}\"{}.",
        width, offset, value, (unsigned)current & mask, MGS1_LastStageName,
        changes ? " - CHANGES IT" : "");
    return true;
}

bool MGS1::SQOnRamRead(unsigned width, unsigned offset)
{
    if (width == 32 && offset == MGS1DiscChange::Doorbell) {
        const auto word = static_cast<uint32_t>(
            SQEmuTask<Squirk::Standard>::GetRamValue(32, offset));
        if (MGS1DiscChange::IsRequest(word)) {
            const auto result = MGS1_DiscChange.Receive(word);
            if (result == MGS1DiscChange::Reception::Accepted) {
                spdlog::debug("[MGS 1] Disc-change handshake: command {}, actor state 0x{:x}.",
                    MGS1_DiscChange.Command, MGS1_DiscChange.State);
                SQEmuTask<Squirk::Standard>::SetRamValue(32, offset, MGS1_DiscChange.Command);
            }
            else {
                spdlog::error("[MGS 1] Disc change request 0x{:08x} ignored: {}.",
                    word, result == MGS1DiscChange::Reception::InvalidState ? "invalid guest state address"
                    : result == MGS1DiscChange::Reception::InvalidLegacy ? "profile has no valid acknowledgement address"
                    : "an acknowledgement is already pending");
            }
        }
    }

    if (MGS1_LanguagePTR == 0) return false;
    unsigned bytes = width / CHAR_BIT;
    if (bytes == 0) bytes = 1;
    if (offset > MGS1_LanguagePTR || offset + bytes <= MGS1_LanguagePTR - 1) return false;
    if (++MGS1_LanguageReadLogs > 4) return false;
    spdlog::debug("[MGS 1] Squirrel is reading the language word: getRamValue({}, 0x{:x}) in scene \"{}\".",
        width, offset, MGS1_LastStageName);
    return true;
}

void MGS1::EPIOnLoadImage(void *image, unsigned int size)
{
    if (M2Config::bGameFirstPerson) {
        try {
            if (!image) throw std::runtime_error("guest boot image is null");
            const auto installed = MGS1FirstPerson::Install(
                std::span(static_cast<unsigned char *>(image), size), true);
            if (installed) {
                spdlog::info("[MGS 1] [First Person] Enabled for {}. Double-tap first-person to toggle.", installed->region);
                spdlog::debug("[MGS 1] [First Person] Guest extension {}.",
                    installed->alreadyInstalled ? "verified" : "installed");
            } else
                spdlog::info("[MGS 1] [First Person] Skipped: this disc is not a supported story release.");
        } catch (const std::runtime_error &error) {
            spdlog::error("[MGS 1] [First Person] Unavailable: {}.", error.what());
        }
    }
    MGS1_LoaderPTR = M2Hook::GetInstance().ScanBuffer(
        "00 00 00 00 69 6E 69 74 00 00 00 00",
        -0x30 - reinterpret_cast<uintptr_t>(image),
        image, size, "[MGS 1] mgs_loader_stage"
    );
}

bool MGS1::EPIOnMachineCommand(std::any machine, int cmd, unsigned int **args)
{
    struct M2_EmuPSX *psx = std::any_cast<M2_EmuPSX *>(machine);
    struct M2_EmuGPU *gpu = psx->DevGPU;
    bool ret = true;

    switch (cmd)
    {
#ifndef _WIN64
        case 0x8002: // GET_POSITION
        {
            if (!M2Config::bInternalEnabled) {
                break;
            }

            unsigned int w =  ((gpu->ScreenRangeW >> 12) & 0xFFF) - (gpu->ScreenRangeW & 0xFFF);
            unsigned int h = (((gpu->ScreenRangeH >> 10) & 0x3FF) - (gpu->ScreenRangeH & 0x3FF)) << ((gpu->Status >> 22) & 1);
            unsigned int x = (gpu->VideoMode ? 256 : 240) << ((gpu->Status >> 22) & 1);
            unsigned int y = std::min(h, x);

            *(args[0]) = (2560 - w) >> 1;
            *(args[1]) = (M2Config::iInternalHeight * ((x - y) >> 1)) / x;
            *(args[2]) = (w * M2Config::iInternalHeight) / 256;
            *(args[3]) = (y * M2Config::iInternalHeight) / 256;

            ret = false;
            break;
        }

        case 0x8003: // GET_DIMENSION
        {
            if (!M2Config::bInternalEnabled) {
                break;
            }

            *(args[0]) = (M2Config::iInternalHeight * ((gpu->VideoMode && (gpu->Status & 0x10000)) ? 384 : 320)) / 256;
            *(args[1]) = ((M2Config::iInternalHeight * (gpu->VideoMode ? 256 : 224)) / (gpu->VideoMode ? 256 : 240));

            ret = false;
            break;
        }

        case 0x8004: // SET_DEVICE
        {
            if (!M2Config::bInternalEnabled) {
                break;
            }

            unsigned int *res = args[0];

            res[1] = ((M2Config::iInternalHeight * 320) / 256) * 2;
            res[2] =   M2Config::iInternalHeight * 2;
            break;
        }

        case 0x8007: // SET_VIDEO_MODE
        {
            PSX::VideoMode = reinterpret_cast<unsigned int>(args[0]);
            break;
        }
#endif

        default: break;
    }

    return ret;
}

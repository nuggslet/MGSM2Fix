#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>
#include "m2/psx.h"

namespace MGS1PAL60
{
    // Special Missions compiles the same routines with different registers and slot scheduling.
    enum class Layout { Story, SpecialMissions };

    struct Profile
    {
        std::string_view region;
        uint32_t checksum, clock, timeActor;
        uint16_t total, passage, passageGP, hours, seconds;
        uint32_t streamActor, demoFrame, streamStop, streamClear, destroyActor;
        uint32_t streamTick, mtsTick, soundTick;
        uint16_t streamLast;
        uint32_t creditsMovie; // 0: no HD-only credits movie.
        Layout layout = Layout::Story;
    };

    inline constexpr std::array Profiles { Profile { "uk", 0x5FB57AB9, 0x2B664, 0x149A0, 0x6F0, 0xC97C, 0x62C, 0x5EA6,
                                               0x5EA8, 0x7A6B8, 0x7BAD8, 0x245AC, 0x2475C, 0x15018, 0x249A4, 0x8CCD0,
                                               0x89DC0, 0xE5B0, 0xC7EB4 },
        Profile { "de", 0x66AEFE85, 0x2B838, 0x14B74, 0x6F4, 0xCE54, 0x630, 0x637E, 0x6380, 0x7AB84, 0x7BFA4, 0x24780,
            0x24930, 0x151EC, 0x24B78, 0x8D19C, 0x8A28C, 0xEA7C, 0xC83A8 },
        Profile { "fr", 0x65AF35FD, 0x2B900, 0x14C3C, 0x6F0, 0xCF0C, 0x62C, 0x6436, 0x6438, 0x7AC30, 0x7C050, 0x24848,
            0x249F8, 0x152B4, 0x24C40, 0x8D248, 0x8A338, 0xEB28, 0xC8460 },
        Profile { "it", 0x67AEE2C9, 0x2B7D4, 0x14B10, 0x6F4, 0xC9E4, 0x630, 0x5F0E, 0x5F10, 0x7AB14, 0x7BF34, 0x2471C,
            0x248CC, 0x15188, 0x24B14, 0x8CC04, 0x8A21C, 0xE610, 0xC7F3C },
        Profile { "es", 0x63B21C41, 0x2B8A4, 0x14BD8, 0x6F0, 0xCAB4, 0x62C, 0x5FDE, 0x5FE0, 0x7ABEC, 0x7C00C, 0x247E4,
            0x24994, 0x15250, 0x24BDC, 0x8CCDC, 0x8A2F4, 0xE6E8, 0xC800C },
        Profile { "vr_eu", 0x7C1C0604, 0x2E218, 0x17B4C, 0x6FC, 0xC99C, 0x638, 0x5EC6, 0x5EC8, 0x7A7C8, 0x7BAAC,
            0x27314, 0x274A0, 0x18198, 0x2770C, 0x8C838, 0x89E04, 0xE290, 0, Layout::SpecialMissions } };

    inline bool IsSpecialMissions(const Profile & p)
    {
        return p.layout == Layout::SpecialMissions;
    }

    inline uint32_t Word(std::span<const unsigned char> ram, size_t offset)
    {
        if (offset > ram.size() || ram.size() - offset < 4) {
            throw std::runtime_error("PAL60 preflight is outside guest RAM");
        }
        uint32_t value;
        std::memcpy(&value, ram.data() + offset, sizeof(value));
        return value;
    }

    inline const Profile *Find(std::span<const unsigned char> ram)
    {
        if (ram.size() != 0x200000) {
            throw std::runtime_error("PAL60 requires a 2 MiB boot image");
        }
        uint32_t checksum = 0;
        for (size_t at = 0x10000; at < 0x10400; at += 4) {
            checksum += Word(ram, at);
        }
        for (const auto & profile : Profiles) {
            if (checksum == profile.checksum) {
                return &profile;
            }
        }
        return nullptr;
    }

    inline std::array<uint32_t, 30> OriginalClock(const Profile & p)
    {
        if (IsSpecialMissions(p)) {
            const uint16_t base = p.hours - 0xB6;
            return { 0x3C0451EB, 0x8F830000u | p.total, 0x3C02800B, 0x8C420000u | p.passage, 0x3484851F, 0x00621821,
                0x00640018, 0x3C0591A2, 0x34A5B3C5, 0x000317C3, 0x00004010, 0x00082103, 0x00822023, 0x00850018,
                0xAF830000u | p.total, 0x3C05800B, 0x24A50000u | base, 0x000417C3, 0x00004010, 0x01041821,
                0x00031AC3, 0x00621823, 0x000310C0, 0x00431023, 0x00021140, 0x00431021, 0x00021100, 0x00822023,
                0xA4A30000u | uint16_t(p.hours - base), 0xA4A40000u | uint16_t(p.seconds - base) };
        }
        return { 0x3C0451EB, 0x8F830000u | p.total, 0x3C02800B, 0x8C420000u | p.passage, 0x3484851F, 0x00621821,
            0x00640018, 0x3C0591A2, 0x34A5B3C5, 0x000317C3, 0x00004010, 0x00082103, 0x00822023, 0x00850018,
            0xAF830000u | p.total, 0x000417C3, 0x00004010, 0x01041821, 0x00031AC3, 0x00621823, 0x000310C0, 0x00431023,
            0x00021140, 0x00431021, 0x00021100, 0x00822023, 0x3C01800B, 0xA4230000u | p.hours, 0x3C01800B,
            0xA4240000u | p.seconds };
    }

    inline std::array<uint32_t, 30> ConvertedClock(const Profile & p)
    {
        // Keep PAL's 50-unit save clock: discard each crossed sixth VBlank.
        // GV_LastTickCount supplies the phase, so no additional state is needed.
        return { 0x24040006, 0x8F830000u | p.total, 0x3C02800B, 0x8C420000u | p.passage, 0x8F850050, 0x00000000,
            0x00A4001B, 0x00002810, 0x0044001B, 0x00004012, 0x00000810, 0x00A1282B, 0x00A82821, 0x00451023, 0x00621821,
            0xAF830000u | p.total, 0x24040032, 0x0064001A, 0x00002012, 0x24050E10, 0x0085001A, 0x00001812, 0x00002010,
            0x3C01800B, 0xA4230000u | p.hours, 0xA4240000u | p.seconds, 0, 0, 0, 0 };
    }

    inline void PreflightClock(std::span<const unsigned char> ram, const Profile & p)
    {
        const auto original = OriginalClock(p), converted = ConvertedClock(p);
        bool isOriginal = true, isConverted = true;
        for (size_t i = 0; i < original.size(); ++i) {
            const auto word = Word(ram, p.clock + 4 * i);
            isOriginal &= word == original[i];
            isConverted &= word == converted[i];
        }
        if (!isOriginal && !isConverted) {
            throw std::runtime_error("PAL60 play-clock instructions conflict");
        }
        if (Word(ram, p.clock - 4) != 0x1440001E || Word(ram, p.timeActor) != 0x8F840050
            || Word(ram, p.timeActor + 12) != 0xAF820050 || Word(ram, p.timeActor + 16) != 0x00441023
            || Word(ram, p.timeActor + 20) != (0xAF820000u | p.passageGP)) {
            throw std::runtime_error("PAL60 guest tick/paused-clock layout conflicts");
        }
    }

    inline uint32_t Jump(uint32_t address, bool link = false)
    {
        return (link ? 0x0C000000u : 0x08000000u) | (address >> 2);
    }

    inline constexpr uint32_t MovieFlagAddress = 0x1F802088;

    inline std::vector<uint32_t> MovieClockCode(const Profile & p, bool converted)
    {
        if (IsSpecialMissions(p)) {
            // elapsed*6/5 rescales 50 Hz VBlanks; elapsed*5*0.4/2 keeps 60 Hz VBlanks as they are.
            return { Jump(p.mtsTick, true), 0xAE020038, 0x3C046666, 0x8E030048, 0x34846667, 0x00439023,
                converted ? 0x00121080u : 0x00121040u, 0x00521021, converted ? 0x00021000u : 0x00021040u, 0x00440018,
                0x24040001, 0x000217C3, 0x00004010, 0x00881807, 0x0C0233D0, 0x00629023 };
        }
        std::vector<uint32_t> code { Jump(p.mtsTick, true), 0, 0x3C046666, 0x8E230030, 0x34846667, 0x00432823,
            0x00051880, 0x00651821, 0x00031180, 0x00431023, 0x00021040, 0x00440018, 0x8E30004C, 0x000217C3, 0x00003010,
            0x00061A43, 0x1200001F, 0x00622823 };
        if (converted) {
            // Divide elapsed*630 by 1536 instead of 1280: 105/256 units per VBlank.
            code[2] = 0x3C042AAA;
            code[4] = 0x3484AAAB;
            code[15] = 0x00061A03;
        }
        return code;
    }

    // Unconverted words that identify a candidate subtitle clock.
    inline std::array<size_t, 2> MovieClockAnchors(const Profile & p)
    {
        return IsSpecialMissions(p) ? std::array<size_t, 2> { 3, 13 } : std::array<size_t, 2> { 3, 12 };
    }

    inline size_t ConvertMovieClock(std::span<unsigned char> ram, const Profile & p, uint32_t guestPc)
    {
        const auto original = MovieClockCode(p, false), converted = MovieClockCode(p, true);
        const auto anchors = MovieClockAnchors(p);
        const auto bytes = original.size() * sizeof(uint32_t);
        const size_t pc = guestPc & 0x1FFFFFFF;
        if (ram.size() != 0x200000 || pc >= ram.size() || pc % 4) {
            throw std::runtime_error("PAL60 movie activation is outside guest RAM");
        }
        // Activation comes from this movie actor, not a possibly stale cached overlay.
        const auto first = pc > 0x1000 ? pc - 0x1000 : 0;
        const auto last = std::min(ram.size() - bytes, pc + 0x1000);
        size_t found = ram.size();
        for (auto at = first; at <= last; at += 4) {
            if (Word(ram, at) != original[0]
                || std::any_of(anchors.begin(), anchors.end(),
                    [&](size_t i) { return Word(ram, at + 4 * i) != original[i]; })) {
                continue;
            }
            if (std::memcmp(ram.data() + at, original.data(), bytes)
                && std::memcmp(ram.data() + at, converted.data(), bytes)) {
                throw std::runtime_error("PAL60 movie subtitle instructions conflict");
            }
            if (found != ram.size()) {
                throw std::runtime_error("PAL60 movie subtitle clock is ambiguous");
            }
            found = at;
        }
        if (found == ram.size()) {
            throw std::runtime_error("PAL60 subtitle clock was not found near the active movie");
        }
        std::memcpy(ram.data() + found, converted.data(), bytes);
        return found;
    }

    inline std::vector<uint32_t> StreamTickCode(const Profile & p, bool converted)
    {
        const bool sm = IsSpecialMissions(p);
        const uint32_t last = p.streamLast, next = last + 4;
        if (!converted && sm) {
            const auto epilogue = Jump(p.streamTick + 0xB0);
            return { 0x27BDFFE0, 0xAFBF0018, 0xAFB10014, Jump(p.mtsTick, true), 0xAFB00010, 0x3C11800A,
                0x8E230000u | next, 0, 0x1060001F, 0x00408021, Jump(p.soundTick, true), 0, 0x00402021, 0x0481000B,
                0x3C02D00D, 0x3C02800A, 0x8C420000u | last, 0, 0x04410003, 0x02021023, epilogue, 0x2402FFFF,
                0x8E230000u | next, epilogue, 0x00431021, 0x344200D1, 0x00041880, 0x00641821, 0x00031980,
                0x00620018, 0x3C02800A, 0xAC500000u | last, 0x00002810, 0x00A31021, 0x00021243, 0x00031FC3,
                0x00431023, 0x24420001, epilogue, 0xAE220000u | next, 0x3C02800A, 0x8C420000u | last, 0, 0x02021023,
                0x8FBF0018, 0x8FB10014, 0x8FB00010, 0x03E00008, 0x27BD0020 };
        }
        // Special Missions' routine is two words shorter: fill the prologue and return delay slots.
        const uint32_t shift = sm ? 4 : 0;
        const auto epilogue = Jump(p.streamTick + 0xB8 - shift);
        if (!converted) {
            return { 0x27BDFFE8, 0xAFBF0014, Jump(p.mtsTick, true), 0xAFB00010, 0x3C03800A, 0x8C630000u | next, 0,
                0x10600022, 0x00408021, Jump(p.soundTick, true), 0, 0x00402021, 0x0481000C, 0x3C02D00D, 0x3C02800A,
                0x8C420000u | last, 0, 0x04410003, 0x02021023, epilogue, 0x2402FFFF, 0x3C03800A, 0x8C630000u | next,
                epilogue, 0x00431021, 0x344200D1, 0x00041880, 0x00641821, 0x00031980, 0x00620018, 0x3C01800A,
                0xAC300000u | last, 0x00002810, 0x00A31021, 0x00021243, 0x00031FC3, 0x00431023, 0x24420001, 0x3C01800A,
                0xAC220000u | next, epilogue, 0, 0x3C02800A, 0x8C420000u | last, 0, 0x02021023, 0x8FBF0014, 0x8FB00010,
                0x27BD0018, 0x03E00008, 0 };
        }
        // Keep stream metadata/audio in PAL units. Only raw VBlank deltas need 5/6.
        // DIV replaces the equivalent signed magic divide, freeing space in place.
        std::vector<uint32_t> code { 0x27BDFFE8, 0xAFBF0014, 0xAFB00010, Jump(p.mtsTick, true), 0, 0x00408021,
            0x3C08800A, 0x8D030000u | next, 0, 0x1060000C, 0, Jump(p.soundTick, true), 0, 0x04410015, 0x3C08800A,
            0x8D030000u | last, 0, 0x0460001B, 0x02031023, 0x8D030000u | next, Jump(p.streamTick + 0x68 - shift), 0,
            0x8D030000u | last, 0, 0x02031023, 0x00001821, 0x24090006, 0x0049001B, 0x00004812, 0x00005010, 0x000A502B,
            0x00491023, 0x004A1023, epilogue, 0x00431021, 0x00021880, 0x00621821, 0x00031980, 0x24090276, 0x0069001A,
            0x00001012, 0xAD100000u | last, 0x24420001, epilogue, 0xAD020000u | next, 0x2402FFFF, 0x8FBF0014,
            0x8FB00010, 0x27BD0018, 0x03E00008, 0 };
        if (sm) {
            // Relative branches are unaffected: both ends of each branch move together.
            code.erase(code.begin() + 2);
            code[3] = 0xAFB00010;
            code.resize(code.size() - 3);
            code.insert(code.end(), { 0x03E00008, 0x27BD0018 });
        }
        return code;
    }

    // Story: actor in s1, result in s2. Special Missions: actor in s2, result in s1, all one word later.
    inline uint32_t StreamBranchAddress(const Profile & p)
    {
        return p.streamActor + (IsSpecialMissions(p) ? 0xB4 : 0xB0);
    }

    inline uint32_t StreamCodeAddress(const Profile & p)
    {
        return StreamBranchAddress(p) + 0x38;
    }

    inline std::array<uint32_t, 25> StreamCode(const Profile & p, bool converted)
    {
        const bool sm = IsSpecialMissions(p);
        const uint32_t at = StreamCodeAddress(p), loop = at - 0x2C, join = at + 0x54, end = at + 0x64;
        const uint32_t actor = sm ? 0x02402021u : 0x02202021u;
        std::array<uint32_t, 25> code { sm ? 0x8CA20004u : 0x8E020000u, sm ? 0x8E43002Cu : 0x8E23002Cu, 0, 0x0043102A,
            0x10400005, sm ? 0u : 0x2605FFFCu, Jump(p.streamClear, true), 0x02002021, Jump(loop), 0,
            Jump(p.demoFrame, true), actor, sm ? 0x00408821u : 0x00409021u, sm ? 0x16200005u : 0x16400005u, 0,
            Jump(p.streamStop, true), 0, Jump(join), 0, Jump(p.streamClear, true), 0x02002021,
            sm ? 0x16200003u : 0x16400003u, 0, Jump(p.destroyActor, true), actor };
        if (converted) {
            // Preserve the packet's frame in a2 across the existing late-packet check.
            code[2] = 0x00403021;
            code[4] = 0x10400003;
            const std::array<uint32_t, 19> tail { Jump(loop), 0xA200FFFC, 0x14C30009, actor, Jump(p.demoFrame, true),
                0, 0x10400008, 0x02002021, Jump(p.streamClear, true), 0, Jump(end), 0, 0x24020005, Jump(end),
                0xA202FFFC, Jump(p.streamStop, true), 0, Jump(p.destroyActor, true), actor };
            // GetData(5) leases the tag as 0x85. Release future packets back to 5.
            // Clearing a late packet's tag byte in the loop delay slot frees space.
            std::memcpy(code.data() + 6, tail.data(), sizeof(tail));
        }
        return code;
    }

    inline bool Matches(std::span<const unsigned char> ram, uint32_t at, std::span<const uint32_t> code)
    {
        for (size_t i = 0; i < code.size(); ++i) {
            if (Word(ram, at + 4 * i) != code[i]) {
                return false;
            }
        }
        return true;
    }

    inline bool MatchesStream(std::span<const unsigned char> ram, const Profile & p, bool converted)
    {
        return Word(ram, StreamBranchAddress(p)) == (converted ? 0x14400024u : 0x14400022u)
            && Matches(ram, StreamCodeAddress(p), StreamCode(p, converted))
            && Matches(ram, p.streamTick, StreamTickCode(p, converted));
    }

    inline void PreflightStream(std::span<const unsigned char> ram, const Profile & p)
    {
        if (!MatchesStream(ram, p, false) && !MatchesStream(ram, p, true)) {
            throw std::runtime_error("PAL60 streamed-demo instructions conflict");
        }
    }

    inline constexpr unsigned PALSourceStep = 76046;
    inline constexpr unsigned NTSCSourceStep = 63371;

    inline void Convert(std::span<unsigned char> ram, const Profile & profile, unsigned char & palPacing,
        M2_EmuRTC & rtc, M2_EmuSPU & spu)
    {
        PreflightClock(ram, profile);
        PreflightStream(ram, profile);
        const bool original = palPacing == 1 && rtc.SourceStep == PALSourceStep && spu.FrameRateDenominator == 1200;
        const bool converted = palPacing == 0 && rtc.SourceStep == NTSCSourceStep && spu.FrameRateDenominator == 1000;
        if (!original && !converted) {
            throw std::runtime_error("PAL60 frontend/RTC/SPU timing conflicts");
        }

        const auto clock = ConvertedClock(profile);
        const auto stream = StreamCode(profile, true);
        const auto streamTick = StreamTickCode(profile, true);
        const uint32_t streamEnd = 0x14400024;
        std::memcpy(ram.data() + profile.clock, clock.data(), sizeof(clock));
        std::memcpy(ram.data() + StreamCodeAddress(profile), stream.data(), sizeof(stream));
        std::memcpy(ram.data() + StreamBranchAddress(profile), &streamEnd, sizeof(streamEnd));
        std::memcpy(ram.data() + profile.streamTick, streamTick.data(), streamTick.size() * sizeof(uint32_t));
        rtc.SourceStep = NTSCSourceStep;
        spu.FrameRateDenominator = 1000;
        palPacing = 0;
    }

    void Load();
    void OnBoot(M2_EmuR3000 *cpu);
} // namespace MGS1PAL60

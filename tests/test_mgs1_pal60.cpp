#include "mgs1_pal60.h"
#include "mgs1_first_person.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace MGS1PAL60;

static void Put(std::vector<unsigned char> &ram, size_t at, uint32_t value)
{
    assert(at + 4 <= ram.size());
    std::memcpy(ram.data() + at, &value, sizeof(value));
}

static void NativeWindow(std::vector<unsigned char> ram, const Profile *profile)
{
    ram.resize(0x210000, 0xA5);
    bool rejected = false;
    try { Find(ram); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
    assert(Find(std::span(ram).first(0x200000)) == profile);
}

static void Rejected(std::vector<unsigned char> ram, const Profile &p,
    unsigned char pacing = 1, unsigned step = PALSourceStep, int denominator = 1200)
{
    const auto original = ram;
    const auto originalPacing = pacing;
    M2_EmuRTC rtc{};
    M2_EmuSPU spu{};
    rtc.SourceStep = step;
    spu.FrameRateDenominator = denominator;
    bool rejected = false;
    try { Convert(ram, p, pacing, rtc, spu); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected && ram == original && pacing == originalPacing
        && rtc.SourceStep == step && spu.FrameRateDenominator == denominator);
}

static void MovieClock(const Profile &p)
{
    const auto original = MovieClockCode(p, false), converted = MovieClockCode(p, true);
    const auto bytes = original.size() * sizeof(uint32_t);
    constexpr size_t clock = 0xC5C48, cached = 0xC98C8;
    std::vector<unsigned char> ram(0x200000);
    std::memcpy(ram.data() + clock, original.data(), bytes);
    std::memcpy(ram.data() + cached, original.data(), bytes);
    const auto baseline = ram;
    auto expected = ram;
    std::memcpy(expected.data() + clock, converted.data(), bytes);
    for (const auto pc : {uint32_t(clock - 0x800), uint32_t(clock), uint32_t(clock + 0x800),
        uint32_t(0x80000000 | clock), uint32_t(0xA0000000 | clock)}) {
        ram = baseline;
        assert(ConvertMovieClock(ram, p, pc) == clock);
        assert(ram == expected);
        assert(ConvertMovieClock(ram, p, pc) == clock && ram == expected);
    }
    const auto reject = [&](std::vector<unsigned char> data, uint32_t pc) {
        const auto before = data;
        bool rejected = false;
        try { ConvertMovieClock(data, p, pc); }
        catch (const std::runtime_error &) { rejected = true; }
        assert(rejected && data == before);
    };
    for (size_t i = 0; i < original.size(); ++i) {
        ram = baseline;
        Put(ram, clock + 4 * i, original[i] ^ 1);
        reject(ram, clock);
        ram = expected;
        Put(ram, clock + 4 * i, converted[i] ^ 1);
        reject(ram, clock);
    }
    for (size_t i = 0; i < original.size(); ++i) {
        if (original[i] == converted[i]) continue;
        ram = baseline;
        Put(ram, clock + 4 * i, converted[i]);
        reject(ram, clock);
    }
    ram = baseline;
    std::memcpy(ram.data() + clock + 0x400, original.data(), bytes);
    reject(ram, clock);
    reject(std::vector<unsigned char>(0x200000), clock);
    reject(baseline, 0x200000);
    reject(baseline, clock + 1);
    ram = expected;
    std::memcpy(ram.data() + clock, original.data(), bytes);
    assert(ConvertMovieClock(ram, p, clock) == clock && ram == expected);
}

static void Check(const Profile &p, std::vector<unsigned char> ram, std::ostream *plans)
{
    assert(Find(ram) == &p);
    const auto original = ram;
    unsigned char pacing = 1;
    M2_EmuRTC rtc{};
    M2_EmuSPU spu{};
    rtc.SourceStep = PALSourceStep;
    spu.FrameRateDenominator = 1200;
    rtc.Count[0] = 1234567;
    spu.FrameRemainder = 17;
    Convert(ram, p, pacing, rtc, spu);
    assert(pacing == 0 && rtc.SourceStep == NTSCSourceStep && spu.FrameRateDenominator == 1000);
    assert(rtc.Count[0] == 1234567 && spu.FrameRemainder == 17);
    auto expected = original;
    const auto code = ConvertedClock(p);
    const auto stream = StreamCode(p, true);
    const auto streamTick = StreamTickCode(p, true);
    std::memcpy(expected.data() + p.clock, code.data(), sizeof(code));
    std::memcpy(expected.data() + StreamCodeAddress(p), stream.data(), sizeof(stream));
    Put(expected, StreamBranchAddress(p), 0x14400024);
    std::memcpy(expected.data() + p.streamTick, streamTick.data(), streamTick.size() * sizeof(uint32_t));
    assert(ram == expected);
    Convert(ram, p, pacing, rtc, spu);
    assert(ram == expected);
    ram = original;
    Convert(ram, p, pacing, rtc, spu);
    assert(ram == expected); // A native machine reload recopies the original image.
    for (size_t i = 0; i < code.size(); ++i) {
        ram = original;
        Put(ram, p.clock + 4 * i, Word(ram, p.clock + 4 * i) ^ 1);
        Rejected(ram, p);
    }
    for (size_t i = 0; i < stream.size(); ++i) {
        ram = original;
        Put(ram, StreamCodeAddress(p) + 4 * i, Word(ram, StreamCodeAddress(p) + 4 * i) ^ 1);
        Rejected(ram, p);
        ram = expected;
        Put(ram, StreamCodeAddress(p) + 4 * i, Word(ram, StreamCodeAddress(p) + 4 * i) ^ 1);
        Rejected(ram, p, 0, NTSCSourceStep, 1000);
    }
    for (size_t i = 0; i < streamTick.size(); ++i) {
        ram = original;
        Put(ram, p.streamTick + 4 * i, Word(ram, p.streamTick + 4 * i) ^ 1);
        Rejected(ram, p);
        ram = expected;
        Put(ram, p.streamTick + 4 * i, Word(ram, p.streamTick + 4 * i) ^ 1);
        Rejected(ram, p, 0, NTSCSourceStep, 1000);
    }
    for (size_t at : {size_t(p.clock - 4), size_t(p.timeActor), size_t(p.timeActor + 12),
        size_t(p.timeActor + 16), size_t(p.timeActor + 20), size_t(StreamBranchAddress(p))}) {
        ram = original;
        Put(ram, at, Word(ram, at) ^ 1);
        Rejected(ram, p);
    }
    Rejected(original, p, 1, PALSourceStep, 1000);
    Rejected(original, p, 1, NTSCSourceStep, 1200);
    Rejected(original, p, 1, 0, 1200);
    Rejected(original, p, 0);
    Rejected(original, p, 2);
    ram = original;
    Put(ram, p.clock, code.front());
    Rejected(ram, p);
    ram = original;
    Put(ram, StreamBranchAddress(p), 0x14400024);
    Rejected(ram, p);
    if (plans) {
        const uint32_t gp = static_cast<uint32_t>(0x800B0000 + static_cast<int16_t>(p.passage) - p.passageGP);
        *plans << "{\"region\":\"" << p.region << "\",\"clock\":" << p.clock
            << ",\"gp\":" << gp << ",\"total\":" << p.total << ",\"passage\":" << p.passageGP
            << ",\"hours\":" << (0xB0000 + p.hours) << ",\"seconds\":" << (0xB0000 + p.seconds)
            << ",\"pacing\":" << unsigned(pacing) << ",\"rtc_step\":" << rtc.SourceStep
            << ",\"spu_denominator\":" << spu.FrameRateDenominator << ",\"code\":[";
        for (size_t i = 0; i < code.size(); ++i) *plans << (i ? "," : "") << code[i];
        *plans << "],\"stream_actor\":" << p.streamActor << ",\"stream_code\":[";
        for (size_t i = 0; i < stream.size(); ++i) *plans << (i ? "," : "") << stream[i];
        *plans << "],\"stream_tick\":" << p.streamTick << ",\"stream_tick_code\":[";
        for (size_t i = 0; i < streamTick.size(); ++i) *plans << (i ? "," : "") << streamTick[i];
        const auto movie = MovieClockCode(p, true);
        *plans << "],\"movie_flag_address\":" << MovieFlagAddress
            << ",\"credits_movie\":" << p.creditsMovie << ",\"movie_clock_code\":[";
        for (size_t i = 0; i < movie.size(); ++i) *plans << (i ? "," : "") << movie[i];
        *plans << "]}";
    }
}

static void FirstPersonInterop(const Profile &p, const std::vector<unsigned char> &original)
{
    auto first = original, second = original;
    assert(MGS1FirstPerson::Install(first, true));
    for (auto *ram : {&first, &second}) {
        M2_EmuRTC rtc{};
        M2_EmuSPU spu{};
        unsigned char pacing = 1;
        rtc.SourceStep = PALSourceStep;
        spu.FrameRateDenominator = 1200;
        Convert(*ram, p, pacing, rtc, spu);
    }
    assert(MGS1FirstPerson::Install(second, true));
    assert(first == second);
    assert(MGS1FirstPerson::Install(first, true)->alreadyInstalled);
}

int main(int argc, char **argv)
{
    std::ofstream plans;
    if (argc > 2) {
        plans.open(argv[2]);
        assert(plans);
        plans << "[";
    }
    for (const auto &p : Profiles) {
        MovieClock(p);
        std::vector<unsigned char> ram(0x200000);
        Put(ram, 0x10000, p.checksum);
        const auto code = OriginalClock(p);
        std::memcpy(ram.data() + p.clock, code.data(), sizeof(code));
        Put(ram, p.clock - 4, 0x1440001E);
        Put(ram, p.timeActor, 0x8F840050);
        Put(ram, p.timeActor + 12, 0xAF820050);
        Put(ram, p.timeActor + 16, 0x00441023);
        Put(ram, p.timeActor + 20, 0xAF820000u | p.passageGP);
        const auto stream = StreamCode(p, false);
        std::memcpy(ram.data() + StreamCodeAddress(p), stream.data(), sizeof(stream));
        Put(ram, StreamBranchAddress(p), 0x14400022);
        const auto streamTick = StreamTickCode(p, false);
        std::memcpy(ram.data() + p.streamTick, streamTick.data(), streamTick.size() * sizeof(uint32_t));
        Check(p, ram, nullptr);
        NativeWindow(ram, &p);
        if (argc > 1) {
            std::ifstream input(std::filesystem::path(argv[1]) / ("mgs_r3000_" + std::string(p.region) + ".bin"),
                std::ios::binary);
            assert(input);
            ram.assign(std::istreambuf_iterator<char>(input), {});
            NativeWindow(ram, &p);
            if (!IsSpecialMissions(p)) FirstPersonInterop(p, ram); // First-person is main-game only.
            if (plans.is_open() && &p != &Profiles.front()) plans << ",";
            Check(p, std::move(ram), plans.is_open() ? &plans : nullptr);
        }
        std::cout << p.region << ": clock/stream/movie/timing atomic conversion, conflicts and reload passed.\n";
    }
    if (plans.is_open()) plans << "]\n";
    if (argc > 1) {
        for (const auto *region : {"us", "int", "jp", "vr_us", "vr_jp"}) {
            std::ifstream input(std::filesystem::path(argv[1]) / ("mgs_r3000_" + std::string(region) + ".bin"),
                std::ios::binary);
            assert(input);
            const std::vector<unsigned char> ram((std::istreambuf_iterator<char>(input)), {});
            assert(!Find(ram));
            NativeWindow(ram, nullptr);
        }
    }
    std::cout << "PAL60: only the five PAL story images and PAL Special Missions are eligible.\n";
}

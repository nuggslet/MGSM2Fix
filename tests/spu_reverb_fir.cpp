#include "psx_reverb_fir.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

constexpr bool CheckImpulse()
{
    PSXReverbFIR filter;
    for (size_t sample = 0; sample < 80; ++sample)
    {
        filter.Push({ sample == 0 ? 32768 : 0, 0 });
        const auto output = filter.Read();
        if (output[0] != (sample < filter.Coefficients.size() ? filter.Coefficients[sample] : 0)
            || output[1] != 0) return false;
    }
    return true;
}

constexpr bool CheckGain()
{
    PSXReverbFIR input;
    PSXReverbFIR output;
    for (int sample = 0; sample < 160; ++sample)
    {
        input.Push({ 10000, -10000 });
        output.Push(sample % 2 == 0 ? PSXReverbFIR::Stereo{ 10000, -10000 } : PSXReverbFIR::Stereo{});
        if (sample >= 40)
        {
            const auto downsampled = input.Read();
            const auto upsampled = output.Read(2);
            if (downsampled[0] < 9998 || downsampled[0] > 10000 || downsampled[1] < -10000 || downsampled[1] > -9998
                || upsampled[0] < 9998 || upsampled[0] > 10000 || upsampled[1] < -10000 || upsampled[1] > -9998) return false;
        }
    }
    return true;
}

static_assert(CheckImpulse());
static_assert(CheckGain());

double MeasureGain(double frequency)
{
    PSXReverbFIR filter;
    double inputEnergy = 0;
    double outputEnergy = 0;
    for (int sample = 0; sample < 44100; ++sample)
    {
        const int value = static_cast<int>(16000 * std::sin(6.283185307179586 * frequency * sample / 44100));
        filter.Push({ value, 0 });
        if (sample >= 100 && sample % 2 == 0)
        {
            inputEnergy += static_cast<double>(value) * value;
            const auto output = filter.Read();
            outputEnergy += static_cast<double>(output[0]) * output[0];
        }
    }
    return 10 * std::log10(outputEnergy / inputEnergy);
}

std::vector<PSXReverbFIR::Stereo> RenderChunks(const std::vector<unsigned> &chunks, unsigned initialPhase)
{
    PSXReverbResampler resampler;
    std::vector<PSXReverbFIR::Stereo> output;
    unsigned phase = initialPhase;
    unsigned stepCount = 0;
    unsigned total = 0;
    for (unsigned chunk : chunks)
        for (unsigned index = 0; index < chunk; ++index, ++phase, ++total)
        {
            const PSXReverbFIR::Stereo input = { static_cast<int32_t>(total * 17 % 32768), -static_cast<int32_t>(total * 29 % 32768) };
            output.push_back(resampler.Process(input, (phase & 1) == 0,
                [&stepCount](PSXReverbFIR::Stereo filtered) { ++stepCount; return filtered; }));
        }
    assert(stepCount == (total + ((initialPhase & 1) == 0 ? 1 : 0)) / 2);
    return output;
}

void CheckResampler()
{
    for (unsigned initialPhase : { 0u, 1u, 0xFFFFFFFEu })
    {
        assert(RenderChunks({ 4744 }, initialPhase) == RenderChunks({ 735, 735, 1103, 0, 735, 736, 700 }, initialPhase));
        assert(RenderChunks({ 4410 }, initialPhase) == RenderChunks({ 882, 882, 882, 882, 882 }, initialPhase));
        assert(RenderChunks({ 4410 }, initialPhase) == RenderChunks({ 735, 735, 735, 735, 735, 735 }, initialPhase));
        assert(RenderChunks({ 2941 }, initialPhase) == RenderChunks({ 0, 1, 734, 735, 736, 735 }, initialPhase));
    }
    for (unsigned initialPhase : { 0u, 1u })
    {
        PSXReverbResampler resampler;
        for (unsigned sample = 0; sample < 200; ++sample)
        {
            const auto output = resampler.Process({ 10000, -10000 }, ((sample + initialPhase) & 1) == 0,
                [](PSXReverbFIR::Stereo input) { return input; });
            if (sample > 100)
            {
                assert(output[0] >= 9996 && output[0] <= 10000);
                assert(output[1] >= -10000 && output[1] <= -9996);
            }
        }
        resampler = {};
        for (unsigned sample = 0; sample < 100; ++sample)
            assert((resampler.Process({}, ((sample + initialPhase) & 1) == 0,
                [](PSXReverbFIR::Stereo input) { return input; }) == PSXReverbFIR::Stereo{}));
    }
}

int main()
{
    CheckResampler();
    const double passband = MeasureGain(1000);
    const double stopband = MeasureGain(16000);
    assert(std::abs(passband) < 0.1);
    assert(stopband < -50);
    PSXReverbFIR chunked;
    assert((chunked.Read() == PSXReverbFIR::Stereo{}));
    for (int index = 0; index < 80; ++index)
        chunked.Push({ INT32_MAX, INT32_MIN });
    const auto large = chunked.Read();
    assert(large[0] > 2147000000 && large[1] < -2147000000);
    std::cout << "FIR tests passed: impulse, DC/2x gain, stereo isolation, NTSC/PAL/partial-frame streaming, phase wrap/reset, wide accumulation.\n"
              << "1 kHz gain: " << passband << " dB; 16 kHz rejection: " << stopband << " dB\n";
}
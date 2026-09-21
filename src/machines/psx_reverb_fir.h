#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

class PSXReverbFIR
{
public:
    using Stereo = std::array<int32_t, 2>;

    static constexpr std::array<int32_t, 39> Coefficients = {
        -1, 0, 2,
        0, -10, 0,
        35, 0, -103,
        0, 266, 0,
        -616, 0, 1332,
        0, -2960, 0,
        10246, 16384, 10246,
        0, -2960, 0,
        1332, 0, -616,
        0, 266, 0,
        -103, 0, 35,
        0, -10, 0,
        2, 0, -1
    };

    constexpr void Push(Stereo sample)
    {
        History[Position] = sample;
        Position = (Position + 1) % History.size();
    }

    constexpr Stereo Read(int gain = 1) const
    {
        std::array<int64_t, 2> sum = {};
        size_t position = Position;

        for (size_t tap = 0; tap < Coefficients.size(); ++tap)
        {
            position = (position + History.size() - 1) % History.size();
            for (size_t channel = 0; channel < 2; ++channel)
                sum[channel] += static_cast<int64_t>(History[position][channel]) * Coefficients[tap];
        }

        Stereo result = {};
        for (size_t channel = 0; channel < 2; ++channel)
        {
            const int64_t value = (sum[channel] * gain) >> 15;
            result[channel] = static_cast<int32_t>(value < std::numeric_limits<int32_t>::min()
                ? std::numeric_limits<int32_t>::min() : value > std::numeric_limits<int32_t>::max()
                ? std::numeric_limits<int32_t>::max() : value);
        }

        return result;
    }

private:
    std::array<Stereo, Coefficients.size()> History = {};
    size_t Position = 0;
};

class PSXReverbResampler
{
public:
    template<typename ReverbStep>
    PSXReverbFIR::Stereo Process(PSXReverbFIR::Stereo input, bool reverbTick, ReverbStep && step)
    {
        Input.Push(input);
        Output.Push(reverbTick ? step(Input.Read()) : PSXReverbFIR::Stereo {});
        return Output.Read(2);
    }

private:
    PSXReverbFIR Input;
    PSXReverbFIR Output;
};

#pragma once

#include "mgs1_freecam_camera.h"

struct M2_EmuR3000;

struct MGS1GuestContext
{
    M2_EmuR3000 *cpu;
    std::span<unsigned char> ram;
    MGS1FreecamCamera::Pipeline pipeline;

    static MGS1GuestContext Find(M2_EmuR3000 *cpu);
};

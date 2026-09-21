#pragma once

struct M2_EmuR3000;
struct M2_EmuPSX;

namespace MGS1Session
{
    void Load();
    void Initialize(M2_EmuR3000 *cpu);
    void OnCounter(M2_EmuR3000 *cpu);
    void Remove(M2_EmuPSX *machine);
} // namespace MGS1Session

#pragma once
#include <cstdint>

struct M2_EmuR3000;
struct M2_EmuPSX;

namespace MGS1RenderCapture
{
    void Load();
    void OnCounter(M2_EmuR3000 *cpu);
    void BeforeHAL(void **arguments);
    uintptr_t PolygonEntry();
    uintptr_t LineEntry();
} // namespace MGS1RenderCapture

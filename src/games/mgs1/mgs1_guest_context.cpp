#include "mgs1_guest_context.h"
#include "m2/psx.h"

MGS1GuestContext MGS1GuestContext::Find(M2_EmuR3000 *cpu)
{
    if (!cpu || !cpu->BufferDRAM || cpu->OffsetDRAM || cpu->SizeDRAM > 4 * 1024 * 1024) {
        throw std::runtime_error("unsupported guest RAM backing");
    }
    const auto ram = std::span(cpu->BufferDRAM, cpu->SizeDRAM);
    const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
    if (!pipeline) {
        throw std::runtime_error("world render boundary was not recognized");
    }
    return { cpu, ram, *pipeline };
}

#include "psx_reverb.h"
#include "m2fix.h"

#ifdef _WIN64
void PSXReverb::SPUAfterRender(safetyhook::Context &ctx)
{
    auto *spu = reinterpret_cast<M2_EmuSPU *>(ctx.rbx);
    if (!(spu->Regs[0x1AA / 2] & 0x80) || !spu->MemoryRAM || spu->OutputSize < 0)
    {
        FIR = {};
        return;
    }
    if (spu->OutputSize > spu->FrameSize || spu->FrameSize > Reverb.MaxFrameSize)
    {
        FIR = {};
        return;
    }

    const unsigned short base = spu->Regs[0x1A2 / 2];
    const unsigned words = (0x80000 - 8 * base) / 2;

    bool reset = FIR.Owner != spu || FIR.RAM != spu->MemoryRAM || FIR.Base != base;
    reset |= FIR.ExpectedPhase != spu->ReverbPhase || FIR.ExpectedPosition != spu->ReverbPosition;
    if (reset) FIR.Resampler = {};

    FIR.Owner = spu;
    FIR.RAM = spu->MemoryRAM;
    FIR.Base = base;

    spu->ReverbRAM = reinterpret_cast<short *>(spu->MemoryRAM + 4 * base);
    spu->ReverbRAMSize = words;

    for (int sample = 0; sample < spu->OutputSize; ++sample)
    {
        const auto wet = FIR.Resampler.Process(
            {
                spu->ReverbBuffer[2 * sample],
                spu->ReverbBuffer[2 * sample + 1]
            },
            (spu->ReverbPhase & 1) == 0,
            [spu, words](PSXReverbFIR::Stereo input) {
                spu->ReverbInput[0] = input[0];
                spu->ReverbInput[1] = input[1];

                Reverb.ReverbStep(spu);
                spu->ReverbPosition = (spu->ReverbPosition + 1) % words;
                return PSXReverbFIR::Stereo {
                    spu->ReverbOutput[0],
                    spu->ReverbOutput[1]
                };
            });

        ++spu->ReverbPhase;
        for (size_t channel = 0; channel < 2; ++channel) {
            spu->VoiceBuffer[2 * sample + channel] += wet[channel];
        }
    }

    FIR.ExpectedPhase = spu->ReverbPhase;
    FIR.ExpectedPosition = spu->ReverbPosition;

    if (Reverb.RestoreControlPointer) {
        ctx.rbp = reinterpret_cast<uintptr_t>(&spu->Regs[0x1AA / 2]);
    }
    ctx.rip = Reverb.AfterReverbResumeAddress;
}

void PSXReverb::Load()
{
    if (Reverb.Active) return;

    auto &hooks = M2Hook::GetInstance();
    uintptr_t afterRender = 0;
    uintptr_t afterReverb = 0;

    // Both sites sit in SPU::EndFrame: after the voice render call, at the
    // reverb-enable test; and after the reverb loop, at the next stage.
    switch (M2Fix::Game())
    {
        case M2FixGame::MGS1:
        {
            afterRender = hooks.Find(
                "8B 53 70 48 8B CB E8 ?? ?? ?? ?? F6 83 3E 02 00 "
                "00 80 0F 84",
                11, "[PSX] SPU::AfterRender"
            );
            afterReverb = hooks.Find(
                "3B 73 74 7C ?? 48 83 7B 20 00 48 8B 7B 40 0F 84",
                5, "[PSX] SPU::AfterReverb"
            );

            Reverb.MaxFrameSize = 882;
            Reverb.RestoreControlPointer = false;
            break;
        }

        case M2FixGame::MGS1in4:
        {
            afterRender = hooks.Find(
                "8B 53 70 48 8B CB E8 ?? ?? ?? ?? 48 8D AB 3E 02 "
                "00 00 F6 45 00 80 0F 84",
                11, "[PSX] SPU::AfterRender"
            );
            afterReverb = hooks.Find(
                "3B 73 74 7C ?? 48 8D AB 3E 02 00 00 48 83 7B 20 "
                "00 48 8D 73 40 48 8B 3E 0F 84",
                12, "[PSX] SPU::AfterReverb"
            );

            Reverb.MaxFrameSize = 1103;
            Reverb.RestoreControlPointer = true;
            break;
        }

        default: return;
    }

    const auto reverb = hooks.Find(
        "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 "
        "89 7C 24 20 41 54 41 55 41 56 41 57 44 0F BF 89",
        0, "[PSX] SPU::ReverbStep"
    );

    if (!reverb || !afterRender || !afterReverb) return;
    if (afterReverb <= afterRender || afterReverb - afterRender > 0x200) {
        spdlog::warn("[PSX] [SPU] Reverb resampling filter unavailable: hook sites are not in the same frame step.");
        return;
    }

    Reverb.AfterReverbResumeAddress = afterReverb;
    Reverb.ReverbStep = reinterpret_cast<void (*)(M2_EmuSPU *)>(reverb);

    if (hooks.MidHook(
        reinterpret_cast<void *>(afterRender),
        SPUAfterRender, "[PSX] SPU::AfterRender")
    ) {
        Reverb.Active = true;
        spdlog::info("[PSX] [SPU] Reverb resampling filter enabled.");
    }
}
#else
void PSXReverb::Load()
{
}
#endif

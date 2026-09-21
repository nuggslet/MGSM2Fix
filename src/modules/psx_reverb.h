#pragma once

#include "m2fixbase.h"
#include "m2/psx.h"
#include "psx_reverb_fir.h"

class PSXReverb : public M2FixBase
{
public:
    static PSXReverb & GetInstance()
    {
        static PSXReverb instance;
        return instance;
    }

    static void LoadInstance()
    {
        GetInstance().Load();
    }

    virtual void Load() override;

private:
    struct ReverbState
    {
        bool Active = false;
        void (*ReverbStep)(M2_EmuSPU *) = nullptr;
        uintptr_t AfterReverbResumeAddress = 0;
        int MaxFrameSize = 0;
        bool RestoreControlPointer = false;
    };

    struct FIRState
    {
        PSXReverbResampler Resampler;
        M2_EmuSPU *Owner = nullptr;
        unsigned short *RAM = nullptr;
        unsigned short Base = 0;
        unsigned ExpectedPhase = 0;
        unsigned ExpectedPosition = 0;
    };

    static inline ReverbState Reverb;
    static inline FIRState FIR;
#ifdef _WIN64
    static void SPUAfterRender(safetyhook::Context &ctx);
#endif
};
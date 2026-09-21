#pragma once

#include <cstddef>

typedef int (*PSXFUNCTION)(struct M2_EmuR3000 *cpu, int cycle, unsigned int address);

typedef union
{
    struct { unsigned char l, h, h2, h3; } b;
    struct { unsigned short l, h; } w;
    struct { char l, h, h2, h3; } sb;
    struct { short l, h; } sw;

    unsigned int d;
    int sd;
} PSXVALUE;

typedef struct M2_EmuPSX {
    struct M2_MethodsPSX *Methods;
    void *Components;
    void *Archive;
    uintptr_t *ImageBIOS;
    uintptr_t *ImageDRAM;
    void *MemoryDRAM;
    void *MemoryTCM;
    struct M2_EmuBusPSX *Bus;
    struct M2_EmuR3000 *DevR3000;
    struct M2_EmuCDROM *DevCDROM;
    struct M2_EmuDMAC *DevDMAC;
    struct M2_EmuGPU *DevGPU;
    struct M2_EmuINTC *DevINTC;
    struct M2_EmuMDEC *DevMDEC;
    struct M2_EmuRTC *DevRTC;
    struct M2_EmuSIO *DevSIO;
    struct M2_EmuSPU *DevSPU;
    union {
        struct {
            // No more, but space for up to 16.
            unsigned char Wide;
            unsigned char HighP;
            unsigned char _Reserved2[6];
            unsigned char MovieNo;
        } DipSwitch;
        unsigned char DipSwitches[16]; // "InfoIntegers".
    };
} M2_EmuPSX;

typedef struct M2_MethodsPSX {
    void (*Destroy)     (struct M2_EmuPSX *machine);
    void (*_Stub)       (struct M2_EmuPSX *machine);
    void (*Reload)      (struct M2_EmuPSX *machine, void *param);
    void (*Command)     (struct M2_EmuPSX *machine, int cmd, void *param);
    void (*Update)      (struct M2_EmuPSX *machine, int op);
} M2_MethodsPSX;

typedef struct M2_EmuBusPSX {
    unsigned char  (_cdecl *Read8)  (struct M2_EmuPSX *psx, unsigned int address);
    void           (_cdecl *Write8) (struct M2_EmuPSX *psx, unsigned int address, unsigned char value);
    unsigned short (_cdecl *Read16) (struct M2_EmuPSX *psx, unsigned int address);
    void           (_cdecl *Write16)(struct M2_EmuPSX *psx, unsigned int address, unsigned short value);
    unsigned int   (_cdecl *Read32) (struct M2_EmuPSX *psx, unsigned int address);
    void           (_cdecl *Write32)(struct M2_EmuPSX *psx, unsigned int address, unsigned int value);
    uintptr_t _Spare[2];
    struct M2_EmuPSX *Machine;
} M2_EmuBusPSX;

typedef struct M2_EmuCoprocGTE {
    unsigned int RegData[32];
    unsigned int RegCtrl[32];
    unsigned int Instruction;
    int (*Command)(struct M2_EmuCoprocGTE *gte, int id);
    int (*Result) (struct M2_EmuCoprocGTE *gte, int id);
} M2_EmuCoprocGTE;

typedef struct M2_EmuR3000 {
    struct M2_MethodsR3000 *Methods;
    void *Components;
    struct M2_EmuBusPSX *Bus;
    struct M2_EmuINTC *DevINTC;
    struct M2_EmuCoprocGTE *CoprocGTE;
    PSXFUNCTION *Segment; // The main/non-accelerated segment.
    int            (*Execute)(struct M2_EmuR3000 *cpu, int cycle, unsigned int address);
    unsigned char  (*Read8)  (struct M2_EmuR3000 *cpu, unsigned int address);
    unsigned short (*Read16) (struct M2_EmuR3000 *cpu, unsigned int address);
    unsigned int   (*Read32) (struct M2_EmuR3000 *cpu, unsigned int address);
    void           (*Write8) (struct M2_EmuR3000 *cpu, unsigned int address, unsigned char value);
    void           (*Write16)(struct M2_EmuR3000 *cpu, unsigned int address, unsigned short value);
    void           (*Write32)(struct M2_EmuR3000 *cpu, unsigned int address, unsigned int value);
    unsigned int Accelerator;
    int            (*Step)   (struct M2_EmuR3000 *cpu, int cycle, unsigned int address);
    unsigned int Cycle;
    unsigned int _Spare; // Unused, leaks uninitialised memory.
    unsigned int Target;
    unsigned int Instruction;
    unsigned int State;
    unsigned int Hi;
    unsigned int Lo;
    unsigned int PC0;
    unsigned int PC1;
    unsigned int Reg[32];
    unsigned int SR;
    unsigned int Cause;
    unsigned int EPC;
    unsigned int OffsetDRAM;
    unsigned int SizeDRAM;
    unsigned char *BufferDRAM;
    PSXFUNCTION *Segments[0x80000000 / 0x80000];
    void *MemoryVRAM; // What the fuck?
    unsigned int Cycles;
} M2_EmuR3000;

typedef struct M2_EmuR3000_MGS1in4 {
    struct M2_EmuR3000 CPU;
    int *ErrorStatus;
} M2_EmuR3000_MGS1in4;

typedef struct M2_MethodsR3000 {
    void (*Destroy)(struct M2_EmuR3000 *cpu);
    void (*_Stub)  (struct M2_EmuR3000 *cpu);
    void (*Reload) (struct M2_EmuR3000 *cpu);
    void (*Boot)   (struct M2_EmuR3000 *cpu, int op);
    void (*Command)(struct M2_EmuR3000 *cpu, int cmd, void *param);
    void (*Dump)   (struct M2_EmuR3000 *cpu);
    void (*Error)  (struct M2_EmuR3000 *cpu);
} M2_MethodsR3000;

typedef struct M2_EmuGPU {
    void *Methods;
    void *Components;
    unsigned short *MemoryVRAM;
    unsigned int VideoMode;
    unsigned int SceneMode;
    unsigned int State;
    unsigned int Status;
    int Result;
    unsigned int FIFO[16];
    unsigned int OffsetFIFO;
    unsigned short Operation[6];
    unsigned int ScreenAreaVRAM;
    unsigned int ScreenRangeW;
    unsigned int ScreenRangeH;
    void *Device;
    unsigned int _80[23];
    struct M2_SceneGPU *Scene;
    unsigned int _E0[2];
    unsigned short BufferVRAM[0x100000];
    unsigned int OffsetVRAM;
} M2_EmuGPU;

typedef struct M2_VertexGPU {
    unsigned int ColorAndControl;
    short X, Y;
    unsigned int TexCoord;
    unsigned int Clut;
} M2_VertexGPU;

typedef struct M2_VertexGPU_MGS1 {
    unsigned int ColorAndControl;
    short X, Y, Perspective;
    unsigned short Clut;
    short U, V;
    unsigned int TextureRange;
} M2_VertexGPU_MGS1;

typedef struct M2_BufferGPU_MGS1 {
    void *Data;
    size_t Capacity;
    unsigned int Length;
} M2_BufferGPU_MGS1;

typedef struct M2_RenderCommandStorage_MGS1 {
    uintptr_t _00[3];
    unsigned int *Commands;
    unsigned int _20;
    unsigned int WordCount;
} M2_RenderCommandStorage_MGS1;

typedef struct M2_RenderExecution_MGS1 {
    void *Resources;
    struct M2_RenderCommandStorage_MGS1 *Storage;
} M2_RenderExecution_MGS1;

typedef struct M2_SceneGPU_MGS1 {
    unsigned int Type;
    struct M2_BufferGPU_MGS1 *CommandBuffer;
    struct M2_BufferGPU_MGS1 *AuxiliaryBuffer;
    struct M2_BufferGPU_MGS1 *VertexBuffer;
    unsigned short DrawMode;
    unsigned short _22;
    unsigned int TextureWindow;
    unsigned int DrawTopLeft;
    unsigned int DrawBottomRight;
    unsigned int DrawOffset;
    unsigned int MaskControl;
    int RenderOriginX;
    int RenderOriginY;
    int RenderWidth;
    int RenderHeight;
    int DisplayOriginX;
    int DisplayOriginY;
    int DisplayWidth;
    int DisplayHeight;
    int PreviousOriginX;
    int PreviousOriginY;
    int PreviousWidth;
    int PreviousHeight;
    unsigned int PipelineIndex;
    unsigned int TextureState;
    unsigned int _70;
    unsigned int PipelineDirty;
    unsigned int TextureDirty;
    unsigned int AreaDirty;
    unsigned int _80[3];
    unsigned int BatchStartVertex;
    unsigned int _90;
    void *HAL;
    unsigned int _A0[8];
} M2_SceneGPU_MGS1;

typedef struct M2_EmuGPU_MGS1 {
    void *Methods;
    void *Components;
    unsigned short *MemoryVRAM;
    unsigned int VideoMode;
    unsigned int SceneMode;
    unsigned int State;
    unsigned int Status;
    int Result;
    unsigned int FIFO[16];
    unsigned int FIFOWritePosition;
    unsigned short TransferLeft;
    unsigned short TransferRight;
    unsigned short TransferY;
    unsigned short TransferBottom;
    unsigned short TransferX;
    unsigned short _7A;
    unsigned int ScreenAreaVRAM;
    unsigned int ScreenRangeW;
    unsigned int ScreenRangeH;
    void *Device;
    struct M2_SceneGPU_MGS1 *Scene;
    unsigned short TransferBuffer[0x100000];
    unsigned int TransferBufferPosition;
} M2_EmuGPU_MGS1;

typedef struct M2_SceneGPU {
    unsigned int Type;
    unsigned int *CommandBuffer;
    unsigned int CommandWritePosition;
    struct M2_VertexGPU *VertexBuffer;
    unsigned int VertexWritePosition;
    unsigned int _14[34];
    unsigned int TextureWindow;
    unsigned short DrawMode;
    unsigned short _A2[5];
    unsigned int DrawPosition;
    unsigned int DrawTopLeft;
    unsigned int DrawBottomRight;
    unsigned int DrawOffset;
    unsigned int _BC;
    unsigned int DrawOffsetDirty;
    unsigned int DrawAreaDirty;
    unsigned int _C8[20];
    void *Buffer;
    unsigned int _11C[3];
    unsigned int VideoMode;
    unsigned int _12C[2];
    unsigned int MaskBit;
    unsigned int _138;
} M2_SceneGPU;

typedef struct M2_SceneGPU_MGS1in4 {
    unsigned int Type;
    unsigned int *CommandBuffer;
    unsigned int CommandWritePosition;
    struct M2_VertexGPU *VertexBuffer;
    unsigned int VertexWritePosition;
    unsigned int BatchStartVertex;
    unsigned int RepackedTextureKeys[32];
    unsigned int RepackedTextureCount;
    unsigned int TextureWindow;
    unsigned short DrawMode;
    unsigned short _B2;
    unsigned int TextureState;
    unsigned int BlendMode;
    unsigned int RenderOrigin;
    unsigned int DrawTopLeft;
    unsigned int DrawBottomRight;
    unsigned int DrawOffset;
    unsigned int TextureUploadPending;
    unsigned int DrawOffsetDirty;
    unsigned int DrawAreaDirty;
    float WorldViewProjection[16];
    unsigned int _118[4];
    void *TransformBuffer;
    unsigned int TransformCount;
    unsigned int MaskControl;
    unsigned int _138[2];
} M2_SceneGPU_MGS1in4;

typedef struct M2_EmuGPU_MGS1in4 {
    void *Methods;
    void *Components;
    unsigned short *MemoryVRAM;
    unsigned int VideoMode;
    unsigned int SceneMode;
    unsigned int State;
    unsigned int Status;
    int Result;
    unsigned int FIFO[16];
    unsigned int FIFOWritePosition;
    unsigned short TransferLeft;
    unsigned short TransferRight;
    unsigned short TransferY;
    unsigned short TransferBottom;
    unsigned short TransferX;
    unsigned short _7A;
    unsigned int ScreenAreaVRAM;
    unsigned int ScreenRangeW;
    unsigned int ScreenRangeH;
    void *Device;
    unsigned int _90[40];
    struct M2_SceneGPU_MGS1in4 *Scene;
    unsigned int SceneResetPending;
    unsigned int DirtyVRAMBandMask;
    unsigned short TransferBuffer[0x100000];
    unsigned int TransferBufferPosition;
} M2_EmuGPU_MGS1in4;

typedef struct M2_SourceRTC {
    unsigned int Kind;
    void *Callback;
    void *Context;
} M2_SourceRTC;

typedef struct M2_EmuRTC {
    void *Methods;
    void *Components;
    unsigned int RefCount;
    struct M2_EmuR3000 *DevR3000;
    struct M2_EmuGPU *DevGPU;
    struct M2_EmuINTC *DevINTC;
    struct M2_SourceRTC Sources[16];
    unsigned short SourceNext[16];
    unsigned short SourceHeads[4];
    unsigned int SourcePeriod[16];
    unsigned int Count[16];
    unsigned short Regs[12];
    unsigned short OverclockRatio[2];
    unsigned int Tick;
    unsigned int SourceStep; // Nanoseconds per emulated scanline.
} M2_EmuRTC;

typedef struct M2_MethodsSPU {
    void (*Destroy)(struct M2_EmuSPU *spu);
    void (*_Stub0) (struct M2_EmuSPU *spu);
    void (*_Stub1) (struct M2_EmuSPU *spu);
} M2_MethodsSPU;

typedef struct M2_FilterSPU {
    float Coefficients[5];
    float InputHistory[2][2];
    float OutputHistory[2][2];
} M2_FilterSPU;

typedef struct M2_DecoderSPU {
    short Samples[28];
    short History[2];
    short _Reserved[2];
} M2_DecoderSPU;

typedef struct M2_EmuSPU {
    struct M2_MethodsSPU *Methods;
    void *Components;
    struct M2_EmuRTC *DevRTC;
    struct M2_EmuINTC *DevINTC;
    struct M2_FilterSPU *Filter;
    void *AudioOutput;
    unsigned short *MemoryRAM;
    int *OutputBuffer;
    int *VoiceBuffer;
    int *ReverbBuffer;
    void (*AudioSource)(void *context, int *buffer, int samples, float *gainDB);
    void *AudioContext;
    int FrameStartTag;
    int RenderTag;
    int FrameEndTag;
    int FrameRateDenominator;
    int FrameSize;
    int OutputSize;
    int RenderPosition;
    unsigned int _ReservedTiming;
    short *ReverbRAM;
    unsigned int ReverbRAMSize;
    int ReverbInput[2];
    unsigned short Regs[256];
    unsigned int TransferAddress;
    unsigned short Control;
    unsigned short _ReservedControl;
    int Envelope[24];
    unsigned short BlockAddress[24];
    unsigned short PitchPosition[24];
    short PreviousSample[24];
    unsigned char EnvelopeState[24];
    unsigned char SamplesRemaining[24];
    struct M2_DecoderSPU Decoder[24];
    unsigned int FrameRemainder;
    unsigned int ReverbPosition;
    unsigned int ReverbPhase;
    short ReverbOutput[2];
    unsigned char VoiceAttenuation[24];
} M2_EmuSPU;

typedef struct M2_EmuDMAC
{
    void *Methods;
    void *Components;
    struct M2_EmuCDROM *DevCDROM;
    struct M2_EmuR3000 *DevR3000;
    struct M2_EmuINTC *DevINTC;
    struct M2_EmuMDEC *DevMDEC;
    struct M2_EmuBusPSX *Bus;
    struct M2_EmuRTC *DevRTC;
    struct M2_EmuSPU *DevSPU;
    unsigned int SourceMDEConRTC;
    unsigned int SourceSPUonRTC;
    unsigned int Regs[32];
    unsigned char Flags;
    unsigned char _Flags[3];
    unsigned int Status;
} M2_EmuDMAC;

typedef struct M2_EmuINTC {
    void *Methods;
    void *Components;
    unsigned short Status;
    unsigned short Mask;
} M2_EmuINTC;

typedef struct M2_EmuCDROM {
    void *Methods;
    void *Components;
    struct M2_EmuINTC *DevINTC;
    struct M2_EmuRTC *DevRTC;
    struct M2_EmuSPU *DevSPU;
    void *DecoderXA;
    unsigned int SourceOnRTC;
    unsigned char *(*ReadSector)(void *context, unsigned int sector);
    void (*SeekSector)(void *context, unsigned int sector);
    void *DiscContext;
    unsigned int _50;
    unsigned char Regs[16];
    unsigned char Parameters[16];
    unsigned char Responses[16];
    unsigned int SeekPosition;
    unsigned int ReadPosition;
    unsigned int BufferedSector;
    unsigned short DataPosition;
    unsigned short ReadDelay;
    unsigned char *SectorData;
    unsigned char ResponseCommand;
    unsigned char InterruptFlags;
    unsigned char Mode;
    unsigned char FilterFile;
    unsigned char FilterChannel;
    unsigned char ParameterPosition;
    unsigned char ResponseWritePosition;
    unsigned char ResponseReadPosition;
    unsigned char _A8[8];
} M2_EmuCDROM;

typedef struct M2_EmuSIO {
    void *Methods;
    void *Components;
    struct M2_EmuINTC *DevINTC;
    struct M2_EmuRTC *DevRTC;
    unsigned int SourceOnRTC;
    unsigned int ControllerType;
    unsigned char *MemoryCards;
    unsigned short Mode;
    unsigned short Control;
    unsigned short Baud;
    unsigned short CardAddress;
    unsigned char CardCommand;
    unsigned char CardChecksum;
    unsigned char SelectedDevice;
    unsigned char TransferPosition;
    unsigned char ControllerPacket[8];
    unsigned char ConfigModeMask;
    unsigned char ControllerMode[2];
    unsigned char ControllerCommand;
    unsigned char Rumble[2][2];
    unsigned int _4C;
    unsigned int Buttons[2];
    unsigned char Analog[2][8];
} M2_EmuSIO;

typedef struct M2_EmuSIO_MGS1in4 {
    void *Methods;
    void *Components;
    struct M2_EmuINTC *DevINTC;
    struct M2_EmuRTC *DevRTC;
    unsigned int SourceOnRTC;
    unsigned int ControllerType;
    unsigned char *MemoryCards;
    unsigned short Mode;
    unsigned short Control;
    unsigned short Baud;
    unsigned short CardAddress;
    unsigned char CardCommand;
    unsigned char CardChecksum;
    unsigned char SelectedDevice;
    unsigned char TransferPosition;
    unsigned char ControllerPacket[8];
    unsigned char ConfigModeMask;
    unsigned char ControllerMode[2];
    unsigned char ControllerCommand;
    unsigned char Rumble[2][2];
    unsigned int Buttons[2];
    unsigned char Analog[2][8];
} M2_EmuSIO_MGS1in4;

typedef struct M2_EmuMDEC {
    void *Methods;
    void *Components;
    unsigned char ScanOrder[64];
    unsigned char QuantLuma[64];
    unsigned char QuantChroma[64];
    short Scale[64];
    unsigned int Status;
    unsigned int Command;
    unsigned short _158;
    unsigned short InputBuffer[64];
    unsigned char InputRemaining;
    unsigned char InputPosition;
    unsigned int DMAActive;
} M2_EmuMDEC;

typedef struct M2_EmuMDEC_MGS1in4 {
    void *Methods;
    void *Components;
    unsigned char ScanOrder[64];
    unsigned char QuantLuma[64];
    unsigned char QuantChroma[64];
    short Scale[64];
    unsigned int Status;
    unsigned int Command;
    unsigned short _158;
    unsigned short InputBuffer[64];
    unsigned char InputRemaining;
    unsigned char InputPosition;
    unsigned int OutputRGB[256];
    unsigned int DMAActive;
} M2_EmuMDEC_MGS1in4;

typedef struct {
    unsigned int address;
    PSXFUNCTION handler;
} M2_EmuPSX_TableEntry;

typedef struct {
    const char *name;
    void *create;
} M2_EmuPSX_SystemModule;

typedef struct {
    const char *name;
    unsigned id;
    M2_EmuPSX_TableEntry *table;
    int count;
} M2_EmuPSX_KernelModule;

typedef struct {
    const char *name;
    unsigned id;
    M2_EmuPSX_TableEntry *table;
    int count;
    void *deps;
} M2_EmuPSX_UserModule;

typedef struct {
    const char *name;
    int type;
    union {
        M2_EmuPSX_SystemModule *system;
        M2_EmuPSX_KernelModule *kernel;
        M2_EmuPSX_UserModule *user;
    };
} M2_EmuPSX_Module;

static_assert(sizeof(M2_VertexGPU) == 0x10);
static_assert(sizeof(M2_VertexGPU_MGS1) == 0x14);
static_assert(offsetof(M2_VertexGPU_MGS1, Clut) == 0xA);
static_assert(offsetof(M2_VertexGPU_MGS1, TextureRange) == 0x10);

#ifndef _WIN64
static_assert(sizeof(M2_EmuPSX) == 0x54);
static_assert(sizeof(M2_MethodsPSX) == 0x14);
static_assert(sizeof(M2_EmuBusPSX) == 0x24);
static_assert(sizeof(M2_EmuCoprocGTE) == 0x10C);
static_assert(sizeof(M2_EmuR3000) == 0x4100);
static_assert(sizeof(M2_MethodsR3000) == 0x1C);
static_assert(sizeof(M2_EmuGPU) == 0x2000EC);
static_assert(sizeof(M2_SceneGPU) == 0x13C);
static_assert(sizeof(M2_EmuRTC) == 0x1A4);
static_assert(sizeof(M2_EmuDMAC) == 0xB4);
#else
static_assert(sizeof(M2_EmuPSX) == 0x98);
static_assert(sizeof(M2_MethodsPSX) == 0x28);
static_assert(sizeof(M2_EmuBusPSX) == 0x48);
static_assert(sizeof(M2_EmuCoprocGTE) == 0x118);
static_assert(offsetof(M2_EmuCoprocGTE, RegCtrl) == 0x80);
static_assert(offsetof(M2_EmuCoprocGTE, Instruction) == 0x100);
static_assert(offsetof(M2_EmuCoprocGTE, Command) == 0x108);
static_assert(sizeof(M2_EmuR3000) == 0x8148);
static_assert(offsetof(M2_EmuR3000, CoprocGTE) == 0x20);
static_assert(offsetof(M2_EmuR3000, Step) == 0x70);
static_assert(offsetof(M2_EmuR3000, Reg) == 0x9C);
static_assert(offsetof(M2_EmuR3000, Segments) == 0x138);
static_assert(offsetof(M2_EmuR3000, Cycles) == 0x8140);
static_assert(sizeof(M2_EmuR3000_MGS1in4) == 0x8150);
static_assert(offsetof(M2_EmuR3000_MGS1in4, ErrorStatus) == 0x8148);
static_assert(sizeof(M2_MethodsR3000) == 0x38);
static_assert(sizeof(M2_EmuGPU) == 0x200108);
static_assert(sizeof(M2_BufferGPU_MGS1) == 0x18);
static_assert(offsetof(M2_BufferGPU_MGS1, Length) == 0x10);
static_assert(sizeof(M2_SceneGPU_MGS1) == 0xC0);
static_assert(offsetof(M2_SceneGPU_MGS1, DrawMode) == 0x20);
static_assert(offsetof(M2_SceneGPU_MGS1, DrawOffset) == 0x30);
static_assert(offsetof(M2_SceneGPU_MGS1, PipelineIndex) == 0x68);
static_assert(offsetof(M2_SceneGPU_MGS1, BatchStartVertex) == 0x8C);
static_assert(offsetof(M2_SceneGPU_MGS1, HAL) == 0x98);
static_assert(sizeof(M2_EmuGPU_MGS1) == 0x2000A0);
static_assert(offsetof(M2_EmuGPU_MGS1, Scene) == 0x90);
static_assert(offsetof(M2_EmuGPU_MGS1, TransferBuffer) == 0x98);
static_assert(offsetof(M2_RenderExecution_MGS1, Storage) == 0x08);
static_assert(offsetof(M2_RenderCommandStorage_MGS1, Commands) == 0x18);
static_assert(offsetof(M2_RenderCommandStorage_MGS1, WordCount) == 0x24);
static_assert(offsetof(M2_EmuGPU_MGS1, TransferBufferPosition) == 0x200098);
static_assert(sizeof(M2_SceneGPU) == 0x150);
static_assert(sizeof(M2_SceneGPU_MGS1in4) == 0x140);
static_assert(offsetof(M2_SceneGPU_MGS1in4, BatchStartVertex) == 0x24);
static_assert(offsetof(M2_SceneGPU_MGS1in4, RepackedTextureCount) == 0xA8);
static_assert(offsetof(M2_SceneGPU_MGS1in4, DrawMode) == 0xB0);
static_assert(offsetof(M2_SceneGPU_MGS1in4, WorldViewProjection) == 0xD8);
static_assert(offsetof(M2_SceneGPU_MGS1in4, TransformBuffer) == 0x128);
static_assert(offsetof(M2_SceneGPU_MGS1in4, MaskControl) == 0x134);
static_assert(sizeof(M2_EmuGPU_MGS1in4) == 0x200148);
static_assert(offsetof(M2_EmuGPU_MGS1in4, Scene) == 0x130);
static_assert(offsetof(M2_EmuGPU_MGS1in4, TransferBuffer) == 0x140);
static_assert(offsetof(M2_EmuGPU_MGS1in4, TransferBufferPosition) == 0x200140);
static_assert(sizeof(M2_SourceRTC) == 0x18);
static_assert(sizeof(M2_EmuRTC) == 0x280);
static_assert(offsetof(M2_EmuRTC, Sources) == 0x30);
static_assert(offsetof(M2_EmuRTC, SourceNext) == 0x1B0);
static_assert(offsetof(M2_EmuRTC, SourcePeriod) == 0x1D8);
static_assert(offsetof(M2_EmuRTC, Count) == 0x218);
static_assert(offsetof(M2_EmuRTC, Regs) == 0x258);
static_assert(offsetof(M2_EmuRTC, OverclockRatio) == 0x270);
static_assert(offsetof(M2_EmuRTC, SourceStep) == 0x278);
static_assert(sizeof(M2_MethodsSPU) == 0x18);
static_assert(sizeof(M2_FilterSPU) == 0x34);
static_assert(sizeof(M2_DecoderSPU) == 0x40);
static_assert(sizeof(M2_EmuSPU) == 0x9E8);
static_assert(offsetof(M2_EmuSPU, MemoryRAM) == 0x30);
static_assert(offsetof(M2_EmuSPU, AudioSource) == 0x50);
static_assert(offsetof(M2_EmuSPU, FrameRateDenominator) == 0x6C);
static_assert(offsetof(M2_EmuSPU, ReverbRAM) == 0x80);
static_assert(offsetof(M2_EmuSPU, Regs) == 0x94);
static_assert(offsetof(M2_EmuSPU, TransferAddress) == 0x294);
static_assert(offsetof(M2_EmuSPU, Envelope) == 0x29C);
static_assert(offsetof(M2_EmuSPU, EnvelopeState) == 0x38C);
static_assert(offsetof(M2_EmuSPU, Decoder) == 0x3BC);
static_assert(offsetof(M2_EmuSPU, FrameRemainder) == 0x9BC);
static_assert(offsetof(M2_EmuSPU, VoiceAttenuation) == 0x9CC);
static_assert(sizeof(M2_EmuDMAC) == 0xD8);
static_assert(offsetof(M2_EmuDMAC, SourceMDEConRTC) == 0x48);
static_assert(offsetof(M2_EmuDMAC, Regs) == 0x50);
static_assert(offsetof(M2_EmuDMAC, Flags) == 0xD0);
static_assert(offsetof(M2_EmuDMAC, Status) == 0xD4);
static_assert(sizeof(M2_EmuINTC) == 0x18);
static_assert(offsetof(M2_EmuINTC, Status) == 0x10);
static_assert(offsetof(M2_EmuINTC, Mask) == 0x12);
static_assert(sizeof(M2_EmuCDROM) == 0xB0);
static_assert(offsetof(M2_EmuCDROM, ReadSector) == 0x38);
static_assert(offsetof(M2_EmuCDROM, Regs) == 0x54);
static_assert(offsetof(M2_EmuCDROM, Parameters) == 0x64);
static_assert(offsetof(M2_EmuCDROM, Responses) == 0x74);
static_assert(offsetof(M2_EmuCDROM, SeekPosition) == 0x84);
static_assert(offsetof(M2_EmuCDROM, DataPosition) == 0x90);
static_assert(offsetof(M2_EmuCDROM, SectorData) == 0x98);
static_assert(offsetof(M2_EmuCDROM, ResponseCommand) == 0xA0);
static_assert(sizeof(M2_EmuSIO) == 0x68);
static_assert(offsetof(M2_EmuSIO, Mode) == 0x30);
static_assert(offsetof(M2_EmuSIO, ControllerPacket) == 0x3C);
static_assert(offsetof(M2_EmuSIO, Rumble) == 0x48);
static_assert(offsetof(M2_EmuSIO, Buttons) == 0x50);
static_assert(offsetof(M2_EmuSIO, Analog) == 0x58);
static_assert(sizeof(M2_EmuSIO_MGS1in4) == 0x68);
static_assert(offsetof(M2_EmuSIO_MGS1in4, ControllerPacket) == 0x3C);
static_assert(offsetof(M2_EmuSIO_MGS1in4, Buttons) == 0x4C);
static_assert(offsetof(M2_EmuSIO_MGS1in4, Analog) == 0x54);
static_assert(sizeof(M2_EmuMDEC) == 0x1E0);
static_assert(offsetof(M2_EmuMDEC, QuantLuma) == 0x50);
static_assert(offsetof(M2_EmuMDEC, Scale) == 0xD0);
static_assert(offsetof(M2_EmuMDEC, Status) == 0x150);
static_assert(offsetof(M2_EmuMDEC, InputBuffer) == 0x15A);
static_assert(offsetof(M2_EmuMDEC, InputRemaining) == 0x1DA);
static_assert(offsetof(M2_EmuMDEC, DMAActive) == 0x1DC);
static_assert(sizeof(M2_EmuMDEC_MGS1in4) == 0x5E0);
static_assert(offsetof(M2_EmuMDEC_MGS1in4, InputBuffer) == 0x15A);
static_assert(offsetof(M2_EmuMDEC_MGS1in4, OutputRGB) == 0x1DC);
static_assert(offsetof(M2_EmuMDEC_MGS1in4, DMAActive) == 0x5DC);
#endif

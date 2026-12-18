#include "m2fix.h"
#include "psx.h"
#include "mgs1_session.h"
#include "mgs1_render_capture.h"
#ifdef _WIN64
#include "psx_gpu_diagnostics.h"
#include "mgs1_primitive_init.h"
#include <atomic>
namespace
{
    PSXGPUDiagnostics::Owners GPUDiagnosticOwners;
}
#endif

std::map<unsigned, PSXFUNCTION> PSX::VectorHandlers = {
    {0xA, Kernel_Event},
};

std::map<unsigned, PSXFUNCTION> PSX::EventHandlers = {
    {0xF0000001, Event_VBlank},
};

std::map<unsigned, const char *> PSX::Libraries = {
    {0x0, "kernel"},
    {0x1, "libc2"},
    {0x2, "libcard"},
    {0x3, "libcd"},
    {0x4, "libetc"},
    {0x5, "libgpu"},
    {0x6, "libgte"},
    {0x7, "libpad"},
    {0x8, "libpress"},
    {0x9, "libsnd"},
    {0xA, "libspu"},
};

std::vector<std::pair<unsigned int, PSXFUNCTION>> PSX::ModuleTable_Kernel = {
    {0xA0, Kernel_Function},
    {0xB0, Kernel_Function},
    {0xC0, Kernel_Function},
    {0xF000, Kernel_Call},
    {0xFFF0, Kernel_Vector},
};

std::map<std::string, PSX::R3000_InstructionRecord> PSX::R3000_InstructionRecords = {
    {"BcondZ",  {0x04000000,  0}},
    {"SCP",     {0x42000010, -1}},
    {"COP0",    {0x40000000,  0}},
    {"GTE",     {0x4A000000, -1}},
    {"COP2",    {0x48000000,  0}},
    {"LBx",     {0x80000000, -1}},
    {"LWx",     {0x8C000000, -1}},
    {"BASE",    {0x08000000,  2}},
    {"SPECIAL", {0x00000040,  0}},
    {"NOP",     {0x00000000, -1}},
};

PSXFUNCTION PSX::UserHandler(M2_EmuR3000 *cpu, unsigned int address)
{
    PSXFUNCTION    function = PSX::UserHandlers[std::make_pair(cpu->Accelerator, address)];
    if (!function) function = PSX::UserHandlers[std::make_pair(cpu->Accelerator, address |  0x80000000)];
    if (!function) function = PSX::UserHandlers[std::make_pair(cpu->Accelerator, address & ~0x80000000)];
    return function;
}

M2_EmuPSX_Module *PSX::LoadSystemModule(M2_EmuPSX_Module *mod)
{
    M2_EmuPSX_SystemModule *system = mod->system;
    spdlog::info("[PSX] Loading system module {} at {}.", mod->name, fmt::ptr(mod));

    return mod;
}

M2_EmuPSX_Module *PSX::LoadKernelModule(M2_EmuPSX_Module *mod)
{
    M2_EmuPSX_KernelModule *kernel = mod->kernel;
    if (ModuleMap.count(mod) != 0) {
        M2_EmuPSX_Module *_mod = ModuleMap[mod];
        spdlog::info("[PSX] Already hooked kernel module {} from {} to {}.", _mod->name, fmt::ptr(mod), fmt::ptr(_mod));
        return _mod;
    }

    M2_EmuPSX_TableEntry *_table = new M2_EmuPSX_TableEntry[kernel->count];
    memcpy(_table, kernel->table, sizeof(M2_EmuPSX_TableEntry) * kernel->count);

    M2_EmuPSX_KernelModule *_kernel = new M2_EmuPSX_KernelModule;
    memcpy(_kernel, kernel, sizeof(M2_EmuPSX_KernelModule));
    _kernel->table = _table;

    M2_EmuPSX_Module *_mod = new M2_EmuPSX_Module;
    memcpy(_mod, mod, sizeof(M2_EmuPSX_Module));
    _mod->kernel = _kernel;

    ModuleMap[mod] = _mod;
    spdlog::info("[PSX] Hooked kernel module {} from {} to {}.", _mod->name, fmt::ptr(mod), fmt::ptr(_mod));
    return _mod;
}

M2_EmuPSX_Module *PSX::LoadUserModule(M2_EmuPSX_Module *mod)
{
    M2_EmuPSX_UserModule *user = mod->user;

    if (ModuleMap.count(mod) != 0) {
        M2_EmuPSX_Module *_mod = ModuleMap[mod];
        spdlog::info("[PSX] Already hooked user module {} from {} to {}.", _mod->name, fmt::ptr(mod), fmt::ptr(_mod));
        return _mod;
    }

    // The native importer reads only this record's own table; adjacent
    // same-checksum records are never registered, so they are not cloned.
    std::vector<M2_EmuPSX_TableEntry> entries(user->table, user->table + user->count);
    if (const auto extra = M2Fix::GameInstance().EPIAdditionalModuleHook(); extra.has_value()) {
        const auto tables = std::any_cast<PSX_ModuleTables>(extra);
        if (const auto found = tables.find(mod->name); found != tables.end()) {
            for (const auto & [address, handler] : *found->second) {
                const bool taken = std::any_of(entries.begin(), entries.end(),
                    [address](const auto & entry) { return entry.address == address; });
                if (taken) {
                    spdlog::error("[PSX] {} already has a callback at 0x{:08x}; keeping it.", mod->name, address);
                    continue;
                }
                entries.push_back({ address, handler });
            }
        }
    }
    auto *table = new M2_EmuPSX_TableEntry[entries.size()];
    std::copy(entries.begin(), entries.end(), table);
    auto *_user = new M2_EmuPSX_UserModule;
    memcpy(_user, user, sizeof(M2_EmuPSX_UserModule));
    _user->table = table;
    _user->count = static_cast<int>(entries.size());

    M2_EmuPSX_Module *_mod = new M2_EmuPSX_Module;
    memcpy(_mod, mod, sizeof(M2_EmuPSX_Module));
    _mod->user = _user;

    ModuleMap[mod] = _mod;
    spdlog::info("[PSX] Hooked user module {} from {} to {}.", _mod->name, fmt::ptr(mod), fmt::ptr(_mod));
    return _mod;
}

void * __fastcall PSX::LoadModule(M2_EmuPSX_Module *mod, void *list)
{
    Emulator = nullptr;
    switch (mod->type)
    {
        case 1:
            mod = LoadKernelModule(mod);
            break;
        case 3:
            mod = LoadSystemModule(mod);
            break;
        case 4:
            mod = LoadUserModule(mod);
            break;
        default:
            spdlog::info("[PSX] Loading module {} with type {} at {}.", mod->name, mod->type, fmt::ptr(mod));
            break;
    }

    return M2Hook::GetInstance().Invoke<void *>(PSX::LoadModule, mod, list);
}

int PSX::R3000_Execute(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    int ret = R3000_ExecuteFunc(cpu, cycle, address);
    return ret;
}

void PSX::main(M2_EmuR3000 *cpu)
{
    Emulator = cpu->Bus->Machine;

    M2_EmuBusPSX *bus = cpu->Bus;
    M2_EmuPSX    *psx = cpu->Bus->Machine;

    spdlog::info("[PSX] Machine at {}.", fmt::ptr(psx));
    spdlog::info("[PSX] Archive at {}.", psx->Archive);
    spdlog::info("[PSX] BIOS at {}.", fmt::ptr(psx->ImageBIOS));
    spdlog::info("[PSX] Image at {}.", fmt::ptr(psx->ImageDRAM));
    spdlog::info("[PSX] DRAM at {}.", psx->MemoryDRAM);
    spdlog::info("[PSX] TCM at {}.", psx->MemoryTCM);
    spdlog::info("[PSX] Bus at {}.", fmt::ptr(psx->Bus));
    spdlog::info("[PSX] R3000 at {}.", fmt::ptr(psx->DevR3000));
    spdlog::info("[PSX] GTE at {}.", fmt::ptr(cpu->CoprocGTE));
    spdlog::info("[PSX] CDROM at {}.", fmt::ptr(psx->DevCDROM));
    spdlog::info("[PSX] DMAC at {}.", fmt::ptr(psx->DevDMAC));
    spdlog::info("[PSX] GPU at {}.", fmt::ptr(psx->DevGPU));
    spdlog::info("[PSX] VRAM at {}.", fmt::ptr(psx->DevGPU->MemoryVRAM));
    spdlog::info("[PSX] INTC at {}.", fmt::ptr(psx->DevINTC));
    spdlog::info("[PSX] MDEC at {}.", fmt::ptr(psx->DevMDEC));
    spdlog::info("[PSX] RTC at {}.", fmt::ptr(psx->DevRTC));
    spdlog::info("[PSX] SIO at {}.", fmt::ptr(psx->DevSIO));
    spdlog::info("[PSX] SPU at {}.", fmt::ptr(psx->DevSPU));

    if (cpu->Execute != R3000_Execute)
    {
        R3000_ExecuteFunc = cpu->Execute;
        cpu->Execute = R3000_Execute;
    }
}

int PSX::Event_VBlank(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    return 0;
}

int PSX::Kernel_Event(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    PSXFUNCTION Kernel_Event = KernelHandlers[address];

    unsigned int r4 = cpu->Reg[4];

    if (M2Config::iEmulatorLevel >= 1) {
        unsigned int ra = cpu->Reg[31];
        spdlog::info("[PSX] Kernel_Event(0x{:x}): 0x{:x}.", r4, ra);
    }

    if (EventHandlers.contains(r4)) {
        auto Handler = EventHandlers[r4];
        Handler(cpu, cycle, address);
    }

    return Kernel_Event(cpu, cycle, address);
}

int PSX::Kernel_Function(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    PSXFUNCTION Kernel_Function = KernelHandlers[address];

    if (M2Config::iEmulatorLevel >= 2) {
        char type = (((address & 0xF0) - 0xA0) >> 4) + 'A';
        unsigned int ra = cpu->Reg[31];
        unsigned int r9 = cpu->Reg[9];
        spdlog::info("[PSX] Kernel_Function{}(0x{:x}): 0x{:x}.", type, r9, ra);
    }

    return Kernel_Function(cpu, cycle, address);
}

int PSX::Kernel_Vector(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    PSXFUNCTION Kernel_Vector = KernelHandlers[address];

    unsigned int ra = cpu->Reg[31];
    unsigned int r9 = cpu->Reg[9];

    // Counter 1 brackets DG_SortChanlSystem's complete geometry pipeline.
    if (M2Fix::Game() == M2FixGame::MGS1 && r9 == 0x17 && cpu->Reg[4] == 0xF2000001) {
        MGS1Session::OnCounter(cpu);
    }

    if (M2Config::iEmulatorLevel >= 1) {
        spdlog::info("[PSX] Vector({}: 0x{:x}): 0x{:x}.", Libraries[r9 >> 8], r9 & 0xFF, ra);
    }

    if (VectorHandlers.contains(r9)) {
        cpu->Reg[9] &= 0xFF;
        auto Handler = VectorHandlers[r9];
        return Handler(cpu, cycle + 1, address);
    }

    return Kernel_Vector(cpu, cycle, address);
}

int PSX::Kernel_Call(M2_EmuR3000 *cpu, int cycle, unsigned int address)
{
    PSXFUNCTION Kernel_Call = KernelHandlers[address];

    if (M2Config::iEmulatorLevel >= 3) {
        unsigned int ra = cpu->Reg[31];
        unsigned int r9 = cpu->Reg[9];
        spdlog::info("[PSX] Kernel_Call(0x{:x}): 0x{:x}.", r9, ra);
    }

    return Kernel_Call(cpu, cycle, address);
}

void PSX::BindKernelModules(std::vector<std::pair<unsigned int, PSXFUNCTION>> &table)
{
    for (auto const & i : ModuleMap) {
        M2_EmuPSX_Module *module = i.second;
        if (module->type != 1) continue;
        M2_EmuPSX_KernelModule *kernel = module->kernel;

        for (auto & func : table) {
            for (int i = 0; i < kernel->count; i++) {
                if (kernel->table[i].address != func.first) continue;
                spdlog::info("[PSX] Hooked kernel module at 0x{:x}.", func.first);
                KernelHandlers[kernel->table[i].address] = kernel->table[i].handler;
                kernel->table[i].handler = func.second;
                break;
            }
        }
    }

    spdlog::info("[PSX] Applied hooks to kernel modules.");
}

void PSX::BindUserModules(PSX_ModuleTables & tables)
{
    for (auto const & map : ModuleMap) {
        M2_EmuPSX_Module *module = map.second;
        if (module->type != 4) continue;
        M2_EmuPSX_UserModule *user = module->user;

        if (tables.count(module->name) == 0)
            continue;

        auto table = tables[module->name];
        for (auto & func : *table) {
            for (int i = 0; i < user->count; i++) {
                if (user->table[i].address != func.first) continue;
                UserHandlers[std::make_pair(user->id, user->table[i].address)] = user->table[i].handler;
                user->table[i].handler = func.second;
                break;
            }
        }

        spdlog::info("[PSX] Applied hooks to {}.", module->name);
    }
}

void PSX::BindModules()
{
    auto _tables = M2Fix::GameInstance().EPIModuleHook();
    if (_tables.has_value()) {
        auto tables = std::any_cast<PSX_ModuleTables>(_tables);
        BindUserModules(tables);
    }
    BindKernelModules();
}

void PSX::UpdateScreenGeometry(unsigned int width, unsigned int height, unsigned int scale_x, unsigned int scale_y, unsigned int mode)
{
    ScreenWidth = width;
    ScreenHeight = height;
    ScreenScaleX = scale_x;
    ScreenScaleY = scale_y;
    ScreenMode = mode;
}

void PSX::UpdateGraphicsSettings(bool smoothing)
{
    Smoothing = smoothing;
}

void __cdecl PSX::CommandR3000(M2_EmuR3000 *cpu, int cmd, unsigned int **args)
{
    struct M2_EmuPSX *psx = cpu->Bus->Machine;
    switch (cmd)
    {
        case 6:
        {
            if (M2Fix::Game() == M2FixGame::MGS1) MGS1Session::Remove(psx);
            LoadImage(psx->MemoryDRAM, psx->ImageDRAM[2]);
            break;
        }

        default: break;
    }

    bool ret = M2Fix::GameInstance().EPIOnCommandCPU(cpu, cmd, args);
    if (ret) {
        M2Hook::GetInstance().Invoke<void>(CommandR3000, cpu, cmd, args);
        if (cmd == 6 && M2Fix::Game() == M2FixGame::MGS1) {
            MGS1Session::Initialize(cpu);
        }
    }
}

void __cdecl PSX::CommandPSX(M2_EmuPSX *psx, int cmd, unsigned int **args)
{
    bool ret = M2Fix::GameInstance().EPIOnMachineCommand(psx, cmd, args);
    if (ret) {
        M2Hook::GetInstance().Invoke<void>(CommandPSX, psx, cmd, args);
    }
}

void PSX::LoadImage(void *image, unsigned int size)
{
    spdlog::info("[PSX] Loading image at {} with size {} bytes.", image, size);
    M2Fix::GameInstance().EPIOnLoadImage(image, size);
}

void PSX::GTE_RotTransPersSX2(safetyhook::Context & ctx)
{
    int64_t sx2 = 0;

    int64_t x = 1;
    int64_t y = 1;

    if (M2Config::bInternalWidescreen)
    {
        switch (ScreenMode)
        {
            case 3:
                x = ScreenScaleX;
                y = ScreenScaleY;
                break;
            case 7:
                x = 4;
                y = 3;
                break;
            default: break;
        }
    }

#ifndef _WIN64
    sx2 = ctx.edx;
    sx2 <<= 32;
    sx2 |= ctx.eax;
#else
    sx2 = ctx.r8;
#endif

    sx2 = (sx2 * y) / x;

#ifndef _WIN64
    ctx.eax = sx2 & UINT32_MAX;
    ctx.edx = sx2 >> 32;
#else
    ctx.r8 = sx2;
#endif
}

#ifdef _WIN64
void PSX::GTE_RotTransPersSX2P(safetyhook::Context & ctx)
{
    int64_t sx2 = 0;

    int64_t x = 1;
    int64_t y = 1;

    if (M2Config::bInternalWidescreen)
    {
        switch (ScreenMode)
        {
            case 3:
                x = ScreenScaleX;
                y = ScreenScaleY;
                break;
            case 7:
                x = 4;
                y = 3;
                break;
            default: break;
        }
    }

    sx2 = ctx.rdx;
    sx2 = (sx2 * y) / x;
    ctx.rdx = sx2;
}

// Runs where the game stores the height it wants. Size the picture here, then
// resume at the setter's epilogue, which stores r8d/ecx as width/height.
void PSX::GPU_SetResolution(safetyhook::Context & ctx)
{
    if (M2Config::bInternalEnabled) ctx.rax = M2Config::iInternalHeight;
    if (!ResolutionReturn) return;

    const int psxWidth = *reinterpret_cast<const int *>(ctx.rsp + 0x48);
    const int psxHeight = static_cast<int>(ctx.r9);
    const auto stretch = PSXResolution::Stretch(M2Config::bInternalWidescreen, ScreenMode, ScreenScaleX, ScreenScaleY);
    const auto size = PSXResolution::Fit(psxWidth, psxHeight, static_cast<int>(ctx.rax), stretch, TargetLimit);

    auto *holder = reinterpret_cast<int *>(ctx.rbx);
    holder[4] = size.Width;
    holder[5] = size.Height;
    ctx.r8 = static_cast<uint32_t>(size.Width);
    ctx.rcx = static_cast<uint32_t>(size.Height);
    ctx.rip = ResolutionReturn;
}

// Runs as the emulator is created, after it sets the 3072x2048 size its
// framebuffers are allocated at.
void PSX::GPU_SetTargetLimit(safetyhook::Context & ctx)
{
    auto stretch = PSXResolution::Stretch(M2Config::bInternalWidescreen, ScreenMode, ScreenScaleX, ScreenScaleY);
    // The screen may not be known yet; leave room for at least 16:9.
    if (M2Config::bInternalWidescreen && stretch.Num * 3 < stretch.Den * 4) stretch = { 4, 3 };

    const auto limit = PSXResolution::Limit(M2Config::bInternalEnabled ? M2Config::iInternalHeight : 0, stretch);
    auto *holder = reinterpret_cast<int *>(ctx.rbx);
    holder[4] = limit.Width;
    holder[5] = limit.Height;

    if (limit.Width != TargetLimit.Width || limit.Height != TargetLimit.Height) {
        spdlog::info("[PSX] Drawing pictures up to {}x{}.", limit.Width, limit.Height);
    }
    TargetLimit = limit;
}

void PSX::GPU_SetSmoothing(safetyhook::Context & ctx)
{
    ctx.r14 = Smoothing ? 4 : 0;
}

// A textured polygon one pixel tall (or wide) whose texture coordinates span
// more than one texel has to be resolved to a single texel row (column), and
// the PlayStation GPU resolves it to the one at the top (left) edge: the row
// it rasterises is the first one, and the coordinate there is the first
// vertex's. The collection's renderer samples somewhere inside the span
// instead and lands on a different texel. MGS1's briefing draws its connector
// lines exactly this way - a 4x2 texture with a bright row over a dark one,
// stretched into a one-pixel quad - and they come out faint or missing in
// the collection while hardware, and every accurate emulator, draws them
// bright. Nothing about the game data is wrong.
//
// This runs on the emulator's GP0 path at the point where a polygon command
// is complete in the FIFO and about to be handed to the polygon handler:
// rbx is the GPU, rdx the command words. For a textured polygon whose Y
// extent is exactly one pixel, every vertex takes the V of the top edge;
// likewise U for a one-pixel X extent. Anything else is untouched, so a
// two-pixel line still shows its bright row and its shadow.
void PSX::GPU_PolygonCommand(safetyhook::Context & ctx)
{
    if (!M2Config::bPatchesThinTexturedQuads) return;

    uint32_t *words = reinterpret_cast<uint32_t *>(ctx.rdx);
    uint32_t cmd = words[0] >> 24;
    if (!(cmd & 4)) return;                       // not textured

    const int n = (cmd & 8) ? 4 : 3;              // quad or triangle
    const int stride = (cmd & 0x10) ? 3 : 2;      // gouraud adds a colour word per vertex

    int16_t x[4], y[4]; uint32_t u[4], v[4];
    for (int i = 0; i < n; i++) {
        uint32_t xy = words[1 + i * stride];
        uint32_t uv = words[2 + i * stride];
        x[i] = static_cast<int16_t>(xy & 0xFFFF);
        y[i] = static_cast<int16_t>(xy >> 16);
        u[i] = uv & 0xFF;
        v[i] = (uv >> 8) & 0xFF;
    }

    auto collapse = [&](int16_t *pos, uint32_t *tex, int shift) {
        int16_t lo = pos[0], hi = pos[0];
        for (int i = 1; i < n; i++) { if (pos[i] < lo) lo = pos[i]; if (pos[i] > hi) hi = pos[i]; }
        if (hi - lo != 1) return false;
        // the texel at the leading edge, and only if that edge agrees on it
        std::optional<uint32_t> edge;
        for (int i = 0; i < n; i++) {
            if (pos[i] != lo) continue;
            if (edge && *edge != tex[i]) return false;
            edge = tex[i];
        }
        if (!edge) return false;
        bool changed = false;
        for (int i = 0; i < n; i++) {
            if (tex[i] == *edge) continue;
            tex[i] = *edge;
            uint32_t &uv = words[2 + i * stride];
            uv = (uv & ~(0xFFu << shift)) | (*edge << shift);
            changed = true;
        }
        return changed;
    };

    bool fy = collapse(y, v, 8);
    bool fx = collapse(x, u, 0);
    if ((fy || fx) && M2Config::iEmulatorLevel >= 2) {
        spdlog::info("[PSX] GPU::PolygonCommand: GP0(0x{:02X}) {} snapped {}{}.", cmd,
            n == 4 ? "quad" : "triangle", fy ? "V" : "", fx ? "U" : "");
    }
}
void PSX::ReloadMachine(M2_EmuPSX *machine, void *param)
{
    M2Hook::GetInstance("psx_primitive_init").Invoke<void>(ReloadMachine, machine, param);
    try
    {
        if (!machine || !machine->DevR3000)
            throw std::runtime_error("Reloaded PSX machine has no CPU");
        const auto &cpu = *machine->DevR3000;
        if (!cpu.BufferDRAM || cpu.OffsetDRAM != 0 || cpu.SizeDRAM > 4 * 1024 * 1024)
            throw std::runtime_error("Reloaded PSX machine has unsupported guest RAM backing");
        switch (MGS1PrimitiveInit::Apply(std::span(cpu.BufferDRAM, cpu.SizeDRAM)))
        {
            case MGS1PrimitiveInit::Result::Applied:
                spdlog::info("[MGS 1] DG_MakePrim initialization fix applied.");
                break;
            case MGS1PrimitiveInit::Result::AlreadyApplied:
                spdlog::debug("[MGS 1] DG_MakePrim initialization fix already present.");
                break;
            case MGS1PrimitiveInit::Result::Unsupported:
                spdlog::debug("[MGS 1] DG_MakePrim initialization fix skipped: game code does not match the supported version.");
                break;
        }
    }
    catch (const std::exception &error)
    {
        spdlog::error("[MGS 1] DG_MakePrim initialization fix failed: {}.", error.what());
    }
}

M2_EmuPSX *PSX::GPU_DiagnosticCreateMachine(void **interfaces)
{
    auto *machine = M2Hook::GetInstance("psx_gpu_diagnostics").Invoke<M2_EmuPSX *>(GPU_DiagnosticCreateMachine, interfaces);
    try
    {
        if (!machine) throw std::runtime_error("Native PSX factory returned no machine");
        GPUDiagnosticOwners.Add(*machine);
    }
    catch (const std::exception &error)
    {
        spdlog::warn("[PSX] [GPU] GPU error reports unavailable for this machine: {}.", error.what());
    }
    return machine;
}

void PSX::GPU_DiagnosticDestroyMachine(M2_EmuPSX *machine)
{
    MGS1Session::Remove(machine);
    try
    {
        GPUDiagnosticOwners.Remove(*machine);
    }
    catch (const std::exception &error)
    {
        spdlog::warn("[PSX] [GPU] Could not stop GPU error reports for this machine: {}.", error.what());
    }
    M2Hook::GetInstance("psx_machine_lifetime").Invoke<void>(GPU_DiagnosticDestroyMachine, machine);
}

void PSX::GPU_BadCommand(safetyhook::Context &ctx)
{
    static_assert(offsetof(M2_EmuGPU_MGS1, FIFO) == 0x2C);
    static_assert(offsetof(M2_EmuGPU_MGS1, FIFOWritePosition) == 0x6C);
    static_assert(offsetof(M2_EmuGPU_MGS1, TransferBufferPosition) == 0x200098);
    static_assert(offsetof(M2_EmuDMAC, Regs) == 0x50);
    static_assert(sizeof(M2_EmuPSX) == 0x98 && offsetof(M2_EmuPSX, DevGPU) == 0x58);
    static_assert(offsetof(M2_EmuR3000, SizeDRAM) == 0x12C && offsetof(M2_EmuR3000, BufferDRAM) == 0x130);
    static std::atomic<unsigned> captures = 0;
    const auto index = captures.fetch_add(1);
    if (index >= 4)
    {
        if (index == 4) spdlog::warn("[PSX] [GPU] GPU error report limit reached; further GPU errors are not saved.");
        return;
    }
    const auto &gpu = *reinterpret_cast<const M2_EmuGPU_MGS1 *>(ctx.rbx);
    spdlog::error("[PSX] [GPU] The emulated GPU rejected command 0x{:08X}.", gpu.FIFO[0]);
    spdlog::debug("[PSX] [GPU] GP0 0x{:08X}, state={}, FIFO={}, transfer X={}..{}, cursor=({},{}), bottom={}, pixels={}.",
        gpu.FIFO[0], gpu.State, gpu.FIFOWritePosition, gpu.TransferLeft, gpu.TransferRight,
        gpu.TransferX, gpu.TransferY, gpu.TransferBottom, gpu.TransferBufferPosition);
    try
    {
        // The matched branch's epilogue restores RBX after releasing 0x40 stack bytes.
        const auto stackWord = [&](size_t offset) {
            uintptr_t word;
            std::memcpy(&word, reinterpret_cast<const void *>(ctx.rsp + offset), sizeof(word));
            return word;
        };
        const json host {
            {"image_base", reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))},
            {"mod_base", reinterpret_cast<uintptr_t>(GetModuleHandleW(L"MGSM2Fix.asi"))},
            {"return_address", stackWord(0x48)}, {"caller_rbx", stackWord(0x40)},
            {"caller_rdi", stackWord(0x58)},
            {"rax", ctx.rax}, {"rbx", ctx.rbx}, {"rcx", ctx.rcx}, {"rdx", ctx.rdx},
            {"rsi", ctx.rsi}, {"rdi", ctx.rdi}, {"rbp", ctx.rbp}, {"rsp", ctx.rsp},
            {"r8", ctx.r8}, {"r9", ctx.r9}, {"r10", ctx.r10}, {"r11", ctx.r11},
            {"r12", ctx.r12}, {"r13", ctx.r13}, {"r14", ctx.r14}, {"r15", ctx.r15}
        };
        const auto prefix = std::filesystem::path(M2Hook::GetInstance().ModulePath()).parent_path()
            / fmt::format("MGSM2Fix-gpu-{}-{}-{}", GetCurrentProcessId(), GetTickCount64(), index + 1);
        GPUDiagnosticOwners.WithOwner(gpu, [&](const M2_EmuPSX &machine) {
            PSXGPUDiagnostics::Save(prefix, machine, gpu, host, [](DWORD error) {
                spdlog::error("[PSX] [GPU] Could not delete incomplete GPU error report (Windows error {}).", error);
            });
        });
        spdlog::warn("[PSX] [GPU] Saved GPU error report to {}.json and {}.ram.bin; please attach both to a bug report.", prefix.string(), prefix.string());
    }
    catch (const std::exception &error)
    {
        spdlog::error("[PSX] [GPU] Could not save GPU error report: {}.", error.what());
    }
    spdlog::default_logger()->flush();
}
#endif

void __cdecl PSX::CommandR3000101(M2_EmuR3000 *cpu, int cmd, unsigned int **args)
{
    struct M2_EmuPSX *psx = cpu->Bus->Machine;
    switch (cmd)
    {
        case 6:
        {
            if (M2Fix::Game() == M2FixGame::MGS1) MGS1Session::Remove(psx);
            LoadImage(psx->MemoryDRAM, psx->ImageDRAM[2]);
            break;
        }

        default: break;
    }

    bool ret = M2Fix::GameInstance().EPIOnCommandCPU(cpu, cmd, args);
    if (ret) {
        M2Hook::GetInstance().Invoke<void>(CommandR3000101, cpu, cmd, args);
        if (cmd == 6 && M2Fix::Game() == M2FixGame::MGS1) {
            MGS1Session::Initialize(cpu);
        }
    }
}

void __cdecl PSX::CommandPSX101(M2_EmuPSX *psx, int cmd, unsigned int **args)
{
    bool ret = M2Fix::GameInstance().EPIOnMachineCommand(psx, cmd, args);
    if (ret) {
        M2Hook::GetInstance().Invoke<void>(CommandPSX101, psx, cmd, args);
    }
}

void PSX::Load()
{
    switch (M2Fix::Game())
    {
        case M2FixGame::MGS1:
        {
#ifndef _WIN64
            M2Hook::GetInstance().Hook(
                "8B 44 24 ?? 05 ?? ?? ?? ?? 83 F8 ?? 0F 87 ?? ?? "
                "?? ?? 53",
                0, PSX::CommandPSX, "[PSX] machine_psx_cmd"
            );

            M2Hook::GetInstance().Hook(
                "8B 44 24 ?? 48 83 F8 ?? 0F 87 ?? ?? ?? ?? FF 24 "
                "85 ?? ?? ?? ?? 8B 44 24",
                0, PSX::CommandR3000, "[PSX] cpu_r3000_cmd"
            );

            M2Hook::GetInstance().Hook(
                "83 EC 08 53 55 56 8B 35 ?? ?? ?? ?? 8B DA 8B E9",
                0, PSX::LoadModule, "[PSX] m2epi_load_module"
            );

#else
            M2Hook::GetInstance().Hook(
                "48 89 5C 24 18 48 89 74 24 20 57 48 83 EC 40 4D",
                0, PSX::CommandPSX, "[PSX] machine_psx_cmd"
            );

            M2Hook::GetInstance().Hook(
                "48 83 EC 38 FF CA 4D 8B D8 4C 8B D1 83 FA 0A 0F",
                0, PSX::CommandR3000, "[PSX] cpu_r3000_cmd"
            );

            M2Hook::GetInstance().Hook(
                "48 8B DA 48 8B F1 4D 85 C9 74 38 4C 8B 11 90 49",
                -0x11, PSX::LoadModule, "[PSX] m2epi_load_module"
            );

#endif

            break;
        }

        case M2FixGame::MGS1in4:
        {
            M2Hook::GetInstance().Hook(
                "40 57 48 83 EC 20 81 C2 FF 7F FF FF 4D 8B D0 48",
                0, PSX::CommandPSX, "[PSX] machine_psx_cmd"
            );

            M2Hook::GetInstance().Hook(
                "48 83 EC 38 FF CA 4D 8B D8 4C 8B D1 83 FA 0B 0F",
                0, PSX::CommandR3000, "[PSX] cpu_r3000_cmd"
            );

            M2Hook::GetInstance().Hook(
                "48 8B F9 4D 85 C9 74 3B 4C 8B 11 0F 1F 84 00 00",
                -0xD, PSX::LoadModule, "[PSX] m2epi_load_module"
            );

            break;
        }

        case M2FixGame::Darius101:
        {
            M2Hook::GetInstance().Hook(
                "8B 44 24 08 3D 04 90 00 00 0F 8F 5C 01 00 00 56",
                0, PSX::CommandPSX, "[PSX] machine_psx_cmd"
            );

            M2Hook::GetInstance().Hook(
                "55 8B EC 83 E4 F8 8B 45 0C 05 FF 7F FF FF 83 F8 "
                "04 77 64",
                0, PSX::CommandPSX101, "[PSX] machine_psx_101_cmd"
            );

            M2Hook::GetInstance().Hook(
                "8B 44 24 08 48 83 F8 09 0F 87 CE 00 00 00 FF 24",
                0, PSX::CommandR3000, "[PSX] cpu_r3000_cmd"
            );

            M2Hook::GetInstance().Hook(
                "8B 44 24 08 48 83 F8 08 0F 87 CE 00 00 00 FF 24",
                0, PSX::CommandR3000101, "[PSX] cpu_r3000_101_cmd"
            );

            M2Hook::GetInstance().Hook(
                "83 EC 08 53 55 56 8B 35 ?? ?? ?? ?? 8B DA 8B E9",
                0, PSX::LoadModule, "[PSX] m2epi_load_module"
            );

            break;
        }

        default: break;
    }

    switch (M2Fix::Game())
    {
        case M2FixGame::MGS1:
        case M2FixGame::MGS1in4:
        {
#ifndef _WIN64
            PSX::R3000_Decode = reinterpret_cast<PSXFUNCTION(__fastcall *)(uint32_t)>(
                M2Hook::GetInstance().Scan(
                    "8B C1 C1 E8 1A 85 C0 75 15 85 C9 75 06 B8",
                    0, "[PSX] r3000_decode"
                ));
#else
            PSX::R3000_Decode = reinterpret_cast<PSXFUNCTION(__fastcall *)(uint32_t)>(
                M2Hook::GetInstance().Scan(
                    "8B D1 C1 EA 1A 85 D2 75 21 85 C9 75 08 48",
                    0, "[PSX] r3000_decode"
                ));
#endif

            for (auto & rec : PSX::R3000_InstructionRecords) {
                auto & [label, record] = rec;

                PSXFUNCTION func = PSX::R3000_Decode(record.spec);
                if (record.index < 0) {
                    spdlog::info("[PSX] R3000 {} is {}.", label, fmt::ptr(func));
                    record.table = func;
                    continue;
                }

                record.table = reinterpret_cast<PSXFUNCTION *>(
                    M2Hook::GetInstance().Scan(
                        &func, sizeof(PSXFUNCTION),
                        - ((std::ptrdiff_t) sizeof(PSXFUNCTION) * record.index),
                        ("[PSX] R3000 " + label).c_str()
                    ));
            }

            break;
        }

        default: break;
    }

    switch (M2Fix::Game())
    {
        case M2FixGame::MGS1:
        {
#ifndef _WIN64
            M2Hook::GetInstance().MidHook(
                "8B D8 8B CA 8B 86 E0 00 00 00 99 03 D8 13 CA 0F",
                0, PSX::GTE_RotTransPersSX2, "[PSX] GTE::RotTransPersSX2"
            );
            MGS1Session::Load();
#else
            M2Hook::GetInstance().MidHook(
                "4D 0F AF C1 4C 03 C0 49 C1 F8 10 41 81 F8 00 FC",
                0, PSX::GTE_RotTransPersSX2, "[PSX] GTE::RotTransPersSX2"
            );

            M2Hook::GetInstance().MidHook(
                "49 0F AF D1 48 C1 FA 04 48 03 D0 48 C1 FA 0C 3B",
                0, PSX::GTE_RotTransPersSX2P, "[PSX] GTE::RotTransPersSX2P"
            );

            const auto setResolution = M2Hook::GetInstance().Scan(
                "89 43 14 3B C1 7E 05 89 4B 14 EB 02 8B C8 44 8B",
                0, "[PSX] GPU::SetResolution"
            );
            if (setResolution) {
                const bool hooked = M2Hook::GetInstance().MidHook(reinterpret_cast<void *>(setResolution),
                                                                  PSX::GPU_SetResolution, "[PSX] GPU::SetResolution");
                // The setter's epilogue: mov rbx, [rsp+38h]; mov [rsi], r8d.
                static constexpr uint8_t epilogue[] = { 0x48, 0x8B, 0x5C, 0x24, 0x38, 0x44, 0x89, 0x06 };
                if (hooked && std::memcmp(reinterpret_cast<const void *>(setResolution + 0x44), epilogue, sizeof(epilogue)) == 0) {
                    ResolutionReturn = setResolution + 0x44;
                }
            }

            if (ResolutionReturn) {
                M2Hook::GetInstance().MidHook(
                    "C7 43 10 00 0C 00 00 C7 43 14 00 08 00 00 44 89 6B 20",
                    0x0E, PSX::GPU_SetTargetLimit, "[PSX] GPU::SetTargetLimit"
                );
            }

            M2Hook::GetInstance().MidHook(
                "44 89 74 24 28 39 75 83 0F 84 2F 06 00 00 8B FE",
                0, PSX::GPU_SetSmoothing, "[PSX] GPU::SetSmoothing"
            );

            // The GP0 dispatch for polygons: index the eight-entry word-count
            // table by the command's textured/quad/gouraud bits, compare with
            // the FIFO depth, and if complete `mov rcx, rbx; call polygon`.
            // Hook lands on the `mov rcx, rbx`, with rdx still the FIFO.
            const auto polygonCommand = M2Hook::GetInstance().Find(
                "48 C1 E8 02 4C 8D 15 ?? ?? ?? ?? 83 E0 07 42 0F B6 84 10 ?? ?? ?? ?? 44 3B C0 7C 0F 48 8B CB E8",
                0x1C, "[PSX] GPU::PolygonCommand"
            );
            if (polygonCommand)
                M2Hook::GetInstance().MidHook(reinterpret_cast<void *>(polygonCommand),
                    PSX::GPU_PolygonCommand, "[PSX] GPU::PolygonCommand");

            auto &primitiveInit = M2Hook::GetInstance("psx_primitive_init", GetModuleHandleW(nullptr));
            const auto reload = primitiveInit.Find(
                "40 53 48 83 EC 20 48 8B D9 48 85 D2 0F 84 ?? ?? ?? ?? 44 8B 52 0C 45 33 C0 45 85 D2 0F 84 ?? ?? ?? ?? "
                "4C 8B 0A 49 BB 6D 61 63 68 69 6E 65 2F",
                0, "[PSX] Machine reload");
            if (!reload || !primitiveInit.Hook(reinterpret_cast<void *>(reload), ReloadMachine, "[PSX] Machine reload"))
                spdlog::debug("[MGS 1] DG_MakePrim initialization fix unavailable.");

            auto &diagnostics = M2Hook::GetInstance("psx_gpu_diagnostics", GetModuleHandleW(nullptr));
            const auto create = diagnostics.Find(
                "48 89 5C 24 08 48 89 74 24 18 48 89 7C 24 20 55 41 54 41 55 41 56 41 57 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 4C 8B F1 B9 98 00 00 00",
                0, "[PSX] Machine create"
            );
            const auto destroy = diagnostics.Find(
                "48 89 5C 24 08 57 48 83 EC 20 48 8B D9 BA 0A 00 00 00 48 8B 49 40 E8 ?? ?? ?? ?? 48 8B 7B 38 48 8B 47 38",
                0, "[PSX] Machine destroy"
            );
            const auto reject = diagnostics.Find(
                "45 8B C3 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 7C 24 58 C7 43 20 03 00 00 00 48 83 C4 40 5B C3",
                0, "[PSX] GPU::BadCommand"
            );
            auto &lifetime = M2Hook::GetInstance("psx_machine_lifetime", GetModuleHandleW(nullptr));
            const bool lifetimeInstalled = destroy && lifetime.Hook(reinterpret_cast<void *>(destroy),
                GPU_DiagnosticDestroyMachine, "[PSX] Machine destroy");
            if (!lifetimeInstalled)
            {
                spdlog::error("[MGS 1] [Session] Freecam, 60 FPS mode and capture features are unavailable: a required game hook failed.");
            }
            else
                MGS1Session::Load();

            if (!lifetimeInstalled || !create || !reject
                || !diagnostics.Hook(reinterpret_cast<void *>(create), GPU_DiagnosticCreateMachine, "[PSX] Machine create")
                || !diagnostics.MidHook(reinterpret_cast<void *>(reject), GPU_BadCommand, "[PSX] GPU::BadCommand"))
            {
                diagnostics.ClearHooks();
                spdlog::warn("[PSX] [GPU] GPU error reports unavailable: required hooks failed.");
            }
#endif

            break;
        }

        case M2FixGame::MGS1in4:
        {
            M2Hook::GetInstance().MidHook(
                "48 83 EC 48 F7 81 00 01 00 00 00 00 08 00 75 24",
                0, PSX::GTE_RotTransPersSX2, "[PSX] GTE::RotTransPersSX2"
            );

            break;
        }

        default: break;
    }
}

#include "m2fix.h"
#include "mgs1_session_state.h"
#include "mgs1_render_capture.h"
#include <map>

namespace
{
    std::mutex RegistryMutex;
    std::map<M2_EmuPSX *, std::shared_ptr<MGS1SessionState>> Sessions;
    // Removal is guaranteed before the native machine is destroyed.
    bool LifetimeBound = false;

#ifndef _WIN64
    M2Hook & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("mgs1_session", GetModuleHandleW(nullptr));
        return hooks;
    }

    void (*DestroyEntry)(M2_EmuPSX *) = nullptr;

    void DestroySession(M2_EmuPSX *machine)
    {
        MGS1Session::Remove(machine);
        Hooks().Invoke<void>(DestroySession, machine);
    }

    void BindLifetime(M2_EmuPSX *machine)
    {
        if (!machine->Methods || !machine->Methods->Destroy) {
            throw std::runtime_error("the emulator's machine destroy function was not found");
        }
        if (LifetimeBound) {
            if (machine->Methods->Destroy != DestroyEntry) {
                throw std::runtime_error("the emulator's machine destroy function changed");
            }
            return;
        }
        if (!Hooks().Hook(reinterpret_cast<void *>(machine->Methods->Destroy), DestroySession,
                "[MGS 1] [Session] Machine destroy")) {
            throw std::runtime_error("the machine destroy hook could not be installed");
        }
        DestroyEntry = machine->Methods->Destroy;
        LifetimeBound = true;
    }
#endif
} // namespace

std::shared_ptr<MGS1SessionState> MGS1Session::Find(M2_EmuPSX *machine)
{
    std::lock_guard lock(RegistryMutex);
    const auto found = Sessions.find(machine);
    return found == Sessions.end() ? nullptr : found->second;
}

std::shared_ptr<MGS1SessionState> MGS1Session::FindIf(
    bool (*match)(const M2_EmuPSX &, const void *), const void *context)
{
    std::lock_guard lock(RegistryMutex);
    for (const auto & [machine, session] : Sessions) {
        if (match(*machine, context)) {
            return session;
        }
    }
    return nullptr;
}

void MGS1Session::Load()
{
#ifdef _WIN64
    // The caller has hooked the native machine destructor, which calls Remove.
    LifetimeBound = true;
#endif
    MGS1RenderCapture::Load();
}

void MGS1Session::Initialize(M2_EmuR3000 *cpu)
{
    try {
#ifdef _WIN64
        if (!LifetimeBound) {
            if (M2Config::bFreecam) {
                spdlog::error("[MGS 1] [Freecam] Unavailable: a required game hook was not installed.");
            }
            return;
        }
#endif
        if (!cpu || !cpu->Bus || !cpu->Bus->Machine || !cpu->BufferDRAM || cpu->OffsetDRAM || cpu->SizeDRAM < 0x200000
            || cpu->SizeDRAM > 4 * 1024 * 1024) {
            throw std::runtime_error("unsupported native machine or RAM backing");
        }
        Remove(cpu->Bus->Machine);
        if (!MGS1RenderCapture::Available() && !M2Config::bFreecam) {
            return;
        }
        const auto context = MGS1GuestContext::Find(cpu);
#ifndef _WIN64
        BindLifetime(cpu->Bus->Machine);
#endif
        auto session = std::make_shared<MGS1SessionState>();
        session->machine = cpu->Bus->Machine;
        session->cpu = cpu;
        session->ram = cpu->BufferDRAM;
        session->ramSize = cpu->SizeDRAM;
        session->pipeline = context.pipeline;
        session->freecam = MGS1Freecam::Create(context, { M2Config::bFreecam, M2Config::fFreecamSpeed,
            M2Config::fFreecamMouseSensitivity, M2Config::fFreecamStickSensitivity });
        MGS1RenderCapture::Attach(*session, context);

        std::lock_guard lock(RegistryMutex);
        Sessions.emplace(session->machine, std::move(session));
    }
    catch (const std::exception & error) {
        spdlog::error("[MGS 1] [Session] Setup failed: {}. Freecam, 60 FPS mode and capture features are unavailable.", error.what());
    }
}

void MGS1Session::OnCounter(M2_EmuR3000 *cpu)
{
    MGS1RenderCapture::OnCounter(cpu);
    if (!M2Config::bFreecam) {
        return;
    }
    if (!cpu || !cpu->Bus) {
        return;
    }
    const auto session = Find(cpu->Bus->Machine);
    if (!session) {
        return;
    }
    std::lock_guard lock(session->mutex);
    if (session->freecam && M2Config::bFreecam) {
        MGS1Freecam::OnCounter(*session->freecam, cpu);
    }
}

void MGS1Session::Remove(M2_EmuPSX *machine)
{
    std::shared_ptr<MGS1SessionState> session;
    {
        std::lock_guard lock(RegistryMutex);
        const auto found = Sessions.find(machine);
        if (found == Sessions.end()) {
            return;
        }
        session = found->second;
        Sessions.erase(found);
    }
    // Other threads may still hold the session; retire what reaches into the guest.
    std::lock_guard lock(session->mutex);
    session->freecam.reset();
    MGS1RenderCapture::Detach(*session);
}

#include "mgs1_freecam.h"
#include "mgs1_guest_context.h"
#include "m2/psx.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <spdlog/spdlog.h>
#include <chrono>
#include <atomic>
#include <mutex>
#include <utility>

namespace
{
    using namespace MGS1FreecamCamera;

    HWND FocusedWindow()
    {
        const auto window = GetForegroundWindow();
        DWORD process = 0;
        if (window) {
            GetWindowThreadProcessId(window, &process);
        }
        return process == GetCurrentProcessId() ? window : nullptr;
    }

    struct InputState
    {
        std::atomic<bool> active = false;
        std::atomic<bool> disabled = false;
        // Last frame the freecam drew; controller capture lapses when the game stops rendering (e.g. menus).
        std::atomic<std::chrono::steady_clock::rep> drawn = 0;
    };
    std::mutex InputMutex;
    std::weak_ptr<InputState> Input;

    std::shared_ptr<InputState> CurrentInput()
    {
        std::lock_guard lock(InputMutex);
        return Input.lock();
    }

    constexpr auto PadLapse = std::chrono::milliseconds(250);

    struct PadSlot
    {
        PadSample sample;
        std::chrono::steady_clock::time_point time {};
    };
    std::mutex PadMutex;
    std::array<PadSlot, 8> Pads;

    PadSample CurrentPads(std::chrono::steady_clock::time_point now)
    {
        std::array<PadSample, 8> fresh;
        size_t count = 0;
        std::lock_guard lock(PadMutex);
        for (const auto & slot : Pads) {
            if (now - slot.time < PadLapse) {
                fresh[count++] = slot.sample;
            }
        }
        return CombinePads(std::span(fresh.data(), count));
    }

    struct MouseLook
    {
        std::optional<POINT> anchor;
        POINT center {};
        HWND window = nullptr;

        void Release(HWND focused)
        {
            if (anchor && focused == window && !SetCursorPos(anchor->x, anchor->y)) {
                spdlog::error("[MGS 1] [Freecam] Cannot restore mouse cursor (Windows error {}).", GetLastError());
            }
            anchor.reset();
            window = nullptr;
        }

        std::optional<std::pair<double, double>> Sample(HWND focused)
        {
            RECT client {};
            POINT cursor {};
            if (!GetClientRect(focused, &client) || !GetCursorPos(&cursor)) {
                throw std::runtime_error("cannot sample mouse cursor");
            }
            POINT nextCenter { (client.left + client.right) / 2, (client.top + client.bottom) / 2 };
            if (!ClientToScreen(focused, &nextCenter)) {
                throw std::runtime_error("cannot locate game window");
            }
            POINT clientCursor = cursor;
            if (!ScreenToClient(focused, &clientCursor)) {
                throw std::runtime_error("cannot locate mouse in game window");
            }
            if (!anchor
                && (clientCursor.x < client.left || clientCursor.x >= client.right || clientCursor.y < client.top
                    || clientCursor.y >= client.bottom)) {
                return {};
            }
            const bool continuing = anchor && window == focused && center.x == nextCenter.x && center.y == nextCenter.y;
            const std::pair<double, double> delta = continuing
                ? std::pair { static_cast<double>(cursor.x) - center.x, static_cast<double>(cursor.y) - center.y }
                : std::pair { 0.0, 0.0 };
            if (!anchor) {
                anchor = cursor;
            }
            window = focused;
            center = nextCenter;
            if (!SetCursorPos(center.x, center.y)) {
                throw std::runtime_error("cannot center mouse cursor");
            }
            return delta;
        }
    };

    bool Down(int key)
    {
        return (GetAsyncKeyState(key) & 0x8000) != 0;
    }
} // namespace

struct MGS1Freecam::Runtime
{
    MGS1GuestContext context;
    RenderView render;
    Camera camera;
    Settings settings;
    Toggle toggle;
    Toggle recenter;
    MouseLook mouse;
    bool observedRender = false;
    bool available = true;
    std::chrono::steady_clock::time_point last {};
    std::shared_ptr<InputState> input = std::make_shared<InputState>();

    Runtime(const MGS1GuestContext & context, Settings settings) : context(context), settings(settings) {}
    ~Runtime()
    {
        input->active.store(false, std::memory_order_relaxed);
        render.Restore();
        mouse.Release(FocusedWindow());
    }

    void Update()
    {
        const auto window = FocusedWindow();
        const auto now = std::chrono::steady_clock::now();
        const auto seconds = last == decltype(last) {} ? 0.0 : std::chrono::duration<double>(now - last).count();
        last = window ? now : decltype(last) {};
        const auto pad = window ? CurrentPads(now) : PadSample {};
        if (toggle.Pressed(window != nullptr, Down(VK_F9) || (pad.buttons & Pad::Toggle) == Pad::Toggle)) {
            if (input->active.load(std::memory_order_relaxed)) {
                input->active.store(false, std::memory_order_relaxed);
                spdlog::info("[MGS 1] [Freecam] Disabled.");
            } else {
                try {
                    camera = Camera::Capture(ReadView(context.ram, context.pipeline.channel).eye);
                    if (!PostMessageW(window, WM_LBUTTONUP, 0, 0)) {
                        throw std::runtime_error("cannot release the game's held mouse button");
                    }
                    input->active.store(true, std::memory_order_relaxed);
                    spdlog::info("[MGS 1] [Freecam] Enabled.");
                }
                catch (const std::runtime_error & error) {
                    spdlog::warn("[MGS 1] [Freecam] Cannot enable yet: {}.", error.what());
                }
            }
        }
        const bool reset = recenter.Pressed(window != nullptr, (pad.buttons & Pad::Triangle) != 0);
        if (input->active.load(std::memory_order_relaxed) && window) {
            if (reset) {
                try {
                    camera = Camera::Capture(ReadView(context.ram, context.pipeline.channel).eye);
                }
                catch (const std::runtime_error & error) {
                    spdlog::warn("[MGS 1] [Freecam] Cannot return to the game camera yet: {}.", error.what());
                }
            }
            if (Down(VK_LBUTTON)) {
                if (const auto delta = mouse.Sample(window)) {
                    camera.Aim(delta->first, delta->second, settings.mouseSensitivity);
                }
            } else {
                mouse.Release(window);
            }
            const auto keys = ReadMovement(Down);
            const auto stick = ReadPadMovement(pad);
            const auto turn = std::min(seconds, 0.1) * settings.stickSensitivity;
            camera.Aim(stick.lookX * turn, stick.lookY * turn, 1.0);
            const auto axis = [](double a, double b) {
                return std::clamp(a + b, -1.0, 1.0);
            };
            camera.Move(axis(keys.forward, stick.forward), axis(keys.right, stick.right), axis(keys.up, stick.up),
                seconds, settings.speed, keys.fast || stick.fast);
        } else {
            mouse.Release(window);
        }
        if (input->active.load(std::memory_order_relaxed)) {
            render.Apply(context.ram, context.pipeline.channel, camera.Matrices());
            input->drawn.store(now.time_since_epoch().count(), std::memory_order_relaxed);
        }
    }
};

void MGS1Freecam::Deleter::operator()(Runtime *runtime) const
{
    delete runtime;
}

MGS1Freecam::Owner MGS1Freecam::Create(const MGS1GuestContext & context, Settings settings)
{
    Owner runtime = settings.enabled ? Owner(new Runtime(context, settings)) : Owner {};
    {
        std::lock_guard lock(InputMutex);
        if (const auto previous = Input.lock()) {
            previous->disabled.store(true, std::memory_order_relaxed);
            previous->active.store(false, std::memory_order_relaxed);
        }
        Input = runtime ? runtime->input : std::weak_ptr<InputState> {};
    }
    if (runtime) {
        spdlog::info("[MGS 1] [Freecam] Ready; press F9 or L3 + R3 to toggle, hold left mouse to aim.");
    }
    return runtime;
}

void MGS1Freecam::OnCounter(Runtime & runtime, M2_EmuR3000 *cpu)
{
    if (!runtime.available || cpu != runtime.context.cpu) {
        return;
    }
    if (cpu->BufferDRAM != runtime.context.ram.data() || cpu->SizeDRAM != runtime.context.ram.size()) {
        runtime.input->active.store(false, std::memory_order_relaxed);
        runtime.mouse.Release(FocusedWindow());
        // The old backing may already be gone; never restore into a new owner.
        runtime.render = {};
        runtime.available = false;
        spdlog::error("[MGS 1] [Freecam] Disabled until the game reboots: emulated memory changed.");
        return;
    }
    if (runtime.input->disabled.load(std::memory_order_relaxed)) {
        runtime.render.Restore();
        runtime.mouse.Release(FocusedWindow());
        runtime.available = false;
        return;
    }
    const auto caller = cpu->Reg[31] & 0x1FFFFFFF;
    try {
        if (caller == runtime.context.pipeline.end) {
            runtime.render.End();
        } else if (caller == runtime.context.pipeline.begin) {
            const auto count = cpu->Reg[runtime.context.pipeline.counter];
            if (runtime.render.Begin(count)) {
                if (!runtime.observedRender) {
                    runtime.observedRender = true;
                    spdlog::debug("[MGS 1] [Freecam] Native render hook active ({} units).", count);
                }
                runtime.Update();
            }
        }
    }
    catch (const std::runtime_error & error) {
        runtime.input->active.store(false, std::memory_order_relaxed);
        runtime.render.Restore();
        runtime.mouse.Release(FocusedWindow());
        runtime.available = false;
        spdlog::error("[MGS 1] [Freecam] Disabled: {}.", error.what());
    }
}

bool MGS1Freecam::CapturesInput()
{
    const auto input = CurrentInput();
    return input && !input->disabled.load(std::memory_order_relaxed) && input->active.load(std::memory_order_relaxed);
}

bool MGS1Freecam::CapturesMouseMessage(unsigned message)
{
    return MGS1FreecamCamera::CapturesMouseMessage(message, CapturesInput());
}

void MGS1Freecam::FilterKeyboard(std::span<unsigned char, 256> keys)
{
    if (!CapturesInput()) {
        return;
    }
    std::array<unsigned char, 8> scans {};
    constexpr std::array<unsigned, 8> capturedKeys { 'W', 'A', 'S', 'D', 'Q', 'E', VK_LSHIFT, VK_RSHIFT };
    const auto window = FocusedWindow();
    const auto layout = GetKeyboardLayout(window ? GetWindowThreadProcessId(window, nullptr) : 0);
    for (size_t i = 0; i < scans.size(); ++i) {
        const auto scan = MapVirtualKeyExW(capturedKeys[i], MAPVK_VK_TO_VSC, layout);
        if (scan == 0 || scan > 0x7F) {
            Disable("cannot map freecam controls to keyboard scan codes");
            return;
        }
        scans[i] = static_cast<unsigned char>(scan);
    }
    MGS1FreecamCamera::FilterKeyboard(keys, scans, CapturesInput());
}

void MGS1Freecam::FilterController(unsigned index, std::span<unsigned char, Pad::StateSize> state)
{
    const auto now = std::chrono::steady_clock::now();
    if (index < Pads.size()) {
        std::lock_guard lock(PadMutex);
        Pads[index] = { ReadPad(state), now };
    }
    const auto input = CurrentInput();
    const bool active = input && !input->disabled.load(std::memory_order_relaxed)
        && input->active.load(std::memory_order_relaxed)
        && now.time_since_epoch().count() - input->drawn.load(std::memory_order_relaxed)
            < std::chrono::duration_cast<std::chrono::steady_clock::duration>(PadLapse).count();
    MGS1FreecamCamera::FilterPad(state, active);
}

void MGS1Freecam::Disable(const char *reason)
{
    if (const auto input = CurrentInput()) {
        input->disabled.store(true, std::memory_order_relaxed);
        input->active.store(false, std::memory_order_relaxed);
    }
    spdlog::error("[MGS 1] [Freecam] Disabled: {}.", reason);
}

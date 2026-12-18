#include "analog.h"

#include "m2fix.h"
#include "mgs1_freecam.h"

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#pragma comment(lib, "dxguid.lib")

namespace
{
    M2Hook &InputHooks()
    {
        static auto &hooks = M2Hook::GetInstance("mgs1_freecam_input", GetModuleHandleW(nullptr));
        return hooks;
    }

    template<typename Device>
    HRESULT WINAPI KeyboardState(Device *device, DWORD size, void *data)
    {
        const auto result = InputHooks().VirtualInvoke<HRESULT>(KeyboardState<Device>, device, size, data);
        if (SUCCEEDED(result) && data && size == 256 && MGS1Freecam::CapturesInput()) {
            DIDEVCAPS caps {};
            caps.dwSize = sizeof(caps);
            if (FAILED(device->GetCapabilities(&caps))) {
                MGS1Freecam::Disable("cannot identify the DirectInput keyboard");
            } else if (GET_DIDEVICE_TYPE(caps.dwDevType) == DI8DEVTYPE_KEYBOARD) {
                MGS1Freecam::FilterKeyboard(std::span<unsigned char, 256>(static_cast<unsigned char *>(data), 256));
            }
        }
        return result;
    }

    template<typename Input, typename Device>
    HRESULT WINAPI CreateKeyboard(Input *input, REFGUID guid, Device **device, IUnknown *outer)
    {
        // The invoke helper forwards by value; native REFGUID arguments need their ABI pointer.
        const auto result = InputHooks().VirtualInvoke<HRESULT>(CreateKeyboard<Input, Device>,
            input, &guid, device, outer);
        if (SUCCEEDED(result) && device && *device && IsEqualGUID(guid, GUID_SysKeyboard)
            && !InputHooks().VirtualInlineHook<0, KeyboardState<Device>>(
                *device, &Device::GetDeviceState, "[MGS 1] [Freecam] Keyboard control filter"))
            spdlog::warn("[MGS 1] [Freecam] Cannot block freecam keys; the game will also receive them while freecam is on.");
        return result;
    }

    HRESULT WINAPI CreateInput(HINSTANCE instance, DWORD version, REFIID iid, void **input, IUnknown *outer)
    {
        const auto result = InputHooks().Invoke<HRESULT>(CreateInput, instance, version, &iid, input, outer);
        if (SUCCEEDED(result) && input && *input) {
            bool hooked = false;
            if (IsEqualIID(iid, IID_IDirectInput8A))
                hooked = InputHooks().VirtualInlineHook<0, CreateKeyboard<IDirectInput8A, IDirectInputDevice8A>>(
                    static_cast<IDirectInput8A *>(*input), &IDirectInput8A::CreateDevice,
                                        "[MGS 1] [Freecam] Keyboard device creation");
            else if (IsEqualIID(iid, IID_IDirectInput8W))
                hooked = InputHooks().VirtualInlineHook<0, CreateKeyboard<IDirectInput8W, IDirectInputDevice8W>>(
                    static_cast<IDirectInput8W *>(*input), &IDirectInput8W::CreateDevice,
                    "[MGS 1] [Freecam] Keyboard device creation");
            if (!hooked) spdlog::warn("[MGS 1] [Freecam] Cannot block freecam keys; the game will also receive them while freecam is on.");
        }
        return result;
    }

    LRESULT CALLBACK GameWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (MGS1Freecam::CapturesMouseMessage(message)) return 0;
        return InputHooks().Invoke<LRESULT>(GameWindowProc, window, message, wParam, lParam);
    }

#ifdef _WIN64
    // Fills one controller's state from Steam Input or XInput before scripts and the emulator read it.
    uintptr_t __fastcall ControllerState(void *hub, unsigned index, unsigned char *state)
    {
        const auto result = InputHooks().Invoke<uintptr_t>(ControllerState, hub, index, state);
        if (state) MGS1Freecam::FilterController(index, std::span<unsigned char, 48>(state, 48));
        return result;
    }
#endif

    ATOM WINAPI RegisterInputWindowClass(const WNDCLASSEXA *windowClass)
    {
        const auto result = InputHooks().Invoke<ATOM>(RegisterInputWindowClass, windowClass);
        static WNDPROC hooked = nullptr;
        if (result && windowClass
            && windowClass->hInstance == GetModuleHandleW(nullptr)
            && InputHooks().Contains(reinterpret_cast<uintptr_t>(windowClass->lpfnWndProc), 1)
            && windowClass->lpfnWndProc != hooked) {
            if (!hooked && InputHooks().Hook(reinterpret_cast<void *>(windowClass->lpfnWndProc),
                GameWindowProc, "[MGS 1] [Freecam] Left mouse filter"))
                hooked = windowClass->lpfnWndProc;
            else
                spdlog::warn("[MGS 1] [Freecam] Cannot block the left mouse button; the game will also receive it while freecam is on.");
        }
        return result;
    }
}

unsigned char *Analog::GetPadState()
{
    return PadState;
}

#ifndef _WIN64
uintptr_t __fastcall Analog::ReadPad(unsigned char *addr, unsigned int id, unsigned char *state)
#else
uintptr_t __fastcall Analog::ReadPad(unsigned char *state, unsigned int id, unsigned char *addr)
#endif
{
    if (PadState != state) {
        spdlog::info("[Emulator] Pad state is {}.", fmt::ptr(state));
    }

    PadState = state;
#ifndef _WIN64
    return M2Hook::GetInstance().Invoke<uintptr_t>(ReadPad, addr, id, state);
#else
    return M2Hook::GetInstance().Invoke<uintptr_t>(ReadPad, state, id, addr);
#endif
}

void Analog::Load()
{
    bool ret = false;

    switch (M2Fix::Game())
    {
        case M2FixGame::MGS1:
        {
            if (M2Config::bFreecam) {
                const auto library = LoadLibraryW(L"dinput8.dll");
                const auto create = library ? GetProcAddress(library, "DirectInput8Create") : nullptr;
                if (!create || !InputHooks().Hook(create, CreateInput, "[MGS 1] [Freecam] DirectInput8Create"))
                    spdlog::warn("[MGS 1] [Freecam] Cannot block freecam keys; the game will also receive them while freecam is on.");
                if (!InputHooks().Hook(reinterpret_cast<void *>(&RegisterClassExA), RegisterInputWindowClass,
                    "[MGS 1] [Freecam] Game window registration"))
                    spdlog::warn("[MGS 1] [Freecam] Cannot block the left mouse button; the game will also receive it while freecam is on.");
#ifdef _WIN64
                if (!InputHooks().Hook(
                    "48 8B C4 48 89 58 08 48 89 68 20 56 57 41 55 41 56 41 57 48 81 EC B0 00 00 00 0F 29 70 C8 0F 29 78 B8",
                    0, ControllerState, "[MGS 1] [Freecam] Controller state"))
                    spdlog::warn("[MGS 1] [Freecam] Controller controls are unavailable; use the keyboard and mouse.");
#endif
            }
#ifndef _WIN64
            if (M2Config::bAnalog.has_value() && M2Config::bAnalog.value())
            {
                M2Hook::GetInstance().Hook(
                    "C7 44 24 08 F3 5A 00 00 C7 44 24 0C 00 00 00 00",
                    0, ReadPad, "[Analog] sio_read_pad"
                );

                M2Hook::GetInstance().Patch(
                    "88 4C 10 44 83 FB 06 7C 86 8B 44 24 18 45 89 6C", 0,
                    "90 90 90 90",
                    "[Analog] sio_update_pad"
                );

                if (M2Config::bSwapSticks.has_value() && M2Config::bSwapSticks.value())
                {
                    M2Hook::GetInstance().Patch(
                        "66 89 4F 0C F3 0F 2C C0 0F B7 C0 66 89 47 0E 75", 0,
                        "66 89 4F 08 F3 0F 2C C0 0F B7 C0 66 89 47 0A 75",
                        "[Analog] MInputHubDM::GetWin"
                    );
                }
            }
#else
            if (M2Config::bAnalog.has_value() && M2Config::bAnalog.value())
            {
                M2Hook::GetInstance().Hook(
                    "48 C7 45 F0 F3 5A 00 00 41 0F B6 54 09 45 44 0F",
                    -0x30, ReadPad, "[Analog] sio_read_pad"
                );

                M2Hook::GetInstance().Patch(
                    "88 44 2F 58 83 FE 02 0F 8C 77 FD FF FF 48 8B 5C", 0,
                    "90 90 90 90",
                    "[Analog] sio_update_pad"
                );
            }
#endif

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
            if (M2Config::bRemoveDeadzone)
            {
                M2Hook::GetInstance().Patch(
                    "C7 44 24 1C 52 3D 00 00", 0,
                    "C7 44 24 1C 00 00 00 00",
                    "[Analog] MInputSteam::DeadzoneAxis1"
                );

                M2Hook::GetInstance().Patch(
                    "C7 44 24 1C 9A 40 00 00", 0,
                    "C7 44 24 1C 00 00 00 00",
                    "[Analog] MInputSteam::DeadzoneAxis2"
                );
            }
#else
            if (M2Config::bRemoveDeadzone)
            {
                ret = M2Hook::GetInstance().Patch(
                    "41 BB 52 3D 00 00", 0,
                    "41 BB 00 00 00 00",
                    "[Analog] MInputSteam::DeadzoneAxis1"
                );
                if (!ret) {
                    M2Hook::GetInstance().Patch(
                        "41 BD 52 3D 00 00", 0,
                        "41 BD 00 00 00 00",
                        "[Analog] MInputSteam::DeadzoneAxis1"
                    );
                }

                ret = M2Hook::GetInstance().Patch(
                    "41 BB E2 43 00 00", 0,
                    "41 BB 00 00 00 00",
                    "[Analog] MInputSteam::DeadzoneAxis2"
                );
                if (!ret) {
                    M2Hook::GetInstance().Patch(
                        "41 BD 9A 40 00 00", 0,
                        "41 BD 00 00 00 00",
                        "[Analog] MInputSteam::DeadzoneAxis2"
                    );
                }
            }
#endif

            break;
        }

        default: break;
    }
}

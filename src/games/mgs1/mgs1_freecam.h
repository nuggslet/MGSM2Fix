#pragma once

#include <span>
#include <memory>

struct M2_EmuR3000;
struct MGS1GuestContext;

class MGS1Freecam
{
public:
    struct Settings
    {
        bool enabled;
        float speed, mouseSensitivity;
        float stickSensitivity = 120;
    };

    struct Runtime;
    struct Deleter
    {
        void operator()(Runtime *runtime) const;
    };
    using Owner = std::unique_ptr<Runtime, Deleter>;

    static Owner Create(const MGS1GuestContext & context, Settings settings);
    static void OnCounter(Runtime & runtime, M2_EmuR3000 *cpu);
    static bool CapturesInput();
    static bool CapturesMouseMessage(unsigned message);
    static void FilterKeyboard(std::span<unsigned char, 256> keys);
    static void FilterController(unsigned index, std::span<unsigned char, 48> state);
    static void Disable(const char *reason);
};

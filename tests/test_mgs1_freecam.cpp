#include "mgs1_freecam_camera.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

#ifdef MGS1_FREECAM_RUNTIME_TEST
#include "m2/psx.h"
#include "mgs1_freecam.h"
#include "mgs1_guest_context.h"
#include <memory>
#include <sstream>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/ostream_sink.h>
#endif

using namespace MGS1FreecamCamera;

static void Put(std::vector<unsigned char> &ram, size_t at, uint32_t word)
{
    std::memcpy(ram.data() + at, &word, sizeof(word));
}

static std::vector<unsigned char> Fixture(bool integral)
{
    std::vector<unsigned char> ram(0x10000, 0xCC);
    constexpr size_t at = 0x100;
    Put(ram, at - 16, 0x3C138000);
    Put(ram, at - 12, 0x3C04F200);
    Put(ram, at - 8, 0x0C001000);
    Put(ram, at - 4, 0x34840001);
    const std::vector<uint32_t> words = integral
        ? std::vector<uint32_t>{0xA6220000, 0x26310002, 0x26642000, 0x02802821,
            0x8E420000, 0x26520004, 0x0040F809, 0x2610FFFF, 0x1E00FFF4, 0,
            0x3C04F200, 0x0C001000, 0x34840001, 0xA6220000, 0x26310002}
        : std::vector<uint32_t>{0xA6020000, 0x26100002, 0x3C048000, 0x24842000,
            0x02602821, 0x8E420000, 0x26520004, 0x0040F809, 0x2631FFFF, 0x1E20FFF3, 0,
            0x3C04F200, 0x0C001000, 0x34840001, 0xA6020000, 0x26100002};
    for (size_t i = 0; i < words.size(); ++i) Put(ram, at + i * 4, words[i]);
    return ram;
}

static void Math()
{
    Camera camera;
    camera.position = {100, 200, 300};
    auto view = camera.Matrices();
    assert(view.eye.rotation == (std::array<int16_t, 9>{-4096, 0, 0, 0, -4096, 0, 0, 0, 4096}));
    camera.Move(1, 0, 0, 0.1, 1000, false);
    assert(std::abs(camera.position.z - 400) < 0.0001);
    camera.Move(0, 1, 0, 0.1, 1000, false);
    assert(std::abs(camera.position.x) < 0.0001);
    camera.Move(0, 0, 1, 0.1, 1000, true);
    assert(std::abs(camera.position.y - 600) < 0.0001);
    camera.position = {};
    camera.Move(1, 1, 1, 0.1, 1000, false);
    assert(std::abs(std::sqrt(camera.position.Dot(camera.position)) - 100) < 0.0001);
    Camera slow, fast;
    for (int i = 0; i < 10; ++i) slow.Move(1, 0, 0, 0.1, 3000, false);
    for (int i = 0; i < 100; ++i) fast.Move(1, 0, 0, 0.01, 3000, false);
    assert(std::abs(slow.position.z - fast.position.z) < 0.0001);
    Camera stalled;
    stalled.Move(1, 0, 0, 30, 1000, false);
    assert(stalled.position.z == 100);
    camera.Aim(600, -600, 0.15);
    assert(std::abs(camera.yaw - Pi / 2) < 0.0001);
    assert(camera.pitch > 1.5 && camera.pitch < Pi / 2);
    camera.Move(0, 0, 1, 0.1, 1e9, true);
    assert(camera.position.y == PositionLimit);
    for (const auto yaw : {-3.0, -1.0, 0.0, 1.0, 3.0})
        for (const auto pitch : {-1.5, -0.5, 0.0, 0.5, 1.5})
            for (const auto roll : {-0.8, 0.0, 0.8})
            {
                Camera source;
                source.position = {-3000, 4000, 5000};
                source.yaw = yaw;
                source.pitch = pitch;
                source.roll = roll;
                const auto matrices = source.Matrices();
                const auto roundtrip = Camera::Capture(matrices.eye).Matrices();
                for (size_t i = 0; i < 9; ++i) {
                    assert(std::abs(roundtrip.eye.rotation[i] - matrices.eye.rotation[i]) <= 2);
                    assert(matrices.inverse.rotation[i] == matrices.eye.rotation[(i % 3) * 3 + i / 3]);
                }
                for (size_t row = 0; row < 3; ++row) {
                    double projected = matrices.inverse.position[row];
                    for (size_t column = 0; column < 3; ++column)
                        projected += matrices.inverse.rotation[row * 3 + column] * source.Matrices().eye.position[column] / Scale;
                    assert(std::abs(projected) <= 1.001);
                }
            }
    bool rejected = false;
    try { (void)Camera::Capture(Matrix{}); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
}

static void InputPolicy()
{
    constexpr std::array<unsigned char, 8> captured {0x11, 0x1E, 0x1F, 0x20, 0x10, 0x12, 0x2A, 0x36};
    std::array<unsigned char, 256> keyboard;
    for (size_t key = 0; key < keyboard.size(); ++key) keyboard[key] = static_cast<unsigned char>(key | 0x80);
    const auto unfiltered = keyboard;
    FilterKeyboard(keyboard, captured, false);
    assert(keyboard == unfiltered);
    FilterKeyboard(keyboard, captured, true);
    for (size_t key = 0; key < keyboard.size(); ++key) {
        const bool blocked = std::find(captured.begin(), captured.end(), key) != captured.end();
        assert(keyboard[key] == (blocked ? (unfiltered[key] & 0x7F) : unfiltered[key]));
    }
    keyboard = unfiltered;
    FilterKeyboard(keyboard, captured, false);
    assert(keyboard == unfiltered);
    constexpr std::array<unsigned char, 8> azerty {0x2C, 0x10, 0x1F, 0x20, 0x1E, 0x12, 0x2A, 0x36};
    FilterKeyboard(keyboard, azerty, true);
    for (size_t key = 0; key < keyboard.size(); ++key) {
        const bool blocked = std::find(azerty.begin(), azerty.end(), key) != azerty.end();
        assert(keyboard[key] == (blocked ? (unfiltered[key] & 0x7F) : unfiltered[key]));
    }

    for (unsigned message = 0; message < 0x300; ++message) {
        assert(!CapturesMouseMessage(message, false));
        assert(CapturesMouseMessage(message, true) == (message == 0x201 || message == 0x203));
    }

    std::array<bool, 256> held {}, queried {};
    for (const auto arrow : {0x25, 0x26, 0x27, 0x28}) held[arrow] = true;
    const auto down = [&](int key) {
        queried[key] = true;
        return held[key];
    };
    auto movement = ReadMovement(down);
    assert(movement.forward == 0 && movement.right == 0 && movement.up == 0 && !movement.fast);
    for (const auto arrow : {0x25, 0x26, 0x27, 0x28}) assert(!queried[arrow]);
    held['W'] = held['D'] = held['E'] = held[0x10] = true;
    movement = ReadMovement(down);
    assert(movement.forward == 1 && movement.right == 1 && movement.up == 1 && movement.fast);
    held['W'] = held['D'] = held['E'] = held[0x10] = false;
    held['S'] = held['A'] = held['Q'] = true;
    movement = ReadMovement(down);
    assert(movement.forward == -1 && movement.right == -1 && movement.up == -1 && !movement.fast);
}

static void Boundaries()
{
    for (const bool integral : {false, true}) {
        auto ram = Fixture(integral);
        const auto pipeline = FindPipeline(ram);
        assert(pipeline && pipeline->begin == 0x100 && pipeline->channel == 0x2000);
        assert(pipeline->counter == (integral ? 16u : 17u));
        assert(pipeline->end == (integral ? 0x134u : 0x138u));
        assert(!Probe(ram, 0) && !Probe(ram, 0xFFFFFFFC) && !Probe(ram, 0x101));
        for (const int at : {-12, -8, -4, 0, 4, 16, 20, 24, 28, 32, 36}) {
            auto damaged = ram;
            Put(damaged, static_cast<size_t>(0x100 + at), 0xFFFFFFFF);
            assert(!Probe(damaged, 0x100));
        }
        std::copy_n(ram.begin() + 0xF0, 88, ram.begin() + 0x3F0);
        bool rejected = false;
        try { (void)FindPipeline(ram); }
        catch (const std::runtime_error &) { rejected = true; }
        assert(rejected);
    }

    Toggle toggle;
    assert(!toggle.Pressed(true, true));
    assert(!toggle.Pressed(true, false));
    assert(toggle.Pressed(true, true));
    assert(!toggle.Pressed(true, true));
    assert(!toggle.Pressed(false, false));
    assert(!toggle.Pressed(true, true));
    assert(!toggle.Pressed(true, false));
    assert(toggle.Pressed(true, true));
}

static void Restoration()
{
    auto ram = Fixture(true);
    Camera vanilla, detached;
    vanilla.position = {100, 200, 300};
    detached.position = {-100, 500, -300};
    const auto originalView = vanilla.Matrices();
    std::memcpy(ram.data() + 0x2010, &originalView, sizeof(originalView));
    const auto original = ram;
    RenderView render;
    render.Apply(ram, 0x2000, detached.Matrices());
    assert(ReadView(ram, 0x2000).eye.position[0] == -100);
    bool rejected = false;
    try { render.Apply(ram, 0x2000, detached.Matrices()); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
    render.Restore();
    assert(ram == original);
    render.Restore();
    assert(ram == original);
    vanilla.position.x = 900;
    const auto nextView = vanilla.Matrices();
    std::memcpy(ram.data() + 0x2010, &nextView, sizeof(nextView));
    const auto next = ram;
    render.Apply(ram, 0x2000, detached.Matrices());
    render.Restore();
    assert(ram == next && ReadView(ram, 0x2000).eye.position[0] == 900);
    rejected = false;
    try { render.Apply(ram, 0xFFFFFFF0, detached.Matrices()); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected && ram == next);

    for (const unsigned units : {1u, 7u}) {
        assert(render.Begin(units));
        render.Apply(ram, 0x2000, detached.Matrices());
        for (auto count = units - 1; count > 0; --count) {
            assert(!render.Begin(count));
            assert(ReadView(ram, 0x2000).eye.position[0] == -100);
        }
        render.End();
        assert(ram == next);

        assert(render.Begin(units));
        for (auto count = units - 1; count > 0; --count) assert(!render.Begin(count));
        render.End();
        assert(ram == next);
    }

    for (const unsigned invalid : {0u, 2u, 6u, 8u}) {
        rejected = false;
        try { (void)render.Begin(invalid); }
        catch (const std::runtime_error &) { rejected = true; }
        assert(rejected && ram == next);
    }
    for (const unsigned invalid : {0u, 5u, 7u}) {
        assert(render.Begin(7));
        render.Apply(ram, 0x2000, detached.Matrices());
        rejected = false;
        try { (void)render.Begin(invalid); }
        catch (const std::runtime_error &) { rejected = true; }
        assert(rejected);
        render.Restore();
        assert(ram == next);
    }
    assert(render.Begin(7));
    render.Apply(ram, 0x2000, detached.Matrices());
    rejected = false;
    try { render.End(); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
    render.Restore();
    assert(ram == next);
}

#ifdef MGS1_FREECAM_RUNTIME_TEST
static void NativeRuntime()
{
    std::ostringstream messages;
    const auto previousLogger = spdlog::default_logger();
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("freecam-test",
        std::make_shared<spdlog::sinks::ostream_sink_mt>(messages)));
    spdlog::default_logger()->set_level(spdlog::level::debug);
    for (const bool integral : {false, true}) {
        auto ram = Fixture(integral);
        const auto original = ram;
        const auto pipeline = FindPipeline(ram);
        M2_EmuR3000 cpu {};
        cpu.BufferDRAM = ram.data();
        cpu.SizeDRAM = static_cast<unsigned>(ram.size());
        for (const unsigned units : {1u, 7u}) {
            messages.str("");
            auto runtime = MGS1Freecam::Create(MGS1GuestContext::Find(&cpu), {true, 3000, 0.15f});
            assert(!MGS1Freecam::CapturesInput());
            assert(!MGS1Freecam::CapturesMouseMessage(0x201));
            std::array<unsigned char, 256> keyboard;
            keyboard.fill(0x80);
            MGS1Freecam::FilterKeyboard(keyboard);
            assert(std::all_of(keyboard.begin(), keyboard.end(), [](auto key) { return key == 0x80; }));
            assert(messages.str().find("[Freecam] Ready; press F9") != std::string::npos);
            for (auto count = units; count > 0; --count) {
                cpu.Reg[31] = pipeline->begin | 0x80000000;
                cpu.Reg[pipeline->counter] = count;
                MGS1Freecam::OnCounter(*runtime, &cpu);
            }
            cpu.Reg[31] = pipeline->end | 0x80000000;
            MGS1Freecam::OnCounter(*runtime, &cpu);
            assert(messages.str().find("Native render hook active") != std::string::npos);
            assert(messages.str().find("Disabled:") == std::string::npos);
            assert(ram == original);
        }
        auto runtime = MGS1Freecam::Create(MGS1GuestContext::Find(&cpu), {true, 3000, 0.15f});
        cpu.Reg[31] = pipeline->begin;
        cpu.Reg[pipeline->counter] = 3;
        MGS1Freecam::OnCounter(*runtime, &cpu);
        assert(messages.str().find("Disabled: unexpected render unit count") != std::string::npos);
        assert(ram == original);
        messages.str("");
        runtime = MGS1Freecam::Create(MGS1GuestContext::Find(&cpu), {true, 3000, 0.15f});
        MGS1Freecam::Disable("test input failure");
        MGS1Freecam::OnCounter(*runtime, &cpu);
        assert(messages.str().find("Disabled: test input failure") != std::string::npos);
        assert(messages.str().find("unexpected render unit count") == std::string::npos);
        assert(!MGS1Freecam::CapturesInput() && ram == original);
    }
    messages.str("");
    auto disabled = MGS1Freecam::Create({}, {false, 3000, 0.15f});
    assert(!MGS1Freecam::CapturesInput());
    assert(!disabled);
    assert(messages.str().empty());
    spdlog::set_default_logger(previousLogger);
    std::cout << "Native runtime initializes without a guest main call and observes both render-loop layouts.\n";
}

static void RuntimeLifetime()
{
    std::ostringstream messages;
    const auto previousLogger = spdlog::default_logger();
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("freecam-lifetime-test",
        std::make_shared<spdlog::sinks::ostream_sink_mt>(messages)));
    spdlog::default_logger()->set_level(spdlog::level::debug);
    auto ram = Fixture(false);
    M2_EmuR3000 cpu {};
    cpu.BufferDRAM = ram.data();
    cpu.SizeDRAM = static_cast<unsigned>(ram.size());
    const auto context = MGS1GuestContext::Find(&cpu);
    auto first = MGS1Freecam::Create(context, {true, 3000, 0.15f});
    auto second = MGS1Freecam::Create(context, {true, 3000, 0.15f});
    cpu.Reg[31] = context.pipeline.begin;
    cpu.Reg[context.pipeline.counter] = 3;
    MGS1Freecam::OnCounter(*first, &cpu);
    assert(messages.str().find("unexpected render unit count") == std::string::npos);
    first.reset();
    cpu.Reg[31] = context.pipeline.begin;
    cpu.Reg[context.pipeline.counter] = 1;
    MGS1Freecam::OnCounter(*second, &cpu);
    cpu.Reg[31] = context.pipeline.end;
    MGS1Freecam::OnCounter(*second, &cpu);
    assert(messages.str().find("Native render hook active") != std::string::npos);
    cpu.BufferDRAM = nullptr;
    MGS1Freecam::OnCounter(*second, &cpu);
    second.reset();
    assert(!MGS1Freecam::CapturesInput());
    assert(messages.str().find("emulated memory changed") != std::string::npos);
    spdlog::set_default_logger(previousLogger);
}
#endif

static void ControllerPolicy()
{
    std::array<unsigned char, Pad::StateSize> state {};
    const auto put = [&](size_t offset, auto value) { std::memcpy(state.data() + offset, &value, sizeof(value)); };
    const auto word = [&](size_t offset) { uint32_t value; std::memcpy(&value, state.data() + offset, 4); return value; };
    const auto real = [&](size_t offset) { float value; std::memcpy(&value, state.data() + offset, 4); return value; };
    constexpr uint32_t game = 0xF0 | Pad::Start | 0x1000 | 0x2000;
    const auto fill = [&](uint32_t buttons) {
        put(Pad::Buttons, buttons);
        put(Pad::Held, buttons);
        put(Pad::RightX, 0.5f);
        put(Pad::RightY, -1.0f);
        put(Pad::LeftTrigger, 0.25f);
        put(Pad::RightTrigger, 1.0f);
        put(16, 0.75f);
    };

    fill(game | Pad::Captured);
    const auto sample = ReadPad(state);
    assert(sample.buttons == (game | Pad::Captured) && sample.lookX == 0.5f && sample.lookY == -1.0f);
    assert(sample.back == 0.25f && sample.forward == 1.0f);
    FilterPad(state, true);
    assert(word(Pad::Buttons) == game && word(Pad::Held) == game);
    for (const auto offset : {Pad::RightX, Pad::RightY, Pad::LeftTrigger, Pad::RightTrigger}) assert(real(offset) == 0);
    assert(real(16) == 0.75f);

    fill(game | Pad::Cross | Pad::L3);
    const auto untouched = state;
    FilterPad(state, false);
    assert(state == untouched);
    fill(game | Pad::Cross | Pad::Toggle);
    FilterPad(state, false);
    assert(word(Pad::Buttons) == (game | Pad::Cross) && word(Pad::Held) == (game | Pad::Cross) && real(Pad::RightX) == 0.5f);

    const std::array<PadSample, 2> pads {PadSample {Pad::R1, 0.75f, -0.25f, 0.5f, 0}, PadSample {Pad::Cross, 0.75f, 0, 0, 1}};
    const auto combined = CombinePads(pads);
    assert(combined.buttons == (Pad::R1 | Pad::Cross) && combined.lookX == 1 && combined.lookY == -0.25f);
    assert(combined.back == 0.5f && combined.forward == 1);
    assert(CombinePads({}).buttons == 0);

    auto movement = ReadPadMovement({Pad::Circle | Pad::L1 | Pad::Cross, 0.1f, -0.1f, 0.1f, 1});
    assert(movement.forward == 1 && movement.right == 1 && movement.up == -1 && movement.fast);
    assert(movement.lookX == 0 && movement.lookY == 0);
    movement = ReadPadMovement({Pad::Square | Pad::R1, 0, 1, 1, 0.575f});
    assert(movement.right == -1 && movement.up == 1 && !movement.fast);
    assert(std::abs(movement.forward + 0.5) < 0.0001 && movement.lookX == 0 && std::abs(movement.lookY - 1) < 0.0001);
    movement = ReadPadMovement({0, -0.575f, 0, 0, 0});
    assert(std::abs(movement.lookX + 0.25) < 0.0001 && movement.lookY == 0);
    assert(ReadPadMovement({Pad::R2, 0, 0, 0, 0}).forward == 1);
    assert(ReadPadMovement({Pad::L2, 0, 0, 0, 0}).forward == -1);

    Camera camera;
    camera.Move(0.5, 0, 0, 0.1, 1000, false);
    assert(std::abs(camera.position.z - 50) < 0.0001);
}

int main(int argc, char **argv)
{
    Math();
    InputPolicy();
    ControllerPolicy();
    Boundaries();
    Restoration();
#ifdef MGS1_FREECAM_RUNTIME_TEST
    NativeRuntime();
    RuntimeLifetime();
#endif
    for (int i = 1; i < argc; ++i) {
        std::ifstream input(argv[i], std::ios::binary);
        assert(input);
        std::vector<unsigned char> ram((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        const auto pipeline = FindPipeline(ram);
        assert(pipeline);
        std::cout << argv[i] << ": begin=0x" << std::hex << pipeline->begin << " end=0x" << pipeline->end
            << " channel=0x" << pipeline->channel << " counter=" << std::dec << pipeline->counter << '\n';
    }
    std::cout << "Freecam math, focus/toggle policy, render boundaries and exact camera restoration passed.\n";
}

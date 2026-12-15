#include "mgs1_frame_interpolation.h"
#include "mgs1_primitive_precision.h"
#include "mgs1_hud_group.h"
#ifdef FRAME_CAPTURE_FIXTURE
#include "mgs1_frame_timing.h"
#endif
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
#ifdef FRAME_CAPTURE_FIXTURE
#include <nlohmann/json.hpp>
#endif

using namespace MGS1FrameInterpolation;
struct TestRuntime : Runtime
{
    using Runtime::Runtime;
    uint64_t time = 0;
    void Pose(std::span<const unsigned char> ram, uint32_t channel, unsigned bank, double scaleX, bool movie,
        const std::map<uint32_t, Division> &divisions = {})
    {
        Runtime::Pose(ram, channel, bank, scaleX, movie, EmulatedTick(), divisions);
    }
    Mode Prepare(M2_EmuGPU_MGS1 &gpu)
    {
        Tick(++time);
        return Runtime::Prepare(gpu);
    }
};
#ifdef FRAME_CAPTURE_FIXTURE
using Json = nlohmann::json;
#endif

template<class Function> void Throws(Function &&function)
{
    bool threw = false;
    try { function(); } catch (const std::exception &) { threw = true; }
    assert(threw);
}

void Near(Vector a, Vector b, double tolerance = 1e-7)
{
    assert((a - b).Length() < tolerance);
}

void Math()
{
    Transform a, b;
    b.r = {0, -1, 0, 1, 0, 0, 0, 0, 1};
    b.t = {50, 80, 100};
    assert(Interpolate(a, b, 0).r == a.r && Interpolate(a, b, 1).r == b.r);
    const auto midpoint = Interpolate(a, b, 0.5);
    Near(midpoint.Rotate({100, 0, 0}), {std::sqrt(5000.0), std::sqrt(5000.0), 0});
    Near(midpoint.t, {25, 40, 50});
    Transform shear;
    shear.r = {2, 0.25, 0.1, 0, 3, 0.2, 0, 0, 4};
    shear.t = {25, 70, 200};
    Near((shear.Inverse() * shear).Point({3, 8, 10}), {3, 8, 10});
    const auto stretch = Interpolate(shear, b * shear, 0.5);
    Near(stretch.Rotate({100, 0, 0}), midpoint.Rotate({200, 0, 0}));
    for (auto rotation : {Quaternion{1, 0, 0, 0}, Quaternion{0, 1, 0, 0}, Quaternion{0, 0, 1, 0}}) {
        const auto result = Quaternion::Rotation(rotation.Matrix());
        assert(std::abs(result.Dot(rotation)) > 0.999999);
    }
    Throws([&] { Interpolate(a, b, -0.1); });
    Throws([&] { Interpolate(a, b, std::numeric_limits<double>::quiet_NaN()); });
    Throws([] { Project({0, 0, 160}, 320, 0.75); });
    assert(!CanProject({0, 0, 160}, 320) && CanProject({0, 0, 161}, 320));
    assert(!CanProject({0, 0, std::numeric_limits<double>::quiet_NaN()}, 320));
    Near(Project({100, 200, 1000}, 320, 0.75), {384, 1024, 500});
    for (auto text : {"0", "59", "120", "60fps", "60.0", "", " 60", "-30"})
        Throws([&] { ParseRate(text); });
    assert(ParseRate("30") == 30 && ParseRate("60") == 60);
    M2_EmuR3000 cpu {};
    cpu.Reg[4] = 0x80000160;
    cpu.Instruction = (0x29u << 26) | (4u << 21) | 0xFFF6u;
    assert(StoreAddress(cpu) == 0x156);
    cpu.Reg[4] = 0xA0000150;
    cpu.Instruction = (0x29u << 26) | (4u << 21) | 6u;
    assert(StoreAddress(cpu) == 0x156);
}

struct Fixture
{
    static constexpr uint32_t channel = 0x100, owner = 0x400, root = owner + 0x48;
    std::vector<unsigned char> ram = std::vector<unsigned char>(0x3000);
    std::vector<M2_VertexGPU_MGS1> vertices = std::vector<M2_VertexGPU_MGS1>(128);
    std::array<unsigned, 128> commands {};
    std::array<unsigned, 16> auxiliary {};
    M2_BufferGPU_MGS1 vh {vertices.data(), vertices.size(), 12};
    M2_BufferGPU_MGS1 ch {commands.data(), commands.size(), 2};
    M2_BufferGPU_MGS1 ah {auxiliary.data(), auxiliary.size(), 0};
    M2_SceneGPU_MGS1 scene {};
    std::unique_ptr<M2_EmuGPU_MGS1> gpu = std::make_unique<M2_EmuGPU_MGS1>();
    Lifetimes lives;

    template<class T> void Write(uint32_t address, const T &value)
    {
        assert(address + sizeof(T) <= ram.size());
        std::memcpy(ram.data() + address, &value, sizeof(T));
    }
    void Matrix(uint32_t address, Transform transform)
    {
        MGS1FreecamCamera::Matrix value;
        for (unsigned i = 0; i < 9; ++i) value.rotation[i] = static_cast<int16_t>(std::lround(transform.r[i] * 4096));
        for (unsigned i = 0; i < 3; ++i)
            value.position[i] = static_cast<int32_t>(std::lround(i == 0 ? transform.t.x : i == 1 ? transform.t.y : transform.t.z));
        Write(address, value);
    }
    Fixture()
    {
        scene.Type = 2;
        scene.RenderWidth = scene.DisplayWidth = 320;
        scene.RenderHeight = scene.DisplayHeight = 240;
        scene.VertexBuffer = &vh;
        scene.CommandBuffer = &ch;
        scene.AuxiliaryBuffer = &ah;
        gpu->Scene = &scene;
        Write<int16_t>(channel + 0x50, 320);
        Write<int16_t>(channel + 0x52, 256);
        Write<int16_t>(channel + 0x54, 256);
        Write<int16_t>(channel + 0x56, 1);
        Write<uint32_t>(channel + 0x58, 0x200);
        Write<uint32_t>(0x200, owner | 0x80000000);
        Write<int16_t>(owner + 0x2E, 2);
        for (unsigned i = 0; i < 2; ++i) {
            const auto obj = root + i * 0x5C;
            const auto model = 0x800 + i * 0x80;
            Write<uint32_t>(obj + 0x40, model);
            Write<int16_t>(obj + 0x52, 1);
            Write<uint32_t>(obj + 0x54, 0x1000 + i * 0x200);
            Write<uint32_t>(obj + 0x58, 0x1400 + i * 0x200);
            Write<uint32_t>(model + 0x38, 0xC00 + i * 0x40);
            Write<uint32_t>(model + 0x3C, 0xD00 + i * 0x10);
            const std::array<unsigned char, 4> indices = i == 0 ? std::array<unsigned char, 4>{0, 1, 2, 3}
                : std::array<unsigned char, 4>{0x80, 1, 0x82, 3};
            Write(0xD00 + i * 0x10, indices);
            for (unsigned v = 0; v < 4; ++v)
                Write(0xC00 + i * 0x40 + v * 8, std::array<int16_t, 4>{
                    static_cast<int16_t>((v == 0 || v == 3) ? -200 : 200),
                    static_cast<int16_t>(v < 2 ? -200 : 200), 0, static_cast<int16_t>(v == 0 ? 8 : 44)});
        }
        Write<uint32_t>(root + 0x48, 0xA00);
        Write<uint32_t>(0xA40, 0x900);
        Write<int16_t>(0xA52, 1);
        Write<uint32_t>(0x938, 0xC00);
        Write<uint32_t>(0x93C, 0xD00);
        Pose(0);
    }
    void Pose(int x, unsigned bank = 0)
    {
        Transform world;
        world.t = {double(x), 0, 1000};
        Matrix(channel + 0x10, {});
        for (unsigned i = 0; i < 2; ++i) {
            Matrix(root + i * 0x5C, world);
            Matrix(root + i * 0x5C + 0x20, world);
        }
        for (auto address : {0x1004u + bank * 0x400, 0x1038u + bank * 0x400, 0x1204u + bank * 0x400}) {
            std::array<uint32_t, 12> packet {};
            packet[0] = 0x3C808080;
            packet[1] = static_cast<uint32_t>(x);
            Write(address, packet);
        }
    }
    Snapshot SnapshotAt(unsigned bank, uint64_t generation)
    {
        return Snapshot::Read(ram, channel, bank, 0.75, generation, lives);
    }
    void Primitive(unsigned type = 0x1012)
    {
        const bool gouraud = (type & 0xFF) == 20;
        const unsigned stride = gouraud ? 52 : 40;
        Write<int16_t>(channel + 0x54, 255);
        Write<uint32_t>(0x5FC, 0x2400);
        Transform world;
        world.t = {0, 0, 1000};
        Matrix(0x2400, world);
        Write<uint32_t>(0x2420, 0);
        Write<uint32_t>(0x2424, type);
        Write<int16_t>(0x242A, 4);
        Write(0x2430, std::array<int16_t, 4>{static_cast<int16_t>(stride), 4, 8,
            static_cast<int16_t>(gouraud ? 12 : 8)});
        Write<uint32_t>(0x2438, 0x2500);
        Write<uint32_t>(0x2440, 0x2600);
        Write<uint32_t>(0x2444, 0x2700);
        for (unsigned face = 0; face < 4; ++face) {
            for (unsigned corner = 0; corner < 4; ++corner)
                Write(0x2500 + (face * 4 + corner) * 8, std::array<int16_t, 4>{
                    static_cast<int16_t>(corner & 1 ? 200 : -200),
                    static_cast<int16_t>(-200 + face * 100 + (corner / 2) * 100), 0, 0});
            for (auto bank : {0x2600u, 0x2700u})
                if (gouraud)
                    Write(bank + face * stride + 4, std::array<uint32_t, 12>{
                        face == 2 ? 0x3EFFFFFFu : 0x3E808080u});
                else
                    Write(bank + face * stride + 4, std::array<uint32_t, 9>{
                        face == 2 ? 0x2EFFFFFFu : 0x2E808080u});
        }
    }
    void Line(unsigned kind = 22)
    {
        assert(kind == 0 || kind == 21 || kind == 22);
        const unsigned stride = kind == 0 ? 16 : kind == 22 ? 52 : 40;
        Primitive(kind);
        Write(0x2430, std::array<int16_t, 4>{static_cast<int16_t>(stride), 2, 8,
            static_cast<int16_t>(kind == 0 ? 4 : kind == 22 ? 12 : 8)});
        for (unsigned face = 0; face < 4; ++face) {
            for (unsigned endpoint = 0; endpoint < 2; ++endpoint)
                Write(0x2500 + (face * 2 + endpoint) * 8, std::array<int16_t, 4>{
                    static_cast<int16_t>(endpoint && face != 1 && face != 3 ? 200 : -200),
                    static_cast<int16_t>(face == 1 && endpoint ? 200 : -200 + face * 100), 0, 0});
            for (auto bank : {0x2600u, 0x2700u})
                if (kind == 22)
                    Write(bank + face * stride + 4, std::array<uint32_t, 12>{
                        bank == 0x2600 ? 0x3E808080u : 0x3E90A0B0u});
                else if (kind == 21)
                    Write(bank + face * stride + 4, std::array<uint32_t, 9>{
                        bank == 0x2600 ? 0x2E808080u : 0x2E90A0B0u});
                else
                    Write(bank + face * stride + 4, std::array<uint32_t, 3>{
                        bank == 0x2600 ? 0x42808080u : 0x4290A0B0u});
        }
    }
    void Emit(Runtime &runtime, unsigned bank, bool affine = false, bool multipass = false, bool hideExtension = false,
        const std::map<uint32_t, Division> &divisions = {}, bool hideRoot = false,
        const std::set<uint32_t> &omitted = {})
    {
        auto snapshot = SnapshotAt(bank, 1);
        snapshot.Divisions(ram, divisions);
        vh.Length = 12;
        scene.BatchStartVertex = 12;
        for (const auto &[address, face] : snapshot.faces) {
            if (omitted.contains(address)) continue;
            if (hideExtension && address == 0x1038 + bank * 0x400) continue;
            if (hideRoot && face.root == root) continue;
            const unsigned first = vh.Length;
            for (unsigned i = 0; i < 4; ++i) {
                const auto &source = face.sources[i];
                const auto point = snapshot.Project(source, snapshot.Position(source));
                auto &v = vertices[first + i];
                v = {};
                v.X = static_cast<short>(std::lround(point.x));
                if (address == 0x2038 + bank * 0x400) v.X += 16;
                v.Y = static_cast<short>(std::lround(point.y));
                if (face.words == 9 || source.key.Line()) {
                    v.X = static_cast<short>(std::lround(point.x / 16) * 16);
                    v.Y = static_cast<short>(std::lround(point.y / 16) * 16);
                }
                if (source.projection == Projection::Radius) {
                    const auto anchor = snapshot.Position(source);
                    const auto projected = MGS1FrameMath::Project(anchor, snapshot.screen, snapshot.scaleX);
                    const auto x = std::clamp(std::lround(projected.x / 16), -1024L, 1023L);
                    const auto y = std::clamp(std::lround(projected.y / 16), -1024L, 1023L);
                    v.X = static_cast<short>(std::clamp(x + static_cast<long>(source.offset.x * snapshot.screen / anchor.z),
                        -1024L, 1023L) * 16);
                    v.Y = static_cast<short>(std::clamp(y + static_cast<long>(source.offset.y * snapshot.screen / anchor.z),
                        -1024L, 1023L) * 16);
                }
                v.Perspective = (affine || face.words != 12 || address == 0x1204 + bank * 0x400)
                    ? 0 : static_cast<short>(point.z);
                v.ColorAndControl = face.words == 9 || source.key.Line() ? face.packet[0] : 0xAABBCCDD;
                v.TextureRange = 0x12345678;
                v.U = 77;
            }
            if (face.sources[0].key.Line()) {
                if (face.words == 3) {
                    const float dx = float(vertices[first + 1].X - vertices[first].X) / 16;
                    const float dy = float(vertices[first + 1].Y - vertices[first].Y) / 16;
                    const auto length = std::sqrt(dx * dx + dy * dy);
                    if (!length) continue;
                    const auto scale = 8.0f / length;
                    const auto a = static_cast<int>(std::floor((dx + dy) * scale + 0.5f));
                    const auto b = static_cast<int>(std::floor((dx - dy) * scale + 0.5f));
                    const int x0 = vertices[first].X + 8, y0 = vertices[first].Y + 8;
                    const int x1 = vertices[first + 1].X + 8, y1 = vertices[first + 1].Y + 8;
                    const std::array<std::array<int, 2>, 4> corners {{
                        {x0 - b, y0 - a}, {x1 + a, y1 - b}, {x0 - a, y0 + b}, {x1 + b, y1 + a}
                    }};
                    for (unsigned i = 0; i < 4; ++i) {
                        vertices[first + i].X = static_cast<short>(corners[i][0]);
                        vertices[first + i].Y = static_cast<short>(corners[i][1]);
                    }
                } else {
                    const bool vertical = std::abs(vertices[first + 1].Y - vertices[first].Y)
                        >= std::abs(vertices[first + 1].X - vertices[first].X);
                    for (unsigned i = 2; i < 4; ++i) {
                        vertices[first + i].X = static_cast<short>(vertices[first + i - 2].X + (vertical ? 32 : 0));
                        vertices[first + i].Y = static_cast<short>(vertices[first + i - 2].Y + (vertical ? 0 : 16));
                    }
                }
            }
            vertices[first + 4] = vertices[first + 2];
            vertices[first + 5] = vertices[first + 1];
            vh.Length += 6;
            if (multipass) {
                std::copy_n(vertices.begin() + first, 6, vertices.begin() + first + 6);
                for (unsigned i = 0; i < 6; ++i) vertices[first + 6 + i].ColorAndControl = 0xDDCCBBAA;
                vh.Length += 6;
            }
            MGS1RenderCaptureSource::Match source {MGS1RenderCaptureSource::Status::Exact, address};
            std::copy_n(face.packet.begin(), face.words, source.words.begin());
            runtime.Polygon(source, face.words, vh, first);
        }
    }
    void Flush(Runtime &runtime)
    {
        const std::array<unsigned, 13> batch {2, 0, 0, 3, 0, 4, 0, 0, 320, 224,
            1, vh.Length - scene.BatchStartVertex, scene.BatchStartVertex};
        std::copy(batch.begin(), batch.end(), commands.begin());
        ch.Length = static_cast<unsigned>(batch.size());
        ah.Length = 1;
        scene.BatchStartVertex = vh.Length;
        runtime.Commit(scene);
        ch.Length = 0;
        assert(runtime.Output().canonical.size() == batch.size());
    }
};

void Ownership()
{
    Fixture f;
    auto a = f.SnapshotAt(0, 1);
    assert(a.faces.size() == 3);
    assert(a.faces.at(0x1038).sources[0].key.root == Fixture::root);
    assert(a.faces.at(0x1204).sources[0].key == a.faces.at(0x1004).sources[0].key);
    const auto saved = f.ram;
    auto b = f.SnapshotAt(0, 2);
    assert(f.ram == saved);
    auto camera = b;
    Transform turn;
    const double angle = MGS1FreecamCamera::Pi / 6;
    turn.r = {std::cos(angle), -std::sin(angle), 0, std::sin(angle), std::cos(angle), 0, 0, 0, 1};
    camera.camera = turn;
    for (auto &[root, pose] : camera.roots) {
        (void)root;
        pose.screen = turn.Inverse() * pose.world;
    }
    const auto &vertex = a.faces.at(0x1004).sources[0];
    InterpolatedPose movingCamera(a, camera, 0.5);
    Near(movingCamera.Position(vertex, vertex), {-std::sqrt(60000.0), -std::sqrt(20000.0), 1000});
    InterpolatedPose endpoints(a, b, 0.5);
    Near(endpoints.Position(a.faces.at(0x1204).sources[0], b.faces.at(0x1204).sources[0]),
        a.roots.at(Fixture::root).screen.Point(a.faces.at(0x1004).sources[0].local));
    f.Write<int16_t>(Fixture::channel + 0x56, 0);
    f.lives.Observe(Owners(Memory(f.ram), Fixture::channel));
    f.Matrix(Fixture::channel + 0x10, Transform{{}, {}});
    assert(f.SnapshotAt(0, 3).faces.empty());
    f.Matrix(Fixture::channel + 0x10, {});
    f.Write<int16_t>(Fixture::channel + 0x56, 1);
    auto reused = f.SnapshotAt(0, 3);
    assert(reused.sceneEpoch != a.sceneEpoch && reused.faces.at(0x1004).sources[0].key.epoch != a.sceneEpoch);
    f.Write<uint32_t>(0xA48, 0xA00);
    Throws([&] { f.SnapshotAt(0, 4); });
    f.Write<uint32_t>(0xA48, 0);
    f.Write<int16_t>(0xC40 + 6, -1);
    Throws([&] { f.SnapshotAt(0, 4); });
}

void ProjectionAvailability()
{
    for (bool zeroDistance : {false, true})
    for (bool buffered : {false, true}) {
        Fixture f;
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        if (buffered)
            for (unsigned sample = 0; sample < 2; ++sample) {
                f.Pose(static_cast<int>(sample * 20), sample);
                runtime.Pose(f.ram, Fixture::channel, sample, 0.75, false);
                f.Emit(runtime, sample);
                assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
                f.Flush(runtime);
                f.vh.Length = 12;
                assert(runtime.Prepare(*f.gpu) == (sample ? Mode::Intermediate : Mode::Original));
            }
        const auto calibrated = f.SnapshotAt(0, 1);
        if (zeroDistance) f.Write<int16_t>(Fixture::channel + 0x50, 0);
        else {
            Transform collapsed;
            collapsed.r.fill(0);
            collapsed.t = {0, 1104, -1000};
            for (unsigned part = 0; part < 2; ++part) {
                f.Matrix(Fixture::root + part * 0x5C, collapsed);
                collapsed.t = {0, -98, 7912};
                f.Matrix(Fixture::root + part * 0x5C + 0x20, collapsed);
                collapsed.t = {0, 1104, -1000};
            }
        }
        const auto uncalibrated = f.SnapshotAt(0, 2);
        assert(!uncalibrated.correction && !uncalibrated.faces.empty());
        Throws([&] { InterpolatedPose(uncalibrated, calibrated, 0.5); });
        Throws([&] { InterpolatedPose(calibrated, uncalibrated, 0.5); });
        const auto ram = f.ram;
        const auto vertices = f.vertices;
        const auto commands = f.commands;
        const auto auxiliary = f.auxiliary;
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        const std::string_view reason = zeroDistance ? "no-projection-distance" : "no-projection-basis";
        assert(runtime.Enabled() && runtime.PoseGeneration() == 0 && runtime.Reason() == reason);
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        assert(runtime.Reason() == reason);
        Throws([&] { runtime.Output(); });
        assert(f.ram == ram && f.commands == commands && f.auxiliary == auxiliary);
        assert(!std::memcmp(f.vertices.data(), vertices.data(), vertices.size() * sizeof(vertices[0])));
        assert(f.gpu->Scene == &f.scene && f.vh.Data == f.vertices.data() && f.vh.Length == 12);
        f.Write<uint32_t>(Fixture::root + 0x40, 0);
        Throws([&] { runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false); });
        f.Write<uint32_t>(Fixture::root + 0x40, 0x800);
        f.Write<int16_t>(Fixture::channel + 0x50, -1);
        Throws([&] { runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false); });
        f.Write<int16_t>(Fixture::channel + 0x50, 320);
        for (unsigned sample = 0; sample < 2; ++sample) {
            f.Pose(100 + static_cast<int>(sample * 20), sample);
            runtime.Pose(f.ram, Fixture::channel, sample, 0.75, false);
            f.Emit(runtime, sample);
            assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
            assert(runtime.Output().paired == bool(sample));
            f.Flush(runtime);
            f.vh.Length = 12;
            assert(runtime.Prepare(*f.gpu) == (sample ? Mode::Intermediate : Mode::Original));
        }
        assert(runtime.Enabled());
    }
}

void TimelineDiscontinuities()
{
    for (std::string_view reset : {"camera-translation", "camera-rotation", "projection-change",
        "pose-generation-gap", "source-clock-order", "scene-lifetime"}) {
        Fixture f;
        Runtime runtime(true);
        runtime.Begin(7, false);
        uint64_t tick = 0;
        const auto submit = [&](unsigned step, bool cut) {
            tick += 2;
            runtime.Tick(tick);
            f.vh.Length = f.scene.BatchStartVertex = 12;
            f.Pose(static_cast<int>(step * 10), step & 1);
            if (cut && reset == "camera-translation") {
                Transform translated;
                translated.t = {2049, 0, 0};
                f.Matrix(Fixture::channel + 0x10, translated);
            }
            if (cut && reset == "camera-rotation") {
                const double angle = MGS1FreecamCamera::Pi / 3;
                Transform turn;
                turn.r = {std::cos(angle), -std::sin(angle), 0, std::sin(angle), std::cos(angle), 0, 0, 0, 1};
                f.Matrix(Fixture::channel + 0x10, turn);
            }
            if (cut && reset == "projection-change") f.Write<int16_t>(Fixture::channel + 0x50, 384);
            if (step == 10 && reset == "scene-lifetime") {
                f.Write<int16_t>(Fixture::channel + 0x56, 0);
                assert(runtime.QueueChanged(f.ram, Fixture::channel));
                f.Write<int16_t>(Fixture::channel + 0x56, 1);
                assert(runtime.QueueChanged(f.ram, Fixture::channel));
            }
            const auto sourceTick = cut && reset == "source-clock-order" ? uint64_t(step - 9) : tick;
            if (step == 10 && reset == "pose-generation-gap")
                runtime.Pose(f.ram, Fixture::channel, step & 1, 0.75, false, sourceTick);
            runtime.Pose(f.ram, Fixture::channel, step & 1, 0.75, false, sourceTick);
            f.Emit(runtime, step & 1);
            assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        };
        for (unsigned step = 0; step < 10; ++step) {
            submit(step, false);
            assert(runtime.Output().paired == (step != 0));
            f.Flush(runtime);
        }
        submit(10, true);
        assert(runtime.Reason() == reset);
        assert(!runtime.Output().paired && runtime.Output().phase == 1);
        const auto native = runtime.Output().baseline;
        f.Flush(runtime);
        for (unsigned repeat = 0; repeat < 3; ++repeat) runtime.SampleTimeline();
        const auto &cut = runtime.Output();
        assert(runtime.Enabled() && !cut.paired && !cut.restoredFaces && !cut.culledFaces);
        assert(cut.fromTick == cut.sourceTick && cut.toTick == cut.sourceTick);
        assert(cut.vertexHeader.Length == native.size() && cut.commands == cut.canonical);
        assert(!std::memcmp(cut.work.data(), native.data(), native.size() * sizeof(native[0])));
        submit(11, true);
        assert(runtime.Output().paired);
        f.Flush(runtime);
        runtime.Interpolate(0.5);
        assert(runtime.Output().ChangedVertices() > 0);
    }
}

void MissingParentPackets()
{
    Fixture unavailable;
    Runtime native(true);
    unavailable.Write<uint32_t>(Fixture::root + 0x54, 0);
    const auto unavailableRAM = unavailable.ram;
    native.Tick(1);
    native.Begin(7, false);
    native.Pose(unavailable.ram, Fixture::channel, 0, 0.75, false, 1);
    assert(native.Enabled() && native.Prepare(*unavailable.gpu) == Mode::Original);
    assert(unavailable.ram == unavailableRAM);
    Fixture f;
    f.Primitive();
    f.Write<int16_t>(Fixture::owner + 0x2E, 3);
    const auto third = Fixture::root + 2 * 0x5C;
    f.Write(third, Memory(f.ram).Read<std::array<unsigned char, 0x5C>>(Fixture::root + 0x5C));
    f.Write<uint32_t>(third + 0x40, 0x980);
    f.Write<uint32_t>(third + 0x54, 0x1800);
    f.Write<uint32_t>(third + 0x58, 0x1C00);
    f.Write(0x980, Memory(f.ram).Read<std::array<unsigned char, 0x40>>(0x880));
    f.Write<int32_t>(0x9AC, 1);
    f.Write(0xC80, Memory(f.ram).Read<std::array<unsigned char, 32>>(0xC40));
    f.Write<uint32_t>(0x9B8, 0xC80);
    f.Write<int16_t>(0xC80 + 6, 20);
    f.Write<int16_t>(0xC90 + 6, 20);
    for (auto address : {0x1804u, 0x1C04u})
        f.Write(address, Memory(f.ram).Read<std::array<uint32_t, 12>>(0x1204));
    f.Write<uint32_t>(Fixture::owner + 0x28, 0x10);
    f.Write<int16_t>(Fixture::owner + 0x32, 2);
    f.Write<int16_t>(Fixture::root + 0x4C, 0);
    f.Write<int16_t>(Fixture::root + 0x4E, 0);
    f.Write<int16_t>(Fixture::root + 0x5C + 0x4C, 2);
    f.Write<uint32_t>(Fixture::root + 0x54, 0);
    const auto ram = f.ram;
    auto pose = f.SnapshotAt(0, 1);
    assert(pose.faces.size() == 4 && pose.unavailableFaces == std::set<uint32_t>({0x1204, 0x1804}));
    assert(pose.residentFaces.size() == 4);
    const std::map<uint32_t, Division> divisions {
        {0x2004, {0x2004, 0x1204, {}}}, {0x2038, {0x2038, 0x1804, {}}}
    };
    pose.Divisions(f.ram, divisions);
    assert(pose.faces.size() == 4 && pose.unavailableFaces.contains(0x2004)
        && pose.unavailableFaces.contains(0x2038));
    assert(f.ram == ram);
    auto malformed = divisions;
    malformed.at(0x2004).local[0][0] = 524288;
    Throws([&] { auto p = f.SnapshotAt(0, 1); p.Divisions(f.ram, malformed); });
    malformed = divisions;
    malformed.at(0x2004).parent = 0x2204;
    Throws([&] { auto p = f.SnapshotAt(0, 1); p.Divisions(f.ram, malformed); });
    malformed = divisions;
    malformed.at(0x2004).parent = 0x1204;
    malformed.emplace(0x2FF0, Division{0x2FF0, 0x1204, {}});
    Throws([&] { auto p = f.SnapshotAt(0, 1); p.Divisions(f.ram, malformed); });
    for (auto offset : {-1, 9}) {
        f.Write<int16_t>(0xC40 + 6, static_cast<int16_t>(offset));
        Throws([&] { f.SnapshotAt(0, 1); });
    }
    f.Write<int16_t>(0xC40 + 6, 8);
    f.Write<int16_t>(0xC50 + 6, -1);
    Throws([&] { f.SnapshotAt(0, 1); });
    f.Write<int16_t>(0xC50 + 6, 44);
    f.Write<int32_t>(0x8AC, 3);
    Throws([&] { f.SnapshotAt(0, 1); });
    f.Write<int32_t>(0x8AC, 1);
    Throws([&] { f.SnapshotAt(0, 1); });
    f.Write<int32_t>(0x8AC, 0);
    assert(f.ram == ram);

    Runtime runtime(true);
    runtime.Tick(1);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false, 1, divisions);
    f.Emit(runtime, 0, false, false, false, divisions);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Enabled());
    assert(runtime.Output().bindings.size() == 4);
    f.Flush(runtime);
    f.vh.Length = 12;
    runtime.Tick(2);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false, 2);
    f.Emit(runtime, 1);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Enabled());
    assert(runtime.Output().bindings.size() == 8 && runtime.Output().current->unavailableFaces.empty());
    f.Flush(runtime);
    assert(f.ram == ram);
}

void PacketStorageLifetime()
{
    Fixture f;
    Runtime runtime(true);
    runtime.Tick(1);
    runtime.Begin(7, false);
    assert(!runtime.RendererState(0));
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false, 1);
    f.Emit(runtime, 0);
    const auto owners = Owners(Memory(f.ram), Fixture::channel);
    assert(runtime.RendererState(1) && runtime.Enabled() && !runtime.PoseGeneration());
    assert(!runtime.RendererState(1) && runtime.Prepare(*f.gpu) == Mode::Original);
    assert(std::string_view(runtime.Reason()) == "renderer-stopped");
    for (unsigned model = 0; model < 2; ++model)
        for (unsigned bank = 0; bank < 2; ++bank)
            f.Write<uint32_t>(Fixture::root + model * 0x5C + 0x54 + bank * 4, 0);
    assert(Owners(Memory(f.ram), Fixture::channel) == owners);
    assert(!runtime.QueueChanged(f.ram, Fixture::channel));
    const std::array<unsigned, 9> packet {0x2C808080};
    f.Write<uint32_t>(0x1000, 0x09000000);
    f.Write(0x1004, packet);
    MGS1RenderCaptureSource::Match ui {MGS1RenderCaptureSource::Status::Exact, 0x1004};
    std::copy(packet.begin(), packet.end(), ui.words.begin());
    f.vh.Length = 18;
    const auto original = f.vertices;
    const auto ram = f.ram;
    runtime.Polygon(ui, 9, f.vh, 12);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false, 1);
    assert(!runtime.PoseGeneration() && runtime.Prepare(*f.gpu) == Mode::Original);
    assert(runtime.RendererState(0) && !runtime.RendererState(0));
    runtime.Polygon(ui, 9, f.vh, 12);
    assert(runtime.Prepare(*f.gpu) == Mode::Original && !runtime.PoseGeneration());
    assert(std::string_view(runtime.Reason()) == "renderer-restarted");
    assert(f.ram == ram && !std::memcmp(original.data(), f.vertices.data(), original.size() * sizeof(original[0])));
    Throws([&] { runtime.RendererState(2); });
    for (unsigned model = 0; model < 2; ++model)
        for (unsigned bank = 0; bank < 2; ++bank)
            f.Write<uint32_t>(Fixture::root + model * 0x5C + 0x54 + bank * 4, 0x1000 + model * 0x200 + bank * 0x400);
    for (unsigned sample = 0; sample < 2; ++sample) {
        const auto bank = sample & 1;
        runtime.Tick(2 + sample * 2);
        runtime.Begin(7, false);
        f.Pose(static_cast<int>(sample * 20), bank);
        runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false, runtime.EmulatedTick());
        if (!sample) Throws([&] { runtime.Polygon(ui, 9, f.vh, 12); });
        f.Emit(runtime, bank);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Enabled());
        assert(runtime.Output().paired == (sample != 0));
        f.Flush(runtime);
        f.vh.Length = 12;
    }
    assert(runtime.RendererState(1) && runtime.Prepare(*f.gpu) == Mode::Original);
    assert(!runtime.PoseGeneration() && runtime.RendererState(0));
    runtime.Disable();
    assert(!runtime.RendererState(1) && !runtime.Enabled());
}

void NativeVertexRetirement()
{
    for (bool buffered : {false, true})
    for (bool multipass : {false, true})
    for (unsigned length : {0u, 12u, 17u}) {
        Fixture f;
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        if (buffered)
            for (unsigned sample = 0; sample < 2; ++sample) {
                f.Pose(static_cast<int>(sample * 20), sample);
                runtime.Pose(f.ram, Fixture::channel, sample, 0.75, false);
                f.Emit(runtime, sample);
                assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
                f.Flush(runtime);
                assert(!runtime.RetireVertices(f.vh, 0));
                f.vh.Length = 12;
                assert(runtime.Prepare(*f.gpu) == (sample ? Mode::Intermediate : Mode::Original));
            }
        f.Pose(80);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0, false, multipass);
        const auto generation = runtime.PoseGeneration();
        auto other = f.vh;
        assert(!runtime.RetireVertices(other, 0));
        assert(!runtime.RetireVertices(f.vh, f.vh.Length));
        assert(runtime.PoseGeneration() == generation);
        Throws([&] { runtime.RetireVertices(f.vh, f.vh.Length + 1); });
        const auto ram = f.ram;
        const auto vertices = f.vertices;
        const auto commands = f.commands;
        const auto auxiliary = f.auxiliary;
        const auto header = f.vh;
        assert(runtime.RetireVertices(f.vh, length));
        assert(runtime.Enabled() && !runtime.PoseGeneration()
            && std::string_view(runtime.Reason()) == "native-vertices-retired");
        Throws([&] { runtime.Output(); });
        assert(f.ram == ram && f.commands == commands && f.auxiliary == auxiliary);
        assert(!std::memcmp(f.vertices.data(), vertices.data(), vertices.size() * sizeof(vertices[0])));
        assert(f.vh.Data == header.Data && f.vh.Length == header.Length && f.vh.Capacity == header.Capacity);
        assert(f.gpu->Scene == &f.scene);
        f.vh.Length = length;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Emit(runtime, 0);
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        assert(std::string_view(runtime.Reason()) == "native-vertices-retired");
        for (unsigned sample = 0; sample < 2; ++sample) {
            f.Pose(100 + static_cast<int>(sample * 20), sample);
            runtime.Pose(f.ram, Fixture::channel, sample, 0.75, false);
            f.Emit(runtime, sample);
            assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
            assert(runtime.Output().paired == bool(sample));
            assert(runtime.Output().current->generation > generation);
            f.Flush(runtime);
            f.vh.Length = 12;
            assert(runtime.Prepare(*f.gpu) == (sample ? Mode::Intermediate : Mode::Original));
        }
    }
    Fixture f;
    TestRuntime runtime(true);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    const auto length = f.vh.Length;
    f.vh.Length += 12;
    assert(!runtime.RetireVertices(f.vh, length));
    f.vh.Length = length;
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    f.Flush(runtime);
    f.Emit(runtime, 0);
    f.vh.Length = 12;
    Throws([&] { runtime.Prepare(*f.gpu); });
}

void Subdivisions()
{
    Fixture f;
    TestRuntime runtime(true);
    runtime.Begin(7, false);
    for (unsigned bank = 0; bank < 2; ++bank) {
        const auto offset = bank * 0x400;
        std::map<uint32_t, Division> divisions {
            {0x2004 + offset, {0x2004 + offset, 0x1004 + offset,
                {{{-200, -200, 0}, {0, -200, 0}, {-200, 200, 0}, {0, 200, 0}}}}},
            {0x2038 + offset, {0x2038 + offset, 0x1004 + offset,
                {{{0, -200, 0}, {200, -200, 0}, {0, 200, 0}, {200, 200, 0}}}}}
        };
        for (auto &[address, division] : divisions) {
            (void)address;
            for (auto &point : division.local)
                for (auto &axis : point) axis *= 16;
        }
        f.Pose(static_cast<int>(bank * 20), bank);
        for (const auto &[address, division] : divisions) {
            (void)division;
            f.Write(address, std::array<uint32_t, 12>{0x3C808080});
        }
        runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false, divisions);
        auto pose = f.SnapshotAt(bank, 1);
        pose.Divisions(f.ram, divisions);
        const auto &midpoint = pose.faces.at(0x2004 + offset).sources[1];
        assert(midpoint.key.index & 0x8000000000000000ULL);
        assert(pose.Previous(pose, midpoint));
        auto changed = pose;
        changed.vertices.at(midpoint.parents[0]).first.local.x += 1;
        assert(!pose.Previous(changed, midpoint));
        auto removed = pose;
        removed.vertices.erase(midpoint.parents[0]);
        assert(!removed.Previous(pose, midpoint));
        auto fractional = divisions;
        fractional.at(0x2004 + offset).local[1][0] = 1;
        auto precise = f.SnapshotAt(bank, 1);
        precise.Divisions(f.ram, fractional);
        const auto &positive = precise.faces.at(0x2004 + offset).sources[1];
        Near(positive.local, {1.0 / 16, -200, 0});
        assert(positive.key != midpoint.key && pose.Previous(precise, positive));
        fractional.at(0x2004 + offset).local[1][0] = -1;
        auto negativePose = f.SnapshotAt(bank, 1);
        negativePose.Divisions(f.ram, fractional);
        const auto &negative = negativePose.faces.at(0x2004 + offset).sources[1];
        Near(negative.local, {-1.0 / 16, -200, 0});
        assert(negative.key != midpoint.key && negative.key != positive.key);
        f.Emit(runtime, bank, false, false, false, divisions);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        if (bank) {
            assert(runtime.Output().deferredFaces == 0 && runtime.Output().interpolatedFaces == 5);
            assert(runtime.Output().work[36].X - runtime.Output().work[31].X == 16);
        }
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == (bank ? Mode::Intermediate : Mode::Original));
        if (bank) assert(runtime.Output().work[36].X - runtime.Output().work[31].X == 16);
    }
}

void RuntimeChecks()
{
    Fixture f;
    TestRuntime runtime(true);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    // The next packet bank finishes before the current native scene is submitted.
    runtime.time = 2;
    runtime.Tick(runtime.time);
    f.Pose(20, 1);
    runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    assert(runtime.Output().current->bank == 0 && !runtime.Output().paired);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Original);
    f.Emit(runtime, 1);
    f.Pose(40, 0);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Output().paired);
    assert(runtime.Output().current->bank == 1);
    assert(runtime.Output().interpolatedFaces == 3 && runtime.Output().deferredFaces == 0);
    auto &frame = runtime.Output();
    assert(frame.work[12].X == -730 && frame.work[24].Perspective == 0 && frame.ChangedVertices() > 0);
    const auto baseline = f.vertices;
    {
        BorrowedScene borrow(*f.gpu, frame, Mode::NewFrame);
        assert(f.gpu->Scene == &f.scene && f.vh.Data == frame.work.data());
        f.Flush(runtime);
    }
    assert(f.vh.Data == f.vertices.data()
        && !std::memcmp(f.vertices.data(), baseline.data(), baseline.size() * sizeof(baseline[0])));
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
    assert(frame.work[12].X == -691 && frame.work[24].Perspective == 0);
    assert(frame.ChangedVertices() == 0 && frame.interpolatedFaces == 0 && frame.deferredFaces == 0);
    assert(frame.auxiliaryHeader.Data && frame.auxiliaryHeader.Capacity == 16);
    assert(frame.work[12].ColorAndControl == 0xAABBCCDD && frame.work[12].U == 77);
    Throws([&] {
        BorrowedScene borrow(*f.gpu, frame, Mode::Intermediate);
        assert(f.gpu->Scene != &f.scene && f.gpu->Scene->VertexBuffer->Data == frame.work.data());
        throw std::runtime_error("submission exception");
    });
    assert(f.gpu->Scene == &f.scene && f.vh.Data == f.vertices.data());
    f.ch.Length = 3;
    f.scene.BatchStartVertex = 0;
    {
        BorrowedScene borrow(*f.gpu, frame, Mode::Intermediate);
        borrow.Submitted();
    }
    assert(f.ch.Length == 0 && f.scene.BatchStartVertex == 12);
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
    runtime.Begin(1, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    assert(runtime.Prepare(*f.gpu) == Mode::Original);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    f.gpu->Status |= 0x200000;
    assert(runtime.Prepare(*f.gpu) == Mode::Original);
    runtime.Disable();
    assert(!runtime.Enabled());
    MGS1HUDGroup::PendingGroups tags;
    const std::array<MGS1HUDMapping::Tag, 1> ranges {{{0, 6, 0x80000001}}};
    f.vh.Length = 12;
    tags.Replace(f.vh, ranges);
    assert(tags.Copy(&f.vh).size() == 1 && tags.Copy(&f.vh).size() == 1);
    auto other = f.vh;
    tags.Replace(other, ranges);
    assert(tags.Copy(&f.vh).empty() && tags.Copy(&other).size() == 1);
    auto invalid = ranges;
    invalid[0].Count = 13;
    Throws([&] { tags.Replace(other, invalid); });
    assert(tags.Take(&other).size() == 1 && tags.Take(&other).empty());

    Fixture rotating;
    TestRuntime rotation(true);
    rotation.Begin(7, false);
    rotation.Pose(rotating.ram, Fixture::channel, 0, 0.75, false);
    rotating.Emit(rotation, 0);
    assert(rotation.Prepare(*rotating.gpu) == Mode::NewFrame);
    rotating.Flush(rotation);
    rotating.vh.Length = 12;
    assert(rotation.Prepare(*rotating.gpu) == Mode::Original);
    rotating.Pose(0, 1);
    Transform turn;
    turn.r = {0, -1, 0, 1, 0, 0, 0, 0, 1};
    turn.t = {0, 0, 1000};
    for (unsigned i = 0; i < 2; ++i) {
        rotating.Matrix(Fixture::root + i * 0x5C, turn);
        rotating.Matrix(Fixture::root + i * 0x5C + 0x20, turn);
    }
    rotation.Pose(rotating.ram, Fixture::channel, 1, 0.75, false);
    rotating.Emit(rotation, 1);
    assert(rotation.Prepare(*rotating.gpu) == Mode::NewFrame);
    assert(rotation.Output().phase == 0.5);
    assert(rotation.Output().work[12].X == 0 && rotation.Output().work[12].Y == -1448);
    assert(rotation.Output().work[24].X == 0 && rotation.Output().work[24].Y == -1448);
    rotating.Flush(rotation);
    rotating.vh.Length = 12;
    assert(rotation.Prepare(*rotating.gpu) == Mode::Intermediate);
    assert(rotation.Output().phase == 1 && rotation.Output().ChangedVertices() == 0);
    rotating.Write<int16_t>(Fixture::channel + 0x56, 0);
    rotation.QueueChanged(rotating.ram, Fixture::channel);
    rotating.Write<int16_t>(Fixture::channel + 0x56, 1);
    rotation.QueueChanged(rotating.ram, Fixture::channel);
    rotating.Pose(0, 0);
    rotation.Pose(rotating.ram, Fixture::channel, 0, 0.75, false);
    rotating.Emit(rotation, 0);
    assert(rotation.Prepare(*rotating.gpu) == Mode::NewFrame && !rotation.Output().paired);
    rotating.Flush(rotation);
    rotating.vh.Length = 12;
    assert(rotation.Prepare(*rotating.gpu) == Mode::Original);
    rotating.Pose(3000, 1);
    rotation.Pose(rotating.ram, Fixture::channel, 1, 0.75, false);
    rotating.Emit(rotation, 1);
    assert(rotation.Prepare(*rotating.gpu) == Mode::NewFrame && rotation.Output().paired);
    assert(rotation.Output().deferredFaces == 3 && rotation.Output().ChangedVertices() == 0);

    Fixture multipass;
    TestRuntime passes(true);
    passes.Begin(7, false);
    passes.Pose(multipass.ram, Fixture::channel, 0, 0.75, false);
    multipass.Emit(passes, 0, false, true);
    assert(passes.Prepare(*multipass.gpu) == Mode::NewFrame);
    multipass.Flush(passes);
    multipass.vh.Length = 12;
    assert(passes.Prepare(*multipass.gpu) == Mode::Original);
    multipass.Pose(20, 1);
    passes.Pose(multipass.ram, Fixture::channel, 1, 0.75, false);
    multipass.Emit(passes, 1, false, true);
    assert(passes.Prepare(*multipass.gpu) == Mode::NewFrame);
    assert(passes.Output().interpolatedFaces == 6 && passes.Output().work[12].X == passes.Output().work[18].X);
    assert(passes.Output().work[12].ColorAndControl == 0xAABBCCDD
        && passes.Output().work[18].ColorAndControl == 0xDDCCBBAA);
    multipass.Flush(passes);
    multipass.vh.Length = 12;
    assert(passes.Prepare(*multipass.gpu) == Mode::Intermediate);
    assert(passes.Output().work[12].X == -691 && passes.Output().work[18].X == -691);

    Fixture exposed;
    TestRuntime visibility(true);
    visibility.Begin(7, false);
    visibility.Pose(exposed.ram, Fixture::channel, 0, 0.75, false);
    exposed.Emit(visibility, 0, false, false, true);
    assert(visibility.Prepare(*exposed.gpu) == Mode::NewFrame);
    exposed.Flush(visibility);
    exposed.vh.Length = 12;
    assert(visibility.Prepare(*exposed.gpu) == Mode::Original);
    exposed.Pose(20, 1);
    visibility.Pose(exposed.ram, Fixture::channel, 1, 0.75, false);
    exposed.Emit(visibility, 1);
    assert(visibility.Prepare(*exposed.gpu) == Mode::NewFrame);
    assert(visibility.Output().deferredFaces == 0);
    assert(visibility.Output().phase == 0.5
        && std::abs(visibility.Output().work[12].X - visibility.Output().work[18].X) <= 1);
    exposed.Flush(visibility);
    exposed.vh.Length = 12;
    assert(visibility.Prepare(*exposed.gpu) == Mode::Intermediate);
    for (unsigned i = 0; i < 4; ++i)
        assert(visibility.Output().work[12 + i].X == visibility.Output().work[18 + i].X);
    rotating.Flush(rotation);
    rotating.vh.Length = 12;
    assert(rotation.Prepare(*rotating.gpu) == Mode::Intermediate);
    assert(rotation.Output().deferredFaces == 0 && rotation.Output().ChangedVertices() == 0);
}

void VariableCadence()
{
    for (unsigned interval : {2u, 3u, 4u, 5u}) {
        Fixture f;
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        for (unsigned sample = 0; sample < 5; ++sample) {
            const auto bank = sample & 1;
            f.Pose(static_cast<int>(sample * interval * 10), bank);
            runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false);
            f.Emit(runtime, bank);
            assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
            if (sample) {
                assert(runtime.Output().paired && std::abs(runtime.Output().phase - 1.0 / interval) < 1e-12);
                assert(runtime.Output().toTick - runtime.Output().fromTick == interval);
            }
            f.Flush(runtime);
            for (unsigned tick = 1; tick < interval; ++tick) {
                f.vh.Length = 12;
                const auto mode = runtime.Prepare(*f.gpu);
                assert(mode == (sample ? Mode::Intermediate : Mode::Original));
                if (sample) {
                    assert(runtime.Output().interpolatedFaces == (tick + 1 == interval ? 0u : 3u));
                    assert(std::abs(runtime.Output().phase - double(tick + 1) / interval) < 1e-12);
                }
            }
        }
    }
}

void DiscreteBufferLatency()
{
    for (const unsigned interval : {1u, 2u, 3u, 4u, 6u})
        for (const unsigned arrival : {0u, 1u, 2u, 3u}) {
            Fixture f;
            Runtime runtime(true);
            uint64_t previous = 100;
            for (unsigned sample = 0; sample < 12; ++sample) {
                const auto source = 100 + sample * interval;
                const auto available = source + arrival;
                const auto bank = sample & 1;
                runtime.Tick(available);
                runtime.Begin(7, false);
                f.Pose(static_cast<int>(sample * 10), bank);
                runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false, source);
                f.Emit(runtime, bank);
                const auto ram = f.ram;
                for (unsigned step = 0; step < interval; ++step) {
                    if (step) f.vh.Length = 12;
                    runtime.Tick(available + step);
                    const auto mode = runtime.Prepare(*f.gpu);
                    assert(mode == (step ? sample ? Mode::Intermediate : Mode::Original : Mode::NewFrame));
                    if (sample) {
                        const auto &frame = runtime.Output();
                        assert(frame.presentationTick == available + step - (arrival + interval - 1));
                        assert(frame.presentationTick == previous + 1);
                        assert(frame.fromTick <= frame.presentationTick && frame.presentationTick <= frame.toTick);
                        assert(frame.toTick <= source && frame.deferredFaces == 0);
                        assert(std::abs(frame.phase - double(step + 1) / interval) < 1e-12);
                        assert(frame.interpolatedFaces == (step + 1 == interval ? 0u : 3u));
                        assert((frame.ChangedVertices() == 0) == (step + 1 == interval));
                        assert(std::string_view(runtime.Reason()) == "buffered");
                        previous = frame.presentationTick;
                    }
                    if (!step) f.Flush(runtime);
                    assert(f.ram == ram);
                }
            }
        }

    Fixture f;
    Runtime runtime(true);
    const auto publish = [&](uint64_t source, uint64_t available, unsigned bank) {
        runtime.Tick(available);
        runtime.Begin(7, false);
        f.Pose(static_cast<int>(source - 100) * 10, bank);
        runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false, source);
        f.Emit(runtime, bank);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        f.vh.Length = 12;
    };
    publish(100, 102, 0);
    publish(102, 104, 1);
    assert(runtime.Output().presentationTick == 101);
    runtime.Tick(105);
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
    assert(runtime.Output().presentationTick == 102 && runtime.Output().phase == 1);
    assert(std::string_view(runtime.Reason()) == "buffered");
    const auto endpoint = runtime.Output().work;
    for (uint64_t tick = 106; tick <= 110; ++tick) {
        runtime.Tick(tick);
        assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
        assert(runtime.Output().presentationTick == 102 && runtime.Output().phase == 1);
        assert(std::string_view(runtime.Reason()) == "waiting-for-source");
        assert(!std::memcmp(runtime.Output().work.data(), endpoint.data(), endpoint.size() * sizeof(endpoint[0])));
    }
    publish(108, 111, 0);
    assert(runtime.Output().presentationTick == 103);
    assert(runtime.Output().fromTick == 102 && runtime.Output().toTick == 108);
    assert(std::abs(runtime.Output().phase - 1.0 / 6) < 1e-12);
    runtime.Tick(112);
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate && runtime.Output().presentationTick == 104);
    runtime.Tick(0);
    assert(runtime.Prepare(*f.gpu) == Mode::Original && !runtime.PoseGeneration());
}

void Billboards()
{
    Fixture f;
    f.Primitive(0x412);
    f.Write<int16_t>(0x242A, 1);
    f.Write<uint32_t>(0x243C, 0x2800);
    f.Write(0x2500, std::array<int16_t, 4>{0, 0, 0, 0});
    f.Write(0x2800, std::array<int16_t, 4>{100, 50, 200, 100});
    const auto pose = f.SnapshotAt(0, 1);
    assert(pose.faces.contains(0x2604));
    const auto &face = pose.faces.at(0x2604);
    assert(face.sources[0].key.Billboard());
    Near(pose.Position(face.sources[0]), {-100, -50, 1000});
    Near(pose.Position(face.sources[3]), {100, 50, 1000});
    Near(pose.Project(face.sources[0], pose.Position(face.sources[0])), {-384, -256, 500});

    TestRuntime runtime(true);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0, false, true);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Output().billboardFaces == 2);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Original);

    Transform camera;
    const double angle = MGS1FreecamCamera::Pi / 12;
    camera.r = {std::cos(angle), 0, std::sin(angle), 0, 1, 0, -std::sin(angle), 0, std::cos(angle)};
    camera.t = {20, 0, 0};
    f.Pose(0, 1);
    f.Matrix(Fixture::channel + 0x10, camera.Inverse());
    Transform world;
    world.t = {0, 0, 1000};
    for (unsigned i = 0; i < 2; ++i) f.Matrix(Fixture::root + i * 0x5C + 0x20, camera.Inverse() * world);
    world.r = {0, -1, 0, 1, 0, 0, 0, 0, 1};
    f.Matrix(0x2400, world);
    runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
    f.Emit(runtime, 1, false, true);
    const auto native = f.vertices;
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Output().billboardFaces == 2);
    const auto &frame = runtime.Output();
    assert(frame.phase == 0.5);
    assert(frame.interpolatedFaces == 8 && !frame.deferredBillboards && !frame.deferredFaces);
    for (const auto &binding : frame.bindings) {
        if (!binding.sources[0].key.Billboard()) continue;
        const auto first = binding.start;
        assert(frame.work[first].Y == frame.work[first + 1].Y);
        assert(frame.work[first + 2].Y == frame.work[first + 3].Y);
        assert(frame.work[first].X == frame.work[first + 2].X);
        assert(frame.work[first + 1].X == frame.work[first + 3].X);
        assert(frame.work[first + 1].X > frame.work[first].X);
        assert(frame.work[first + 2].Y > frame.work[first].Y);
        assert(frame.work[first].X != native[first].X);
        assert(!frame.work[first].Perspective && frame.work[first].U == native[first].U);
        assert(frame.work[first].ColorAndControl == native[first].ColorAndControl);
    }
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate && frame.phase == 1 && frame.ChangedVertices() == 0);

    for (unsigned flags : {0x200u, 0x800u, 0x2000u}) {
        f.Write<uint32_t>(0x2424, 0x412 | flags);
        assert(!f.SnapshotAt(1, 3).faces.contains(0x2704));
    }
    f.Write<uint32_t>(0x2424, 0x412);
    f.Write<uint32_t>(0x2450, 0x10000);
    assert(!f.SnapshotAt(1, 3).faces.contains(0x2704));
    f.Write<uint32_t>(0x2450, 0);
    f.Write<uint32_t>(0x243C, 0);
    f.Write(0, std::array<int16_t, 4>{10, 20, 30, 40});
    {
        // A NULL rectangle reads guest RAM address 0, as the native renderer does for chaff.
        const auto fromZero = f.SnapshotAt(1, 3);
        const auto &zeroFace = fromZero.faces.at(0x2704);
        Near(zeroFace.sources[0].offset, {-10, -20, 0});
        Near(zeroFace.sources[3].offset, {20, 20, 0});
    }
    f.Write(0, std::array<int16_t, 4>{});

    f.Write<uint32_t>(0x243C, 0x2800);
    auto scaled = pose;
    for (auto &[key, vertex] : scaled.vertices) {
        if (key.Billboard()) vertex.first.offset = vertex.first.offset * 2;
    }
    const auto &old = face.sources[0];
    const auto &wide = scaled.vertices.at(old.key).first;
    InterpolatedPose growing(pose, scaled, 0.5);
    Near(growing.Position(old, wide), {-150, -75, 1000});
    auto halfway = wide;
    halfway.offset = Lerp(old.offset, wide.offset, 0.5);
    Near(scaled.Project(halfway, growing.Position(old, wide)), {-576, -384, 500});

    auto saturated = old;
    saturated.local.x = 10000;
    const auto atEdge = pose.Project(saturated, pose.Position(saturated));
    assert(atEdge.x == 16368 - 384);
    f.Write(0x2500, std::array<int16_t, 4>{5000, 0, 0, 0});
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Output().deferredBillboards == 1);
    assert(runtime.Output().deferrals[1] >= 1);
}

void ClockDiscovery()
{
    Fixture f;
    f.ram.resize(0x12000);
    const std::array<uint32_t, 19> code {
        0x8F82004C, 0x27BDFFE8, 0xAFBF0010, 0x24420001, 0xAF82004C,
        0x0C0043C0, 0, 0x8F840050, 0x3C03800A, 0x8C63FBAC, 0xAF820050,
        0x00441023, 0xAF8206A0, 0x14600005, 0, 0x8F82069C, 0, 0x38420001, 0xAF82069C
    };
    const std::array<uint32_t, 4> getter {0x3C028000, 0x8C422000, 0x03E00008, 0};
    f.Write(0x10000, code);
    f.Write(0x10F00, getter);
    assert(!GuestClock::Find(f.ram));
    std::array<uint32_t, 40> waiter {};
    const std::array<uint32_t, 13> prologue {
        0x3C078000, 0x8CE73000, 0x27BDFFE0, 0xAFBF0018, 0xAFB10014, 0xAFB00010,
        0x00071140, 0x3C018000, 0x00220821, 0x8C304004, 0, 0x16000013, 0x00808821
    };
    const std::array<uint32_t, 9> wait {
        0x8E020008, 0x3C038000, 0x8C632000, 0x00511021, 0xAE02000C,
        0x0043102B, 0x10400002, 0x24620001, 0xAE02000C
    };
    std::copy(prologue.begin(), prologue.end(), waiter.begin());
    std::copy(wait.begin(), wait.end(), waiter.begin() + 31);
    f.Write(0x10200, waiter);
    const auto profile = GuestClock::Find(f.ram);
    assert(profile && profile->ticks == 0x2000 && profile->actorOffset == 0x50
        && profile->bankOffset == 0x69C && profile->passageOffset == 0x6A0
        && profile->tasks == 0x4000 && profile->activeTask == 0x3000);
    f.Write<uint32_t>(0x3000, 3);
    f.Write<uint32_t>(0x4064, 0x80005000);
    f.Write<uint32_t>(0x5004, 3);
    f.Write<uint32_t>(0x5008, 88);
    f.Write<uint32_t>(0x2000, 90);
    f.Write<uint32_t>(0x104C, 23);
    f.Write<uint32_t>(0x1050, 47);
    f.Write<uint32_t>(0x169C, 1);
    f.Write<uint32_t>(0x16A0, 2);
    const auto observed = profile->Read(f.ram, 0x80001000);
    assert(observed.source == 88 && observed.actor == 47 && observed.now == 90 && observed.sweep == 23);
    f.Write<uint32_t>(0x5004, 2);
    Throws([&] { profile->Read(f.ram, 0x80001000); });
    f.Write<uint32_t>(0x5004, 3);
    f.Write<uint32_t>(0x10028, 0xAF820054);
    assert(!GuestClock::Find(f.ram));
    f.Write(0x10000, code);
    f.Write<uint32_t>(0x10F08, 0);
    assert(!GuestClock::Find(f.ram));
    f.Write(0x10F00, getter);
    f.Write(0x10100, code);
    Throws([&] { GuestClock::Find(f.ram); });
    Throws([&] { profile->Read(f.ram, 0x80020000); });
}

void RenderOwnership()
{
    Fixture f;
    f.ram.resize(0x12000);
    const std::array<uint32_t, 10> prologue {
        0x8F8200BC, 0x27BDFFD8, 0xAFB3001C, 0x00809821,
        0xAFB00010, 0x3C108000, 0x26104000, 0xAFBF0020, 0xAFB20018, 0x10400007
    };
    const std::array<uint32_t, 10> actor {
        0x3C048000, 0x8C84269C, 0x27BDFFE8, 0xAFBF0010, 0x0C004100,
        0, 0x8FBF0010, 0x27BD0018, 0x03E00008, 0
    };
    const std::array<uint32_t, 14> priming {
        0x27BDFFE8, 0xAFBF0010, 0x0C004200, 0x00002021, 0x0C004200, 0x24040001,
        0x0C004100, 0x00002021, 0x0C004100, 0x24040001,
        0x8FBF0010, 0x27BD0018, 0x03E00008, 0
    };
    f.Write(0x10400, prologue);
    f.Write(0x10600, actor);
    f.Write(0x10700, priming);
    const MGS1FreecamCamera::Pipeline pipeline {0x10480, 0x104B8, Fixture::channel, 16};
    const auto boundary = PoseBoundary::Find(f.ram, pipeline);
    assert(boundary && boundary->actorReturn == 0x10618 && boundary->returnOffset == 32
        && boundary->primingReturns[0] == 0x10720 && boundary->primingReturns[1] == 0x10728
        && boundary->StopAddress(0x80008000) == 0x80BC);
    Runtime runtime(true);
    GuestClock::Timeline timeline;
    f.Pose(0, 0);
    for (const auto caller : boundary->primingReturns) {
        f.Write<uint32_t>(0x2020, caller | 0x80000000);
        const auto owned = boundary->Owns(f.ram, 0x80002000);
        assert(!owned);
        runtime.Begin(7, false, !owned);
        assert(runtime.Enabled() && !runtime.PoseGeneration()
            && std::string_view(runtime.Reason()) == "frame-initialization");
    }
    for (unsigned sample = 0; sample < 2; ++sample) {
        f.Write<uint32_t>(0x2020, boundary->actorReturn | 0x80000000);
        assert(boundary->Owns(f.ram, 0x80002000));
        const auto tick = 82 + sample * 2;
        const auto stamp = timeline.Sample({tick - 1, tick - 1, sample + 1, sample, 2}, tick);
        runtime.Tick(tick);
        runtime.Begin(7, false);
        f.Pose(static_cast<int>(sample * 20), sample);
        runtime.Pose(f.ram, Fixture::channel, sample, 0.75, false, stamp.tick);
        f.Emit(runtime, sample);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Enabled());
        assert(runtime.Output().paired == (sample != 0));
        if (sample) assert(runtime.Output().ChangedVertices() == 18);
        f.Flush(runtime);
        f.vh.Length = 12;
    }
    runtime.Begin(7, false, true);
    assert(runtime.Enabled() && !runtime.PoseGeneration() && runtime.Prepare(*f.gpu) == Mode::Original);
    f.Write<uint32_t>(0x2020, 0x80010500);
    Throws([&] { boundary->Owns(f.ram, 0x80002000); });
    Throws([&] { boundary->Owns(f.ram, 0x80200000); });
    f.Write<uint32_t>(0x10424, 0);
    assert(!PoseBoundary::Find(f.ram, pipeline));
    f.Write<uint32_t>(0x10424, 0x10400007);
    f.Write<uint32_t>(0x10610, 0);
    assert(!PoseBoundary::Find(f.ram, pipeline));
    f.Write(0x10600, actor);
    f.Write(0x10800, actor);
    Throws([&] { PoseBoundary::Find(f.ram, pipeline); });
    runtime.Disable();
    assert(!runtime.Enabled() && std::string_view(runtime.Reason()) == "disabled");
}

void SchedulerClockJitter()
{
    Fixture f;
    Runtime runtime(true);
    GuestClock::Timeline timeline;
    uint64_t previousCompleted = 0;
    bool completionJitter = false;
    for (unsigned sample = 0; sample < 20; ++sample) {
        const unsigned source = 100 + sample * 2, completed = source + (sample & 1);
        const auto stamp = timeline.Sample({completed, source, sample + 1, sample & 1, 2}, completed);
        assert(!stamp.reset && stamp.tick == source);
        runtime.Tick(completed);
        runtime.Begin(7, false);
        f.Pose(static_cast<int>(sample * 20), sample & 1);
        runtime.Pose(f.ram, Fixture::channel, sample & 1, 0.75, false, stamp.tick);
        f.Emit(runtime, sample & 1);
        runtime.Tick(source + 1);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        const auto &frame = runtime.Output();
        assert(frame.sourceTick == source && frame.completedTick == completed);
        if (sample) {
            assert(frame.phase == 0.5 && frame.toTick - frame.fromTick == 2);
            assert(frame.presentationTick == source - 1 && frame.deferredFaces == 0);
            completionJitter = completionJitter || completed - previousCompleted != 2;
        }
        previousCompleted = completed;
        f.Flush(runtime);
        f.vh.Length = 12;
        runtime.Tick(source + 2);
        assert(runtime.Prepare(*f.gpu) == (sample ? Mode::Intermediate : Mode::Original));
        if (sample) assert(runtime.Output().phase == 1);
    }
    assert(completionJitter);
    const auto reset = timeline.Sample({3, 2, 1, 0, 2}, 200);
    assert(reset.reset && reset.tick == 199);
    Throws([&] { timeline.Sample({3, 2, 1, 0, 2}, 200); });
    GuestClock::Timeline wrap;
    assert(wrap.Sample({0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFFFF, 0, 2}, 100).tick == 99);
    const auto wrapped = wrap.Sample({1, 0, 0, 1, 2}, 102);
    assert(!wrapped.reset && wrapped.tick == 101);
    GuestClock::Timeline invalid;
    Throws([&] { invalid.Sample({1, 2, 1, 0, 2}, 10); });
    Throws([&] { invalid.Sample({100, 0, 1, 0, 2}, 10); });
    Throws([&] { invalid.Sample({1, 0, 1, 2, 2}, 10); });
}

void CadenceTransitions()
{
    Fixture f;
    f.Primitive();
    TestRuntime runtime(true);
    uint64_t previousPresentation = 0;
    short previousX = -32768;
    unsigned sample = 0, distinct = 0, bufferedOlderPair = 0, waiting = 0;
    unsigned skip = 0;
    const std::array<unsigned, 22> intervals {4, 4, 4, 4, 2, 3, 2, 4, 1, 2, 6, 2, 3, 2, 4, 2, 2, 2, 2, 2, 2, 2};
    for (unsigned index = 0; index < intervals.size(); ++index) {
        const auto interval = intervals[index];
        const auto bank = sample++ & 1;
        runtime.Begin(7, false);
        f.Pose(static_cast<int>(runtime.time * 10), bank);
        runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false);
        f.Emit(runtime, bank);
        f.vertices[0].ColorAndControl = sample;
        for (unsigned step = 0; step < interval; ++step) {
            if (step) {
                f.vh.Length = 12;
                runtime.Begin(1, false);
                const auto generation = runtime.PoseGeneration();
                runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false);
                assert(runtime.PoseGeneration() == generation);
                ++skip;
            }
            const auto ram = f.ram;
            const auto mode = runtime.Prepare(*f.gpu);
            assert(f.ram == ram);
            assert(mode == (step ? index ? Mode::Intermediate : Mode::Original : Mode::NewFrame));
            if (mode == Mode::Original) continue;
            const auto &frame = runtime.Output();
            assert(frame.work[0].ColorAndControl == sample);
            assert(frame.presentationTick >= previousPresentation && frame.presentationTick <= runtime.time);
            assert(frame.work[12].X >= previousX);
            distinct += frame.work[12].X > previousX;
            previousX = frame.work[12].X;
            previousPresentation = frame.presentationTick;
            if (frame.paired) {
                assert(frame.phase >= 0 && frame.phase <= 1);
                assert(frame.presentationTick >= frame.fromTick && frame.presentationTick <= frame.toTick);
                assert(frame.current->generation - frame.previous->generation < 8);
                assert(!frame.deferredFaces);
                bufferedOlderPair += frame.target != frame.current;
                waiting += std::string_view(runtime.Reason()) == "waiting-for-source";
                const double expected = -768 + double(frame.presentationTick) * 38.4;
                assert(std::abs(frame.work[12].X - expected) <= 1);
            }
            if (!step) f.Flush(runtime);
        }
    }
    assert(skip > 30 && distinct > 35 && bufferedOlderPair > 5 && waiting > 0);

    f.vh.Length = 12;
    const auto phase = runtime.Output().phase;
    const auto presentation = runtime.Output().presentationTick;
    for (unsigned i = 0; i < 10; ++i) {
        assert(runtime.Runtime::Prepare(*f.gpu) == Mode::Intermediate);
        assert(runtime.Output().phase == phase && runtime.Output().presentationTick == presentation);
    }
    runtime.Tick(0);
    assert(runtime.Runtime::Prepare(*f.gpu) == Mode::Original && !runtime.PoseGeneration());
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    assert(runtime.Runtime::Prepare(*f.gpu) == Mode::NewFrame && !runtime.Output().paired);
    f.Flush(runtime);
    runtime.Begin(7, true);
    f.vh.Length = 12;
    assert(runtime.Runtime::Prepare(*f.gpu) == Mode::Original && !runtime.PoseGeneration());

    Runtime unclocked(true);
    Throws([&] { unclocked.Prepare(*f.gpu); });
}

void SourceClockChecks()
{
    Fixture f;
    Runtime runtime(true);
    auto publish = [&](uint64_t source, uint64_t available, int x, unsigned bank) {
        runtime.Tick(source);
        runtime.Begin(7, false);
        f.Pose(x, bank);
        runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false, source);
        f.Emit(runtime, bank);
        runtime.Tick(available);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        assert(runtime.Output().sourceTick == source);
        f.Flush(runtime);
        f.vh.Length = 12;
    };
    publish(10, 12, 0, 0);
    publish(13, 16, 30, 1);
    assert(runtime.Output().fromTick == 10 && runtime.Output().toTick == 13
        && std::abs(runtime.Output().phase - 1.0 / 3) < 1e-12);
    for (uint64_t tick = 17; tick <= 18; ++tick) {
        runtime.Tick(tick);
        assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
        assert(std::abs(runtime.Output().phase - double(tick - 15) / 3) < 1e-12);
    }
    runtime.Tick(21);
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate && runtime.Output().phase == 1);
    const auto endpoint = runtime.Output().work[12].X;
    publish(22, 23, 120, 0);
    assert(runtime.Output().fromTick == 13 && runtime.Output().toTick == 22);
    assert(runtime.Output().presentationTick == 13 && runtime.Output().work[12].X == endpoint);
    runtime.Tick(26);
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
    assert(runtime.Output().presentationTick == 15 && std::abs(runtime.Output().phase - 2.0 / 9) < 1e-12);
    f.Write<int16_t>(Fixture::channel + 0x56, 0);
    assert(runtime.QueueChanged(f.ram, Fixture::channel));
    runtime.Begin(1, false);
    const auto generation = runtime.PoseGeneration();
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false, runtime.EmulatedTick());
    assert(runtime.PoseGeneration() == generation);
    assert(runtime.Prepare(*f.gpu) == Mode::Original && std::string_view(runtime.Reason()) == "queue-lifetime");
    runtime.Tick(0);
    assert(runtime.Prepare(*f.gpu) == Mode::Original && std::string_view(runtime.Reason()) == "clock-reset");
    runtime.Begin(7, true);
    assert(runtime.Prepare(*f.gpu) == Mode::Original && std::string_view(runtime.Reason()) == "movie");
}

void LargeModelCollections()
{
    Fixture f;
    f.ram.resize(0x10000);
    constexpr uint32_t owner = 0x4000, first = owner + 0x48, count = 181;
    constexpr uint32_t parent = first + (count - 2) * 0x5C;
    std::copy_n(f.ram.begin() + Fixture::owner, 0x48, f.ram.begin() + owner);
    f.Write<uint32_t>(0x200, owner);
    f.Write<int16_t>(owner + 0x2E, count);
    Transform world;
    world.t.z = 1000;
    for (unsigned i = 0; i < count; ++i) {
        f.Matrix(first + i * 0x5C, world);
        f.Matrix(first + i * 0x5C + 0x20, world);
    }
    std::copy_n(f.ram.begin() + Fixture::root, 2 * 0x5C, f.ram.begin() + parent);
    f.Write<int32_t>(0x880 + 0x2C, count - 2);
    const auto snapshot = f.SnapshotAt(0, 1);
    assert(snapshot.roots.size() == count && snapshot.faces.size() == 3);
    assert(snapshot.faces.at(0x1204).sources[0].key.root == parent);
    TestRuntime runtime(true);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Original);
    f.Pose(20, 1);
    world.t.x = 20;
    for (unsigned i = 0; i < count; ++i) {
        f.Matrix(first + i * 0x5C, world);
        f.Matrix(first + i * 0x5C + 0x20, world);
    }
    runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
    f.Emit(runtime, 1);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Output().paired);
    assert(runtime.Output().interpolatedFaces == 3 && !runtime.Output().deferredFaces
        && runtime.Output().ChangedVertices() > 0);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate && runtime.Output().ChangedVertices() == 0);
    f.Write<int16_t>(owner + 0x2E, -1);
    Throws([&] { f.SnapshotAt(0, 3); });
    f.Write<int16_t>(owner + 0x2E, count);
    f.ram.resize(first + count * 0x5C - 1);
    Throws([&] { f.SnapshotAt(0, 3); });
}

void BufferedNearPlane()
{
    for (unsigned kind = 0; kind < 3; ++kind) {
        Fixture f;
        const unsigned type = kind == 2 ? 0x412 : 0x1012;
        if (kind) {
            f.Primitive(type);
            f.Write<int16_t>(0x242A, 1);
            if (kind == 2) {
                f.Write<uint32_t>(0x243C, 0x2800);
                f.Write(0x2500, std::array<int16_t, 4>{0, 0, 0, 0});
                f.Write(0x2800, std::array<int16_t, 4>{100, 50, 200, 100});
            }
        }
        Runtime runtime(true);
        for (unsigned sample = 0; sample < 3; ++sample) {
            const auto bank = sample & 1;
            f.Pose(static_cast<int>(sample * 20), bank);
            if (kind) f.Write<uint32_t>(0x2424, type | (sample == 1 ? 0x100u : 0));
            // Decreasing arrival lag keeps the older buffered pair available for residual recovery.
            runtime.Tick(sample + 3);
            runtime.Begin(7, false);
            runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false, sample * 2);
            f.Emit(runtime, bank, false, true, !kind && sample == 1);
            assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
            if (sample < 2) {
                f.Flush(runtime);
                f.vh.Length = 12;
            }
        }
        auto &frame = runtime.Output();
        assert(frame.target != frame.current && frame.phase == 0.5);
        const auto original = frame.current;
        const auto ram = f.ram;
        for (const double depth : {160.0, 159.0, 0.0, -1.0}) {
            auto clipped = std::make_shared<Snapshot>(*original);
            auto &root = clipped->roots.at(kind ? 0x2400 : Fixture::root);
            root.world.t.z = root.screen.t.z = depth;
            frame.current = clipped;
            for (const double phase : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                try { runtime.Interpolate(phase); }
                catch (const std::runtime_error &error) {
                    std::cerr << "Buffered near-plane case " << kind << ", depth " << depth
                        << ", phase " << phase << ": " << error.what() << std::endl;
                    throw;
                }
                const unsigned deferred = phase == 0 ? 0 : 2;
                assert(runtime.Enabled() && frame.deferredFaces == deferred && frame.deferrals[2] == deferred);
                assert(frame.interpolatedFaces == frame.bindings.size() - deferred);
                assert(frame.deferredBillboards == (kind == 2 ? deferred : 0));
                for (const auto &binding : frame.bindings) {
                    const bool affected = kind ? binding.sources[0].key.Primitive()
                        : binding.sources[0].key.model == 0x900;
                    if (affected && deferred)
                        assert(!std::memcmp(frame.work.data() + binding.start,
                            frame.baseline.data() + binding.start, 6 * sizeof(M2_VertexGPU_MGS1)));
                }
                assert(f.ram == ram);
            }
        }
        frame.current = original;
        runtime.Interpolate(0.5);
        assert(!frame.deferredFaces && frame.interpolatedFaces == frame.bindings.size());
        f.Flush(runtime);
        f.vh.Length = 12;
        runtime.Tick(6);
        assert(runtime.Prepare(*f.gpu) == Mode::Intermediate && runtime.Enabled());
    }
}

void PacketVisibility()
{
    for (unsigned hidden = 0; hidden < 2; ++hidden) {
        Fixture f;
        TestRuntime runtime(true);
        const auto root = Fixture::root + hidden * 0x5C;
        f.Write(0xD10, std::array<unsigned char, 4>{0, 1, 2, 3});
        f.Write<uint32_t>(root + 0x54, 0);
        f.Write<uint32_t>(root + 0x58, 0);
        const auto previous = f.SnapshotAt(0, 1);
        assert(previous.roots.contains(root));
        assert(previous.faces.size() == (hidden ? 2u : 1u));
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Pose(20, 1);
        f.Write<uint32_t>(root + 0x58, 0x1400 + hidden * 0x200);
        const auto current = f.SnapshotAt(1, 2);
        for (const auto &[address, face] : current.faces) {
            (void)address;
            if (face.root != root) continue;
            for (const auto &vertex : face.sources) {
                const auto old = previous.Previous(current, vertex);
                assert(old);
                Near(old->local, vertex.local);
            }
        }
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        assert(runtime.Output().deferredFaces == 0 && runtime.Output().interpolatedFaces == 3);
        for (unsigned first : {12u, 18u, 24u}) assert(std::abs(runtime.Output().work[first].X + 730) <= 1);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
        for (unsigned first : {12u, 18u, 24u}) {
            assert(runtime.Output().work[first].X == runtime.Output().baseline[first].X);
            assert(std::abs(runtime.Output().work[first].X - runtime.Output().work[12].X) <= 1);
        }
        const auto model = 0x800 + hidden * 0x80;
        f.Write(0xE00, Memory(f.ram).Read<std::array<int16_t, 16>>(0xC00 + hidden * 0x40));
        f.Write<uint32_t>(model + 0x38, 0xE00);
        f.Pose(40);
        f.Write<uint32_t>(root + 0x54, 0x1000 + hidden * 0x200);
        const auto changed = f.SnapshotAt(0, 3);
        const auto &source = changed.faces.at(0x1004 + hidden * 0x200).sources[0];
        assert(!current.Previous(changed, source));
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        assert(runtime.Output().deferredFaces == 1);
    }
    Fixture hidden;
    hidden.Write(0xD10, std::array<unsigned char, 4>{0, 1, 2, 3});
    Transform view;
    view.t = {80, 20, -10};
    hidden.Matrix(Fixture::channel + 0x10, view);
    for (unsigned i = 0; i < 2; ++i) {
        hidden.Write<uint32_t>(Fixture::root + i * 0x5C + 0x54, 0);
        hidden.Write<uint32_t>(Fixture::root + i * 0x5C + 0x58, 0);
    }
    const auto history = hidden.SnapshotAt(0, 1);
    assert(history.faces.empty() && history.roots.size() == 2 && !history.vertices.empty());
    Near(history.camera.Point({0, 0, 0}), {-80, -20, 10});
    Fixture indirect;
    indirect.Write<uint32_t>(Fixture::root + 0x48, 0);
    for (unsigned i = 0; i < 2; ++i)
        indirect.Write(0xD00 + i * 0x10, std::array<unsigned char, 4>{0x80, 0x81, 0x82, 0x83});
    Throws([&] { indirect.SnapshotAt(0, 1); });
}

void BufferedVisibility()
{
    Fixture f;
    TestRuntime runtime(true);
    f.Write(0xD10, std::array<unsigned char, 4>{0, 1, 2, 3});
    const auto commit = [&] {
        const std::array<unsigned, 13> commands {2, 0, 0, 3, 0, 4, 0, 0, 320, 224,
            1, f.vh.Length - 12, 12};
        std::copy(commands.begin(), commands.end(), f.commands.begin());
        f.ch.Length = static_cast<unsigned>(commands.size());
        f.ah.Length = 1;
        f.scene.BatchStartVertex = f.vh.Length;
        runtime.Commit(f.scene);
        f.ch.Length = 0;
    };
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    commit();
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Original);
    f.Pose(20, 1);
    runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
    f.Emit(runtime, 1, false, false, true);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    runtime.Interpolate(0);
    assert(runtime.Output().phase == 0);
    const auto nativeLength = f.vh.Length;
    commit();
    // The displayed endpoint still owns the face omitted by the newer native camera.
    assert(runtime.Output().vertexHeader.Length == nativeLength + 6);
    assert(runtime.Output().work[nativeLength].X == -768);
    assert(runtime.Output().replay.BatchStartVertex == runtime.Output().vertexHeader.Length);
    assert(f.vh.Length == nativeLength);
}

void VisibilitySafety()
{
    for (unsigned scenario = 0; scenario < 14; ++scenario) {
        Fixture f;
        TestRuntime runtime(true);
        f.Write(0xD10, std::array<unsigned char, 4>{0, 1, 2, 3});
        const bool multipass = scenario == 1;
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0, false, multipass);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        if (scenario >= 12)
            for (unsigned tick = 0; tick < 2; ++tick) assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Pose(scenario == 9 ? 2000 : 20, 1);
        if (scenario == 2) f.Write<uint32_t>(Fixture::owner + 0x28, 0x80);
        if (scenario == 3) {
            f.Write<uint32_t>(0x938, 0xE00);
            f.Write(0xE00, Memory(f.ram).Read<std::array<int16_t, 16>>(0xC00));
        }
        if (scenario == 4) f.Write<uint32_t>(0x1440, 0x1234);
        if (scenario == 5) f.Write<uint32_t>(0x1438, 0x3C010203);
        if (scenario == 6) f.Write<uint32_t>(Fixture::root + 0x58, 0);
        if (scenario == 7) {
            f.Write<int16_t>(Fixture::channel + 0x56, 0);
            runtime.QueueChanged(f.ram, Fixture::channel);
            f.Write<int16_t>(Fixture::channel + 0x56, 1);
            runtime.QueueChanged(f.ram, Fixture::channel);
        }
        if (scenario == 10) f.Write(0xD00, std::array<unsigned char, 4>{1, 0, 2, 3});
        if (scenario == 11) f.Write<uint32_t>(0x900, 0x400);
        if (scenario >= 12) {
            Transform clipped;
            clipped.t = {20, 0, scenario == 12 ? 160.0 : -160.0};
            f.Matrix(Fixture::root, clipped);
            f.Matrix(Fixture::root + 0x20, clipped);
        }
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1, false, multipass, true, {}, scenario >= 12);
        const auto mode = runtime.Prepare(*f.gpu);
        if (scenario == 2) {
            assert(mode == Mode::Original);
            continue;
        }
        assert(mode == Mode::NewFrame);
        std::array<unsigned, 13> commands {2, 0, 0, 3, scenario == 8 ? 16u : 0u,
            4, 0, 0, 320, 224, 1, f.vh.Length - 12, 12};
        std::copy(commands.begin(), commands.end(), f.commands.begin());
        f.ch.Length = static_cast<unsigned>(commands.size());
        f.ah.Length = 1;
        f.scene.BatchStartVertex = f.vh.Length;
        const auto length = f.vh.Length;
        runtime.Interpolate(0);
        runtime.Commit(f.scene);
        const bool restore = scenario == 0 || scenario == 1 || scenario == 5 || scenario == 9 || scenario >= 12;
        const auto &frame = runtime.Output();
        assert(frame.restoredFaces == (restore ? multipass || scenario >= 12 ? 2u : 1u : 0u));
        assert(frame.vertexHeader.Length == length + frame.restoredFaces * 6);
        if (restore) {
            assert(frame.work[length].ColorAndControl == 0xAABBCCDD);
            assert(frame.work[length].TextureRange == 0x12345678 && frame.work[length].U == 77);
            if (multipass) assert(frame.work[length + 6].ColorAndControl == 0xDDCCBBAA);
        }
        const auto original = f.vertices;
        {
            BorrowedScene borrow(*f.gpu, runtime.Output(), Mode::NewFrame);
            assert(f.gpu->Scene == &f.scene && f.vh.Length == length);
            borrow.Submitted();
            assert(f.ch.Length == 0 && f.scene.BatchStartVertex == length);
        }
        assert(!std::memcmp(original.data(), f.vertices.data(), original.size() * sizeof(original[0])));
        if (scenario >= 12) {
            f.vh.Length = 12;
            assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
            assert(runtime.Output().phase == 0.5 && runtime.Output().restoredFaces == 2 && runtime.Enabled());
        }
    }

    Fixture grouped;
    grouped.ram.resize(0x20000);
    grouped.Write<uint32_t>(0x10100 - 8, 0x3C140000);
    grouped.Write<uint32_t>(0x10100 - 4, 0x8E942000);
    grouped.Write(0x10100, std::array<uint32_t, 5>{0x9482002C, 0, 0x10400003, 0x00541024, 0x10400005});
    assert(FindGroupMask(grouped.ram) == 0x2000u);
    grouped.Write<uint16_t>(Fixture::owner + 0x2C, 1);
    grouped.Write<uint32_t>(0x2000, 1);
    assert(!grouped.SnapshotAt(0, 1).residentFaces.empty());
    grouped.Write<uint32_t>(0x2000, 2);
    assert(grouped.SnapshotAt(0, 2).residentFaces.empty());
    grouped.Write<uint32_t>(0x10100 + 12, 0);
    assert(!FindGroupMask(grouped.ram));
}

void VisibilityCommands()
{
    using namespace MGS1FrameVisibility;
    const std::array<unsigned, 1> auxiliary {160 | (112 << 16)};
    const std::array<unsigned, 21> commands {5, 0, 2, 0, 0, 3, 16, 4, 0, 0, 320, 224,
        1, 18, 12, 5, 1, 6, 1, 6, 30};
    const auto draws = Parse(commands, auxiliary, 36);
    assert(draws.size() == 2 && draws[0].state.complete && draws[1].state.complete);
    assert(draws[0].state.region != draws[1].state.region);
    std::vector<M2_VertexGPU_MGS1> vertices(64);
    std::array<M2_VertexGPU_MGS1, 6> a {}, b {};
    for (auto &vertex : a) vertex.ColorAndControl = 1;
    for (auto &vertex : b) vertex.ColorAndControl = 2;
    std::multimap<unsigned, Insertion> insertions;
    insertions.emplace(18, Insertion{12, b, 2});
    insertions.emplace(18, Insertion{12, a, 1});
    unsigned length = 36;
    const auto output = Weave(commands, draws, {{18, true}}, insertions, vertices, length);
    assert(output && length == 48 && vertices[36].ColorAndControl == 1 && vertices[42].ColorAndControl == 2);
    const auto result = Parse(*output, auxiliary, length);
    unsigned drawn = 0;
    for (const auto &draw : result) drawn += draw.count;
    assert(drawn == 30);
    const auto operations = [](std::span<const unsigned> stream) {
        std::vector<unsigned> out;
        for (size_t i = 0; i < stream.size(); i += Words(stream[i]))
            if (stream[i] != 1) out.insert(out.end(), stream.begin() + i, stream.begin() + i + Words(stream[i]));
        return out;
    };
    assert(operations(commands) == operations(*output));
    Throws([&] { Parse(std::span(commands).first(4), auxiliary, 36); });
    Throws([&] { Parse(std::array<unsigned, 1>{7}, auxiliary, 36); });
    Throws([&] { Parse(std::array<unsigned, 3>{2, 0, 1}, auxiliary, 36); });
    Throws([&] { Parse(std::array<unsigned, 3>{1, 7, 30}, auxiliary, 36); });
    unsigned end = 60;
    assert(!Weave(commands, draws, {}, insertions, vertices, end) && end == 60);

    std::array<M2_VertexGPU_MGS1, 4> quad {};
    quad[0].X = quad[2].X = -100;
    quad[1].X = quad[3].X = 100;
    quad[0].Y = quad[1].Y = -100;
    quad[2].Y = quad[3].Y = 100;
    assert(Visible(quad, draws[0].state, Culling::AnyTriangle));
    std::swap(quad[0], quad[1]);
    std::swap(quad[2], quad[3]);
    assert(!Visible(quad, draws[0].state, Culling::AnyTriangle) && Visible(quad, draws[0].state, Culling::None));
    for (auto &vertex : quad) vertex.X = 2576;
    assert(!Visible(quad, draws[0].state, Culling::None));

    insertions.clear();
    insertions.emplace(18, Insertion{12, a, 1, 18});
    length = 36;
    std::map<size_t, unsigned> destinations;
    const auto reused = Weave(commands, draws, {{18, true}}, insertions, vertices, length, &destinations);
    assert(reused && length == 36 && destinations.at(1) == 18 && vertices[18].ColorAndControl == 1);
    assert(operations(*reused) == operations(commands));
    unsigned references = 0;
    for (const auto &draw : Parse(*reused, auxiliary, length))
        references += draw.first <= 18 && draw.first + draw.count >= 24;
    assert(references == 1);
    Throws([&] { Weave(commands, draws, {}, insertions, vertices, length); });
    insertions.begin()->second.reuse = 36;
    Throws([&] { Weave(commands, draws, {}, insertions, vertices, length); });
}

void VisibilityDomains()
{
    using namespace MGS1FrameVisibility;
    const Domain whole {{{0, 0}, {2, 0}, {2, 2}, {0, 2}}};
    const Domain left {{{0, 0}, {1, 0}, {1, 2}, {0, 2}}};
    const Domain right {{{1, 0}, {2, 0}, {2, 2}, {1, 2}}};
    const Domain gap {{{0, 0}, {0.5, 0}, {0.5, 2}, {0, 2}}};
    assert(Area(whole) == 4 && IntersectionArea(whole, left) == 2);
    assert(IntersectionArea(left, right) == 0);
    assert(Covers(std::array<Domain, 1>{whole}, std::array{left, right}));
    assert(Covers(std::array{left, right}, std::array<Domain, 1>{whole}));
    assert(!Covers(std::array{gap, right}, std::array<Domain, 1>{whole}));
    assert(!Covers(std::array{left, left}, std::array<Domain, 1>{whole}));
    assert(!Covers(std::array{whole, left}, std::array<Domain, 1>{right}));
    auto reversed = whole;
    std::reverse(reversed.begin(), reversed.end());
    assert(Covers(std::array<Domain, 1>{reversed}, std::array{left, right}));
    auto crossed = whole;
    std::swap(crossed[1], crossed[2]);
    assert(!Partition(std::array<Domain, 1>{crossed}));
}

void VisibilityBudgets()
{
    using namespace MGS1FrameVisibility;
    const std::array<unsigned, 1> auxiliary {160 | (112 << 16)};
    for (bool reuse : {false, true}) {
        for (unsigned excess = 0; excess < 3; ++excess) {
            std::vector<unsigned> commands {2, 0, 0, 3, 0, 4, 0, 0, 320, 224, 1, reuse ? 18u : 6u, 12};
            commands.resize((reuse ? 19994 : 19997) + excess, 6);
            std::vector<M2_VertexGPU_MGS1> vertices(30);
            for (auto &vertex : vertices) vertex.ColorAndControl = 17;
            const auto original = vertices;
            unsigned length = reuse ? 30 : 18;
            const auto initialLength = length;
            Insertion insertion {10, {}, 0, reuse ? std::optional<unsigned>{18} : std::nullopt};
            for (auto &vertex : insertion.vertices) vertex.ColorAndControl = 42;
            std::map<size_t, unsigned> destinations {{123, 456}};
            const auto before = destinations;
            const auto result = Weave(commands, Parse(commands, auxiliary, length),
                reuse ? std::map<unsigned, bool>{{18, true}} : std::map<unsigned, bool>{},
                {{reuse ? 18u : 12u, insertion}}, vertices, length, &destinations);
            assert(bool(result) == (excess == 0));
            if (result) {
                assert(result->size() == 20000 && length == (reuse ? 30u : 24u));
                assert(vertices[18].ColorAndControl == 42 && destinations.at(0) == 18);
                Parse(*result, auxiliary, length);
            } else {
                assert(length == initialLength && destinations == before);
                assert(!std::memcmp(vertices.data(), original.data(), original.size() * sizeof(original[0])));
            }
        }
    }
    for (unsigned capacity : {23u, 24u}) {
        const std::vector<unsigned> commands {2, 0, 0, 3, 0, 4, 0, 0, 320, 224, 1, 6, 12};
        std::vector<M2_VertexGPU_MGS1> vertices(capacity);
        unsigned length = 18;
        std::map<size_t, unsigned> destinations {{123, 456}};
        const auto result = Weave(commands, Parse(commands, auxiliary, length), {},
            {{12, Insertion{10, {}, 0}}}, vertices, length, &destinations);
        assert(bool(result) == (capacity == 24));
        if (result) {
            assert(length == 24 && destinations.at(0) == 18);
        } else {
            assert(length == 18 && destinations.at(123) == 456);
        }
    }
    Throws([&] {
        const std::array<unsigned, 3> commands {1, 6, 12};
        std::vector<M2_VertexGPU_MGS1> vertices(18);
        unsigned length = 19;
        Weave(commands, Parse(commands, auxiliary, length), {}, {}, vertices, length);
    });

    for (unsigned scenario = 0; scenario < 6; ++scenario) {
        Fixture f;
        TestRuntime runtime(true);
        const bool multipass = scenario == 1, commandBudget = scenario >= 2, onlyCulling = scenario == 5;
        f.Write(0xD10, std::array<unsigned char, 4>{0, 1, 2, 3});
        if (!commandBudget) f.vh.Capacity = multipass ? 54 : 30;
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0, false, multipass);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Pose(20, 1);
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1, false, multipass, !onlyCulling);
        if (!commandBudget) {
            const auto end = multipass ? 48u : 30u;
            for (unsigned i = f.vh.Length; i < end; ++i) f.vertices[i] = {};
            f.vh.Length = end;
        }
        const auto original = f.vertices;
        const auto ram = f.ram;
        const auto nativeLength = f.vh.Length;
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        runtime.Interpolate(0);
        if (onlyCulling)
            for (unsigned i = 18; i < 24; ++i) runtime.Output().work[i].X = -32768;
        std::vector<unsigned> crowded;
        if (commandBudget) {
            crowded = {2, 0, 0, 3, 0, 4, 0, 0, 320, 224, 1, nativeLength - 12, 12};
            crowded.resize(scenario == 2 ? 19994 : scenario == 3 ? 19995 : 19999, 6);
            f.ch = {crowded.data(), crowded.size(), static_cast<unsigned>(crowded.size())};
            f.ah.Length = 1;
            f.scene.BatchStartVertex = nativeLength;
            runtime.Commit(f.scene);
        } else {
            f.Flush(runtime);
        }
        const auto &frame = runtime.Output();
        const bool fits = scenario == 2;
        assert(runtime.Enabled() && frame.restoredFaces == (fits ? 1u : 0u));
        assert(frame.vertexHeader.Length == nativeLength + (fits ? 6 : 0));
        assert(!frame.culledFaces && frame.restoredIdentities.size() == (fits ? 1u : 0u));
        if (fits) {
            assert(frame.commands.size() == 20000 && frame.restoredBindings.size() == 1);
        } else {
            assert(frame.rejectedCandidates && frame.commands == frame.canonical && frame.restoredBindings.empty());
        }
        assert(f.vh.Length == nativeLength && f.ram == ram);
        assert(!std::memcmp(f.vertices.data(), original.data(), original.size() * sizeof(original[0])));
    }
}

void PartialVisibility()
{
    for (unsigned kind = 0; kind < 8; ++kind) {
        Fixture f;
        Runtime runtime(true);
        const bool multipass = kind == 1 || kind == 7;
        std::vector<unsigned> crowded;
        std::vector<M2_VertexGPU_MGS1> original;
        FaceIdentity identity;
        const unsigned samples = kind == 4 || kind == 5 ? 3 : 2;
        for (unsigned sample = 0; sample < samples; ++sample) {
            const auto bank = sample & 1;
            f.Pose(static_cast<int>(sample * 20), bank);
            const unsigned parent = 0x1004 + bank * 0x400, tile = 0x2004 + bank * 0x400;
            if (sample && (kind == 2 || kind == 5)) f.Write<uint32_t>(parent + 8, 1);
            const auto pose = f.SnapshotAt(bank, 1);
            const auto &face = pose.faces.at(parent);
            std::map<uint32_t, Division> divisions;
            if (sample) {
                Division half {tile, parent, {}};
                for (unsigned v = 0; v < 4; ++v) {
                    const auto point = v & 1 ? Lerp(face.sources[v - 1].local, face.sources[v].local, sample == 2 ? 0.25 : 0.5)
                        : face.sources[v].local;
                    half.local[v] = {static_cast<int32_t>(point.x * 16),
                        static_cast<int32_t>(point.y * 16), static_cast<int32_t>(point.z * 16)};
                }
                divisions.emplace(tile, half);
                f.Write(tile, face.packet);
            }
            // Exercise the older, more-complete proposal even with reduced source spacing.
            runtime.Tick(sample + 3);
            runtime.Begin(7, false);
            runtime.Pose(f.ram, Fixture::channel, bank, 0.75, false, sample * 2, divisions);
            f.Emit(runtime, bank, false, multipass, false, divisions, false,
                sample ? std::set<uint32_t>{parent} : std::set<uint32_t>{});
            const auto native = f.vertices;
            const auto ram = f.ram;
            assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
            if (!sample) {
                original.assign(f.vertices.begin() + 12, f.vertices.begin() + 12 + (multipass ? 12 : 6));
            } else {
                identity = runtime.Output().current->faces.at(tile).identity;
                if (kind == 3) {
                    auto clipped = std::make_shared<Snapshot>(*runtime.Output().previous);
                    auto &root = clipped->roots.at(Fixture::root);
                    root.world.t.z = root.screen.t.z = -1000;
                    runtime.Output().previous = clipped;
                    runtime.Interpolate(0.5);
                }
            }
            if (sample && kind >= 6) {
                crowded = {2, 0, 0, 3, 0, 4, 0, 0, 320, 224, 1, f.vh.Length - 12, 12};
                crowded.resize(19999, 6);
                f.ch = {crowded.data(), crowded.size(), static_cast<unsigned>(crowded.size())};
                f.ah.Length = 1;
                f.scene.BatchStartVertex = f.vh.Length;
                runtime.Commit(f.scene);
            } else {
                f.Flush(runtime);
            }
            assert(f.ram == ram && !std::memcmp(f.vertices.data(), native.data(), native.size() * sizeof(native[0])));
            if (sample + 1 < samples) {
                f.vh.Length = 12;
                continue;
            }
            const auto &frame = runtime.Output();
            assert(frame.vertexHeader.Length == frame.baseline.size());
            if (kind == 2 || kind == 3 || kind >= 6) {
                assert(frame.restoredBindings.empty() && frame.rejectedCandidates > 0);
                if (kind >= 6) {
                    assert(runtime.Enabled() && frame.restoredIdentities.empty() && !frame.culledFaces);
                    assert(frame.commands == frame.canonical);
                }
                continue;
            }
            assert(frame.restoredIdentities.contains(identity) && frame.restoredFaces == (multipass ? 2u : 1u));
            size_t pass = 0;
            for (const auto &[first, restored] : frame.restoredBindings) {
                assert(restored.GetFace().identity == identity && first < frame.baseline.size());
                assert(restored.owner == (kind == 5 ? frame.target : frame.previous));
                if (kind >= 4) {
                    assert(frame.target != frame.current && frame.phase == 0.5);
                    const auto width = frame.work[first + 1].X - frame.work[first].X;
                    const auto expected = (original[1].X - original[0].X) / (kind == 5 ? 2 : 1);
                    assert(std::abs(width - expected) <= 1);
                    if (kind == 5) assert(frame.rejectedCandidates > 0);
                } else {
                    assert(!std::memcmp(frame.work.data() + first, original.data() + pass * 6, 6 * sizeof(original[0])));
                }
                ++pass;
            }
            assert(pass == (multipass ? 2u : 1u));
        }
    }
}

void QueueInitialization()
{
    Fixture f;
    TestRuntime runtime(true);
    runtime.Begin(7, false);
    f.Write<int16_t>(Fixture::channel + 0x52, 0);
    f.Write<int16_t>(Fixture::channel + 0x54, 0);
    f.Write<int16_t>(Fixture::channel + 0x56, 0);
    assert(!runtime.QueueChanged(f.ram, Fixture::channel));
    // SetParam publishes prim_index before queue_size.
    f.Write<int16_t>(Fixture::channel + 0x54, 256);
    assert(!runtime.QueueChanged(f.ram, Fixture::channel));
    assert(runtime.Enabled() && !runtime.PoseGeneration());
    TestRuntime incomplete(true);
    incomplete.Begin(7, false);
    Throws([&] { incomplete.Pose(f.ram, Fixture::channel, 0, 0.75, false); });
    f.Write<int16_t>(Fixture::channel + 0x52, 256);
    f.Write<int16_t>(Fixture::channel + 0x56, 1);
    f.Primitive();
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    assert(runtime.PoseGeneration() == 1);
    f.Emit(runtime, 0);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Original);
    f.Pose(20, 1);
    Transform world;
    world.t = {20, 0, 1000};
    f.Matrix(0x2400, world);
    runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
    f.Emit(runtime, 1);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Output().paired);
    assert(runtime.Output().interpolatedFaces == 7 && !runtime.Output().deferredFaces);
    assert(runtime.Output().ChangedVertices() > 0);
    for (const auto &binding : runtime.Output().bindings)
        if (binding.sources[0].key.Primitive())
            assert(runtime.Output().work[binding.start].X != runtime.Output().baseline[binding.start].X);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate && runtime.Output().ChangedVertices() == 0);
    for (const auto &binding : runtime.Output().bindings)
        if (binding.sources[0].key.Primitive())
            assert(runtime.Output().work[binding.start].X == runtime.Output().baseline[binding.start].X);
    f.Write<int16_t>(Fixture::channel + 0x54, 257);
    Throws([&] { runtime.QueueChanged(f.ram, Fixture::channel); });
    f.Write<int16_t>(Fixture::channel + 0x54, 255);
    assert(runtime.QueueChanged(f.ram, Fixture::channel));
    runtime.Begin(1, true);
    f.Write<int16_t>(Fixture::channel + 0x52, 0);
    assert(!runtime.QueueChanged(f.ram, Fixture::channel));
    assert(runtime.Enabled() && !runtime.PoseGeneration());
}

void WorldQuads()
{
    Fixture f;
    f.Primitive();
    const auto first = f.SnapshotAt(0, 1);
    assert(first.faces.contains(0x2604) && first.faces.at(0x2604).words == 9);
    Near(first.Project(first.faces.at(0x2604).sources[0], {-10000, 10000, 1000}), {-16384, 16368, 500});
    assert(first.Project(first.faces.at(0x1004).sources[0], {-10000, 10000, 1000}).x < -16384);
    TestRuntime runtime(true);
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    MGS1RenderCaptureSource::Match wrong {MGS1RenderCaptureSource::Status::Exact, 0x2604};
    std::copy_n(first.faces.at(0x2604).packet.begin(), 9, wrong.words.begin());
    Throws([&] { runtime.Polygon(wrong, 12, f.vh, 12); });
    f.Emit(runtime, 0, false, true);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    assert(runtime.Output().bindings.size() == 14);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Original);
    f.Pose(0, 1);
    Transform view;
    view.t = {20, 0, 0};
    f.Matrix(Fixture::channel + 0x10, view);
    Transform screen;
    screen.t = {20, 0, 1000};
    for (unsigned i = 0; i < 2; ++i) f.Matrix(Fixture::root + i * 0x5C + 0x20, screen);
    runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
    f.Emit(runtime, 1, false, true);
    const auto native = f.vertices;
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    assert(runtime.Output().interpolatedFaces == 14 && !runtime.Output().deferredFaces);
    for (const auto &binding : runtime.Output().bindings) {
        if (binding.sources[0].key.root != 0x2400) continue;
        assert(runtime.Output().work[binding.start].X == -728);
        assert(runtime.Output().work[binding.start].ColorAndControl == native[binding.start].ColorAndControl);
    }
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
    for (const auto &binding : runtime.Output().bindings) {
        if (binding.sources[0].key.root != 0x2400) continue;
        const auto &value = runtime.Output().work[binding.start];
        assert(value.X == native[binding.start].X && !value.Perspective);
        assert(value.ColorAndControl == native[binding.start].ColorAndControl
            && value.TextureRange == native[binding.start].TextureRange && value.U == native[binding.start].U);
    }
    f.Write<int16_t>(Fixture::channel + 0x54, 256);
    runtime.QueueChanged(f.ram, Fixture::channel);
    f.Write<int16_t>(Fixture::channel + 0x54, 255);
    runtime.QueueChanged(f.ram, Fixture::channel);
    f.Pose(0);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    f.Emit(runtime, 0);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Output().deferredFaces == 4);
    for (auto flag : {0x200u, 0x800u, 0x2000u}) {
        Fixture excluded;
        excluded.Primitive(0x1012 | flag);
        excluded.Write<uint32_t>(0x2438, 0);
        assert(excluded.SnapshotAt(0, 1).faces.size() == 3);
    }
    Fixture hidden;
    hidden.Primitive(0x1112);
    const auto invisible = hidden.SnapshotAt(0, 1);
    assert(invisible.faces.size() == 3 && invisible.roots.contains(0x2400));
    hidden.Write<uint32_t>(0x2424, 0x1012);
    const auto visible = hidden.SnapshotAt(0, 2);
    assert(invisible.Previous(visible, visible.faces.at(0x2604).sources[0]));
    hidden.Write<uint32_t>(0x2420, Fixture::root);
    const auto reparented = hidden.SnapshotAt(0, 3);
    assert(reparented.faces.at(0x2604).sources[0].key.model == Fixture::root);
    assert(!visible.Previous(reparented, reparented.faces.at(0x2604).sources[0]));
    Fixture custom;
    custom.Primitive();
    custom.Write<uint32_t>(0x2450, 0xDEAD);
    custom.Write<uint32_t>(0x2438, 0);
    assert(custom.SnapshotAt(0, 1).faces.size() == 3);
    Fixture noBasis;
    noBasis.Primitive();
    noBasis.Write<int16_t>(Fixture::owner + 0x2E, 0);
    assert(noBasis.SnapshotAt(0, 1).faces.empty());
    Fixture invalid;
    invalid.Primitive();
    invalid.Write<int16_t>(0x2430, 52);
    Throws([&] { invalid.SnapshotAt(0, 1); });
    Fixture clipped;
    clipped.Primitive();
    TestRuntime clip(true);
    clip.Begin(7, false);
    Transform world;
    world.t = {5000, 0, 1000};
    clipped.Matrix(0x2400, world);
    clip.Pose(clipped.ram, Fixture::channel, 0, 0.75, false);
    clipped.Emit(clip, 0);
    assert(clip.Prepare(*clipped.gpu) == Mode::NewFrame);
    clipped.Flush(clip);
    clipped.vh.Length = 12;
    assert(clip.Prepare(*clipped.gpu) == Mode::Original);
    clipped.Pose(0, 1);
    world.t.x = 4000;
    clipped.Matrix(0x2400, world);
    clip.Pose(clipped.ram, Fixture::channel, 1, 0.75, false);
    clipped.Emit(clip, 1);
    assert(clip.Prepare(*clipped.gpu) == Mode::NewFrame && !clip.Output().deferredFaces);
    for (const auto &binding : clip.Output().bindings)
        if (binding.sources[0].key.Primitive())
            assert(clip.Output().work[binding.start].X == 16368);
    clipped.Flush(clip);
    clipped.vh.Length = 12;
    assert(clip.Prepare(*clipped.gpu) == Mode::Intermediate);
    for (const auto &binding : clip.Output().bindings)
        if (binding.sources[0].key.Primitive())
            assert(clip.Output().work[binding.start].X == clip.Output().baseline[binding.start].X);
}

void WorldQuadPrecision()
{
    Fixture f;
    f.Primitive();
    TestRuntime runtime(true);
    const auto emit = [&](unsigned bank) {
        const auto pose = f.SnapshotAt(bank, bank + 1);
        const auto address = bank ? 0x2704u : 0x2604u;
        const auto &face = pose.faces.at(address);
        MGS1PrimitivePrecision::Quad quad {};
        std::copy_n(face.packet.begin(), 9, quad.packet.begin());
        for (auto &point : quad.precise) point = {3, 5};
        MGS1PrimitivePrecision::Sources sources {{address, quad}};
        MGS1RenderCaptureSource::Match source {MGS1RenderCaptureSource::Status::Exact, address};
        std::copy(quad.packet.begin(), quad.packet.end(), source.words.begin());
        constexpr std::array<unsigned, 6> corners {0, 1, 2, 3, 2, 1};
        f.vh.Length = 18;
        f.scene.BatchStartVertex = 12;
        for (unsigned i = 0; i < 6; ++i) {
            const auto &vertex = face.sources[corners[i]];
            const auto projected = pose.Project(vertex, pose.Position(vertex));
            f.vertices[12 + i] = {0x2E808080, static_cast<int16_t>(std::lround(projected.x)),
                static_cast<int16_t>(std::lround(projected.y)), 0, 123, 45, 67, 0xAABBCCDD};
        }
        assert(MGS1PrimitivePrecision::Apply(sources, source, quad.packet, std::span(f.vertices).subspan(12, 6), true));
        runtime.Polygon(source, 9, f.vh, 12);
    };
    runtime.Begin(7, false);
    runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
    emit(0);
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
    assert(runtime.Output().work[12].X == f.vertices[12].X);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Original);
    f.Pose(0, 1);
    Transform view;
    view.t = {20, 0, 0};
    f.Matrix(Fixture::channel + 0x10, view);
    view.t.z = 1000;
    for (unsigned i = 0; i < 2; ++i) f.Matrix(Fixture::root + i * 0x5C + 0x20, view);
    runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
    emit(1);
    const auto native = f.vertices[12];
    assert(runtime.Prepare(*f.gpu) == Mode::NewFrame && runtime.Output().paired);
    assert(std::abs(runtime.Output().work[12].X - (-727)) <= 1);
    assert(runtime.Output().work[12].Y == native.Y);
    assert(runtime.Output().work[12].TextureRange == native.TextureRange && !runtime.Output().work[12].Perspective);
    f.Flush(runtime);
    f.vh.Length = 12;
    assert(runtime.Prepare(*f.gpu) == Mode::Intermediate);
    const auto endpoint = runtime.Output().work[12];
    assert(endpoint.X == native.X && endpoint.Y == native.Y && endpoint.ColorAndControl == native.ColorAndControl);
}

void WorldLines()
{
    for (const unsigned kind : {21u, 22u})
    for (const bool affine : {false, true}) for (const bool multipass : {false, true}) {
        Fixture f;
        f.Line(kind);
        const unsigned stride = kind == 22 ? 52 : 40;
        const auto first = f.SnapshotAt(0, 1);
        const auto &face = first.faces.at(0x2604);
        assert(first.faces.size() == 7 && face.words == (kind == 22 ? 12u : 9u));
        assert(face.sources[0].key.Line() && !face.sources[0].key.Billboard());
        assert(face.sources[0].key != face.sources[2].key);
        Near(face.sources[0].local, face.sources[2].local);
        Near(face.sources[1].local, face.sources[3].local);
        Near(face.sources[0].local, first.faces.at(0x1004).sources[0].local);
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        MGS1RenderCaptureSource::Match wrong {MGS1RenderCaptureSource::Status::Exact, 0x2604};
        std::copy(face.packet.begin(), face.packet.end(), wrong.words.begin());
        Throws([&] { runtime.Polygon(wrong, kind == 22 ? 9 : 12, f.vh, 12); });
        f.Emit(runtime, 0, affine, multipass);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        std::map<Key, M2_VertexGPU_MGS1> previous;
        for (const auto &binding : runtime.Output().bindings)
            for (unsigned v = 0; v < 4; ++v)
                previous.emplace(binding.sources[v].key, binding.native[v]);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Pose(0, 1);
        Transform view;
        view.t = {100, 0, 0};
        f.Matrix(Fixture::channel + 0x10, view);
        Transform screen;
        screen.t = {100, 0, 1000};
        for (unsigned i = 0; i < 2; ++i) f.Matrix(Fixture::root + i * 0x5C + 0x20, screen);
        f.Write(0x2500 + 5 * 8, std::array<int16_t, 4>{-200, 300, 0, 0});
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1, affine, multipass);
        const auto native = f.vertices;
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        auto &frame = runtime.Output();
        assert(frame.interpolatedFaces == (multipass ? 14u : 7u) && !frame.deferredFaces);
        std::optional<short> attachment;
        for (const auto &binding : frame.bindings)
            if (binding.address == 0x1404) attachment = frame.work[binding.start].X;
        assert(attachment);
        unsigned lines = 0;
        for (const auto &binding : frame.bindings) {
            if (!binding.sources[0].key.Line()) continue;
            ++lines;
            const auto firstVertex = binding.start;
            if (binding.address == 0x2704) assert(frame.work[firstVertex].X == *attachment);
            const auto &a = frame.work[firstVertex], &b = frame.work[firstVertex + 2];
            if (binding.address == 0x2704 + 2 * stride)
                assert(b.X - a.X == 16 && b.Y - a.Y == 8);
            else
                assert(b.X - a.X == native[firstVertex + 2].X - native[firstVertex].X
                    && b.Y - a.Y == native[firstVertex + 2].Y - native[firstVertex].Y);
            for (unsigned v = 0; v < 6; ++v) {
                auto expected = native[firstVertex + v];
                const auto &actual = frame.work[firstVertex + v];
                expected.X = actual.X;
                expected.Y = actual.Y;
                expected.Perspective = actual.Perspective;
                assert(!std::memcmp(&actual, &expected, sizeof(actual)));
                assert((affine || kind == 21) == (actual.Perspective == 0));
            }
        }
        assert(lines == (multipass ? 8u : 4u));
        runtime.Interpolate(0);
        for (const auto &binding : frame.bindings) {
            if (!binding.sources[0].key.Line()) continue;
            for (unsigned v = 0; v < 4; ++v) {
                const auto &expected = previous.at(binding.sources[v].key), &actual = frame.work[binding.start + v];
                assert(actual.X == expected.X && actual.Y == expected.Y && actual.Perspective == expected.Perspective);
            }
        }
        runtime.Interpolate(0.5);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Intermediate && !frame.ChangedVertices());
        f.Pose(0);
        f.Matrix(Fixture::channel + 0x10, view);
        for (unsigned i = 0; i < 2; ++i) f.Matrix(Fixture::root + i * 0x5C + 0x20, screen);
        f.Write(0x2500, std::array<int16_t, 4>{3000, -200, 0, 0});
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0, affine, multipass);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        const auto &jump = runtime.Output();
        assert(jump.deferredFaces == (multipass ? 2u : 1u) && jump.deferrals[1] == jump.deferredFaces);
        for (const auto &binding : jump.bindings)
            if (binding.address == 0x2604)
                assert(!std::memcmp(jump.work.data() + binding.start, jump.baseline.data() + binding.start,
                    6 * sizeof(jump.work[0])));
    }
    for (const auto flag : {0x200u, 0x400u, 0x800u, 0x1000u, 0x2000u}) {
        Fixture excluded;
        excluded.Line();
        excluded.Write<uint32_t>(0x2424, 22 | flag);
        excluded.Write<uint32_t>(0x2438, 0);
        assert(excluded.SnapshotAt(0, 1).faces.size() == 3);
    }
    Fixture f;
    f.Line();
    f.Write<uint32_t>(0x2424, 0x116);
    const auto hidden = f.SnapshotAt(0, 1);
    assert(hidden.faces.size() == 3 && hidden.roots.contains(0x2400));
    f.Write<uint32_t>(0x2424, 22);
    auto visible = f.SnapshotAt(0, 2);
    assert(hidden.Previous(visible, visible.faces.at(0x2604).sources[0]));
    f.Write<uint32_t>(0x2440, 0);
    const auto emptyBank = f.SnapshotAt(0, 3);
    assert(emptyBank.faces.size() == 3 && emptyBank.Previous(visible, visible.faces.at(0x2604).sources[0]));
    f.Write<uint32_t>(0x2440, 0x2600);
    f.Write<uint32_t>(0x2420, Fixture::root);
    const auto reparented = f.SnapshotAt(0, 4);
    assert(!visible.Previous(reparented, reparented.faces.at(0x2604).sources[0]));
    f.Write<uint32_t>(0x2420, 0);
    f.Write<int16_t>(0x2432, 4);
    Throws([&] { f.SnapshotAt(0, 5); });
    f.Write<int16_t>(0x2432, 2);
    f.Write<uint32_t>(0x2604, 0x2C808080);
    Throws([&] { f.SnapshotAt(0, 5); });
    f.Write<uint32_t>(0x2604, 0x3E808080);
    f.Write<uint32_t>(0x2438, 0x2FF8);
    Throws([&] { f.SnapshotAt(0, 5); });
}

void PrimitiveCulling()
{
    using MGS1FrameVisibility::Culling;
    for (const bool reverse : {false, true}) {
        Fixture f;
        f.Primitive();
        f.auxiliary[0] = 160 | (112u << 16);
        const auto angle = 80 * MGS1FreecamCamera::Pi / 180;
        Transform world;
        world.r = {std::cos(angle), 0, std::sin(angle), 0, 1, 0,
            -std::sin(angle), 0, std::cos(angle)};
        world.t = {0, 0, 1000};
        f.Matrix(0x2400, world);
        const auto camera = [&](unsigned bank, int x) {
            f.Pose(0, bank);
            Transform view;
            view.t = {-double(x), 0, 0};
            f.Matrix(Fixture::channel + 0x10, view);
            Transform object;
            object.t = {0, 0, 1000};
            for (unsigned i = 0; i < 2; ++i)
                f.Matrix(Fixture::root + i * 0x5C + 0x20, view * object);
        };
        const auto omitted = [](unsigned bank) {
            const auto packet = 0x2604 + bank * 0x100;
            return std::set<uint32_t>{packet, packet + 40, packet + 80, packet + 120};
        };
        camera(0, reverse ? 500 : 0);
        const auto first = f.SnapshotAt(0, 1);
        assert(first.faces.at(0x2604).culling == Culling::FirstTriangle);
        assert(first.faces.at(0x1004).culling == Culling::AnyTriangle);
        assert(first.faces.at(0x1204).culling == Culling::None);
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0, false, false, false, {}, false, reverse ? omitted(0) : std::set<uint32_t>{});
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        camera(1, reverse ? 0 : 500);
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1, false, false, false, {}, false, reverse ? std::set<uint32_t>{} : omitted(1));
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        for (const double phase : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            runtime.Interpolate(phase);
            f.ch.Length = static_cast<unsigned>(runtime.Output().canonical.size());
            runtime.Commit(f.scene);
            f.ch.Length = 0;
            const auto &frame = runtime.Output();
            const bool front = reverse ? phase > 0.65 : phase < 0.35;
            assert(frame.restoredFaces == (!reverse && front ? 4u : 0u));
            assert(frame.culledFaces == (reverse && !front ? 4u : 0u));
            assert(runtime.Enabled());
        }
    }
    Fixture rectangle;
    rectangle.Primitive(0x1412);
    rectangle.Write<uint32_t>(0x243C, 0x2800);
    rectangle.Write(0x2800, std::array<int16_t, 4>{10, 10, 20, 20});
    assert(rectangle.SnapshotAt(0, 1).faces.at(0x2604).culling == Culling::None);
    std::array<M2_VertexGPU_MGS1, 4> folded {};
    folded[1].X = folded[3].X = 16;
    folded[2].Y = -16;
    folded[3].Y = 16;
    MGS1FrameVisibility::State state;
    state.clip = {0, 0, 320, 224};
    assert(MGS1FrameVisibility::Visible(folded, state, Culling::None));
    assert(MGS1FrameVisibility::Visible(folded, state, Culling::AnyTriangle));
    assert(!MGS1FrameVisibility::Visible(folded, state, Culling::FirstTriangle));
    folded[2].Y = 0;
    assert(!MGS1FrameVisibility::Visible(folded, state, Culling::FirstTriangle));
    folded[2].Y = 16;
    assert(MGS1FrameVisibility::Visible(folded, state, Culling::FirstTriangle));
}

void WorldMeshes()
{
    for (const bool affine : {false, true}) for (const bool multipass : {false, true}) {
        Fixture f;
        f.Primitive(20);
        const auto first = f.SnapshotAt(0, 1);
        const auto &face = first.faces.at(0x2604);
        assert(face.words == 12 && face.sources[0].key.Primitive()
            && !face.sources[0].key.Line() && !face.sources[0].key.Billboard());
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0, affine, multipass);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Pose(0, 1);
        Transform world;
        world.t = {40, 0, 1000};
        f.Matrix(0x2400, world);
        f.Write(0x2500, std::array<int16_t, 4>{-180, -200, 0, 0});
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1, affine, multipass);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        auto &frame = runtime.Output();
        assert(frame.interpolatedFaces == (multipass ? 14u : 7u) && !frame.deferredFaces);
        unsigned checked = 0;
        for (const auto &binding : frame.bindings) {
            if (binding.address != 0x2704) continue;
            ++checked;
            assert(std::abs(frame.work[binding.start].X + 653) <= 1);
            for (unsigned v = 0; v < 6; ++v) {
                auto expected = frame.baseline[binding.start + v];
                const auto &actual = frame.work[binding.start + v];
                expected.X = actual.X;
                expected.Y = actual.Y;
                expected.Perspective = actual.Perspective;
                assert(!std::memcmp(&actual, &expected, sizeof(actual)));
                assert(affine == (actual.Perspective == 0));
            }
        }
        assert(checked == (multipass ? 2u : 1u));
        runtime.Interpolate(1);
        assert(!frame.ChangedVertices());
    }

    Fixture trail;
    trail.ram.resize(0x4000);
    trail.Primitive(20);
    trail.Write<int16_t>(0x242A, 8);
    trail.Write<uint32_t>(0x2438, 0x2800);
    trail.Write<uint32_t>(0x2440, 0x3000);
    trail.Write<uint32_t>(0x2444, 0x3200);
    constexpr uint32_t actor = 0x2800 - 0x48;
    trail.Write<uint32_t>(actor + 0x14, 0x2C00);
    trail.Write(0x2C00, std::array<char, 9>{"katana.c"});
    trail.Write<uint32_t>(actor + 0x24, 0x2400);
    trail.Write<uint32_t>(0x2900, 0);
    for (unsigned f = 0; f < 8; ++f) {
        for (unsigned v = 0; v < 4; ++v)
            trail.Write(0x2800 + (f * 4 + v) * 8, std::array<int16_t, 4>{
                static_cast<int16_t>(f * 30 + (v & 1) * 10), static_cast<int16_t>((v / 2) * 20), 0, 0});
        for (const auto bank : {0x3000u, 0x3200u})
            trail.Write(bank + f * 52 + 4, std::array<uint32_t, 12>{0x3E808080});
    }
    const auto before = trail.SnapshotAt(0, 1);
    const auto stable = trail.SnapshotAt(0, 2);
    assert(before.faces.at(0x3004).identity == stable.faces.at(0x3004).identity);
    trail.Write<uint32_t>(0x2900, 1);
    trail.Write(0x2800 + 4 * 8, std::array<int16_t, 4>{100, 0, 0, 0});
    const auto next = trail.SnapshotAt(1, 3);
    assert(next.faces.at(0x3204).identity == before.faces.at(0x3004).identity);
    assert(next.faces.at(0x3204 + 52).epoch != before.faces.at(0x3004 + 52).epoch);
    assert(!before.Previous(next, next.faces.at(0x3204 + 52).sources[0]));
    assert(before.Previous(next, next.faces.at(0x3204).sources[0]));
    trail.Write<uint32_t>(0x2900, 3);
    const auto skipped = trail.SnapshotAt(0, 4);
    assert(skipped.faces.at(0x3004 + 2 * 52).epoch != next.faces.at(0x3204 + 2 * 52).epoch);
    assert(skipped.faces.at(0x3004 + 3 * 52).epoch != next.faces.at(0x3204 + 3 * 52).epoch);
    assert(skipped.faces.at(0x3004).epoch == next.faces.at(0x3204).epoch);
    trail.Write<uint32_t>(0x2900, 8);
    Throws([&] { trail.SnapshotAt(0, 5); });
}

void WorldTilesAndLines()
{
    for (const bool tile : {false, true}) {
        Fixture f;
        if (tile) {
            f.Primitive(0x409);
            f.Write(0x2430, std::array<int16_t, 4>{16, 1, 8, 0});
            f.Write<uint32_t>(0x243C, 0x2800);
            f.Write(0x2800, std::array<int16_t, 4>{3, 5, 6, 10});
            for (unsigned i = 0; i < 4; ++i)
                for (const auto bank : {0x2600u, 0x2700u})
                    f.Write(bank + i * 16 + 4, std::array<uint32_t, 3>{0x62808080, 0, 6 | (10u << 16)});
        } else {
            f.Line(0);
            f.Write(0x2500 + 7 * 8, std::array<int16_t, 4>{-120, 160, 0, 0});
        }
        const auto first = f.SnapshotAt(0, 1);
        const auto &face = first.faces.at(0x2604);
        assert(face.words == 3 && first.faces.size() == 7);
        assert(face.sources[0].key.Line() != tile);
        if (tile) {
            Near(face.sources[0].offset, {-3, -5, 0});
            Near(face.sources[3].offset, {3, 5, 0});
        }
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Pose(0, 1);
        Transform world;
        world.t = {100, 0, 2000};
        f.Matrix(0x2400, world);
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        const auto &frame = runtime.Output();
        assert(frame.interpolatedFaces == 7 && !frame.deferredFaces);
        unsigned checked = 0;
        for (const auto &binding : frame.bindings) {
            if (!binding.sources[0].key.Primitive()) continue;
            ++checked;
            for (unsigned v = 0; v < 6; ++v) {
                const auto &value = frame.work[binding.start + v], &native = frame.baseline[binding.start + v];
                assert(!value.Perspective && value.ColorAndControl == native.ColorAndControl
                    && value.TextureRange == native.TextureRange);
            }
            if (tile)
                assert(frame.work[binding.start + 1].X - frame.work[binding.start].X == 6 * 16
                    && frame.work[binding.start + 2].Y - frame.work[binding.start].Y == 10 * 16);
        }
        assert(checked == 4);
        runtime.Interpolate(1);
        assert(!runtime.Output().ChangedVertices());
    }
}

void CustomWorldPrimitives()
{
    for (const bool radius : {false, true}) {
        Fixture f;
        if (radius) {
            f.ram.resize(0x10400);
            f.Primitive(0x2012);
            f.Write<uint32_t>(0x2450, 0x10200);
            f.Write<int16_t>(0x2448, 4);
            f.Write<uint32_t>(0x10000, 0x24042012);
            f.Write(0x10064, std::array<uint32_t, 4>{0x3C030001, 0x24630200, 0xAC430050, 0xA4400048});
            f.Write(0x10200, std::array<uint32_t, 16>{
                0x00A04021, 0x24C6FFFF, 0x8C8B0038, 0x3C0D0000, 0x85AD0150, 0x04C00055,
                0x3C0C1F80, 0x24A50022, 0x3C091F80, 0x35290002, 0x8D230002, 0,
                0x10600046, 0, 0x85620006, 0});
            assert(FindRadiusCallback(f.ram, Fixture::channel) == 0x10200u);
            for (unsigned i = 0; i < 4; ++i)
                f.Write(0x2500 + i * 8, std::array<int16_t, 4>{-100, -100, 0,
                    static_cast<int16_t>(20 + i * 10)});
        } else {
            f.Line(0);
            f.Write<uint32_t>(0x2424, 23);
            f.Write(0x2430, std::array<int16_t, 4>{20, 2, 12, 4});
            for (unsigned i = 0; i < 4; ++i)
                for (const auto bank : {0x2600u, 0x2700u})
                    f.Write(bank + i * 20 + 4, std::array<uint32_t, 4>{0xE1000020, 0x428080FF, 0, 0});
        }
        const auto first = f.SnapshotAt(0, 1);
        const auto &face = first.faces.at(radius ? 0x2604 : 0x2608);
        assert(first.faces.size() == 7 && face.words == (radius ? 9u : 3u));
        if (radius) {
            assert(face.sources[0].projection == Projection::Radius);
            const auto a = first.Project(face.sources[0], first.Position(face.sources[0]));
            const auto b = first.Project(face.sources[3], first.Position(face.sources[3]));
            Near(b - a, {2 * 20 * 320 * 16.0 / 1000, 2 * 20 * 320 * 16.0 / 1000, 0});
        }
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Pose(0, 1);
        Transform world;
        world.t = {100, 0, 2000};
        f.Matrix(0x2400, world);
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        const auto &frame = runtime.Output();
        assert(frame.interpolatedFaces == (radius ? 7u : 6u) && !frame.deferredFaces);
        assert(frame.bindings.size() == (radius ? 7u : 6u));
        for (const auto &binding : frame.bindings) {
            if (!binding.sources[0].key.Primitive()) continue;
            assert(frame.work[binding.start].X != frame.baseline[binding.start].X);
            if (radius) {
                const auto pad = binding.sources[3].offset.x;
                const auto width = [&](double z) { return pad * 2 * 320 * 16 / z; };
                const auto nativeWidth = [&](double z) { return std::trunc(pad * 320 / z) * 2 * 16; };
                const auto expected = width(1500) + (nativeWidth(1000) - width(1000)
                    + nativeWidth(2000) - width(2000)) / 2;
                assert(std::abs(frame.work[binding.start + 1].X - frame.work[binding.start].X - expected) < 2);
            }
            for (unsigned v = 0; v < 6; ++v) {
                auto expected = frame.baseline[binding.start + v];
                const auto &actual = frame.work[binding.start + v];
                expected.X = actual.X;
                expected.Y = actual.Y;
                assert(!std::memcmp(&actual, &expected, sizeof(actual)));
            }
        }
        runtime.Interpolate(1);
        assert(!frame.ChangedVertices());
        if (radius) {
            f.Write<int16_t>(0x2448, 3);
            Throws([&] { f.SnapshotAt(0, 3); });
            f.Write<int16_t>(0x2448, 4);
            f.Write<uint32_t>(0x10200, 0);
            assert(f.SnapshotAt(0, 4).faces.size() == 3);
        } else {
            f.Write<uint32_t>(0x2604, 0xE2000000);
            assert(f.SnapshotAt(0, 3).faces.size() == 3);
            f.Write<int16_t>(0x2430, 24);
            assert(f.SnapshotAt(0, 4).faces.size() == 3);
        }
    }
}

void CameraDrivenEffects()
{
    for (const bool stun : {false, true}) for (unsigned slot = 0; slot < 8; ++slot) {
        Fixture f;
        f.Primitive(0x612);
        f.Write<int16_t>(0x242A, 1);
        constexpr uint32_t actor = 0x2800;
        f.Write<uint32_t>(actor + 0x14, 0x2C00);
        if (stun) f.Write(0x2C00, std::array<char, 10>{"stngrnd.c"});
        else f.Write(0x2C00, std::array<char, 11>{"inverlt2.c"});
        f.Write<uint32_t>(actor + (stun ? 0x60 : 0x24) + slot * 4, 0x2400);
        f.Write<uint32_t>(0x2438, actor + (stun ? 0xA0 : 0x84) + slot * 8);
        f.Write<uint32_t>(0x243C, actor + (stun ? 0x20 : 0x44) + slot * 8);
        f.Write(actor + (stun ? 0x20 : 0x44) + slot * 8, std::array<int16_t, 4>{20, 15, 40, 30});
        f.Write(actor + 0xE0, std::array<int16_t, 4>{-150, 90, 1200, 0});
        if (stun) f.Write<int32_t>(actor + 0x80 + slot * 4, static_cast<int>(slot) - 2);
        else {
            f.Write<int32_t>(actor + 0xD0, 39);
            f.Write<int32_t>(actor + 0xD4, 40);
            f.Write<int32_t>(actor + 0xD8, 12);
        }
        const auto before = f.SnapshotAt(0, 1);
        const auto &face = before.faces.at(0x2604);
        assert(before.faces.size() == 4 && !before.roots.at(0x2400).calibrated);
        assert(face.sources[0].projection == (stun ? Projection::Stun : Projection::InverseLight));
        Near(face.sources[0].local, {-150, 90, 1200});
        TestRuntime runtime(true);
        runtime.Begin(7, false);
        runtime.Pose(f.ram, Fixture::channel, 0, 0.75, false);
        f.Emit(runtime, 0);
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        const auto firstBinding = std::find_if(runtime.Output().bindings.begin(), runtime.Output().bindings.end(),
            [](const Binding &binding) { return binding.sources[0].key.Primitive(); });
        assert(firstBinding != runtime.Output().bindings.end());
        const auto nativeA = firstBinding->native[0];
        f.Flush(runtime);
        f.vh.Length = 12;
        assert(runtime.Prepare(*f.gpu) == Mode::Original);
        f.Pose(0, 1);
        Transform view;
        view.t = {100, 0, 0};
        f.Matrix(Fixture::channel + 0x10, view);
        Transform screen;
        screen.t = {100, 0, 1000};
        for (unsigned i = 0; i < 2; ++i) f.Matrix(Fixture::root + i * 0x5C + 0x20, screen);
        runtime.Pose(f.ram, Fixture::channel, 1, 0.75, false);
        f.Emit(runtime, 1);
        const auto saved = f.ram;
        assert(runtime.Prepare(*f.gpu) == Mode::NewFrame);
        auto &frame = runtime.Output();
        assert(frame.interpolatedFaces == 4 && !frame.deferredFaces);
        unsigned checked = 0;
        const auto after = f.SnapshotAt(1, 2);
        InterpolatedPose sample(before, after, 0.5);
        for (const auto &binding : frame.bindings) {
            if (!binding.sources[0].key.Primitive()) continue;
            ++checked;
            const auto &previous = before.faces.at(0x2604).sources[0];
            const auto &current = after.faces.at(0x2704).sources[0];
            Near(sample.Position(previous, current), {-100, 90, 1200});
            const auto expected = after.Project(current, {-100, 90, 1200});
            const auto projectedA = before.Project(previous, before.Position(previous));
            const auto projectedB = after.Project(current, after.Position(current));
            const auto expectedX = expected.x + (nativeA.X - projectedA.x + binding.native[0].X - projectedB.x) / 2;
            const auto expectedY = expected.y + (nativeA.Y - projectedA.y + binding.native[0].Y - projectedB.y) / 2;
            assert(std::abs(frame.work[binding.start].X - expectedX) <= 0.5000001);
            assert(std::abs(frame.work[binding.start].Y - expectedY) <= 0.5000001);
            assert(frame.work[binding.start].X != frame.baseline[binding.start].X);
            for (unsigned v = 0; v < 6; ++v) {
                auto native = frame.baseline[binding.start + v];
                const auto &actual = frame.work[binding.start + v];
                native.X = actual.X;
                native.Y = actual.Y;
                assert(!std::memcmp(&actual, &native, sizeof(actual)));
            }
        }
        assert(checked == 1 && f.ram == saved);
        runtime.Interpolate(1);
        assert(!frame.ChangedVertices());
        f.Write<uint32_t>(actor + (stun ? 0x60 : 0x24) + slot * 4, 0);
        assert(f.SnapshotAt(1, 3).faces.size() == 3);
    }
}

void PanoramaProjection()
{
    assert(PanoramaYaw(0, 4096) == 0 && PanoramaYaw(4096, 0) == 1024);
    assert(PanoramaYaw(0, -4096) == 2048 && PanoramaYaw(-4096, 0) == 3072);
    assert(PanoramaYaw(4096, 4096) == 512 && PanoramaYaw(-4096, -4096) == 2560);
    for (unsigned root : {1u, 2u, 16u, 128u, 1024u, 4096u})
        assert(PanoramaSqrt(root * root) == static_cast<int>(root));
    Fixture fixture;
    auto a = fixture.SnapshotAt(0, 1), b = a;
    Snapshot::Panorama panorama;
    panorama.epoch = 100;
    panorama.owner = 0x2400;
    panorama.actor = 0x2800;
    panorama.image = 0x2900;
    panorama.width = 512;
    panorama.height = 256;
    panorama.tileWidth = panorama.tileHeight = 32;
    panorama.columns = 16;
    panorama.rows = 8;
    panorama.packet[0] = 0x2C808080;
    panorama.tiles.resize(128);
    for (unsigned i = 0; i < 128; ++i) {
        panorama.tiles[i] = static_cast<unsigned char>(i);
        panorama.materials[i] = {i, i + 1, i + 2, i + 3};
    }
    a.panoramas.emplace(panorama.owner, panorama);
    b.panoramas = a.panoramas;
    a.roots.emplace(panorama.owner, Root{});
    b.roots.emplace(panorama.owner, Root{});
    const auto face = panorama.Cell(3 * 16);
    const auto &vertex = face.sources[0];
    assert(a.Previous(b, vertex) && a.Resident(face.identity));
    assert(a.Resident(face.identity)->packet[2] == 48);
    const auto initial = a.Project(vertex, a.Position(vertex));
    Near(initial, {16, -512, 0});
    auto scroll = vertex;
    scroll.parameters.z = 3;
    Near(a.Project(scroll, a.Position(scroll)), initial - Vector{48, 0, 0});
    auto bottom = panorama.Cell(12 * 16);
    assert(bottom.packet[2] == 112 && bottom.sources[0].local.y == 384);
    auto above = panorama.Cell(0).sources[0];
    above.parameters.y = -200;
    assert(a.Project(above, a.Position(above)).y > -112 * 16);
    above.projection = Projection::PanoramaClamped;
    assert(a.Project(above, a.Position(above)).y == -112 * 16);
    b.panoramas.at(panorama.owner).direction.y = 200;
    assert(!a.Previous(b, vertex));
    b.panoramas = a.panoramas;
    b.panoramas.at(panorama.owner).epoch++;
    assert(!a.Previous(b, vertex) && !b.Resident(face.identity));
    for (double yaw : {-0.03, 0.03}) {
        b = a;
        b.camera.r = {std::cos(yaw), 0, std::sin(yaw), 0, 1, 0, -std::sin(yaw), 0, std::cos(yaw)};
        InterpolatedPose sample(a, b, 0.5);
        const auto expected = -yaw / 2 * 512 / (2 * MGS1FreecamCamera::Pi) - 1;
        const auto actual = b.Project(vertex, sample.Position(vertex, vertex));
        assert(std::abs(actual.x + expected * 16) < 0.001);
    }
}

#ifdef FRAME_CAPTURE_FIXTURE
std::vector<unsigned char> ReadBytes(const std::filesystem::path &path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("capture fixture file unavailable: " + path.string());
    return {std::istreambuf_iterator<char>(file), {}};
}

void DivisionWriters(const std::filesystem::path &directory)
{
    unsigned count = 0;
    for (const auto &file : std::filesystem::directory_iterator(directory)) {
        if (file.path().extension() != ".bin") continue;
        const auto bytes = ReadBytes(file.path());
        const auto writer = FindDivisionWriter(bytes);
        const auto pipeline = MGS1FreecamCamera::FindPipeline(bytes);
        assert(pipeline && FindRadiusCallback(bytes, pipeline->channel) && FindActorLists(bytes));
        assert(writer && writer->Contains(writer->begin | 0x80000000));
        assert(!writer->Contains(writer->end));
        ++count;
    }
    assert(count == 11);
    std::cout << "All eleven regional subdivision writer boundaries verified.\n";
}

void RecordedPanoramaSources(const std::filesystem::path &manifest)
{
    std::ifstream input(manifest);
    const auto document = Json::parse(input);
    const std::filesystem::path directory(document.at("source_directory").get<std::string>());
    Lifetimes lives;
    unsigned poses = 0, faces = 0;
    for (const auto &event : document.at("events")) {
        if (event.at("kind") != "pose") continue;
        const auto ram = ReadBytes(directory / event.at("file").get<std::string>());
        const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
        assert(pipeline);
        const auto bank = event.at("registers").at(pipeline->counter == 16 ? 20 : 19).get<unsigned>();
        const auto snapshot = Snapshot::Read(ram, pipeline->channel, bank,
            event.at("scale_y").get<double>() / event.at("scale_x").get<double>(), ++poses, lives);
        assert(snapshot.panoramas.size() == 1);
        for (const auto &[address, face] : snapshot.faces) {
            (void)address;
            if (!face.sources[0].key.Panorama()) continue;
            ++faces;
            for (unsigned v = 0; v < 4; ++v) {
                const auto point = snapshot.Project(face.sources[v], snapshot.Position(face.sources[v]));
                const auto xy = face.packet[1 + 2 * v];
                assert(std::abs(point.x - static_cast<int16_t>(xy) * 16) < 0.001);
                assert(std::abs(point.y - static_cast<int16_t>(xy >> 16) * 16) < 0.001);
            }
        }
    }
    assert(poses == 6 && faces == 528);
    std::cout << "Native panorama source replay: " << poses << " poses, " << faces
        << " exact native tile projections and verified image-cell identities.\n";
}

unsigned SharedPointGaps(const Frame &frame)
{
    using Point = std::tuple<uint64_t, int64_t, int64_t, int64_t>;
    std::map<Point, std::vector<std::array<int, 4>>> points;
    const auto draws = MGS1FrameVisibility::Parse(frame.commands, frame.auxiliary, frame.vertexHeader.Length);
    const auto append = [&](const std::array<Vertex, 4> &sources, const Snapshot &owner,
        std::span<const M2_VertexGPU_MGS1> native, unsigned start) {
        for (unsigned i = 0; i < 4; ++i) {
            const auto current = frame.current->Previous(owner, sources[i]);
            assert(current);
            const auto &vertex = *current;
            const auto point = frame.current->roots.at(vertex.key.root).screen.Point(vertex.local);
            const Point key {vertex.key.epoch, std::llround(point.x * 100),
                std::llround(point.y * 100), std::llround(point.z * 100)};
            const auto &output = frame.work.at(start + i);
            points[key].push_back({native[i].X, native[i].Y, output.X, output.Y});
        }
    };
    for (const auto &binding : frame.bindings) {
        if (frame.restoredBindings.contains(binding.start)) continue;
        if (frame.committed && std::none_of(draws.begin(), draws.end(), [&](const MGS1FrameVisibility::Draw &draw) {
            return binding.start >= draw.first && binding.start + 6 <= draw.first + draw.count;
        })) continue;
        append(binding.sources, *frame.current, binding.native, binding.start);
    }
    for (const auto &[first, restored] : frame.restoredBindings)
        append(restored.GetFace().sources, *restored.owner, restored.native, first);
    unsigned gaps = 0;
    for (const auto &[key, group] : points) {
        (void)key;
        int before = 0, after = 0;
        for (unsigned axis = 0; axis < 2; ++axis) {
            int minimum = INT_MAX, maximum = INT_MIN, minOutput = INT_MAX, maxOutput = INT_MIN;
            for (const auto &point : group) {
                minimum = std::min(minimum, point[axis]);
                maximum = std::max(maximum, point[axis]);
                minOutput = std::min(minOutput, point[axis + 2]);
                maxOutput = std::max(maxOutput, point[axis + 2]);
            }
            before = std::max(before, maximum - minimum);
            after = std::max(after, maxOutput - minOutput);
        }
        gaps += before <= 2 && after > 2;
    }
    return gaps;
}

void RecordedProjectionStartup(const std::filesystem::path &directory)
{
    std::ifstream input(directory / "capture.json");
    const auto document = Json::parse(input);
    assert(!document.at("partial").get<bool>() && document.at("poses") == 8);
    const bool distanceGap = document.at("interpolation_error") == "invalid world projection distance";
    assert(distanceGap || document.at("interpolation_error") == "world projection correction unavailable");
    Runtime runtime(true);
    Lifetimes lifetimes;
    unsigned checked = 0;
    for (const auto &event : document.at("events")) {
        if (event.at("kind") != "pose") continue;
        const auto ram = ReadBytes(directory / event.at("file").get<std::string>());
        const auto saved = ram;
        const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
        assert(pipeline && pipeline->channel == document.at("channel"));
        const auto bank = event.at("registers").at(pipeline->counter == 16 ? 20 : 19).get<unsigned>();
        const double scale = event.at("scale_y").get<double>() / event.at("scale_x").get<double>();
        const auto snapshot = Snapshot::Read(ram, pipeline->channel, bank, scale, checked + 1, lifetimes);
        assert(!snapshot.faces.empty() && bool(snapshot.correction) == bool(checked));
        assert(snapshot.screen == (distanceGap && !checked ? 0 : 320));
        runtime.Tick(event.at("vblank").get<uint64_t>());
        runtime.Begin(event.at("render_units").get<unsigned>(), false);
        std::map<uint32_t, Division> divisions;
        for (const auto &division : event.at("divisions"))
            divisions.emplace(division.at("address").get<uint32_t>(),
                Division{division.at("address").get<uint32_t>(), division.at("parent").get<uint32_t>(),
                    division.at("local").get<std::array<std::array<int32_t, 3>, 4>>()});
        runtime.Pose(ram, pipeline->channel, bank, scale, false, runtime.EmulatedTick(), divisions);
        assert(runtime.Enabled() && runtime.PoseGeneration() == (checked ? checked + 1 : 0));
        if (!checked)
            assert(std::string_view(runtime.Reason()) == (distanceGap ? "no-projection-distance" : "no-projection-basis"));
        assert(ram == saved);
        ++checked;
    }
    assert(checked == 8);
    std::cout << "Recorded projection startup (" << (distanceGap ? "zero distance" : "missing basis")
        << "): native fallback at the failed pose; "
        << checked - 1 << " subsequent calibrated poses accepted.\n";
#ifdef _WIN64
    Runtime replay(true);
    GuestClock::Timeline timeline;
    Fixture f;
    f.vertices.resize(20000);
    std::vector<unsigned> commands(20000), auxiliary(20000);
    std::map<unsigned, Json> submissions;
    for (const auto &event : document.at("events"))
        if (event.at("kind") == "submission")
            submissions.emplace(event.at("scene").get<unsigned>(), event);
    std::optional<unsigned> loaded;
    const auto load = [&](unsigned scene) {
        if (loaded == scene) return;
        const auto prefix = directory / submissions.at(scene).at("file").get<std::string>();
        const auto raw = ReadBytes(prefix.string() + "-scene.bin");
        assert(raw.size() == sizeof(f.scene));
        std::memcpy(&f.scene, raw.data(), raw.size());
        const auto vertices = ReadBytes(prefix.string() + "-vertices.bin");
        assert(vertices.size() % sizeof(f.vertices[0]) == 0 && vertices.size() <= f.vertices.size() * sizeof(f.vertices[0]));
        std::memcpy(f.vertices.data(), vertices.data(), vertices.size());
        f.vh = {f.vertices.data(), f.vertices.size(), static_cast<unsigned>(vertices.size() / sizeof(f.vertices[0]))};
        const auto nativeCommands = ReadBytes(prefix.string() + "-pre-hal-commands.bin");
        const auto nativeAuxiliary = ReadBytes(prefix.string() + "-pre-hal-auxiliary.bin");
        assert(nativeCommands.size() % 4 == 0 && nativeCommands.size() <= commands.size() * 4);
        assert(nativeAuxiliary.size() % 4 == 0 && nativeAuxiliary.size() <= auxiliary.size() * 4);
        std::memcpy(commands.data(), nativeCommands.data(), nativeCommands.size());
        std::memcpy(auxiliary.data(), nativeAuxiliary.data(), nativeAuxiliary.size());
        f.ch = {commands.data(), commands.size(), static_cast<unsigned>(nativeCommands.size() / 4)};
        f.ah = {auxiliary.data(), auxiliary.size(), static_cast<unsigned>(nativeAuxiliary.size() / 4)};
        f.scene.VertexBuffer = &f.vh;
        f.scene.CommandBuffer = &f.ch;
        f.scene.AuxiliaryBuffer = &f.ah;
        f.scene.BatchStartVertex = f.vh.Length;
        loaded = scene;
    };
    unsigned originals = 0, newFrames = 0, intermediate = 0, polygons = 0, paired = 0;
    for (const auto &event : document.at("events")) {
        const auto &kind = event.at("kind");
        if (kind == "pose") {
            const auto ram = ReadBytes(directory / event.at("file").get<std::string>());
            const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
            const auto clock = GuestClock::Find(ram);
            assert(pipeline && clock);
            const auto state = clock->Read(ram, event.at("registers").at(28).get<uint32_t>());
            replay.Tick(event.at("vblank").get<uint64_t>());
            const auto stamp = timeline.Sample(state, replay.EmulatedTick());
            const auto bank = event.at("registers").at(pipeline->counter == 16 ? 20 : 19).get<unsigned>();
            assert(state.bank == bank);
            replay.Begin(7, false);
            if (stamp.reset) replay.Clear("guest-clock-reset");
            std::map<uint32_t, Division> divisions;
            for (const auto &division : event.at("divisions"))
                divisions.emplace(division.at("address").get<uint32_t>(),
                    Division{division.at("address").get<uint32_t>(), division.at("parent").get<uint32_t>(),
                        division.at("local").get<std::array<std::array<int32_t, 3>, 4>>()});
            replay.Pose(ram, pipeline->channel, bank,
                event.at("scale_y").get<double>() / event.at("scale_x").get<double>(), false, stamp.tick, divisions);
        } else if (kind == "polygon") {
            load(event.at("scene").get<unsigned>());
            const auto first = event.at("first_vertex").get<unsigned>();
            const auto length = f.vh.Length;
            f.vh.Length = first + static_cast<unsigned>(event.at("positions").size());
            assert(f.vh.Length <= length);
            MGS1RenderCaptureSource::Match source {
                static_cast<MGS1RenderCaptureSource::Status>(event.at("source_status").get<int>()),
                event.at("source_address").get<uint32_t>()};
            const auto words = event.at("source_fifo").size();
            assert(words <= source.words.size());
            for (size_t i = 0; i < words; ++i) source.words[i] = event.at("source_fifo").at(i).get<unsigned>();
            replay.Polygon(source, static_cast<unsigned>(words), f.vh, first);
            f.vh.Length = length;
            ++polygons;
        } else if (kind == "submission") {
            load(event.at("scene").get<unsigned>());
            replay.Tick(event.at("vblank").get<uint64_t>());
            const auto baseline = f.vertices;
            const auto mode = replay.Prepare(*f.gpu);
            originals += mode == Mode::Original;
            newFrames += mode == Mode::NewFrame;
            intermediate += mode == Mode::Intermediate;
            if (mode == Mode::NewFrame) replay.Commit(f.scene);
            if (mode != Mode::Original && replay.Output().paired) {
                assert(replay.Output().previous->generation > 1 && replay.Output().target->generation > 1);
                ++paired;
            }
            assert(replay.Enabled());
            assert(!std::memcmp(f.vertices.data(), baseline.data(), baseline.size() * sizeof(baseline[0])));
        }
    }
    std::cout << "Recorded projection native replay: " << polygons << " polygons, " << originals << " original, "
        << newFrames << " new, " << intermediate << " intermediate, " << paired << " paired submissions.\n";
    assert(polygons == document.at("polygons") && newFrames > 1 && intermediate > 0 && paired > 0);
#endif
}

#ifdef _WIN64
void Recorded(const std::filesystem::path &directory)
{
    std::ifstream manifest(directory / "capture.json");
    Json document;
    manifest >> document;
    TestRuntime runtime(true);
    const bool liveFPS = document.at("interpolation_enabled").get<bool>();
    const auto divisions = [](const Json &pose) {
        std::map<uint32_t, Division> result;
        if (pose.contains("divisions"))
            for (const auto &record : pose.at("divisions")) {
                const auto address = record.at("address").get<uint32_t>();
                result.emplace(address, Division {address, record.at("parent").get<uint32_t>(),
                    record.at("local").get<std::array<std::array<int32_t, 3>, 4>>()});
            }
        return result;
    };
    Fixture f;
    const auto channel = document.at("channel").get<uint32_t>();
    unsigned bound = 0, indirect = 0, midpoints = 0, changed = 0, deferred = 0, rewritten = 0, gaps = 0;
    unsigned worldQuads = 0, quadChanged = 0;
    double maximumError = 0, maximumQuadError = 0;
    std::map<unsigned, std::vector<Json>> polygons;
    std::map<unsigned, Json> poses;
    for (const auto &event : document.at("events")) {
        if (event.at("kind") == "polygon") polygons[event.at("scene").get<unsigned>()].push_back(event);
        if (event.at("kind") == "pose") poses.emplace(event.at("pose").get<unsigned>(), event);
    }
    for (unsigned scene = 2; scene < 16; ++scene) {
        const auto prefix = directory / ("scene-" + std::string(scene < 10 ? "0" : "") + std::to_string(scene));
        const auto raw = ReadBytes(prefix.string() + "-scene.bin");
        assert(raw.size() == sizeof(f.scene));
        std::memcpy(&f.scene, raw.data(), raw.size());
        const auto bytes = ReadBytes(prefix.string() + "-vertices.bin");
        assert(bytes.size() % sizeof(M2_VertexGPU_MGS1) == 0);
        f.vertices.resize(20000);
        std::memcpy(f.vertices.data(), bytes.data(), bytes.size());
        f.vh = {f.vertices.data(), f.vertices.size(), static_cast<unsigned>(bytes.size() / sizeof(M2_VertexGPU_MGS1))};
        if (liveFPS && (scene & 1)) f.vh.Length = 12;
        f.scene.VertexBuffer = &f.vh;
        f.scene.CommandBuffer = &f.ch;
        f.scene.AuxiliaryBuffer = &f.ah;
        if (!(scene & 1)) {
            if (liveFPS)
                for (const auto &polygon : polygons.at(scene)) {
                    const unsigned first = polygon.at("first_vertex").get<unsigned>();
                    for (unsigned i = 0; i < polygon.at("positions").size(); ++i) {
                        auto &value = f.vertices.at(first + i);
                        value.X = polygon.at("positions").at(i).at(0).get<short>();
                        value.Y = polygon.at("positions").at(i).at(1).get<short>();
                        value.Perspective = polygon.at("positions").at(i).at(2).get<short>();
                    }
                }
            const auto &event = poses.at(scene / 2 - 1);
            const auto ram = ReadBytes(directory / event.at("file").get<std::string>());
            const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
            assert(pipeline);
            const auto boundary = PoseBoundary::Find(ram, *pipeline);
            assert(boundary && boundary->Owns(ram, event.at("registers").at(29).get<uint32_t>()));
            const unsigned bank = event.at("registers").at(20).get<unsigned>();
            const double scale = event.at("scale_y").get<double>() / event.at("scale_x").get<double>();
            Lifetimes lives;
            auto snapshot = Snapshot::Read(ram, channel, bank, scale, scene / 2, lives);
            snapshot.Divisions(ram, divisions(event));
            assert(FindDivisionWriter(ram));
            runtime.Begin(7, false);
            if (scene == 2) runtime.Pose(ram, channel, bank, scale, false, divisions(event));
            const auto length = f.vh.Length;
            for (const auto &polygon : polygons.at(scene)) {
                const auto address = polygon.at("source_address").get<uint32_t>();
                const auto face = snapshot.faces.find(address);
                if (face == snapshot.faces.end()) continue;
                MGS1RenderCaptureSource::Match source {
                    static_cast<MGS1RenderCaptureSource::Status>(polygon.at("source_status").get<int>()), address};
                const unsigned words = static_cast<unsigned>(polygon.at("source_fifo").size());
                assert(words == face->second.words);
                for (unsigned i = 0; i < words; ++i) source.words[i] = polygon.at("source_fifo").at(i).get<unsigned>();
                const unsigned first = polygon.at("first_vertex").get<unsigned>();
                f.vh.Length = first + static_cast<unsigned>(polygon.at("positions").size());
                runtime.Polygon(source, words, f.vh, first);
                for (unsigned i = 0; i < 4; ++i) {
                    const auto &v = face->second.sources[i];
                    const auto point = snapshot.Project(v, snapshot.Position(v));
                    const auto &native = f.vertices.at(first + i);
                    auto &error = words == 9 ? maximumQuadError : maximumError;
                    error = std::max({error, std::abs(point.x - native.X), std::abs(point.y - native.Y)});
                }
                f.vh.Length = length;
                f.scene.BatchStartVertex = 12;
                worldQuads += words == 9;
                bound += words == 12;
                rewritten += words == 12 && source.status == MGS1RenderCaptureSource::Status::Rewritten;
                indirect += std::ranges::any_of(face->second.indices, [](unsigned n) { return (n & 128) != 0; });
            }
            const auto &next = poses.at(scene / 2);
            const auto nextRam = ReadBytes(directory / next.at("file").get<std::string>());
            if (scene == 2) {
                runtime.time = 2;
                runtime.Tick(runtime.time);
            }
            runtime.Pose(nextRam, channel, next.at("registers").at(20).get<unsigned>(), scale, false, divisions(next));
        }
        const auto baseline = f.vertices;
        const auto mode = runtime.Prepare(*f.gpu);
        if (mode != ((scene & 1) ? scene == 3 ? Mode::Original : Mode::Intermediate : Mode::NewFrame))
            std::cerr << "Replay scene " << scene << ": mode " << static_cast<int>(mode)
                << ", reason " << runtime.Reason() << ", tick " << runtime.EmulatedTick() << '\n';
        assert(mode == ((scene & 1) ? scene == 3 ? Mode::Original : Mode::Intermediate : Mode::NewFrame));
        if (mode == Mode::NewFrame) {
            assert(runtime.Output().current->bank == poses.at(scene / 2 - 1).at("registers").at(20).get<unsigned>());
            f.Flush(runtime);
            if (runtime.Output().paired) {
                deferred += runtime.Output().deferredFaces;
                assert(runtime.Output().interpolatedFaces * 10 >= runtime.Output().bindings.size() * 9);
                gaps += SharedPointGaps(runtime.Output());
            }
        }
        if (mode != Mode::Original && runtime.Output().paired) {
            const auto &frame = runtime.Output();
            if (frame.phase == 1 && frame.target == frame.current)
                assert(frame.interpolatedFaces == 0 && frame.deferredFaces == 0 && frame.ChangedVertices() == 0);
            else
                assert(frame.interpolatedFaces * 10 >= frame.bindings.size() * 9);
            for (unsigned i = 0; i < frame.vertexHeader.Length; ++i) {
                const auto restored = frame.restoredBindings.upper_bound(i);
                const auto previous = restored == frame.restoredBindings.begin() ? restored : std::prev(restored);
                const auto *native = previous != frame.restoredBindings.end() && i >= previous->first && i - previous->first < 6
                    ? &previous->second.native[i - previous->first]
                    : i < frame.baseline.size() ? &frame.baseline[i] : nullptr;
                assert(native);
                auto value = frame.work[i];
                value.X = native->X;
                value.Y = native->Y;
                value.Perspective = native->Perspective;
                assert(!std::memcmp(&value, native, sizeof(value)));
                if (!native->Perspective) assert(!frame.work[i].Perspective);
            }
            changed += frame.ChangedVertices();
            for (const auto &binding : frame.bindings)
                if (binding.sources[0].key.index & 0x4000000000000000ULL)
                    for (unsigned i = 0; i < 6; ++i) {
                        const auto &before = frame.baseline.at(binding.start + i), &after = frame.work.at(binding.start + i);
                        quadChanged += before.X != after.X || before.Y != after.Y;
                    }
            if (mode == Mode::Intermediate) {
                gaps += SharedPointGaps(frame);
                ++midpoints;
            }
        }
        assert(!std::memcmp(f.vertices.data(), baseline.data(), baseline.size() * sizeof(baseline[0])));
    }
    std::cout << "Recorded Integral: " << bound << " faces, " << indirect << " indirect; projection error "
        << maximumError << " native units; " << midpoints << " intermediate submissions, " << changed << " changed vertices; "
        << deferred << " incompatible faces retained; " << gaps << " shared-point gaps; "
        << worldQuads << " world FT4s, " << quadChanged << " moved FT4 vertices, primitive projection error "
        << maximumQuadError << " native units." << std::endl;
    if (!liveFPS && !document.contains("native_division_calls"))
        assert(bound == 3861 && rewritten == 7 && indirect == 966 && maximumError < 1.601);
    assert(midpoints == 6 && changed > 0 && deferred == 0 && gaps == 0);
    assert(maximumQuadError <= 32);
}
#endif
#endif

#if defined(_WIN64) && defined(FRAME_CAPTURE_FIXTURE)
struct CoveragePass
{
    std::array<M2_VertexGPU_MGS1, 6> vertices;
    MGS1FrameVisibility::State state;
    std::array<Vertex, 4> sources {};
};

std::vector<bool> Coverage(const std::vector<CoveragePass> &passes)
{
    std::vector<bool> pixels(320 * 224);
    for (const auto &pass : passes) {
        const auto ox = int16_t(pass.state.origin), oy = int16_t(pass.state.origin >> 16);
        for (unsigned first : {0u, 3u}) {
            std::array<int, 3> x, y;
            for (unsigned i = 0; i < 3; ++i) {
                x[i] = pass.vertices[first + i].X + ox * 16;
                y[i] = pass.vertices[first + i].Y + oy * 16;
            }
            const auto edge = [&](unsigned a, unsigned b, int px, int py) {
                return int64_t(x[b] - x[a]) * (py - y[a]) - int64_t(y[b] - y[a]) * (px - x[a]);
            };
            if (!edge(0, 1, x[2], y[2])) continue;
            const auto left = std::clamp(*std::min_element(x.begin(), x.end()) / 16, 0, 319);
            const auto right = std::clamp(*std::max_element(x.begin(), x.end()) / 16, 0, 319);
            const auto top = std::clamp(*std::min_element(y.begin(), y.end()) / 16, 0, 223);
            const auto bottom = std::clamp(*std::max_element(y.begin(), y.end()) / 16, 0, 223);
            for (int py = top; py <= bottom; ++py) {
                for (int px = left; px <= right; ++px) {
                    if (px < int64_t(pass.state.clip[0]) || py < int64_t(pass.state.clip[1])
                        || px >= int64_t(pass.state.clip[0]) + pass.state.clip[2]
                        || py >= int64_t(pass.state.clip[1]) + pass.state.clip[3]) continue;
                    const auto a = edge(0, 1, px * 16 + 8, py * 16 + 8);
                    const auto b = edge(1, 2, px * 16 + 8, py * 16 + 8);
                    const auto c = edge(2, 0, px * 16 + 8, py * 16 + 8);
                    if ((a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0))
                        pixels[py * 320 + px] = true;
                }
            }
        }
    }
    return pixels;
}

std::optional<CoveragePass> ReferenceCoverage(const Frame &frame, const CoveragePass &native,
    const std::map<NativeKey, M2_VertexGPU_MGS1> &target, const InterpolatedPose *pose)
{
    if (frame.phase == 0) return native;
    const auto &a = *frame.previous, &b = *frame.target;
    auto output = native;
    for (unsigned v = 0; v < 4; ++v) {
        const auto &source = native.sources[v];
        const auto current = b.Previous(a, source);
        if (!current) return {};
        const auto endpoint = target.find({source.key, native.vertices[v].Perspective == 0});
        if (frame.phase == 1 && endpoint != target.end()) {
            output.vertices[v].X = endpoint->second.X;
            output.vertices[v].Y = endpoint->second.Y;
            output.vertices[v].Perspective = endpoint->second.Perspective;
            continue;
        }
        const auto pa = a.Position(source), pb = b.Position(*current);
        const auto point = pose->Position(source, *current);
        auto vertex = *current;
        vertex.offset = Lerp(source.offset, current->offset, frame.phase);
        if (!a.CanProject(source, pa) || !b.CanProject(vertex, point)) return {};
        const auto &raw = native.vertices[v];
        const auto ra = Vector{double(raw.X), double(raw.Y), double(raw.Perspective)} - a.Project(source, pa);
        const auto rb = endpoint != target.end() && b.CanProject(*current, pb)
            ? Vector{double(endpoint->second.X), double(endpoint->second.Y), double(endpoint->second.Perspective)}
                - b.Project(*current, pb) : ra;
        const auto result = b.Project(vertex, point) + Lerp(ra, rb, frame.phase);
        if (!std::isfinite(result.x) || !std::isfinite(result.y)
            || result.x < -32768 || result.x > 32767 || result.y < -32768 || result.y > 32767) return {};
        auto &out = output.vertices[v];
        out.X = static_cast<short>(std::lround(result.x));
        out.Y = static_cast<short>(std::lround(result.y));
        if (out.Perspective) out.Perspective = static_cast<short>(std::lround(std::clamp(result.z, 0.0, 32767.0)));
    }
    output.vertices[4] = output.vertices[2];
    output.vertices[5] = output.vertices[1];
    return output;
}

void LoadRecordedScene(Fixture &f, const std::filesystem::path &directory, const Json &submission,
    const std::vector<Json> &polygons, std::vector<unsigned> &commands, std::vector<unsigned> &auxiliary)
{
    const auto prefix = directory / submission.at("file").get<std::string>();
    const auto bytes = ReadBytes(prefix.string() + "-vertices.bin");
    const auto raw = ReadBytes(prefix.string() + "-scene.bin");
    assert(raw.size() == sizeof(f.scene) && bytes.size() % sizeof(M2_VertexGPU_MGS1) == 0);
    std::memcpy(&f.scene, raw.data(), raw.size());
    f.vertices.resize(20000);
    assert(bytes.size() <= f.vertices.size() * sizeof(f.vertices[0]));
    std::memcpy(f.vertices.data(), bytes.data(), bytes.size());
    // Serialized scene buffers can be borrowed presentation buffers; polygon events own native coordinates.
    for (const auto &polygon : polygons) {
        const auto first = polygon.at("first_vertex").get<unsigned>();
        for (unsigned i = 0; i < polygon.at("positions").size(); ++i) {
            auto &vertex = f.vertices.at(first + i);
            vertex.X = polygon.at("positions").at(i).at(0).get<short>();
            vertex.Y = polygon.at("positions").at(i).at(1).get<short>();
            vertex.Perspective = polygon.at("positions").at(i).at(2).get<short>();
        }
    }
    const auto readWords = [&](const char *name, std::vector<unsigned> &out) {
        const auto data = ReadBytes(prefix.string() + name);
        assert(data.size() % sizeof(unsigned) == 0);
        out.resize(data.size() / sizeof(unsigned));
        std::memcpy(out.data(), data.data(), data.size());
    };
    readWords("-pre-hal-commands.bin", commands);
    readWords("-pre-hal-auxiliary.bin", auxiliary);
    f.vh = {f.vertices.data(), f.vertices.size(), polygons.empty() ? 12u
        : static_cast<unsigned>(bytes.size() / sizeof(M2_VertexGPU_MGS1))};
    f.ch = {commands.data(), commands.size(), static_cast<unsigned>(commands.size())};
    f.ah = {auxiliary.data(), auxiliary.size(), static_cast<unsigned>(auxiliary.size())};
    f.scene.CommandBuffer = &f.ch;
    f.scene.AuxiliaryBuffer = &f.ah;
    f.scene.VertexBuffer = &f.vh;
    f.scene.BatchStartVertex = f.vh.Length;
}

bool PanoramaCoverage(const Frame &frame, bool allowNative)
{
    const auto nativeDraws = MGS1FrameVisibility::Parse(frame.canonical, frame.auxiliary,
        static_cast<unsigned>(frame.baseline.size()));
    const auto presented = MGS1FrameVisibility::Parse(frame.commands, frame.auxiliary, frame.vertexHeader.Length);
    std::vector<CoveragePass> native, actual;
    unsigned tiles = 0, moved = 0, projected = 0;
    for (const auto &binding : frame.bindings) {
        if (!binding.sources[0].key.Panorama()) continue;
        ++tiles;
        projected += binding.projected;
        for (const auto &draw : nativeDraws) {
            if (binding.start < draw.first || binding.start + 6 > draw.first + draw.count) continue;
            CoveragePass pass {{}, draw.state};
            std::copy_n(frame.baseline.begin() + binding.start, 6, pass.vertices.begin());
            native.push_back(pass);
        }
        for (unsigned v = 0; v < 6; ++v) {
            auto expected = frame.baseline[binding.start + v];
            const auto &value = frame.work[binding.start + v];
            moved += value.X != expected.X || value.Y != expected.Y;
            if (frame.phase == 1 && frame.current == frame.target) assert(!std::memcmp(&expected, &value, sizeof(value)));
            expected.X = value.X;
            expected.Y = value.Y;
            assert(!std::memcmp(&expected, &value, sizeof(value)));
        }
        if (frame.restoredBindings.contains(binding.start)) continue;
        for (const auto &draw : presented) {
            if (binding.start < draw.first || binding.start + 6 > draw.first + draw.count) continue;
            CoveragePass pass {{}, draw.state};
            std::copy_n(frame.work.begin() + binding.start, 6, pass.vertices.begin());
            actual.push_back(pass);
        }
    }
    for (const auto &[first, restored] : frame.restoredBindings) {
        if (!restored.GetFace().sources[0].key.Panorama()) continue;
        for (const auto &draw : presented) {
            if (first < draw.first || first + 6 > draw.first + draw.count) continue;
            CoveragePass pass {{}, draw.state};
            std::copy_n(frame.work.begin() + first, 6, pass.vertices.begin());
            actual.push_back(pass);
        }
    }
    assert(tiles == 88);
    if (frame.paired && frame.phase != 1) {
        if (!projected) {
            assert(allowNative);
            assert(!moved);
        } else assert(moved && projected == tiles);
    }
    const auto expected = Coverage(native), drawn = Coverage(actual);
    unsigned missing = 0, covered = 0;
    for (unsigned i = 0; i < expected.size(); ++i) {
        missing += expected[i] && !drawn[i];
        covered += expected[i];
    }
    std::cout << "Panorama coverage: " << tiles << " native tiles, " << covered << " native pixels, "
        << frame.restoredFaces << " restored passes, " << missing << " missing pixels.\n";
    assert(covered == 320 * 224 && missing == 0);
    return frame.paired && frame.phase != 1 && !projected;
}

enum class PanoramaStress { None, Capacity, MissingMaterial };

void RecordedVisibility(const std::filesystem::path &manifest, bool endpoints = false,
    bool panorama = false, PanoramaStress stress = PanoramaStress::None)
{
    const bool bounded = stress == PanoramaStress::Capacity;
    std::cout << std::unitbuf;
    std::cout << "Retained visibility replay: " << (endpoints ? "source-endpoint checks" : "reduced-latency timeline") << '\n';
    std::ifstream input(manifest);
    Json document;
    input >> document;
    assert(document.at("partial").get<bool>() && document.at("scenes").get<unsigned>() == 14);
    const std::filesystem::path directory(document.at("source_directory").get<std::string>());
    std::map<unsigned, Json> submissions;
    std::map<unsigned, std::vector<Json>> polygons;
    std::map<uint64_t, uint64_t> sourceTicks;
    for (const auto &event : document.at("events")) {
        const auto kind = event.at("kind").get<std::string>();
        if (kind == "submission") {
            submissions.emplace(event.at("scene").get<unsigned>(), event);
            sourceTicks.emplace(event.at("source_generation").get<uint64_t>(), event.at("source_vblank").get<uint64_t>());
        }
        if (kind == "polygon" && event.at("scene").get<unsigned>() < document.at("scenes").get<unsigned>())
            polygons[event.at("scene").get<unsigned>()].push_back(event);
    }
    Fixture f;
    Runtime runtime(true);
    std::vector<unsigned> commands, auxiliary;
    std::set<unsigned> loaded;
    std::map<uint64_t, std::set<FaceIdentity>> emitted;
    std::map<uint64_t, std::set<FaceIdentity>> visible;
    std::map<uint64_t, std::map<FaceIdentity, std::vector<CoveragePass>>> nativePasses;
    bool owned = false;
    unsigned checked = 0, pairedChecks = 0, nativePanoramaFrames = 0;
    const auto load = [&](unsigned scene) {
        if (!loaded.insert(scene).second) return;
        LoadRecordedScene(f, directory, submissions.at(scene), polygons[scene], commands, auxiliary);
    };
    for (const auto &event : document.at("events")) {
        const auto kind = event.at("kind").get<std::string>();
        if (kind == "pose") {
            const auto generation = event.at("generation").get<uint64_t>();
            if (!sourceTicks.contains(generation)) continue; // The final emission is explicitly truncated.
            auto ram = ReadBytes(directory / event.at("file").get<std::string>());
            const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
            assert(pipeline && FindGroupMask(ram));
            if (stress == PanoramaStress::MissingMaterial && event.at("pose") == 1) {
                Lifetimes lives;
                const auto snapshot = Snapshot::Read(ram, pipeline->channel,
                    event.at("registers").at(pipeline->counter == 16 ? 20 : 19).get<unsigned>(),
                    event.at("scale_y").get<double>() / event.at("scale_x").get<double>(), 1, lives);
                assert(snapshot.panoramas.size() == 1);
                const auto &sky = snapshot.panoramas.begin()->second;
                const unsigned corner = 24 * sky.columns + 26;
                assert(!snapshot.residentFaces.contains(sky.Cell(corner).identity));
                std::set<std::array<uint32_t, 4>> emittedMaterials;
                for (const auto &[identity, address] : snapshot.residentFaces) {
                    (void)address;
                    if (identity.root != sky.owner) continue;
                    const auto cell = sky.Cell(identity.index);
                    emittedMaterials.insert({cell.packet[2], cell.packet[4], cell.packet[6], cell.packet[8]});
                }
                const auto replacement = std::find_if(sky.tiles.begin(), sky.tiles.end(),
                    [&](unsigned char tile) { return !emittedMaterials.contains(sky.materials[tile]); });
                assert(replacement != sky.tiles.end());
                ram.at(Memory(ram).Pointer(sky.image + 16) + corner) = *replacement;
            }
            std::map<uint32_t, Division> divisions;
            for (const auto &division : event.at("divisions")) {
                const auto address = division.at("address").get<uint32_t>();
                divisions.emplace(address, Division{address, division.at("parent").get<uint32_t>(),
                    division.at("local").get<std::array<std::array<int32_t, 3>, 4>>()});
            }
            runtime.Tick(event.at("vblank").get<uint64_t>());
            runtime.Begin(7, false);
            runtime.Pose(ram, document.at("channel").get<uint32_t>(),
                event.at("registers").at(pipeline->counter == 16 ? 20 : 19).get<unsigned>(),
                event.at("scale_y").get<double>() / event.at("scale_x").get<double>(), false,
                sourceTicks.at(generation), divisions);
            owned = true;
        } else if (owned && kind == "polygon") {
            const auto scene = event.at("scene").get<unsigned>();
            if (!submissions.contains(scene)) continue;
            load(scene);
            const auto length = f.vh.Length;
            const auto first = event.at("first_vertex").get<unsigned>();
            f.vh.Length = first + static_cast<unsigned>(event.at("positions").size());
            MGS1RenderCaptureSource::Match source {
                static_cast<MGS1RenderCaptureSource::Status>(event.at("source_status").get<unsigned>()),
                event.at("source_address").get<unsigned>()};
            const auto words = event.at("source_fifo").get<std::vector<unsigned>>();
            std::copy(words.begin(), words.end(), source.words.begin());
            runtime.Polygon(source, static_cast<unsigned>(words.size()), f.vh, first);
            f.vh.Length = length;
        } else if (owned && kind == "submission") {
            const auto scene = event.at("scene").get<unsigned>();
            load(scene);
            runtime.Tick(event.at("vblank").get<uint64_t>());
            if (bounded) f.vh.Capacity = f.vh.Length;
            const auto mode = runtime.Prepare(*f.gpu);
            if (mode == Mode::Original) continue;
            if (mode == Mode::NewFrame) runtime.Commit(f.scene);
            auto &frame = runtime.Output();
            if (endpoints && frame.paired && mode == Mode::NewFrame) {
                runtime.Interpolate(0);
                frame.presentationTick = frame.fromTick;
                runtime.Commit(f.scene);
            }
            if (panorama) nativePanoramaFrames += PanoramaCoverage(frame, stress != PanoramaStress::None);
            MGS1FrameTiming::Row timing;
            timing.tick = runtime.EmulatedTick();
            timing.mode = mode;
            timing.SetFrame(frame);
            const auto measured = timing.Event();
            assert(measured.at("presented_pose_age_vblanks").get<uint64_t>()
                == measured.at("buffer_delay_vblanks").get<uint64_t>()
                + measured.at("source_to_completion_vblanks").get<uint64_t>()
                + measured.at("completion_to_submission_vblanks").get<uint64_t>());
            auto &faces = emitted[frame.current->generation];
            const auto draws = MGS1FrameVisibility::Parse(frame.canonical, frame.auxiliary,
                static_cast<unsigned>(frame.baseline.size()));
            for (const auto &binding : frame.bindings) {
                const auto &face = frame.current->faces.at(binding.address);
                if (face.words != 12) continue;
                faces.insert(face.identity);
                const auto draw = std::find_if(draws.begin(), draws.end(), [&](const MGS1FrameVisibility::Draw &entry) {
                    return binding.start >= entry.first && binding.start + 6 <= entry.first + entry.count;
                });
                assert(draw != draws.end());
                if (!nativePasses[frame.current->generation].contains(face.identity)
                    || mode == Mode::NewFrame) {
                    CoveragePass pass {{}, draw->state};
                    pass.sources = binding.sources;
                    std::copy_n(frame.baseline.begin() + binding.start, 6, pass.vertices.begin());
                    nativePasses[frame.current->generation][face.identity].push_back(pass);
                }
                if (MGS1FrameVisibility::Visible(std::span<const M2_VertexGPU_MGS1, 4>(
                    frame.baseline.data() + binding.start, 4), draw->state, face.culling))
                    visible[frame.current->generation].insert(face.identity);
            }
            std::set<FaceIdentity> missing;
            if (frame.paired)
                std::set_difference(emitted[frame.previous->generation].begin(), emitted[frame.previous->generation].end(),
                    faces.begin(), faces.end(), std::inserter(missing, missing.end()));
            std::cout << "Visibility scene " << scene << ": phase " << frame.phase << ", missing "
                << missing.size() << ", restored " << frame.restoredIdentities.size()
                << ", passes " << frame.restoredFaces << ", culled " << frame.culledFaces
                << ", rejected " << frame.rejectedCandidates << '\n';
            if (frame.phase == 0 && !bounded) {
                std::set<FaceIdentity> required;
                std::set_intersection(missing.begin(), missing.end(), visible[frame.previous->generation].begin(),
                    visible[frame.previous->generation].end(), std::inserter(required, required.end()));
                for (const auto &identity : required) assert(frame.restoredIdentities.contains(identity));
                if (!panorama && (scene == 12 || scene == 13)) assert(missing.size() == 64 && required.size() == 63);
                ++checked;
            }
            if (frame.paired && !bounded) {
                ++pairedChecks;
                const auto presented = MGS1FrameVisibility::Parse(frame.commands, frame.auxiliary, frame.vertexHeader.Length);
                std::map<FaceIdentity, std::vector<CoveragePass>> actual;
                for (const auto &binding : frame.bindings) {
                    const auto &face = frame.current->faces.at(binding.address);
                    if (face.words != 12 || frame.restoredBindings.contains(binding.start)) continue;
                    for (const auto &draw : presented) {
                        if (binding.start < draw.first || binding.start + 6 > draw.first + draw.count) continue;
                        CoveragePass pass {{}, draw.state};
                        std::copy_n(frame.work.begin() + binding.start, 6, pass.vertices.begin());
                        actual[face.identity].push_back(pass);
                    }
                }
                const auto &expected = nativePasses.at(frame.previous->generation);
                for (const auto &[first, restored] : frame.restoredBindings) {
                    unsigned references = 0;
                    for (const auto &draw : presented) {
                        if (first < draw.first || first + 6 > draw.first + draw.count) continue;
                        CoveragePass pass {{}, draw.state};
                        std::copy_n(frame.work.begin() + first, 6, pass.vertices.begin());
                        actual[restored.GetFace().identity].push_back(pass);
                        ++references;
                    }
                    assert(references == 1);
                }
                std::map<NativeKey, M2_VertexGPU_MGS1> target;
                for (const auto &[identity, passes] : nativePasses.at(frame.target->generation)) {
                    (void)identity;
                    for (const auto &pass : passes) for (unsigned v = 0; v < 4; ++v)
                        target.try_emplace({pass.sources[v].key, pass.vertices[v].Perspective == 0}, pass.vertices[v]);
                }
                std::optional<InterpolatedPose> pose;
                if (frame.phase != 0) pose.emplace(*frame.previous, *frame.target, frame.phase);
                unsigned floorFaces = 0, lostFaces = 0, lostPixels = 0;
                for (const auto &[identity, passes] : expected) {
                    const auto resident = frame.current->residentFaces.find(identity);
                    if (resident == frame.current->residentFaces.end()) continue;
                    const auto &face = frame.previous->faces.at(frame.previous->residentFaces.at(identity));
                    const auto &root = frame.previous->roots.at(identity.root);
                    if ((root.world.t - frame.current->roots.at(identity.root).world.t).Length() != 0) continue;
                    const auto u = face.sources[1].local - face.sources[0].local;
                    const auto v = face.sources[2].local - face.sources[0].local;
                    const Vector normal {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
                    if (std::abs(normal.y) < std::abs(normal.x) + std::abs(normal.z) || normal.Length() == 0) continue;
                    ++floorFaces;
                    std::vector<CoveragePass> reference;
                    for (const auto &pass : passes) {
                        auto projected = ReferenceCoverage(frame, pass, target, pose ? &*pose : nullptr);
                        if (projected && MGS1FrameVisibility::Visible(
                            std::span<const M2_VertexGPU_MGS1, 4>(projected->vertices.data(), 4),
                            projected->state, face.culling)) reference.push_back(*projected);
                    }
                    const auto wanted = Coverage(reference), drawn = Coverage(actual[identity]);
                    unsigned lost = 0;
                    for (int py = 1; py < 223; ++py) for (int px = 1; px < 319; ++px) {
                        if (!wanted[py * 320 + px]) continue;
                        bool covered = false;
                        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx)
                            covered = covered || drawn[(py + dy) * 320 + px + dx];
                        lost += !covered;
                    }
                    if (lost) {
                        ++lostFaces;
                        lostPixels += lost;
                        if (lost > 100)
                            std::cout << "Floor coverage loss: root " << std::hex << identity.root << ", model "
                                << identity.model << std::dec << ", face " << identity.index << ", pixels " << lost
                                << ", old passes " << passes.size() << ", current passes "
                                << nativePasses.at(frame.current->generation)[identity].size()
                                << ", presented passes " << actual[identity].size() << '\n';
                        const auto area = [](const std::vector<CoveragePass> &entries) {
                            std::set<std::array<Key, 4>> seen;
                            double total = 0;
                            for (const auto &pass : entries) {
                                std::array<Key, 4> keys;
                                for (unsigned v = 0; v < 4; ++v) keys[v] = pass.sources[v].key;
                                if (!seen.insert(keys).second) continue;
                                for (const auto triangle : {std::array<unsigned, 3>{0, 1, 2}, {3, 2, 1}})
                                    total += std::abs((pass.sources[triangle[1]].local - pass.sources[triangle[0]].local)
                                        .Cross(pass.sources[triangle[2]].local - pass.sources[triangle[0]].local).y) / 2;
                            }
                            return total;
                        };
                        std::cout << "  Local XZ area old " << area(passes) << ", current "
                            << area(nativePasses.at(frame.current->generation)[identity]) << '\n';
                    }
                }
                std::cout << "Floor buffered coverage: " << floorFaces << " faces, " << lostFaces
                    << " losing " << lostPixels << " logical pixels beyond a one-pixel raster tolerance.\n";
                assert(lostPixels == 0);
                assert(SharedPointGaps(frame) == 0);
            }
            assert(frame.replay.BatchStartVertex == frame.vertexHeader.Length);
            if (scene == 13 && !endpoints) {
                const auto start = std::chrono::steady_clock::now();
                for (unsigned repeat = 0; repeat < 20; ++repeat) runtime.SampleTimeline();
                const auto elapsed = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - start).count() / 20;
                std::cout << "Captured timeline CPU resampling: " << elapsed
                    << " ms/sample (not an end-to-end live frame measurement).\n";
            }
            assert(runtime.Enabled());
        }
    }
    if (endpoints) assert(checked == 4);
    if (!bounded) assert(pairedChecks == 10);
    if (stress != PanoramaStress::None) assert(nativePanoramaFrames);
}

void RecordedLines(const std::filesystem::path &directory)
{
    std::ifstream input(directory / "capture.json");
    const auto document = Json::parse(input);
    assert(document.at("interpolation_enabled").get<bool>() && document.at("interpolation_error") == "");
    assert(!document.at("partial").get<bool>()
        || document.at("capture_error") == "polygon capture reached its bounded event budget");
    std::map<unsigned, Json> submissions;
    std::map<unsigned, std::vector<Json>> polygons;
    std::map<uint64_t, uint64_t> sourceTicks;
    for (const auto &event : document.at("events")) {
        const auto kind = event.at("kind").get<std::string>();
        if (kind == "submission") {
            submissions.emplace(event.at("scene").get<unsigned>(), event);
            sourceTicks.emplace(event.at("source_generation").get<uint64_t>(), event.at("source_vblank").get<uint64_t>());
        }
        if (kind == "polygon") polygons[event.at("scene").get<unsigned>()].push_back(event);
    }
    Fixture f;
    Runtime runtime(true);
    std::vector<unsigned> commands, auxiliary;
    std::set<unsigned> loaded;
    std::map<uint64_t, std::map<Key, M2_VertexGPU_MGS1>> native;
    bool owned = false;
    unsigned midpoints = 0, moved = 0, endpoints = 0, anchors = 0, warmups = 0, uncaptured = 0;
    double before = 0, after = 0;
    const auto load = [&](unsigned scene) {
        if (loaded.insert(scene).second)
            LoadRecordedScene(f, directory, submissions.at(scene), polygons[scene], commands, auxiliary);
    };
    for (const auto &event : document.at("events")) {
        const auto kind = event.at("kind").get<std::string>();
        if (kind == "pose") {
            const auto generation = event.at("generation").get<uint64_t>();
            if (!sourceTicks.contains(generation)) continue;
            const auto ram = ReadBytes(directory / event.at("file").get<std::string>());
            const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
            assert(pipeline && FindGroupMask(ram));
            std::map<uint32_t, Division> divisions;
            for (const auto &division : event.at("divisions")) {
                const auto address = division.at("address").get<uint32_t>();
                divisions.emplace(address, Division{address, division.at("parent").get<uint32_t>(),
                    division.at("local").get<std::array<std::array<int32_t, 3>, 4>>()});
            }
            runtime.Tick(event.at("vblank").get<uint64_t>());
            runtime.Begin(7, false);
            runtime.Pose(ram, pipeline->channel,
                event.at("registers").at(pipeline->counter == 16 ? 20 : 19).get<unsigned>(),
                event.at("scale_y").get<double>() / event.at("scale_x").get<double>(), false,
                sourceTicks.at(generation), divisions);
            owned = true;
        } else if (owned && kind == "polygon") {
            const auto scene = event.at("scene").get<unsigned>();
            if (!submissions.contains(scene)) continue;
            load(scene);
            const auto length = f.vh.Length, first = event.at("first_vertex").get<unsigned>();
            f.vh.Length = first + static_cast<unsigned>(event.at("positions").size());
            assert(f.vh.Length <= length);
            MGS1RenderCaptureSource::Match source {
                static_cast<MGS1RenderCaptureSource::Status>(event.at("source_status").get<unsigned>()),
                event.at("source_address").get<unsigned>()};
            const auto words = event.at("source_fifo").get<std::vector<unsigned>>();
            assert(words.size() <= source.words.size());
            std::copy(words.begin(), words.end(), source.words.begin());
            runtime.Polygon(source, static_cast<unsigned>(words.size()), f.vh, first);
            f.vh.Length = length;
        } else if (owned && kind == "submission") {
            const auto scene = event.at("scene").get<unsigned>();
            load(scene);
            runtime.Tick(event.at("vblank").get<uint64_t>());
            const auto mode = runtime.Prepare(*f.gpu);
            assert(runtime.Enabled());
            if (mode == Mode::Original) {
                if (std::string_view(runtime.Reason()) == "warming-up") {
                    assert(native.size() == 1);
                    ++warmups;
                } else {
                    assert(native.empty());
                    ++uncaptured;
                }
                continue;
            }
            if (mode == Mode::NewFrame) runtime.Commit(f.scene);
            const auto &frame = runtime.Output();
            if (mode == Mode::NewFrame)
                for (const auto &binding : frame.bindings)
                    for (unsigned v = 0; v < 4; ++v)
                        native[frame.current->generation].emplace(binding.sources[v].key, binding.native[v]);
            const bool midpoint = frame.paired && frame.phase == 0.5;
            unsigned lines = 0, comparisons = 0;
            struct Anchor { Vector world, displacement; };
            std::vector<Anchor> candidates;
            const auto draws = MGS1FrameVisibility::Parse(frame.commands, frame.auxiliary, frame.vertexHeader.Length);
            const auto nativeDraws = MGS1FrameVisibility::Parse(frame.canonical, frame.auxiliary,
                static_cast<unsigned>(frame.baseline.size()));
            const auto retained = [&](unsigned first) {
                return std::ranges::any_of(draws, [&](const MGS1FrameVisibility::Draw &draw) {
                    return first >= draw.first && first + 6 <= draw.first + draw.count;
                });
            };
            if (midpoint)
                for (const auto &binding : frame.bindings) {
                    if (binding.sources[0].key.Primitive() || !binding.projected || !retained(binding.start)
                        || frame.restoredBindings.contains(binding.start)) continue;
                    for (unsigned v = 0; v < 4; ++v) {
                        const auto &source = binding.sources[v];
                        const auto old = frame.previous->Previous(*frame.current, source);
                        if (!old) continue;
                        const auto world = frame.current->roots.at(source.key.root).world.Point(source.local);
                        if ((frame.previous->roots.at(old->key.root).world.Point(old->local) - world).Length() != 0) continue;
                        const auto &a = binding.native[v], &b = frame.work[binding.start + v];
                        candidates.push_back({world, {double(b.X - a.X), double(b.Y - a.Y), 0}});
                    }
                }
            for (const auto &binding : frame.bindings) {
                if (!binding.sources[0].key.Line()) continue;
                ++lines;
                const bool kept = retained(binding.start);
                if (!kept) {
                    const auto draw = std::find_if(nativeDraws.begin(), nativeDraws.end(),
                        [&](const MGS1FrameVisibility::Draw &entry) {
                            return binding.start >= entry.first && binding.start + 6 <= entry.first + entry.count;
                        });
                    assert(draw != nativeDraws.end());
                    assert(!MGS1FrameVisibility::Visible(
                        std::span<const M2_VertexGPU_MGS1, 4>(frame.work.data() + binding.start, 4), draw->state,
                        MGS1FrameVisibility::Culling::None));
                }
                for (unsigned v = 0; v < 6; ++v) {
                    auto expected = frame.baseline[binding.start + v];
                    const auto &actual = frame.work[binding.start + v];
                    if (frame.phase == 1) assert(!std::memcmp(&actual, &expected, sizeof(actual)));
                    expected.X = actual.X;
                    expected.Y = actual.Y;
                    expected.Perspective = actual.Perspective;
                    assert(!std::memcmp(&actual, &expected, sizeof(actual)) && !actual.Perspective);
                }
                if (!midpoint) { ++endpoints; continue; }
                assert(binding.projected);
                moved += frame.work[binding.start].X != binding.native[0].X
                    || frame.work[binding.start].Y != binding.native[0].Y;
                const auto &old = native.at(frame.previous->generation);
                for (unsigned v = 0; v < 2; ++v) {
                    const auto &key = binding.sources[v].key, &other = binding.sources[v + 2].key;
                    const auto &a = old.at(key), &b = old.at(other);
                    const auto &c = binding.native[v], &d = binding.native[v + 2];
                    const auto &out = frame.work[binding.start + v], &expanded = frame.work[binding.start + v + 2];
                    assert(std::abs((expanded.X - out.X) - (b.X - a.X + d.X - c.X) * 0.5) <= 1);
                    assert(std::abs((expanded.Y - out.Y) - (b.Y - a.Y + d.Y - c.Y) * 0.5) <= 1);
                    if (!kept) continue;
                    const auto &source = binding.sources[v];
                    const auto world = frame.current->roots.at(source.key.root).world.Point(source.local);
                    double nearest = 256;
                    const Anchor *anchor = nullptr;
                    for (const auto &candidate : candidates) {
                        const auto distance = (world - candidate.world).Length();
                        if (distance < nearest) { nearest = distance; anchor = &candidate; }
                    }
                    if (!anchor) continue;
                    const Vector shift {double(out.X - c.X), double(out.Y - c.Y), 0};
                    const auto error = shift - anchor->displacement;
                    before = std::max({before, std::abs(anchor->displacement.x) / 16, std::abs(anchor->displacement.y) / 16});
                    after = std::max({after, std::abs(error.x) / 16, std::abs(error.y) / 16});
                    assert(std::abs(error.x) <= 8 && std::abs(error.y) <= 8);
                    ++comparisons;
                }
            }
            assert(lines == 56 && !frame.deferredFaces);
            if (midpoint) {
                ++midpoints;
                anchors += comparisons;
                std::cout << "Baker scene " << scene << ": " << comparisons << " visible attachment comparisons, maximum "
                    << before << " -> " << after << " logical pixels." << std::endl;
                assert(comparisons >= 20);
            }
        }
    }
    std::cout << "Baker wire replay: " << uncaptured << " initial uncaptured-source submissions, " << warmups << " warmup, "
        << midpoints << " midpoints, " << moved << " moved wire passes, "
        << endpoints << " native endpoint passes, " << anchors << " attachment comparisons; maximum relative phase error "
        << before << " -> " << after << " logical pixels. Native widths, shading, UVs and endpoints preserved.\n";
    assert(uncaptured == 2 && warmups == 1 && midpoints == 5 && moved >= 250 && endpoints >= 336 && anchors >= 100);
    assert(before > 2 && after <= 0.5 && after < before / 2);
}
#endif

int main(int argc, char **argv)
{
    Math();
    Ownership();
    ProjectionAvailability();
    TimelineDiscontinuities();
    MissingParentPackets();
    PacketStorageLifetime();
    NativeVertexRetirement();
    DiscreteBufferLatency();
    RuntimeChecks();
    VariableCadence();
    Billboards();
    ClockDiscovery();
    RenderOwnership();
    SchedulerClockJitter();
    CadenceTransitions();
    SourceClockChecks();
    Subdivisions();
    LargeModelCollections();
    PacketVisibility();
    BufferedVisibility();
    VisibilitySafety();
    VisibilityCommands();
    VisibilityDomains();
    VisibilityBudgets();
    PartialVisibility();
    BufferedNearPlane();
    QueueInitialization();
    WorldQuads();
    WorldQuadPrecision();
    WorldLines();
    PrimitiveCulling();
    WorldMeshes();
    WorldTilesAndLines();
    CustomWorldPrimitives();
    CameraDrivenEffects();
    PanoramaProjection();
#ifdef FRAME_CAPTURE_FIXTURE
    if (argc == 3 && std::string_view(argv[1]) == "--panorama-sources") RecordedPanoramaSources(argv[2]);
#ifdef _WIN64
    if (argc == 3 && std::string_view(argv[1]) == "--panorama-capture") {
        RecordedPanoramaSources(argv[2]);
        RecordedVisibility(argv[2], false, true);
        RecordedVisibility(argv[2], true, true);
        RecordedVisibility(argv[2], false, true, PanoramaStress::Capacity);
        RecordedVisibility(argv[2], false, true, PanoramaStress::MissingMaterial);
    }
#endif
    if (argc >= 3 && std::string_view(argv[1]) == "--projection-startup")
        for (int i = 2; i < argc; ++i) RecordedProjectionStartup(std::filesystem::path(argv[i]));
    if (argc == 3 && std::string_view(argv[1]) == "--division-writers")
        DivisionWriters(std::filesystem::path(argv[2]));
    if (argc == 3 && std::string_view(argv[1]) == "--pose") {
        const auto ram = ReadBytes(std::filesystem::path(argv[2]));
        const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
        assert(pipeline);
        std::cout << "Render channel 0x" << std::hex << pipeline->channel << std::dec << '\n';
        const Memory memory(ram);
        for (auto owner : PrimitiveOwners(memory, pipeline->channel)) {
            std::cout << "Primitive 0x" << std::hex << owner << ", type 0x"
                << memory.Read<uint32_t>(owner + 0x24) << ", callback 0x" << memory.Pointer(owner + 0x50)
                << ", packets 0x" << memory.Pointer(owner + 0x40) << "/0x" << memory.Pointer(owner + 0x44)
                << std::dec << ", count " << memory.Read<int16_t>(owner + 0x2A) << '\n';
        }
        for (unsigned bank = 0; bank < 2; ++bank) {
            Lifetimes lives;
            const auto pose = Snapshot::Read(ram, pipeline->channel, bank, 0.75, 1, lives);
            std::cout << "Guest pose bank " << bank << ": " << pose.roots.size() << " roots, "
                << pose.faces.size() << " owned faces, " << pose.vertices.size() << " source vertices.\n";
            unsigned billboards = 0;
            double maximum = 0;
            for (const auto &[address, face] : pose.faces) {
                (void)address;
                if (!face.sources[0].key.Billboard()) continue;
                ++billboards;
                for (unsigned v = 0; v < 4; ++v) {
                    const auto point = pose.Position(face.sources[v]);
                    if (point.z <= pose.screen / 2) continue;
                    const auto expected = pose.Project(face.sources[v], point);
                    const auto xy = face.packet[1 + v * 2];
                    const auto error = std::max(std::abs(expected.x - int16_t(xy) * 16),
                        std::abs(expected.y - int16_t(xy >> 16) * 16));
                    maximum = std::max(maximum, error);
                }
            }
            std::cout << "World billboards: " << billboards << ", maximum guest packet projection error "
                << maximum << " native units.\n";
        }
    }
    if (argc == 3 && std::string_view(argv[1]) == "--us-effects") {
        const auto ram = ReadBytes(std::filesystem::path(argv[2]));
        const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
        assert(pipeline);
        unsigned faces = 0, checked = 0;
        double maximum = 0;
        const Memory memory(ram);
        const auto scheduler = GuestClock::Find(ram);
        assert(scheduler);
        const auto task = memory.Read<uint32_t>(scheduler->activeTask);
        assert(task < 12);
        const auto waiter = memory.Pointer(scheduler->tasks + 3 * 32 + 4);
        assert(waiter && memory.Read<uint32_t>(waiter + 4) == 3);
        const auto now = memory.Read<uint32_t>(scheduler->ticks), wake = memory.Read<uint32_t>(waiter + 8);
        assert(uint32_t(now - wake) < 0x80000000u);
        std::cout << "Original US scheduler: asynchronous snapshot task " << task << ", game task 3 accepted wake " << wake
            << ", current guest VBlank " << now << ".\n";
        for (unsigned bank = 0; bank < 2; ++bank) {
            Lifetimes lives;
            const auto pose = Snapshot::Read(ram, pipeline->channel, bank, 0.75, 1, lives);
            for (const auto owner : {0x168C00u, 0x168DC0u, 0x168F80u, 0x169140u}) {
                assert(memory.Read<uint32_t>(owner + 0x24) == 0x412);
                assert(memory.Read<int16_t>(owner + 0x2A) == 3);
                const auto packets = memory.Pointer(owner + 0x40 + bank * 4);
                for (unsigned i = 0; i < 3; ++i) {
                    const auto &face = pose.faces.at(packets + i * 40 + 4);
                    assert(face.sources[0].key.Billboard() && face.sources[0].local.y == 3700);
                    assert((face.packet[0] & 0xFFFFFFu) == (bank ? 0x484848u : 0x404040u));
                    for (unsigned v = 0; v < 4; ++v) {
                        const auto point = pose.Position(face.sources[v]);
                        if (point.z <= pose.screen / 2) continue;
                        const auto predicted = pose.Project(face.sources[v], point);
                        const auto xy = face.packet[1 + v * 2];
                        maximum = std::max({maximum, std::abs(predicted.x - int16_t(xy) * 16),
                            std::abs(predicted.y - int16_t(xy >> 16) * 16)});
                        ++checked;
                    }
                    ++faces;
                }
            }
        }
        assert(faces == 24 && checked > 0 && maximum < 32);
        std::cout << "Original US ceiling effects: 12 emitter billboards in both banks, " << checked
            << " front-facing corners checked, maximum guest packet projection error " << maximum
            << " native units; bank-specific shading retained.\n";
    }
    if (argc == 3 && std::string_view(argv[1]) == "--clocks") {
        unsigned count = 0;
        for (const auto &entry : std::filesystem::directory_iterator(argv[2])) {
            if (entry.path().extension() != ".bin") continue;
            auto ram = ReadBytes(entry.path());
            const auto clock = GuestClock::Find(ram);
            assert(clock);
            const auto pipeline = MGS1FreecamCamera::FindPipeline(ram);
            assert(pipeline);
            const auto boundary = PoseBoundary::Find(ram, *pipeline);
            if (!boundary) throw std::runtime_error("actor render ownership unavailable: " + entry.path().filename().string());
            if (!FindGroupMask(ram))
                throw std::runtime_error("visibility group ownership unavailable: " + entry.path().filename().string());
            constexpr uint32_t gp = 0x80008000;
            const auto write = [&](uint32_t address, uint32_t value) {
                std::memcpy(ram.data() + (address & 0x1FFFFFFF), &value, sizeof(value));
            };
            const auto stop = boundary->StopAddress(gp);
            assert(!(stop & 3) && stop < ram.size() - 4);
            const Memory memory(ram);
            unsigned stopStores = 0, restartStores = 0;
            const auto offset = static_cast<uint16_t>(boundary->stopOffset);
            for (uint32_t at = 0x10000; at < 0xA0000; at += 4) {
                const auto instruction = memory.Read<uint32_t>(at);
                bool storesOne = false;
                for (unsigned back = 4; back <= 16; back += 4)
                    storesOne = storesOne || memory.Read<uint32_t>(at - back) == 0x24020001;
                const bool stops = instruction == (0xAF820000u | offset) && storesOne;
                const bool restarts = instruction == (0xAF800000u | offset);
                if (!stops && !restarts) continue;
                M2_EmuR3000 cpu {};
                cpu.Reg[28] = gp;
                cpu.Instruction = instruction;
                assert(StoreAddress(cpu) == stop && (instruction & 0xFFE00000) == 0xAF800000);
                stopStores += stops;
                restartStores += restarts;
            }
            assert(stopStores == 1 && restartStores >= 1);
            Runtime runtime(true);
            write(stop, 1);
            assert(runtime.RendererState(memory.Read<uint32_t>(stop)) && runtime.Enabled());
            write(stop, 0);
            assert(runtime.RendererState(memory.Read<uint32_t>(stop)) && !runtime.PoseGeneration());
            write(clock->ticks, 203);
            write(clock->activeTask, 3);
            write(clock->tasks + 3 * 32 + 4, 0x80001800);
            write(0x1804, 3);
            write(0x1808, 200);
            write(gp + clock->actorOffset, 199);
            write(gp + clock->sweepOffset, 100);
            write(gp + clock->bankOffset, 1);
            write(gp + clock->passageOffset, 3);
            for (const auto caller : boundary->primingReturns) {
                write(0x1800 + boundary->returnOffset, caller | 0x80000000);
                assert(!boundary->Owns(ram, 0x80001800));
            }
            write(0x1800 + boundary->returnOffset, boundary->actorReturn | 0x80000000);
            assert(boundary->Owns(ram, 0x80001800));
            const auto state = clock->Read(ram, gp);
            assert(state.now == 203 && state.source == 200 && state.sweep == 100
                && state.bank == 1 && state.passage == 3 && state.actor == 199);
            assert(!GuestClock::Find(std::span(ram).first(0x10000)));
            std::cout << entry.path().filename().string() << ": verified actor/priming ownership and scheduler wake, VBlank global 0x"
                << std::hex << clock->ticks << std::dec << '\n';
            ++count;
        }
        assert(count == 11);
    }
#endif
#if defined(_WIN64) && defined(FRAME_CAPTURE_FIXTURE)
    if (argc == 3 && std::string_view(argv[1]) == "--baker-wires") RecordedLines(argv[2]);
    if (argc == 3 && std::string_view(argv[1]) == "--visibility-capture") {
        RecordedVisibility(argv[2]);
        RecordedVisibility(argv[2], true);
    }
    if (argc == 2) Recorded(std::filesystem::path(argv[1]));
#else
    (void)argc;
    (void)argv;
#endif
    std::cout << "Frame interpolation math, pose, cadence, native depth, HUD and borrowing tests passed.\n";
}

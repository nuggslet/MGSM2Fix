#include "mgs1_frame_interpolation.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

namespace MGS1FrameInterpolation
{
    int ParseRate(std::string_view value)
    {
        int result = 0;
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
        if (parsed.ec != std::errc {} || parsed.ptr != value.data() + value.size() || (result != 30 && result != 60)) {
            throw std::invalid_argument("RenderFPS must be 30 or 60");
        }
        return result;
    }

    uint32_t StoreAddress(const M2_EmuR3000 & cpu)
    {
        return (cpu.Reg[(cpu.Instruction >> 21) & 31] + static_cast<uint32_t>(static_cast<int16_t>(cpu.Instruction)))
            & 0x1FFFFFFF;
    }

    std::optional<PoseBoundary> PoseBoundary::Find(
        std::span<const unsigned char> bytes, const MGS1FreecamCamera::Pipeline & pipeline)
    {
        const Memory ram(bytes);
        uint32_t prologue = pipeline.begin;
        const auto first = prologue > 256 ? prologue - 256 : 4;
        while (prologue > first && ram.Read<uint32_t>(prologue) != 0x27BDFFD8) {
            prologue -= 4;
        }
        const bool integral = ram.Read<uint32_t>(prologue + 4) == 0xAFB40020
            && ram.Read<uint32_t>(prologue + 8) == 0x0080A021 && ram.Read<uint32_t>(prologue + 20) == 0xAFB10014
            && ram.Read<uint32_t>(prologue + 28) == 0xAFBF0024;
        const bool standard = ram.Read<uint32_t>(prologue + 4) == 0xAFB3001C
            && ram.Read<uint32_t>(prologue + 8) == 0x00809821 && ram.Read<uint32_t>(prologue + 24) == 0xAFBF0020;
        if (ram.Read<uint32_t>(prologue) != 0x27BDFFD8 || ram.Read<uint32_t>(prologue - 4) >> 16 != 0x8F82
            || ram.Read<uint32_t>(prologue + 12) != 0xAFB00010 || (!integral && !standard)
            || ram.Read<uint32_t>(prologue + (integral ? 36 : 32)) != 0x10400007) {
            return {};
        }
        const auto call = 0x0C000000u | ((prologue - 4) >> 2);
        std::optional<uint32_t> actor, priming;
        const auto limit = std::min<size_t>(bytes.size(), 0xA0000);
        for (uint32_t at = 0x10000; at + 56 <= limit; at += 4) {
            const auto word = [&](unsigned index) {
                return ram.Read<uint32_t>(at + index * 4);
            };
            const auto returns = [&](unsigned index) {
                return word(index) == 0x8FBF0010 && word(index + 2) == 0x03E00008
                    && ((word(index + 1) == 0x27BD0018 && !word(index + 3))
                        || (!word(index + 1) && word(index + 3) == 0x27BD0018));
            };
            if (word(0) >> 16 == 0x3C04 && word(1) >> 16 == 0x8C84 && word(2) == 0x27BDFFE8 && word(3) == 0xAFBF0010
                && word(4) == call && !word(5) && returns(6)) {
                if (actor) {
                    throw std::runtime_error("guest actor render caller is ambiguous");
                }
                actor = at + 24;
            }
            if (word(0) == 0x27BDFFE8 && word(1) == 0xAFBF0010 && word(2) >> 26 == 3 && word(3) == 0x00002021
                && word(4) == word(2) && word(5) == 0x24040001 && word(6) == call && word(7) == 0x00002021
                && word(8) == call && word(9) == 0x24040001 && returns(10)) {
                if (priming) {
                    throw std::runtime_error("guest frame initialization caller is ambiguous");
                }
                priming = at + 32;
            }
        }
        if (!actor || !priming) {
            return {};
        }
        return PoseBoundary { *actor, { *priming, *priming + 8 }, integral ? 36u : 32u,
            static_cast<int16_t>(ram.Read<uint32_t>(prologue - 4)) };
    }

    bool PoseBoundary::Owns(std::span<const unsigned char> bytes, uint32_t sp) const
    {
        const auto caller = Memory(bytes).Pointer(sp + returnOffset);
        if (caller == actorReturn) {
            return true;
        }
        if (caller == primingReturns[0] || caller == primingReturns[1]) {
            return false;
        }
        throw std::runtime_error("world render has an unrecognized guest caller");
    }

    std::optional<GuestClock> GuestClock::Find(std::span<const unsigned char> bytes)
    {
        const Memory ram(bytes);
        std::optional<GuestClock> found;
        const auto limit = std::min<size_t>(bytes.size(), 0xA0000);
        for (uint32_t at = 0x10000; at + 76 <= limit; at += 4) {
            if (ram.Read<uint32_t>(at + 44) != 0x00441023) {
                continue;
            }
            const auto word = [&](unsigned index) {
                return ram.Read<uint32_t>(at + index * 4);
            };
            if (word(0) >> 16 != 0x8F82 || word(1) != 0x27BDFFE8 || word(2) != 0xAFBF0010 || word(3) != 0x24420001
                || word(4) != (word(0) & 0xFFFF) + 0xAF820000 || word(5) >> 26 != 3 || word(6)
                || word(7) >> 16 != 0x8F84 || word(8) >> 16 != 0x3C03 || word(9) >> 16 != 0x8C63
                || word(10) != (word(7) & 0xFFFF) + 0xAF820000 || word(12) >> 16 != 0xAF82 || word(13) != 0x14600005
                || word(14) || word(15) >> 16 != 0x8F82 || word(16) || word(17) != 0x38420001
                || word(18) != (word(15) & 0xFFFF) + 0xAF820000) {
                continue;
            }
            const auto getter = (word(5) & 0x3FFFFFF) * 4;
            if (getter > limit || limit - getter < 16 || ram.Read<uint32_t>(getter) >> 16 != 0x3C02
                || ram.Read<uint32_t>(getter + 4) >> 16 != 0x8C42 || ram.Read<uint32_t>(getter + 8) != 0x03E00008
                || ram.Read<uint32_t>(getter + 12)) {
                continue;
            }
            const auto ticks = ((ram.Read<uint32_t>(getter) << 16)
                                   + static_cast<uint32_t>(static_cast<int16_t>(ram.Read<uint32_t>(getter + 4))))
                & 0x1FFFFFFF;
            if (ticks > bytes.size() || bytes.size() - ticks < 4 || (ticks & 3)) {
                throw std::runtime_error("guest VBlank clock is outside RAM");
            }
            if (found) {
                throw std::runtime_error("guest actor clock is ambiguous");
            }
            found = GuestClock { ticks, static_cast<int16_t>(word(0)), static_cast<int16_t>(word(7)),
                static_cast<int16_t>(word(15)), static_cast<int16_t>(word(12)) };
        }
        if (!found) {
            return {};
        }
        bool scheduler = false;
        for (uint32_t at = 0x10000; at + 0xA0 <= limit; at += 4) {
            const auto word = [&](unsigned index) {
                return ram.Read<uint32_t>(at + index * 4);
            };
            const bool integral = word(0) >> 16 == 0x3C07 && word(1) >> 16 == 0x8CE7 && word(2) == 0x27BDFFE0
                && word(3) == 0xAFBF0018 && word(4) == 0xAFB10014 && word(5) == 0xAFB00010 && word(6) == 0x00071140
                && word(7) >> 16 == 0x3C01 && word(8) == 0x00220821 && word(9) >> 16 == 0x8C30 && !word(10)
                && word(11) == 0x16000013 && word(12) == 0x00808821;
            const bool western = word(0) == 0x27BDFFE0 && word(1) >> 16 == 0x3C03 && word(2) == 0xAFB10014
                && word(3) >> 16 == 0x3C11 && word(4) >> 16 == 0x8E27 && word(5) >> 16 == 0x2463
                && word(6) == 0xAFBF001C && word(7) == 0xAFB20018 && word(8) == 0xAFB00010 && word(9) == 0x00071140
                && word(10) == 0x00431021 && word(11) == 0x8C500004 && !word(12) && word(13) == 0x16000010
                && word(14) == 0x00809021;
            if (!integral && !western) {
                continue;
            }
            const auto last = integral ? 31u : 30u;
            if (word(last + (integral ? 0 : 1)) != 0x8E020008 || word(last + (integral ? 1 : 0)) >> 16 != 0x3C03
                || word(last + 2) >> 16 != 0x8C63 || word(last + 3) != (integral ? 0x00511021u : 0x00521021u)
                || word(last + 4) != 0xAE02000C || word(last + 5) != 0x0043102B || word(last + 6) != 0x10400002
                || word(last + 7) != 0x24620001 || word(last + 8) != 0xAE02000C) {
                continue;
            }
            const auto address = [](uint32_t high, uint32_t low) {
                return ((high << 16) + static_cast<uint32_t>(static_cast<int16_t>(low))) & 0x1FFFFFFF;
            };
            if (address(word(last + (integral ? 1 : 0)), word(last + 2)) != found->ticks) {
                continue;
            }
            if (scheduler) {
                throw std::runtime_error("guest VBlank scheduler is ambiguous");
            }
            found->activeTask = address(word(integral ? 0 : 3), word(integral ? 1 : 4));
            found->tasks = address(word(integral ? 7 : 1), word(integral ? 9 : 5)) - (integral ? 4u : 0u);
            if (found->activeTask > bytes.size() || bytes.size() - found->activeTask < 4 || found->tasks > bytes.size()
                || bytes.size() - found->tasks < 12 * 32) {
                throw std::runtime_error("guest VBlank task storage is outside RAM");
            }
            scheduler = true;
        }
        return scheduler ? found : std::nullopt;
    }

    GuestClock::State GuestClock::Read(std::span<const unsigned char> bytes, uint32_t gp) const
    {
        const Memory ram(bytes);
        const auto task = ram.Read<uint32_t>(activeTask);
        if (task >= 12) {
            throw std::runtime_error("world render has no active guest task");
        }
        const auto intr = ram.Pointer(tasks + task * 32 + 4);
        if (!intr || ram.Read<uint32_t>(intr + 4) != task) {
            throw std::runtime_error("world render does not own its guest VBlank waiter");
        }
        return { ram.Read<uint32_t>(ticks), ram.Read<uint32_t>(intr + 8), ram.Read<uint32_t>(gp + sweepOffset),
            ram.Read<uint32_t>(gp + bankOffset), ram.Read<uint32_t>(gp + passageOffset),
            ram.Read<uint32_t>(gp + actorOffset) };
    }

    GuestClock::Timeline::Stamp GuestClock::Timeline::Sample(State state, uint64_t nativeTick)
    {
        const uint32_t lag = state.now - state.source;
        if (lag >= 0x80000000u || lag > nativeTick || state.bank > 1) {
            throw std::runtime_error("guest scheduler clock is inconsistent with emulated VBlank");
        }
        const bool reset = previous
            && (state.source - previous->source >= 0x80000000u || state.sweep - previous->sweep >= 0x80000000u);
        if (!previous || reset) {
            sourceTick = nativeTick - lag;
        } else {
            if (state.sweep == previous->sweep) {
                throw std::runtime_error("completed render repeated an actor sweep");
            }
            sourceTick += uint32_t(state.source - previous->source);
        }
        if (sourceTick > nativeTick) {
            throw std::runtime_error("guest source pose lies ahead of emulated VBlank");
        }
        previous = state;
        return { sourceTick, reset };
    }

    unsigned Frame::ChangedVertices() const
    {
        unsigned count = 0;
        for (size_t i = 0; i < baseline.size(); ++i) {
            count += baseline[i].X != work[i].X || baseline[i].Y != work[i].Y
                || baseline[i].Perspective != work[i].Perspective;
        }
        return count;
    }

    BorrowedScene::BorrowedScene(M2_EmuGPU_MGS1 & gpu, Frame & frame, Mode mode) : gpu(gpu), original(gpu.Scene)
    {
        if (!original || mode == Mode::Original) {
            throw std::logic_error("invalid owned scene borrow");
        }
        if (mode == Mode::NewFrame) {
            vertices = original->VertexBuffer;
            data = vertices->Data;
            vertices->Data = frame.work.data();
        } else {
            gpu.Scene = &frame.replay;
        }
    }

    BorrowedScene::~BorrowedScene()
    {
        if (vertices) {
            vertices->Data = data;
        }
        gpu.Scene = original;
    }

    void BorrowedScene::Submitted()
    {
        // HAL consumes the owned command header, not the native stream it replaces.
        original->CommandBuffer->Length = 0;
        original->BatchStartVertex = original->VertexBuffer->Length;
    }

    void Runtime::Validate(const M2_BufferGPU_MGS1 *buffer)
    {
        if (!buffer || !buffer->Data || buffer->Length > buffer->Capacity || buffer->Capacity > 20000) {
            throw std::runtime_error("invalid native interpolation buffer");
        }
    }

    bool Runtime::GeometryMatches(const M2_SceneGPU_MGS1 & a, const M2_SceneGPU_MGS1 & b)
    {
        return a.Type == b.Type && a.RenderOriginX == b.RenderOriginX && a.RenderOriginY == b.RenderOriginY
            && a.RenderWidth == b.RenderWidth && a.RenderHeight == b.RenderHeight
            && a.DisplayOriginX == b.DisplayOriginX && a.DisplayOriginY == b.DisplayOriginY
            && a.DisplayWidth == b.DisplayWidth && a.DisplayHeight == b.DisplayHeight && a.HAL == b.HAL;
    }

    const char *Runtime::Discontinuity(const Snapshot & a, const Snapshot & b)
    {
        if (a.screen != b.screen || a.scaleX != b.scaleX) {
            return "projection-change";
        }
        if (a.sceneEpoch != b.sceneEpoch) {
            return "scene-lifetime";
        }
        if (a.generation + 1 != b.generation) {
            return "pose-generation-gap";
        }
        if ((a.camera.t - b.camera.t).Length() > 2048) {
            return "camera-translation";
        }
        const auto qa = a.camera.Factors().first, qb = b.camera.Factors().first;
        return std::abs(qa.Dot(qb)) > 0.9238795325112867 ? nullptr : "camera-rotation";
    }

    void Runtime::Tick(uint64_t value)
    {
        if (clocked && value < tick) {
            Clear("clock-reset");
            latest.reset();
            eligible = false;
        }
        tick = value;
        clocked = true;
    }

    void Runtime::Disable()
    {
        enabled = false;
        Clear("disabled");
        latest.reset();
        eligible = false;
    }

    void Runtime::Clear(const char *why)
    {
        pending.clear();
        pendingPose.reset();
        pendingBuffer = nullptr;
        pendingData = nullptr;
        frame.reset();
        history.clear();
        renderPose.reset();
        presentationTick = 0;
        reason = why;
    }

    bool Runtime::RendererState(uint32_t stopped)
    {
        if (stopped > 1) {
            throw std::runtime_error("invalid guest renderer stop flag");
        }
        if (!enabled || rendererStopped == (stopped != 0)) {
            return false;
        }
        rendererStopped = stopped != 0;
        Clear(rendererStopped ? "renderer-stopped" : "renderer-restarted");
        latest.reset();
        eligible = false;
        return true;
    }

    bool Runtime::RetireVertices(const M2_BufferGPU_MGS1 & vertices, unsigned length)
    {
        if (!enabled || pending.empty() || pendingBuffer != &vertices) {
            return false;
        }
        Validate(&vertices);
        if (pendingData != vertices.Data) {
            throw std::runtime_error("native model buffer changed owners before retirement");
        }
        if (length > vertices.Length) {
            throw std::runtime_error("native vertex retirement advanced its cursor");
        }
        if (std::none_of(pending.begin(), pending.end(),
                [length](const Binding & binding) { return binding.start > length || length - binding.start < 6; })) {
            return false;
        }
        Clear("native-vertices-retired");
        latest.reset();
        eligible = false;
        return true;
    }

    void Runtime::Begin(unsigned units, bool movie, bool priming)
    {
        lastUnits = units;
        if (movie || priming) {
            Clear(movie ? "movie" : "frame-initialization");
            latest.reset();
            eligible = false;
        }
    }

    bool Runtime::QueueChanged(std::span<const unsigned char> ram, uint32_t channel)
    {
        if (!enabled || !latest) {
            return false;
        }
        const auto next = Owners(Memory(ram), channel);
        lifetimes.Observe(next);
        queueDirty = queueDirty || next != owners;
        owners = next;
        return true;
    }

    void Runtime::Pose(std::span<const unsigned char> ram, uint32_t channel, unsigned bank, double scaleX, bool movie,
        uint64_t sourceTick, const std::map<uint32_t, Division> & divisions)
    {
        if (!enabled) {
            return;
        }
        if (movie) {
            Clear("movie");
            latest.reset();
            eligible = false;
            return;
        }
        if (lastUnits != 7 || rendererStopped) {
            return;
        }
        if (sourceTick > tick) {
            throw std::runtime_error("completed pose is ahead of the emulated clock");
        }
        if (!groupMaskChecked) {
            groupMask = FindGroupMask(ram);
            groupMaskChecked = true;
        }
        auto pose = Snapshot::Read(ram, channel, bank, scaleX, ++generation, lifetimes,
            groupMask ? Memory(ram).Read<uint32_t>(*groupMask) : 0);
        if (!pose.correction) {
            Clear(pose.faces.empty() && pose.vertices.empty() ? "no-visible-pose"
                    : pose.screen == 0                        ? "no-projection-distance"
                                                              : "no-projection-basis");
            latest.reset();
            eligible = false;
            return;
        }
        pose.Divisions(ram, divisions);
        latest = std::make_shared<Snapshot>(std::move(pose));
        latestTick = sourceTick;
        completedTick = tick;
        owners = Owners(Memory(ram), channel);
        queueDirty = false;
        eligible = !latest->faces.empty();
        if (!eligible) {
            Clear("no-visible-pose");
        }
    }

    void Runtime::Polygon(const MGS1RenderCaptureSource::Match & source, unsigned words,
        const M2_BufferGPU_MGS1 & vertices, unsigned first)
    {
        if (!enabled || !eligible || !latest || queueDirty || lastUnits != 7
            || (words != 3 && words != 9 && words != 12)) {
            return;
        }
        const auto found = latest->faces.find(source.address);
        if (found == latest->faces.end()) {
            return; // HUD and non-model primitives retain their original geometry.
        }
        if (pendingPose && pendingPose != latest) {
            throw std::runtime_error("native scene contains multiple model pose generations");
        }
        if (pendingBuffer && (pendingBuffer != &vertices || pendingData != vertices.Data)) {
            throw std::runtime_error("native model buffer changed owners during emission");
        }
        if (source.status != MGS1RenderCaptureSource::Status::Exact
            && source.status != MGS1RenderCaptureSource::Status::Rewritten) {
            throw std::runtime_error("model polygon has no authoritative DMA source");
        }
        if (words != found->second.words) {
            throw std::runtime_error("owned polygon word count does not match its render-owned pose");
        }
        if (!std::equal(found->second.packet.begin(), found->second.packet.begin() + words, source.words.begin())) {
            throw std::runtime_error("DMA model packet does not match its render-owned pose");
        }
        Validate(&vertices);
        if (first > vertices.Length) {
            throw std::runtime_error("invalid model vertex range");
        }
        if (vertices.Length - first == 0) {
            return;
        }
        const auto emitted = vertices.Length - first;
        if (emitted != 6 && emitted != 12) {
            throw std::runtime_error("model polygon did not produce the verified six-vertex layout");
        }
        const auto *data = static_cast<const M2_VertexGPU_MGS1 *>(vertices.Data) + first;
        for (unsigned pass = 0; pass < emitted; pass += 6) {
            const auto *quad = data + pass;
            if (std::memcmp(quad + 4, quad + 2, sizeof(*quad)) || std::memcmp(quad + 5, quad + 1, sizeof(*quad))) {
                throw std::runtime_error("model triangle duplication order changed");
            }
            for (unsigned i = 0; i < 4; ++i) {
                if (quad[i].X != data[i].X || quad[i].Y != data[i].Y || quad[i].Perspective != data[i].Perspective) {
                    throw std::runtime_error("native model multipass coordinates disagree");
                }
            }
            Binding binding { first + pass, found->second.sources, {} };
            binding.address = source.address;
            std::copy_n(quad, 4, binding.native.begin());
            pending.push_back(std::move(binding));
        }
        pendingPose = latest;
        pendingTick = latestTick;
        pendingCompletedTick = completedTick;
        pendingBuffer = &vertices;
        pendingData = vertices.Data;
    }

    Mode Runtime::Prepare(M2_EmuGPU_MGS1 & gpu)
    {
        if (!enabled) {
            return Mode::Original;
        }
        if (!clocked) {
            throw std::runtime_error("emulated VBlank clock is unavailable");
        }
        if (!gpu.Scene || (gpu.Status & 0x200000) || !eligible || !latest) {
            if ((gpu.Status & 0x200000) || latest || frame || !pending.empty()) {
                Clear((gpu.Status & 0x200000) ? "movie" : "no-owned-pose");
            }
            if (gpu.Status & 0x200000) {
                latest.reset();
                eligible = false;
            }
            return Mode::Original;
        }
        auto & scene = *gpu.Scene;
        Validate(scene.VertexBuffer);
        if (!pending.empty()) {
            if (pendingBuffer != scene.VertexBuffer || pendingData != scene.VertexBuffer->Data) {
                throw std::runtime_error("native scene no longer owns its emitted model buffer");
            }
            auto next = std::make_unique<Frame>();
            next->scene = scene;
            next->current = pendingPose;
            next->sourceTick = pendingTick;
            next->completedTick = pendingCompletedTick;
            const auto discontinuity = !frame || history.empty() ? "startup"
                : next->sourceTick <= history.back().tick        ? "source-clock-order"
                                                                 : Discontinuity(*history.back().pose, *next->current);
            if (discontinuity) {
                history.clear();
                presentationTick = next->sourceTick;
                reason = discontinuity;
            }
            const auto *data = static_cast<const M2_VertexGPU_MGS1 *>(scene.VertexBuffer->Data);
            next->baseline.assign(data, data + scene.VertexBuffer->Length);
            next->work.resize(scene.VertexBuffer->Capacity);
            next->bindings = std::move(pending);
            pending.clear();
            pendingPose.reset();
            pendingBuffer = nullptr;
            pendingData = nullptr;
            for (auto & binding : next->bindings) {
                next->billboardFaces += binding.sources[0].key.Billboard();
                if (binding.start > next->baseline.size() || next->baseline.size() - binding.start < 6) {
                    throw std::runtime_error("native scene discarded its emitted model vertex range");
                }
                for (unsigned i = 0; i < 4; ++i) {
                    const auto & current = next->baseline[binding.start + i];
                    if (current.X != binding.native[i].X || current.Y != binding.native[i].Y
                        || current.Perspective != binding.native[i].Perspective) {
                        throw std::runtime_error("native model coordinates changed before submission");
                    }
                    binding.native[i] = current;
                }
            }
            Sample sample { next->sourceTick, tick, next->current, {}, {} };
            for (const auto & binding : next->bindings) {
                for (unsigned i = 0; i < 4; ++i) {
                    // Subdivision points can carry different intentional overlap offsets on each tile.
                    if (!(binding.sources[i].key.index & 0x8000000000000000ULL)) {
                        sample.native.emplace(NativeKey { binding.sources[i].key, binding.native[i].Perspective == 0 },
                            binding.native[i]);
                    }
                }
            }
            history.push_back(std::move(sample));
            if (history.size() > 8) {
                history.pop_front();
            }
            frame = std::move(next);
            SampleTimeline();
            return Mode::NewFrame;
        }
        if (queueDirty) {
            reason = "queue-lifetime";
            return Mode::Original;
        }
        if (frame && frame->committed && latest->generation >= frame->current->generation
            && latest->generation - frame->current->generation <= 1 && scene.VertexBuffer->Length == 12
            && GeometryMatches(scene, frame->scene)) {
            if (history.size() < 2) {
                reason = "warming-up";
                return Mode::Original;
            }
            Validate(scene.CommandBuffer);
            Validate(scene.AuxiliaryBuffer);
            SampleTimeline();
            return Mode::Intermediate;
        }
        Clear("native-scene-changed");
        return Mode::Original;
    }

    void Runtime::SampleTimeline()
    {
        frame->paired = history.size() >= 2;
        if (!frame->paired) {
            frame->fromTick = frame->toTick = frame->presentationTick = history.back().tick;
            Interpolate(1);
            if (frame->committed) {
                Visibility();
            }
            return;
        }
        uint64_t delay = 0, availability = 0;
        for (const auto & sample : history) {
            availability = std::max(availability, sample.availableTick - sample.tick);
        }
        for (size_t i = 1; i < history.size(); ++i) {
            delay = std::max(delay, history[i].tick - history[i - 1].tick);
        }
        // The final discrete tick can display the known endpoint before the next source arrives.
        delay = delay - 1 + availability;
        const auto requested = tick >= delay ? tick - delay : 0;
        const auto desired = std::clamp(requested, history.front().tick, history.back().tick);
        presentationTick = std::max(presentationTick, desired);
        reason = requested > history.back().tick ? "waiting-for-source" : "buffered";
        frame->sampleIndices = { history.size() - 2, history.size() - 1 };
        for (size_t i = 1; i < history.size(); ++i) {
            if (presentationTick < history[i].tick) {
                frame->sampleIndices = { i - 1, i };
                break;
            }
        }
        const auto & sampleA = history.at(frame->sampleIndices[0]);
        const auto & sampleB = history.at(frame->sampleIndices[1]);
        frame->previous = sampleA.pose;
        frame->target = sampleB.pose;
        frame->fromTick = sampleA.tick;
        frame->toTick = sampleB.tick;
        frame->presentationTick = presentationTick;
        Interpolate(double(presentationTick - sampleA.tick) / double(sampleB.tick - sampleA.tick));
        if (frame->committed) {
            Visibility();
        }
    }

    void Runtime::Interpolate(double phase)
    {
        frame->phase = phase;
        std::copy(frame->baseline.begin(), frame->baseline.end(), frame->work.begin());
        frame->interpolatedFaces = frame->deferredFaces = 0;
        frame->deferredBillboards = 0;
        frame->deferrals = {};
        renderPose.reset();
        for (auto & binding : frame->bindings) {
            binding.projected = false;
        }
        if (!frame->paired || (phase == 1 && frame->target == frame->current)) {
            return;
        }
        const auto *sampleA = &history.at(frame->sampleIndices[0]);
        const auto *sampleB = &history.at(frame->sampleIndices[1]);
        const auto &a = *frame->previous, &b = *frame->target, &owner = *frame->current;
        auto & pose = renderPose;
        if (phase != 0) {
            pose.emplace(a, b, phase);
        }
        for (auto & binding : frame->bindings) {
            std::array<M2_VertexGPU_MGS1, 4> output = binding.native;
            bool compatible = true;
            unsigned failure = 0;
            for (unsigned v = 0; v < 4; ++v) {
                const auto & source = binding.sources[v];
                const NativeKey key { source.key, output[v].Perspective == 0 };
                const auto old = sampleA->native.find(key);
                const auto native = &b == &owner ? sampleB->native.end() : sampleB->native.find(key);
                const auto oldPose = a.Previous(owner, source);
                const auto newPose = &b == &owner ? std::optional<Vertex> { source } : b.Previous(owner, source);
                if (!oldPose || !newPose) {
                    compatible = false;
                    break;
                }
                const auto &previous = *oldPose, &current = *newPose;
                if ((a.roots.at(previous.key.root).world.t - b.roots.at(current.key.root).world.t).Length() > 2048
                    || (b.roots.at(current.key.root).world.t - owner.roots.at(source.key.root).world.t).Length() > 2048
                    || (source.key.Primitive()
                        && ((previous.local - current.local).Length() > 2048
                            || (current.local - source.local).Length() > 2048))) {
                    failure = 1;
                    compatible = false;
                    break;
                }
                const auto pa = a.Position(previous);
                const auto pb = b.Position(current);
                const auto point = phase == 0 ? pa : pose->Position(previous, current);
                auto projectedVertex = current;
                projectedVertex.offset = Lerp(previous.offset, current.offset, phase);
                projectedVertex.parameters = Lerp(previous.parameters, current.parameters, phase);
                if (source.key.Panorama()) {
                    projectedVertex.parameters.z = source.parameters.z;
                }
                if (!a.CanProject(previous, pa) || !b.CanProject(current, pb)
                    || !b.CanProject(projectedVertex, point)) {
                    failure = 2;
                    compatible = false;
                    break;
                }
                if (!source.key.Panorama()
                    && ((phase == 0 && old != sampleA->native.end())
                        || (phase == 1 && native != sampleB->native.end()))) {
                    const auto & endpoint = phase == 0 ? old->second : native->second;
                    output[v].X = endpoint.X;
                    output[v].Y = endpoint.Y;
                    output[v].Perspective = endpoint.Perspective;
                    continue;
                }
                const auto ra = a.Project(previous, pa), rb = b.Project(current, pb);
                const auto *endpoint = &b == &owner   ? &binding.native[v]
                    : native == sampleB->native.end() ? nullptr
                                                      : &native->second;
                Vector residualB;
                if (endpoint) {
                    residualB = Vector { double(endpoint->X), double(endpoint->Y), double(endpoint->Perspective) } - rb;
                } else {
                    const auto ownerPoint = owner.Position(source);
                    if (!owner.CanProject(source, ownerPoint)) {
                        failure = 2;
                        compatible = false;
                        break;
                    }
                    residualB = Vector { double(output[v].X), double(output[v].Y), double(output[v].Perspective) }
                        - owner.Project(source, ownerPoint);
                }
                // Visibility is not pose lifetime: retain the previous 3D pose of newly exposed tiles.
                const auto residualA = old == sampleA->native.end()
                    ? residualB
                    : Vector { double(old->second.X), double(old->second.Y), double(old->second.Perspective) } - ra;
                const auto projected = phase == 0 && !source.key.Panorama() ? ra : b.Project(projectedVertex, point);
                const auto value = projected + Lerp(residualA, residualB, phase);
                if (!std::isfinite(value.x) || !std::isfinite(value.y) || value.x < -32768 || value.x > 32767
                    || value.y < -32768 || value.y > 32767) {
                    failure = 3;
                    compatible = false;
                    break;
                }
                output[v].X = static_cast<short>(std::lround(value.x));
                output[v].Y = static_cast<short>(std::lround(value.y));
                if (output[v].Perspective) {
                    output[v].Perspective = static_cast<short>(std::lround(std::clamp(value.z, 0.0, 32767.0)));
                }
            }
            if (!compatible) {
                ++frame->deferredFaces;
                ++frame->deferrals[failure];
                frame->deferredBillboards += binding.sources[0].key.Billboard();
                continue;
            }
            ++frame->interpolatedFaces;
            binding.projected = true;
            for (unsigned v = 0; v < 4; ++v) {
                frame->work.at(binding.start + v) = output[v];
            }
            frame->work.at(binding.start + 4) = output[2];
            frame->work.at(binding.start + 5) = output[1];
        }
    }

    std::array<unsigned, 8> Runtime::Material(const Face & face)
    {
        const auto & p = face.packet;
        if (face.words == 3) {
            return { p[0], face.sources[0].key.Line() ? 0 : p[2], 0, 0, 0, 0, 0, 0 };
        }
        if (face.words == 9) {
            return { p[0], p[2], p[4], face.sources[0].key.Panorama() ? p[6] & 0xFFFF : p[6],
                face.sources[0].key.Panorama() ? p[8] & 0xFFFF : p[8], 0, 0, 0 };
        }
        // Culled bank packets can retain unshaded RGB. Use the displayed source's shading,
        // but require the resident face's texture layout and primitive control to agree.
        return { p[0] & 0xFF000000, 0, 0, 0, p[2], p[5], p[8] & 0xFFFF, p[11] & 0xFFFF };
    }

    void Runtime::CacheFaces()
    {
        const auto draws = MGS1FrameVisibility::Parse(
            frame->canonical, frame->auxiliary, static_cast<unsigned>(frame->baseline.size()));
        auto & sample = history.back();
        if (sample.pose != frame->current) {
            throw std::logic_error("visibility cache changed source pose owners");
        }
        sample.faces.clear();
        sample.groups.clear();
        frame->coverage.clear();
        size_t draw = 0;
        for (const auto & binding : frame->bindings) {
            while (draw < draws.size() && draws[draw].first + draws[draw].count <= binding.start) {
                ++draw;
            }
            if (draw == draws.size() || binding.start < draws[draw].first
                || binding.start + 6 > draws[draw].first + draws[draw].count || !draws[draw].state.complete) {
                throw std::runtime_error("model face has no complete native draw-state owner");
            }
            const auto & face = frame->current->faces.at(binding.address);
            const auto & base = frame->current->faces.at(frame->current->residentFaces.at(face.identity));
            CachedFace cached { binding.start, binding.address, face.identity, {}, Material(base), draws[draw].state,
                face.culling, &face == &base };
            std::copy_n(frame->baseline.begin() + binding.start, 6, cached.vertices.begin());
            sample.groups[face.identity].push_back(sample.faces.size());
            sample.faces.push_back(std::move(cached));
        }
    }

    bool Runtime::ProjectCandidate(const CachedFace & face, const Snapshot & owner, const InterpolatedPose *pose,
        std::array<M2_VertexGPU_MGS1, 6> & output) const
    {
        const auto *sampleA = &history.at(frame->sampleIndices[0]);
        const auto *sampleB = &history.at(frame->sampleIndices[1]);
        const auto &a = *frame->previous, &b = *frame->target;
        const auto & sources = face.blueprint ? face.blueprint->sources : owner.faces.at(face.address).sources;
        output = face.vertices;
        for (unsigned v = 0; v < 4; ++v) {
            const auto & source = sources[v];
            if (!latest->Previous(owner, source)) {
                return false;
            }
            const auto previous = a.Previous(owner, source), current = b.Previous(owner, source);
            if (!previous || !current) {
                return false;
            }
            if ((a.roots.at(previous->key.root).world.t - b.roots.at(current->key.root).world.t).Length() > 2048
                || (source.key.Primitive() && (previous->local - current->local).Length() > 2048)) {
                return false;
            }
            const auto pa = a.Position(*previous), pb = b.Position(*current);
            const auto point = frame->phase == 0 ? pa : pose->Position(*previous, *current);
            auto vertex = *current;
            vertex.offset = Lerp(previous->offset, current->offset, frame->phase);
            vertex.parameters = Lerp(previous->parameters, current->parameters, frame->phase);
            if (source.key.Panorama()) {
                const auto resident = frame->current->Previous(owner, source);
                if (!resident) {
                    return false;
                }
                vertex.parameters.z = resident->parameters.z;
            }
            const NativeKey key { source.key, output[v].Perspective == 0 };
            const auto na = sampleA->native.find(key), nb = sampleB->native.find(key);
            const auto endpoint = frame->phase == 0 && &owner == &a ? &face.vertices[v]
                : frame->phase == 1 && &owner == &b                 ? &face.vertices[v]
                : frame->phase == 0 && na != sampleA->native.end()  ? &na->second
                : frame->phase == 1 && nb != sampleB->native.end()  ? &nb->second
                                                                    : nullptr;
            if (endpoint && !source.key.Panorama()) {
                output[v].X = endpoint->X;
                output[v].Y = endpoint->Y;
                output[v].Perspective = endpoint->Perspective;
                continue;
            }
            if (!b.CanProject(vertex, point)) {
                return false;
            }
            const auto & nativeSource = face.blueprint ? owner.faces.at(face.address).sources[v] : source;
            const auto original = owner.Position(nativeSource);
            if (!owner.CanProject(nativeSource, original)) {
                return false;
            }
            const auto residual =
                Vector { double(face.vertices[v].X), double(face.vertices[v].Y), double(face.vertices[v].Perspective) }
                - owner.Project(nativeSource, original);
            const auto ra = na != sampleA->native.end() && a.CanProject(*previous, pa)
                ? Vector { double(na->second.X), double(na->second.Y), double(na->second.Perspective) }
                    - a.Project(*previous, pa)
                : residual;
            const auto rb = nb != sampleB->native.end() && b.CanProject(*current, pb)
                ? Vector { double(nb->second.X), double(nb->second.Y), double(nb->second.Perspective) }
                    - b.Project(*current, pb)
                : residual;
            const auto result = b.Project(vertex, point) + Lerp(ra, rb, frame->phase);
            if (!std::isfinite(result.x) || !std::isfinite(result.y) || result.x < -32768 || result.x > 32767
                || result.y < -32768 || result.y > 32767) {
                return false;
            }
            output[v].X = static_cast<short>(std::lround(result.x));
            output[v].Y = static_cast<short>(std::lround(result.y));
            if (output[v].Perspective) {
                output[v].Perspective = static_cast<short>(std::lround(std::clamp(result.z, 0.0, 32767.0)));
            }
        }
        output[4] = output[2];
        output[5] = output[1];
        return true;
    }

    bool Runtime::ExtendsCoverage(const Sample & sample, const std::vector<size_t> & indices, const Sample & native,
        const std::vector<size_t> & live) const
    {
        if (&sample == &native
            || std::all_of(live.begin(), live.end(), [&](size_t index) { return native.faces[index].whole; })) {
            return false;
        }
        const auto key =
            std::tuple { sample.pose->generation, native.pose->generation, sample.faces[indices[0]].identity };
        const auto found = frame->coverage.find(key);
        if (found != frame->coverage.end()) {
            return found->second;
        }
        const auto result = ComputeCoverage(sample, indices, native, live);
        frame->coverage.emplace(key, result);
        return result;
    }

    bool Runtime::ComputeCoverage(const Sample & sample, const std::vector<size_t> & indices, const Sample & native,
        const std::vector<size_t> & live) const
    {
        using namespace MGS1FrameVisibility;
        const auto & parent = sample.pose->faces.at(sample.pose->residentFaces.at(sample.faces[indices[0]].identity));
        if (parent.words != 12) {
            return false;
        }
        const auto & currentParent = native.pose->faces.at(native.pose->residentFaces.at(parent.identity));
        for (unsigned v = 0; v < 4; ++v) {
            if ((parent.sources[v].local - currentParent.sources[v].local).Length() != 0) {
                return false;
            }
        }
        if (indices.size() == live.size()) {
            bool same = true;
            for (size_t i = 0; i < indices.size() && same; ++i) {
                const auto & before = sample.pose->faces.at(sample.faces[indices[i]].address);
                const auto & after = native.pose->faces.at(native.faces[live[i]].address);
                same = sample.faces[indices[i]].state == native.faces[live[i]].state;
                for (unsigned v = 0; v < 4; ++v) {
                    same = same && before.sources[v].key == after.sources[v].key;
                }
            }
            if (same) {
                return false;
            }
        }
        auto normal = (parent.sources[1].local - parent.sources[0].local)
                          .Cross(parent.sources[2].local - parent.sources[0].local);
        if (normal.Length() == 0) {
            normal = (parent.sources[2].local - parent.sources[3].local)
                         .Cross(parent.sources[1].local - parent.sources[3].local);
        }
        if (normal.Length() == 0) {
            return false;
        }
        const unsigned axis = std::abs(normal.x) > std::abs(normal.y)
            ? (std::abs(normal.x) > std::abs(normal.z) ? 0u : 2u)
            : (std::abs(normal.y) > std::abs(normal.z) ? 1u : 2u);
        // Compare complete local tile domains; counts alone cannot prove coverage.
        using Domains = std::map<State, std::map<std::array<Key, 4>, Domain>>;
        const auto domains = [&](const Sample & source, const std::vector<size_t> & faces, Domains & out) {
            for (auto index : faces) {
                const auto & face = source.faces[index];
                const auto & vertices = source.pose->faces.at(face.address).sources;
                std::array<Key, 4> keys;
                Domain quad;
                constexpr std::array<unsigned, 4> winding { 0, 1, 3, 2 };
                for (unsigned v = 0; v < 4; ++v) {
                    const auto & vertex = vertices[winding[v]];
                    if (vertex.key.root != parent.root) {
                        return false;
                    }
                    keys[v] = vertex.key;
                    const auto point = vertex.local;
                    quad[v] = axis == 0 ? DomainPoint { point.y, point.z }
                        : axis == 1     ? DomainPoint { point.x, point.z }
                                        : DomainPoint { point.x, point.y };
                }
                out[face.state].emplace(keys, quad);
            }
            return true;
        };
        Domains available, required;
        if (!domains(sample, indices, available) || !domains(native, live, required)) {
            return false;
        }
        bool extended = false;
        std::vector<std::pair<std::vector<Domain>, std::vector<Domain>>> partitions;
        for (const auto & [state, tiles] : required) {
            const auto found = available.find(state);
            if (found == available.end()) {
                return false;
            }
            std::vector<Domain> oldTiles, currentTiles;
            double oldArea = 0, currentArea = 0;
            for (const auto & [key, quad] : found->second) {
                (void)key;
                oldTiles.push_back(quad);
                oldArea += std::abs(Area(quad));
            }
            for (const auto & [key, quad] : tiles) {
                (void)key;
                currentTiles.push_back(quad);
                currentArea += std::abs(Area(quad));
            }
            if (oldArea < currentArea * (1 - 1e-8)) {
                return false;
            }
            extended = extended || oldArea > currentArea * (1 + 1e-8);
            partitions.emplace_back(std::move(oldTiles), std::move(currentTiles));
        }
        return extended && std::all_of(partitions.begin(), partitions.end(), [](const auto & partition) {
            return Covers(partition.first, partition.second);
        });
    }

    Runtime::Sample Runtime::PanoramaFill(const std::vector<CachedFace> & current, std::set<uint32_t> & fallback) const
    {
        Sample fill {};
        fill.pose = frame->current;
        if (!frame->paired || (frame->phase == 1 && frame->current == frame->target)) {
            return fill;
        }
        const auto *sampleA = &history.at(frame->sampleIndices[0]);
        const auto *sampleB = &history.at(frame->sampleIndices[1]);
        for (const auto & [root, panorama] : frame->current->panoramas) {
            const auto source = panorama.Cell(0).sources[0];
            const auto previous = frame->previous->Previous(*frame->current, source);
            const auto target = frame->target->Previous(*frame->current, source);
            if (!previous || !target || !latest->Previous(*frame->current, source)) {
                fallback.insert(root);
                continue;
            }
            std::set<MGS1FrameVisibility::State> states;
            for (const auto & face : current) {
                if (face.identity.root == root) {
                    states.insert(face.state);
                }
            }
            auto vertex = *target;
            vertex.parameters = Lerp(previous->parameters, target->parameters, frame->phase);
            vertex.parameters.z = source.parameters.z;
            const auto point =
                frame->phase == 0 ? frame->previous->Position(*previous) : renderPose->Position(*previous, *target);
            const auto direction = Snapshot::PanoramaDirection(point, panorama.width) + vertex.parameters;
            const auto center = direction.x + vertex.parameters.z;
            const auto top = direction.y + double(panorama.height) / 2 - 112;
            if (!std::isfinite(center) || !std::isfinite(top) || std::abs(top) > 32767) {
                fallback.insert(root);
                continue;
            }
            const auto column = static_cast<int>(std::floor((center - 160) / panorama.tileWidth));
            const auto row = static_cast<unsigned>(std::max(0.0, std::floor(top / panorama.tileHeight)));
            for (unsigned y = 0; y < 224 / panorama.tileHeight + 1; ++y) {
                for (unsigned x = 0; x < 320 / panorama.tileWidth + 1; ++x) {
                    const auto col =
                        static_cast<unsigned>((column + int(x) + 2 * int(panorama.columns)) % int(panorama.columns));
                    const auto face = panorama.Cell((row + y) * panorama.columns + col);
                    const auto material = Material(face);
                    const auto available = [&](const Sample & sample) {
                        const auto found = sample.groups.find(face.identity);
                        return found != sample.groups.end() && std::ranges::any_of(found->second, [&](size_t index) {
                            const auto & face = sample.faces[index];
                            return face.material == material && face.whole && states.contains(face.state);
                        });
                    };
                    if (available(history.back()) || available(*sampleA) || available(*sampleB)) {
                        continue;
                    }
                    const auto native = std::find_if(current.begin(), current.end(), [&](const CachedFace & candidate) {
                        return candidate.identity.root == root && candidate.material == material && candidate.whole;
                    });
                    if (native == current.end()) {
                        fallback.insert(root);
                        continue;
                    }
                    auto candidate = *native;
                    candidate.identity = face.identity;
                    candidate.blueprint = std::make_shared<Face>(face);
                    fill.groups[face.identity].push_back(fill.faces.size());
                    fill.faces.push_back(std::move(candidate));
                }
            }
        }
        return fill;
    }

    void Runtime::Visibility()
    {
        using namespace MGS1FrameVisibility;
        const auto draws = Parse(frame->canonical, frame->auxiliary, static_cast<unsigned>(frame->baseline.size()));
        std::map<unsigned, bool> culled;
        std::multimap<unsigned, Insertion> insertions;
        struct Proposal
        {
            const Sample *sample;
            std::vector<size_t> indices;
            std::vector<std::pair<unsigned, Insertion>> passes;
        };
        std::map<FaceIdentity, Proposal> proposals;
        frame->restoredFaces = frame->culledFaces = frame->rejectedCandidates = 0;
        frame->restoredIdentities.clear();
        frame->restoredBindings.clear();
        const auto & current = history.back().faces;
        const auto & present = history.back().groups;
        std::set<uint32_t> nativePanoramas;
        auto panoramaFill = PanoramaFill(current, nativePanoramas);
        const auto retainPanorama = [&](uint32_t root) {
            nativePanoramas.insert(root);
            for (auto & binding : frame->bindings) {
                if (binding.sources[0].key.root != root) {
                    continue;
                }
                std::copy_n(frame->baseline.begin() + binding.start, 6, frame->work.begin() + binding.start);
                culled.erase(binding.start);
                if (binding.projected) {
                    binding.projected = false;
                    --frame->interpolatedFaces;
                    ++frame->deferredFaces;
                    ++frame->deferrals[0];
                }
            }
            std::erase_if(proposals, [&](const auto & entry) { return entry.first.root == root; });
        };
        for (auto root : nativePanoramas) {
            retainPanorama(root);
        }
        std::map<State, size_t> states;
        std::vector<size_t> drawOwners;
        size_t draw = 0;
        for (size_t i = 0; i < current.size(); ++i) {
            const auto & face = current[i];
            const auto & binding = frame->bindings.at(i);
            while (draw < draws.size() && draws[draw].first + draws[draw].count <= binding.start) {
                ++draw;
            }
            if (draw == draws.size()) {
                throw std::logic_error("visibility face lost its draw owner");
            }
            states.emplace(face.state, draw);
            drawOwners.push_back(draw);
            if (binding.projected
                && !Visible(std::span<const M2_VertexGPU_MGS1, 4>(frame->work.data() + binding.start, 4), face.state,
                    face.culling)) {
                culled.emplace(binding.start, true);
                ++frame->culledFaces;
            }
        }
        const auto *sampleA = frame->paired ? &history.at(frame->sampleIndices[0]) : nullptr;
        const auto *sampleB = frame->paired ? &history.at(frame->sampleIndices[1]) : nullptr;
        const std::array<const Sample *, 3> sources = frame->phase == 0
            ? std::array<const Sample *, 3> { sampleA, sampleB, &panoramaFill }
            : std::array<const Sample *, 3> { sampleB, sampleA, &panoramaFill };
        std::map<const Sample *, size_t> offsets;
        size_t offset = 0;
        for (const auto *sample : sources) {
            if (!sample) {
                continue;
            }
            offsets.emplace(sample, offset);
            offset += sample->faces.size();
        }
        if (frame->paired && (frame->phase != 1 || frame->target != frame->current)) {
            for (const auto *sample : sources) {
                std::map<FaceIdentity, std::vector<size_t>> groups;
                for (const auto & [identity, indices] : sample->groups) {
                    if (nativePanoramas.contains(identity.root)) {
                        continue;
                    }
                    const auto live = present.find(identity);
                    const auto proposed = proposals.find(identity);
                    if (live == present.end()) {
                        if (proposed == proposals.end()) {
                            groups.emplace(identity, indices);
                        }
                        continue;
                    }
                    if (!ExtendsCoverage(*sample, indices, history.back(), live->second)) {
                        continue;
                    }
                    if (proposed != proposals.end()
                        && !ExtendsCoverage(*sample, indices, *proposed->second.sample, proposed->second.indices)) {
                        continue;
                    }
                    groups.emplace(identity, indices);
                }
                if (groups.empty()) {
                    continue;
                }
                struct Anchor
                {
                    unsigned vertex;
                    size_t command, index;
                };
                std::vector<std::optional<Anchor>> before(sample->faces.size()), after(sample->faces.size());
                std::map<State, Anchor> neighbors;
                const auto neighbor = [&](size_t index, bool following) -> std::optional<Anchor> {
                    const auto & face = sample->faces[index];
                    const auto found = present.find(face.identity);
                    if (found == present.end() || groups.contains(face.identity)) {
                        return {};
                    }
                    std::optional<Anchor> result;
                    for (auto candidate : found->second) {
                        const auto & live = current[candidate];
                        if (live.state != face.state) {
                            continue;
                        }
                        result =
                            Anchor { live.start + (following ? 6u : 0u), draws[drawOwners[candidate]].command, index };
                        if (!following) {
                            break;
                        }
                    }
                    return result;
                };
                for (size_t i = 0; i < sample->faces.size(); ++i) {
                    const auto & state = sample->faces[i].state;
                    if (const auto found = neighbors.find(state); found != neighbors.end()) {
                        before[i] = found->second;
                    }
                    if (const auto anchor = neighbor(i, true)) {
                        neighbors.insert_or_assign(state, *anchor);
                    }
                }
                neighbors.clear();
                for (size_t i = sample->faces.size(); i-- > 0;) {
                    const auto & state = sample->faces[i].state;
                    if (const auto found = neighbors.find(state); found != neighbors.end()) {
                        after[i] = found->second;
                    }
                    if (const auto anchor = neighbor(i, false)) {
                        neighbors.insert_or_assign(state, *anchor);
                    }
                }
                for (const auto & [identity, indices] : groups) {
                    const auto replacing = present.find(identity);
                    const auto live = latest->Resident(identity);
                    if (!live) {
                        ++frame->rejectedCandidates;
                        continue;
                    }
                    const auto & material = *live;
                    const auto & blueprint = sample->faces.at(indices.front()).blueprint;
                    const auto & parent =
                        blueprint ? *blueprint : sample->pose->faces.at(sample->pose->residentFaces.at(identity));
                    bool topology = parent.culling == material.culling;
                    for (unsigned v = 0; v < 4; ++v) {
                        topology = topology && parent.sources[v].key == material.sources[v].key;
                    }
                    if (!topology) {
                        ++frame->rejectedCandidates;
                        continue;
                    }
                    std::vector<std::pair<unsigned, Insertion>> group;
                    bool valid = true;
                    for (auto index : indices) {
                        const auto & face = sample->faces[index];
                        if (face.material != Material(material) || !states.contains(face.state)) {
                            valid = false;
                            break;
                        }
                        // Preserve the historical painter-order relation to a surviving face of this pass.
                        auto anchor = !after[index]                                       ? before[index]
                            : !before[index]                                              ? after[index]
                            : after[index]->index - index <= index - before[index]->index ? after[index]
                                                                                          : before[index];
                        if (!anchor && face.blueprint) {
                            const auto native = std::find_if(current.begin(), current.end(),
                                [&](const CachedFace & candidate) { return candidate.start == face.start; });
                            if (native != current.end()) {
                                const auto nativeIndex = static_cast<size_t>(native - current.begin());
                                anchor = Anchor { native->start, draws[drawOwners[nativeIndex]].command, nativeIndex };
                            }
                        }
                        if (!anchor && replacing != present.end()) {
                            for (auto liveIndex : replacing->second) {
                                if (current[liveIndex].state != face.state) {
                                    continue;
                                }
                                anchor =
                                    Anchor { current[liveIndex].start, draws[drawOwners[liveIndex]].command, index };
                                break;
                            }
                        }
                        if (!anchor) {
                            valid = false;
                            break;
                        }
                        std::array<M2_VertexGPU_MGS1, 6> output;
                        if (!ProjectCandidate(face, *sample->pose, renderPose ? &*renderPose : nullptr, output)) {
                            if (replacing != present.end()) {
                                valid = false;
                                break;
                            }
                            ++frame->rejectedCandidates;
                            continue;
                        }
                        if (Visible(
                                std::span<const M2_VertexGPU_MGS1, 4>(output.data(), 4), face.state, face.culling)) {
                            group.push_back(
                                { anchor->vertex, { anchor->command, output, index + offsets.at(sample) } });
                        }
                    }
                    if (!valid) {
                        ++frame->rejectedCandidates;
                        continue;
                    }
                    if (group.empty()) {
                        continue;
                    }
                    proposals.insert_or_assign(identity, Proposal { sample, indices, std::move(group) });
                }
            }
        }
        std::vector<unsigned> replacementCulls;
        auto length = static_cast<unsigned>(frame->baseline.size());
        std::map<size_t, unsigned> destinations;
        for (;;) {
            for (const auto first : replacementCulls) {
                culled.erase(first);
            }
            replacementCulls.clear();
            insertions.clear();
            frame->restoredIdentities.clear();
            size_t required = frame->baseline.size();
            bool retry = false;
            for (auto it = proposals.begin(); it != proposals.end();) {
                auto & [identity, proposal] = *it;
                const auto replacing = present.find(identity);
                const auto reused =
                    replacing == present.end() ? 0 : std::min(proposal.passes.size(), replacing->second.size());
                const auto appended = (proposal.passes.size() - reused) * 6;
                if (appended > frame->work.size() - required) {
                    ++frame->rejectedCandidates;
                    if (frame->current->panoramas.contains(identity.root)) {
                        retainPanorama(identity.root);
                        retry = true;
                        break;
                    }
                    it = proposals.erase(it);
                    continue;
                }
                required += appended;
                frame->restoredIdentities.insert(identity);
                if (replacing != present.end()) {
                    for (auto liveIndex : replacing->second) {
                        if (culled.emplace(current[liveIndex].start, true).second) {
                            replacementCulls.push_back(current[liveIndex].start);
                        }
                    }
                    for (size_t i = 0; i < reused; ++i) {
                        proposal.passes[i].second.reuse = current[replacing->second[i]].start;
                    }
                }
                for (const auto & [anchor, insertion] : proposal.passes) {
                    insertions.emplace(anchor, insertion);
                }
                ++it;
            }
            if (retry) {
                continue;
            }
            auto commands = Weave(frame->canonical, draws, culled, insertions, frame->work, length, &destinations);
            if (commands) {
                frame->commands = std::move(*commands);
                break;
            }
            ++frame->rejectedCandidates;
            if (!proposals.empty()) {
                const auto last = std::prev(proposals.end());
                if (frame->current->panoramas.contains(last->first.root)) {
                    retainPanorama(last->first.root);
                } else {
                    proposals.erase(last);
                }
                continue;
            }
            // Splitting native draw ranges can itself exhaust the command allocation.
            culled.clear();
            commands = Weave(frame->canonical, draws, culled, {}, frame->work, length, &destinations);
            if (!commands) {
                throw std::logic_error("native visibility stream exceeds its verified allocation");
            }
            frame->commands = std::move(*commands);
            break;
        }
        frame->culledFaces = static_cast<unsigned>(culled.size());
        for (const auto & [order, first] : destinations) {
            const Sample *selected = nullptr;
            size_t index = order;
            for (const auto *candidate : sources) {
                if (index < candidate->faces.size()) {
                    selected = candidate;
                    break;
                }
                index -= candidate->faces.size();
            }
            if (!selected) {
                throw std::logic_error("visibility source index exceeds its retained samples");
            }
            const auto & source = *selected;
            const auto & face = source.faces.at(index);
            if (!frame->restoredBindings
                    .emplace(first, RestoredBinding { source.pose, face.address, face.vertices, face.blueprint })
                    .second) {
                throw std::logic_error("visibility replacements share a native vertex destination");
            }
        }
        frame->restoredFaces = static_cast<unsigned>(insertions.size());
        frame->commandHeader = { frame->commands.data(), frame->commands.size(),
            static_cast<unsigned>(frame->commands.size()) };
        frame->auxiliaryHeader = { frame->auxiliary.data(), frame->auxiliary.capacity(),
            static_cast<unsigned>(frame->auxiliary.size()) };
        frame->vertexHeader = { frame->work.data(), frame->work.size(), length };
        frame->replay = frame->scene;
        frame->replay.CommandBuffer = &frame->commandHeader;
        frame->replay.AuxiliaryBuffer = &frame->auxiliaryHeader;
        frame->replay.VertexBuffer = &frame->vertexHeader;
        frame->replay.BatchStartVertex = length;
    }

    Frame & Runtime::Output()
    {
        if (!frame) {
            throw std::logic_error("no render-owned output frame");
        }
        return *frame;
    }

    void Runtime::Commit(M2_SceneGPU_MGS1 & scene)
    {
        Validate(scene.CommandBuffer);
        Validate(scene.AuxiliaryBuffer);
        if (scene.VertexBuffer->Length != frame->baseline.size() || scene.BatchStartVertex != scene.VertexBuffer->Length
            || !scene.CommandBuffer->Length) {
            throw std::runtime_error("canonical scene was not captured after flush and before HAL consumption");
        }
        const auto *commands = static_cast<const unsigned *>(scene.CommandBuffer->Data);
        const auto *auxiliary = static_cast<const unsigned *>(scene.AuxiliaryBuffer->Data);
        frame->commands.reserve(scene.CommandBuffer->Capacity);
        frame->auxiliary.reserve(scene.AuxiliaryBuffer->Capacity);
        frame->canonical.assign(commands, commands + scene.CommandBuffer->Length);
        frame->auxiliary.assign(auxiliary, auxiliary + scene.AuxiliaryBuffer->Length);
        frame->scene = scene;
        frame->committed = true;
        CacheFaces();
        Visibility();
    }
} // namespace MGS1FrameInterpolation

#include "m2fix.h"
#include "mgs1_render_capture.h"
#include "mgs1_session_state.h"
#include "m2/psx.h"
#include <memory>
#include <mutex>
#include <map>

#ifdef _WIN64
#include "mgs1_render_capture_source.h"
#include "mgs1_freecam_camera.h"
#include "mgs1_pal60.h"
#include "ketchup_output.h"
#include "ketchup_native_bindings_mgs1_division.h"
#include "psx.h"
#include "mgs1_frame_interpolation.h"
#include "mgs1_frame_timing.h"
#include "mgs1_primitive_precision.h"
#include "mgs1_hud.h"
#include "mgs1_dither.h"
#include <chrono>
#include <memory>
#include <mutex>

#endif

namespace
{
    using Session = MGS1SessionState;
    using MGS1Session::Find;

#ifdef _WIN64
    using Json = nlohmann::json;
    using MGS1RenderCaptureSource::Status;
    constexpr unsigned PoseLimit = 8, SceneLimit = 16, PolygonLimit = 8192;
#endif

    bool Installed = false;

#ifdef _WIN64
    bool ProjectionInstalled = false;
    bool QueueObserverInstalled = false;
    bool VertexObserversInstalled = false;
    void *QueueWriterAddress = nullptr;
    uintptr_t WordWriterAddress = 0;
    uintptr_t PolygonAddress = 0;
    uintptr_t LineAddress = 0;
    std::array<std::pair<uintptr_t, uintptr_t>, 11> NativeDivisionSlots {};

    struct DivisionScope
    {
        std::shared_ptr<Session> capture;
        uint32_t table;
        MGS1FramePose::Division division;
        DivisionScope *previous;
    };
    thread_local DivisionScope *CurrentDivision = nullptr;

    struct TransferScope
    {
        std::shared_ptr<Session> capture;
        MGS1RenderCaptureSource::Window source;
        TransferScope *previous;
    };
    thread_local TransferScope *CurrentTransfer = nullptr;
    thread_local std::weak_ptr<Session> ProjectionCapture;

    struct SubmissionScope
    {
        Session & capture;
        M2_EmuGPU_MGS1 & gpu;
        MGS1FrameInterpolation::Mode mode;
        SubmissionScope *previous;
        bool committed = false;
        int64_t commitHostTime = 0;
        std::exception_ptr error;
        SubmissionScope(
            Session & capture, M2_EmuGPU_MGS1 & gpu, MGS1FrameInterpolation::Mode mode, SubmissionScope *previous)
            : capture(capture), gpu(gpu), mode(mode), previous(previous)
        {}
        ~SubmissionScope();
    };
    thread_local SubmissionScope *CurrentSubmission = nullptr;
    SubmissionScope::~SubmissionScope()
    {
        CurrentSubmission = previous;
    }

    auto & Hooks()
    {
        static auto & hooks = M2Hook::GetInstance("mgs1_render_capture", GetModuleHandleW(nullptr));
        return hooks;
    }

    void Fail(Session & capture, const std::exception & error)
    {
        capture.diagnostics.recording = false;
        capture.diagnostics.available = false;
        spdlog::error("[MGS 1] [Render] Capture disabled: {}.", error.what());
    }

    void FPSFail(Session & capture, const std::exception & error)
    {
        capture.fpsError = error.what();
        capture.fps.Disable();
        spdlog::error("[MGS 1] [FPS] 60 FPS mode disabled: {}. The game runs at its original frame rate.", error.what());
    }

    void PrecisionFail(Session & capture, const std::exception & error)
    {
        capture.precisionAvailable = capture.precisionOwned = false;
        capture.precise.clear();
        capture.witnesses.Clear();
        spdlog::error("[MGS 1] [PGXP] High-precision world polygons disabled: {}.", error.what());
    }

    bool PrecisionActive(const Session & capture)
    {
        return capture.precisionAvailable && capture.precisionOwned && !capture.rendererStopped
            && capture.machine->DipSwitch.HighP && !capture.machine->DipSwitch.MovieNo;
    }

    void ProjectNative(M2_EmuCoprocGTE *gte, int count)
    {
        Hooks().Invoke<void>(ProjectNative, gte, count);
        const auto capture = ProjectionCapture.lock();
        if (!capture || !PrecisionActive(*capture)) {
            return;
        }
        std::lock_guard lock(capture->mutex);
        try {
            if (capture->cpu->CoprocGTE != gte || capture->projectionUnit != 3) {
                throw std::runtime_error("native primitive projection changed GTE owners");
            }
            const auto geometry = PSX::GetScreenGeometry();
            const auto scale = !M2Config::bInternalWidescreen ? MGS1PrimitivePrecision::Scale {}
                : geometry.Mode == 3 ? MGS1PrimitivePrecision::Scale { geometry.ScaleY, geometry.ScaleX }
                : geometry.Mode == 7 ? MGS1PrimitivePrecision::Scale { 3, 4 }
                                     : MGS1PrimitivePrecision::Scale {};
            capture->witnesses.Observe(*gte, static_cast<unsigned>(count), scale);
        }
        catch (const std::exception & error) {
            PrecisionFail(*capture, error);
        }
    }

    void ObserveRendererState(Session & capture)
    {
        if ((!capture.fps.Enabled() && !capture.precisionAvailable) || !capture.stopAddress) {
            return;
        }
        if (capture.cpu->BufferDRAM != capture.ram || capture.cpu->SizeDRAM != capture.ramSize) {
            throw std::runtime_error("packet storage RAM owner changed");
        }
        const auto stopped =
            MGS1FramePose::Memory(std::span(capture.ram, capture.ramSize)).Read<uint32_t>(*capture.stopAddress);
        if (stopped > 1) {
            throw std::runtime_error("invalid guest renderer stop flag");
        }
        if (stopped || capture.rendererStopped != (stopped != 0)) {
            capture.precise.clear();
            capture.witnesses.Clear();
            capture.precisionOwned = false;
        }
        capture.rendererStopped = stopped != 0;
        if (!capture.fps.RendererState(stopped)) {
            return;
        }
        capture.divisions.clear();
        if (stopped) {
            capture.poseOwned = false;
        }
        spdlog::debug(
            "[MGS 1] [FPS] Guest renderer {}; packet ownership retired at VBlank {}; waiting for a fresh pose.",
            stopped ? "stopped" : "restarted", capture.tick);
    }

    void RetireVertices(M2_BufferGPU_MGS1 *vertices, unsigned length, const char *boundary)
    {
        auto retire = [&](Session & capture) {
            try {
                if (capture.fps.RetireVertices(*vertices, length)) {
                    spdlog::debug(
                        "[MGS 1] [FPS] {} retired pending model vertices at VBlank {}; waiting for a fresh pose.",
                        boundary, capture.tick);
                }
            }
            catch (const std::exception & error) {
                FPSFail(capture, error);
            }
        };
        const auto *scope = CurrentSubmission;
        if (scope && scope->gpu.Scene && scope->gpu.Scene->VertexBuffer == vertices) {
            retire(scope->capture);
            return;
        }
        const auto capture = MGS1Session::FindIf(
            [](const M2_EmuPSX & machine, const void *buffer) {
                const auto *gpu = reinterpret_cast<const M2_EmuGPU_MGS1 *>(machine.DevGPU);
                return gpu && gpu->Scene && gpu->Scene->VertexBuffer == buffer;
            },
            vertices);
        if (!capture) {
            return;
        }
        std::lock_guard lock(capture->mutex);
        retire(*capture);
    }

    void ObserveVertexReset(safetyhook::Context & context)
    {
        RetireVertices(reinterpret_cast<M2_BufferGPU_MGS1 *>(context.rax), 0, "Native scene reset");
    }

    void ObserveVertexRewind(safetyhook::Context & context)
    {
        RetireVertices(reinterpret_cast<M2_BufferGPU_MGS1 *>(context.rcx), static_cast<unsigned>(context.rax),
            "Native rectangle rewind");
    }

    int64_t RTCUpdate(M2_EmuRTC *rtc)
    {
        const auto capture = rtc && rtc->DevR3000 && rtc->DevR3000->Bus ? Find(rtc->DevR3000->Bus->Machine) : nullptr;
        if (capture) {
            std::lock_guard lock(capture->mutex);
            if (capture->diagnostics.available || capture->fps.Enabled()) {
                if (capture->machine->DevRTC != rtc || capture->cpu != rtc->DevR3000
                    || capture->machine->DevGPU != rtc->DevGPU) {
                    const std::runtime_error error("emulated VBlank clock changed machine owners");
                    if (capture->fps.Enabled()) {
                        FPSFail(*capture, error);
                    }
                    if (capture->precisionAvailable) {
                        PrecisionFail(*capture, error);
                    }
                    Fail(*capture, error);
                } else {
                    // This native call raises VBlank, submits the GPU, then runs 263 guest scanlines.
                    capture->fps.Tick(++capture->tick);
                }
            }
        }
        return Hooks().Invoke<int64_t>(RTCUpdate, rtc);
    }

    template<size_t Slot>
    int64_t NativeDivide(M2_EmuR3000 *cpu, unsigned rvector)
    {
        const auto capture = cpu && cpu->Bus ? Find(cpu->Bus->Machine) : nullptr;
        DivisionScope scope { capture, 0, {}, CurrentDivision };
        bool active = false;
        if (capture) {
            std::lock_guard lock(capture->mutex);
            if (capture->diagnostics.recording || capture->fps.Enabled()) {
                try {
                    if (capture->cpu != cpu || capture->ram != cpu->BufferDRAM || capture->ramSize != cpu->SizeDRAM) {
                        throw std::runtime_error("native subdivision RAM owner changed");
                    }
                    if (rvector < 0x1F800038 || rvector - 0x1F800038 > 0x2D0 - 92 || (rvector - 0x1F800038) % 20) {
                        throw std::runtime_error("native subdivision vector is outside its verified array");
                    }
                    const auto vertices = std::span(
                        reinterpret_cast<const unsigned char *>(NativeDivisionSlots[Slot].second), size_t { 0x2D0 });
                    MGS1FramePose::Memory native(vertices);
                    constexpr std::array<unsigned, 4> offsets { 0, 20, 60, 80 };
                    for (unsigned i = 0; i < 4; ++i) {
                        scope.division.local[i] =
                            native.Read<std::array<int32_t, 3>>(rvector - 0x1F800038 + offsets[i]);
                    }
                    scope.division.parent = (cpu->Read32(cpu, 0x1F80001C) & 0x1FFFFFFF) + 4;
                    scope.table = cpu->Read32(cpu, 0x1F800000) & 0x1FFFFFFF;
                    if (++capture->nativeDivisionCalls == 1 && capture->fps.Enabled()) {
                        spdlog::debug("[MGS 1] [FPS] High-precision subdivision ownership active.");
                    }
                    active = true;
                }
                catch (const std::exception & error) {
                    if (capture->fps.Enabled()) {
                        FPSFail(*capture, error);
                    }
                    if (capture->diagnostics.recording) {
                        Fail(*capture, error);
                    }
                }
            }
        }
        if (active) {
            CurrentDivision = &scope;
        }
        struct Restore
        {
            DivisionScope *previous;
            ~Restore() { CurrentDivision = previous; }
        } restore { scope.previous };
        return Hooks().Invoke<int64_t>(NativeDivide<Slot>, cpu, rvector);
    }

    template<size_t... Slots>
    bool InstallNativeDivisions(std::index_sequence<Slots...>)
    {
        try {
            const auto bindings =
                Ketchup::NativeBindings::Observe(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)),
                    Ketchup::NativeBindings::Profiles::MGS1Division::profile);
            const auto owners = bindings->Owners(0x1BCA880, 0x2D0);
            if (owners.size() > NativeDivisionSlots.size()) {
                throw std::runtime_error("native subdivision family exceeds the available callback slots");
            }
            std::copy(owners.begin(), owners.end(), NativeDivisionSlots.begin());
            if (owners.size() != NativeDivisionSlots.size()) {
                spdlog::warn(
                    "[MGS 1] [Render] Only {} subdivision routines were recognized; the rest use the game's original rendering.",
                    owners.size());
            }
            return ((Slots >= owners.size()
                        || Hooks().Hook(reinterpret_cast<void *>(NativeDivisionSlots[Slots].first), NativeDivide<Slots>,
                            "[MGS 1] [Render] Native subdivision producer"))
                && ...);
        }
        catch (const std::runtime_error & error) {
            spdlog::debug("[MGS 1] [Render] Native subdivision ownership unavailable: {}.", error.what());
        }
        catch (const std::logic_error & error) {
            spdlog::debug("[MGS 1] [Render] Native subdivision ownership unavailable: {}.", error.what());
        }
        catch (const std::bad_alloc & error) {
            spdlog::debug("[MGS 1] [Render] Native subdivision ownership unavailable: {}.", error.what());
        }
        return false;
    }

    void ObserveQueue(M2_EmuR3000 *cpu, unsigned address)
    {
        if (!cpu || !cpu->Bus) {
            return;
        }
        address &= 0x1FFFFFFF;
        if (address >= cpu->SizeDRAM) {
            return;
        }
        const auto capture = Find(cpu->Bus->Machine);
        if (!capture
            || (address != capture->pipeline.channel + 0x54 && address != capture->pipeline.channel + 0x56
                && capture->stopAddress != address)) {
            return;
        }
        std::lock_guard lock(capture->mutex);
        if (!capture->fps.Enabled() && !capture->precisionAvailable) {
            return;
        }
        try {
            if (capture->cpu != cpu || capture->ram != cpu->BufferDRAM || capture->ramSize != cpu->SizeDRAM) {
                throw std::runtime_error("render queue RAM owner changed");
            }
            if (capture->stopAddress == address) {
                ObserveRendererState(*capture);
                return;
            }
            capture->precise.clear();
            capture->witnesses.Clear();
            capture->precisionOwned = false;
            if (capture->fps.QueueChanged(std::span(capture->ram, capture->ramSize), capture->pipeline.channel)
                && ++capture->queueWrites == 1) {
                spdlog::debug("[MGS 1] [FPS] Model/primitive queue lifetime tracking active.");
            }
        }
        catch (const std::exception & error) {
            if (capture->fps.Enabled()) {
                FPSFail(*capture, error);
            }
            if (capture->precisionAvailable) {
                PrecisionFail(*capture, error);
            }
        }
    }

    void ObserveQueueStore(safetyhook::Context & ctx)
    {
        // Mapped SH bypasses Write16; this join precedes Step.
        auto *cpu = reinterpret_cast<M2_EmuR3000 *>(ctx.rbx);
        ObserveQueue(cpu, MGS1FrameInterpolation::StoreAddress(*cpu));
    }

    void Write16(M2_EmuR3000 *cpu, unsigned address, unsigned short value)
    {
        Hooks().Invoke<void>(Write16, cpu, address, value);
        ObserveQueue(cpu, address);
    }

    bool InstallQueueWriter(M2_EmuR3000 *cpu)
    {
        const auto address = reinterpret_cast<void *>(cpu->Write16);
        if (!address) {
            spdlog::debug("[MGS 1] [FPS] CPU.Write16 callback is unavailable.");
            return false;
        }
        if (QueueWriterAddress) {
            if (QueueWriterAddress == address) {
                return true;
            }
            spdlog::debug("[MGS 1] [FPS] CPU.Write16 implementation changed ownership.");
            return false;
        }
        if (!Hooks().Hook(address, Write16, "[MGS 1] [FPS] CPU.Write16 queue writes")) {
            return false;
        }
        QueueWriterAddress = address;
        return true;
    }

    void Write32(M2_EmuR3000 *cpu, unsigned address, unsigned value)
    {
        Hooks().Invoke<void>(Write32, cpu, address, value);
        if (!cpu || !cpu->Bus) {
            return;
        }
        address &= 0x1FFFFFFF;
        ObserveQueue(cpu, address);
        const auto *scope = CurrentDivision && CurrentDivision->capture->cpu == cpu ? CurrentDivision : nullptr;
        if (scope) {
            if (address < scope->table || address - scope->table >= 1024 || (address & 3)) {
                return;
            }
        } else {
            if ((cpu->Reg[16] & 0xFFFFFC03) != 0x1F800000
                || (address != (cpu->Reg[2] & 0x1FFFFFFF) && address != (cpu->Reg[7] & 0x1FFFFFFF))) {
                return;
            }
        }
        const auto capture = scope ? scope->capture : Find(cpu->Bus->Machine);
        if (!capture
            || (!scope
                && (!capture->divisionWriter
                    || (!capture->divisionWriter->Contains(cpu->PC0)
                        && !capture->divisionWriter->Contains(cpu->PC1))))) {
            return;
        }
        std::lock_guard lock(capture->mutex);
        if (!capture->diagnostics.recording && !capture->fps.Enabled()) {
            return;
        }
        try {
            if (capture->cpu != cpu || capture->ram != cpu->BufferDRAM || capture->ramSize != cpu->SizeDRAM) {
                throw std::runtime_error("subdivision RAM owner changed");
            }
            const auto packet = scope ? value & 0xFFFFFF : address;
            if (packet > capture->ramSize || capture->ramSize - packet < 52) {
                throw std::runtime_error("subdivision packet extends outside guest RAM");
            }
            const MGS1FramePose::Memory ram(std::span(capture->ram, capture->ramSize));
            if (ram.Read<uint32_t>(address) != value || (!scope && cpu->Reg[16] > 0x1F800400 - 86)) {
                throw std::runtime_error("subdivision store or scratch vertex range was not verified");
            }
            if ((ram.Read<uint32_t>(packet + 4) >> 24 & 0xFC) != 0x3C) {
                throw std::runtime_error("subdivision writer did not publish a GT4 packet");
            }
            auto division = scope
                ? scope->division
                : MGS1FramePose::Division { packet + 4, (cpu->Read32(cpu, 0x1F80001C) & 0x1FFFFFFF) + 4, {} };
            division.address = packet + 4;
            constexpr std::array<unsigned, 4> offsets { 0, 20, 60, 80 };
            if (!scope) {
                for (unsigned i = 0; i < 4; ++i) {
                    for (unsigned axis = 0; axis < 3; ++axis) {
                        division.local[i][axis] =
                            int32_t(static_cast<int16_t>(cpu->Read16(cpu, cpu->Reg[16] + offsets[i] + axis * 2))) * 16;
                    }
                }
            }
            if (capture->divisions.size() >= PolygonLimit && !capture->divisions.contains(division.address)) {
                throw std::runtime_error("subdivision source census exceeded its bounded packet budget");
            }
            capture->divisions.insert_or_assign(division.address, division);
            if (scope) {
                ++capture->nativeDivisionPublications;
            }
        }
        catch (const std::exception & error) {
            if (capture->fps.Enabled()) {
                FPSFail(*capture, error);
            }
            if (capture->diagnostics.recording) {
                Fail(*capture, error);
            }
        }
    }

    void Save(const Session & capture, const std::string & name, const void *data, size_t bytes)
    {
        Ketchup::WriteNewFile(capture.diagnostics.directory / name,
            std::span(static_cast<const unsigned char *>(data), bytes),
            [](DWORD error) { spdlog::error("[MGS 1] [Render] Could not delete an incomplete capture file (Windows error {}).", error); });
    }

    void SaveBuffer(const Session & capture, const std::string & name, const M2_BufferGPU_MGS1 *buffer, unsigned stride)
    {
        if (!buffer || !buffer->Data || buffer->Length > buffer->Capacity || buffer->Capacity > 20000) {
            throw std::runtime_error("native scene buffer is outside its verified allocation");
        }
        Save(capture, name, buffer->Data, size_t { buffer->Length } * stride);
    }

    void SaveTiming(const Session & capture)
    {
        const auto document = capture.timings.Document(capture.fps.Enabled(), capture.fpsError,
            capture.machine->DevRTC->SourceStep, M2Config::bRenderCapture, M2Config::bHUDCapture);
        const auto path = std::filesystem::path(Hooks().ModulePath()).parent_path()
            / fmt::format("MGSM2Fix-timing-{}-{}.json", GetCurrentProcessId(), GetTickCount64());
        const auto text = document.dump(2);
        Ketchup::WriteNewFile(path, std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()),
            [](DWORD error) { spdlog::error("[MGS 1] [FPS] Could not delete an incomplete timing file (Windows error {}).", error); });
        spdlog::info("[MGS 1] [FPS] Timing capture saved to {}.", path.string());
        spdlog::debug("[MGS 1] [FPS] Timing capture holds {} preceding submissions.", capture.timings.Size());
    }

    void RecordTiming(
        Session & capture, MGS1FrameInterpolation::Mode mode, MGS1FrameTiming::HostWork host, bool detailedCapture)
    {
        MGS1FrameTiming::Row row;
        row.tick = capture.tick;
        row.mode = mode;
        row.units = capture.renderUnits;
        row.reason = capture.fps.Reason();
        row.guest = capture.clockState;
        row.host = host;
        row.host.pose = std::exchange(capture.poseHostTime, 0);
        row.host.poseCalls = std::exchange(capture.poseCalls, 0);
        row.detailedCapture = detailedCapture;
        row.time =
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count();
        if (mode != MGS1FrameInterpolation::Mode::Original) {
            row.SetFrame(capture.fps.Output());
        }
        capture.timings.Record(row);
    }

    void Finish(Session & capture, const char *partial = nullptr)
    {
        if (!partial && (capture.diagnostics.poses < PoseLimit || capture.diagnostics.scenes < SceneLimit)) {
            return;
        }
        const Json document { { "version", 1 }, { "kind", "render-ownership-capture" }, { "simulation_changed", false },
            { "interpolation_enabled", capture.fps.Enabled() }, { "interpolation_error", capture.fpsError },
            { "queue_lifetime_writes", capture.queueWrites },
            { "native_queue_writer_bound",
                QueueWriterAddress && QueueWriterAddress == reinterpret_cast<void *>(capture.cpu->Write16) },
            { "native_division_calls", capture.nativeDivisionCalls },
            { "native_division_publications", capture.nativeDivisionPublications }, { "ram_size", capture.ramSize },
            { "render_begin", capture.pipeline.begin }, { "render_end", capture.pipeline.end },
            { "channel", capture.pipeline.channel }, { "poses", capture.diagnostics.poses },
            { "scenes", capture.diagnostics.scenes }, { "polygons", capture.diagnostics.polygons },
            { "partial", partial != nullptr }, { "capture_error", partial ? partial : "" },
            { "source_statuses",
                { { "exact", 0 }, { "rewritten", 1 }, { "no_history", 2 }, { "invalid_length", 3 },
                    { "non_contiguous", 4 } } },
            { "events", std::move(capture.diagnostics.events) } };
        const auto text = document.dump(2);
        Save(capture, "capture.json", text.data(), text.size());
        capture.diagnostics.recording = false;
        if (partial) {
            spdlog::warn(
                "[MGS 1] [Render] Capture stopped early; partial capture saved to {} ({}).", capture.diagnostics.directory.string(), partial);
        } else {
            spdlog::info("[MGS 1] [Render] Capture saved to {}.", capture.diagnostics.directory.string());
        }
    }

    void Arm(Session & capture)
    {
        capture.diagnostics.directory = std::filesystem::path(Hooks().ModulePath()).parent_path()
            / fmt::format("MGSM2Fix-render-{}-{}", GetCurrentProcessId(), GetTickCount64());
        if (!std::filesystem::create_directory(capture.diagnostics.directory)) {
            throw std::runtime_error("render capture directory already exists");
        }
        capture.diagnostics.poses = capture.diagnostics.scenes = capture.diagnostics.polygons = 0;
        capture.diagnostics.sequence = 0;
        capture.diagnostics.events = Json::array();
        capture.diagnostics.recording = true;
        spdlog::info("[MGS 1] [Render] Capture started; the game may briefly stutter while saving.");
        spdlog::debug("[MGS 1] [Render] Capturing eight poses and sixteen submissions.");
    }

    void Transfer(M2_EmuDMAC *dma, int channel)
    {
        TransferScope scope { nullptr, {}, CurrentTransfer };
        if (channel == 2 && dma && dma->Bus && dma->Regs[10] == 0x01000401) {
            scope.capture = Find(dma->Bus->Machine);
            if (const auto capture = scope.capture) {
                std::lock_guard lock(capture->mutex);
                // Reconfirm packet-heap ownership before any DMA address is classified.
                try {
                    ObserveRendererState(*capture);
                }
                catch (const std::exception & error) {
                    if (capture->fps.Enabled()) {
                        FPSFail(*capture, error);
                    }
                    if (capture->precisionAvailable) {
                        PrecisionFail(*capture, error);
                    }
                }
                if (!capture->diagnostics.recording && !capture->fps.Enabled() && !PrecisionActive(*capture)) {
                    scope.capture.reset();
                }
            }
        }
        CurrentTransfer = &scope;
        struct Restore
        {
            TransferScope *previous;
            ~Restore() { CurrentTransfer = previous; }
        } restore { scope.previous };
        Hooks().Invoke<void>(Transfer, dma, channel);
    }

    unsigned Read32(M2_EmuPSX *machine, unsigned address)
    {
        const auto value = Hooks().Invoke<unsigned>(Read32, machine, address);
        if (CurrentTransfer && CurrentTransfer->capture && CurrentTransfer->capture->machine == machine) {
            auto & capture = *CurrentTransfer->capture;
            if (!(address & 3) && address <= capture.ramSize && capture.ramSize - address >= 4) {
                CurrentTransfer->source.Read(address, value);
            } else {
                CurrentTransfer->source.Reset();
            }
        }
        return value;
    }

    template<class Function>
    int64_t CapturePrimitive(M2_EmuGPU_MGS1 *gpu, const unsigned *packet, Function && emit)
    {
        const auto capture = CurrentTransfer ? CurrentTransfer->capture : nullptr;
        const auto *before = gpu->Scene ? gpu->Scene->VertexBuffer : nullptr;
        const auto first = before ? before->Length : 0;
        const auto count = gpu->FIFOWritePosition;
        std::array<unsigned, 16> fifo {};
        MGS1RenderCaptureSource::Match source { Status::NoHistory };
        if (capture && count && count <= fifo.size()) {
            std::copy_n(packet, count, fifo.begin());
            source = CurrentTransfer->source.Find(std::span(fifo).first(count));
        }
        const auto result = emit();
        if (!capture) {
            return result;
        }
        std::lock_guard lock(capture->mutex);
        if (PrecisionActive(*capture) && capture->precise.contains(source.address)) {
            try {
                auto *vertices = gpu->Scene ? gpu->Scene->VertexBuffer : nullptr;
                if (static_cast<void *>(capture->machine->DevGPU) != gpu || !vertices || vertices != before
                    || !vertices->Data || first > vertices->Length || vertices->Length > vertices->Capacity
                    || vertices->Capacity > 20000 || count != 9) {
                    throw std::runtime_error("world FT4 emission changed native buffer owners or packet layout");
                }
                if (MGS1PrimitivePrecision::Apply(capture->precise, source, std::span(fifo).first(count),
                        std::span(static_cast<M2_VertexGPU_MGS1 *>(vertices->Data), vertices->Length).subspan(first),
                        true)
                    && !capture->precisionReported) {
                    capture->precisionReported = true;
                    spdlog::debug("[MGS 1] [PGXP] Native world FT4 projection precision active.");
                }
            }
            catch (const std::exception & error) {
                PrecisionFail(*capture, error);
            }
        }
        if (capture->fps.Enabled()) {
            try {
                const auto *vertices = gpu->Scene ? gpu->Scene->VertexBuffer : nullptr;
                if (static_cast<void *>(capture->machine->DevGPU) != gpu || !vertices || vertices != before) {
                    throw std::runtime_error("native model buffer changed owners");
                }
                capture->fps.Polygon(source, count, *vertices, first);
            }
            catch (const std::exception & error) {
                FPSFail(*capture, error);
            }
        }
        if (!capture->diagnostics.recording) {
            return result;
        }
        try {
            if (static_cast<void *>(capture->machine->DevGPU) != gpu) {
                throw std::runtime_error("DMA polygon GPU does not belong to its source machine");
            }
            const auto *vertices = gpu->Scene ? gpu->Scene->VertexBuffer : nullptr;
            if (!vertices || vertices != before || !vertices->Data || first > vertices->Length
                || vertices->Length > vertices->Capacity || vertices->Capacity > 20000) {
                throw std::runtime_error("polygon output changed native buffer ownership");
            }
            if (!count || count > fifo.size()) {
                throw std::runtime_error("polygon FIFO length is outside the verified sixteen-word bound");
            }
            if (capture->diagnostics.polygons == PolygonLimit) {
                Finish(*capture, "polygon capture reached its bounded event budget");
                return result;
            }

            Json positions = Json::array();
            const auto *data = static_cast<const M2_VertexGPU_MGS1 *>(vertices->Data);
            for (unsigned index = first; index < vertices->Length; ++index) {
                positions.push_back({ data[index].X, data[index].Y, data[index].Perspective });
            }
            capture->diagnostics.events.push_back({ { "sequence", ++capture->diagnostics.sequence },
                { "kind", "polygon" }, { "pose", capture->diagnostics.poses }, { "scene", capture->diagnostics.scenes },
                { "source_status", static_cast<unsigned>(source.status) }, { "source_address", source.address },
                { "source_fifo", std::vector<unsigned>(source.words.begin(), source.words.begin() + count) },
                { "fifo", std::vector<unsigned>(fifo.begin(), fifo.begin() + count) }, { "first_vertex", first },
                { "positions", std::move(positions) } });
            ++capture->diagnostics.polygons;
        }
        catch (const std::exception & error) {
            Fail(*capture, error);
        }
        return result;
    }

    int64_t EmitPolygon(M2_EmuGPU_MGS1 *gpu, const unsigned *packet)
    {
        return CapturePrimitive(gpu, packet, [&] {
            return MGS1Dither::WithPrimitive(
                gpu, packet, [&] { return Hooks().Invoke<int64_t>(EmitPolygon, gpu, packet); });
        });
    }

    int64_t EmitLine(M2_EmuGPU_MGS1 *gpu, const unsigned *packet)
    {
        return CapturePrimitive(gpu, packet, [&] {
            return MGS1Dither::WithPrimitive(
                gpu, packet, [&] { return Hooks().Invoke<int64_t>(EmitLine, gpu, packet); });
        });
    }

    int64_t EmitRectangle(M2_EmuGPU_MGS1 *gpu, const unsigned *packet)
    {
        return CapturePrimitive(gpu, packet, [&] { return Hooks().Invoke<int64_t>(EmitRectangle, gpu, packet); });
    }

    int64_t Submit(M2_EmuGPU_MGS1 *gpu, void **storage, unsigned *framebuffer)
    {
        const auto capture =
            MGS1Session::FindIf([](const M2_EmuPSX & machine,
                                    const void *device) { return static_cast<const void *>(machine.DevGPU) == device; },
                gpu);
        if (!capture) {
            return Hooks().Invoke<int64_t>(Submit, gpu, storage, framebuffer);
        }
        std::lock_guard lock(capture->mutex);
        const auto started = MGS1FrameTiming::Clock::now();
        const bool detailedCapture = capture->diagnostics.recording;
        MGS1FrameTiming::HostWork host;
        using MGS1FrameInterpolation::Mode;
        Mode mode = Mode::Original;
        std::optional<MGS1FrameInterpolation::BorrowedScene> borrow;
        double phase = 1;
        if (capture->fps.Enabled()) {
            MGS1FrameTiming::Scope prepareTime(host.prepare);
            try {
                if (capture->machine->DipSwitch.MovieNo) {
                    capture->fps.Begin(0, true);
                }
                mode = capture->fps.Prepare(*gpu);
                if (mode != Mode::Original) {
                    auto & frame = capture->fps.Output();
                    if (mode == Mode::NewFrame) {
                        frame.tags = MGS1HUD::CopyTags(gpu->Scene->VertexBuffer);
                    }
                    phase = frame.phase;
                    borrow.emplace(*gpu, frame, mode);
                    MGS1HUD::BindTags(*gpu->Scene->VertexBuffer, frame.tags);
                }
            }
            catch (const std::exception & error) {
                borrow.reset();
                FPSFail(*capture, error);
                mode = Mode::Original;
            }
        }
        SubmissionScope submission { *capture, *gpu, mode, CurrentSubmission };
        CurrentSubmission = &submission;
        int64_t result;
        {
            MGS1FrameTiming::Scope nativeTime(host.nativeSubmit);
            result = Hooks().Invoke<int64_t>(Submit, gpu, storage, framebuffer);
        }
        if (borrow) {
            borrow->Submitted();
        }
        if (mode != Mode::Original && (submission.error || (mode == Mode::NewFrame && !submission.committed))) {
            try {
                if (submission.error) {
                    std::rethrow_exception(submission.error);
                }
                throw std::runtime_error("canonical scene did not reach the validated HAL submission hook");
            }
            catch (const std::exception & error) {
                borrow.reset();
                FPSFail(*capture, error);
                mode = Mode::Original;
            }
        }
        if (mode == Mode::Intermediate && !capture->fpsReported) {
            capture->fpsReported = true;
            spdlog::debug(
                "[MGS 1] [FPS] Render-owned intermediate frame submitted; actors and media clocks remain unchanged.");
        }
        if (M2Config::iRenderFPS == 60) {
            host.commit = submission.commitHostTime;
            host.submitWork = MGS1FrameTiming::Elapsed(started);
            RecordTiming(*capture, mode, host, detailedCapture);
        }
        if (!capture->diagnostics.recording || capture->diagnostics.scenes == SceneLimit) {
            return result;
        }
        try {
            const auto *scene = gpu->Scene;
            if (!scene || !framebuffer) {
                throw std::runtime_error("native scene submission is missing its output");
            }
            const auto name = fmt::format("scene-{:02}", capture->diagnostics.scenes);
            SaveBuffer(*capture, name + "-vertices.bin", scene->VertexBuffer, sizeof(M2_VertexGPU_MGS1));
            SaveBuffer(*capture, name + "-commands.bin", scene->CommandBuffer, sizeof(unsigned));
            SaveBuffer(*capture, name + "-auxiliary.bin", scene->AuxiliaryBuffer, sizeof(unsigned));
            Save(*capture, name + "-scene.bin", scene, sizeof(*scene));
            capture->diagnostics.events.push_back({ { "sequence", ++capture->diagnostics.sequence },
                { "kind", "submission" }, { "file", name }, { "pose", capture->diagnostics.poses },
                { "scene", capture->diagnostics.scenes }, { "framebuffer", *framebuffer },
                { "interpolated", mode != Mode::Original && capture->fps.Output().interpolatedFaces != 0 },
                { "phase", phase }, { "vblank", capture->tick }, { "timing_reason", capture->fps.Reason() },
                { "source_vblank", mode == Mode::Original ? 0 : capture->fps.Output().sourceTick },
                { "completed_vblank", mode == Mode::Original ? 0 : capture->fps.Output().completedTick },
                { "presentation_vblank", mode == Mode::Original ? 0 : capture->fps.Output().presentationTick },
                { "from_vblank", mode == Mode::Original ? 0 : capture->fps.Output().fromTick },
                { "to_vblank", mode == Mode::Original ? 0 : capture->fps.Output().toTick },
                { "from_generation",
                    mode == Mode::Original             ? 0
                        : capture->fps.Output().paired ? capture->fps.Output().previous->generation
                                                       : capture->fps.Output().current->generation },
                { "to_generation",
                    mode == Mode::Original             ? 0
                        : capture->fps.Output().paired ? capture->fps.Output().target->generation
                                                       : capture->fps.Output().current->generation },
                { "source_generation", mode == Mode::Original ? 0 : capture->fps.Output().current->generation },
                { "source_bank", mode == Mode::Original ? 0 : capture->fps.Output().current->bank },
                { "interpolated_faces", mode == Mode::Original ? 0 : capture->fps.Output().interpolatedFaces },
                { "deferred_faces", mode == Mode::Original ? 0 : capture->fps.Output().deferredFaces },
                { "billboard_faces", mode == Mode::Original ? 0 : capture->fps.Output().billboardFaces },
                { "deferred_billboards", mode == Mode::Original ? 0 : capture->fps.Output().deferredBillboards },
                { "restored_faces", mode == Mode::Original ? 0 : capture->fps.Output().restoredFaces },
                { "culled_faces", mode == Mode::Original ? 0 : capture->fps.Output().culledFaces },
                { "rejected_visibility_candidates",
                    mode == Mode::Original ? 0 : capture->fps.Output().rejectedCandidates },
                { "presented_vertex_count",
                    mode == Mode::Original ? scene->VertexBuffer->Length : capture->fps.Output().vertexHeader.Length },
                { "changed_vertices", mode == Mode::Original ? 0 : capture->fps.Output().ChangedVertices() },
                { "vertex_count", scene->VertexBuffer->Length }, { "movie", capture->machine->DipSwitch.MovieNo },
                { "command_storage", storage ? reinterpret_cast<uintptr_t>(*storage) : 0 },
                { "time_ns",
                    std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch())
                        .count() } });
            ++capture->diagnostics.scenes;
            Finish(*capture);
        }
        catch (const std::exception & error) {
            Fail(*capture, error);
        }
        return result;
    }
#endif
} // namespace

void MGS1RenderCapture::Load()
{
#ifdef _WIN64
    if (Installed || M2Fix::Game() != M2FixGame::MGS1) {
        return;
    }
    auto & hooks = Hooks();
    const auto transfer = hooks.Find("89 54 24 10 53 55 56 57 41 55 41 56 41 57 48 83 EC 30 4C 63 EA 48 8B D9", 0,
        "[MGS 1] [Render] Linked-list DMA");
    const auto read = hooks.Find("48 83 EC 28 4C 8B C1 81 FA 00 00 21 00 73 12 48 8B 41 28 8B D2 48 C1 EA 02 8B 04 90",
        0, "[MGS 1] [Render] Native bus read");
    const auto polygon = hooks.Find(
        "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 ?? 4C 8B B9 90 00 00 00",
        0, "[MGS 1] [Render] Polygon emission");
    const auto line =
        hooks.Find("48 89 54 24 10 57 48 81 EC ?? ?? ?? ?? 48 8B B9 90 00 00 00 4C 8B CA 8B 12 41 B8 02 00 00 00", 0,
            "[MGS 1] [Render] Line emission");
    const auto rectangle = hooks.Find(
        "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 ?? 48 81 EC ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 ?? "
        "44 8B 02 48 8D 3D ?? ?? ?? ?? 48 8B 99 90 00 00 00",
        0, "[MGS 1] [Render] Rectangle emission");
    const auto submit = hooks.Find(
        "4C 8B DC 55 57 41 56 41 57 49 8D 6B ?? 48 81 EC ?? ?? ?? ??", 0, "[MGS 1] [Render] Scene submission");
    const auto write = hooks.Find(
        "40 53 48 83 EC 20 F7 81 1C 01 00 00 00 00 01 00 48 8B D9 0F 85 ?? ?? ?? ?? 81 E2 FF FF FF 1F 81 FA 30 01 FE 1F",
        0, "[MGS 1] [Render] Native CPU write");
    const auto rtc =
        hooks.Find("48 89 5C 24 ?? 48 89 6C 24 ?? 48 89 74 24 ?? 57 41 56 41 57 48 83 EC 20 48 8B D9 4C 8D 44 24", 0,
            "[MGS 1] [Render] Emulated VBlank clock");
    const auto projection =
        hooks.Find("48 83 EC 48 F7 81 00 01 00 00 00 00 08 00 75 24", 0, "[MGS 1] [PGXP] Native GTE projection");
    Installed = transfer && read && polygon && line && rectangle && submit && write && rtc
        && hooks.Hook(reinterpret_cast<void *>(transfer), Transfer, "[MGS 1] [Render] DMA capture")
        && hooks.Hook(reinterpret_cast<void *>(read), Read32, "[MGS 1] [Render] Source capture")
        && hooks.Hook(reinterpret_cast<void *>(polygon), EmitPolygon, "[MGS 1] [Render] Polygon capture")
        && hooks.Hook(reinterpret_cast<void *>(line), EmitLine, "[MGS 1] [Render] Line capture")
        && hooks.Hook(reinterpret_cast<void *>(rectangle), EmitRectangle, "[MGS 1] [Render] Rectangle capture")
        && hooks.Hook(reinterpret_cast<void *>(submit), Submit, "[MGS 1] [Render] Submission capture")
        && hooks.Hook(
            reinterpret_cast<void *>(write), Write32, "[MGS 1] [Render] Packet lifecycle and subdivision sources")
        && hooks.Hook(reinterpret_cast<void *>(rtc), RTCUpdate, "[MGS 1] [Render] Emulated VBlank clock")
        && InstallNativeDivisions(std::make_index_sequence<NativeDivisionSlots.size()> {});
    if (!Installed) {
        hooks.ClearHooks();
        spdlog::error("[MGS 1] [Render] Required game hooks were not found; render capture, 60 FPS mode and PGXP precision are unavailable.");
    }
    PolygonAddress = Installed ? polygon : 0;
    LineAddress = Installed ? line : 0;
    WordWriterAddress = Installed ? write : 0;
    ProjectionInstalled = Installed && projection
        && hooks.Hook(
            reinterpret_cast<void *>(projection), ProjectNative, "[MGS 1] [PGXP] Native primitive projection");
    if (Installed && M2Config::iRenderFPS == 60) {
        const auto reset = hooks.Find("48 8B 41 18 89 70 10", 4, "[MGS 1] [FPS] Native vertex reset");
        const auto rewind =
            hooks.Find("48 8B 4B 18 8B 83 BC 00 00 00 89 41 10", 10, "[MGS 1] [FPS] Native vertex rewind");
        VertexObserversInstalled = reset && rewind
            && hooks.MidHook(reinterpret_cast<void *>(reset), ObserveVertexReset, "[MGS 1] [FPS] Native vertex reset")
            && hooks.MidHook(
                reinterpret_cast<void *>(rewind), ObserveVertexRewind, "[MGS 1] [FPS] Native vertex rewind");
        if (!VertexObserversInstalled) {
            spdlog::debug("[MGS 1] [FPS] Native vertex lifetime observers unavailable.");
        }
    }
    if (Installed) {
        const auto store = hooks.Find("66 45 89 04 49 EB 0B 48 8B 43 10 48 8B 48 40 FF 50 18 44 8D 47 04 48 8B CB",
            0x12, "[MGS 1] [FPS] SH store completion");
        QueueObserverInstalled = store
            && hooks.MidHook(
                reinterpret_cast<void *>(store), ObserveQueueStore, "[MGS 1] [FPS] Render queue lifetimes");
        if (!QueueObserverInstalled) {
            spdlog::debug("[MGS 1] [FPS] Object lifetime observer unavailable.");
        }
    }
#else
    if (M2Config::bRenderCapture || M2Config::iRenderFPS == 60) {
        spdlog::error("[MGS 1] [Render] Render capture and 60 FPS mode require the 64-bit standalone game.");
    }
#endif
}

bool MGS1RenderCapture::Available()
{
    return Installed;
}

void MGS1RenderCapture::Attach(MGS1SessionState & session, const MGS1GuestContext & context)
{
#ifdef _WIN64
    auto *capture = &session;
    auto *cpu = session.cpu;
    if (!Installed) {
        capture->diagnostics.available = false;
        capture->precisionAvailable = false;
        return;
    }
    try {
        capture->poseBoundary =
            MGS1FrameInterpolation::PoseBoundary::Find(std::span(capture->ram, capture->ramSize), context.pipeline);
        capture->clock = MGS1FrameInterpolation::GuestClock::Find(std::span(capture->ram, capture->ramSize));
        capture->divisionWriter = MGS1FramePose::FindDivisionWriter(std::span(capture->ram, capture->ramSize));
        capture->precisionGroups = MGS1FramePose::FindGroupMask(std::span(capture->ram, capture->ramSize));
        if (!ProjectionInstalled || !capture->poseBoundary || !capture->precisionGroups
            || reinterpret_cast<uintptr_t>(cpu->Write32) != WordWriterAddress || !QueueObserverInstalled
            || !InstallQueueWriter(cpu)) {
            PrecisionFail(
                *capture, std::runtime_error("actor render or visibility group ownership unavailable"));
        } else {
            spdlog::info("[MGS 1] [PGXP] High-precision world polygons ready; they follow the game's PGXP setting.");
        }
        if (M2Config::iRenderFPS == 60) {
            const auto *gpu = reinterpret_cast<const M2_EmuGPU_MGS1 *>(capture->machine->DevGPU);
            const auto *rtc = capture->machine->DevRTC;
            if (!rtc || rtc->DevR3000 != cpu || rtc->DevGPU != capture->machine->DevGPU
                || rtc->SourceStep != MGS1PAL60::NTSCSourceStep) {
                FPSFail(*capture, std::runtime_error("60 Hz emulated VBlank clock unavailable"));
            } else if (!gpu) {
                FPSFail(*capture, std::runtime_error("the emulated GPU is unavailable"));
            } else if (gpu->VideoMode == 1 && !M2Config::bGamePAL60) {
                FPSFail(*capture, std::runtime_error("PAL versions also need [Game] PAL60 = true"));
            } else if (gpu->VideoMode == 1 && !MGS1PAL60::Find(std::span(capture->ram, 0x200000))) {
                FPSFail(*capture, std::runtime_error("this PAL version does not support 60 FPS mode"));
            } else if (!VertexObserversInstalled) {
                FPSFail(*capture, std::runtime_error("native vertex lifetime observers unavailable"));
            } else if (reinterpret_cast<uintptr_t>(cpu->Write32) != WordWriterAddress) {
                FPSFail(*capture, std::runtime_error("native packet storage lifetime observer unavailable"));
            } else if (!QueueObserverInstalled || !InstallQueueWriter(cpu)) {
                FPSFail(*capture, std::runtime_error("render queue lifetime observer unavailable"));
            } else if (!capture->divisionWriter) {
                FPSFail(*capture, std::runtime_error("subdivision ownership boundary unavailable"));
            } else if (!capture->poseBoundary) {
                FPSFail(*capture, std::runtime_error("guest actor render ownership boundary unavailable"));
            } else if (!capture->clock) {
                FPSFail(*capture, std::runtime_error("guest VBlank scheduler unavailable"));
            } else if (!capture->precisionGroups) {
                FPSFail(*capture, std::runtime_error("world visibility group mask unavailable"));
            } else if (!MGS1HUD::HasSubmissionHook()) {
                FPSFail(*capture, std::runtime_error("native command ownership observer unavailable"));
            } else {
                capture->fps = MGS1FrameInterpolation::Runtime(true);
                spdlog::info("[MGS 1] [FPS] 60 FPS mode enabled. Game speed is unchanged.");
                spdlog::debug("[MGS 1] [FPS] Original simulation cadence preserved, with VBlank-timed buffering.");
            }
        }
    }
    catch (const std::exception & error) {
        Fail(*capture, error);
        PrecisionFail(*capture, error);
        if (M2Config::iRenderFPS == 60) {
            FPSFail(*capture, error);
        }
    }
    if (M2Config::bRenderCapture && capture->diagnostics.available) {
        spdlog::info("[MGS 1] [Render] Capture ready; press F10 during gameplay.");
    }
#else
    (void)session;
    (void)context;
#endif
}

void MGS1RenderCapture::Detach(MGS1SessionState & session)
{
#ifdef _WIN64
    if (session.diagnostics.recording) {
        spdlog::warn("[MGS 1] [Render] Capture cancelled because the game was reset or closed.");
    }
    session.diagnostics.recording = false;
    session.fps.Disable();
    session.precisionAvailable = session.precisionOwned = false;
    session.precise.clear();
    session.witnesses.Clear();
    if (ProjectionCapture.lock().get() == &session) {
        ProjectionCapture.reset();
    }
#else
    (void)session;
#endif
}

void MGS1RenderCapture::OnCounter(M2_EmuR3000 *cpu)
{
#ifdef _WIN64
    if (!Installed || !cpu || !cpu->Bus) {
        return;
    }
    const auto capture = Find(cpu->Bus->Machine);
    if (!capture) {
        return;
    }
    std::lock_guard lock(capture->mutex);
    if (!capture->diagnostics.available && !capture->fps.Enabled() && !capture->precisionAvailable) {
        return;
    }
    try {
        if (capture->cpu != cpu || capture->ram != cpu->BufferDRAM || capture->ramSize != cpu->SizeDRAM) {
            throw std::runtime_error("guest RAM owner changed without reinitialization");
        }
        const auto caller = cpu->Reg[31] & 0x1FFFFFFF;
        if (caller == capture->pipeline.begin) {
            const auto units = cpu->Reg[capture->pipeline.counter];
            const auto firstUnit = capture->render.Begin(units);
            capture->projectionUnit = units;
            ProjectionCapture.reset();
            if (!firstUnit) {
                if (units == 3 && PrecisionActive(*capture)) {
                    ProjectionCapture = capture;
                }
                return;
            }
            capture->renderUnits = units;
            // The counter fires before every unit; retain sources through the final sort.
            capture->divisions.clear();
            capture->precise.clear();
            capture->witnesses.Clear();
            capture->precisionOwned = false;
            if (capture->precisionAvailable && capture->machine->DipSwitch.HighP
                && !capture->machine->DipSwitch.MovieNo) {
                try {
                    capture->precisionOwned = units == 7
                        && capture->poseBoundary->Owns(std::span(capture->ram, capture->ramSize), cpu->Reg[29]);
                    const auto stopAddress = capture->poseBoundary->StopAddress(cpu->Reg[28]);
                    if (capture->stopAddress && *capture->stopAddress != stopAddress) {
                        throw std::runtime_error("guest renderer stop flag changed owners");
                    }
                    capture->stopAddress = stopAddress;
                    ObserveRendererState(*capture);
                }
                catch (const std::exception & error) {
                    PrecisionFail(*capture, error);
                }
            }
            if (capture->fps.Enabled()) {
                try {
                    capture->poseOwned =
                        capture->poseBoundary->Owns(std::span(capture->ram, capture->ramSize), cpu->Reg[29]);
                    const auto stopAddress = capture->poseBoundary->StopAddress(cpu->Reg[28]);
                    if (capture->stopAddress && *capture->stopAddress != stopAddress) {
                        throw std::runtime_error("guest renderer stop flag changed owners");
                    }
                    capture->stopAddress = stopAddress;
                    ObserveRendererState(*capture);
                    capture->fps.Begin(units, capture->machine->DipSwitch.MovieNo != 0, !capture->poseOwned);
                }
                catch (const std::exception & error) {
                    FPSFail(*capture, error);
                }
            }
            DWORD foregroundPID = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPID);
            const bool focused = foregroundPID == GetCurrentProcessId();
            const bool down = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
            const bool pressed = focused && down && !capture->diagnostics.down;
            capture->diagnostics.down = !focused || down;
            if (pressed && M2Config::bRenderCapture && M2Config::iRenderFPS == 60) {
                try {
                    SaveTiming(*capture);
                }
                catch (const std::exception & error) {
                    spdlog::error("[MGS 1] [FPS] Timing capture failed: {}.", error.what());
                }
            }
            if (pressed && M2Config::bRenderCapture && capture->diagnostics.available
                && !capture->diagnostics.recording) {
                Arm(*capture);
            }
        } else if (caller == capture->pipeline.end) {
            ProjectionCapture.reset();
            capture->projectionUnit = 0;
            capture->render.End();
            if (PrecisionActive(*capture)) {
                try {
                    const auto bank = cpu->Reg[capture->pipeline.counter == 16 ? 20 : 19];
                    capture->precise = MGS1PrimitivePrecision::Read(std::span(capture->ram, capture->ramSize),
                        capture->pipeline.channel, bank,
                        MGS1FramePose::Memory(std::span(capture->ram, capture->ramSize))
                            .Read<uint32_t>(*capture->precisionGroups),
                        capture->witnesses);
                }
                catch (const std::exception & error) {
                    PrecisionFail(*capture, error);
                }
            }
            if (capture->fps.Enabled() && capture->poseOwned) {
                ++capture->poseCalls;
                MGS1FrameTiming::Scope poseTime(capture->poseHostTime);
                try {
                    const auto geometry = PSX::GetScreenGeometry();
                    const double scaleX = geometry.Mode == 3 ? double(geometry.ScaleY) / geometry.ScaleX
                        : geometry.Mode == 7                 ? 0.75
                                                             : 1.0;
                    const auto bank = cpu->Reg[capture->pipeline.counter == 16 ? 20 : 19];
                    auto sourceTick = capture->tick;
                    if (capture->fps.RenderUnits() == 7 && !capture->machine->DipSwitch.MovieNo) {
                        const auto state =
                            capture->clock->Read(std::span(capture->ram, capture->ramSize), cpu->Reg[28]);
                        capture->clockState = state;
                        if (state.bank != bank) {
                            throw std::runtime_error("guest actor clock does not own the completed render bank");
                        }
                        const auto stamp = capture->timeline.Sample(state, capture->tick);
                        if (stamp.reset) {
                            capture->fps.Clear("guest-clock-reset");
                        }
                        sourceTick = stamp.tick;
                    }
                    capture->fps.Pose(std::span(capture->ram, capture->ramSize), capture->pipeline.channel, bank,
                        scaleX, capture->machine->DipSwitch.MovieNo != 0, sourceTick, capture->divisions);
                }
                catch (const std::exception & error) {
                    FPSFail(*capture, error);
                    if (M2Config::bRenderCapture && capture->diagnostics.available && !capture->diagnostics.recording) {
                        Arm(*capture);
                    }
                }
            }
            if (!capture->diagnostics.recording || capture->diagnostics.poses == PoseLimit) {
                return;
            }
            const auto name = fmt::format("pose-{:02}-ram.bin", capture->diagnostics.poses);
            Save(*capture, name, cpu->BufferDRAM, cpu->SizeDRAM);
            const auto geometry = PSX::GetScreenGeometry();
            Json divisions = Json::array();
            for (const auto & [address, division] : capture->divisions) {
                divisions.push_back(
                    { { "address", address }, { "parent", division.parent }, { "local", division.local } });
            }
            Json precision = Json::array();
            for (const auto & [key, point] : capture->witnesses.Points()) {
                Json projected = point ? Json::array({ point->x, point->y }) : Json(nullptr);
                precision.push_back({ { "local", key.local }, { "xy", key.xy }, { "precise", std::move(projected) } });
            }
            capture->diagnostics.events.push_back({ { "sequence", ++capture->diagnostics.sequence }, { "kind", "pose" },
                { "file", name }, { "pose", capture->diagnostics.poses }, { "scene", capture->diagnostics.scenes },
                { "registers", cpu->Reg }, { "generation", capture->fps.PoseGeneration() }, { "vblank", capture->tick },
                { "render_units", capture->fps.RenderUnits() }, { "guest_vblank", capture->clockState.now },
                { "wake_vblank", capture->clockState.source }, { "actor_vblank", capture->clockState.actor },
                { "actor_frame", capture->clockState.sweep }, { "passage_vblanks", capture->clockState.passage },
                { "divisions", std::move(divisions) }, { "precision_witnesses", std::move(precision) },
                { "precise_ft4", capture->precise.size() }, { "screen_mode", geometry.Mode },
                { "scale_x", geometry.ScaleX }, { "scale_y", geometry.ScaleY } });
            ++capture->diagnostics.poses;
            Finish(*capture);
        }
    }
    catch (const std::exception & error) {
        if (capture->fps.Enabled()) {
            FPSFail(*capture, error);
        }
        if (capture->precisionAvailable) {
            PrecisionFail(*capture, error);
        }
        Fail(*capture, error);
    }
#else
    (void)cpu;
#endif
}

uintptr_t MGS1RenderCapture::PolygonEntry()
{
#ifdef _WIN64
    return PolygonAddress;
#else
    return 0;
#endif
}

uintptr_t MGS1RenderCapture::LineEntry()
{
#ifdef _WIN64
    return LineAddress;
#else
    return 0;
#endif
}

void MGS1RenderCapture::BeforeHAL(void **arguments)
{
#ifdef _WIN64
    auto *scope = CurrentSubmission;
    if (!scope) {
        return;
    }
    auto & capture = scope->capture;
    if (scope->mode != MGS1FrameInterpolation::Mode::Original) {
        try {
            auto *scene = scope->gpu.Scene;
            if (!arguments || !scene || arguments[2] != scene->CommandBuffer || arguments[3] != scene->AuxiliaryBuffer
                || arguments[4] != scene->VertexBuffer) {
                throw std::runtime_error("native HAL scene headers changed owners");
            }
            if (scope->mode == MGS1FrameInterpolation::Mode::NewFrame) {
                MGS1FrameTiming::Scope commitTime(scope->commitHostTime);
                if (scope->committed) {
                    throw std::runtime_error("native scene reached HAL more than once");
                }
                capture.fps.Commit(*scene);
                auto & frame = capture.fps.Output();
                arguments[2] = &frame.commandHeader;
                arguments[3] = &frame.auxiliaryHeader;
                arguments[4] = &frame.vertexHeader;
                MGS1HUD::BindTags(frame.vertexHeader, frame.tags);
                scope->committed = true;
            }
        }
        catch (const std::exception &) {
            scope->error = std::current_exception();
        }
    }
    if (capture.diagnostics.recording && capture.diagnostics.scenes < SceneLimit) {
        try {
            const auto *scene = scope->gpu.Scene;
            const auto prefix = fmt::format("scene-{:02}-pre-hal", capture.diagnostics.scenes);
            SaveBuffer(capture, prefix + "-commands.bin", scene->CommandBuffer, 4);
            SaveBuffer(capture, prefix + "-auxiliary.bin", scene->AuxiliaryBuffer, 4);
            SaveBuffer(
                capture, prefix + "-presented-commands.bin", static_cast<const M2_BufferGPU_MGS1 *>(arguments[2]), 4);
            SaveBuffer(capture, prefix + "-presented-vertices.bin",
                static_cast<const M2_BufferGPU_MGS1 *>(arguments[4]), sizeof(M2_VertexGPU_MGS1));
        }
        catch (const std::exception & error) {
            Fail(capture, error);
        }
    }
#else
    (void)arguments;
#endif
}

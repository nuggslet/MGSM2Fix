#pragma once

#include "mgs1_frame_interpolation.h"
#include <chrono>
#include <nlohmann/json.hpp>
#include <string_view>

namespace MGS1FrameTiming
{
    using Clock = std::chrono::steady_clock;
    inline constexpr unsigned ScanlinesPerVBlank = 263;

    template<class Timer = Clock>
    int64_t Elapsed(typename Timer::time_point start)
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(Timer::now() - start).count();
    }

    template<class Timer = Clock>
    class Scope
    {
        int64_t & total;
        typename Timer::time_point start = Timer::now();

    public:
        explicit Scope(int64_t & total) : total(total) {}
        ~Scope() { total += Elapsed<Timer>(start); }
        Scope(const Scope &) = delete;
        Scope & operator=(const Scope &) = delete;
    };

    struct HostWork
    {
        int64_t pose = 0, prepare = 0, commit = 0, nativeSubmit = 0, submitWork = 0;
        unsigned poseCalls = 0;
    };

    struct Row
    {
        uint64_t tick = 0, poseTick = 0, completedTick = 0, presentationTick = 0, fromTick = 0, toTick = 0;
        uint64_t owner = 0, from = 0, to = 0;
        int64_t time = 0;
        double phase = 1;
        unsigned units = 0, interpolatedFaces = 0, deferredFaces = 0;
        unsigned billboardFaces = 0, deferredBillboards = 0;
        unsigned restoredFaces = 0, culledFaces = 0, rejectedCandidates = 0;
        MGS1FrameInterpolation::Mode mode = MGS1FrameInterpolation::Mode::Original;
        MGS1FrameInterpolation::GuestClock::State guest {};
        std::array<unsigned, 4> deferrals {};
        const char *reason = "startup";
        HostWork host;
        bool detailedCapture = false;

        void SetFrame(const MGS1FrameInterpolation::Frame & frame)
        {
            poseTick = frame.sourceTick;
            completedTick = frame.completedTick;
            presentationTick = frame.presentationTick;
            fromTick = frame.fromTick;
            toTick = frame.toTick;
            owner = frame.current->generation;
            from = frame.paired ? frame.previous->generation : owner;
            to = frame.paired ? frame.target->generation : owner;
            phase = frame.phase;
            interpolatedFaces = frame.interpolatedFaces;
            deferredFaces = frame.deferredFaces;
            billboardFaces = frame.billboardFaces;
            deferredBillboards = frame.deferredBillboards;
            deferrals = frame.deferrals;
            restoredFaces = frame.restoredFaces;
            culledFaces = frame.culledFaces;
            rejectedCandidates = frame.rejectedCandidates;
        }

        nlohmann::json Event() const
        {
            nlohmann::json age, buffer, completion, submission, interval;
            if (mode != MGS1FrameInterpolation::Mode::Original) {
                if (poseTick > completedTick || completedTick > tick || presentationTick > poseTick
                    || fromTick > presentationTick || presentationTick > toTick || toTick > poseTick) {
                    throw std::logic_error("submission timing has inconsistent pose clocks");
                }
                age = tick - presentationTick;
                buffer = poseTick - presentationTick;
                completion = completedTick - poseTick;
                submission = tick - completedTick;
                interval = toTick - fromTick;
            }
            return { { "vblank", tick }, { "pose_vblank", poseTick }, { "completed_vblank", completedTick },
                { "presentation_vblank", presentationTick }, { "from_vblank", fromTick }, { "to_vblank", toTick },
                { "source_generation", owner }, { "from_generation", from }, { "to_generation", to },
                { "phase", phase }, { "mode", static_cast<unsigned>(mode) }, { "render_units", units },
                { "reason", reason }, { "interpolated_faces", interpolatedFaces }, { "deferred_faces", deferredFaces },
                { "billboard_faces", billboardFaces }, { "deferred_billboards", deferredBillboards },
                { "restored_faces", restoredFaces }, { "culled_faces", culledFaces },
                { "rejected_visibility_candidates", rejectedCandidates }, { "observed_guest_vblank", guest.now },
                { "observed_wake_vblank", guest.source }, { "observed_actor_vblank", guest.actor },
                { "observed_actor_frame", guest.sweep }, { "observed_passage_vblanks", guest.passage },
                { "deferred_missing_history", deferrals[0] }, { "deferred_discontinuity", deferrals[1] },
                { "deferred_near_plane", deferrals[2] }, { "deferred_output_range", deferrals[3] }, { "time_ns", time },
                { "presented_pose_age_vblanks", std::move(age) }, { "buffer_delay_vblanks", std::move(buffer) },
                { "source_to_completion_vblanks", std::move(completion) },
                { "completion_to_submission_vblanks", std::move(submission) },
                { "sample_interval_vblanks", std::move(interval) }, { "pose_host_ns", host.pose },
                { "pose_calls", host.poseCalls }, { "prepare_host_ns", host.prepare },
                { "commit_host_ns", host.commit }, { "native_submit_host_ns", host.nativeSubmit },
                { "submit_work_host_ns", host.submitWork }, { "detailed_capture", detailedCapture } };
        }
    };

    class Window
    {
        std::array<Row, 240> rows {};
        size_t count = 0, next = 0;

    public:
        size_t Size() const { return count; }
        void Record(const Row & row)
        {
            rows[next] = row;
            next = (next + 1) % rows.size();
            count = std::min(count + 1, rows.size());
        }
        nlohmann::json Document(
            bool enabled, std::string_view error, uint32_t scanlineStep, bool renderCapture, bool hudCapture) const
        {
            if (!scanlineStep) {
                throw std::logic_error("submission timing has no native scanline duration");
            }
            auto events = nlohmann::json::array();
            const auto first = (next + rows.size() - count) % rows.size();
            for (size_t i = 0; i < count; ++i) {
                events.push_back(rows[(first + i) % rows.size()].Event());
            }
            return { { "version", 4 }, { "kind", "render-cadence" }, { "clock", "native-rtc-vblank" },
                { "source_clock", "guest-scheduler-wake-vblank" }, { "host_clock", "steady-clock" },
                { "interpolation_enabled", enabled }, { "interpolation_error", error },
                { "source_step_ns", scanlineStep }, { "scanline_step_ns", scanlineStep },
                { "scanlines_per_vblank", ScanlinesPerVBlank },
                { "vblank_step_ns", uint64_t { scanlineStep } * ScanlinesPerVBlank },
                { "render_capture_enabled", renderCapture }, { "hud_capture_enabled", hudCapture },
                { "modes", { { "original", 0 }, { "new_frame", 1 }, { "intermediate", 2 } } },
                { "events", std::move(events) } };
        }
    };
} // namespace MGS1FrameTiming

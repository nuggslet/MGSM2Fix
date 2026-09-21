#include "mgs1_render_capture_source.h"
#include "mgs1_frame_timing.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <vector>

struct TestClock
{
    using duration = std::chrono::nanoseconds;
    using time_point = std::chrono::time_point<TestClock, duration>;
    static inline time_point current {};
    static time_point now() { return current; }
};

void Timings()
{
    using namespace MGS1FrameTiming;
    using MGS1FrameInterpolation::Mode;
    int64_t elapsed = 7;
    {
        Scope<TestClock> scope(elapsed);
        TestClock::current += std::chrono::nanoseconds(13);
    }
    assert(elapsed == 20);
    try {
        Scope<TestClock> scope(elapsed);
        TestClock::current += std::chrono::nanoseconds(19);
        throw std::runtime_error("timed failure");
    } catch (const std::runtime_error &) {}
    assert(elapsed == 39);

    Window window;
    assert(window.Size() == 0);
    assert(window.Document(true, "", 63371, false, false).at("events").empty());
    Row row;
    row.tick = (uint64_t{1} << 32) + 16;
    row.poseTick = row.tick - 2;
    row.completedTick = row.tick - 1;
    row.presentationTick = row.tick - 6;
    row.fromTick = row.tick - 8;
    row.toTick = row.tick - 4;
    row.mode = Mode::NewFrame;
    row.owner = 3;
    row.from = 1;
    row.to = 2;
    row.phase = 0.5;
    row.reason = "buffered";
    row.time = 123456789;
    row.units = 7;
    row.guest.now = 103;
    row.guest.source = 100;
    row.guest.actor = 99;
    row.guest.sweep = 42;
    row.guest.passage = 3;
    row.deferrals = {1, 2, 3, 4};
    row.restoredFaces = 5;
    row.culledFaces = 6;
    row.rejectedCandidates = 7;
    row.host = {19, 5, 7, 13, 23, 2};
    window.Record(row);
    auto held = row;
    ++held.tick;
    held.mode = Mode::Intermediate;
    held.reason = "waiting-for-source";
    held.host = {0, 3, 0, 11, 17, 0};
    window.Record(held);
    auto original = held;
    ++original.tick;
    original.mode = Mode::Original;
    original.reason = "movie";
    window.Record(original);
    const auto document = nlohmann::json::parse(window.Document(false, "test failure", 63371, true, true).dump());
    assert(document.at("version") == 4 && document.at("kind") == "render-cadence");
    assert(document.at("clock") == "native-rtc-vblank" && document.at("host_clock") == "steady-clock");
    assert(document.at("source_clock") == "guest-scheduler-wake-vblank");
    assert(document.at("interpolation_enabled") == false && document.at("interpolation_error") == "test failure");
    assert(document.at("render_capture_enabled") == true && document.at("hud_capture_enabled") == true);
    assert(document.at("source_step_ns") == 63371 && document.at("scanline_step_ns") == 63371);
    assert(document.at("scanlines_per_vblank") == 263 && document.at("vblank_step_ns") == 16666573);
    assert(document.at("vblank_step_ns").get<uint64_t>() * 4 == 66666292);
    assert(window.Document(false, "", 76046, false, false).at("vblank_step_ns") == 20000098);
    const auto largest = std::numeric_limits<uint32_t>::max();
    assert(window.Document(false, "", largest, false, false).at("vblank_step_ns") == uint64_t{largest} * 263);
    bool missingClock = false;
    try { window.Document(false, "", 0, false, false); } catch (const std::logic_error &) { missingClock = true; }
    assert(missingClock);
    assert(document.at("modes").at("original") == 0 && document.at("modes").at("new_frame") == 1
        && document.at("modes").at("intermediate") == 2);
    const auto &events = document.at("events");
    assert(events.size() == 3 && window.Size() == 3);
    const auto &event = events.at(0);
    assert(event.at("vblank").get<uint64_t>() == row.tick && event.at("mode") == 1);
    assert(event.at("source_generation") == 3 && event.at("from_generation") == 1 && event.at("to_generation") == 2);
    assert(event.at("phase") == 0.5 && event.at("render_units") == 7 && event.at("reason") == "buffered");
    assert(event.at("observed_guest_vblank") == 103 && event.at("observed_wake_vblank") == 100
        && event.at("observed_actor_vblank") == 99 && event.at("observed_actor_frame") == 42
        && event.at("observed_passage_vblanks") == 3);
    assert(event.at("deferred_missing_history") == 1 && event.at("deferred_discontinuity") == 2
        && event.at("deferred_near_plane") == 3 && event.at("deferred_output_range") == 4);
    assert(event.at("restored_faces") == 5 && event.at("culled_faces") == 6
        && event.at("rejected_visibility_candidates") == 7 && event.at("time_ns") == 123456789);
    assert(event.at("presented_pose_age_vblanks") == 6 && event.at("buffer_delay_vblanks") == 4
        && event.at("source_to_completion_vblanks") == 1 && event.at("completion_to_submission_vblanks") == 1
        && event.at("sample_interval_vblanks") == 4);
    assert(event.at("pose_host_ns") == 19 && event.at("pose_calls") == 2 && event.at("prepare_host_ns") == 5
        && event.at("commit_host_ns") == 7 && event.at("native_submit_host_ns") == 13
        && event.at("submit_work_host_ns") == 23 && event.at("detailed_capture") == false);
    assert(events.at(1).at("presented_pose_age_vblanks") == 7 && events.at(1).at("mode") == 2
        && events.at(1).at("pose_host_ns") == 0 && events.at(1).at("pose_calls") == 0
        && events.at(1).at("commit_host_ns") == 0);
    for (const auto *key : {"presented_pose_age_vblanks", "buffer_delay_vblanks", "source_to_completion_vblanks",
        "completion_to_submission_vblanks", "sample_interval_vblanks"})
        assert(events.at(2).at(key).is_null());

    Row startup;
    startup.mode = Mode::NewFrame;
    startup.tick = startup.poseTick = startup.completedTick = startup.presentationTick = startup.fromTick = startup.toTick = 10;
    assert(startup.Event().at("presented_pose_age_vblanks") == 0 && startup.Event().at("sample_interval_vblanks") == 0);
    const auto rejects = [](const Row &bad) {
        bool rejected = false;
        try { bad.Event(); } catch (const std::logic_error &) { rejected = true; }
        assert(rejected);
    };
    auto invalid = row;
    invalid.poseTick = invalid.completedTick + 1;
    rejects(invalid);
    invalid = row;
    invalid.completedTick = invalid.tick + 1;
    rejects(invalid);
    invalid = row;
    invalid.presentationTick = invalid.poseTick + 1;
    rejects(invalid);
    invalid = row;
    invalid.fromTick = invalid.presentationTick + 1;
    rejects(invalid);
    invalid = row;
    invalid.toTick = invalid.presentationTick - 1;
    rejects(invalid);
    invalid = row;
    invalid.toTick = invalid.poseTick + 1;
    rejects(invalid);

    Window wrapped;
    for (unsigned i = 0; i < 245; ++i) {
        Row next;
        next.tick = i;
        next.detailedCapture = true;
        wrapped.Record(next);
    }
    const auto wrappedEvents = wrapped.Document(true, "", 63371, false, false).at("events");
    assert(wrapped.Size() == 240 && wrappedEvents.size() == 240);
    for (unsigned i = 0; i < 240; ++i) {
        assert(wrappedEvents.at(i).at("vblank") == i + 5);
        assert(wrappedEvents.at(i).at("detailed_capture") == true);
    }
}

int main()
{
    Timings();
    using namespace MGS1RenderCaptureSource;
    Window window;
    const std::array<uint32_t, 3> packet {0x3C808080, 0x81234567, 0x89012345};
    assert(window.Find(packet).status == Status::NoHistory);
    assert(window.Find({}).status == Status::InvalidLength);
    assert(window.Find(std::vector<uint32_t>(17)).status == Status::InvalidLength);

    window.Read(0x1000, 0x03002000);
    for (unsigned i = 0; i < packet.size(); ++i) window.Read(0x1004 + i * 4, packet[i]);
    const auto exact = window.Find(packet);
    assert(exact.status == Status::Exact && exact.address == 0x1004);
    assert(std::equal(packet.begin(), packet.end(), exact.words.begin()));

    auto changed = packet;
    changed[1] ^= 1;
    const auto rewritten = window.Find(changed);
    assert(rewritten.status == Status::Rewritten && rewritten.address == 0x1004);
    assert(rewritten.words[1] == packet[1] && rewritten.words[1] != changed[1]);

    for (unsigned round = 0; round < 30; ++round)
        for (unsigned i = 0; i < packet.size(); ++i) window.Read(0x2000 + i * 4, packet[i]);
    assert(window.Find(packet).status == Status::Exact);
    assert(window.Find(packet).address == 0x2000);

    window.Read(0x4000, packet[0]);
    window.Read(0x4008, packet[1]);
    window.Read(0x400C, packet[2]);
    assert(window.Find(packet).status == Status::NonContiguous);

    window.Reset();
    window.Read(0xFFFFFFFC, packet[0]);
    window.Read(0, packet[1]);
    window.Read(4, packet[2]);
    assert(window.Find(packet).status == Status::NonContiguous);

    window.Reset();
    window.Read(0x5000, packet[0]);
    assert(window.Find(packet).status == Status::NoHistory);
    window.Reset();
    assert(window.Find(std::span(packet).first(1)).status == Status::NoHistory);

    std::array<uint32_t, 16> maximum {};
    for (unsigned i = 0; i < maximum.size(); ++i) {
        maximum[i] = i;
        window.Read(0x6000 + i * 4, i);
    }
    assert(window.Find(maximum).status == Status::Exact);
    assert(window.Find(maximum).address == 0x6000);
    std::cout << "Render capture DMA, timing schema, clock-age and bounded-window tests passed.\n";
}

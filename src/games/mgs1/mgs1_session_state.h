#pragma once

#include "mgs1_session.h"
#include "mgs1_freecam.h"
#include "mgs1_freecam_camera.h"
#include "mgs1_guest_context.h"
#include "m2/psx.h"
#include <memory>
#include <mutex>

#ifdef _WIN64
#include "mgs1_frame_interpolation.h"
#include "mgs1_frame_timing.h"
#include "mgs1_primitive_precision.h"
#include "nlohmann/json.hpp"
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#endif

// Shared between the session registry and the render capture; nothing else
// should need more than mgs1_session.h.

// Everything the fix keeps for one native machine's loaded guest image. The
// registry owns it; a holder of a shared reference must take `mutex` before
// touching the rest, and must not use `cpu` or `ram` once the session has been
// removed.
struct MGS1SessionState
{
    M2_EmuPSX *machine;
    M2_EmuR3000 *cpu;
    unsigned char *ram;
    unsigned ramSize;
    MGS1FreecamCamera::Pipeline pipeline;
    MGS1FreecamCamera::RenderView render;
    std::mutex mutex;
    MGS1Freecam::Owner freecam;
#ifdef _WIN64
    struct CaptureDiagnostics
    {
        bool down = true, recording = false, available = true;
        unsigned poses = 0, scenes = 0, polygons = 0;
        uint64_t sequence = 0;
        std::filesystem::path directory;
        nlohmann::json events = nlohmann::json::array();
    };

    CaptureDiagnostics diagnostics;
    MGS1FrameInterpolation::Runtime fps { false };
    std::string fpsError;
    std::optional<MGS1FrameInterpolation::PoseBoundary> poseBoundary;
    std::optional<uint32_t> stopAddress;
    bool poseOwned = false;
    unsigned renderUnits = 0;
    std::optional<MGS1FrameInterpolation::GuestClock> clock;
    MGS1FrameInterpolation::GuestClock::Timeline timeline;
    MGS1FrameInterpolation::GuestClock::State clockState {};
    unsigned queueWrites = 0;
    std::optional<MGS1FramePose::DivisionWriter> divisionWriter;
    std::map<uint32_t, MGS1FramePose::Division> divisions;
    unsigned nativeDivisionCalls = 0;
    unsigned nativeDivisionPublications = 0;
    bool fpsReported = false;
    uint64_t tick = 0;
    MGS1FrameTiming::Window timings;
    int64_t poseHostTime = 0;
    unsigned poseCalls = 0;
    bool precisionAvailable = true, precisionOwned = false, rendererStopped = false, precisionReported = false;
    unsigned projectionUnit = 0;
    std::optional<uint32_t> precisionGroups;
    MGS1PrimitivePrecision::Witnesses witnesses;
    MGS1PrimitivePrecision::Sources precise;
#endif
};

namespace MGS1Session
{
    std::shared_ptr<MGS1SessionState> Find(M2_EmuPSX *machine);
    // The first session whose machine satisfies `match`.
    std::shared_ptr<MGS1SessionState> FindIf(bool (*match)(const M2_EmuPSX &, const void *), const void *context);
} // namespace MGS1Session

namespace MGS1RenderCapture
{
    // Whether the complete set of native capture hooks is installed.
    bool Available();
    // Arms capture, precision and interpolation for a session not yet in the registry.
    void Attach(MGS1SessionState & session, const MGS1GuestContext & context);
    // Retires them; called with the session's mutex held, after it left the registry.
    void Detach(MGS1SessionState & session);
} // namespace MGS1RenderCapture

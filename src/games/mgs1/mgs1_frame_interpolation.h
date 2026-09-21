#pragma once

#include "mgs1_frame_pose.h"
#include "m2/psx.h"
#include "mgs1_hud_mapping.h"
#include "mgs1_frame_visibility.h"
#include <memory>
#include <charconv>
#include <deque>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace MGS1FrameInterpolation
{
    using namespace MGS1FramePose;

    int ParseRate(std::string_view value);
    uint32_t StoreAddress(const M2_EmuR3000 & cpu);

    // DG_InitFrameSystem sorts both banks too; only DG_EndFrame owns an actor pose.
    struct PoseBoundary
    {
        uint32_t actorReturn;
        std::array<uint32_t, 2> primingReturns;
        uint32_t returnOffset;
        int16_t stopOffset;

        static std::optional<PoseBoundary> Find(
            std::span<const unsigned char> bytes, const MGS1FreecamCamera::Pipeline & pipeline);

        uint32_t StopAddress(uint32_t gp) const { return (gp + static_cast<uint32_t>(stopOffset)) & 0x1FFFFFFF; }

        bool Owns(std::span<const unsigned char> bytes, uint32_t sp) const;
    };

    struct GuestClock
    {
        uint32_t ticks;
        int16_t sweepOffset, actorOffset, bankOffset, passageOffset;
        uint32_t tasks = 0, activeTask = 0;

        struct State
        {
            uint32_t now, source, sweep, bank, passage, actor = 0;
        };

        static std::optional<GuestClock> Find(std::span<const unsigned char> bytes);

        State Read(std::span<const unsigned char> bytes, uint32_t gp) const;

        class Timeline
        {
            std::optional<State> previous;
            uint64_t sourceTick = 0;

        public:
            struct Stamp
            {
                uint64_t tick;
                bool reset;
            };
            Stamp Sample(State state, uint64_t nativeTick);
        };
    };

    struct Binding
    {
        unsigned start;
        std::array<Vertex, 4> sources;
        std::array<M2_VertexGPU_MGS1, 4> native;
        uint32_t address = 0;
        bool projected = false;
    };
    using NativeKey = std::pair<Key, bool>;

    struct RestoredBinding
    {
        std::shared_ptr<const Snapshot> owner;
        uint32_t address;
        std::array<M2_VertexGPU_MGS1, 6> native;
        std::shared_ptr<const Face> blueprint;
        const Face & GetFace() const { return blueprint ? *blueprint : owner->faces.at(address); }
    };

    struct Frame
    {
        M2_SceneGPU_MGS1 scene {};
        std::vector<unsigned> commands, auxiliary, canonical;
        std::vector<M2_VertexGPU_MGS1> baseline, work;
        std::vector<MGS1HUDMapping::Tag> tags;
        std::vector<Binding> bindings;
        std::shared_ptr<const Snapshot> previous, target, current;
        uint64_t sourceTick = 0, completedTick = 0, fromTick = 0, toTick = 0, presentationTick = 0;
        double phase = 1;
        M2_BufferGPU_MGS1 commandHeader {}, auxiliaryHeader {}, vertexHeader {};
        M2_SceneGPU_MGS1 replay {};
        std::array<size_t, 2> sampleIndices {};
        bool paired = false;
        bool committed = false;
        unsigned interpolatedFaces = 0, deferredFaces = 0, billboardFaces = 0, deferredBillboards = 0;
        std::array<unsigned, 4> deferrals {};
        unsigned restoredFaces = 0, culledFaces = 0, rejectedCandidates = 0;
        std::set<FaceIdentity> restoredIdentities;
        std::map<unsigned, RestoredBinding> restoredBindings;
        std::map<std::tuple<uint64_t, uint64_t, FaceIdentity>, bool> coverage;

        unsigned ChangedVertices() const;
    };

    enum class Mode
    {
        Original,
        NewFrame,
        Intermediate
    };

    class BorrowedScene
    {
        M2_EmuGPU_MGS1 & gpu;
        M2_SceneGPU_MGS1 *original;
        M2_BufferGPU_MGS1 *vertices = nullptr;
        void *data = nullptr;

    public:
        BorrowedScene(M2_EmuGPU_MGS1 & gpu, Frame & frame, Mode mode);
        ~BorrowedScene();
        void Submitted();
        BorrowedScene(const BorrowedScene &) = delete;
        BorrowedScene & operator=(const BorrowedScene &) = delete;
    };

    class Runtime
    {
        struct CachedFace
        {
            unsigned start;
            uint32_t address;
            FaceIdentity identity;
            std::array<M2_VertexGPU_MGS1, 6> vertices;
            std::array<unsigned, 8> material;
            MGS1FrameVisibility::State state;
            MGS1FrameVisibility::Culling culling;
            bool whole;
            std::shared_ptr<const Face> blueprint;
        };
        struct Sample
        {
            uint64_t tick, availableTick;
            std::shared_ptr<const Snapshot> pose;
            std::map<NativeKey, M2_VertexGPU_MGS1> native;
            std::vector<CachedFace> faces;
            std::map<FaceIdentity, std::vector<size_t>> groups;
        };
        std::deque<Sample> history;
        std::optional<InterpolatedPose> renderPose;
        Lifetimes lifetimes;
        std::set<uint32_t> owners;
        std::shared_ptr<const Snapshot> latest;
        std::shared_ptr<const Snapshot> pendingPose;
        std::unique_ptr<Frame> frame;
        std::vector<Binding> pending;
        const M2_BufferGPU_MGS1 *pendingBuffer = nullptr;
        const void *pendingData = nullptr;
        uint64_t generation = 0, tick = 0, latestTick = 0, completedTick = 0;
        uint64_t pendingTick = 0, pendingCompletedTick = 0, presentationTick = 0;
        bool clocked = false;
        const char *reason = "startup";
        bool enabled, eligible = false, queueDirty = false, rendererStopped = false;
        unsigned lastUnits = 0;
        std::optional<uint32_t> groupMask;
        bool groupMaskChecked = false;

        static void Validate(const M2_BufferGPU_MGS1 *buffer);
        static bool GeometryMatches(const M2_SceneGPU_MGS1 & a, const M2_SceneGPU_MGS1 & b);
        static const char *Discontinuity(const Snapshot & a, const Snapshot & b);

    public:
        explicit Runtime(bool enabled) : enabled(enabled) {}
        bool Enabled() const { return enabled; }
        uint64_t PoseGeneration() const { return latest ? latest->generation : 0; }
        uint64_t EmulatedTick() const { return tick; }
        unsigned RenderUnits() const { return lastUnits; }
        const char *Reason() const { return reason; }
        void Tick(uint64_t value);
        void Disable();
        void Clear(const char *why = "reset");
        bool RendererState(uint32_t stopped);
        bool RetireVertices(const M2_BufferGPU_MGS1 & vertices, unsigned length);
        void Begin(unsigned units, bool movie, bool priming = false);
        bool QueueChanged(std::span<const unsigned char> ram, uint32_t channel);
        void Pose(std::span<const unsigned char> ram, uint32_t channel, unsigned bank, double scaleX, bool movie,
            uint64_t sourceTick, const std::map<uint32_t, Division> & divisions = {});
        void Polygon(const MGS1RenderCaptureSource::Match & source, unsigned words, const M2_BufferGPU_MGS1 & vertices,
            unsigned first);

        Mode Prepare(M2_EmuGPU_MGS1 & gpu);
        void SampleTimeline();
        void Interpolate(double phase);

    private:
        static std::array<unsigned, 8> Material(const Face & face);
        void CacheFaces();
        bool ProjectCandidate(const CachedFace & face, const Snapshot & owner, const InterpolatedPose *pose,
            std::array<M2_VertexGPU_MGS1, 6> & output) const;
        bool ExtendsCoverage(const Sample & sample, const std::vector<size_t> & indices, const Sample & native,
            const std::vector<size_t> & live) const;
        bool ComputeCoverage(const Sample & sample, const std::vector<size_t> & indices, const Sample & native,
            const std::vector<size_t> & live) const;
        Sample PanoramaFill(const std::vector<CachedFace> & current, std::set<uint32_t> & fallback) const;
        void Visibility();

    public:
        Frame & Output();
        void Commit(M2_SceneGPU_MGS1 & scene);
    };
} // namespace MGS1FrameInterpolation

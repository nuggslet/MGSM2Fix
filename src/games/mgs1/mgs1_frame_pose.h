#pragma once

#include "mgs1_frame_math.h"
#include "mgs1_frame_visibility.h"
#include "mgs1_render_capture_source.h"
#include <bit>
#include <map>
#include <set>
#include <string_view>
#include <tuple>
#include <vector>

namespace MGS1FramePose
{
    using namespace MGS1FrameMath;

    class Memory
    {
        std::span<const unsigned char> bytes;

    public:
        explicit Memory(std::span<const unsigned char> data) : bytes(data) {}
        template<typename T>
        T Read(uint32_t address) const
        {
            address &= 0x1FFFFFFF;
            if (address > bytes.size() || sizeof(T) > bytes.size() - address) {
                throw std::runtime_error("render object extends outside guest RAM");
            }
            T value;
            std::memcpy(&value, bytes.data() + address, sizeof(T));
            return value;
        }
        uint32_t Pointer(uint32_t address) const { return Read<uint32_t>(address) & 0x1FFFFFFF; }
        Transform Matrix(uint32_t address) const { return Transform::From(Read<MGS1FreecamCamera::Matrix>(address)); }
        bool Contains(uint32_t address, size_t size) const
        {
            return address <= bytes.size() && size <= bytes.size() - address;
        }
        bool NamedActor(uint32_t address, std::string_view name) const;
    };

    std::optional<uint32_t> FindRadiusCallback(std::span<const unsigned char> bytes, uint32_t channel);
    std::optional<uint32_t> FindActorLists(std::span<const unsigned char> bytes);
    int PanoramaYaw(int x, int z);
    int PanoramaSqrt(unsigned value);
    std::set<uint32_t> PrimitiveOwners(const Memory & ram, uint32_t channel);
    std::set<uint32_t> Owners(const Memory & ram, uint32_t channel);

    class Lifetimes
    {
        struct Trail
        {
            uint64_t owner = 0;
            uint32_t positions = 0;
            unsigned cursor = 0;
            std::array<uint64_t, 8> epochs {};
            std::array<std::array<int16_t, 4>, 32> points {};
        };
        std::map<uint32_t, uint64_t> epochs;
        std::map<uint32_t, Trail> trails;
        uint64_t next = 0;

    public:
        void Observe(const std::set<uint32_t> & owners);
        uint64_t Epoch(uint32_t owner) const { return epochs.at(owner); }
        const std::array<uint64_t, 8> & ObserveTrail(
            uint32_t owner, uint32_t positions, unsigned cursor, const std::array<std::array<int16_t, 4>, 32> & points);
    };

    struct Key
    {
        uint64_t epoch;
        uint32_t root, model, vertices;
        uint64_t index;
        bool Primitive() const { return (index & 0x4000000000000000ULL) != 0; }
        bool Billboard() const { return Primitive() && (index & 0x2000000000000000ULL) != 0; }
        bool Line() const { return Primitive() && (index & 0x1000000000000000ULL) != 0; }
        bool Panorama() const { return Primitive() && (index & 0x0800000000000000ULL) != 0; }
        auto operator<=>(const Key &) const = default;
    };
    struct Root
    {
        Transform world, screen;
        bool calibrated = true;
    };
    enum class Projection
    {
        World,
        ScreenRectangle,
        Radius,
        InverseLight,
        Stun,
        Panorama,
        PanoramaClamped
    };
    struct Vertex
    {
        Key key {};
        Vector local;
        std::array<Key, 4> parents {};
        Vector offset;
        Projection projection = Projection::World;
        Vector parameters;
    };
    struct Division
    {
        uint32_t address, parent;
        std::array<std::array<int32_t, 3>, 4> local;
    };
    struct DivisionWriter
    {
        uint32_t begin, end;
        bool Contains(uint32_t pc) const { return (pc & 0x1FFFFFFF) >= begin && (pc & 0x1FFFFFFF) < end; }
    };

    std::optional<uint32_t> FindGroupMask(std::span<const unsigned char> bytes);
    std::optional<DivisionWriter> FindDivisionWriter(std::span<const unsigned char> bytes);

    struct FaceIdentity
    {
        uint64_t epoch = 0;
        uint32_t root = 0, part = 0, model = 0, vertices = 0, index = 0;
        auto operator<=>(const FaceIdentity &) const = default;
    };

    struct Face
    {
        std::array<uint32_t, 12> packet {};
        unsigned words = 12;
        uint32_t root = 0, model = 0, vertices = 0, parentPackets = 0;
        uint64_t epoch = 0;
        std::array<unsigned char, 4> indices {};
        std::array<std::array<int16_t, 4>, 4> local {};
        std::array<Vertex, 4> sources {};
        FaceIdentity identity;
        MGS1FrameVisibility::Culling culling = MGS1FrameVisibility::Culling::None;

        Vertex Direct(unsigned index) const
        {
            const auto & point = local[index];
            return { { epoch, root, model, vertices, indices[index] },
                { double(point[0]), double(point[1]), double(point[2]) } };
        }
    };

    struct Snapshot
    {
        struct Panorama
        {
            uint64_t epoch = 0;
            uint32_t owner = 0, actor = 0, image = 0;
            unsigned width = 0, height = 0, tileWidth = 0, tileHeight = 0, columns = 0, rows = 0;
            bool clamped = false;
            Vector parameters, direction;
            std::array<uint32_t, 9> packet {};
            std::array<std::array<uint32_t, 4>, 256> materials {};
            std::vector<unsigned char> tiles;

            bool Compatible(const Panorama & other) const;
            Face Cell(unsigned index) const;
        };
        uint64_t generation = 0;
        uint64_t sceneEpoch = 0;
        unsigned bank = 0;
        double screen = 0, scaleX = 1;
        Transform camera;
        std::optional<Transform> correction;
        std::map<uint32_t, Root> roots;
        std::map<uint32_t, Face> faces;
        std::set<uint32_t> unavailableFaces;
        std::map<FaceIdentity, uint32_t> residentFaces;
        std::map<Key, std::pair<Vertex, Root>> vertices;
        std::map<uint32_t, Panorama> panoramas;

        static Vector PanoramaDirection(const Vector & forward, double width);

        Vector Position(const Vertex & vertex) const;

        bool CanProject(const Vertex & vertex, const Vector & point) const;

        Vector Project(const Vertex & vertex, const Vector & point) const;

        void Divisions(std::span<const unsigned char> bytes, const std::map<uint32_t, Division> & divisions);

        std::optional<Vertex> Previous(const Snapshot & current, const Vertex & vertex) const;

        std::optional<Face> Resident(const FaceIdentity & identity) const;

        bool ReadPanorama(const Memory & ram, uint32_t actor, uint32_t owner, const Transform & view,
            const Transform & nativeEye, Lifetimes & lifetimes);

        void Primitives(const Memory & ram, const std::set<uint32_t> & owners, const Transform & view,
            Lifetimes & lifetimes, uint32_t groups, std::span<const unsigned char> bytes, uint32_t channel);

        std::optional<Vertex> Resolve(
            uint32_t address, unsigned index, std::set<std::pair<uint32_t, unsigned>> & seen) const;

        static Snapshot Read(std::span<const unsigned char> data, uint32_t channel, unsigned bank, double scaleX,
            uint64_t generation, Lifetimes & lifetimes, std::optional<uint32_t> groups = {});
    };

    class InterpolatedPose
    {
        std::map<uint32_t, Transform> screens;
        Vector panoramaForward;
        double phase;

    public:
        InterpolatedPose(const Snapshot & a, const Snapshot & b, double phase);

        Vector Position(const Vertex & previous, const Vertex & current) const;
    };
} // namespace MGS1FramePose

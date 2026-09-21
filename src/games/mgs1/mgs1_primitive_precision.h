#pragma once

#include "mgs1_frame_pose.h"
#include "m2/psx.h"

namespace MGS1PrimitivePrecision
{
    struct Point
    {
        int x, y;
        auto operator<=>(const Point &) const = default;
    };

    struct Scale
    {
        int64_t numerator = 1, denominator = 1;
    };

    inline Point Project(const M2_EmuCoprocGTE & gte, const std::array<int16_t, 3> & local, Scale scale)
    {
        if (scale.numerator <= 0 || scale.numerator > 16384 || scale.denominator <= 0 || scale.denominator > 16384) {
            throw std::runtime_error("invalid primitive precision widescreen scale");
        }
        std::array<int64_t, 3> point {};
        for (unsigned row = 0; row < 3; ++row) {
            int64_t sum = 0;
            for (unsigned column = 0; column < 3; ++column) {
                const auto index = row * 3 + column;
                const auto rotation = static_cast<int16_t>(gte.RegCtrl[index / 2] >> ((index % 2) * 16));
                sum += int64_t(rotation) * local[column] * 16;
            }
            point[row] = std::bit_cast<int32_t>(static_cast<uint32_t>(sum >> 12) + gte.RegCtrl[5 + row] * 16u);
        }
        point[0] = std::clamp<int64_t>(point[0], -0x80000, 0x7FFFF);
        point[1] = std::clamp<int64_t>(point[1], -0x80000, 0x7FFFF);
        point[2] = std::clamp<int64_t>(point[2], 0, 0xFFFFF);
        point[0] = point[0] * scale.numerator / scale.denominator;
        const auto reciprocal = point[2]
            ? std::min<int64_t>(
                  0x20000, ((point[2] >> 1) + (int64_t(static_cast<uint16_t>(gte.RegCtrl[26])) << 20)) / point[2])
            : 0x20000;
        Point result;
        for (unsigned axis = 0; axis < 2; ++axis) {
            const auto projected =
                (int64_t(static_cast<int32_t>(gte.RegCtrl[24 + axis])) + ((reciprocal * point[axis]) >> 4)) >> 12;
            (axis ? result.y : result.x) = static_cast<int>(std::clamp<int64_t>(projected, -0x4000, 0x3FFF));
        }
        return result;
    }

    struct Key
    {
        std::array<int16_t, 3> local;
        uint32_t xy;
        auto operator<=>(const Key &) const = default;
    };

    class Witnesses
    {
        std::map<Key, std::optional<Point>> points;

    public:
        void Clear() { points.clear(); }
        const auto & Points() const { return points; }
        void Record(const Key & key, std::optional<Point> precise)
        {
            if (precise
                && (precise->x < -0x4000 || precise->x > 0x3FFF || precise->y < -0x4000 || precise->y > 0x3FFF)) {
                throw std::runtime_error("primitive precision witness is outside the native screen range");
            }
            const auto [found, inserted] = points.emplace(key, precise);
            if (!inserted && found->second != precise) {
                found->second.reset();
            }
            if (points.size() > 65536) {
                throw std::runtime_error("primitive precision exceeded its bounded vertex budget");
            }
        }
        void Observe(const M2_EmuCoprocGTE & gte, unsigned count, Scale scale)
        {
            if (!(gte.Instruction & 0x80000)) {
                return;
            }
            if (count != 1 && count != 3) {
                throw std::runtime_error("unverified native GTE projection count");
            }
            for (unsigned i = 0; i < count; ++i) {
                const Key key { { static_cast<int16_t>(gte.RegData[i * 2]),
                                    static_cast<int16_t>(gte.RegData[i * 2] >> 16),
                                    static_cast<int16_t>(gte.RegData[i * 2 + 1]) },
                    gte.RegData[15 - count + i] };
                Record(key, Project(gte, key.local, scale));
            }
        }
        std::optional<Point> Find(const Key & key) const
        {
            const auto found = points.find(key);
            return found == points.end() ? std::nullopt : found->second;
        }
    };

    struct Quad
    {
        std::array<uint32_t, 9> packet;
        std::array<Point, 4> precise;
    };

    using Sources = std::map<uint32_t, Quad>;

    inline Sources Read(std::span<const unsigned char> bytes, uint32_t channel, unsigned bank, uint32_t groups,
        const Witnesses & witnesses)
    {
        if (bank > 1) {
            throw std::runtime_error("invalid primitive precision packet bank");
        }
        const MGS1FramePose::Memory ram(bytes);
        if (ram.Read<int16_t>(channel + 0x56) < 0) {
            throw std::runtime_error("invalid primitive precision model queue bound");
        }
        Sources result;
        for (const auto owner : MGS1FramePose::PrimitiveOwners(ram, channel)) {
            const auto type = ram.Read<uint32_t>(owner + 0x24);
            const auto group = ram.Read<uint16_t>(owner + 0x28);
            if ((type != 0x12 && type != 0x1012) || ram.Pointer(owner + 0x50) || (group && !(group & groups))) {
                continue;
            }
            if (ram.Read<std::array<int16_t, 4>>(owner + 0x30) != std::array<int16_t, 4> { 40, 4, 8, 8 }) {
                throw std::runtime_error("unverified world FT4 packet layout");
            }
            const auto count = ram.Read<int16_t>(owner + 0x2A);
            if (count < 0 || count > 4096) {
                throw std::runtime_error("invalid world FT4 primitive count");
            }
            const auto vertices = ram.Pointer(owner + 0x38), packets = ram.Pointer(owner + 0x40 + bank * 4);
            if (!count || !packets) {
                continue;
            }
            if (!vertices || !ram.Contains(vertices, size_t(count) * 32)
                || !ram.Contains(packets, size_t(count) * 40)) {
                throw std::runtime_error("world FT4 precision source storage is outside guest RAM");
            }
            for (int i = 0; i < count; ++i) {
                const auto address = packets + static_cast<uint32_t>(i) * 40 + 4;
                Quad quad { ram.Read<std::array<uint32_t, 9>>(address), {} };
                if ((quad.packet[0] >> 24 & 0xFC) != 0x2C) {
                    continue;
                }
                bool exact = true;
                for (unsigned corner = 0; corner < 4; ++corner) {
                    const auto local =
                        ram.Read<std::array<int16_t, 3>>(vertices + static_cast<uint32_t>(i) * 32 + corner * 8);
                    const auto point = witnesses.Find({ local, quad.packet[1 + corner * 2] });
                    if (!point) {
                        exact = false;
                        break;
                    }
                    quad.precise[corner] = *point;
                }
                if (exact && !result.emplace(address, quad).second) {
                    throw std::runtime_error("overlapping world FT4 precision packet ownership");
                }
            }
        }
        return result;
    }

    inline bool Apply(const Sources & sources, const MGS1RenderCaptureSource::Match & source,
        std::span<const uint32_t> emitted, std::span<M2_VertexGPU_MGS1> vertices, bool highp)
    {
        if (!highp
            || (source.status != MGS1RenderCaptureSource::Status::Exact
                && source.status != MGS1RenderCaptureSource::Status::Rewritten)) {
            return false;
        }
        const auto found = sources.find(source.address);
        if (found == sources.end()) {
            return false;
        }
        const auto & quad = found->second;
        if (!std::equal(quad.packet.begin(), quad.packet.end(), source.words.begin())) {
            return false;
        }
        if (emitted.size() != 9) {
            return false;
        }
        for (unsigned corner = 0; corner < 4; ++corner) {
            if (emitted[1 + corner * 2] != quad.packet[1 + corner * 2]) {
                return false;
            }
        }
        if (vertices.empty()) {
            return false;
        }
        if (vertices.size() != 6 && vertices.size() != 12) {
            throw std::runtime_error("world FT4 precision emitted an unverified vertex layout");
        }
        std::array<Point, 4> correction;
        for (unsigned corner = 0; corner < 4; ++corner) {
            const auto xy = quad.packet[1 + corner * 2];
            correction[corner] = { quad.precise[corner].x - static_cast<int16_t>(xy) * 16,
                quad.precise[corner].y - static_cast<int16_t>(xy >> 16) * 16 };
        }
        constexpr std::array<unsigned, 6> corners { 0, 1, 2, 3, 2, 1 };
        for (unsigned i = 0; i < vertices.size(); ++i) {
            const auto & delta = correction[corners[i % 6]];
            const auto x = int(vertices[i].X) + delta.x, y = int(vertices[i].Y) + delta.y;
            if (x < -32768 || x > 32767 || y < -32768 || y > 32767) {
                return false;
            }
        }
        for (unsigned i = 0; i < vertices.size(); ++i) {
            const auto & delta = correction[corners[i % 6]];
            vertices[i].X = static_cast<int16_t>(vertices[i].X + delta.x);
            vertices[i].Y = static_cast<int16_t>(vertices[i].Y + delta.y);
        }
        return true;
    }
} // namespace MGS1PrimitivePrecision

#include "mgs1_frame_pose.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace MGS1FramePose
{
    bool Memory::NamedActor(uint32_t address, std::string_view name) const
    {
        if (!Contains(address, 0x20)) {
            return false;
        }
        const auto filename = Pointer(address + 0x14);
        return filename && Contains(filename, name.size() + 1)
            && !std::memcmp(bytes.data() + filename, name.data(), name.size()) && !bytes[filename + name.size()];
    }

    std::optional<uint32_t> FindRadiusCallback(std::span<const unsigned char> bytes, uint32_t channel)
    {
        const Memory ram(bytes);
        std::optional<uint32_t> found;
        const auto limit = std::min<size_t>(bytes.size(), 0xA0000);
        constexpr std::array<uint32_t, 16> standard { 0x00A04021, 0x24C6FFFF, 0x8C8B0038, 0x3C0D0000, 0x85AD0000,
            0x04C00055, 0x3C0C1F80, 0x24A50022, 0x3C091F80, 0x35290002, 0x8D230002, 0, 0x10600046, 0, 0x85620006, 0 };
        constexpr std::array<uint32_t, 16> integral { 0x00A04821, 0x24C6FFFF, 0x3C020000, 0x8C8B0038, 0x844D0000,
            0x04C00051, 0x3C0C1F80, 0x24A50022, 0x01804021, 0x35080002, 0x8D030002, 0, 0x10600042, 0, 0x85620006, 0 };
        for (uint32_t at = 0x10064; at + 16 <= limit; at += 4) {
            if (ram.Read<uint32_t>(at + 8) != 0xAC430050 || (ram.Read<uint32_t>(at + 12) & 0xFFE0FFFF) != 0xA4400048
                || ram.Read<uint32_t>(at) >> 16 != 0x3C03 || ram.Read<uint32_t>(at + 4) >> 16 != 0x2463) {
                continue;
            }
            bool factory = false;
            for (auto call = at - 100; call < at; call += 4) {
                factory = factory || ram.Read<uint32_t>(call) == 0x24042012;
            }
            if (!factory) {
                continue;
            }
            const auto callback = ((ram.Read<uint32_t>(at) << 16)
                                      + static_cast<uint32_t>(static_cast<int16_t>(ram.Read<uint32_t>(at + 4))))
                & 0x1FFFFFFF;
            if (!ram.Contains(callback, sizeof(standard))) {
                continue;
            }
            const bool alternate = ram.Read<uint32_t>(callback) == integral[0];
            const auto & signature = alternate ? integral : standard;
            bool matches = true;
            for (unsigned i = 0; i < signature.size(); ++i) {
                const auto mask = i == 4 || i == (alternate ? 2u : 3u) ? 0xFFFF0000u : ~0u;
                matches = matches && (ram.Read<uint32_t>(callback + i * 4) & mask) == signature[i];
            }
            if (!matches) {
                continue;
            }
            const auto screen = ((ram.Read<uint32_t>(callback + (alternate ? 8 : 12)) << 16)
                                    + static_cast<uint32_t>(static_cast<int16_t>(ram.Read<uint32_t>(callback + 16))))
                & 0x1FFFFFFF;
            if (screen != channel + 0x50) {
                continue;
            }
            if (found && *found != callback) {
                throw std::runtime_error("individual-radius primitive callback is ambiguous");
            }
            found = callback;
        }
        return found;
    }

    std::optional<uint32_t> FindActorLists(std::span<const unsigned char> bytes)
    {
        const Memory ram(bytes);
        std::optional<uint32_t> found;
        const auto limit = std::min<size_t>(bytes.size(), 0xA0000);
        for (uint32_t at = 0x10014; at + 12 <= limit; at += 4) {
            if (ram.Read<uint32_t>(at) != 0x24830042 || ram.Read<uint32_t>(at + 4) != 0x24820020
                || ram.Read<uint32_t>(at + 8) != 0xAC800000) {
                continue;
            }
            uint32_t high = ram.Read<uint32_t>(at - 12), low = ram.Read<uint32_t>(at - 8);
            if (high >> 16 != 0x3C04 || low >> 16 != 0x2484) {
                high = ram.Read<uint32_t>(at - 20);
                low = ram.Read<uint32_t>(at - 16);
                if (high >> 16 != 0x3C02 || low >> 16 != 0x2444) {
                    continue;
                }
            }
            const auto address = ((high << 16) + static_cast<uint32_t>(static_cast<int16_t>(low))) & 0x1FFFFFFF;
            if (!ram.Contains(address, 9 * 0x44) || (found && *found != address)) {
                throw std::runtime_error("invalid or ambiguous guest actor lists");
            }
            found = address;
        }
        return found;
    }

    namespace
    {
        std::map<uint32_t, uint32_t> PanoramaActors(std::span<const unsigned char> bytes)
        {
            std::map<uint32_t, uint32_t> result;
            const auto lists = FindActorLists(bytes);
            if (!lists) {
                return result;
            }
            const Memory ram(bytes);
            std::set<uint32_t> visited;
            for (unsigned level = 0; level < 9; ++level) {
                const auto head = *lists + level * 0x44, end = head + 0x20;
                auto previous = head;
                for (auto actor = ram.Pointer(head + 4); actor && actor != end; actor = ram.Pointer(actor + 4)) {
                    if (!ram.Contains(actor, 0x20) || !visited.insert(actor).second || visited.size() > 4096
                        || ram.Pointer(actor) != previous) {
                        throw std::runtime_error("invalid guest panorama actor-list ownership");
                    }
                    previous = actor;
                    if (ram.NamedActor(actor, "sphere.c") || ram.NamedActor(actor, "sphere2.c")) {
                        if (!result.emplace(ram.Pointer(actor + 0x20), actor).second) {
                            throw std::runtime_error("multiple panorama actors own the same primitive");
                        }
                    }
                }
            }
            return result;
        }

        std::optional<std::pair<uint32_t, uint32_t>> PanoramaGlobals(const Memory & ram, uint32_t act)
        {
            if (!ram.Contains(act, 0x180)) {
                return {};
            }
            uint32_t helper = 0;
            std::optional<uint32_t> scroll, elevation;
            for (unsigned i = 0; i < 0x180; i += 4) {
                const auto word = ram.Read<uint32_t>(act + i);
                if (!helper && word >> 26 == 3) {
                    helper = (word & 0x3FFFFFF) * 4;
                }
                if (i && word >> 16 == 0xA422 && ram.Read<uint32_t>(act + i - 4) >> 16 == 0x3C01) {
                    const auto address =
                        ((ram.Read<uint32_t>(act + i - 4) << 16) + static_cast<uint32_t>(static_cast<int16_t>(word)))
                        & 0x1FFFFFFF;
                    if (scroll && *scroll != address) {
                        return {};
                    }
                    scroll = address;
                }
            }
            if (!helper || !ram.Contains(helper, 0x120) || !scroll) {
                return {};
            }
            for (unsigned i = 4; i < 0x120; i += 4) {
                const auto word = ram.Read<uint32_t>(helper + i);
                if (word >> 16 != 0x9484 || ram.Read<uint32_t>(helper + i - 4) >> 16 != 0x3C04) {
                    continue;
                }
                const auto address =
                    ((ram.Read<uint32_t>(helper + i - 4) << 16) + static_cast<uint32_t>(static_cast<int16_t>(word)))
                    & 0x1FFFFFFF;
                if (elevation && *elevation != address) {
                    return {};
                }
                elevation = address;
            }
            if (!elevation || !ram.Contains(*scroll, 2) || !ram.Contains(*elevation, 2)) {
                return {};
            }
            return std::pair { *scroll, *elevation };
        }

        std::set<uint32_t> ModelOwners(const Memory & ram, uint32_t channel)
        {
            const int count = ram.Read<int16_t>(channel + 0x56), size = ram.Read<int16_t>(channel + 0x52);
            if (count < 0 || size < count || size > 256) {
                throw std::runtime_error("invalid world object queue bounds");
            }
            const auto queue = ram.Pointer(channel + 0x58);
            std::set<uint32_t> owners;
            for (int i = 0; i < count; ++i) {
                const auto owner = ram.Pointer(queue + static_cast<uint32_t>(i) * 4);
                if (!owner || !owners.insert(owner).second) {
                    throw std::runtime_error("invalid world object queue identity");
                }
            }
            return owners;
        }
    } // namespace

    int PanoramaYaw(int x, int z)
    {
        // Match the native SDK's quantized lookup, not a continuous angle.
        const auto ax = static_cast<unsigned>(std::abs(x)), az = static_cast<unsigned>(std::abs(z));
        if (!ax && !az) {
            return 0;
        }
        const auto ratio = 1024 * std::min(ax, az) / std::max(ax, az);
        const auto angle = static_cast<int>(
            std::floor(static_cast<float>(double(std::atan2(float(ratio), 1024.0f)) * 651.8986469044033 + 0.5)));
        int yaw = ax < az ? angle : 1024 - angle;
        if (z < 0) {
            yaw = 2048 - yaw;
        }
        if (x < 0) {
            yaw = -yaw;
        }
        return yaw & 4095;
    }

    int PanoramaSqrt(unsigned value)
    {
        // The SDK uses an even exponent and a 64..255 mantissa table.
        if (!value) {
            return 0;
        }
        const auto leading = static_cast<unsigned>(std::countl_zero(value)) & ~1u;
        const auto index = leading < 24 ? value >> (24 - leading) : value << (leading - 24);
        const auto entry = static_cast<unsigned>(std::sqrt(float(index) / 256) * 8192);
        return static_cast<int>((entry << ((31 - leading) / 2)) >> 12);
    }

    std::set<uint32_t> PrimitiveOwners(const Memory & ram, uint32_t channel)
    {
        const int begin = ram.Read<int16_t>(channel + 0x54), size = ram.Read<int16_t>(channel + 0x52);
        if (begin < ram.Read<int16_t>(channel + 0x56) || begin > size || size > 256) {
            throw std::runtime_error("invalid world primitive queue bounds");
        }
        const auto queue = ram.Pointer(channel + 0x58);
        std::set<uint32_t> owners;
        for (int i = begin; i < size; ++i) {
            const auto owner = ram.Pointer(queue + static_cast<uint32_t>(i) * 4);
            if (!owner || !owners.insert(owner).second) {
                throw std::runtime_error("invalid world primitive queue identity");
            }
        }
        return owners;
    }

    std::set<uint32_t> Owners(const Memory & ram, uint32_t channel)
    {
        auto owners = ModelOwners(ram, channel);
        for (auto primitive : PrimitiveOwners(ram, channel)) {
            if (!owners.insert(primitive).second) {
                throw std::runtime_error("overlapping model and primitive ownership");
            }
        }
        return owners;
    }

    void Lifetimes::Observe(const std::set<uint32_t> & owners)
    {
        std::erase_if(epochs, [&](const auto & entry) { return !owners.contains(entry.first); });
        std::erase_if(trails, [&](const auto & entry) { return !owners.contains(entry.first); });
        for (auto owner : owners) {
            if (!epochs.contains(owner)) {
                epochs.emplace(owner, ++next);
            }
        }
    }

    const std::array<uint64_t, 8> & Lifetimes::ObserveTrail(
        uint32_t owner, uint32_t positions, unsigned cursor, const std::array<std::array<int16_t, 4>, 32> & points)
    {
        auto & trail = trails[owner];
        const bool fresh = trail.owner != Epoch(owner) || trail.positions != positions;
        const auto advance = (cursor + 8 - trail.cursor) % 8;
        for (unsigned slot = 0; slot < 8; ++slot) {
            bool changed = false;
            for (unsigned v = 0; v < 4; ++v) {
                for (unsigned axis = 0; axis < 3; ++axis) {
                    changed = changed || points[slot * 4 + v][axis] != trail.points[slot * 4 + v][axis];
                }
            }
            const auto age = (cursor + 8 - slot) % 8;
            if (fresh || changed || age < advance) {
                trail.epochs[slot] = ++next;
            }
        }
        trail.owner = Epoch(owner);
        trail.positions = positions;
        trail.cursor = cursor;
        trail.points = points;
        return trail.epochs;
    }

    std::optional<uint32_t> FindGroupMask(std::span<const unsigned char> bytes)
    {
        Memory ram(bytes);
        std::optional<uint32_t> found;
        const auto limit = std::min<size_t>(bytes.size(), 0xA0000);
        for (uint32_t at = 0x100C0; at + 20 <= limit; at += 4) {
            const auto group = ram.Read<uint32_t>(at + 12);
            if ((ram.Read<uint32_t>(at) & 0xFC1FFFFF) != 0x9402002C || ram.Read<uint32_t>(at + 4)
                || ram.Read<uint32_t>(at + 8) != 0x10400003 || (group & 0xFFE0FFFF) != 0x00401024
                || ram.Read<uint32_t>(at + 16) >> 16 != 0x1040) {
                continue;
            }
            const auto reg = (group >> 16) & 31;
            for (uint32_t load = at - 8; load >= at - 192; load -= 4) {
                const auto word = ram.Read<uint32_t>(load);
                if (word >> 16 != (0x3C00u | reg)) {
                    continue;
                }
                const auto next = ram.Read<uint32_t>(load + 4);
                if (next >> 16 != (0x8C00u | (reg << 5) | reg)) {
                    continue;
                }
                const auto address = ((word << 16) + static_cast<uint32_t>(static_cast<int16_t>(next))) & 0x1FFFFFFF;
                ram.Read<uint32_t>(address);
                if (found && *found != address) {
                    throw std::runtime_error("world visibility group mask is ambiguous");
                }
                found = address;
                break;
            }
        }
        return found;
    }

    std::optional<DivisionWriter> FindDivisionWriter(std::span<const unsigned char> bytes)
    {
        Memory ram(bytes);
        std::optional<DivisionWriter> found;
        constexpr std::array<uint32_t, 8> signature { 0x8E02000C, 0x8E030020, 0xACE20008, 0xACE30014, 0x8E020048,
            0x8E03005C, 0xACE20020, 0xACE3002C };
        const auto limit = std::min<size_t>(bytes.size(), 0xA0000);
        for (uint32_t address = 0x10000; address + sizeof(signature) <= limit; address += 4) {
            if (ram.Read<std::array<uint32_t, 8>>(address) != signature) {
                continue;
            }
            uint32_t begin = address, end = address;
            while (begin > address - 640) {
                begin -= 4;
                const auto word = ram.Read<uint32_t>(begin);
                if ((word >> 16) == 0x27BD && (word & 0x8000)) {
                    break;
                }
            }
            while (end + 8 <= limit && end < address + 512) {
                if (ram.Read<uint32_t>(end) == 0x03E00008) {
                    break;
                }
                end += 4;
            }
            if (begin <= address - 640 || end >= address + 512 || end + 8 > limit || found) {
                throw std::runtime_error("subdivision writer has ambiguous or incomplete guest boundaries");
            }
            found = DivisionWriter { begin, end + 8 };
        }
        return found;
    }

    bool Snapshot::Panorama::Compatible(const Panorama & other) const
    {
        return epoch == other.epoch && actor == other.actor && image == other.image && width == other.width
            && height == other.height && tileWidth == other.tileWidth && tileHeight == other.tileHeight
            && clamped == other.clamped
            && std::abs(std::remainder(direction.x - other.direction.x, double(width))) <= 320 - 2 * double(tileWidth)
            && std::abs(direction.y - other.direction.y) <= 224 - 2 * double(tileHeight);
    }

    Face Snapshot::Panorama::Cell(unsigned index) const
    {
        Face face;
        face.words = 9;
        face.root = owner;
        face.model = actor;
        face.vertices = image;
        face.epoch = epoch;
        face.identity = { epoch, owner, owner, actor, image, index };
        std::copy(packet.begin(), packet.end(), face.packet.begin());
        const auto column = index % columns, row = index / columns;
        const auto & material = materials.at(tiles.at(std::min(row, rows - 1) * columns + column));
        for (unsigned v = 0; v < 4; ++v) {
            face.packet[2 + 2 * v] = material[v];
            auto & vertex = face.sources[v];
            vertex.key = { epoch, owner, actor, image, 0x4800000000000000ULL | (uint64_t(index) * 4 + v) };
            vertex.local = { double(column * tileWidth + (v & 1 ? tileWidth : 0)),
                double(row * tileHeight + (v & 2 ? tileHeight : 0)), 0 };
            vertex.offset = { double(column * tileWidth) + double(tileWidth) / 2, double(width), double(height) };
            vertex.projection = clamped ? Projection::PanoramaClamped : Projection::Panorama;
            vertex.parameters = parameters;
        }
        return face;
    }

    Vector Snapshot::PanoramaDirection(const Vector & forward, double width)
    {
        return { -std::atan2(forward.x, forward.z) * width / (2 * 3.14159265358979323846) - 1,
            -forward.y * 285 / std::max(std::hypot(forward.x, forward.z), 1.0 / 4096), 0 };
    }

    Vector Snapshot::Position(const Vertex & vertex) const
    {
        if (vertex.key.Panorama()) {
            return { camera.r[2], camera.r[5], camera.r[8] };
        }
        const auto point = roots.at(vertex.key.root).screen.Point(vertex.local);
        return vertex.projection == Projection::World ? point + vertex.offset : point;
    }

    bool Snapshot::CanProject(const Vertex & vertex, const Vector & point) const
    {
        if (vertex.key.Panorama()) {
            return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
        }
        return MGS1FrameMath::CanProject(
            vertex.projection == Projection::World ? point - vertex.offset : point, screen);
    }

    Vector Snapshot::Project(const Vertex & vertex, const Vector & point) const
    {
        if (vertex.key.Panorama()) {
            const auto direction = PanoramaDirection(point, vertex.offset.y) + vertex.parameters;
            const auto center = direction.x + vertex.parameters.z;
            const auto x =
                center + std::remainder(vertex.offset.x - center, vertex.offset.y) + vertex.local.x - vertex.offset.x;
            auto top = direction.y + vertex.offset.z / 2 - 112;
            if (vertex.projection == Projection::PanoramaClamped) {
                top = std::max(top, 0.0);
            }
            return { (x - center) * 16, (vertex.local.y - top - 112) * 16, 0 };
        }
        if (vertex.projection == Projection::InverseLight || vertex.projection == Projection::Stun) {
            const auto light = MGS1FrameMath::Project(point, screen, 1);
            const double x = std::clamp(light.x / 16, -1024.0, 1023.0);
            const double y = std::clamp(light.y / 16, -1024.0, 1023.0);
            double cx, cy;
            if (vertex.projection == Projection::Stun) {
                cx = x * (1 - vertex.parameters.x / 16);
                cy = y * (1 - vertex.parameters.x / 16);
            } else {
                const auto sx = y == 0 ? 0 : std::copysign(std::abs(x * 112 / y), x) * vertex.parameters.x / 100;
                const auto sy = x == 0 ? 0 : std::copysign(std::abs(y * 160 / x), y) * vertex.parameters.x / 100;
                constexpr std::array<double, 8> weights { 1.0 / 6, 1.0 / 3, 0.5, 2.0 / 3, 5.0 / 6, 1, -0.25, -0.5 };
                const auto weight = weights.at(static_cast<size_t>(vertex.parameters.y));
                cx = x - sx * weight;
                cy = y - sy * weight;
            }
            return { (cx + vertex.offset.x) * screen / 320 * scaleX * 16, (cy + vertex.offset.y) * screen / 320 * 16,
                160 };
        }
        auto projected = MGS1FrameMath::Project(
            vertex.projection == Projection::World ? point - vertex.offset : point, screen, scaleX);
        if (vertex.projection == Projection::ScreenRectangle || vertex.projection == Projection::Radius) {
            const auto scale = vertex.projection == Projection::Radius ? screen / point.z : 1;
            projected.x = std::clamp(projected.x, -16384.0, 16368.0) + vertex.offset.x * scale * 16;
            projected.y = std::clamp(projected.y, -16384.0, 16368.0) + vertex.offset.y * scale * 16;
            if (vertex.projection == Projection::Radius) {
                projected.x = std::clamp(projected.x, -16384.0, 16368.0);
                projected.y = std::clamp(projected.y, -16384.0, 16368.0);
            }
            return projected;
        }
        if (vertex.key.Billboard()) {
            // The guest projects/clamps the anchor before expanding an unrotated camera-facing rectangle.
            projected.x = std::clamp(projected.x, -16384.0, 16368.0) + vertex.offset.x * screen * scaleX * 16 / point.z;
            projected.y = std::clamp(projected.y, -16384.0, 16368.0) + vertex.offset.y * screen * 16 / point.z;
        }
        if (vertex.key.Primitive()) {
            // World primitives retain the guest GTE's 11-bit screen-coordinate saturation.
            projected.x = std::clamp(projected.x, -16384.0, 16368.0);
            projected.y = std::clamp(projected.y, -16384.0, 16368.0);
        }
        return projected;
    }

    void Snapshot::Divisions(std::span<const unsigned char> bytes, const std::map<uint32_t, Division> & divisions)
    {
        Memory ram(bytes);
        for (const auto & [address, division] : divisions) {
            const auto packet = ram.Read<std::array<uint32_t, 12>>(address);
            for (const auto & local : division.local) {
                if (std::ranges::any_of(local, [](int32_t value) { return value < -524288 || value > 524287; })) {
                    throw std::runtime_error("subdivision local coordinate exceeds the verified SVECTOR range");
                }
            }
            if (faces.contains(address) || unavailableFaces.contains(address)) {
                throw std::runtime_error("subdivision packet overlaps an existing model packet");
            }
            const auto parent = faces.find(division.parent);
            if (parent == faces.end()) {
                if (!unavailableFaces.contains(division.parent)) {
                    throw std::runtime_error("subdivision parent is not owned by the completed model pose");
                }
                unavailableFaces.insert(address);
                continue;
            }
            Face face = parent->second;
            face.packet = packet;
            for (unsigned i = 0; i < 4; ++i) {
                const auto & local = division.local[i];
                Vertex vertex { { face.epoch, face.root, face.model, face.vertices,
                                    0x8000000000000000ULL | (uint64_t(uint32_t(local[0])) & 0xFFFFF)
                                        | ((uint64_t(uint32_t(local[1])) & 0xFFFFF) << 20)
                                        | ((uint64_t(uint32_t(local[2])) & 0xFFFFF) << 40) },
                    { double(local[0]) / 16, double(local[1]) / 16, double(local[2]) / 16 } };
                for (unsigned j = 0; j < 4; ++j) {
                    const auto & source = parent->second.sources[j];
                    if (source.key.root != face.root) {
                        throw std::runtime_error("subdivision uses an unsupported indirect model transform");
                    }
                    vertex.parents[j] = source.key;
                }
                for (const auto & source : parent->second.sources) {
                    if ((source.local - vertex.local).Length() == 0) {
                        vertex = source;
                        break;
                    }
                }
                face.sources[i] = vertex;
                vertices.emplace(vertex.key, std::pair { vertex, roots.at(vertex.key.root) });
            }
            if (!faces.emplace(address, std::move(face)).second) {
                throw std::runtime_error("subdivision packet overlaps an existing model packet");
            }
        }
    }

    std::optional<Vertex> Snapshot::Previous(const Snapshot & current, const Vertex & vertex) const
    {
        if (vertex.key.Panorama()) {
            const auto before = panoramas.find(vertex.key.root), after = current.panoramas.find(vertex.key.root);
            if (before == panoramas.end() || after == current.panoramas.end()
                || !before->second.Compatible(after->second) || vertex.key.epoch != before->second.epoch
                || vertex.key.model != before->second.actor || vertex.key.vertices != before->second.image) {
                return {};
            }
            return before->second.Cell(static_cast<unsigned>(vertex.key.index >> 2)).sources[vertex.key.index & 3];
        }
        if (vertex.key.index & 0x8000000000000000ULL) {
            for (const auto & parent : vertex.parents) {
                const auto before = vertices.find(parent), after = current.vertices.find(parent);
                if (before == vertices.end() || after == current.vertices.end()
                    || (before->second.first.local - after->second.first.local).Length() != 0) {
                    return {};
                }
            }
            return vertex;
        }
        const auto found = vertices.find(vertex.key);
        return found == vertices.end() || found->second.first.projection != vertex.projection ? std::optional<Vertex> {}
                                                                                              : found->second.first;
    }

    std::optional<Face> Snapshot::Resident(const FaceIdentity & identity) const
    {
        const auto found = residentFaces.find(identity);
        if (found != residentFaces.end()) {
            return faces.at(found->second);
        }
        const auto panorama = panoramas.find(identity.root);
        if (panorama == panoramas.end()) {
            return {};
        }
        const auto face = panorama->second.Cell(identity.index);
        return face.identity == identity ? std::optional<Face> { face } : std::nullopt;
    }

    bool Snapshot::ReadPanorama(const Memory & ram, uint32_t actor, uint32_t owner, const Transform & view,
        const Transform & nativeEye, Lifetimes & lifetimes)
    {
        const auto image = ram.Pointer(actor + 0x24), packets = ram.Pointer(owner + 0x40 + bank * 4);
        if (!image || !packets || ram.Pointer(owner + 0x50)
            || ram.Read<std::array<int16_t, 4>>(owner + 0x30) != std::array<int16_t, 4> { 40, 4, 8, 8 }) {
            return false;
        }
        const auto globals = PanoramaGlobals(ram, ram.Pointer(actor + 8));
        if (!globals) {
            return false;
        }
        Panorama panorama;
        panorama.epoch = lifetimes.Epoch(owner);
        panorama.owner = owner;
        panorama.actor = actor;
        panorama.image = image;
        panorama.clamped = ram.NamedActor(actor, "sphere2.c");
        panorama.width = ram.Read<uint16_t>(image);
        panorama.height = ram.Read<uint16_t>(image + 2);
        panorama.tileWidth = ram.Read<uint16_t>(image + 4);
        panorama.tileHeight = ram.Read<uint16_t>(image + 6);
        const auto w = panorama.width, h = panorama.height, tw = panorama.tileWidth, th = panorama.tileHeight;
        if (!tw || !th || w < 320 + tw || w > 16384 || !h || w % tw || h % th || tw > 128 || th > 96) {
            return false;
        }
        panorama.columns = w / tw;
        panorama.rows = h / th;
        const auto nx = 320 / tw + 1, ny = 224 / th + 1;
        if (nx * ny != ram.Read<uint16_t>(owner + 0x2A)) {
            return false;
        }
        const auto textures = ram.Pointer(image + 8), attributes = ram.Pointer(image + 12),
                   map = ram.Pointer(image + 16);
        if (!textures || !attributes || !map) {
            return false;
        }
        const auto textureCount = ram.Read<uint16_t>(textures);
        if (!textureCount || textureCount > 16 || !attributes || !map
            || !ram.Contains(map, panorama.columns * panorama.rows)) {
            return false;
        }
        std::array<bool, 256> decoded {};
        for (unsigned i = 0; i < panorama.columns * panorama.rows; ++i) {
            const auto index = ram.Read<unsigned char>(map + i);
            panorama.tiles.push_back(index);
            if (decoded[index]) {
                continue;
            }
            decoded[index] = true;
            const auto attribute = attributes + index * 4;
            const auto textureIndex = ram.Read<unsigned char>(attribute);
            if (textureIndex >= textureCount) {
                return false;
            }
            const auto texture = ram.Pointer(actor + 0x28 + textureIndex * 4);
            if (!texture) {
                return false;
            }
            const auto x = unsigned(ram.Read<unsigned char>(attribute + 1)) + ram.Read<unsigned char>(texture + 8);
            const auto y = unsigned(ram.Read<unsigned char>(attribute + 2)) + ram.Read<unsigned char>(texture + 9);
            if (x > 255 || y > 255) {
                return false;
            }
            const auto x1 = std::min(x + tw, 255u), y1 = std::min(y + th, 255u);
            panorama.materials[index] = { x | (y << 8) | (unsigned(ram.Read<uint16_t>(texture + 6)) << 16),
                x1 | (y << 8) | (unsigned(ram.Read<uint16_t>(texture + 4)) << 16), x | (y1 << 8), x1 | (y1 << 8) };
        }
        const int ex = static_cast<int>(std::lround(nativeEye.r[2] * 4096));
        const int ey = static_cast<int>(std::lround(nativeEye.r[5] * 4096));
        const int ez = static_cast<int>(std::lround(nativeEye.r[8] * 4096));
        if (std::abs(ey) > 4096) {
            return false;
        }
        const auto speed = panorama.clamped ? ram.Read<int32_t>(actor + 0x68) : ram.Read<int16_t>(actor + 0x68);
        const auto counter = static_cast<uint16_t>(ram.Read<uint16_t>(globals->first) - 1);
        const auto scroll = speed > 0 ? (w - 1) & (unsigned(counter) / unsigned(speed))
            : speed < 0               ? static_cast<unsigned>((uint64_t(counter) * uint64_t(-int64_t(speed))) & (w - 1))
                                      : 0;
        const auto dx = static_cast<int16_t>(int(w) - 1 - PanoramaYaw(ex, ez) * int(w) / 4096 + int(scroll));
        const auto dy =
            static_cast<int16_t>(-ey * 285 / PanoramaSqrt(static_cast<unsigned>(std::max(4096 * 4096 - ey * ey, 1)))
                - ram.Read<int16_t>(globals->second));
        const auto firstX = ram.Read<int16_t>(packets + 8), firstY = ram.Read<int16_t>(packets + 10);
        auto left = (dx - 160 + int(w)) % int(w);
        auto top = dy + int(h / 2) - 112;
        const auto column = static_cast<unsigned>(left / int(tw));
        const auto row = static_cast<unsigned>(std::max(top, 0) / int(th));
        if (firstX != -160 - left % int(tw)
            || firstY != (panorama.clamped ? -112 : std::max(-top, 0) - 112) - std::max(top, 0) % int(th)) {
            return false;
        }
        panorama.packet = ram.Read<std::array<uint32_t, 9>>(packets + 4);
        if ((panorama.packet[0] >> 24 & 0xFE) != 0x2C) {
            return false;
        }
        const auto eye = view.Inverse();
        const auto forward = Vector { eye.r[2], eye.r[5], eye.r[8] };
        const auto continuous = PanoramaDirection(forward, w);
        panorama.direction = { double(dx), double(dy), 0 };
        panorama.parameters = { std::remainder(dx - int(scroll) - continuous.x, double(w)), dy - continuous.y,
            double(scroll) };
        for (unsigned y = 0; y < ny; ++y) {
            for (unsigned x = 0; x < nx; ++x) {
                auto face = panorama.Cell((row + y) * panorama.columns + (column + x) % panorama.columns);
                const auto address = packets + (y * nx + x) * 40 + 4;
                const auto packet = ram.Read<std::array<uint32_t, 9>>(address);
                for (unsigned v = 0; v < 4; ++v) {
                    const auto mask = v < 2 ? ~0u : 0xFFFFu;
                    if ((packet[2 + v * 2] & mask) != (face.packet[2 + v * 2] & mask)
                        || static_cast<int16_t>(packet[1 + v * 2]) != firstX + int(x * tw + (v & 1 ? tw : 0))
                        || static_cast<int16_t>(packet[1 + v * 2] >> 16) != firstY + int(y * th + (v & 2 ? th : 0))
                        || packet[0] != panorama.packet[0]) {
                        return false;
                    }
                }
            }
        }
        roots.emplace(owner, Root { Transform {}, view, false });
        panoramas.emplace(owner, std::move(panorama));
        for (unsigned y = 0; y < ny; ++y) {
            for (unsigned x = 0; x < nx; ++x) {
                auto face = panoramas.at(owner).Cell((row + y) * (w / tw) + (column + x) % (w / tw));
                const auto address = packets + (y * nx + x) * 40 + 4;
                const auto packet = ram.Read<std::array<uint32_t, 9>>(address);
                std::copy(packet.begin(), packet.end(), face.packet.begin());
                residentFaces.emplace(face.identity, address);
                faces.emplace(address, std::move(face));
            }
        }
        return true;
    }

    void Snapshot::Primitives(const Memory & ram, const std::set<uint32_t> & owners, const Transform & view,
        Lifetimes & lifetimes, uint32_t groups, std::span<const unsigned char> bytes, uint32_t channel)
    {
        bool checkedRadius = false;
        std::optional<uint32_t> radiusCallback;
        std::optional<std::map<uint32_t, uint32_t>> panoramaActors;
        for (auto owner : owners) {
            const auto group = ram.Read<uint16_t>(owner + 0x28);
            if (group && !(group & groups)) {
                continue;
            }
            const auto type = ram.Read<uint32_t>(owner + 0x24);
            const auto kind = type & 0xFF;
            if (type == 0x812) {
                if (!panoramaActors) {
                    panoramaActors = PanoramaActors(bytes);
                }
                const auto actor = panoramaActors->find(owner);
                if (actor != panoramaActors->end() && panoramaActors->size() == 1) {
                    ReadPanorama(ram, actor->second, owner, view, ram.Matrix(channel + 0x30), lifetimes);
                }
                continue;
            }
            const auto callback = ram.Pointer(owner + 0x50);
            bool radius = false;
            if ((type & ~0x100u) == 0x2012 && callback) {
                if (!checkedRadius) {
                    radiusCallback = FindRadiusCallback(bytes, channel);
                    checkedRadius = true;
                }
                radius = radiusCallback && *radiusCallback == callback;
            }
            const bool tile = kind == 9, freeLine = kind == 23;
            const bool line = kind == 0 || kind == 21 || kind == 22 || freeLine;
            const bool gouraud = kind == 20 || kind == 22, basicLine = kind == 0 || freeLine;
            const auto flags = line ? 0x100u : tile ? 0x500u : 0x1500u;
            Projection projection = Projection::World;
            uint32_t effectActor = 0, effectPosition = 0;
            Vector parameters;
            const auto nativePositions = ram.Pointer(owner + 0x38), rectangle = ram.Pointer(owner + 0x3C);
            if ((type & ~0x100u) == 0x612 && nativePositions && rectangle && !callback) {
                for (unsigned slot = 0; slot < 8 && !effectActor; ++slot) {
                    for (const bool stun : { false, true }) {
                        const auto vectorOffset = (stun ? 0xA0u : 0x84u) + slot * 8;
                        if (nativePositions < vectorOffset) {
                            continue;
                        }
                        const auto actor = nativePositions - vectorOffset;
                        if (!ram.NamedActor(actor, stun ? "stngrnd.c" : "inverlt2.c")
                            || ram.Pointer(actor + (stun ? 0x60 : 0x24) + slot * 4) != owner
                            || rectangle != actor + (stun ? 0x20 : 0x44) + slot * 8) {
                            continue;
                        }
                        effectActor = actor;
                        effectPosition = actor + 0xE0;
                        projection = stun ? Projection::Stun : Projection::InverseLight;
                        if (stun) {
                            parameters.x = ram.Read<int32_t>(actor + 0x80 + slot * 4);
                        } else {
                            const auto duration = ram.Read<int32_t>(actor + 0xD8);
                            if (duration <= 0) {
                                throw std::runtime_error("invalid inverse-light projection duration");
                            }
                            const auto elapsed = std::max<int64_t>(
                                0, int64_t(ram.Read<int32_t>(actor + 0xD4)) - ram.Read<int32_t>(actor + 0xD0) - 1);
                            parameters.x = double((int64_t(duration) - elapsed) * 100 / duration);
                            parameters.y = slot;
                        }
                        break;
                    }
                }
                if (!effectActor) {
                    continue;
                }
            }
            if ((kind != 18 && kind != 20 && !line && !tile)
                || ((!radius && !effectActor) && ((type & ~(kind | flags)) || callback))) {
                continue;
            }
            const bool billboard = (type & 0x400) != 0 || radius;
            const int count = ram.Read<int16_t>(owner + 0x2A);
            if (count < 0 || count > 2048) {
                throw std::runtime_error("invalid world quad count");
            }
            if (!count) {
                continue;
            }
            if ((radius && ram.Read<int16_t>(owner + 0x48) != count) || (effectActor && count != 1)) {
                throw std::runtime_error("custom primitive projection count does not match its source owner");
            }
            const std::array<int16_t, 4> layout { freeLine ? int16_t(20)
                    : basicLine || tile                    ? int16_t(16)
                    : gouraud                              ? int16_t(52)
                                                           : int16_t(40),
                line       ? int16_t(2)
                    : tile ? int16_t(1)
                           : int16_t(4),
                8,
                basicLine     ? int16_t(4)
                    : tile    ? int16_t(0)
                    : gouraud ? int16_t(12)
                              : int16_t(8) };
            auto expectedLayout = layout;
            if (freeLine) {
                expectedLayout[2] = 12;
            }
            if (ram.Read<std::array<int16_t, 4>>(owner + 0x30) != expectedLayout) {
                if (freeLine) {
                    continue;
                }
                throw std::runtime_error("unsupported world quad vertex layout");
            }
            const auto positions = effectActor ? effectPosition : nativePositions;
            const auto parent = ram.Pointer(owner + 0x20);
            if (!positions) {
                throw std::runtime_error("invalid world quad vertex storage");
            }
            const std::array<uint64_t, 8> *trail = nullptr;
            if (kind == 20 && !billboard && positions >= 0x48 && ram.NamedActor(positions - 0x48, "katana.c")
                && ram.Pointer(positions - 0x48 + 0x24) == owner) {
                const auto cursor = ram.Read<int32_t>(positions + 0x100);
                if (count != 8 || cursor < 0 || cursor >= 8) {
                    throw std::runtime_error("invalid katana trail ring ownership");
                }
                // The guest overwrites ring slots; each newly born segment needs a new semantic lifetime.
                trail = &lifetimes.ObserveTrail(owner, positions, static_cast<unsigned>(cursor),
                    ram.Read<std::array<std::array<int16_t, 4>, 32>>(positions));
            }
            std::array<int16_t, 4> rect {};
            if (billboard && !radius) {
                if (!rectangle) {
                    throw std::runtime_error("invalid world billboard rectangle storage");
                }
                rect = ram.Read<std::array<int16_t, 4>>(rectangle);
            }
            const auto packets = ram.Pointer(owner + 0x40 + bank * 4);
            if ((tile || freeLine) && !packets) {
                continue;
            }
            if (freeLine) {
                bool supported = true;
                for (int i = 0; i < count; ++i) {
                    const auto address = packets + static_cast<uint32_t>(i) * 20;
                    supported = supported && ram.Read<uint32_t>(address + 4) >> 24 == 0xE1
                        && (ram.Read<uint32_t>(address + 8) >> 24 & 0xFC) == 0x40;
                }
                if (!supported) {
                    continue;
                }
            }
            const auto model = effectActor ? effectActor : parent ? parent : owner;
            const auto world = effectActor ? Transform {} : ram.Matrix(model);
            const Root pose { world, effectActor ? view : correction.value() * view * world, !effectActor };
            if (!roots.emplace(owner, pose).second) {
                throw std::runtime_error("world quad overlaps a model transform");
            }
            for (int i = 0; i < count; ++i) {
                Face face;
                face.words = tile || basicLine ? 3 : gouraud ? 12 : 9;
                face.root = owner;
                face.model = model;
                face.vertices = positions;
                face.epoch = trail ? (*trail)[i] : lifetimes.Epoch(owner);
                face.culling = !billboard && (type & 0x1000) ? MGS1FrameVisibility::Culling::FirstTriangle
                                                             : MGS1FrameVisibility::Culling::None;
                face.identity = { face.epoch, owner, owner, model, positions, static_cast<uint32_t>(i) };
                for (unsigned corner = 0; corner < 4; ++corner) {
                    const auto index = static_cast<uint32_t>(i) * 4 + corner;
                    const auto local = ram.Read<std::array<int16_t, 4>>(positions
                        + (line ? static_cast<uint32_t>(i) * 2 + (corner & 1)
                                  : billboard || tile ? static_cast<uint32_t>(i)
                                                      : index)
                            * 8);
                    // Textured lines expand two projected endpoints; distinct corners retain native screen-space width.
                    Vertex vertex { { face.epoch, owner, model, positions,
                                        (line ? 0x5000000000000000ULL
                                                : billboard ? 0x6000000000000000ULL
                                                            : 0x4000000000000000ULL)
                                            | index },
                        { double(local[0]), double(local[1]), double(local[2]) } };
                    vertex.projection = projection;
                    vertex.parameters = parameters;
                    if (tile) {
                        const auto size = ram.Read<uint32_t>(packets + static_cast<uint32_t>(i) * 16 + 12);
                        vertex.projection = Projection::ScreenRectangle;
                        vertex.offset = { double(-rect[0] + (corner & 1 ? static_cast<int>(size & 0xFFFF) : 0)),
                            double(-rect[1] + (corner & 2 ? static_cast<int>(size >> 16) : 0)), 0 };
                    } else if (radius) {
                        vertex.projection = Projection::Radius;
                        vertex.offset = { double(corner & 1 ? local[3] : -local[3]),
                            double(corner & 2 ? local[3] : -local[3]), 0 };
                    } else if (effectActor) {
                        vertex.offset = { double(-rect[2] / 2 + (corner & 1 ? rect[2] : 0)),
                            double(-rect[3] / 2 + (corner & 2 ? rect[3] : 0)), 0 };
                    } else if (billboard) {
                        vertex.offset = { double(-rect[0] + (corner & 1 ? rect[2] : 0)),
                            double(-rect[1] + (corner & 2 ? rect[3] : 0)), 0 };
                    }
                    face.sources[corner] = vertex;
                    vertices.emplace(vertex.key, std::pair { vertex, pose });
                }
                if (!packets || (type & 0x100)) {
                    continue;
                }
                const auto address =
                    packets + static_cast<uint32_t>(i) * static_cast<unsigned>(layout[0]) + (freeLine ? 8 : 4);
                for (unsigned word = 0; word < face.words; ++word) {
                    face.packet[word] = ram.Read<uint32_t>(address + word * 4);
                }
                if ((face.packet[0] >> 24 & 0xFC) != (tile ? 0x60u : basicLine ? 0x40u : gouraud ? 0x3Cu : 0x2Cu)) {
                    throw std::runtime_error("world quad packet does not match its primitive layout");
                }
                residentFaces.emplace(face.identity, address);
                if (!faces.emplace(address, std::move(face)).second) {
                    throw std::runtime_error("overlapping world quad packet ownership");
                }
            }
        }
    }

    std::optional<Vertex> Snapshot::Resolve(
        uint32_t address, unsigned index, std::set<std::pair<uint32_t, unsigned>> & seen) const
    {
        if (seen.size() >= 32 || !seen.emplace(address, index).second) {
            throw std::runtime_error("cyclic indirect render vertex ancestry");
        }
        const auto found = faces.find(address);
        if (found == faces.end() || index >= 4) {
            throw std::runtime_error("invalid parent packet vertex reference");
        }
        const auto & face = found->second;
        if (face.sources[index].key.Primitive()) {
            return face.sources[index];
        }
        const auto & local = face.local[index];
        if (face.indices[index] & 0x80) {
            const int offset = local[3], slot = offset % 52 - 8;
            if (offset < 0 || (slot != 0 && slot != 12 && slot != 24 && slot != 36)) {
                throw std::runtime_error("invalid parent packet vertex reference");
            }
            if (!face.parentPackets) {
                return {};
            }
            return Resolve(face.parentPackets + static_cast<unsigned>(offset / 52) * 52 + 4,
                static_cast<unsigned>(slot / 12), seen);
        }
        return face.Direct(index);
    }

    Snapshot Snapshot::Read(std::span<const unsigned char> data, uint32_t channel, unsigned bank, double scaleX,
        uint64_t generation, Lifetimes & lifetimes, std::optional<uint32_t> groups)
    {
        if (bank > 1 || !std::isfinite(scaleX) || scaleX <= 0) {
            throw std::runtime_error("invalid render bank or projection scale");
        }
        Memory ram(data);
        Snapshot out;
        out.generation = generation;
        out.bank = bank;
        out.scaleX = scaleX;
        out.screen = ram.Read<int16_t>(channel + 0x50);
        const auto view = ram.Matrix(channel + 0x10);
        const auto owners = ModelOwners(ram, channel), primitives = PrimitiveOwners(ram, channel);
        if (!groups) {
            const auto address = FindGroupMask(data);
            groups = address ? ram.Read<uint32_t>(*address) : 0;
        }
        lifetimes.Observe(Owners(ram, channel));
        if (!owners.empty()) {
            out.sceneEpoch = lifetimes.Epoch(ram.Pointer(ram.Pointer(channel + 0x58)));
        } else if (!primitives.empty()) {
            out.sceneEpoch = lifetimes.Epoch(*primitives.begin());
        }
        for (const auto owner : owners) {
            if (ram.Read<uint32_t>(owner + 0x28) & 0x80) {
                continue;
            }
            const auto group = ram.Read<uint16_t>(owner + 0x2C);
            if (group && !(group & *groups)) {
                continue;
            }
            const int count = ram.Read<int16_t>(owner + 0x2E);
            const auto first = size_t(owner) + 0x48;
            if (count < 0 || first > data.size() || size_t(count) > (data.size() - first) / 0x5C) {
                throw std::runtime_error("invalid model count");
            }
            for (int i = 0; i < count; ++i) {
                const auto root = owner + 0x48 + static_cast<unsigned>(i) * 0x5C;
                auto packets = ram.Pointer(root + 0x54 + bank * 4);
                Root pose { ram.Matrix(root), ram.Matrix(root + 0x20) };
                out.roots.emplace(root, pose);
                if (out.screen > 0 && !out.correction && std::abs((view * pose.world).Determinant()) > 1e-10) {
                    out.correction = pose.screen * (view * pose.world).Inverse();
                }
                std::set<uint32_t> chain;
                for (auto obj = root; obj; obj = ram.Pointer(obj + 0x48)) {
                    if (chain.size() >= 256 || !chain.insert(obj).second) {
                        throw std::runtime_error("cyclic model extension chain");
                    }
                    const int faces = ram.Read<int16_t>(obj + 0x52);
                    if (faces < 0 || faces > 2048) {
                        throw std::runtime_error("invalid model face count");
                    }
                    if (!faces) {
                        continue;
                    }
                    const auto model = ram.Pointer(obj + 0x40);
                    if (!model) {
                        throw std::runtime_error("invalid model face storage");
                    }
                    const auto vertices = ram.Pointer(model + 0x38), indices = ram.Pointer(model + 0x3C);
                    if (!vertices || !indices) {
                        throw std::runtime_error("invalid model face storage");
                    }
                    for (int f = 0; f < faces; ++f) {
                        Face face;
                        face.root = root;
                        face.model = model;
                        face.vertices = vertices;
                        face.epoch = lifetimes.Epoch(owner);
                        const auto order =
                            ram.Read<std::array<unsigned char, 4>>(indices + static_cast<unsigned>(f) * 4);
                        face.indices = { order[0], order[1], order[3], order[2] };
                        face.identity = { face.epoch, root, obj, model, vertices, static_cast<uint32_t>(f) };
                        face.culling = !(ram.Read<uint32_t>(model) & 0x400)
                                && std::ranges::none_of(face.indices, [](unsigned n) { return (n & 0x80) != 0; })
                            ? MGS1FrameVisibility::Culling::AnyTriangle
                            : MGS1FrameVisibility::Culling::None;
                        for (unsigned v = 0; v < 4; ++v) {
                            face.local[v] = ram.Read<std::array<int16_t, 4>>(vertices + (face.indices[v] & 127u) * 8);
                            if (!packets && !(face.indices[v] & 0x80)) {
                                const auto source = face.Direct(v);
                                out.vertices.emplace(source.key, std::pair { source, pose });
                            }
                        }
                        if (!packets) {
                            continue;
                        }
                        const auto address = packets + static_cast<unsigned>(f) * 52 + 4;
                        face.packet = ram.Read<std::array<uint32_t, 12>>(address);
                        if (std::ranges::any_of(face.indices, [](unsigned n) { return (n & 0x80) != 0; })) {
                            const int parent = ram.Read<int32_t>(model + 0x2C);
                            if (parent < 0 || parent >= count) {
                                throw std::runtime_error("invalid parent model");
                            }
                            face.parentPackets =
                                ram.Pointer(owner + 0x48 + static_cast<unsigned>(parent) * 0x5C + 0x54 + bank * 4);
                        }
                        if (!out.faces.emplace(address, face).second) {
                            throw std::runtime_error("overlapping model packet ownership");
                        }
                        if (!out.residentFaces.emplace(face.identity, address).second) {
                            throw std::runtime_error("overlapping semantic model face ownership");
                        }
                    }
                    if (packets) {
                        packets += static_cast<unsigned>(faces) * 52;
                    }
                }
            }
        }
        if (out.correction) {
            out.Primitives(ram, primitives, view, lifetimes, *groups, data, channel);
        }
        if (out.faces.empty() && out.vertices.empty()) {
            return out;
        }
        if (out.screen < 0) {
            throw std::runtime_error("invalid world projection distance");
        }
        if (out.correction) {
            out.camera = view.Inverse();
        }
        for (auto & [address, face] : out.faces) {
            for (unsigned v = 0; v < 4; ++v) {
                std::set<std::pair<uint32_t, unsigned>> seen;
                const auto source = out.Resolve(address, v, seen);
                if (source) {
                    face.sources[v] = *source;
                } else {
                    out.unavailableFaces.insert(address);
                }
            }
        }
        if (!out.unavailableFaces.empty()) {
            std::map<uint32_t, std::set<uint32_t>> dependents;
            for (const auto & [address, face] : out.faces) {
                if (!face.parentPackets) {
                    continue;
                }
                for (unsigned v = 0; v < 4; ++v) {
                    if (face.indices[v] & 0x80) {
                        dependents[face.parentPackets + static_cast<unsigned>(face.local[v][3] / 52) * 52 + 4].insert(
                            address);
                    }
                }
            }
            std::vector<uint32_t> unavailable(out.unavailableFaces.begin(), out.unavailableFaces.end());
            for (size_t i = 0; i < unavailable.size(); ++i) {
                const auto found = dependents.find(unavailable[i]);
                if (found == dependents.end()) {
                    continue;
                }
                for (const auto child : found->second) {
                    if (out.unavailableFaces.insert(child).second) {
                        unavailable.push_back(child);
                    }
                }
            }
        }
        for (const auto address : out.unavailableFaces) {
            out.residentFaces.erase(out.faces.at(address).identity);
            out.faces.erase(address);
        }
        for (const auto & [address, face] : out.faces) {
            (void)address;
            for (const auto & source : face.sources) {
                out.vertices.emplace(source.key, std::pair { source, out.roots.at(source.key.root) });
            }
        }
        return out;
    }

    InterpolatedPose::InterpolatedPose(const Snapshot & a, const Snapshot & b, double phase) : phase(phase)
    {
        if (!a.correction || !b.correction) {
            throw std::runtime_error("world projection correction unavailable");
        }
        const auto viewA = a.camera.Inverse(), viewB = b.camera.Inverse();
        const auto sampledCamera = Interpolate(a.camera, b.camera, phase);
        const auto sampledView = sampledCamera.Inverse();
        panoramaForward = { sampledCamera.r[2], sampledCamera.r[5], sampledCamera.r[8] };
        const auto view = Linear(*a.correction, *b.correction, phase) * sampledView;
        for (const auto & [root, pb] : b.roots) {
            const auto old = a.roots.find(root);
            if (old == a.roots.end()) {
                continue;
            }
            const auto & pa = old->second;
            const auto ca = pa.calibrated ? *a.correction * viewA * pa.world : viewA * pa.world;
            const auto cb = pb.calibrated ? *b.correction * viewB * pb.world : viewB * pb.world;
            auto result = (pb.calibrated ? view : sampledView) * Interpolate(pa.world, pb.world, phase);
            for (size_t i = 0; i < result.r.size(); ++i) {
                result.r[i] += (pa.screen.r[i] - ca.r[i]) * (1 - phase) + (pb.screen.r[i] - cb.r[i]) * phase;
            }
            result.t = result.t + Lerp(pa.screen.t - ca.t, pb.screen.t - cb.t, phase);
            screens.emplace(root, result);
        }
    }

    Vector InterpolatedPose::Position(const Vertex & previous, const Vertex & current) const
    {
        if (current.key.Panorama()) {
            return panoramaForward;
        }
        const auto point = screens.at(current.key.root).Point(Lerp(previous.local, current.local, phase));
        return current.projection == Projection::World ? point + Lerp(previous.offset, current.offset, phase) : point;
    }
} // namespace MGS1FramePose

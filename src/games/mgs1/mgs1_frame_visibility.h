#pragma once

#include "m2/psx.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

namespace MGS1FrameVisibility
{
    enum class Culling
    {
        None,
        AnyTriangle,
        FirstTriangle
    };

    using DomainPoint = std::array<double, 2>;
    using Domain = std::array<DomainPoint, 4>;

    inline double Area(std::span<const DomainPoint> polygon)
    {
        double area = 0;
        if (polygon.empty()) {
            return area;
        }
        auto previous = polygon.back();
        for (const auto & point : polygon) {
            area += previous[0] * point[1] - previous[1] * point[0];
            previous = point;
        }
        return area / 2;
    }

    inline double IntersectionArea(const Domain & subject, const Domain & clip)
    {
        std::vector<DomainPoint> polygon(subject.begin(), subject.end()), output;
        const auto orientation = Area(clip) > 0 ? 1.0 : -1.0;
        for (unsigned edge = 0; edge < 4 && !polygon.empty(); ++edge) {
            const auto &a = clip[edge], &b = clip[(edge + 1) % 4];
            const auto distance = [&](const DomainPoint & point) {
                return orientation * ((b[0] - a[0]) * (point[1] - a[1]) - (b[1] - a[1]) * (point[0] - a[0]));
            };
            output.clear();
            auto previous = polygon.back();
            auto before = distance(previous);
            for (const auto & point : polygon) {
                const auto after = distance(point);
                if ((before >= 0) != (after >= 0)) {
                    const auto t = before / (before - after);
                    output.push_back(
                        { previous[0] + (point[0] - previous[0]) * t, previous[1] + (point[1] - previous[1]) * t });
                }
                if (after >= 0) {
                    output.push_back(point);
                }
                previous = point;
                before = after;
            }
            polygon.swap(output);
        }
        return std::abs(Area(polygon));
    }

    inline bool Partition(std::span<const Domain> domains)
    {
        for (size_t i = 0; i < domains.size(); ++i) {
            const auto & quad = domains[i];
            const auto area = Area(quad);
            if (!std::isfinite(area) || area == 0) {
                return false;
            }
            for (unsigned v = 0; v < 4; ++v) {
                const auto &a = quad[v], &b = quad[(v + 1) % 4], &c = quad[(v + 2) % 4];
                if (((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])) * area < 0) {
                    return false;
                }
            }
            for (size_t j = 0; j < i; ++j) {
                if (IntersectionArea(quad, domains[j]) > std::abs(area) * 1e-8) {
                    return false;
                }
            }
        }
        return true;
    }

    inline bool Covers(std::span<const Domain> available, std::span<const Domain> required)
    {
        if (!Partition(available) || !Partition(required)) {
            return false;
        }
        for (const auto & quad : required) {
            const auto area = std::abs(Area(quad));
            double covered = 0;
            for (const auto & candidate : available) {
                covered += IntersectionArea(quad, candidate);
            }
            if (covered < area * (1 - 1e-8)) {
                return false;
            }
        }
        return true;
    }

    struct State
    {
        unsigned region = 0, target = 0, origin = 0, pipeline = 0;
        std::array<unsigned, 4> clip {};
        bool complete = false;
        auto operator<=>(const State &) const = default;
    };

    struct Draw
    {
        size_t command;
        unsigned first, count;
        State state;
    };

    inline unsigned Words(unsigned opcode)
    {
        switch (opcode) {
            case 1:
            case 2: return 3;
            case 3:
            case 5: return 2;
            case 4: return 5;
            case 6: return 1;
            default: throw std::runtime_error("unrecognized native visibility command");
        }
    }

    // Native gpuhal: draw, select target/constants, select pipeline, scissor, swap, copy.
    inline std::vector<Draw> Parse(
        std::span<const unsigned> commands, std::span<const unsigned> auxiliary, unsigned vertices)
    {
        std::vector<Draw> draws;
        State state;
        unsigned known = 0;
        for (size_t at = 0; at < commands.size();) {
            const auto code = commands[at], words = Words(code);
            if (words > commands.size() - at) {
                throw std::runtime_error("truncated native visibility command");
            }
            switch (code) {
                case 1:
                {
                    const auto count = commands[at + 1], first = commands[at + 2];
                    if (first > vertices || count > vertices - first) {
                        throw std::runtime_error("native visibility draw exceeds its vertex owner");
                    }
                    state.complete = known == 7;
                    draws.push_back({ at, first, count, state });
                    break;
                }
                case 2:
                    if (commands[at + 2] >= auxiliary.size()) {
                        throw std::runtime_error("native visibility constants exceed their owner");
                    }
                    state.target = commands[at + 1];
                    state.origin = auxiliary[commands[at + 2]];
                    known |= 1;
                    break;
                case 3:
                    state.pipeline = commands[at + 1];
                    known |= 2;
                    break;
                case 4:
                    std::copy_n(commands.begin() + at + 1, 4, state.clip.begin());
                    known |= 4;
                    break;
                case 5:
                case 6: ++state.region; break;
            }
            at += words;
        }
        return draws;
    }

    inline bool Visible(std::span<const M2_VertexGPU_MGS1, 4> vertices, const State & state, Culling culling)
    {
        const auto ox = static_cast<int16_t>(state.origin), oy = static_cast<int16_t>(state.origin >> 16);
        const auto left = int64_t(state.clip[0]) * 16, top = int64_t(state.clip[1]) * 16;
        const auto right = left + int64_t(state.clip[2]) * 16;
        const auto bottom = top + int64_t(state.clip[3]) * 16;
        unsigned common = 15;
        for (const auto & vertex : vertices) {
            const int64_t x = vertex.X + int64_t(ox) * 16, y = vertex.Y + int64_t(oy) * 16;
            common &= (x < left ? 1u : 0u) | (x > right ? 2u : 0u) | (y < top ? 4u : 0u) | (y > bottom ? 8u : 0u);
        }
        if (common) {
            return false;
        }
        if (culling != Culling::None) {
            const auto area = [&](unsigned a, unsigned b, unsigned c) {
                return int64_t(vertices[b].X - vertices[a].X) * (vertices[c].Y - vertices[a].Y)
                    - int64_t(vertices[b].Y - vertices[a].Y) * (vertices[c].X - vertices[a].X);
            };
            if (area(0, 1, 2) <= 0 && (culling == Culling::FirstTriangle || area(3, 2, 1) <= 0)) {
                return false;
            }
        }
        return true;
    }

    struct Insertion
    {
        size_t command;
        std::array<M2_VertexGPU_MGS1, 6> vertices;
        size_t order = 0;
        std::optional<unsigned> reuse;
    };

    inline std::optional<std::vector<unsigned>> Weave(std::span<const unsigned> native, const std::vector<Draw> & draws,
        const std::map<unsigned, bool> & culled, const std::multimap<unsigned, Insertion> & insertions,
        std::vector<M2_VertexGPU_MGS1> & vertices, unsigned & length,
        std::map<size_t, unsigned> *destinations = nullptr)
    {
        if (length > vertices.size()) {
            throw std::runtime_error("native visibility vertices exceed their owner");
        }
        std::vector<unsigned> commands;
        size_t drawIndex = 0;
        unsigned inserted = 0;
        const auto nativeLength = length;
        auto required = length;
        std::map<size_t, unsigned> plannedDestinations;
        std::vector<std::pair<unsigned, const Insertion *>> copies;
        std::vector<const Insertion *> ordered;
        const auto append = [&](unsigned count, unsigned first) {
            if (count) {
                commands.insert(commands.end(), { 1, count, first });
            }
        };
        for (size_t at = 0; at < native.size();) {
            const auto words = Words(native[at]);
            if (native[at] != 1) {
                commands.insert(commands.end(), native.begin() + at, native.begin() + at + words);
            } else {
                const auto & draw = draws.at(drawIndex++);
                if (draw.command != at) {
                    throw std::logic_error("visibility draw parser lost command ownership");
                }
                unsigned first = draw.first, count = 0;
                const auto end = draw.first + draw.count;
                for (auto vertex = draw.first; vertex <= end;) {
                    const auto [begin, last] = insertions.equal_range(vertex);
                    ordered.clear();
                    for (auto it = begin; it != last; ++it) {
                        if (it->second.command == at) {
                            ordered.push_back(&it->second);
                        }
                    }
                    std::stable_sort(ordered.begin(), ordered.end(),
                        [](const auto *a, const auto *b) { return a->order < b->order; });
                    for (const auto *insertion : ordered) {
                        append(count, first);
                        count = 0;
                        const auto firstVertex = insertion->reuse.value_or(required);
                        if (insertion->reuse && (firstVertex > nativeLength || nativeLength - firstVertex < 6)) {
                            throw std::runtime_error("visibility replacement exceeds its native vertex owner");
                        }
                        if (insertion->reuse && (!culled.contains(firstVertex) || !culled.at(firstVertex))) {
                            throw std::logic_error("visibility replacement does not own a retired native face");
                        }
                        copies.emplace_back(firstVertex, insertion);
                        append(6, firstVertex);
                        if (!plannedDestinations.emplace(insertion->order, firstVertex).second) {
                            throw std::logic_error("visibility replacements share a historical pass identity");
                        }
                        if (!insertion->reuse) {
                            required += 6;
                        }
                        ++inserted;
                        first = vertex;
                    }
                    if (vertex == end) {
                        break;
                    }
                    const auto skip = culled.find(vertex);
                    if (skip != culled.end() && skip->second) {
                        if (end - vertex < 6) {
                            throw std::runtime_error("visibility face crosses a native draw boundary");
                        }
                        append(count, first);
                        count = 0;
                        vertex += 6;
                        first = vertex;
                    } else {
                        ++count;
                        ++vertex;
                    }
                }
                append(count, first);
            }
            at += words;
        }
        if (inserted != insertions.size()) {
            throw std::runtime_error("visibility candidate lost its native draw anchor");
        }
        if (commands.size() > 20000 || required > vertices.size()) {
            return {};
        }
        for (const auto & [first, insertion] : copies) {
            std::copy(insertion->vertices.begin(), insertion->vertices.end(), vertices.begin() + first);
        }
        length = required;
        if (destinations) {
            *destinations = std::move(plannedDestinations);
        }
        return commands;
    }
} // namespace MGS1FrameVisibility

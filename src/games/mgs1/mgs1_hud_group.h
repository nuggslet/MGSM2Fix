#pragma once

#include "mgs1_hud_common.h"
#include "mgs1_hud_mapping.h"
#include "m2/psx.h"
#include <atomic>
#include <optional>

namespace MGS1HUDGroup
{
    // Carries recognized HUD ranges from vertex generation into the matching submission.
    // Runtime group identities remain independent of diagnostic capture.
    class PendingGroups
    {
        struct Entry
        {
            M2_BufferGPU_MGS1 *Buffer;
            const void *Data;
            MGS1HUDMapping::Tag Tag;
        };

        std::vector<Entry> Entries;
        // Runtime classification must survive when diagnostic capture is disabled or full.
        static inline std::atomic<unsigned> NextGroup = 0x80000000;

    public:
        template<class Recorder>
        void Register(M2_SceneGPU_MGS1 *scene, std::span<const MGS1HUDCommon::Range> ranges, bool quality, bool capture,
            Recorder && record)
        {
            if (!quality && !capture) {
                return;
            }
            const unsigned group = NextGroup.fetch_add(1, std::memory_order_relaxed) | 0x80000000u;
            const bool recorded = capture && record(group);
            if (!quality && !recorded) {
                return;
            }
            for (const auto & range : ranges) {
                Entries.push_back(
                    { scene->VertexBuffer, scene->VertexBuffer->Data, { range.Start, range.Count, group } });
            }
        }

        void Clear() { Entries.clear(); }

        std::vector<MGS1HUDMapping::Tag> Copy(const M2_BufferGPU_MGS1 *vertices) const
        {
            std::vector<MGS1HUDMapping::Tag> tags;
            for (const auto & entry : Entries) {
                if (entry.Buffer == vertices && vertices && entry.Data == vertices->Data) {
                    tags.push_back(entry.Tag);
                }
            }
            std::sort(tags.begin(), tags.end(),
                [](const auto & left, const auto & right) { return left.Start < right.Start; });
            return tags;
        }

        std::vector<MGS1HUDMapping::Tag> Take(const M2_BufferGPU_MGS1 *vertices)
        {
            auto tags = Copy(vertices);
            // Unmatched tags must not leak into a later submission that reuses the buffer.
            Clear();
            return tags;
        }

        void Replace(M2_BufferGPU_MGS1 & vertices, std::span<const MGS1HUDMapping::Tag> tags)
        {
            if (!vertices.Data || vertices.Length > vertices.Capacity) {
                throw std::invalid_argument("invalid replay HUD vertex buffer");
            }
            std::vector<Entry> replacement;
            unsigned end = 0;
            for (const auto & tag : tags) {
                if (!tag.Count || tag.Start < end || tag.Start > vertices.Length
                    || tag.Count > vertices.Length - tag.Start) {
                    throw std::invalid_argument("invalid replay HUD range");
                }
                end = tag.Start + tag.Count;
                replacement.push_back({ &vertices, vertices.Data, tag });
            }
            Entries.swap(replacement);
        }
    };

    // Couples a packet classifier to the vertices emitted for its current candidate.
    // A complete signature and contiguous, single-owner ranges are required before correction.
    template<class Tracker>
    struct FlatRuntime
    {
        Tracker Classifier;
        uintptr_t GPU = 0;
        M2_SceneGPU_MGS1 *Scene = nullptr;
        M2_SceneGPU_MGS1 *Owner = nullptr;
        M2_BufferGPU_MGS1 *VertexBuffer = nullptr;
        std::vector<MGS1HUDCommon::Range> Ranges;
        bool Complete = false;
        bool Reported = false;
        double Scale = 1;
        int Anchor = 0;
        bool Pending = false;

        void Discard()
        {
            Ranges.clear();
            Owner = nullptr;
            VertexBuffer = nullptr;
            Complete = false;
            Pending = false;
        }

        void Track(const M2_EmuGPU_MGS1 & gpu, unsigned word, double scale)
        {
            Scene = nullptr;
            Complete = false;
            const auto identity = reinterpret_cast<uintptr_t>(&gpu);
            if (GPU != identity) {
                *this = {};
                GPU = identity;
            }
            if (!scale || gpu.FIFOWritePosition >= 16 || (Classifier.Stage && scale != Scale)) {
                Classifier.Reset();
                Discard();
                return;
            }
            Scale = scale;
            const unsigned stage = Classifier.Stage;
            const auto *scene = gpu.Scene;
            const auto part = Classifier.AcceptWord(word, gpu.FIFOWritePosition, gpu.FIFO, scene->DrawTopLeft,
                scene->DrawBottomRight, scene->DrawOffset, scene->RenderOriginX);
            using Part = decltype(part);
            if ((!stage && Classifier.Stage) || (!Classifier.Stage && part != Part::Complete)) {
                Discard();
            }
            Complete = part == Part::Complete;
            if (part != Part::None) {
                Scene = gpu.Scene;
            }
        }

        bool Collect(M2_SceneGPU_MGS1 *scene, unsigned count)
        {
            if (scene != Scene) {
                return false;
            }
            auto *vertices = scene->VertexBuffer;
            if (!count || count > 6 || !vertices || !vertices->Data || vertices->Length > vertices->Capacity
                || count > vertices->Capacity - vertices->Length
                || (Owner && (Owner != scene || VertexBuffer != vertices))) {
                Classifier.Reset();
                Discard();
                Scene = nullptr;
                return false;
            }
            Owner = scene;
            VertexBuffer = vertices;
            Ranges.push_back({ vertices->Length, count, 0 });
            return true;
        }

        std::optional<unsigned> VertexCount() const
        {
            if (!Owner || Owner->VertexBuffer != VertexBuffer || !VertexBuffer || !VertexBuffer->Data
                || VertexBuffer->Length > VertexBuffer->Capacity || Ranges.empty()) {
                return {};
            }
            unsigned end = Ranges.front().Start;
            for (const auto & range : Ranges) {
                if (!range.Count || range.Start != end || range.Start > VertexBuffer->Length
                    || range.Count > VertexBuffer->Length - range.Start) {
                    return {};
                }
                end += range.Count;
            }
            return end - Ranges.front().Start;
        }
    };
} // namespace MGS1HUDGroup

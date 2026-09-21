#pragma once

#include "mgs1_official_patches.h"
#include "ketchup_source.h"
#include "ketchup_resource.h"
#include "ketchup_ppf_write.h"
#include <set>

namespace Ketchup
{
    struct OfficialWrite
    {
        const MGS1Official::Record *record;
        uint64_t offset;
        size_t size;
    };
    struct OfficialOverlap
    {
        const MGS1Official::Record *record;
        MGS1Official::Overlap kind;
        std::string owner;
    };

    inline std::vector<OfficialOverlap> OfficialOverlaps(std::span<const OfficialWrite> writes, uint32_t geometry,
        const RawSectorReader & read, const SectorPlan & baseline, const SectorPlan & output,
        std::span<const unsigned char> block, const std::set<std::string> & stages, const std::set<std::string> & files)
    {
        if (writes.empty() || (stages.empty() && files.empty())) {
            return {};
        }
        const StageSource original(geometry, read, {});
        std::vector<Ppf3> base { Ppf3(EncodePpf3(baseline, block)) };
        std::vector<Ppf3> final { Ppf3(EncodePpf3(baseline, block)), Ppf3(EncodePpf3(output, block)) };
        const StageSource effective(geometry, read, base), composed(geometry, read, final);
        using Bytes = std::vector<unsigned char>;
        struct Stage
        {
            Resources::StageResources raw, base, final;
            std::map<Resources::DarSelector, std::array<Bytes, 3>> resources;
            std::set<Resources::DarSelector> targets;
        };
        std::map<std::string, Stage> cached;
        std::vector<OfficialOverlap> result;
        for (const auto & write : writes) {
            const auto & record = *write.record;
            const std::string stage(record.stage);
            if (!stage.empty()) {
                if (!stages.contains(stage)) {
                    continue;
                }
                auto found = cached.find(stage);
                if (found == cached.end()) {
                    found = cached
                                .emplace(stage,
                                    Stage { Resources::StageResources(original.ReadStage(stage)),
                                        Resources::StageResources(effective.ReadStage(stage)),
                                        Resources::StageResources(composed.ReadStage(stage)), {}, {} })
                                .first;
                    for (const auto & entry : found->second.final.Catalog()) {
                        found->second.targets.insert(entry.selector);
                    }
                }
                auto & data = found->second;
                const auto selector = data.raw.SelectorAt(record.stageOffset);
                if (!selector) {
                    continue;
                }
                if (!data.targets.contains(*selector)) {
                    result.push_back(
                        { &record, MGS1Official::Overlap::SharedResource, stage + "/" + std::string(record.resource) });
                    continue;
                }
                auto resource = data.resources.find(*selector);
                if (resource == data.resources.end()) {
                    resource = data.resources
                                   .emplace(*selector,
                                       std::array<Bytes, 3> { data.raw.Export(*selector), data.base.Export(*selector),
                                           data.final.Export(*selector) })
                                   .first;
                }
                const auto & parts = resource->second;
                const auto overlap = MGS1Official::Compare(
                    parts[0], parts[1], parts[2], record.stageOffset - data.raw.ResourceOffset(*selector), write.size);
                if (overlap != MGS1Official::Overlap::None) {
                    result.push_back({ &record, overlap, stage + "/" + std::string(record.resource) });
                }
                continue;
            }
            const auto within = write.offset % RawSectorSize;
            if (within < PayloadOffset || within >= PayloadOffset + PayloadSize) {
                continue;
            }
            const auto absolute = write.offset / RawSectorSize * PayloadSize + within - PayloadOffset;
            for (const auto & [path, file] : original.Files()) {
                const uint64_t first = uint64_t { file.first } * PayloadSize;
                if (!files.contains(path) || absolute < first || absolute - first >= file.size) {
                    continue;
                }
                const auto offset = absolute - first;
                const auto payloadSize = write.size > PayloadSize
                    ? uint64_t { write.size }
                    : (std::min)(uint64_t { write.size }, PayloadOffset + PayloadSize - within);
                const auto size = static_cast<size_t>((std::min)(payloadSize, file.size - offset));
                std::array<Bytes, 3> parts { Bytes(size), Bytes(size), Bytes(size) };
                original.ReadFile(file, offset, parts[0]);
                effective.ReadFile(effective.File(path), offset, parts[1]);
                composed.ReadFile(composed.File(path), offset, parts[2]);
                const auto overlap = MGS1Official::Compare(parts[0], parts[1], parts[2], 0, size);
                if (overlap != MGS1Official::Overlap::None) {
                    result.push_back({ &record, overlap, path });
                }
                break;
            }
        }
        return result;
    }
} // namespace Ketchup

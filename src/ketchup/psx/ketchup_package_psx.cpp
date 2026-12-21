#include "ketchup_package.h"
#include "ketchup_recipe.h"
#include "ketchup_resource.h"
#include "ketchup_ppf_write.h"
#include <tuple>

namespace Ketchup::Packages
{
    SectorPlan BinaryWrites(const Inputs & inputs, uint64_t imageBytes, std::span<const unsigned char> block,
        const PatchSource *baseline, BinaryBudget *sharedBudget)
    {
        SectorBuilder combined;
        BinaryBudget localBudget;
        auto & budget = sharedBudget ? *sharedBudget : localBudget;
        for (const auto & package : inputs.packages) {
            SectorBuilder current;
            for (const auto & patch : package.patches) {
                const bool sourceAware = patch.format == PatchFormat::Bps || patch.format == PatchFormat::Xdelta;
                SectorPlan preceding;
                PatchSource source { imageBytes, {} };
                if (sourceAware) {
                    if (!baseline || baseline->size != imageBytes) {
                        throw std::invalid_argument("Source-aware package patch requires the effective baseline");
                    }
                    preceding = current.Finish();
                    source.read = [&](uint64_t offset, std::span<unsigned char> bytes) {
                        baseline->Read(offset, bytes);
                        preceding.ApplyRange(offset, bytes);
                    };
                }
                const auto decoded = DecodePatch(
                    patch.format, inputs.assets.at(patch.file), sourceAware ? &source : nullptr, imageBytes);
                budget.Check(decoded, imageBytes);
                if (!decoded.rawImage || (decoded.targetSize && *decoded.targetSize != imageBytes)) {
                    throw std::invalid_argument("PSX packages require fixed-size raw-image patches: " + package.id);
                }
                if (!decoded.blockCheck.empty()
                    && !std::equal(block.begin(), block.end(), decoded.blockCheck.begin(), decoded.blockCheck.end())) {
                    throw std::invalid_argument("Package PPF source block mismatch: " + package.id);
                }
                for (const auto & write : decoded.writes) {
                    ForEachChange(decoded, write, source,
                        [&](uint64_t offset, std::span<const unsigned char> bytes) { current.AddRaw(offset, bytes); });
                }
            }
            const auto plan = current.Finish();
            plan.ForEachWrite([&](uint64_t offset, std::span<const unsigned char> bytes) {
                if (combined.HasConflictingWrite(offset, bytes)) {
                    throw std::invalid_argument(
                        "Conflicting binary writes in package " + package.id + " near " + std::to_string(offset));
                }
                combined.AddRaw(offset, bytes);
            });
        }
        return combined.Finish();
    }

    std::string FileHash(const StageSource & source, SourceFile file)
    {
        Sha256Hasher hash;
        std::array<unsigned char, DeltaBufferSize> buffer;
        for (uint64_t at = 0; at < file.size;) {
            const auto count = static_cast<size_t>((std::min)(uint64_t { buffer.size() }, file.size - at));
            source.ReadFile(file, at, std::span(buffer).first(count));
            hash.Update(std::span(buffer).first(count));
            at += count;
        }
        return hash.Finish();
    }

    Prepared Compile(const Inputs & inputs, uint32_t geometry, const RawSectorReader & read,
        std::span<const unsigned char> baseline, std::span<const unsigned char> block)
    {
        SectorBuilder baselineBuilder;
        Ppf3 baselinePatch({ baseline.begin(), baseline.end() });
        baselinePatch.ForEach([&](uint64_t offset, auto bytes) {
            baselineBuilder.AddRaw(offset, bytes);
            return true;
        });
        const auto baselinePlan = baselineBuilder.Finish();
        const PatchSource binarySource { uint64_t { geometry } * RawSectorSize,
            [&](uint64_t offset, std::span<unsigned char> bytes) {
                const auto start = offset;
                auto remaining = bytes;
                while (!remaining.empty()) {
                    const auto raw = read(static_cast<uint32_t>(offset / RawSectorSize));
                    const auto within = static_cast<size_t>(offset % RawSectorSize);
                    const auto count = (std::min)(RawSectorSize - within, remaining.size());
                    std::copy_n(raw.begin() + within, count, remaining.begin());
                    offset += count;
                    remaining = remaining.subspan(count);
                }
                baselinePlan.ApplyRange(start, bytes);
            } };
        BinaryBudget budget;
        const auto binary = BinaryWrites(inputs, binarySource.size, block, &binarySource, &budget);
        std::vector<Ppf3> patches { Ppf3({ baseline.begin(), baseline.end() }), Ppf3(EncodePpf3(binary, block)) };
        const StageSource source(geometry, read, patches);
        Authoring::BuildRecipe recipe;
        for (const auto & package : inputs.packages) {
            recipe.edits.insert(recipe.edits.end(), package.resources.begin(), package.resources.end());
        }
        std::sort(recipe.edits.begin(), recipe.edits.end(), [](const auto & a, const auto & b) {
            return std::tie(a.stage, a.selector) < std::tie(b.stage, b.selector);
        });
        Prepared prepared;
        std::vector<StageResourceEdit> stageEdits;
        for (const auto & package : inputs.packages) {
            for (const auto & edit : package.wholeStages) {
                if (std::any_of(recipe.edits.begin(), recipe.edits.end(),
                        [&](const auto & resource) { return resource.stage == edit.stage; })) {
                    throw std::invalid_argument("Whole-stage and resource edits conflict: " + edit.stage);
                }
                const auto & bytes = inputs.assets.at(edit.file);
                Resources::ParseStage(bytes);
                Resources::CheckResourceSha256(source.ReadStage(edit.stage), edit.expectedSha256);
                if (bytes.size() > AssetLimit - budget.expanded) {
                    throw std::out_of_range("Combined whole-stage payloads exceed 256 MiB");
                }
                budget.expanded += bytes.size();
                if (!prepared.stages.emplace(edit.stage, Sha256Of(bytes)).second) {
                    throw std::invalid_argument("Duplicate whole-stage edit: " + edit.stage);
                }
                stageEdits.push_back({ edit.stage, [&, path = edit.file](auto) { return inputs.assets.at(path); } });
            }
        }
        SectorBuilder output;
        binary.ForEachWrite([&](uint64_t offset, auto bytes) { output.AddRaw(offset, bytes); });
        SectorBuilder fileWrites;
        std::set<uint32_t> fileSectors;
        for (const auto & package : inputs.packages) {
            for (const auto & edit : package.files) {
                const auto file = source.File(edit.path);
                if (FileHash(source, file) != edit.expectedSha256) {
                    throw std::invalid_argument("ISO file source SHA-256 mismatch: " + edit.path);
                }
                const PatchSource input { file.size,
                    [&](uint64_t offset, auto bytes) { source.ReadFile(file, offset, bytes); } };
                auto decoded =
                    DecodePatch(edit.patch.format, inputs.assets.at(edit.patch.file), &input, file.size, file.size);
                decoded.mergedGaps |= edit.sparse;
                budget.Check(decoded, file.size);
                const auto publish = [&](uint64_t offset, std::span<const unsigned char> bytes) {
                    while (!bytes.empty()) {
                        const auto sector = file.first + static_cast<uint32_t>(offset / PayloadSize);
                        const auto within = static_cast<size_t>(offset % PayloadSize);
                        const auto count = (std::min)(PayloadSize - within, bytes.size());
                        fileWrites.AddRaw(
                            uint64_t { sector } * RawSectorSize + PayloadOffset + within, bytes.first(count));
                        fileSectors.insert(sector);
                        offset += count;
                        bytes = bytes.subspan(count);
                    }
                };
                SectorBuilder relativeWrites;
                for (const auto & write : decoded.writes) {
                    ForEachChange(decoded, write, input, publish);
                    if (!edit.writeRanges.empty()) {
                        relativeWrites.AddRaw(write.offset, write.bytes);
                    }
                }
                const auto relativePlan = relativeWrites.Finish();
                for (const auto range : edit.writeRanges) {
                    if (range.offset > file.size || range.size > file.size - range.offset
                        || range.size > AssetLimit - budget.expanded || ++budget.records > PatchWriteLimit) {
                        throw std::out_of_range("ISO explicit write range exceeds its file or combined write budget");
                    }
                    budget.expanded += static_cast<size_t>(range.size);
                    std::array<unsigned char, DeltaBufferSize> buffer;
                    for (uint64_t at = range.offset, left = range.size; left;) {
                        const auto count = static_cast<size_t>((std::min)(left, uint64_t { buffer.size() }));
                        auto part = std::span(buffer).first(count);
                        input.Read(at, part);
                        relativePlan.ApplyRange(at, part);
                        publish(at, part);
                        at += count;
                        left -= count;
                    }
                }
                prepared.files.emplace(edit.path, edit.targetSha256);
            }
        }
        const auto filePlan = fileWrites.Finish();
        filePlan.ForEachWrite([&](uint64_t offset, auto bytes) { output.AddRaw(offset, bytes); });
        for (const auto sector : fileSectors) {
            auto raw = read(sector);
            baselinePlan.Apply(sector, raw);
            binary.Apply(sector, raw);
            filePlan.Apply(sector, raw);
            const auto parity = Mode2Form1Parity(raw);
            if (parity.size() > AssetLimit - budget.expanded) {
                throw std::out_of_range("Combined package writes exceed 256 MiB including ISO parity");
            }
            budget.expanded += parity.size();
            if (++budget.records > PatchWriteLimit) {
                throw std::out_of_range("Combined package writes exceed the write-count budget including ISO parity");
            }
            output.AddRaw(uint64_t { sector } * RawSectorSize + PayloadOffset + PayloadSize, parity);
        }
        if (!recipe.edits.empty() || !stageEdits.empty()) {
            const auto built = Authoring::PrepareRecipe(
                recipe, source, [&](const auto & path) { return inputs.assets.at(path); }, stageEdits);
            built.plan.sectors.ForEachWrite([&](uint64_t offset, auto bytes) { output.AddRaw(offset, bytes); });
            for (const auto & [name, bytes] : built.stages) {
                prepared.stages.emplace(name, Sha256Of(bytes));
            }
        }
        prepared.plan = output.Finish();
        return prepared;
    }

    SectorPlan Verify(const Prepared & prepared, uint32_t geometry, const RawSectorReader & read,
        std::span<const unsigned char> baseline, std::span<const unsigned char> block)
    {
        std::vector<Ppf3> patches { Ppf3({ baseline.begin(), baseline.end() }),
            Ppf3(EncodePpf3(prepared.plan, block)) };
        const StageSource result(geometry, read, patches);
        SectorBuilder proof;
        for (const auto & [path, digest] : prepared.files) {
            const auto file = result.File(path);
            if (FileHash(result, file) != digest) {
                throw std::invalid_argument("Prepared ISO file read-back mismatch: " + path);
            }
            prepared.plan.ForEachWrite([&](uint64_t offset, auto bytes) {
                const auto sector = offset / RawSectorSize;
                if (sector < file.first || (sector - file.first) * PayloadSize >= file.size) {
                    return;
                }
                const auto within = static_cast<size_t>(offset % RawSectorSize);
                const auto first = (std::max)(within, PayloadOffset);
                const auto payload = static_cast<size_t>(
                    (std::min)(uint64_t { PayloadSize }, file.size - (sector - file.first) * PayloadSize));
                const auto last = (std::min)(within + bytes.size(), PayloadOffset + payload);
                if (first < last) {
                    proof.AddRaw(sector * RawSectorSize + first, bytes.subspan(first - within, last - first));
                }
            });
        }
        for (const auto & [name, digest] : prepared.stages) {
            const auto bytes = result.ReadStage(name);
            if (Sha256Of(bytes) != digest) {
                throw std::invalid_argument("Prepared package stage read-back mismatch: " + name);
            }
            const auto & stages = result.Stages();
            const auto stage =
                std::find_if(stages.begin(), stages.end(), [&](const auto & item) { return item.name == name; });
            for (uint32_t i = 0; i < stage->extent.count; ++i) {
                proof.AddRaw(uint64_t { stage->extent.first + i } * RawSectorSize + PayloadOffset,
                    std::span(bytes).subspan(size_t { i } * PayloadSize, PayloadSize));
            }
        }
        return proof.Finish();
    }
} // namespace Ketchup::Packages

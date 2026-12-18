#include "ketchup_legacy.h"
#include "ketchup_copy_image.h"
#include "ketchup_inventory.h"
#include "ketchup_png.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace Ketchup::Legacy
{
    using namespace Resources;

    namespace
    {
        constexpr std::string_view CompilerVersion = "Ketchup PSX legacy import v6 owned native baseline";

        std::vector<Input> OrderedGroups(std::span<const Input> inputs, const PatchSource & source)
        {
            std::vector<Input> result;
            std::map<std::string, SectorBuilder> groups;
            for (const auto & input : inputs) {
                if (input.group.empty()) {
                    result.push_back(input);
                } else {
                    if (!Packages::ValidId(input.group) || input.format != PatchFormat::Ppf3) {
                        throw std::invalid_argument("Ordered legacy groups require a valid id and PPF3 inputs");
                    }
                    const auto writes = PpfWrites(input, source);
                    writes.ForEachWrite(
                        [&](uint64_t offset, auto bytes) { groups[input.group].AddRaw(offset, bytes); });
                }
            }
            Bytes block(1024);
            if (!groups.empty()) {
                source.Read(0x9320, block);
            }
            for (const auto & [group, writes] : groups) {
                auto bytes = EncodePpf3(writes.Finish(), block);
                if (bytes.size() > Packages::AssetLimit) {
                    throw std::out_of_range("Ordered legacy group exceeds 256 MiB");
                }
                result.push_back({ PatchFormat::Ppf3, std::move(bytes), group, {}, group });
            }
            return result;
        }

        Bytes Cooked(const RawSectorReader & read, uint32_t geometry, SourceFile file, uint64_t offset, size_t size)
        {
            if (offset > file.size || size > file.size - offset || file.first >= geometry
                || uint64_t { file.size } > uint64_t { geometry - file.first } * PayloadSize) {
                throw std::out_of_range("Legacy cooked read exceeds its ISO allocation");
            }
            Bytes result(size);
            for (size_t at = 0; at < size;) {
                const auto within = static_cast<size_t>((offset + at) % PayloadSize);
                const auto count = (std::min)(PayloadSize - within, size - at);
                const auto sector = read(file.first + static_cast<uint32_t>((offset + at) / PayloadSize));
                std::copy_n(sector.begin() + PayloadOffset + within, count, result.begin() + at);
                at += count;
            }
            return result;
        }

        bool Zero(std::span<const unsigned char> bytes)
        {
            return std::all_of(bytes.begin(), bytes.end(), [](auto byte) { return byte == 0; });
        }

        void RequireTablePadding(const Layout & source, const Layout & target, uint32_t geometry,
            const RawSectorReader & read, uint32_t targetGeometry, const RawSectorReader & changed)
        {
            const auto file = source.iso.files.at("/MGS/STAGE.DIR;1"), next = target.iso.files.at("/MGS/STAGE.DIR;1");
            const auto size = target.table.size(), padding = Padded(size) - size;
            const auto before = Cooked(read, geometry, file, size, padding);
            const auto after = Cooked(changed, targetGeometry, next, size, padding);
            for (size_t i = 0; i < padding; ++i) {
                if (after[i] && before[i] != after[i]) {
                    throw std::invalid_argument("Legacy patch changes unowned stage-table padding");
                }
            }
            for (size_t at = 4; at < target.table.size(); at += 12) {
                if (Zero(std::span(target.table).subspan(at, 8)) && Read(target.table, at + 8)
                    && (at + 12 > source.table.size() || Read(target.table, at + 8) != Read(source.table, at + 8))) {
                    throw std::invalid_argument("Legacy patch changes an unused stage-table record");
                }
            }
        }

        void RequireBuildOrders(const Layout & layout, const Layout & source)
        {
            for (const auto & bytes : layout.buildOrders) {
                std::set<std::string> names;
                size_t at = 0, self = 0;
                while (at + 10 <= bytes.size() && bytes[at]) {
                    const auto text = std::span(bytes).subspan(at, 8);
                    const auto zero = std::find(text.begin(), text.end(), 0);
                    const std::string name(text.begin(), zero);
                    const bool ownName = name == "order" && !source.stages.contains(name);
                    if (!Zero(std::span(zero, text.end())) || bytes[at + 8] != '\r' || bytes[at + 9] != '\n'
                        || (!source.stages.contains(name) && !ownName)
                        || (ownName ? ++self > layout.buildOrders.size() : !names.insert(name).second)) {
                        throw std::invalid_argument("Unrecognized legacy build-order metadata: " + name);
                    }
                    at += 10;
                }
                if (!Zero(std::span(bytes).subspan(at))) {
                    throw std::invalid_argument("Nonzero legacy build-order trailer");
                }
                if (names.size() != source.stages.size()) {
                    throw std::invalid_argument("Legacy build-order metadata does not list every source stage");
                }
            }
        }

        void RequireHeader(const RawSector & before, const RawSector & after, std::string_view label, uint64_t sector,
            bool movedEnd = false)
        {
            const bool form1 = before[15] == 2 && after[15] == 2 && !(before[18] & 0x20) && !(after[18] & 0x20);
            for (size_t byte = 0; byte < PayloadOffset; ++byte) {
                if (byte >= 12 && byte < 15) {
                    continue;
                }
                const unsigned mask = movedEnd && form1 && (byte == 18 || byte == 22) ? 0x7E : 0xFF;
                if ((before[byte] & mask) != (after[byte] & mask)) {
                    throw std::invalid_argument("Legacy patch changes an unsupported sector mode/subheader: "
                        + std::string(label) + " sector " + std::to_string(sector) + " byte " + std::to_string(byte)
                        + " (" + std::to_string(before[byte]) + " -> " + std::to_string(after[byte]) + ")");
                }
            }
            if ((before[15] != 2 || (before[18] & 0x20))
                && !std::equal(before.begin() + PayloadOffset + PayloadSize, before.end(),
                    after.begin() + PayloadOffset + PayloadSize)) {
                throw std::invalid_argument("Legacy patch changes unsupported non-Form-1 sector data");
            }
        }

        void RequireMetadata(
            const Layout & source, const Layout & target, const RawSectorReader & read, const RawSectorReader & changed)
        {
            if (source.iso.metadata.size() != target.iso.metadata.size()) {
                throw std::invalid_argument("Legacy patch changes ISO metadata structure");
            }
            const auto mask = [](const SourceCatalog & catalog, const RawSectorReader & reader) {
                SectorBuilder builder;
                for (const auto field : catalog.layoutFields) {
                    if (field.size == 7) {
                        const auto sector = reader(static_cast<uint32_t>(field.offset / RawSectorSize));
                        const auto date =
                            std::span(sector).subspan(static_cast<size_t>(field.offset % RawSectorSize), 7);
                        const int zone = date[6] < 128 ? date[6] : int { date[6] } - 256;
                        if (!Zero(date)
                            && (!date[1] || date[1] > 12 || !date[2] || date[2] > 31 || date[3] > 23 || date[4] > 59
                                || date[5] > 59 || zone < -48 || zone > 52)) {
                            throw std::invalid_argument("Invalid legacy ISO recording timestamp");
                        }
                    }
                    builder.AddRaw(field.offset, Bytes(static_cast<size_t>(field.size)));
                }
                return builder.Finish();
            };
            const auto beforeMask = mask(source.iso, read), afterMask = mask(target.iso, changed);
            for (size_t i = 0; i < source.iso.metadata.size(); ++i) {
                const auto a = source.iso.metadata[i], b = target.iso.metadata[i];
                if (a.count != b.count) {
                    throw std::invalid_argument("Legacy patch resizes ISO metadata");
                }
                for (uint32_t j = 0; j < a.count; ++j) {
                    auto before = read(a.first + j), after = changed(b.first + j);
                    RequireHeader(before, after, "ISO metadata", a.first + j);
                    beforeMask.Apply(a.first + j, before);
                    afterMask.Apply(b.first + j, after);
                    if (!std::equal(before.begin() + PayloadOffset, before.begin() + PayloadOffset + PayloadSize,
                            after.begin() + PayloadOffset)) {
                        const auto mismatch = std::mismatch(before.begin() + PayloadOffset,
                            before.begin() + PayloadOffset + PayloadSize, after.begin() + PayloadOffset);
                        throw std::invalid_argument(
                            "Legacy patch changes unsupported ISO metadata content at source LBA "
                            + std::to_string(a.first + j) + ", payload byte "
                            + std::to_string(mismatch.first - before.begin() - PayloadOffset) + " ("
                            + std::to_string(*mismatch.first) + " -> " + std::to_string(*mismatch.second) + ")");
                    }
                }
            }
        }

        // A package made against the unpatched disc is rebased onto the official patches. An official write the
        // package changes belongs to the package as a whole: keeping its other bytes would mix the two versions,
        // such as official codec text fixes inside a translation's codec text.
        void CarryFileBaseline(const StageSource & effective, SourceFile file, const PatchSource & original,
            const SectorPlan & changed, SectorBuilder & writes)
        {
            std::vector<RawWriteRange> ranges;
            for (const auto write : effective.Writes()) {
                for (uint64_t at = write.offset, end = write.offset + write.size; at < end;) {
                    const auto sector = at / RawSectorSize, start = sector * RawSectorSize;
                    const auto next = (std::min)(end, start + RawSectorSize);
                    const auto first = (std::max)(at - start, uint64_t { PayloadOffset });
                    const auto last = (std::min)(next - start, uint64_t { PayloadOffset + PayloadSize });
                    if (sector >= file.first && first < last) {
                        const auto offset = (sector - file.first) * PayloadSize + first - PayloadOffset;
                        if (offset < file.size) {
                            ranges.push_back({ offset, (std::min)(last - first, file.size - offset) });
                        }
                    }
                    at = next;
                }
            }
            std::sort(ranges.begin(), ranges.end(), [](auto a, auto b) { return a.offset < b.offset; });
            std::vector<RawWriteRange> merged;
            for (const auto range : ranges) {
                if (!merged.empty() && range.offset <= merged.back().offset + merged.back().size) {
                    merged.back().size = (std::max)(merged.back().size, range.offset + range.size - merged.back().offset);
                } else {
                    merged.push_back(range);
                }
            }
            for (const auto range : merged) {
                Bytes before(static_cast<size_t>(range.size)), after, official(before.size());
                original.Read(range.offset, before);
                after = before;
                changed.ApplyRange(range.offset, after);
                if (after == before) {
                    continue;
                }
                effective.ReadFile(file, range.offset, official);
                for (size_t i = 0; i < before.size();) {
                    if (after[i] != before[i] || official[i] == before[i]) {
                        ++i;
                        continue;
                    }
                    const auto start = i;
                    while (i < before.size() && after[i] == before[i] && official[i] != before[i]) {
                        ++i;
                    }
                    writes.AddRaw(range.offset + start, std::span(before).subspan(start, i - start));
                }
            }
        }

        SectorPlan Merge(const SectorPlan & before, const SectorPlan & after, const std::string & label)
        {
            SectorBuilder output;
            before.ForEachWrite([&](uint64_t offset, auto bytes) { output.AddRaw(offset, bytes); });
            after.ForEachWrite([&](uint64_t offset, auto bytes) {
                if (output.HasConflictingWrite(offset, bytes)) {
                    throw std::invalid_argument("Conflicting legacy edits: " + label);
                }
                output.AddRaw(offset, bytes);
            });
            return output.Finish();
        }

        Bytes FilePatch(const SectorPlan & plan)
        {
            Bytes patch { 'I', 'P', 'S', '3', '2' };
            plan.ForEachWrite([&](uint64_t offset, auto bytes) {
                if (offset == 0x45454F46 || bytes.size() > 65535) {
                    throw std::out_of_range("Legacy file delta cannot be represented as bounded IPS32");
                }
                for (int i = 3; i >= 0; --i) {
                    patch.push_back(static_cast<unsigned char>(offset >> (i * 8)));
                }
                patch.push_back(static_cast<unsigned char>(bytes.size() >> 8));
                patch.push_back(static_cast<unsigned char>(bytes.size()));
                patch.insert(patch.end(), bytes.begin(), bytes.end());
            });
            patch.insert(patch.end(), { 'E', 'E', 'O', 'F' });
            return patch;
        }

        std::filesystem::path AddAsset(Packages::Inputs & inputs, const Bytes & bytes)
        {
            const std::filesystem::path path(Sha256Of(bytes));
            if (inputs.assets.contains(path)) {
                return path;
            }
            if (bytes.size() > Packages::AssetLimit) {
                throw std::out_of_range("Inferred legacy asset exceeds 256 MiB");
            }
            size_t total = bytes.size();
            for (const auto & [name, asset] : inputs.assets) {
                static_cast<void>(name);
                if (asset.size() > Packages::AssetLimit - total) {
                    throw std::out_of_range("Inferred legacy assets exceed 256 MiB");
                }
                total += asset.size();
            }
            inputs.assets.emplace(path, bytes);
            return path;
        }

        Bytes CarryStageBaseline(
            const std::string & name, const Bytes & before, const Bytes & after, const StageSource & effective)
        {
            const auto raw = AlignStage(before), native = AlignStage(effective.ReadStage(name));
            if (raw == native) {
                return after;
            }
            const StageResources source(raw), baseline(native), target(after);
            const auto original = source.Catalog(), updated = baseline.Catalog(), next = target.Catalog();
            if (original.size() != updated.size()) {
                throw std::invalid_argument("Native baseline changes resource membership: " + name);
            }
            std::map<DarSelector, Bytes> changes;
            std::vector<ResourceReplacement> verification, carried;
            for (size_t i = 0; i < original.size(); ++i) {
                const auto selector = original[i].selector;
                if (selector != updated[i].selector) {
                    throw std::invalid_argument("Native baseline changes resource identity: " + name);
                }
                const auto left = source.Export(selector), right = baseline.Export(selector);
                if (left == right) {
                    continue;
                }
                changes.emplace(selector, right);
                const auto policy =
                    selector.entry.extension == 'p' ? PcxImport::NativeLayout : PcxImport::PreserveLayout;
                verification.push_back({ selector, Sha256Of(left), changes.at(selector), policy });
                const auto found = std::find_if(
                    next.begin(), next.end(), [&](const auto & entry) { return entry.selector == selector; });
                if (found != next.end() && target.Export(selector) == left) {
                    carried.push_back({ selector, Sha256Of(left), changes.at(selector), policy });
                }
            }
            if ((verification.empty() ? raw : source.ReplaceMany(verification)) != native) {
                throw std::invalid_argument("Native baseline changes unowned stage data: " + name);
            }
            return carried.empty() ? after : target.ReplaceMany(carried);
        }

        void InferStage(const std::string & name, const Bytes & before, const Bytes & after,
            const StageSource & effective, Packages::Inputs & inputs,
            std::map<std::pair<std::string, DarSelector>, Bytes> & claimed, std::map<std::string, Bytes> & wholeStages)
        {
            if (before == after) {
                return;
            }
            const StageResources source(before), target(after);
            const auto &a = source.Tags(), &b = target.Tags();
            if (a.size() != b.size()) {
                throw std::invalid_argument("Legacy patch changes stage tags: " + name);
            }
            auto header = Bytes(after.begin(), after.begin() + PayloadSize);
            std::copy_n(before.begin() + 2, 2, header.begin() + 2);
            for (size_t i = 0; i < a.size(); ++i) {
                if (a[i].mode != b[i].mode || a[i].extension != b[i].extension) {
                    throw std::invalid_argument("Legacy patch changes stage tag kinds: " + name);
                }
                std::copy_n(before.begin() + 8 + i * 8, 4, header.begin() + 8 + i * 8);
                const bool owned = ((a[i].mode == 'n' || a[i].mode == 'r') && a[i].extension == 'd') || a[i].mode == 'c'
                    || (a[i].mode == 's' && a[i].extension == 'b');
                if (!owned
                    && (a[i].size != b[i].size
                        || !std::equal(before.begin() + a[i].offset, before.begin() + a[i].offset + Padded(a[i].size),
                            after.begin() + b[i].offset, after.begin() + b[i].offset + Padded(b[i].size)))) {
                    throw std::invalid_argument("Legacy patch changes an unsupported stage block: " + name);
                }
                if (owned && a[i].mode != 'c') {
                    const auto oldPadding =
                        std::span(before).subspan(a[i].offset + a[i].size, Padded(a[i].size) - a[i].size);
                    const auto padding =
                        std::span(after).subspan(b[i].offset + b[i].size, Padded(b[i].size) - b[i].size);
                    if (!Zero(padding)
                        && !std::equal(oldPadding.begin(), oldPadding.end(), padding.begin(), padding.end())) {
                        throw std::invalid_argument("Legacy patch changes nonzero stage padding: " + name);
                    }
                }
                if (a[i].mode == 'c' && a[i].extension != 0xFF
                    && (i == 0 || a[i - 1].mode != 'c' || a[i - 1].extension == 0xFF)
                    && (a[i].size != b[i].size
                        || !std::equal(before.begin() + a[i].offset, before.begin() + a[i].offset + a[i].size,
                            after.begin() + b[i].offset))) {
                    throw std::invalid_argument("Legacy patch changes a cache prefix: " + name);
                }
                if (a[i].mode == 'c' && a[i].extension == 0xFF
                    && !Zero(std::span(after).subspan(b[i].offset + b[i].size, Padded(b[i].size) - b[i].size))) {
                    throw std::invalid_argument("Legacy target has nonzero cache padding: " + name);
                }
            }
            if (!std::equal(header.begin(), header.end(), before.begin())) {
                throw std::invalid_argument("Legacy patch changes unsupported stage header bytes: " + name);
            }
            const auto old = source.Catalog(), next = target.Catalog();
            bool structural = old.size() != next.size();
            for (size_t i = 0; !structural && i < old.size(); ++i) {
                structural = old[i].selector != next[i].selector
                    || (IsFixedBinary(old[i].selector.entry) && old[i].size != next[i].size);
            }
            if (structural) {
                if (const auto found = wholeStages.find(name); found != wholeStages.end()) {
                    if (found->second != after) {
                        throw std::invalid_argument("Conflicting whole-stage edits: " + name);
                    }
                    return;
                }
                std::map<DarSelector, Bytes> original;
                for (const auto & entry : old) {
                    original.emplace(entry.selector, source.Export(entry.selector));
                }
                std::set<DarSelector> retained;
                for (const auto & entry : next) {
                    retained.insert(entry.selector);
                    const auto bytes = target.Export(entry.selector);
                    const auto found = original.find(entry.selector);
                    if (found != original.end() && found->second == bytes) {
                        continue;
                    }
                    const auto key = entry.selector.entry;
                    if (key.extension == 'p' || key.extension == 'k') {
                        CheckReplacement(key, found == original.end() ? bytes : found->second, bytes,
                            key.extension == 'p' ? PcxImport::NativeLayout : PcxImport::PreserveLayout);
                    } else if (IsFixedBinary(key)) {
                        CheckReplacement(key, bytes, bytes);
                    } else {
                        throw std::invalid_argument("Structural legacy edit changes unsupported resource: " + name);
                    }
                }
                for (const auto & entry : old) {
                    if (!retained.contains(entry.selector) && entry.selector.entry.extension != 'p'
                        && entry.selector.entry.extension != 'k' && !IsFixedBinary(entry.selector.entry)) {
                        throw std::invalid_argument("Structural legacy edit removes unsupported resource: " + name);
                    }
                }
                const auto composed = CarryStageBaseline(name, before, after, effective);
                if (claimed.size() + wholeStages.size() >= 1024) {
                    throw std::out_of_range("Legacy import exceeds 1024 stage/resource edits");
                }
                const auto asset = AddAsset(inputs, composed);
                inputs.packages.front().wholeStages.push_back({ name, Sha256Of(effective.ReadStage(name)), asset });
                wholeStages.emplace(name, after);
                return;
            }
            const StageResources baseline(effective.ReadStage(name));
            for (size_t i = 0; i < old.size(); ++i) {
                if (old[i].selector != next[i].selector) {
                    throw std::invalid_argument("Legacy patch reorders/adds resources: " + name);
                }
                const auto left = source.Export(old[i].selector), right = target.Export(next[i].selector);
                if (left == right) {
                    continue;
                }
                const auto label = name + "/" + Authoring::SelectorText(old[i].selector);
                const auto key = std::make_pair(name, old[i].selector);
                if (const auto found = claimed.find(key); found != claimed.end()) {
                    if (found->second != right) {
                        throw std::invalid_argument("Conflicting legacy resource edits: " + label);
                    }
                    continue;
                }
                const auto original = baseline.Export(old[i].selector);
                auto policy = PcxImport::PreserveLayout;
                if (old[i].selector.entry.extension == 'p') {
                    const bool eightBit = InspectPcx(left).eightBit;
                    InspectPcx(right);
                    for (size_t h = 0; h < 128; ++h) {
                        if ((eightBit || h < 16 || h >= 64) && left[h] != right[h]) {
                            policy = PcxImport::NativeLayout;
                        }
                    }
                }
                if (inputs.packages.front().resources.size() >= 1024) {
                    throw std::out_of_range("Legacy import exceeds 1024 resource edits");
                }
                try {
                    CheckReplacement(old[i].selector.entry, original, right, policy);
                }
                catch (const std::invalid_argument & error) {
                    throw std::invalid_argument(label + ": " + error.what());
                }
                const auto asset = AddAsset(inputs, right);
                inputs.packages.front().resources.push_back(
                    { name, old[i].selector, Sha256Of(original), asset, false, policy });
                claimed.emplace(key, right);
            }
        }

        std::string FileHash(const StageSource & source, SourceFile file, const SectorPlan & edits)
        {
            Sha256Hasher hash;
            for (uint64_t offset = 0; offset < file.size;) {
                const auto count = static_cast<size_t>((std::min)(uint64_t { DeltaBufferSize }, file.size - offset));
                Bytes bytes(count);
                source.ReadFile(file, offset, bytes);
                edits.ApplyRange(offset, bytes);
                hash.Update(bytes);
                offset += count;
            }
            return hash.Finish();
        }

        // Additions and removals must not overlap a legacy edit; record them so later resource edits conflict.
        void IncludeStructuralEdit(Packages::Inputs & inputs, const Packages::Inputs & packages, const std::string & id,
            const Authoring::RecipeEdit & edit, const StageResources & stage, const StageSource & effective,
            std::map<std::pair<std::string, DarSelector>, Bytes> & resources)
        {
            const auto resource = std::make_pair(edit.stage, edit.selector);
            const auto where = id + " at " + edit.stage + "/" + Authoring::SelectorText(edit.selector);
            if (resources.contains(resource)) {
                throw std::invalid_argument("Conflicting mixed resource edits: " + where);
            }
            const StageResources destination(effective.ReadStage(edit.stage));
            const auto present = [&](const StageResources & resources) {
                const auto catalog = resources.Catalog();
                return std::any_of(catalog.begin(), catalog.end(),
                    [&](const auto & entry) { return entry.selector == edit.selector; });
            };
            auto added = edit;
            if (edit.action == ResourceAction::Remove) {
                const auto original = stage.Export(edit.selector);
                CheckResourceSha256(original, edit.expectedSha256);
                if (!present(destination) || destination.Export(edit.selector) != original) {
                    throw std::invalid_argument("Removed resource was changed by a legacy patch: " + where);
                }
                added.file.clear();
                resources.emplace(resource, Bytes {});
            } else {
                if (present(stage) || present(destination)) {
                    throw std::invalid_argument("Added resource is already present: " + where);
                }
                const auto & bytes = packages.assets.at(edit.file);
                CheckNewResource(edit.selector.entry, bytes, edit.pcxImport);
                added.file = AddAsset(inputs, bytes);
                resources.emplace(resource, bytes);
            }
            inputs.packages.front().resources.push_back(std::move(added));
        }

        void IncludePackages(Packages::Inputs & inputs, const Packages::Inputs & packages,
            const StageSource & effective, std::map<std::pair<std::string, DarSelector>, Bytes> & resources,
            std::map<std::string, SectorPlan> & files, std::map<std::string, Bytes> & wholeStages,
            const StageSource *originalSource = nullptr, std::string_view baselineSha256 = {})
        {
            Packages::BinaryBudget budget;
            std::optional<PngCodec> png;
            for (const auto & package : packages.packages) {
                const auto & source =
                    originalSource && package.baselineSha256 != baselineSha256 ? *originalSource : effective;
                if (!package.patches.empty()) {
                    throw std::invalid_argument(
                        "Mixed composition requires resource/file packages without positional patches: " + package.id);
                }
                if (!package.wholeStages.empty()) {
                    throw std::invalid_argument(
                        "Mixed packages cannot supply internal whole-stage edits: " + package.id);
                }
                for (const auto & edit : package.resources) {
                    const StageResources stage(source.ReadStage(edit.stage));
                    if (edit.action != ResourceAction::Replace) {
                        IncludeStructuralEdit(inputs, packages, package.id, edit, stage, effective, resources);
                        if (resources.size() + files.size() + wholeStages.size() > 1024) {
                            throw std::out_of_range("Combined legacy/package action limit exceeded");
                        }
                        continue;
                    }
                    const auto original = stage.Export(edit.selector);
                    CheckResourceSha256(original, edit.expectedSha256);
                    auto bytes = packages.assets.at(edit.file);
                    if (edit.png) {
                        if (!png) {
                            png.emplace();
                        }
                        bytes = png->Import(original, bytes);
                    }
                    CheckReplacement(edit.selector.entry, original, bytes, edit.pcxImport);
                    const auto resource = std::make_pair(edit.stage, edit.selector);
                    if (const auto found = resources.find(resource); found != resources.end()) {
                        if (found->second != bytes) {
                            throw std::invalid_argument("Conflicting mixed resource edits: " + package.id + " at "
                                + edit.stage + "/" + Authoring::SelectorText(edit.selector));
                        }
                        continue;
                    }
                    const auto asset = AddAsset(inputs, bytes);
                    const StageResources destination(effective.ReadStage(edit.stage));
                    inputs.packages.front().resources.push_back({ edit.stage, edit.selector,
                        Sha256Of(destination.Export(edit.selector)), asset, false, edit.pcxImport });
                    resources.emplace(resource, std::move(bytes));
                    if (resources.size() + files.size() + wholeStages.size() > 1024) {
                        throw std::out_of_range("Combined legacy/package action limit exceeded");
                    }
                }
                for (const auto & edit : package.files) {
                    const auto file = source.File(edit.path);
                    if (Packages::FileHash(source, file) != edit.expectedSha256) {
                        throw std::invalid_argument("ISO file source SHA-256 mismatch: " + edit.path);
                    }
                    const PatchSource input { file.size,
                        [&](uint64_t offset, auto bytes) { source.ReadFile(file, offset, bytes); } };
                    const auto decoded = DecodePatch(
                        edit.patch.format, packages.assets.at(edit.patch.file), &input, file.size, file.size);
                    budget.Check(decoded, file.size);
                    SectorBuilder writes;
                    for (const auto & write : decoded.writes) {
                        writes.AddRaw(write.offset, write.bytes);
                    }
                    const auto changed = writes.Finish();
                    for (const auto range : edit.writeRanges) {
                        if (range.offset > file.size || range.size > file.size - range.offset
                            || range.size > Packages::AssetLimit - budget.expanded
                            || ++budget.records > PatchWriteLimit) {
                            throw std::out_of_range(
                                "ISO explicit write range exceeds its file or combined write budget");
                        }
                        budget.expanded += static_cast<size_t>(range.size);
                        for (uint64_t at = range.offset, left = range.size; left;) {
                            const auto count = static_cast<size_t>((std::min)(left, uint64_t { DeltaBufferSize }));
                            Bytes bytes(count);
                            input.Read(at, bytes);
                            changed.ApplyRange(at, bytes);
                            writes.AddRaw(at, bytes);
                            at += count;
                            left -= count;
                        }
                    }
                    if (&source != &effective) {
                        CarryFileBaseline(effective, effective.File(edit.path), input, changed, writes);
                    }
                    const auto edits = writes.Finish();
                    if (FileHash(source, file, edits) != edit.targetSha256) {
                        throw std::invalid_argument("Package ISO file target SHA-256 mismatch: " + edit.path);
                    }
                    files[edit.path] = Merge(files[edit.path], edits, package.id + " at " + edit.path);
                    if (resources.size() + files.size() + wholeStages.size() > 1024) {
                        throw std::out_of_range("Combined legacy/package action limit exceeded");
                    }
                }
            }
        }
    } // namespace

    std::vector<Input> LoadSelections(const std::vector<Selection> & selected)
    {
        if (selected.empty() || selected.size() > 32) {
            throw std::invalid_argument("Select 1-32 legacy inputs");
        }
        std::vector<Input> inputs;
        std::map<std::filesystem::path, nlohmann::json> manifests;
        size_t total = 0;
        for (const auto & entry : selected) {
            auto bytes = Packages::ReadBytes(entry.path, Packages::AssetLimit - total);
            total += bytes.size();
            const auto label = entry.path.filename().u8string();
            inputs.push_back({ entry.format, std::move(bytes), std::string(label.begin(), label.end()), entry.overrides,
                entry.group });
            const auto path = entry.path.parent_path() / L"ketchup-legacy.json";
            if (std::filesystem::exists(path) && !manifests.contains(path)) {
                const auto data = Packages::ReadBytes(path, 1024 * 1024);
                auto manifest = nlohmann::json::parse(data);
                if (manifest.at("schema") != 1 || !manifest.at("ordered_groups").is_array()) {
                    throw std::invalid_argument("Unsupported ordered legacy manifest: " + path.string());
                }
                manifests.emplace(path, std::move(manifest));
            }
        }
        std::map<std::string, std::map<size_t, size_t>> positions;
        std::set<std::string> groups;
        for (const auto & [path, manifest] : manifests) {
            std::set<std::string> files;
            for (const auto & group : manifest.at("ordered_groups")) {
                const auto id = group.at("id").get<std::string>();
                if (!Packages::ValidId(id) || !groups.insert(id).second || !group.at("patches").is_array()
                    || group.at("patches").empty() || group.at("patches").size() > 32) {
                    throw std::invalid_argument("Invalid or duplicate ordered legacy group: " + id);
                }
                size_t position = 0;
                for (const auto & patch : group.at("patches")) {
                    const auto file = patch.at("file").get<std::string>();
                    const auto digest = NormalizeSha256(patch.at("sha256").get<std::string>());
                    if (file.empty() || file.find_first_of("/\\:") != std::string::npos || file == "." || file == ".."
                        || !files.insert(file).second) {
                        throw std::invalid_argument("Invalid or duplicate ordered legacy filename: " + file);
                    }
                    for (size_t i = 0; i < selected.size(); ++i) {
                        if (selected[i].path.parent_path() == path.parent_path() && inputs[i].label == file) {
                            if (inputs[i].format != PatchFormat::Ppf3 || Sha256Of(inputs[i].bytes) != digest
                                || (!inputs[i].group.empty() && inputs[i].group != id)) {
                                throw std::invalid_argument("Ordered legacy member type/hash/group mismatch: " + file);
                            }
                            inputs[i].group = id;
                            positions[id].emplace(i, position);
                        }
                    }
                    ++position;
                }
            }
        }
        for (const auto & [id, slots] : positions) {
            static_cast<void>(id);
            std::map<size_t, Input> ordered;
            for (const auto & [index, position] : slots) {
                ordered.emplace(position, std::move(inputs[index]));
            }
            auto member = ordered.begin();
            for (const auto & [index, position] : slots) {
                static_cast<void>(position);
                inputs[index] = std::move(member++->second);
            }
        }
        return inputs;
    }

    SectorPlan PpfWrites(const Input & input, const PatchSource & source)
    {
        if (input.format != PatchFormat::Ppf3) {
            throw std::invalid_argument("A positional package baseline supports only PPF3");
        }
        Ppf3 patch(input.bytes);
        if (!patch.IsRawImage()) {
            throw std::invalid_argument("Legacy import requires raw-image PPF3");
        }
        if (patch.HasBlockCheck()) {
            Bytes block(1024);
            source.Read(0x9320, block);
            if (!std::equal(block.begin(), block.end(), patch.BlockCheck().begin())) {
                throw std::invalid_argument("Legacy PPF source block check mismatch: " + input.label);
            }
        }
        SectorBuilder writes;
        patch.ForEach([&](uint64_t offset, std::span<unsigned char> bytes) {
            if (offset > source.size || bytes.size() > source.size - offset) {
                throw std::out_of_range("Legacy PPF write exceeds verified source");
            }
            for (const auto & [address, value] : input.overrides) {
                if (address >= offset && address - offset < bytes.size()) {
                    bytes[static_cast<size_t>(address - offset)] = value;
                }
            }
            writes.AddRaw(offset, bytes);
            return true;
        });
        return writes.Finish();
    }

    bool UsesPpfBaseline(std::span<const Input> inputs, const std::vector<Packages::Package> & packages,
        const std::string & baselineSha256, std::span<const std::string> unpatched)
    {
        return !packages.empty() && std::all_of(inputs.begin(), inputs.end(), [](const auto & input) {
            return input.format == PatchFormat::Ppf3;
        }) && std::any_of(packages.begin(), packages.end(), [&](const auto & package) {
            return package.baselineSha256 != baselineSha256
                && std::find(unpatched.begin(), unpatched.end(), package.baselineSha256) == unpatched.end();
        });
    }

    PatchSource RawSource(uint32_t geometry, RawSectorReader read)
    {
        return { uint64_t { geometry } * RawSectorSize, [read = std::move(read)](uint64_t offset, auto bytes) {
                    while (!bytes.empty()) {
                        const auto sector = read(static_cast<uint32_t>(offset / RawSectorSize));
                        const auto within = static_cast<size_t>(offset % RawSectorSize);
                        const auto count = (std::min)(RawSectorSize - within, bytes.size());
                        std::copy_n(sector.begin() + within, count, bytes.begin());
                        offset += count;
                        bytes = bytes.subspan(count);
                    }
                } };
    }

    Bytes AlignModel(std::span<const unsigned char> model)
    {
        const auto objects = KmdObjectCount(model, model.size()), header = 32 + 88 * objects;
        struct Part
        {
            size_t offset, size, field, alignment;
        };
        struct Field
        {
            size_t pointer, count, stride, alignment;
        };
        constexpr Field fields[] { { 56, 52, 8, 4 }, { 60, 4, 4, 4 }, { 68, 64, 8, 4 }, { 72, 4, 4, 4 },
            { 76, 4, 8, 4 }, { 80, 4, 2, 2 } };
        std::vector<Part> parts;
        for (size_t i = 0; i < objects; ++i) {
            for (const auto field : fields) {
                const auto base = 32 + 88 * i;
                const size_t count = Read(model, base + field.count), offset = Read(model, base + field.pointer);
                if (!count) {
                    continue;
                }
                if (offset < header || offset > model.size() || count > (model.size() - offset) / field.stride) {
                    throw std::invalid_argument("Legacy KMD table exceeds its model");
                }
                parts.push_back({ offset, count * field.stride, base + field.pointer, field.alignment });
            }
        }
        if (std::none_of(parts.begin(), parts.end(), [](auto part) { return part.offset % part.alignment; })) {
            return { model.begin(), model.end() };
        }
        std::map<std::pair<size_t, size_t>, size_t> relocated;
        for (const auto part : parts) {
            relocated.emplace(std::make_pair(part.offset, part.size), 0);
        }
        size_t previous = header;
        for (const auto & [range, unused] : relocated) {
            static_cast<void>(unused);
            if (range.first < previous || !Zero(model.subspan(previous, range.first - previous))) {
                throw std::invalid_argument("Cannot normalize overlapping KMD tables or nonzero unowned gaps");
            }
            previous = range.first + range.second;
        }
        if (!Zero(model.subspan(previous))) {
            throw std::invalid_argument("Cannot normalize a nonzero KMD trailer");
        }
        std::stable_sort(parts.begin(), parts.end(), [](auto a, auto b) {
            return std::make_pair(a.alignment == 2, a.offset) < std::make_pair(b.alignment == 2, b.offset);
        });
        Bytes output(model.begin(), model.begin() + header);
        std::set<std::pair<size_t, size_t>> copied;
        for (const auto part : parts) {
            const auto key = std::make_pair(part.offset, part.size);
            if (copied.insert(key).second) {
                output.resize(output.size() + (part.alignment - output.size() % part.alignment) % part.alignment);
                relocated.at(key) = output.size();
                output.insert(output.end(), model.begin() + part.offset, model.begin() + part.offset + part.size);
            }
            Put(output, part.field, static_cast<uint32_t>(relocated.at(key)));
        }
        if (output.size() > model.size()) {
            throw std::invalid_argument("KMD normalization would grow the model");
        }
        output.resize(model.size());
        return output;
    }

    Bytes AlignStage(Bytes stage)
    {
        const auto tags = ParseStageHeader(stage, stage.size(), true);
        const auto stageSize = tags.empty() ? PayloadSize : tags.back().offset + Padded(tags.back().size);
        stage.resize(stageSize);
        Put(stage, 2, static_cast<uint32_t>(stageSize / PayloadSize), 2);
        // Bytes past a block's size are never read; patches that shrink a block may leave old bytes there.
        for (const auto & tag : tags) {
            if (tag.mode != 'c' || tag.extension == 0xFF) {
                std::fill(stage.begin() + tag.offset + tag.size, stage.begin() + tag.offset + Padded(tag.size),
                    static_cast<unsigned char>(0));
            }
        }
        const auto original = stage;
        const auto store = [&](size_t index, size_t oldSize, const Bytes & bytes) {
            const auto & tag = tags.at(index);
            if (Padded(bytes.size()) != Padded(oldSize)) {
                throw std::invalid_argument("Legacy alignment would change a stage block allocation");
            }
            const auto old = std::span(original).subspan(tag.offset, oldSize);
            if (std::equal(old.begin(), old.end(), bytes.begin(), bytes.end())) {
                return;
            }
            if (!Zero(std::span(original).subspan(tag.offset + oldSize, Padded(oldSize) - oldSize))) {
                throw std::invalid_argument("Legacy alignment would consume nonzero block padding");
            }
            std::fill_n(stage.begin() + tag.offset, Padded(oldSize), static_cast<unsigned char>(0));
            std::copy(bytes.begin(), bytes.end(), stage.begin() + tag.offset);
            Put(stage, 4 + index * 8 + 4, static_cast<uint32_t>(bytes.size()));
        };
        for (size_t i = 0; i < tags.size(); ++i) {
            const auto & tag = tags[i];
            if ((tag.mode == 'n' || tag.mode == 'r') && tag.extension == 'd') {
                const auto dar = std::span(original).subspan(tag.offset, tag.size);
                Bytes output;
                for (size_t at = 0; at < dar.size();) {
                    if (DarTail(dar, at)) {
                        output.resize(output.size() + dar.size() - at);
                        break;
                    }
                    if (dar.size() - at < 8) {
                        throw std::invalid_argument("Truncated legacy DAR record");
                    }
                    const size_t size = Read(dar, at + 4);
                    if (!size || size > dar.size() - at - 8) {
                        throw std::invalid_argument("Invalid legacy DAR size");
                    }
                    const auto start = output.size();
                    output.insert(output.end(), dar.begin() + at, dar.begin() + at + 8);
                    const auto data = dar.subspan(at + 8, size);
                    const auto payload =
                        Read(dar, at + 2, 2) == 'k' ? AlignModel(data) : Bytes(data.begin(), data.end());
                    output.insert(output.end(), payload.begin(), payload.end());
                    const auto aligned = payload.size() + (4 - payload.size() % 4) % 4;
                    output.resize(start + 8 + aligned);
                    Put(output, start + 4, static_cast<uint32_t>(aligned));
                    at += 8 + size;
                }
                store(i, tag.size, output);
            } else if (tag.mode == 'c' && tag.extension != 0xFF) {
                size_t end = i;
                while (end < tags.size() && tags[end].mode == 'c' && tags[end].extension != 0xFF) {
                    ++end;
                }
                if (end == tags.size()) {
                    throw std::invalid_argument("Missing legacy cache boundary");
                }
                Bytes output(original.begin() + tag.offset, original.begin() + tag.offset + tag.size);
                for (size_t entry = i; entry < end; ++entry) {
                    const auto & current = tags[entry];
                    const auto data =
                        std::span(original).subspan(current.offset + current.size, tags[entry + 1].size - current.size);
                    const auto payload = current.extension == 'k' ? AlignModel(data) : Bytes(data.begin(), data.end());
                    output.resize(output.size() + (4 - output.size() % 4) % 4);
                    Put(stage, 4 + entry * 8 + 4, static_cast<uint32_t>(output.size()));
                    output.insert(output.end(), payload.begin(), payload.end());
                }
                output.resize(output.size() + (4 - output.size() % 4) % 4);
                store(end, tags[end].size, output);
                i = end;
            }
        }
        ParseStage(stage);
        // Rebuild DARs that end in a zero tail the way a resource edit would, so equivalent stages compare equal.
        const StageResources resources(stage);
        std::vector<Bytes> members;
        std::vector<ResourceReplacement> canonical;
        members.reserve(tags.size());
        for (size_t i = 0; i < tags.size(); ++i) {
            if ((tags[i].mode == 'n' || tags[i].mode == 'r') && tags[i].extension == 'd') {
                const auto dar = std::span(stage).subspan(tags[i].offset, Read(stage, 4 + i * 8 + 4));
                const auto entries = ParseDar(dar);
                if (!entries.empty() && entries.back().header + 8 + entries.back().size < dar.size()) {
                    const DarSelector selector { i, entries.front().key };
                    members.push_back(resources.Export(selector));
                    canonical.push_back({ selector, Sha256Of(members.back()), members.back() });
                }
            }
        }
        return canonical.empty() ? stage : resources.ReplaceMany(canonical);
    }

    Layout ReadLayout(uint32_t geometry, const RawSectorReader & read, bool allowDummy)
    {
        Layout result { StageSource::ReadIso(geometry, read), {}, {}, {}, {}, {} };
        const auto file = result.iso.files.at("/MGS/STAGE.DIR;1");
        const auto dummy = result.iso.files.at("/DUMMY3M.DAT;1");
        const auto first = Cooked(read, geometry, file, 0, 4);
        const uint64_t end = uint64_t { Read(first, 0) } + 12;
        const auto size = 4 + ((end - 4 + 11) / 12) * 12;
        if (end < 16 || size > file.size || size > 16 * 1024 * 1024) {
            throw std::invalid_argument("Invalid legacy stage directory size");
        }
        result.table = Cooked(read, geometry, file, 0, static_cast<size_t>(size));
        const auto & table = result.table;
        result.live.resize((file.size + PayloadSize - 1) / PayloadSize);
        result.dummyLive.resize(dummy.size / PayloadSize);
        for (size_t i = 0; i < (size + PayloadSize - 1) / PayloadSize; ++i) {
            result.live[i] = true;
        }
        for (size_t at = 4; at < table.size(); at += 12) {
            const auto nameBytes = std::span(table).subspan(at, 8);
            const auto zero = std::find(nameBytes.begin(), nameBytes.end(), 0);
            if (!Zero(std::span(zero, nameBytes.end()))) {
                throw std::invalid_argument("Invalid legacy stage-name padding");
            }
            const std::string name(nameBytes.begin(), zero);
            if (name.empty()) {
                continue;
            }
            const size_t relative = Read(table, at + 8);
            const uint64_t lba = uint64_t { file.first } + relative;
            const bool inFile = relative < result.live.size();
            const bool inDummy = allowDummy && lba >= dummy.first && lba - dummy.first < result.dummyLive.size();
            if ((!inFile && !inDummy) || lba >= geometry
                || (inFile && relative < (size + PayloadSize - 1) / PayloadSize)) {
                throw std::invalid_argument("Legacy stage overlaps its table or exceeds its known containers: " + name);
            }
            const auto header = Cooked(read, geometry, { static_cast<uint32_t>(lba), PayloadSize }, 0, PayloadSize);
            const bool order = name == "order" && header[0] != 1;
            const size_t count = order ? 1 : Read(header, 2, 2);
            auto & live = inFile ? result.live : result.dummyLive;
            const size_t firstSector = inFile ? relative : static_cast<size_t>(lba - dummy.first);
            if ((!order && header[0] != 1) || !count || count > 0x7FFF || count > live.size() - firstSector
                || (order && !inFile)) {
                throw std::invalid_argument("Invalid legacy stage allocation: " + name);
            }
            const SourceFile stage { static_cast<uint32_t>(lba), static_cast<uint32_t>(count * PayloadSize) };
            if (order) {
                // Some packers include one or two copies of their name/CRLF build list.
                if (result.buildOrders.size() >= 2) {
                    throw std::out_of_range("Too many legacy build-order copies");
                }
                if (!result.buildOrders.empty() && result.buildOrders.front() != header) {
                    throw std::invalid_argument("Conflicting legacy build-order copies");
                }
                result.buildOrders.push_back(header);
            } else if (!result.stages.emplace(name, stage).second) {
                throw std::invalid_argument("Conflicting duplicate legacy stage: " + name);
            }
            for (size_t sector = firstSector; sector < firstSector + count; ++sector) {
                if (live[sector]) {
                    throw std::invalid_argument("Overlapping legacy stage allocations");
                }
                live[sector] = true;
            }
        }
        return result;
    }

    Packages::Inputs Infer(std::span<Input> patches, uint32_t geometry, const RawSectorReader & read,
        std::span<const unsigned char> baseline, const std::string & key, const Packages::Inputs & packages)
    {
        const auto source = ReadLayout(geometry, read);
        std::vector<Ppf3> base { Ppf3(Bytes(baseline.begin(), baseline.end())) };
        const StageSource effective(geometry, read, base);
        const auto raw = RawSource(geometry, read);
        Packages::Inputs inputs;
        inputs.key = key;
        inputs.packages.emplace_back();
        std::map<std::pair<std::string, DarSelector>, Bytes> resources;
        std::map<std::string, SectorPlan> fileEdits;
        std::map<std::string, Bytes> wholeStages;
        auto grouped = OrderedGroups(patches, raw);
        for (auto & patch : grouped) {
            std::optional<CopyImage> copy;
            SectorPlan intent;
            uint32_t targetGeometry = geometry;
            if (patch.format == PatchFormat::Xdelta) {
                if (!patch.overrides.empty()) {
                    throw std::invalid_argument("Whole-disc xdelta byte overrides are unsupported");
                }
                copy.emplace(DecodeDiscXdelta(patch.bytes, raw, DiscXdeltaChecksum::WashedPsx));
                if (copy->Size() < raw.size || copy->Size() % RawSectorSize) {
                    throw std::invalid_argument("Legacy xdelta shrinks the disc or has partial raw sectors");
                }
                targetGeometry = static_cast<uint32_t>(copy->Size() / RawSectorSize);
            } else if (patch.format == PatchFormat::Ppf3) {
                intent = PpfWrites(patch, raw);
            } else {
                throw std::invalid_argument("Legacy semantic import supports only whole-disc xdelta and PPF3");
            }
            const RawSectorReader changed = [&](uint32_t sector) {
                RawSector bytes;
                if (copy) {
                    copy->Read(raw, uint64_t { sector } * RawSectorSize, bytes);
                } else {
                    bytes = read(sector);
                    intent.Apply(sector, bytes);
                }
                return bytes;
            };
            const auto target = ReadLayout(targetGeometry, changed, true);
            RequireBuildOrders(target, source);
            if (source.iso.files.size() != target.iso.files.size() || source.stages.size() != target.stages.size()) {
                std::string extra;
                for (const auto & [path, file] : target.iso.files) {
                    if (!source.iso.files.contains(path)) {
                        extra = " added ISO file " + path;
                        break;
                    }
                }
                for (const auto & [name, file] : target.stages) {
                    if (!source.stages.contains(name)) {
                        extra += " added stage " + name;
                        break;
                    }
                }
                throw std::invalid_argument("Legacy patch changes ISO-file or stage membership: " + patch.label
                    + " (files " + std::to_string(source.iso.files.size()) + " -> "
                    + std::to_string(target.iso.files.size()) + ", stages " + std::to_string(source.stages.size())
                    + " -> " + std::to_string(target.stages.size()) + ")" + extra);
            }
            RequireMetadata(source, target, read, changed);
            RequireTablePadding(source, target, geometry, read, targetGeometry, changed);
            std::vector<bool> abandoned(source.live.size());
            for (const auto & [name, file] : source.stages) {
                const auto found = target.stages.find(name);
                if (found == target.stages.end()) {
                    throw std::invalid_argument("Legacy patch removes stage: " + name);
                }
                const auto before = Cooked(read, geometry, file, 0, file.size);
                const auto after = Cooked(changed, targetGeometry, found->second, 0, found->second.size);
                const auto dummy = target.iso.files.at("/DUMMY3M.DAT;1");
                if (!patch.group.empty() && found->second.first >= dummy.first
                    && uint64_t { found->second.first } + found->second.size / PayloadSize
                        <= uint64_t { dummy.first } + dummy.size / PayloadSize) {
                    const auto stageFile = source.iso.files.at("/MGS/STAGE.DIR;1");
                    for (size_t i = file.first - stageFile.first;
                        i < file.first - stageFile.first + file.size / PayloadSize; ++i) {
                        abandoned[i] = true;
                    }
                }
                if (name == "order" && before[0] != 1) {
                    if (before != after) {
                        throw std::invalid_argument("Legacy patch changes build-order metadata");
                    }
                } else {
                    try {
                        InferStage(name, before, AlignStage(after), effective, inputs, resources, wholeStages);
                    }
                    catch (const std::invalid_argument & error) {
                        throw std::invalid_argument("Legacy stage " + name + ": " + error.what());
                    }
                }
            }
            std::vector<bool> owned(targetGeometry), originallyOwned(geometry);
            for (const auto extent : target.iso.metadata) {
                for (uint64_t i = extent.first; i < extent.End(); ++i) {
                    owned[static_cast<size_t>(i)] = true;
                }
            }
            for (const auto extent : source.iso.metadata) {
                for (uint64_t i = extent.first; i < extent.End(); ++i) {
                    originallyOwned[static_cast<size_t>(i)] = true;
                }
            }
            for (const auto & [path, file] : source.iso.files) {
                const auto found = target.iso.files.find(path);
                if (found == target.iso.files.end()) {
                    throw std::invalid_argument("Legacy patch removes ISO file: " + path);
                }
                const auto next = found->second;
                const bool stages = path == "/MGS/STAGE.DIR;1", dummy = path == "/DUMMY3M.DAT;1";
                if (!stages && file.size != next.size) {
                    throw std::invalid_argument("Legacy patch resizes unsupported ISO file: " + path);
                }
                if (!file.size) {
                    continue;
                }
                const size_t count = (next.size + PayloadSize - 1) / PayloadSize;
                const size_t originalCount = (file.size + PayloadSize - 1) / PayloadSize;
                const auto sourceEnd = read(file.first + static_cast<uint32_t>(originalCount - 1));
                for (size_t i = 0; i < originalCount; ++i) {
                    originallyOwned[file.first + i] = true;
                }
                SectorBuilder writes;
                for (size_t i = 0; i < count; ++i) {
                    if (owned[next.first + i]) {
                        throw std::invalid_argument("Legacy target has aliased ISO files");
                    }
                    owned[next.first + i] = true;
                    const auto after = changed(next.first + static_cast<uint32_t>(i));
                    RawSector before {};
                    if (i * PayloadSize < file.size) {
                        before = read(file.first + static_cast<uint32_t>(i));
                    }
                    const bool movedEnd =
                        stages && originalCount != count && (i == originalCount - 1 || i == count - 1);
                    if (movedEnd) {
                        const auto flags = i == count - 1 ? sourceEnd[18] & 0x81 : 0;
                        if ((after[18] & 0x81) != flags || (after[22] & 0x81) != flags) {
                            throw std::invalid_argument(
                                "Legacy STAGE.DIR end-of-file flags do not follow its allocation");
                        }
                    }
                    RequireHeader(i < originalCount ? before : read(file.first), after, path, i, movedEnd);
                    const auto data = std::span(after).subspan(PayloadOffset, PayloadSize);
                    if (dummy && (i >= target.dummyLive.size() || !target.dummyLive[i]) && !Zero(data)) {
                        throw std::invalid_argument("Legacy target uses reserved DUMMY3M space");
                    }
                    if (stages) {
                        if (!target.live[i] && (i >= abandoned.size() || !abandoned[i])
                            && !std::equal(data.begin(), data.end(), before.begin() + PayloadOffset)) {
                            throw std::invalid_argument("Legacy target changes unowned STAGE.DIR data");
                        }
                        continue;
                    }
                    if (dummy) {
                        continue;
                    }
                    const auto amount = (std::min)(PayloadSize, size_t { file.size } - i * PayloadSize);
                    RawSector low {}, high;
                    high.fill(255);
                    const auto originalOffset = uint64_t { next.first + i } * RawSectorSize;
                    intent.ApplyRange(originalOffset, low);
                    intent.ApplyRange(originalOffset, high);
                    for (size_t at = 0; at < PayloadSize;) {
                        const bool explicitWrite = low[PayloadOffset + at] == high[PayloadOffset + at];
                        if (before[PayloadOffset + at] == after[PayloadOffset + at] && !explicitWrite) {
                            ++at;
                            continue;
                        }
                        const auto start = at++;
                        while (at < PayloadSize
                            && (before[PayloadOffset + at] != after[PayloadOffset + at]
                                || low[PayloadOffset + at] == high[PayloadOffset + at])) {
                            ++at;
                        }
                        if (at > amount || before[15] != 2 || (before[18] & 0x20)) {
                            throw std::invalid_argument(
                                "Legacy write changes unsupported file padding/sector data: " + path);
                        }
                        writes.AddRaw(i * PayloadSize + start, data.subspan(start, at - start));
                    }
                }
                const auto edits = writes.Finish();
                if (edits.ByteCount()) {
                    fileEdits[path] = Merge(fileEdits[path], edits, path);
                }
            }
            for (uint32_t i = 0; i < targetGeometry; ++i) {
                if (!owned[i]) {
                    const auto after = changed(i);
                    const auto data = std::span(after).subspan(PayloadOffset, PayloadSize);
                    if (i >= geometry || originallyOwned[i]) {
                        if (!Zero(data)) {
                            throw std::invalid_argument("Legacy target adds unowned disc payload");
                        }
                    } else {
                        const auto before = read(i);
                        RequireHeader(before, after, "unowned", i);
                        if (!std::equal(data.begin(), data.end(), before.begin() + PayloadOffset)) {
                            throw std::invalid_argument("Legacy target changes unowned disc payload");
                        }
                    }
                }
            }
        }
        const auto baselineHash = Sha256Of(baseline);
        std::optional<StageSource> originalSource;
        if (std::any_of(packages.packages.begin(), packages.packages.end(),
                [&](const auto & package) { return package.baselineSha256 != baselineHash; })) {
            const auto unpatched = UnpatchedInventoryHashes(effective.BlockCheck());
            for (const auto & package : packages.packages) {
                if (package.baselineSha256 != baselineHash
                    && std::find(unpatched.begin(), unpatched.end(), package.baselineSha256) == unpatched.end()) {
                    throw std::invalid_argument("Unverified package baseline rebase: " + package.id);
                }
            }
            std::vector<Ppf3> none;
            originalSource.emplace(geometry, read, none);
        }
        IncludePackages(inputs, packages, effective, resources, fileEdits, wholeStages,
            originalSource ? &*originalSource : nullptr, baselineHash);
        if (resources.size() + fileEdits.size() + wholeStages.size() > 1024) {
            throw std::out_of_range("Combined legacy/package action limit exceeded");
        }
        auto & inferred = inputs.packages.front();
        for (auto & whole : inferred.wholeStages) {
            const StageResources original(effective.ReadStage(whole.stage));
            const StageResources target(inputs.assets.at(whole.file));
            const auto catalog = target.Catalog();
            std::vector<ResourceReplacement> replacements;
            for (const auto & edit : inferred.resources) {
                if (edit.stage == whole.stage) {
                    const auto found = std::find_if(catalog.begin(), catalog.end(),
                        [&](const auto & entry) { return entry.selector == edit.selector; });
                    std::optional<ResourceKey> after;
                    if (edit.after) {
                        after = edit.after->entry;
                    }
                    if (edit.action == ResourceAction::Add) {
                        if (found != catalog.end()) {
                            throw std::invalid_argument("Added resource conflicts with a structural edit: "
                                + whole.stage + "/" + Authoring::SelectorText(edit.selector));
                        }
                        replacements.push_back(
                            { edit.selector, {}, inputs.assets.at(edit.file), edit.pcxImport, edit.action, after });
                        continue;
                    }
                    if (found == catalog.end()) {
                        throw std::invalid_argument(
                            "Resource edit conflicts with removed structural resource: " + whole.stage);
                    }
                    const auto current = target.Export(edit.selector);
                    if (edit.action == ResourceAction::Remove) {
                        if (current != original.Export(edit.selector)) {
                            throw std::invalid_argument("Conflicting structural resource edits: " + whole.stage + "/"
                                + Authoring::SelectorText(edit.selector));
                        }
                        replacements.push_back({ edit.selector, Sha256Of(current), {}, edit.pcxImport, edit.action });
                        continue;
                    }
                    const auto & replacement = inputs.assets.at(edit.file);
                    if (current == replacement) {
                        continue;
                    }
                    if (current != original.Export(edit.selector)) {
                        throw std::invalid_argument("Conflicting structural resource edits: " + whole.stage + "/"
                            + Authoring::SelectorText(edit.selector));
                    }
                    replacements.push_back({ edit.selector, Sha256Of(current), replacement, edit.pcxImport });
                }
            }
            if (!replacements.empty()) {
                whole.file = AddAsset(inputs, target.ReplaceMany(replacements));
            }
            std::erase_if(inferred.resources, [&](const auto & edit) { return edit.stage == whole.stage; });
        }
        for (const auto & [path, edits] : fileEdits) {
            const auto file = effective.File(path);
            const auto bytes = FilePatch(edits);
            const auto digest = Sha256Of(bytes);
            const auto asset = AddAsset(inputs, bytes);
            inputs.packages.front().files.push_back({ path, Packages::FileHash(effective, file),
                FileHash(effective, file, edits), { PatchFormat::Ips32, asset, digest }, {} });
        }
        size_t bytes = 0;
        for (const auto & [path, asset] : inputs.assets) {
            static_cast<void>(path);
            if (asset.size() > Packages::AssetLimit - bytes) {
                throw std::out_of_range("Inferred legacy assets exceed 256 MiB");
            }
            bytes += asset.size();
        }
        return inputs;
    }

    std::string Key(std::span<const Input> inputs, const std::string & source, std::span<const unsigned char> baseline,
        std::string_view packageKey, std::string_view provenance)
    {
        if ((inputs.empty() && packageKey.empty()) || inputs.size() > 32) {
            throw std::invalid_argument("Select 1-32 legacy inputs or enabled resource/file packages");
        }
        std::vector<std::string> identities;
        std::map<std::string, std::vector<std::string>> groups;
        size_t bytes = 0, xdelta = 0;
        for (const auto & input : inputs) {
            if (input.format != PatchFormat::Xdelta && input.format != PatchFormat::Ppf3) {
                throw std::invalid_argument("Legacy semantic import supports only whole-disc xdelta and PPF3");
            }
            if (input.format == PatchFormat::Xdelta && !input.overrides.empty()) {
                throw std::invalid_argument("Whole-disc xdelta byte overrides are unsupported");
            }
            if (!input.group.empty() && (!Packages::ValidId(input.group) || input.format != PatchFormat::Ppf3)) {
                throw std::invalid_argument("Ordered legacy groups require a valid id and PPF3 inputs");
            }
            if (input.bytes.size() > Packages::AssetLimit - bytes) {
                throw std::out_of_range("Legacy inputs exceed 256 MiB");
            }
            bytes += input.bytes.size();
            if (input.format == PatchFormat::Xdelta) {
                ++xdelta;
            }
            auto identity = std::to_string(static_cast<int>(input.format)) + ":" + Sha256Of(input.bytes);
            for (const auto & [address, value] : input.overrides) {
                identity += ":" + std::to_string(address) + "=" + std::to_string(value);
            }
            if (input.group.empty()) {
                identities.push_back(std::move(identity));
            } else {
                groups[input.group].push_back(std::move(identity));
            }
        }
        if (xdelta > 1) {
            throw std::invalid_argument("Legacy composition accepts at most one whole-disc xdelta");
        }
        for (const auto & [group, members] : groups) {
            std::string identity = "ordered-group:" + group;
            for (const auto & member : members) {
                identity += ":" + member;
            }
            identities.push_back(std::move(identity));
        }
        std::sort(identities.begin(), identities.end());
        std::string identity = std::string(CompilerVersion) + ";" + std::string(Packages::CompilerVersion) + ";"
            + NormalizeSha256(source) + ";" + Sha256Of(baseline);
        for (const auto & part : identities) {
            identity += ";" + part;
        }
        if (!packageKey.empty()) {
            identity += ";packages:" + NormalizeSha256(std::string(packageKey));
        }
        if (!provenance.empty()) {
            identity += ";official:" + NormalizeSha256(std::string(provenance));
        }
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(identity.data()), identity.size()));
    }
} // namespace Ketchup::Legacy

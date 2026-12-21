#pragma once

#include "ketchup_package.h"
#include "ketchup_patch.h"
#include "ketchup_recipe.h"
#include "ketchup_resource.h"
#include "nlohmann/json.hpp"

#include <filesystem>
#include <fstream>
#include <map>

// Writes an inferred legacy import as a ketchup.json package: stage resources (with whole stages decomposed into
// replace/add/remove entries) and equal-size ISO file edits re-encoded as BPS.
namespace KetchupExport
{
    using namespace Ketchup;
    using Bytes = std::vector<unsigned char>;
    using Json = nlohmann::ordered_json;

    struct Metadata
    {
        std::string id, name, description, game, sourceSha256, baselineSha256;
    };

    inline void Varint(Bytes &out, uint64_t value)
    {
        for (;;)
        {
            const auto low = static_cast<unsigned char>(value & 0x7F);
            value >>= 7;
            if (!value)
            {
                out.push_back(static_cast<unsigned char>(low | 0x80));
                return;
            }
            out.push_back(low);
            --value;
        }
    }

    // Equal-size BPS: literal TargetRead for each range, SourceRead in between.
    inline Bytes EncodeBps(std::span<const unsigned char> source, std::span<const unsigned char> target,
        std::span<const std::pair<uint64_t, uint64_t>> ranges)
    {
        if (source.size() != target.size()) throw std::invalid_argument("BPS export expects an equal-size file edit");
        Bytes out {'B', 'P', 'S', '1'};
        Varint(out, source.size());
        Varint(out, target.size());
        Varint(out, 0);
        const auto action = [&](uint64_t mode, uint64_t length) { Varint(out, ((length - 1) << 2) | mode); };
        uint64_t at = 0;
        for (const auto &[offset, size] : ranges)
        {
            if (offset > at) action(0, offset - at);
            action(1, size);
            out.insert(out.end(), target.begin() + static_cast<ptrdiff_t>(offset),
                target.begin() + static_cast<ptrdiff_t>(offset + size));
            at = offset + size;
        }
        if (at < target.size()) action(0, target.size() - at);
        const auto put = [&](uint32_t value) {
            for (int i = 0; i < 4; ++i) out.push_back(static_cast<unsigned char>(value >> (8 * i)));
        };
        put(Crc32(source));
        put(Crc32(target));
        put(Crc32(out));
        return out;
    }

    inline std::string Extension(Resources::ResourceKey key)
    {
        if (key.extension == 'p') return "pcx";
        if (key.extension == 'k' || Resources::IsFixedBinary(key)) return std::string(1, static_cast<char>(key.extension));
        throw std::invalid_argument("Unsupported resource type for package export");
    }

    inline std::string Format(Resources::ResourceKey key, Resources::PcxImport policy)
    {
        if (key.extension == 'p') return policy == Resources::PcxImport::NativeLayout ? "pcx-native" : "pcx";
        return key.extension == 'k' ? "kmd" : "raw";
    }

    // Picks the narrowest import policy the replacement satisfies.
    inline Resources::PcxImport Policy(Resources::ResourceKey key, std::span<const unsigned char> before,
        std::span<const unsigned char> after)
    {
        try
        {
            Resources::CheckReplacement(key, before, after, Resources::PcxImport::PreserveLayout);
            return Resources::PcxImport::PreserveLayout;
        }
        catch (const std::invalid_argument &)
        {
            if (key.extension != 'p') throw;
        }
        Resources::CheckReplacement(key, before, after, Resources::PcxImport::NativeLayout);
        return Resources::PcxImport::NativeLayout;
    }

    class Writer
    {
    public:
        Json resources = Json::array(), files = Json::array();

        std::string Asset(std::span<const unsigned char> bytes, const std::string &extension)
        {
            auto name = "assets/" + Sha256Of(bytes) + "." + extension;
            assets.emplace(name, Bytes(bytes.begin(), bytes.end()));
            return name;
        }

        void Replace(const std::string &stage, Resources::DarSelector selector, std::span<const unsigned char> before,
            std::span<const unsigned char> after, Resources::PcxImport policy)
        {
            resources.push_back({{"stage", stage}, {"entry", Authoring::SelectorText(selector)},
                {"format", Format(selector.entry, policy)}, {"file", Asset(after, Extension(selector.entry))},
                {"expect_sha256", Sha256Of(before)}});
        }

        void Write(const std::filesystem::path &directory, const Metadata &meta) const
        {
            if (std::filesystem::exists(directory) && !std::filesystem::is_empty(directory))
                throw std::invalid_argument("Package export directory must be new or empty");
            std::filesystem::create_directories(directory / "assets");
            Json manifest {{"version", 1}, {"id", meta.id}, {"name", meta.name}, {"description", meta.description},
                {"target", {{"backend", "psx-disc"}, {"game", meta.game}, {"source_sha256", meta.sourceSha256},
                    {"baseline_sha256", meta.baselineSha256}}}};
            if (!resources.empty())
            {
                auto sorted = resources;
                std::stable_sort(sorted.begin(), sorted.end(), [](const Json &a, const Json &b) {
                    return std::make_pair(a["stage"].get<std::string>(), a["entry"].get<std::string>())
                        < std::make_pair(b["stage"].get<std::string>(), b["entry"].get<std::string>());
                });
                manifest["resources"] = sorted;
            }
            if (!files.empty()) manifest["files"] = files;
            for (const auto &[name, bytes] : assets) Save(directory / name, bytes);
            const auto text = manifest.dump(2) + "\n";
            Save(directory / "ketchup.json", Bytes(text.begin(), text.end()));
        }

    private:
        std::map<std::string, Bytes> assets;

        static void Save(const std::filesystem::path &path, const Bytes &bytes)
        {
            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            if (!file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
                throw std::runtime_error("Cannot write package export: " + path.string());
        }
    };

    inline void DecomposeStage(Writer &writer, const std::string &stage, const Bytes &before, const Bytes &after)
    {
        const Resources::StageResources original(before), target(after);
        if (original.Tags().size() != target.Tags().size())
            throw std::invalid_argument("Cannot decompose a stage whose tag table changed: " + stage);
        const auto originalCatalog = original.Catalog(), targetCatalog = target.Catalog();
        for (size_t tag = 0; tag < original.Tags().size(); ++tag)
        {
            const auto &a = original.Tags()[tag], &b = target.Tags()[tag];
            if (a.mode != b.mode || a.extension != b.extension)
                throw std::invalid_argument("Cannot decompose a stage whose tag kinds changed: " + stage);
            std::vector<Resources::ResourceKey> from, to;
            for (const auto &entry : originalCatalog)
                if (entry.selector.tag == tag) from.push_back(entry.selector.entry);
            for (const auto &entry : targetCatalog)
                if (entry.selector.tag == tag) to.push_back(entry.selector.entry);
            const std::set<Resources::ResourceKey> fromSet(from.begin(), from.end()), toSet(to.begin(), to.end());
            if (fromSet.size() != from.size() || toSet.size() != to.size())
                throw std::invalid_argument("Cannot decompose duplicate DAR keys: " + stage);
            std::vector<Resources::ResourceKey> keptFrom, keptTo;
            std::copy_if(from.begin(), from.end(), std::back_inserter(keptFrom),
                [&](auto key) { return toSet.contains(key); });
            std::copy_if(to.begin(), to.end(), std::back_inserter(keptTo),
                [&](auto key) { return fromSet.contains(key); });
            if (keptFrom != keptTo) throw std::invalid_argument("Cannot decompose reordered DAR members: " + stage);
            for (const auto key : from)
            {
                const Resources::DarSelector selector {tag, key};
                if (!toSet.contains(key))
                {
                    writer.resources.push_back({{"stage", stage}, {"entry", Authoring::SelectorText(selector)},
                        {"action", "remove"}, {"expect_sha256", Sha256Of(original.Export(selector))}});
                    continue;
                }
                const auto old = original.Export(selector), updated = target.Export(selector);
                if (old != updated) writer.Replace(stage, selector, old, updated, Policy(key, old, updated));
            }
            for (size_t i = 0; i < to.size(); ++i)
            {
                if (fromSet.contains(to[i])) continue;
                if (!i) throw std::invalid_argument("Cannot export a member added before a DAR's first entry: " + stage);
                const Resources::DarSelector selector {tag, to[i]};
                const auto bytes = target.Export(selector);
                const auto policy =
                    to[i].extension == 'p' ? Resources::PcxImport::NativeLayout : Resources::PcxImport::PreserveLayout;
                Resources::CheckNewResource(to[i], bytes, policy);
                writer.resources.push_back({{"stage", stage}, {"entry", Authoring::SelectorText(selector)},
                    {"action", "add"}, {"after", Authoring::SelectorText({tag, to[i - 1]})},
                    {"format", Format(to[i], policy)}, {"file", writer.Asset(bytes, Extension(to[i]))}});
            }
        }
    }

    inline void ExportPackage(const std::filesystem::path &directory, const Metadata &meta,
        const Packages::Inputs &inputs, const StageSource &effective)
    {
        if (inputs.packages.size() != 1) throw std::invalid_argument("Package export expects one inferred package");
        const auto &package = inputs.packages.front();
        Writer writer;
        for (const auto &edit : package.resources)
        {
            if (edit.action != Resources::ResourceAction::Replace || edit.png)
                throw std::invalid_argument("Package export expects inferred raw replacements");
            const auto before = Resources::StageResources(effective.ReadStage(edit.stage)).Export(edit.selector);
            writer.Replace(edit.stage, edit.selector, before, inputs.assets.at(edit.file), edit.pcxImport);
        }
        for (const auto &whole : package.wholeStages)
            DecomposeStage(writer, whole.stage, effective.ReadStage(whole.stage), inputs.assets.at(whole.file));
        for (const auto &edit : package.files)
        {
            const auto file = effective.File(edit.path);
            Bytes before(file.size);
            effective.ReadFile(file, 0, before);
            const PatchSource input {file.size, [&](uint64_t offset, std::span<unsigned char> bytes) {
                effective.ReadFile(file, offset, bytes);
            }};
            const auto decoded =
                DecodePatch(edit.patch.format, inputs.assets.at(edit.patch.file), &input, file.size, file.size);
            auto after = before;
            std::vector<std::pair<uint64_t, uint64_t>> ranges;
            auto writes = decoded.writes;
            std::sort(writes.begin(), writes.end(), [](const auto &a, const auto &b) { return a.offset < b.offset; });
            for (const auto &write : writes)
            {
                if (write.offset > after.size() || write.bytes.size() > after.size() - write.offset)
                    throw std::out_of_range("File edit exceeds its file: " + edit.path);
                std::copy(write.bytes.begin(), write.bytes.end(), after.begin() + static_cast<ptrdiff_t>(write.offset));
                const auto end = write.offset + write.bytes.size();
                if (!ranges.empty() && write.offset <= ranges.back().first + ranges.back().second)
                    ranges.back().second = (std::max)(ranges.back().first + ranges.back().second, end)
                        - ranges.back().first;
                else
                    ranges.emplace_back(write.offset, write.bytes.size());
            }
            if (Sha256Of(before) != edit.expectedSha256 || Sha256Of(after) != edit.targetSha256)
                throw std::invalid_argument("File edit does not reproduce its pinned hashes: " + edit.path);
            Json entry {{"path", edit.path}, {"expect_sha256", edit.expectedSha256},
                {"target_sha256", edit.targetSha256}, {"patch", writer.Asset(EncodeBps(before, after, ranges), "bps")}};
            // Sparse inferred edits pad record gaps with source bytes; only their explicit ranges are intent.
            if (edit.sparse)
            {
                ranges.clear();
                for (const auto range : edit.writeRanges) ranges.emplace_back(range.offset, range.size);
            }
            if (!ranges.empty() && ranges.size() <= Packages::WriteRangeLimit)
            {
                entry["write_ranges"] = Json::array();
                for (const auto &[offset, size] : ranges)
                    entry["write_ranges"].push_back({{"offset", offset}, {"size", size}});
            }
            writer.files.push_back(std::move(entry));
        }
        writer.Write(directory, meta);
    }
} // namespace KetchupExport

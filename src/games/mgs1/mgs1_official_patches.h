#pragma once
#include "mgs1_official_settings.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace MGS1Official
{
    struct Scope
    {
        std::string_view game;
        uint32_t mask;
        std::string_view table, sha256;
    };
    struct Record
    {
        std::string_view id, file, iso, stage, resource, issues;
        uint32_t offset, size, images, relative, stageOffset;
        uint8_t bucket;
        bool ram, available;
    };
} // namespace MGS1Official

#include "mgs1_official_catalogue.h"

namespace MGS1Official
{
    inline const Scope *FindScope(std::string_view game)
    {
        const auto found =
            std::find_if(Scopes.begin(), Scopes.end(), [&](const auto & scope) { return scope.game == game; });
        return found == Scopes.end() ? nullptr : &*found;
    }

    inline const Record *Find(
        const Scope & scope, bool ram, uint32_t offset, std::optional<std::string_view> file, size_t size)
    {
        auto found = std::lower_bound(Records.begin(), Records.end(), offset,
            [](const auto & record, uint32_t address) { return record.offset < address; });
        const Record *result = nullptr;
        for (; found != Records.end() && found->offset == offset; ++found) {
            if (!(found->images & scope.mask) || found->ram != ram || !found->available) {
                continue;
            }
            if (file ? found->file != *file : found->size != size) {
                continue;
            }
            if (result) {
                return nullptr;
            }
            result = &*found;
        }
        return result;
    }

    inline std::string_view Bucket(const Record & record)
    {
        return BucketNames.at(record.bucket);
    }

    inline std::optional<Group> SelectableGroup(const Record & record)
    {
        if (!record.available || !record.issues.empty()) {
            return {};
        }
        const auto bucket = Bucket(record);
        if (bucket == "storage.labels") {
            return Group::StorageText;
        }
        if (bucket == "discs.prompts") {
            return Group::DiscPromptText;
        }
        if (bucket.starts_with("achievements.")) {
            return Group::Achievements;
        }
        if (bucket == "cutscenes.effect-lifetimes") {
            return Group::CutsceneEffects;
        }
        if (bucket == "display.font-width") {
            return Group::BitmapWidths;
        }
        if (bucket == "controls.font-glyphs") {
            return Group::ControllerFontIcons;
        }
        if (bucket == "controls.codec-dialogue" || bucket == "controls.cutscene-dialogue"
            || bucket == "controls.codec-ui" || bucket == "controls.item-descriptions"
            || bucket == "controls.start-prompt" || bucket == "controls.torture-prompt") {
            return Group::ControllerIcons;
        }
        return {};
    }

    inline bool Enabled(const Settings & settings, const Record & record)
    {
        const auto group = SelectableGroup(record);
        return !group || settings.enabled.at(static_cast<size_t>(*group));
    }

    enum class Overlap
    {
        None,
        SharedResource,
        ChangedBytes
    };
    inline Overlap Compare(std::span<const unsigned char> original, std::span<const unsigned char> baseline,
        std::span<const unsigned char> composed, size_t first, size_t size)
    {
        if (std::equal(original.begin(), original.end(), baseline.begin(), baseline.end())) {
            return Overlap::None;
        }
        if (std::equal(baseline.begin(), baseline.end(), composed.begin(), composed.end())) {
            return Overlap::None;
        }
        if (original.size() == baseline.size() && first <= baseline.size() && size <= baseline.size() - first
            && std::equal(original.begin() + first, original.begin() + first + size, baseline.begin() + first)) {
            return Overlap::None;
        }
        if (original.size() != baseline.size() || composed.size() != baseline.size() || first > baseline.size()
            || size > baseline.size() - first) {
            return Overlap::SharedResource;
        }
        for (size_t i = first; i < first + size; ++i) {
            if (original[i] != baseline[i] && composed[i] != baseline[i]) {
                return Overlap::ChangedBytes;
            }
        }
        return Overlap::SharedResource;
    }
} // namespace MGS1Official

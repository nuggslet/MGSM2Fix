#include "ketchup_recipe_types.h"
#include "ketchup_manifest.h"
#include "ketchup_sector.h"
#include "ketchup_sha256.h"

#include <charconv>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <tuple>

namespace Ketchup::Authoring
{
    Resources::DarSelector ParseSelector(std::string_view text)
    {
        const auto colon = text.find(':'), dot = text.find('.');
        if (colon == std::string_view::npos || dot != colon + 5 || !colon) {
            throw std::invalid_argument("DAR selector must be TAG:HHHH.TYPE, for example 1:e625.p");
        }
        size_t tag = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + colon, tag);
        if (parsed.ec != std::errc {} || parsed.ptr != text.data() + colon) {
            throw std::invalid_argument("DAR tag index must be a decimal integer");
        }
        if (tag > (PayloadSize - 4) / 8) {
            throw std::out_of_range("DAR tag index exceeds the stage header");
        }
        const auto hex = [](std::string_view value) {
            uint16_t result = 0;
            const auto number = std::from_chars(value.data(), value.data() + value.size(), result, 16);
            if (value.size() != 4 || number.ec != std::errc {} || number.ptr != value.data() + value.size()) {
                throw std::invalid_argument("DAR ids and numeric types must have four hexadecimal digits");
            }
            return result;
        };
        const auto id = hex(text.substr(colon + 1, 4));
        const auto type = text.substr(dot + 1);
        uint16_t extension;
        if (type.size() == 1 && ((type[0] >= 'a' && type[0] <= 'z') || (type[0] >= 'A' && type[0] <= 'Z'))) {
            extension = static_cast<uint16_t>(type[0] >= 'A' && type[0] <= 'Z' ? type[0] + 'a' - 'A' : type[0]);
        } else {
            extension = hex(type);
        }
        return { tag, { id, extension } };
    }

    std::string SelectorText(Resources::DarSelector selector)
    {
        std::ostringstream result;
        result << selector.tag << ':' << std::hex << std::setfill('0') << std::setw(4) << selector.entry.id << '.';
        if (selector.entry.extension >= 'a' && selector.entry.extension <= 'z') {
            result << static_cast<char>(selector.entry.extension);
        } else {
            result << std::setw(4) << selector.entry.extension;
        }
        return result.str();
    }

    void BuildRecipe::VerifyBaseline(std::string source, std::span<const std::string> patches) const
    {
        if (sourceSha256 != NormalizeSha256(std::move(source))) {
            throw std::invalid_argument("Recipe source SHA-256 does not match the selected track");
        }
        if (patches.size() != patchesSha256.size()) {
            throw std::invalid_argument("Recipe baseline PPF count does not match");
        }
        for (size_t i = 0; i < patches.size(); ++i) {
            if (NormalizeSha256(patches[i]) != patchesSha256[i]) {
                throw std::invalid_argument("Recipe baseline PPF SHA-256/order mismatch at index " + std::to_string(i));
            }
        }
    }

    BuildRecipe ParseRecipe(std::span<const unsigned char> bytes, const std::filesystem::path & path)
    {
        const auto json = ParseManifestJson(bytes);
        JsonFields(json, { "version", "source_sha256", "patches_sha256", "edits" });
        if (!json.at("version").is_number_integer() || json.at("version") != 1) {
            throw std::invalid_argument("Only recipe version 1 is supported");
        }
        if (!json.at("patches_sha256").is_array() || json.at("patches_sha256").size() > 1024
            || !json.at("edits").is_array() || json.at("edits").empty() || json.at("edits").size() > 1024) {
            throw std::invalid_argument("Recipe requires 0..1024 baseline hashes and 1..1024 edits");
        }
        BuildRecipe recipe { NormalizeSha256(JsonText(json.at("source_sha256"))), {}, {} };
        for (const auto & hash : json.at("patches_sha256")) {
            recipe.patchesSha256.push_back(NormalizeSha256(JsonText(hash)));
        }
        const auto directory = std::filesystem::absolute(path).parent_path();
        for (const auto & edit : json.at("edits")) {
            using Resources::ResourceAction;
            auto action = ResourceAction::Replace;
            if (edit.is_object() && edit.contains("action")) {
                const auto name = JsonText(edit.at("action"));
                if (name == "add") {
                    action = ResourceAction::Add;
                } else if (name == "remove") {
                    action = ResourceAction::Remove;
                } else if (name != "replace") {
                    throw std::invalid_argument("Recipe edit action must be replace, add or remove");
                }
            }
            if (action == ResourceAction::Add) {
                JsonFields(edit, { "stage", "entry", "file", "format", "action" }, { "after" }, "edits[]");
            } else if (action == ResourceAction::Remove) {
                JsonFields(edit, { "stage", "entry", "expect_sha256", "action" }, {}, "edits[]");
            } else {
                JsonFields(edit, { "stage", "entry", "expect_sha256", "file", "format" }, { "action" }, "edits[]");
            }
            auto stage = JsonText(edit.at("stage"));
            if (stage.size() > 8 || stage == "-"
                || std::any_of(stage.begin(), stage.end(), [](unsigned char c) { return c < 33 || c > 126; })) {
                throw std::invalid_argument("Recipe stage names must contain 1..8 printable ASCII characters");
            }
            const auto selector = ParseSelector(JsonText(edit.at("entry")));
            if (selector.entry.extension != 'p' && selector.entry.extension != 'k'
                && !Resources::IsFixedBinary(selector.entry)) {
                throw std::invalid_argument("Recipe edits support PCX p, KMD k and binary g/r/b resources");
            }
            RecipeEdit parsed { std::move(stage), selector };
            parsed.action = action;
            if (action != ResourceAction::Add) {
                parsed.expectedSha256 = NormalizeSha256(JsonText(edit.at("expect_sha256")));
            }
            if (action != ResourceAction::Remove) {
                const auto fileText = JsonText(edit.at("file"));
                const std::filesystem::path relative(std::u8string(fileText.begin(), fileText.end()));
                if (relative.has_root_path()) {
                    throw std::invalid_argument("Recipe asset paths must be relative to the recipe");
                }
                const auto format = JsonText(edit.at("format"));
                if ((selector.entry.extension == 'k' && format != "kmd")
                    || (selector.entry.extension == 'p' && format != "png" && format != "pcx" && format != "pcx-native")
                    || (Resources::IsFixedBinary(selector.entry) && format != "raw")) {
                    throw std::invalid_argument(
                        "Recipe format must match its resource: png/pcx/pcx-native for p, kmd for k, raw for g/r/b");
                }
                if (action == ResourceAction::Add && selector.entry.extension == 'p' && format != "pcx-native") {
                    throw std::invalid_argument("Added PCX resources must use the pcx-native format");
                }
                parsed.file = (directory / relative).lexically_normal();
                parsed.png = format == "png";
                parsed.pcxImport =
                    format == "pcx-native" ? Resources::PcxImport::NativeLayout : Resources::PcxImport::PreserveLayout;
            }
            if (edit.contains("after")) {
                parsed.after = ParseSelector(JsonText(edit.at("after")));
                if (parsed.after->tag != selector.tag || parsed.after->entry == selector.entry) {
                    throw std::invalid_argument("Recipe add anchors must name another resource in the same DAR tag");
                }
            }
            recipe.edits.push_back(std::move(parsed));
        }
        std::sort(recipe.edits.begin(), recipe.edits.end(), [](const auto & a, const auto & b) {
            return std::tie(a.stage, a.selector) < std::tie(b.stage, b.selector);
        });
        for (size_t i = 1; i < recipe.edits.size(); ++i) {
            if (recipe.edits[i - 1].stage == recipe.edits[i].stage
                && recipe.edits[i - 1].selector == recipe.edits[i].selector) {
                throw std::invalid_argument("Duplicate recipe resource target");
            }
        }
        return recipe;
    }
} // namespace Ketchup::Authoring

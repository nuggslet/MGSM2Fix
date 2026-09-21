#pragma once

#include "nlohmann/json.hpp"
#include <span>

namespace Ketchup::ManifestJson
{
    nlohmann::json ParseManifestJson(std::span<const unsigned char> bytes);
    // Requires every name in `required`, allows those in `optional`, and rejects anything else.
    // `where` names the object in errors, e.g. "patches[2]".
    void JsonFields(const nlohmann::json & object, std::initializer_list<const char *> required,
        std::initializer_list<const char *> optional = {}, std::string_view where = "manifest");
    std::string JsonText(const nlohmann::json & value, std::string_view where = {});
} // namespace Ketchup::ManifestJson

namespace Ketchup::Authoring
{
    using ManifestJson::JsonFields;
    using ManifestJson::JsonText;
    using ManifestJson::ParseManifestJson;
} // namespace Ketchup::Authoring

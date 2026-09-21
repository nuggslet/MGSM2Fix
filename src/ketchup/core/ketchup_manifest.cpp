#include "ketchup_manifest.h"
#include <set>

namespace Ketchup::ManifestJson
{
    nlohmann::json ParseManifestJson(std::span<const unsigned char> bytes)
    {
        if (bytes.empty() || bytes.size() > 1024 * 1024) {
            throw std::invalid_argument("Manifest must contain 1..1048576 bytes");
        }
        using Json = nlohmann::json;
        std::vector<std::set<std::string>> keys;
        return Json::parse(bytes.begin(), bytes.end(), [&](int depth, Json::parse_event_t event, Json & value) {
            if (depth > 8) {
                throw std::invalid_argument("Manifest nesting limit exceeded");
            }
            if (event == Json::parse_event_t::object_start) {
                keys.emplace_back();
            } else if (event == Json::parse_event_t::object_end) {
                keys.pop_back();
            } else if (event == Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second) {
                throw std::invalid_argument("Duplicate manifest JSON field: " + value.get<std::string>());
            }
            return true;
        });
    }

    void JsonFields(const nlohmann::json & object, std::initializer_list<const char *> required,
        std::initializer_list<const char *> optional, std::string_view where)
    {
        const std::string label(where);
        if (!object.is_object()) {
            throw std::invalid_argument(label + " must be a JSON object");
        }
        for (const auto name : required) {
            if (!object.contains(name)) {
                throw std::invalid_argument(label + " is missing the required field \"" + name + "\"");
            }
        }
        const auto known = [&](const std::string & key) {
            const auto matches = [&](const char *name) { return key == name; };
            return std::any_of(required.begin(), required.end(), matches)
                || std::any_of(optional.begin(), optional.end(), matches);
        };
        for (const auto & [key, value] : object.items()) {
            if (!known(key)) {
                throw std::invalid_argument(label + " has an unknown field \"" + key + "\"");
            }
        }
    }

    std::string JsonText(const nlohmann::json & value, std::string_view where)
    {
        const auto label = where.empty() ? std::string("Manifest text fields") : std::string(where);
        if (!value.is_string()) {
            throw std::invalid_argument(label + " must be a string");
        }
        auto result = value.get<std::string>();
        if (result.empty() || result.find('\0') != std::string::npos) {
            throw std::invalid_argument(label + " must be nonempty and contain no NUL bytes");
        }
        return result;
    }} // namespace Ketchup::ManifestJson

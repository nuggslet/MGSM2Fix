#include "ketchup_package.h"
#include "ketchup_recipe_types.h"
#include <fstream>
#include <utility>

namespace Ketchup::Packages
{
    std::vector<unsigned char> ReadBytes(const std::filesystem::path & path, size_t limit)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        const auto text = path.u8string();
        const std::string label(text.begin(), text.end());
        if (!input) {
            throw std::runtime_error("Cannot open package input: " + label);
        }
        const auto size = input.tellg();
        if (size < 0 || static_cast<uint64_t>(size) > limit) {
            throw std::out_of_range("Excessive package input: " + label);
        }
        std::vector<unsigned char> bytes(static_cast<size_t>(size));
        input.seekg(0);
        if (!input.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
            throw std::runtime_error("Cannot read package input: " + label);
        }
        return bytes;
    }

    bool ValidId(std::string_view id)
    {
        return !id.empty() && id.size() <= 80 && std::all_of(id.begin(), id.end(), [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        });
    }

    std::filesystem::path AssetPath(const std::filesystem::path & manifest, const std::string & text)
    {
        const std::filesystem::path relative(std::u8string(text.begin(), text.end()));
        if (relative.has_root_path() || relative.empty() || relative.filename().empty()) {
            throw std::invalid_argument("Package assets must use relative file paths");
        }
        for (const auto & part : relative) {
            if (part == L"..") {
                throw std::invalid_argument("Package assets cannot use parent paths");
            }
        }
        return (std::filesystem::absolute(manifest).parent_path() / relative).lexically_normal();
    }

    bool ValidResourcePath(std::string_view path)
    {
        if (path.size() < 2 || path.size() > 240 || path.front() != '/' || path.back() == '/') {
            return false;
        }
        size_t start = 1;
        for (size_t at = 1; at <= path.size(); ++at) {
            if (at == path.size() || path[at] == '/') {
                const auto part = path.substr(start, at - start);
                if (part.empty() || part == "." || part == "..") {
                    return false;
                }
                start = at + 1;
            } else if (path[at] < 0x21 || path[at] > 0x7E || path[at] == '\\' || path[at] == ':') {
                return false;
            }
        }
        return true;
    }

    namespace
    {
        std::string PathText(const std::filesystem::path & path)
        {
            const auto text = path.u8string();
            return { text.begin(), text.end() };
        }

        std::string AsciiLower(std::string text)
        {
            for (auto & c : text) {
                if (c >= 'A' && c <= 'Z') {
                    c = static_cast<char>(c - 'A' + 'a');
                }
            }
            return text;
        }

        std::string Item(std::string_view where, size_t index)
        {
            return std::string(where) + "[" + std::to_string(index) + "]";
        }

        std::optional<PatchFormat> ExtensionFormat(const std::filesystem::path & file)
        {
            const auto extension = AsciiLower(PathText(file.extension()));
            constexpr std::pair<std::string_view, std::string_view> Extensions[] {
                { ".ppf", "ppf3" },
                { ".ips", "ips" },
                { ".ips32", "ips32" },
                { ".bps", "bps" },
                { ".xdelta", "xdelta" },
                { ".xdelta3", "xdelta" },
                { ".vcdiff", "xdelta" },
            };
            for (const auto & [suffix, name] : Extensions) {
                if (extension == suffix) {
                    return ParsePatchFormat(name);
                }
            }
            return {};
        }

        std::string Hash(const Json & value, const std::string & where)
        {
            const auto text = JsonText(value, where);
            try {
                return NormalizeSha256(text);
            }
            catch (const std::invalid_argument &) {
                throw std::invalid_argument(where + " must be a 64-digit hexadecimal SHA-256");
            }
        }

        PatchFormat Format(const std::string & name, const std::string & where)
        {
            try {
                return ParsePatchFormat(name);
            }
            catch (const std::invalid_argument &) {
                throw std::invalid_argument(where + " must be ppf3, ips, ips32, bps or xdelta");
            }
        }

        PatchFormat FormatFromExtension(const std::string & file, const std::string & where)
        {
            if (const auto format = ExtensionFormat(std::filesystem::path(std::u8string(file.begin(), file.end())))) {
                return *format;
            }
            throw std::invalid_argument(where + ": cannot tell the patch format of \"" + file
                + "\" from its extension; add \"format\" (ppf3, ips, ips32, bps or xdelta)");
        }

        bool RegionBackend(std::string_view backend)
        {
            return backend == "ds-files" || backend == "arcade-roms";
        }

        // Backend-specific rules. Parse applies them when a manifest names its backend; Load applies
        // them after filling an omitted backend from the selected folder.
        void CheckBackend(const Package & package)
        {
            if (!package.files.empty() && package.backend != "psx-disc") {
                throw std::invalid_argument("\"files\" is only supported by psx-disc packages");
            }
            if (package.nativeTrapBanks && package.backend != "gb-rom") {
                throw std::invalid_argument("\"native_trap_banks\" is only supported by gb-rom packages");
            }
            if (package.dsText
                && (package.backend != "ds-files" || (!package.game.empty() && package.game != "dawn-of-sorrow-ds"))) {
                throw std::invalid_argument("\"ds_text\" is only supported by Dawn of Sorrow packages");
            }
            if (RegionBackend(package.backend)) {
                if (!package.patches.empty() || !package.resources.empty()) {
                    throw std::invalid_argument(
                        package.backend + " packages list their patches inside each \"resources\" entry");
                }
                for (const auto & edit : package.bundleResources) {
                    if (edit.growth != BundleGrowth::Fixed && package.backend != "ds-files") {
                        throw std::invalid_argument("Resource \"growth\" is only supported by ds-files packages");
                    }
                }
            } else if (!package.bundleResources.empty()) {
                throw std::invalid_argument(
                    "Resources with \"path\" are only supported by ds-files and arcade-roms packages");
            }
        }

        Package ParseManifest(std::span<const unsigned char> bytes, const std::filesystem::path & path)
        {
            const auto json = ManifestJson::ParseManifestJson(bytes);
            JsonFields(json, { "version" },
                { "id", "name", "author", "description", "mod_version", "enabled", "target", "requires", "patches",
                    "resources", "files", "ds_text", "native_trap_banks", "scripts", "script_api", "assets",
                    "mgs1_text" });
            if (!json.at("version").is_number_integer() || json.at("version") != 1) {
                throw std::invalid_argument("\"version\" must be the number 1");
            }
            if (json.contains("files") + json.contains("ds_text") + json.contains("native_trap_banks") > 1) {
                throw std::invalid_argument("\"files\", \"ds_text\" and \"native_trap_banks\" cannot be combined");
            }
            Package result;
            if (json.contains("id")) {
                result.id = JsonText(json.at("id"), "\"id\"");
                if (!ValidId(result.id)) {
                    throw std::invalid_argument(
                        "\"id\" must use 1..80 lowercase letters, digits, '.', '_' or '-'");
                }
            } else {
                const auto folder = PathText(std::filesystem::absolute(path).parent_path().filename());
                result.id = AsciiLower(folder);
                if (!ValidId(result.id)) {
                    throw std::invalid_argument("The folder name \"" + folder
                        + "\" cannot be used as the package id; add \"id\" using 1..80 lowercase letters, digits, "
                          "'.', '_' or '-'");
                }
            }
            const auto optionalText = [&](const char *field, size_t limit) -> std::string {
                if (!json.contains(field)) {
                    return {};
                }
                const auto where = std::string("\"") + field + "\"";
                auto text = JsonText(json.at(field), where);
                if (text.size() > limit) {
                    throw std::invalid_argument(where + " must be at most " + std::to_string(limit) + " bytes");
                }
                return text;
            };
            result.name = optionalText("name", 80);
            result.author = optionalText("author", 80);
            optionalText("description", 4096);
            result.modVersion = optionalText("mod_version", 80);
            result.enabled = true;
            if (json.contains("enabled")) {
                if (!json.at("enabled").is_boolean()) {
                    throw std::invalid_argument("\"enabled\" must be true or false");
                }
                result.enabled = json.at("enabled").get<bool>();
            }
            if (json.contains("target")) {
                const auto & target = json.at("target");
                JsonFields(target, {}, { "backend", "game", "source_sha256", "baseline_sha256" }, "\"target\"");
                const auto text = [&](const char *field) {
                    return target.contains(field) ? JsonText(target.at(field), std::string("target.") + field)
                                                  : std::string();
                };
                const auto hash = [&](const char *field) {
                    return target.contains(field) ? Hash(target.at(field), std::string("target.") + field)
                                                  : std::string();
                };
                result.backend = text("backend");
                result.game = text("game");
                result.sourceSha256 = hash("source_sha256");
                result.baselineSha256 = hash("baseline_sha256");
            }
            result.manifestSha256 = Sha256Of(bytes);
            const auto list = [&](const char *field, size_t limit) -> const Json & {
                static const Json empty = Json::array();
                if (!json.contains(field)) {
                    return empty;
                }
                const auto & value = json.at(field);
                if (!value.is_array() || value.size() > limit) {
                    throw std::invalid_argument(
                        std::string("\"") + field + "\" must be a list of at most " + std::to_string(limit) + " entries");
                }
                return value;
            };
            if (json.contains("files")) {
                const auto & files = list("files", 1024);
                if (files.empty()) {
                    throw std::invalid_argument("\"files\" must not be empty");
                }
                std::set<std::string> paths;
                for (size_t i = 0; i < files.size(); ++i) {
                    const auto & file = files[i];
                    const auto where = Item("files", i);
                    JsonFields(file, { "path", "expect_sha256", "target_sha256", "patch" }, { "write_ranges" }, where);
                    FileEdit edit { JsonText(file.at("path"), where + ".path"),
                        Hash(file.at("expect_sha256"), where + ".expect_sha256"),
                        Hash(file.at("target_sha256"), where + ".target_sha256"),
                        ParseBinaryPatch(file.at("patch"), path, where + ".patch") };
                    if (!ValidResourcePath(edit.path) || !paths.insert(edit.path).second) {
                        throw std::invalid_argument(where + ".path is invalid or repeated");
                    }
                    if (edit.patch.format != PatchFormat::Bps && edit.patch.format != PatchFormat::Xdelta) {
                        throw std::invalid_argument(where + ".patch must be a bps or xdelta patch");
                    }
                    if (file.contains("write_ranges")) {
                        const auto & ranges = file.at("write_ranges");
                        if (!ranges.is_array() || ranges.empty() || ranges.size() > WriteRangeLimit) {
                            throw std::invalid_argument(
                                where + ".write_ranges requires 1.." + std::to_string(WriteRangeLimit) + " ordered ranges");
                        }
                        uint64_t end = 0;
                        for (size_t r = 0; r < ranges.size(); ++r) {
                            const auto & range = ranges[r];
                            const auto rangeWhere = Item(where + ".write_ranges", r);
                            JsonFields(range, { "offset", "size" }, {}, rangeWhere);
                            const auto &offset = range.at("offset"), &size = range.at("size");
                            if (!offset.is_number_integer() || offset < 0 || !size.is_number_integer() || size <= 0) {
                                throw std::invalid_argument(
                                    rangeWhere + " requires a nonnegative integer offset and a positive size");
                            }
                            const auto start = offset.get<uint64_t>(), count = size.get<uint64_t>();
                            if (start < end || start >= DeltaImageLimit || count > DeltaImageLimit - start) {
                                throw std::out_of_range(rangeWhere + " overlaps or exceeds the file-address budget");
                            }
                            edit.writeRanges.push_back({ start, count });
                            end = start + count;
                        }
                    }
                    result.files.push_back(std::move(edit));
                }
            }
            if (json.contains("ds_text")) {
                const auto & text = json.at("ds_text");
                JsonFields(text, { "contract", "source_sha256", "edits" }, {}, "\"ds_text\"");
                if (JsonText(text.at("contract"), "ds_text.contract") != "dra01-latin12-literals-v1") {
                    throw std::invalid_argument("ds_text.contract must be \"dra01-latin12-literals-v1\"");
                }
                const auto & edits = text.at("edits");
                if (!edits.is_array() || edits.empty() || edits.size() > 128) {
                    throw std::invalid_argument("ds_text.edits requires 1..128 edits");
                }
                result.dsText = DawnText { Hash(text.at("source_sha256"), "ds_text.source_sha256"), {} };
                std::set<std::pair<uint32_t, uint32_t>> seenText;
                for (size_t i = 0; i < edits.size(); ++i) {
                    const auto & edit = edits[i];
                    const auto where = Item("ds_text.edits", i);
                    JsonFields(edit, { "string", "character", "glyph" }, {}, where);
                    const auto &id = edit.at("string"), &character = edit.at("character"), &glyph = edit.at("glyph");
                    if (!id.is_number_integer() || id < 1138 || id > 1142 || !character.is_number_integer()
                        || character < 0 || character >= 4096 || !glyph.is_number_integer() || glyph < 232
                        || glyph > 255) {
                        throw std::invalid_argument(where
                            + " requires language-menu string 1138..1142, a plain-prefix character and glyph 232..255");
                    }
                    const LiteralGlyphEdit value { id.get<uint32_t>(), character.get<uint32_t>(),
                        glyph.get<uint16_t>() };
                    if (!seenText.emplace(value.string, value.character).second) {
                        throw std::invalid_argument(where + " repeats an earlier edit");
                    }
                    result.dsText->edits.push_back(value);
                }
            }
            if (json.contains("native_trap_banks")) {
                const auto & banks = list("native_trap_banks", 512);
                result.nativeTrapBanks.emplace();
                std::set<uint16_t> targets;
                for (size_t i = 0; i < banks.size(); ++i) {
                    const auto & bank = banks[i];
                    const auto where = Item("native_trap_banks", i);
                    JsonFields(bank, { "source", "target" }, {}, where);
                    const auto &source = bank.at("source"), &targetBank = bank.at("target");
                    if (!source.is_number_integer() || !targetBank.is_number_integer() || source < 0 || source > 511
                        || targetBank < 1 || targetBank > 511 || source == targetBank) {
                        throw std::invalid_argument(where + " has an invalid source or target bank");
                    }
                    const auto from = source.get<uint16_t>(), to = targetBank.get<uint16_t>();
                    if (!targets.insert(to).second) {
                        throw std::invalid_argument(where + " repeats an earlier target bank");
                    }
                    result.nativeTrapBanks->push_back({ from, to });
                }
            }
            const auto &dependencies = list("requires", 128), &patches = list("patches", 1024),
                       &resources = list("resources", 1024);
            std::set<std::string> seen;
            for (size_t i = 0; i < dependencies.size(); ++i) {
                const auto where = Item("requires", i);
                auto id = JsonText(dependencies[i], where);
                if (!ValidId(id) || id == result.id || !seen.insert(id).second) {
                    throw std::invalid_argument(where + " must be another package's id, listed once");
                }
                result.dependencies.push_back(std::move(id));
            }
            for (size_t i = 0; i < patches.size(); ++i) {
                result.patches.push_back(ParseBinaryPatch(patches[i], path, Item("patches", i)));
            }
            std::set<std::string> bundlePaths;
            Json recipeEdits = Json::array();
            for (size_t i = 0; i < resources.size(); ++i) {
                const auto & resource = resources[i];
                const auto where = Item("resources", i);
                const bool bundle = result.backend.empty() ? resource.is_object() && resource.contains("path")
                                                           : RegionBackend(result.backend);
                if (!bundle) {
                    recipeEdits.push_back(resource);
                    continue;
                }
                JsonFields(resource, { "path", "patches" }, { "growth" }, where);
                BundleEdit edit { JsonText(resource.at("path"), where + ".path"), {} };
                if (resource.contains("growth")) {
                    if (JsonText(resource.at("growth"), where + ".growth") != "dra01-latin12-256") {
                        throw std::invalid_argument(where + ".growth must be \"dra01-latin12-256\"");
                    }
                    edit.growth = BundleGrowth::DawnLatin12;
                }
                if (!ValidResourcePath(edit.path) || !bundlePaths.insert(edit.path).second) {
                    throw std::invalid_argument(where + ".path is invalid or repeated");
                }
                const auto & actions = resource.at("patches");
                if (!actions.is_array() || actions.empty() || actions.size() > 1024) {
                    throw std::invalid_argument(where + ".patches requires 1..1024 patches");
                }
                for (size_t a = 0; a < actions.size(); ++a) {
                    edit.patches.push_back(ParseBinaryPatch(actions[a], path, Item(where + ".patches", a)));
                }
                result.bundleResources.push_back(std::move(edit));
            }
            if (!recipeEdits.empty()) {
                // Recipe source pins are checked by Load against the package target, not here.
                const auto source = result.sourceSha256.empty() ? std::string(64, '0') : result.sourceSha256;
                const Json recipe { { "version", 1 }, { "source_sha256", source }, { "patches_sha256", Json::array() },
                    { "edits", recipeEdits } };
                const auto text = recipe.dump();
                result.resources = Authoring::ParseRecipe(
                    std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), path)
                                       .edits;
                for (const auto & edit : recipeEdits) {
                    if (edit.contains("file")) {
                        AssetPath(path, JsonText(edit.at("file")));
                    }
                }
            }
            const auto & scripts = list("scripts", 64);
            if (json.contains("script_api")) {
                const auto & api = json.at("script_api");
                if (!json.contains("scripts")) {
                    throw std::invalid_argument("\"script_api\" requires \"scripts\"");
                }
                if (!api.is_number_integer() || api < 1 || api > ScriptApi) {
                    throw std::invalid_argument(
                        "\"script_api\" must be 1..." + std::to_string(ScriptApi) + "; this mod needs a newer MGSM2Fix");
                }
            }
            if (json.contains("scripts") && scripts.empty()) {
                throw std::invalid_argument("\"scripts\" must not be empty");
            }
            std::set<std::filesystem::path> scriptPaths;
            for (size_t i = 0; i < scripts.size(); ++i) {
                const auto & script = scripts[i];
                const auto where = Item("scripts", i);
                std::string file, sha256;
                if (script.is_string()) {
                    file = JsonText(script, where);
                } else {
                    JsonFields(script, { "file" }, { "sha256" }, where);
                    file = JsonText(script.at("file"), where + ".file");
                    if (script.contains("sha256")) {
                        sha256 = Hash(script.at("sha256"), where + ".sha256");
                    }
                }
                auto scriptPath = AssetPath(path, file);
                if (AsciiLower(PathText(scriptPath.extension())) != ".nut") {
                    throw std::invalid_argument(where + " must name a .nut Squirrel script");
                }
                if (!scriptPaths.insert(scriptPath).second) {
                    throw std::invalid_argument(where + " repeats an earlier script");
                }
                result.scripts.push_back({ std::move(scriptPath), std::move(sha256) });
            }
            if (json.contains("assets")) {
                result.assets = AssetPath(path, JsonText(json.at("assets"), "\"assets\""));
            }
            if (json.contains("mgs1_text")) {
                if (!json.at("mgs1_text").is_object()) {
                    throw std::invalid_argument("\"mgs1_text\" must be an object");
                }
                result.mgs1Text = json.at("mgs1_text");
            }
            if (result.patches.empty() && result.resources.empty() && result.bundleResources.empty()
                && result.files.empty() && result.scripts.empty() && result.assets.empty() && !result.mgs1Text) {
                throw std::invalid_argument("Package has nothing to apply; add \"patches\", \"resources\", \"files\", "
                                            "\"scripts\", \"assets\" or \"mgs1_text\"");
            }
            if (!result.backend.empty()) {
                CheckBackend(result);
            }
            return result;
        }
    } // namespace

    BinaryPatch ParseBinaryPatch(const Json & patch, const std::filesystem::path & path, std::string_view where)
    {
        const std::string label(where);
        if (patch.is_string()) {
            const auto file = JsonText(patch, label);
            return { FormatFromExtension(file, label), AssetPath(path, file), {} };
        }
        JsonFields(patch, { "file" }, { "format", "sha256" }, label);
        const auto file = JsonText(patch.at("file"), label + ".file");
        return { patch.contains("format") ? Format(JsonText(patch.at("format"), label + ".format"), label + ".format")
                                          : FormatFromExtension(file, label),
            AssetPath(path, file), patch.contains("sha256") ? Hash(patch.at("sha256"), label + ".sha256") : std::string() };
    }

    Package Parse(std::span<const unsigned char> bytes, const std::filesystem::path & path)
    {
        try {
            return ParseManifest(bytes, path);
        }
        catch (const std::exception & error) {
            throw std::invalid_argument(PathText(path) + ": " + error.what());
        }
    }

    bool HasData(const Package & package)
    {
        return !package.patches.empty() || !package.resources.empty() || !package.bundleResources.empty()
            || !package.files.empty() || package.dsText || package.nativeTrapBanks;
    }

    std::string Describe(const Package & package)
    {
        auto text = package.name.empty() ? package.id : package.name;
        if (!package.modVersion.empty()) {
            text += " " + package.modVersion;
        }
        if (!package.author.empty()) {
            text += " by " + package.author;
        }
        return text;
    }
    std::vector<Package> Select(std::vector<Package> packages)
    {
        std::map<std::string, Package> enabled;
        for (auto & package : packages) {
            if (package.enabled && !enabled.emplace(package.id, std::move(package)).second) {
                throw std::invalid_argument("Duplicate enabled package id");
            }
        }
        if (enabled.size() > 128) {
            throw std::out_of_range("At most 128 packages may be enabled");
        }
        std::map<std::string, unsigned char> state;
        std::vector<Package> ordered;
        const std::function<void(const std::string &)> visit = [&](const std::string & id) {
            if (!enabled.contains(id)) {
                throw std::invalid_argument("Missing enabled package dependency: " + id);
            }
            if (state[id] == 1) {
                throw std::invalid_argument("Package dependency cycle at " + id);
            }
            if (state[id] == 2) {
                return;
            }
            state[id] = 1;
            for (const auto & dependency : enabled.at(id).dependencies) {
                visit(dependency);
            }
            state[id] = 2;
            ordered.push_back(enabled.at(id));
        };
        for (const auto & [id, package] : enabled) {
            visit(id);
        }
        return ordered;
    }

    static std::string FolderLabel(const std::filesystem::path & root)
    {
        std::filesystem::path relative;
        bool underMods = false;
        for (const auto & part : root) {
            if (_wcsicmp(part.c_str(), L"mods") == 0) {
                relative.clear();
                underMods = true;
            } else if (underMods) {
                relative /= part;
            }
        }
        return (underMods && !relative.empty() ? relative : root.filename()).string();
    }

    static std::string InFolder(const Package & package)
    {
        return package.folder.empty() ? "this folder" : "this folder (" + package.folder + ")";
    }

    // Patch files found without a ketchup.json form a package of their own, applied in file-name order.
    static std::optional<Package> LoosePackage(const std::filesystem::path & directory, std::string id, std::string name)
    {
        std::vector<std::filesystem::path> files;
        for (const auto & entry : std::filesystem::directory_iterator(directory)) {
            if (entry.is_regular_file() && ExtensionFormat(entry.path())) {
                files.push_back(std::filesystem::absolute(entry.path()).lexically_normal());
            }
        }
        if (files.empty()) {
            return {};
        }
        if (files.size() > 1024) {
            throw std::out_of_range("At most 1024 patch files are supported in one folder");
        }
        std::sort(files.begin(), files.end());
        Package package;
        package.id = std::move(id);
        package.name = std::move(name);
        package.enabled = true;
        package.loose = true;
        for (const auto & file : files) {
            package.patches.push_back({ *ExtensionFormat(file), file, {} });
        }
        return package;
    }

    // A package id for a folder name: lowercase, with anything else an id cannot hold replaced by '-'.
    static std::string FolderId(const std::filesystem::path & folder)
    {
        auto id = AsciiLower(PathText(folder.filename()));
        for (auto & c : id) {
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) {
                c = '-';
            }
        }
        id.resize(std::min<size_t>(id.size(), 80));
        return ValidId(id) ? id : "patches";
    }

    std::vector<Package> Discover(const std::filesystem::path & root, bool loosePatches)
    {
        std::vector<Package> packages;
        const auto folder = FolderLabel(root);
        size_t count = 0;
        const auto add = [&](Package package) {
            if (++count > 128) {
                throw std::out_of_range("At most 128 package directories are supported");
            }
            packages.push_back(std::move(package));
            packages.back().folder = folder;
        };
        for (const auto & entry : std::filesystem::directory_iterator(root)) {
            if (entry.is_directory()) {
                const auto manifest = entry.path() / L"ketchup.json";
                if (std::filesystem::exists(manifest)) {
                    add(Parse(ReadBytes(manifest, 1024 * 1024), manifest));
                } else if (loosePatches) {
                    const auto name = PathText(entry.path().filename());
                    if (auto package = LoosePackage(entry.path(), FolderId(entry.path()), name)) {
                        add(std::move(*package));
                    }
                }
            }
        }
        if (loosePatches) {
            if (auto package = LoosePackage(root, "loose-patches", "Loose patches")) {
                add(std::move(*package));
            }
        }
        // Dependencies were checked against every package; the ones left out only run scripts or replace assets.
        auto selected = Select(std::move(packages));
        std::set<std::string> scriptOnly;
        for (const auto & package : selected) {
            if (!HasData(package)) {
                scriptOnly.insert(package.id);
            }
        }
        std::erase_if(selected, [&](const Package & package) { return scriptOnly.contains(package.id); });
        for (auto & package : selected) {
            std::erase_if(package.dependencies, [&](const std::string & id) { return scriptOnly.contains(id); });
        }
        return selected;
    }

    std::vector<Package> DiscoverManifests(std::span<const std::filesystem::path> roots)
    {
        std::vector<Package> packages;
        for (const auto & root : roots) {
            if (!std::filesystem::is_directory(root)) {
                continue;
            }
            const auto folder = FolderLabel(root);
            for (const auto & entry : std::filesystem::directory_iterator(root)) {
                const auto manifest = entry.path() / L"ketchup.json";
                if (!entry.is_directory() || !std::filesystem::exists(manifest)) {
                    continue;
                }
                if (packages.size() >= 128) {
                    throw std::out_of_range("At most 128 package directories are supported");
                }
                packages.push_back(Parse(ReadBytes(manifest, 1024 * 1024), manifest));
                packages.back().folder = folder;
                packages.back().directory = entry.path();
            }
        }
        return Select(std::move(packages));
    }

    std::vector<Package> DiscoverScripts(std::span<const std::filesystem::path> roots)
    {
        auto selected = DiscoverManifests(roots);
        std::erase_if(selected, [](const Package & package) { return package.scripts.empty(); });
        return selected;
    }

    std::vector<Package> DiscoverAssets(std::span<const std::filesystem::path> roots)
    {
        auto selected = DiscoverManifests(roots);
        std::erase_if(selected, [](const Package & package) { return package.assets.empty(); });
        return selected;
    }

    std::vector<Package> ForGame(std::vector<Package> packages, const Target & game, std::span<const Target> sharers)
    {
        if (sharers.size() < 2) {
            return packages;
        }
        const auto fits = [](const Package & package, const Target & target) {
            return (package.backend.empty() || package.backend == target.backend)
                && (package.game.empty() || package.game == target.game);
        };

        std::vector<Package> kept;
        for (auto & package : packages) {
            std::string candidates;
            size_t matches = 0;
            for (const auto & sharer : sharers) {
                if (fits(package, sharer)) {
                    candidates += (matches++ ? ", " : "") + sharer.game;
                }
            }
            const bool mine = fits(package, game);
            if (mine && matches > 1) {
                if (package.loose) {
                    throw std::invalid_argument(package.name + ": " + InFolder(package)
                        + " holds more than one game, so these patches need a ketchup.json that sets target.game to one "
                          "of: " + candidates);
                }
                throw std::invalid_argument(
                    package.id + ": " + InFolder(package) + " holds more than one game; set target.game to one of: "
                    + candidates);
            }
            // A package that fits no game here stays, so Load reports the mismatch.
            if (mine || !matches) {
                kept.push_back(std::move(package));
            }
        }
        return kept;
    }

    Inputs Load(std::vector<Package> packages, const Target & target,
        const std::function<std::vector<unsigned char>(const std::filesystem::path &)> & read,
        std::span<const std::string> verifiedBaselines)
    {
        Inputs inputs { Select(std::move(packages)), {}, {} };
        if (inputs.packages.empty() || !read) {
            throw std::invalid_argument("Enabled packages and an asset reader are required");
        }
        Sha256Hasher hash;
        const auto text = [&](std::string_view value) {
            hash.Update(std::span(reinterpret_cast<const unsigned char *>(value.data()), value.size()));
            constexpr std::array<unsigned char, 1> separator { 0 };
            hash.Update(separator);
        };
        text(CompilerVersion);
        text(target.backend);
        text(target.game);
        text(NormalizeSha256(target.sourceSha256));
        text(NormalizeSha256(target.baselineSha256));
        size_t total = 0, edits = 0, patches = 0, ranges = 0;
        std::map<std::pair<std::string, Resources::DarSelector>, std::string> targets;
        std::set<std::string> bundleTargets;
        std::set<std::string> fileTargets;
        bool textTarget = false;
        const auto asset = [&](const std::filesystem::path & path) -> const auto & {
            if (!inputs.assets.contains(path)) {
                auto bytes = read(path);
                if (bytes.size() > AssetLimit - total) {
                    throw std::out_of_range("Combined package assets exceed 256 MiB");
                }
                total += bytes.size();
                inputs.assets.emplace(path, std::move(bytes));
            }
            return inputs.assets.at(path);
        };
        const auto sourceSha256 = NormalizeSha256(target.sourceSha256),
                   baselineSha256 = NormalizeSha256(target.baselineSha256);
        for (auto & package : inputs.packages) {
            // Omitted target fields come from the folder the package was found in. A psx-disc baseline
            // depends on the player's official-patch and built-in settings, so it must be explicit.
            if (package.backend.empty()) {
                package.backend = target.backend;
            }
            if (package.game.empty()) {
                package.game = target.game;
            }
            if (package.sourceSha256.empty()) {
                package.sourceSha256 = sourceSha256;
            }
            if (package.baselineSha256.empty()) {
                if (target.backend == "psx-disc") {
                    throw std::invalid_argument(package.id
                        + ": this game requires target.baseline_sha256; the current baseline is " + baselineSha256);
                }
                package.baselineSha256 = baselineSha256;
            }
            try {
                CheckBackend(package);
            }
            catch (const std::invalid_argument & error) {
                throw std::invalid_argument(package.id + ": " + error.what());
            }
            if (package.backend != target.backend) {
                throw std::invalid_argument(package.id + " is a " + package.backend
                    + " package, but " + InFolder(package) + " is for " + target.backend + " packages");
            }
            if (package.game != target.game) {
                throw std::invalid_argument(
                    package.id + " is for " + package.game + ", but " + InFolder(package) + " is for " + target.game);
            }
            if (package.sourceSha256 != sourceSha256) {
                throw std::invalid_argument(package.id + " was made for a different version of " + target.game
                    + " (source " + package.sourceSha256 + ", found " + sourceSha256 + ")");
            }
            if (package.baselineSha256 != baselineSha256
                && (target.backend != "psx-disc"
                    || std::find(verifiedBaselines.begin(), verifiedBaselines.end(), package.baselineSha256)
                        == verifiedBaselines.end())) {
                throw std::invalid_argument(package.id + " was made for different game settings or patches (baseline "
                    + package.baselineSha256 + ", found " + baselineSha256 + ")");
            }
            edits += package.resources.size() + package.bundleResources.size() + package.files.size();
            if (package.dsText) {
                if (package.backend != "ds-files" || package.game != "dawn-of-sorrow-ds"
                    || std::exchange(textTarget, true)) {
                    throw std::invalid_argument("DS literal text target conflict or unsupported backend");
                }
                edits += package.dsText->edits.size();
            }
            patches += package.patches.size() + package.files.size();
            for (const auto & edit : package.files) {
                ranges += edit.writeRanges.size();
            }
            for (const auto & edit : package.bundleResources) {
                patches += edit.patches.size();
            }
            if (edits > 1024 || patches > 1024 || ranges > WriteRangeLimit) {
                throw std::out_of_range("Combined package action limit exceeded");
            }
            text(package.id);
            text(package.manifestSha256);
            for (const auto & patch : package.patches) {
                const auto digest = Sha256Of(asset(patch.file));
                if (!patch.sha256.empty() && digest != patch.sha256) {
                    throw std::invalid_argument(package.id + ": " + PathText(patch.file.filename())
                        + " does not match its sha256 (found " + digest + ")");
                }
                text(digest);
            }
            for (const auto & edit : package.resources) {
                const auto resourceTarget = std::make_pair(edit.stage, edit.selector);
                const auto [where, inserted] = targets.emplace(resourceTarget, package.id);
                if (!inserted) {
                    throw std::invalid_argument("Resource target conflict: " + where->second + " / " + package.id
                        + " at " + edit.stage + ":" + Authoring::SelectorText(edit.selector));
                }
                text(edit.action == Resources::ResourceAction::Remove ? std::string("remove")
                                                                      : Sha256Of(asset(edit.file)));
            }
            for (const auto & edit : package.bundleResources) {
                if (!bundleTargets.insert(edit.path).second && package.backend != "arcade-roms") {
                    throw std::invalid_argument("DS resource target conflict: " + package.id + " at " + edit.path);
                }
                for (const auto & patch : edit.patches) {
                    const auto digest = Sha256Of(asset(patch.file));
                    if (!patch.sha256.empty() && digest != patch.sha256) {
                        throw std::invalid_argument(package.id + ": " + PathText(patch.file.filename())
                            + " does not match its sha256 (found " + digest + ")");
                    }
                    text(digest);
                }
            }
            for (const auto & edit : package.files) {
                if (!fileTargets.insert(edit.path).second) {
                    throw std::invalid_argument("ISO file target conflict: " + package.id + " at " + edit.path);
                }
                const auto digest = Sha256Of(asset(edit.patch.file));
                if (!edit.patch.sha256.empty() && digest != edit.patch.sha256) {
                    throw std::invalid_argument(package.id + ": " + PathText(edit.patch.file.filename())
                        + " does not match its sha256 (found " + digest + ")");
                }
                text(digest);
            }
        }
        if (fileTargets.contains("/MGS/STAGE.DIR;1") && !targets.empty()) {
            throw std::invalid_argument("STAGE.DIR file patches cannot be combined with stage-resource edits");
        }
        inputs.key = hash.Finish();
        return inputs;
    }

    void BinaryBudget::Check(const DecodedPatch & patch, uint64_t imageBytes)
    {
        if (patch.writes.size() > PatchWriteLimit - records) {
            throw std::out_of_range("Combined package patches exceed the decoded write-count budget");
        }
        records += patch.writes.size();
        if (patch.targetSize && *patch.targetSize != imageBytes) {
            throw std::invalid_argument("Package binary patches must preserve the image size");
        }
        for (const auto & write : patch.writes) {
            if (write.bytes.size() > AssetLimit - expanded) {
                throw std::out_of_range("Combined expanded package patches exceed 256 MiB");
            }
            expanded += write.bytes.size();
            if (write.offset >= imageBytes || write.bytes.size() > imageBytes - write.offset) {
                throw std::out_of_range("Package binary write exceeds the source");
            }
        }
    }
} // namespace Ketchup::Packages

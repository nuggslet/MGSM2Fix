#pragma once

#include "ketchup_package.h"
#include "ketchup_output.h"
#include "ketchup_native_file.h"
#include <cmath>
#include <limits>
#include <memory>

namespace Ketchup::Assets
{
    inline constexpr size_t JsonLimit = 32 * 1024 * 1024;
    inline constexpr size_t DepthLimit = 128;
    inline constexpr size_t NodeLimit = 1024 * 1024;

    inline std::string Text(const std::filesystem::path & path)
    {
        const auto text = path.generic_u8string();
        return { text.begin(), text.end() };
    }

    inline std::string Name(std::string text)
    {
        std::replace(text.begin(), text.end(), '\\', '/');
        if (!Packages::ValidResourcePath("/" + text)) {
            throw std::invalid_argument("Invalid archive asset path: " + text);
        }
        for (auto & c : text) {
            if (c >= 'A' && c <= 'Z') {
                c += 'a' - 'A';
            }
        }
        return text;
    }

    inline void Validate(const nlohmann::json & value, size_t depth = 0)
    {
        if (depth > DepthLimit) {
            throw std::invalid_argument("Asset JSON nesting exceeds 128");
        }
        if (value.is_number_unsigned()) {
            if (value.get<uint64_t>() > static_cast<uint64_t>(INT32_MAX)) {
                throw std::invalid_argument("Asset JSON integer exceeds Squirrel's signed 32-bit range");
            }
        } else if (value.is_number_integer()) {
            const auto number = value.get<int64_t>();
            if (number < INT32_MIN || number > INT32_MAX) {
                throw std::invalid_argument("Asset JSON integer exceeds Squirrel's signed 32-bit range");
            }
        } else if (value.is_number_float()) {
            const auto number = value.get<double>();
            if (!std::isfinite(number) || std::abs(number) > std::numeric_limits<float>::max()
                || (number != 0 && static_cast<float>(number) == 0)) {
                throw std::invalid_argument("Asset JSON number exceeds Squirrel's float range");
            }
        } else if (value.is_structured()) {
            for (const auto & child : value) {
                Validate(child, depth + 1);
            }
        } else if (!value.is_null() && !value.is_boolean() && !value.is_string()) {
            throw std::invalid_argument("Unsupported asset JSON value");
        }
    }

    inline nlohmann::json Parse(std::span<const unsigned char> bytes)
    {
        if (bytes.size() > JsonLimit) {
            throw std::invalid_argument("Asset JSON exceeds 32 MiB");
        }
        std::vector<std::set<std::string>> keys;
        size_t nodes = 0;
        const auto callback = [&](int depth, nlohmann::json::parse_event_t event, nlohmann::json & value) {
            if (depth > static_cast<int>(DepthLimit)) {
                throw std::invalid_argument("Asset JSON nesting exceeds 128");
            }
            if ((event == nlohmann::json::parse_event_t::value || event == nlohmann::json::parse_event_t::object_start
                    || event == nlohmann::json::parse_event_t::array_start)
                && ++nodes > NodeLimit) {
                throw std::invalid_argument("Asset JSON exceeds 1048576 values");
            }
            if (event == nlohmann::json::parse_event_t::object_start) {
                keys.emplace_back();
            } else if (event == nlohmann::json::parse_event_t::object_end) {
                keys.pop_back();
            } else if (event == nlohmann::json::parse_event_t::key
                && !keys.back().insert(value.get<std::string>()).second) {
                throw std::invalid_argument("Duplicate asset JSON key: " + value.get<std::string>());
            }
            return true;
        };
        auto value = nlohmann::json::parse(bytes.begin(), bytes.end(), callback);
        Validate(value);
        return value;
    }

    struct Replacement
    {
        std::filesystem::path file;
        bool raw;
        nlohmann::json root;
        std::string nativeFile;
        std::unique_ptr<NativeFile::ReadLock> input;
        uint64_t size = 0;
    };

    inline void RequireUnlinked(const std::filesystem::path & path)
    {
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            throw std::system_error(
                static_cast<int>(GetLastError()), std::system_category(), "Inspect asset path: " + Text(path));
        }
        if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
            throw std::invalid_argument("Asset mods cannot contain links: " + Text(path));
        }
    }

    class Catalog
    {
    public:
        // mods\ALL: each subfolder without a ketchup.json has json\ and raw\
        // folders. Subfolders with one are packages, whose "assets" folder is read with FromPackage.
        static Catalog Discover(const std::filesystem::path & directory)
        {
            Catalog result;
            if (!std::filesystem::exists(directory)) {
                return result;
            }
            if (!std::filesystem::is_directory(directory)) {
                throw std::invalid_argument("Asset mod root is not a directory: " + Text(directory));
            }
            RequireUnlinkedAncestors(directory);
            for (const auto & package : std::filesystem::directory_iterator(directory)) {
                RequireUnlinked(package.path());
                if (package.is_directory() && std::filesystem::exists(package.path() / L"ketchup.json")) {
                    continue;
                }
                if (!package.is_directory() || !Packages::ValidId(Text(package.path().filename()))) {
                    throw std::invalid_argument(
                        "Asset mods require named package directories: " + Text(package.path()));
                }
                result.Scan(package.path());
            }
            return result;
        }

        // The "assets" folder of a package in a mod folder, with the same json\ and raw\ layout.
        static Catalog FromPackage(const std::filesystem::path & directory)
        {
            if (!std::filesystem::is_directory(directory)) {
                throw std::invalid_argument("Asset folder not found: " + Text(directory));
            }
            RequireUnlinkedAncestors(directory);
            Catalog result;
            result.Scan(directory);
            return result;
        }

        // Takes over `other`'s replacements; replacing the same asset twice is an error.
        void Add(Catalog && other)
        {
            RequireDisjoint(other);
            m_files.merge(other.m_files);
        }

        void RequireDisjoint(const Catalog & other) const
        {
            for (const auto & [name, replacement] : other.m_files) {
                if (m_files.contains(name)) {
                    throw std::invalid_argument("Conflicting asset replacements: " + name);
                }
            }
        }
        const Replacement *Find(std::string name, bool decompress = false) const
        {
            std::replace(name.begin(), name.end(), '\\', '/');
            for (auto & c : name) {
                if (c >= 'A' && c <= 'Z') {
                    c += 'a' - 'A';
                }
            }
            if (decompress && name.ends_with(".m")) {
                name.resize(name.size() - 2);
            }
            const auto found = m_files.find(name);
            return found == m_files.end() ? nullptr : &found->second;
        }

        bool HasRaw() const
        {
            return std::any_of(m_files.begin(), m_files.end(), [](const auto & file) { return file.second.raw; });
        }

        const auto & Files() const { return m_files; }

        template<class Enabled>
        void CheckSourceConflicts(const std::filesystem::path & mods, Enabled enabled) const
        {
            const auto source = std::find_if(m_files.begin(), m_files.end(), [](const auto & file) {
                return file.first.starts_with("system/roms/") || file.first.starts_with("alldata/")
                    || file.first.starts_with("dlc/");
            });
            if (source == m_files.end() || !std::filesystem::exists(mods)) {
                return;
            }
            for (auto it = std::filesystem::recursive_directory_iterator(mods);
                it != std::filesystem::recursive_directory_iterator(); ++it) {
                if (it->is_directory()
                    && CompareStringOrdinal(it->path().filename().c_str(), -1, L"ALL", -1, TRUE) == CSTR_EQUAL) {
                    it.disable_recursion_pending();
                }
                if (!it->is_regular_file()
                    || CompareStringOrdinal(it->path().filename().c_str(), -1, L"ketchup.json", -1, TRUE)
                        != CSTR_EQUAL) {
                    continue;
                }
                const auto package = Packages::Parse(Packages::ReadBytes(it->path(), 1024 * 1024), it->path());
                if (package.enabled && Packages::HasData(package) && enabled(package.backend)) {
                    throw std::invalid_argument("Asset replacement " + source->first
                        + " conflicts with enabled console package " + package.id
                        + "; ROM/bundle source namespaces require one owner");
                }
            }
        }

        const Replacement *FindRange(const std::string & name, uint64_t offset, uint64_t length) const
        {
            const auto *replacement = Find(name);
            if (!replacement) {
                const auto *wrapped = Find(name, true);
                if (wrapped && wrapped->raw) {
                    throw std::invalid_argument("Cannot apply decoded raw replacement to an MDF byte range: " + name);
                }
                return nullptr;
            }
            if (!replacement->raw) {
                return nullptr;
            }
            const auto count = length ? length : replacement->size;
            if (offset > replacement->size || count > replacement->size - offset) {
                throw std::out_of_range("Raw asset read range exceeds replacement: " + name);
            }
            return replacement;
        }

        template<class CleanupError>
        void PrepareRaw(const std::filesystem::path & directory, CleanupError cleanupError)
        {
            for (auto & [name, replacement] : m_files) {
                if (!replacement.raw) {
                    continue;
                }
                const auto bytes = Packages::ReadBytes(replacement.file);
                const auto digest = Sha256Of(bytes);
                const auto path = std::filesystem::absolute(directory / (digest + ".bin"));
                if (!std::filesystem::exists(path)) {
                    std::filesystem::create_directories(directory);
                    WriteNewFile(path, bytes, cleanupError);
                }
                RequireUnlinked(path);
                auto input = std::make_unique<NativeFile::ReadLock>(path);
                if (Sha256Of(input->Read(Packages::AssetLimit)) != digest) {
                    throw std::invalid_argument("Raw asset cache checksum failed: " + Text(path));
                }
                replacement.nativeFile = NativeFile::NativePath(path);
                replacement.size = bytes.size();
                replacement.input = std::move(input);
            }
        }

    private:
        static void RequireUnlinkedAncestors(const std::filesystem::path & directory)
        {
            for (auto ancestor = std::filesystem::absolute(directory); !ancestor.empty();) {
                RequireUnlinked(ancestor);
                const auto parent = ancestor.parent_path();
                if (parent == ancestor) {
                    break;
                }
                ancestor = parent;
            }
        }

        void Scan(const std::filesystem::path & package)
        {
            for (const bool raw : { false, true }) {
                const auto root = package / (raw ? L"raw" : L"json");
                if (!std::filesystem::exists(root)) {
                    continue;
                }
                RequireUnlinked(root);
                for (const auto & entry : std::filesystem::recursive_directory_iterator(root)) {
                    RequireUnlinked(entry.path());
                    if (entry.is_directory()) {
                        continue;
                    }
                    if (!entry.is_regular_file()) {
                        throw std::invalid_argument("Asset replacement is not a regular file: " + Text(entry.path()));
                    }
                    auto name = Text(entry.path().lexically_relative(root));
                    if (!raw) {
                        if (!name.ends_with(".json")) {
                            throw std::invalid_argument("JSON replacements require a .json suffix: " + name);
                        }
                        name.resize(name.size() - 5);
                    }
                    name = Name(std::move(name));
                    Replacement replacement { entry.path(), raw, {}, {}, {}, 0 };
                    if (!raw) {
                        try {
                            replacement.root = Parse(Packages::ReadBytes(entry.path(), JsonLimit));
                        }
                        catch (const nlohmann::json::exception & error) {
                            throw std::invalid_argument("Invalid asset JSON " + Text(entry.path()) + ": " + error.what());
                        }
                        catch (const std::invalid_argument & error) {
                            throw std::invalid_argument("Invalid asset JSON " + Text(entry.path()) + ": " + error.what());
                        }
                    }
                    if (!m_files.emplace(name, std::move(replacement)).second) {
                        throw std::invalid_argument("Conflicting asset replacements: " + name);
                    }
                }
            }
        }
        std::map<std::string, Replacement> m_files;
    };

    void Load();
    // The replacement for an archive member, from mods\ALL or the running game's mod
    // folders. Holding the result keeps it valid after the game ends.
    std::shared_ptr<const Replacement> Find(const std::string & name);
    // Switches on the assets of the packages in a game's mod folders, and off again.
    void BeginGame(std::span<const std::filesystem::path> folders);
    void EndGame();
} // namespace Ketchup::Assets

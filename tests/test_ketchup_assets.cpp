#include "ketchup_assets.h"
#include "ketchup_disk_file.h"
#include <iostream>

using namespace Ketchup;

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class F>
static void Reject(F operation)
{
    try { operation(); }
    catch (const std::exception &) { return; }
    throw std::runtime_error("Invalid asset replacement accepted");
}

static auto Parse(std::string_view text)
{
    return Assets::Parse({reinterpret_cast<const unsigned char *>(text.data()), text.size()});
}

int main()
{
    try
    {
        const auto json = Parse(R"({"string":"caf\u00e9\u0000end","array":[null,true,false,-2147483648,2147483647,1.25,{"x":2}]})");
        Require(json["array"].size() == 7 && json["array"][0].is_null()
            && json["array"][6]["x"] == 2 && json["string"].get<std::string>().size() == 9,
            "JSON types, nested values or embedded NUL changed");
        for (const std::string text : {
            "2147483648", "-2147483649", "4294967295", "3.5e38", "1e-100", "1e999",
            R"({"x":1,"x":2})", R"({"x":{"y":1,"y":2}})", "{", "[1,]", "null trailing"})
            Reject([&] { Parse(text); });
        std::string deep(Assets::DepthLimit, '[');
        deep += "0";
        deep += std::string(Assets::DepthLimit, ']');
        Require(Parse(deep).is_array(), "Exact permitted nesting depth was rejected");
        Reject([&] { Parse("[" + deep + "]"); });
        Require(Parse("3.4028234663852886e38").is_number_float()
            && Parse("1.401298464324817e-45").is_number_float(), "Exact float endpoints rejected");
        Reject([&] { Parse("7.006492321624085e-46"); });
        std::string maximum = "null";
        maximum.resize(Assets::JsonLimit, ' ');
        Require(Parse(maximum).is_null(), "Exact permitted JSON byte count rejected");
        maximum += ' ';
        Reject([&] { Parse(maximum); });
        std::string many = "[0";
        for (size_t i = 1; i < Assets::NodeLimit; ++i) many += ",0";
        many += "]";
        Reject([&] { Parse(many); });
        many.erase(many.size() - 3, 2);
        Require(Parse(many).size() == Assets::NodeLimit - 1, "Exact permitted JSON node count rejected");
        Require(Assets::Name("System\\Config\\EXAMPLE.psb") == "system/config/example.psb",
            "Asset path normalization changed");
        for (const auto path : {"../x", "/x", "x/../y", "x//y", "F:\\x", "x/", ""})
            Reject([&] { Assets::Name(path); });

        const auto temporary = std::filesystem::temp_directory_path()
            / ("mgsm2fix-assets-" + std::to_string(GetCurrentProcessId()));
        Require(!std::filesystem::exists(temporary), "Asset fixture directory already exists");
        struct Cleanup
        {
            std::vector<std::filesystem::path> paths;
            ~Cleanup()
            {
                for (auto it = paths.rbegin(); it != paths.rend(); ++it)
                    if (!std::filesystem::remove(*it) && std::filesystem::exists(*it)) std::terminate();
            }
        } cleanup;
        const auto directory = [&](const std::filesystem::path &path) {
            std::filesystem::create_directory(path);
            cleanup.paths.push_back(path);
            return path;
        };
        const auto write = [&](const std::filesystem::path &path, std::string_view contents) {
            std::ofstream file(path, std::ios::binary);
            Require(bool(file.write(contents.data(), static_cast<std::streamsize>(contents.size()))),
                "Cannot write asset fixture");
            cleanup.paths.push_back(path);
            return path;
        };
        directory(temporary);
        const auto mods = directory(temporary / L"ALL");
        const auto package = directory(mods / L"example");
        const auto jsonRoot = directory(package / L"json");
        const auto rawRoot = directory(package / L"raw");
        write(jsonRoot / L"example.psb.json", R"({"items":[1,2],"enabled":true})");
        const std::string binary("\0\xFF\x01\x02", 4);
        const auto raw = write(rawRoot / L"opaque.bin", binary);
        write(rawRoot / L"empty.bin", "");
        // A ketchup.json package is read through its "assets" field, not as a plain asset folder.
        const auto scripted = directory(mods / L"Scripted Mod");
        write(scripted / L"ketchup.json", "{}");
        write(directory(scripted / L"json") / L"skipped.psb.json", "{}");
        auto catalog = Assets::Catalog::Discover(mods);
        Require(catalog.Files().size() == 3 && catalog.HasRaw()
            && catalog.Find("EXAMPLE.psb")->root["items"].size() == 2
            && catalog.Find("opaque.bin.m", true) == catalog.Find("opaque.bin")
            && !catalog.Find("opaque.bin.m", false) && !catalog.Find("missing"),
            "Raw/JSON catalog selection changed");
        const auto cache = directory(temporary / L"cache");
        const auto cacheFile = cache / (Sha256Of(std::span(
            reinterpret_cast<const unsigned char *>(binary.data()), binary.size())) + ".bin");
        catalog.PrepareRaw(cache, [](DWORD) { std::terminate(); });
        cleanup.paths.push_back(cacheFile);
        cleanup.paths.push_back(cache / (Sha256Of(std::span<const unsigned char>{}) + ".bin"));
        catalog.PrepareRaw(cache, [](DWORD) { std::terminate(); });
        Require(catalog.Find("empty.bin")->size == 0 && catalog.FindRange("empty.bin", 0, 0),
            "Empty decoded binary replacement rejected");
        Require(Packages::ReadBytes(cacheFile) == Packages::ReadBytes(raw), "Raw snapshot bytes changed");
        Require(catalog.FindRange("opaque.bin", 1, 3) == catalog.Find("opaque.bin")
            && catalog.FindRange("opaque.bin", 0, 0) && catalog.FindRange("opaque.bin", 0, 4)
            && !catalog.FindRange("example.psb", 500, 1) && !catalog.FindRange("missing", 500, 1),
            "Ranged replacement selection changed");
        Reject([&] { catalog.FindRange("opaque.bin", 1, 4); });
        Reject([&] { catalog.FindRange("opaque.bin", 1, 0); });
        Reject([&] { catalog.FindRange("opaque.bin", UINT64_MAX, 1); });
        Reject([&] { catalog.FindRange("opaque.bin.m", 0, 1); });
        {
            std::ofstream changed(raw, std::ios::binary);
            Require(bool(changed.write("longer modified input", 21)), "Cannot mutate fixture source");
        }
        Require(Packages::ReadBytes(cacheFile).size() == binary.size(), "Live input mutation changed prepared raw bytes");
        const auto &filename = catalog.Find("opaque.bin")->nativeFile;
        DiskFile::NativeString borrowed {};
        borrowed.storage.large = filename.c_str();
        borrowed.size = filename.size();
        borrowed.capacity = (std::max)(size_t{16}, borrowed.size);
        Require(borrowed.View() == filename, "Native queued filename descriptor changed");
        DiskFile::String original {};
        std::memcpy(original.storage.inlineBytes, "inline.bin", 10);
        original.size = 10;
        original.capacity = 15;
        {
            DiskFile::Redirect redirect(original, filename);
            Require(original.View() == filename, "Existing Win32 disk redirect changed");
        }
        Require(original.View() == "inline.bin", "Existing disk filename restoration changed");
        Reject([&] { DiskFile::Redirect redirect(original, std::string(32769, 'x')); });
        const auto link = mods / L"linked";
        if (CreateSymbolicLinkW(link.c_str(), package.c_str(),
            SYMBOLIC_LINK_FLAG_DIRECTORY | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE))
        {
            cleanup.paths.push_back(link);
            Reject([&] { Assets::Catalog::Discover(mods); });
            std::filesystem::remove(link);
            Require(CreateSymbolicLinkW(link.c_str(), mods.c_str(),
                SYMBOLIC_LINK_FLAG_DIRECTORY | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE) != 0,
                "Cannot create root-link fixture");
            Reject([&] { Assets::Catalog::Discover(link); });
            std::filesystem::remove(link);
        }
        else
        {
            Require(GetLastError() == ERROR_PRIVILEGE_NOT_HELD, "Cannot create link fixture");
            std::cout << "Symbolic-link checks skipped: Windows did not grant link creation\n";
        }
        write(rawRoot / L"example.psb", "raw");
        Reject([&] { Assets::Catalog::Discover(mods); });
        std::filesystem::remove(rawRoot / L"example.psb");
        const auto other = directory(mods / L"other");
        const auto otherJson = directory(other / L"json");
        write(otherJson / L"EXAMPLE.psb.json", "{}");
        Reject([&] { Assets::Catalog::Discover(mods); });
        {
            const auto writer = CreateFileW(cacheFile.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                nullptr, OPEN_EXISTING, 0, nullptr);
            Require(writer == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION,
                "Prepared raw cache did not prevent mutation");
            std::ofstream restored(raw, std::ios::binary);
            Require(bool(restored.write(binary.data(), static_cast<std::streamsize>(binary.size()))), "Cannot restore fixture source");
        }
        catalog = Assets::Catalog::Discover(mods / L"missing");
        {
            std::ofstream corrupt(cacheFile, std::ios::binary);
            Require(bool(corrupt), "Cannot corrupt unleased cache fixture");
            corrupt << "corrupt";
        }
        std::filesystem::remove(otherJson / L"EXAMPLE.psb.json");
        catalog = Assets::Catalog::Discover(mods);
        Reject([&] { catalog.PrepareRaw(cache, [](DWORD) { std::terminate(); }); });
        const auto console = directory(temporary / L"console");
        nlohmann::json manifest {
            {"version", 1}, {"id", "native-console"}, {"mod_version", "1.0"}, {"enabled", true},
            {"target", {{"backend", "psx-disc"}, {"game", "mgs1-psx-integral-disc1"},
                {"source_sha256", std::string(64, 'a')}, {"baseline_sha256", std::string(64, 'a')}}},
            {"requires", nlohmann::json::array()},
            {"patches", nlohmann::json::array({{{"format", "ips"}, {"file", "source.ips"}, {"sha256", std::string(64, 'a')}}})},
            {"resources", nlohmann::json::array()}};
        const auto nativeManifest = write(console / L"KETCHUP.JSON", manifest.dump());
        catalog.CheckSourceConflicts(temporary, [](const std::string &) { return true; });
        const auto system = directory(rawRoot / L"system");
        const auto roms = directory(system / L"roms");
        write(roms / L"source.bin", "rom");
        auto sources = Assets::Catalog::Discover(mods);
        Reject([&] { sources.CheckSourceConflicts(temporary, [](const std::string &) { return true; }); });
        sources.CheckSourceConflicts(temporary, [](const std::string &) { return false; });
        manifest["enabled"] = false;
        {
            std::ofstream disabled(nativeManifest, std::ios::binary);
            Require(bool(disabled << manifest.dump()), "Cannot disable console-package fixture");
        }
        sources.CheckSourceConflicts(temporary, [](const std::string &) { return true; });
        manifest["enabled"] = true;
        manifest["target"]["backend"] = "arcade-roms";
        manifest["target"]["game"] = "rayforce-arcade";
        manifest["patches"] = nlohmann::json::array();
        manifest["resources"] = nlohmann::json::array({
            {{"path", "/cpu.bin"}, {"patches", {
                {{"format", "bps"}, {"file", "code.bps"}, {"sha256", std::string(64, 'a')}}}}}});
        {
            std::ofstream arcade(nativeManifest, std::ios::binary);
            Require(bool(arcade << manifest.dump()), "Cannot write arcade-package fixture");
        }
        Reject([&] {
            sources.CheckSourceConflicts(temporary, [](const std::string &backend) { return backend == "arcade-roms"; });
        });
        sources.CheckSourceConflicts(temporary, [](const std::string &) { return false; });
        manifest["enabled"] = false;
        {
            std::ofstream disabled(nativeManifest, std::ios::binary);
            Require(bool(disabled << manifest.dump()), "Cannot disable arcade-package fixture");
        }
        sources.CheckSourceConflicts(temporary, [](const std::string &backend) { return backend == "arcade-roms"; });
        Require(Assets::Catalog::Discover(temporary / L"missing").Files().empty(), "Missing mod root changed native behavior");
        {
            const auto game = directory(temporary / L"game");
            const auto gameJson = directory(game / L"json");
            write(gameJson / L"title.psb.json", "{}");
            auto combined = Assets::Catalog::FromPackage(game);
            Require(combined.Files().size() == 1 && combined.Find("TITLE.psb") && !combined.HasRaw(),
                "A package assets folder was not read");
            const auto session = Assets::Catalog::Discover(mods);
            session.RequireDisjoint(combined);
            combined.Add(Assets::Catalog::Discover(mods));
            Require(combined.Files().size() == 1 + session.Files().size() && combined.Find("opaque.bin"),
                "Asset catalogs were not combined");
            Reject([&] { session.RequireDisjoint(combined); });
            Reject([&] { combined.Add(Assets::Catalog::FromPackage(game)); });
            Require(combined.Files().size() == 1 + session.Files().size(), "A rejected merge changed the catalog");
            Reject([&] { Assets::Catalog::FromPackage(temporary / L"missing"); });
        }
        std::cout << "Ketchup asset overlay tests passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

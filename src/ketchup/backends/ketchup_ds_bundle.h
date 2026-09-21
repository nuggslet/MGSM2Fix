#pragma once

#include "ketchup_ds_index.h"
#include "ketchup_ds_text.h"
#include "ketchup_output.h"

namespace Ketchup::DS
{
    inline constexpr std::string_view CompilerVersion = "Ketchup ds-files v1 relocated fixed-size resources";
    inline constexpr std::string_view GrowthCompilerVersion = "Ketchup ds-files v1 bounded Dawn Latin12 growth";
    inline constexpr std::string_view TextCompilerVersion =
        "Ketchup ds-files v1 bounded Dawn Latin12 literal messages";
    inline constexpr std::string_view Latin12Path = "/font/LD_font_u12_WIN.DAT";
    inline constexpr size_t Latin12RecordBytes = 26, Latin12OriginalBytes = 232 * Latin12RecordBytes;
    inline constexpr size_t Latin12ExpandedBytes = 256 * Latin12RecordBytes;

    struct Title
    {
        std::string_view id, directory, game, moduleSha256, sourceSha256, dataRequest, indexRequest;
    };

    inline constexpr std::array<Title, 3> Titles {
        { { "DRA01", "dra01", "dawn-of-sorrow-ds", "52e20914e3668ed3e88bc858540292d52fcf6ed3dff6f461ac49b53fa2f9cd6e",
              "9e8feaba64decc5decb998e2f151e083c8183e8ccb05745e3392739688eb9a4a", "dra01/data/files.bin",
              "dra01/data/files_info.psb" },
            { "DRA02", "dra02", "portrait-of-ruin-ds", "ffefa1109a43fa7a019a80ee16c6f287884302c8cbb921d361f595e730c38744",
                "326cac0e10f405c9e0c693c1839ff20eb53c9cb1c495a40538da7166c584a330", "dra02/data/files.bin",
                "dra02/data/files_info.psb" },
            { "DRA03", "dra03", "order-of-ecclesia-ds", "2e47dbc5f5f1eb886ca00502f1d007f9d68c591bb08a32c54b10926cf6a25c96",
                "16277f58f9b019f5d29b55fe9f8dd89ff95e700de4695e4edfcca5c60c87bb25", "dra03/data/files.bin",
                "dra03/data/files_info.psb" } }
    };

    struct Bundle
    {
        Bytes data, index, messages;
    };

    inline std::string Identity(const Bundle & source)
    {
        const auto text = "Ketchup ds-files source v1:" + Sha256Of(source.data) + ":" + Sha256Of(source.index);
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    }

    inline std::string CacheKey(const Packages::Inputs & inputs)
    {
        bool growth = false;
        for (const auto & package : inputs.packages) {
            for (const auto & edit : package.bundleResources) {
                growth = growth || edit.growth != Packages::BundleGrowth::Fixed;
            }
        }
        const auto text = std::string(LiteralText(inputs) ? TextCompilerVersion
                                  : growth                ? GrowthCompilerVersion
                                                          : CompilerVersion)
            + ":" + NormalizeSha256(inputs.key);
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    }

    inline std::map<std::string, Packages::BundleGrowth> Targets(const Packages::Inputs & inputs)
    {
        std::map<std::string, Packages::BundleGrowth> paths;
        for (const auto & package : inputs.packages) {
            const auto title = std::find_if(
                Titles.begin(), Titles.end(), [&](const auto & item) { return item.game == package.game; });
            if (package.backend != "ds-files" || title == Titles.end() || package.game != inputs.packages.front().game
                || !package.patches.empty() || !package.resources.empty() || package.nativeTrapBanks
                || package.bundleResources.empty()) {
                throw std::invalid_argument(
                    "DS bundle requires resource-local actions for one supported Dominus title");
            }
            for (const auto & edit : package.bundleResources) {
                if (!Packages::ValidResourcePath(edit.path) || edit.patches.empty()
                    || !paths.emplace(edit.path, edit.growth).second) {
                    throw std::invalid_argument("Invalid or conflicting DS resource target");
                }
                if (edit.growth != Packages::BundleGrowth::Fixed
                    && (edit.growth != Packages::BundleGrowth::DawnLatin12 || package.game != Titles[0].game
                        || edit.path != Latin12Path)) {
                    throw std::invalid_argument(
                        "Dawn Latin12 growth requires its verified title and exact resource path");
                }
            }
        }
        if (paths.empty() || paths.size() > 1024) {
            throw std::invalid_argument("Invalid DS resource target count");
        }
        if (LiteralText(inputs)
            && (!paths.contains(std::string(Latin12Path))
                || paths.at(std::string(Latin12Path)) != Packages::BundleGrowth::DawnLatin12)) {
            throw std::invalid_argument(
                "DS literal text requires the expanded Dawn Latin12 font in the same transaction");
        }
        return paths;
    }

    inline size_t ResourceLimit(Packages::BundleGrowth growth, size_t original)
    {
        if (growth == Packages::BundleGrowth::Fixed) {
            return original;
        }
        if (growth != Packages::BundleGrowth::DawnLatin12 || original != Latin12OriginalBytes) {
            throw std::invalid_argument("Dawn Latin12 growth requires the original 232-record font");
        }
        return Latin12ExpandedBytes;
    }

    inline void CheckResource(Packages::BundleGrowth growth, std::span<const unsigned char> original,
        std::span<const unsigned char> output, bool final)
    {
        const auto limit = ResourceLimit(growth, original.size());
        if (growth == Packages::BundleGrowth::Fixed) {
            if (output.size() != original.size()) {
                throw std::invalid_argument("DS resource must preserve its length");
            }
            return;
        }
        if ((output.size() != original.size() && output.size() != limit) || (final && output.size() != limit)) {
            throw std::invalid_argument("Dawn Latin12 growth must produce exactly 256 complete bitmap records");
        }
        for (size_t at = 0; at < output.size(); at += Latin12RecordBytes) {
            if (at < original.size() ? output[at] != original[at] || output[at + 1] != original[at + 1]
                                     : output[at] != 0 || output[at + 1] != at / Latin12RecordBytes) {
                throw std::invalid_argument(
                    "Dawn Latin12 growth must preserve original glyph IDs and label added slots");
            }
        }
    }

    inline void Verify(const Bundle & source, const Bundle & output, const Packages::Inputs & inputs)
    {
        if (output.messages != CompileMessages(inputs, source.messages)) {
            throw std::invalid_argument("DS message output differs from its exact literal edits");
        }
        if (source.data.size() > Packages::AssetLimit || output.data.size() > Packages::AssetLimit
            || output.data.size() < source.data.size()
            || !std::equal(source.data.begin(), source.data.end(), output.data.begin())) {
            throw std::invalid_argument("Compiled DS bundle must preserve all original bytes");
        }
        const Index original(source.index, source.data.size()), updated(output.index, output.data.size());
        const auto paths = Targets(inputs);
        if (original.Entries().size() != updated.Entries().size()) {
            throw std::invalid_argument("Compiled DS index changed the resource count");
        }
        for (const auto & [path, growth] : paths) {
            original.Find(path);
        }
        uint64_t next = source.data.size();
        for (const auto & [path, growth] : paths) {
            const auto &entry = updated.Find(path), &before = original.Find(path);
            next = (next + 15) & ~uint64_t { 15 };
            if (entry.offset != next) {
                throw std::invalid_argument("DS resource relocation contract differs");
            }
            CheckResource(growth, std::span(source.data).subspan(before.offset, before.bytes),
                std::span(output.data).subspan(entry.offset, entry.bytes), true);
            next += entry.bytes;
        }
        if (next != output.data.size()) {
            throw std::invalid_argument("Unexpected compiled DS bundle tail");
        }
        for (size_t i = 0; i < original.Entries().size(); ++i) {
            const auto &before = original.Entries()[i], &after = updated.Entries()[i];
            if (before.path != after.path || before.stringId != after.stringId
                || (!paths.contains(before.path) && before != after)) {
                throw std::invalid_argument("Compiled DS index changed an unrelated entry");
            }
        }
    }

    inline Bundle Compile(const Packages::Inputs & inputs, const Bundle & source)
    {
        if (source.data.empty() || source.data.size() > Packages::AssetLimit) {
            throw std::out_of_range("Invalid DS source bundle size");
        }
        const auto paths = Targets(inputs);
        const Index index(source.index, source.data.size());
        std::map<std::string, Bytes> replacements;
        Packages::BinaryBudget budget;
        for (const auto & package : inputs.packages) {
            for (const auto & edit : package.bundleResources) {
                const auto & entry = index.Find(edit.path);
                if (!entry.bytes) {
                    throw std::invalid_argument("Cannot patch an empty DS resource");
                }
                Bytes bytes(source.data.begin() + entry.offset, source.data.begin() + entry.offset + entry.bytes);
                const auto original = std::span(source.data).subspan(entry.offset, entry.bytes);
                const auto limit = ResourceLimit(edit.growth, original.size());
                for (const auto & patch : edit.patches) {
                    const PatchSource view { bytes.size(), [&](uint64_t at, std::span<unsigned char> out) {
                                                std::copy_n(
                                                    bytes.begin() + static_cast<size_t>(at), out.size(), out.begin());
                                            } };
                    const auto decoded = DecodePatch(patch.format, inputs.assets.at(patch.file), &view, {}, limit);
                    const auto size = decoded.targetSize.value_or(bytes.size());
                    if (size < bytes.size() || size > limit) {
                        throw std::invalid_argument(
                            "DS resource patch exceeds its growth contract or shrinks its input");
                    }
                    budget.Check(decoded, size);
                    if (!decoded.rawImage) {
                        throw std::invalid_argument("DS resources do not accept PPF GI images");
                    }
                    if (!decoded.blockCheck.empty()
                        && (bytes.size() < 0x9720
                            || !std::equal(
                                decoded.blockCheck.begin(), decoded.blockCheck.end(), bytes.begin() + 0x9320))) {
                        throw std::invalid_argument("DS resource PPF source block mismatch");
                    }
                    bytes.resize(static_cast<size_t>(size));
                    for (const auto & write : decoded.writes) {
                        std::copy(
                            write.bytes.begin(), write.bytes.end(), bytes.begin() + static_cast<size_t>(write.offset));
                    }
                    CheckResource(edit.growth, original, bytes, false);
                }
                CheckResource(edit.growth, original, bytes, true);
                replacements.emplace(edit.path, std::move(bytes));
            }
        }
        Bundle output { source.data, {} };
        output.messages = CompileMessages(inputs, source.messages);
        auto entries = index.Entries();
        for (const auto & [path, growth] : paths) {
            const auto & bytes = replacements.at(path);
            const auto aligned = (output.data.size() + 15) & ~size_t { 15 };
            if (aligned > Packages::AssetLimit || bytes.size() > Packages::AssetLimit - aligned) {
                throw std::out_of_range("Compiled DS bundle exceeds 256 MiB");
            }
            output.data.resize(aligned);
            for (auto & entry : entries) {
                if (entry.path == path) {
                    entry.offset = static_cast<uint32_t>(aligned);
                    entry.bytes = static_cast<uint32_t>(bytes.size());
                }
            }
            output.data.insert(output.data.end(), bytes.begin(), bytes.end());
        }
        output.index = index.Encode(entries);
        Verify(source, output, inputs);
        return output;
    }

    struct CachedBundle
    {
        Bundle output;
        std::filesystem::path directory;
        bool hit;
    };

    template<class CleanupError>
    CachedBundle BuildOrLoad(const Packages::Inputs & inputs, const Bundle & source, const std::filesystem::path & root,
        CleanupError cleanupError)
    {
        const auto key = CacheKey(inputs), sourceHash = Identity(source);
        const bool withText = LiteralText(inputs) != nullptr;
        for (const auto & package : inputs.packages) {
            if (package.sourceSha256 != sourceHash || package.baselineSha256 != sourceHash) {
                throw std::invalid_argument("DS bundle/index identity mismatch");
            }
        }
        const auto directory = root / key;
        Bundle output;
        const bool hit = std::filesystem::exists(directory);
        if (hit) {
            const auto receipt = Authoring::ParseManifestJson(Packages::ReadBytes(directory / L"receipt.json", 4096));
            if (withText) {
                Authoring::JsonFields(receipt,
                    { "version", "key", "source_sha256", "bundle_sha256", "index_sha256", "message_source_sha256",
                        "message_sha256" });
            } else {
                Authoring::JsonFields(receipt, { "version", "key", "source_sha256", "bundle_sha256", "index_sha256" });
            }
            output = { Packages::ReadBytes(directory / L"files.bin"),
                Packages::ReadBytes(directory / L"files_info.psb", IndexLimit) };
            if (withText) {
                output.messages = Packages::ReadBytes(directory / L"message.psb", IndexLimit);
            }
            if (!receipt.at("version").is_number_integer() || receipt.at("version") != (withText ? 2 : 1)
                || receipt.at("key") != key || receipt.at("source_sha256") != sourceHash
                || receipt.at("bundle_sha256") != Sha256Of(output.data)
                || receipt.at("index_sha256") != Sha256Of(output.index)
                || (withText
                    && (receipt.at("message_source_sha256") != std::string(MessageSourceSha256)
                        || receipt.at("message_sha256") != Sha256Of(output.messages)))) {
                throw std::invalid_argument("DS cache receipt/key/checksum mismatch");
            }
            Verify(source, output, inputs);
        } else {
            output = Compile(inputs, source);
            Packages::Json receipt { { "version", withText ? 2 : 1 }, { "key", key }, { "source_sha256", sourceHash },
                { "bundle_sha256", Sha256Of(output.data) }, { "index_sha256", Sha256Of(output.index) } };
            if (withText) {
                receipt["message_source_sha256"] = MessageSourceSha256;
                receipt["message_sha256"] = Sha256Of(output.messages);
            }
            std::filesystem::create_directories(root);
            struct Pending
            {
                std::filesystem::path path;
                CleanupError & cleanup;
                bool published = false;
                ~Pending()
                {
                    if (!published) {
                        std::error_code error;
                        std::filesystem::remove_all(path, error);
                        if (error) {
                            cleanup(static_cast<DWORD>(error.value()));
                        }
                    }
                }
            };
            const auto pendingPath = root / (key + ".pending");
            if (!std::filesystem::create_directory(pendingPath)) {
                throw std::runtime_error("DS cache generation already has a pending writer");
            }
            Pending pending { pendingPath, cleanupError };
            WriteNewFile(pendingPath / L"files.bin", output.data, cleanupError);
            WriteNewFile(pendingPath / L"files_info.psb", output.index, cleanupError);
            if (withText) {
                WriteNewFile(pendingPath / L"message.psb", output.messages, cleanupError);
            }
            const auto text = receipt.dump();
            WriteNewFile(pendingPath / L"receipt.json",
                std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()), cleanupError);
            if (!MoveFileW(pendingPath.c_str(), directory.c_str())) {
                throw std::system_error(
                    static_cast<int>(GetLastError()), std::system_category(), "Publish DS cache pair");
            }
            pending.published = true;
        }
        return { std::move(output), directory, hit };
    }
} // namespace Ketchup::DS

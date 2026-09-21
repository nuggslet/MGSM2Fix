#pragma once

#include "ketchup_resource_types.h"
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace Ketchup::Authoring
{
    Resources::DarSelector ParseSelector(std::string_view text);
    std::string SelectorText(Resources::DarSelector selector);

    struct RecipeEdit
    {
        std::string stage;
        Resources::DarSelector selector;
        std::string expectedSha256;
        std::filesystem::path file;
        bool png;
        Resources::PcxImport pcxImport = Resources::PcxImport::PreserveLayout;
    };

    struct WholeStageEdit
    {
        std::string stage, expectedSha256;
        std::filesystem::path file;
    };

    struct BuildRecipe
    {
        std::string sourceSha256;
        std::vector<std::string> patchesSha256;
        std::vector<RecipeEdit> edits;

        void VerifyBaseline(std::string source, std::span<const std::string> patches) const;
    };

    BuildRecipe ParseRecipe(std::span<const unsigned char> bytes, const std::filesystem::path & path);
} // namespace Ketchup::Authoring

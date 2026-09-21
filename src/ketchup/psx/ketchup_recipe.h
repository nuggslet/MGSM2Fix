#pragma once

#include "ketchup_recipe_types.h"
#include "ketchup_manifest.h"
#include "ketchup_source.h"
#include "ketchup_png.h"

namespace Ketchup::Authoring
{
    struct RecipeBuild
    {
        StageRelocationPlan plan;
        std::map<std::string, std::vector<unsigned char>> stages;
    };

    RecipeBuild PrepareRecipe(const BuildRecipe & recipe, const StageSource & source,
        const std::function<std::vector<unsigned char>(const std::filesystem::path &)> & read,
        std::span<const StageResourceEdit> additional = {});
} // namespace Ketchup::Authoring

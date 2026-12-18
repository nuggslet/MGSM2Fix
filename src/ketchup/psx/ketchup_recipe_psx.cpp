#include "ketchup_recipe.h"
#include "ketchup_png.h"

namespace Ketchup::Authoring
{
    RecipeBuild PrepareRecipe(const BuildRecipe & recipe, const StageSource & source,
        const std::function<std::vector<unsigned char>(const std::filesystem::path &)> & read,
        std::span<const StageResourceEdit> additional)
    {
        if ((recipe.edits.empty() && additional.empty()) || !read) {
            throw std::invalid_argument("A recipe and asset reader are required");
        }
        std::map<std::filesystem::path, std::vector<unsigned char>> assets;
        uint64_t inputBytes = 0;
        for (const auto & edit : recipe.edits) {
            if (edit.action != Resources::ResourceAction::Remove && !assets.contains(edit.file)) {
                auto bytes = read(edit.file);
                inputBytes += bytes.size();
                if (inputBytes > 256 * 1024 * 1024) {
                    throw std::out_of_range("Recipe assets exceed the 256 MiB input budget");
                }
                assets.emplace(edit.file, std::move(bytes));
            }
        }
        std::map<std::string, std::vector<const RecipeEdit *>> groups;
        for (const auto & edit : recipe.edits) {
            groups[edit.stage].push_back(&edit);
        }
        std::optional<PngCodec> png;
        if (std::any_of(recipe.edits.begin(), recipe.edits.end(), [](const auto & edit) { return edit.png; })) {
            png.emplace();
        }
        RecipeBuild result;
        std::vector<StageResourceEdit> stages(additional.begin(), additional.end());
        for (const auto & [name, edits] : groups) {
            stages.push_back({ name, [&, name](std::span<const unsigned char> effective) {
                                  const Resources::StageResources baseline({ effective.begin(), effective.end() });
                                  std::vector<std::vector<unsigned char>> converted;
                                  converted.reserve(groups.at(name).size());
                                  std::vector<Resources::ResourceReplacement> replacements;
                                  uint64_t bytes = 0;
                                  for (const auto *edit : groups.at(name)) {
                                      std::optional<Resources::ResourceKey> after;
                                      if (edit->after) {
                                          after = edit->after->entry;
                                      }
                                      if (edit->action == Resources::ResourceAction::Remove) {
                                          Resources::CheckResourceSha256(
                                              baseline.Export(edit->selector), edit->expectedSha256);
                                          replacements.push_back({ edit->selector, edit->expectedSha256, {},
                                              edit->pcxImport, edit->action, after });
                                          continue;
                                      }
                                      std::vector<unsigned char> original;
                                      if (edit->action == Resources::ResourceAction::Replace) {
                                          original = baseline.Export(edit->selector);
                                          Resources::CheckResourceSha256(original, edit->expectedSha256);
                                      }
                                      std::span<const unsigned char> replacement = assets.at(edit->file);
                                      if (edit->png) {
                                          converted.push_back(png->Import(original, replacement));
                                          replacement = converted.back();
                                      }
                                      bytes += replacement.size() + (4 - replacement.size() % 4) % 4;
                                      if (bytes > 0x7FFF * PayloadSize) {
                                          throw std::out_of_range("Recipe resources exceed the stage sector limit");
                                      }
                                      replacements.push_back({ edit->selector, edit->expectedSha256, replacement,
                                          edit->pcxImport, edit->action, after });
                                  }
                                  auto payload = baseline.ReplaceMany(replacements);
                                  result.stages.emplace(name, payload);
                                  return payload;
                              } });
        }
        result.plan = source.CompileResources(stages);
        return result;
    }
} // namespace Ketchup::Authoring

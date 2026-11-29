#include "pantry/recipe_matcher.hpp"

namespace pantry {

std::vector<Ingredient> missing_for(const Recipe& recipe, const std::vector<Item>& stock) {
    // TODO(สัปดาห์ 1): หักของที่มีออก และไม่นับของหมดอายุ
    (void)stock;
    return recipe.ingredients;
}

}  // namespace pantry

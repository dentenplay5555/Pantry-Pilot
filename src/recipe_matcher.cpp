#include "pantry/recipe_matcher.hpp"
#include <algorithm>
#include <cctype>
#include <unordered_map>
#include "pantry/util.hpp"

namespace pantry {
namespace {
std::string key(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
}

std::vector<Ingredient> missing_for(const Recipe& recipe, const std::vector<Item>& stock) {
    const std::string current = local_today();
    std::unordered_map<std::string, std::int64_t> available;
    for (const auto& item : stock)
        if (item.expires_on >= current) available[key(item.name)] += item.quantity;
    std::vector<Ingredient> missing;
    for (const auto& ingredient : recipe.ingredients) {
        auto& amount = available[key(ingredient.name)];
        if (amount < ingredient.quantity) missing.push_back({ingredient.name, ingredient.quantity - amount});
        amount = std::max<std::int64_t>(0, amount - ingredient.quantity);
    }
    return missing;
}

}  // namespace pantry

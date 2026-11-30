#pragma once
#include <vector>
#include <string>
#include <string_view>
#include "pantry/domain.hpp"

namespace pantry {

// คืนวัตถุดิบที่ยังขาด (ว่าง = ทำได้เลย)
std::vector<Ingredient> missing_for(const Recipe& recipe, const std::vector<Item>& stock);
std::vector<Recipe> load_recipes(const std::string& path);
std::vector<Recipe> load_recipes(const std::string& seed_path, const std::string& database_path);
std::string ingredient_unit(std::string_view name, const std::string& database_path);

}  // namespace pantry

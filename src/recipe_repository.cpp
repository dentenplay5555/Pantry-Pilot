#include "pantry/recipe_repository.hpp"
#include <cctype>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <nlohmann/json.hpp>
#include "pantry/util.hpp"
#include "sqlite_util.hpp"

namespace pantry {
namespace {
using sql::exec;
using sql::Statement;

struct SeedData {
    std::map<std::string, std::string> units;
    std::vector<Recipe> recipes;
};

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

SeedData parse_seed(const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("cannot open recipe seed: " + path);
    SeedData seed;
    try {
        nlohmann::json data;
        input >> data;
        if (data.contains("units")) {
            for (auto it = data.at("units").begin(); it != data.at("units").end(); ++it) {
                const std::string name = trim(it.key()), unit = trim(it.value().get<std::string>());
                if (name.empty() || unit.empty()) throw std::runtime_error("invalid ingredient unit in recipe seed");
                seed.units[name] = unit;
            }
        }
        std::set<std::string> recipe_names;
        for (const auto& value : data.at("recipes")) {
            Recipe recipe;
            recipe.name = trim(value.at("name").get<std::string>());
            if (recipe.name.empty()) throw std::runtime_error("recipe without a name in recipe seed");
            if (!recipe_names.insert(lower(recipe.name)).second)
                throw std::runtime_error("duplicate recipe in seed: " + recipe.name);
            std::set<std::string> ingredient_names;
            for (const auto& ingredient : value.at("ingredients")) {
                Ingredient item{trim(ingredient.at("name").get<std::string>()), ingredient.at("quantity").get<std::int64_t>()};
                if (item.name.empty() || item.quantity <= 0)
                    throw std::runtime_error("invalid ingredient in recipe: " + recipe.name);
                if (!ingredient_names.insert(lower(item.name)).second)
                    throw std::runtime_error("duplicate ingredient " + item.name + " in recipe: " + recipe.name);
                recipe.ingredients.push_back(std::move(item));
            }
            seed.recipes.push_back(std::move(recipe));
        }
    } catch (const nlohmann::json::exception& error) {
        throw std::runtime_error("invalid recipe seed " + path + ": " + error.what());
    }
    return seed;
}
}  // namespace

std::vector<Recipe> read_recipe_file(const std::string& seed_json_path) {
    return parse_seed(seed_json_path).recipes;
}

RecipeRepository::RecipeRepository(const std::string& database_path) {
    if (sqlite3_open(database_path.c_str(), &db_) != SQLITE_OK) {
        const std::string message = db_ ? sqlite3_errmsg(db_) : "unable to allocate SQLite connection";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error("open recipe database: " + message);
    }
    try {
        exec(db_, "PRAGMA foreign_keys=ON", "enable foreign keys");
        exec(db_, "CREATE TABLE IF NOT EXISTS recipes(id INTEGER PRIMARY KEY, name TEXT COLLATE NOCASE UNIQUE NOT NULL)",
             "create recipes table");
        exec(db_, "CREATE TABLE IF NOT EXISTS recipe_ingredients(recipe_id INTEGER NOT NULL REFERENCES recipes(id) ON DELETE CASCADE,"
                  "name TEXT COLLATE NOCASE NOT NULL, quantity INTEGER NOT NULL CHECK(quantity>0), PRIMARY KEY(recipe_id,name))",
             "create recipe ingredients table");
        exec(db_, "CREATE TABLE IF NOT EXISTS ingredient_units(name TEXT COLLATE NOCASE PRIMARY KEY NOT NULL, "
                  "base_unit TEXT NOT NULL CHECK(length(base_unit)>0))",
             "create ingredient units table");
    } catch (...) {
        sqlite3_close(db_);
        db_ = nullptr;
        throw;
    }
}

RecipeRepository::~RecipeRepository() { if (db_) sqlite3_close(db_); }

SeedImportResult RecipeRepository::import_seed(const std::string& seed_json_path) {
    const SeedData seed = parse_seed(seed_json_path);  // ตรวจไฟล์ให้ครบก่อนแตะฐานข้อมูล
    SeedImportResult result;
    exec(db_, "BEGIN IMMEDIATE", "begin seed import");
    try {
        for (const auto& [name, unit] : seed.units) {
            Statement stmt(db_, "INSERT OR IGNORE INTO ingredient_units(name, base_unit) VALUES(?, ?)");
            stmt.bind(1, name);
            stmt.bind(2, unit);
            stmt.step();
            result.units_added += sqlite3_changes(db_);
        }
        for (const auto& recipe : seed.recipes) {
            Statement insert(db_, "INSERT OR IGNORE INTO recipes(name) VALUES(?)");
            insert.bind(1, recipe.name);
            insert.step();
            if (sqlite3_changes(db_) == 0) continue;  // มีสูตรนี้แล้ว: ไม่แตะ
            const std::int64_t id = sqlite3_last_insert_rowid(db_);
            ++result.recipes_added;
            for (const auto& ingredient : recipe.ingredients) {
                Statement row(db_, "INSERT INTO recipe_ingredients(recipe_id, name, quantity) VALUES(?, ?, ?)");
                row.bind(1, id);
                row.bind(2, ingredient.name);
                row.bind(3, ingredient.quantity);
                row.step();
            }
        }
        exec(db_, "COMMIT", "commit seed import");
    } catch (...) {
        sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
    return result;
}

std::vector<Recipe> RecipeRepository::all() const {
    Statement stmt(db_, "SELECT r.name, i.name, i.quantity FROM recipes r "
                        "LEFT JOIN recipe_ingredients i ON i.recipe_id = r.id "
                        "ORDER BY r.name COLLATE NOCASE, i.name COLLATE NOCASE");
    std::vector<Recipe> out;
    while (stmt.step() == SQLITE_ROW) {
        const std::string name = stmt.text(0);
        if (out.empty() || out.back().name != name) out.push_back({name, {}});
        if (!stmt.is_null(1)) out.back().ingredients.push_back({stmt.text(1), stmt.integer(2)});
    }
    return out;
}

std::string RecipeRepository::unit_of(std::string_view ingredient) const {
    Statement stmt(db_, "SELECT base_unit FROM ingredient_units WHERE name = ?");
    stmt.bind(1, trim(ingredient));
    return stmt.step() == SQLITE_ROW ? stmt.text(0) : std::string{};
}

}  // namespace pantry

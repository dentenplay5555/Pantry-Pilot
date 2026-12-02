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
        exec(db_, "CREATE TABLE IF NOT EXISTS deleted_recipes(name TEXT COLLATE NOCASE PRIMARY KEY NOT NULL)",
             "create deleted recipes table");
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
    sql::Transaction tx(db_);
    for (const auto& [name, unit] : seed.units) {
        Statement stmt(db_, "INSERT OR IGNORE INTO ingredient_units(name, base_unit) VALUES(?, ?)");
        stmt.bind(1, name);
        stmt.bind(2, unit);
        stmt.step();
        result.units_added += sqlite3_changes(db_);
    }
    for (const auto& recipe : seed.recipes) {
        // ข้ามสูตรที่มีอยู่แล้ว และสูตรที่ผู้ใช้เคยลบ
        Statement insert(db_, "INSERT OR IGNORE INTO recipes(name) SELECT ?1 "
                              "WHERE NOT EXISTS (SELECT 1 FROM deleted_recipes WHERE name = ?1)");
        insert.bind(1, recipe.name);
        insert.step();
        if (sqlite3_changes(db_) == 0) continue;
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
    tx.commit();
    return result;
}

bool RecipeRepository::upsert_recipe(const Recipe& input, const std::map<std::string, std::string>& new_units) {
    Recipe recipe;
    recipe.name = trim(input.name);
    if (recipe.name.empty()) throw std::invalid_argument("recipe name must not be empty");
    if (input.ingredients.empty()) throw std::invalid_argument("recipe needs at least one ingredient");

    std::map<std::string, std::string> declared;  // ชื่อตัวพิมพ์เล็ก -> หน่วยที่ระบุมาด้วย
    for (const auto& [name, unit] : new_units) {
        if (trim(name).empty() || trim(unit).empty()) throw std::invalid_argument("ingredient unit must not be empty");
        declared[lower(trim(name))] = trim(unit);
    }

    std::set<std::string> seen;
    std::vector<std::pair<std::string, std::string>> units_to_add;
    for (auto ingredient : input.ingredients) {
        ingredient.name = trim(ingredient.name);
        if (ingredient.name.empty() || ingredient.quantity <= 0)
            throw std::invalid_argument("each ingredient needs a name and a positive quantity");
        const std::string key = lower(ingredient.name);
        if (!seen.insert(key).second) throw std::invalid_argument("duplicate ingredient: " + ingredient.name);
        const std::string known = unit_of(ingredient.name);
        const auto given = declared.find(key);
        if (given != declared.end()) {
            if (known.empty()) units_to_add.emplace_back(ingredient.name, given->second);
            else if (known != given->second)
                throw std::invalid_argument("base unit of " + ingredient.name + " is " + known + " and cannot be changed");
        } else if (known.empty()) {
            throw std::invalid_argument("unknown base unit for " + ingredient.name + "; pass it together with the recipe");
        }
        recipe.ingredients.push_back(std::move(ingredient));
    }
    for (const auto& [key, unit] : declared)
        if (!seen.contains(key)) throw std::invalid_argument("unit given for an ingredient that is not in the recipe: " + key);

    sql::Transaction tx(db_);
    for (const auto& [name, unit] : units_to_add) {
        Statement stmt(db_, "INSERT INTO ingredient_units(name, base_unit) VALUES(?, ?)");
        stmt.bind(1, name);
        stmt.bind(2, unit);
        stmt.step();
    }
    std::int64_t id = 0;
    bool existed = false;
    {
        Statement find(db_, "SELECT id FROM recipes WHERE name = ?");
        find.bind(1, recipe.name);
        if (find.step() == SQLITE_ROW) {
            existed = true;
            id = find.integer(0);
        }
    }
    std::vector<std::string> old_names;
    if (existed) {
        {
            Statement old(db_, "SELECT name FROM recipe_ingredients WHERE recipe_id = ?");
            old.bind(1, id);
            while (old.step() == SQLITE_ROW) old_names.push_back(old.text(0));
        }
        Statement rename(db_, "UPDATE recipes SET name = ? WHERE id = ?");
        rename.bind(1, recipe.name);
        rename.bind(2, id);
        rename.step();
        Statement clear(db_, "DELETE FROM recipe_ingredients WHERE recipe_id = ?");
        clear.bind(1, id);
        clear.step();
    } else {
        {
            Statement insert(db_, "INSERT INTO recipes(name) VALUES(?)");
            insert.bind(1, recipe.name);
            insert.step();
        }
        id = sqlite3_last_insert_rowid(db_);
        Statement revive(db_, "DELETE FROM deleted_recipes WHERE name = ?");
        revive.bind(1, recipe.name);
        revive.step();
    }
    for (const auto& ingredient : recipe.ingredients) {
        Statement row(db_, "INSERT INTO recipe_ingredients(recipe_id, name, quantity) VALUES(?, ?, ?)");
        row.bind(1, id);
        row.bind(2, ingredient.name);
        row.bind(3, ingredient.quantity);
        row.step();
    }
    for (const auto& name : old_names) sql::release_unit_if_unused(db_, name);  // วัตถุดิบที่ถูกตัดออกจากสูตร
    tx.commit();
    return !existed;
}

bool RecipeRepository::remove_recipe(std::string_view raw_name) {
    const std::string name = trim(raw_name);
    sql::Transaction tx(db_);
    std::vector<std::string> ingredient_names;
    {
        Statement list(db_, "SELECT i.name FROM recipe_ingredients i JOIN recipes r ON r.id = i.recipe_id WHERE r.name = ?");
        list.bind(1, name);
        while (list.step() == SQLITE_ROW) ingredient_names.push_back(list.text(0));
    }
    {
        Statement del(db_, "DELETE FROM recipes WHERE name = ?");
        del.bind(1, name);
        del.step();
        if (sqlite3_changes(db_) == 0) return false;
    }
    {
        Statement tombstone(db_, "INSERT OR IGNORE INTO deleted_recipes(name) VALUES(?)");
        tombstone.bind(1, name);
        tombstone.step();
    }
    for (const auto& ingredient : ingredient_names) sql::release_unit_if_unused(db_, ingredient);
    tx.commit();
    return true;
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

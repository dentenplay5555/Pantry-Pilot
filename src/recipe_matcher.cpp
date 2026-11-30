#include "pantry/recipe_matcher.hpp"
#include <chrono>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <unordered_map>
#include <nlohmann/json.hpp>
#include <sqlite3.h>

namespace pantry {
namespace {
std::string key(std::string value) {
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
}

std::vector<Ingredient> missing_for(const Recipe& recipe, const std::vector<Item>& stock) {
    const auto today = std::chrono::year_month_day{std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())};
    const std::string current = std::to_string(int(today.year())) + "-" +
        (unsigned(today.month()) < 10 ? "0" : "") + std::to_string(unsigned(today.month())) + "-" +
        (unsigned(today.day()) < 10 ? "0" : "") + std::to_string(unsigned(today.day()));
    std::unordered_map<std::string, std::int64_t> available;
    for (const auto& item : stock)
        if (item.expires_on >= current) available[key(item.name)] += item.quantity;
    std::vector<Ingredient> missing;
    for (const auto& ingredient : recipe.ingredients) {
        const auto normalized = key(ingredient.name);
        auto& amount = available[normalized];
        if (amount < ingredient.quantity) missing.push_back({ingredient.name, ingredient.quantity - amount});
        amount = std::max<std::int64_t>(0, amount - ingredient.quantity);
    }
    return missing;
}

std::vector<Recipe> load_recipes(const std::string& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("cannot open recipe seed: " + path);
    nlohmann::json data;
    input >> data;
    std::vector<Recipe> recipes;
    for (const auto& value : data.at("recipes")) {
        Recipe recipe;
        recipe.name = value.at("name").get<std::string>();
        for (const auto& ingredient : value.at("ingredients")) {
            Ingredient item{ingredient.at("name").get<std::string>(), ingredient.at("quantity").get<std::int64_t>()};
            if (item.name.empty() || item.quantity <= 0) throw std::runtime_error("invalid ingredient in recipe: " + recipe.name);
            recipe.ingredients.push_back(std::move(item));
        }
        recipes.push_back(std::move(recipe));
    }
    return recipes;
}

std::vector<Recipe> load_recipes(const std::string& path, const std::string& database_path) {
    std::vector<Recipe> seed;
    if (std::filesystem::exists(path)) seed = load_recipes(path);
    sqlite3* db = nullptr;
    if (sqlite3_open(database_path.c_str(), &db) != SQLITE_OK) {
        const std::string message = db ? sqlite3_errmsg(db) : "unable to allocate SQLite connection";
        if (db) sqlite3_close(db);
        throw std::runtime_error("open recipe database: " + message);
    }
    try {
        const char* schema = "PRAGMA foreign_keys=ON;"
            "CREATE TABLE IF NOT EXISTS recipes(id INTEGER PRIMARY KEY, name TEXT COLLATE NOCASE UNIQUE NOT NULL);"
            "CREATE TABLE IF NOT EXISTS recipe_ingredients(recipe_id INTEGER NOT NULL REFERENCES recipes(id) ON DELETE CASCADE,"
            "name TEXT COLLATE NOCASE NOT NULL, quantity INTEGER NOT NULL CHECK(quantity>0), PRIMARY KEY(recipe_id,name));"
            "CREATE TABLE IF NOT EXISTS ingredient_units(name TEXT COLLATE NOCASE PRIMARY KEY NOT NULL, base_unit TEXT NOT NULL CHECK(length(base_unit)>0));";
        char* error = nullptr;
        if (sqlite3_exec(db, schema, nullptr, nullptr, &error) != SQLITE_OK) {
            std::string message = error ? error : sqlite3_errmsg(db); sqlite3_free(error);
            throw std::runtime_error("create recipe tables: " + message);
        }
        sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr);
        if(std::filesystem::exists(path)) {
            std::ifstream input(path); nlohmann::json data; input>>data;
            if(data.contains("units")) for(auto it=data.at("units").begin();it!=data.at("units").end();++it) {
                const auto name=it.key(),unit=it.value().get<std::string>();
                if(name.empty()||unit.empty()) throw std::runtime_error("invalid ingredient unit in recipe seed");
                sqlite3_stmt* unit_stmt=nullptr;
                sqlite3_prepare_v2(db,"INSERT OR IGNORE INTO ingredient_units(name,base_unit) VALUES(?,?)",-1,&unit_stmt,nullptr);
                sqlite3_bind_text(unit_stmt,1,name.c_str(),-1,SQLITE_TRANSIENT);
                sqlite3_bind_text(unit_stmt,2,unit.c_str(),-1,SQLITE_TRANSIENT);
                if(sqlite3_step(unit_stmt)!=SQLITE_DONE){sqlite3_finalize(unit_stmt);throw std::runtime_error(sqlite3_errmsg(db));}
                sqlite3_finalize(unit_stmt);
            }
        }
        for (const auto& recipe : seed) {
            sqlite3_stmt* stmt = nullptr;
            sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO recipes(name) VALUES(?)", -1, &stmt, nullptr);
            sqlite3_bind_text(stmt, 1, recipe.name.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(stmt) != SQLITE_DONE) { sqlite3_finalize(stmt); throw std::runtime_error(sqlite3_errmsg(db)); }
            sqlite3_finalize(stmt);
            sqlite3_prepare_v2(db, "SELECT id FROM recipes WHERE name=?", -1, &stmt, nullptr);
            sqlite3_bind_text(stmt, 1, recipe.name.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(stmt) != SQLITE_ROW) { sqlite3_finalize(stmt); throw std::runtime_error("could not read seeded recipe"); }
            const auto id = sqlite3_column_int64(stmt, 0); sqlite3_finalize(stmt);
            for (const auto& ingredient : recipe.ingredients) {
                sqlite3_prepare_v2(db, "INSERT OR IGNORE INTO recipe_ingredients(recipe_id,name,quantity) VALUES(?,?,?)", -1, &stmt, nullptr);
                sqlite3_bind_int64(stmt, 1, id);
                sqlite3_bind_text(stmt, 2, ingredient.name.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_bind_int64(stmt, 3, ingredient.quantity);
                if (sqlite3_step(stmt) != SQLITE_DONE) { sqlite3_finalize(stmt); throw std::runtime_error(sqlite3_errmsg(db)); }
                sqlite3_finalize(stmt);
            }
        }
        if (sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db));
        std::vector<Recipe> recipes;
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db, "SELECT id,name FROM recipes ORDER BY name COLLATE NOCASE", -1, &stmt, nullptr);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            Recipe recipe;
            const auto id=sqlite3_column_int64(stmt,0);
            recipe.name=reinterpret_cast<const char*>(sqlite3_column_text(stmt,1));
            sqlite3_stmt* ingredient_stmt=nullptr;
            sqlite3_prepare_v2(db,"SELECT name,quantity FROM recipe_ingredients WHERE recipe_id=? ORDER BY name COLLATE NOCASE",-1,&ingredient_stmt,nullptr);
            sqlite3_bind_int64(ingredient_stmt,1,id);
            while(sqlite3_step(ingredient_stmt)==SQLITE_ROW)
                recipe.ingredients.push_back({reinterpret_cast<const char*>(sqlite3_column_text(ingredient_stmt,0)),sqlite3_column_int64(ingredient_stmt,1)});
            sqlite3_finalize(ingredient_stmt);
            recipes.push_back(std::move(recipe));
        }
        sqlite3_finalize(stmt);
        sqlite3_close(db);
        return recipes;
    } catch (...) {
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
        sqlite3_close(db);
        throw;
    }
}

std::string ingredient_unit(std::string_view name,const std::string& database_path) {
    sqlite3* db=nullptr;
    if(sqlite3_open(database_path.c_str(),&db)!=SQLITE_OK) {
        const std::string message=db?sqlite3_errmsg(db):"unable to allocate SQLite connection";
        if(db)sqlite3_close(db);
        throw std::runtime_error("open ingredient unit database: "+message);
    }
    sqlite3_stmt* stmt=nullptr;
    if(sqlite3_prepare_v2(db,"SELECT base_unit FROM ingredient_units WHERE name=?",-1,&stmt,nullptr)!=SQLITE_OK) {
        const std::string message=sqlite3_errmsg(db);sqlite3_close(db);throw std::runtime_error("read ingredient unit: "+message);
    }
    sqlite3_bind_text(stmt,1,name.data(),static_cast<int>(name.size()),SQLITE_TRANSIENT);
    const int rc=sqlite3_step(stmt);
    std::string value;
    if(rc==SQLITE_ROW) { const auto* text=reinterpret_cast<const char*>(sqlite3_column_text(stmt,0));value=text?text:""; }
    else if(rc!=SQLITE_DONE) { const std::string message=sqlite3_errmsg(db);sqlite3_finalize(stmt);sqlite3_close(db);throw std::runtime_error("read ingredient unit: "+message); }
    sqlite3_finalize(stmt);sqlite3_close(db);return value;
}
}  // namespace pantry

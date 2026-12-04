#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <chrono>
#include <cstdio>
#include <algorithm>
#include <limits>
#include <map>
#include <stdexcept>
#include <sqlite3.h>
#include "pantry/inventory.hpp"
#include "pantry/price_book.hpp"
#include "pantry/recipe_matcher.hpp"
#include "pantry/planner.hpp"
#include "pantry/data_dir.hpp"
#include "pantry/recipe_repository.hpp"
#include <cstdlib>
#include <fstream>

namespace {
const std::string kRecipeSeed = std::string(PANTRY_TEST_DATA_DIR) + "/recipes.json";
const std::string kPriceSeed = std::string(PANTRY_TEST_DATA_DIR) + "/prices.json";

std::filesystem::path write_temp(const char* name, const std::string& text) {
    const auto path = std::filesystem::temp_directory_path() / name;
    std::ofstream(path) << text;
    return path;
}
}

TEST_CASE("items are ordered by expiry") {
    pantry::Inventory inv;
    inv.upsert({"egg", 10, "2026-12-10"});
    inv.upsert({"chicken", 500, "2026-11-30"});
    REQUIRE(inv.by_expiry().front().name == "chicken");
}

TEST_CASE("items persist after reopening the database") {
    const auto path = std::filesystem::temp_directory_path() / "pantry_inventory_persistence_test.db";
    std::filesystem::remove(path);
    {
        pantry::Inventory inv(path.string());
        inv.upsert({"rice", 2500, "2027-01-15", "g"});
    }
    {
        pantry::Inventory inv(path.string());
        const auto items = inv.by_expiry();
        REQUIRE(items.size() == 1);
        CHECK(items[0].name == "rice");
        CHECK(items[0].quantity == 2500);
        CHECK(items[0].expires_on == "2027-01-15");
        CHECK(items[0].unit == "g");
    }
    std::filesystem::remove(path);
}

TEST_CASE("ingredient base units persist and cannot be changed") {
    const auto path=std::filesystem::temp_directory_path()/"pantry_units_test.db";
    std::filesystem::remove(path);
    {
        pantry::Inventory inv(path.string());
        inv.upsert({"flour",500,"2027-01-01","g"});
        CHECK_THROWS_AS(inv.upsert({"flour",2,"2027-01-02","cup"}),std::invalid_argument);
    }
    {
        pantry::Inventory inv(path.string());
        REQUIRE(inv.by_expiry().size()==1);
        CHECK(inv.by_expiry()[0].unit=="g");
    }
    std::filesystem::remove(path);
}

TEST_CASE("inventory rejects blank names and negative quantities") {
    pantry::Inventory inv;
    CHECK_THROWS_AS(inv.upsert({"   ", 2, "2026-12-01"}), std::invalid_argument);
    CHECK_THROWS_AS(inv.upsert({"egg", -1, "2026-12-01"}), std::invalid_argument);
    CHECK(inv.by_expiry().empty());
}

TEST_CASE("item names are case insensitive and trimmed") {
    pantry::Inventory inv;
    inv.upsert({" egg ", 2, "2026-12-01"});
    inv.upsert({"Egg", 5, "2026-12-01"});
    const auto items = inv.by_expiry();
    REQUIRE(items.size() == 1);
    CHECK(items[0].name == "egg");
    CHECK(items[0].quantity == 7);  // ชื่อและวันหมดอายุเดียวกัน = ล็อตเดียวกัน บวกปริมาณ
    CHECK(inv.remove("EGG"));
}

TEST_CASE("legacy items table is migrated without losing valid rows") {
    const auto path = std::filesystem::temp_directory_path() / "pantry_inventory_legacy_test.db";
    std::filesystem::remove(path);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
        "CREATE TABLE items (name TEXT PRIMARY KEY, quantity INTEGER, expires_on TEXT);"
        "INSERT INTO items VALUES ('beans', 3, '2027-01-01');",
        nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(db);
    {
        pantry::Inventory inv(path.string());
        REQUIRE(inv.by_expiry().size() == 1);
        CHECK(inv.by_expiry()[0].name == "beans");
        CHECK_THROWS_AS(inv.upsert({"beans", -2, "2027-01-01"}), std::invalid_argument);
        inv.upsert({"BEANS", 4, "2027-01-02"});
        CHECK(inv.by_expiry().size() == 2);  // คนละวันหมดอายุ = คนละล็อต
        inv.upsert({"beans", 1, "2027-01-01"});
        CHECK(inv.by_expiry()[0].quantity == 4);
    }
    std::filesystem::remove(path);
}

TEST_CASE("seed never overwrites a user price") {
    pantry::PriceBook book;
    REQUIRE(book.set_user_price({"egg", 10, 4500, "2026-11-27"}));
    REQUIRE_FALSE(book.seed_price({"egg", 10, 100, "2026-01-01"}));
    REQUIRE(book.find("egg")->satang_per_pack == 4500);
    REQUIRE_FALSE(book.set_user_price({"egg", 0, 1, "2026-11-27"}));
}

TEST_CASE("user prices persist and seed imports never replace them") {
    const auto path = std::filesystem::temp_directory_path() / "pantry_price_persistence_test.db";
    std::filesystem::remove(path);
    {
        pantry::PriceBook book(path.string());
        pantry::load_price_seed(kPriceSeed, book);
        REQUIRE(book.find("egg"));
        CHECK_FALSE(book.find("egg")->confirmed);
        REQUIRE(book.set_user_price({"Egg", 12, 9900, "2026-11-30"}));
        pantry::load_price_seed(kPriceSeed, book);
        CHECK(book.find("EGG")->satang_per_pack == 9900);
        CHECK(book.find("egg")->confirmed);
    }
    {
        pantry::PriceBook reopened(path.string());
        REQUIRE(reopened.find("egg"));
        CHECK(reopened.find("egg")->pack_size == 12);
        CHECK(reopened.find("egg")->satang_per_pack == 9900);
        CHECK(reopened.find("egg")->confirmed);
    }
    std::filesystem::remove(path);
}

TEST_CASE("recipe seed is imported into SQLite and persists") {
    const auto path = std::filesystem::temp_directory_path() / "pantry_recipe_seed_test.db";
    std::filesystem::remove(path);
    {
        pantry::RecipeRepository repo(path.string());
        const auto result = repo.import_seed(kRecipeSeed);
        CHECK(result.recipes_added == 20);
        CHECK(repo.all().size() == 20);
    }
    {
        pantry::RecipeRepository repo(path.string());
        REQUIRE(repo.all().size() == 20);
        CHECK(repo.all().front().ingredients.size() > 0);
        CHECK(repo.import_seed(kRecipeSeed).recipes_added == 0);
        CHECK(repo.all().size() == 20);
        CHECK(repo.unit_of("egg") == "piece");
        CHECK(repo.unit_of("  EGG ") == "piece");
        CHECK(repo.unit_of("unknown").empty());
    }
    std::filesystem::remove(path);
}

TEST_CASE("importing a seed never overwrites existing recipes or units") {
    pantry::RecipeRepository repo;
    repo.import_seed(kRecipeSeed);
    const auto other = write_temp("pantry_other_seed.json",
        R"({"units":{"egg":"g","salt":"g"},"recipes":[{"name":"ไข่ต้ม","ingredients":[{"name":"egg","quantity":99}]},)"
        R"({"name":"ข้าวเปล่า","ingredients":[{"name":"rice","quantity":150}]}]})");
    const auto result = repo.import_seed(other.string());
    CHECK(result.recipes_added == 1);
    CHECK(result.units_added == 1);
    CHECK(repo.unit_of("egg") == "piece");
    CHECK(repo.unit_of("salt") == "g");
    const auto recipes = repo.all();
    const auto boiled = std::ranges::find(recipes, std::string("ไข่ต้ม"), &pantry::Recipe::name);
    REQUIRE(boiled != recipes.end());
    CHECK(boiled->ingredients.at(0).quantity == 2);
    CHECK(recipes.size() == 21);
    std::filesystem::remove(other);
}

TEST_CASE("an invalid seed is rejected and leaves the database unchanged") {
    pantry::RecipeRepository repo;
    const auto bad_quantity = write_temp("pantry_bad_seed1.json",
        R"({"recipes":[{"name":"a","ingredients":[{"name":"egg","quantity":1}]},{"name":"b","ingredients":[{"name":"egg","quantity":0}]}]})");
    const auto duplicate = write_temp("pantry_bad_seed2.json",
        R"({"recipes":[{"name":"a","ingredients":[{"name":"egg","quantity":1},{"name":"EGG","quantity":2}]}]})");
    const auto broken = write_temp("pantry_bad_seed3.json", "{ not json");
    CHECK_THROWS_AS(repo.import_seed(bad_quantity.string()), std::runtime_error);
    CHECK_THROWS_AS(repo.import_seed(duplicate.string()), std::runtime_error);
    CHECK_THROWS_AS(repo.import_seed(broken.string()), std::runtime_error);
    CHECK_THROWS_AS(repo.import_seed("/nonexistent/recipes.json"), std::runtime_error);
    CHECK(repo.all().empty());
    for (const auto& f : {bad_quantity, duplicate, broken}) std::filesystem::remove(f);
}

TEST_CASE("recipes can be read from a seed file without a database") {
    CHECK(pantry::read_recipe_file(kRecipeSeed).size() == 20);
}

#ifndef _WIN32
TEST_CASE("PANTRY_DATA_DIR overrides the data directory lookup") {
    setenv("PANTRY_DATA_DIR", "/some/where", 1);
    const auto found = pantry::find_data_dir();
    unsetenv("PANTRY_DATA_DIR");
    REQUIRE(found);
    CHECK(*found == "/some/where");
}
#endif

TEST_CASE("recipe matching subtracts stock and ignores expired stock") {
    using namespace std::chrono;
    const auto today = year_month_day{floor<days>(system_clock::now())};
    auto fmt=[](year_month_day d){ char out[11]; std::snprintf(out,sizeof(out),"%04d-%02u-%02u",int(d.year()),unsigned(d.month()),unsigned(d.day())); return std::string(out); };
    const auto yesterday=fmt(year_month_day{sys_days{today}-days{1}});
    const auto tomorrow=fmt(year_month_day{sys_days{today}+days{1}});
    const auto missing=pantry::missing_for({"omelet",{{"egg",3}}},{{"egg",2,yesterday},{"EGG",1,tomorrow}});
    REQUIRE(missing.size()==1);
    CHECK(missing[0].name=="egg");
    CHECK(missing[0].quantity==2);
}

TEST_CASE("Greedy planner chooses near-expiry stock and stays within budget") {
    pantry::PriceBook prices;
    REQUIRE(prices.set_user_price({"egg",10,5000,"2026-11-30"}));
    REQUIRE(prices.set_user_price({"rice",1000,5000,"2026-11-30"}));
    const std::vector<pantry::Recipe> recipes={
        {"egg dish",{{"egg",1}}}, {"rice dish",{{"rice",1}}}
    };
    pantry::GreedyPlanner planner;
    auto plan=planner.plan({3,10000,"2026-12-01"},{{"egg",1,"2026-12-01"},{"rice",3,"2026-12-20"}},recipes,prices);
    REQUIRE(plan.feasible);
    REQUIRE(plan.menus.size()==3);
    CHECK(plan.menus.front()=="egg dish");
    CHECK(plan.cost_satang==0);
    CHECK(plan.waste_value_satang==0);
    CHECK(plan.menus.size()<=3);
}

TEST_CASE("Greedy planner reports missing prices when a purchase is needed") {
    pantry::PriceBook prices;
    pantry::GreedyPlanner planner;
    const auto plan=planner.plan({3,10000,"2026-12-01"},{},{{"salt dish",{{"salt",1}}}},prices);
    CHECK_FALSE(plan.feasible);
    REQUIRE(plan.unpriced_items.size()==1);
    CHECK(plan.unpriced_items[0]=="salt");
}

TEST_CASE("integer objective scaling drops zero-denominator terms") {
    CHECK(pantry::objective_scaled({3,0,"2026-12-01"},0,120,500)==120);
    CHECK(pantry::objective_scaled({3,1000,"2026-12-01"},400,120,0)==400);
    CHECK(pantry::objective_scaled({3,1000,"2026-12-01"},400,120,500)==400*500+120*1000);
}

TEST_CASE("CP-SAT matches brute force on a small menu instance") {
    if (!pantry::cp_sat_available()) {
        SUCCEED("CP-SAT integration is optional and OR-Tools is not installed");
        return;
    }
    pantry::PriceBook prices;
    REQUIRE(prices.set_user_price({"egg",10,5000,"2026-11-30"}));
    REQUIRE(prices.set_user_price({"rice",10,4000,"2026-11-30"}));
    const pantry::PlanRequest request{3,10000,"2026-12-01"};
    const std::vector<pantry::Item> stock={{"egg",3,"2026-12-02"},{"rice",3,"2026-12-20"}};
    const std::vector<pantry::Recipe> recipes={{"egg meal",{{"egg",1}}},{"rice meal",{{"rice",1}}}};
    std::int64_t brute=std::numeric_limits<std::int64_t>::max();
    for(int a=0;a<2;++a) for(int b=0;b<2;++b) for(int c=0;c<2;++c) {
        const int eggs=a+b+c;
        if(eggs>2) continue;
        const auto wasted=std::max(0,3-eggs)*500;
        brute=std::min(brute,pantry::objective_scaled(request,0,wasted,1500));
    }
    const auto plan=pantry::CpSatPlanner{}.plan(request,stock,recipes,prices);
    REQUIRE(plan.feasible);
    CHECK(plan.objective_scaled==brute);
}

TEST_CASE("remove and unit lookup ignore surrounding spaces") {
    pantry::Inventory inv;
    inv.upsert({" egg ", 6, "2026-12-10", "piece"});
    CHECK(inv.remove("  EGG "));
    CHECK(inv.by_expiry().empty());
}

TEST_CASE("a mistyped unit of a custom ingredient can be fixed after removal") {
    pantry::Inventory inv;
    inv.upsert({"saffron", 5, "2026-12-10", "gg"});
    CHECK_THROWS_AS(inv.upsert({"saffron", 5, "2026-12-10", "g"}), std::invalid_argument);
    REQUIRE(inv.remove("saffron"));
    inv.upsert({"saffron", 5, "2026-12-10", "g"});
    CHECK(inv.by_expiry().front().unit == "g");
}

TEST_CASE("waste value keeps fractions of a satang per unit") {
    pantry::PriceBook prices;
    REQUIRE(prices.set_user_price({"oil", 1000, 5900, "2026-12-01"}));
    REQUIRE(prices.set_user_price({"egg", 10, 5000, "2026-12-01"}));
    const auto plan = pantry::GreedyPlanner{}.plan(
        {3, 100000, "2026-12-01"}, {{"oil", 1000, "2026-12-02", "ml"}},
        {{"a", {{"egg", 1}}}, {"b", {{"egg", 2}}}}, prices);
    REQUIRE(plan.feasible);
    CHECK(plan.waste_value_satang == 5900);
}

namespace {
const pantry::Recipe* find_recipe(const std::vector<pantry::Recipe>& recipes, const std::string& name) {
    const auto it = std::ranges::find(recipes, name, &pantry::Recipe::name);
    return it == recipes.end() ? nullptr : &*it;
}
}

TEST_CASE("a recipe can be created, edited and removed") {
    pantry::RecipeRepository repo;
    repo.import_seed(kRecipeSeed);
    CHECK(repo.upsert_recipe({"  ขนมปังปิ้ง ", {{"bread", 2}, {"butter", 10}}}, {{"butter", "g"}}));
    CHECK(repo.unit_of("butter") == "g");
    auto recipes = repo.all();
    REQUIRE(recipes.size() == 21);
    REQUIRE(find_recipe(recipes, "ขนมปังปิ้ง"));
    CHECK(find_recipe(recipes, "ขนมปังปิ้ง")->ingredients.size() == 2);

    CHECK_FALSE(repo.upsert_recipe({"ขนมปังปิ้ง", {{"bread", 3}}}));  // แก้สูตรเดิม
    recipes = repo.all();
    REQUIRE(recipes.size() == 21);
    const auto* edited = find_recipe(recipes, "ขนมปังปิ้ง");
    REQUIRE(edited);
    REQUIRE(edited->ingredients.size() == 1);
    CHECK(edited->ingredients[0].quantity == 3);
    CHECK(repo.unit_of("butter").empty());      // ไม่มีใครใช้แล้ว หน่วยถูกปล่อย
    CHECK(repo.unit_of("bread") == "piece");    // สูตรอื่นยังใช้อยู่

    CHECK(repo.remove_recipe(" ขนมปังปิ้ง "));
    CHECK_FALSE(repo.remove_recipe("ขนมปังปิ้ง"));
    CHECK(repo.all().size() == 20);
}

TEST_CASE("recipe edits are validated and change nothing when rejected") {
    pantry::RecipeRepository repo;
    repo.import_seed(kRecipeSeed);
    CHECK_THROWS_AS(repo.upsert_recipe({"  ", {{"egg", 1}}}), std::invalid_argument);
    CHECK_THROWS_AS(repo.upsert_recipe({"x", {}}), std::invalid_argument);
    CHECK_THROWS_AS(repo.upsert_recipe({"x", {{"egg", 0}}}), std::invalid_argument);
    CHECK_THROWS_AS(repo.upsert_recipe({"x", {{"egg", 1}, {" EGG ", 2}}}), std::invalid_argument);
    CHECK_THROWS_AS(repo.upsert_recipe({"x", {{"mystery", 1}}}), std::invalid_argument);
    CHECK_THROWS_AS(repo.upsert_recipe({"x", {{"egg", 1}}}, {{"egg", "g"}}), std::invalid_argument);
    CHECK_THROWS_AS(repo.upsert_recipe({"x", {{"egg", 1}}}, {{"salt", "g"}}), std::invalid_argument);
    CHECK(repo.all().size() == 20);
    CHECK(repo.unit_of("salt").empty());
    CHECK(repo.unit_of("egg") == "piece");
}

TEST_CASE("a removed seed recipe does not come back, and re-creating it keeps the user's version") {
    const auto path = std::filesystem::temp_directory_path() / "pantry_recipe_edit_test.db";
    std::filesystem::remove(path);
    {
        pantry::RecipeRepository repo(path.string());
        repo.import_seed(kRecipeSeed);
        REQUIRE(repo.remove_recipe("ไข่ต้ม"));
    }
    {
        pantry::RecipeRepository repo(path.string());
        CHECK(repo.import_seed(kRecipeSeed).recipes_added == 0);
        CHECK(repo.all().size() == 19);
        CHECK(repo.upsert_recipe({"ไข่ต้ม", {{"egg", 3}}}));
        CHECK(repo.import_seed(kRecipeSeed).recipes_added == 0);
        const auto recipes = repo.all();
        const auto* boiled = find_recipe(recipes, "ไข่ต้ม");
        REQUIRE(boiled);
        CHECK(boiled->ingredients.at(0).quantity == 3);
    }
    std::filesystem::remove(path);
}

TEST_CASE("removing recipes deletes their ingredient rows") {
    const auto path = std::filesystem::temp_directory_path() / "pantry_recipe_rows_test.db";
    std::filesystem::remove(path);
    {
        pantry::RecipeRepository repo(path.string());
        repo.import_seed(kRecipeSeed);
        for (const auto& recipe : repo.all()) REQUIRE(repo.remove_recipe(recipe.name));
    }
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM recipe_ingredients", -1, &stmt, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
    CHECK(sqlite3_column_int(stmt, 0) == 0);
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    std::filesystem::remove(path);
}

TEST_CASE("a unit still used by stock survives removing its recipe") {
    const auto path = std::filesystem::temp_directory_path() / "pantry_recipe_unit_test.db";
    std::filesystem::remove(path);
    pantry::Inventory inv(path.string());
    pantry::RecipeRepository repo(path.string());
    REQUIRE(repo.upsert_recipe({"ซอส", {{"saffron", 1}}}, {{"saffron", "g"}}));
    inv.upsert({"saffron", 5, "2026-12-30", "g"});
    REQUIRE(repo.remove_recipe("ซอส"));
    CHECK(repo.unit_of("saffron") == "g");
    REQUIRE(inv.remove("saffron"));
    CHECK(repo.unit_of("saffron").empty());
    std::filesystem::remove(path);
}

TEST_CASE("inventory rejects invalid expiry dates") {
    pantry::Inventory inventory(":memory:");
    CHECK_THROWS_AS(inventory.upsert({"milk", 1, "tomorrow", "ml"}), std::invalid_argument);
    CHECK_THROWS_AS(inventory.upsert({"milk", 1, "2027-02-30", "ml"}), std::invalid_argument);
    CHECK_THROWS_AS(inventory.upsert({"milk", 1, "", "ml"}), std::invalid_argument);
    CHECK(inventory.by_expiry().empty());
    inventory.upsert({"milk", 1, "2028-02-29", "ml"});
    CHECK(inventory.by_expiry().size() == 1);
}

TEST_CASE("same ingredient with different expiry dates is stored as separate lots") {
    pantry::Inventory inv;
    inv.upsert({"egg", 6, "2026-12-05", "piece"});
    inv.upsert({"egg", 4, "2026-12-03", "piece"});
    inv.upsert({"egg", 2, "2026-12-05"});  // ล็อตเดิม บวกเพิ่ม (หน่วยมาจากที่เคยบันทึก)
    auto items = inv.by_expiry();
    REQUIRE(items.size() == 2);
    CHECK(items[0].expires_on == "2026-12-03");
    CHECK(items[0].quantity == 4);
    CHECK(items[1].quantity == 8);
    CHECK_FALSE(inv.remove_lot("egg", "2026-12-04"));
    CHECK(inv.remove_lot("EGG", "2026-12-03"));
    REQUIRE(inv.by_expiry().size() == 1);
    CHECK(inv.by_expiry()[0].expires_on == "2026-12-05");
    CHECK(inv.remove("egg"));
    CHECK(inv.by_expiry().empty());
    CHECK_THROWS_AS(inv.upsert({"egg", 2'000'000'000'000, "2026-12-05", "piece"}), std::invalid_argument);
}

TEST_CASE("planners draw from the earliest-expiring lot first") {
    pantry::PriceBook prices;
    prices.set_user_price({"egg", 10, 1000, "2026-12-01", true});
    const std::vector<pantry::Recipe> recipes{{"boiled", {{"egg", 2}}}, {"fried", {{"egg", 3}}}};
    // ล็อตที่หมดวันที่ 12-01 (3 ฟอง) ต้องถูกใช้ก่อนล็อตที่หมดวันที่ 12-10 (50 ฟอง)
    const std::vector<pantry::Item> stock{{"egg", 3, "2026-12-01", "piece"}, {"egg", 50, "2026-12-10", "piece"}};
    const pantry::PlanRequest request{3, 100000, "2026-12-01"};
    const auto greedy = pantry::GreedyPlanner().plan(request, stock, recipes, prices);
    REQUIRE(greedy.feasible);
    CHECK(greedy.cost_satang == 0);        // สต็อกพอ ไม่ต้องซื้อ
    CHECK(greedy.waste_value_satang == 0);  // ล็อตที่ใกล้หมดอายุถูกใช้หมดในวันแรก
    if (pantry::cp_sat_available()) {
        const auto cp = pantry::CpSatPlanner().plan(request, stock, recipes, prices);
        REQUIRE(cp.feasible);
        CHECK(cp.cost_satang == 0);
        CHECK(cp.waste_value_satang == 0);
        CHECK(cp.objective_scaled <= greedy.objective_scaled);
    }
}

TEST_CASE("consume draws from the earliest-expiring lot and is all-or-nothing") {
    pantry::Inventory inv;
    inv.upsert({"egg", 3, "2026-12-03", "piece"});
    inv.upsert({"egg", 5, "2026-12-09", "piece"});
    inv.upsert({"egg", 9, "2026-11-30"});  // หมดอายุแล้ว ณ 12-02 ต้องไม่ถูกใช้
    inv.upsert({"oil", 100, "2027-01-01", "ml"});

    SECTION("success removes emptied lots and spills into the next lot") {
        CHECK(inv.consume({{"EGG", 4}, {"oil", 10}}, "2026-12-02").empty());
        const auto items = inv.by_expiry();
        // เหลือ: egg ล็อตหมดอายุแล้ว 9, egg 12-09 เหลือ 4, oil 90 (ล็อต 12-03 ใช้หมดแล้วถูกลบ)
        REQUIRE(items.size() == 3);
        CHECK(items[0].expires_on == "2026-11-30");
        CHECK(items[1].expires_on == "2026-12-09");
        CHECK(items[1].quantity == 4);
        CHECK(items[2].name == "oil");
        CHECK(items[2].quantity == 90);
    }
    SECTION("shortage changes nothing and names the missing ingredients") {
        const auto missing = inv.consume({{"egg", 9}, {"oil", 10}, {"salt", 1}}, "2026-12-02");
        CHECK(missing == std::vector<std::string>{"egg", "salt"});  // egg ใช้ได้ 8 (ไม่นับล็อตหมดอายุ)
        CHECK(inv.by_expiry().size() == 4);
        CHECK(inv.by_expiry()[1].quantity == 3);
    }
    SECTION("duplicate names are summed and bad input is rejected") {
        CHECK(inv.consume({{"egg", 4}, {"egg", 4}}, "2026-12-02").empty());
        CHECK(inv.consume({{"egg", 1}}, "2026-12-02").size() == 1);
        CHECK_THROWS_AS(inv.consume({{"egg", 0}}, "2026-12-02"), std::invalid_argument);
        CHECK_THROWS_AS(inv.consume({{"egg", 1}}, "soon"), std::invalid_argument);
    }
}

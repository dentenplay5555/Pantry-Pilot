#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <stdexcept>
#include <sqlite3.h>
#include "pantry/inventory.hpp"
#include "pantry/price_book.hpp"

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
        inv.upsert({"rice", 2500, "2027-01-15"});
    }
    {
        pantry::Inventory inv(path.string());
        const auto items = inv.by_expiry();
        REQUIRE(items.size() == 1);
        CHECK(items[0].name == "rice");
        CHECK(items[0].quantity == 2500);
        CHECK(items[0].expires_on == "2027-01-15");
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
    inv.upsert({"Egg", 5, "2026-12-02"});
    const auto items = inv.by_expiry();
    REQUIRE(items.size() == 1);
    CHECK(items[0].name == "egg");
    CHECK(items[0].quantity == 5);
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
        CHECK(inv.by_expiry().size() == 1);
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

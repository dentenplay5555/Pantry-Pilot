#include <catch2/catch_test_macros.hpp>
#include <filesystem>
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

TEST_CASE("seed never overwrites a user price") {
    pantry::PriceBook book;
    REQUIRE(book.set_user_price({"egg", 10, 4500, "2026-11-27"}));
    REQUIRE_FALSE(book.seed_price({"egg", 10, 100, "2026-01-01"}));
    REQUIRE(book.find("egg")->satang_per_pack == 4500);
    REQUIRE_FALSE(book.set_user_price({"egg", 0, 1, "2026-11-27"}));
}

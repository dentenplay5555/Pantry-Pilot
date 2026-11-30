#include "pantry/price_book.hpp"
#include <algorithm>
#include <stdexcept>
#include <fstream>
#include <cctype>
#include <nlohmann/json.hpp>

namespace pantry {
namespace {
void check(sqlite3* db, int rc, const char* operation) {
    if (rc != SQLITE_OK && rc != SQLITE_DONE && rc != SQLITE_ROW)
        throw std::runtime_error(std::string(operation) + ": " + sqlite3_errmsg(db));
}
}

PriceBook::PriceBook(const std::string& database_path) {
    const int open_rc = sqlite3_open(database_path.c_str(), &db_);
    if (open_rc != SQLITE_OK) {
        const std::string message = db_ ? sqlite3_errmsg(db_) : "unable to allocate SQLite connection";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error("open price database: " + message);
    }
    try {
        char* error = nullptr;
        const int rc = sqlite3_exec(db_,
            "CREATE TABLE IF NOT EXISTS prices (name TEXT COLLATE NOCASE PRIMARY KEY NOT NULL, "
            "pack_size INTEGER NOT NULL CHECK(pack_size > 0), satang INTEGER NOT NULL CHECK(satang >= 0), "
            "updated_on TEXT NOT NULL, confirmed INTEGER NOT NULL CHECK(confirmed IN (0,1)))",
            nullptr, nullptr, &error);
        if (rc != SQLITE_OK) {
            const std::string message = error ? error : sqlite3_errmsg(db_);
            sqlite3_free(error);
            throw std::runtime_error("create prices table: " + message);
        }
        sqlite3_stmt* stmt = nullptr;
        check(db_, sqlite3_prepare_v2(db_, "SELECT name, pack_size, satang, updated_on, confirmed FROM prices ORDER BY name", -1, &stmt, nullptr), "read prices");
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            auto str = [&](int col) {
                const auto* value = reinterpret_cast<const char*>(sqlite3_column_text(stmt, col));
                return std::string(value ? value : "");
            };
            prices_.push_back({str(0), sqlite3_column_int64(stmt, 1), sqlite3_column_int64(stmt, 2), str(3), sqlite3_column_int(stmt, 4) != 0});
        }
        sqlite3_finalize(stmt);
    } catch (...) {
        sqlite3_close(db_);
        db_ = nullptr;
        throw;
    }
}

PriceBook::~PriceBook() { if (db_) sqlite3_close(db_); }

static std::string normalized(std::string value) {
    auto first=std::find_if_not(value.begin(),value.end(),[](unsigned char c){return std::isspace(c);});
    auto last=std::find_if_not(value.rbegin(),value.rend(),[](unsigned char c){return std::isspace(c);}).base();
    value=first<last?std::string(first,last):std::string{};
    for(char& c:value)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
static bool valid(const Price& p) { return !normalized(p.name).empty() && p.pack_size > 0 && p.satang_per_pack >= 0; }

bool PriceBook::set_user_price(Price price) {
    if (!valid(price)) return false;
    price.confirmed = true;
    sqlite3_stmt* stmt = nullptr;
    check(db_, sqlite3_prepare_v2(db_, "INSERT INTO prices VALUES(?,?,?,?,1) ON CONFLICT(name) DO UPDATE SET pack_size=excluded.pack_size, satang=excluded.satang, updated_on=excluded.updated_on, confirmed=1", -1, &stmt, nullptr), "prepare price update");
    sqlite3_bind_text(stmt, 1, price.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, price.pack_size);
    sqlite3_bind_int64(stmt, 3, price.satang_per_pack);
    sqlite3_bind_text(stmt, 4, price.updated_on.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    check(db_, rc, "save price");
    price.name=normalized(std::move(price.name));
    std::erase_if(prices_, [&](const Price& p) { return normalized(p.name) == price.name; });
    prices_.push_back(std::move(price));
    return true;
}

bool PriceBook::seed_price(Price price) {
    if (!valid(price) || find(price.name)) return false;
    price.name=normalized(std::move(price.name));
    price.confirmed = false;
    sqlite3_stmt* stmt = nullptr;
    check(db_, sqlite3_prepare_v2(db_, "INSERT OR IGNORE INTO prices VALUES(?,?,?,?,0)", -1, &stmt, nullptr), "prepare seed price");
    sqlite3_bind_text(stmt, 1, price.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, price.pack_size);
    sqlite3_bind_int64(stmt, 3, price.satang_per_pack);
    sqlite3_bind_text(stmt, 4, price.updated_on.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    check(db_, rc, "save seed price");
    if (sqlite3_changes(db_) == 0) return false;
    prices_.push_back(std::move(price));
    return true;
}

std::optional<Price> PriceBook::find(std::string_view name) const {
    const auto search=normalized(std::string(name));
    auto it = std::ranges::find_if(prices_, [&](const Price& p){return normalized(p.name)==search;});
    if (it == prices_.end()) return std::nullopt;
    return *it;
}

std::vector<Price> PriceBook::all() const { return prices_; }

void load_price_seed(const std::string& path, PriceBook& prices) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("cannot open price seed: " + path);
    nlohmann::json data; input >> data;
    for (const auto& value : data.at("prices")) {
        Price price{value.at("name").get<std::string>(), value.at("pack_size").get<std::int64_t>(),
            value.at("satang_per_pack").get<std::int64_t>(), value.at("updated_on").get<std::string>(), false};
        if (!prices.seed_price(std::move(price))) {
            auto existing=prices.find(value.at("name").get<std::string>());
            if (!existing) throw std::runtime_error("invalid price in seed: " + value.at("name").get<std::string>());
        }
    }
}
}  // namespace pantry

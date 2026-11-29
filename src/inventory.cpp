#include "pantry/inventory.hpp"
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>

namespace pantry {
namespace {
void check(sqlite3* db, int result, const char* operation) {
    if (result != SQLITE_OK && result != SQLITE_DONE && result != SQLITE_ROW)
        throw std::runtime_error(std::string(operation) + ": " + sqlite3_errmsg(db));
}

void exec(sqlite3* db, const char* sql, const char* operation) {
    char* error = nullptr;
    const int rc = sqlite3_exec(db, sql, nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        const std::string message = error ? error : sqlite3_errmsg(db);
        sqlite3_free(error);
        throw std::runtime_error(std::string(operation) + ": " + message);
    }
}

class Statement {
public:
    Statement(sqlite3* db, const char* sql) : db_(db) {
        check(db_, sqlite3_prepare_v2(db_, sql, -1, &stmt_, nullptr), "prepare statement");
    }
    ~Statement() { sqlite3_finalize(stmt_); }
    sqlite3_stmt* get() const { return stmt_; }
private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};
}

Inventory::Inventory(const std::string& database_path) {
    const int rc = sqlite3_open(database_path.c_str(), &db_);
    if (rc != SQLITE_OK) {
        const std::string message = db_ ? sqlite3_errmsg(db_) : "unable to allocate SQLite connection";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error("open database: " + message);
    }
    try {
        bool table_exists = false;
        std::string normalized;
        {
            Statement existing(db_, "SELECT sql FROM sqlite_master WHERE type='table' AND name='items'");
            const int inspect_rc = sqlite3_step(existing.get());
            check(db_, inspect_rc, "inspect items table");
            table_exists = inspect_rc == SQLITE_ROW;
            if (table_exists) {
                const auto* definition = reinterpret_cast<const char*>(sqlite3_column_text(existing.get(), 0));
                normalized = definition ? definition : "";
            }
        }
        if (!table_exists) {
            exec(db_, "CREATE TABLE items (name TEXT COLLATE NOCASE PRIMARY KEY NOT NULL, "
                      "quantity INTEGER NOT NULL CHECK (quantity >= 0), expires_on TEXT NOT NULL)",
                 "create items table");
        } else {
            normalized.erase(std::remove_if(normalized.begin(), normalized.end(),
                [](unsigned char c) { return std::isspace(c); }), normalized.end());
            std::ranges::transform(normalized, normalized.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const bool current = normalized.find("collatenocase") != std::string::npos &&
                normalized.find("quantityintegernotnullcheck(quantity>=0)") != std::string::npos &&
                normalized.find("expires_ontextnotnull") != std::string::npos;
            if (!current) {
                exec(db_, "BEGIN IMMEDIATE", "begin schema migration");
                try {
                    exec(db_, "CREATE TABLE items_new (name TEXT COLLATE NOCASE PRIMARY KEY NOT NULL, "
                              "quantity INTEGER NOT NULL CHECK (quantity >= 0), expires_on TEXT NOT NULL)",
                         "create migrated items table");
                    exec(db_, "INSERT INTO items_new(name, quantity, expires_on) "
                              "SELECT name, quantity, expires_on FROM items", "copy items during migration");
                    exec(db_, "DROP TABLE items", "replace old items table");
                    exec(db_, "ALTER TABLE items_new RENAME TO items", "finish items migration");
                    exec(db_, "COMMIT", "commit schema migration");
                } catch (...) {
                    sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
                    throw;
                }
            }
        }
    } catch (...) {
        sqlite3_close(db_);
        db_ = nullptr;
        throw;
    }
}

Inventory::~Inventory() { if (db_) sqlite3_close(db_); }

void Inventory::upsert(Item item) {
    const auto first = std::find_if_not(item.name.begin(), item.name.end(),
        [](unsigned char c) { return std::isspace(c); });
    const auto last = std::find_if_not(item.name.rbegin(), item.name.rend(),
        [](unsigned char c) { return std::isspace(c); }).base();
    if (first >= last) throw std::invalid_argument("item name must not be empty");
    item.name = std::string(first, last);
    if (item.quantity < 0) throw std::invalid_argument("quantity must be non-negative");
    Statement stmt(db_, "INSERT INTO items(name, quantity, expires_on) VALUES(?, ?, ?) "
                        "ON CONFLICT(name) DO UPDATE SET quantity=excluded.quantity, expires_on=excluded.expires_on");
    check(db_, sqlite3_bind_text(stmt.get(), 1, item.name.c_str(), -1, SQLITE_TRANSIENT), "bind item name");
    check(db_, sqlite3_bind_int64(stmt.get(), 2, item.quantity), "bind quantity");
    check(db_, sqlite3_bind_text(stmt.get(), 3, item.expires_on.c_str(), -1, SQLITE_TRANSIENT), "bind expiry");
    check(db_, sqlite3_step(stmt.get()), "upsert item");
}

bool Inventory::remove(std::string_view name) {
    Statement stmt(db_, "DELETE FROM items WHERE name = ?");
    check(db_, sqlite3_bind_text(stmt.get(), 1, name.data(), static_cast<int>(name.size()), SQLITE_TRANSIENT), "bind item name");
    check(db_, sqlite3_step(stmt.get()), "remove item");
    return sqlite3_changes(db_) > 0;
}

std::vector<Item> Inventory::by_expiry() const {
    Statement stmt(db_, "SELECT name, quantity, expires_on FROM items ORDER BY expires_on ASC, name ASC");
    std::vector<Item> out;
    int rc;
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 0));
        const auto* expiry = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 2));
        out.push_back({name ? name : "", sqlite3_column_int64(stmt.get(), 1), expiry ? expiry : ""});
    }
    check(db_, rc, "list items");
    return out;
}

}  // namespace pantry

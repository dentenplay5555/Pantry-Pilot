#include "pantry/inventory.hpp"
#include <stdexcept>
#include <string>

namespace pantry {
namespace {
void check(sqlite3* db, int result, const char* operation) {
    if (result != SQLITE_OK && result != SQLITE_DONE && result != SQLITE_ROW)
        throw std::runtime_error(std::string(operation) + ": " + sqlite3_errmsg(db));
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
    char* error = nullptr;
    const int schema_rc = sqlite3_exec(db_,
        "CREATE TABLE IF NOT EXISTS items (name TEXT PRIMARY KEY, quantity INTEGER, expires_on TEXT)",
        nullptr, nullptr, &error);
    if (schema_rc != SQLITE_OK) {
        const std::string message = error ? error : sqlite3_errmsg(db_);
        sqlite3_free(error);
        sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error("create items table: " + message);
    }
}

Inventory::~Inventory() { if (db_) sqlite3_close(db_); }

void Inventory::upsert(Item item) {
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

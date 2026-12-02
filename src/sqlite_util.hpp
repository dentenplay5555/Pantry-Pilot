#pragma once
// ตัวช่วย SQLite ภายใน pantry_core (ไม่ใช่ public header)
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sqlite3.h>

namespace pantry::sql {

inline void check(sqlite3* db, int rc, const char* operation) {
    if (rc != SQLITE_OK && rc != SQLITE_DONE && rc != SQLITE_ROW)
        throw std::runtime_error(std::string(operation) + ": " + sqlite3_errmsg(db));
}

inline void exec(sqlite3* db, const char* sql, const char* operation) {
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
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    sqlite3_stmt* get() const { return stmt_; }
    void bind(int index, std::string_view value) {
        check(db_, sqlite3_bind_text(stmt_, index, value.data() ? value.data() : "",
                                     static_cast<int>(value.size()), SQLITE_TRANSIENT), "bind text");
    }
    void bind(int index, std::int64_t value) { check(db_, sqlite3_bind_int64(stmt_, index, value), "bind integer"); }
    int step() {
        const int rc = sqlite3_step(stmt_);
        check(db_, rc, "execute statement");
        return rc;
    }
    std::string text(int column) const {
        const auto* value = reinterpret_cast<const char*>(sqlite3_column_text(stmt_, column));
        return value ? value : "";
    }
    std::int64_t integer(int column) const { return sqlite3_column_int64(stmt_, column); }
    bool is_null(int column) const { return sqlite3_column_type(stmt_, column) == SQLITE_NULL; }

private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};


// BEGIN IMMEDIATE ... COMMIT; ถ้าไม่ได้ commit (เช่น throw) จะ ROLLBACK ให้เอง
class Transaction {
public:
    explicit Transaction(sqlite3* db) : db_(db) { exec(db_, "BEGIN IMMEDIATE", "begin transaction"); }
    ~Transaction() { if (!done_) sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr); }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    void commit() {
        exec(db_, "COMMIT", "commit transaction");
        done_ = true;
    }

private:
    sqlite3* db_;
    bool done_ = false;
};

inline bool table_exists(sqlite3* db, const char* table) {
    Statement stmt(db, "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?");
    stmt.bind(1, table);
    return stmt.step() == SQLITE_ROW;
}

inline bool row_exists(sqlite3* db, const char* sql, std::string_view name) {
    Statement stmt(db, sql);
    stmt.bind(1, name);
    return stmt.step() == SQLITE_ROW;
}

// ลบหน่วยของวัตถุดิบที่ไม่มีสูตร ราคา หรือของในคลังอ้างถึงแล้ว เพื่อให้แก้หน่วยที่พิมพ์ผิดได้
inline void release_unit_if_unused(sqlite3* db, std::string_view name) {
    if (table_exists(db, "recipe_ingredients") &&
        row_exists(db, "SELECT 1 FROM recipe_ingredients WHERE name = ?", name)) return;
    if (table_exists(db, "prices") && row_exists(db, "SELECT 1 FROM prices WHERE name = ?", name)) return;
    if (table_exists(db, "items") && row_exists(db, "SELECT 1 FROM items WHERE name = ?", name)) return;
    Statement del(db, "DELETE FROM ingredient_units WHERE name = ?");
    del.bind(1, name);
    del.step();
}

}  // namespace pantry::sql

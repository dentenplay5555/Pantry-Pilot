#include <map>
#include "pantry/inventory.hpp"
#include "pantry/util.hpp"
#include "sqlite_util.hpp"
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>

namespace pantry {
using sql::check;
using sql::exec;
using sql::Statement;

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
            exec(db_, "CREATE TABLE items (name TEXT COLLATE NOCASE NOT NULL, "
                      "quantity INTEGER NOT NULL CHECK (quantity >= 0), expires_on TEXT NOT NULL, unit TEXT NOT NULL DEFAULT '', PRIMARY KEY(name, expires_on))",
                 "create items table");
        } else {
            normalized.erase(std::remove_if(normalized.begin(), normalized.end(),
                [](unsigned char c) { return std::isspace(c); }), normalized.end());
            std::ranges::transform(normalized, normalized.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const bool current = normalized.find("collatenocase") != std::string::npos &&
                normalized.find("quantityintegernotnullcheck(quantity>=0)") != std::string::npos &&
                normalized.find("expires_ontextnotnull") != std::string::npos &&
                normalized.find("unittextnotnulldefault''") != std::string::npos &&
                normalized.find("primarykey(name,expires_on)") != std::string::npos;
            if (!current) {
                const bool has_unit=normalized.find("unittext")!=std::string::npos;
                exec(db_, "BEGIN IMMEDIATE", "begin schema migration");
                try {
                    exec(db_, "CREATE TABLE items_new (name TEXT COLLATE NOCASE NOT NULL, "
                      "quantity INTEGER NOT NULL CHECK (quantity >= 0), expires_on TEXT NOT NULL, unit TEXT NOT NULL DEFAULT '', PRIMARY KEY(name, expires_on))",
                         "create migrated items table");
                    exec(db_, has_unit ? "INSERT INTO items_new(name, quantity, expires_on, unit) SELECT name, quantity, expires_on, unit FROM items" :
                                         "INSERT INTO items_new(name, quantity, expires_on, unit) SELECT name, quantity, expires_on, '' FROM items",
                         "copy items during migration");
                    exec(db_, "DROP TABLE items", "replace old items table");
                    exec(db_, "ALTER TABLE items_new RENAME TO items", "finish items migration");
                    exec(db_, "COMMIT", "commit schema migration");
                } catch (...) {
                    sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
                    throw;
                }
            }
        }
        exec(db_, "CREATE TABLE IF NOT EXISTS ingredient_units (name TEXT COLLATE NOCASE PRIMARY KEY NOT NULL, base_unit TEXT NOT NULL CHECK(length(base_unit)>0))",
             "create ingredient units table");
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
    if (item.quantity > 1'000'000'000'000) throw std::invalid_argument("quantity is too large");
    if (!valid_date(item.expires_on)) throw std::invalid_argument("expiry date must be a valid YYYY-MM-DD date");
    if (item.unit.find_first_not_of(" \t\r\n\f\v") == std::string::npos) item.unit.clear();
    else {
        const auto unit_first=std::find_if_not(item.unit.begin(),item.unit.end(),[](unsigned char c){return std::isspace(c);});
        const auto unit_last=std::find_if_not(item.unit.rbegin(),item.unit.rend(),[](unsigned char c){return std::isspace(c);}).base();
        item.unit=std::string(unit_first,unit_last);
        Statement lookup(db_, "SELECT base_unit FROM ingredient_units WHERE name=?");
        check(db_, sqlite3_bind_text(lookup.get(),1,item.name.c_str(),-1,SQLITE_TRANSIENT),"bind ingredient unit name");
        const int unit_rc=sqlite3_step(lookup.get());
        check(db_,unit_rc,"read ingredient unit");
        if(unit_rc==SQLITE_ROW) {
            const auto* current=reinterpret_cast<const char*>(sqlite3_column_text(lookup.get(),0));
            if(current && std::string(current)!=item.unit) throw std::invalid_argument("base unit cannot change for an existing ingredient");
        }
        Statement save_unit(db_, "INSERT OR IGNORE INTO ingredient_units(name,base_unit) VALUES(?,?)");
        check(db_,sqlite3_bind_text(save_unit.get(),1,item.name.c_str(),-1,SQLITE_TRANSIENT),"bind ingredient name");
        check(db_,sqlite3_bind_text(save_unit.get(),2,item.unit.c_str(),-1,SQLITE_TRANSIENT),"bind ingredient unit");
        check(db_,sqlite3_step(save_unit.get()),"save ingredient unit");
    }
    if(item.unit.empty()) {
        Statement lookup(db_, "SELECT base_unit FROM ingredient_units WHERE name=?");
        check(db_,sqlite3_bind_text(lookup.get(),1,item.name.c_str(),-1,SQLITE_TRANSIENT),"bind ingredient unit name");
        const int rc=sqlite3_step(lookup.get()); check(db_,rc,"read ingredient unit");
        if(rc==SQLITE_ROW) {
            const auto* value=reinterpret_cast<const char*>(sqlite3_column_text(lookup.get(),0));
            item.unit=value?value:"";
        }
    }
    Statement stmt(db_, "INSERT INTO items(name, quantity, expires_on, unit) VALUES(?, ?, ?, ?) "
                        "ON CONFLICT(name, expires_on) DO UPDATE SET quantity=MIN(items.quantity+excluded.quantity, 1000000000000), unit=excluded.unit");
    check(db_, sqlite3_bind_text(stmt.get(), 1, item.name.c_str(), -1, SQLITE_TRANSIENT), "bind item name");
    check(db_, sqlite3_bind_int64(stmt.get(), 2, item.quantity), "bind quantity");
    check(db_, sqlite3_bind_text(stmt.get(), 3, item.expires_on.c_str(), -1, SQLITE_TRANSIENT), "bind expiry");
    check(db_, sqlite3_bind_text(stmt.get(), 4, item.unit.c_str(), -1, SQLITE_TRANSIENT), "bind item unit");
    check(db_, sqlite3_step(stmt.get()), "upsert item");
}

bool Inventory::remove(std::string_view raw_name) {
    const std::string name = trim(raw_name);
    auto run = [&](const char* sql, const char* operation) {
        Statement stmt(db_, sql);
        check(db_, sqlite3_bind_text(stmt.get(), 1, name.c_str(), -1, SQLITE_TRANSIENT), "bind item name");
        const int rc = sqlite3_step(stmt.get());
        check(db_, rc, operation);
        return rc;
    };
    run("DELETE FROM items WHERE name = ?", "remove item");
    if (sqlite3_changes(db_) == 0) return false;

    sql::release_unit_if_unused(db_, name);
    return true;
}

bool Inventory::remove_lot(std::string_view raw_name, std::string_view expires_on) {
    const std::string name = trim(raw_name);
    const std::string date(expires_on);
    Statement stmt(db_, "DELETE FROM items WHERE name = ? AND expires_on = ?");
    check(db_, sqlite3_bind_text(stmt.get(), 1, name.c_str(), -1, SQLITE_TRANSIENT), "bind item name");
    check(db_, sqlite3_bind_text(stmt.get(), 2, date.c_str(), -1, SQLITE_TRANSIENT), "bind expiry");
    check(db_, sqlite3_step(stmt.get()), "remove lot");
    if (sqlite3_changes(db_) == 0) return false;
    sql::release_unit_if_unused(db_, name);
    return true;
}

std::vector<std::string> Inventory::consume(const std::vector<Ingredient>& needs, std::string_view on_date) {
    if (!valid_date(on_date)) throw std::invalid_argument("date must be a valid YYYY-MM-DD date");
    const std::string date(on_date);
    // รวมวัตถุดิบชื่อซ้ำ (ไม่สนตัวพิมพ์) ก่อนตรวจและหัก
    std::map<std::string, std::pair<std::string, std::int64_t>> total;
    for (const auto& need : needs) {
        const std::string name = trim(need.name);
        if (name.empty() || need.quantity <= 0) throw std::invalid_argument("need must have a name and a positive quantity");
        std::string key = name;
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return std::tolower(c); });
        auto& entry = total[key];
        entry.first = name;
        entry.second += need.quantity;
    }
    sql::Transaction tx(db_);
    std::vector<std::string> missing;
    for (const auto& [key, entry] : total) {
        Statement sum(db_, "SELECT COALESCE(SUM(quantity), 0) FROM items WHERE name = ? AND expires_on >= ?");
        sum.bind(1, entry.first);
        sum.bind(2, date);
        sum.step();
        if (sum.integer(0) < entry.second) missing.push_back(entry.first);
    }
    if (!missing.empty()) return missing;  // tx ไม่ commit = ไม่เปลี่ยนอะไร
    for (const auto& [key, entry] : total) {
        std::int64_t left = entry.second;
        Statement lots(db_, "SELECT expires_on, quantity FROM items WHERE name = ? AND expires_on >= ? AND quantity > 0 ORDER BY expires_on ASC");
        lots.bind(1, entry.first);
        lots.bind(2, date);
        std::vector<std::pair<std::string, std::int64_t>> rows;
        while (lots.step() == SQLITE_ROW) rows.emplace_back(lots.text(0), lots.integer(1));
        for (const auto& [expires_on, quantity] : rows) {
            if (left <= 0) break;
            const std::int64_t take = std::min(left, quantity);
            Statement update(db_, "UPDATE items SET quantity = quantity - ? WHERE name = ? AND expires_on = ?");
            update.bind(1, take);
            update.bind(2, entry.first);
            update.bind(3, expires_on);
            update.step();
            left -= take;
        }
        Statement cleanup(db_, "DELETE FROM items WHERE name = ? AND quantity = 0");
        cleanup.bind(1, entry.first);
        cleanup.step();
        sql::release_unit_if_unused(db_, entry.first);
    }
    tx.commit();
    return {};
}

std::vector<Item> Inventory::by_expiry() const {
    Statement stmt(db_, "SELECT items.name, items.quantity, items.expires_on, "
                        "COALESCE(NULLIF(items.unit,''), ingredient_units.base_unit, '') "
                        "FROM items LEFT JOIN ingredient_units ON ingredient_units.name=items.name "
                        "ORDER BY items.expires_on ASC, items.name ASC");
    std::vector<Item> out;
    int rc;
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 0));
        const auto* expiry = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 2));
        const auto* unit = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 3));
        out.push_back({name ? name : "", sqlite3_column_int64(stmt.get(), 1), expiry ? expiry : "", unit ? unit : ""});
    }
    check(db_, rc, "list items");
    return out;
}

}  // namespace pantry

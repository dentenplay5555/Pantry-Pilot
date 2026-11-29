#pragma once
#include <string_view>
#include <string>
#include <vector>
#include <sqlite3.h>
#include "pantry/domain.hpp"

namespace pantry {

class Inventory {
public:
    explicit Inventory(const std::string& database_path = ":memory:");
    ~Inventory();
    Inventory(const Inventory&) = delete;
    Inventory& operator=(const Inventory&) = delete;

    void upsert(Item item);  // มีวันหมดอายุเดียวต่อวัตถุดิบ
    bool remove(std::string_view name);
    std::vector<Item> by_expiry() const;

private:
    sqlite3* db_ = nullptr;
};

}  // namespace pantry

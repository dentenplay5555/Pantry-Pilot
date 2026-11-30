#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <sqlite3.h>
#include "pantry/domain.hpp"

namespace pantry {

class PriceBook {
public:
    explicit PriceBook(const std::string& database_path = ":memory:");
    ~PriceBook();
    PriceBook(const PriceBook&) = delete;
    PriceBook& operator=(const PriceBook&) = delete;
    bool set_user_price(Price price);  // false ถ้าค่าไม่ถูกต้อง
    bool seed_price(Price price);      // ไม่เขียนทับราคาที่มีอยู่
    std::optional<Price> find(std::string_view name) const;
    std::vector<Price> all() const;

private:
    std::vector<Price> prices_;
    sqlite3* db_ = nullptr;
};

void load_price_seed(const std::string& seed_path, PriceBook& prices);

}  // namespace pantry

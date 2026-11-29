#pragma once
#include <optional>
#include <string_view>
#include <vector>
#include "pantry/domain.hpp"

namespace pantry {

class PriceBook {
public:
    bool set_user_price(Price price);  // false ถ้าค่าไม่ถูกต้อง
    bool seed_price(Price price);      // ไม่เขียนทับราคาที่มีอยู่
    std::optional<Price> find(std::string_view name) const;

private:
    std::vector<Price> prices_;
};

}  // namespace pantry

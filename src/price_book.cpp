#include "pantry/price_book.hpp"
#include <algorithm>

namespace pantry {

static bool valid(const Price& p) { return p.pack_size > 0 && p.satang_per_pack >= 0; }

bool PriceBook::set_user_price(Price price) {
    if (!valid(price)) return false;
    price.confirmed = true;
    std::erase_if(prices_, [&](const Price& p) { return p.name == price.name; });
    prices_.push_back(std::move(price));
    return true;
}

bool PriceBook::seed_price(Price price) {
    if (!valid(price) || find(price.name)) return false;
    price.confirmed = false;
    prices_.push_back(std::move(price));
    return true;
}

std::optional<Price> PriceBook::find(std::string_view name) const {
    auto it = std::ranges::find(prices_, name, &Price::name);
    if (it == prices_.end()) return std::nullopt;
    return *it;
}

}  // namespace pantry

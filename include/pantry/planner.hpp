#pragma once
#include <string>
#include <vector>
#include "pantry/domain.hpp"
#include "pantry/price_book.hpp"

namespace pantry {

struct PlanRequest {
    int meals = 3;
    std::int64_t budget_satang = 0;
    std::string start_date;
};

struct Plan {
    std::vector<std::string> menus;
    std::vector<Ingredient> packs_to_buy;  // quantity = จำนวนแพ็ก
    std::int64_t cost_satang = 0;
    bool feasible = false;
};

// CP-SAT จะ implement interface เดียวกันในสัปดาห์ 2
class Planner {
public:
    virtual ~Planner() = default;
    virtual Plan plan(const PlanRequest&, const std::vector<Item>&,
                      const std::vector<Recipe>&, const PriceBook&) const = 0;
};

class GreedyPlanner : public Planner {
public:
    Plan plan(const PlanRequest&, const std::vector<Item>&,
              const std::vector<Recipe>&, const PriceBook&) const override;
};

}  // namespace pantry

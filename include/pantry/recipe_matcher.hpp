#pragma once
#include <vector>
#include "pantry/domain.hpp"

namespace pantry {

// คืนวัตถุดิบที่ยังขาด (ว่าง = ทำได้เลย) ไม่นับของที่หมดอายุแล้ว
std::vector<Ingredient> missing_for(const Recipe& recipe, const std::vector<Item>& stock);

}  // namespace pantry

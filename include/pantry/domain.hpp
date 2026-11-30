#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pantry {

// ปริมาณเป็นจำนวนเต็มในหน่วยฐาน (g, ml, ชิ้น) ราคาเป็นสตางค์
struct Item {
    std::string name;
    std::int64_t quantity = 0;
    std::string expires_on;  // YYYY-MM-DD
    std::string unit;        // หน่วยฐาน เช่น g, ml, piece
};

struct Price {
    std::string name;
    std::int64_t pack_size = 0;
    std::int64_t satang_per_pack = 0;
    std::string updated_on;
    bool confirmed = false;  // false = ราคาตัวอย่างจาก seed
};

struct Ingredient {
    std::string name;
    std::int64_t quantity = 0;
};

struct Recipe {
    std::string name;
    std::vector<Ingredient> ingredients;
};

}  // namespace pantry

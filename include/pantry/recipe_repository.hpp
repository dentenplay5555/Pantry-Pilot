#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <sqlite3.h>
#include "pantry/domain.hpp"

namespace pantry {

struct SeedImportResult {
    int recipes_added = 0;
    int units_added = 0;
};

// สูตรอาหารและหน่วยฐานของวัตถุดิบใน SQLite (ฐานข้อมูลเป็นแหล่งข้อมูลหลัก)
class RecipeRepository {
public:
    explicit RecipeRepository(const std::string& database_path = ":memory:");
    ~RecipeRepository();
    RecipeRepository(const RecipeRepository&) = delete;
    RecipeRepository& operator=(const RecipeRepository&) = delete;

    // insert-only: สูตรและหน่วยที่มีอยู่แล้วไม่ถูกแก้หรือเขียนทับ
    // ถ้าไฟล์ผิดรูปแบบจะ throw และไม่มีอะไรเปลี่ยนในฐานข้อมูล
    SeedImportResult import_seed(const std::string& seed_json_path);

    std::vector<Recipe> all() const;                    // เรียงตามชื่อสูตร
    std::string unit_of(std::string_view ingredient) const;  // ว่าง = ยังไม่รู้หน่วย

private:
    sqlite3* db_ = nullptr;
};

// อ่านสูตรจากไฟล์ seed โดยไม่แตะฐานข้อมูล (ใช้ใน benchmark)
std::vector<Recipe> read_recipe_file(const std::string& seed_json_path);

}  // namespace pantry

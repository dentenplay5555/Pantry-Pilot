#pragma once
#include <map>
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

    // สร้างสูตรใหม่ หรือแทนที่วัตถุดิบของสูตรที่ชื่อตรงกัน (ไม่สนตัวพิมพ์เล็กใหญ่) คืน true ถ้าสร้างใหม่
    // วัตถุดิบทุกตัวต้องมีหน่วยฐานอยู่แล้ว หรือระบุใน new_units (ชื่อ -> หน่วย) พร้อมกัน
    // หน่วยของวัตถุดิบที่มีหน่วยแล้วเปลี่ยนไม่ได้ ข้อมูลผิดจะ throw std::invalid_argument และไม่มีอะไรเปลี่ยน
    bool upsert_recipe(const Recipe& recipe, const std::map<std::string, std::string>& new_units = {});

    // ลบสูตร คืน false ถ้าไม่มีสูตรนี้ สูตรที่ลบแล้ว seed จะไม่นำกลับมาอีก
    // (สร้างสูตรชื่อเดิมด้วย upsert_recipe จะยกเลิกการห้ามนี้)
    bool remove_recipe(std::string_view name);

    std::vector<Recipe> all() const;                    // เรียงตามชื่อสูตร
    std::string unit_of(std::string_view ingredient) const;  // ว่าง = ยังไม่รู้หน่วย

private:
    sqlite3* db_ = nullptr;
};

// อ่านสูตรจากไฟล์ seed โดยไม่แตะฐานข้อมูล (ใช้ใน benchmark)
std::vector<Recipe> read_recipe_file(const std::string& seed_json_path);

}  // namespace pantry

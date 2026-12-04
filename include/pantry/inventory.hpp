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

    // เพิ่มของเป็น "ล็อต" (ชื่อ + วันหมดอายุ) ล็อตที่ชื่อและวันหมดอายุตรงกันจะบวกปริมาณเข้าด้วยกัน
    // ชื่อเดิมแต่วันหมดอายุต่างกันเป็นคนละล็อต
    void upsert(Item item);
    bool remove(std::string_view name);                                  // ลบทุกล็อตของวัตถุดิบนี้
    bool remove_lot(std::string_view name, std::string_view expires_on);  // ลบล็อตเดียว
    // ใช้ของตามรายการ ณ วัน on_date โดยดึงจากล็อตที่หมดอายุก่อน (ข้ามล็อตที่หมดอายุแล้ว) ลบล็อตที่ใช้หมด
    // ถ้าของไม่พอ จะไม่หักอะไรเลยและคืนรายชื่อวัตถุดิบที่ขาด (ว่าง = สำเร็จ)
    std::vector<std::string> consume(const std::vector<Ingredient>& needs, std::string_view on_date);
    std::vector<Item> by_expiry() const;

private:
    sqlite3* db_ = nullptr;
};

}  // namespace pantry

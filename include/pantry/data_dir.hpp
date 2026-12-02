#pragma once
#include <filesystem>
#include <optional>

namespace pantry {

// หาโฟลเดอร์ที่มี recipes.json และ prices.json ตอนรันโปรแกรม ตามลำดับ:
//   1. $PANTRY_DATA_DIR
//   2. <โฟลเดอร์ของโปรแกรม>/data
//   3. <โฟลเดอร์ของโปรแกรม>/../share/pantry
// ตอนนี้ขั้นตอน 2-3 ใช้ได้บน Linux เท่านั้น แอปบนระบบอื่นต้องส่ง path ของตัวเองให้ core
std::optional<std::filesystem::path> find_data_dir();

}  // namespace pantry

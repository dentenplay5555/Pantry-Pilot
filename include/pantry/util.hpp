#pragma once
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>

namespace pantry {

inline std::string trim(std::string_view s) {
    constexpr std::string_view space = " \t\r\n\f\v";
    const auto first = s.find_first_not_of(space);
    if (first == std::string_view::npos) return {};
    return std::string(s.substr(first, s.find_last_not_of(space) - first + 1));
}

// วันที่ตามเวลาท้องถิ่นของเครื่อง (YYYY-MM-DD)
inline std::string local_today() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char out[11];
    std::strftime(out, sizeof(out), "%Y-%m-%d", &tm);
    return out;
}

// เก็บมูลค่าละเอียดระดับ 1/1000 สตางค์ ก่อนปัดตอนรายงาน
inline constexpr long long kValueScale = 1000;

}  // namespace pantry

#pragma once
#include <charconv>
#include <chrono>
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

// ตรวจรูปแบบ YYYY-MM-DD และว่าเป็นวันที่มีจริง
inline bool valid_date(std::string_view value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') return false;
    int y=0,m=0,d=0;
    auto parse=[](const char* b,const char* e,int& n){ auto [p,ec]=std::from_chars(b,e,n); return ec==std::errc{}&&p==e; };
    if (!parse(value.data(),value.data()+4,y)||!parse(value.data()+5,value.data()+7,m)||!parse(value.data()+8,value.data()+10,d)) return false;
    return std::chrono::year_month_day{std::chrono::year{y},std::chrono::month{static_cast<unsigned>(m)},std::chrono::day{static_cast<unsigned>(d)}}.ok();
}
inline std::string date_after(const std::string& value,int offset) {
    const auto date=std::chrono::year_month_day{std::chrono::year{std::stoi(value.substr(0,4))},
        std::chrono::month{static_cast<unsigned>(std::stoi(value.substr(5,2)))},
        std::chrono::day{static_cast<unsigned>(std::stoi(value.substr(8,2)))}};
    const auto result=std::chrono::year_month_day{std::chrono::sys_days{date}+std::chrono::days{offset}};
    char out[11]; std::snprintf(out,sizeof(out),"%04d-%02u-%02u",int(result.year()),unsigned(result.month()),unsigned(result.day()));
    return out;
}
// เก็บมูลค่าละเอียดระดับ 1/1000 สตางค์ ก่อนปัดตอนรายงาน
inline constexpr long long kValueScale = 1000;

}  // namespace pantry

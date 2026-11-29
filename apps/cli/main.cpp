#include <charconv>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include "pantry/inventory.hpp"

namespace {
long long parse_quantity(const char* value) {
    long long result = 0;
    const std::string text(value);
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (error != std::errc{} || end != text.data() + text.size() || result < 0)
        throw std::runtime_error("quantity must be a non-negative integer");
    return result;
}

bool valid_date(const std::string& value) {
    if (value.size() != 10 || value[4] != '-' || value[7] != '-') return false;
    int year = 0, month = 0, day = 0;
    auto parse = [](const char* begin, const char* end, int& out) {
        const auto [next, error] = std::from_chars(begin, end, out);
        return error == std::errc{} && next == end;
    };
    if (!parse(value.data(), value.data() + 4, year) ||
        !parse(value.data() + 5, value.data() + 7, month) ||
        !parse(value.data() + 8, value.data() + 10, day)) return false;
    using namespace std::chrono;
    const year_month_day date{std::chrono::year{year}, std::chrono::month{static_cast<unsigned>(month)},
                              std::chrono::day{static_cast<unsigned>(day)}};
    return year >= 1 && date.ok();
}

void usage() {
    std::cerr << "Usage: pantry item add <name> <quantity> <YYYY-MM-DD> | list | rm <name>\n";
}
}

int main(int argc, char** argv) {
    try {
        if (argc < 3 || std::string(argv[1]) != "item") {
            usage();
            return 2;
        }
        const std::string action(argv[2]);
        if (action == "add" && argc == 6) {
            if (std::string(argv[3]).find_first_not_of(" \t\r\n\f\v") == std::string::npos)
                throw std::runtime_error("item name must not be empty");
            const auto quantity = parse_quantity(argv[4]);
            if (!valid_date(argv[5])) throw std::runtime_error("expiry date must be a valid YYYY-MM-DD date");
        } else if (action == "list" && argc == 3) {
        } else if (action == "rm" && argc == 4) {
            if (std::string(argv[3]).find_first_not_of(" \t\r\n\f\v") == std::string::npos)
                throw std::runtime_error("item name must not be empty");
        } else {
            usage();
            return 2;
        }

        const char* configured_path = std::getenv("PANTRY_DB");
        const std::string database_path = configured_path ? configured_path : "pantry.db";
        pantry::Inventory inventory(database_path);
        if (action == "add" && argc == 6) {
            inventory.upsert({argv[3], parse_quantity(argv[4]), argv[5]});
            std::cout << "Saved " << argv[3] << '\n';
        } else if (action == "list" && argc == 3) {
            for (const auto& item : inventory.by_expiry())
                std::cout << item.name << '\t' << item.quantity << '\t' << item.expires_on << '\n';
        } else if (action == "rm" && argc == 4) {
            if (inventory.remove(argv[3])) std::cout << "Removed " << argv[3] << '\n';
            else std::cout << "Not found: " << argv[3] << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}

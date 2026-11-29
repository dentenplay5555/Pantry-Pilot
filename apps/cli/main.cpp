#include <iostream>
#include <charconv>
#include <cstdlib>
#include <filesystem>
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
}

int main(int argc, char** argv) {
    try {
        const char* configured_path = std::getenv("PANTRY_DB");
        const std::string database_path = configured_path ? configured_path : "pantry.db";
        pantry::Inventory inventory(database_path);
        if (argc < 3 || std::string(argv[1]) != "item") {
            std::cerr << "Usage: pantry item add <name> <quantity> <YYYY-MM-DD> | list | rm <name>\n";
            return 2;
        }
        const std::string action(argv[2]);
        if (action == "add" && argc == 6) {
            inventory.upsert({argv[3], parse_quantity(argv[4]), argv[5]});
            std::cout << "Saved " << argv[3] << '\n';
        } else if (action == "list" && argc == 3) {
            for (const auto& item : inventory.by_expiry())
                std::cout << item.name << '\t' << item.quantity << '\t' << item.expires_on << '\n';
        } else if (action == "rm" && argc == 4) {
            if (inventory.remove(argv[3])) std::cout << "Removed " << argv[3] << '\n';
            else std::cout << "Not found: " << argv[3] << '\n';
        } else {
            std::cerr << "Usage: pantry item add <name> <quantity> <YYYY-MM-DD> | list | rm <name>\n";
            return 2;
        }
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}

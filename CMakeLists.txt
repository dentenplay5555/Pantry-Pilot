cmake_minimum_required(VERSION 3.25)
project(PantryPilot LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SQLite3 REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(Catch2 3 REQUIRED)

add_library(pantry_core src/inventory.cpp src/price_book.cpp src/recipe_matcher.cpp src/greedy_planner.cpp)
target_include_directories(pantry_core PUBLIC include)
target_link_libraries(pantry_core PUBLIC SQLite::SQLite3 nlohmann_json::nlohmann_json)

add_executable(pantry apps/cli/main.cpp)
target_link_libraries(pantry PRIVATE pantry_core)

enable_testing()
add_executable(pantry_tests tests/inventory_test.cpp)
target_link_libraries(pantry_tests PRIVATE pantry_core Catch2::Catch2WithMain)
add_test(NAME pantry_tests COMMAND pantry_tests)

cmake_minimum_required(VERSION 3.25)
project(PantryPilot LANGUAGES CXX)
if(POLICY CMP0144)
    cmake_policy(SET CMP0144 NEW)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SQLite3 REQUIRED)
if(NOT TARGET SQLite3::SQLite3)  # CMake < 4.3
    add_library(SQLite3::SQLite3 ALIAS SQLite::SQLite3)
endif()
find_package(nlohmann_json REQUIRED)
find_package(Catch2 3 REQUIRED)
set(ORTOOLS_ROOT "" CACHE PATH "Prefix of the official OR-Tools C++ distribution")
if(ORTOOLS_ROOT)
    list(PREPEND CMAKE_PREFIX_PATH "${ORTOOLS_ROOT}")
endif()
find_package(ortools CONFIG QUIET)

add_library(pantry_core src/inventory.cpp src/price_book.cpp src/recipe_matcher.cpp src/recipe_repository.cpp src/data_dir.cpp
            src/greedy_planner.cpp src/cp_sat_planner.cpp)
target_include_directories(pantry_core PUBLIC include PRIVATE src)
target_link_libraries(pantry_core PUBLIC SQLite3::SQLite3 nlohmann_json::nlohmann_json)
if(ortools_FOUND)
    target_link_libraries(pantry_core PUBLIC ortools::ortools)
    target_compile_definitions(pantry_core PRIVATE PANTRY_WITH_ORTOOLS=1)
    message(STATUS "OR-Tools found: CP-SAT planner enabled")
else()
    message(STATUS "OR-Tools not found: CP-SAT planner will report unavailable")
endif()

add_executable(pantry apps/cli/main.cpp)
target_link_libraries(pantry PRIVATE pantry_core)

# seed data อยู่ข้างโปรแกรม (<exe>/data) และติดตั้งไปที่ <prefix>/share/pantry
add_custom_target(pantry_data ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/data $<TARGET_FILE_DIR:pantry>/data
    COMMENT "Copying seed data next to the executable")
add_dependencies(pantry pantry_data)
install(TARGETS pantry RUNTIME DESTINATION bin)
install(DIRECTORY data/ DESTINATION share/pantry)

enable_testing()

option(PANTRY_BUILD_GUI "Build the Qt/QML GUI when Qt 6 is available" ON)
if(PANTRY_BUILD_GUI)
    add_subdirectory(apps/gui)
endif()

add_executable(pantry_tests tests/inventory_test.cpp)
target_link_libraries(pantry_tests PRIVATE pantry_core Catch2::Catch2WithMain)
target_compile_definitions(pantry_tests PRIVATE PANTRY_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME pantry_tests COMMAND pantry_tests)

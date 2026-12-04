# PantryPilot

PantryPilot is a C++20 command-line pantry and meal planner. SQLite is the source of truth for inventory, prices, and recipes. JSON files seed recipes and example prices; imports are insert-only, so opening the app never replaces user-edited data.

## Build

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Dependencies: CMake 3.25+, a C++20 compiler, SQLite, nlohmann/json, and Catch2 v3. To enable CP-SAT, install the official OR-Tools C++ binary and configure with `-DORTOOLS_ROOT=/path/to/or-tools`. CMake detects `ortools::ortools`; without it, inventory, recipe matching, Greedy planning, and benchmarks still build, while `plan cpsat` reports that the solver is unavailable.

Google's Linux binary guide lists Fedora 41 as its current Fedora build and only provides x86_64 archives. The Fedora 41 x86_64 binary was successfully built and run on this Fedora 44 x86_64 machine. See the [official installation guide](https://developers.google.com/optimization/install/cpp/binary_linux).

## Seed data

`data/recipes.json` and `data/prices.json` are found at run time, not compiled in. The CLI looks in `$PANTRY_DATA_DIR`, then `<executable folder>/data` (the build copies it there), then `<executable folder>/../share/pantry` (`cmake --install` puts it there). If none exists the CLI warns and keeps using the database. Imports are insert-only per recipe: a recipe or unit already in the database is never changed, so edits survive upgrades. A malformed seed file is rejected as a whole.

## Commands

```sh
./build/pantry item add egg 6 2026-12-01
./build/pantry item add saffron 5 2026-12-01 g
./build/pantry item list
./build/pantry item rm egg 2026-12-01   # ลบล็อตเดียว (ไม่ใส่วันที่ = ลบทุกล็อตของ egg)

./build/pantry price list
./build/pantry price set egg 10 7200

./build/pantry recipe list
./build/pantry recipe available

./build/pantry plan greedy 3 30000 2026-12-01
./build/pantry plan cpsat 3 30000 2026-12-01
./build/pantry benchmark
```

Stock is kept as lots (ingredient + expiry date): adding the same ingredient with a different expiry date creates a new lot, while the same date adds to the existing lot. Planners use the earliest-expiring lot first. Quantities use integer base units. Seed units are explicit: eggs and bread use pieces, solids use grams, and liquids use milliliters. Custom ingredients need the unit as the final `item add` argument. The unit is saved with the ingredient and cannot later be changed. Price pack sizes use that same base unit. Prices are integer satang per pack. `price set` records the current date and marks the price as user-confirmed. Unconfirmed seed values are labeled in `price list`; the planner can use them as estimates. Ingredients without a price can be used from stock but cannot be purchased.

The planner uses one fixed serving size, one inventory expiry date per ingredient, consecutive daily meals, and no more than two uses of a recipe. Greedy picks the meal that consumes the most value from stock expiring during the requested window, then breaks ties by additional purchase cost. CP-SAT minimizes `C/B + W/W0` with integer cross-multiplication (`alpha = beta = 1`), omitting terms with zero denominators. It uses minimum pack count as a tie-breaker after the stated objective. `C` is purchase cost; `W` is the estimated value of inventory expiring during the plan that remains unused; `W0` is the estimated value of that expiring inventory. Newly purchased packs do not expire during the plan.

`benchmark` runs five fixed scenarios and prints feasibility, cost, unused expiring-stock value, scaled objective, and runtime for each available planner. The default database is `pantry.db` in the working directory. Set `PANTRY_DB=/path/to/pantry.db` to select another file.

## Editing recipes

    pantry recipe add "ขนมปังปิ้ง" bread=2 butter=10:g   # สร้างหรือแทนที่วัตถุดิบทั้งหมดของสูตร
    pantry recipe rm "ขนมปังปิ้ง"

วัตถุดิบที่ยังไม่มีหน่วยฐานต้องใส่ `:หน่วย` ตอนเพิ่มครั้งแรก หน่วยของวัตถุดิบที่มีหน่วยอยู่แล้วเปลี่ยนไม่ได้ สูตรที่ลบแล้ว seed จะไม่นำกลับมา ส่วน GUI เรียก `RecipeRepository::upsert_recipe` / `remove_recipe` ได้โดยตรง

## GUI (Qt 6 / QML)

หน้าจอใช้ Qt Quick Controls (Material) ตัวเดียวกันทั้งเดสก์ท็อปและ Android ครอบ core เดิมผ่าน `PantryBackend`
(ของในครัว, ราคา, สูตรอาหาร, วางแผนมื้อ) ข้อมูล seed ฝังอยู่ในโปรแกรม (qrc) และนำเข้าแบบ insert-only เหมือน CLI

```bash
sudo apt install qt6-base-dev qt6-declarative-dev qt6-tools-dev   # Fedora: qt6-qtbase-devel qt6-qtdeclarative-devel
cmake -S . -B build && cmake --build build -j
./build/apps/gui/pantry_gui            # ฐานข้อมูลอยู่ในโฟลเดอร์ข้อมูลแอป หรือกำหนดด้วย PANTRY_DB
QT_QPA_PLATFORM=offscreen ctest --test-dir build
PANTRY_SCREENSHOT_DIR=shots QT_QPA_PLATFORM=offscreen ./build/apps/gui/pantry_gui   # บันทึกภาพทุกแท็บ
```

ถ้าไม่พบ Qt 6 จะข้าม GUI อัตโนมัติ (`-DPANTRY_BUILD_GUI=OFF` เพื่อปิดเอง) การวางแผนรันใน thread แยก
ตัว CP-SAT ใช้ได้เมื่อ build ด้วย OR-Tools เท่านั้น (Android ใช้ Greedy)

### ทำอาหาร / ซื้อของ / ส่งไป Google Sheet

- **ทำแล้ว** (หน้าสูตรและหน้าวางแผน): หักวัตถุดิบจากสต็อกของวันนี้ ใช้ล็อตที่หมดอายุก่อน ถ้าของไม่พอจะไม่หักอะไรเลย
- **ซื้อแล้ว** (รายการซื้อในหน้าวางแผน): เพิ่มของที่ซื้อเข้าสต็อกเป็นล็อตใหม่ โดยกรอกวันหมดอายุ
- **คัดลอกเป็นตาราง / ส่งไป Google Sheet**: ดูวิธีตั้งค่า Apps Script ที่ [apps/sheets/README.md](apps/sheets/README.md)

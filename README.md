# PantryPilot

    cmake -S . -B build && cmake --build build && ctest --test-dir build

Fedora: sudo dnf install gcc-c++ cmake sqlite-devel json-devel catch-devel

ใช้ได้แล้ว: Inventory ผ่าน SQLite, PriceBook ในหน่วยความจำ, และคำสั่ง `item add | list | rm`
ยังเป็น TODO: บันทึก PriceBook ลง SQLite, อ่าน seed, จับคู่เมนู, Greedy, วางแผนด้วย CP-SAT

คำสั่งคลังของ:

```sh
./build/pantry item add egg 6 2026-12-01
./build/pantry item list
./build/pantry item rm egg
```

CLI ใช้ `pantry.db` ในโฟลเดอร์ปัจจุบัน หรือกำหนดไฟล์ฐานข้อมูลด้วย `PANTRY_DB=/path/to/pantry.db`.
เมื่อเปิดฐานข้อมูลเดิม ตาราง `items` จะถูก migrate ให้บังคับชื่อไม่แยกตัวพิมพ์เล็กใหญ่และจำนวนต้องไม่ติดลบ โดยเก็บข้อมูลเดิมที่ถูกต้องไว้.

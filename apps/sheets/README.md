# Google Sheets sync

The browser and Qt apps can append a meal plan to a `PantryPilot` tab through the Apps Script endpoint in [`Code.gs`](./Code.gs).

## Setup

1. Create a Google spreadsheet and open **Extensions → Apps Script**.
2. Replace the editor contents with `Code.gs` and save.
3. Choose **Deploy → New deployment**, select **Web app**, set **Execute as** to your account, and set access to **Anyone** so the apps can submit a plan without an OAuth sign-in flow.
4. Deploy and authorize the script, then copy the web app URL ending in `/exec`.
5. Paste that URL into **Sheet settings** in the browser app or the sheet URL setting in the Qt app. Generate a plan and choose **Send to Google Sheets**.

The script creates a `PantryPilot` tab if needed and appends the date, planner, menus, shopping list, total, and budget. Anyone with the deployment URL can submit rows to the spreadsheet, so keep the URL private. A private, authenticated integration would require adding Google OAuth.

## ตั้งค่าแอปภาษาไทย

1. สร้าง Google Sheet แล้วเปิดเมนู **ส่วนขยาย → Apps Script**
2. วางโค้ดจาก `Code.gs` แทนของเดิม แล้วบันทึก
3. เลือก **Deploy → New deployment** ประเภท **Web app** และตั้ง **Execute as** เป็นบัญชีของคุณ
4. ตั้งสิทธิ์เป็น **Anyone** เพื่อให้แอปส่งข้อมูลได้โดยไม่ต้องลงชื่อเข้าใช้ OAuth จากนั้นอนุญาตสิทธิ์และคัดลอก URL ที่ลงท้ายด้วย `/exec`
5. วาง URL ใน **Sheet settings** ของเว็บแอป หรือการตั้งค่า URL ของแอป Qt แล้วเลือกส่งแผนไป Google Sheets

ผู้ที่มี URL สามารถเพิ่มแถวในชีตได้ อย่าเผยแพร่ URL นี้ หากแก้โค้ด Apps Script ให้ Deploy เป็นเวอร์ชันใหม่

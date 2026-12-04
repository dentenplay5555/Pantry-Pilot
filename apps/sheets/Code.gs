// Google Apps Script: รับแผนจากแอป PantryPilot แล้วต่อท้ายลงชีตชื่อ "PantryPilot"
// วิธีติดตั้งดู README.md ในโฟลเดอร์นี้
function doPost(e) {
  try {
    var plan = JSON.parse(e.postData.contents);
    var ss = SpreadsheetApp.getActiveSpreadsheet();
    var sheet = ss.getSheetByName('PantryPilot') || ss.insertSheet('PantryPilot');
    var rows = [];
    rows.push(['บันทึกเมื่อ', new Date(), 'เริ่ม', plan.startDate || '', 'วิธี', plan.method || '']);
    rows.push(['วัน', 'เมนู']);
    (plan.menus || []).forEach(function (menu, i) { rows.push([i + 1, menu]); });
    rows.push(['วัตถุดิบ', 'แพ็ก', 'ขนาดแพ็ก', 'หน่วย', 'ราคา/แพ็ก (บาท)', 'รวม (บาท)']);
    (plan.buy || []).forEach(function (b) {
      rows.push([b.name, b.packs, b.packSize, b.unit || '', b.packBaht, b.packs * b.packBaht]);
    });
    rows.push(['รวม', '', '', '', '', plan.total]);
    rows.push(['งบ', '', '', '', '', plan.budgetBaht]);
    rows.push(['']);
    var width = 6;
    var padded = rows.map(function (r) { while (r.length < width) r.push(''); return r.slice(0, width); });
    sheet.getRange(sheet.getLastRow() + 1, 1, padded.length, width).setValues(padded);
    return json({ ok: true, rows: padded.length });
  } catch (err) {
    return json({ ok: false, error: String(err) });
  }
}

function json(obj) {
  return ContentService.createTextOutput(JSON.stringify(obj)).setMimeType(ContentService.MimeType.JSON);
}

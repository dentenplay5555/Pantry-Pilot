// Google Apps Script endpoint shared by the PantryPilot browser and Qt apps.
// Add meal plans to a sheet named "PantryPilot" in the bound spreadsheet.
function doPost(e) {
  try {
    var plan = JSON.parse(e.postData.contents);
    var spreadsheet = SpreadsheetApp.getActiveSpreadsheet();
    var sheet = spreadsheet.getSheetByName('PantryPilot') || spreadsheet.insertSheet('PantryPilot');
    var rows = [
      ['บันทึกเมื่อ / Saved', new Date(), 'เริ่ม / Start', plan.startDate || '', 'วิธี / Planner', plan.method || ''],
      ['วัน / Meal', 'เมนู / Recipe']
    ];

    (plan.menus || []).forEach(function (menu, index) {
      rows.push([index + 1, menu]);
    });

    rows.push(['วัตถุดิบ / Ingredient', 'แพ็ก / Packs', 'ขนาดแพ็ก / Pack size', 'หน่วย / Unit', 'ราคา/แพ็ก (บาท) / Price per pack (baht)', 'รวม / Total (baht)']);
    (plan.buy || []).forEach(function (item) {
      rows.push([item.name, item.packs, item.packSize, item.unit || '', item.packBaht, item.packs * item.packBaht]);
    });
    rows.push(['รวม / Total', '', '', '', '', plan.total]);
    rows.push(['งบ / Budget', '', '', '', '', plan.budgetBaht]);
    rows.push(['']);

    var width = 6;
    var padded = rows.map(function (row) {
      while (row.length < width) row.push('');
      return row.slice(0, width);
    });
    sheet.getRange(sheet.getLastRow() + 1, 1, padded.length, width).setValues(padded);
    return json({ ok: true, rows: padded.length });
  } catch (error) {
    return json({ ok: false, error: String(error) });
  }
}

function json(value) {
  return ContentService.createTextOutput(JSON.stringify(value)).setMimeType(ContentService.MimeType.JSON);
}

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Page {
    id: page
    property var result: null
    property var bought: ({})
    property var pendingBuy: null
    function askBuy(item) {
        pendingBuy = item
        buyDate.text = backend.dateAfter(7)
        buyDialog.open()
    }
    Connections {
        target: backend
        function onPlanFinished(r) { page.result = r; page.bought = ({}) }
    }
    Flickable {
        anchors.fill: parent
        anchors.margins: 12
        contentHeight: column.height + 24
        clip: true
        ColumnLayout {
            id: column
            width: parent.width
            spacing: 10
            Card {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    ComboBox {
                        id: method
                        objectName: "planMethod"
                        Layout.fillWidth: true
                        model: backend.cpsatAvailable ? ["Greedy (เร็ว)", "CP-SAT (เหมาะสุด)"] : ["Greedy (เร็ว)"]
                    }
                    RowLayout {
                        Label { text: "จำนวนวัน"; Layout.fillWidth: true }
                        SpinBox { id: days; objectName: "planDays"; from: 3; to: 7; value: 3 }
                    }
                    RowLayout {
                        Label { text: "งบ (บาท)"; Layout.fillWidth: true }
                        SpinBox { id: budget; objectName: "planBudget"; from: 0; to: 100000; stepSize: 50; value: 300; editable: true }
                    }
                    TextField { id: start; objectName: "planStart"; Layout.fillWidth: true; text: backend.today; placeholderText: "วันเริ่ม YYYY-MM-DD" }
                    Button {
                        objectName: "planButton"
                        Layout.fillWidth: true
                        highlighted: true
                        Material.elevation: 0
                        enabled: !backend.planning
                        text: backend.planning ? "กำลังคำนวณ..." : "วางแผน"
                        onClicked: backend.runPlan(method.currentIndex === 1 ? "cpsat" : "greedy", days.value, budget.value, start.text)
                    }
                }
            }
            BusyIndicator { visible: backend.planning; running: visible; Layout.alignment: Qt.AlignHCenter }
            Card {
                objectName: "planResult"
                Layout.fillWidth: true
                visible: page.result !== null
                ColumnLayout {
                    Layout.fillWidth: true
                    Label {
                        visible: page.result && !page.result.feasible
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: "#B3261E"
                        text: "ไม่พบแผนที่อยู่ในงบนี้ ลองเพิ่มงบ ลดจำนวนวัน หรือตั้งราคาวัตถุดิบที่ขาด"
                    }
                    Repeater {
                        model: page.result && page.result.feasible ? page.result.menus : []
                        RowLayout {
                            Layout.fillWidth: true
                            Label { Layout.fillWidth: true; text: "วันที่ " + (index + 1) + ": " + modelData; font.pixelSize: 16; wrapMode: Text.Wrap }
                            ToolButton { text: "ทำแล้ว"; objectName: "cookButton" + index; onClicked: backend.cookRecipe(modelData) }
                        }
                    }
                    Label {
                        visible: page.result && page.result.feasible
                        text: "ต้องซื้อ"
                        font.bold: true
                        topPadding: 8
                    }
                    Label {
                        visible: page.result && page.result.feasible && page.result.buy.length === 0
                        text: "ไม่ต้องซื้ออะไร"
                    }
                    Repeater {
                        model: page.result && page.result.feasible ? page.result.buy : []
                        RowLayout {
                            Layout.fillWidth: true
                            Label {
                                text: modelData.name + " × " + modelData.packs + " แพ็ก (" + modelData.packSize + "/แพ็ก, "
                                      + modelData.packBaht.toFixed(2) + " บาท)"
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                                opacity: page.bought[modelData.name] ? 0.5 : 1
                            }
                            ToolButton {
                                text: page.bought[modelData.name] ? "ซื้อแล้ว ✓" : "ซื้อแล้ว"
                                enabled: !page.bought[modelData.name]
                                onClicked: page.askBuy(modelData)
                            }
                        }
                    }
                    Label {
                        visible: page.result && page.result.feasible
                        font.bold: true
                        topPadding: 8
                        text: page.result ? "รวมประมาณ " + page.result.costBaht.toFixed(2) + " บาท (งบ " + page.result.budgetBaht.toFixed(2) + ")" : ""
                    }
                    Label {
                        visible: page.result && page.result.feasible
                        opacity: 0.75
                        text: page.result ? "มูลค่าของใกล้หมดอายุที่เหลือไม่ได้ใช้ " + page.result.wasteBaht.toFixed(2) + " บาท" : ""
                    }
                    RowLayout {
                        visible: page.result && page.result.feasible
                        Layout.fillWidth: true
                        Button {
                            Layout.fillWidth: true
                            text: "คัดลอกเป็นตาราง"
                            objectName: "copyTableButton"
                            Material.elevation: 0
                            onClicked: backend.copyText(backend.planToTsv(page.result))
                        }
                        Button {
                            Layout.fillWidth: true
                            text: "ส่งไป Google Sheet"
                            objectName: "sheetButton"
                            highlighted: true
                            Material.elevation: 0
                            onClicked: backend.sheetUrl === "" ? sheetDialog.open() : backend.syncToSheet(page.result)
                        }
                        ToolButton { text: "⚙"; objectName: "sheetSettingsButton"; onClicked: sheetDialog.open() }
                    }
                    Label {
                        visible: page.result && page.result.unpriced.length > 0
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: "#C77700"
                        text: page.result ? "ยังไม่มีราคา: " + page.result.unpriced.join(", ") + " (ไม่นับในยอด)" : ""
                    }
                }
            }
        }
    }
    Dialog {
        id: buyDialog
        title: page.pendingBuy ? "ซื้อ " + page.pendingBuy.name + " × " + page.pendingBuy.packs + " แพ็ก" : ""
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(parent.width - 32, 380)
        standardButtons: Dialog.Ok | Dialog.Cancel
        ColumnLayout {
            width: parent.width
            Label { text: "วันหมดอายุของที่ซื้อมา"; Layout.fillWidth: true }
            TextField { id: buyDate; objectName: "buyDate"; Layout.fillWidth: true; placeholderText: "YYYY-MM-DD" }
        }
        onAccepted: {
            const it = page.pendingBuy
            if (it && backend.buyPacks(it.name, it.packs, it.packSize, buyDate.text)) {
                const b = page.bought; b[it.name] = true; page.bought = b
            }
        }
    }
    Dialog {
        id: sheetDialog
        title: "ลิงก์ Google Sheet"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(parent.width - 32, 380)
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAboutToShow: sheetField.text = backend.sheetUrl
        ColumnLayout {
            width: parent.width
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 13
                text: "วางลิงก์ Web app ของ Apps Script (https://script.google.com/macros/s/.../exec) ดูวิธีทำที่ apps/sheets/README.md"
            }
            TextField { id: sheetField; objectName: "sheetUrlField"; Layout.fillWidth: true; placeholderText: "https://script.google.com/macros/s/.../exec" }
        }
        onAccepted: backend.sheetUrl = sheetField.text
    }
}

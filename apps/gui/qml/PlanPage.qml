import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

Page {
    id: page
    property var result: null
    Connections {
        target: backend
        function onPlanFinished(r) { page.result = r }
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
                        Label { text: "วันที่ " + (index + 1) + ": " + modelData; font.pixelSize: 16 }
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
                        Label {
                            text: modelData.name + " × " + modelData.packs + " แพ็ก (" + modelData.packSize + "/แพ็ก, "
                                  + modelData.packBaht.toFixed(2) + " บาท)"
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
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
}

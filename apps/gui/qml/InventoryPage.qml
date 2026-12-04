import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Page {
    id: page
    ListView {
        id: list
        objectName: "inventoryList"
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8
        clip: true
        model: backend.inventory
        bottomMargin: 80
        delegate: Card {
            width: list.width
            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    Label { Layout.fillWidth: true; text: modelData.name; font.pixelSize: 17; font.bold: true }
                    Label { Layout.fillWidth: true; text: modelData.quantity + " " + modelData.unit; opacity: 0.7 }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.expired ? "หมดอายุแล้ว (" + modelData.expiresOn + ")"
                            : modelData.daysLeft === 0 ? "หมดอายุวันนี้"
                            : "เหลือ " + modelData.daysLeft + " วัน (" + modelData.expiresOn + ")"
                        color: modelData.expired ? "#B3261E" : modelData.daysLeft <= 2 ? "#C77700" : "#2E7D32"
                    }
                }
                ToolButton {
                    text: "ลบ"
                    onClicked: backend.removeItem(modelData.name, modelData.expiresOn)
                }
            }
        }
        Label {
            anchors.centerIn: parent
            visible: list.count === 0
            text: "ยังไม่มีของ กด + เพื่อเพิ่ม"
            opacity: 0.6
        }
    }
    RoundButton {
        objectName: "addItemButton"
        text: "+"
        width: 56
        height: 56
        contentItem: Label { text: "+"; font.pixelSize: 26; color: "white"; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
        highlighted: true
        Material.accent: "#2E7D32"
        Material.foreground: "white"
        Material.elevation: 0
        anchors { right: parent.right; bottom: parent.bottom; margins: 16 }
        onClicked: { nameField.text = ""; qtyField.text = ""; dateField.text = backend.today; unitField.text = ""; dialog.open() }
    }
    Dialog {
        id: dialog
        title: "เพิ่มของ"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(parent.width - 32, 380)
        standardButtons: Dialog.Ok | Dialog.Cancel
        ColumnLayout {
            width: parent.width
            TextField { id: nameField; objectName: "itemName"; Layout.fillWidth: true; placeholderText: "ชื่อวัตถุดิบ (เช่น egg)" }
            TextField { id: qtyField; objectName: "itemQty"; Layout.fillWidth: true; placeholderText: "ปริมาณ (จำนวนเต็ม)"; inputMethodHints: Qt.ImhDigitsOnly }
            TextField { id: dateField; objectName: "itemDate"; Layout.fillWidth: true; placeholderText: "วันหมดอายุ YYYY-MM-DD" }
            TextField { id: unitField; objectName: "itemUnit"; Layout.fillWidth: true; placeholderText: "หน่วย g/ml/piece (เว้นว่างถ้ารู้หน่วยแล้ว)" }
        }
        onAccepted: backend.addItem(nameField.text, parseInt(qtyField.text) || 0, dateField.text, unitField.text)
    }
}

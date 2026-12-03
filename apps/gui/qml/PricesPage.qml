import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Page {
    id: page
    function openDialog(name, size, baht) {
        pName.text = name; pSize.text = size; pBaht.text = baht; dialog.open()
    }
    ListView {
        id: list
        objectName: "priceList"
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8
        clip: true
        bottomMargin: 80
        model: backend.prices
        delegate: Card {
            width: list.width
            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    Label { Layout.fillWidth: true; text: modelData.name; font.pixelSize: 17; font.bold: true }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.packSize + " " + modelData.unit + " / แพ็ก = " + modelData.baht.toFixed(2) + " บาท"
                        opacity: 0.8
                    }
                    Label {
                        Layout.fillWidth: true
                        text: modelData.confirmed ? "ราคาของคุณ (อัปเดต " + modelData.updatedOn + ")"
                                                  : "ราคาตัวอย่าง — กดแก้เป็นราคาจริง"
                        color: modelData.confirmed ? "#2E7D32" : "#C77700"
                        font.pixelSize: 13
                    }
                }
                ToolButton {
                    text: "แก้"
                    onClicked: page.openDialog(modelData.name, modelData.packSize, modelData.baht.toFixed(2))
                }
            }
        }
    }
    RoundButton {
        objectName: "addPriceButton"
        text: "+"
        width: 56
        height: 56
        contentItem: Label { text: "+"; font.pixelSize: 26; color: "white"; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
        highlighted: true
        Material.accent: "#2E7D32"
        Material.foreground: "white"
        Material.elevation: 0
        anchors { right: parent.right; bottom: parent.bottom; margins: 16 }
        onClicked: page.openDialog("", "", "")
    }
    Dialog {
        id: dialog
        title: "ตั้งราคา"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(parent.width - 32, 380)
        standardButtons: Dialog.Ok | Dialog.Cancel
        ColumnLayout {
            width: parent.width
            TextField { id: pName; objectName: "priceName"; Layout.fillWidth: true; placeholderText: "ชื่อวัตถุดิบ" }
            TextField { id: pSize; objectName: "priceSize"; Layout.fillWidth: true; placeholderText: "ขนาดแพ็ก (หน่วยฐาน)"; inputMethodHints: Qt.ImhDigitsOnly }
            TextField { id: pBaht; objectName: "priceBaht"; Layout.fillWidth: true; placeholderText: "ราคาต่อแพ็ก (บาท)"; inputMethodHints: Qt.ImhFormattedNumbersOnly }
        }
        onAccepted: backend.setPrice(pName.text, parseInt(pSize.text) || 0, parseFloat(pBaht.text))
    }
}

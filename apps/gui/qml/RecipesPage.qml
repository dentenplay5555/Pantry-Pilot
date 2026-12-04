import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Page {
    id: page
    ListView {
        id: list
        objectName: "recipeList"
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8
        clip: true
        bottomMargin: 80
        model: backend.recipes
        delegate: Card {
            width: list.width
            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    RowLayout {
                        Label { text: modelData.name; font.pixelSize: 17; font.bold: true }
                        Label {
                            visible: modelData.available
                            text: "ทำได้เลย"
                            color: "white"
                            leftPadding: 8; rightPadding: 8
                            background: Rectangle { radius: 8; color: "#2E7D32" }
                        }
                    }
                    Label { Layout.fillWidth: true; text: modelData.text; wrapMode: Text.Wrap; opacity: 0.75 }
                }
                ToolButton { visible: modelData.available; text: "ทำแล้ว"; onClicked: backend.cookRecipe(modelData.name) }
                ToolButton {
                    text: "แก้"
                    onClicked: { rName.text = modelData.name; rText.text = modelData.editText; dialog.open() }
                }
                ToolButton { text: "ลบ"; onClicked: backend.removeRecipe(modelData.name) }
            }
        }
    }
    RoundButton {
        objectName: "addRecipeButton"
        text: "+"
        width: 56
        height: 56
        contentItem: Label { text: "+"; font.pixelSize: 26; color: "white"; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
        highlighted: true
        Material.accent: "#2E7D32"
        Material.foreground: "white"
        Material.elevation: 0
        anchors { right: parent.right; bottom: parent.bottom; margins: 16 }
        onClicked: { rName.text = ""; rText.text = ""; dialog.open() }
    }
    Dialog {
        id: dialog
        title: "สูตรอาหาร"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(parent.width - 32, 380)
        standardButtons: Dialog.Ok | Dialog.Cancel
        ColumnLayout {
            width: parent.width
            TextField { id: rName; objectName: "recipeName"; Layout.fillWidth: true; placeholderText: "ชื่อเมนู" }
            TextArea {
                id: rText
                objectName: "recipeIngredients"
                Layout.fillWidth: true
                Layout.preferredHeight: 110
                placeholderText: "วัตถุดิบ เช่น egg=2, oil=10 (วัตถุดิบใหม่ใส่หน่วย: salt=5:g)"
                wrapMode: Text.Wrap
            }
        }
        onAccepted: backend.saveRecipe(rName.text, rText.text)
    }
}

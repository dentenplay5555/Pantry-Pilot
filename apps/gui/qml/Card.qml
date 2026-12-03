import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

// การ์ดพื้นฐานของรายการ ใช้ซ้ำทุกหน้า
Pane {
    id: root
    default property alias content: body.data
    Material.elevation: 1
    padding: 12
    background: Rectangle {
        radius: 12
        color: Material.dialogColor
        border.color: Qt.rgba(0, 0, 0, 0.08)
    }
    contentItem: Item {
        implicitHeight: body.implicitHeight
        ColumnLayout {
            id: body
            width: parent.width
            spacing: 4
        }
    }
}

import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 420
    height: 820
    visible: true
    title: "PantryPilot"
    Material.theme: Material.Light
    Material.accent: Material.Green
    Material.primary: Material.Green

    header: ToolBar {
        background: Rectangle { color: "#2E7D32" }
        Label {
            anchors.centerIn: parent
            text: ["ของในครัว", "ราคา", "สูตรอาหาร", "วางแผนมื้อ"][tabs.currentIndex]
            font.pixelSize: 20
            font.bold: true
            color: "white"
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabs.currentIndex
        InventoryPage {}
        PricesPage {}
        RecipesPage {}
        PlanPage {}
    }

    footer: TabBar {
        id: tabs
        objectName: "tabs"
        TabButton { text: "ของ"; objectName: "tabInventory" }
        TabButton { text: "ราคา"; objectName: "tabPrices" }
        TabButton { text: "สูตร"; objectName: "tabRecipes" }
        TabButton { text: "วางแผน"; objectName: "tabPlan" }
    }

    // แจ้งข้อผิดพลาดจาก backend แบบข้อความลอย
    Popup {
        id: toast
        property string message
        x: (parent.width - width) / 2
        y: parent.height - height - 90
        width: Math.min(parent.width - 32, 380)
        padding: 14
        closePolicy: Popup.NoAutoClose
        background: Rectangle { radius: 10; color: "#B3261E" }
        Label { width: parent.width; text: toast.message; color: "white"; wrapMode: Text.Wrap }
        Timer { id: toastTimer; interval: 4000; onTriggered: toast.close() }
        onOpened: toastTimer.restart()
    }
    Connections {
        target: backend
        function onErrorOccurred(message) { toast.message = message; toast.open() }
    }
}

import QtQuick
import QtQuick.Layouts
import Solara

/** 顶栏：只显示应用名 + 右侧（搜索、汉堡=设置子页，汉堡在最右） */
Item {
    id: bar
    /* topPad：状态栏高度（沉浸模式下顶栏需要避开系统状态栏图标） */
    property real topPad: 0
    height: 54 + topPad

    signal searchClicked()
    signal menuClicked()

    Rectangle {
        anchors.fill: parent
        color: Theme.glassPanel
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: Theme.glassSheen
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.topMargin: bar.topPad
        anchors.leftMargin: Theme.pad
        anchors.rightMargin: 8
        spacing: 6

        Text {
            text: "飞雪音乐"
            color: Theme.text
            font.pixelSize: 20
            font.bold: true
            font.letterSpacing: 1.0
        }

        Item { Layout.fillWidth: true }

        /* 搜索 */
        Item {
            width: 40
            height: 40

            Rectangle {
                anchors.centerIn: parent
                width: 34
                height: 34
                radius: 17
                color: searchArea.pressed ? Theme.chipBg : "transparent"
            }
            Icon {
                anchors.centerIn: parent
                kind: "search"
                size: 19
                tint: Theme.text
            }
            MouseArea {
                id: searchArea
                anchors.fill: parent
                onClicked: bar.searchClicked()
            }
        }

        /* 汉堡：最右侧，打开设置子页 */
        Item {
            width: 40
            height: 40

            Rectangle {
                anchors.centerIn: parent
                width: 34
                height: 34
                radius: 17
                color: menuArea.pressed ? Theme.chipBg : "transparent"
            }
            Icon {
                anchors.centerIn: parent
                kind: "menu"
                size: 18
                tint: Theme.text
            }
            MouseArea {
                id: menuArea
                anchors.fill: parent
                onClicked: bar.menuClicked()
            }
        }
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Theme.hairLine
        opacity: 0.8
    }
}

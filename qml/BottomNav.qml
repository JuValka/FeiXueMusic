import QtQuick
import QtQuick.Layouts
import Solara

/** 底栏两菜单：首页 / 我的（播放页不占底栏，从悬浮播放控制器进入） */
Item {
    id: nav

    /* 对应 Main 的 page：0 = 首页，2 = 我的 */
    property int currentPage: 0

    signal pageRequested(int page)

    implicitHeight: Theme.navH

    Rectangle {
        anchors.fill: parent
        color: Theme.glassPanel

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: Theme.hairLine
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        spacing: 0

        Repeater {
            model: [
                { icon: "home", label: "首页", page: 0 },
                { icon: "person", label: "我的", page: 2 }
            ]

            delegate: Item {
                id: tabItem
                Layout.fillWidth: true
                Layout.fillHeight: true

                readonly property bool active: nav.currentPage === modelData.page

                Rectangle {
                    anchors.centerIn: parent
                    width: 84
                    height: 44
                    radius: 16
                    color: Theme.chipBg
                    visible: tabItem.active
                }

                Column {
                    anchors.centerIn: parent
                    spacing: 2

                    Icon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        kind: modelData.icon
                        size: 20
                        tint: tabItem.active ? Theme.accent : Theme.sub
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: modelData.label
                        color: tabItem.active ? Theme.accent : Theme.sub
                        font.pixelSize: 10
                        font.bold: tabItem.active
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: nav.pageRequested(modelData.page)
                }
            }
        }
    }
}

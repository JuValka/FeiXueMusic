import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

Drawer {
    id: drawer

    edge: Qt.BottomEdge
    width: parent ? parent.width : 400
    height: parent ? parent.height * 0.66 : 520
    modal: true
    padding: 0
    /* 关掉 Drawer 自己的手势：底部抽屉的边缘拖拽会和列表滑动抢触摸，
     * 表现为「划一下只动一点点」。关闭后用列表自身的滑动 + 右上角关闭按钮 */
    interactive: false

    /* 点抽屉外面也要能关：显式声明关闭策略，并且自己画遮罩、自己接收点击，
     * 不依赖平台对「按外部关闭」的处理（之前只有点 × 和返回键才关得掉） */
    closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnReleaseOutside | Popup.CloseOnEscape

    Overlay.modal: Rectangle {
        color: Qt.rgba(0.04, 0.08, 0.15, 0.30)

        MouseArea {
            anchors.fill: parent
            onClicked: drawer.close()
        }
    }

    background: Rectangle {
        y: -28
        width: parent.width
        height: parent.height + 28
        radius: 24
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#F9FBFF" }
            GradientStop { position: 0.5; color: "#F0F5FE" }
            GradientStop { position: 1.0; color: "#E6EFFC" }
        }
        border.color: Qt.rgba(0.62, 0.70, 0.84, 0.35)
        border.width: 1

        /* 顶部把手 */
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 34
            width: 44
            height: 4
            radius: 2
            color: Qt.rgba(0.42, 0.50, 0.64, 0.28)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 14
        anchors.bottomMargin: 10
        spacing: 8

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: "播放列表"
                color: Theme.text
                font.pixelSize: 17
                font.bold: true
            }
            Text {
                text: Player.queue.length
                color: Theme.sub
                font.pixelSize: 13
            }
            Item { Layout.fillWidth: true }

            Text {
                text: "清空"
                color: Player.queue.length ? Theme.sub : Theme.faint
                font.pixelSize: 12
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -8
                    onClicked: if (Player.queue.length) Player.clearQueue()
                }
            }
            Item { width: 14; height: 1 }
            Item {
                width: 30
                height: 30
                Icon {
                    anchors.centerIn: parent
                    kind: "close"
                    size: 15
                    tint: Theme.sub
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: drawer.close()
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Theme.line
        }

        ListView {
            id: queueList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            model: Player.queue
            /* 纵向单轴拖拽 + 到位即停，滑动更跟手 */
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds
            /* pressDelay 给 70ms：手指先“划”先被识别成滚动，而不是先被行内 MouseArea 吃掉 */
            pressDelay: 70
            flickDeceleration: 900
            maximumFlickVelocity: 3200
            reuseItems: true
            cacheBuffer: 800

            delegate: SongRow {
                width: queueList.width
                song: modelData
                current: index === Player.currentIndex
                removable: true
                onPlayRequested: Player.playAt(index)
                onRemoveRequested: Player.removeAt(index)
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            visible: Player.queue.length === 0
            text: "列表还是空的\n去搜索或点开榜单挑几首"
            color: Theme.faint
            font.pixelSize: 13
            lineHeight: 1.3
        }
    }
}

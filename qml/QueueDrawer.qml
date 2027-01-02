import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

/**
 * 播放列表上滑面板（自绘，不再用 Drawer）。
 *
 * 不用 Qt 的 Drawer 是因为它的「按外部关闭」依赖平台的自动关闭策略，
 * 在自定义 content + interactive:false 的组合下实测点外部没有任何反应，
 * 关掉 interactive 后也没有任何下拉手势。这里自己实现三件事：
 *   · 遮罩只铺在面板「上方」，点一下就关；
 *   · 面板顶部 46dp 是拖拽区，跟着手指下拉，松手超过 28% 就关闭，否则弹回；
 *   · 右侧 × 和返回键照旧。
 */
Item {
    id: drawer
    parent: Overlay.overlay
    anchors.fill: parent
    z: 20

    property bool opened: false
    /** 0 = 收起，1 = 完全展开；拖动时由手指位置驱动 */
    property real progress: 0
    property bool dragging: false

    readonly property real panelH: parent ? parent.height * 0.66 : 520

    visible: progress > 0.002

    function open() {
        opened = true;
    }
    function close() {
        opened = false;
    }

    onOpenedChanged: progress = opened ? 1 : 0

    Behavior on progress {
        enabled: !drawer.dragging
        NumberAnimation {
            duration: drawer.opened ? 240 : 200
            easing.type: Easing.OutCubic
        }
    }

    /* ---------------- 遮罩：只在面板上方，点任意位置关闭 ---------------- */
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: 0
        height: Math.max(0, panel.y)
        color: Qt.rgba(0.04, 0.08, 0.15, 0.32 * drawer.progress)

        MouseArea {
            anchors.fill: parent
            onClicked: drawer.close()
        }
    }

    /* ---------------- 面板 ---------------- */
    Rectangle {
        id: panel
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: drawer.panelH
        y: (1 - drawer.progress) * height
        radius: 24
        clip: true
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#F9FBFF" }
            GradientStop { position: 0.5; color: "#F0F5FE" }
            GradientStop { position: 1.0; color: "#E6EFFC" }
        }
        border.color: Qt.rgba(0.62, 0.70, 0.84, 0.35)
        border.width: 1

        /* 兜住面板空白处的点击，避免穿透到下面的页面（列表与按钮在它之上，不受影响） */
        MouseArea {
            anchors.fill: parent
            onClicked: {}
        }

        /* 顶部把手 + 下拉关闭手势 */
        Item {
            id: grabZone
            width: parent.width
            height: 46
            z: 5

            DragHandler {
                id: dragHandler
                target: null
                xAxis.enabled: false
                yAxis.enabled: true

                onActiveChanged: {
                    if (active) {
                        drawer.dragging = true;
                    } else {
                        drawer.dragging = false;
                        if (drawer.progress < 0.72)
                            drawer.close();
                        else
                            drawer.open();
                    }
                }
                onActiveTranslationChanged: {
                    if (!active)
                        return;
                    var h = Math.max(1, drawer.panelH);
                    drawer.progress = Math.min(1, Math.max(0, 1 - dragHandler.activeTranslation.y / h));
                }
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 10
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
            anchors.topMargin: 26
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
}

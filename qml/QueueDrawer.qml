import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

/**
 * 播放列表上滑面板（自绘，不用 Qt 的 Drawer）。
 *
 * 唯一状态是 progress（0 收起 / 1 展开），面板 y = (1 - progress) * height：
 *   · 遮罩铺满整屏、在面板下面，点任意位置关闭（点面板内部不会关，面板自己兜点击）；
 *   · 顶部 46dp 把手用 MouseArea 手动算位移，可以按住往下拖、松手超过 28% 就收起；
 *   · 开合用显式 NumberAnimation（不用 Behavior），拖动开始时先 stop，保证跟手。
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
        _slide(1, 320);
    }
    function close() {
        opened = false;
        _slide(0, 240);
    }

    /* 单个动画对象 + 两个入口，避免 Behavior 在手势改写同一属性时不生效 */
    function _slide(to, dur) {
        slideAnim.stop();
        slideAnim.duration = dur;
        slideAnim.to = to;
        slideAnim.start();
    }

    NumberAnimation {
        id: slideAnim
        target: drawer
        property: "progress"
        duration: 300
        easing.type: Easing.OutCubic
    }

    /* ---------------- 遮罩：整屏，铺在面板下面，点任意位置关闭 ----------------
     * 高度不能取 panel.y：那样遮罩下边是一条直线，面板顶部圆角外的缺口会露出一块方形暗角，
     * 看上去就是「遮罩没跟着圆角走」。铺满整屏后，圆角自然把遮罩裁成弧形。 */
    Rectangle {
        anchors.fill: parent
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

        /* 兜住面板空白处的点击：panel 是 Rectangle，本身不吃事件，
         * 不垫这一层的话点空白会穿透到下面的遮罩并直接关掉面板 */
        MouseArea {
            anchors.fill: parent
            onClicked: {}
        }

        /* 顶部把手 + 下拉关闭手势。
         * 面板自己会跟着手指移动，所以位移要用「不动的 drawer」做坐标映射，
         * 直接读 mouse.y 会把面板位移再算一遍，表现为原地抖动或完全不动。 */
        Item {
            id: grabZone
            width: parent.width
            height: 46
            z: 5

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 10
                width: 44
                height: 4
                radius: 2
                color: Qt.rgba(0.42, 0.50, 0.64, 0.28)
            }

            MouseArea {
                id: grabArea
                anchors.fill: parent
                preventStealing: true

                property real pressY: 0
                property real startProgress: 1

                onPressed: function (mouse) {
                    slideAnim.stop();
                    pressY = mapToItem(drawer, mouse.x, mouse.y).y;
                    startProgress = drawer.progress;
                    drawer.dragging = true;
                }
                onPositionChanged: function (mouse) {
                    if (!pressed)
                        return;
                    var dy = mapToItem(drawer, mouse.x, mouse.y).y - pressY;
                    var h = Math.max(1, drawer.panelH);
                    drawer.progress = Math.max(0, Math.min(1, startProgress - dy / h));
                }
                onReleased: {
                    drawer.dragging = false;
                    if (drawer.progress < 0.72) {
                        drawer.close();
                    } else {
                        /* 松手时没到关闭阈值就弹回原位；这里必须显式补一次动画，
                         * 否则面板会停在手指松开的那个高度（opened 没变、不会触发动画） */
                        drawer.opened = true;
                        drawer._slide(1, 200);
                    }
                }
                onCanceled: {
                    drawer.dragging = false;
                    drawer.opened = true;
                    drawer._slide(1, 200);
                }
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
                flickableDirection: Flickable.VerticalFlick
                boundsBehavior: Flickable.StopAtBounds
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

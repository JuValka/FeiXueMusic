import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

/** 悬浮播放控制器（首页 / 我的页）：点卡片进播放页；左侧收藏、播放/暂停、下一首 */
Item {
    id: bar

    signal openQueue()
    signal openPlayer()

    implicitHeight: Theme.floatH

    Rectangle {
        id: card
        anchors.fill: parent
        radius: 24
        color: Theme.glassCard
        border.color: Theme.glassLine
        border.width: 1
        clip: true

        /* 顶部高光 */
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 1
            height: parent.height / 2
            radius: card.radius
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.glassSheen }
                GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0) }
            }
            opacity: 0.5
        }

        /* 点卡片空白处 = 打开播放页 */
        MouseArea {
            anchors.fill: parent
            onClicked: bar.openPlayer()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 10
            anchors.topMargin: 10
            anchors.bottomMargin: 14
            spacing: 10

            /* 小封面 → 播放列表 */
            Rectangle {
                width: 44
                height: 44
                radius: 12
                color: Theme.placeholderTop
                border.color: Theme.glassLine
                clip: true

                Image {
                    anchors.fill: parent
                    source: Player.coverUrl
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                    visible: status === Image.Ready
                }

                Text {
                    anchors.centerIn: parent
                    visible: !Player.hasSong
                    text: "♪"
                    color: Theme.faint
                    font.pixelSize: 18
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: bar.openQueue()
                }
            }

            Column {
                Layout.fillWidth: true
                spacing: 2

                Text {
                    width: parent.width
                    text: Player.hasSong ? Player.currentSong.name : "未在播放"
                    color: Theme.text
                    font.pixelSize: 14
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    text: Player.hasSong
                          ? (Player.loading ? "解析中…" : Player.currentSong.artist)
                          : "从首页榜单点一首开始"
                    color: Player.loading ? Theme.accent : Theme.sub
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }

            /* 收藏 */
            Item {
                width: 38
                height: 44

                Icon {
                    anchors.centerIn: parent
                    kind: "heart"
                    size: 19
                    filled: Player.favorite
                    tint: Player.favorite ? Theme.danger : Theme.sub
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        if (!Player.hasSong) {
                            bar.openPlayer();
                            return;
                        }
                        Player.toggleFavorite();
                    }
                }
            }

            /* 播放 / 暂停 */
            Item {
                width: 48
                height: 48

                Rectangle {
                    anchors.centerIn: parent
                    width: 46
                    height: 46
                    radius: 23
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#6E8FF6" }
                        GradientStop { position: 1.0; color: "#2F56D6" }
                    }
                    opacity: Player.loading ? 0.7 : 1

                    Icon {
                        anchors.centerIn: parent
                        anchors.horizontalCenterOffset: Player.playing ? 0 : 1
                        kind: Player.playing ? "pause" : "play"
                        size: 18
                        tint: "#FFFFFF"
                        visible: !Player.loading
                    }

                    Canvas {
                        id: spinner
                        anchors.centerIn: parent
                        width: 20
                        height: 20
                        visible: Player.loading
                        antialiasing: true

                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.reset();
                            var cx = width / 2;
                            var cy = height / 2;
                            var r = Math.min(cx, cy) - 2;
                            ctx.lineCap = "round";
                            ctx.lineWidth = 2.2;

                            ctx.beginPath();
                            ctx.arc(cx, cy, r, 0, Math.PI * 2, false);
                            ctx.strokeStyle = Qt.rgba(1, 1, 1, 0.28);
                            ctx.stroke();

                            ctx.beginPath();
                            ctx.arc(cx, cy, r, -Math.PI / 2, Math.PI * 0.55, false);
                            ctx.strokeStyle = "#FFFFFF";
                            ctx.stroke();
                        }

                        RotationAnimator on rotation {
                            from: 0
                            to: 360
                            duration: 900
                            loops: Animation.Infinite
                            running: Player.loading
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: Player.toggle()
                }
            }

            /* 下一首 */
            Item {
                width: 40
                height: 44

                Icon {
                    anchors.centerIn: parent
                    kind: "next"
                    size: 20
                    tint: Player.hasSong ? Theme.text : Theme.faint
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: Player.next()
                }
            }
        }

        /* 贴底进度条 */
        Slider {
            id: progress
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            anchors.bottomMargin: 3
            height: 14
            from: 0
            to: Math.max(Player.duration, 1)
            value: Player.duration > 0 ? Player.position : 0
            enabled: Player.hasSong
            onMoved: Player.seek(value)

            background: Rectangle {
                x: 0
                y: (parent.height - 3) / 2
                width: parent.width
                height: 3
                radius: 2
                color: Qt.rgba(0.42, 0.52, 0.68, 0.22)

                Rectangle {
                    width: progress.visualPosition * parent.width
                    height: parent.height
                    radius: 2
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Theme.accent }
                        GradientStop { position: 1.0; color: "#5B82F5" }
                    }
                }
            }

            handle: Item {
                /* 自定义 handle 不会被样式自动定位，必须自己绑定 x */
                x: progress.leftPadding + progress.visualPosition * (progress.availableWidth - width)
                y: (progress.height - height) / 2
                width: 10
                height: 10
                Rectangle {
                    anchors.centerIn: parent
                    width: 10
                    height: 10
                    radius: 5
                    color: Theme.accent
                    visible: progress.pressed
                }
            }
        }
    }
}

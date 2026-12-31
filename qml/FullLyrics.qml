import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

Popup {
    id: overlay

    parent: Overlay.overlay
    width: parent ? parent.width : 400
    height: parent ? parent.height : 800
    padding: 0
    modal: true
    closePolicy: Popup.NoAutoClose

    /* topPad：沉浸模式下避开状态栏 */
    property real topPad: 0

    function fmtTime(ms) {
        var total = Math.max(0, Math.floor(ms / 1000));
        var m = Math.floor(total / 60);
        var s = total % 60;
        return m + ":" + (s < 10 ? "0" + s : s);
    }

    background: Rectangle {
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.bgTop }
            GradientStop { position: 0.5; color: Theme.bg }
            GradientStop { position: 1.0; color: Theme.bgBottom }
        }

        Image {
            anchors.fill: parent
            source: Player.coverUrl
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            opacity: 0.26
            visible: status === Image.Ready
        }

        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(1, 1, 1, 0.52)
        }
    }

    contentItem: Item {
        id: rootItem

        ColumnLayout {
            anchors.fill: parent
            anchors.topMargin: 8 + overlay.topPad
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 16

                Item {
                    width: 40
                    height: 40
                    Icon {
                        anchors.centerIn: parent
                        kind: "back"
                        size: 18
                        tint: Theme.text
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: overlay.close()
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        text: Player.hasSong ? Player.currentSong.name : "未在播放"
                        color: Theme.text
                        font.pixelSize: 15
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: Player.hasSong ? Player.currentSong.artist : ""
                        color: Theme.sub
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }

                Text {
                    text: Player.hasSong ? (Player.quality === "999" ? "无损" : Player.quality + "K") : ""
                    color: Theme.sub
                    font.pixelSize: 11
                }
            }

            Item { Layout.fillHeight: true }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: 6

                ListView {
                    id: lyricList
                    anchors.fill: parent
                    anchors.leftMargin: 28
                    anchors.rightMargin: 28
                    clip: true
                    model: Player.lyrics
                    currentIndex: Player.lyricIndex
                    spacing: 6
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Item {
                        width: lyricList.width
                        height: lyricText.implicitHeight + 22

                        Text {
                            id: lyricText
                            anchors.fill: parent
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            text: modelData.text
                            color: index === Player.lyricIndex ? Theme.accent : Theme.sub
                            font.pixelSize: index === Player.lyricIndex ? 19 : 16
                            font.bold: index === Player.lyricIndex
                            opacity: index === Player.lyricIndex ? 1.0 : 0.65
                            lineHeight: 1.25

                            Behavior on opacity { NumberAnimation { duration: 200 } }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: Player.seek(modelData.time * 1000)
                        }
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: Player.lyrics.length === 0
                        text: Player.hasSong ? (Player.lyricPending ? "歌词加载中…\n点这里可重试" : "暂无歌词\n点这里重新拉取") : "先播放一首歌"
                        color: Theme.faint
                        font.pixelSize: 14
                        horizontalAlignment: Text.AlignHCenter
                        lineHeight: 1.4
                    }
                }

                // 左右各 30% 边带：点击退出全屏歌词（中间 40% 区域保持点歌词 seek）
                MouseArea {
                    width: parent.width * 0.3
                    height: parent.height
                    anchors.left: parent.left
                    z: 3
                    onClicked: overlay.close()
                }
                MouseArea {
                    width: parent.width * 0.3
                    height: parent.height
                    anchors.right: parent.right
                    z: 3
                    onClicked: overlay.close()
                }
            }

            Item { Layout.fillHeight: true }

            /* 底部只保留：进度条 + 收藏 + 下一首 */
            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                Layout.rightMargin: 22
                Layout.bottomMargin: 20
                spacing: 2

                Slider {
                    id: fullProgress
                    Layout.fillWidth: true
                    Layout.preferredHeight: 18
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
                            width: fullProgress.visualPosition * parent.width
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
                        x: fullProgress.leftPadding + fullProgress.visualPosition * (fullProgress.availableWidth - width)
                        y: (fullProgress.height - height) / 2
                        width: 10
                        height: 10
                        Rectangle {
                            anchors.centerIn: parent
                            width: 10
                            height: 10
                            radius: 5
                            color: Theme.accent
                            visible: fullProgress.pressed
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        text: overlay.fmtTime(Player.position)
                        color: Theme.faint
                        font.pixelSize: 10
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: overlay.fmtTime(Player.duration)
                        color: Theme.faint
                        font.pixelSize: 10
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46

                    RowLayout {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 64

                        Item {
                            width: 46
                            height: 46

                            Icon {
                                anchors.centerIn: parent
                                kind: "heart"
                                size: 22
                                filled: Player.favorite
                                tint: Player.favorite ? Theme.danger : Theme.sub
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Player.toggleFavorite()
                            }
                        }

                        Item {
                            width: 46
                            height: 46

                            Icon {
                                anchors.centerIn: parent
                                kind: "next"
                                size: 24
                                tint: Theme.text
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Player.next()
                            }
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: Player
        function onLyricIndexChanged() {
            if (Player.lyricIndex >= 0 && overlay.visible)
                lyricList.positionViewAtIndex(Player.lyricIndex, ListView.Center);
        }
        function onLyricsChanged() {
            lyricList.positionViewAtBeginning();
        }
    }
}

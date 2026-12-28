import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

/** 我的页：最近播放 + 收藏，都是封面横滑列表 */
Item {
    id: page

    property int subPage: 0   // 0 主视图 / 1 最近播放全部 / 2 收藏

    signal openPlayer()

    readonly property var recent: Library.history
    readonly property var favorites: Library.favorites

    function warmTop() {
        var n = Math.min(2, page.recent.length);
        for (var i = 0; i < n; ++i)
            Player.warmUp(page.recent[i]);
    }

    function playRecent(index) {
        if (index < 0 || index >= page.recent.length)
            return;
        Player.setQueue(page.recent);
        Player.playAt(index);
        page.openPlayer();
    }

    function playFavorite(index) {
        if (index < 0 || index >= page.favorites.length)
            return;
        Player.setQueue(page.favorites);
        Player.playAt(index);
        page.openPlayer();
    }

    Component.onCompleted: warmTop()
    Connections {
        target: Library
        function onHistoryChanged() { page.warmTop(); }
    }

    /* ================= 主视图 ================= */
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pad
        anchors.rightMargin: Theme.pad
        anchors.topMargin: 10
        anchors.bottomMargin: 6
        spacing: 10

        /* 最近播放 */
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Column {
                spacing: 2
                Text {
                    text: "最近播放"
                    color: Theme.text
                    font.pixelSize: 17
                    font.bold: true
                }
                Text {
                    text: page.recent.length > 0 ? page.recent.length + " 首 · 左右滑动" : "还没有播放记录"
                    color: Theme.faint
                    font.pixelSize: 10
                }
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                width: 74
                height: 36
                radius: 13
                color: Theme.chipBg
                Row {
                    anchors.centerIn: parent
                    spacing: 2
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "全部"
                        color: Theme.accent
                        font.pixelSize: 12
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        kind: "chevron"
                        size: 12
                        tint: Theme.accent
                        rotation: -90
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.subPage = 1
                }
            }
        }

        CoverStrip {
            Layout.fillWidth: true
            Layout.preferredHeight: 152
            items: page.recent
            emptyText: "首页点一张榜单开始听歌"
            onPlayRequested: function (index) { page.playRecent(index); }
        }

        /* 收藏 */
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Layout.topMargin: 2

            Column {
                spacing: 2
                Text {
                    text: "收藏"
                    color: Theme.text
                    font.pixelSize: 17
                    font.bold: true
                }
                Text {
                    text: page.favorites.length > 0 ? page.favorites.length + " 首 · 左右滑动" : "在播放页点 ♥ 收藏"
                    color: Theme.faint
                    font.pixelSize: 10
                }
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                width: 40
                height: 40
                radius: 14
                color: Theme.chipBg
                Icon {
                    anchors.centerIn: parent
                    kind: "heart"
                    size: 17
                    filled: true
                    tint: Theme.danger
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.subPage = 2
                }
            }

            Rectangle {
                width: 74
                height: 36
                radius: 13
                color: Theme.chipBg
                Row {
                    anchors.centerIn: parent
                    spacing: 2
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "全部"
                        color: Theme.accent
                        font.pixelSize: 12
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        kind: "chevron"
                        size: 12
                        tint: Theme.accent
                        rotation: -90
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.subPage = 2
                }
            }
        }

        CoverStrip {
            Layout.fillWidth: true
            Layout.preferredHeight: 152
            items: page.favorites
            emptyText: "还没有收藏"
            onPlayRequested: function (index) { page.playFavorite(index); }
        }

        Item { Layout.fillHeight: true }
    }

    /* ================= 子页：最近播放全部 / 收藏 ================= */
    Rectangle {
        anchors.fill: parent
        z: 20
        visible: page.subPage !== 0
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#F7FAFF" }
            GradientStop { position: 0.55; color: "#EFF5FE" }
            GradientStop { position: 1.0; color: "#E6EFFC" }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.topMargin: 4
            anchors.leftMargin: Theme.pad
            anchors.rightMargin: Theme.pad
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 6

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
                        onClicked: page.subPage = 0
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: page.subPage === 1 ? "最近播放" : "收藏"
                    color: Theme.text
                    font.pixelSize: 16
                    font.bold: true
                }

                Text {
                    text: (page.subPage === 1 ? page.recent.length : page.favorites.length) + " 首"
                    color: Theme.faint
                    font.pixelSize: 11
                }

                Text {
                    text: "清空"
                    color: (page.subPage === 1 ? page.recent.length : page.favorites.length) > 0
                           ? Theme.sub : Theme.faint
                    font.pixelSize: 11
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -8
                        onClicked: {
                            if (page.subPage === 1)
                                Library.clearHistory();
                            else
                                Library.clearFavorites();
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Theme.hairLine
            }

            ListView {
                id: subList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: page.subPage === 1 ? page.recent : page.favorites

                delegate: SongRow {
                    width: subList.width
                    song: modelData
                    current: Player.currentSong.id === modelData.id
                    removable: true
                    onPlayRequested: {
                        if (page.subPage === 1)
                            page.playRecent(index);
                        else
                            page.playFavorite(index);
                    }
                    onRemoveRequested: {
                        if (page.subPage === 1)
                            Library.removeHistory(modelData);
                        else
                            Library.removeFavorite(modelData);
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: (page.subPage === 1 ? page.recent.length : page.favorites.length) === 0
                    text: page.subPage === 1 ? "还没有播放记录" : "还没有收藏\n在播放页点一下 ♥"
                    color: Theme.faint
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    lineHeight: 1.4
                }
            }
        }
    }
}

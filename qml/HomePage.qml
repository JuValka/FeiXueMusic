import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

/** 首页：推荐 + 三个榜单，全部用封面图标展示 */
Item {
    id: page

    signal searchRequested()
    signal openPlayer()

    /* 榜单定义：推荐与热歌榜共用一份缓存（同 id 同 limit 只发一次请求） */
    readonly property var charts: [
        { id: "3778678",  label: "热歌榜",  tag: "热度" },
        { id: "19723756", label: "飙升榜",  tag: "上升" },
        { id: "3779629",  label: "新歌榜",  tag: "新歌" }
    ]

    property var hotList: []        // 推荐 / 热歌榜
    property var soarList: []       // 飙升榜
    property var newList: []        // 新歌榜
    property bool loaded: false

    function coverOf(list) {
        if (!list || list.length === 0)
            return "";
        var pic = list[0].pic || "";
        return pic;
    }

    function nameOf(list) {
        if (!list || list.length === 0)
            return "";
        return list[0].name || "";
    }

    /* 打开某榜单：把整张榜单写进队列并播放第一首 */
    function openChart(id, list) {
        if (!list || list.length === 0) {
            page.Window.window.showToast("榜单还在加载，稍等一下");
            MusicApi.loadPlaylist(id, AppSettings.chartLimit);
            return;
        }
        Player.setQueue(list);
        Player.playAt(0);
        page.openPlayer();
    }

    /* 电台：从已加载的榜单里随机抽一首播放（没有任何榜单时提示先去加载） */
    function playRadio() {
        var pool = []
        if (page.hotList) pool = pool.concat(page.hotList)
        if (page.soarList) pool = pool.concat(page.soarList)
        if (page.newList) pool = pool.concat(page.newList)
        if (pool.length === 0) {
            page.Window.window.showToast("榜单还在加载，稍等一下");
            page.loadAll();
            return;
        }
        var idx = Math.floor(Math.random() * pool.length)
        var song = pool[idx]
        Player.setQueue(pool)
        Player.playAt(idx)
        page.openPlayer()
        page.Window.window.showToast("电台随机：" + (song.name || "未知曲目"))
    }

    function loadAll() {
        MusicApi.loadPlaylist("3778678", AppSettings.chartLimit);
        MusicApi.loadPlaylist("19723756", AppSettings.chartLimit);
        MusicApi.loadPlaylist("3779629", AppSettings.chartLimit);
    }

    Component.onCompleted: loadAll()

    Connections {
        target: MusicApi
        function onPlaylistLoaded(playlistId, songs) {
            if (playlistId === "3778678")
                page.hotList = songs;
            else if (playlistId === "19723756")
                page.soarList = songs;
            else if (playlistId === "3779629")
                page.newList = songs;
            page.loaded = true;
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: page.width - Theme.pad * 2
            x: Theme.pad
            y: 10
            spacing: 14

            /* ---------------- 推荐大卡 ---------------- */
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: (page.width - Theme.pad * 2) * 0.46

                Rectangle {
                    anchors.fill: parent
                    radius: 26
                    color: Theme.glassCard
                    border.color: Theme.glassLine
                    border.width: 1
                    clip: true

                    Image {
                        anchors.fill: parent
                        source: page.coverOf(page.hotList)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        cache: true
                        visible: status === Image.Ready
                    }

                    /* 下半压深，保证文字可读 */
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: parent.height * 0.62
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: Qt.rgba(0.06, 0.10, 0.20, 0.0) }
                            GradientStop { position: 1.0; color: Qt.rgba(0.06, 0.10, 0.20, 0.62) }
                        }
                    }

                    Column {
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        anchors.margins: 18
                        spacing: 4

                        Text {
                            text: "推荐"
                            color: "#FFFFFF"
                            font.pixelSize: 22
                            font.bold: true
                            font.letterSpacing: 1.0
                        }
                        Text {
                            text: page.nameOf(page.hotList) !== ""
                                  ? "热歌精选 · " + page.nameOf(page.hotList)
                                  : "热歌精选 · 每日更新"
                            color: Qt.rgba(1, 1, 1, 0.86)
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }

                    Rectangle {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 18
                        width: 44
                        height: 44
                        radius: 22
                        color: Qt.rgba(1, 1, 1, 0.92)
                        Icon {
                            anchors.centerIn: parent
                            kind: "play"
                            size: 17
                            tint: Theme.accent
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: page.openChart("3778678", page.hotList)
                }
            }

            /* ---------------- 排行榜标题 ---------------- */
            Text {
                Layout.fillWidth: true
                Layout.topMargin: 2
                text: "排行榜"
                color: Theme.text
                font.pixelSize: 15
                font.bold: true
            }

            /* ---------------- 三个榜单 ---------------- */
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Repeater {
                    model: page.charts

                    Item {
                        id: chartTile
                        Layout.fillWidth: true
                        Layout.preferredHeight: width + 34

                        readonly property var list: modelData.id === "3778678" ? page.hotList
                                                     : modelData.id === "19723756" ? page.soarList
                                                                                   : page.newList

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: width
                            radius: 20
                            color: Theme.glassCard
                            border.color: Theme.glassLine
                            border.width: 1
                            clip: true

                            Image {
                                anchors.fill: parent
                                source: page.coverOf(chartTile.list)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                visible: status === Image.Ready
                            }

                            Rectangle {
                                anchors.fill: parent
                                gradient: Gradient {
                                    GradientStop { position: 0.32; color: Qt.rgba(0.10, 0.16, 0.28, 0.0) }
                                    GradientStop { position: 1.0; color: Qt.rgba(0.10, 0.16, 0.28, 0.74) }
                                }
                            }

                            Text {
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                anchors.margins: 10
                                text: modelData.label
                                color: "#FFFFFF"
                                font.pixelSize: 13
                                font.bold: true
                            }
                        }

                        Text {
                            anchors.top: parent.top
                            anchors.topMargin: chartTile.width + 8
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: chartTile.list.length > 0
                                  ? "更新 · " + chartTile.list.length + " 首"
                                  : modelData.tag + " · 加载中"
                            color: Theme.sub
                            font.pixelSize: 10
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: page.openChart(modelData.id, chartTile.list)
                        }
                    }
                }
            }

            /* ---------------- 电台：随机一首 ---------------- */
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 64
                radius: 18
                color: Theme.glassCard
                border.color: Theme.glassLine
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 12

                    Rectangle {
                        width: 38
                        height: 38
                        radius: 19
                        color: Qt.rgba(0.24, 0.43, 0.94, 0.14)
                        Icon {
                            anchors.centerIn: parent
                            kind: "note"
                            size: 17
                            tint: Theme.accent
                        }
                    }

                    Column {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "电台"; color: Theme.text; font.pixelSize: 14; font.bold: true }
                        Text {
                            text: "从榜单里随机挑一首，不知道听什么就点它"
                            color: Theme.faint
                            font.pixelSize: 10
                            elide: Text.ElideRight
                            width: parent.width
                        }
                    }

                    Text {
                        text: "随机一首"
                        color: Theme.accent
                        font.pixelSize: 12
                        font.bold: true
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: page.playRadio()
                }
            }

            /* ---------------- 说明 ---------------- */
            Text {
                Layout.fillWidth: true
                Layout.topMargin: 4
                text: "点封面进入榜单播放 · 右上角搜索任意歌曲"
                color: Theme.faint
                font.pixelSize: 11
                horizontalAlignment: Text.AlignHCenter
            }

            Item { Layout.fillHeight: true; Layout.preferredHeight: 8 }
        }
    }
}

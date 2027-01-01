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
    focus: true
    closePolicy: Popup.CloseOnEscape

    /* 与「主页 → 播放页」同款过渡：淡入 + 自下而上轻微位移 */
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 210; easing.type: Easing.OutCubic }
        NumberAnimation { target: overlay.contentItem; property: "y"; from: 26; to: 0; duration: 240; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 140; easing.type: Easing.InCubic }
        NumberAnimation { target: overlay.contentItem; property: "y"; from: 0; to: 14; duration: 140; easing.type: Easing.InCubic }
    }

    signal songPicked()
    /* topPad：沉浸模式下避开状态栏 */
    property real topPad: 0
    property var results: []
    property bool searching: false
    property string resultTitle: ""

    readonly property var sources: [
        { "v": "netease", "label": "网易云" },
        { "v": "kuwo", "label": "酷我" },
        { "v": "joox", "label": "JOOX" },
        { "v": "bilibili", "label": "B站" }
    ]
    readonly property var radars: [
        { "id": "3778678", "label": "热歌榜" },
        { "id": "19723756", "label": "飙升榜" },
        { "id": "3779629", "label": "新歌榜" }
    ]

    function doSearch() {
        var kw = field.text.trim();
        if (!kw)
            return;
        searching = true;
        results = [];
        resultTitle = "搜索 “" + kw + "”";
        MusicApi.search(kw, AppSettings.searchSource, 30, 1);
    }

    function doRadar(id, label) {
        searching = true;
        results = [];
        resultTitle = "榜单 · " + label;
        MusicApi.loadPlaylist(id, 20);
    }

    onOpened: field.forceActiveFocus()

    background: Rectangle { color: Theme.bg }

    contentItem: ColumnLayout {
        spacing: 0

        /* 顶部搜索栏 */
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 14
            Layout.topMargin: 8 + overlay.topPad
            spacing: 8

            Item {
                width: 36
                height: 36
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

            Rectangle {
                Layout.fillWidth: true
                height: 38
                radius: 12
                color: Theme.glassCard
                border.color: field.activeFocus ? Theme.accent : Theme.line
                border.width: 1

                TextField {
                    id: field
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 8
                    placeholderText: "搜索歌曲 / 歌手"
                    placeholderTextColor: Theme.faint
                    color: Theme.text
                    font.pixelSize: 14
                    background: null
                    selectByMouse: true
                    onAccepted: overlay.doSearch()
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    text: "搜索"
                    color: Theme.accent
                    font.pixelSize: 13
                    visible: field.text.length > 0
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -8
                        onClicked: overlay.doSearch()
                    }
                }
            }
        }

        /* 音源 */
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.topMargin: 10
            spacing: 14

            Repeater {
                model: overlay.sources
                delegate: Item {
                    width: chipText.implicitWidth + 6
                    height: 28

                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: modelData.label
                        color: AppSettings.searchSource === modelData.v ? Theme.text : Theme.sub
                        font.pixelSize: 12
                        font.bold: AppSettings.searchSource === modelData.v
                    }
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        width: 10
                        height: 2
                        radius: 1
                        color: Theme.accent
                        visible: AppSettings.searchSource === modelData.v
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: AppSettings.searchSource = modelData.v
                    }
                }
            }
            Item { Layout.fillWidth: true }
        }

        /* 榜单 */
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.topMargin: 2
            spacing: 8

            Repeater {
                model: overlay.radars
                delegate: Item {
                    width: 80
                    height: 32

                    Rectangle {
                        anchors.fill: parent
                        radius: 16
                        color: radarArea.pressed ? Theme.chipBg : Theme.card
                        border.color: Theme.line

                        Text {
                            anchors.centerIn: parent
                            text: modelData.label
                            color: Theme.sub
                            font.pixelSize: 11
                        }
                    }
                    MouseArea {
                        id: radarArea
                        anchors.fill: parent
                        onClicked: overlay.doRadar(modelData.id, modelData.label)
                    }
                }
            }
            Item { Layout.fillWidth: true }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: 10
            height: 1
            color: Theme.line
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 8
            Text {
                text: overlay.resultTitle
                color: Theme.sub
                font.pixelSize: 12
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            BusyIndicator {
                width: 18
                height: 18
                running: overlay.searching
                visible: overlay.searching
            }
        }

        ListView {
            id: resultList
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 4
            clip: true
            spacing: 2
            model: overlay.results

            delegate: SongRow {
                width: resultList.width
                song: modelData
                current: Player.currentSong.id === modelData.id
                addable: true
                onPlayRequested: {
                    Player.playSong(modelData);
                    overlay.close();
                    overlay.songPicked();
                }
                onAddRequested: Player.addToQueue(modelData)
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.bottomMargin: 24
            Layout.topMargin: 12
            horizontalAlignment: Text.AlignHCenter
            visible: overlay.results.length === 0 && !overlay.searching
            text: overlay.resultTitle === "" ? "输入关键词搜索，或直接点开榜单" : "没有结果，换个关键词试试"
            color: Theme.faint
            font.pixelSize: 13
        }
    }

    Connections {
        target: MusicApi
        function onSearchFinished(songs) {
            if (!overlay.visible)
                return;
            overlay.searching = false;
            overlay.results = songs;
        }
        function onPlaylistFinished(songs) {
            if (!overlay.visible)
                return;
            overlay.searching = false;
            overlay.results = songs;
        }
    }
}

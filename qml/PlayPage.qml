import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Solara

Item {
    id: page

    signal openQueue()
    signal openLyrics()

    readonly property var qualityOrder: ["128", "192", "320", "999"]
    readonly property var qualityNames: ({ "128": "标准", "192": "高品", "320": "极高", "999": "无损" })

    function fmtTime(ms) {
        var total = Math.max(0, Math.floor(ms / 1000));
        var m = Math.floor(total / 60);
        var s = total % 60;
        return m + ":" + (s < 10 ? "0" + s : s);
    }

    function qualityLabel() {
        return qualityNames[Player.quality] || Player.quality;
    }

    readonly property var qualityModes: [
        { id: "128", name: "标准音质", desc: "128K · 省流量" },
        { id: "192", name: "高品音质", desc: "192K" },
        { id: "320", name: "极高音质", desc: "320K · 推荐" },
        { id: "999", name: "无损音质", desc: "FLAC · 需音源支持" }
    ]

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pad
        anchors.rightMargin: Theme.pad
        anchors.topMargin: 8
        anchors.bottomMargin: 16
        spacing: 8

        /* ---------------- 封面（点进入全屏歌词） ---------------- */
        Item {
            id: coverWrap
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 140

            Rectangle {
                anchors.centerIn: coverItem
                width: coverItem.width * 0.88
                height: width
                radius: width / 2
                color: Theme.accent
                opacity: 0.06
            }

            Rectangle {
                id: coverItem
                width: Math.max(116, Math.min(coverWrap.width, coverWrap.height) - 20)
                height: width
                anchors.centerIn: parent
                radius: 26
                color: Theme.glassCard
                border.color: Theme.glassLine
                border.width: 1
                clip: true

                Image {
                    id: coverImg
                    anchors.fill: parent
                    source: Player.coverUrl
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                    visible: status === Image.Ready
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 4
                    visible: !coverImg.visible

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "♪"
                        color: Theme.faint
                        font.pixelSize: 50
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: Player.hasSong ? "暂无封面" : "首页点榜单开始"
                        color: Theme.sub
                        font.pixelSize: 12
                    }
                }

                Canvas {
                    id: coverSpinner
                    anchors.centerIn: parent
                    width: 30
                    height: 30
                    visible: Player.loading
                    antialiasing: true

                    onPaint: {
                        var ctx = getContext("2d");
                        ctx.reset();
                        var cx = width / 2, cy = height / 2, r = Math.min(cx, cy) - 2;
                        ctx.lineCap = "round";
                        ctx.lineWidth = 2.6;
                        ctx.beginPath();
                        ctx.arc(cx, cy, r, 0, Math.PI * 2, false);
                        ctx.strokeStyle = Qt.rgba(0.24, 0.43, 0.94, 0.22);
                        ctx.stroke();
                        ctx.beginPath();
                        ctx.arc(cx, cy, r, -Math.PI / 2, Math.PI * 0.55, false);
                        ctx.strokeStyle = Theme.accent;
                        ctx.stroke();
                    }
                    RotationAnimator on rotation {
                        from: 0; to: 360; duration: 900; loops: Animation.Infinite
                        running: Player.loading
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: page.openLyrics()
                }
            }
        }

        /* ---------------- 曲目信息 ---------------- */
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3

            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: Player.hasSong ? Player.currentSong.name : "飞雪音乐"
                color: Theme.text
                font.pixelSize: 19
                font.bold: true
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: Player.hasSong
                      ? (Player.currentSong.artist + (Player.currentSong.album ? " · " + Player.currentSong.album : ""))
                      : "点封面或歌词进入全屏歌词"
                color: Theme.sub
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }

        /* ---------------- 歌词预览（5 行，点进入全屏，不加白色底框） ---------------- */
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 128

            ListView {
                id: lyricPreview
                anchors.fill: parent
                clip: true
                model: Player.lyrics
                currentIndex: Player.lyricIndex
                interactive: false
                spacing: 2

                delegate: Item {
                    width: lyricPreview.width
                    height: 24

                    Text {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: modelData.text
                        color: index === Player.lyricIndex ? Theme.text : Theme.sub
                        font.pixelSize: index === Player.lyricIndex ? 15 : 13
                        font.bold: index === Player.lyricIndex
                        opacity: index === Player.lyricIndex ? 1.0 : 0.66
                        elide: Text.ElideRight

                        Behavior on opacity { NumberAnimation { duration: 180 } }
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                spacing: 6
                visible: Player.lyrics.length === 0
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Player.hasSong ? (Player.lyricPending || Player.loading ? "歌词加载中…" : "暂无歌词") : "歌词会在这里滚动"
                    color: Theme.faint
                    font.pixelSize: 13
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Player.hasSong ? "点击重试 · 或进入全屏歌词" : ""
                    color: Theme.faint
                    font.pixelSize: 11
                    visible: Player.hasSong
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (Player.lyrics.length === 0 && Player.hasSong)
                        Player.retry();
                    page.openLyrics();
                }
            }
        }

        /* ---------------- 收藏 / 下载 / 歌词 / 品质 ---------------- */
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            spacing: 6

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 50

                Column {
                    anchors.centerIn: parent
                    spacing: 2
                    Icon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        kind: "heart"
                        size: 18
                        filled: Player.favorite
                        tint: Player.favorite ? Theme.danger : Theme.text
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: Player.favorite ? "已收藏" : "收藏"
                        color: Player.favorite ? Theme.danger : Theme.sub
                        font.pixelSize: 10
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: Player.toggleFavorite()
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 50

                Column {
                    anchors.centerIn: parent
                    spacing: 2
                    Icon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        kind: "download"
                        size: 18
                        tint: Player.downloading ? Theme.accent : Theme.text
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: Player.downloading ? Math.round(Player.downloadProgress * 100) + "%" : "下载"
                        color: Player.downloading ? Theme.accent : Theme.sub
                        font.pixelSize: 10
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: downloadPopup.open()
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 50

                Column {
                    anchors.centerIn: parent
                    spacing: 2
                    Icon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        kind: "lyrics"
                        size: 18
                        tint: Theme.text
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "歌词"
                        color: Theme.sub
                        font.pixelSize: 10
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.openLyrics()
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 50

                Column {
                    anchors.centerIn: parent
                    spacing: 2
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 2
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: page.qualityLabel()
                            color: Theme.text
                            font.pixelSize: 12
                            font.bold: true
                        }
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            kind: "chevron"
                            size: 10
                            tint: Theme.sub
                        }
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: Player.quality === "999" ? "FLAC" : Player.quality + "K"
                        color: Theme.sub
                        font.pixelSize: 10
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: qualityPopup.open()
                }
            }
        }

        /* ---------------- 底部播放管理器：与页面融为一体，不做玻璃卡突出 ---------------- */
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 106

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Theme.hairLine
                opacity: 0.7
            }

            /* 进度条 */
            Column {
                id: progCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                anchors.topMargin: 8
                spacing: 1

                Slider {
                    id: progress
                    width: parent.width
                    height: 16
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

                Row {
                    width: parent.width
                    Text {
                        text: page.fmtTime(Player.position)
                        color: Theme.faint
                        font.pixelSize: 9
                    }
                    Item { width: parent.width - 80; height: 1 }
                    Text {
                        text: page.fmtTime(Player.duration)
                        color: Theme.faint
                        font.pixelSize: 9
                    }
                }
            }

            /* 控制排：循环 · 上一首 · 播放/暂停 · 下一首 · 列表 */
            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                anchors.bottomMargin: 10
                height: 54
                spacing: 2

                Item {
                    Layout.preferredWidth: 52
                    Layout.fillHeight: true

                    Column {
                        anchors.centerIn: parent
                        spacing: 2
                        Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            kind: "repeat"
                            size: 18
                            tint: Theme.sub
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: Player.playModeText
                            color: Theme.faint
                            font.pixelSize: 8
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: Player.cyclePlayMode()
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Icon {
                        anchors.centerIn: parent
                        kind: "prev"
                        size: 24
                        tint: Theme.text
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: Player.prev()
                    }
                }

                /* 播放 / 暂停 */
                Item {
                    Layout.preferredWidth: 58
                    Layout.fillHeight: true

                    Rectangle {
                        anchors.centerIn: parent
                        width: 50
                        height: 50
                        radius: 25
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#6E8FF6" }
                            GradientStop { position: 1.0; color: "#2F56D6" }
                        }
                        opacity: Player.loading ? 0.75 : 1

                        Icon {
                            anchors.centerIn: parent
                            anchors.horizontalCenterOffset: Player.playing ? 0 : 1
                            kind: Player.playing ? "pause" : "play"
                            size: 19
                            tint: "#FFFFFF"
                            visible: !Player.loading
                        }

                        Canvas {
                            id: barSpinner
                            anchors.centerIn: parent
                            width: 20
                            height: 20
                            visible: Player.loading
                            antialiasing: true

                            onPaint: {
                                var ctx = getContext("2d");
                                ctx.reset();
                                var cx = width / 2, cy = height / 2, r = Math.min(cx, cy) - 2;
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
                                from: 0; to: 360; duration: 900; loops: Animation.Infinite
                                running: Player.loading
                            }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: Player.toggle()
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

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

                Item {
                    Layout.preferredWidth: 52
                    Layout.fillHeight: true

                    Column {
                        anchors.centerIn: parent
                        spacing: 2
                        Icon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            kind: "list"
                            size: 18
                            tint: Theme.text
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "列表 " + Player.queue.length
                            color: Theme.faint
                            font.pixelSize: 8
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.openQueue()
                    }
                }
            }
        }
    }

    /* ---------------- 下载音质选择 ---------------- */
    Popup {
        id: downloadPopup
        parent: Overlay.overlay
        modal: true
        width: 250
        height: contentItem.implicitHeight
        x: (parent.width - width) / 2
        y: parent.height - height - 200
        padding: 0
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape

        background: Rectangle {
            radius: 16
            color: Theme.glassCard
            border.color: Theme.glassLine
            border.width: 1
        }

        contentItem: Item {
            implicitWidth: 250
            implicitHeight: dlHead.height + dlCol.height + 22

            Text {
                id: dlHead
                x: 16
                y: 14
                text: "下载音质"
                color: Theme.sub
                font.pixelSize: 11
            }

            Column {
                id: dlCol
                width: parent.width
                y: dlHead.height + 20
                spacing: 2

                Repeater {
                    model: [
                        { id: "follow", name: "跟随当前播放音质", desc: page.qualityLabel() + " / " + (Player.quality === "999" ? "FLAC" : Player.quality + "K") },
                        { id: "128", name: "标准音质", desc: "128K · 文件最小" },
                        { id: "320", name: "极高音质", desc: "320K · 推荐" },
                        { id: "999", name: "无损音质", desc: "FLAC · 最大" }
                    ]

                    Rectangle {
                        width: dlCol.width
                        height: 56
                        radius: 10
                        color: dlArea.pressed ? Theme.line : "transparent"

                        Text {
                            x: 16
                            y: 10
                            text: modelData.name
                            color: Theme.text
                            font.pixelSize: 13
                        }
                        Text {
                            x: 16
                            y: 32
                            text: modelData.desc
                            color: Theme.sub
                            font.pixelSize: 10
                        }
                        MouseArea {
                            id: dlArea
                            anchors.fill: parent
                            onClicked: {
                                Player.downloadWithQuality(modelData.id);
                                downloadPopup.close();
                            }
                        }
                    }
                }
            }
        }
    }

    /* ---------------- 音质选择（自绘 Popup） ---------------- */
    Popup {
        id: qualityPopup
        parent: Overlay.overlay
        modal: true
        width: 238
        height: contentItem.implicitHeight
        x: (parent.width - width) / 2
        y: parent.height - height - 200
        padding: 0
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape

        background: Rectangle {
            radius: 16
            color: Theme.glassCard
            border.color: Theme.glassLine
            border.width: 1
        }

        contentItem: Item {
            implicitWidth: 238
            implicitHeight: col.height + 16

            Column {
                id: col
                width: parent.width
                y: 8
                spacing: 2

                Repeater {
                    model: page.qualityModes

                    Rectangle {
                        width: col.width
                        height: 52
                        radius: 10
                        color: qArea.pressed ? Theme.line : "transparent"

                        Text {
                            x: 16
                            y: 9
                            text: modelData.name
                            color: Player.quality === modelData.id ? Theme.accent : Theme.text
                            font.pixelSize: 14
                            font.bold: Player.quality === modelData.id
                        }
                        Text {
                            x: 16
                            y: 30
                            text: modelData.desc
                            color: Theme.sub
                            font.pixelSize: 10
                        }
                        Icon {
                            anchors.right: parent.right
                            anchors.rightMargin: 16
                            anchors.verticalCenter: parent.verticalCenter
                            kind: "check"
                            size: 16
                            tint: Theme.accent
                            visible: Player.quality === modelData.id
                        }
                        MouseArea {
                            id: qArea
                            anchors.fill: parent
                            onClicked: {
                                Player.setQuality(modelData.id);
                                qualityPopup.close();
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
            if (Player.lyricIndex >= 0)
                lyricPreview.positionViewAtIndex(Player.lyricIndex, ListView.Center);
        }
        function onLyricsChanged() {
            lyricPreview.positionViewAtBeginning();
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Solara

/** 设置子页：外观 / 音质 / 下载（含 WebDAV 音乐同步）/ 存储与同步 / 关于 */
Item {
    id: page
    /* topPad：沉浸模式下避开状态栏 */
    property real topPad: 0
    /** 0=登录，1=邀请码注册 */
    property int authMode: 0
    /** 接口自检输出（只保留最近一次会话） */
    property alias debugLog: debugLogItem

    signal closeRequested()

    QtObject {
        id: debugLogItem
        property string text: ""
        function clear() { text = ""; }
    }

    readonly property var qualityOrder: ["128", "192", "320", "999"]
    readonly property var qualityNames: ({ "128": "标准", "192": "高品", "320": "极高", "999": "无损" })

    function qualityText(q) {
        return qualityNames[q] || q;
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#F7FAFF" }
            GradientStop { position: 0.55; color: "#EFF5FE" }
            GradientStop { position: 1.0; color: "#E6EFFC" }
        }
    }

    /* 细密雾点，避免整页死白 */
    Rectangle {
        anchors.fill: parent
        opacity: 0.5
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.rgba(0.72, 0.82, 1.0, 0.20) }
            GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.0) }
            GradientStop { position: 1.0; color: Qt.rgba(0.78, 0.74, 1.0, 0.16) }
        }
    }

    /* ---------------- 子页头：返回 + 标题 ---------------- */
    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: Theme.topBarH + page.topPad

        RowLayout {
            anchors.fill: parent
            anchors.topMargin: page.topPad
            anchors.leftMargin: 8
            anchors.rightMargin: Theme.pad

            Item {
                width: 34
                height: 34
                Icon {
                    anchors.centerIn: parent
                    kind: "back"
                    size: 19
                    tint: Theme.text
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.closeRequested()
                }
            }

            Text {
                Layout.fillWidth: true
                text: "设置"
                color: Theme.text
                font.pixelSize: 19
                font.bold: true
            }

            Text {
                text: "飞雪音乐"
                color: Theme.faint
                font.pixelSize: 11
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.hairLine
        }
    }

    Flickable {
        id: pageFlick
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        contentWidth: width
        contentHeight: settingsCol.height + 24
        /* 纵向单轴拖拽：横向拖动以前会被 ScrollView 内部 Flickable 抢走，手感发涩 */
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        /* 触摸手感：默认 flickDeceleration=1500 在内容多时像“拖重物”，
         * 降低到 900 让惯性更长更跟手，同时抬高最大速度上限避免快速拨动失效 */
        flickDeceleration: 1350
        maximumFlickVelocity: 4400
        pressDelay: 0
        pixelAligned: false
        onMovingChanged: {
            var w = page.Window.window
            if (w && w.setFlicking)
                w.setFlicking(moving)
        }
        clip: true
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            interactive: false
        }

        ColumnLayout {
            id: settingsCol
            width: pageFlick.width - Theme.pad * 2
            x: Theme.pad
            y: 12
            spacing: 12

            /* ---------------- 外观 ---------------- */
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: appearanceCol.height + 28
                radius: Theme.r
                color: Qt.rgba(1, 1, 1, 0.88)
                border.color: Theme.glassLine

                ColumnLayout {
                    id: appearanceCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 12

                    Text { text: "外观"; color: Theme.text; font.pixelSize: 15; font.bold: true }

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "毛玻璃透明度"; color: Theme.sub; font.pixelSize: 12 }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: Math.round(AppSettings.glassOpacity * 100) + "%"
                            color: Theme.accent
                            font.pixelSize: 12
                            font.bold: true
                        }
                    }

                    Slider {
                        id: glassSlider
                        Layout.fillWidth: true
                        Layout.preferredHeight: 28
                        from: 0.35
                        to: 1.0
                        stepSize: 0.01
                        value: AppSettings.glassOpacity
                        onMoved: AppSettings.glassOpacity = value

                        background: Rectangle {
                            x: glassSlider.leftPadding
                            y: glassSlider.topPadding + glassSlider.availableHeight / 2 - height / 2
                            width: glassSlider.availableWidth
                            height: 4
                            radius: 2
                            color: Qt.rgba(0.42, 0.52, 0.68, 0.22)

                            Rectangle {
                                width: glassSlider.visualPosition * parent.width
                                height: parent.height
                                radius: 2
                                color: Theme.accent
                            }
                        }
                        handle: Rectangle {
                            x: glassSlider.leftPadding + glassSlider.visualPosition * (glassSlider.availableWidth - width)
                            y: glassSlider.topPadding + glassSlider.availableHeight / 2 - height / 2
                            width: 18
                            height: 18
                            radius: 9
                            color: "#FFFFFF"
                            border.color: Theme.accent
                            border.width: 2
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Column {
                            spacing: 2
                            Text { text: "背景封面模糊"; color: Theme.text; font.pixelSize: 13 }
                            Text { text: "用当前封面做毛玻璃基底"; color: Theme.faint; font.pixelSize: 10 }
                        }
                        Item { Layout.fillWidth: true }
                        Rectangle {
                            width: 46
                            height: 26
                            radius: 13
                            color: AppSettings.blurBackground ? Theme.accent : Theme.line

                            Rectangle {
                                x: AppSettings.blurBackground ? parent.width - width - 3 : 3
                                y: 3
                                width: 20
                                height: 20
                                radius: 10
                                color: "#FFFFFF"
                                Behavior on x { NumberAnimation { duration: 120 } }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: AppSettings.blurBackground = !AppSettings.blurBackground
                            }
                        }
                    }

                    /* 首页榜单条数：20 / 30 / 50 */
                    RowLayout {
                        Layout.fillWidth: true
                        Column {
                            spacing: 2
                            Text { text: "榜单条数"; color: Theme.text; font.pixelSize: 13 }
                            Text { text: "首页三个榜单每次取多少首"; color: Theme.faint; font.pixelSize: 10 }
                        }
                        Item { Layout.fillWidth: true }
                        Row {
                            spacing: 8
                            Repeater {
                                model: [20, 30, 50]
                                Rectangle {
                                    width: 42
                                    height: 26
                                    radius: 13
                                    color: AppSettings.chartLimit === modelData
                                           ? Theme.accent
                                           : Qt.rgba(0.42, 0.52, 0.68, 0.12)
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData
                                        color: AppSettings.chartLimit === modelData ? "#FFFFFF" : Theme.sub
                                        font.pixelSize: 11
                                        font.bold: AppSettings.chartLimit === modelData
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: {
                                            if (AppSettings.chartLimit !== modelData) {
                                                AppSettings.chartLimit = modelData;
                                                MusicApi.loadPlaylist("3778678", modelData);
                                                MusicApi.loadPlaylist("19723756", modelData);
                                                MusicApi.loadPlaylist("3779629", modelData);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            /* ---------------- 播放音质 ---------------- */
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: playCol.height + 28
                radius: Theme.r
                color: Qt.rgba(1, 1, 1, 0.88)
                border.color: Theme.glassLine

                ColumnLayout {
                    id: playCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 10

                    Text { text: "播放音质"; color: Theme.text; font.pixelSize: 15; font.bold: true }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: page.qualityOrder
                            Rectangle {
                                Layout.fillWidth: true
                                height: 34
                                radius: 10
                                color: Player.quality === modelData ? Theme.accent : Theme.chipBg
                                Text {
                                    anchors.centerIn: parent
                                    text: page.qualityText(modelData)
                                    color: Player.quality === modelData ? "#FFFFFF" : Theme.sub
                                    font.pixelSize: 12
                                    font.bold: Player.quality === modelData
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Player.setQuality(modelData)
                                }
                            }
                        }
                    }
                }
            }

            /* ---------------- 下载 ---------------- */
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: downloadCol.height + 28
                radius: Theme.r
                color: Qt.rgba(1, 1, 1, 0.88)
                border.color: Theme.glassLine

                ColumnLayout {
                    id: downloadCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 10

                    Text { text: "下载"; color: Theme.text; font.pixelSize: 15; font.bold: true }
                    Text { text: "默认下载音质"; color: Theme.sub; font.pixelSize: 12 }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: ["follow", "128", "192", "320", "999"]
                            Rectangle {
                                width: 62
                                height: 32
                                radius: 9
                                color: AppSettings.downloadQuality === modelData ? Theme.accent : Theme.chipBg
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData === "follow" ? "跟随" : page.qualityText(modelData)
                                    color: AppSettings.downloadQuality === modelData ? "#FFFFFF" : Theme.sub
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: AppSettings.downloadQuality = modelData
                                }
                            }
                        }
                    }

                    Text { text: "下载目录"; color: Theme.sub; font.pixelSize: 12 }
                    Text {
                        Layout.fillWidth: true
                        text: AppSettings.effectiveDownloadDir()
                        color: Theme.faint
                        font.pixelSize: 10
                        wrapMode: Text.WrapAnywhere
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            Layout.fillWidth: true
                            height: 34
                            radius: 10
                            color: Theme.chipBg
                            Text {
                                anchors.centerIn: parent
                                text: "默认目录"
                                color: Theme.text
                                font.pixelSize: 11
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: AppSettings.downloadDir = ""
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: 34
                            radius: 10
                            color: Theme.chipBg
                            Text {
                                anchors.centerIn: parent
                                text: "公共 Music"
                                color: Theme.text
                                font.pixelSize: 11
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    var p = "/storage/emulated/0/Music";
                                    var err = AppSettings.testDownloadDir(p);
                                    if (err === "")
                                        AppSettings.downloadDir = p;
                                    else
                                        page.Window.window.showToast("该目录不可用：" + err);
                                }
                            }
                        }
                    }

                    TextField {
                        id: dirField
                        Layout.fillWidth: true
                        height: 40
                        placeholderText: "自定义目录，例如 /sdcard/Download/Music"
                        text: AppSettings.downloadDir
                        color: Theme.text
                        font.pixelSize: 12
                        leftPadding: 12
                        selectByMouse: true
                        background: Rectangle {
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.9)
                            border.color: dirField.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                            border.width: 1
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle {
                            Layout.fillWidth: true
                            height: 36
                            radius: 10
                            color: Theme.chipBg
                            Text {
                                anchors.centerIn: parent
                                text: Qt.platform.os === "android" ? "系统文件夹" : "选择文件夹"
                                color: Theme.text
                                font.pixelSize: 12
                                font.bold: true
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: folderDlg.open()
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 36
                            radius: 10
                            color: Theme.accent
                            Text {
                                anchors.centerIn: parent
                                text: "保存目录"
                                color: "#FFFFFF"
                                font.pixelSize: 12
                                font.bold: true
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    var err = AppSettings.testDownloadDir(dirField.text);
                                    if (err === "") {
                                        AppSettings.downloadDir = dirField.text;
                                        page.Window.window.showToast("下载目录已更新");
                                    } else {
                                        page.Window.window.showToast("目录不可用：" + err);
                                    }
                                }
                            }
                        }
                    }

                    /* 系统「选择文件夹」对话框：桌面用原生窗口；Android 交给系统 SAF 选择器 */
                    FolderDialog {
                        id: folderDlg
                        title: "选择下载目录"
                        acceptLabel: "使用这个文件夹"
                        rejectLabel: "取消"
                        onAccepted: {
                            var p = String(selectedFolder)
                            if (p.startsWith("file://"))
                                p = decodeURIComponent(p.substring(7))
                            var err = AppSettings.testDownloadDir(p)
                            if (err === "") {
                                AppSettings.downloadDir = p
                                dirField.text = p
                                page.Window.window.showToast("下载目录已更新")
                            } else {
                                page.Window.window.showToast("目录不可用：" + err)
                            }
                        }
                    }
                }
            }

            /* ---------------- 账户（登录 / 邀请码注册） ---------------- */
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: accountCol.height + 28
                radius: Theme.r
                color: Qt.rgba(1, 1, 1, 0.88)
                border.color: Theme.glassLine

                ColumnLayout {
                    id: accountCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "账户"; color: Theme.text; font.pixelSize: 15; font.bold: true }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: Auth.loggedIn ? "已登录" : "未登录"
                            color: Auth.loggedIn ? Theme.ok : Theme.faint
                            font.pixelSize: 11
                        }
                    }

                    /* 已登录 */
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        visible: Auth.loggedIn
                        Text {
                            text: Auth.email
                            color: Theme.text
                            font.pixelSize: 13
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: 36
                            radius: 10
                            color: Theme.chipBg
                            Text {
                                anchors.centerIn: parent
                                text: "退出登录"
                                color: Theme.danger
                                font.pixelSize: 12
                                font.bold: true
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Auth.logout()
                            }
                        }
                    }

                    /* 未登录：服务器地址 / 邮箱 / 密码 / 邀请码 */
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        visible: !Auth.loggedIn

                        Text {
                            text: "服务器地址（自建账号服务，可在 tools/auth-proxy 部署）"
                            color: Theme.sub
                            font.pixelSize: 10
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        TextField {
                            id: authServer
                            Layout.fillWidth: true
                            height: 38
                            placeholderText: "https://feixue-auth.你的账号.workers.dev"
                            text: Auth.baseUrl
                            color: Theme.text
                            font.pixelSize: 12
                            leftPadding: 12
                            selectByMouse: true
                            onEditingFinished: Auth.baseUrl = text
                            background: Rectangle {
                                radius: 10
                                color: Qt.rgba(1, 1, 1, 0.9)
                                border.color: authServer.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                            }
                        }

                        TextField {
                            id: authEmail
                            Layout.fillWidth: true
                            height: 38
                            placeholderText: "邮箱"
                            color: Theme.text
                            font.pixelSize: 12
                            leftPadding: 12
                            inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoPredictiveText
                            selectByMouse: true
                            background: Rectangle {
                                radius: 10
                                color: Qt.rgba(1, 1, 1, 0.9)
                                border.color: authEmail.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                            }
                        }

                        TextField {
                            id: authPassword
                            Layout.fillWidth: true
                            height: 38
                            placeholderText: "密码（至少 8 位）"
                            color: Theme.text
                            font.pixelSize: 12
                            leftPadding: 12
                            echoMode: TextInput.Password
                            selectByMouse: true
                            background: Rectangle {
                                radius: 10
                                color: Qt.rgba(1, 1, 1, 0.9)
                                border.color: authPassword.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                            }
                        }

                        TextField {
                            id: authInvite
                            Layout.fillWidth: true
                            height: 38
                            visible: page.authMode === 1
                            placeholderText: "邀请码（找管理员要）"
                            color: Theme.text
                            font.pixelSize: 12
                            leftPadding: 12
                            selectByMouse: true
                            background: Rectangle {
                                radius: 10
                                color: Qt.rgba(1, 1, 1, 0.9)
                                border.color: authInvite.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Rectangle {
                                Layout.fillWidth: true
                                height: 34
                                radius: 10
                                color: page.authMode === 0 ? Theme.accent : Theme.chipBg
                                Text {
                                    anchors.centerIn: parent
                                    text: "登录"
                                    color: page.authMode === 0 ? "#FFFFFF" : Theme.sub
                                    font.pixelSize: 12
                                    font.bold: page.authMode === 0
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: page.authMode = 0
                                }
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                height: 34
                                radius: 10
                                color: page.authMode === 1 ? Theme.accent : Theme.chipBg
                                Text {
                                    anchors.centerIn: parent
                                    text: "邀请码注册"
                                    color: page.authMode === 1 ? "#FFFFFF" : Theme.sub
                                    font.pixelSize: 12
                                    font.bold: page.authMode === 1
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: page.authMode = 1
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 38
                            radius: 10
                            color: Auth.busy ? Qt.rgba(0.24, 0.43, 0.94, 0.55) : Theme.accent
                            Text {
                                anchors.centerIn: parent
                                text: Auth.busy ? "处理中…"
                                    : (page.authMode === 0 ? "登录" : "注册并登录")
                                color: "#FFFFFF"
                                font.pixelSize: 12
                                font.bold: true
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: !Auth.busy
                                onClicked: {
                                    Auth.baseUrl = authServer.text;
                                    if (page.authMode === 0)
                                        Auth.login(authEmail.text, authPassword.text);
                                    else
                                        Auth.registerAccount(authEmail.text, authPassword.text,
                                                             authInvite.text);
                                }
                            }
                        }
                    }
                }
            }

            /* ---------------- 存储与同步 ---------------- */
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: storageCol.height + 28
                radius: Theme.r
                color: Qt.rgba(1, 1, 1, 0.88)
                border.color: Theme.glassLine

                ColumnLayout {
                    id: storageCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "存储与同步"; color: Theme.text; font.pixelSize: 15; font.bold: true }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: Sync.lastSync ? "上次 " + Sync.lastSync : "未同步"
                            color: Theme.faint
                            font.pixelSize: 10
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: [
                                { v: "local", label: "本地" },
                                { v: "webdav", label: "WebDAV" },
                                { v: "cloud", label: "云数据库" }
                            ]
                            Rectangle {
                                Layout.fillWidth: true
                                height: 34
                                radius: 10
                                color: Sync.mode === modelData.v ? Theme.accent : Theme.chipBg
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    color: Sync.mode === modelData.v ? "#FFFFFF" : Theme.sub
                                    font.pixelSize: 12
                                    font.bold: Sync.mode === modelData.v
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Sync.mode = modelData.v
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: Sync.status
                        color: Sync.busy ? Theme.accent : Theme.sub
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }

                    /* WebDAV 配置 */
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        visible: Sync.mode === "webdav"

                        Text { text: "WebDAV 目录地址"; color: Theme.sub; font.pixelSize: 11 }
                        TextField {
                            Layout.fillWidth: true
                            height: 40
                            text: Sync.webdavUrl
                            placeholderText: "https://dav.jianguoyun.com/dav/feixue/"
                            color: Theme.text
                            font.pixelSize: 12
                            leftPadding: 12
                            background: Rectangle {
                                radius: 10
                                color: Qt.rgba(1, 1, 1, 0.9)
                                border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                            }
                            onEditingFinished: Sync.webdavUrl = text
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Text { text: "用户名"; color: Theme.sub; font.pixelSize: 11 }
                                TextField {
                                    Layout.fillWidth: true
                                    height: 40
                                    text: Sync.username
                                    placeholderText: "邮箱 / 账号"
                                    color: Theme.text
                                    font.pixelSize: 12
                                    leftPadding: 10
                                    background: Rectangle {
                                        radius: 10
                                        color: Qt.rgba(1, 1, 1, 0.9)
                                        border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                                    }
                                    onEditingFinished: Sync.username = text
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Text { text: "密码 / 应用密码"; color: Theme.sub; font.pixelSize: 11 }
                                TextField {
                                    Layout.fillWidth: true
                                    height: 40
                                    text: Sync.password
                                    placeholderText: "应用密码"
                                    echoMode: TextInput.Password
                                    color: Theme.text
                                    font.pixelSize: 12
                                    leftPadding: 10
                                    background: Rectangle {
                                        radius: 10
                                        color: Qt.rgba(1, 1, 1, 0.9)
                                        border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                                    }
                                    onEditingFinished: Sync.password = text
                                }
                            }
                        }
                    }

                    /* 云数据库配置 */
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        visible: Sync.mode === "cloud"

                        Text { text: "JSON 端点地址（GET / PUT 或 POST）"; color: Theme.sub; font.pixelSize: 11 }
                        TextField {
                            Layout.fillWidth: true
                            height: 40
                            text: Sync.cloudUrl
                            placeholderText: "https://your-worker.workers.dev/library"
                            color: Theme.text
                            font.pixelSize: 12
                            leftPadding: 12
                            background: Rectangle {
                                radius: 10
                                color: Qt.rgba(1, 1, 1, 0.9)
                                border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                            }
                            onEditingFinished: Sync.cloudUrl = text
                        }

                        Text { text: "访问令牌（Bearer，可留空）"; color: Theme.sub; font.pixelSize: 11 }
                        TextField {
                            Layout.fillWidth: true
                            height: 40
                            text: Sync.cloudToken
                            echoMode: TextInput.Password
                            color: Theme.text
                            font.pixelSize: 12
                            leftPadding: 12
                            background: Rectangle {
                                radius: 10
                                color: Qt.rgba(1, 1, 1, 0.9)
                                border.color: parent.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                                border.width: 1
                            }
                            onEditingFinished: Sync.cloudToken = text
                        }
                    }

                    /* 音乐文件同步到 WebDAV */
                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: Theme.hairLine
                        visible: Sync.mode === "webdav"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: Sync.mode === "webdav"
                        Column {
                            spacing: 2
                            Text { text: "下载的音乐同步到 WebDAV"; color: Theme.text; font.pixelSize: 13 }
                            Text {
                                text: "本地保留，下载完成自动推送到 <目录>/music/"
                                color: Theme.faint
                                font.pixelSize: 10
                            }
                        }
                        Item { Layout.fillWidth: true }
                        Rectangle {
                            width: 46
                            height: 26
                            radius: 13
                            color: AppSettings.webdavSyncMusic ? Theme.accent : Theme.line

                            Rectangle {
                                x: AppSettings.webdavSyncMusic ? parent.width - width - 3 : 3
                                y: 3
                                width: 20
                                height: 20
                                radius: 10
                                color: "#FFFFFF"
                                Behavior on x { NumberAnimation { duration: 120 } }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: AppSettings.webdavSyncMusic = !AppSettings.webdavSyncMusic
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: Sync.mode === "webdav"
                        Column {
                            spacing: 2
                            Text { text: "仅下载到 WebDAV"; color: Theme.text; font.pixelSize: 13 }
                            Text {
                                text: "不占本地空间：上传成功后自动删除本地文件"
                                color: Theme.faint
                                font.pixelSize: 10
                            }
                        }
                        Item { Layout.fillWidth: true }
                        Rectangle {
                            width: 46
                            height: 26
                            radius: 13
                            color: AppSettings.webdavOnlyDownload ? Theme.accent : Theme.line

                            Rectangle {
                                x: AppSettings.webdavOnlyDownload ? parent.width - width - 3 : 3
                                y: 3
                                width: 20
                                height: 20
                                radius: 10
                                color: "#FFFFFF"
                                Behavior on x { NumberAnimation { duration: 120 } }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: AppSettings.webdavOnlyDownload = !AppSettings.webdavOnlyDownload
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: Sync.mode === "webdav" && AppSettings.webdavOnlyDownload
                        text: "已开启：下载只进 WebDAV，本地不再保留文件"
                        color: Theme.accent
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }

                    RowLayout {

                        Rectangle {
                            Layout.fillWidth: true
                            height: 34
                            radius: 10
                            color: Theme.chipBg
                            Text {
                                anchors.centerIn: parent
                                text: "测试连接"
                                color: Theme.text
                                font.pixelSize: 11
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Sync.test()
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: 34
                            radius: 10
                            color: Theme.chipBg
                            opacity: Sync.busy ? 0.5 : 1
                            Text {
                                anchors.centerIn: parent
                                text: "上传曲库"
                                color: Theme.text
                                font.pixelSize: 11
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Sync.upload()
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: 34
                            radius: 10
                            color: Theme.chipBg
                            opacity: Sync.busy ? 0.5 : 1
                            Text {
                                anchors.centerIn: parent
                                text: "下载曲库"
                                color: Theme.text
                                font.pixelSize: 11
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Sync.download()
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 36
                        radius: 10
                        visible: Sync.mode === "webdav"
                        color: Theme.accent
                        opacity: Sync.busy ? 0.6 : 1
                        Text {
                            anchors.centerIn: parent
                            text: Sync.busy ? "正在同步…" : "立即同步下载的音乐"
                            color: Sync.mode === "webdav" ? "#FFFFFF" : Theme.faint
                            font.pixelSize: 12
                            font.bold: true
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: Sync.uploadDownloads(AppSettings.effectiveDownloadDir())
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 36
                        radius: 10
                        color: Qt.rgba(1, 1, 1, 0.92)
                        border.color: Theme.accent
                        border.width: 1
                        Text {
                            anchors.centerIn: parent
                            text: "保存配置"
                            color: Theme.accent
                            font.pixelSize: 12
                            font.bold: true
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                Sync.save();
                                page.Window.window.showToast("同步配置已保存");
                            }
                        }
                    }
                }
            }

            /* ---------------- 接口调试（自建服务端联调） ---------------- */
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: debugCol.height + 28
                radius: Theme.r
                color: Qt.rgba(1, 1, 1, 0.88)
                border.color: Theme.glassLine

                ColumnLayout {
                    id: debugCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 10

                    Text { text: "接口调试"; color: Theme.text; font.pixelSize: 15; font.bold: true }
                    Text {
                        text: "仅用于自建接口联调。开启后 429 不再降频/退避，而是换方法强制重打，便于在服务端日志里顺着查。"
                        color: Theme.faint
                        font.pixelSize: 10
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: "忽略 429（强制调用）"
                            color: Theme.text
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            width: 46
                            height: 26
                            radius: 13
                            color: MusicApi.ignore429 ? Theme.danger : Theme.line

                            Rectangle {
                                x: MusicApi.ignore429 ? parent.width - width - 3 : 3
                                y: 3
                                width: 20
                                height: 20
                                radius: 10
                                color: "#FFFFFF"
                                Behavior on x { NumberAnimation { duration: 120 } }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: MusicApi.ignore429 = !MusicApi.ignore429
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "429 后改用 POST → 再 GET+时间戳，最多重试 60 次（间隔 800ms）"
                        color: Theme.faint
                        font.pixelSize: 10
                        wrapMode: Text.Wrap
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: "源站直连（绕过 CDN / Cloudflare）"
                            color: Theme.text
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            width: 46
                            height: 26
                            radius: 13
                            color: MusicApi.originDirect ? Theme.accent : Theme.line

                            Rectangle {
                                x: MusicApi.originDirect ? parent.width - width - 3 : 3
                                y: 3
                                width: 20
                                height: 20
                                radius: 10
                                color: "#FFFFFF"
                                Behavior on x { NumberAnimation { duration: 120 } }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: MusicApi.originDirect = !MusicApi.originDirect
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "连源站 IP，Host / SNI 仍用域名；可绕开 CDN 边缘的 429，但源站自己故障（如 521）时无效"
                        color: Theme.faint
                        font.pixelSize: 10
                        wrapMode: Text.Wrap
                    }

                    TextField {
                        Layout.fillWidth: true
                        height: 38
                        placeholderText: "源站地址，例如 1.2.3.4 或 1.2.3.4:8443"
                        text: MusicApi.originAddress
                        color: Theme.text
                        font.pixelSize: 12
                        leftPadding: 12
                        selectByMouse: true
                        onEditingFinished: MusicApi.originAddress = text
                        background: Rectangle {
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.9)
                            border.color: Qt.rgba(0.60, 0.68, 0.83, 0.55)
                            border.width: 1
                        }
                    }

                    TextField {
                        Layout.fillWidth: true
                        height: 38
                        placeholderText: "Host / SNI 域名（留空则用接口基址的域名）"
                        text: MusicApi.originHost
                        color: Theme.text
                        font.pixelSize: 12
                        leftPadding: 12
                        selectByMouse: true
                        onEditingFinished: MusicApi.originHost = text
                        background: Rectangle {
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.9)
                            border.color: Qt.rgba(0.60, 0.68, 0.83, 0.55)
                            border.width: 1
                        }
                    }

                    Text {
                        text: "接口基址（改完立即生效，留空恢复默认）"
                        color: Theme.sub
                        font.pixelSize: 10
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    TextField {
                        id: apiBaseField
                        Layout.fillWidth: true
                        height: 38
                        placeholderText: "https://music-api.gdstudio.xyz/api.php"
                        text: MusicApi.baseUrl
                        color: Theme.text
                        font.pixelSize: 12
                        leftPadding: 12
                        selectByMouse: true
                        onEditingFinished: MusicApi.baseUrl = text
                        background: Rectangle {
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.9)
                            border.color: apiBaseField.activeFocus ? Theme.accent : Qt.rgba(0.60, 0.68, 0.83, 0.55)
                            border.width: 1
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Text {
                            text: "连发自检"
                            color: Theme.text
                            font.pixelSize: 12
                        }
                        Item { Layout.fillWidth: true }
                        Repeater {
                            model: [3, 5, 10]
                            delegate: Rectangle {
                                height: 30
                                width: 44
                                radius: 9
                                color: Theme.chipBg
                                Text {
                                    anchors.centerIn: parent
                                    text: "×" + modelData
                                    color: Theme.sub
                                    font.pixelSize: 11
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        debugLog.clear();
                                        MusicApi.probeApi("347230", "netease", "320", modelData);
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 96
                        radius: 10
                        color: Qt.rgba(0.97, 0.98, 1.0, 0.92)
                        border.color: Theme.glassLine

                        Flickable {
                            anchors.fill: parent
                            anchors.margins: 8
                            clip: true
                            flickableDirection: Flickable.VerticalFlick
                            boundsBehavior: Flickable.StopAtBounds
                            contentHeight: debugText.height
                            Text {
                                id: debugText
                                width: parent.width
                                text: debugLog.text.length ? debugLog.text : "点上面的按钮开始自检，结果会逐条显示在这里"
                                color: Theme.sub
                                font.pixelSize: 10
                                font.family: "monospace"
                                wrapMode: Text.WrapAnywhere
                                lineHeight: 1.35
                            }
                        }
                    }

                    property string probeText: ""

                    Connections {
                        target: MusicApi
                        function onProbeLine(text) {
                            debugLog.text += text + "\n";
                        }
                    }
                }
            }

            /* ---------------- 关于 ---------------- */
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: aboutCol.height + 28
                radius: Theme.r
                color: Qt.rgba(1, 1, 1, 0.88)
                border.color: Theme.glassLine

                ColumnLayout {
                    id: aboutCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 8

                    Text { text: "关于"; color: Theme.text; font.pixelSize: 15; font.bold: true }
                    Text {
                        text: "飞雪音乐 v" + AppSettings.appVersion + "（Qt 6.8.3 · "
                              + (Qt.platform.os === "android" ? "Android"
                                 : Qt.platform.os === "windows" ? "Windows"
                                 : Qt.platform.os) + "）"
                        color: Theme.sub
                        font.pixelSize: 12
                    }
                    Text {
                        text: "开发者：JuValka　·　开源协议：CC BY-NC-SA 4.0"
                        color: Theme.sub
                        font.pixelSize: 12
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "本应用为独立的音乐客户端，音乐数据来自 GD音乐台（music.gdstudio.xyz），不存储音频本身，也不破解任何版权保护。"
                        color: Theme.sub
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        lineHeight: 1.3
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: Theme.hairLine
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "版权与来源"
                        color: Theme.text
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        /* 正文来自 README 的「版权与来源」章节：联网取仓库 README，失败回退本地缓存 / 内置文案 */
                        text: AppSettings.copyrightText
                        color: Theme.sub
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        lineHeight: 1.35
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: Theme.hairLine
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "免责声明"
                        color: Theme.text
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        /* 正文来自 README 的「免责声明」章节 */
                        text: AppSettings.disclaimerText
                        color: Theme.sub
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        lineHeight: 1.35
                    }
                }
            }

            Item { Layout.preferredHeight: 20; Layout.fillWidth: true }
        }
    }
}

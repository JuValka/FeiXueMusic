import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Window
import Solara

ApplicationWindow {
    id: root

    visible: true
    width: 400
    height: 820
    color: Theme.bg
    title: "飞雪音乐"

    /* 0 = 首页（推荐 + 榜单） / 1 = 播放页（不占底栏） / 2 = 我的页 */
    property int page: 0
    property bool settingsOpen: false
    /* 上一次在根页面按返回的时间（毫秒），用于「再按一次返回桌面」 */
    property double lastBackMs: 0
    /* 列表/设置页正在拖动：降低全屏模糊开销，保证跟手 */
    property bool flickingNow: false
    function setFlicking(on) {
        if (flickingNow !== !!on)
            flickingNow = !!on
    }

    /* 正在退出：内容淡出后再真正 quit */
    property bool quitting: false
    Timer {
        id: quitTimer
        interval: 170
        onTriggered: Qt.quit()
    }

    /* 通知原生层「界面已就绪」：Android 启动页要等这个信号才撤，避免撤早了露白底 */
    Timer {
        id: uiReadyTimer
        interval: 260
        onTriggered: SystemBar.markUiReady()
    }

    /* 播放页进入 / 退出进度：驱动淡入 + 上移 + 轻微缩放 */
    property real playProg: root.page === 1 ? 1 : 0
    Behavior on playProg {
        NumberAnimation { duration: 230; easing.type: Easing.OutCubic }
    }

    /* 状态栏 / 导航栏跟随当前画面：状态栏走沉浸（透明），导航栏取底部色 */
    property real sysTopInset: SystemBar.topInset / (Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1)
    /* 顶栏 / 设置子页头共用的状态栏留白：回收 10dp，让标题贴近系统图标 */
    property real headerPad: Math.max(0, sysTopInset - 10)

    function refreshSystemBars() {
        barSyncTimer.restart();
        barSyncLate.restart();
    }

    Timer {
        id: barSyncTimer
        interval: 160
        onTriggered: SystemBar.refreshBars(root, 8)
    }
    Timer {
        id: barSyncLate
        interval: 620
        onTriggered: SystemBar.refreshBars(root, 8)
    }

    onPageChanged: refreshSystemBars()
    onSettingsOpenChanged: refreshSystemBars()
    Component.onCompleted: {
        SystemBar.enableEdgeToEdge()
        refreshSystemBars()
        uiReadyTimer.start()
    }

    /* 接口失败要让人看见：以前只写日志，页面就是“一直加载中” */
    Connections {
        target: MusicApi
        function onFailed(message) {
            if (root.quitting)
                return;
            var t = String(message || "")
            if (t.length > 42)
                t = t.substring(0, 42) + "…"
            root.showToast(t === "" ? "接口请求失败" : t)
        }
    }

    function showToast(msg) {
        if (!msg)
            return;
        toastLabel.text = msg;
        toastLayer.opacity = 1.0;
        toastTimer.restart();
    }

    function openSettings() {
        settingsOpen = true;
        settingsPopup.open();
    }

    function closeSettings() {
        settingsOpen = false;
        settingsPopup.close();
    }

    /** 返回键：设置页 → 全屏歌词/播放列表/搜索 → 我的子页 → 播放页 → 首页；首页再按则交给系统 */
    function handleBack() {
        if (settingsOpen) {
            closeSettings();
            return true;
        }
        if (fullLyrics.opened) {
            fullLyrics.close();
            return true;
        }
        if (queueDrawer.opened) {
            queueDrawer.close();
            return true;
        }
        if (searchOverlay.opened) {
            searchOverlay.close();
            return true;
        }
        if (root.page === 2 && minePage.subPage !== 0) {
            minePage.subPage = 0;
            return true;
        }
        if (root.page === 1) {
            root.page = 0;
            return true;
        }
        if (root.page === 2) {
            root.page = 0;
            return true;
        }
        /* 已经在根页面：第一次给提示，2 秒内再按才真的退出（避免误触直接回桌面） */
        var now = Date.now();
        if (now - root.lastBackMs < 2000) {
            root.lastBackMs = 0;
            if (Qt.platform.os === "android") {
                /* 安卓：退到后台继续放歌，不结束进程 */
                SystemBar.moveToBackground();
                root.showToast("已退到后台，音乐继续播放");
                return true;
            }
            /* 桌面：先把内容淡掉再退出，避免 surface 消失前露一帧白底 */
            root.quitting = true;
            quitTimer.restart();
            return true;
        }
        root.lastBackMs = now;
        root.showToast(Qt.platform.os === "android"
                       ? "再按一次退到后台（音乐继续播放）"
                       : "再按一次返回桌面");
        return true;
    }

    /* ---------------- 背景：封面浓雾 + 冷调雾蓝 ---------------- */
    background: Item {
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.bgTop }
                GradientStop { position: 0.45; color: Theme.bg }
                GradientStop { position: 1.0; color: Theme.bgBottom }
            }
        }

        Image {
            id: bgCover
            anchors.fill: parent
            source: Player.coverUrl
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            visible: false
        }

        MultiEffect {
            anchors.fill: parent
            source: bgCover
            visible: AppSettings.blurBackground && bgCover.status === Image.Ready && Player.coverUrl !== ""
            blurEnabled: true
            /* 96 的全屏模糊在安卓上等于每帧重算一个超大核，滑动直接掉帧；
             * 36 + 下方的白色雾层视觉几乎无差，但帧率稳定得多 */
            blurMax: root.flickingNow ? 12 : 36
            blur: 1.0
            saturation: -0.10
            brightness: 0.06
            opacity: 0.95

            Behavior on opacity { NumberAnimation { duration: 400 } }
        }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(0.96, 0.97, 1.0, 0.50) }
                GradientStop { position: 0.5; color: Qt.rgba(0.93, 0.96, 1.0, 0.38) }
                GradientStop { position: 1.0; color: Qt.rgba(0.88, 0.93, 1.0, 0.44) }
            }
        }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop { position: 0.0; color: Qt.rgba(0.62, 0.76, 1.0, 0.22) }
                GradientStop { position: 0.35; color: Qt.rgba(1, 1, 1, 0.0) }
                GradientStop { position: 0.78; color: Qt.rgba(0.72, 0.66, 1.0, 0.10) }
                GradientStop { position: 1.0; color: Qt.rgba(0.55, 0.70, 1.0, 0.20) }
            }
        }
    }

    header: TopBar {
        topPad: root.headerPad
        onSearchClicked: searchOverlay.open()
        onMenuClicked: root.openSettings()
    }

    /* ---------------- 内容区（三层叠放，播放页带动画） ---------------- */
    Item {
        id: content
        anchors.fill: parent
        opacity: root.quitting ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

        /* 首页 */
        HomePage {
            anchors.fill: parent
            anchors.bottomMargin: root.page === 1 ? 0 : Theme.navH + Theme.floatH + 24
            visible: root.page === 0 && root.playProg < 0.99
            enabled: root.page === 0
            opacity: root.page === 0 ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 160 } }
            onSearchRequested: searchOverlay.open()
            onOpenPlayer: root.page = 1
        }

        /* 我的 */
        MinePage {
            id: minePage
            anchors.fill: parent
            anchors.bottomMargin: root.page === 1 ? 0 : Theme.navH + Theme.floatH + 24
            visible: root.page === 2 && root.playProg < 0.99
            enabled: root.page === 2
            opacity: root.page === 2 ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 160 } }
            onOpenPlayer: root.page = 1
        }

        /* 播放页：淡入 + 从下往上 + 轻微放大 */
        PlayPage {
            id: playPage
            anchors.fill: parent
            visible: root.playProg > 0.01
            enabled: root.page === 1
            opacity: root.playProg
            y: 26 * (1 - root.playProg)
            scale: 0.975 + 0.025 * root.playProg
            transformOrigin: Item.Center
            onOpenQueue: queueDrawer.open()
            onOpenLyrics: fullLyrics.open()
        }
    }

    /* ---------------- 悬浮播放控制器（首页 / 我的页；播放页内不显示） ---------------- */
    PlayerBar {
        id: floatingBar
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: bottomNav.top
        anchors.bottomMargin: 10
        width: parent.width - 32
        visible: root.page !== 1
        opacity: visible ? 1 : 0
        onOpenQueue: queueDrawer.open()
        onOpenPlayer: root.page = 1
    }

    /* ---------------- 底栏两菜单（播放页隐藏） ---------------- */
    BottomNav {
        id: bottomNav
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        currentPage: root.page
        visible: root.page !== 1
        onPageRequested: function (p) { root.page = p; }
    }

    /* 账号操作结果统一走 toast */
    Connections {
        target: Auth
        function onAuthFinished(ok, message) {
            if (message && message.length)
                root.showToast(message);
        }
    }

    /* 返回键：C++ 层拦截后再问 QML，弹层有焦点时也能收到 */
    Connections {
        target: BackKey
        function onBackPressed() {
            /* 注意：BackKey.handled 是 Q_PROPERTY，必须在 QML 里用赋值语法，
             * 直接调 setHandled() 会 TypeError，导致事件被当“没人处理”而退回桌面 */
            BackKey.handled = root.handleBack();
        }
    }

    /* 返回键统一由 C++ 的 BackKeyFilter 处理（KeyPress 一次），
     * 这里不能再挂 Keys.onReleased：否则一次按键会被处理两次，
     * 表现为“从子页返回主页时也弹出‘再按一次返回桌面’”。 */

    /* ---------------- 设置子页（全屏覆盖，含顶栏） ---------------- */
    Popup {
        id: settingsPopup
        parent: Overlay.overlay
        width: parent ? parent.width : 400
        height: parent ? parent.height : 800
        x: 0
        y: 0
        padding: 0
        modal: true
        closePolicy: Popup.NoAutoClose

        background: Rectangle { color: "#F6FAFF" }

        enter: Transition {
            NumberAnimation { property: "x"; from: settingsPopup.width * 0.22; to: 0; duration: 190; easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "x"; from: 0; to: settingsPopup.width * 0.22; duration: 150; easing.type: Easing.InCubic }
        }

        contentItem: SettingsPage {
            topPad: root.headerPad
            onCloseRequested: root.closeSettings()
        }
    }

    QueueDrawer { id: queueDrawer }
    SearchOverlay { id: searchOverlay; topPad: root.sysTopInset; onSongPicked: root.page = 1 }
    FullLyrics { id: fullLyrics; topPad: root.sysTopInset }

    /* ---------------- Toast ---------------- */
    Item {
        id: toastLayer
        anchors.fill: parent
        z: 999
        opacity: 0
        visible: opacity > 0

        Behavior on opacity { NumberAnimation { duration: 180 } }

        Rectangle {
            id: toastBox
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.page === 1 ? 120 : Theme.navH + Theme.floatH + 26
            width: Math.min(toastLabel.implicitWidth + 34, parent.width - 48)
            height: 38
            radius: 19
            color: Theme.glassCard
            border.color: Theme.glassLine

            Text {
                id: toastLabel
                anchors.centerIn: parent
                width: parent.width - 24
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                color: Theme.text
                font.pixelSize: 12
            }
        }
    }

    Timer {
        id: toastTimer
        interval: 2200
        onTriggered: toastLayer.opacity = 0
    }

    /* ---------------- 启动图：沿用同色系雾蓝，图标 + 名称，1.1s 后淡出 ---------------- */
    Item {
        id: splash
        parent: Overlay.overlay          /* 放在窗口 overlay 上，连 header 一起盖住 */
        anchors.fill: parent
        z: 9999
        opacity: 1
        /* Android 由原生启动页（FeiXueActivity）负责，这里只在桌面端显示，避免两套启动图切换闪烁 */
        visible: Qt.platform.os !== "android"

        Behavior on opacity { NumberAnimation { duration: 380; easing.type: Easing.OutCubic } }

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.bgTop }
                GradientStop { position: 0.55; color: Theme.bg }
                GradientStop { position: 1.0; color: Theme.bgBottom }
            }
        }

        /* 两团极淡的冷蓝 / 淡紫光斑，呼应毛玻璃背景 */
        Rectangle {
            width: parent.width * 0.9; height: width; radius: width / 2
            x: -width * 0.35; y: -height * 0.18
            color: Qt.rgba(0.24, 0.43, 0.94, 0.10)
        }
        Rectangle {
            width: parent.width * 0.8; height: width; radius: width / 2
            x: parent.width - width * 0.55; y: parent.height - height * 0.72
            color: Qt.rgba(0.49, 0.36, 0.96, 0.10)
        }

        Column {
            anchors.centerIn: parent
            spacing: 16

            Image {
                width: 116; height: 116
                anchors.horizontalCenter: parent.horizontalCenter
                source: "qrc:/qt/qml/Solara/assets/logo.png"
                fillMode: Image.PreserveAspectFit
                sourceSize.width: 232
                sourceSize.height: 232
                asynchronous: false
                cache: true
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "飞雪音乐"
                color: Theme.text
                font.pixelSize: 22
                font.bold: true
                font.letterSpacing: 2
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "极简 · 毛玻璃 · 无损"
                color: Theme.faint
                font.pixelSize: 11
                font.letterSpacing: 1
            }
        }
    }

    Timer {
        interval: 1100
        running: Qt.platform.os !== "android"
        onTriggered: splash.opacity = 0
    }
    Timer {
        interval: 1550
        running: Qt.platform.os !== "android"
        onTriggered: splash.visible = false
    }

    Connections {
        target: Player
        function onToast(message) { root.showToast(message); }
        function onCoverUrlChanged() { root.refreshSystemBars(); }
        function onSongStarted() { root.refreshSystemBars(); }
    }

    Connections {
        target: AppSettings
        function onGlassOpacityChanged() { root.refreshSystemBars(); }
    }

    Connections {
        target: Library
        function onToast(message) { root.showToast(message); }
    }
}

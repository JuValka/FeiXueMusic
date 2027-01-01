pragma Singleton
import QtQuick
import Solara

QtObject {
    id: theme

    /* ---------------- 底色：冷调雾蓝（不是纯白） ---------------- */

    readonly property color bg:        "#DCE6F6"
    readonly property color bgTop:     "#EDF3FD"
    readonly property color bgBottom:  "#CFDCED"
    readonly property color panel:     "#EEF3FB"
    readonly property color card:      "#FFFFFF"
    readonly property color cardHi:    "#E7EEF9"
    readonly property color text:      "#131B28"
    readonly property color sub:       "#4E5A6C"
    readonly property color faint:     "#8E9AAC"
    readonly property color line:      "#D3DEEC"
    readonly property color accent:    "#3C6DF0"
    readonly property color accent2:   "#7C5CF5"
    readonly property color danger:    "#E5484D"
    readonly property color ok:        "#1FA97B"

    readonly property int r:        20
    readonly property int pad:      18
    readonly property int navH:     62
    readonly property int barH:     116
    readonly property int floatH:   74

    /** 顶栏内容高度（首页 TopBar 与设置子页头共用，保证两处高度完全一致） */
    readonly property real topBarH: 45

    /* ---------------- 毛玻璃 ---------------- */

    /** 面板不透明度（设置页可调，0.35 ~ 1.0） */
    readonly property real glass: AppSettings.glassOpacity
    /** 卡片不透明度略高于面板，保证文字可读 */
    readonly property real cardAlpha: Math.min(1.0, glass + 0.12)

    /** 雾面面板：不是纯白，带一点冷蓝，才透出底下封面的颜色 */
    readonly property color glassPanel: Qt.rgba(0.90, 0.94, 1.0, Math.max(0.14, glass * 0.52))
    /** 雾面卡片 */
    readonly property color glassCard: Qt.rgba(0.95, 0.97, 1.0, Math.max(0.26, cardAlpha * 0.74))
    /** 卡片内更淡的方块（chip / 按钮） */
    readonly property color chipBg: Qt.rgba(0.86, 0.91, 1.0, Math.max(0.22, glass * 0.42))
    /** 描边：浅底上一圈雾面高光 */
    readonly property color glassLine: Qt.rgba(1, 1, 1, 0.62 + 0.2 * glass)
    /** 细分割线（灰蓝） */
    readonly property color hairLine: Qt.rgba(0.40, 0.48, 0.60, 0.20)
    /** 顶部高光 */
    readonly property color glassSheen: Qt.rgba(1, 1, 1, 0.5 + 0.2 * glass)
    /** 卡片下方的柔和投影（用半透明矩形做廉价阴影） */
    readonly property color shadow: Qt.rgba(0.24, 0.34, 0.52, 0.13)
    /** 封面占位底：中性灰蓝，避免出现一块青一块蓝 */
    readonly property color placeholderTop:  Qt.rgba(0.86, 0.90, 0.97, 1.0)
    readonly property color placeholderBottom: Qt.rgba(0.78, 0.84, 0.94, 1.0)
}

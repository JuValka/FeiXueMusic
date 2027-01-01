#pragma once

#include <QColor>
#include <QObject>

/* 系统栏（状态栏 / 导航栏）适配。
 * Android 下走「内容延伸到状态栏」：状态栏透明 + 布局占满全屏，页面自身颜色即状态栏颜色，
 * 天然与界面一致；导航栏仍按底部取色，保持与页面底边无缝。
 * 其它平台全部为空实现。
 */
class SystemBar : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int topInset READ topInset NOTIFY topInsetChanged)   // 状态栏高度，物理像素
public:
    explicit SystemBar(QObject *parent = nullptr);

    int topInset() const { return _topInset; }

    /* 开启状态栏沉浸：透明状态栏 + LAYOUT_FULLSCREEN，并读取状态栏高度 */
    Q_INVOKABLE void enableEdgeToEdge();

    /* 直接指定颜色（非 Android / 兜底用） */
    Q_INVOKABLE void apply(const QColor &statusColor, const QColor &navColor);

    /* 抓一帧窗口：顶部色带用于决定图标明暗，底部色带作为导航栏颜色 */
    Q_INVOKABLE void refreshBars(QObject *window, int band = 8);

    /* 关闭原生启动页（Qt 首帧画出后调用，避免 Surface 首帧黑屏） */
    static void dismissNativeSplash();

    /* 退到后台（Android: moveTaskToBack）：进程与播放服务都活着，音乐不中断 */
    Q_INVOKABLE void moveToBackground();

    /* QML 侧内容真正绘制完成时调用：原生启动页要等这个信号 + 若干帧才撤 */
    Q_INVOKABLE void markUiReady();
    static bool uiReady();

signals:
    void topInsetChanged();

private:
    void pushToAndroid(const QColor &status, const QColor &nav, bool lightIcons);
    QColor _lastStatus;
    QColor _lastNav;
    int _topInset = 0;
    bool _edgeToEdge = false;
};

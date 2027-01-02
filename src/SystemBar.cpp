#include "SystemBar.h"

#include <QImage>
#include <QQuickWindow>
#include <QtMath>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QGuiApplication>
#include <QtCore/qnativeinterface.h>
#endif

namespace {

// 取图片某一横条的平均色（忽略完全透明的像素）
QColor averageBand(const QImage &img, int y0, int height)
{
    if (img.isNull())
        return QColor();

    const int top = qBound(0, y0, img.height() - 1);
    const int bottom = qBound(top + 1, y0 + height, img.height());

    qint64 r = 0, g = 0, b = 0, n = 0;
    const int stepX = qMax(1, img.width() / 64);
    const int stepY = qMax(1, (bottom - top) / 8);
    for (int y = top; y < bottom; y += stepY) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); x += stepX) {
            const QRgb px = line[x];
            if (qAlpha(px) < 8)
                continue;
            r += qRed(px);
            g += qGreen(px);
            b += qBlue(px);
            ++n;
        }
    }
    if (n == 0)
        return QColor();
    return QColor(static_cast<int>(r / n), static_cast<int>(g / n), static_cast<int>(b / n));
}

// 亮底用深色图标
bool needsDarkIcons(const QColor &c)
{
    const double l = 0.2126 * c.redF() + 0.7152 * c.greenF() + 0.0722 * c.blueF();
    return l > 0.62;
}

} // namespace

SystemBar::SystemBar(QObject *parent) : QObject(parent) {}

void SystemBar::enableEdgeToEdge()
{
#ifdef Q_OS_ANDROID
    using namespace QNativeInterface;
    if (_edgeToEdge)
        return;

    QJniObject activity = QAndroidApplication::context();
    if (!activity.isValid())
        return;

    QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
    if (!window.isValid())
        return;

    // FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS
    window.callMethod<void>("addFlags", "(I)V", static_cast<jint>(0x80000000));
    // 状态栏完全透明，由 QML 自己在状态栏区域绘制
    window.callMethod<void>("setStatusBarColor", "(I)V", static_cast<jint>(0x00000000));

    QJniObject decor = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
    if (!decor.isValid())
        return;

    constexpr jint kLayoutStable = static_cast<jint>(0x00000100);
    constexpr jint kLayoutFullscreen = static_cast<jint>(0x00000400);
    constexpr jint kLightStatusBar = static_cast<jint>(0x00002000);
    constexpr jint kLightNavBar = static_cast<jint>(0x00000010);

    jint flags = decor.callMethod<jint>("getSystemUiVisibility", "()I");
    flags |= (kLayoutStable | kLayoutFullscreen | kLightStatusBar | kLightNavBar);
    decor.callMethod<void>("setSystemUiVisibility", "(I)V", flags);

    // 状态栏高度（dimen/status_bar_height）
    QJniObject resources = activity.callObjectMethod("getResources", "()Landroid/content/res/Resources;");
    if (resources.isValid()) {
        QJniObject name = QJniObject::fromString(QStringLiteral("status_bar_height"));
        QJniObject type = QJniObject::fromString(QStringLiteral("dimen"));
        QJniObject pkg = QJniObject::fromString(QStringLiteral("android"));
        const jint resId = resources.callMethod<jint>("getIdentifier",
                "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I",
                name.object<jstring>(), type.object<jstring>(), pkg.object<jstring>());
        if (resId > 0) {
            const jint px = resources.callMethod<jint>("getDimensionPixelSize", "(I)I", resId);
            if (px > 0 && px != _topInset) {
                _topInset = px;
                emit topInsetChanged();
            }
        }
    }

    _edgeToEdge = true;
    _lastStatus = QColor();
    _lastNav = QColor();
#endif
}

void SystemBar::apply(const QColor &statusColor, const QColor &navColor)
{
    if (!statusColor.isValid() || !navColor.isValid())
        return;
    if (statusColor == _lastStatus && navColor == _lastNav)
        return;
    _lastStatus = statusColor;
    _lastNav = navColor;
    pushToAndroid(statusColor, navColor, needsDarkIcons(statusColor));
}

void SystemBar::refreshBars(QObject *window, int band)
{
    /* 后台（Activity 不可见）时不要抓帧：Surface 已不可用，grab 可能卡住或崩 */
    if (QGuiApplication::applicationState() != Qt::ApplicationActive)
        return;
    auto *win = qobject_cast<QQuickWindow *>(window);
    if (!win)
        return;

    const QImage shot = win->grabWindow();
    if (shot.isNull())
        return;

    const int bandPx = qMax(4, static_cast<int>(band * shot.height() / qMax(1, win->height())));
    QColor top = averageBand(shot, 0, bandPx);
    QColor nav = averageBand(shot, shot.height() - bandPx, bandPx);

    if (!top.isValid())
        top = QColor(0xED, 0xF3, 0xFD);
    if (!nav.isValid())
        nav = QColor(0xED, 0xF3, 0xFD);

    const bool light = needsDarkIcons(top);

    if (_edgeToEdge) {
        // 状态栏透明：只按顶部亮度切图标，颜色交给 QML 自己画
        if (!_lastNav.isValid() || nav != _lastNav || light != needsDarkIcons(_lastStatus)) {
            _lastStatus = top;
            _lastNav = nav;
            pushToAndroid(top, nav, light);
        }
        return;
    }
    apply(top, nav);
}

void SystemBar::pushToAndroid(const QColor &status, const QColor &nav, bool lightIcons)
{
#ifdef Q_OS_ANDROID
    using namespace QNativeInterface;
    QJniObject activity = QAndroidApplication::context();
    if (!activity.isValid())
        return;
    QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
    if (!window.isValid())
        return;

    constexpr jint kFlagDrawsBars = static_cast<jint>(0x80000000);
    window.callMethod<void>("addFlags", "(I)V", kFlagDrawsBars);
    // 沉浸模式：状态栏透明；否则用传入色
    window.callMethod<void>("setStatusBarColor", "(I)V",
                            static_cast<jint>(_edgeToEdge ? 0x00000000 : status.rgba()));
    window.callMethod<void>("setNavigationBarColor", "(I)V", static_cast<jint>(nav.rgba()));

    QJniObject decor = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
    if (!decor.isValid())
        return;

    constexpr jint kLightStatusBar = static_cast<jint>(0x00002000);
    constexpr jint kLightNavBar = static_cast<jint>(0x00000010);
    jint flags = decor.callMethod<jint>("getSystemUiVisibility", "()I");
    if (lightIcons)
        flags |= (kLightStatusBar | kLightNavBar);
    else
        flags &= ~(kLightStatusBar | kLightNavBar);
    decor.callMethod<void>("setSystemUiVisibility", "(I)V", flags);
#else
    Q_UNUSED(status)
    Q_UNUSED(nav)
    Q_UNUSED(lightIcons)
#endif
}

namespace { bool g_uiReady = false; }

void SystemBar::moveToBackground()
{
#ifdef Q_OS_ANDROID
    /* 只把 Task 挪到后台：不 finish Activity，Qt 事件循环与 MediaSession 前台服务继续跑，
     * 所以音乐播放不会停。 */
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (activity.isValid())
        activity.callMethod<jboolean>("moveTaskToBack", "(Z)Z", jboolean(true));
#endif
}

bool SystemBar::uiReady()
{
    return g_uiReady;
}

void SystemBar::markUiReady()
{
    g_uiReady = true;
}

void SystemBar::dismissNativeSplash()
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>("com/lkii/solara/FeiXueActivity",
                                       "dismissSplash", "()V");
#endif
}

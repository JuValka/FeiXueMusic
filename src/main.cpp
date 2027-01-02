#include <QColor>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QImage>
#include <QSettings>
#include <QFont>
#include <QStandardPaths>
#include <QFile>
#include <QDateTime>

#include "MusicApi.h"
#include "PlayerController.h"
#include "LibraryStore.h"
#include "SyncService.h"
#include "SystemBar.h"
#include "BackKeyFilter.h"
#include "MediaSession.h"
#include "AuthService.h"
#include "AppSettings.h"

int main(int argc, char *argv[])
{
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QGuiApplication app(argc, argv);

    QCoreApplication::setOrganizationName(QStringLiteral("LKII"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("lkii.zz.ac"));
    QCoreApplication::setApplicationName(QStringLiteral("SolaraQt"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("飞雪音乐"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/qt/qml/Solara/assets/logo.png")));

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    AppSettings settings;
    MusicApi api;
    api.setBaseUrl(settings.apiBase());

    LibraryStore library;
    AuthService auth;
    PlayerController player(&api, &library);
    SyncService sync(&library);

    QObject::connect(&settings, &AppSettings::apiBaseChanged, &api, [&settings, &api]() {
        api.setBaseUrl(settings.apiBase());
    });

    /* 下载完成后：仅保存到 WebDAV → 直接上传并删掉本地临时文件；否则按「同步到 WebDAV」整目录推送 */
    QObject::connect(&player, &PlayerController::downloadFinished, &sync,
                     [&settings, &sync](const QString &path) {
        if (settings.webdavOnlyDownload()) {
            sync.uploadSingleFile(path, true);
            return;
        }
        if (settings.webdavSyncMusic())
            sync.uploadDownloads(settings.effectiveDownloadDir());
    });

    QQmlApplicationEngine engine;
    SystemBar systemBar;
    /* 返回键在应用层统一拦截：弹层有焦点时原来的 Keys 处理器收不到事件 */
    BackKeyFilter backKey;
    QCoreApplication::instance()->installEventFilter(&backKey);

    /* Android：把播放状态注册到系统（锁屏 / 通知栏 / 蓝牙按键），并靠前台服务避免被冻结 */
    MediaSession media;
    media.attach(&player);
    QObject::connect(&media, &MediaSession::command, &player,
                     [&player](const QString &cmd, qint64 arg) {
                         if (cmd == QLatin1String("play")) {
                             if (!player.playing())
                                 QMetaObject::invokeMethod(&player, "toggle");
                         } else if (cmd == QLatin1String("pause")) {
                             if (player.playing())
                                 QMetaObject::invokeMethod(&player, "toggle");
                         } else if (cmd == QLatin1String("next")) {
                             QMetaObject::invokeMethod(&player, "next");
                         } else if (cmd == QLatin1String("prev")) {
                             QMetaObject::invokeMethod(&player, "prev");
                         } else if (cmd == QLatin1String("seek")) {
                             QMetaObject::invokeMethod(&player, "seek", Q_ARG(qint64, arg));
                         }
                     }, Qt::QueuedConnection);
    engine.rootContext()->setContextProperty(QStringLiteral("AppSettings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("MusicApi"), &api);
    engine.rootContext()->setContextProperty(QStringLiteral("Library"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("Player"), &player);
    engine.rootContext()->setContextProperty(QStringLiteral("Sync"), &sync);
    engine.rootContext()->setContextProperty(QStringLiteral("SystemBar"), &systemBar);
    engine.rootContext()->setContextProperty(QStringLiteral("BackKey"), &backKey);
    engine.rootContext()->setContextProperty(QStringLiteral("Auth"), &auth);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

    // 先开沉浸并拿到状态栏高度，QML 首次布局就能拿到正确 topInset，避免启动瞬间整体下跳
    systemBar.enableEdgeToEdge();

    engine.loadFromModule(QStringLiteral("Solara"), QStringLiteral("Main"));

    // Qt 首帧画出后关闭原生启动页（Android Surface 首帧前是黑色，用原生启动页盖住）
    // Android 只用原生启动页，QML 侧的启动图在 Android 上不显示，避免两套启动图切换时的闪烁与位置跳动
#ifdef Q_OS_ANDROID
    if (!engine.rootObjects().isEmpty()) {
        if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
            /* QQuickWindow 的默认清屏色是白色：QML 根对象 color 生效前的那几帧会闪白，
             * 这里直接压成主题底色，任何“空帧”露出来的都是 App 背景色而不是白。 */
            win->setColor(QColor(QStringLiteral("#DCE6F6")));
            /* 撤启动页的时机：QML 已报告内容就绪 + 至少画过 3 帧 + 不早于 650ms。
             * 只等 1 帧时，那帧常常是还没画出内容的空场景，撤掉启动页就会露出白底。 */
            struct SplashGate {
                int frames = 0;
                qint64 startMs = QDateTime::currentMSecsSinceEpoch();
                bool done = false;
            };
            auto *gate = new SplashGate;
            QObject::connect(win, &QQuickWindow::frameSwapped, win, [gate]() {
                if (gate->done)
                    return;
                ++gate->frames;
                const qint64 age = QDateTime::currentMSecsSinceEpoch() - gate->startMs;
                if (gate->frames >= 3 && age >= 650 && SystemBar::uiReady()) {
                    gate->done = true;
                    SystemBar::dismissNativeSplash();
                }
            }, Qt::QueuedConnection);
            // 兜底：首帧异常时也不会一直卡在启动页（内容一直没就绪也强制撤，避免卡死）
            QTimer::singleShot(2600, []() { SystemBar::dismissNativeSplash(); });
        }
    }
#endif

    // 自检钩子：<AppDataLocation>/autoplay.txt 内容为 fav:0 或 hist:1 时，
    // 启动 3 秒后直接播放对应条目（排查“从收藏/历史无法播放”用）
    {
        const QString marker = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                               + QStringLiteral("/autoplay.txt");
        QFile f(marker);
        if (f.exists() && f.open(QIODevice::ReadOnly)) {
            const QString spec = QString::fromUtf8(f.readAll()).trimmed();
            f.close();
            const QStringList parts = spec.split(QLatin1Char(':'));
            const bool fav = parts.value(0) == QStringLiteral("fav");
            const int idx = parts.value(1).toInt();
            QTimer::singleShot(3000, &app, [&player, &library, fav, idx]() {
                const QVariantList src = fav ? library.property("favorites").toList()
                                             : library.property("history").toList();
                qInfo() << "[SelfTest] autoplay" << (fav ? "fav" : "hist") << idx
                        << "size=" << src.size();
                if (idx < 0 || idx >= src.size())
                    return;
                const QVariantMap song = src.at(idx).toMap();
                QMetaObject::invokeMethod(&player, "playSong", Q_ARG(QVariantMap, song));
            });
        }
    }

    // 调试：SOLARA_SHOT=<png 路径> 时，启动 4 秒后抓一张窗口截图再退出
    const QString shotPath = qEnvironmentVariable("SOLARA_SHOT");
    if (!shotPath.isEmpty()) {
        QTimer::singleShot(4000, &app, [&engine, shotPath]() {
            if (engine.rootObjects().isEmpty()) {
                QCoreApplication::exit(-2);
                return;
            }
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            if (!window) {
                QCoreApplication::exit(-3);
                return;
            }
            const QImage img = window->grabWindow();
            const bool ok = img.save(shotPath);
            qInfo() << "screenshot" << shotPath << img.size() << ok;
            QCoreApplication::exit(ok ? 0 : -4);
        });
    }

    return app.exec();
}

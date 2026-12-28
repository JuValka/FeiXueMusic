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

#include "MusicApi.h"
#include "PlayerController.h"
#include "LibraryStore.h"
#include "SyncService.h"
#include "SystemBar.h"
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
    engine.rootContext()->setContextProperty(QStringLiteral("AppSettings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("MusicApi"), &api);
    engine.rootContext()->setContextProperty(QStringLiteral("Library"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("Player"), &player);
    engine.rootContext()->setContextProperty(QStringLiteral("Sync"), &sync);
    engine.rootContext()->setContextProperty(QStringLiteral("SystemBar"), &systemBar);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

    engine.loadFromModule(QStringLiteral("Solara"), QStringLiteral("Main"));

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

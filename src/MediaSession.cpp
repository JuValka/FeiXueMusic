#include "MediaSession.h"

#include "PlayerController.h"

#include <QMetaObject>
#include <QTimer>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QJniEnvironment>
#include <QCoreApplication>
#include <QCoreApplication>
#include <QtCore/qcoreapplication_platform.h>
#include <jni.h>

static MediaSession *g_media = nullptr;

/* 与 MediaSessionService.nativeCommand(String, long) 对应 */
extern "C" JNIEXPORT void JNICALL
Java_com_lkii_solara_MediaSessionService_nativeCommand(JNIEnv *env, jclass,
                                                       jstring cmd, jlong arg)
{
    if (!g_media || !cmd)
        return;
    const char *utf = env->GetStringUTFChars(cmd, nullptr);
    const QString c = QString::fromUtf8(utf ? utf : "");
    if (utf)
        env->ReleaseStringUTFChars(cmd, utf);
    /* 这里跑在 Java 线程（不是 Qt 主线程），必须显式排到对象所属线程再发信号，
     * 否则信号可能在错误的线程被投递，后台按暂停/下一首会“没反应，切回前台才生效”。 */
    MediaSession *self = g_media;
    const qint64 a = static_cast<qint64>(arg);
    QMetaObject::invokeMethod(self, [self, c, a]() { emit self->command(c, a); },
                              Qt::QueuedConnection);
}
#endif

MediaSession::MediaSession(QObject *parent) : QObject(parent)
{
#ifdef Q_OS_ANDROID
    g_media = this;
#endif
}

MediaSession::~MediaSession()
{
#ifdef Q_OS_ANDROID
    if (g_media == this)
        g_media = nullptr;
#endif
}

bool MediaSession::supported()
{
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}

void MediaSession::attach(PlayerController *player)
{
    _player = player;
    if (!_player)
        return;
    connect(_player, &PlayerController::currentSongChanged, this, [this]() {
        _started = false;   // 换歌时确保服务在前台
        pushState();
    });
    connect(_player, &PlayerController::playingChanged, this, [this]() { pushState(); });
    connect(_player, &PlayerController::durationChanged, this, [this]() { pushState(); });

    /* 进度每秒推一次就够，锁屏进度条不需要 60fps */
    auto *tick = new QTimer(this);
    tick->setInterval(1000);
    connect(tick, &QTimer::timeout, this, [this]() { pushState(); });
    tick->start();
    pushState();   // 尽早把前台服务拉起来，避免进入后台才第一次 start
}

void MediaSession::ensureService()
{
#ifdef Q_OS_ANDROID
    if (_started)
        return;
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    if (!ctx.isValid())
        return;
    QJniObject::callStaticMethod<void>("com/lkii/solara/MediaSessionService", "start",
                                       "(Landroid/content/Context;)V", ctx.object());
    _started = true;
#endif
}

void MediaSession::pushState()
{
#ifdef Q_OS_ANDROID
    if (!_player)
        return;
    ensureService();
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    if (!ctx.isValid())
        return;

    const QVariantMap song = _player->currentSong();
    const QString title = song.value(QStringLiteral("name")).toString();
    const QString artist = song.value(QStringLiteral("artist")).toString();
    QJniObject jTitle = QJniObject::fromString(title);
    QJniObject jArtist = QJniObject::fromString(artist);
    QJniObject::callStaticMethod<void>(
        "com/lkii/solara/MediaSessionService", "updateState",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;ZJJ)V",
        ctx.object(), jTitle.object<jstring>(), jArtist.object<jstring>(),
        jboolean(_player->playing()), jlong(_player->position()), jlong(_player->duration()));
#else
    Q_UNUSED(_player)
#endif
}

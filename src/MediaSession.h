#pragma once

#include <QObject>
#include <QString>

class PlayerController;

/**
 * MediaSession —— Android 侧把「正在播放」注册到系统（锁屏 / 通知栏 / 蓝牙按键）。
 *
 * 实现分两半：
 *  - Java: android/src/com/lkii/solara/MediaSessionService.java（MediaSession + 前台通知）
 *  - C++: 本类负责把播放状态推过去、把系统按键回调转成信号
 * 桌面端编译成空实现，调用方不需要条件编译。
 */
class MediaSession : public QObject
{
    Q_OBJECT

public:
    explicit MediaSession(QObject *parent = nullptr);
    ~MediaSession() override;

    /** 绑定播放器：自动推送曲目 / 播放态 / 进度，并接管系统按键 */
    void attach(PlayerController *player);

    /** 是否可用（仅 Android 且服务类存在） */
    static bool supported();

signals:
    /** cmd: play / pause / next / prev / seek；arg 为 seek 的毫秒位置 */
    void command(const QString &cmd, qint64 arg);

private:
    void pushState();
    void ensureService();

private:
    PlayerController *_player = nullptr;
    bool _started = false;
};

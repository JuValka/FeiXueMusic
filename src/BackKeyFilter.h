#pragma once

#include <QObject>

/**
 * BackKeyFilter —— 全局返回键入口。
 *
 * Android 上返回键会被“当前获得焦点的 Item”消费，设置页 / 播放列表这类弹层
 * 一打开焦点就跑了，原来的 Keys 处理器收不到事件，于是表现为「返回不了」。
 * 这里在 QGuiApplication 层装事件过滤器：先把 Key_Back 拦下来问 QML
 * （QML 调 setHandled(root.handleBack())），没人处理才放行给系统（退出应用）。
 */
class BackKeyFilter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool handled READ handled WRITE setHandled)

public:
    explicit BackKeyFilter(QObject *parent = nullptr) : QObject(parent) {}

    bool handled() const { return _handled; }
    void setHandled(bool h) { _handled = h; }

    /** 供 QML 主动触发（桌面端没返回键时给测试/快捷键用） */
    Q_INVOKABLE void trigger() { _handled = false; emit backPressed(); }

    bool eventFilter(QObject *obj, QEvent *ev) override;

signals:
    void backPressed();

private:
    bool _handled = false;
};

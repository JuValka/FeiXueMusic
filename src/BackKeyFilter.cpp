#include "BackKeyFilter.h"

#include <QEvent>
#include <QKeyEvent>

bool BackKeyFilter::eventFilter(QObject *obj, QEvent *ev)
{
    if (ev->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(ev);
        if (ke->key() == Qt::Key_Back) {
            _handled = false;
            emit backPressed();          // 同步：QML 在里面调 setHandled()
            return _handled;             // 没人处理就放行，交给系统（Android 退出 / 回桌面）
        }
    }
    return QObject::eventFilter(obj, ev);
}

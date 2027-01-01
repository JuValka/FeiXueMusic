#include "AndroidStorage.h"

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QCoreApplication>
#include <QtCore/qcoreapplication_platform.h>
#endif

bool AndroidStorage::isTreeDir(const QString &dir)
{
    return dir.startsWith(QLatin1String("content://"), Qt::CaseInsensitive);
}

QString AndroidStorage::copyToTree(const QString &treeUri, const QString &displayName,
                                  const QString &mime, const QString &srcPath)
{
#ifdef Q_OS_ANDROID
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    if (!ctx.isValid())
        return QString();
    const QJniObject jTree = QJniObject::fromString(treeUri);
    const QJniObject jName = QJniObject::fromString(displayName);
    const QJniObject jMime = QJniObject::fromString(mime);
    const QJniObject jSrc = QJniObject::fromString(srcPath);
    const QJniObject out = QJniObject::callStaticObjectMethod(
        "com/lkii/solara/StorageHelper", "copyToTree",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
        ctx.object(), jTree.object<jstring>(), jName.object<jstring>(),
        jMime.object<jstring>(), jSrc.object<jstring>());
    return out.isValid() ? out.toString() : QString();
#else
    Q_UNUSED(treeUri)
    Q_UNUSED(displayName)
    Q_UNUSED(mime)
    Q_UNUSED(srcPath)
    return QString();
#endif
}

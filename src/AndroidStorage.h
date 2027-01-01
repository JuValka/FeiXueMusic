#pragma once

#include <QString>

/**
 * Android SAF 写入：把本地文件复制到用户选的 tree URI 目录里。
 * 桌面端返回空串（表示不支持），调用方退回普通 QFile 路径下载。
 */
class AndroidStorage
{
public:
    /** 目录是否是 SAF 目录（content:// 开头） */
    static bool isTreeDir(const QString &dir);

    /** 复制成功返回目标显示名，失败返回空串 */
    static QString copyToTree(const QString &treeUri, const QString &displayName,
                              const QString &mime, const QString &srcPath);
};

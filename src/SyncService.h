#pragma once

#include <QObject>
#include <QString>
#include <QNetworkAccessManager>

class LibraryStore;
class QNetworkReply;

/**
 * SyncService —— 把本地曲库同步到 WebDAV 或任意「HTTP JSON 端点」（云数据库）。
 * 本地模式不发任何请求，数据只落在 library.json。
 */
class SyncService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)          // local / webdav / cloud
    Q_PROPERTY(QString webdavUrl READ webdavUrl WRITE setWebdavUrl NOTIFY configChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY configChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY configChanged)
    Q_PROPERTY(QString cloudUrl READ cloudUrl WRITE setCloudUrl NOTIFY configChanged)
    Q_PROPERTY(QString cloudToken READ cloudToken WRITE setCloudToken NOTIFY configChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString lastSync READ lastSync NOTIFY lastSyncChanged)

public:
    explicit SyncService(LibraryStore *library, QObject *parent = nullptr);

    QString mode() const { return m_mode; }
    QString webdavUrl() const { return m_webdavUrl; }
    QString username() const { return m_username; }
    QString password() const { return m_password; }
    QString cloudUrl() const { return m_cloudUrl; }
    QString cloudToken() const { return m_cloudToken; }
    QString status() const { return m_status; }
    bool busy() const { return m_busy; }
    QString lastSync() const { return m_lastSync; }

    void setMode(const QString &v);
    void setWebdavUrl(const QString &v);
    void setUsername(const QString &v);
    void setPassword(const QString &v);
    void setCloudUrl(const QString &v);
    void setCloudToken(const QString &v);

    Q_INVOKABLE void save();
    Q_INVOKABLE void test();
    Q_INVOKABLE void upload();
    Q_INVOKABLE void download();
    /** 把下载目录里的音乐文件逐个 PUT 到 <WebDAV>/music/ 下（设置里可开启自动同步） */
    Q_INVOKABLE void uploadDownloads(const QString &dirPath);
    /** 只上传单个文件（仅保存到 WebDAV 模式用），removeAfter 为真时上传成功即删本地临时文件 */
    Q_INVOKABLE void uploadSingleFile(const QString &path, bool removeAfter);

signals:
    void modeChanged();
    void configChanged();
    void statusChanged();
    void busyChanged();
    void lastSyncChanged();

private:
    void loadSettings();
    void persist();
    void setStatus(const QString &s, bool error = false);
    void setBusy(bool b);
    QUrl fileUrl() const;
    void putPayload(const QUrl &url, const QByteArray &body, bool retryAfterMkcol);
    void handleUploadReply(QNetworkReply *reply, const QByteArray &body);
    void uploadNextDownload();
    QUrl webdavPath(const QString &relative) const;

    LibraryStore *m_lib = nullptr;
    QNetworkAccessManager m_nam;

    QString m_mode = QStringLiteral("local");
    QString m_webdavUrl;
    QString m_username;
    QString m_password;
    QString m_cloudUrl;
    QString m_cloudToken;
    QString m_status = QStringLiteral("本地存储");
    QString m_lastSync;
    bool m_busy = false;

    /* 音乐文件同步状态 */
    QStringList _musicQueue;
    int _musicIndex = 0;
    QString _musicDirPath;
    bool _musicDirEnsured = false;
    int _musicFailed = 0;
};

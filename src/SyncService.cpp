#include "SyncService.h"
#include "LibraryStore.h"

#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrl>
#include <QDateTime>
#include <QDebug>

namespace {
const QString kFileName = QStringLiteral("solara-library.json");

QString authHeaderBasic(const QString &user, const QString &pass)
{
    return QStringLiteral("Basic ") + QStringLiteral("%1:%2").arg(user, pass).toUtf8().toBase64();
}
}

SyncService::SyncService(LibraryStore *library, QObject *parent)
    : QObject(parent)
    , m_lib(library)
{
    loadSettings();
}

void SyncService::loadSettings()
{
    QSettings s;
    m_mode = s.value(QStringLiteral("sync/mode"), QStringLiteral("local")).toString();
    m_webdavUrl = s.value(QStringLiteral("sync/webdav/url")).toString();
    m_username = s.value(QStringLiteral("sync/webdav/user")).toString();
    m_password = s.value(QStringLiteral("sync/webdav/pass")).toString();
    m_cloudUrl = s.value(QStringLiteral("sync/cloud/url")).toString();
    m_cloudToken = s.value(QStringLiteral("sync/cloud/token")).toString();
    m_lastSync = s.value(QStringLiteral("sync/last")).toString();
    if (m_mode == QLatin1String("webdav"))
        m_status = QStringLiteral("WebDAV 同步");
    else if (m_mode == QLatin1String("cloud"))
        m_status = QStringLiteral("云数据库同步");
    else
        m_status = QStringLiteral("本地存储");
}

void SyncService::persist()
{
    QSettings s;
    s.setValue(QStringLiteral("sync/mode"), m_mode);
    s.setValue(QStringLiteral("sync/webdav/url"), m_webdavUrl);
    s.setValue(QStringLiteral("sync/webdav/user"), m_username);
    s.setValue(QStringLiteral("sync/webdav/pass"), m_password);
    s.setValue(QStringLiteral("sync/cloud/url"), m_cloudUrl);
    s.setValue(QStringLiteral("sync/cloud/token"), m_cloudToken);
}

void SyncService::setMode(const QString &v)
{
    if (v == m_mode)
        return;
    m_mode = v;
    persist();
    emit modeChanged();
    setStatus(v == QLatin1String("webdav") ? QStringLiteral("WebDAV 同步")
              : v == QLatin1String("cloud") ? QStringLiteral("云数据库同步")
                                            : QStringLiteral("本地存储"));
}

void SyncService::setWebdavUrl(const QString &v) { m_webdavUrl = v; persist(); emit configChanged(); }
void SyncService::setUsername(const QString &v) { m_username = v; persist(); emit configChanged(); }
void SyncService::setPassword(const QString &v) { m_password = v; persist(); emit configChanged(); }
void SyncService::setCloudUrl(const QString &v) { m_cloudUrl = v; persist(); emit configChanged(); }
void SyncService::setCloudToken(const QString &v) { m_cloudToken = v; persist(); emit configChanged(); }

void SyncService::save()
{
    persist();
    setStatus(QStringLiteral("配置已保存"));
}

void SyncService::setStatus(const QString &s, bool error)
{
    m_status = s;
    emit statusChanged();
    Q_UNUSED(error)
}

void SyncService::setBusy(bool b)
{
    if (b == m_busy)
        return;
    m_busy = b;
    emit busyChanged();
}

QUrl SyncService::fileUrl() const
{
    QString base = m_webdavUrl.trimmed();
    if (base.isEmpty())
        return {};
    if (!base.endsWith(QLatin1Char('/')))
        base += QLatin1Char('/');
    return QUrl(base + kFileName);
}

/* ------------------------------ 上传 ------------------------------ */

void SyncService::upload()
{
    if (m_busy)
        return;
    if (m_mode == QLatin1String("local")) {
        setStatus(QStringLiteral("本地存储：数据已写入 library.json"));
        return;
    }
    const QByteArray body = m_lib->exportJson().toUtf8();
    setBusy(true);

    if (m_mode == QLatin1String("webdav")) {
        const QUrl url = fileUrl();
        if (!url.isValid() || m_webdavUrl.isEmpty()) {
            setBusy(false);
            setStatus(QStringLiteral("请先填写 WebDAV 地址"));
            return;
        }
        setStatus(QStringLiteral("正在上传到 WebDAV…"));
        putPayload(url, body, true);
        return;
    }

    // 云数据库：任意支持 GET / PUT(POST) JSON 的端点
    const QUrl url(m_cloudUrl.trimmed());
    if (!url.isValid() || m_cloudUrl.trimmed().isEmpty()) {
        setBusy(false);
        setStatus(QStringLiteral("请先填写云数据库地址"));
        return;
    }
    setStatus(QStringLiteral("正在写入云数据库…"));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json");
    if (!m_cloudToken.isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + m_cloudToken).toUtf8());
    req.setTransferTimeout(20000);

    QNetworkReply *reply = m_nam.put(req, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, body]() {
        reply->deleteLater();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code == 405 || code == 501) {
            // 端点只接受 POST：换 POST 再来一次
            QNetworkRequest req2(reply->request());
            QNetworkReply *r2 = m_nam.post(req2, body);
            connect(r2, &QNetworkReply::finished, this, [this, r2]() {
                r2->deleteLater();
                const int c2 = r2->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                setBusy(false);
                if (c2 >= 200 && c2 < 300) {
                    m_lastSync = QDateTime::currentDateTime().toString(QStringLiteral("MM-dd HH:mm"));
                    QSettings().setValue(QStringLiteral("sync/last"), m_lastSync);
                    emit lastSyncChanged();
                    setStatus(QStringLiteral("云数据库写入成功"));
                } else {
                    setStatus(QStringLiteral("云数据库写入失败（HTTP %1）").arg(c2));
                }
            });
            return;
        }
        setBusy(false);
        if (code >= 200 && code < 300) {
            m_lastSync = QDateTime::currentDateTime().toString(QStringLiteral("MM-dd HH:mm"));
            QSettings().setValue(QStringLiteral("sync/last"), m_lastSync);
            emit lastSyncChanged();
            setStatus(QStringLiteral("云数据库写入成功"));
        } else {
            setStatus(QStringLiteral("云数据库写入失败（HTTP %1）").arg(code));
        }
        Q_UNUSED(reply)
    });
}

void SyncService::putPayload(const QUrl &url, const QByteArray &body, bool retryAfterMkcol)
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Authorization", authHeaderBasic(m_username, m_password).toUtf8());
    req.setTransferTimeout(20000);

    QNetworkReply *reply = m_nam.put(req, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, body, retryAfterMkcol]() {
        reply->deleteLater();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if ((code == 404 || code == 409) && retryAfterMkcol) {
            // 目标目录还不存在：先 MKCOL 再重试一次
            QUrl dir = reply->request().url();
            dir.setPath(dir.path().left(dir.path().lastIndexOf(QLatin1Char('/')) + 1));
            setStatus(QStringLiteral("正在创建 WebDAV 目录…"));
            QNetworkRequest mk(dir);
            mk.setRawHeader("Authorization", authHeaderBasic(m_username, m_password).toUtf8());
            mk.setTransferTimeout(20000);
            QNetworkReply *mkReply = m_nam.sendCustomRequest(mk, "MKCOL");
            connect(mkReply, &QNetworkReply::finished, this, [this, mkReply, body]() {
                mkReply->deleteLater();
                putPayload(fileUrl(), body, false);
            });
            return;
        }

        setBusy(false);
        if (code >= 200 && code < 300) {
            m_lastSync = QDateTime::currentDateTime().toString(QStringLiteral("MM-dd HH:mm"));
            QSettings().setValue(QStringLiteral("sync/last"), m_lastSync);
            emit lastSyncChanged();
            setStatus(QStringLiteral("已上传 %1 条收藏").arg(m_lib->favoriteCount()));
        } else {
            setStatus(QStringLiteral("WebDAV 上传失败（HTTP %1）").arg(code));
        }
    });
}

/* ------------------------------ 下载 ------------------------------ */

void SyncService::download()
{
    if (m_busy)
        return;
    if (m_mode == QLatin1String("local")) {
        setStatus(QStringLiteral("当前是本地模式，没有云端数据可拉取"));
        return;
    }
    setBusy(true);
    setStatus(QStringLiteral("正在读取云端数据…"));

    QNetworkRequest req(m_mode == QLatin1String("webdav") ? fileUrl() : QUrl(m_cloudUrl.trimmed()));
    req.setRawHeader("Accept", "application/json");
    if (m_mode == QLatin1String("webdav"))
        req.setRawHeader("Authorization", authHeaderBasic(m_username, m_password).toUtf8());
    else if (!m_cloudToken.isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + m_cloudToken).toUtf8());
    req.setTransferTimeout(20000);

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        setBusy(false);
        if (code == 404) {
            setStatus(QStringLiteral("云端还没有数据，先上传一次"));
            return;
        }
        if (code >= 200 && code < 300) {
            const QByteArray body = reply->readAll();
            m_lib->importJson(QString::fromUtf8(body), true);
            m_lastSync = QDateTime::currentDateTime().toString(QStringLiteral("MM-dd HH:mm"));
            QSettings().setValue(QStringLiteral("sync/last"), m_lastSync);
            emit lastSyncChanged();
            setStatus(QStringLiteral("已从云端合并：%1 条收藏 / %2 条记录")
                          .arg(m_lib->favorites().size())
                          .arg(m_lib->history().size()));
        } else {
            setStatus(QStringLiteral("读取失败（HTTP %1）").arg(code));
        }
    });
}

/* ------------------------ 下载的音乐同步到 WebDAV ------------------------ */

QUrl SyncService::webdavPath(const QString &relative) const
{
    QString base = m_webdavUrl.trimmed();
    if (base.isEmpty())
        return {};
    if (!base.endsWith(QLatin1Char('/')))
        base += QLatin1Char('/');
    return QUrl(base + relative);
}

void SyncService::uploadDownloads(const QString &dirPath)
{
    if (m_busy)
        return;
    if (m_mode != QLatin1String("webdav") || m_webdavUrl.trimmed().isEmpty()) {
        setStatus(QStringLiteral("先把同步方式切到 WebDAV 并填好目录地址"));
        return;
    }
    QDir dir(dirPath);
    if (!dir.exists()) {
        setStatus(QStringLiteral("下载目录还不存在：%1").arg(dirPath));
        return;
    }
    const QStringList files = dir.entryList(
        QStringList{QStringLiteral("*.mp3"), QStringLiteral("*.flac"), QStringLiteral("*.m4a"),
                    QStringLiteral("*.aac"), QStringLiteral("*.ogg"), QStringLiteral("*.wav")},
        QDir::Files, QDir::Name);
    if (files.isEmpty()) {
        setStatus(QStringLiteral("下载目录里还没有音乐文件"));
        return;
    }
    _musicQueue = files;
    _musicIndex = 0;
    _musicFailed = 0;
    _musicDirPath = dirPath;
    _musicDirEnsured = false;
    setBusy(true);
    setStatus(QStringLiteral("准备同步 %1 个音乐文件…").arg(files.size()));

    /* 先确保 music/ 子目录存在（MKCOL，失败也继续） */
    QNetworkRequest req(webdavPath(QStringLiteral("music/")));
    req.setRawHeader("Authorization", authHeaderBasic(m_username, m_password).toUtf8());
    req.setTransferTimeout(15000);
    QNetworkReply *mk = m_nam.sendCustomRequest(req, "MKCOL");
    connect(mk, &QNetworkReply::finished, this, [this, mk]() {
        mk->deleteLater();
        _musicDirEnsured = true;
        uploadNextDownload();
    });
}

void SyncService::uploadSingleFile(const QString &path, bool removeAfter)
{
    if (path.trimmed().isEmpty())
        return;
    if (m_mode != QLatin1String("webdav") || m_webdavUrl.trimmed().isEmpty()) {
        setStatus(QStringLiteral("仅保存到 WebDAV：先把同步方式切到 WebDAV 并填好目录地址"));
        return;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        setStatus(QStringLiteral("临时文件读不到：%1").arg(path));
        return;
    }
    const QByteArray body = f.readAll();
    f.close();
    const QString name = QFileInfo(path).fileName();

    setBusy(true);
    setStatus(QStringLiteral("上传到 WebDAV：%1").arg(name));

    QNetworkRequest mk(webdavPath(QStringLiteral("music/")));
    mk.setRawHeader("Authorization", authHeaderBasic(m_username, m_password).toUtf8());
    mk.setTransferTimeout(15000);
    QNetworkReply *mkReply = m_nam.sendCustomRequest(mk, "MKCOL");
    connect(mkReply, &QNetworkReply::finished, this, [this, mkReply, body, name, path, removeAfter]() {
        mkReply->deleteLater();
        QNetworkRequest req(webdavPath(QStringLiteral("music/") + QString::fromUtf8(QUrl::toPercentEncoding(name))));
        req.setRawHeader("Authorization", authHeaderBasic(m_username, m_password).toUtf8());
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
        req.setTransferTimeout(180000);
        QNetworkReply *reply = m_nam.put(req, body);
        connect(reply, &QNetworkReply::finished, this, [this, reply, name, path, removeAfter]() {
            reply->deleteLater();
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            setBusy(false);
            if (code >= 200 && code < 300) {
                m_lastSync = QDateTime::currentDateTime().toString(QStringLiteral("MM-dd HH:mm"));
                QSettings().setValue(QStringLiteral("sync/last"), m_lastSync);
                emit lastSyncChanged();
                if (removeAfter)
                    QFile::remove(path);
                setStatus(QStringLiteral("已保存到 WebDAV：%1").arg(name));
            } else {
                setStatus(QStringLiteral("保存到 WebDAV 失败（HTTP %1）：%2").arg(code).arg(name), true);
            }
        });
    });
}

void SyncService::uploadNextDownload()
{
    if (_musicIndex >= _musicQueue.size()) {
        setBusy(false);
        m_lastSync = QDateTime::currentDateTime().toString(QStringLiteral("MM-dd HH:mm"));
        QSettings().setValue(QStringLiteral("sync/last"), m_lastSync);
        emit lastSyncChanged();
        setStatus(_musicFailed == 0
                      ? QStringLiteral("音乐已同步到 WebDAV：%1 个文件").arg(_musicQueue.size())
                      : QStringLiteral("音乐同步完成：成功 %1 个，失败 %2 个")
                            .arg(_musicQueue.size() - _musicFailed).arg(_musicFailed));
        return;
    }

    const QString name = _musicQueue.at(_musicIndex);
    const QString path = QDir(_musicDirPath).absoluteFilePath(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        ++_musicFailed;
        ++_musicIndex;
        uploadNextDownload();
        return;
    }
    const QByteArray body = f.readAll();
    f.close();

    setStatus(QStringLiteral("同步音乐 %1/%2：%3")
                  .arg(_musicIndex + 1).arg(_musicQueue.size()).arg(name));

    QNetworkRequest req(webdavPath(QStringLiteral("music/") + QString::fromUtf8(QUrl::toPercentEncoding(name))));
    req.setRawHeader("Authorization", authHeaderBasic(m_username, m_password).toUtf8());
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
    req.setTransferTimeout(180000);
    QNetworkReply *reply = m_nam.put(req, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (!(code >= 200 && code < 300))
            ++_musicFailed;
        ++_musicIndex;
        uploadNextDownload();
    });
}

/* ------------------------------ 测试 ------------------------------ */

void SyncService::test()
{
    if (m_busy)
        return;
    if (m_mode == QLatin1String("local")) {
        setStatus(QStringLiteral("本地存储可用"));
        return;
    }
    setBusy(true);
    setStatus(QStringLiteral("正在测试连接…"));

    QNetworkRequest req;
    if (m_mode == QLatin1String("webdav")) {
        QString base = m_webdavUrl.trimmed();
        if (!base.endsWith(QLatin1Char('/')))
            base += QLatin1Char('/');
        req.setUrl(QUrl(base));
        req.setRawHeader("Authorization", authHeaderBasic(m_username, m_password).toUtf8());
        req.setRawHeader("Depth", "0");
        req.setTransferTimeout(20000);
        QNetworkReply *reply = m_nam.sendCustomRequest(req, "PROPFIND");
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            setBusy(false);
            if (code >= 200 && code < 400)
                setStatus(QStringLiteral("WebDAV 连接成功（HTTP %1）").arg(code));
            else
                setStatus(QStringLiteral("WebDAV 连接失败（HTTP %1，检查地址/账号）").arg(code));
        });
        return;
    }

    QNetworkRequest creq(QUrl(m_cloudUrl.trimmed()));
    creq.setRawHeader("Accept", "application/json");
    if (!m_cloudToken.isEmpty())
        creq.setRawHeader("Authorization", ("Bearer " + m_cloudToken).toUtf8());
    creq.setTransferTimeout(20000);
    QNetworkReply *reply = m_nam.get(creq);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        setBusy(false);
        if (code >= 200 && code < 300)
            setStatus(QStringLiteral("云数据库可读（HTTP %1）").arg(code));
        else if (code == 401 || code == 403)
            setStatus(QStringLiteral("云数据库鉴权失败（HTTP %1）").arg(code));
        else
            setStatus(QStringLiteral("云数据库返回 HTTP %1").arg(code));
    });
}

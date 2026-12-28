#pragma once

#include <QObject>
#include <QHash>
#include <QList>
#include <QDateTime>
#include <QJsonObject>
#include <QJsonArray>
#include <QVariantList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>

class QNetworkRequest;

/**
 * MusicApi —— Solara 上游音乐接口（Meting 风格）的 Qt 封装。
 *
 * 只使用仓库文档里已列出的 5 个动作：search / playlist / url / lyric / pic。
 * 上游：https://music-api.gdstudio.xyz/api.php?types=...&...
 *
 * 内置：内存 + 磁盘两级缓存（歌词 30 天、封面 7 天、歌单 6 小时、搜索 1 小时、直链 10 分钟），
 *      全局并发 2、失败退避重试，避免把共享接口打爆。
 */
class MusicApi : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY baseUrlChanged)

public:
    explicit MusicApi(QObject *parent = nullptr);
    ~MusicApi() override;

    QString baseUrl() const { return m_baseUrl; }
    void setBaseUrl(const QString &url);

    Q_INVOKABLE void search(const QString &keyword, const QString &source,
                            int count = 20, int page = 1);
    Q_INVOKABLE void loadPlaylist(const QString &playlistId, int limit = 50);
    Q_INVOKABLE void requestUrl(const QString &id, const QString &source,
                                const QString &quality, bool nocache = false);
    Q_INVOKABLE void requestLyric(const QString &id, const QString &source);
    Q_INVOKABLE void requestCover(const QString &picId, const QString &source, int size = 500);
    /** 换源搜索：按「歌名 歌手」在指定音源找同名曲，用于原音源拿不到直链时的兜底 */
    Q_INVOKABLE void searchAlt(const QString &keyword, const QString &source, int count = 8);
    /** 任一音质已缓存的非空直链（用于音质降级失败时直接复用，避免二次回源） */
    Q_INVOKABLE QString cachedUrlFor(const QString &source, const QString &id,
                                    bool allowExpired = false) const;

    /** 归一化搜索结果：artist 数组拼成 "A / B"，补齐 id/pic_id/lyric_id 等字段 */
    static QVariantMap normalizeSong(const QJsonObject &raw, const QString &defaultSource);

signals:
    void baseUrlChanged();
    void searchFinished(const QVariantList &songs);
    void playlistFinished(const QVariantList &songs);
    /** 带榜单 id 的版本，便于多榜单页面区分结果 */
    void playlistLoaded(const QString &playlistId, const QVariantList &songs);
    void urlResolved(const QString &id, const QString &url);
    void urlFailed(const QString &id, const QString &reason);
    void lyricResolved(const QString &id, const QString &lrc);
    void coverResolved(const QString &picId, const QString &url);
    void altSearchFinished(const QString &query, const QVariantList &songs);
    void failed(const QString &message);

private:
    struct Request {
        QUrl url;
        QString kind;      // search / playlist / url / lyric / pic
        QString key;       // 业务 key，用于回传
        QString cacheKey;  // 缓存 key，同时用于在途去重
        int attempt = 0;
        bool nocache = false;
    };
    struct Entry {
        QVariant value;
        qint64 expiresAt = 0;
    };

    QUrl buildUrl(const QString &type, const QVariantMap &params) const;
    void enqueue(const Request &req);
    void pump();
    void handleReply(QNetworkReply *reply);

    bool cacheLookup(const QString &cacheKey, QVariant *out);
    void cacheStore(const QString &cacheKey, const QVariant &value, qint64 ttlMs);
    void loadDiskCache();
    void scheduleDiskSave();

    QNetworkAccessManager m_nam;
    QList<Request> m_queue;
    int m_active = 0;
    static constexpr int kConcurrency = 2;

    /** 在途请求：cacheKey -> 请求类型，同 key 不再重复发车（省配额） */
    QHash<QString, QString> m_inflight;
    /** 上游限流后的全局冷却截止时间 */
    qint64 m_cooldownUntil = 0;
    /** 上游整体不可用（429 / 5xx / 521）的冷却截止：期间直接快速失败，不再空耗请求 */
    qint64 m_upstreamDownUntil = 0;
    QTimer m_pumpTimer;

    QHash<QString, Entry> m_cache;
    QJsonObject m_disk;
    QString m_cachePath;
    QTimer m_saveTimer;

    QString m_baseUrl;
};

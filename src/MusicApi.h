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
 * 内置：内存 + 磁盘两级缓存（歌词 30 天、封面 7 天、歌单 6 小时、搜索 1 小时、直链 40 分钟），
 *      统一出口限速（令牌桶 ≈24 次/分钟 + 并发 2）、按优先级排队（直链 > 歌词 > 搜索 > 封面）、
 *      遵守上游 Retry-After、指数退避 + 抖动、按接口类型熔断，尽量把请求量压到限流阈值以下。
 */
class MusicApi : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY baseUrlChanged)
    /** 服务端验证开关：忽略 429/1015 的限速处理（不做全局冷却、不做退避、不限频）。
     *  只用于“接口是自己部署的、要看服务端真实返回”的场景，默认关闭。 */
    Q_PROPERTY(bool ignore429 READ ignore429 WRITE setIgnore429 NOTIFY ignore429Changed)

public:
    explicit MusicApi(QObject *parent = nullptr);
    ~MusicApi() override;

    QString baseUrl() const { return m_baseUrl; }
    void setBaseUrl(const QString &url);

    bool ignore429() const { return m_ignore429; }
    void setIgnore429(bool on);

    /** 源站直连：连「IP:端口」但 Host / SNI / 证书校验仍用域名，绕过 CDN 边缘（含 CF 的 429）。 */
    Q_PROPERTY(bool originDirect READ originDirect WRITE setOriginDirect NOTIFY originDirectChanged)
    Q_PROPERTY(QString originAddress READ originAddress WRITE setOriginAddress NOTIFY originAddressChanged)
    Q_PROPERTY(QString originHost READ originHost WRITE setOriginHost NOTIFY originHostChanged)
    bool originDirect() const { return m_originDirect; }
    void setOriginDirect(bool on);
    QString originAddress() const { return m_originAddress; }
    void setOriginAddress(const QString &v);
    QString originHost() const { return m_originHost; }
    void setOriginHost(const QString &v);

    Q_INVOKABLE void search(const QString &keyword, const QString &source,
                            int count = 20, int page = 1);
    Q_INVOKABLE void loadPlaylist(const QString &playlistId, int limit = 20);
    Q_INVOKABLE void requestUrl(const QString &id, const QString &source,
                                const QString &quality, bool nocache = false);
    Q_INVOKABLE void requestLyric(const QString &id, const QString &source);
    Q_INVOKABLE void requestCover(const QString &picId, const QString &source, int size = 500);
    /** 换源搜索：按「歌名 歌手」在指定音源找同名曲，用于原音源拿不到直链时的兜底 */
    Q_INVOKABLE void searchAlt(const QString &keyword, const QString &source, int count = 8);
    /** 服务端联调自检：对当前接口连发 count 次 url 请求（无视 429 与限频），
     *  每次结果通过 probeLine 回传「状态码 + 耗时 + 响应片段」，便于在服务端顺着查 */
    Q_INVOKABLE void probeApi(const QString &songId, const QString &source,
                              const QString &quality, int count = 5);

    /** 任一音质已缓存的非空直链（用于音质降级失败时直接复用，避免二次回源） */
    Q_INVOKABLE QString cachedUrlFor(const QString &source, const QString &id,
                                    bool allowExpired = false) const;

    /** 归一化搜索结果：artist 数组拼成 "A / B"，补齐 id/pic_id/lyric_id 等字段 */
    static QVariantMap normalizeSong(const QJsonObject &raw, const QString &defaultSource);

signals:
    void baseUrlChanged();
    void ignore429Changed();
    void originDirectChanged();
    void originAddressChanged();
    void originHostChanged();
    /** 自检单行结果（状态码 / 耗时 / 响应片段 / 是否走了 POST） */
    void probeLine(const QString &text);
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
        /** 验证模式下 429 后「换方法」重试：true 用 POST 强制再打一次 */
        bool post = false;
        /** 验证模式下追加的时间戳参数，避免中间层缓存挡住，能真正打到服务端 */
        qint64 cacheBust = 0;
    };
    struct Entry {
        QVariant value;
        qint64 expiresAt = 0;
    };

    QUrl buildUrl(const QString &type, const QVariantMap &params) const;
    void enqueue(const Request &req);
    void pump();
    void handleReply(QNetworkReply *reply);
    /** 统一的结果处理（QNAM 与源站直连共用，避免两条路径的限流/重试逻辑分叉） */
    void processReply(const QString &kind, const QString &key, const QString &cacheKey,
                      int attempt, bool nocache, const QUrl &url,
                      int status, const QByteArray &body,
                      const QByteArray &retryAfterHdr, const QByteArray &cfRayHdr,
                      const QByteArray &serverHdr, const QByteArray &mitigatedHdr,
                      int netErr, const QString &errorString);

    /** 队列优先级：数字越小越先拿到令牌，直链优先保证「点下去能尽快出声」 */
    static int priorityOf(const QString &kind);
    /** 令牌桶：按时间补充令牌，控制单位时间内的上游请求数 */
    void refillTokens(qint64 nowMs);
    /** 单次泵调度，已存在更早的定时就不重复设置 */
    void schedulePump(qint64 delayMs);
    /** 指数退避 + 抖动（毫秒），用于限流 / 5xx 后重排队 */
    static qint64 backoffMs(int attempt, qint64 base);
    /** 该接口类型的熔断截止时间（0 表示未熔断） */
    qint64 breakUntil(const QString &kind) const { return _breakUntil.value(kind, 0); }

    /** allowExpired：命中已过期条目也返回，用于上游不可用时拿旧结果兜底出声 */
    bool cacheLookup(const QString &cacheKey, QVariant *out, bool allowExpired = false);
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
    QTimer m_pumpTimer;

    /* ---- 令牌桶状态：容量 3（只允许打开页面时的小突发），每秒补充 0.25 个 ≈ 15 次/分钟 ---- */
    double _tokens = 3.0;
    qint64 _lastRefillMs = 0;

    /* ---- 按接口类型的熔断与失败连击计数，避免某一类接口把配额全烧掉 ---- */
    QHash<QString, qint64> _breakUntil;
    QHash<QString, int> _failStreak;

    QHash<QString, Entry> m_cache;
    QJsonObject m_disk;
    QString m_cachePath;
    QTimer m_saveTimer;

    QString m_baseUrl;
    /** 服务端验证模式：忽略 429 限速（见 ignore429 属性说明） */
    bool m_ignore429 = false;
    /** FEIXUE_API_BASE 是否已锁定接口地址（联调时不让界面覆盖） */
    bool m_envLocked = false;
    /* 源站直连：m_originAddress 形如 1.2.3.4 或 1.2.3.4:8443 */
    bool m_originDirect = false;
    QString m_originAddress;
    QString m_originHost;
};

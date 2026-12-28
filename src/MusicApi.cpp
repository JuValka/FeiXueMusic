#include "MusicApi.h"

#include <QNetworkRequest>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSslSocket>
#include <QSaveFile>
#include <QDebug>

namespace {
const QString kDefaultBase = QStringLiteral("https://music-api.gdstudio.xyz/api.php");

// 与 js/api.js 的 DISK 表保持一致
constexpr qint64 TTL_LYRIC = 30LL * 24 * 60 * 60 * 1000;
constexpr qint64 TTL_LYRIC_EMPTY = 12LL * 60 * 60 * 1000;
constexpr qint64 TTL_PIC = 7LL * 24 * 60 * 60 * 1000;
constexpr qint64 TTL_PLAYLIST = 6LL * 60 * 60 * 1000;
constexpr qint64 TTL_SEARCH = 60LL * 60 * 1000;
constexpr qint64 TTL_URL = 40LL * 60 * 1000;
/** 直链拿不到（VIP/版权）时的短负缓存，避免反复回源被限流 */
constexpr qint64 TTL_URL_EMPTY = 5LL * 60 * 1000;
/** 网络层失败（超时/断网）不是「真的没有直链」，只做极短负缓存，避免把一次抖动记成 5 分钟不可播 */
constexpr qint64 TTL_URL_ERROR = 20LL * 1000;
constexpr qint64 TTL_ALT_SEARCH = 6LL * 60 * 60 * 1000;
/** 封面接口失败/为空时的短负缓存 */
constexpr qint64 TTL_PIC_EMPTY = 30LL * 60 * 1000;
}

MusicApi::MusicApi(QObject *parent)
    : QObject(parent)
{
    m_baseUrl = kDefaultBase;
    qInfo() << "[MusicApi] TLS available:" << QSslSocket::supportsSsl()
            << QSslSocket::sslLibraryVersionString();

    m_cachePath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                  + QStringLiteral("/apicache.json");
    loadDiskCache();

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(2500);
    connect(&m_saveTimer, &QTimer::timeout, this, [this]() {
        QDir().mkpath(QFileInfo(m_cachePath).absolutePath());
        QSaveFile f(m_cachePath);
        if (!f.open(QIODevice::WriteOnly))
            return;
        f.write(QJsonDocument(m_disk).toJson(QJsonDocument::Compact));
        f.commit();
    });

    connect(&m_nam, &QNetworkAccessManager::finished, this, [this](QNetworkReply *reply) {
        handleReply(reply);
    });

    m_pumpTimer.setSingleShot(true);
    connect(&m_pumpTimer, &QTimer::timeout, this, [this]() { pump(); });
}

MusicApi::~MusicApi()
{
    if (m_saveTimer.isActive()) {
        m_saveTimer.stop();
        QDir().mkpath(QFileInfo(m_cachePath).absolutePath());
        QSaveFile f(m_cachePath);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(m_disk).toJson(QJsonDocument::Compact));
            f.commit();
        }
    }
}

void MusicApi::setBaseUrl(const QString &url)
{
    const QString trimmed = url.trimmed();
    const QString next = trimmed.isEmpty() ? kDefaultBase : trimmed;
    if (next == m_baseUrl)
        return;
    m_baseUrl = next;
    emit baseUrlChanged();
}

/* ------------------------------ 缓存 ------------------------------ */

void MusicApi::loadDiskCache()
{
    QFile f(m_cachePath);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (doc.isObject())
        m_disk = doc.object();
}

void MusicApi::scheduleDiskSave()
{
    if (!m_saveTimer.isActive())
        m_saveTimer.start();
}

bool MusicApi::cacheLookup(const QString &cacheKey, QVariant *out)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    auto it = m_cache.find(cacheKey);
    if (it != m_cache.end()) {
        if (it->expiresAt > now) {
            *out = it->value;
            return true;
        }
        m_cache.erase(it);
    }
    const QJsonObject entry = m_disk.value(cacheKey).toObject();
    if (!entry.isEmpty() && entry.value(QStringLiteral("e")).toDouble() > now) {
        const QVariant v = entry.value(QStringLiteral("v")).toVariant();
        m_cache.insert(cacheKey, Entry{v, static_cast<qint64>(entry.value(QStringLiteral("e")).toDouble())});
        *out = v;
        return true;
    }
    return false;
}

void MusicApi::cacheStore(const QString &cacheKey, const QVariant &value, qint64 ttlMs)
{
    const qint64 exp = QDateTime::currentMSecsSinceEpoch() + ttlMs;
    m_cache.insert(cacheKey, Entry{value, exp});
    QJsonObject entry;
    entry.insert(QStringLiteral("e"), double(exp));
    entry.insert(QStringLiteral("v"), QJsonValue::fromVariant(value));
    m_disk.insert(cacheKey, entry);
    scheduleDiskSave();
}

/* ------------------------------ 请求调度 ------------------------------ */

QUrl MusicApi::buildUrl(const QString &type, const QVariantMap &params) const
{
    QUrl url(m_baseUrl);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("types"), type);
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        const QString v = it.value().toString();
        if (v.isEmpty())
            continue;
        q.addQueryItem(it.key(), v);
    }
    url.setQuery(q);
    return url;
}

void MusicApi::enqueue(const Request &req)
{
    // 同一个 cacheKey 已在途：直接复用，不再占用上游配额
    if (!req.cacheKey.isEmpty() && m_inflight.contains(req.cacheKey))
        return;
    if (!req.cacheKey.isEmpty())
        m_inflight.insert(req.cacheKey, req.kind);
    // 直链请求决定"能不能马上出声"，插到队首，不被歌词/封面/搜索挡住
    if (req.kind == QStringLiteral("url"))
        m_queue.prepend(req);
    else
        m_queue.append(req);
    pump();
}

void MusicApi::pump()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_cooldownUntil > now) {
        if (!m_pumpTimer.isActive())
            m_pumpTimer.start(int(qMin<qint64>(m_cooldownUntil - now, 5000)));
        return;
    }

    while (m_active < kConcurrency && !m_queue.isEmpty()) {
        const Request req = m_queue.takeFirst();
        QNetworkRequest nr(req.url);
        nr.setHeader(QNetworkRequest::UserAgentHeader,
                     QStringLiteral("SolaraQt/1.0 (Qt; Android)"));
        nr.setRawHeader("Accept", "application/json");
        // 直链接口上游要现场回源取链，通常 10~18s，给足超时避免误判失败
        nr.setTransferTimeout(req.kind == QStringLiteral("url") ? 35000 : 20000);

        QNetworkReply *reply = m_nam.get(nr);
        reply->setProperty("kind", req.kind);
        reply->setProperty("key", req.key);
        reply->setProperty("cacheKey", req.cacheKey);
        reply->setProperty("attempt", req.attempt);
        reply->setProperty("nocache", req.nocache);
        reply->setProperty("url", req.url.toString());
        ++m_active;
    }
}

void MusicApi::handleReply(QNetworkReply *reply)
{
    reply->deleteLater();
    --m_active;

    const QString kind = reply->property("kind").toString();
    const QString key = reply->property("key").toString();
    const QString cacheKey = reply->property("cacheKey").toString();
    const int attempt = reply->property("attempt").toInt();
    const bool nocache = reply->property("nocache").toBool();
    const QUrl url(reply->property("url").toString());
    if (!cacheKey.isEmpty())
        m_inflight.remove(cacheKey);

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    const bool httpOk = (status >= 200 && status < 300);
    const bool retryable = (status == 429 || status == 1015 || status >= 500
                            || reply->error() == QNetworkReply::TimeoutError
                            || reply->error() == QNetworkReply::TemporaryNetworkFailureError
                            || reply->error() == QNetworkReply::NetworkSessionFailedError);

    if (!httpOk || reply->error() != QNetworkReply::NoError) {
        /* 429 / 1015 / 5xx 视为上游整体不可用：记一个短窗口，期间新请求快速失败，避免把配额耗尽在必然失败的请求上 */
        if (status == 429 || status == 1015 || status >= 500) {
            const qint64 until = QDateTime::currentMSecsSinceEpoch() + 15000;
            if (until > m_upstreamDownUntil)
                m_upstreamDownUntil = until;
        }
        // 被限流：全局限流冷却，期间不再发新请求
        if (status == 429 || status == 1015 || status == 503) {
            const qint64 wait = 2500LL * (attempt + 1);
            const qint64 until = QDateTime::currentMSecsSinceEpoch() + wait;
            if (until > m_cooldownUntil)
                m_cooldownUntil = until;
        }
        if (retryable && attempt < 2) {
            Request again;
            again.url = url;
            again.kind = kind;
            again.key = key;
            again.cacheKey = cacheKey;
            again.attempt = attempt + 1;
            again.nocache = nocache;
            QTimer::singleShot(700 * (attempt + 1), this, [this, again]() { enqueue(again); });
            pump();
            return;
        }
        const QString reason = reply->errorString();
        qWarning() << "[MusicApi]" << kind << "failed, HTTP" << status << reason
                   << "retryable" << retryable << "attempt" << attempt;
        // 失败也落负缓存，避免短时间内反复回源（仅非限流失败）
        // 注意：网络层失败只做 20 秒短负缓存，否则一次抖动会让同曲 5 分钟内彻底不可播
        if (status != 429 && status != 1015 && status < 500 && !nocache) {
            if (kind == QLatin1String("url"))
                cacheStore(cacheKey, QString(), TTL_URL_ERROR);
            else if (kind == QLatin1String("pic"))
                cacheStore(cacheKey, QString(), TTL_PIC_EMPTY);
        }
        if (kind == QLatin1String("url")) {
            emit urlFailed(key, reason);
        } else if (kind == QLatin1String("search") || kind == QLatin1String("playlist")
                   || kind == QLatin1String("search_alt")) {
            emit failed(QStringLiteral("网络请求失败：%1").arg(reason));
            if (kind == QLatin1String("search"))
                emit searchFinished({});
            else if (kind == QLatin1String("search_alt"))
                emit altSearchFinished(key.split(QLatin1Char('|')).value(2), {});
            else
                emit playlistFinished({});
        } else {
            emit failed(QStringLiteral("网络请求失败：%1").arg(reason));
            if (kind == QLatin1String("lyric"))
                emit lyricResolved(key, QString());
            else if (kind == QLatin1String("pic"))
                emit coverResolved(key, QString());
        }
        pump();
        return;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &err);
    if (err.error != QJsonParseError::NoError) {
        if (kind == QLatin1String("url"))
            emit urlFailed(key, QStringLiteral("接口返回异常"));
        else if (kind == QLatin1String("search"))
            emit searchFinished({});
        else if (kind == QLatin1String("search_alt"))
            emit altSearchFinished(key.split(QLatin1Char('|')).value(2), {});
        else if (kind == QLatin1String("playlist"))
            emit playlistFinished({});
        else if (kind == QLatin1String("lyric"))
            emit lyricResolved(key, QString());
        else if (kind == QLatin1String("pic"))
            emit coverResolved(key, QString());
        pump();
        return;
    }

    if (kind == QLatin1String("search")) {
        QVariantList songs;
        const QJsonArray arr = doc.isArray() ? doc.array() : QJsonArray();
        for (const QJsonValue &v : arr) {
            if (!v.isObject())
                continue;
            const QVariantMap song = normalizeSong(v.toObject(), QStringLiteral("netease"));
            if (!song.isEmpty())
                songs.append(song);
        }
        cacheStore(key, songs, TTL_SEARCH);
        emit searchFinished(songs);
    } else if (kind == QLatin1String("search_alt")) {
        /* 换源搜索：key 形如 altsearch|source|query|count，需要把 source 带回给结果 */
        const QStringList parts = key.split(QLatin1Char('|'));
        const QString src = parts.value(1, QStringLiteral("kuwo"));
        const QString query = parts.value(2);
        QVariantList songs;
        const QJsonArray arr = doc.isArray() ? doc.array() : QJsonArray();
        for (const QJsonValue &v : arr) {
            if (!v.isObject())
                continue;
            const QVariantMap song = normalizeSong(v.toObject(), src);
            if (song.isEmpty() || song.value(QStringLiteral("id")).toString().isEmpty())
                continue;
            songs.append(song);
        }
        cacheStore(cacheKey, songs, TTL_ALT_SEARCH);
        qInfo() << "[MusicApi] search_alt" << src << query << "hits" << songs.size();
        emit altSearchFinished(query, songs);
    } else if (kind == QLatin1String("playlist")) {
        QVariantList songs;
        const QJsonObject root = doc.object();
        const QJsonArray tracks = root.value(QStringLiteral("playlist")).toObject()
                                      .value(QStringLiteral("tracks")).toArray();
        for (const QJsonValue &v : tracks) {
            const QJsonObject t = v.toObject();
            const QString id = t.value(QStringLiteral("id")).toVariant().toString();
            if (id.isEmpty())
                continue;
            QStringList artistNames;
            const QJsonArray ar = t.value(QStringLiteral("ar")).toArray();
            for (const QJsonValue &a : ar) {
                const QJsonObject ao = a.toObject();
                const QString n = ao.value(QStringLiteral("name")).toString();
                if (!n.isEmpty())
                    artistNames << n;
            }
            if (artistNames.isEmpty()) {
                const QJsonObject arObj = t.value(QStringLiteral("ar")).toObject();
                if (arObj.value(QStringLiteral("name")).isString())
                    artistNames << arObj.value(QStringLiteral("name")).toString();
            }
            const QJsonObject al = t.value(QStringLiteral("al")).toObject();
            QVariantMap song;
            song.insert(QStringLiteral("id"), id);
            song.insert(QStringLiteral("name"), t.value(QStringLiteral("name")).toString());
            song.insert(QStringLiteral("artist"),
                        artistNames.isEmpty() ? QStringLiteral("未知艺术家")
                                              : artistNames.join(QStringLiteral(" / ")));
            song.insert(QStringLiteral("album"), al.value(QStringLiteral("name")).toString());
            song.insert(QStringLiteral("source"), QStringLiteral("netease"));
            song.insert(QStringLiteral("lyric_id"), id);
            song.insert(QStringLiteral("url_id"), id);
            song.insert(QStringLiteral("pic_id"),
                        al.value(QStringLiteral("pic_str")).toVariant().toString());
            song.insert(QStringLiteral("pic"), al.value(QStringLiteral("picUrl")).toString());
            songs.append(song);
        }
        cacheStore(key, songs, TTL_PLAYLIST);
        emit playlistFinished(songs);
        emit playlistLoaded(key.split(QLatin1Char('|')).value(1), songs);
    } else if (kind == QLatin1String("url")) {
        const QString u = doc.object().value(QStringLiteral("url")).toString();
        if (u.isEmpty()) {
            cacheStore(cacheKey, QString(), TTL_URL_EMPTY);
            emit urlFailed(key, QStringLiteral("该歌曲暂无可用直链（可能是 VIP / 版权限制）"));
        } else {
            cacheStore(cacheKey, u, TTL_URL);
            emit urlResolved(key, u);
        }
    } else if (kind == QLatin1String("lyric")) {
        const QJsonObject o = doc.object();
        QString lrc = o.value(QStringLiteral("lyric")).toString();
        if (lrc.isEmpty())
            lrc = o.value(QStringLiteral("lrc")).toObject().value(QStringLiteral("lyric")).toString();
        if (lrc.isEmpty())
            lrc = o.value(QStringLiteral("lyricContent")).toString();
        if (lrc.isEmpty())
            lrc = o.value(QStringLiteral("content")).toString();
        cacheStore(key, lrc, lrc.isEmpty() ? TTL_LYRIC_EMPTY : TTL_LYRIC);
        emit lyricResolved(key, lrc);
    } else if (kind == QLatin1String("pic")) {
        const QString u = doc.object().value(QStringLiteral("url")).toString();
        cacheStore(cacheKey, u, u.isEmpty() ? TTL_PIC_EMPTY : TTL_PIC);
        emit coverResolved(key, u);
    }

    pump();
}

/* ------------------------------ 对外接口 ------------------------------ */

QVariantMap MusicApi::normalizeSong(const QJsonObject &raw, const QString &defaultSource)
{
    const QString name = raw.value(QStringLiteral("name")).toString().trimmed();
    if (name.isEmpty())
        return {};

    QString id = raw.value(QStringLiteral("id")).toVariant().toString();
    if (id.isEmpty())
        id = raw.value(QStringLiteral("songId")).toVariant().toString();
    if (id.isEmpty())
        id = raw.value(QStringLiteral("url_id")).toVariant().toString();
    if (id.isEmpty())
        id = name;

    QString artistText;
    const QJsonValue av = raw.value(QStringLiteral("artist"));
    if (av.isObject()) {
        artistText = av.toObject().value(QStringLiteral("name")).toString();
    } else if (av.isArray()) {
        QStringList parts;
        for (const QJsonValue &v : av.toArray()) {
            if (v.isObject())
                parts << v.toObject().value(QStringLiteral("name")).toString();
            else if (v.isString())
                parts << v.toString();
        }
        parts.removeAll(QString());
        artistText = parts.join(QStringLiteral(" / "));
    } else {
        artistText = av.toString();
    }
    if (artistText.trimmed().isEmpty())
        artistText = QStringLiteral("未知艺术家");

    QString source = raw.value(QStringLiteral("source")).toString();
    if (source.isEmpty())
        source = defaultSource;

    QVariantMap song;
    song.insert(QStringLiteral("id"), id);
    song.insert(QStringLiteral("name"), name);
    song.insert(QStringLiteral("artist"), artistText);
    song.insert(QStringLiteral("album"), raw.value(QStringLiteral("album")).toString());
    song.insert(QStringLiteral("source"), source);
    song.insert(QStringLiteral("pic_id"), raw.value(QStringLiteral("pic_id")).toVariant().toString());
    song.insert(QStringLiteral("pic"), raw.value(QStringLiteral("pic")).toString());
    song.insert(QStringLiteral("lyric_id"),
                raw.value(QStringLiteral("lyric_id")).toVariant().toString().isEmpty()
                    ? id
                    : raw.value(QStringLiteral("lyric_id")).toVariant().toString());
    song.insert(QStringLiteral("url_id"),
                raw.value(QStringLiteral("url_id")).toVariant().toString().isEmpty()
                    ? id
                    : raw.value(QStringLiteral("url_id")).toVariant().toString());
    return song;
}

void MusicApi::search(const QString &keyword, const QString &source, int count, int page)
{
    const QString kw = keyword.trimmed();
    if (kw.isEmpty())
        return;
    const QString cacheKey = QStringLiteral("search|%1|%2|%3|%4").arg(source).arg(kw).arg(count).arg(page);
    QVariant hit;
    if (cacheLookup(cacheKey, &hit)) {
        emit searchFinished(hit.toList());
        return;
    }
    QVariantMap p;
    p.insert(QStringLiteral("source"), source);
    p.insert(QStringLiteral("name"), kw);
    p.insert(QStringLiteral("count"), count);
    p.insert(QStringLiteral("pages"), page);
    enqueue(Request{buildUrl(QStringLiteral("search"), p), QStringLiteral("search"), cacheKey, cacheKey, 0, false});
}

void MusicApi::loadPlaylist(const QString &playlistId, int limit)
{
    const QString cacheKey = QStringLiteral("playlist|%1|%2").arg(playlistId).arg(limit);
    QVariant hit;
    if (cacheLookup(cacheKey, &hit)) {
        emit playlistFinished(hit.toList());
        emit playlistLoaded(playlistId, hit.toList());
        return;
    }
    QVariantMap p;
    p.insert(QStringLiteral("id"), playlistId);
    p.insert(QStringLiteral("limit"), limit);
    p.insert(QStringLiteral("offset"), 0);
    enqueue(Request{buildUrl(QStringLiteral("playlist"), p), QStringLiteral("playlist"), cacheKey, cacheKey, 0, false});
}

void MusicApi::requestUrl(const QString &id, const QString &source, const QString &quality, bool nocache)
{
    const QString key = QStringLiteral("%1|%2|%3").arg(source, id, quality);
    const QString cacheKey = QStringLiteral("url|") + key;
    /* 上游刚被限流 / 5xx：不再发必然失败的请求，直接把可重试的状态回给播放器 */
    if (QDateTime::currentMSecsSinceEpoch() < m_upstreamDownUntil) {
        emit urlFailed(key, QStringLiteral("上游暂时不可用（限流或 5xx），稍后自动重试"));
        return;
    }
    if (!nocache) {
        QVariant hit;
        if (cacheLookup(cacheKey, &hit)) {
            const QString cached = hit.toString();
            if (cached.isEmpty())
                emit urlFailed(key, QStringLiteral("该歌曲暂无可用直链（可能是 VIP / 版权限制）"));
            else
                emit urlResolved(key, cached);
            return;
        }
    }
    QVariantMap p;
    p.insert(QStringLiteral("id"), id);
    p.insert(QStringLiteral("source"), source);
    p.insert(QStringLiteral("br"), quality);
    enqueue(Request{buildUrl(QStringLiteral("url"), p), QStringLiteral("url"), key, cacheKey, 0, nocache});
}

void MusicApi::searchAlt(const QString &keyword, const QString &source, int count)
{
    const QString kw = keyword.trimmed();
    if (kw.isEmpty())
        return;
    const QString src = source.isEmpty() ? QStringLiteral("kuwo") : source;
    const QString cacheKey = QStringLiteral("altsearch|%1|%2|%3").arg(src, kw).arg(count);
    QVariant hit;
    if (cacheLookup(cacheKey, &hit)) {
        emit altSearchFinished(kw, hit.toList());
        return;
    }
    QVariantMap p;
    p.insert(QStringLiteral("source"), src);
    p.insert(QStringLiteral("name"), kw);
    p.insert(QStringLiteral("count"), count);
    p.insert(QStringLiteral("pages"), 1);
    enqueue(Request{buildUrl(QStringLiteral("search"), p), QStringLiteral("search_alt"),
                   cacheKey, cacheKey, 0, false});
}

QString MusicApi::cachedUrlFor(const QString &source, const QString &id, bool allowExpired) const
{
    static const QStringList kBr{QStringLiteral("999"), QStringLiteral("320"),
                                 QStringLiteral("192"), QStringLiteral("128")};
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    /* 第一轮只认未过期；allowExpired 时再放宽到「只要曾经解析成功过」，用于上游挂掉时兜底出声 */
    for (int pass = 0; pass < (allowExpired ? 2 : 1); ++pass) {
        for (const QString &br : kBr) {
            const QString k = QStringLiteral("url|%1|%2|%3").arg(source, id, br);
            const auto it = m_cache.constFind(k);
            if (it == m_cache.constEnd())
                continue;
            if (pass == 0 && it.value().expiresAt <= now)
                continue;
            const QString u = it.value().value.toString();
            if (!u.isEmpty())
                return u;
        }
    }
    return QString();
}

void MusicApi::requestLyric(const QString &id, const QString &source)
{
    const QString cacheKey = QStringLiteral("lyric|%1|%2").arg(source, id);
    /* 上游不可用期间不再发歌词请求，直接给空结果（歌词接口同样吃配额） */
    if (QDateTime::currentMSecsSinceEpoch() < m_upstreamDownUntil) {
        emit lyricResolved(id, QString());
        return;
    }
    QVariant hit;
    if (cacheLookup(cacheKey, &hit)) {
        emit lyricResolved(id, hit.toString());
        return;
    }
    QVariantMap p;
    p.insert(QStringLiteral("id"), id);
    p.insert(QStringLiteral("source"), source);
    enqueue(Request{buildUrl(QStringLiteral("lyric"), p), QStringLiteral("lyric"), id, cacheKey, 0, false});
}

void MusicApi::requestCover(const QString &picId, const QString &source, int size)
{
    if (picId.isEmpty())
        return;
    if (QDateTime::currentMSecsSinceEpoch() < m_upstreamDownUntil) {
        emit coverResolved(picId, QString());
        return;
    }
    const QString cacheKey = QStringLiteral("pic|%1|%2|%3").arg(source, picId).arg(size);
    QVariant hit;
    if (cacheLookup(cacheKey, &hit)) {
        emit coverResolved(picId, hit.toString());
        return;
    }
    QVariantMap p;
    p.insert(QStringLiteral("id"), picId);
    p.insert(QStringLiteral("source"), source);
    p.insert(QStringLiteral("size"), size);
    enqueue(Request{buildUrl(QStringLiteral("pic"), p), QStringLiteral("pic"), picId, cacheKey, 0, false});
}

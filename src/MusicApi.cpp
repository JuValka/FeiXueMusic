#include "MusicApi.h"
#include "OriginSocket.h"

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
#include <QRandomGenerator>
#include <QDebug>
#include <QSettings>
#include <QElapsedTimer>
#include <algorithm>

namespace {
const QString kDefaultBase = QStringLiteral("https://music-api.gdstudio.xyz/api.php");

// 与 js/api.js 的 DISK 表保持一致
constexpr qint64 TTL_LYRIC = 30LL * 24 * 60 * 60 * 1000;
constexpr qint64 TTL_LYRIC_EMPTY = 12LL * 60 * 60 * 1000;
constexpr qint64 TTL_PIC = 7LL * 24 * 60 * 60 * 1000;
constexpr qint64 TTL_PLAYLIST = 6LL * 60 * 60 * 1000;
/** 榜单/搜索「最后一份好数据」的保留期：上游整站 521 时还能有内容可看 */
constexpr qint64 TTL_LASTGOOD = 30LL * 24 * 60 * 60 * 1000;
constexpr qint64 TTL_SEARCH = 60LL * 60 * 1000;
constexpr qint64 TTL_URL = 40LL * 60 * 1000;
/** 直链拿不到（VIP/版权）时的短负缓存，避免反复回源被限流 */
constexpr qint64 TTL_URL_EMPTY = 5LL * 60 * 1000;
/** 网络层失败（超时/断网）不是「真的没有直链」，只做极短负缓存，避免把一次抖动记成 5 分钟不可播 */
constexpr qint64 TTL_URL_ERROR = 20LL * 1000;
constexpr qint64 TTL_ALT_SEARCH = 6LL * 60 * 60 * 1000;
/** 封面接口失败/为空时的短负缓存 */
constexpr qint64 TTL_PIC_EMPTY = 30LL * 60 * 1000;

/* ---- 出口限速参数 ----
 * 上游是共享的公益接口，Cloudflare 侧按 IP 限流。这里用令牌桶把「单位时间请求数」
 * 钉在阈值以下，而不是失败后猛重试：桶容量 5 允许短时间内打开页面时的小突发，
 * 之后按 0.4 个/秒（≈24 次/分钟）匀速放行。 */
constexpr double kBucketCap = 3.0;
constexpr double kRefillPerSec = 0.25;   // 15 次/分钟，实测 6 个请求连发就会触发 429，宁可慢一点
/** 限流（429/1015）时只做首发 + 1 次重试，快速失败交给上层延迟重试 */
constexpr int kMaxAttempts = 2;
/** 源站抖动（503/502/504/521…）时多试几次：实测 503 出现率约 40%，
 *  4 次重试能把「榜单/搜索」的失败率压到个位数，而 503 本身返回很快，不会拖时间 */
constexpr int kMaxAttemptsUnstable = 4;
/** 验证模式（忽略 429）下的重试次数：够看到服务端是否放行，又不至于死循环 */
constexpr int kMaxAttemptsIgnore429 = 60;
/** 验证模式下两次重试的间隔：固定 800ms，既不打死服务端，又能连续打出痕迹 */
constexpr int kIgnore429RetryDelayMs = 800;
/** 源站抖动时每次退避的基数（毫秒），按 1.2s / 2.4s / 4.8s 递增并加抖动 */
constexpr qint64 kUnstableBackoffBase = 1200;
/** 源站抖动只对「自己这一类接口」做很短的保护，别把播放请求连坐 */
constexpr qint64 kUnstableKindBreak = 1500;
/** 并发上限：无论浏览还是播放，全局最多 2 个请求同时在飞（用户明确要求不搞多并发）。
 *  速度靠缓存 + 预取，而不是靠并发。 */
constexpr int kConcurrencyBulk = 2;
/** 单请求超时：榜单/搜索实测要 5~23s，20s 会把正常响应剪断 */
constexpr int kTimeoutBulk = 32000;
/** 连续失败多少次后把该接口类型熔断得更久 */
constexpr int kStreakToLongBreak = 3;
/** 单次冷却上限，避免上游 Retry-After 给个超大值把应用卡死 */
constexpr qint64 kMaxCooldown = 120LL * 1000;
/** 磁盘缓存条目上限，超出时按到期时间丢弃最旧的一半 */
constexpr int kMaxDiskEntries = 4000;

/* Cloudflare / 源站故障类状态码：521/522/523/524/525 是「回源失败/源站不可达」，
 * 502/504 是网关错误。这些不是客户端打太快，只能退避等待，退避要给得更长。 */
inline bool isOriginDownStatus(int status)
{
    switch (status) {
    case 502: case 504: case 521: case 522: case 523: case 524: case 525:
        return true;
    default:
        return false;
    }
}
}

int MusicApi::priorityOf(const QString &kind)
{
    if (kind == QLatin1String("url"))
        return 0;   // 直链：决定能不能马上出声
    if (kind == QLatin1String("lyric"))
        return 0;   // 歌词与直链同级：切歌时两者必须一起飞，否则歌词总是慢半拍
    if (kind == QLatin1String("search") || kind == QLatin1String("playlist")
        || kind == QLatin1String("search_alt"))
        return 2;
    return 3;       // 封面等：最不影响可用性
}

qint64 MusicApi::backoffMs(int attempt, qint64 base)
{
    // base * 2^attempt，再乘 0.75~1.25 的抖动，避免多端同时重试再次撞在限流窗口上
    const qint64 raw = base * (1LL << qBound(0, attempt, 5));
    const double jitter = 0.75 + (QRandomGenerator::global()->generateDouble() * 0.5);
    return qMin<qint64>(qint64(raw * jitter), kMaxCooldown);
}


MusicApi::MusicApi(QObject *parent)
    : QObject(parent)
{
    m_baseUrl = kDefaultBase;
    /* 允许不改代码就切到自建缓存代理（见 tools/cache-proxy）：
     * 环境变量 FEIXUE_API_BASE 优先，其次 QSettings 的 api/baseUrl。 */
    const QString envBase = qEnvironmentVariable("FEIXUE_API_BASE").trimmed();
    m_envLocked = !envBase.isEmpty();
    if (m_envLocked)
        m_baseUrl = envBase;
    qInfo() << "[MusicApi] TLS available:" << QSslSocket::supportsSsl()
            << QSslSocket::sslLibraryVersionString();

    m_cachePath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                  + QStringLiteral("/apicache.json");
    loadDiskCache();

    m_ignore429 = QSettings().value(QStringLiteral("api/ignore429"), false).toBool();
    m_originDirect = QSettings().value(QStringLiteral("api/originDirect"), false).toBool();
    m_originAddress = QSettings().value(QStringLiteral("api/originAddress")).toString().trimmed();
    m_originHost = QSettings().value(QStringLiteral("api/originHost")).toString().trimmed();
    {
        /* 和 AppSettings 共用 api/base 这一份配置，避免两个键互相打架 */
        const QString saved = QSettings().value(QStringLiteral("api/base")).toString().trimmed();
        if (!saved.isEmpty() && !m_envLocked)
            m_baseUrl = saved;
    }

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

    /* 命令行自检钩子：FEIXUE_PROBE=5 启动时连发 5 次，结果打到日志（服务器联调时用） */
    if (!qEnvironmentVariable("FEIXUE_PROBE").trimmed().isEmpty()) {
        const int n = qEnvironmentVariable("FEIXUE_PROBE").toInt();
        QTimer::singleShot(1200, this, [this, n]() { probeApi(QStringLiteral("347230"), QStringLiteral("netease"), QStringLiteral("320"), n > 0 ? n : 5); });
    }

    /* 联调钩子：FEIXUE_TEST_429=1 时启动即打一次直链请求（配合本地 mock 验证 429 换方法重试） */
    if (qEnvironmentVariable("FEIXUE_TEST_429") == QLatin1String("1")) {
        QTimer::singleShot(800, this, [this]() {
            requestUrl(QStringLiteral("347230"), QStringLiteral("netease"), QStringLiteral("320"), true);
        });
    }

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

void MusicApi::setOriginDirect(bool on)
{
    if (m_originDirect == on)
        return;
    m_originDirect = on;
    QSettings().setValue(QStringLiteral("api/originDirect"), on);
    qWarning() << "[MusicApi] 源站直连" << (on ? "开启（绕过 CDN 边缘）" : "关闭");
    emit originDirectChanged();
    pump();
}

void MusicApi::setOriginAddress(const QString &v)
{
    const QString t = v.trimmed();
    if (t == m_originAddress)
        return;
    m_originAddress = t;
    QSettings().setValue(QStringLiteral("api/originAddress"), t);
    emit originAddressChanged();
}

void MusicApi::setOriginHost(const QString &v)
{
    const QString t = v.trimmed();
    if (t == m_originHost)
        return;
    m_originHost = t;
    QSettings().setValue(QStringLiteral("api/originHost"), t);
    emit originHostChanged();
}

void MusicApi::probeApi(const QString &songId, const QString &source,
                        const QString &quality, int count)
{
    count = qBound(1, count, 20);
    emit probeLine(QStringLiteral("开始自检：连发 %1 次 url 请求（已放开限频与冷却）").arg(count));
    /* 自检必须走独立的 QNetworkAccessManager：
     * 主 manager 的 finished 挂在 handleReply 上，会让自检请求污染正常队列（m_active 变负数） */
    auto *nam = new QNetworkAccessManager(this);
    const qint64 bustBase = QDateTime::currentMSecsSinceEpoch() % 1000000;
    for (int i = 0; i < count; ++i) {
        QVariantMap p;
        p.insert(QStringLiteral("id"), songId);
        p.insert(QStringLiteral("source"), source);
        p.insert(QStringLiteral("br"), quality);
        QUrl u = buildUrl(QStringLiteral("url"), p);
        QUrlQuery q(u.query());
        q.addQueryItem(QStringLiteral("_fx"), QString::number(bustBase + i));  // 绕过中间层缓存
        u.setQuery(q);

        QNetworkRequest nr(u);
        nr.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SolaraQt/1.0 (Qt; Android)"));
        nr.setRawHeader("Accept", "application/json");
        nr.setTransferTimeout(20000);

        auto *timer = new QElapsedTimer;
        timer->start();

        if (m_originDirect && !m_originAddress.isEmpty()) {
            /* 自检也走源站直连，这样比较「边缘 vs 源站」两个结果最直观 */
            QString addr = m_originAddress;
            int port = (u.scheme() == QLatin1String("https")) ? 443 : 80;
            const int colon = addr.lastIndexOf(QLatin1Char(':'));
            if (colon > 0 && !addr.contains(QLatin1Char(']'))) {
                bool okp = false;
                const int pv = addr.mid(colon + 1).toInt(&okp);
                if (okp) {
                    port = pv;
                    addr = addr.left(colon);
                }
            }
            const QString domain = m_originHost.isEmpty() ? u.host() : m_originHost;
            QString hostHeader = domain;
            if ((u.scheme() == QLatin1String("https") && port != 443)
                || (u.scheme() != QLatin1String("https") && port != 80))
                hostHeader += QStringLiteral(":%1").arg(port);
            auto *os = new OriginSocket(u, "GET", QByteArray(), addr, quint16(port),
                                        u.scheme() == QLatin1String("https"), domain, hostHeader,
                                        20000, this);
            const int idx0 = i + 1;
            connect(os, &OriginSocket::done, this, [this, timer, idx0](const OriginSocket::Reply &r) {
                const qint64 ms = timer->elapsed();
                delete timer;
                const QString snippet = QString::fromUtf8(r.body.left(160)).simplified();
                const QString lineText = QStringLiteral("#%1  源站直连  HTTP %2  %3ms  %4")
                                             .arg(idx0)
                                             .arg(r.status ? QString::number(r.status) : r.errorString)
                                             .arg(ms)
                                             .arg(snippet);
                qInfo().noquote() << "[Probe]" << lineText;
                emit probeLine(lineText);
            });
            os->start();
            continue;
        }

        auto *reply = nam->get(nr);
        const int idx = i + 1;
        nam->setProperty("probeCount", count);
        connect(reply, &QNetworkReply::finished, this, [this, reply, timer, idx, nam]() {
            const int st = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const qint64 ms = timer->elapsed();
            delete timer;
            const QByteArray body = reply->readAll();
            const QString snippet = QString::fromUtf8(body.left(160)).simplified();
            const QString lineText = QStringLiteral("#%1  HTTP %2  %3ms  %4")
                               .arg(idx)
                               .arg(st ? QString::number(st) : reply->errorString())
                               .arg(ms)
                               .arg(snippet);
            qInfo().noquote() << "[Probe]" << lineText;
            emit probeLine(lineText);
            reply->deleteLater();
            if (idx == nam->property("probeCount").toInt())
                nam->deleteLater();
        });
    }
}

void MusicApi::setIgnore429(bool on)
{
    if (m_ignore429 == on)
        return;
    m_ignore429 = on;
    {
        QSettings st;
        st.setValue(QStringLiteral("api/ignore429"), on);
    }
    if (on) {
        /* 打开时清掉残留的冷却 / 熔断，否则开关“没生效”的错觉都来自这里 */
        m_cooldownUntil = 0;
        _breakUntil.clear();
        _failStreak.clear();
        _tokens = 0.0;
        _lastRefillMs = 0;
        qWarning() << "[MusicApi] 429 忽略模式开启：不再限频、不再退避（仅用于自建服务端验证）";
    } else {
        qWarning() << "[MusicApi] 429 忽略模式关闭：恢复限频与退避";
    }
    emit ignore429Changed();
    pump();
}

void MusicApi::setBaseUrl(const QString &url)
{
    const QString trimmed = url.trimmed();
    const QString next = trimmed.isEmpty() ? kDefaultBase : trimmed;
    if (m_envLocked && next != m_baseUrl) {
        /* 环境变量 FEIXUE_API_BASE 优先级最高：调试时不允许被界面/配置文件覆盖 */
        qInfo() << "[MusicApi] 忽略 baseUrl 覆盖（FEIXUE_API_BASE 已锁定）" << next;
        return;
    }
    if (next == m_baseUrl)
        return;
    m_baseUrl = next;
    QSettings().setValue(QStringLiteral("api/base"), next);
    qInfo() << "[MusicApi] base url ->" << next;
    emit baseUrlChanged();
}

/* ------------------------------ 缓存 ------------------------------ */

void MusicApi::loadDiskCache()
{
    QFile f(m_cachePath);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;
    m_disk = doc.object();

    /* 启动时顺手清理：过期条目直接丢；条目过多时按到期时间保留最新的一部分，
     * 避免缓存文件随使用时间无限膨胀（写入是整份重写，越大会越慢）。 */
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QStringList keys = m_disk.keys();
    QList<QPair<qint64, QString>> alive;
    alive.reserve(keys.size());
    for (const QString &k : keys) {
        const QJsonObject e = m_disk.value(k).toObject();
        const qint64 exp = static_cast<qint64>(e.value(QStringLiteral("e")).toDouble());
        /* 过期条目不要立刻删：上游宕机时还要拿它做「最后一份好数据」兜底，
         * 超过 TTL_LASTGOOD 才真的清掉（否则重启一次缓存就全空了） */
        if (e.isEmpty() || exp + TTL_LASTGOOD <= now || !e.contains(QStringLiteral("v"))) {
            m_disk.remove(k);
            continue;
        }
        alive.append({exp, k});
    }
    if (alive.size() > kMaxDiskEntries) {
        std::sort(alive.begin(), alive.end(), [](const QPair<qint64, QString> &a,
                                                const QPair<qint64, QString> &b) {
            return a.first < b.first;
        });
        const int drop = alive.size() - kMaxDiskEntries / 2;
        for (int i = 0; i < drop; ++i)
            m_disk.remove(alive.at(i).second);
        qInfo() << "[MusicApi] 磁盘缓存裁剪" << drop << "条，保留" << m_disk.size();
    }
    if (m_disk.size() != keys.size())
        scheduleDiskSave();
}

void MusicApi::scheduleDiskSave()
{
    if (!m_saveTimer.isActive())
        m_saveTimer.start();
}

bool MusicApi::cacheLookup(const QString &cacheKey, QVariant *out, bool allowExpired)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    auto it = m_cache.find(cacheKey);
    if (it != m_cache.end()) {
        if (it->expiresAt > now || allowExpired) {
            *out = it->value;
            if (it->expiresAt <= now && !allowExpired)
                m_cache.erase(it);
            return true;
        }
        m_cache.erase(it);
    }
    const QJsonObject entry = m_disk.value(cacheKey).toObject();
    if (!entry.isEmpty()) {
        const qint64 exp = static_cast<qint64>(entry.value(QStringLiteral("e")).toDouble());
        if (exp > now || allowExpired) {
            const QVariant v = entry.value(QStringLiteral("v")).toVariant();
            m_cache.insert(cacheKey, Entry{v, exp});
            *out = v;
            return true;
        }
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

    /* 按优先级插入队列（同级保持先来先服务）：
     * url > lyric > search/playlist > pic，保证「点下去能出声」不被封面/歌词挡住。 */
    const int prio = priorityOf(req.kind);
    int at = m_queue.size();
    for (int i = 0; i < m_queue.size(); ++i) {
        if (priorityOf(m_queue.at(i).kind) > prio) {
            at = i;
            break;
        }
    }
    m_queue.insert(at, req);
    pump();
}

void MusicApi::refillTokens(qint64 nowMs)
{
    if (_lastRefillMs <= 0) {
        _lastRefillMs = nowMs;
        _tokens = qMin(_tokens, kBucketCap);
        return;
    }
    const qint64 elapsed = nowMs - _lastRefillMs;
    if (elapsed <= 0)
        return;
    _lastRefillMs = nowMs;
    _tokens = qMin(kBucketCap, _tokens + double(elapsed) / 1000.0 * kRefillPerSec);
}

void MusicApi::schedulePump(qint64 delayMs)
{
    const int ms = int(qBound<qint64>(qint64(20), delayMs, qint64(5000)));
    // 已有更早的定时，就不要用更晚的把它顶掉
    if (m_pumpTimer.isActive() && m_pumpTimer.remainingTime() >= 0
        && m_pumpTimer.remainingTime() <= ms)
        return;
    m_pumpTimer.start(ms);
}

void MusicApi::pump()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_ignore429 && m_cooldownUntil > now) {
        schedulePump(m_cooldownUntil - now);
        return;
    }

    refillTokens(now);

    while (!m_queue.isEmpty()) {
        /* 找出第一个不处于熔断窗口的请求；同类型被熔断时整队等它恢复，
         * 期间不会因为「急着发」而把配额耗在必然失败的请求上。 */
        /* 队列里还有「切歌必需」的请求（直链 / 歌词）时，封面等非关键请求不占并发槽，
         * 保证一次切歌最多只有 1 个 url + 1 个 lyric 在飞。 */
        bool playbackPending = false;
        for (const Request &r : m_queue) {
            if (priorityOf(r.kind) == 0) {
                playbackPending = true;
                break;
            }
        }
        /* 播放请求在排队：槽位只留给 url / lyric；否则（纯浏览）允许 kConcurrencyBulk 并发 */
        const int maxSlots = playbackPending ? kConcurrency : kConcurrencyBulk;   // slots 是 Qt 宏，别拿来当变量名
        if (m_active >= maxSlots)
            return;

        int pick = -1;
        qint64 waitUntil = 0;
        for (int i = 0; i < m_queue.size(); ++i) {
            if (playbackPending && priorityOf(m_queue.at(i).kind) > 0)
                continue;   // 非关键请求先让路
            const qint64 bu = breakUntil(m_queue.at(i).kind);
            if (bu <= now) {
                pick = i;
                break;
            }
            if (waitUntil == 0 || bu < waitUntil)
                waitUntil = bu;
        }
        if (pick < 0 && playbackPending) {
            /* 播放请求都在熔断中：先安排等它们恢复，别让封面把配额吃掉 */
            const qint64 bu0 = breakUntil(QStringLiteral("url"));
            const qint64 bu1 = breakUntil(QStringLiteral("lyric"));
            const qint64 bu = (bu0 == 0) ? bu1 : ((bu1 == 0) ? bu0 : qMin(bu0, bu1));
            schedulePump(qMax<qint64>(qint64(50), bu - now + 20));
            return;
        }
        if (pick < 0) {
            schedulePump(waitUntil - now + 20);
            return;
        }
        if (!m_ignore429 && _tokens < 1.0) {
            schedulePump(qint64((1.0 - _tokens) / kRefillPerSec * 1000.0) + 20);
            return;
        }

        const Request req = m_queue.takeAt(pick);
        if (!m_ignore429)
            _tokens -= 1.0;
        QUrl sendUrl = req.url;
        if (req.cacheBust > 0) {
            QUrlQuery q(sendUrl.query());
            q.addQueryItem(QStringLiteral("_fx"), QString::number(req.cacheBust));
            sendUrl.setQuery(q);
        }
        // 超时：url 需要现场回源取链（10~18s），榜单/搜索是慢接口
        const bool bulk = (req.kind == QStringLiteral("search") || req.kind == QStringLiteral("playlist")
                           || req.kind == QStringLiteral("search_alt"));
        const int timeoutMs = req.kind == QStringLiteral("url") ? 35000 : (bulk ? kTimeoutBulk : 20000);

        if (m_originDirect && !m_originAddress.isEmpty()) {
            /* ---- 源站直连：连 IP，Host/SNI 用域名 ---- */
            QString addr = m_originAddress;
            int port = (req.url.scheme() == QLatin1String("https")) ? 443 : 80;
            const int colon = addr.lastIndexOf(QLatin1Char(':'));
            if (colon > 0 && !addr.contains(QLatin1Char(']'))) {
                bool ok = false;
                const int p = addr.mid(colon + 1).toInt(&ok);
                if (ok) {
                    port = p;
                    addr = addr.left(colon);
                }
            }
            const QString domain = m_originHost.isEmpty() ? req.url.host() : m_originHost;
            QString hostHeader = domain;
            if ((req.url.scheme() == QLatin1String("https") && port != 443)
                || (req.url.scheme() != QLatin1String("https") && port != 80))
                hostHeader += QStringLiteral(":%1").arg(port);

            QUrl target = sendUrl;
            QByteArray method = "GET";
            QByteArray bodyBytes;
            if (req.post) {
                method = "POST";
                for (const auto &item : QUrlQuery(target).queryItems(QUrl::FullyEncoded))
                    bodyBytes += item.first.toUtf8() + "=" + item.second.toUtf8() + "&";
                target.setQuery(QString());
            }

            auto *os = new OriginSocket(target, method, bodyBytes, addr, quint16(port),
                                        req.url.scheme() == QLatin1String("https"),
                                        domain, hostHeader, timeoutMs, this);
            const QString kind = req.kind;
            const QString key = req.key;
            const QString cacheKey = req.cacheKey;
            const int attempt = req.attempt;
            const bool nocache = req.nocache;
            const QUrl origUrl = req.url;
            connect(os, &OriginSocket::done, this, [this, kind, key, cacheKey, attempt, nocache, origUrl]
                    (const OriginSocket::Reply &r) {
                --m_active;
                auto hdr = [&r](const QByteArray &name) {
                    for (const auto &h : r.headers)
                        if (h.first == name)
                            return h.second;
                    return QByteArray();
                };
                const int netErr = r.networkError && r.status == 0 ? int(QNetworkReply::TimeoutError) : 0;
                processReply(kind, key, cacheKey, attempt, nocache, origUrl, r.status, r.body,
                             hdr("retry-after"), hdr("cf-ray"), hdr("server"), hdr("cf-mitigated"),
                             netErr, r.errorString);
                pump();
            });
            ++m_active;
            os->start();
            continue;
        }

        QNetworkRequest nr(sendUrl);
        nr.setHeader(QNetworkRequest::UserAgentHeader,
                     QStringLiteral("SolaraQt/1.0 (Qt; Android)"));
        nr.setRawHeader("Accept", "application/json");
        nr.setTransferTimeout(timeoutMs);

        QNetworkReply *reply = nullptr;
        if (req.post) {
            /* 验证模式「换方法」：同一个接口用 POST 再打一次，
             * 服务端日志里能立刻区分是哪一种调用方式被 429 的 */
            nr.setHeader(QNetworkRequest::ContentTypeHeader,
                         QStringLiteral("application/x-www-form-urlencoded"));
            QByteArray body;
            for (const auto &item : QUrlQuery(sendUrl).queryItems(QUrl::FullyEncoded))
                body += item.first.toUtf8() + "=" + item.second.toUtf8() + "&";
            sendUrl.setQuery(QString());
            nr.setUrl(sendUrl);
            reply = m_nam.post(nr, body);
        } else {
            reply = m_nam.get(nr);
        }
        reply->setProperty("kind", req.kind);
        reply->setProperty("key", req.key);
        reply->setProperty("cacheKey", req.cacheKey);
        reply->setProperty("attempt", req.attempt);
        reply->setProperty("nocache", req.nocache);
        reply->setProperty("url", req.url.toString());
        reply->setProperty("startedAt", now);
        ++m_active;
    }
}

void MusicApi::handleReply(QNetworkReply *reply)
{
    reply->deleteLater();
    --m_active;
    const QByteArray body = reply->readAll();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    /* 有 HTTP 状态码时，网络层错误（如 4xx 带来的 ContentAccessDenied）不算“网络故障” */
    const int netErr = status > 0 ? int(QNetworkReply::NoError) : int(reply->error());
    processReply(reply->property("kind").toString(),
                 reply->property("key").toString(),
                 reply->property("cacheKey").toString(),
                 reply->property("attempt").toInt(),
                 reply->property("nocache").toBool(),
                 QUrl(reply->property("url").toString()),
                 status, body,
                 reply->rawHeader("Retry-After"), reply->rawHeader("cf-ray"),
                 reply->rawHeader("server"), reply->rawHeader("cf-mitigated"),
                 netErr, reply->errorString());
}

void MusicApi::processReply(const QString &kind, const QString &key, const QString &cacheKey,
                            int attempt, bool nocache, const QUrl &url,
                            int status, const QByteArray &body,
                            const QByteArray &retryAfterHdr, const QByteArray &cfRayHdr,
                            const QByteArray &serverHdr, const QByteArray &mitigatedHdr,
                            int netErr, const QString &errorString)
{
    const bool httpOk = (status >= 200 && status < 300);
    if (!cacheKey.isEmpty())
        m_inflight.remove(cacheKey);
    /* 429 / 1015 才是「你打太快」（按 IP 计，必须全局降频）；
     * 503 是源站自己的过载/抖动（实测连发 6 个就冒 2 个，静默一下就恢复），
     * 混进限流处理会让榜单和搜索被冻结好几分钟——这才是「榜单加载不出来」的真因。 */
    const bool throttled = (status == 429 || status == 1015) && !m_ignore429;
    const bool unstable = (status == 503 || status == 500 || status == 502 || status == 504
                           || status == 520 || status == 521 || status == 522 || status == 523
                           || status == 524 || status == 525);
    /* rateLimited 决定「要不要重试」，throttled 决定「要不要冷却」——忽略模式下两者分离 */
    const bool rateLimited = (status == 429 || status == 1015);
    const bool ignored429 = rateLimited && m_ignore429;
    const bool originDown = isOriginDownStatus(status);
    const bool serverErr = (status >= 500);
    const bool retryable = (rateLimited || serverErr
                            || netErr == QNetworkReply::TimeoutError
                            || netErr == QNetworkReply::TemporaryNetworkFailureError
                            || netErr == QNetworkReply::NetworkSessionFailedError);
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

    /* 上游给出的 Retry-After（秒）：有就严格照做，这是最不容易再撞限流的做法 */
    int retryAfterSec = 0;
    if (!httpOk) {
        const QByteArray ra = retryAfterHdr.trimmed();
        if (!ra.isEmpty()) {
            bool ok = false;
            const int v = ra.toInt(&ok);
            if (ok && v > 0)
                retryAfterSec = qMin<int>(v, int(kMaxCooldown / 1000));
        }
    }

    if (!httpOk || netErr != QNetworkReply::NoError) {
        if (throttled || unstable || serverErr) {
            /* 冷却时长：优先 Retry-After，其次按错误性质分档退避
             *   - 429 / 1015：打太快了，8s 起，并冻结整个出口；
             *   - 503/502/504：源站抖动，1.2s 起快速重试（不要冻全局，也不要冻自己这一类）；
             *   - 521/522/523/524：回源失败，10s 起。 */
            /* 521/522 这类回源失败也是「随机命中」的：实测同一秒 url/lyric 200、playlist 521，
             * 所以先按抖动快速重试，连撞 3 次才认栽并尊重上游的 Retry-After */
            const qint64 base = throttled ? 8000 : kUnstableBackoffBase;
            const qint64 wait = retryAfterSec > 0
                                    ? qint64(retryAfterSec) * 1000
                                    : backoffMs(attempt, base);
            /* 只有「全局限流」（429 / 1015）才冻结整个出口；
             * 503 只是源站过载：完全不冻结，把重试次数用满即可（重试本身很快）。 */
            if (throttled) {
                const qint64 until = nowMs + wait;
                if (until > m_cooldownUntil)
                    m_cooldownUntil = until;
            }
            /* 按接口类型熔断：连续失败越多，熔断越久（最多 5 分钟） */
            const int streak = _failStreak.value(kind, 0) + 1;
            _failStreak.insert(kind, streak);
            if (!throttled && streak < kStreakToLongBreak) {
                /* 源站抖动的前两次：只给自己这类接口一个极短保护窗口（避免同一刻重复打），
                 * 不累计惩罚，也不拖累别的接口 */
                const qint64 shortUntil = nowMs + kUnstableKindBreak;
                if (shortUntil > breakUntil(kind))
                    _breakUntil.insert(kind, shortUntil);
            }
            /* 熔断时长：源站宕机类最多 60 秒（给恢复留出探测机会），限流类最多 120 秒，
             * 连续失败越多越久，封顶 5 分钟。 */
            if (throttled) {
                /* 429/1015 才照 Retry-After 全局冻结（这是唯一真会「越打越封」的） */
                const qint64 breakFor = qMin<qint64>(wait, kMaxCooldown);
                const qint64 breakUntilMs = nowMs + breakFor;
                if (breakUntilMs > breakUntil(kind))
                    _breakUntil.insert(kind, breakUntilMs);
            } else {
                /* 5xx / 521：不要用上游给的 120s Retry-After 冻结自己——
                 * 实测 521 是「这个路由此刻抽风」，冻结两分钟等于榜单直接空着。
                 * 这里只做短保护（1.5s × streak，封顶 30s），把重试次数用满后
                 * 直接回退到磁盘缓存里的上一份数据。 */
                const qint64 breakFor = qMin<qint64>(qint64(kUnstableKindBreak) * streak,
                                                     qint64(30 * 1000));
                const qint64 breakUntilMs = nowMs + breakFor;
                if (breakUntilMs > breakUntil(kind))
                    _breakUntil.insert(kind, breakUntilMs);
            }
            qWarning() << "[MusicApi]" << kind << (throttled ? "throttled" : "5xx") << "HTTP"
                       << status << "retryAfter" << retryAfterSec << "attempt" << attempt
                       << "streak" << streak;
        }

        /* 就地重试：只在冷却不超过 8 秒时做，久了交给上层（播放器有 8~15 秒自动重试并会给用户提示），
         * 否则用户会一直卡在 loading 上。 */
        const int maxAttempts = throttled ? kMaxAttempts
                            : (ignored429 ? kMaxAttemptsIgnore429 : kMaxAttemptsUnstable);
        if (retryable && attempt + 1 < maxAttempts
            && (!rateLimited && !serverErr ? true : (m_cooldownUntil - nowMs) <= 8000)) {
            Request again;
            again.url = url;
            again.kind = kind;
            again.key = key;
            again.cacheKey = cacheKey;
            again.attempt = attempt + 1;
            again.nocache = nocache;
            if (ignored429) {
                /* 服务端验证模式：429 后「换方法」继续强制打，直到不是 429（最多 60 次）
                 *   attempt 1 → 改用 POST
                 *   attempt ≥2 → GET + 时间戳参数（绕过中间层缓存，确保真打到服务端） */
                again.post = (attempt == 0);
                again.cacheBust = (attempt == 0) ? 0 : QDateTime::currentMSecsSinceEpoch() % 1000000;
                /* 把这次 429 的来源线索一起抛出来：cf-ray / server 头能区分
                 * 「Cloudflare 拦的」还是「你自己的服务端返的」，这是顺着查的第一步 */
                const QString cfRay = QString::fromLatin1(cfRayHdr);
                const QString server = QString::fromLatin1(serverHdr);
                const QString via;   // via 头不影响判断，省略
                const QString mitigated = QString::fromLatin1(mitigatedHdr);
                const QString bodyHint = QString::fromUtf8(body.left(80)).simplified();
                const QString detail = QStringLiteral("[429] %1 attempt %2/%3  retryAfter=%4  server=%5  cf-ray=%6 %7 %8 body=%9")
                                           .arg(kind)
                                           .arg(attempt + 1)
                                           .arg(kMaxAttemptsIgnore429)
                                           .arg(retryAfterSec)
                                           .arg(server.isEmpty() ? QStringLiteral("-") : server)
                                           .arg(cfRay.isEmpty() ? QStringLiteral("-") : cfRay)
                                           .arg(via.isEmpty() ? QString() : QStringLiteral("via=%1").arg(via))
                                           .arg(mitigated.isEmpty() ? QString()
                                                                    : QStringLiteral("cf-mitigated=%1").arg(mitigated))
                                           .arg(bodyHint);
                qWarning().noquote() << "[MusicApi]" << detail
                                     << (again.post ? "→ POST" : "→ GET+cacheBust");
                emit probeLine(detail);
                QTimer::singleShot(kIgnore429RetryDelayMs, this, [this, again]() { enqueue(again); });
                pump();
                return;
            }
            if (!throttled) {
                /* 源站抖动：1.2s / 2.4s / 4.8s（带抖动）后再打，别在同一个抖动窗口里连撞 */
                const qint64 delay = backoffMs(attempt, kUnstableBackoffBase);
                QTimer::singleShot(int(qBound<qint64>(qint64(200), delay, kMaxCooldown)), this,
                                   [this, again]() { enqueue(again); });
                pump();
                return;
            }
            // 限流 / 回源失败：重新入队即可，泵会按冷却/熔断/令牌自然推迟
            enqueue(again);
            pump();
            return;
        }

        QString reason;
        if (rateLimited || serverErr) {
            const QString code = status > 0 ? QString::number(status) : errorString;
            /* 前缀统一带「上游暂时不可用」，上层（PlayerController）据此走延迟自动重试 */
            if (unstable && !originDown && !throttled)
                reason = QStringLiteral("上游暂时不可用（源站繁忙 HTTP %1），稍后自动重试").arg(code);
            else if (originDown)
                reason = QStringLiteral("上游暂时不可用（源站宕机 HTTP %1），稍后自动重试").arg(code);
            else if (status == 429 || status == 1015)
                reason = QStringLiteral("上游暂时不可用（请求过多 HTTP %1），稍后自动重试").arg(code);
            else
                reason = QStringLiteral("上游暂时不可用（HTTP %1），稍后自动重试").arg(code);
        } else {
            reason = errorString;
        }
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
        /* 上游宕机（521/503）时，宁可拿过期缓存顶上，也别给用户一片空白：
         * 磁盘缓存里的榜单/搜索/歌词通常还在，展示旧数据 + 之后自动刷新，
         * 体验远好于「加载不出来」。 */
        QVariant stale;
        bool hasStale = false;
        if (!cacheKey.isEmpty() && cacheLookup(cacheKey, &stale, true)) {
            if (stale.typeId() == QMetaType::QVariantList)
                hasStale = !stale.toList().isEmpty();      // 榜单 / 搜索
            else
                hasStale = !stale.toString().isEmpty();    // 直链 / 歌词 / 封面
        }
        if (hasStale) {
            qInfo() << "[MusicApi]" << kind << "upstream failed, serving stale cache";
            if (kind == QLatin1String("playlist"))
                emit playlistLoaded(key, stale.toList());
            else if (kind == QLatin1String("search"))
                emit searchFinished(stale.toList());
            else if (kind == QLatin1String("search_alt"))
                emit altSearchFinished(key.split(QLatin1Char('|')).value(2), stale.toList());
            else if (kind == QLatin1String("lyric"))
                emit lyricResolved(key, stale.toString());
            else if (kind == QLatin1String("pic"))
                emit coverResolved(key, stale.toString());
            else if (kind == QLatin1String("url"))
                emit urlResolved(key, stale.toString());
            if (kind == QLatin1String("lyric") || kind == QLatin1String("search")
                || kind == QLatin1String("search_alt"))
                emit failed(QStringLiteral("上游暂时不可用，正在显示上次缓存的内容"));
            pump();
            return;
        }

        emit probeLine(QStringLiteral("[失败] %1 attempt %2  HTTP %3  %4")
                           .arg(kind).arg(attempt + 1)
                           .arg(status > 0 ? QString::number(status) : errorString)
                           .arg(reason));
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

    /* 成功：清掉该接口类型的失败连击与熔断，恢复常规优先级调度 */
    _failStreak.remove(kind);
    _breakUntil.remove(kind);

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
        if (!lrc.isEmpty())
            cacheStore(QStringLiteral("lyric|*|%1").arg(key), lrc, TTL_LYRIC);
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
    /* 直链接口自己正处于熔断窗口（被限流 / 源站宕机）：不再发必然失败的请求，
     * 直接把可重试状态回给播放器，由它延迟重试。 */
    if (breakUntil(QStringLiteral("url")) > QDateTime::currentMSecsSinceEpoch()) {
        /* 熔断期间先用过期直链出声（CDN 直链一般仍可用），实在没有才报失败 */
        QVariant stale;
        if (cacheLookup(cacheKey, &stale, true) && !stale.toString().isEmpty()) {
            emit urlResolved(key, stale.toString());
            return;
        }
        emit urlFailed(key, QStringLiteral("上游暂时不可用（直链接口熔断中），稍后自动重试"));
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
    /* 歌词接口自己处于熔断窗口时直接给空结果（歌词接口同样吃配额） */
    if (breakUntil(QStringLiteral("lyric")) > QDateTime::currentMSecsSinceEpoch()) {
        /* 熔断期间宁可用旧歌词，也不要让播放页空着 */
        QVariant stale;
        if (cacheLookup(cacheKey, &stale, true)
            || cacheLookup(QStringLiteral("lyric|*|%1").arg(id), &stale, true))
            emit lyricResolved(id, stale.toString());
        else
            emit lyricResolved(id, QString());
        return;
    }
    QVariant hit;
    if (cacheLookup(cacheKey, &hit)) {
        emit lyricResolved(id, hit.toString());
        return;
    }
    /* 同一首歌可能因为换源/列表来源不同而落到不同的 source 前缀上：
     * 再查一次「音源无关」的词缓存，命中就直接用，绝不再发请求。 */
    const QString anyKey = QStringLiteral("lyric|*|%1").arg(id);
    if (cacheLookup(anyKey, &hit)) {
        if (cacheKey != anyKey)
            cacheStore(cacheKey, hit, TTL_LYRIC);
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
    if (breakUntil(QStringLiteral("pic")) > QDateTime::currentMSecsSinceEpoch()) {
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

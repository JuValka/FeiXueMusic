#include "PlayerController.h"
#include "MusicApi.h"
#include "LibraryStore.h"
#include "Lyrics.h"
#include "AndroidStorage.h"

#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QRandomGenerator>
#include <QMediaPlayer>
#include <QUrl>
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QDebug>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QCoreApplication>
#include <QtCore/qnativeinterface.h>
#endif

namespace {
QString qualityLabel(const QString &q)
{
    if (q == QStringLiteral("999"))
        return QStringLiteral("无损");
    if (q == QStringLiteral("320"))
        return QStringLiteral("极高 320K");
    if (q == QStringLiteral("192"))
        return QStringLiteral("高品 192K");
    return QStringLiteral("标准 128K");
}
} // namespace

PlayerController::PlayerController(MusicApi *api, LibraryStore *library, QObject *parent)
    : QObject(parent)
    , m_api(api)
    , m_library(library)
{
    QSettings s;
    m_queuePath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                  + QStringLiteral("/queue.json");
    m_quality = s.value(QStringLiteral("player/quality"), QStringLiteral("320")).toString();
    m_playMode = s.value(QStringLiteral("player/mode"), 0).toInt();

    /* 播放列表存独立 JSON 文件：不设条数上限，也不受 QSettings 值长度影响。
     * 老版本存在 QSettings 里，首次启动做一次迁移。 */
    QByteArray queueJson;
    {
        QFile qf(m_queuePath);
        if (qf.open(QIODevice::ReadOnly))
            queueJson = qf.readAll();
    }
    if (queueJson.isEmpty())
        queueJson = s.value(QStringLiteral("player/queue")).toByteArray();
    if (!queueJson.isEmpty()) {
        const QVariantList saved = QJsonDocument::fromJson(queueJson).array().toVariantList();
        if (!saved.isEmpty()) {
            m_queue = dedupSongs(saved);
            const int idx = s.value(QStringLiteral("player/index"), -1).toInt();
            if (idx >= 0 && idx < m_queue.size()) {
                m_index = idx;
                m_currentSong = m_queue.at(idx).toMap();
                m_coverUrl = m_currentSong.value(QStringLiteral("pic")).toString();
            }
        }
    }

    m_player = new QMediaPlayer(this);
    m_audio = new QAudioOutput(this);
    m_audio->setVolume(0.85);
    m_player->setAudioOutput(m_audio);

    /* 解析超过 9 秒仍未出声：提示网络慢，避免用户以为"点了没反应" */
    _loadWatch = new QTimer(this);
    _loadWatch->setSingleShot(true);
    _loadWatch->setInterval(9000);
    connect(_loadWatch, &QTimer::timeout, this, [this]() {
        if (m_loading)
            emit toast(QStringLiteral("正在解析播放地址…网络较慢，请稍候"));
    });

    connect(m_player, &QMediaPlayer::positionChanged, this, [this](qint64 pos) {
        m_position = pos;
        emit positionChanged();
        updateLyricIndex();
    });
    connect(m_player, &QMediaPlayer::durationChanged, this, [this](qint64 d) {
        m_duration = d;
        emit durationChanged();
    });
    connect(m_player, &QMediaPlayer::playbackStateChanged, this, [this](QMediaPlayer::PlaybackState st) {
        const bool playing = (st == QMediaPlayer::PlayingState);
        if (playing != m_playing) {
            m_playing = playing;
            emit playingChanged();
        }
    });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus st) {
        if (st == QMediaPlayer::EndOfMedia) {
            if (m_playMode == 1) {
                m_player->setPosition(0);
                m_player->play();
            } else {
                next();
            }
        } else if (st == QMediaPlayer::InvalidMedia) {
            m_loading = false;
            emit loadingChanged();
            emit toast(QStringLiteral("音频加载失败，点击重试"));
        }
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error e, const QString &err) {
        qInfo() << "[Player] error" << int(e) << err;
        m_loading = false;
        emit loadingChanged();
        if (!err.isEmpty())
            emit toast(QStringLiteral("播放出错：%1").arg(err));
    });

    connect(m_api, &MusicApi::urlResolved, this, [this](const QString &key, const QString &url) {
        if (!_pendingDownloadKey.isEmpty() && key == _pendingDownloadKey) {
            const QString q = _pendingDownloadQuality;
            _pendingDownloadKey.clear();
            _pendingDownloadQuality.clear();
            startDownload(url, q.isEmpty() ? m_quality : q);
            return;
        }
        if (key != m_pendingUrlKey) {
            qInfo() << "[Player] urlResolved ignored key=" << key << "pending=" << m_pendingUrlKey;
            return;
        }
        m_loading = false;
        emit loadingChanged();
        _currentUrl = url;
        if (_loadWatch)
            _loadWatch->stop();
        qInfo() << "[Player] urlResolved ok url=" << url.left(80);
        const qint64 resume = m_position;
        m_player->setSource(QUrl(url));
        m_player->play();
        if (resume > 2000)
            m_player->setPosition(resume);
    });
    connect(m_api, &MusicApi::urlFailed, this, [this](const QString &key, const QString &reason) {
        if (!_pendingDownloadKey.isEmpty() && key == _pendingDownloadKey) {
            _pendingDownloadKey.clear();
            _pendingDownloadQuality.clear();
            emit toast(reason);
            return;
        }
        if (key != m_pendingUrlKey) {
            qInfo() << "[Player] urlFailed ignored key=" << key << reason;
            return;
        }
        qInfo() << "[Player] urlFailed key=" << key << reason << "retried=" << m_urlRetried;
        /* 上游整体不可用（限流 / 5xx）：逐级降质与换源都必然失败，直接排队一次自动重试，省请求也省等待 */
        if (reason.contains(QStringLiteral("上游暂时不可用"))) {
            if (_loadWatch)
                _loadWatch->stop();
            if (_autoRetryLeft > 0) {
                _autoRetryLeft--;
                emit toast(QStringLiteral("上游暂时不可用，15 秒后自动重试…"));
                QTimer::singleShot(15000, this, [this]() {
                    if (m_currentSong.isEmpty())
                        return;
                    _altTried = false;
                    m_urlRetried = false;
                    m_qualityFallback.clear();
                    startCurrent(true);
                });
                return;
            }
            m_loading = false;
            emit loadingChanged();
            emit toast(QStringLiteral("上游暂时不可用，请稍后再试"));
            return;
        }
        if (!m_urlRetried) {
            m_urlRetried = true;
            startCurrent(true);
            return;
        }
        /* 该音质彻底拿不到直链：降一级再试 */
        if (m_qualityFallback.size() > 1) {
            m_qualityFallback.removeFirst();
            m_urlRetried = false;
            const QString next = m_qualityFallback.value(0);
            qInfo() << "[Player] fallback to quality" << next;
            emit toast(QStringLiteral("%1 无直链，已降级到 %2")
                           .arg(_attemptQuality, qualityLabel(next)));
            startCurrent(false);
            return;
        }
        /* ① 复用：这首歌在别的音质上已经解析成功过，直接拿那条直链，不再回源 */
        const QString src0 = _altSource.isEmpty()
                                 ? m_currentSong.value(QStringLiteral("source"), QStringLiteral("netease")).toString()
                                 : _altSource;
        const QString id0 = _altUrlId.isEmpty()
                                ? (m_currentSong.value(QStringLiteral("url_id")).toString().isEmpty()
                                       ? m_currentSong.value(QStringLiteral("id")).toString()
                                       : m_currentSong.value(QStringLiteral("url_id")).toString())
                                : _altUrlId;
        const QString reuse = m_api->cachedUrlFor(src0, id0, true);
        if (!reuse.isEmpty()) {
            qInfo() << "[Player] reuse cached url for other quality" << src0 << id0;
            m_loading = false;
            emit loadingChanged();
            if (_loadWatch)
                _loadWatch->stop();
            _currentUrl = reuse;
            m_player->setSource(QUrl(reuse));
            m_player->play();
            emit toast(QStringLiteral("已用可用的较低音质播放"));
            return;
        }
        /* ② 换源：另一个音源按「歌名 歌手」再找一次 */
        if (!_altTried) {
            requestAltSource();
            return;
        }
        /* ③ 上游整体不可用（5xx / 521）时给一次延迟自动重试，用户不必手动再点 */
        if (_autoRetryLeft > 0) {
            _autoRetryLeft--;
            qInfo() << "[Player] auto retry scheduled after upstream failure" << reason;
            emit toast(QStringLiteral("上游暂时不可用，8 秒后自动重试…"));
            QTimer::singleShot(8000, this, [this]() {
                if (m_currentSong.isEmpty())
                    return;
                _altTried = false;
                m_urlRetried = false;
                m_qualityFallback.clear();
                startCurrent(true);
            });
            return;
        }
        m_loading = false;
        emit loadingChanged();
        if (_loadWatch)
            _loadWatch->stop();
        emit toast(QStringLiteral("解析失败：%1").arg(reason));
    });
    connect(m_api, &MusicApi::altSearchFinished, this,
            [this](const QString &query, const QVariantList &songs) {
        if (_altQuery.isEmpty() || query != _altQuery)
            return;
        qInfo() << "[Player] alt search" << query << "hits" << songs.size();
        if (songs.isEmpty()) {
            if (_loadWatch)
                _loadWatch->stop();
            if (_autoRetryLeft > 0) {
                _autoRetryLeft--;
                emit toast(QStringLiteral("上游暂时不可用，15 秒后自动重试…"));
                QTimer::singleShot(15000, this, [this]() {
                    if (m_currentSong.isEmpty())
                        return;
                    _altTried = false;
                    m_urlRetried = false;
                    m_qualityFallback.clear();
                    startCurrent(true);
                });
                return;
            }
            m_loading = false;
            emit loadingChanged();
            emit toast(QStringLiteral("各音源都拿不到这首歌的直链"));
            return;
        }
        /* 优先取同名（忽略大小写）的曲目 */
        QVariantMap pick = songs.first().toMap();
        const QString want = m_currentSong.value(QStringLiteral("name")).toString().trimmed();
        for (const QVariant &v : songs) {
            const QVariantMap s = v.toMap();
            if (s.value(QStringLiteral("name")).toString().trimmed().compare(want, Qt::CaseInsensitive) == 0) {
                pick = s;
                break;
            }
        }
        _altSource = pick.value(QStringLiteral("source"), QStringLiteral("joox")).toString();
        _altUrlId = pick.value(QStringLiteral("url_id")).toString().isEmpty()
                        ? pick.value(QStringLiteral("id")).toString()
                        : pick.value(QStringLiteral("url_id")).toString();
        qInfo() << "[Player] alt switch to" << _altSource << _altUrlId
                << pick.value(QStringLiteral("name")).toString();
        emit toast(QStringLiteral("已换源播放：%1").arg(_altSource));
        m_qualityFallback.clear();
        m_urlRetried = false;
        m_loading = false;
        emit loadingChanged();
        startCurrent(false);
    });
    connect(m_api, &MusicApi::lyricResolved, this, [this](const QString &id, const QString &lrc) {
        const QString wantId = m_currentSong.value(QStringLiteral("lyric_id")).toString();
        if (wantId != id && m_currentSong.value(QStringLiteral("id")).toString() != id)
            return;
        m_lyrics = Lyrics::parseLrc(lrc);
        _lyricLoadedId = id;
        m_lyricIndex = -1;
        if (_lyricPending) {
            _lyricPending = false;
            emit lyricPendingChanged();
        }
        emit lyricsChanged();
        emit lyricIndexChanged();
        /* 歌词常常比直链晚到几秒：解析完立刻按当前播放位置对齐，而不是从第一行重新开始 */
        updateLyricIndex();
    });
    connect(m_api, &MusicApi::coverResolved, this, [this](const QString &picId, const QString &url) {
        if (picId != m_pendingPicId)
            return;
        if (!url.isEmpty()) {
            m_coverUrl = url;
            emit coverUrlChanged();
        }
    });
    connect(m_api, &MusicApi::failed, this, [this](const QString &msg) {
        if (m_loading) {
            m_loading = false;
            emit loadingChanged();
        }
        Q_UNUSED(msg)
    });

    if (m_library) {
        connect(m_library, &LibraryStore::favoritesChanged, this, &PlayerController::favoriteChanged);
        connect(this, &PlayerController::songStarted, m_library, &LibraryStore::addHistory);
    }
}

QString PlayerController::playModeText() const
{
    switch (m_playMode) {
    case 1: return QStringLiteral("单曲循环");
    case 2: return QStringLiteral("随机播放");
    default: return QStringLiteral("列表循环");
    }
}

bool PlayerController::favorite() const
{
    return m_library && !m_currentSong.isEmpty() && m_library->isFavorite(m_currentSong);
}

void PlayerController::resetForNewSong()
{
    m_coverUrl.clear();
    _currentUrl.clear();
    m_lyrics.clear();
    _lyricLoadedId.clear();
    m_lyricIndex = -1;
    if (_lyricPending) {
        _lyricPending = false;
        emit lyricPendingChanged();
    }
    m_position = 0;
    m_duration = 0;
    m_urlRetried = false;
    m_qualityFallback.clear();
    _altTried = false;
    _autoRetryLeft = 1;
    _altQuery.clear();
    _altSource.clear();
    _altUrlId.clear();
    emit coverUrlChanged();
    emit lyricsChanged();
    emit lyricIndexChanged();
    emit positionChanged();
    emit durationChanged();
}

void PlayerController::persistQueue()
{
    /* 整个播放列表 + 当前索引写进 AppDataLocation/queue.json。
     * 不设任何条数上限：加多少就存多少；QSaveFile 保证原子写，进程被强杀也不会写坏。 */
    const QByteArray payload =
        QJsonDocument(QJsonArray::fromVariantList(m_queue)).toJson(QJsonDocument::Compact);
    QDir().mkpath(QFileInfo(m_queuePath).absolutePath());
    QSaveFile f(m_queuePath);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(payload);
        f.commit();
    }
    QSettings s;
    s.setValue(QStringLiteral("player/index"), m_index);
    s.setValue(QStringLiteral("player/queueSize"), m_queue.size());
    s.remove(QStringLiteral("player/queue"));   // 迁移完成，不再写 QSettings
    s.sync();
}

QVariantList PlayerController::dedupSongs(const QVariantList &songs)
{
    QVariantList out;
    QSet<QString> seen;
    out.reserve(songs.size());
    for (const QVariant &v : songs) {
        const QVariantMap song = v.toMap();
        if (song.isEmpty())
            continue;
        const QString key = LibraryStore::keyOf(song);
        if (key.isEmpty() || seen.contains(key))
            continue;
        seen.insert(key);
        out.append(song);
    }
    return out;
}

void PlayerController::playAt(int index)
{
    if (index < 0 || index >= m_queue.size())
        return;
    m_index = index;
    m_currentSong = m_queue.at(index).toMap();
    persistQueue();
    emit currentIndexChanged();
    emit currentSongChanged();
    emit favoriteChanged();
    resetForNewSong();
    startCurrent(false);
    emit songStarted(m_currentSong);

    /* 顺带预解析下一首，切歌时基本秒开（上游 url 接口较慢） */
    if (m_index + 1 < m_queue.size())
        warmUp(m_queue.at(m_index + 1).toMap());
}

void PlayerController::startCurrent(bool nocache)
{
    if (m_currentSong.isEmpty())
        return;

    m_player->stop();
    m_player->setSource(QUrl());
    m_loading = true;
    emit loadingChanged();

    const QString source = _altSource.isEmpty()
                               ? m_currentSong.value(QStringLiteral("source"), QStringLiteral("netease")).toString()
                               : _altSource;
    const QString id = !_altUrlId.isEmpty()
                           ? _altUrlId
                           : (m_currentSong.value(QStringLiteral("url_id")).toString().isEmpty()
                                  ? m_currentSong.value(QStringLiteral("id")).toString()
                                  : m_currentSong.value(QStringLiteral("url_id")).toString());
    if (id.isEmpty()) {
        m_loading = false;
        emit loadingChanged();
        emit toast(QStringLiteral("该条目缺少歌曲 ID，无法播放"));
        return;
    }

    /* 首次起播时建立音质降级链：当前音质 → 更低音质，避免高音质无直链就整体失败 */
    if (m_qualityFallback.isEmpty()) {
        static const QStringList kOrder{QStringLiteral("999"), QStringLiteral("320"),
                                        QStringLiteral("192"), QStringLiteral("128")};
        int start = kOrder.indexOf(m_quality);
        if (start < 0)
            start = 1;
        for (int i = start; i < kOrder.size(); ++i)
            m_qualityFallback.append(kOrder.at(i));
        m_urlRetried = false;
    }
    _attemptQuality = m_qualityFallback.value(0, m_quality);

    m_pendingUrlKey = QStringLiteral("%1|%2|%3").arg(source, id, _attemptQuality);
    qInfo() << "[Player] startCurrent key=" << m_pendingUrlKey << "nocache=" << nocache
            << "quality=" << _attemptQuality;
    m_api->requestUrl(id, source, _attemptQuality, nocache);
    if (_loadWatch)
        _loadWatch->start();

    // 歌词 / 封面始终按原曲目所属音源去取（换源播放时 alt 音源的 id 不通用）
    const QString metaSource = m_currentSong.value(QStringLiteral("source"), QStringLiteral("netease")).toString();
    const QString lyricId = m_currentSong.value(QStringLiteral("lyric_id")).toString().isEmpty()
                                ? m_currentSong.value(QStringLiteral("id")).toString()
                                : m_currentSong.value(QStringLiteral("lyric_id")).toString();
    if (!lyricId.isEmpty()) {
        /* 这首歌的歌词已经解析好了（同一首反复播放/暂停恢复）：不再发请求，
         * 也不进入 pending，避免“歌词明明在，却每次都回源” */
        if (lyricId == _lyricLoadedId && !m_lyrics.isEmpty()) {
            updateLyricIndex();
        } else {
            if (!_lyricPending) {
                _lyricPending = true;
                emit lyricPendingChanged();
            }
            m_api->requestLyric(lyricId, metaSource);
        }
    }

    // 封面：歌曲自带 http 图片直接用，否则走 pic 接口
    const QString pic = m_currentSong.value(QStringLiteral("pic")).toString();
    if (pic.startsWith(QStringLiteral("http"))) {
        m_coverUrl = pic;
        emit coverUrlChanged();
    } else {
        const QString picId = m_currentSong.value(QStringLiteral("pic_id")).toString();
        if (!picId.isEmpty()) {
            m_pendingPicId = picId;
            m_api->requestCover(picId, metaSource, 500);
        }
    }
}

QString PlayerController::currentUrlKey() const
{
    return m_pendingUrlKey;
}

void PlayerController::playSong(const QVariantMap &song)
{
    qInfo() << "[Player] playSong keys=" << song.keys() << "source=" << song.value("source").toString()
            << "id=" << song.value("id").toString() << "url_id=" << song.value("url_id").toString()
            << "name=" << song.value("name").toString();
    if (song.isEmpty())
        return;
    const QString key = LibraryStore::keyOf(song);
    for (int i = 0; i < m_queue.size(); ++i) {
        if (LibraryStore::keyOf(m_queue.at(i).toMap()) == key) {
            playAt(i);
            return;
        }
    }
    m_queue.append(song);
    emit queueChanged();
    persistQueue();
    playAt(m_queue.size() - 1);
}

void PlayerController::warmUp(const QVariantMap &song)
{
    if (song.isEmpty())
        return;
    const QString source = song.value(QStringLiteral("source"), QStringLiteral("netease")).toString();
    const QString id = song.value(QStringLiteral("url_id")).toString().isEmpty()
                           ? song.value(QStringLiteral("id")).toString()
                           : song.value(QStringLiteral("url_id")).toString();
    if (id.isEmpty())
        return;
    /* 预取和真正播放用同一个音质（否则降级后缓存 key 对不上，白预取一次） */
    const QString q = _attemptQuality.isEmpty() ? m_quality : _attemptQuality;
    /* 已缓存则 MusicApi 直接从缓存返回，不产生请求 */
    m_api->requestUrl(id, source, q, false);

    /* 顺带把歌词和封面也预取：切歌时歌词立刻有、不再“歌先响、词后到” */
    const QString lyricId = song.value(QStringLiteral("lyric_id")).toString().isEmpty()
                                ? song.value(QStringLiteral("id")).toString()
                                : song.value(QStringLiteral("lyric_id")).toString();
    if (!lyricId.isEmpty())
        m_api->requestLyric(lyricId, source);
    const QString pic = song.value(QStringLiteral("pic")).toString();
    if (!pic.startsWith(QStringLiteral("http"))) {
        const QString picId = song.value(QStringLiteral("pic_id")).toString();
        if (!picId.isEmpty())
            m_api->requestCover(picId, source, 500);
    }
}

void PlayerController::toggle()
{
    if (m_currentSong.isEmpty()) {
        if (!m_queue.isEmpty())
            playAt(0);
        return;
    }
    if (m_loading) {
        emit toast(QStringLiteral("正在获取播放地址…"));
        return;
    }
    if (m_player->playbackState() == QMediaPlayer::PlayingState) {
        m_player->pause();
    } else if (m_player->source().isEmpty()) {
        startCurrent(false);
    } else {
        m_player->play();
    }
}

void PlayerController::next()
{
    if (m_queue.isEmpty())
        return;
    if (m_playMode == 2 && m_queue.size() > 1) {
        int idx = m_index;
        while (idx == m_index)
            idx = QRandomGenerator::global()->bounded(m_queue.size());
        playAt(idx);
        return;
    }
    playAt((m_index + 1) % m_queue.size());
}

void PlayerController::prev()
{
    if (m_queue.isEmpty())
        return;
    if (m_playMode == 2 && m_queue.size() > 1) {
        next();
        return;
    }
    playAt((m_index - 1 + m_queue.size()) % m_queue.size());
}

void PlayerController::seek(qint64 ms)
{
    if (m_duration <= 0 && m_player->duration() <= 0)
        return;
    m_player->setPosition(qMax<qint64>(0, ms));
}

void PlayerController::cyclePlayMode()
{
    m_playMode = (m_playMode + 1) % 3;
    QSettings().setValue(QStringLiteral("player/mode"), m_playMode);
    emit playModeChanged();
}

void PlayerController::addToQueue(const QVariantMap &song)
{
    if (song.isEmpty())
        return;
    const QString key = LibraryStore::keyOf(song);
    for (const QVariant &v : m_queue) {
        if (LibraryStore::keyOf(v.toMap()) == key) {
            emit toast(QStringLiteral("已在播放列表中"));
            return;
        }
    }
    m_queue.append(song);
    emit queueChanged();
    persistQueue();
    emit toast(QStringLiteral("已加入播放列表"));
}

void PlayerController::removeAt(int index)
{
    if (index < 0 || index >= m_queue.size())
        return;
    const bool wasCurrent = (index == m_index);
    m_queue.removeAt(index);
    emit queueChanged();
    persistQueue();

    if (m_queue.isEmpty()) {
        m_index = -1;
        m_currentSong.clear();
        m_player->stop();
        resetForNewSong();
        emit currentIndexChanged();
        emit currentSongChanged();
        emit favoriteChanged();
        return;
    }
    if (index < m_index) {
        m_index -= 1;
        emit currentIndexChanged();
    } else if (wasCurrent) {
        playAt(qMin(index, m_queue.size() - 1));
    }
}

void PlayerController::clearQueue()
{
    m_queue.clear();
    m_index = -1;
    m_currentSong.clear();
    persistQueue();
    m_player->stop();
    m_player->setSource(QUrl());
    resetForNewSong();
    emit queueChanged();
    emit currentIndexChanged();
    emit currentSongChanged();
    emit favoriteChanged();
}

void PlayerController::setQueue(const QVariantList &songs)
{
    /* 整表替换前先按 source:id 去重，避免反复开榜单 / 频繁点列表把同一首歌塞进队列多次 */
    const QVariantList clean = dedupSongs(songs);
    if (clean == m_queue)
        return;
    m_queue = clean;
    if (m_index >= m_queue.size())
        m_index = m_queue.isEmpty() ? -1 : m_queue.size() - 1;
    emit queueChanged();
    emit currentIndexChanged();
    persistQueue();
}

void PlayerController::setQuality(const QString &q)
{
    if (q == m_quality)
        return;
    m_quality = q;
    QSettings().setValue(QStringLiteral("player/quality"), q);
    emit qualityChanged();
    if (!m_currentSong.isEmpty())
        startCurrent(true);
}

void PlayerController::retry()
{
    if (m_currentSong.isEmpty())
        return;
    m_urlRetried = true;
    _altTried = false;
    startCurrent(true);
}

void PlayerController::requestAltSource()
{
    _altTried = true;
    const QString name = m_currentSong.value(QStringLiteral("name")).toString().trimmed();
    const QString artist = m_currentSong.value(QStringLiteral("artist")).toString().trimmed();
    if (name.isEmpty()) {
        m_loading = false;
        emit loadingChanged();
        if (_loadWatch)
            _loadWatch->stop();
        emit toast(QStringLiteral("该歌曲缺少曲名，无法换源重试"));
        return;
    }
    const QString cur = m_currentSong.value(QStringLiteral("source"), QStringLiteral("netease")).toString();
    /* 上游（2027-01 实测）只认 netease / joox；kuwo、tencent、tidal 会返回
     * 400 "Value of `source` is not supported"，以前换源必然失败就是踩了这个 */
    const QString alt = (cur == QLatin1String("netease")) ? QStringLiteral("joox") : QStringLiteral("netease");
    _altQuery = artist.isEmpty() ? name : QStringLiteral("%1 %2").arg(name, artist);
    emit toast(QStringLiteral("尝试换到 %1 音源…").arg(alt));
    m_api->searchAlt(_altQuery, alt, 8);
}

void PlayerController::toggleFavorite()
{
    if (!m_library || m_currentSong.isEmpty())
        return;
    const bool nowFav = m_library->toggleFavorite(m_currentSong);
    emit toast(nowFav ? QStringLiteral("已收藏") : QStringLiteral("已取消收藏"));
    emit favoriteChanged();
}

/* ------------------------------ 下载 ------------------------------ */

QString PlayerController::downloadDir()
{
    /* 仅保存到 WebDAV 模式：先下到缓存临时目录，上传成功后由 SyncService 删掉，本地不留文件 */
    if (QSettings().value(QStringLiteral("sync/webdavOnly"), false).toBool()) {
        const QString tmp = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                            + QStringLiteral("/webdav_tmp");
        QDir().mkpath(tmp);
        return tmp;
    }
    const QString custom = QSettings().value(QStringLiteral("download/dir")).toString().trimmed();
    if (!custom.isEmpty())
        return custom;
#ifdef Q_OS_ANDROID
    // Android/data/<pkg>/files/Music：无需任何存储权限，文件管理器可见
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    if (ctx.isValid()) {
        const QJniObject name = QJniObject::fromString(QStringLiteral("Music"));
        const QJniObject dir = ctx.callObjectMethod("getExternalFilesDir",
                                                    "(Ljava/lang/String;)Ljava/io/File;",
                                                    name.object<jstring>());
        if (dir.isValid()) {
            const QString p = dir.callObjectMethod("getAbsolutePath", "()Ljava/lang/String;")
                                  .toString();
            if (!p.isEmpty())
                return p;
        }
    }
#endif
    return QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
}

void PlayerController::download()
{
    QString q = QSettings().value(QStringLiteral("download/quality"),
                                  QStringLiteral("follow")).toString();
    downloadWithQuality(q);
}

void PlayerController::downloadWithQuality(const QString &quality)
{
    if (m_currentSong.isEmpty()) {
        emit toast(QStringLiteral("先选一首歌再下载"));
        return;
    }
    if (_downloading) {
        emit toast(QStringLiteral("正在下载中…"));
        return;
    }
    /* 仅保存到 WebDAV 时必须有 WebDAV 目录，否则文件只会留在缓存里 */
    if (QSettings().value(QStringLiteral("sync/webdavOnly"), false).toBool()
        && QSettings().value(QStringLiteral("sync/webdav/url")).toString().trimmed().isEmpty()) {
        emit toast(QStringLiteral("已开启「仅下载到 WebDAV」，请先在设置里填好 WebDAV 地址"));
        return;
    }
    QString q = quality.trimmed();
    if (q.isEmpty() || q == QLatin1String("follow"))
        q = m_quality;

    // 播放中已按同音质解析过直链：直接复用，不再消耗一次上游请求
    if (q == m_quality && !_currentUrl.isEmpty()) {
        startDownload(_currentUrl, q);
        return;
    }
    const QString source = m_currentSong.value(QStringLiteral("source"), QStringLiteral("netease")).toString();
    const QString id = m_currentSong.value(QStringLiteral("url_id")).toString().isEmpty()
                           ? m_currentSong.value(QStringLiteral("id")).toString()
                           : m_currentSong.value(QStringLiteral("url_id")).toString();
    _pendingDownloadQuality = q;
    _pendingDownloadKey = QStringLiteral("%1|%2|%3").arg(source, id, q);
    m_api->requestUrl(id, source, q, false);  // 优先命中缓存
}

void PlayerController::startDownload(const QString &url, const QString &quality)
{
    if (url.isEmpty()) {
        emit toast(QStringLiteral("该歌曲暂无可用直链"));
        return;
    }
    QString dir = downloadDir();
    /* 目录是系统 SAF 选的（content://）：先下到缓存，再交给 Java 复制进目标目录 */
    const bool treeDir = AndroidStorage::isTreeDir(dir);
    const QString treeUri = treeDir ? dir : QString();
    if (treeDir) {
        dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
              + QStringLiteral("/saf_tmp");
    }
    QDir().mkpath(dir);
    const QString ext = (quality == QLatin1String("999")) ? QStringLiteral("flac")
                                                          : QStringLiteral("mp3");
    QString base = QStringLiteral("%1 - %2")
                       .arg(m_currentSong.value(QStringLiteral("artist")).toString(),
                            m_currentSong.value(QStringLiteral("name")).toString());
    base.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    QString path = QDir(dir).absoluteFilePath(base + QLatin1Char('.') + ext);
    if (QFile::exists(path))
        path = QDir(dir).absoluteFilePath(base + QStringLiteral(" (%1).%2")
                                                     .arg(QDateTime::currentDateTime().toString(QStringLiteral("HHmmss")), ext));

    QFile *file = new QFile(path, this);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file->deleteLater();
        emit toast(QStringLiteral("无法写入下载目录"));
        return;
    }

    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SolaraQt/1.0 (Qt; Android)"));
    QNetworkReply *reply = _downloadNam.get(req);
    _downloadReply = reply;
    _downloading = true;
    _downloadProgress = 0.0;
    emit downloadChanged();

    connect(reply, &QNetworkReply::readyRead, this, [reply, file]() { file->write(reply->readAll()); });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 recv, qint64 total) {
        if (total > 0) {
            _downloadProgress = qreal(recv) / qreal(total);
            emit downloadChanged();
        }
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, file, path, treeDir, treeUri]() {
        file->write(reply->readAll());
        file->close();
        file->deleteLater();
        bool ok = reply->error() == QNetworkReply::NoError;
        const QString err = reply->errorString();
        reply->deleteLater();
        _downloadReply = nullptr;
        _downloading = false;
        _downloadProgress = ok ? 1.0 : 0.0;
        emit downloadChanged();

        if (ok && treeDir) {
            const QString name = QFileInfo(path).fileName();
            const QString mime = name.endsWith(QLatin1String(".flac"))
                                     ? QStringLiteral("audio/flac")
                                     : QStringLiteral("audio/mpeg");
            const QString saved = AndroidStorage::copyToTree(treeUri, name, mime, path);
            if (!saved.isEmpty()) {
                QFile::remove(path);
                emit toast(QStringLiteral("已保存到所选文件夹"));
                emit downloadFinished(treeUri + "|" + name);
                return;
            }
            ok = false;
        }

        if (ok) {
            const bool onlyCloud = QSettings().value(QStringLiteral("sync/webdavOnly"), false).toBool();
            emit toast(onlyCloud ? QStringLiteral("下载完成，正在保存到 WebDAV…")
                                 : QStringLiteral("已下载到 %1").arg(path));
            emit downloadFinished(path);
        } else {
            emit toast(treeDir ? QStringLiteral("无法写入所选文件夹，请重选下载目录")
                               : QStringLiteral("下载失败:%1").arg(err));
        }
    });
}

void PlayerController::updateLyricIndex(){
    if (m_lyrics.isEmpty())
        return;
    const int idx = Lyrics::indexForTime(m_lyrics, m_position / 1000.0);
    if (idx != m_lyricIndex) {
        m_lyricIndex = idx;
        emit lyricIndexChanged();
    }
}

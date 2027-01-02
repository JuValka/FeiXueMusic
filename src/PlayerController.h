#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QString>
#include <QTimer>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QNetworkAccessManager>
#include <QNetworkReply>

class MusicApi;
class LibraryStore;

/**
 * PlayerController —— 播放引擎 + 队列 + 歌词同步。
 * QML 侧只需要绑定属性、调用 invokable，不直接接触 QMediaPlayer。
 */
class PlayerController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap currentSong READ currentSong NOTIFY currentSongChanged)
    Q_PROPERTY(QVariantList queue READ queue NOTIFY queueChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QString coverUrl READ coverUrl NOTIFY coverUrlChanged)
    Q_PROPERTY(QVariantList lyrics READ lyrics NOTIFY lyricsChanged)
    Q_PROPERTY(int lyricIndex READ lyricIndex NOTIFY lyricIndexChanged)
    /** 歌词请求进行中：UI 用「歌词加载中」而不是「暂无歌词」，避免切歌瞬间误判 */
    Q_PROPERTY(bool lyricPending READ lyricPending NOTIFY lyricPendingChanged)
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(int playMode READ playMode NOTIFY playModeChanged)
    Q_PROPERTY(QString playModeText READ playModeText NOTIFY playModeChanged)
    Q_PROPERTY(QString quality READ quality WRITE setQuality NOTIFY qualityChanged)
    Q_PROPERTY(bool hasSong READ hasSong NOTIFY currentSongChanged)
    Q_PROPERTY(bool favorite READ favorite NOTIFY favoriteChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY downloadChanged)
    Q_PROPERTY(qreal downloadProgress READ downloadProgress NOTIFY downloadChanged)

public:
    PlayerController(MusicApi *api, LibraryStore *library, QObject *parent = nullptr);

    QVariantMap currentSong() const { return m_currentSong; }
    QVariantList queue() const { return m_queue; }
    int currentIndex() const { return m_index; }
    QString coverUrl() const { return m_coverUrl; }
    QVariantList lyrics() const { return m_lyrics; }
    int lyricIndex() const { return m_lyricIndex; }
    qint64 position() const { return m_position; }
    qint64 duration() const { return m_duration; }
    bool playing() const { return m_playing; }
    bool loading() const { return m_loading; }
    int playMode() const { return m_playMode; }
    QString playModeText() const;
    QString quality() const { return m_quality; }
    bool hasSong() const { return !m_currentSong.isEmpty(); }
    bool favorite() const;
    bool lyricPending() const { return _lyricPending; }
    bool downloading() const { return _downloading; }
    qreal downloadProgress() const { return _downloadProgress; }

    Q_INVOKABLE void setQuality(const QString &q);
    Q_INVOKABLE void playAt(int index);
    Q_INVOKABLE void playSong(const QVariantMap &song);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void next();
    Q_INVOKABLE void prev();
    Q_INVOKABLE void seek(qint64 ms);
    Q_INVOKABLE void cyclePlayMode();
    Q_INVOKABLE void addToQueue(const QVariantMap &song);
    Q_INVOKABLE void removeAt(int index);
    Q_INVOKABLE void clearQueue();
    Q_INVOKABLE void setQueue(const QVariantList &songs);
    Q_INVOKABLE void retry();
    /** 预解析直链（结果落缓存），用于收藏/历史列表首屏、队列下一首，减少点击后的等待 */
    Q_INVOKABLE void warmUp(const QVariantMap &song);
    Q_INVOKABLE void toggleFavorite();
    /** 下载当前歌曲（音质取设置里的默认值；follow 表示跟随播放音质） */
    Q_INVOKABLE void download();
    /** 指定音质下载：128 / 192 / 320 / 999，空或 follow 表示跟随当前播放音质 */
    Q_INVOKABLE void downloadWithQuality(const QString &quality);

signals:
    void currentSongChanged();
    void queueChanged();
    void currentIndexChanged();
    void coverUrlChanged();
    void lyricsChanged();
    void lyricIndexChanged();
    void lyricPendingChanged();
    void positionChanged();
    void durationChanged();
    void playingChanged();
    void loadingChanged();
    void playModeChanged();
    void qualityChanged();
    void favoriteChanged();
    void downloadChanged();
    void songStarted(const QVariantMap &song);
    /** 单曲下载成功（用于自动同步到 WebDAV） */
    void downloadFinished(const QString &path);
    void toast(const QString &message);

private:
    void startCurrent(bool nocache);
    /** 把队列/当前索引/当前曲目落盘，退出应用后下次启动仍在 */
    void persistQueue();
    /** 按 source:id 去重（保留首次出现） */
    static QVariantList dedupSongs(const QVariantList &songs);
    QString currentUrlKey() const;
    /** 播放列表持久化文件（AppDataLocation/queue.json），不设条数上限 */
    QString m_queuePath;
    void updateLyricIndex();
    void resetForNewSong();
    void startDownload(const QString &url, const QString &quality);
    /** 换源兜底：发一次换源搜索，成功后自动用新音源重解析 */
    void requestAltSource();
    static QString downloadDir();

    MusicApi *m_api = nullptr;
    LibraryStore *m_library = nullptr;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audio = nullptr;

    QVariantList m_queue;
    QVariantMap m_currentSong;
    int m_index = -1;
    QString m_coverUrl;
    QVariantList m_lyrics;
    int m_lyricIndex = -1;
    qint64 m_position = 0;
    qint64 m_duration = 0;
    bool m_playing = false;
    bool m_loading = false;
    int m_playMode = 0;
    QString m_quality = QStringLiteral("320");
    QString m_pendingUrlKey;
    QString m_pendingPicId;
    bool m_urlRetried = false;
    /* 直链为空/失败时的降级链（从当前音质逐级下探），空表示未在降级中 */
    QStringList m_qualityFallback;
    /* 本次实际请求的音质（可能是降级后的） */
    QString _attemptQuality;
    /* 解析超时提醒（网络慢时给用户明确反馈） */
    QTimer *_loadWatch = nullptr;

    /* 换源兜底：原音源所有音质都拿不到直链时，按「歌名 歌手」换另一个音源再找一次 */
    bool _altTried = false;
    /* 上游整体不可用（5xx）时允许一次延迟自动重试，避免用户必须手动再点 */
    int _autoRetryLeft = 1;
    QString _altQuery;
    QString _altSource;
    QString _altUrlId;

    /* 下载：当前直链复用播放已解析结果，避免重复请求上游 */
    QString _currentUrl;
    QString _pendingDownloadKey;
    QString _pendingDownloadQuality;
    QNetworkAccessManager _downloadNam;
    QNetworkReply *_downloadReply = nullptr;
    bool _downloading = false;
    /** 当前歌词是否还在请求中（切歌瞬间为 true） */
    bool _lyricPending = false;
    /** 已经解析完成的歌词 id：同一个 id 再播放时不再发请求 */
    QString _lyricLoadedId;
    qreal _downloadProgress = 0.0;
};

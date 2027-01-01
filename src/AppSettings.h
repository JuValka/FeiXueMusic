#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

/** AppSettings —— 跨会话偏好：搜索音源、接口基址、外观、下载，以及关于页 README 文案来源 */
class AppSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString searchSource READ searchSource WRITE setSearchSource NOTIFY searchSourceChanged)
    Q_PROPERTY(QString apiBase READ apiBase WRITE setApiBase NOTIFY apiBaseChanged)
    /** 毛玻璃面板的不透明度 0.35 ~ 1.0 */
    Q_PROPERTY(qreal glassOpacity READ glassOpacity WRITE setGlassOpacity NOTIFY glassOpacityChanged)
    /** 背景是否使用封面模糊 */
    Q_PROPERTY(bool blurBackground READ blurBackground WRITE setBlurBackground NOTIFY blurBackgroundChanged)
    /** 榜单/歌单每页条数（20 / 30 / 50） */
    Q_PROPERTY(int chartLimit READ chartLimit WRITE setChartLimit NOTIFY chartLimitChanged)
    /** 版本号：编译期注入（CMakeLists 的 PROJECT_VERSION），关于页直接展示 */
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    /** 下载目录，空表示使用默认（App 私有音乐目录） */
    Q_PROPERTY(QString downloadDir READ downloadDir WRITE setDownloadDir NOTIFY downloadDirChanged)
    /** 默认下载音质：follow(跟随播放) / 128 / 192 / 320 / 999 */
    Q_PROPERTY(QString downloadQuality READ downloadQuality WRITE setDownloadQuality NOTIFY downloadQualityChanged)
    /** 下载完成后是否把音乐文件同步到 WebDAV（需 WebDAV 模式已配置） */
    Q_PROPERTY(bool webdavSyncMusic READ webdavSyncMusic WRITE setWebdavSyncMusic NOTIFY webdavSyncMusicChanged)
    /** 仅保存到 WebDAV：下载后直接上传、本地不留文件（与 webdavSyncMusic 互斥） */
    Q_PROPERTY(bool webdavOnlyDownload READ webdavOnlyDownload WRITE setWebdavOnlyDownload NOTIFY webdavOnlyDownloadChanged)
    /** README 来源仓库（GitHub 仓库地址，或 .md 直链），关于页版权/免责声明从这里解析 */
    Q_PROPERTY(QString readmeRepo READ readmeRepo WRITE setReadmeRepo NOTIFY readmeRepoChanged)
    /** 当前生效的 README 正文：联网仓库 → 本地缓存 → APK 内置，逐级兜底 */
    Q_PROPERTY(QString readmeText READ readmeText NOTIFY readmeChanged)
    /** README「版权与来源」章节正文 */
    Q_PROPERTY(QString copyrightText READ copyrightText NOTIFY readmeChanged)
    /** README「免责声明」章节正文 */
    Q_PROPERTY(QString disclaimerText READ disclaimerText NOTIFY readmeChanged)
    Q_PROPERTY(bool readmeLoading READ readmeLoading NOTIFY readmeLoadingChanged)
    Q_PROPERTY(QString readmeStatus READ readmeStatus NOTIFY readmeStatusChanged)

public:
    explicit AppSettings(QObject *parent = nullptr);

    QString searchSource() const { return m_searchSource; }
    QString apiBase() const { return m_apiBase; }
    qreal glassOpacity() const { return m_glassOpacity; }
    QString appVersion() const;

    int chartLimit() const { return m_chartLimit; }
    void setChartLimit(int v);

    bool blurBackground() const { return m_blurBackground; }
    QString downloadDir() const { return m_downloadDir; }
    QString downloadQuality() const { return m_downloadQuality; }
    bool webdavSyncMusic() const { return m_webdavSyncMusic; }
    bool webdavOnlyDownload() const { return m_webdavOnlyDownload; }
    QString readmeRepo() const { return m_readmeRepo; }
    QString readmeText() const { return m_readmeText; }
    QString copyrightText() const { return readmeSection(QStringLiteral("版权与来源")); }
    QString disclaimerText() const { return readmeSection(QStringLiteral("免责声明")); }
    bool readmeLoading() const { return m_readmeLoading; }
    QString readmeStatus() const { return m_readmeStatus; }

    void setSearchSource(const QString &v);
    void setApiBase(const QString &v);
    void setGlassOpacity(qreal v);
    void setBlurBackground(bool v);
    void setDownloadDir(const QString &v);
    void setDownloadQuality(const QString &v);
    void setWebdavSyncMusic(bool v);
    void setWebdavOnlyDownload(bool v);
    void setReadmeRepo(const QString &v);

    /** 实际生效的下载目录（Android 默认落到 App 私有 Music） */
    Q_INVOKABLE QString effectiveDownloadDir() const;
    /** 写一次测试文件，返回空串表示可写，否则返回错误说明 */
    Q_INVOKABLE QString testDownloadDir(const QString &dir) const;
    /** 读取当前 README 中某个章节正文（按标题关键字匹配，已去掉 Markdown 记号） */
    Q_INVOKABLE QString readmeSection(const QString &title) const;
    /** 联网拉取仓库 README（自动拼 raw / API 地址，失败逐级回退缓存与内置） */
    Q_INVOKABLE void fetchReadme();

signals:
    void searchSourceChanged();
    void apiBaseChanged();
    void glassOpacityChanged();
    void blurBackgroundChanged();
    void chartLimitChanged();
    void downloadDirChanged();
    void downloadQualityChanged();
    void webdavSyncMusicChanged();
    void webdavOnlyDownloadChanged();
    void readmeRepoChanged();
    void readmeChanged();
    void readmeLoadingChanged();
    void readmeStatusChanged();

private:
    void loadReadmeFallback();
    void tryNextReadmeCandidate();
    void onReadmeReply(QNetworkReply *reply);
    void finishReadme(const QString &text, const QString &status, bool fromNetwork);
    static QString parseSection(const QString &markdown, const QString &title);
    static QString builtinReadme();

    QString m_searchSource = QStringLiteral("netease");
    QString m_apiBase;
    qreal m_glassOpacity = 0.72;
    bool m_blurBackground = true;
    int m_chartLimit = 20;
    QString m_downloadDir;
    QString m_downloadQuality = QStringLiteral("follow");
    bool m_webdavSyncMusic = false;
    bool m_webdavOnlyDownload = false;

    /* 关于页文案：仓库 README 联网获取，失败回退本地缓存 / APK 内置 */
    QNetworkAccessManager *_nam = nullptr;
    QPointer<QNetworkReply> _readmeReply;
    QTimer *_readmeTimeout = nullptr;
    QStringList _readmeCandidates;
    int _readmeAttempt = 0;
    QString m_readmeRepo = QStringLiteral("https://github.com/JuValka/FeiXueMusic");
    QString m_readmeText;
    bool m_readmeLoading = false;
    QString m_readmeStatus;
};

#include "AppSettings.h"

#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniObject>
#include <QtCore/qnativeinterface.h>
#endif

namespace {
const QString kDefaultApi = QStringLiteral("https://music-api.gdstudio.xyz/api.php");

QString appMusicDir()
{
#ifdef Q_OS_ANDROID
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    if (ctx.isValid()) {
        const QJniObject name = QJniObject::fromString(QStringLiteral("Music"));
        const QJniObject dir = ctx.callObjectMethod("getExternalFilesDir",
                                                    "(Ljava/lang/String;)Ljava/io/File;",
                                                    name.object<jstring>());
        if (dir.isValid()) {
            const QString p = dir.callObjectMethod("getAbsolutePath", "()Ljava/lang/String;").toString();
            if (!p.isEmpty())
                return p;
        }
    }
#endif
    return QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
}
}

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
{
    QSettings s;
    m_searchSource = s.value(QStringLiteral("search/source"), QStringLiteral("netease")).toString();
    m_apiBase = s.value(QStringLiteral("api/base"), kDefaultApi).toString();
    if (m_apiBase.trimmed().isEmpty())
        m_apiBase = kDefaultApi;
    m_glassOpacity = s.value(QStringLiteral("ui/glassOpacity"), 0.72).toReal();
    m_blurBackground = s.value(QStringLiteral("ui/blurBackground"), true).toBool();
    m_chartLimit = s.value(QStringLiteral("ui/chartLimit"), 20).toInt();
    if (m_chartLimit != 20 && m_chartLimit != 30 && m_chartLimit != 50)
        m_chartLimit = 20;
    m_downloadDir = s.value(QStringLiteral("download/dir"), QString()).toString();
    m_downloadQuality = s.value(QStringLiteral("download/quality"), QStringLiteral("follow")).toString();
    m_webdavSyncMusic = s.value(QStringLiteral("sync/webdavMusic"), false).toBool();
    m_webdavOnlyDownload = s.value(QStringLiteral("sync/webdavOnly"), false).toBool();
    if (m_webdavOnlyDownload && m_webdavSyncMusic)
        m_webdavSyncMusic = false;
    m_readmeRepo = s.value(QStringLiteral("readme/repo"),
                           QStringLiteral("https://github.com/JuValka/FeiXueMusic")).toString();
    /* 先渲染本地缓存 / 内置文案，联网结果到了再替换 */
    loadReadmeFallback();
    /* 延后一点再联网，避免和首屏榜单请求抢并发 */
    QTimer::singleShot(1500, this, [this]() { fetchReadme(); });
}

void AppSettings::setSearchSource(const QString &v)
{
    if (v == m_searchSource)
        return;
    m_searchSource = v;
    QSettings().setValue(QStringLiteral("search/source"), v);
    emit searchSourceChanged();
}

void AppSettings::setApiBase(const QString &v)
{
    const QString next = v.trimmed().isEmpty() ? kDefaultApi : v.trimmed();
    if (next == m_apiBase)
        return;
    m_apiBase = next;
    QSettings().setValue(QStringLiteral("api/base"), next);
    emit apiBaseChanged();
}

void AppSettings::setGlassOpacity(qreal v)
{
    const qreal next = qBound(0.35, v, 1.0);
    if (qFuzzyCompare(next, m_glassOpacity))
        return;
    m_glassOpacity = next;
    QSettings().setValue(QStringLiteral("ui/glassOpacity"), next);
    emit glassOpacityChanged();
}

QString AppSettings::appVersion() const
{
#ifdef FEIXUE_APP_VERSION
    return QStringLiteral(FEIXUE_APP_VERSION);
#else
    return QStringLiteral("dev");
#endif
}

void AppSettings::setChartLimit(int v)
{
    if (v != 20 && v != 30 && v != 50)
        v = 20;
    if (v == m_chartLimit)
        return;
    m_chartLimit = v;
    QSettings().setValue(QStringLiteral("ui/chartLimit"), v);
    emit chartLimitChanged();
}

void AppSettings::setBlurBackground(bool v)
{
    if (v == m_blurBackground)
        return;
    m_blurBackground = v;
    QSettings().setValue(QStringLiteral("ui/blurBackground"), v);
    emit blurBackgroundChanged();
}

void AppSettings::setDownloadDir(const QString &v)
{
    const QString next = v.trimmed();
    if (next == m_downloadDir)
        return;
    m_downloadDir = next;
    QSettings().setValue(QStringLiteral("download/dir"), next);
    emit downloadDirChanged();
}

void AppSettings::setWebdavSyncMusic(bool v)
{
    if (v == m_webdavSyncMusic)
        return;
    m_webdavSyncMusic = v;
    QSettings().setValue(QStringLiteral("sync/webdavMusic"), v);
    emit webdavSyncMusicChanged();
    /* 与「仅保存到 WebDAV」互斥：开本地+同步就不能只存云端 */
    if (v && m_webdavOnlyDownload)
        setWebdavOnlyDownload(false);
}

void AppSettings::setWebdavOnlyDownload(bool v)
{
    if (v == m_webdavOnlyDownload)
        return;
    m_webdavOnlyDownload = v;
    QSettings().setValue(QStringLiteral("sync/webdavOnly"), v);
    emit webdavOnlyDownloadChanged();
    /* 互斥：只存云端时关闭本地保留 + 同步 */
    if (v && m_webdavSyncMusic)
        setWebdavSyncMusic(false);
}

void AppSettings::setDownloadQuality(const QString &v)
{
    if (v == m_downloadQuality)
        return;
    m_downloadQuality = v;
    QSettings().setValue(QStringLiteral("download/quality"), v);
    emit downloadQualityChanged();
}

QString AppSettings::effectiveDownloadDir() const
{
    if (!m_downloadDir.trimmed().isEmpty())
        return m_downloadDir.trimmed();
    return appMusicDir();
}

QString AppSettings::testDownloadDir(const QString &dir) const
{
    /* 系统「选择文件夹」给的是 content:// tree URI，没法用路径方式创建/试写，
     * 直接放行，真正的写入在下载完成时由 StorageHelper 负责 */
    if (dir.trimmed().startsWith(QLatin1String("content://"), Qt::CaseInsensitive))
        return QString();
    const QString path = dir.trimmed().isEmpty() ? appMusicDir() : dir.trimmed();
    if (!QDir().mkpath(path))
        return QStringLiteral("目录无法创建");
    QFile f(QDir(path).absoluteFilePath(QStringLiteral(".solara_write_test")));
    if (!f.open(QIODevice::WriteOnly))
        return QStringLiteral("没有写入权限");
    f.remove();
    return QString();
}

QString AppSettings::parseSection(const QString &markdown, const QString &title)
{
    const QStringList lines = markdown.split(QLatin1Char('\n'));

    QStringList out;
    bool in = false;
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('#'))) {
            if (in)
                break;                     // 遇到下一个标题即结束
            if (line.contains(title))
                in = true;
            continue;
        }
        if (!in)
            continue;
        if (line.startsWith(QStringLiteral("> ")))   // 引用块（维护说明）不展示给用户
            continue;
        QString t = line;
        if (t.startsWith(QStringLiteral("- ")))
            t = QStringLiteral("· ") + t.mid(2);
        t.remove(QStringLiteral("**"));
        if (t.trimmed().isEmpty()) {
            if (!out.isEmpty() && !out.last().isEmpty())
                out << QString();
            continue;
        }
        out << t;
    }
    while (!out.isEmpty() && out.last().isEmpty())
        out.removeLast();
    return out.join(QLatin1Char('\n'));
}

QString AppSettings::readmeSection(const QString &title) const
{
    QString md = m_readmeText;
    if (md.isEmpty())
        md = builtinReadme();
    return parseSection(md, title);
}

QString AppSettings::builtinReadme()
{
    QFile f(QStringLiteral(":/README.md"));
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}

void AppSettings::setReadmeRepo(const QString &v)
{
    const QString next = v.trimmed();
    if (next == m_readmeRepo)
        return;
    m_readmeRepo = next;
    QSettings().setValue(QStringLiteral("readme/repo"), next);
    emit readmeRepoChanged();
}

void AppSettings::loadReadmeFallback()
{
    /* 先用本地缓存（上次联网结果）立即渲染，没有缓存就用 APK 内置文案 */
    QFile cache(QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                    .absoluteFilePath(QStringLiteral("readme_cache.md")));
    if (cache.open(QIODevice::ReadOnly)) {
        const QString text = QString::fromUtf8(cache.readAll());
        if (text.size() > 40) {
            m_readmeText = text;
            m_readmeStatus = QStringLiteral("缓存（上次联网结果）");
            return;
        }
    }
    m_readmeText = builtinReadme();
    m_readmeStatus = QStringLiteral("内置（编译时打包）");
}

void AppSettings::fetchReadme()
{
    if (!_nam) {
        _nam = new QNetworkAccessManager(this);
        _readmeTimeout = new QTimer(this);
        _readmeTimeout->setSingleShot(true);
        _readmeTimeout->setInterval(8000);
        connect(_readmeTimeout, &QTimer::timeout, this, [this]() {
            if (_readmeReply) {
                _readmeReply->abort();
            }
        });
    }

    if (m_readmeText.isEmpty())
        loadReadmeFallback();

    /* 把「GitHub 仓库地址」展开成若干候选下载地址：raw main → raw master → GitHub API */
    _readmeCandidates.clear();
    const QString repo = m_readmeRepo.trimmed();
    if (repo.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)
        || repo.contains(QStringLiteral("raw.githubusercontent.com"))
        || repo.contains(QStringLiteral("gitee.com")) || repo.contains(QStringLiteral("/raw/"))) {
        _readmeCandidates << repo;
    } else if (repo.contains(QStringLiteral("github.com"))) {
        QString slug = repo;
        slug.remove(QRegularExpression(QStringLiteral("^https?://")));
        slug.remove(QRegularExpression(QStringLiteral("^www\\.")));
        slug.remove(QRegularExpression(QStringLiteral("^github\\.com/"), QRegularExpression::CaseInsensitiveOption));
        slug.remove(QRegularExpression(QStringLiteral("\\.git$")));
        while (slug.endsWith(QLatin1Char('/')))
            slug.chop(1);
        if (!slug.isEmpty()) {
            _readmeCandidates << QStringLiteral("https://raw.githubusercontent.com/%1/main/README.md").arg(slug);
            _readmeCandidates << QStringLiteral("https://raw.githubusercontent.com/%1/master/README.md").arg(slug);
            _readmeCandidates << QStringLiteral("https://api.github.com/repos/%1/readme").arg(slug);
        }
    } else if (!repo.isEmpty()) {
        _readmeCandidates << repo;
    }

    if (_readmeCandidates.isEmpty()) {
        m_readmeLoading = false;
        emit readmeLoadingChanged();
        return;
    }

    _readmeAttempt = 0;
    m_readmeLoading = true;
    m_readmeStatus = QStringLiteral("正在从仓库读取 README…");
    emit readmeLoadingChanged();
    emit readmeStatusChanged();
    tryNextReadmeCandidate();
}

void AppSettings::tryNextReadmeCandidate()
{
    if (_readmeAttempt >= _readmeCandidates.size()) {
        m_readmeLoading = false;
        emit readmeLoadingChanged();
        if (m_readmeText.isEmpty())
            loadReadmeFallback();
        m_readmeStatus = QStringLiteral("离线：使用内置说明");
        emit readmeStatusChanged();
        emit readmeChanged();
        return;
    }

    QNetworkRequest req{QUrl(_readmeCandidates.at(_readmeAttempt++))};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FeiXueMusic/1.6"));
    req.setRawHeader("Accept", "application/vnd.github.raw, text/plain");
    req.setTransferTimeout(8000);

    _readmeReply = _nam->get(req);
    QNetworkReply *reply = _readmeReply;
    _readmeTimeout->start();
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        onReadmeReply(reply);
    });
}

void AppSettings::onReadmeReply(QNetworkReply *reply)
{
    if (!reply)
        return;
    reply->deleteLater();
    _readmeTimeout->stop();

    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    const QString text = QString::fromUtf8(body);

    /* 只有真正拿到带「免责声明 / 版权」标题的正文才算成功，避免 404 页面被当成 README */
    if (reply->error() == QNetworkReply::NoError && code >= 200 && code < 300
        && text.size() > 100 && text.contains(QStringLiteral("免责声明"))) {
        QFile cache(QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                        .absoluteFilePath(QStringLiteral("readme_cache.md")));
        if (cache.open(QIODevice::WriteOnly)) {
            cache.write(body);
            cache.close();
        }
        finishReadme(text, QStringLiteral("在线（仓库 README）"), true);
        return;
    }
    tryNextReadmeCandidate();
}

void AppSettings::finishReadme(const QString &text, const QString &status, bool fromNetwork)
{
    Q_UNUSED(fromNetwork)
    m_readmeText = text;
    m_readmeLoading = false;
    m_readmeStatus = status;
    emit readmeLoadingChanged();
    emit readmeStatusChanged();
    emit readmeChanged();
}

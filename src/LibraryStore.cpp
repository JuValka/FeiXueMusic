#include "LibraryStore.h"

#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDateTime>

namespace {
constexpr int kHistoryLimit = 100;
}

LibraryStore::LibraryStore(QObject *parent)
    : QObject(parent)
{
    m_path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
             + QStringLiteral("/library.json");
    load();
}

QString LibraryStore::keyOf(const QVariantMap &song)
{
    const QString source = song.value(QStringLiteral("source"), QStringLiteral("netease")).toString().toLower();
    const QString id = song.value(QStringLiteral("id")).toString();
    if (!id.isEmpty())
        return source + QLatin1Char(':') + id;
    return source + QLatin1Char(':') + song.value(QStringLiteral("name")).toString()
           + QStringLiteral("::") + song.value(QStringLiteral("artist")).toString();
}

bool LibraryStore::isFavorite(const QVariantMap &song) const
{
    const QString key = keyOf(song);
    for (const QVariant &v : m_favorites) {
        if (keyOf(v.toMap()) == key)
            return true;
    }
    return false;
}

bool LibraryStore::toggleFavorite(const QVariantMap &song)
{
    if (isFavorite(song)) {
        removeFavorite(song);
        return false;
    }
    addFavorite(song);
    return true;
}

void LibraryStore::addFavorite(const QVariantMap &song)
{
    if (song.isEmpty() || isFavorite(song))
        return;
    QVariantMap entry = song;
    entry.insert(QStringLiteral("addedAt"), QDateTime::currentMSecsSinceEpoch());
    m_favorites.prepend(entry);
    save();
    emit favoritesChanged();
}

void LibraryStore::removeFavorite(const QVariantMap &song)
{
    const QString key = keyOf(song);
    QVariantList next;
    bool changed = false;
    for (const QVariant &v : m_favorites) {
        if (keyOf(v.toMap()) == key) {
            changed = true;
            continue;
        }
        next.append(v);
    }
    if (!changed)
        return;
    m_favorites = next;
    save();
    emit favoritesChanged();
}

void LibraryStore::addHistory(const QVariantMap &song)
{
    if (song.isEmpty())
        return;
    const QString key = keyOf(song);
    QVariantList next;
    for (const QVariant &v : m_history) {
        if (keyOf(v.toMap()) != key)
            next.append(v);
    }
    QVariantMap entry = song;
    entry.insert(QStringLiteral("playedAt"), QDateTime::currentMSecsSinceEpoch());
    next.prepend(entry);
    while (next.size() > kHistoryLimit)
        next.removeLast();
    m_history = next;
    save();
    emit historyChanged();
}

void LibraryStore::removeHistory(const QVariantMap &song)
{
    const QString key = keyOf(song);
    QVariantList next;
    for (const QVariant &v : m_history) {
        if (keyOf(v.toMap()) != key)
            next.append(v);
    }
    m_history = next;
    save();
    emit historyChanged();
}

void LibraryStore::clearHistory()
{
    if (m_history.isEmpty())
        return;
    m_history.clear();
    save();
    emit historyChanged();
    emit toast(QStringLiteral("播放记录已清空"));
}

void LibraryStore::clearFavorites()
{
    if (m_favorites.isEmpty())
        return;
    m_favorites.clear();
    save();
    emit favoritesChanged();
    emit toast(QStringLiteral("收藏已清空"));
}

QString LibraryStore::exportJson() const
{
    QJsonArray fav;
    for (const QVariant &v : m_favorites) {
        QJsonObject o;
        const QVariantMap m = v.toMap();
        QVariantMap song = m;
        song.remove(QStringLiteral("addedAt"));
        o.insert(QStringLiteral("addedAt"), double(m.value(QStringLiteral("addedAt")).toLongLong()));
        o.insert(QStringLiteral("song"), QJsonObject::fromVariantMap(song));
        fav.append(o);
    }
    QJsonArray hist;
    for (const QVariant &v : m_history) {
        QJsonObject o;
        const QVariantMap m = v.toMap();
        QVariantMap song = m;
        song.remove(QStringLiteral("playedAt"));
        o.insert(QStringLiteral("playedAt"), double(m.value(QStringLiteral("playedAt")).toLongLong()));
        o.insert(QStringLiteral("song"), QJsonObject::fromVariantMap(song));
        hist.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("favorites"), fav);
    root.insert(QStringLiteral("history"), hist);
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

void LibraryStore::importJson(const QString &json, bool merge)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject())
        return;
    const QJsonObject root = doc.object();

    QVariantList favList;
    for (const QJsonValue &v : root.value(QStringLiteral("favorites")).toArray()) {
        QVariantMap entry = v.toObject().value(QStringLiteral("song")).toObject().toVariantMap();
        if (entry.isEmpty())
            entry = v.toVariant().toMap();
        if (entry.isEmpty())
            continue;
        entry.insert(QStringLiteral("addedAt"),
                     v.toObject().value(QStringLiteral("addedAt")).toVariant());
        favList.append(entry);
    }
    QVariantList histList;
    for (const QJsonValue &v : root.value(QStringLiteral("history")).toArray()) {
        QVariantMap entry = v.toObject().value(QStringLiteral("song")).toObject().toVariantMap();
        if (entry.isEmpty())
            entry = v.toVariant().toMap();
        if (entry.isEmpty())
            continue;
        entry.insert(QStringLiteral("playedAt"),
                     v.toObject().value(QStringLiteral("playedAt")).toVariant());
        histList.append(entry);
    }

    if (!merge) {
        m_favorites = favList;
        m_history = histList;
    } else {
        QVariantList merged = m_favorites;
        for (const QVariant &v : favList) {
            if (!isFavorite(v.toMap()))
                merged.append(v);
        }
        m_favorites = merged;
        for (const QVariant &v : histList)
            addHistory(v.toMap());
    }
    rebuildHistory();
    save();
    emit favoritesChanged();
    emit historyChanged();
    emit toast(QStringLiteral("已导入 %1 首收藏 / %2 条记录")
                  .arg(m_favorites.size())
                  .arg(m_history.size()));
}

void LibraryStore::rebuildHistory()
{
    while (m_history.size() > kHistoryLimit)
        m_history.removeLast();
}

void LibraryStore::load()
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;
    const QJsonObject root = doc.object();
    for (const QJsonValue &v : root.value(QStringLiteral("favorites")).toArray()) {
        QVariantMap entry = v.toObject().value(QStringLiteral("song")).toObject().toVariantMap();
        if (!entry.isEmpty())
            m_favorites.append(entry);
    }
    for (const QJsonValue &v : root.value(QStringLiteral("history")).toArray()) {
        QVariantMap entry = v.toObject().value(QStringLiteral("song")).toObject().toVariantMap();
        if (!entry.isEmpty())
            m_history.append(entry);
    }
    rebuildHistory();
}

void LibraryStore::save()
{
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly)) {
        emit toast(QStringLiteral("本地写入失败：%1").arg(f.errorString()));
        return;
    }
    f.write(exportJson().toUtf8());
    if (!f.commit())
        emit toast(QStringLiteral("本地写入失败：%1").arg(f.errorString()));
}

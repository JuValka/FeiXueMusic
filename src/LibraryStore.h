#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QString>

/**
 * LibraryStore —— 本地曲库（收藏 + 播放记录）。
 * 落盘：<AppData>/library.json，QML 直接绑定 favorites / history 两个列表。
 * 同一份 JSON 也作为 WebDAV / 云数据库同步的载荷（exportJson / importJson）。
 */
class LibraryStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList favorites READ favorites NOTIFY favoritesChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY favoritesChanged)

public:
    explicit LibraryStore(QObject *parent = nullptr);

    QVariantList favorites() const { return m_favorites; }
    QVariantList history() const { return m_history; }
    int favoriteCount() const { return m_favorites.size(); }

    static QString keyOf(const QVariantMap &song);

    Q_INVOKABLE bool isFavorite(const QVariantMap &song) const;
    Q_INVOKABLE bool toggleFavorite(const QVariantMap &song);
    Q_INVOKABLE void addFavorite(const QVariantMap &song);
    Q_INVOKABLE void removeFavorite(const QVariantMap &song);
    Q_INVOKABLE void addHistory(const QVariantMap &song);
    Q_INVOKABLE void removeHistory(const QVariantMap &song);
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void clearFavorites();

    Q_INVOKABLE QString exportJson() const;
    Q_INVOKABLE void importJson(const QString &json, bool merge);

signals:
    void favoritesChanged();
    void historyChanged();
    void toast(const QString &message);

private:
    void load();
    void save();
    void rebuildHistory();

    QVariantList m_favorites;
    QVariantList m_history;
    QString m_path;
};

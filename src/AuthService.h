#pragma once

#include <QObject>
#include <QString>
#include <QNetworkAccessManager>

/**
 * AuthService —— 账号登录 / 注册（邀请码制）。
 *
 * 服务端是一个可自行部署的 Cloudflare Worker（见 tools/auth-proxy）：
 *   POST /register {email,password,invite} → {token,email}
 *   POST /login    {email,password}        → {token,email}
 *   GET  /me       Authorization: Bearer …
 * token 存在 QSettings，重启后仍是登录态。
 */
class AuthService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY changed)
    Q_PROPERTY(QString email READ email NOTIFY changed)
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool serverConfigured READ serverConfigured NOTIFY changed)

public:
    explicit AuthService(QObject *parent = nullptr);

    QString baseUrl() const { return _baseUrl; }
    void setBaseUrl(const QString &url);
    QString email() const { return _email; }
    bool loggedIn() const { return !_token.isEmpty(); }
    bool busy() const { return _busy; }
    bool serverConfigured() const { return !_baseUrl.trimmed().isEmpty(); }

    Q_INVOKABLE void login(const QString &email, const QString &password);
    Q_INVOKABLE void registerAccount(const QString &email, const QString &password,
                                     const QString &invite);
    Q_INVOKABLE void logout();
    /** 用已保存的 token 拉一次 /me，掉线的 token 会自动清掉 */
    Q_INVOKABLE void refresh();

signals:
    void changed();
    /** ok=false 时 message 为什么失败（直接给用户看） */
    void authFinished(bool ok, const QString &message);

private:
    void post(const QString &path, const QJsonObject &body, bool isRegister);
    void setSession(const QString &token, const QString &email);
    void fail(const QString &message);

    QNetworkAccessManager _nam;
    QString _baseUrl;
    QString _token;
    QString _email;
    bool _busy = false;
};

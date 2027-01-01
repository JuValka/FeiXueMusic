#include "AuthService.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QTimer>

namespace {
constexpr auto kKeyBase  = "auth/baseUrl";
constexpr auto kKeyToken = "auth/token";
constexpr auto kKeyEmail = "auth/email";
constexpr auto kPathMe   = "/me";
}

AuthService::AuthService(QObject *parent) : QObject(parent)
{
    QSettings s;
    _baseUrl = s.value(QStringLiteral("auth/baseUrl"), QString()).toString().trimmed();
    _token = s.value(QStringLiteral("auth/token"), QString()).toString();
    _email = s.value(QStringLiteral("auth/email"), QString()).toString();
    /* 启动后用已存 token 静默校验一次，token 过期就自动退出登录 */
    if (!_token.isEmpty())
        QTimer::singleShot(2500, this, [this]() { refresh(); });
}

void AuthService::setBaseUrl(const QString &url)
{
    QString u = url.trimmed();
    while (u.endsWith(QLatin1Char('/')))
        u.chop(1);
    if (u == _baseUrl)
        return;
    _baseUrl = u;
    QSettings().setValue(QStringLiteral("auth/baseUrl"), u);
    emit changed();
}

void AuthService::setSession(const QString &token, const QString &email)
{
    _token = token;
    _email = email;
    QSettings s;
    s.setValue(QStringLiteral("auth/token"), token);
    s.setValue(QStringLiteral("auth/email"), email);
    emit changed();
}

void AuthService::fail(const QString &message)
{
    _busy = false;
    emit changed();
    emit authFinished(false, message);
}

void AuthService::login(const QString &email, const QString &password)
{
    if (_busy)
        return;
    if (_baseUrl.isEmpty()) {
        fail(QStringLiteral("请先填写服务器地址"));
        return;
    }
    QJsonObject body;
    body.insert(QStringLiteral("email"), email.trimmed());
    body.insert(QStringLiteral("password"), password);
    post(QStringLiteral("/login"), body, false);
}

void AuthService::registerAccount(const QString &email, const QString &password,
                                  const QString &invite)
{
    if (_busy)
        return;
    if (_baseUrl.isEmpty()) {
        fail(QStringLiteral("请先填写服务器地址"));
        return;
    }
    QJsonObject body;
    body.insert(QStringLiteral("email"), email.trimmed());
    body.insert(QStringLiteral("password"), password);
    body.insert(QStringLiteral("invite"), invite.trimmed().toUpper());
    post(QStringLiteral("/register"), body, true);
}

void AuthService::logout()
{
    const QString token = _token;
    if (!token.isEmpty() && !_baseUrl.isEmpty()) {
        QNetworkRequest req(QUrl(_baseUrl + QStringLiteral("/logout")));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
        _nam.post(req, QByteArrayLiteral("{}"));   // 服务端失败也无所谓，本地必须退干净
    }
    _token.clear();
    _email.clear();
    QSettings s;
    s.remove(QStringLiteral("auth/token"));
    s.remove(QStringLiteral("auth/email"));
    emit changed();
    emit authFinished(true, QStringLiteral("已退出登录"));
}

void AuthService::refresh()
{
    if (_token.isEmpty() || _baseUrl.isEmpty())
        return;
    QNetworkRequest req(QUrl(_baseUrl + kPathMe));
    req.setRawHeader("Authorization", "Bearer " + _token.toUtf8());
    QNetworkReply *reply = _nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        if (status == 401) {
            _token.clear();
            _email.clear();
            QSettings s;
            s.remove(QStringLiteral("auth/token"));
            s.remove(QStringLiteral("auth/email"));
            emit changed();
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(body).object();
        const QString email = obj.value(QStringLiteral("email")).toString();
        if (status == 200 && !email.isEmpty() && email != _email) {
            _email = email;
            QSettings().setValue(QStringLiteral("auth/email"), email);
            emit changed();
        }
    });
}

void AuthService::post(const QString &path, const QJsonObject &body, bool isRegister)
{
    _busy = true;
    emit changed();

    QNetworkRequest req(QUrl(_baseUrl + path));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FeiXueMusic/1.0"));
    QNetworkReply *reply = _nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));

    connect(reply, &QNetworkReply::finished, this, [this, reply, isRegister]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray raw = reply->readAll();
        const QString netErr = reply->errorString();
        const auto err = reply->error();
        reply->deleteLater();

        if (err != QNetworkReply::NoError && status == 0) {
            fail(QStringLiteral("网络不通：%1").arg(netErr));
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        const QString message = obj.value(QStringLiteral("error")).toString();

        if (status == 200 && obj.contains(QStringLiteral("token"))) {
            setSession(obj.value(QStringLiteral("token")).toString(),
                       obj.value(QStringLiteral("email")).toString());
            _busy = false;
            emit changed();
            emit authFinished(true, isRegister ? QStringLiteral("注册成功，已自动登录")
                                               : QStringLiteral("登录成功"));
            return;
        }
        if (message == QLatin1String("invite_invalid"))
            fail(QStringLiteral("邀请码无效或已被使用"));
        else if (message == QLatin1String("invite_expired"))
            fail(QStringLiteral("邀请码已过期"));
        else if (message == QLatin1String("email_taken"))
            fail(QStringLiteral("该邮箱已注册"));
        else if (message == QLatin1String("bad_credentials"))
            fail(QStringLiteral("邮箱或密码不正确"));
        else if (message == QLatin1String("weak_password"))
            fail(QStringLiteral("密码至少 8 位"));
        else if (message == QLatin1String("bad_email"))
            fail(QStringLiteral("邮箱格式不对"));
        else if (message == QLatin1String("rate_limited"))
            fail(QStringLiteral("尝试太频繁，稍后再试"));
        else if (message == QLatin1String("registration_closed"))
            fail(QStringLiteral("注册暂未开放"));
        else if (!message.isEmpty())
            fail(message);
        else
            fail(QStringLiteral("服务器返回异常（HTTP %1）").arg(status));
    });
}

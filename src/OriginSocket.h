#pragma once

#include <QObject>
#include <QUrl>
#include <QByteArray>
#include <QList>

class QTcpSocket;
class QSslSocket;

/**
 * OriginSocket —— 直连源站发一条 HTTP/1.1 请求（绕过 CDN / Cloudflare 边缘）。
 *
 * 为什么不用 QNetworkAccessManager：QNAM 从 URL 的 host 决定「连哪里 + SNI + Host 头」，
 * 无法拆开。要「连 1.2.3.4 但 Host/SNI 仍是 api.example.com」就只能自己拼请求。
 *
 * 用法：new OriginSocket(...) → 收 done() 信号 → deleteLater。
 * 支持 http / https（https 用 defaultConfiguration，并把 cert 校验名设为 hostDomain，
 * 这样即使直连 IP 也能正常校验证书，不做任何“跳过校验”的危险操作）。
 */
class OriginSocket : public QObject
{
    Q_OBJECT

public:
    struct Reply {
        int status = 0;
        QByteArray body;
        QList<QPair<QByteArray, QByteArray>> headers;   // 小写 key
        bool networkError = false;
        bool timeout = false;
        QString errorString;
    };

    OriginSocket(const QUrl &url, const QByteArray &method, const QByteArray &body,
                 const QString &address, quint16 port, bool useTls,
                 const QString &hostDomain, const QString &hostHeader,
                 int timeoutMs, QObject *parent = nullptr);

    void start();

signals:
    void done(const OriginSocket::Reply &reply);

private:
    void onConnected();
    void onEncrypted();
    void onReadyRead();
    void onClosed();
    void onSocketError(const QString &err);
    void finish();
    QByteArray requestHead() const;

    QUrl m_url;
    QByteArray m_method;
    QByteArray m_body;
    QString m_address;
    quint16 m_port = 0;
    bool m_tls = false;
    QString m_hostDomain;
    QString m_hostHeader;
    int m_timeoutMs = 20000;

    QTcpSocket *m_tcp = nullptr;
    QSslSocket *m_ssl = nullptr;
    QByteArray m_buffer;
    bool m_headersParsed = false;
    bool m_finished = false;
    Reply m_reply;
};

#include "OriginSocket.h"

#include <QTcpSocket>
#include <QSslSocket>
#include <QSslConfiguration>
#include <QTimer>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QDebug>

OriginSocket::OriginSocket(const QUrl &url, const QByteArray &method, const QByteArray &body,
                           const QString &address, quint16 port, bool useTls,
                           const QString &hostDomain, const QString &hostHeader,
                           int timeoutMs, QObject *parent)
    : QObject(parent)
    , m_url(url)
    , m_method(method)
    , m_body(body)
    , m_address(address)
    , m_port(port)
    , m_tls(useTls)
    , m_hostDomain(hostDomain)
    , m_hostHeader(hostHeader)
    , m_timeoutMs(timeoutMs)
{
}

void OriginSocket::start()
{
    if (m_tls) {
        auto *s = new QSslSocket(this);
        m_ssl = s;
        /* 证书仍按域名校验：只改“连到哪个 IP”，不做 VerifyNone */
        s->setSslConfiguration(QSslConfiguration::defaultConfiguration());
        /* Qt6：证书校验名与「连到哪个地址」解耦，直连 IP 也按域名校验 */
        if (!m_hostDomain.isEmpty())
            s->setPeerVerifyName(m_hostDomain);
        connect(s, &QSslSocket::encrypted, this, &OriginSocket::onEncrypted);
        connect(s, &QSslSocket::readyRead, this, &OriginSocket::onReadyRead);
        connect(s, &QSslSocket::errorOccurred, this,
                [this](QAbstractSocket::SocketError) { onSocketError(m_ssl->errorString()); });
        connect(s, &QSslSocket::disconnected, this, &OriginSocket::onClosed);
        connect(s, &QSslSocket::connected, this, &OriginSocket::onConnected);
        s->connectToHost(m_address, m_port);
    } else {
        auto *t = new QTcpSocket(this);
        m_tcp = t;
        connect(t, &QTcpSocket::connected, this, &OriginSocket::onConnected);
        connect(t, &QTcpSocket::readyRead, this, &OriginSocket::onReadyRead);
        connect(t, &QTcpSocket::errorOccurred, this,
                [this](QAbstractSocket::SocketError) { onSocketError(m_tcp->errorString()); });
        connect(t, &QTcpSocket::disconnected, this, &OriginSocket::onClosed);
        t->connectToHost(m_address, m_port);
    }

    QTimer::singleShot(m_timeoutMs, this, [this]() {
        if (m_finished)
            return;
        m_reply.timeout = true;
        m_reply.networkError = true;
        m_reply.errorString = QStringLiteral("直连源站超时（%1 ms）").arg(m_timeoutMs);
        finish();
    });
}

void OriginSocket::onConnected()
{
    if (m_tls && m_ssl) {
        /* 先建 TCP 再握手，这样 SNI / 证书校验名走域名，而不是 IP */
        m_ssl->startClientEncryption();
        return;
    }
    if (m_tcp)
        m_tcp->write(requestHead() + m_body);
    else if (m_ssl)
        m_ssl->write(requestHead() + m_body);
}

void OriginSocket::onEncrypted()
{
    if (m_ssl)
        m_ssl->write(requestHead() + m_body);
}

QByteArray OriginSocket::requestHead() const
{
    const QString path = m_url.path().isEmpty() ? QStringLiteral("/") : m_url.path();
    const QString query = m_url.query();
    QString target = path;
    if (!query.isEmpty())
        target += QLatin1Char('?') + query;

    QByteArray head;
    head += m_method + " " + target.toUtf8() + " HTTP/1.1\r\n";
    head += "Host: " + m_hostHeader.toUtf8() + "\r\n";
    head += "User-Agent: SolaraQt/1.1 (Qt; Android)\r\n";
    head += "Accept: application/json\r\n";
    head += "Accept-Encoding: identity\r\n";
    if (!m_body.isEmpty()) {
        head += "Content-Type: application/x-www-form-urlencoded\r\n";
        head += "Content-Length: " + QByteArray::number(m_body.size()) + "\r\n";
    }
    head += "Connection: close\r\n\r\n";
    return head;
}

void OriginSocket::onReadyRead()
{
    QIODevice *dev = m_ssl ? static_cast<QIODevice *>(m_ssl) : static_cast<QIODevice *>(m_tcp);
    if (!dev)
        return;
    m_buffer += dev->readAll();

    if (!m_headersParsed) {
        const int sep = m_buffer.indexOf("\r\n\r\n");
        if (sep < 0)
            return;
        const QByteArray head = m_buffer.left(sep);
        m_buffer.remove(0, sep + 4);
        const QList<QByteArray> lines = head.split('\n');
        if (!lines.isEmpty()) {
            const QByteArray statusLine = lines.first().trimmed();
            const QList<QByteArray> parts = statusLine.split(' ');
            if (parts.size() >= 2) {
                bool ok = false;
                const int code = parts.at(1).toInt(&ok);
                if (ok)
                    m_reply.status = code;
            }
        }
        for (int i = 1; i < lines.size(); ++i) {
            const QByteArray line = lines.at(i).trimmed();
            const int colon = line.indexOf(':');
            if (colon <= 0)
                continue;
            m_reply.headers.append({line.left(colon).trimmed().toLower(),
                                    line.mid(colon + 1).trimmed()});
        }
        m_headersParsed = true;
    }
}

void OriginSocket::onClosed()
{
    if (m_finished)
        return;
    finish();
}

void OriginSocket::onSocketError(const QString &err)
{
    if (m_finished)
        return;
    m_reply.networkError = true;
    m_reply.errorString = err;
    finish();
}

void OriginSocket::finish()
{
    if (m_finished)
        return;
    m_finished = true;

    if (m_ssl)
        m_ssl->abort();
    if (m_tcp)
        m_tcp->abort();

    QByteArray payload = m_buffer;
    /* 处理 chunked：不解析就会把分块长度当成 JSON 内容 */
    QByteArray te;
    for (const auto &h : m_reply.headers) {
        if (h.first == "transfer-encoding")
            te = h.second.toLower();
    }
    if (te.contains("chunked")) {
        QByteArray out;
        int pos = 0;
        while (pos < payload.size()) {
            const int eol = payload.indexOf("\r\n", pos);
            if (eol < 0)
                break;
            bool ok = false;
            const int len = payload.mid(pos, eol - pos).trimmed().toInt(&ok, 16);
            if (!ok || len <= 0)
                break;
            const int start = eol + 2;
            if (start + len > payload.size())
                break;
            out += payload.mid(start, len);
            pos = start + len + 2;
        }
        payload = out;
    }
    m_reply.body = payload;

    emit done(m_reply);
    deleteLater();
}

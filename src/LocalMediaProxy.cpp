#include "LocalMediaProxy.h"

#include <QAbstractSocket>
#include <QByteArray>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUuid>
#include <QUrl>

namespace {

constexpr int kMaxRequestHeaderBytes = 64 * 1024;

QByteArray reasonPhrase(int status, const QByteArray &provided)
{
    if (!provided.isEmpty())
        return provided;
    switch (status) {
    case 200:
        return "OK";
    case 204:
        return "No Content";
    case 206:
        return "Partial Content";
    case 301:
        return "Moved Permanently";
    case 302:
        return "Found";
    case 304:
        return "Not Modified";
    case 400:
        return "Bad Request";
    case 403:
        return "Forbidden";
    case 404:
        return "Not Found";
    case 405:
        return "Method Not Allowed";
    case 416:
        return "Range Not Satisfiable";
    case 431:
        return "Request Header Fields Too Large";
    case 500:
        return "Internal Server Error";
    case 502:
        return "Bad Gateway";
    default:
        return "Response";
    }
}

class MediaProxyConnection : public QObject
{
public:
    MediaProxyConnection(QTcpSocket *socket, QNetworkAccessManager *manager, const QString &token,
                         const QString &referer, QObject *parent)
        : QObject(parent)
        , m_socket(socket)
        , m_manager(manager)
        , m_token(token.toLatin1())
        , m_referer(referer)
    {
        m_socket->setParent(this);
        m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        connect(m_socket, &QTcpSocket::readyRead, this, &MediaProxyConnection::onSocketReadyRead);
        connect(m_socket, &QTcpSocket::disconnected, this,
                &MediaProxyConnection::onSocketDisconnected);
    }

    ~MediaProxyConnection() override
    {
        if (m_reply) {
            QNetworkReply *reply = m_reply;
            m_reply = nullptr;
            disconnect(reply, nullptr, this, nullptr);
            reply->abort();
        }
    }

private:
    void onSocketReadyRead()
    {
        if (m_requestStarted || m_finished)
            return;

        m_buffer.append(m_socket->readAll());
        const int headerEnd = m_buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            if (m_buffer.size() > kMaxRequestHeaderBytes)
                finishWithError(431, "Request Header Fields Too Large");
            return;
        }
        if (headerEnd > kMaxRequestHeaderBytes) {
            finishWithError(431, "Request Header Fields Too Large");
            return;
        }

        m_requestStarted = true;
        const QByteArray headerBlock = m_buffer.left(headerEnd);
        m_buffer.clear();

        const QList<QByteArray> lines = headerBlock.split('\n');
        if (lines.isEmpty()) {
            finishWithError(400, "Bad Request");
            return;
        }

        const QList<QByteArray> requestLine = lines.first().trimmed().split(' ');
        if (requestLine.size() < 3) {
            finishWithError(400, "Bad Request");
            return;
        }

        m_method = requestLine.at(0).toUpper();
        m_isHead = (m_method == "HEAD");
        if (m_method != "GET" && !m_isHead) {
            finishWithError(405, "Method Not Allowed");
            return;
        }

        QByteArray range;
        for (int i = 1; i < lines.size(); ++i) {
            const QByteArray line = lines.at(i).trimmed();
            const int colon = line.indexOf(':');
            if (colon <= 0)
                continue;
            const QByteArray name = line.left(colon).trimmed().toLower();
            if (name == "range")
                range = line.mid(colon + 1).trimmed();
        }

        QByteArray path = requestLine.at(1);
        const int query = path.indexOf('?');
        if (query >= 0)
            path = path.left(query);

        const QByteArray prefix = QByteArrayLiteral("/media/") + m_token + '/';
        if (!path.startsWith(prefix)) {
            finishWithError(404, "Not Found");
            return;
        }

        QByteArray encodedTarget = path.mid(prefix.size());
        while (encodedTarget.size() % 4 != 0)
            encodedTarget.append('=');
        const QByteArray targetBytes =
            QByteArray::fromBase64(encodedTarget, QByteArray::Base64UrlEncoding);
        if (targetBytes.isEmpty()) {
            finishWithError(400, "Bad Request");
            return;
        }

        const QUrl target = QUrl::fromEncoded(targetBytes, QUrl::StrictMode);
        if (!target.isValid() || target.scheme() != QStringLiteral("https")
            || target.host().isEmpty()) {
            finishWithError(400, "Bad Request");
            return;
        }

        startUpstream(target, range);
    }

    void startUpstream(const QUrl &target, const QByteArray &range)
    {
        QNetworkRequest request(target);
        request.setRawHeader(
            "User-Agent",
            "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "
            "Chrome/131.0.0.0 Safari/537.36");
        request.setRawHeader(
            "Referer",
            (m_referer.isEmpty() ? QStringLiteral("https://www.bilibili.com/") : m_referer)
                .toUtf8());
        request.setRawHeader("Accept", "*/*");
        request.setRawHeader("Accept-Encoding", "identity");
        if (!range.isEmpty())
            request.setRawHeader("Range", range);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                             QNetworkRequest::AlwaysNetwork);

        m_reply = m_isHead ? m_manager->head(request) : m_manager->get(request);
        connect(m_reply, &QNetworkReply::readyRead, this, &MediaProxyConnection::onReplyReadyRead);
        connect(m_reply, &QNetworkReply::finished, this, &MediaProxyConnection::onReplyFinished);
    }

    void onReplyReadyRead()
    {
        if (m_finished || !m_reply || m_clientGone)
            return;
        if (!m_headersSent) {
            if (!sendReplyHeaders())
                return;
        }
        if (m_isHead) {
            m_reply->readAll();
            return;
        }
        const QByteArray data = m_reply->readAll();
        if (!data.isEmpty())
            m_socket->write(data);
    }

    void onReplyFinished()
    {
        if (m_finished)
            return;
        if (m_clientGone) {
            finishConnection();
            return;
        }

        if (!m_headersSent) {
            if (!sendReplyHeaders())
                return;
            if (!m_isHead) {
                const QByteArray data = m_reply->readAll();
                if (!data.isEmpty())
                    m_socket->write(data);
            }
        } else if (!m_isHead) {
            const QByteArray data = m_reply->readAll();
            if (!data.isEmpty())
                m_socket->write(data);
        }

        m_reply->deleteLater();
        m_reply = nullptr;
        finishConnection();
    }

    bool sendReplyHeaders()
    {
        if (!m_reply)
            return false;

        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 0) {
            finishWithError(502, "Bad Gateway");
            return false;
        }

        const QByteArray reason = reasonPhrase(
            status,
            m_reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toByteArray());
        // 实测 FFmpeg 在 HTTP/1.1 + 长连接语义下拖动进度偶发卡住；
        // 这里按简单的一次性 HTTP/1.0 响应发送，播放器会在需要时重新请求 Range。
        QByteArray response;
        response.append("HTTP/1.0 ");
        response.append(QByteArray::number(status));
        response.append(' ');
        response.append(reason);
        response.append("\r\n");

        const char *headers[] = {
            "Content-Type", "Content-Length", "Content-Range", "Accept-Ranges"
        };
        for (const char *name : headers) {
            const QByteArray value = m_reply->rawHeader(name);
            if (!value.isEmpty()) {
                response.append(name);
                response.append(": ");
                response.append(value);
                response.append("\r\n");
            }
        }
        response.append("Connection: close\r\n\r\n");
        m_socket->write(response);
        m_headersSent = true;
        return true;
    }

    void finishWithError(int status, const QByteArray &message)
    {
        if (m_finished)
            return;
        m_finished = true;

        if (m_reply) {
            QNetworkReply *reply = m_reply;
            m_reply = nullptr;
            disconnect(reply, nullptr, this, nullptr);
            reply->abort();
            reply->deleteLater();
        }

        if (!m_headersSent && m_socket
            && m_socket->state() == QAbstractSocket::ConnectedState) {
            const QByteArray body = message;
            QByteArray response;
            response.append("HTTP/1.0 ");
            response.append(QByteArray::number(status));
            response.append(' ');
            response.append(reasonPhrase(status, {}));
            response.append("\r\nContent-Type: text/plain; charset=utf-8\r\n");
            response.append("Content-Length: ");
            response.append(QByteArray::number(body.size()));
            response.append("\r\nConnection: close\r\n\r\n");
            if (!m_isHead)
                response.append(body);
            m_socket->write(response);
            m_headersSent = true;
        }

        if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState)
            m_socket->disconnectFromHost();
        else
            deleteLater();
    }

    void finishConnection()
    {
        if (m_finished)
            return;
        m_finished = true;
        if (!m_socket) {
            deleteLater();
            return;
        }
        if (m_socket->state() == QAbstractSocket::UnconnectedState) {
            deleteLater();
            return;
        }
        m_socket->disconnectFromHost();
    }

    void onSocketDisconnected()
    {
        m_clientGone = true;
        m_finished = true;
        if (m_reply) {
            QNetworkReply *reply = m_reply;
            m_reply = nullptr;
            disconnect(reply, nullptr, this, nullptr);
            reply->abort();
        }
        deleteLater();
    }

    QTcpSocket *m_socket = nullptr;
    QNetworkAccessManager *m_manager = nullptr;
    QPointer<QNetworkReply> m_reply;
    QByteArray m_token;
    QString m_referer;
    QByteArray m_buffer;
    QByteArray m_method;
    bool m_requestStarted = false;
    bool m_headersSent = false;
    bool m_isHead = false;
    bool m_finished = false;
    bool m_clientGone = false;
};

} // namespace

LocalMediaProxy::LocalMediaProxy(QObject *parent)
    : QObject(parent)
    , m_server(new QTcpServer(this))
    , m_manager(new QNetworkAccessManager(this))
    , m_token(QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-')))
{
    connect(m_server, &QTcpServer::newConnection, this, &LocalMediaProxy::acceptConnections);
}

LocalMediaProxy::~LocalMediaProxy() = default;

bool LocalMediaProxy::start()
{
    if (m_server->isListening())
        return true;
    if (!m_server->listen(QHostAddress::LocalHost, 0))
        return false;
    m_port = m_server->serverPort();
    return true;
}

bool LocalMediaProxy::isListening() const
{
    return m_server->isListening();
}

quint16 LocalMediaProxy::port() const
{
    return m_port;
}

QUrl LocalMediaProxy::urlFor(const QString &targetUrl) const
{
    if (m_port == 0 || targetUrl.isEmpty())
        return {};

    const QByteArray encoded =
        targetUrl.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(QStringLiteral("127.0.0.1"));
    url.setPort(m_port);
    url.setPath(QStringLiteral("/media/%1/%2")
                    .arg(m_token, QString::fromLatin1(encoded)));
    return url;
}

void LocalMediaProxy::setReferer(const QString &referer)
{
    m_referer = referer;
}

void LocalMediaProxy::acceptConnections()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        if (!socket)
            continue;
        new MediaProxyConnection(socket, m_manager, m_token, m_referer, this);
    }
}

QNetworkAccessManager *LocalMediaProxy::networkManager() const
{
    return m_manager;
}

QString LocalMediaProxy::token() const
{
    return m_token;
}

QString LocalMediaProxy::referer() const
{
    return m_referer;
}

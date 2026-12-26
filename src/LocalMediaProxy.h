#pragma once

#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>

class QTcpServer;

// QtMultimedia 不能为媒体请求单独设置 Referer。这里在本机起一个
// 只供本进程使用的 HTTP 转发器，把播放器请求补上 UA/Referer 后转发到 CDN。
class LocalMediaProxy : public QObject
{
public:
    explicit LocalMediaProxy(QObject *parent = nullptr);
    ~LocalMediaProxy() override;

    bool start();
    bool isListening() const;
    quint16 port() const;
    QUrl urlFor(const QString &targetUrl) const;
    void setReferer(const QString &referer);

    QNetworkAccessManager *networkManager() const;
    QString token() const;
    QString referer() const;

private:
    void acceptConnections();

    QTcpServer *m_server = nullptr;
    QNetworkAccessManager *m_manager = nullptr;
    quint16 m_port = 0;
    QString m_token;
    QString m_referer;
};

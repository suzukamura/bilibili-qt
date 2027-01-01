#pragma once

#include <QByteArray>
#include <QCache>
#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QPointer>
#include <QSize>
#include <QString>

#include <functional>

class QNetworkAccessManager;
class QNetworkDiskCache;

class ImageLoader : public QObject
{
public:
    using Callback = std::function<void(const QPixmap &)>;

    explicit ImageLoader(QObject *parent = nullptr);

    void load(const QString &url, QObject *context, const Callback &callback,
              const QSize &thumbnail = QSize(480, 270));
    void setDiskCacheLimit(qint64 bytes);
    void clearCache();

private:
    struct Waiter
    {
        QPointer<QObject> context;
        Callback callback;
    };

    struct Pending
    {
        QString originalUrl;
        QString requestUrl;
        QSize thumbnail;
        bool triedOriginal = false;
        QList<Waiter> waiters;
    };

    void request(const QString &key);
    void finish(const QString &key, const QByteArray &data);
    void complete(const QString &key, const QPixmap &pixmap);

    QNetworkAccessManager *m_manager = nullptr;
    QNetworkDiskCache *m_diskCache = nullptr;
    QCache<QString, QPixmap> m_cache;
    QHash<QString, Pending> m_pending;
};

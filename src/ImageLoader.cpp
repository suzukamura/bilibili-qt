#include "ImageLoader.h"

#include "BiliClient.h"
#include "Util.h"

#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

ImageLoader::ImageLoader(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
    , m_diskCache(new QNetworkDiskCache(this))
{
    const QString cacheDir =
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/images");
    m_diskCache->setCacheDirectory(cacheDir);
    m_diskCache->setMaximumCacheSize(256LL * 1024 * 1024);
    m_manager->setCache(m_diskCache);
    m_cache.setMaxCost(256);
}

void ImageLoader::setDiskCacheLimit(qint64 bytes)
{
    if (m_diskCache)
        m_diskCache->setMaximumCacheSize(qMax<qint64>(0, bytes));
}

void ImageLoader::clearCache()
{
    if (m_diskCache)
        m_diskCache->clear();
    m_cache.clear();
}

void ImageLoader::load(const QString &url, QObject *context, const Callback &callback,
                       const QSize &thumbnail)
{
    if (!context || !callback || url.isEmpty())
        return;

    const QSize thumb = thumbnail.isValid() ? thumbnail : QSize(480, 270);
    const QString key = QStringLiteral("%1|%2x%3")
                            .arg(url)
                            .arg(thumb.width())
                            .arg(thumb.height());

    if (QPixmap *cached = m_cache.object(key)) {
        callback(*cached);
        return;
    }

    auto it = m_pending.find(key);
    if (it != m_pending.end()) {
        it->waiters.append({QPointer<QObject>(context), callback});
        return;
    }

    Pending pending;
    pending.originalUrl = url;
    pending.requestUrl = util::thumbnailUrl(url, thumb.width(), thumb.height());
    pending.thumbnail = thumb;
    pending.triedOriginal = (pending.requestUrl == pending.originalUrl);
    pending.waiters.append({QPointer<QObject>(context), callback});
    m_pending.insert(key, pending);

    request(key);
}

void ImageLoader::request(const QString &key)
{
    auto it = m_pending.find(key);
    if (it == m_pending.end())
        return;

    const QUrl url = QUrl::fromEncoded(it->requestUrl.toUtf8(), QUrl::StrictMode);
    if (!url.isValid()) {
        complete(key, {});
        return;
    }

    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", BiliClient::userAgent().toUtf8());
    request.setRawHeader("Referer", "https://www.bilibili.com/");
    request.setRawHeader("Accept", "image/avif,image/webp,image/apng,image/*,*/*;q=0.8");
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::PreferCache);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = m_manager->get(request);
    QTimer::singleShot(25000, reply, [reply]() {
        if (reply->isRunning())
            reply->abort();
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, key]() {
        const QByteArray data = reply->readAll();
        reply->deleteLater();
        finish(key, data);
    });
}

void ImageLoader::finish(const QString &key, const QByteArray &data)
{
    auto it = m_pending.find(key);
    if (it == m_pending.end())
        return;

    QPixmap pixmap;
    const bool decoded = !data.isEmpty() && pixmap.loadFromData(data);
    if (!decoded && !it->triedOriginal) {
        it->triedOriginal = true;
        it->requestUrl = it->originalUrl;
        request(key);
        return;
    }

    if (decoded)
        m_cache.insert(key, new QPixmap(pixmap), 1);

    complete(key, decoded ? pixmap : QPixmap());
}

void ImageLoader::complete(const QString &key, const QPixmap &pixmap)
{
    auto it = m_pending.find(key);
    if (it == m_pending.end())
        return;

    const QList<Waiter> waiters = it->waiters;
    m_pending.erase(it);
    for (const Waiter &waiter : waiters) {
        if (!waiter.context.isNull() && waiter.callback)
            waiter.callback(pixmap);
    }
}

#pragma once

#include <QString>

namespace util {

QString formatDuration(qint64 seconds);
QString formatCount(qint64 count);
QString formatDate(qint64 timestamp);
QString thumbnailUrl(const QString &url, int width, int height);
QString htmlToPlain(const QString &html);
QString cleanTitle(const QString &html);

} // namespace util

#include "Util.h"

#include <QDate>
#include <QDateTime>
#include <QRegularExpression>
#include <QTextDocumentFragment>

namespace util {

QString formatDuration(qint64 seconds)
{
    if (seconds < 0)
        seconds = 0;

    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    const qint64 secs = seconds % 60;

    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes)
        .arg(secs, 2, 10, QLatin1Char('0'));
}

QString formatCount(qint64 count)
{
    if (count < 0)
        count = 0;
    if (count >= 100000000)
        return QStringLiteral("%1亿").arg(QString::number(count / 100000000.0, 'f', 1));
    if (count >= 10000)
        return QStringLiteral("%1万").arg(QString::number(count / 10000.0, 'f', 1));
    return QString::number(count);
}

QString formatDate(qint64 timestamp)
{
    if (timestamp <= 0)
        return {};
    const QDateTime dateTime = QDateTime::fromSecsSinceEpoch(timestamp);
    const QDate date = dateTime.date();
    if (date.year() == QDate::currentDate().year())
        return QStringLiteral("%1月%2日").arg(date.month()).arg(date.day());
    return date.toString(QStringLiteral("yyyy-MM-dd"));
}

QString thumbnailUrl(const QString &url, int width, int height)
{
    if (url.isEmpty() || width <= 0 || height <= 0)
        return url;
    if (url.contains(QLatin1Char('@')))
        return url;
    if (url.endsWith(QStringLiteral(".gif"), Qt::CaseInsensitive))
        return url;
    return url + QStringLiteral("@%1w_%2h_1c.webp").arg(width).arg(height);
}

QString htmlToPlain(const QString &html)
{
    if (html.isEmpty())
        return {};
    return QTextDocumentFragment::fromHtml(html).toPlainText();
}

QString cleanTitle(const QString &html)
{
    QString title = htmlToPlain(html);
    title.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return title.trimmed();
}

} // namespace util

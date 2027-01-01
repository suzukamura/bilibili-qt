#include "BiliClient.h"

#include "Util.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMap>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QSharedPointer>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>

#include <algorithm>

namespace {

constexpr const char *kDefaultReferer = "https://www.bilibili.com/";
constexpr const char *kLoginReferer = "https://passport.bilibili.com/login";

QString jsonText(const QJsonValue &value)
{
    if (value.isString())
        return value.toString();
    if (value.isDouble()) {
        const double number = value.toDouble();
        if (qFuzzyCompare(number, qRound64(number)))
            return QString::number(qRound64(number));
        return QString::number(number);
    }
    if (value.isBool())
        return value.toBool() ? QStringLiteral("1") : QStringLiteral("0");
    return {};
}

qint64 jsonInt64(const QJsonValue &value)
{
    if (value.isDouble())
        return static_cast<qint64>(value.toDouble());
    return value.toString().toLongLong();
}

QString apiMessage(const QJsonObject &root, int code)
{
    QString message = root.value(QStringLiteral("message")).toString();
    if (message.isEmpty())
        message = root.value(QStringLiteral("msg")).toString();
    if (message.isEmpty() || message == QStringLiteral("0"))
        message = QStringLiteral("服务返回错误（code %1）").arg(code);
    return message;
}

QString keyFromUrl(const QString &url)
{
    QString name = url.section(QLatin1Char('/'), -1);
    const int dot = name.indexOf(QLatin1Char('.'));
    if (dot >= 0)
        name.truncate(dot);
    return name;
}

int durationFromText(const QString &text)
{
    int total = 0;
    const QStringList parts = text.split(QLatin1Char(':'));
    for (const QString &part : parts)
        total = total * 60 + part.toInt();
    return total;
}

QString fixPicUrl(const QString &url)
{
    if (url.startsWith(QStringLiteral("//")))
        return QStringLiteral("https:") + url;
    return url;
}

void appendUniqueUrl(QStringList &urls, const QString &url)
{
    if (!url.isEmpty() && !urls.contains(url))
        urls.append(url);
}

QString videoReferer(const QString &bvidOrAid, bool isAid = false)
{
    if (isAid)
        return QStringLiteral("https://www.bilibili.com/video/av%1/").arg(bvidOrAid);
    return QStringLiteral("https://www.bilibili.com/video/%1/").arg(bvidOrAid);
}

QByteArray buildForm(const QList<QPair<QString, QString>> &parameters)
{
    QByteArray body;
    for (const QPair<QString, QString> &parameter : parameters) {
        if (!body.isEmpty())
            body.append('&');
        body.append(QUrl::toPercentEncoding(parameter.first));
        body.append('=');
        body.append(QUrl::toPercentEncoding(parameter.second));
    }
    return body;
}

struct ProtoField
{
    int number = 0;
    int wireType = 0;
    quint64 varint = 0;
    QByteArray bytes;
};

bool readProtoVarint(const QByteArray &data, int &position, quint64 &value)
{
    value = 0;
    int shift = 0;
    while (position < data.size() && shift < 70) {
        const quint8 byte = static_cast<quint8>(data.at(position++));
        value |= static_cast<quint64>(byte & 0x7f) << shift;
        if ((byte & 0x80) == 0)
            return true;
        shift += 7;
    }
    return false;
}

QList<ProtoField> readProtoFields(const QByteArray &data)
{
    QList<ProtoField> result;
    int position = 0;
    while (position < data.size()) {
        quint64 tag = 0;
        if (!readProtoVarint(data, position, tag))
            break;
        ProtoField field;
        field.number = static_cast<int>(tag >> 3);
        field.wireType = static_cast<int>(tag & 0x7);
        if (field.number <= 0)
            break;

        if (field.wireType == 0) {
            if (!readProtoVarint(data, position, field.varint))
                break;
        } else if (field.wireType == 2) {
            quint64 length = 0;
            if (!readProtoVarint(data, position, length) || length > quint64(data.size() - position))
                break;
            field.bytes = data.mid(position, static_cast<int>(length));
            position += static_cast<int>(length);
        } else if (field.wireType == 1) {
            if (position + 8 > data.size())
                break;
            position += 8;
        } else if (field.wireType == 5) {
            if (position + 4 > data.size())
                break;
            position += 4;
        } else {
            break;
        }
        result.append(field);
    }
    return result;
}

QList<DanmakuItem> parseDanmakuSegment(const QByteArray &data)
{
    QList<DanmakuItem> items;
    for (const ProtoField &field : readProtoFields(data)) {
        if (field.number != 1 || field.wireType != 2)
            continue;

        DanmakuItem item;
        QByteArray text;
        bool hasProgress = false;
        for (const ProtoField &entry : readProtoFields(field.bytes)) {
            switch (entry.number) {
            case 2:
                item.time = static_cast<double>(entry.varint) / 1000.0;
                hasProgress = true;
                break;
            case 3:
                item.mode = static_cast<int>(entry.varint);
                break;
            case 4:
                item.fontSize = static_cast<int>(entry.varint);
                break;
            case 5:
                item.color = static_cast<quint32>(entry.varint);
                break;
            case 7:
                text = entry.bytes;
                break;
            default:
                break;
            }
        }
        if (!hasProgress || text.isEmpty())
            continue;
        item.text = QString::fromUtf8(text);
        items.append(item);
    }
    return items;
}

CommentItem parseCommentItem(const QJsonObject &object)
{
    CommentItem item;
    item.rpid = jsonText(object.value(QStringLiteral("rpid")));
    item.root = jsonText(object.value(QStringLiteral("root")));
    item.parent = jsonText(object.value(QStringLiteral("parent")));
    item.mid = jsonText(object.value(QStringLiteral("mid")));
    item.likeCount = jsonInt64(object.value(QStringLiteral("like")));
    item.replyCount = object.value(QStringLiteral("rcount")).toInt();
    item.ctime = jsonInt64(object.value(QStringLiteral("ctime")));
    item.action = object.value(QStringLiteral("action")).toInt();

    const QJsonObject member = object.value(QStringLiteral("member")).toObject();
    item.userName = member.value(QStringLiteral("uname")).toString();
    item.avatar = fixPicUrl(member.value(QStringLiteral("avatar")).toString());
    if (item.mid.isEmpty())
        item.mid = jsonText(member.value(QStringLiteral("mid")));

    const QJsonObject content = object.value(QStringLiteral("content")).toObject();
    item.message = content.value(QStringLiteral("message")).toString();
    const QJsonObject replyControl = object.value(QStringLiteral("reply_control")).toObject();
    item.timeText = replyControl.value(QStringLiteral("time_desc")).toString();
    if (item.timeText.isEmpty() && item.ctime > 0)
        item.timeText = util::formatDate(item.ctime);

    const QJsonArray replies = object.value(QStringLiteral("replies")).toArray();
    for (const QJsonValue &reply : replies)
        item.replies.append(parseCommentItem(reply.toObject()));
    return item;
}


struct ParsedDynamicPart
{
    QString authorName;
    QString authorFace;
    QString authorMid;
    qint64 pubTs = 0;
    QString pubTimeText;
    QString text;
    QList<DynamicImage> images;
    QString videoBvid;
    QString videoTitle;
    QString videoCover;
    QString videoDuration;
    QString videoStat;
    int likeCount = 0;
    int commentCount = 0;
    int forwardCount = 0;
};

ParsedDynamicPart parseDynamicPart(const QJsonObject &modules)
{
    ParsedDynamicPart part;
    const QJsonObject author = modules.value(QStringLiteral("module_author")).toObject();
    part.authorName = author.value(QStringLiteral("name")).toString();
    part.authorFace = fixPicUrl(author.value(QStringLiteral("face")).toString());
    part.authorMid = jsonText(author.value(QStringLiteral("mid")));
    part.pubTs = jsonInt64(author.value(QStringLiteral("pub_ts")));
    part.pubTimeText = author.value(QStringLiteral("pub_time")).toString();
    if (part.pubTimeText.isEmpty() && part.pubTs > 0)
        part.pubTimeText = util::formatDate(part.pubTs);

    const QJsonObject dynamic = modules.value(QStringLiteral("module_dynamic")).toObject();
    part.text = dynamic.value(QStringLiteral("desc"))
                    .toObject()
                    .value(QStringLiteral("text"))
                    .toString();

    const QJsonObject major = dynamic.value(QStringLiteral("major")).toObject();
    const QJsonObject archive = major.value(QStringLiteral("archive")).toObject();
    if (!archive.isEmpty()) {
        part.videoBvid = archive.value(QStringLiteral("bvid")).toString();
        part.videoTitle = util::cleanTitle(archive.value(QStringLiteral("title")).toString());
        part.videoCover = fixPicUrl(archive.value(QStringLiteral("cover")).toString());
        part.videoDuration = archive.value(QStringLiteral("duration_text")).toString();
        const QJsonObject stat = archive.value(QStringLiteral("stat")).toObject();
        QStringList meta;
        if (!stat.value(QStringLiteral("play")).toString().isEmpty()) {
            meta.append(QStringLiteral("%1播放")
                            .arg(stat.value(QStringLiteral("play")).toString()));
        }
        if (!stat.value(QStringLiteral("danmaku")).toString().isEmpty()) {
            meta.append(QStringLiteral("%1弹幕")
                            .arg(stat.value(QStringLiteral("danmaku")).toString()));
        }
        part.videoStat = meta.join(QStringLiteral(" · "));
    }

    auto appendImage = [&part](const QString &url, int width, int height) {
        const QString fixed = fixPicUrl(url);
        if (fixed.isEmpty())
            return;
        for (const DynamicImage &existing : part.images) {
            if (existing.url == fixed)
                return;
        }
        DynamicImage image;
        image.url = fixed;
        image.width = width;
        image.height = height;
        part.images.append(image);
    };

    const QJsonObject draw = major.value(QStringLiteral("draw")).toObject();
    for (const QJsonValue &value : draw.value(QStringLiteral("items")).toArray()) {
        const QJsonObject object = value.toObject();
        appendImage(object.value(QStringLiteral("src")).toString(),
                    jsonText(object.value(QStringLiteral("width"))).toInt(),
                    jsonText(object.value(QStringLiteral("height"))).toInt());
    }

    const QJsonObject opus = major.value(QStringLiteral("opus")).toObject();
    if (part.text.isEmpty()) {
        part.text = opus.value(QStringLiteral("summary"))
                        .toObject()
                        .value(QStringLiteral("text"))
                        .toString();
    }
    for (const QJsonValue &value : opus.value(QStringLiteral("pics")).toArray()) {
        const QJsonObject object = value.toObject();
        appendImage(object.value(QStringLiteral("url")).toString(),
                    object.value(QStringLiteral("width")).toInt(),
                    object.value(QStringLiteral("height")).toInt());
    }

    const QJsonObject stat = modules.value(QStringLiteral("module_stat")).toObject();
    part.likeCount =
        stat.value(QStringLiteral("like")).toObject().value(QStringLiteral("count")).toInt();
    part.commentCount =
        stat.value(QStringLiteral("comment")).toObject().value(QStringLiteral("count")).toInt();
    part.forwardCount =
        stat.value(QStringLiteral("forward")).toObject().value(QStringLiteral("count")).toInt();
    return part;
}

DynamicItem parseDynamicItem(const QJsonObject &object)
{
    DynamicItem item;
    item.id = object.value(QStringLiteral("id_str")).toString();
    item.type = object.value(QStringLiteral("type")).toString();

    const ParsedDynamicPart part =
        parseDynamicPart(object.value(QStringLiteral("modules")).toObject());
    item.authorName = part.authorName;
    item.authorFace = part.authorFace;
    item.authorMid = part.authorMid;
    item.pubTs = part.pubTs;
    item.pubTimeText = part.pubTimeText;
    item.text = part.text;
    item.images = part.images;
    item.videoBvid = part.videoBvid;
    item.videoTitle = part.videoTitle;
    item.videoCover = part.videoCover;
    item.videoDuration = part.videoDuration;
    item.videoStat = part.videoStat;
    item.likeCount = part.likeCount;
    item.commentCount = part.commentCount;
    item.forwardCount = part.forwardCount;

    const QJsonObject orig = object.value(QStringLiteral("orig")).toObject();
    if (!orig.isEmpty()) {
        item.hasOrig = true;
        const ParsedDynamicPart origPart =
            parseDynamicPart(orig.value(QStringLiteral("modules")).toObject());
        item.origAuthorName = origPart.authorName;
        item.origAuthorFace = origPart.authorFace;
        item.origText = origPart.text;
        item.origImages = origPart.images;
        item.origVideoBvid = origPart.videoBvid;
        item.origVideoTitle = origPart.videoTitle;
        item.origVideoCover = origPart.videoCover;
        item.origVideoDuration = origPart.videoDuration;
        item.origVideoStat = origPart.videoStat;
        item.origLikeCount = origPart.likeCount;
        item.origCommentCount = origPart.commentCount;
        item.origForwardCount = origPart.forwardCount;
    }
    return item;
}

DynamicPage parseDynamicPage(const QJsonObject &data)
{
    DynamicPage page;
    const QJsonArray items = data.value(QStringLiteral("items")).toArray();
    page.items.reserve(items.size());
    for (const QJsonValue &value : items)
        page.items.append(parseDynamicItem(value.toObject()));
    page.offset = jsonText(data.value(QStringLiteral("offset")));
    page.hasMore = data.value(QStringLiteral("has_more")).toBool();
    page.total = data.value(QStringLiteral("total")).toInt();
    return page;
}

QString fixSpaceBanner(const QString &url)
{
    if (url.isEmpty())
        return {};
    if (url.startsWith(QStringLiteral("//")))
        return QStringLiteral("https:") + url;
    if (url.startsWith(QStringLiteral("http")))
        return url;
    return QStringLiteral("https://i0.hdslb.com/") + url;
}

} // namespace

PersistentCookieJar::PersistentCookieJar(QObject *parent)
    : QNetworkCookieJar(parent)
{
}

QList<QNetworkCookie> PersistentCookieJar::storedCookies() const
{
    return allCookies();
}

void PersistentCookieJar::replaceCookies(const QList<QNetworkCookie> &cookies)
{
    setAllCookies(cookies);
}

void PersistentCookieJar::clearCookies()
{
    setAllCookies({});
}

void PersistentCookieJar::addCookie(const QNetworkCookie &cookie)
{
    insertCookie(cookie);
}

BiliClient::BiliClient(QObject *parent)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
    , m_cookieJar(new PersistentCookieJar(this))
{
    m_manager->setCookieJar(m_cookieJar);
    loadCookies();
}

BiliClient::~BiliClient()
{
    persistCookies();
}

QString BiliClient::userAgent()
{
    return QStringLiteral(
        "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "
        "Chrome/131.0.0.0 Safari/537.36");
}

QString BiliClient::cookieValue(const QString &name) const
{
    const QByteArray wanted = name.toUtf8();
    for (const QNetworkCookie &cookie : m_cookieJar->storedCookies()) {
        if (cookie.name() == wanted)
            return QString::fromUtf8(cookie.value());
    }
    return {};
}

QString BiliClient::csrfToken() const
{
    return cookieValue(QStringLiteral("bili_jct"));
}

void BiliClient::setCookieValue(const QString &name, const QString &value)
{
    if (name.isEmpty() || value.isEmpty())
        return;
    QNetworkCookie cookie(name.toUtf8(), value.toUtf8());
    cookie.setDomain(QStringLiteral(".bilibili.com"));
    cookie.setPath(QStringLiteral("/"));
    cookie.setExpirationDate(QDateTime::currentDateTime().addYears(1));
    m_cookieJar->addCookie(cookie);
}

void BiliClient::ensureBuvid(const std::function<void(bool)> &callback)
{
    if (!cookieValue(QStringLiteral("buvid3")).isEmpty()) {
        callback(true);
        return;
    }

    m_buvidWaiters.append(callback);
    if (m_buvidFetching)
        return;
    m_buvidFetching = true;

    const QUrl url(QStringLiteral("https://api.bilibili.com/x/frontend/finger/spi"));
    getJson(url, QString::fromLatin1(kDefaultReferer),
            [this](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    finishBuvid(false);
                    return;
                }
                const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                const QString buvid3 = data.value(QStringLiteral("b_3")).toString();
                const QString buvid4 = data.value(QStringLiteral("b_4")).toString();
                if (buvid3.isEmpty()) {
                    finishBuvid(false);
                    return;
                }
                setCookieValue(QStringLiteral("buvid3"), buvid3);
                setCookieValue(QStringLiteral("buvid4"), buvid4);
                persistCookies();
                finishBuvid(true);
            });
}

void BiliClient::finishBuvid(bool ok)
{
    m_buvidFetching = false;
    const QList<std::function<void(bool)>> waiters = m_buvidWaiters;
    m_buvidWaiters.clear();
    for (const std::function<void(bool)> &waiter : waiters) {
        if (waiter)
            waiter(ok);
    }
}

void BiliClient::loadCookies()
{
    QSettings settings;
    const QStringList stored = settings.value(QStringLiteral("cookies")).toStringList();
    QList<QNetworkCookie> cookies;
    for (const QString &encoded : stored) {
        const QByteArray raw = QByteArray::fromBase64(encoded.toLatin1());
        const QList<QNetworkCookie> parsed = QNetworkCookie::parseCookies(raw);
        cookies.append(parsed);
    }
    m_cookieJar->replaceCookies(cookies);
}

void BiliClient::persistCookies()
{
    QStringList stored;
    for (const QNetworkCookie &cookie : m_cookieJar->storedCookies()) {
        const QByteArray raw = cookie.toRawForm(QNetworkCookie::Full);
        stored.append(QString::fromLatin1(raw.toBase64()));
    }

    QSettings settings;
    if (stored.isEmpty())
        settings.remove(QStringLiteral("cookies"));
    else
        settings.setValue(QStringLiteral("cookies"), stored);
    settings.sync();
}

void BiliClient::logout()
{
    m_cookieJar->clearCookies();
    QSettings settings;
    settings.remove(QStringLiteral("cookies"));
    settings.sync();
}

QNetworkRequest BiliClient::makeRequest(const QUrl &url, const QString &referer, bool json) const
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", userAgent().toUtf8());
    request.setRawHeader("Referer", referer.toUtf8());
    request.setRawHeader("Accept", json ? "application/json, text/plain, */*"
                                        : "text/xml, application/xml, */*");
    request.setRawHeader("Accept-Language", "zh-CN,zh;q=0.9,en;q=0.6");
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    return request;
}

void BiliClient::consumeJsonReply(QNetworkReply *reply, const JsonCallback &callback)
{
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkMessage = reply->errorString();
    reply->deleteLater();

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (!document.isObject()) {
        if (networkError != QNetworkReply::NoError) {
            callback({}, QStringLiteral("网络请求失败：%1").arg(networkMessage));
        } else {
            callback({}, QStringLiteral("服务器返回的数据无法解析"));
        }
        return;
    }

    const QJsonObject root = document.object();
    if (networkError != QNetworkReply::NoError && !root.contains(QStringLiteral("code"))) {
        callback({}, QStringLiteral("网络请求失败：%1").arg(networkMessage));
        return;
    }
    callback(root, {});
}

void BiliClient::getJson(const QUrl &url, const QString &referer, const JsonCallback &callback)
{
    QNetworkReply *reply = m_manager->get(makeRequest(url, referer));
    QTimer::singleShot(20000, reply, [reply]() {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, callback]() { consumeJsonReply(reply, callback); });
}

void BiliClient::postForm(const QUrl &url, const QByteArray &body, const QString &referer,
                          const JsonCallback &callback)
{
    QNetworkRequest request = makeRequest(url, referer);
    request.setRawHeader("Origin", "https://www.bilibili.com");
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));
    QNetworkReply *reply = m_manager->post(request, body);
    QTimer::singleShot(20000, reply, [reply]() {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, callback]() { consumeJsonReply(reply, callback); });
}

void BiliClient::getRaw(const QUrl &url, const QString &referer,
                        std::function<void(const QByteArray &, const QString &)> callback)
{
    QNetworkReply *reply = m_manager->get(makeRequest(url, referer, false));
    QTimer::singleShot(20000, reply, [reply]() {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        const QByteArray body = reply->readAll();
        const QNetworkReply::NetworkError networkError = reply->error();
        const QString networkMessage = reply->errorString();
        reply->deleteLater();
        if (networkError != QNetworkReply::NoError && body.isEmpty()) {
            callback({}, QStringLiteral("网络请求失败：%1").arg(networkMessage));
            return;
        }
        callback(body, {});
    });
}

bool BiliClient::applyWbiKeys(const QJsonObject &root)
{
    const QJsonObject data = root.value(QStringLiteral("data")).toObject();
    const QJsonObject wbi = data.value(QStringLiteral("wbi_img")).toObject();
    const QString img = keyFromUrl(wbi.value(QStringLiteral("img_url")).toString());
    const QString sub = keyFromUrl(wbi.value(QStringLiteral("sub_url")).toString());
    if (img.isEmpty() || sub.isEmpty())
        return false;

    m_imgKey = img;
    m_subKey = sub;
    return (m_imgKey.size() + m_subKey.size()) >= 64;
}

void BiliClient::clearWbiKeys()
{
    m_imgKey.clear();
    m_subKey.clear();
}

void BiliClient::ensureWbi(const std::function<void(bool)> &callback)
{
    if ((m_imgKey.size() + m_subKey.size()) >= 64) {
        callback(true);
        return;
    }

    const QUrl url(QStringLiteral("https://api.bilibili.com/x/web-interface/nav"));
    getJson(url, QString::fromLatin1(kDefaultReferer),
            [this, callback](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback(false);
                    return;
                }
                callback(applyWbiKeys(root));
            });
}

QByteArray BiliClient::signWbi(const QList<QPair<QString, QString>> &parameters) const
{
    static const int mixinTable[] = {
        46, 47, 18, 2,  53, 8,  23, 32, 15, 50, 10, 31, 58, 3,  45, 35,
        27, 43, 5,  49, 33, 9,  42, 19, 29, 28, 14, 39, 12, 38, 41, 13,
        37, 48, 7,  16, 24, 55, 40, 61, 26, 17, 0,  1,  60, 51, 30, 4,
        22, 25, 54, 21, 56, 59, 6,  63, 57, 62, 11, 36, 20, 34, 44, 52
    };

    const QString rawKeys = m_imgKey + m_subKey;
    if (rawKeys.size() < 64)
        return {};

    QString mixinKey;
    mixinKey.reserve(32);
    for (int index : mixinTable)
        mixinKey.append(rawKeys.at(index));
    mixinKey.truncate(32);

    QMap<QString, QString> sorted;
    sorted.insert(QStringLiteral("wts"), QString::number(QDateTime::currentSecsSinceEpoch()));
    for (const QPair<QString, QString> &parameter : parameters) {
        QString value = parameter.second;
        value.remove(QRegularExpression(QStringLiteral("[!'()*]")));
        sorted.insert(parameter.first, value);
    }

    QByteArray query;
    for (auto it = sorted.cbegin(); it != sorted.cend(); ++it) {
        if (!query.isEmpty())
            query.append('&');
        query.append(QUrl::toPercentEncoding(it.key()));
        query.append('=');
        query.append(QUrl::toPercentEncoding(it.value()));
    }

    const QByteArray signature =
        QCryptographicHash::hash(query + mixinKey.toUtf8(), QCryptographicHash::Md5).toHex();
    query.append("&w_rid=");
    query.append(signature);
    return query;
}

void BiliClient::refreshAccount(const AccountCallback &callback)
{
    const QUrl url(QStringLiteral("https://api.bilibili.com/x/web-interface/nav"));
    getJson(url, QString::fromLatin1(kDefaultReferer),
            [this, callback](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback({}, error);
                    return;
                }

                applyWbiKeys(root);
                const int code = root.value(QStringLiteral("code")).toInt();

                AccountInfo account;
                const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                account.loggedIn = data.value(QStringLiteral("isLogin")).toBool();
                if (code == -101)
                    account.loggedIn = false;
                account.uname = data.value(QStringLiteral("uname")).toString();
                account.mid = jsonText(data.value(QStringLiteral("mid")));
                account.face = data.value(QStringLiteral("face")).toString();
                account.vipType = data.value(QStringLiteral("vipStatus")).toInt();

                if (code != 0 && code != -101) {
                    callback(account, apiMessage(root, code));
                    return;
                }
                callback(account, {});
            });
}

void BiliClient::loadRecommend(int index, const VideosCallback &callback)
{
    loadRecommendImpl(qMax(1, index), callback, true);
}

void BiliClient::loadRecommendImpl(int index, const VideosCallback &callback, bool allowRetry)
{
    ensureWbi([this, index, callback, allowRetry](bool ok) {
        if (!ok) {
            callback({}, QStringLiteral("获取推荐签名失败，请检查网络后重试"));
            return;
        }

        const QList<QPair<QString, QString>> parameters = {
            {QStringLiteral("web_location"), QStringLiteral("1430650")},
            {QStringLiteral("y_num"), QStringLiteral("4")},
            {QStringLiteral("fresh_type"), QStringLiteral("4")},
            {QStringLiteral("feed_version"), QStringLiteral("V8")},
            {QStringLiteral("fresh_idx"), QString::number(index)},
            {QStringLiteral("fresh_idx_1h"), QString::number(index)},
            {QStringLiteral("fetch_row"), QString::number(index)},
            {QStringLiteral("brush"), QStringLiteral("0")},
            {QStringLiteral("homepage_ver"), QStringLiteral("1")},
            {QStringLiteral("ps"), QStringLiteral("12")},
            {QStringLiteral("last_y_num"), QStringLiteral("5")},
            {QStringLiteral("screen"), QStringLiteral("1920-969")},
            {QStringLiteral("seo_info"), QString()},
            {QStringLiteral("last_showlist"), QString()},
            {QStringLiteral("uniq_id"), QString()},
            {QStringLiteral("spmid"), QStringLiteral("333.1007")},
            {QStringLiteral("from_spmid"), QString()},
            {QStringLiteral("plat"), QStringLiteral("1")},
            {QStringLiteral("oversea"), QStringLiteral("0")}
        };
        const QByteArray query = signWbi(parameters);
        if (query.isEmpty()) {
            callback({}, QStringLiteral("推荐签名生成失败"));
            return;
        }

        const QUrl url = QUrl::fromEncoded(
            QByteArray("https://api.bilibili.com/x/web-interface/wbi/index/top/feed/rcmd?") + query,
            QUrl::StrictMode);
        getJson(url, QString::fromLatin1(kDefaultReferer),
                [this, index, callback, allowRetry](const QJsonObject &root,
                                                    const QString &error) {
                    if (!error.isEmpty()) {
                        callback({}, error);
                        return;
                    }

                    const int code = root.value(QStringLiteral("code")).toInt();
                    if (code == -352 && allowRetry) {
                        clearWbiKeys();
                        loadRecommendImpl(index, callback, false);
                        return;
                    }
                    if (code != 0) {
                        callback({}, QStringLiteral("加载推荐失败：%1").arg(apiMessage(root, code)));
                        return;
                    }

                    const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                    const QJsonArray items = data.value(QStringLiteral("item")).toArray();
                    QList<VideoItem> videos;
                    videos.reserve(items.size());

                    for (const QJsonValue &value : items) {
                        const QJsonObject object = value.toObject();
                        // 只保留普通视频；广告、番剧、直播等走不同接口或不同播放逻辑。
                        const QString gotoType = object.value(QStringLiteral("goto")).toString();
                        if (!gotoType.isEmpty() && gotoType != QStringLiteral("av"))
                            continue;
                        if (object.value(QStringLiteral("is_ad")).toBool()
                            || object.contains(QStringLiteral("ad_info")))
                            continue;

                        VideoItem video;
                        video.bvid = object.value(QStringLiteral("bvid")).toString();
                        if (video.bvid.isEmpty())
                            continue;
                        video.aid = jsonText(object.value(QStringLiteral("id")));
                        video.cid = jsonText(object.value(QStringLiteral("cid")));
                        video.title =
                            util::cleanTitle(object.value(QStringLiteral("title")).toString());
                        video.pic = fixPicUrl(object.value(QStringLiteral("pic")).toString());
                        const QJsonObject owner = object.value(QStringLiteral("owner")).toObject();
                        video.author = owner.value(QStringLiteral("name")).toString();
                        video.authorFace =
                            fixPicUrl(owner.value(QStringLiteral("face")).toString());
                        video.durationSecs = object.value(QStringLiteral("duration")).toInt();
                        video.durationText = util::formatDuration(video.durationSecs);
                        const QJsonObject stat = object.value(QStringLiteral("stat")).toObject();
                        video.views = jsonInt64(stat.value(QStringLiteral("view")));
                        video.danmaku = jsonInt64(stat.value(QStringLiteral("danmaku")));
                        video.pubdate = jsonInt64(object.value(QStringLiteral("pubdate")));
                        videos.append(video);
                    }

                    callback(videos, {});
                });
    });
}

void BiliClient::searchVideos(const QString &keyword, int page, const VideosCallback &callback,
                               int region)
{
    searchVideosImpl(keyword, page, callback, region, true);
}

void BiliClient::searchVideosImpl(const QString &keyword, int page, const VideosCallback &callback,
                                  int region, bool allowRetry)
{
    ensureWbi([this, keyword, page, callback, region, allowRetry](bool ok) {
        if (!ok) {
            callback({}, QStringLiteral("获取搜索签名失败，请检查网络后重试"));
            return;
        }

        QList<QPair<QString, QString>> parameters = {
            {QStringLiteral("search_type"), QStringLiteral("video")},
            {QStringLiteral("keyword"), keyword},
            {QStringLiteral("page"), QString::number(page)},
            {QStringLiteral("page_size"), QStringLiteral("20")}
        };
        if (region > 0)
            parameters.append({QStringLiteral("tids"), QString::number(region)});
        const QByteArray query = signWbi(parameters);
        if (query.isEmpty()) {
            callback({}, QStringLiteral("搜索签名生成失败"));
            return;
        }

        const QUrl url = QUrl::fromEncoded(
            QByteArray("https://api.bilibili.com/x/web-interface/wbi/search/type?") + query,
            QUrl::StrictMode);
        getJson(url, QString::fromLatin1(kDefaultReferer),
                [this, keyword, page, callback, region, allowRetry](const QJsonObject &root,
                                                                    const QString &error) {
                    if (!error.isEmpty()) {
                        callback({}, error);
                        return;
                    }

                    const int code = root.value(QStringLiteral("code")).toInt();
                    if (code == -352 && allowRetry) {
                        clearWbiKeys();
                        searchVideosImpl(keyword, page, callback, region, false);
                        return;
                    }
                    if (code != 0) {
                        callback({}, QStringLiteral("搜索失败：%1").arg(apiMessage(root, code)));
                        return;
                    }

                    const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                    const QJsonArray results = data.value(QStringLiteral("result")).toArray();
                    QList<VideoItem> videos;
                    videos.reserve(results.size());

                    for (const QJsonValue &value : results) {
                        const QJsonObject object = value.toObject();
                        VideoItem video;
                        video.bvid = object.value(QStringLiteral("bvid")).toString();
                        if (video.bvid.isEmpty())
                            continue;
                        video.aid = jsonText(object.value(QStringLiteral("aid")));
                        video.title =
                            util::cleanTitle(object.value(QStringLiteral("title")).toString());
                        video.author = object.value(QStringLiteral("author")).toString();
                        video.pic =
                            fixPicUrl(object.value(QStringLiteral("pic")).toString());
                        video.durationText =
                            object.value(QStringLiteral("duration")).toString();
                        video.durationSecs = durationFromText(video.durationText);
                        video.views = jsonInt64(object.value(QStringLiteral("play")));
                        video.danmaku = jsonInt64(object.value(QStringLiteral("danmaku")));
                        if (video.danmaku == 0) {
                            video.danmaku =
                                jsonInt64(object.value(QStringLiteral("video_review")));
                        }
                        video.pubdate = jsonInt64(object.value(QStringLiteral("pubdate")));
                        video.desc =
                            util::htmlToPlain(object.value(QStringLiteral("description")).toString());
                        videos.append(video);
                    }

                    callback(videos, {});
                });
    });
}

void BiliClient::loadPopular(int page, const VideosCallback &callback)
{
    QUrl url(QStringLiteral("https://api.bilibili.com/x/web-interface/popular"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("pn"), QString::number(qMax(1, page)));
    query.addQueryItem(QStringLiteral("ps"), QStringLiteral("20"));
    url.setQuery(query);

    getJson(url, QString::fromLatin1(kDefaultReferer),
            [callback](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback({}, error);
                    return;
                }

                const int code = root.value(QStringLiteral("code")).toInt();
                if (code != 0) {
                    callback({}, QStringLiteral("加载热门失败：%1").arg(apiMessage(root, code)));
                    return;
                }

                const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                const QJsonArray list = data.value(QStringLiteral("list")).toArray();
                QList<VideoItem> videos;
                videos.reserve(list.size());

                for (const QJsonValue &value : list) {
                    const QJsonObject object = value.toObject();
                    // 番剧、课程等 OGV 内容走另一套播放接口，基础版暂不收录。
                    if (!object.value(QStringLiteral("redirect_url")).toString().isEmpty())
                        continue;
                    if (object.value(QStringLiteral("is_ogv")).toBool())
                        continue;

                    VideoItem video;
                    video.bvid = object.value(QStringLiteral("bvid")).toString();
                    video.aid = jsonText(object.value(QStringLiteral("aid")));
                    video.cid = jsonText(object.value(QStringLiteral("cid")));
                    if (video.bvid.isEmpty())
                        continue;
                    video.title =
                        util::cleanTitle(object.value(QStringLiteral("title")).toString());
                    video.pic = fixPicUrl(object.value(QStringLiteral("pic")).toString());
                    const QJsonObject owner = object.value(QStringLiteral("owner")).toObject();
                    video.author = owner.value(QStringLiteral("name")).toString();
                    video.authorFace =
                        fixPicUrl(owner.value(QStringLiteral("face")).toString());
                    video.durationSecs = object.value(QStringLiteral("duration")).toInt();
                    video.durationText = util::formatDuration(video.durationSecs);
                    const QJsonObject stat = object.value(QStringLiteral("stat")).toObject();
                    video.views = jsonInt64(stat.value(QStringLiteral("view")));
                    video.danmaku = jsonInt64(stat.value(QStringLiteral("danmaku")));
                    video.pubdate = jsonInt64(object.value(QStringLiteral("pubdate")));
                    video.desc = object.value(QStringLiteral("desc")).toString();
                    videos.append(video);
                }

                callback(videos, {});
            });
}

void BiliClient::loadVideoDetail(const QString &bvid, const DetailCallback &callback)
{
    QUrl url(QStringLiteral("https://api.bilibili.com/x/web-interface/view"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("bvid"), bvid);
    url.setQuery(query);

    getJson(url, QStringLiteral("https://www.bilibili.com/video/%1/").arg(bvid),
            [callback](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback({}, error);
                    return;
                }

                const int code = root.value(QStringLiteral("code")).toInt();
                if (code != 0) {
                    callback({}, QStringLiteral("加载视频信息失败：%1").arg(apiMessage(root, code)));
                    return;
                }

                const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                VideoDetail detail;
                detail.video.bvid = data.value(QStringLiteral("bvid")).toString();
                detail.video.aid = jsonText(data.value(QStringLiteral("aid")));
                detail.video.cid = jsonText(data.value(QStringLiteral("cid")));
                detail.video.title =
                    util::cleanTitle(data.value(QStringLiteral("title")).toString());
                detail.video.pic = fixPicUrl(data.value(QStringLiteral("pic")).toString());
                detail.video.durationSecs = data.value(QStringLiteral("duration")).toInt();
                detail.video.durationText = util::formatDuration(detail.video.durationSecs);
                detail.video.desc = data.value(QStringLiteral("desc")).toString();
                detail.desc = detail.video.desc;
                detail.video.pubdate = jsonInt64(data.value(QStringLiteral("pubdate")));

                const QJsonObject owner = data.value(QStringLiteral("owner")).toObject();
                detail.video.author = owner.value(QStringLiteral("name")).toString();
                detail.video.authorFace =
                    fixPicUrl(owner.value(QStringLiteral("face")).toString());
                const QJsonObject stat = data.value(QStringLiteral("stat")).toObject();
                detail.views = jsonInt64(stat.value(QStringLiteral("view")));
                detail.danmaku = jsonInt64(stat.value(QStringLiteral("danmaku")));
                detail.video.views = detail.views;
                detail.video.danmaku = detail.danmaku;
                detail.likeCount = jsonInt64(stat.value(QStringLiteral("like")));
                detail.coinCount = jsonInt64(stat.value(QStringLiteral("coin")));
                detail.favoriteCount = jsonInt64(stat.value(QStringLiteral("favorite")));
                const QJsonObject reqUser = data.value(QStringLiteral("req_user")).toObject();
                detail.liked = reqUser.value(QStringLiteral("like")).toInt();
                detail.coined = reqUser.value(QStringLiteral("coin")).toInt();
                detail.favorited = reqUser.value(QStringLiteral("favorite")).toInt();
                detail.durationSecs = detail.video.durationSecs;

                const QJsonArray pages = data.value(QStringLiteral("pages")).toArray();
                for (const QJsonValue &value : pages) {
                    const QJsonObject pageObject = value.toObject();
                    VideoPage page;
                    page.cid = jsonText(pageObject.value(QStringLiteral("cid")));
                    page.part = util::cleanTitle(pageObject.value(QStringLiteral("part")).toString());
                    page.duration = pageObject.value(QStringLiteral("duration")).toInt();
                    if (!page.cid.isEmpty())
                        detail.pages.append(page);
                }
                if (detail.pages.isEmpty()) {
                    VideoPage page;
                    page.cid = detail.video.cid;
                    page.part = detail.video.title;
                    page.duration = detail.video.durationSecs;
                    detail.pages.append(page);
                }

                callback(detail, {});
            });
}

void BiliClient::loadPlayInfo(const QString &bvid, const QString &cid, int qn, bool useDash,
                              const PlayCallback &callback)
{
    loadPlayInfoImpl(bvid, cid, qn, useDash, true, callback);
}

void BiliClient::loadPlayInfoImpl(const QString &bvid, const QString &cid, int qn, bool useDash,
                                  bool allowFallback, const PlayCallback &callback)
{
    QUrl url(QStringLiteral("https://api.bilibili.com/x/player/playurl"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("bvid"), bvid);
    query.addQueryItem(QStringLiteral("cid"), cid);
    query.addQueryItem(QStringLiteral("qn"), QString::number(qMax(1, qn)));
    query.addQueryItem(QStringLiteral("type"), QString());
    query.addQueryItem(QStringLiteral("otype"), QStringLiteral("json"));
    query.addQueryItem(QStringLiteral("fnval"), useDash ? QStringLiteral("4048")
                                                         : QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("fnver"), QStringLiteral("0"));
    query.addQueryItem(QStringLiteral("fourk"), QStringLiteral("1"));
    url.setQuery(query);

    const QString referer = videoReferer(bvid);
    getJson(url, referer,
            [this, bvid, cid, qn, useDash, allowFallback, callback](
                const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback({}, error);
                    return;
                }

                const int code = root.value(QStringLiteral("code")).toInt();
                if (code != 0) {
                    if (allowFallback && useDash) {
                        loadPlayInfoImpl(bvid, cid, qn, false, false, callback);
                        return;
                    }
                    callback({}, QStringLiteral("获取播放地址失败：%1").arg(apiMessage(root, code)));
                    return;
                }

                const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                PlayInfo info;
                info.quality = data.value(QStringLiteral("quality")).toInt();
                info.format = data.value(QStringLiteral("format")).toString();

                const QJsonArray acceptQuality =
                    data.value(QStringLiteral("accept_quality")).toArray();
                const QJsonArray acceptDescription =
                    data.value(QStringLiteral("accept_description")).toArray();
                const int qualityCount = qMin(acceptQuality.size(), acceptDescription.size());
                for (int i = 0; i < qualityCount; ++i) {
                    info.qualities.append({acceptQuality.at(i).toInt(),
                                           acceptDescription.at(i).toString()});
                }

                if (useDash) {
                    const QJsonObject dash = data.value(QStringLiteral("dash")).toObject();
                    const QJsonArray videos = dash.value(QStringLiteral("video")).toArray();
                    const QJsonArray audios = dash.value(QStringLiteral("audio")).toArray();
                    if (videos.isEmpty() || audios.isEmpty()) {
                        if (allowFallback)
                            loadPlayInfoImpl(bvid, cid, qn, false, false, callback);
                        else
                            callback({}, QStringLiteral("没有找到可播放的 DASH 音视频流"));
                        return;
                    }

                    int desired = data.value(QStringLiteral("quality")).toInt();
                    if (desired <= 0)
                        desired = qn;
                    int highestId = 0;
                    bool hasDesired = false;
                    for (const QJsonValue &value : videos) {
                        const int id = value.toObject().value(QStringLiteral("id")).toInt();
                        highestId = qMax(highestId, id);
                        if (id == desired)
                            hasDesired = true;
                    }
                    const int targetId = hasDesired ? desired : highestId;

                    auto codecRank = [](const QString &codec) {
                        if (codec.startsWith(QStringLiteral("avc1")))
                            return 3;
                        if (codec.startsWith(QStringLiteral("hev1"))
                            || codec.startsWith(QStringLiteral("hvc1")))
                            return 2;
                        if (codec.startsWith(QStringLiteral("av01")))
                            return 1;
                        return 0;
                    };

                    QJsonObject selectedVideo;
                    QJsonObject selectedAudio;
                    int selectedVideoRank = -1;
                    int selectedAudioBandwidth = -1;
                    qint64 selectedVideoBandwidth = -1;

                    for (const QJsonValue &value : videos) {
                        const QJsonObject candidate = value.toObject();
                        if (candidate.value(QStringLiteral("id")).toInt() != targetId)
                            continue;
                        const int rank = codecRank(candidate.value(QStringLiteral("codecs")).toString());
                        const qint64 bandwidth = jsonInt64(candidate.value(QStringLiteral("bandwidth")));
                        if (rank > selectedVideoRank
                            || (rank == selectedVideoRank && bandwidth > selectedVideoBandwidth)) {
                            selectedVideo = candidate;
                            selectedVideoRank = rank;
                            selectedVideoBandwidth = bandwidth;
                        }
                    }

                    for (const QJsonValue &value : audios) {
                        const QJsonObject candidate = value.toObject();
                        const QString codec = candidate.value(QStringLiteral("codecs")).toString();
                        const int bandwidth = candidate.value(QStringLiteral("bandwidth")).toInt();
                        if (!codec.startsWith(QStringLiteral("mp4a")))
                            continue;
                        if (bandwidth > selectedAudioBandwidth) {
                            selectedAudio = candidate;
                            selectedAudioBandwidth = bandwidth;
                        }
                    }
                    if (selectedAudio.isEmpty()) {
                        for (const QJsonValue &value : audios) {
                            const QJsonObject candidate = value.toObject();
                            const int bandwidth = candidate.value(QStringLiteral("bandwidth")).toInt();
                            if (bandwidth > selectedAudioBandwidth) {
                                selectedAudio = candidate;
                                selectedAudioBandwidth = bandwidth;
                            }
                        }
                    }

                    if (selectedVideo.isEmpty() || selectedAudio.isEmpty()) {
                        if (allowFallback)
                            loadPlayInfoImpl(bvid, cid, qn, false, false, callback);
                        else
                            callback({}, QStringLiteral("没有找到可播放的 DASH 音视频流"));
                        return;
                    }

                    auto fillDashSource = [](PlaySource &target, const QJsonObject &object) {
                        appendUniqueUrl(target.urls,
                                        object.value(QStringLiteral("baseUrl")).toString());
                        appendUniqueUrl(target.urls,
                                        object.value(QStringLiteral("base_url")).toString());
                        const QJsonArray backups =
                            object.value(QStringLiteral("backupUrl")).toArray();
                        for (const QJsonValue &backup : backups)
                            appendUniqueUrl(target.urls, backup.toString());
                        const QJsonArray backupUrlSnake =
                            object.value(QStringLiteral("backup_url")).toArray();
                        for (const QJsonValue &backup : backupUrlSnake)
                            appendUniqueUrl(target.urls, backup.toString());
                    };

                    fillDashSource(info.video, selectedVideo);
                    fillDashSource(info.audio, selectedAudio);
                    info.isDash = true;
                    info.quality = targetId;
                    if (info.video.urls.isEmpty() || info.audio.urls.isEmpty()) {
                        if (allowFallback)
                            loadPlayInfoImpl(bvid, cid, qn, false, false, callback);
                        else
                            callback({}, QStringLiteral("DASH 播放地址为空"));
                        return;
                    }
                    callback(info, {});
                    return;
                }

                const QJsonArray durl = data.value(QStringLiteral("durl")).toArray();
                for (const QJsonValue &value : durl) {
                    const QJsonObject segmentObject = value.toObject();
                    PlaySource segment;
                    segment.order = segmentObject.value(QStringLiteral("order")).toInt();
                    segment.lengthMs = jsonInt64(segmentObject.value(QStringLiteral("length")));
                    segment.size = jsonInt64(segmentObject.value(QStringLiteral("size")));
                    appendUniqueUrl(segment.urls,
                                    segmentObject.value(QStringLiteral("url")).toString());
                    const QJsonArray backups =
                        segmentObject.value(QStringLiteral("backup_url")).toArray();
                    for (const QJsonValue &backup : backups)
                        appendUniqueUrl(segment.urls, backup.toString());
                    if (!segment.urls.isEmpty())
                        info.segments.append(segment);
                }

                if (info.segments.isEmpty()) {
                    callback({}, QStringLiteral("没有找到可播放的视频流"));
                    return;
                }

                callback(info, {});
            });
}

void BiliClient::generateLoginQr(const QrGenerateCallback &callback)
{
    const QUrl url =
        QUrl::fromEncoded("https://passport.bilibili.com/x/passport-login/web/qrcode/generate"
                          "?source=main-fe-header");
    getJson(url, QString::fromLatin1(kLoginReferer),
            [callback](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback({}, {}, error);
                    return;
                }

                const int code = root.value(QStringLiteral("code")).toInt();
                if (code != 0) {
                    callback({}, {}, QStringLiteral("获取登录二维码失败：%1")
                                          .arg(apiMessage(root, code)));
                    return;
                }

                const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                const QString url = data.value(QStringLiteral("url")).toString();
                const QString key = data.value(QStringLiteral("qrcode_key")).toString();
                if (url.isEmpty() || key.isEmpty()) {
                    callback({}, {}, QStringLiteral("登录二维码数据不完整"));
                    return;
                }
                callback(url, key, {});
            });
}

void BiliClient::pollLoginQr(const QString &qrcodeKey, const QrPollCallback &callback)
{
    QUrl url(QStringLiteral("https://passport.bilibili.com/x/passport-login/web/qrcode/poll"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("qrcode_key"), qrcodeKey);
    query.addQueryItem(QStringLiteral("source"), QStringLiteral("main-fe-header"));
    url.setQuery(query);

    getJson(url, QString::fromLatin1(kLoginReferer),
            [this, callback](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback(QrPollState::Error, error);
                    return;
                }

                const int topCode = root.value(QStringLiteral("code")).toInt();
                if (topCode == 86038) {
                    callback(QrPollState::Expired, QStringLiteral("二维码已失效，请刷新"));
                    return;
                }
                if (topCode != 0) {
                    callback(QrPollState::Error,
                             QStringLiteral("查询登录状态失败：%1").arg(apiMessage(root, topCode)));
                    return;
                }

                const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                const int stateCode = data.value(QStringLiteral("code")).toInt(-1);
                QString message = data.value(QStringLiteral("message")).toString();

                switch (stateCode) {
                case 0:
                    persistCookies();
                    callback(QrPollState::Success,
                             message.isEmpty() ? QStringLiteral("登录成功") : message);
                    break;
                case 86101:
                    callback(QrPollState::Waiting,
                             message.isEmpty() ? QStringLiteral("请使用哔哩哔哩手机客户端扫码")
                                               : message);
                    break;
                case 86090:
                    callback(QrPollState::Scanned,
                             message.isEmpty() ? QStringLiteral("已扫码，请在手机上确认登录")
                                               : message);
                    break;
                case 86038:
                    callback(QrPollState::Expired,
                             message.isEmpty() ? QStringLiteral("二维码已失效，请刷新") : message);
                    break;
                default:
                    callback(QrPollState::Error,
                             QStringLiteral("未知登录状态（code %1）").arg(stateCode));
                    break;
                }
            });
}

void BiliClient::likeVideo(const QString &bvid, bool like, const ActionCallback &callback)
{
    const QString csrf = csrfToken();
    if (csrf.isEmpty()) {
        callback(false, QStringLiteral("请先登录"));
        return;
    }

    ensureBuvid([this, bvid, like, csrf, callback](bool ok) {
        if (!ok) {
            callback(false, QStringLiteral("初始化网页会话失败，请稍后重试"));
            return;
        }
        const QUrl url(QStringLiteral("https://api.bilibili.com/x/web-interface/archive/like"));
        const QByteArray body = buildForm({
            {QStringLiteral("bvid"), bvid},
            {QStringLiteral("like"), like ? QStringLiteral("1") : QStringLiteral("2")},
            {QStringLiteral("csrf"), csrf}
        });
        postForm(url, body, videoReferer(bvid),
                 [callback, like](const QJsonObject &root, const QString &error) {
                     if (!error.isEmpty()) {
                         callback(false, error);
                         return;
                     }
                     const int code = root.value(QStringLiteral("code")).toInt();
                     if (code != 0 && !((like && code == 65006)
                                        || (!like && code == 65004))) {
                         callback(false, apiMessage(root, code));
                         return;
                     }
                     callback(true, like ? QStringLiteral("已点赞")
                                         : QStringLiteral("已取消点赞"));
                 });
    });
}

void BiliClient::coinVideo(const QString &bvid, int count, const ActionCallback &callback)
{
    const QString csrf = csrfToken();
    if (csrf.isEmpty()) {
        callback(false, QStringLiteral("请先登录"));
        return;
    }

    const int multiply = qBound(1, count, 2);
    ensureBuvid([this, bvid, multiply, csrf, callback](bool ok) {
        if (!ok) {
            callback(false, QStringLiteral("初始化网页会话失败，请稍后重试"));
            return;
        }
        const QUrl url(QStringLiteral("https://api.bilibili.com/x/web-interface/coin/add"));
        const QByteArray body = buildForm({
            {QStringLiteral("bvid"), bvid},
            {QStringLiteral("multiply"), QString::number(multiply)},
            {QStringLiteral("select_like"), QStringLiteral("0")},
            {QStringLiteral("csrf"), csrf}
        });
        postForm(url, body, videoReferer(bvid),
                 [callback, multiply](const QJsonObject &root, const QString &error) {
                     if (!error.isEmpty()) {
                         callback(false, error);
                         return;
                     }
                     const int code = root.value(QStringLiteral("code")).toInt();
                     if (code != 0) {
                         callback(false, apiMessage(root, code));
                         return;
                     }
                     callback(true, QStringLiteral("已投 %1 枚硬币").arg(multiply));
                 });
    });
}

void BiliClient::loadFavoriteFolders(const QString &mid, const QString &aid,
                                     const FoldersCallback &callback)
{
    QUrl url(QStringLiteral("https://api.bilibili.com/x/v3/fav/folder/created/list-all"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("up_mid"), mid);
    query.addQueryItem(QStringLiteral("type"), QStringLiteral("2"));
    if (!aid.isEmpty())
        query.addQueryItem(QStringLiteral("rid"), aid);
    query.addQueryItem(QStringLiteral("web_location"), QStringLiteral("333.1387"));
    url.setQuery(query);

    getJson(url, QStringLiteral("https://space.bilibili.com/%1/favlist").arg(mid),
            [callback](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback({}, error);
                    return;
                }
                const int code = root.value(QStringLiteral("code")).toInt();
                if (code == -101) {
                    callback({}, QStringLiteral("请先登录"));
                    return;
                }
                if (code != 0) {
                    callback({}, apiMessage(root, code));
                    return;
                }

                QList<FavoriteFolder> folders;
                const QJsonArray list =
                    root.value(QStringLiteral("data")).toObject()
                        .value(QStringLiteral("list")).toArray();
                for (const QJsonValue &value : list) {
                    const QJsonObject object = value.toObject();
                    FavoriteFolder folder;
                    folder.id = jsonText(object.value(QStringLiteral("id")));
                    folder.title = object.value(QStringLiteral("title")).toString();
                    folder.mediaCount = object.value(QStringLiteral("media_count")).toInt();
                    folder.favState = object.value(QStringLiteral("fav_state")).toInt();
                    folder.isPrivate = (object.value(QStringLiteral("attr")).toInt() & 1) != 0;
                    if (!folder.id.isEmpty())
                        folders.append(folder);
                }
                callback(folders, {});
            });
}

void BiliClient::updateFavorite(const QString &aid, const QStringList &addIds,
                                const QStringList &delIds, const ActionCallback &callback)
{
    const QString csrf = csrfToken();
    if (csrf.isEmpty()) {
        callback(false, QStringLiteral("请先登录"));
        return;
    }
    if (addIds.isEmpty() && delIds.isEmpty()) {
        callback(false, QStringLiteral("没有需要更新的收藏夹"));
        return;
    }

    ensureBuvid([this, aid, addIds, delIds, csrf, callback](bool ok) {
        if (!ok) {
            callback(false, QStringLiteral("初始化网页会话失败，请稍后重试"));
            return;
        }
        const QUrl url(QStringLiteral("https://api.bilibili.com/x/v3/fav/resource/deal"));
        const QByteArray body = buildForm({
            {QStringLiteral("rid"), aid},
            {QStringLiteral("type"), QStringLiteral("2")},
            {QStringLiteral("add_media_ids"), addIds.join(QLatin1Char(','))},
            {QStringLiteral("del_media_ids"), delIds.join(QLatin1Char(','))},
            {QStringLiteral("csrf"), csrf},
            {QStringLiteral("platform"), QStringLiteral("web")}
        });
        postForm(url, body, videoReferer(aid, true),
                 [callback](const QJsonObject &root, const QString &error) {
                     if (!error.isEmpty()) {
                         callback(false, error);
                         return;
                     }
                     const int code = root.value(QStringLiteral("code")).toInt();
                     if (code != 0) {
                         callback(false, apiMessage(root, code));
                         return;
                     }
                     callback(true, QStringLiteral("收藏夹已更新"));
                 });
    });
}

void BiliClient::createFavoriteFolder(const QString &title,
                                      const FolderCreateCallback &callback)
{
    const QString csrf = csrfToken();
    if (csrf.isEmpty()) {
        callback(false, QStringLiteral("请先登录"), {});
        return;
    }
    ensureBuvid([this, title, csrf, callback](bool ok) {
        if (!ok) {
            callback(false, QStringLiteral("初始化网页会话失败，请稍后重试"), {});
            return;
        }
        const QUrl url(QStringLiteral("https://api.bilibili.com/x/v3/fav/folder/add"));
        const QByteArray body = buildForm({
            {QStringLiteral("title"), title},
            {QStringLiteral("intro"), QString()},
            {QStringLiteral("privacy"), QStringLiteral("0")},
            {QStringLiteral("csrf"), csrf}
        });
        postForm(url, body, QString::fromLatin1(kDefaultReferer),
                 [callback, title](const QJsonObject &root, const QString &error) {
                     if (!error.isEmpty()) {
                         callback(false, error, {});
                         return;
                     }
                     const int code = root.value(QStringLiteral("code")).toInt();
                     if (code != 0) {
                         callback(false, apiMessage(root, code), {});
                         return;
                     }
                     const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                     FavoriteFolder folder;
                     folder.id = jsonText(data.value(QStringLiteral("id")));
                     folder.title = data.value(QStringLiteral("title")).toString();
                     if (folder.title.isEmpty())
                         folder.title = title;
                     folder.mediaCount = data.value(QStringLiteral("media_count")).toInt();
                     folder.favState = data.value(QStringLiteral("fav_state")).toInt();
                     callback(true, QStringLiteral("收藏夹已创建"), folder);
                 });
    });
}

void BiliClient::loadComments(const QString &aid, const QString &offset,
                              const CommentsCallback &callback)
{
    loadCommentsImpl(aid, offset, true, callback);
}

void BiliClient::loadCommentsImpl(const QString &aid, const QString &offset, bool allowRetry,
                                  const CommentsCallback &callback)
{
    ensureWbi([this, aid, offset, allowRetry, callback](bool ok) {
        if (!ok) {
            callback({}, QStringLiteral("获取评论签名失败，请检查网络后重试"));
            return;
        }

        const QString pagination =
            QStringLiteral("{\"offset\":\"%1\"}").arg(offset);
        const QList<QPair<QString, QString>> parameters = {
            {QStringLiteral("oid"), aid},
            {QStringLiteral("type"), QStringLiteral("1")},
            {QStringLiteral("mode"), QStringLiteral("3")},
            {QStringLiteral("pagination_str"), pagination},
            {QStringLiteral("plat"), QStringLiteral("1")},
            {QStringLiteral("web_location"), QStringLiteral("1315875")}
        };
        const QByteArray query = signWbi(parameters);
        if (query.isEmpty()) {
            callback({}, QStringLiteral("生成评论签名失败"));
            return;
        }

        const QUrl url = QUrl::fromEncoded(
            QByteArray("https://api.bilibili.com/x/v2/reply/wbi/main?") + query,
            QUrl::StrictMode);
        getJson(url, videoReferer(aid, true),
                [this, aid, offset, allowRetry, callback](const QJsonObject &root,
                                                          const QString &error) {
                    if (!error.isEmpty()) {
                        callback({}, error);
                        return;
                    }
                    const int code = root.value(QStringLiteral("code")).toInt();
                    if (code == -352 && allowRetry) {
                        clearWbiKeys();
                        loadCommentsImpl(aid, offset, false, callback);
                        return;
                    }
                    if (code != 0) {
                        callback({}, QStringLiteral("加载评论失败：%1")
                                          .arg(apiMessage(root, code)));
                        return;
                    }

                    const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                    const QJsonObject cursor = data.value(QStringLiteral("cursor")).toObject();
                    CommentPage result;
                    result.count = cursor.value(QStringLiteral("all_count")).toInt();
                    result.isEnd = cursor.value(QStringLiteral("is_end")).toBool(true);
                    result.nextOffset = cursor.value(QStringLiteral("pagination_reply")).toObject()
                                            .value(QStringLiteral("next_offset")).toString();
                    const QJsonArray replies = data.value(QStringLiteral("replies")).toArray();
                    for (const QJsonValue &value : replies)
                        result.items.append(parseCommentItem(value.toObject()));
                    callback(result, {});
                });
    });
}

void BiliClient::loadReplies(const QString &aid, const QString &root, int page,
                             const CommentsCallback &callback)
{
    QUrl url(QStringLiteral("https://api.bilibili.com/x/v2/reply/reply"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("type"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("oid"), aid);
    query.addQueryItem(QStringLiteral("root"), root);
    query.addQueryItem(QStringLiteral("ps"), QStringLiteral("20"));
    query.addQueryItem(QStringLiteral("pn"), QString::number(qMax(1, page)));
    url.setQuery(query);

    getJson(url, videoReferer(aid, true),
            [callback, page](const QJsonObject &rootObject, const QString &error) {
                if (!error.isEmpty()) {
                    callback({}, error);
                    return;
                }
                const int code = rootObject.value(QStringLiteral("code")).toInt();
                if (code != 0) {
                    callback({}, apiMessage(rootObject, code));
                    return;
                }
                const QJsonObject data = rootObject.value(QStringLiteral("data")).toObject();
                CommentPage result;
                result.page = page;
                result.count = data.value(QStringLiteral("page")).toObject()
                                   .value(QStringLiteral("count")).toInt();
                const QJsonArray replies = data.value(QStringLiteral("replies")).toArray();
                for (const QJsonValue &value : replies)
                    result.items.append(parseCommentItem(value.toObject()));
                callback(result, {});
            });
}

void BiliClient::postComment(const QString &aid, const QString &message, const QString &root,
                             const QString &parent, const ActionCallback &callback)
{
    const QString csrf = csrfToken();
    if (csrf.isEmpty()) {
        callback(false, QStringLiteral("请先登录"));
        return;
    }
    ensureBuvid([this, aid, message, root, parent, csrf, callback](bool ok) {
        if (!ok) {
            callback(false, QStringLiteral("初始化网页会话失败，请稍后重试"));
            return;
        }
        QList<QPair<QString, QString>> fields = {
            {QStringLiteral("type"), QStringLiteral("1")},
            {QStringLiteral("oid"), aid},
            {QStringLiteral("message"), message},
            {QStringLiteral("plat"), QStringLiteral("1")},
            {QStringLiteral("csrf"), csrf}
        };
        if (!root.isEmpty()) {
            fields.append({QStringLiteral("root"), root});
            fields.append({QStringLiteral("parent"), parent.isEmpty() ? root : parent});
        }
        const QUrl url(QStringLiteral("https://api.bilibili.com/x/v2/reply/add"));
        postForm(url, buildForm(fields), videoReferer(aid, true),
                 [callback](const QJsonObject &rootObject, const QString &error) {
                     if (!error.isEmpty()) {
                         callback(false, error);
                         return;
                     }
                     const int code = rootObject.value(QStringLiteral("code")).toInt();
                     if (code != 0) {
                         callback(false, apiMessage(rootObject, code));
                         return;
                     }
                     callback(true, QStringLiteral("评论已发布"));
                 });
    });
}

void BiliClient::likeComment(const QString &aid, const QString &rpid, int action,
                             const ActionCallback &callback)
{
    const QString csrf = csrfToken();
    if (csrf.isEmpty()) {
        callback(false, QStringLiteral("请先登录"));
        return;
    }
    ensureBuvid([this, aid, rpid, action, csrf, callback](bool ok) {
        if (!ok) {
            callback(false, QStringLiteral("初始化网页会话失败，请稍后重试"));
            return;
        }
        const QUrl url(QStringLiteral("https://api.bilibili.com/x/v2/reply/action"));
        const QByteArray body = buildForm({
            {QStringLiteral("type"), QStringLiteral("1")},
            {QStringLiteral("oid"), aid},
            {QStringLiteral("rpid"), rpid},
            {QStringLiteral("action"), QString::number(action)},
            {QStringLiteral("csrf"), csrf}
        });
        postForm(url, body, videoReferer(aid, true),
                 [callback, action](const QJsonObject &root, const QString &error) {
                     if (!error.isEmpty()) {
                         callback(false, error);
                         return;
                     }
                     const int code = root.value(QStringLiteral("code")).toInt();
                     if (code != 0) {
                         callback(false, apiMessage(root, code));
                         return;
                     }
                     callback(true, action == 1 ? QStringLiteral("已点赞评论")
                                                : QStringLiteral("已取消评论点赞"));
                 });
    });
}

void BiliClient::loadDanmaku(const QString &cid, const QString &aid, int durationSecs,
                             const QString &bvid, const DanmakuCallback &callback)
{
    if (cid.isEmpty()) {
        callback({}, QStringLiteral("该视频没有可用的 CID"));
        return;
    }

    QUrl viewUrl(QStringLiteral("https://api.bilibili.com/x/v2/dm/web/view"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("type"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("oid"), cid);
    if (!aid.isEmpty())
        query.addQueryItem(QStringLiteral("pid"), aid);
    viewUrl.setQuery(query);

    const QString referer = videoReferer(bvid);
    getRaw(viewUrl, referer,
            [this, cid, aid, bvid, durationSecs, referer, callback](
                const QByteArray &body, const QString &error) {
                if (!error.isEmpty()) {
                    loadDanmakuLegacy(cid, bvid, callback);
                    return;
                }
                if (body.trimmed().startsWith('{')) {
                    loadDanmakuLegacy(cid, bvid, callback);
                    return;
                }

                int state = 0;
                qint64 pageSize = 0;
                for (const ProtoField &field : readProtoFields(body)) {
                    if (field.number == 1 && field.wireType == 0)
                        state = static_cast<int>(field.varint);
                    if (field.number == 4 && field.wireType == 2) {
                        for (const ProtoField &segmentField : readProtoFields(field.bytes)) {
                            if (segmentField.number == 1 && segmentField.wireType == 0)
                                pageSize = static_cast<qint64>(segmentField.varint);
                        }
                    }
                }
                if (state == 1) {
                    callback({}, {});
                    return;
                }
                if (pageSize <= 0 || durationSecs <= 0) {
                    loadDanmakuLegacy(cid, bvid, callback);
                    return;
                }

                const qint64 durationMs = static_cast<qint64>(durationSecs) * 1000;
                const int segmentCount = static_cast<int>((durationMs + pageSize - 1) / pageSize);
                if (segmentCount < 1 || segmentCount > 1000) {
                    loadDanmakuLegacy(cid, bvid, callback);
                    return;
                }

                auto items = QSharedPointer<QList<DanmakuItem>>::create();
                fetchDanmakuSegment(cid, aid, bvid, 1, segmentCount, items, callback);
            });
}

void BiliClient::fetchDanmakuSegment(const QString &cid, const QString &aid, const QString &bvid,
                                     int index, int segmentCount,
                                     QSharedPointer<QList<DanmakuItem>> items,
                                     const DanmakuCallback &callback)
{
    ensureWbi([this, cid, aid, bvid, index, segmentCount, items, callback](bool ok) {
        if (!ok) {
            loadDanmakuLegacy(cid, bvid, callback);
            return;
        }

        const QList<QPair<QString, QString>> parameters = {
            {QStringLiteral("type"), QStringLiteral("1")},
            {QStringLiteral("oid"), cid},
            {QStringLiteral("pid"), aid},
            {QStringLiteral("segment_index"), QString::number(index)},
            {QStringLiteral("web_location"), QStringLiteral("1315873")}
        };
        const QByteArray query = signWbi(parameters);
        if (query.isEmpty()) {
            loadDanmakuLegacy(cid, bvid, callback);
            return;
        }
        const QUrl url = QUrl::fromEncoded(
            QByteArray("https://api.bilibili.com/x/v2/dm/wbi/web/seg.so?") + query,
            QUrl::StrictMode);
        getRaw(url, videoReferer(bvid),
                [this, cid, aid, bvid, index, segmentCount, items, callback](
                    const QByteArray &body, const QString &error) {
                    if (!error.isEmpty() || body.trimmed().startsWith('{')) {
                        loadDanmakuLegacy(cid, bvid, callback);
                        return;
                    }
                    items->append(parseDanmakuSegment(body));
                    if (index >= segmentCount) {
                        std::sort(items->begin(), items->end(),
                                  [](const DanmakuItem &left, const DanmakuItem &right) {
                                      return left.time < right.time;
                                  });
                        callback(*items, {});
                        return;
                    }
                    fetchDanmakuSegment(cid, aid, bvid, index + 1, segmentCount, items,
                                        callback);
                });
    });
}

void BiliClient::loadDanmakuLegacy(const QString &cid, const QString &bvid,
                                   const DanmakuCallback &callback)
{
    QUrl url(QStringLiteral("https://api.bilibili.com/x/v1/dm/list.so"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("oid"), cid);
    url.setQuery(query);

    getRaw(url, videoReferer(bvid), [callback](const QByteArray &body, const QString &error) {
        if (!error.isEmpty()) {
            callback({}, error);
            return;
        }
        if (body.trimmed().startsWith('{')) {
            QJsonParseError parseError;
            const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
            if (document.isObject()) {
                const QJsonObject root = document.object();
                callback({}, QStringLiteral("弹幕加载失败：%1")
                                  .arg(apiMessage(root, root.value(QStringLiteral("code")).toInt())));
                return;
            }
        }

        QList<DanmakuItem> items;
        QXmlStreamReader reader(body);
        while (!reader.atEnd()) {
            reader.readNext();
            if (!reader.isStartElement() || reader.name() != QLatin1String("d"))
                continue;
            const QStringList fields = reader.attributes().value(QStringLiteral("p"))
                                            .toString().split(QLatin1Char(','));
            const QString text = reader.readElementText();
            if (fields.size() < 4 || text.isEmpty())
                continue;
            DanmakuItem item;
            item.time = fields.at(0).toDouble();
            item.mode = fields.at(1).toInt();
            item.fontSize = fields.at(2).toInt();
            item.color = fields.at(3).toUInt();
            item.text = text;
            items.append(item);
        }
        if (items.isEmpty() && reader.hasError()) {
            callback({}, QStringLiteral("弹幕数据解析失败"));
            return;
        }
        std::sort(items.begin(), items.end(),
                  [](const DanmakuItem &left, const DanmakuItem &right) {
                      return left.time < right.time;
                  });
        callback(items, {});
    });
}

void BiliClient::sendDanmaku(const QString &aid, const QString &cid, const QString &bvid,
                             const QString &text, int progressMs, int mode,
                             const ActionCallback &callback)
{
    const QString csrf = csrfToken();
    if (csrf.isEmpty()) {
        callback(false, QStringLiteral("请先登录"));
        return;
    }
    if (cid.isEmpty() || text.trimmed().isEmpty()) {
        callback(false, QStringLiteral("弹幕内容不能为空"));
        return;
    }

    ensureBuvid([this, aid, cid, bvid, text, progressMs, mode, csrf, callback](bool ok) {
        if (!ok) {
            callback(false, QStringLiteral("初始化网页会话失败，请稍后重试"));
            return;
        }
        const QUrl url(QStringLiteral("https://api.bilibili.com/x/v2/dm/post"));
        QList<QPair<QString, QString>> parameters = {
            {QStringLiteral("type"), QStringLiteral("1")},
            {QStringLiteral("oid"), cid},
            {QStringLiteral("msg"), text.trimmed()},
            {QStringLiteral("progress"), QString::number(qMax(0, progressMs))},
            {QStringLiteral("mode"), QString::number(mode)},
            {QStringLiteral("fontsize"), QStringLiteral("25")},
            {QStringLiteral("color"), QStringLiteral("16777215")},
            {QStringLiteral("pool"), QStringLiteral("0")},
            {QStringLiteral("rnd"), QString::number(QDateTime::currentMSecsSinceEpoch())},
            {QStringLiteral("from"), QStringLiteral("0")},
            {QStringLiteral("screen_state"), QStringLiteral("0")},
            {QStringLiteral("plat"), QStringLiteral("1")},
            {QStringLiteral("csrf"), csrf}
        };
        if (!aid.isEmpty())
            parameters.append({QStringLiteral("aid"), aid});
        if (!bvid.isEmpty())
            parameters.append({QStringLiteral("bvid"), bvid});
        const QByteArray body = buildForm(parameters);
        postForm(url, body, QString::fromLatin1(kDefaultReferer),
                 [callback](const QJsonObject &root, const QString &error) {
                     if (!error.isEmpty()) {
                         callback(false, error);
                         return;
                     }
                     const int code = root.value(QStringLiteral("code")).toInt();
                     if (code != 0) {
                         callback(false, apiMessage(root, code));
                         return;
                     }
                     callback(true, QStringLiteral("弹幕已发送"));
                 });
    });
}

void BiliClient::loadUserProfile(const QString &mid, const ProfileCallback &callback)
{
    ensureBuvid([this, mid, callback](bool ok) {
        Q_UNUSED(ok);
        QUrl url(QStringLiteral("https://api.bilibili.com/x/web-interface/card"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("mid"), mid);
    query.addQueryItem(QStringLiteral("photo"), QStringLiteral("true"));
    url.setQuery(query);

    getJson(url, QStringLiteral("https://space.bilibili.com/%1/").arg(mid),
            [this, mid, callback](const QJsonObject &root, const QString &error) {
                if (!error.isEmpty()) {
                    callback({}, error);
                    return;
                }
                const int code = root.value(QStringLiteral("code")).toInt();
                if (code != 0) {
                    callback({},
                             QStringLiteral("加载个人资料失败：%1").arg(apiMessage(root, code)));
                    return;
                }

                const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                const QJsonObject card = data.value(QStringLiteral("card")).toObject();
                UserProfile profile;
                profile.mid = jsonText(card.value(QStringLiteral("mid")));
                if (profile.mid.isEmpty())
                    profile.mid = mid;
                profile.name = card.value(QStringLiteral("name")).toString();
                profile.face = fixPicUrl(card.value(QStringLiteral("face")).toString());
                profile.sign = card.value(QStringLiteral("sign")).toString();
                profile.level = card.value(QStringLiteral("level_info"))
                                    .toObject()
                                    .value(QStringLiteral("current_level"))
                                    .toInt();
                const QJsonObject vip = card.value(QStringLiteral("vip")).toObject();
                profile.vip = vip.value(QStringLiteral("status")).toInt() == 1
                              || vip.value(QStringLiteral("type")).toInt() > 0;
                profile.fans = jsonInt64(card.value(QStringLiteral("fans")));
                profile.following = jsonInt64(card.value(QStringLiteral("attention")));
                profile.likes = jsonInt64(data.value(QStringLiteral("like_num")));
                profile.archiveCount = jsonInt64(data.value(QStringLiteral("archive_count")));
                profile.articleCount = jsonInt64(data.value(QStringLiteral("article_count")));
                const QJsonObject space = data.value(QStringLiteral("space")).toObject();
                profile.banner = fixPicUrl(space.value(QStringLiteral("l_img")).toString());
                if (profile.banner.isEmpty())
                    profile.banner = fixPicUrl(space.value(QStringLiteral("s_img")).toString());

                // card 里已经有横幅；只有拿不到时才退回 WBI 的 acc/info。
                if (!profile.banner.isEmpty()) {
                    callback(profile, {});
                    return;
                }
                loadProfileBanner(mid, profile, callback, true);
            });
    });
}

void BiliClient::loadProfileBanner(const QString &mid, const UserProfile &profile,
                                   const ProfileCallback &callback, bool allowRetry)
{
    ensureWbi([this, mid, profile, callback, allowRetry](bool ok) {
        if (!ok) {
            callback(profile, {});
            return;
        }
        const QList<QPair<QString, QString>> parameters = {
            {QStringLiteral("mid"), mid}
        };
        const QByteArray signedQuery = signWbi(parameters);
        if (signedQuery.isEmpty()) {
            callback(profile, {});
            return;
        }
        const QUrl accUrl = QUrl::fromEncoded(
            QByteArray("https://api.bilibili.com/x/space/wbi/acc/info?") + signedQuery,
            QUrl::StrictMode);
        getJson(accUrl, QStringLiteral("https://space.bilibili.com/%1/").arg(mid),
                [this, mid, profile, callback, allowRetry](const QJsonObject &accRoot,
                                                           const QString &accError) {
                    const int code = accRoot.value(QStringLiteral("code")).toInt();
                    if (code == -352 && allowRetry) {
                        clearWbiKeys();
                        QTimer::singleShot(400, this, [this, mid, profile, callback]() {
                            loadProfileBanner(mid, profile, callback, false);
                        });
                        return;
                    }
                    UserProfile result = profile;
                    if (accError.isEmpty() && code == 0) {
                        const QJsonObject object =
                            accRoot.value(QStringLiteral("data")).toObject();
                        const QString banner = fixSpaceBanner(
                            object.value(QStringLiteral("top_photo")).toString());
                        if (!banner.isEmpty())
                            result.banner = banner;
                        if (result.name.isEmpty()) {
                            result.name =
                                object.value(QStringLiteral("name")).toString();
                        }
                        if (result.face.isEmpty()) {
                            result.face = fixPicUrl(
                                object.value(QStringLiteral("face")).toString());
                        }
                        if (result.sign.isEmpty()) {
                            result.sign = object.value(QStringLiteral("sign")).toString();
                        }
                        if (result.level == 0) {
                            result.level = object.value(QStringLiteral("level"))
                                               .toString()
                                               .toInt();
                        }
                        if (!result.vip) {
                            const QJsonObject vip =
                                object.value(QStringLiteral("vip")).toObject();
                            result.vip = vip.value(QStringLiteral("status")).toInt() == 1
                                         || vip.value(QStringLiteral("type")).toInt() > 0;
                        }
                    }
                    callback(result, {});
                });
    });
}

void BiliClient::loadSpaceDynamics(const QString &mid, const QString &offset,
                                   const DynamicsCallback &callback)
{
    ensureBuvid([this, mid, offset, callback](bool ok) {
        if (!ok) {
            callback({}, QStringLiteral("初始化网页会话失败，请稍后重试"));
            return;
        }
        loadSpaceDynamicsImpl(mid, offset, callback, 3);
    });
}

void BiliClient::loadSpaceDynamicsImpl(const QString &mid, const QString &offset,
                                       const DynamicsCallback &callback, int attemptsLeft)
{
    ensureWbi([this, mid, offset, callback, attemptsLeft](bool ok) {
        if (!ok) {
            callback({}, QStringLiteral("获取动态签名失败，请检查网络后重试"));
            return;
        }
        QList<QPair<QString, QString>> parameters = {
            {QStringLiteral("host_mid"), mid}
        };
        if (!offset.isEmpty())
            parameters.append({QStringLiteral("offset"), offset});
        const QByteArray query = signWbi(parameters);
        if (query.isEmpty()) {
            callback({}, QStringLiteral("动态签名生成失败"));
            return;
        }
        const QUrl url = QUrl::fromEncoded(
            QByteArray("https://api.bilibili.com/x/polymer/web-dynamic/v1/feed/space?")
                + query,
            QUrl::StrictMode);
        const QString referer = QStringLiteral("https://space.bilibili.com/%1/dynamic").arg(mid);
        getJson(url, referer,
                [this, mid, offset, callback, attemptsLeft](const QJsonObject &root,
                                                            const QString &error) {
                    if (!error.isEmpty()) {
                        callback({}, error);
                        return;
                    }
                    const int code = root.value(QStringLiteral("code")).toInt();
                    if (code == -352 && attemptsLeft > 0) {
                        clearWbiKeys();
                        QTimer::singleShot(600, this,
                                           [this, mid, offset, callback, attemptsLeft]() {
                                               loadSpaceDynamicsImpl(mid, offset, callback,
                                                                     attemptsLeft - 1);
                                           });
                        return;
                    }
                    if (code != 0) {
                        callback({},
                                 QStringLiteral("加载动态失败：%1").arg(apiMessage(root, code)));
                        return;
                    }
                    const QJsonObject data = root.value(QStringLiteral("data")).toObject();
                    const DynamicPage page = parseDynamicPage(data);
                    if (page.items.isEmpty() && attemptsLeft > 0) {
                        QTimer::singleShot(1000, this,
                                           [this, mid, offset, callback, attemptsLeft]() {
                                               loadSpaceDynamicsImpl(mid, offset, callback,
                                                                     attemptsLeft - 1);
                                           });
                        return;
                    }
                    callback(page, {});
                });
    });
}

void BiliClient::loadFollowingDynamics(const QString &offset, const DynamicsCallback &callback)
{
    if (cookieValue(QStringLiteral("SESSDATA")).isEmpty()) {
        callback({}, QStringLiteral("请先登录后查看动态"));
        return;
    }
    ensureBuvid([this, offset, callback](bool ok) {
        if (!ok) {
            callback({}, QStringLiteral("初始化网页会话失败，请稍后重试"));
            return;
        }
        loadFollowingDynamicsImpl(offset, callback, true);
    });
}

void BiliClient::loadFollowingDynamicsImpl(const QString &offset,
                                           const DynamicsCallback &callback,
                                           bool allowRetry)
{
    ensureWbi([this, offset, callback, allowRetry](bool ok) {
        if (!ok) {
            callback({}, QStringLiteral("获取动态签名失败，请检查网络后重试"));
            return;
        }
        QList<QPair<QString, QString>> parameters = {
            {QStringLiteral("type"), QStringLiteral("all")},
            {QStringLiteral("page"), QStringLiteral("1")},
            {QStringLiteral("platform"), QStringLiteral("web")}
        };
        if (!offset.isEmpty())
            parameters.append({QStringLiteral("offset"), offset});
        const QByteArray query = signWbi(parameters);
        if (query.isEmpty()) {
            callback({}, QStringLiteral("动态签名生成失败"));
            return;
        }
        const QUrl url = QUrl::fromEncoded(
            QByteArray("https://api.bilibili.com/x/polymer/web-dynamic/v1/feed/all?") + query,
            QUrl::StrictMode);
        getJson(url, QString::fromLatin1(kDefaultReferer),
                [this, offset, callback, allowRetry](const QJsonObject &root,
                                                     const QString &error) {
                    if (!error.isEmpty()) {
                        callback({}, error);
                        return;
                    }
                    const int code = root.value(QStringLiteral("code")).toInt();
                    if (code == -352 && allowRetry) {
                        clearWbiKeys();
                        QTimer::singleShot(400, this, [this, offset, callback]() {
                            loadFollowingDynamicsImpl(offset, callback, false);
                        });
                        return;
                    }
                    if (code == -101) {
                        callback({}, QStringLiteral("请先登录后查看动态"));
                        return;
                    }
                    if (code != 0) {
                        callback({},
                                 QStringLiteral("加载动态失败：%1").arg(apiMessage(root, code)));
                        return;
                    }
                    callback(parseDynamicPage(root.value(QStringLiteral("data")).toObject()), {});
                });
    });
}


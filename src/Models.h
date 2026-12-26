#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

struct VideoItem
{
    QString bvid;
    QString aid;
    QString cid;
    QString title;
    QString author;
    QString authorFace;
    QString pic;
    QString durationText;
    QString desc;
    qint64 views = 0;
    qint64 danmaku = 0;
    qint64 pubdate = 0;
    int durationSecs = 0;
};

struct VideoPage
{
    QString cid;
    QString part;
    int duration = 0;
};

struct VideoDetail
{
    VideoItem video;
    QList<VideoPage> pages;
    QString desc;
    qint64 views = 0;
    qint64 danmaku = 0;
    qint64 likeCount = 0;
    qint64 coinCount = 0;
    qint64 favoriteCount = 0;
    int liked = 0;
    int coined = 0;
    int favorited = 0;
    int durationSecs = 0;
};

struct PlaySource
{
    QStringList urls;
    int order = 0;
    qint64 lengthMs = 0;
    qint64 size = 0;
};

struct PlayInfo
{
    int quality = 0;
    QString format;
    QList<QPair<int, QString>> qualities;
    QList<PlaySource> segments;
    bool isDash = false;
    PlaySource video;
    PlaySource audio;
};

struct FavoriteFolder
{
    QString id;
    QString title;
    int mediaCount = 0;
    int favState = 0;
    bool isPrivate = false;
};

struct CommentItem
{
    QString rpid;
    QString root;
    QString parent;
    QString mid;
    QString userName;
    QString avatar;
    QString message;
    QString timeText;
    qint64 likeCount = 0;
    qint64 ctime = 0;
    int replyCount = 0;
    int action = 0;
    QList<CommentItem> replies;
};

struct CommentPage
{
    QList<CommentItem> items;
    int count = 0;
    int page = 1;
    QString nextOffset;
    bool isEnd = true;
};

struct DanmakuItem
{
    double time = 0.0;
    int mode = 1;
    int fontSize = 25;
    quint32 color = 0xFFFFFF;
    QString text;
};

struct AccountInfo
{
    bool loggedIn = false;
    QString uname;
    QString mid;
    QString face;
    int vipType = 0;
};

enum class QrPollState
{
    Waiting,
    Scanned,
    Expired,
    Success,
    Error
};

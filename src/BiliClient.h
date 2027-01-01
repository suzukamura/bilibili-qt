#pragma once

#include "Models.h"

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QSharedPointer>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QNetworkRequest>
#include <QObject>
#include <QString>

#include <functional>

class QNetworkReply;

class PersistentCookieJar : public QNetworkCookieJar
{
public:
    explicit PersistentCookieJar(QObject *parent = nullptr);
    QList<QNetworkCookie> storedCookies() const;
    void replaceCookies(const QList<QNetworkCookie> &cookies);
    void clearCookies();
    void addCookie(const QNetworkCookie &cookie);
};

class BiliClient : public QObject
{
public:
    using JsonCallback = std::function<void(const QJsonObject &root, const QString &error)>;
    using AccountCallback = std::function<void(const AccountInfo &account, const QString &error)>;
    using VideosCallback = std::function<void(const QList<VideoItem> &videos, const QString &error)>;
    using DetailCallback = std::function<void(const VideoDetail &detail, const QString &error)>;
    using PlayCallback = std::function<void(const PlayInfo &info, const QString &error)>;
    using QrGenerateCallback =
        std::function<void(const QString &url, const QString &key, const QString &error)>;
    using QrPollCallback = std::function<void(QrPollState state, const QString &message)>;
    using ActionCallback = std::function<void(bool ok, const QString &message)>;
    using FoldersCallback =
        std::function<void(const QList<FavoriteFolder> &folders, const QString &error)>;
    using CommentsCallback =
        std::function<void(const CommentPage &page, const QString &error)>;
    using DanmakuCallback =
        std::function<void(const QList<DanmakuItem> &items, const QString &error)>;
    using ProfileCallback =
        std::function<void(const UserProfile &profile, const QString &error)>;
    using DynamicsCallback =
        std::function<void(const DynamicPage &page, const QString &error)>;
    using FolderCreateCallback = std::function<void(bool ok, const QString &message,
                                                    const FavoriteFolder &folder)>;

    explicit BiliClient(QObject *parent = nullptr);
    ~BiliClient() override;

    static QString userAgent();

    QString cookieValue(const QString &name) const;
    QString csrfToken() const;

    void refreshAccount(const AccountCallback &callback);
    void searchVideos(const QString &keyword, int page, const VideosCallback &callback,
                      int region = 0);
    void loadPopular(int page, const VideosCallback &callback);
    void loadRecommend(int index, const VideosCallback &callback);
    void loadUserProfile(const QString &mid, const ProfileCallback &callback);
    void loadSpaceDynamics(const QString &mid, const QString &offset,
                           const DynamicsCallback &callback);
    void loadFollowingDynamics(const QString &offset, const DynamicsCallback &callback);
    void loadVideoDetail(const QString &bvid, const DetailCallback &callback);
    void loadPlayInfo(const QString &bvid, const QString &cid, int qn, bool useDash,
                      const PlayCallback &callback);

    void generateLoginQr(const QrGenerateCallback &callback);
    void pollLoginQr(const QString &qrcodeKey, const QrPollCallback &callback);

    void loadDanmaku(const QString &cid, const QString &aid, int durationSecs,
                     const QString &bvid, const DanmakuCallback &callback);
    void sendDanmaku(const QString &aid, const QString &cid, const QString &bvid,
                     const QString &text, int progressMs, int mode,
                     const ActionCallback &callback);
    void likeVideo(const QString &bvid, bool like, const ActionCallback &callback);
    void coinVideo(const QString &bvid, int count, const ActionCallback &callback);
    void loadFavoriteFolders(const QString &mid, const QString &aid,
                             const FoldersCallback &callback);
    void updateFavorite(const QString &aid, const QStringList &addIds,
                        const QStringList &delIds, const ActionCallback &callback);
    void createFavoriteFolder(const QString &title, const FolderCreateCallback &callback);
    void loadComments(const QString &aid, const QString &offset, const CommentsCallback &callback);
    void loadReplies(const QString &aid, const QString &root, int page,
                     const CommentsCallback &callback);
    void postComment(const QString &aid, const QString &message, const QString &root,
                     const QString &parent, const ActionCallback &callback);
    void likeComment(const QString &aid, const QString &rpid, int action,
                     const ActionCallback &callback);

    void persistCookies();
    void logout();

private:
    void loadCookies();
    QNetworkRequest makeRequest(const QUrl &url, const QString &referer, bool json = true) const;
    void getJson(const QUrl &url, const QString &referer, const JsonCallback &callback);
    void postForm(const QUrl &url, const QByteArray &body, const QString &referer,
                  const JsonCallback &callback);
    void getRaw(const QUrl &url, const QString &referer,
                std::function<void(const QByteArray &, const QString &)> callback);
    void consumeJsonReply(QNetworkReply *reply, const JsonCallback &callback);
    void ensureBuvid(const std::function<void(bool)> &callback);
    void setCookieValue(const QString &name, const QString &value);
    void finishBuvid(bool ok);
    void ensureWbi(const std::function<void(bool)> &callback);
    bool applyWbiKeys(const QJsonObject &root);
    void clearWbiKeys();
    QByteArray signWbi(const QList<QPair<QString, QString>> &parameters) const;
    void searchVideosImpl(const QString &keyword, int page, const VideosCallback &callback,
                          int region, bool allowRetry);
    void loadRecommendImpl(int index, const VideosCallback &callback, bool allowRetry);
    void loadSpaceDynamicsImpl(const QString &mid, const QString &offset,
                               const DynamicsCallback &callback, int attemptsLeft);
    void loadProfileBanner(const QString &mid, const UserProfile &profile,
                           const ProfileCallback &callback, bool allowRetry);
    void loadFollowingDynamicsImpl(const QString &offset, const DynamicsCallback &callback,
                                   bool allowRetry);
    void loadPlayInfoImpl(const QString &bvid, const QString &cid, int qn, bool useDash,
                          bool allowFallback, const PlayCallback &callback);
    void loadCommentsImpl(const QString &aid, const QString &offset, bool allowRetry,
                          const CommentsCallback &callback);
    void loadDanmakuLegacy(const QString &cid, const QString &bvid,
                           const DanmakuCallback &callback);
    void fetchDanmakuSegment(const QString &cid, const QString &aid, const QString &bvid,
                             int index, int segmentCount,
                             QSharedPointer<QList<DanmakuItem>> items,
                             const DanmakuCallback &callback);

    QNetworkAccessManager *m_manager = nullptr;
    PersistentCookieJar *m_cookieJar = nullptr;
    QString m_imgKey;
    QString m_subKey;
    bool m_buvidFetching = false;
    QList<std::function<void(bool)>> m_buvidWaiters;
};

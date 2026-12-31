#pragma once

#include "Models.h"

#include <QMainWindow>
#include <QElapsedTimer>
#include <QHash>
#include <QMediaPlayer>
#include <QPoint>
#include <QSet>
#include <QString>

class BiliClient;
class ImageLoader;
class LocalMediaProxy;
class VideoGrid;
class QAudioOutput;
class QButtonGroup;
class QCheckBox;
class QTimer;
class QVBoxLayout;
class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class ClickableSlider;
class QStackedWidget;
class QTextEdit;
class VideoSurface;
class QWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class BrowseMode
    {
        Recommend,
        Popular,
        Search
    };

    void setupUi();
    QWidget *createHeader(QWidget *parent);
    void setupBrowsePage(QWidget *parent);
    void setupVideoPage(QWidget *parent);

    void refreshAccount();
    void updateAccountUi();
    void updateAvatar();
    void openLogin();
    void logout();

    void goHome();
    void showBrowsePage();
    void showVideoPage();
    void leaveVideoPage();
    void backToBrowse();
    void openVideo(const QString &bvid);
    void startSearch();
    void onCategoryClicked(int id);
    void clearCategorySelection();
    void checkCategory(int id);
    void checkPopularCategory();

    void loadRecommend(bool more);
    void loadPopular(bool more);
    void loadSearchPage(int page, bool resetSearch);
    void loadMore();
    void maybeLoadMore();
    void showVideoDetail(const VideoDetail &detail);
    void showUserError(const QString &title, const QString &message);

    void clearPlayback();
    void startPlayback(int qn, bool resume, bool forceMp4 = false);
    void startDashPlayback(qint64 positionMs);
    void syncDashAudio(qint64 position);
    void onDashAudioError(QMediaPlayer::Error error, const QString &errorString);
    void fallbackToMp4();
    void populateQualityCombo(const PlayInfo &info);
    void playSegment(int index, qint64 positionMs);
    void loadCurrentSegmentUrl();
    void togglePlayback();
    void toggleFullscreen();
    void enterFullscreen();
    void exitFullscreen();
    void setPlayerOverlayVisible(bool visible);
    void updatePlayerOverlayVisibility();
    void updateTransportUi();
    void updateTimeLabel();
    void updateMuteIcon();

    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void onPlayerError(QMediaPlayer::Error error, const QString &errorString);
    void onDurationChanged(qint64 duration);
    void onPositionChanged(qint64 position);
    void onPlaybackStateChanged(QMediaPlayer::PlaybackState state);
    void onPageChanged(int index);
    void onQualityChanged(int index);

    bool ensureLoggedIn();
    void loadInteractionState();
    void updateActionButtons();
    void doLike();
    void doCoin();
    void doFavorite();
    void onCommentSend();
    void clearCommentsUi();
    void loadDanmakuForCurrentVideo();
    void loadCommentsForCurrentVideo();
    void loadMoreComments();
    void loadRepliesForComment(const QString &rootRpid);
    void refreshComments();
    void rebuildComments();
    void handleCommentLike(const CommentItem &item);
    void handleCommentReply(const CommentItem &item, const QString &rootRpid);
    QWidget *buildCommentRow(const CommentItem &item, const QString &rootRpid, bool nested);

    BiliClient *m_client = nullptr;
    ImageLoader *m_imageLoader = nullptr;
    LocalMediaProxy *m_proxy = nullptr;

    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audio = nullptr;
    QMediaPlayer *m_audioPlayer = nullptr;
    QAudioOutput *m_dashAudio = nullptr;
    VideoSurface *m_videoSurface = nullptr;

    QStackedWidget *m_stack = nullptr;
    QWidget *m_browsePage = nullptr;
    QWidget *m_videoPage = nullptr;
    QScrollArea *m_browseScroll = nullptr;
    QScrollArea *m_videoScroll = nullptr;

    QLineEdit *m_searchEdit = nullptr;
    QPushButton *m_loginButton = nullptr;
    QPushButton *m_logoutButton = nullptr;
    QLabel *m_avatarLabel = nullptr;
    QLabel *m_accountLabel = nullptr;

    QButtonGroup *m_categoryGroup = nullptr;
    VideoGrid *m_grid = nullptr;

    QPushButton *m_backButton = nullptr;
    QPushButton *m_likeButton = nullptr;
    QPushButton *m_coinButton = nullptr;
    QPushButton *m_favoriteButton = nullptr;
    QCheckBox *m_danmakuCheck = nullptr;
    QPushButton *m_playButton = nullptr;
    QPushButton *m_centerPlayButton = nullptr;
    QPushButton *m_muteButton = nullptr;
    QPushButton *m_fullscreenButton = nullptr;
    QWidget *m_playerTopBar = nullptr;
    QWidget *m_playerBottomBar = nullptr;
    QWidget *m_fullscreenWindow = nullptr;
    QVBoxLayout *m_videoContentLayout = nullptr;
    int m_videoSurfaceLayoutIndex = -1;
    bool m_fullscreen = false;
    bool m_overlayVisible = true;
    QTimer *m_overlayTimer = nullptr;
    QElapsedTimer m_overlayIdle;
    QPoint m_lastCursorPos = QPoint(-1, -1);
    ClickableSlider *m_positionSlider = nullptr;
    ClickableSlider *m_volumeSlider = nullptr;
    QLabel *m_timeLabel = nullptr;
    QLabel *m_segmentLabel = nullptr;
    QLabel *m_pageLabel = nullptr;
    QLabel *m_playerTitleLabel = nullptr;
    QLabel *m_playerAuthorLabel = nullptr;
    QLabel *m_playerAvatarLabel = nullptr;
    QComboBox *m_pageCombo = nullptr;
    QComboBox *m_qualityCombo = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_metaLabel = nullptr;
    QTextEdit *m_descEdit = nullptr;
    QLabel *m_commentTitle = nullptr;
    QTextEdit *m_commentInput = nullptr;
    QPushButton *m_commentSendButton = nullptr;
    QPushButton *m_commentMoreButton = nullptr;
    QLabel *m_commentStatus = nullptr;
    QVBoxLayout *m_commentLayout = nullptr;

    AccountInfo m_account;
    VideoDetail m_detail;
    PlayInfo m_playInfo;
    QList<PlaySource> m_segments;
    QList<CommentItem> m_comments;

    QString m_selectedBvid;
    QString m_searchKeyword;
    bool m_detailLoaded = false;
    bool m_detailLoading = false;
    bool m_autoPlayPending = false;
    bool m_qualityReady = false;
    bool m_fetchingPlay = false;
    bool m_sliderDragging = false;
    bool m_popularLoading = false;
    bool m_searchLoading = false;
    bool m_recommendLoading = false;
    bool m_popularHasMore = false;
    bool m_searchHasMore = false;
    bool m_recommendHasMore = false;
    int m_detailSerial = 0;
    int m_playRequestSerial = 0;
    int m_loadSerial = 0;
    int m_popularPage = 0;
    int m_searchPage = 0;
    int m_recommendIndex = 0;
    int m_searchTids = 0;
    int m_commentCount = 0;
    int m_commentSerial = 0;
    int m_danmakuSerial = 0;
    bool m_commentsLoading = false;
    bool m_commentEnd = true;
    QString m_commentOffset;
    bool m_usingDash = false;
    bool m_dashAudioSyncing = false;
    bool m_muted = false;
    int m_dashVideoIndex = 0;
    int m_dashAudioIndex = 0;
    int m_activeQn = 0;
    int m_segmentIndex = 0;
    int m_urlIndex = 0;
    qint64 m_pendingSeekMs = 0;
    int m_avatarSerial = 0;
    int m_playerAuthorSerial = 0;
    BrowseMode m_browseMode = BrowseMode::Recommend;
    QHash<QString, int> m_replyPages;
    QSet<QString> m_replyLoading;
    QSet<QString> m_seen;
};

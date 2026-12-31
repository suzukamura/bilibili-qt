#include "MainWindow.h"

#include "BiliClient.h"
#include "ClickableSlider.h"
#include "FavoriteDialog.h"
#include "ImageLoader.h"
#include "LocalMediaProxy.h"
#include "LoginDialog.h"
#include "Util.h"
#include "VideoCard.h"
#include "VideoSurface.h"

#include <QAbstractButton>
#include <QApplication>
#include <QAbstractItemView>
#include <QAction>
#include <QAudioOutput>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCursor>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>

#include <climits>

namespace {

constexpr int kRecommendCategoryId = 999;

QPixmap makeCircularPixmap(const QPixmap &source, int size)
{
    QPixmap result(size, size);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPainterPath clip;
    clip.addEllipse(QRect(0, 0, size, size));
    painter.setClipPath(clip);

    const QPixmap scaled =
        source.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    painter.drawPixmap((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
    return result;
}

QPixmap makeAvatarPlaceholder(int size, const QString &text, const QColor &background,
                              const QColor &foreground)
{
    QPixmap result(size, size);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawEllipse(QRect(0, 0, size, size));

    QFont font = painter.font();
    font.setPixelSize(qMax(12, static_cast<int>(size * 0.42)));
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(foreground);
    painter.drawText(QRect(0, 0, size, size), Qt::AlignCenter, text.left(1));
    return result;
}

QLabel *makeCommentAvatar(ImageLoader *loader, const QString &url, const QString &name, int size,
                         QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QStringLiteral("commentAvatar"));
    label->setFixedSize(size, size);
    label->setAlignment(Qt::AlignCenter);
    label->setPixmap(makeAvatarPlaceholder(size,
                                           name.isEmpty() ? QStringLiteral("评") : name,
                                           QColor(QStringLiteral("#e3e5e7")),
                                           QColor(QStringLiteral("#7d838b"))));
    if (loader && !url.isEmpty()) {
        loader->load(url, label,
                     [label, size](const QPixmap &pixmap) {
                         if (!pixmap.isNull())
                             label->setPixmap(makeCircularPixmap(pixmap, size));
                     },
                     QSize(80, 80));
    }
    return label;
}

void clearWidgets(QLayout *layout)
{
    if (!layout)
        return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget())
            delete widget;
        delete item;
    }
}

CommentItem *findComment(QList<CommentItem> &comments, const QString &rpid)
{
    for (CommentItem &comment : comments) {
        if (comment.rpid == rpid)
            return &comment;
        if (CommentItem *nested = findComment(comment.replies, rpid))
            return nested;
    }
    return nullptr;
}

QIcon makeSearchIcon()
{
    QPixmap pixmap(22, 22);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(QColor(QStringLiteral("#8b929b")));
    pen.setWidthF(2.0);
    pen.setCapStyle(Qt::RoundCap);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QRectF(3.0, 3.0, 10.0, 10.0));
    painter.drawLine(QPointF(12.0, 12.0), QPointF(18.0, 18.0));
    return QIcon(pixmap);
}

// 清晰度下拉列表的自绘项：固定浅底深字，避免继承播放器叠加层的白色文字。
class QualityItemDelegate : public QStyledItemDelegate
{
public:
    explicit QualityItemDelegate(QObject *parent)
        : QStyledItemDelegate(parent)
    {
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        const bool selected = option.state & QStyle::State_Selected;
        painter->fillRect(option.rect, selected ? QColor(QStringLiteral("#fff1f4"))
                                                : QColor(QStringLiteral("#ffffff")));
        painter->setPen(selected ? QColor(QStringLiteral("#fb7299"))
                                 : QColor(QStringLiteral("#18191c")));
        painter->drawText(option.rect.adjusted(10, 0, -10, 0),
                          Qt::AlignVCenter | Qt::AlignLeft,
                          index.data(Qt::DisplayRole).toString());
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(26, size.height()));
        return size;
    }
};

QIcon playerPlayIcon()
{
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    QPainterPath path;
    path.moveTo(17, 11);
    path.lineTo(37, 24);
    path.lineTo(17, 37);
    path.closeSubpath();
    painter.drawPath(path);
    return QIcon(pixmap);
}

QIcon playerPauseIcon()
{
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawRoundedRect(QRectF(14, 11, 7, 26), 2, 2);
    painter.drawRoundedRect(QRectF(27, 11, 7, 26), 2, 2);
    return QIcon(pixmap);
}

QIcon playerFullscreenIcon(bool fullscreen)
{
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(Qt::white);
    pen.setWidthF(2.6);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);

    if (!fullscreen) {
        // 四个角朝外：进入全屏
        painter.drawLine(QPointF(14, 21), QPointF(14, 14));
        painter.drawLine(QPointF(14, 14), QPointF(21, 14));
        painter.drawLine(QPointF(27, 14), QPointF(34, 14));
        painter.drawLine(QPointF(34, 14), QPointF(34, 21));
        painter.drawLine(QPointF(14, 27), QPointF(14, 34));
        painter.drawLine(QPointF(14, 34), QPointF(21, 34));
        painter.drawLine(QPointF(27, 34), QPointF(34, 34));
        painter.drawLine(QPointF(34, 34), QPointF(34, 27));
    } else {
        // 四个角朝内：退出全屏
        painter.drawLine(QPointF(21, 20), QPointF(14, 20));
        painter.drawLine(QPointF(20, 21), QPointF(20, 14));
        painter.drawLine(QPointF(27, 20), QPointF(34, 20));
        painter.drawLine(QPointF(28, 21), QPointF(28, 14));
        painter.drawLine(QPointF(21, 28), QPointF(14, 28));
        painter.drawLine(QPointF(20, 27), QPointF(20, 34));
        painter.drawLine(QPointF(27, 28), QPointF(34, 28));
        painter.drawLine(QPointF(28, 27), QPointF(28, 34));
    }
    return QIcon(pixmap);
}

QIcon playerVolumeIcon(bool muted)
{
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    QPainterPath speaker;
    speaker.moveTo(8, 18);
    speaker.lineTo(16, 18);
    speaker.lineTo(24, 11);
    speaker.lineTo(24, 37);
    speaker.lineTo(16, 30);
    speaker.lineTo(8, 30);
    speaker.closeSubpath();
    painter.drawPath(speaker);

    QPen wavePen(Qt::white);
    wavePen.setWidthF(2.5);
    wavePen.setCapStyle(Qt::RoundCap);
    painter.setPen(wavePen);
    painter.setBrush(Qt::NoBrush);
    if (muted) {
        painter.drawLine(QPointF(29, 18), QPointF(39, 30));
        painter.drawLine(QPointF(39, 18), QPointF(29, 30));
    } else {
        painter.drawArc(QRectF(25, 16, 13, 16), -55 * 16, 110 * 16);
        painter.drawArc(QRectF(25, 11, 20, 26), -55 * 16, 110 * 16);
    }
    return QIcon(pixmap);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_client(new BiliClient(this))
    , m_imageLoader(new ImageLoader(this))
    , m_proxy(new LocalMediaProxy(this))
    , m_player(new QMediaPlayer(this))
    , m_audio(new QAudioOutput(this))
    , m_audioPlayer(new QMediaPlayer(this))
    , m_dashAudio(new QAudioOutput(this))
{
    m_player->setObjectName(QStringLiteral("mediaPlayer"));
    m_player->setAudioOutput(m_audio);
    m_audio->setVolume(0.8f);
    m_audioPlayer->setObjectName(QStringLiteral("audioPlayer"));
    m_audioPlayer->setAudioOutput(m_dashAudio);
    m_dashAudio->setVolume(0.8f);

    setupUi();
    updateAccountUi();

    if (!m_proxy->start()) {
        statusBar()->showMessage(QStringLiteral("本地播放代理启动失败，视频将无法播放"));
    } else {
        statusBar()->showMessage(QStringLiteral("点击视频卡片打开并播放，顶部可搜索或切换分类"));
    }

    refreshAccount();
    loadRecommend(false);
}

MainWindow::~MainWindow()
{
    if (m_player) {
        m_player->stop();
        m_player->setSource(QUrl());
    }
    if (m_client)
        m_client->persistCookies();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_player) {
        m_player->stop();
        m_player->setSource(QUrl());
    }
    if (m_client)
        m_client->persistCookies();
    if (m_fullscreenWindow) {
        m_fullscreenWindow->removeEventFilter(this);
        m_fullscreenWindow->close();
        delete m_fullscreenWindow;
        m_fullscreenWindow = nullptr;
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::setupUi()
{
    setWindowTitle(QStringLiteral("bilibili - bili-qt"));
    setMinimumSize(1024, 680);
    resize(1280, 800);

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("centralWidget"));
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(createHeader(central));

    m_stack = new QStackedWidget(central);
    m_stack->setObjectName(QStringLiteral("mainStack"));

    m_browsePage = new QWidget(m_stack);
    m_browsePage->setObjectName(QStringLiteral("browsePage"));
    setupBrowsePage(m_browsePage);

    m_videoPage = new QWidget(m_stack);
    m_videoPage->setObjectName(QStringLiteral("videoPage"));
    setupVideoPage(m_videoPage);

    m_stack->addWidget(m_browsePage);
    m_stack->addWidget(m_videoPage);
    m_stack->setCurrentWidget(m_browsePage);
    root->addWidget(m_stack, 1);

    setCentralWidget(central);
    statusBar();
}

QWidget *MainWindow::createHeader(QWidget *parent)
{
    auto *header = new QFrame(parent);
    header->setObjectName(QStringLiteral("topBar"));
    header->setFixedHeight(64);

    auto *layout = new QHBoxLayout(header);
    layout->setContentsMargins(24, 0, 24, 0);
    layout->setSpacing(14);

    auto *logo = new QLabel(QStringLiteral("bilibili"), header);
    logo->setObjectName(QStringLiteral("logo"));
    layout->addWidget(logo);

    auto *homeButton = new QPushButton(QStringLiteral("首页"), header);
    homeButton->setObjectName(QStringLiteral("navButtonActive"));
    homeButton->setCursor(Qt::PointingHandCursor);
    connect(homeButton, &QPushButton::clicked, this, &MainWindow::goHome);
    layout->addWidget(homeButton);

    const QStringList disabledNav = {QStringLiteral("番剧"), QStringLiteral("直播")};
    for (const QString &name : disabledNav) {
        auto *button = new QPushButton(name, header);
        button->setObjectName(QStringLiteral("navButton"));
        button->setEnabled(false);
        button->setToolTip(QStringLiteral("当前版本暂未接入"));
        layout->addWidget(button);
    }

    layout->addStretch(1);

    m_searchEdit = new QLineEdit(header);
    m_searchEdit->setObjectName(QStringLiteral("searchEdit"));
    m_searchEdit->setPlaceholderText(QStringLiteral("搜索视频、UP主"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setFixedWidth(360);
    QAction *searchAction =
        m_searchEdit->addAction(makeSearchIcon(), QLineEdit::TrailingPosition);
    if (searchAction) {
        searchAction->setToolTip(QStringLiteral("搜索"));
        connect(searchAction, &QAction::triggered, this, &MainWindow::startSearch);
    }
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &MainWindow::startSearch);
    layout->addWidget(m_searchEdit);

    layout->addStretch(1);

    auto *accountLayout = new QHBoxLayout;
    accountLayout->setSpacing(8);

    m_avatarLabel = new QLabel(header);
    m_avatarLabel->setObjectName(QStringLiteral("avatarLabel"));
    m_avatarLabel->setFixedSize(36, 36);
    m_avatarLabel->setAlignment(Qt::AlignCenter);
    accountLayout->addWidget(m_avatarLabel);

    m_accountLabel = new QLabel(QStringLiteral("未登录"), header);
    m_accountLabel->setObjectName(QStringLiteral("accountLabel"));
    m_accountLabel->setMaximumWidth(130);
    accountLayout->addWidget(m_accountLabel);

    m_loginButton = new QPushButton(QStringLiteral("登录"), header);
    m_loginButton->setObjectName(QStringLiteral("loginButton"));
    m_loginButton->setCursor(Qt::PointingHandCursor);
    connect(m_loginButton, &QPushButton::clicked, this, &MainWindow::openLogin);
    accountLayout->addWidget(m_loginButton);

    m_logoutButton = new QPushButton(QStringLiteral("退出"), header);
    m_logoutButton->setObjectName(QStringLiteral("linkButton"));
    m_logoutButton->setCursor(Qt::PointingHandCursor);
    m_logoutButton->setVisible(false);
    connect(m_logoutButton, &QPushButton::clicked, this, &MainWindow::logout);
    accountLayout->addWidget(m_logoutButton);

    layout->addLayout(accountLayout);
    return header;
}

void MainWindow::setupBrowsePage(QWidget *parent)
{
    auto *layout = new QVBoxLayout(parent);
    layout->setContentsMargins(24, 14, 24, 12);
    layout->setSpacing(14);

    auto *chipLayout = new QHBoxLayout;
    chipLayout->setSpacing(8);

    m_categoryGroup = new QButtonGroup(this);
    m_categoryGroup->setExclusive(true);

    const QList<QPair<QString, int>> categories = {
        {QStringLiteral("推荐"), kRecommendCategoryId},
        {QStringLiteral("热门"), 0},
        {QStringLiteral("动画"), 1},
        {QStringLiteral("音乐"), 3},
        {QStringLiteral("舞蹈"), 129},
        {QStringLiteral("游戏"), 4},
        {QStringLiteral("知识"), 36},
        {QStringLiteral("科技"), 188},
        {QStringLiteral("美食"), 211},
        {QStringLiteral("鬼畜"), 119},
        {QStringLiteral("娱乐"), 5},
        {QStringLiteral("影视"), 181}
    };

    for (const QPair<QString, int> &category : categories) {
        auto *chip = new QPushButton(category.first, parent);
        chip->setObjectName(QStringLiteral("categoryChip"));
        chip->setCheckable(true);
        chip->setCursor(Qt::PointingHandCursor);
        m_categoryGroup->addButton(chip, category.second);
        chipLayout->addWidget(chip);
    }
    chipLayout->addStretch(1);
    layout->addLayout(chipLayout);

    connect(m_categoryGroup, &QButtonGroup::idClicked, this, &MainWindow::onCategoryClicked);
    checkCategory(kRecommendCategoryId);

    auto *scroll = new QScrollArea(parent);
    m_browseScroll = scroll;
    scroll->setObjectName(QStringLiteral("browseScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("gridContainer"));
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 24);
    contentLayout->setSpacing(18);

    m_grid = new VideoGrid(m_imageLoader, content);
    m_grid->setObjectName(QStringLiteral("videoGrid"));
    m_grid->setEmptyText(QStringLiteral("正在加载..."));
    contentLayout->addWidget(m_grid);

    contentLayout->addStretch(1);

    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    connect(m_grid, &VideoGrid::videoActivated, this, &MainWindow::openVideo);
    if (m_browseScroll) {
        connect(m_browseScroll->verticalScrollBar(), &QScrollBar::valueChanged, this,
                [this](int) { maybeLoadMore(); });
    }
}

void MainWindow::setupVideoPage(QWidget *parent)
{
    auto *pageLayout = new QVBoxLayout(parent);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);

    m_videoScroll = new QScrollArea(parent);
    m_videoScroll->setObjectName(QStringLiteral("videoScroll"));
    m_videoScroll->setWidgetResizable(true);
    m_videoScroll->setFrameShape(QFrame::NoFrame);

    auto *holder = new QWidget(m_videoScroll);
    holder->setObjectName(QStringLiteral("videoHolder"));
    auto *holderLayout = new QHBoxLayout(holder);
    holderLayout->setContentsMargins(0, 0, 0, 0);
    holderLayout->setSpacing(0);

    auto *content = new QWidget(holder);
    content->setObjectName(QStringLiteral("videoContent"));
    content->setFixedWidth(960);

    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 14, 16, 28);
    layout->setSpacing(12);
    m_videoContentLayout = layout;

    m_backButton = new QPushButton(QStringLiteral("← 返回"), content);
    m_backButton->setObjectName(QStringLiteral("backButton"));
    m_backButton->setCursor(Qt::PointingHandCursor);
    connect(m_backButton, &QPushButton::clicked, this, &MainWindow::backToBrowse);
    layout->addWidget(m_backButton, 0, Qt::AlignLeft);

    m_titleLabel = new QLabel(QStringLiteral("正在加载视频信息..."), content);
    m_titleLabel->setObjectName(QStringLiteral("videoTitle"));
    m_titleLabel->setWordWrap(true);
    m_titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_titleLabel);

    m_metaLabel = new QLabel(content);
    m_metaLabel->setObjectName(QStringLiteral("videoMeta"));
    m_metaLabel->setWordWrap(true);
    layout->addWidget(m_metaLabel);

    auto *selectors = new QHBoxLayout;
    selectors->setSpacing(8);

    m_pageLabel = new QLabel(QStringLiteral("分P"), content);
    m_pageLabel->setObjectName(QStringLiteral("selectorLabel"));
    selectors->addWidget(m_pageLabel);
    m_pageCombo = new QComboBox(content);
    m_pageCombo->setObjectName(QStringLiteral("pageCombo"));
    m_pageCombo->setMinimumWidth(260);
    m_pageCombo->setMaximumWidth(320);
    m_pageCombo->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    selectors->addWidget(m_pageCombo);
    m_pageLabel->setVisible(false);
    m_pageCombo->setVisible(false);

    m_danmakuCheck = new QCheckBox(QStringLiteral("弹幕"), content);
    m_danmakuCheck->setChecked(true);
    selectors->addWidget(m_danmakuCheck);
    selectors->addStretch(1);
    layout->addLayout(selectors);

    m_videoSurface = new VideoSurface(content);
    m_videoSurface->setObjectName(QStringLiteral("videoSurface"));
    m_videoSurface->setFixedHeight(480);
    m_videoSurface->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_player->setVideoSink(m_videoSurface->videoSink());
    layout->addWidget(m_videoSurface);

    auto *playerOverlay = new QVBoxLayout(m_videoSurface);
    playerOverlay->setContentsMargins(0, 0, 0, 0);
    playerOverlay->setSpacing(0);

    auto *playerTopBar = new QWidget(m_videoSurface);
    m_playerTopBar = playerTopBar;
    playerTopBar->setObjectName(QStringLiteral("playerTopBar"));
    playerTopBar->setAttribute(Qt::WA_StyledBackground, true);
    playerTopBar->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    playerTopBar->setFixedHeight(58);
    auto *playerTopLayout = new QHBoxLayout(playerTopBar);
    playerTopLayout->setContentsMargins(14, 10, 14, 8);
    playerTopLayout->setSpacing(8);
    m_playerAvatarLabel = new QLabel(playerTopBar);
    m_playerAvatarLabel->setObjectName(QStringLiteral("playerAvatar"));
    m_playerAvatarLabel->setFixedSize(34, 34);
    m_playerAvatarLabel->setPixmap(makeAvatarPlaceholder(
        34, QStringLiteral("UP"), QColor(QStringLiteral("#4b4f56")),
        QColor(QStringLiteral("#ffffff"))));
    playerTopLayout->addWidget(m_playerAvatarLabel);
    m_playerAuthorLabel = new QLabel(playerTopBar);
    m_playerAuthorLabel->setObjectName(QStringLiteral("playerAuthor"));
    playerTopLayout->addWidget(m_playerAuthorLabel);
    auto *playerRole = new QLabel(QStringLiteral("UP主"), playerTopBar);
    playerRole->setObjectName(QStringLiteral("playerRole"));
    playerTopLayout->addWidget(playerRole);
    playerTopLayout->addStretch(1);
    playerOverlay->addWidget(playerTopBar);
    playerOverlay->addStretch(1);

    m_centerPlayButton = new QPushButton(m_videoSurface);
    m_centerPlayButton->setObjectName(QStringLiteral("playerCenterPlay"));
    m_centerPlayButton->setFixedSize(68, 68);
    m_centerPlayButton->setIconSize(QSize(34, 34));
    m_centerPlayButton->setIcon(playerPlayIcon());
    m_centerPlayButton->setToolTip(QStringLiteral("播放"));
    m_centerPlayButton->setCursor(Qt::PointingHandCursor);
    m_centerPlayButton->setVisible(false);
    connect(m_centerPlayButton, &QPushButton::clicked, this, &MainWindow::togglePlayback);
    playerOverlay->addWidget(m_centerPlayButton, 0, Qt::AlignCenter);
    playerOverlay->addStretch(1);

    auto *playerBottomBar = new QWidget(m_videoSurface);
    m_playerBottomBar = playerBottomBar;
    playerBottomBar->setObjectName(QStringLiteral("playerBottomBar"));
    playerBottomBar->setAttribute(Qt::WA_StyledBackground, true);
    auto *playerBottomLayout = new QVBoxLayout(playerBottomBar);
    playerBottomLayout->setContentsMargins(14, 0, 14, 10);
    playerBottomLayout->setSpacing(5);

    m_playerTitleLabel = new QLabel(playerBottomBar);
    m_playerTitleLabel->setObjectName(QStringLiteral("playerTitle"));
    m_playerTitleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    playerBottomLayout->addWidget(m_playerTitleLabel);

    m_positionSlider = new ClickableSlider(Qt::Horizontal, playerBottomBar);
    m_positionSlider->setObjectName(QStringLiteral("playerProgress"));
    m_positionSlider->setRange(0, 0);
    playerBottomLayout->addWidget(m_positionSlider);

    auto *controls = new QHBoxLayout;
    controls->setSpacing(6);

    m_playButton = new QPushButton(playerBottomBar);
    m_playButton->setObjectName(QStringLiteral("playerIconButton"));
    m_playButton->setFixedSize(36, 36);
    m_playButton->setIconSize(QSize(20, 20));
    m_playButton->setIcon(playerPlayIcon());
    m_playButton->setToolTip(QStringLiteral("播放"));
    m_playButton->setCursor(Qt::PointingHandCursor);
    controls->addWidget(m_playButton);

    m_timeLabel = new QLabel(QStringLiteral("00:00 / --:--"), playerBottomBar);
    m_timeLabel->setObjectName(QStringLiteral("playerTime"));
    m_timeLabel->setMinimumWidth(108);
    controls->addWidget(m_timeLabel);

    m_segmentLabel = new QLabel(playerBottomBar);
    m_segmentLabel->setObjectName(QStringLiteral("playerSegment"));
    controls->addWidget(m_segmentLabel);

    m_qualityCombo = new QComboBox(playerBottomBar);
    m_qualityCombo->setObjectName(QStringLiteral("playerQuality"));
    m_qualityCombo->setFixedWidth(150);
    m_qualityCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    controls->addWidget(m_qualityCombo);

    // 播放器里的下拉框是深色半透明样式、白色文字；弹出列表是独立顶层窗口，
    // 会继承这份白色文字却配白色背景，看起来一片空白。样式表的选择器无法作用到
    // 弹出列表，这里直接换成自绘 delegate，固定使用浅底深字。
    m_qualityCombo->setItemDelegate(new QualityItemDelegate(m_qualityCombo));
    if (QAbstractItemView *qualityView = m_qualityCombo->view()) {
        qualityView->setStyleSheet(QStringLiteral(
            "QAbstractItemView { background: #ffffff; border: 1px solid #e3e5e7;"
            " outline: none; }"));
        qualityView->setMinimumWidth(160);
    }

    controls->addStretch(1);

    m_muteButton = new QPushButton(playerBottomBar);
    m_muteButton->setObjectName(QStringLiteral("playerIconButton"));
    m_muteButton->setFixedSize(36, 36);
    m_muteButton->setIconSize(QSize(20, 20));
    m_muteButton->setIcon(playerVolumeIcon(false));
    m_muteButton->setToolTip(QStringLiteral("静音"));
    m_muteButton->setCursor(Qt::PointingHandCursor);
    controls->addWidget(m_muteButton);

    m_volumeSlider = new ClickableSlider(Qt::Horizontal, playerBottomBar);
    m_volumeSlider->setObjectName(QStringLiteral("playerVolume"));
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(80);
    m_volumeSlider->setFixedWidth(110);
    controls->addWidget(m_volumeSlider);

    m_fullscreenButton = new QPushButton(playerBottomBar);
    m_fullscreenButton->setObjectName(QStringLiteral("playerIconButton"));
    m_fullscreenButton->setFixedSize(36, 36);
    m_fullscreenButton->setIconSize(QSize(20, 20));
    m_fullscreenButton->setIcon(playerFullscreenIcon(false));
    m_fullscreenButton->setToolTip(QStringLiteral("全屏"));
    m_fullscreenButton->setCursor(Qt::PointingHandCursor);
    controls->addWidget(m_fullscreenButton);

    playerBottomLayout->addLayout(controls);
    playerOverlay->addWidget(playerBottomBar);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    m_likeButton = new QPushButton(QStringLiteral("点赞"), content);
    m_likeButton->setObjectName(QStringLiteral("actionButton"));
    m_likeButton->setCursor(Qt::PointingHandCursor);
    m_coinButton = new QPushButton(QStringLiteral("投币"), content);
    m_coinButton->setObjectName(QStringLiteral("actionButton"));
    m_coinButton->setCursor(Qt::PointingHandCursor);
    m_favoriteButton = new QPushButton(QStringLiteral("收藏"), content);
    m_favoriteButton->setObjectName(QStringLiteral("actionButton"));
    m_favoriteButton->setCursor(Qt::PointingHandCursor);
    actions->addWidget(m_likeButton);
    actions->addWidget(m_coinButton);
    actions->addWidget(m_favoriteButton);
    actions->addStretch(1);
    layout->addLayout(actions);

    auto *descTitle = new QLabel(QStringLiteral("简介"), content);
    descTitle->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(descTitle);

    m_descEdit = new QTextEdit(content);
    m_descEdit->setObjectName(QStringLiteral("videoDesc"));
    m_descEdit->setReadOnly(true);
    m_descEdit->setFrameShape(QFrame::NoFrame);
    m_descEdit->setFixedHeight(150);
    m_descEdit->setPlaceholderText(QStringLiteral("视频简介"));
    layout->addWidget(m_descEdit);

    m_commentTitle = new QLabel(QStringLiteral("评论"), content);
    m_commentTitle->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(m_commentTitle);

    m_commentInput = new QTextEdit(content);
    m_commentInput->setObjectName(QStringLiteral("commentInput"));
    m_commentInput->setPlaceholderText(QStringLiteral("发一条友善的评论"));
    m_commentInput->setFixedHeight(78);
    layout->addWidget(m_commentInput);

    auto *commentActions = new QHBoxLayout;
    m_commentStatus = new QLabel(content);
    m_commentStatus->setObjectName(QStringLiteral("commentStatus"));
    m_commentStatus->setWordWrap(true);
    commentActions->addWidget(m_commentStatus, 1);
    m_commentSendButton = new QPushButton(QStringLiteral("发表评论"), content);
    m_commentSendButton->setObjectName(QStringLiteral("loginButton"));
    m_commentSendButton->setCursor(Qt::PointingHandCursor);
    commentActions->addWidget(m_commentSendButton);
    layout->addLayout(commentActions);

    m_commentLayout = new QVBoxLayout;
    m_commentLayout->setSpacing(0);
    layout->addLayout(m_commentLayout);

    m_commentMoreButton = new QPushButton(QStringLiteral("加载更多评论"), content);
    m_commentMoreButton->setObjectName(QStringLiteral("moreButton"));
    m_commentMoreButton->setCursor(Qt::PointingHandCursor);
    m_commentMoreButton->setVisible(false);
    layout->addWidget(m_commentMoreButton, 0, Qt::AlignHCenter);

    holderLayout->addStretch(1);
    holderLayout->addWidget(content, 0, Qt::AlignTop);
    holderLayout->addStretch(1);
    m_videoScroll->setWidget(holder);
    pageLayout->addWidget(m_videoScroll);

    connect(m_playButton, &QPushButton::clicked, this, &MainWindow::togglePlayback);
    connect(m_centerPlayButton, &QPushButton::clicked, this, &MainWindow::togglePlayback);
    connect(m_videoSurface, &VideoSurface::clicked, this, &MainWindow::togglePlayback);
    connect(m_videoSurface, &VideoSurface::doubleClicked, this, &MainWindow::toggleFullscreen);
    connect(m_fullscreenButton, &QPushButton::clicked, this, &MainWindow::toggleFullscreen);
    connect(m_muteButton, &QPushButton::clicked, this, [this]() {
        m_muted = !m_muted;
        m_audio->setMuted(m_muted);
        m_dashAudio->setMuted(m_muted);
        updateMuteIcon();
    });

    connect(m_positionSlider, &QSlider::sliderPressed, this,
            [this]() { m_sliderDragging = true; });
    connect(m_positionSlider, &QSlider::sliderReleased, this, [this]() {
        m_sliderDragging = false;
        m_player->setPosition(m_positionSlider->value());
        if (m_usingDash)
            m_audioPlayer->setPosition(m_positionSlider->value());
    });

    connect(m_volumeSlider, &QSlider::valueChanged, this, [this](int value) {
        const float volume = static_cast<float>(value) / 100.0f;
        m_audio->setVolume(volume);
        m_dashAudio->setVolume(volume);
        if (m_muted && value > 0) {
            m_muted = false;
            m_audio->setMuted(false);
            m_dashAudio->setMuted(false);
            updateMuteIcon();
        }
    });

    connect(m_pageCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &MainWindow::onPageChanged);
    connect(m_qualityCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &MainWindow::onQualityChanged);

    connect(m_likeButton, &QPushButton::clicked, this, &MainWindow::doLike);
    connect(m_coinButton, &QPushButton::clicked, this, &MainWindow::doCoin);
    connect(m_favoriteButton, &QPushButton::clicked, this, &MainWindow::doFavorite);
    connect(m_commentSendButton, &QPushButton::clicked, this, &MainWindow::onCommentSend);
    connect(m_commentMoreButton, &QPushButton::clicked, this, &MainWindow::loadMoreComments);
    connect(m_danmakuCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_videoSurface)
            m_videoSurface->setDanmakuVisible(checked);
    });

    connect(m_audioPlayer, &QMediaPlayer::errorOccurred, this,
            &MainWindow::onDashAudioError);
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this,
            &MainWindow::onMediaStatusChanged);
    connect(m_player, &QMediaPlayer::errorOccurred, this, &MainWindow::onPlayerError);
    connect(m_player, &QMediaPlayer::durationChanged, this, &MainWindow::onDurationChanged);
    connect(m_player, &QMediaPlayer::positionChanged, this, &MainWindow::onPositionChanged);
    connect(m_player, &QMediaPlayer::playbackStateChanged, this,
            &MainWindow::onPlaybackStateChanged);

    {
        QSignalBlocker blocker(m_qualityCombo);
        m_qualityCombo->clear();
        m_qualityCombo->addItem(QStringLiteral("自动"), 80);
    }

    // 鼠标离开画面立刻隐藏控制条；停在画面内 3 秒没有移动也隐藏。
    m_overlayTimer = new QTimer(this);
    m_overlayTimer->setInterval(150);
    connect(m_overlayTimer, &QTimer::timeout, this,
            &MainWindow::updatePlayerOverlayVisibility);
    m_overlayTimer->start();
    m_overlayIdle.start();

    updateTransportUi();
    updateActionButtons();
}

void MainWindow::refreshAccount()
{
    m_client->refreshAccount([this](const AccountInfo &account, const QString &error) {
        m_account = account;
        updateAccountUi();
        if (!error.isEmpty())
            statusBar()->showMessage(QStringLiteral("账号信息刷新失败：%1").arg(error));
    });
}

void MainWindow::updateAccountUi()
{
    if (m_account.loggedIn) {
        const QString name = m_account.uname.isEmpty() ? m_account.mid : m_account.uname;
        m_accountLabel->setText(name);
        m_accountLabel->setToolTip(name);
        m_loginButton->setVisible(false);
        m_logoutButton->setVisible(true);
    } else {
        m_accountLabel->setText(QStringLiteral("未登录"));
        m_accountLabel->setToolTip({});
        m_loginButton->setVisible(true);
        m_logoutButton->setVisible(false);
    }
    updateAvatar();
}

void MainWindow::updateAvatar()
{
    ++m_avatarSerial;
    const int serial = m_avatarSerial;

    if (!m_account.loggedIn) {
        m_avatarLabel->setPixmap(
            makeAvatarPlaceholder(36, QStringLiteral("游"), QColor(QStringLiteral("#e3e5e7")),
                                  QColor(QStringLiteral("#7d838b"))));
        return;
    }

    const QString name = m_account.uname.isEmpty() ? m_account.mid : m_account.uname;
    m_avatarLabel->setPixmap(
        makeAvatarPlaceholder(36, name.isEmpty() ? QStringLiteral("我") : name,
                              QColor(QStringLiteral("#ffe4ec")),
                              QColor(QStringLiteral("#fb7299"))));

    if (m_account.face.isEmpty())
        return;

    m_imageLoader->load(
        m_account.face, this,
        [this, serial](const QPixmap &pixmap) {
            if (serial != m_avatarSerial || pixmap.isNull())
                return;
            m_avatarLabel->setPixmap(makeCircularPixmap(pixmap, 36));
        },
        QSize(80, 80));
}

void MainWindow::openLogin()
{
    LoginDialog dialog(m_client, this);
    if (dialog.exec() == QDialog::Accepted) {
        statusBar()->showMessage(QStringLiteral("登录成功，正在刷新账号信息..."));
        refreshAccount();
        loadInteractionState();
    }
}

void MainWindow::logout()
{
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, QStringLiteral("退出登录"), QStringLiteral("确定退出当前账号吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    m_client->logout();
    m_account = {};
    updateAccountUi();
    statusBar()->showMessage(QStringLiteral("已退出登录"));
    refreshAccount();
}

void MainWindow::goHome()
{
    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    m_searchKeyword.clear();
    m_searchTids = 0;
    if (m_searchEdit)
        m_searchEdit->clear();
    checkCategory(kRecommendCategoryId);
    loadRecommend(false);
    showBrowsePage();
}

void MainWindow::showBrowsePage()
{
    m_stack->setCurrentWidget(m_browsePage);
}

void MainWindow::showVideoPage()
{
    m_stack->setCurrentWidget(m_videoPage);
    if (m_videoScroll)
        m_videoScroll->verticalScrollBar()->setValue(0);
    setPlayerOverlayVisible(true);
    m_overlayIdle.restart();
    m_lastCursorPos = QPoint(-1, -1);
}

void MainWindow::leaveVideoPage()
{
    if (m_stack->currentWidget() != m_videoPage)
        return;

    exitFullscreen();

    ++m_detailSerial;
    m_detailLoading = false;
    m_autoPlayPending = false;
    m_detailLoaded = false;
    m_selectedBvid.clear();
    clearPlayback();
    clearCommentsUi();
    showBrowsePage();
}

void MainWindow::backToBrowse()
{
    if (m_stack->currentWidget() != m_videoPage)
        return;
    leaveVideoPage();
    statusBar()->showMessage(QStringLiteral("已返回视频列表"));
}

void MainWindow::openVideo(const QString &bvid)
{
    if (bvid.isEmpty())
        return;

    const int serial = ++m_detailSerial;
    m_selectedBvid = bvid;
    m_detail = {};
    m_detailLoaded = false;
    m_detailLoading = true;
    m_autoPlayPending = true;
    clearPlayback();
    clearCommentsUi();

    {
        QSignalBlocker blocker(m_pageCombo);
        m_pageCombo->clear();
    }
    m_pageLabel->setVisible(false);
    m_pageCombo->setVisible(false);

    {
        QSignalBlocker blocker(m_qualityCombo);
        m_qualityCombo->clear();
        m_qualityCombo->addItem(QStringLiteral("自动"), 80);
        m_qualityCombo->setCurrentIndex(0);
    }
    m_qualityReady = false;
    m_activeQn = 0;
    updateActionButtons();
    m_titleLabel->setText(QStringLiteral("正在加载视频信息..."));
    m_metaLabel->clear();
    m_descEdit->clear();
    m_segmentLabel->clear();
    ++m_playerAuthorSerial;
    if (m_playerTitleLabel) {
        m_playerTitleLabel->clear();
        m_playerTitleLabel->setToolTip({});
    }
    if (m_playerAuthorLabel)
        m_playerAuthorLabel->clear();
    if (m_playerAvatarLabel) {
        m_playerAvatarLabel->setPixmap(makeAvatarPlaceholder(
            34, QStringLiteral("UP"), QColor(QStringLiteral("#4b4f56")),
            QColor(QStringLiteral("#ffffff"))));
    }
    if (m_centerPlayButton)
        m_centerPlayButton->hide();
    showVideoPage();
    statusBar()->showMessage(QStringLiteral("正在加载视频信息..."));

    m_client->loadVideoDetail(
        bvid, [this, bvid, serial](const VideoDetail &detail, const QString &error) {
            if (serial != m_detailSerial || bvid != m_selectedBvid)
                return;

            m_detailLoading = false;
            if (!error.isEmpty()) {
                m_autoPlayPending = false;
                m_titleLabel->setText(QStringLiteral("视频信息加载失败"));
                statusBar()->showMessage(error);
                showUserError(QStringLiteral("加载失败"), error);
                return;
            }

            m_detail = detail;
            m_detailLoaded = true;
            showVideoDetail(detail);

            const bool autoPlayNow = m_autoPlayPending;
            m_autoPlayPending = false;
            if (autoPlayNow)
                startPlayback(80, false);
        });
}

void MainWindow::startSearch()
{
    const QString keyword = m_searchEdit->text().trimmed();
    if (keyword.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("请输入搜索关键词"));
        return;
    }

    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    m_searchKeyword = keyword;
    m_searchTids = 0;
    clearCategorySelection();
    showBrowsePage();
    loadSearchPage(1, true);
}

void MainWindow::onCategoryClicked(int id)
{
    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    if (id == kRecommendCategoryId) {
        m_searchKeyword.clear();
        m_searchTids = 0;
        m_searchEdit->clear();
        loadRecommend(false);
        showBrowsePage();
        return;
    }

    if (id == 0) {
        m_searchKeyword.clear();
        m_searchTids = 0;
        m_searchEdit->clear();
        loadPopular(false);
        showBrowsePage();
        return;
    }

    QAbstractButton *button = m_categoryGroup->button(id);
    if (!button)
        return;

    m_searchKeyword = button->text();
    m_searchTids = id;
    m_searchEdit->setText(m_searchKeyword);
    loadSearchPage(1, true);
    showBrowsePage();
}

void MainWindow::clearCategorySelection()
{
    m_categoryGroup->setExclusive(false);
    for (QAbstractButton *button : m_categoryGroup->buttons())
        button->setChecked(false);
    m_categoryGroup->setExclusive(true);
}

void MainWindow::checkCategory(int id)
{
    if (!m_categoryGroup)
        return;
    if (QAbstractButton *button = m_categoryGroup->button(id)) {
        m_categoryGroup->setExclusive(false);
        button->setChecked(true);
        m_categoryGroup->setExclusive(true);
    }
}

void MainWindow::checkPopularCategory()
{
    checkCategory(0);
}

void MainWindow::loadRecommend(bool more)
{
    if (more) {
        if (m_browseMode != BrowseMode::Recommend || m_recommendLoading)
            return;
    } else {
        m_browseMode = BrowseMode::Recommend;
        m_searchLoading = false;
        m_popularLoading = false;
        m_recommendIndex = 0;
        m_recommendHasMore = false;
        m_seen.clear();
        m_searchKeyword.clear();
        m_searchTids = 0;
        if (m_searchEdit)
            m_searchEdit->clear();
        checkCategory(kRecommendCategoryId);
        m_grid->setEmptyText(QStringLiteral("正在加载推荐视频..."));
        m_grid->clear();
    }

    const int index = more ? m_recommendIndex + 1 : 1;
    const int serial = ++m_loadSerial;
    m_recommendLoading = true;
    statusBar()->showMessage(more ? QStringLiteral("正在加载更多推荐视频...")
                                  : QStringLiteral("正在加载推荐视频..."));

    m_client->loadRecommend(
        index, [this, serial, index, more](const QList<VideoItem> &videos,
                                           const QString &error) {
            if (serial != m_loadSerial)
                return;

            m_recommendLoading = false;
            if (!error.isEmpty()) {
                statusBar()->showMessage(error);
                if (m_grid->count() == 0)
                    m_grid->setEmptyText(QStringLiteral("推荐加载失败，请稍后重试"));
                return;
            }

            QList<VideoItem> fresh;
            for (const VideoItem &video : videos) {
                if (video.bvid.isEmpty() || m_seen.contains(video.bvid))
                    continue;
                m_seen.insert(video.bvid);
                fresh.append(video);
            }
            m_grid->addVideos(fresh);
            m_recommendIndex = index;
            // 服务端按 fresh_idx 分页，即使这一页全是重复条目也继续往下取。
            m_recommendHasMore = !videos.isEmpty();

            if (m_grid->count() == 0) {
                m_grid->setEmptyText(more ? QStringLiteral("没有更多推荐视频")
                                          : QStringLiteral("暂时没有可显示的推荐视频"));
                statusBar()->showMessage(QStringLiteral("没有可显示的推荐视频"));
            } else if (fresh.isEmpty() && more) {
                statusBar()->showMessage(QStringLiteral("本页推荐与已加载内容重复，继续下滑加载"));
            } else {
                statusBar()->showMessage(
                    QStringLiteral("推荐已更新，已显示 %1 条").arg(m_grid->count()));
            }
        });
}

void MainWindow::loadPopular(bool more)
{
    if (more) {
        if (m_browseMode != BrowseMode::Popular || m_popularLoading)
            return;
    } else {
        m_browseMode = BrowseMode::Popular;
        m_searchLoading = false;
        m_recommendLoading = false;
        m_popularPage = 0;
        m_popularHasMore = false;
        m_seen.clear();
        m_searchKeyword.clear();
        m_searchTids = 0;
        if (m_searchEdit)
            m_searchEdit->clear();
        checkPopularCategory();
        m_grid->setEmptyText(QStringLiteral("正在加载热门视频..."));
        m_grid->clear();
    }

    const int page = more ? m_popularPage + 1 : 1;
    const int serial = ++m_loadSerial;
    m_popularLoading = true;
    if (!more)
        statusBar()->showMessage(QStringLiteral("正在加载热门视频..."));
    else
        statusBar()->showMessage(QStringLiteral("正在加载更多热门视频..."));

    m_client->loadPopular(
        page, [this, serial, page, more](const QList<VideoItem> &videos,
                                         const QString &error) {
            if (serial != m_loadSerial)
                return;

            m_popularLoading = false;
            if (!error.isEmpty()) {
                statusBar()->showMessage(error);
                if (m_grid->count() == 0)
                    m_grid->setEmptyText(QStringLiteral("热门加载失败，请稍后重试"));
                return;
            }

            QList<VideoItem> fresh;
            for (const VideoItem &video : videos) {
                if (video.bvid.isEmpty() || m_seen.contains(video.bvid))
                    continue;
                m_seen.insert(video.bvid);
                fresh.append(video);
            }
            m_grid->addVideos(fresh);
            m_popularPage = page;
            m_popularHasMore = !fresh.isEmpty();

            if (m_grid->count() == 0) {
                m_grid->setEmptyText(more ? QStringLiteral("没有更多热门视频")
                                          : QStringLiteral("暂时没有可显示的视频"));
                statusBar()->showMessage(QStringLiteral("没有可显示的热门视频"));
            } else if (fresh.isEmpty() && more) {
                statusBar()->showMessage(QStringLiteral("没有更多热门视频"));
            } else {
                statusBar()->showMessage(QStringLiteral("热门视频已更新"));
            }
        });
}

void MainWindow::loadSearchPage(int page, bool resetSearch)
{
    if (m_searchKeyword.isEmpty())
        return;
    if (!resetSearch && (m_browseMode != BrowseMode::Search || m_searchLoading))
        return;

    if (resetSearch) {
        m_browseMode = BrowseMode::Search;
        m_popularLoading = false;
        m_recommendLoading = false;
        m_searchPage = 0;
        m_searchHasMore = false;
        m_seen.clear();
        m_grid->setEmptyText(QStringLiteral("正在搜索..."));
        m_grid->clear();
    }

    const int serial = ++m_loadSerial;
    m_searchLoading = true;
    statusBar()->showMessage(QStringLiteral("正在搜索..."));

    m_client->searchVideos(
        m_searchKeyword, page,
        [this, serial, page](const QList<VideoItem> &videos, const QString &error) {
            if (serial != m_loadSerial)
                return;

            m_searchLoading = false;
            if (!error.isEmpty()) {
                statusBar()->showMessage(error);
                if (m_grid->count() == 0)
                    m_grid->setEmptyText(QStringLiteral("搜索失败，请稍后重试"));
                showUserError(QStringLiteral("搜索失败"), error);
                return;
            }

            QList<VideoItem> fresh;
            for (const VideoItem &video : videos) {
                if (video.bvid.isEmpty() || m_seen.contains(video.bvid))
                    continue;
                m_seen.insert(video.bvid);
                fresh.append(video);
            }
            m_grid->addVideos(fresh);
            m_searchPage = page;
            m_searchHasMore = !fresh.isEmpty();

            if (m_grid->count() == 0) {
                m_grid->setEmptyText(QStringLiteral("没有找到相关视频"));
                statusBar()->showMessage(QStringLiteral("没有找到相关视频"));
            } else if (fresh.isEmpty() && page > 1) {
                statusBar()->showMessage(QStringLiteral("没有更多搜索结果"));
            } else {
                statusBar()->showMessage(
                    QStringLiteral("搜索完成，已显示 %1 条结果").arg(m_grid->count()));
            }
        },
        m_searchTids);
}

void MainWindow::loadMore()
{
    if (m_stack->currentWidget() != m_browsePage)
        return;

    if (m_browseMode == BrowseMode::Search) {
        if (m_searchLoading || !m_searchHasMore)
            return;
        loadSearchPage(m_searchPage + 1, false);
    } else if (m_browseMode == BrowseMode::Recommend) {
        if (m_recommendLoading || !m_recommendHasMore)
            return;
        loadRecommend(true);
    } else {
        if (m_popularLoading || !m_popularHasMore)
            return;
        loadPopular(true);
    }
}

void MainWindow::maybeLoadMore()
{
    if (!m_browseScroll || m_stack->currentWidget() != m_browsePage)
        return;
    if (!m_popularHasMore && !m_searchHasMore && !m_recommendHasMore)
        return;

    QScrollBar *bar = m_browseScroll->verticalScrollBar();
    if (bar->maximum() <= 0)
        return;
    if (bar->value() >= bar->maximum() - 500)
        loadMore();
}

void MainWindow::showVideoDetail(const VideoDetail &detail)
{
    m_titleLabel->setText(detail.video.title);

    QStringList meta;
    if (!detail.video.author.isEmpty())
        meta.append(detail.video.author);
    meta.append(QStringLiteral("%1播放").arg(util::formatCount(detail.views)));
    meta.append(QStringLiteral("%1弹幕").arg(util::formatCount(detail.danmaku)));
    const QString date = util::formatDate(detail.video.pubdate);
    if (!date.isEmpty())
        meta.append(date);
    m_metaLabel->setText(meta.join(QStringLiteral(" · ")));
    m_descEdit->setPlainText(detail.desc.isEmpty() ? QStringLiteral("（无简介）") : detail.desc);

    if (m_playerTitleLabel) {
        m_playerTitleLabel->ensurePolished();
        const QString shown =
            QFontMetrics(m_playerTitleLabel->font())
                .elidedText(detail.video.title, Qt::ElideRight, 820);
        m_playerTitleLabel->setText(shown);
        m_playerTitleLabel->setToolTip(detail.video.title);
    }
    if (m_playerAuthorLabel) {
        m_playerAuthorLabel->setText(detail.video.author);
        m_playerAuthorLabel->setToolTip(detail.video.author);
    }
    if (m_playerAvatarLabel) {
        const int serial = ++m_playerAuthorSerial;
        const QString author = detail.video.author;
        m_playerAvatarLabel->setPixmap(makeAvatarPlaceholder(
            34, author.isEmpty() ? QStringLiteral("UP") : author.left(1),
            QColor(QStringLiteral("#4b4f56")), QColor(QStringLiteral("#ffffff"))));
        if (!detail.video.authorFace.isEmpty()) {
            m_imageLoader->load(
                detail.video.authorFace, m_playerAvatarLabel,
                [this, serial](const QPixmap &pixmap) {
                    if (serial == m_playerAuthorSerial && !pixmap.isNull()
                        && m_playerAvatarLabel) {
                        m_playerAvatarLabel->setPixmap(makeCircularPixmap(pixmap, 34));
                    }
                },
                QSize(80, 80));
        }
    }

    {
        QSignalBlocker blocker(m_pageCombo);
        m_pageCombo->clear();
        for (int i = 0; i < detail.pages.size(); ++i) {
            const VideoPage &page = detail.pages.at(i);
            QString label;
            if (detail.pages.size() > 1)
                label = QStringLiteral("P%1  %2").arg(i + 1).arg(page.part);
            else
                label = page.part.isEmpty() ? detail.video.title : page.part;
            m_pageCombo->addItem(label, page.cid);
        }
        if (m_pageCombo->count() > 0)
            m_pageCombo->setCurrentIndex(0);
    }

    const bool hasMultiplePages = detail.pages.size() > 1;
    m_pageLabel->setVisible(hasMultiplePages);
    m_pageCombo->setVisible(hasMultiplePages);

    {
        QSignalBlocker blocker(m_qualityCombo);
        m_qualityCombo->clear();
        m_qualityCombo->addItem(QStringLiteral("自动"), 80);
        m_qualityCombo->setCurrentIndex(0);
    }
    m_qualityReady = false;
    m_activeQn = 0;
    updateActionButtons();
    updateTransportUi();
    loadDanmakuForCurrentVideo();
    loadCommentsForCurrentVideo();

    statusBar()->showMessage(QStringLiteral("视频信息已加载"));
}

void MainWindow::clearPlayback()
{
    ++m_playRequestSerial;
    m_usingDash = false;
    if (m_player) {
        m_player->stop();
        m_player->setSource(QUrl());
        m_player->setAudioOutput(m_audio);
    }
    if (m_audioPlayer) {
        m_audioPlayer->stop();
        m_audioPlayer->setSource(QUrl());
        m_audioPlayer->setAudioOutput(m_dashAudio);
    }

    m_playInfo = {};
    m_segments.clear();
    m_activeQn = 0;
    m_segmentIndex = 0;
    m_urlIndex = 0;
    m_dashVideoIndex = 0;
    m_dashAudioIndex = 0;
    m_dashAudioSyncing = false;
    m_pendingSeekMs = 0;
    m_fetchingPlay = false;
    m_qualityReady = false;

    if (m_qualityCombo) {
        QSignalBlocker blocker(m_qualityCombo);
        m_qualityCombo->clear();
        m_qualityCombo->addItem(QStringLiteral("自动"), 80);
        m_qualityCombo->setCurrentIndex(0);
    }

    if (m_positionSlider) {
        m_positionSlider->setRange(0, 0);
        m_positionSlider->setValue(0);
    }
    if (m_segmentLabel)
        m_segmentLabel->clear();
    if (m_videoSurface) {
        m_videoSurface->clearDanmaku();
        m_videoSurface->setPosition(0);
    }
    ++m_danmakuSerial;
    updateTimeLabel();
    updateTransportUi();
}

void MainWindow::onPageChanged(int index)
{
    Q_UNUSED(index);
    if (!m_detailLoaded)
        return;
    clearPlayback();
    loadDanmakuForCurrentVideo();
    statusBar()->showMessage(QStringLiteral("已切换分P，点击播放"));
}

void MainWindow::onQualityChanged(int index)
{
    Q_UNUSED(index);
    if (!m_detailLoaded || !m_qualityReady)
        return;

    const int qn = m_qualityCombo->currentData().toInt();
    if (qn <= 0)
        return;

    const bool hasPlayback = m_usingDash || !m_segments.isEmpty();
    if (hasPlayback && qn == m_activeQn)
        return;

    const bool resume = hasPlayback
                        && (m_player->playbackState() != QMediaPlayer::StoppedState
                            || m_player->position() > 0);
    startPlayback(qn, resume);
}

void MainWindow::startPlayback(int qn, bool resume, bool forceMp4)
{
    if (!m_detailLoaded || m_detail.pages.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("请先选择一个视频"));
        return;
    }

    const int pageIndex = qBound(0, m_pageCombo->currentIndex(), m_detail.pages.size() - 1);
    const VideoPage &page = m_detail.pages.at(pageIndex);
    if (page.cid.isEmpty()) {
        showUserError(QStringLiteral("播放失败"), QStringLiteral("该分P没有可用的 CID"));
        return;
    }

    const qint64 resumePosition = resume ? qMax<qint64>(0, m_player->position()) : 0;
    const int resumeSegment = resume ? m_segmentIndex : 0;
    const int serial = ++m_playRequestSerial;
    const QString bvid = m_selectedBvid;
    const bool useDash = m_account.loggedIn && !forceMp4;

    m_fetchingPlay = true;
    m_proxy->setReferer(QStringLiteral("https://www.bilibili.com/video/%1/").arg(bvid));
    statusBar()->showMessage(QStringLiteral("正在获取播放地址..."));

    m_client->loadPlayInfo(
        bvid, page.cid, qn, useDash,
        [this, serial, bvid, qn, page, resume, resumePosition, resumeSegment](
            const PlayInfo &info, const QString &error) {
            if (serial != m_playRequestSerial || bvid != m_selectedBvid)
                return;

            m_fetchingPlay = false;
            if (!error.isEmpty()) {
                statusBar()->showMessage(error);
                showUserError(QStringLiteral("无法播放"), error);
                return;
            }

            m_playInfo = info;
            m_activeQn = info.quality > 0 ? info.quality : qn;
            m_proxy->setReferer(QStringLiteral("https://www.bilibili.com/video/%1/").arg(bvid));
            populateQualityCombo(info);

            if (info.isDash) {
                m_usingDash = true;
                m_segments.clear();
                m_dashVideoIndex = 0;
                m_dashAudioIndex = 0;
                m_player->setAudioOutput(nullptr);
                m_audioPlayer->setAudioOutput(m_dashAudio);
                m_segmentLabel->clear();
                startDashPlayback(resume ? resumePosition : 0);
                return;
            }

            m_usingDash = false;
            m_player->setAudioOutput(m_audio);
            if (m_audioPlayer->playbackState() != QMediaPlayer::StoppedState)
                m_audioPlayer->stop();
            m_audioPlayer->setSource(QUrl());
            m_segments = info.segments;

            int startIndex = 0;
            if (resume && !m_segments.isEmpty())
                startIndex = qBound(0, resumeSegment, m_segments.size() - 1);

            qint64 startPosition = resume ? resumePosition : 0;
            if (startIndex > 0 && m_segments.at(startIndex).lengthMs <= 0)
                startPosition = 0;

            playSegment(startIndex, startPosition);
        });
}

void MainWindow::populateQualityCombo(const PlayInfo &info)
{
    QSignalBlocker blocker(m_qualityCombo);
    m_qualityCombo->clear();

    if (info.qualities.isEmpty()) {
        if (info.quality > 0)
            m_qualityCombo->addItem(QStringLiteral("清晰度 %1").arg(info.quality), info.quality);
        else
            m_qualityCombo->addItem(QStringLiteral("自动"), 80);
    } else {
        for (const QPair<int, QString> &quality : info.qualities)
            m_qualityCombo->addItem(quality.second, quality.first);
    }

    int selected = info.quality > 0 ? m_qualityCombo->findData(info.quality) : -1;
    if (selected < 0 && info.quality > 0) {
        m_qualityCombo->addItem(QStringLiteral("清晰度 %1").arg(info.quality), info.quality);
        selected = m_qualityCombo->count() - 1;
    }
    if (selected < 0)
        selected = m_qualityCombo->count() - 1;
    if (selected >= 0)
        m_qualityCombo->setCurrentIndex(selected);

    m_qualityReady = true;
}

void MainWindow::playSegment(int index, qint64 positionMs)
{
    if (index < 0 || index >= m_segments.size()) {
        statusBar()->showMessage(QStringLiteral("没有可播放的分段"));
        return;
    }

    m_segmentIndex = index;
    m_urlIndex = 0;
    m_pendingSeekMs = qMax<qint64>(0, positionMs);
    m_segmentLabel->setText(
        m_segments.size() > 1
            ? QStringLiteral("分段 %1/%2").arg(index + 1).arg(m_segments.size())
            : QString());

    loadCurrentSegmentUrl();
    updateTransportUi();
}

void MainWindow::loadCurrentSegmentUrl()
{
    if (m_segmentIndex < 0 || m_segmentIndex >= m_segments.size())
        return;

    const PlaySource &source = m_segments.at(m_segmentIndex);
    if (m_urlIndex < 0 || m_urlIndex >= source.urls.size()) {
        statusBar()->showMessage(QStringLiteral("当前分段没有可用的播放地址"));
        return;
    }

    const QUrl localUrl = m_proxy->urlFor(source.urls.at(m_urlIndex));
    if (!localUrl.isValid()) {
        statusBar()->showMessage(QStringLiteral("本地播放代理未就绪，无法播放"));
        return;
    }

    m_player->setSource(localUrl);
    m_player->play();
    statusBar()->showMessage(QStringLiteral("正在加载视频流..."));
}

void MainWindow::startDashPlayback(qint64 positionMs)
{
    if (!m_usingDash || m_playInfo.video.urls.isEmpty() || m_playInfo.audio.urls.isEmpty()) {
        fallbackToMp4();
        return;
    }
    if (m_dashVideoIndex < 0 || m_dashVideoIndex >= m_playInfo.video.urls.size()
        || m_dashAudioIndex < 0 || m_dashAudioIndex >= m_playInfo.audio.urls.size()) {
        fallbackToMp4();
        return;
    }

    const QUrl videoUrl = m_proxy->urlFor(m_playInfo.video.urls.at(m_dashVideoIndex));
    const QUrl audioUrl = m_proxy->urlFor(m_playInfo.audio.urls.at(m_dashAudioIndex));
    if (!videoUrl.isValid() || !audioUrl.isValid()) {
        fallbackToMp4();
        return;
    }

    m_pendingSeekMs = qMax<qint64>(0, positionMs);
    m_player->setAudioOutput(nullptr);
    m_audioPlayer->setAudioOutput(m_dashAudio);
    m_player->setSource(videoUrl);
    m_audioPlayer->setSource(audioUrl);
    if (positionMs > 0)
        m_audioPlayer->setPosition(positionMs);
    m_videoSurface->setPosition(positionMs);
    m_player->play();
    m_audioPlayer->play();
    m_segmentLabel->clear();
    statusBar()->showMessage(QStringLiteral("正在播放高清音视频（DASH）..."));
    updateTransportUi();
}

void MainWindow::syncDashAudio(qint64 position)
{
    if (!m_usingDash || !m_player || !m_audioPlayer)
        return;
    if (m_player->playbackState() != QMediaPlayer::PlayingState)
        return;
    if (m_dashAudioSyncing)
        return;
    if (m_audioPlayer->mediaStatus() == QMediaPlayer::LoadingMedia
        || m_audioPlayer->mediaStatus() == QMediaPlayer::NoMedia)
        return;
    if (m_audioPlayer->mediaStatus() == QMediaPlayer::EndOfMedia)
        return;

    if (m_audioPlayer->playbackState() == QMediaPlayer::StoppedState) {
        m_audioPlayer->play();
        return;
    }
    if (m_audioPlayer->playbackState() != QMediaPlayer::PlayingState)
        return;

    const qint64 audioPosition = m_audioPlayer->position();
    if (qAbs(audioPosition - position) < 400)
        return;

    m_dashAudioSyncing = true;
    m_audioPlayer->setPosition(position);
    QTimer::singleShot(500, this, [this]() { m_dashAudioSyncing = false; });
}

void MainWindow::onDashAudioError(QMediaPlayer::Error error, const QString &errorString)
{
    if (!m_usingDash || error == QMediaPlayer::NoError)
        return;

    if (m_dashAudioIndex + 1 < m_playInfo.audio.urls.size()) {
        ++m_dashAudioIndex;
        const qint64 position = qMax<qint64>(0, m_player->position());
        statusBar()->showMessage(QStringLiteral("DASH 音频线路失败，切换备用线路..."));
        startDashPlayback(position);
        return;
    }

    Q_UNUSED(errorString);
    statusBar()->showMessage(QStringLiteral("DASH 音频播放失败，尝试回退到 MP4..."));
    fallbackToMp4();
}

void MainWindow::fallbackToMp4()
{
    const int qn = m_activeQn > 0 ? m_activeQn : 80;
    const qint64 position = qMax<qint64>(0, m_player->position());

    m_usingDash = false;
    m_dashAudioSyncing = false;
    if (m_audioPlayer) {
        m_audioPlayer->stop();
        m_audioPlayer->setSource(QUrl());
    }
    if (m_player) {
        m_player->pause();
        m_player->setAudioOutput(m_audio);
    }
    m_segments.clear();
    m_playInfo = {};
    statusBar()->showMessage(QStringLiteral("高清线路播放失败，正在回退到 MP4（恢复位置 %1 秒）...")
                                 .arg(position / 1000));
    startPlayback(qn, true, true);
}

void MainWindow::onMediaStatusChanged(QMediaPlayer::MediaStatus status)
{
    if (status == QMediaPlayer::LoadedMedia) {
        if (m_pendingSeekMs > 0) {
            qint64 target = m_pendingSeekMs;
            if (m_player->duration() > 0)
                target = qMin(target, m_player->duration());
            m_pendingSeekMs = 0;
            m_player->setPosition(target);
            if (m_usingDash)
                m_audioPlayer->setPosition(target);
        }
        statusBar()->showMessage(QStringLiteral("视频已加载"));
    } else if (status == QMediaPlayer::EndOfMedia) {
        if (m_usingDash) {
            m_audioPlayer->stop();
            statusBar()->showMessage(QStringLiteral("播放结束"));
        } else if (m_segmentIndex + 1 < m_segments.size()) {
            playSegment(m_segmentIndex + 1, 0);
        } else {
            statusBar()->showMessage(QStringLiteral("播放结束"));
        }
    } else if (status == QMediaPlayer::BufferedMedia) {
        statusBar()->showMessage(QStringLiteral("播放中"));
    }
}

void MainWindow::onPlayerError(QMediaPlayer::Error error, const QString &errorString)
{
    if (error == QMediaPlayer::NoError)
        return;

    if (m_usingDash) {
        if (m_dashVideoIndex + 1 < m_playInfo.video.urls.size()) {
            ++m_dashVideoIndex;
            const qint64 position = qMax<qint64>(0, m_player->position());
            statusBar()->showMessage(QStringLiteral("DASH 视频线路失败，切换备用线路..."));
            startDashPlayback(position);
            return;
        }
        statusBar()->showMessage(QStringLiteral("DASH 视频播放失败，尝试回退到 MP4..."));
        fallbackToMp4();
        return;
    }

    if (m_segments.isEmpty() || m_segmentIndex < 0 || m_segmentIndex >= m_segments.size())
        return;

    const PlaySource &source = m_segments.at(m_segmentIndex);
    if (m_urlIndex + 1 < source.urls.size()) {
        const qint64 position = qMax<qint64>(0, m_player->position());
        ++m_urlIndex;
        m_pendingSeekMs = position;
        statusBar()->showMessage(QStringLiteral("当前线路播放失败，切换备用线路..."));
        loadCurrentSegmentUrl();
        return;
    }

    const QString message = errorString.isEmpty() ? QStringLiteral("未知播放错误")
                                                  : QStringLiteral("播放失败：%1").arg(errorString);
    m_segments.clear();
    m_urlIndex = 0;
    m_segmentIndex = 0;
    m_pendingSeekMs = 0;
    m_activeQn = 0;
    m_player->stop();
    m_player->setSource(QUrl());
    statusBar()->showMessage(message);
    showUserError(QStringLiteral("播放失败"), message);
    updateTransportUi();
}

void MainWindow::onDurationChanged(qint64 duration)
{
    int maximum = 0;
    if (duration > 0)
        maximum = duration > INT_MAX ? INT_MAX : static_cast<int>(duration);
    m_positionSlider->setRange(0, maximum);
    updateTimeLabel();
}

void MainWindow::onPositionChanged(qint64 position)
{
    if (!m_sliderDragging && m_player->duration() > 0) {
        const qint64 value = qBound<qint64>(0, position, m_player->duration());
        m_positionSlider->setValue(static_cast<int>(qMin<qint64>(value, INT_MAX)));
    }
    if (m_videoSurface)
        m_videoSurface->setPosition(position);
    syncDashAudio(position);
    updateTimeLabel();
}

void MainWindow::onPlaybackStateChanged(QMediaPlayer::PlaybackState state)
{
    Q_UNUSED(state);
    updateTransportUi();
}

void MainWindow::togglePlayback()
{
    if (!m_player)
        return;
    if (m_player->playbackState() == QMediaPlayer::PlayingState) {
        m_player->pause();
        if (m_usingDash)
            m_audioPlayer->pause();
        updateTransportUi();
        // 暂停后把控制条放出来，方便继续操作
        setPlayerOverlayVisible(true);
        m_overlayIdle.restart();
        return;
    }
    if (!m_detailLoaded) {
        statusBar()->showMessage(QStringLiteral("请先选择一个视频"));
        return;
    }
    if (!m_usingDash && m_segments.isEmpty()) {
        int qn = 80;
        if (m_qualityReady) {
            const int selected = m_qualityCombo->currentData().toInt();
            if (selected > 0)
                qn = selected;
        }
        startPlayback(qn, false);
        return;
    }
    if (m_player->mediaStatus() == QMediaPlayer::EndOfMedia) {
        if (m_usingDash) {
            m_player->setPosition(0);
            m_audioPlayer->setPosition(0);
            m_audioPlayer->play();
            m_player->play();
        } else {
            playSegment(0, 0);
        }
    } else {
        if (m_usingDash)
            m_audioPlayer->play();
        m_player->play();
    }
    updateTransportUi();
}

void MainWindow::updateTransportUi()
{
    if (!m_playButton || !m_player)
        return;

    const QMediaPlayer::PlaybackState state = m_player->playbackState();
    const bool playing = state == QMediaPlayer::PlayingState;

    m_playButton->setIcon(playing ? playerPauseIcon() : playerPlayIcon());
    m_playButton->setToolTip(playing ? QStringLiteral("暂停") : QStringLiteral("播放"));
    if (m_centerPlayButton)
        m_centerPlayButton->setVisible(!playing && m_detailLoaded);
}

void MainWindow::setPlayerOverlayVisible(bool visible)
{
    if (m_overlayVisible == visible)
        return;
    m_overlayVisible = visible;
    if (m_playerTopBar)
        m_playerTopBar->setVisible(visible);
    if (m_playerBottomBar)
        m_playerBottomBar->setVisible(visible);
    if (visible)
        m_overlayIdle.restart();
}

void MainWindow::updatePlayerOverlayVisibility()
{
    if (!m_videoSurface || !m_playerTopBar || !m_playerBottomBar)
        return;
    if (m_stack->currentWidget() != m_videoPage) {
        setPlayerOverlayVisible(true);
        return;
    }

    const QRect globalRect(m_videoSurface->mapToGlobal(QPoint(0, 0)),
                           m_videoSurface->size());
    const QPoint cursor = QCursor::pos();
    const bool inside = globalRect.contains(cursor);

    // 鼠标离开画面：立刻收起控制条
    if (!inside) {
        m_lastCursorPos = cursor;
        setPlayerOverlayVisible(false);
        return;
    }

    // 鼠标在画面内移动：显示控制条并重新计时
    if (cursor != m_lastCursorPos) {
        m_lastCursorPos = cursor;
        m_overlayIdle.restart();
        setPlayerOverlayVisible(true);
        return;
    }

    // 正在拖动进度条或按住鼠标时不要隐藏
    if ((m_positionSlider && m_positionSlider->isSliderDown())
        || QApplication::mouseButtons() != Qt::NoButton) {
        m_overlayIdle.restart();
        return;
    }

    // 停在画面内 3 秒没动：收起控制条
    if (m_overlayIdle.elapsed() >= 3000)
        setPlayerOverlayVisible(false);
}

void MainWindow::toggleFullscreen()
{
    if (m_fullscreen)
        exitFullscreen();
    else
        enterFullscreen();
}

void MainWindow::enterFullscreen()
{
    if (m_fullscreen || !m_videoSurface || !m_videoContentLayout)
        return;

    const int index = m_videoContentLayout->indexOf(m_videoSurface);
    if (index < 0)
        return;
    m_videoSurfaceLayoutIndex = index;

    if (!m_fullscreenWindow) {
        m_fullscreenWindow = new QWidget(nullptr, Qt::Window);
        m_fullscreenWindow->setObjectName(QStringLiteral("fullscreenWindow"));
        m_fullscreenWindow->setAttribute(Qt::WA_StyledBackground, true);
        m_fullscreenWindow->setStyleSheet(
            QStringLiteral("QWidget#fullscreenWindow { background: #000000; }"));
        m_fullscreenWindow->installEventFilter(this);
        auto *windowLayout = new QVBoxLayout(m_fullscreenWindow);
        windowLayout->setContentsMargins(0, 0, 0, 0);
        windowLayout->setSpacing(0);
        windowLayout->addWidget(m_videoSurface);
    } else {
        m_fullscreenWindow->layout()->addWidget(m_videoSurface);
    }

    m_videoSurface->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_videoSurface->setMinimumHeight(0);
    m_videoSurface->setMaximumHeight(QWIDGETSIZE_MAX);

    m_fullscreen = true;
    m_fullscreenWindow->showFullScreen();

    if (m_fullscreenButton) {
        m_fullscreenButton->setIcon(playerFullscreenIcon(true));
        m_fullscreenButton->setToolTip(QStringLiteral("退出全屏（Esc）"));
    }
    setPlayerOverlayVisible(true);
    m_overlayIdle.restart();
    m_lastCursorPos = QPoint(-1, -1);
    statusBar()->showMessage(QStringLiteral("已进入全屏，按 Esc 或双击画面退出"));
}

void MainWindow::exitFullscreen()
{
    if (!m_fullscreen)
        return;
    m_fullscreen = false;

    if (m_fullscreenWindow) {
        m_fullscreenWindow->hide();
        m_fullscreenWindow->layout()->removeWidget(m_videoSurface);
    }

    m_videoSurface->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_videoSurface->setMinimumHeight(200);
    m_videoSurface->setFixedHeight(480);

    if (m_videoContentLayout) {
        if (m_videoSurfaceLayoutIndex >= 0
            && m_videoSurfaceLayoutIndex <= m_videoContentLayout->count()) {
            m_videoContentLayout->insertWidget(m_videoSurfaceLayoutIndex, m_videoSurface);
        } else {
            m_videoContentLayout->addWidget(m_videoSurface);
        }
    }

    if (m_fullscreenButton) {
        m_fullscreenButton->setIcon(playerFullscreenIcon(false));
        m_fullscreenButton->setToolTip(QStringLiteral("全屏"));
    }
    setPlayerOverlayVisible(true);
    m_overlayIdle.restart();
    m_lastCursorPos = QPoint(-1, -1);
    statusBar()->showMessage(QStringLiteral("已退出全屏"));
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_fullscreenWindow && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            exitFullscreen();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::updateMuteIcon()
{
    if (!m_muteButton)
        return;
    m_muteButton->setIcon(playerVolumeIcon(m_muted));
    m_muteButton->setToolTip(m_muted ? QStringLiteral("取消静音") : QStringLiteral("静音"));
}

void MainWindow::updateTimeLabel()
{
    if (!m_timeLabel || !m_player)
        return;

    const qint64 position = qMax<qint64>(0, m_player->position());
    const qint64 duration = m_player->duration();
    const QString positionText = util::formatDuration(position / 1000);
    const QString durationText =
        duration > 0 ? util::formatDuration(duration / 1000) : QStringLiteral("--:--");
    m_timeLabel->setText(QStringLiteral("%1 / %2").arg(positionText, durationText));
}

bool MainWindow::ensureLoggedIn()
{
    if (m_account.loggedIn)
        return true;
    statusBar()->showMessage(QStringLiteral("请先登录"));
    openLogin();
    return false;
}

void MainWindow::loadInteractionState()
{
    if (m_selectedBvid.isEmpty())
        return;
    const QString bvid = m_selectedBvid;
    m_client->loadVideoDetail(
        bvid, [this, bvid](const VideoDetail &detail, const QString &error) {
            if (!error.isEmpty() || bvid != m_selectedBvid || !m_detailLoaded)
                return;
            m_detail.likeCount = detail.likeCount;
            m_detail.coinCount = detail.coinCount;
            m_detail.favoriteCount = detail.favoriteCount;
            m_detail.liked = detail.liked;
            m_detail.coined = detail.coined;
            m_detail.favorited = detail.favorited;
            updateActionButtons();
        });
}

void MainWindow::updateActionButtons()
{
    if (!m_likeButton || !m_coinButton || !m_favoriteButton)
        return;

    if (!m_detailLoaded) {
        m_likeButton->setText(QStringLiteral("点赞"));
        m_coinButton->setText(QStringLiteral("投币"));
        m_favoriteButton->setText(QStringLiteral("收藏"));
        m_likeButton->setEnabled(false);
        m_coinButton->setEnabled(false);
        m_favoriteButton->setEnabled(false);
        return;
    }

    m_likeButton->setEnabled(true);
    m_coinButton->setEnabled(true);
    m_favoriteButton->setEnabled(true);

    const QString likeText =
        m_detail.liked != 0 ? QStringLiteral("已赞") : QStringLiteral("点赞");
    const QString coinText = m_detail.coined != 0 ? QStringLiteral("已投币")
                                                  : QStringLiteral("投币");
    const QString favoriteText = m_detail.favorited != 0 ? QStringLiteral("已收藏")
                                                          : QStringLiteral("收藏");

    m_likeButton->setText(QStringLiteral("%1 %2").arg(
        likeText, util::formatCount(m_detail.likeCount)));
    m_coinButton->setText(QStringLiteral("%1 %2").arg(
        coinText, util::formatCount(m_detail.coinCount)));
    m_favoriteButton->setText(QStringLiteral("%1 %2").arg(
        favoriteText, util::formatCount(m_detail.favoriteCount)));

    const auto repolish = [](QPushButton *button, bool active) {
        if (!button)
            return;
        button->setProperty("active", active ? QStringLiteral("true") : QStringLiteral("false"));
        if (button->style()) {
            button->style()->unpolish(button);
            button->style()->polish(button);
        }
    };
    repolish(m_likeButton, m_detail.liked != 0);
    repolish(m_coinButton, m_detail.coined != 0);
    repolish(m_favoriteButton, m_detail.favorited != 0);
}

void MainWindow::doLike()
{
    if (!m_detailLoaded || !ensureLoggedIn())
        return;
    const QString bvid = m_selectedBvid;
    const bool wasLiked = m_detail.liked != 0;
    m_likeButton->setEnabled(false);
    m_client->likeVideo(bvid, !wasLiked,
                        [this, bvid, wasLiked](bool ok, const QString &message) {
                            if (bvid != m_selectedBvid || !m_detailLoaded)
                                return;
                            m_likeButton->setEnabled(true);
                            if (!ok) {
                                statusBar()->showMessage(message);
                                return;
                            }
                            m_detail.liked = wasLiked ? 0 : 1;
                            m_detail.likeCount += wasLiked ? -1 : 1;
                            if (m_detail.likeCount < 0)
                                m_detail.likeCount = 0;
                            updateActionButtons();
                            statusBar()->showMessage(message);
                        });
}

void MainWindow::doCoin()
{
    if (!m_detailLoaded || !ensureLoggedIn())
        return;
    if (m_detail.coined != 0) {
        statusBar()->showMessage(QStringLiteral("该视频已经投过币了"));
        return;
    }
    bool ok = false;
    const int count = QInputDialog::getInt(this, QStringLiteral("投币"),
                                           QStringLiteral("本次投币数量（最多 2 枚）"), 1, 1, 2,
                                           1, &ok);
    if (!ok || count < 1 || count > 2)
        return;
    const QString bvid = m_selectedBvid;
    m_coinButton->setEnabled(false);
    m_client->coinVideo(bvid, count, [this, bvid, count](bool ok, const QString &message) {
        if (bvid != m_selectedBvid || !m_detailLoaded)
            return;
        m_coinButton->setEnabled(true);
        if (!ok) {
            statusBar()->showMessage(message);
            return;
        }
        m_detail.coined = 1;
        m_detail.coinCount += count;
        updateActionButtons();
        statusBar()->showMessage(message);
    });
}

void MainWindow::doFavorite()
{
    if (!m_detailLoaded || !ensureLoggedIn())
        return;
    if (m_account.mid.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("账号信息尚未就绪，请稍后重试"));
        return;
    }

    FavoriteDialog dialog(m_client, m_account.mid, m_detail.video.aid, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QStringList addIds = dialog.addedFolderIds();
    const QStringList delIds = dialog.removedFolderIds();
    if (addIds.isEmpty() && delIds.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("收藏夹未更改"));
        return;
    }

    const QString aid = m_detail.video.aid;
    const bool wasFavorited = m_detail.favorited != 0;
    const bool nowFavorited = dialog.hasSelectedFolder();
    m_favoriteButton->setEnabled(false);
    m_client->updateFavorite(
        aid, addIds, delIds,
        [this, aid, wasFavorited, nowFavorited](bool ok, const QString &message) {
            if (aid != m_detail.video.aid || !m_detailLoaded)
                return;
            m_favoriteButton->setEnabled(true);
            if (!ok) {
                statusBar()->showMessage(message);
                QMessageBox::warning(this, QStringLiteral("收藏失败"), message);
                return;
            }
            if (wasFavorited != nowFavorited) {
                m_detail.favorited = nowFavorited ? 1 : 0;
                m_detail.favoriteCount += nowFavorited ? 1 : -1;
                if (m_detail.favoriteCount < 0)
                    m_detail.favoriteCount = 0;
            }
            updateActionButtons();
            statusBar()->showMessage(message);
        });
}

void MainWindow::clearCommentsUi()
{
    ++m_commentSerial;
    m_comments.clear();
    m_commentCount = 0;
    m_commentEnd = true;
    m_commentOffset.clear();
    m_commentsLoading = false;
    m_replyPages.clear();
    m_replyLoading.clear();
    clearWidgets(m_commentLayout);
    if (m_commentTitle)
        m_commentTitle->setText(QStringLiteral("评论"));
    if (m_commentStatus)
        m_commentStatus->clear();
    if (m_commentInput)
        m_commentInput->clear();
    if (m_commentMoreButton)
        m_commentMoreButton->setVisible(false);
    if (m_commentSendButton)
        m_commentSendButton->setEnabled(true);
}

void MainWindow::loadDanmakuForCurrentVideo()
{
    if (!m_detailLoaded || m_detail.pages.isEmpty())
        return;

    const int pageIndex = qBound(0, m_pageCombo->currentIndex(), m_detail.pages.size() - 1);
    const VideoPage &page = m_detail.pages.at(pageIndex);
    const QString cid = page.cid;
    const int durationSecs = page.duration;
    if (cid.isEmpty())
        return;

    if (m_videoSurface) {
        m_videoSurface->clearDanmaku();
        m_videoSurface->setDanmakuVisible(!m_danmakuCheck || m_danmakuCheck->isChecked());
    }

    const int serial = ++m_danmakuSerial;
    const QString bvid = m_selectedBvid;
    m_client->loadDanmaku(
        cid, m_detail.video.aid, durationSecs, bvid,
        [this, serial, cid, bvid](const QList<DanmakuItem> &items, const QString &error) {
        if (serial != m_danmakuSerial || !m_detailLoaded || bvid != m_selectedBvid)
            return;
        const int pageIndex =
            qBound(0, m_pageCombo->currentIndex(), m_detail.pages.size() - 1);
        if (m_detail.pages.at(pageIndex).cid != cid)
            return;
        if (!error.isEmpty()) {
            statusBar()->showMessage(QStringLiteral("弹幕加载失败：%1").arg(error));
            return;
        }
        if (m_videoSurface)
            m_videoSurface->setDanmaku(items);
        statusBar()->showMessage(
            QStringLiteral("弹幕已加载 %1 条").arg(items.size()));
    });
}

void MainWindow::loadCommentsForCurrentVideo()
{
    if (!m_detailLoaded || m_detail.video.aid.isEmpty())
        return;

    ++m_commentSerial;
    m_comments.clear();
    m_commentCount = 0;
    m_commentEnd = true;
    m_commentOffset.clear();
    m_commentsLoading = true;
    m_replyPages.clear();
    m_replyLoading.clear();
    clearWidgets(m_commentLayout);
    m_commentTitle->setText(QStringLiteral("评论"));
    m_commentStatus->setText(QStringLiteral("正在加载评论..."));
    m_commentMoreButton->setVisible(false);

    const int serial = m_commentSerial;
    const QString aid = m_detail.video.aid;
    m_client->loadComments(aid, m_commentOffset, [this, serial, aid](const CommentPage &page,
                                                                     const QString &error) {
        if (serial != m_commentSerial || !m_detailLoaded || aid != m_detail.video.aid)
            return;
        m_commentsLoading = false;
        if (!error.isEmpty()) {
            m_commentStatus->setText(error);
            return;
        }
        m_comments = page.items;
        m_commentOffset = page.nextOffset;
        m_commentEnd = page.isEnd || page.nextOffset.isEmpty();
        m_commentCount = page.count;
        m_commentStatus->clear();
        rebuildComments();
    });
}

void MainWindow::loadMoreComments()
{
    if (m_commentsLoading || !m_detailLoaded || m_detail.video.aid.isEmpty())
        return;
    if (m_commentEnd)
        return;

    m_commentsLoading = true;
    m_commentMoreButton->setEnabled(false);
    m_commentStatus->setText(QStringLiteral("正在加载更多评论..."));
    const int serial = m_commentSerial;
    const QString aid = m_detail.video.aid;
    m_client->loadComments(aid, m_commentOffset, [this, serial, aid](
                                                      const CommentPage &page,
                                                      const QString &error) {
        if (serial != m_commentSerial || !m_detailLoaded || aid != m_detail.video.aid)
            return;
        m_commentsLoading = false;
        m_commentMoreButton->setEnabled(true);
        if (!error.isEmpty()) {
            m_commentStatus->setText(error);
            return;
        }
        m_comments.append(page.items);
        m_commentOffset = page.nextOffset;
        m_commentEnd = page.isEnd || page.nextOffset.isEmpty();
        m_commentCount = page.count;
        m_commentStatus->clear();
        rebuildComments();
    });
}

void MainWindow::loadRepliesForComment(const QString &rootRpid)
{
    if (!m_detailLoaded || m_detail.video.aid.isEmpty())
        return;
    if (m_replyLoading.contains(rootRpid))
        return;

    const int page = m_replyPages.value(rootRpid, 0) + 1;
    const int serial = m_commentSerial;
    const QString aid = m_detail.video.aid;
    m_replyLoading.insert(rootRpid);
    m_client->loadReplies(
        aid, rootRpid, page,
        [this, serial, aid, rootRpid, page](const CommentPage &result,
                                            const QString &error) {
            m_replyLoading.remove(rootRpid);
            if (serial != m_commentSerial || !m_detailLoaded || aid != m_detail.video.aid)
                return;
            if (!error.isEmpty()) {
                statusBar()->showMessage(error);
                return;
            }
            for (CommentItem &item : m_comments) {
                if (item.rpid == rootRpid) {
                    if (page == 1)
                        item.replies = result.items;
                    else
                        item.replies.append(result.items);
                    item.replyCount = result.count;
                    m_replyPages.insert(rootRpid, page);
                    break;
                }
            }
            rebuildComments();
            statusBar()->showMessage(QStringLiteral("已加载回复"));
        });
}

void MainWindow::refreshComments()
{
    loadCommentsForCurrentVideo();
}

void MainWindow::rebuildComments()
{
    clearWidgets(m_commentLayout);
    m_commentTitle->setText(QStringLiteral("评论 %1").arg(m_commentCount));

    if (m_comments.isEmpty()) {
        auto *empty = new QLabel(QStringLiteral("暂时没有评论"), m_commentInput);
        empty->setObjectName(QStringLiteral("commentStatus"));
        empty->setAlignment(Qt::AlignCenter);
        m_commentLayout->addWidget(empty);
    }

    for (const CommentItem &item : m_comments) {
        auto *thread = new QWidget(m_commentInput);
        thread->setObjectName(QStringLiteral("commentThread"));
        thread->setAttribute(Qt::WA_StyledBackground, true);
        auto *threadLayout = new QVBoxLayout(thread);
        threadLayout->setContentsMargins(0, 6, 0, 6);
        threadLayout->setSpacing(2);
        threadLayout->addWidget(buildCommentRow(item, item.rpid, false));

        auto *repliesBox = new QWidget(thread);
        repliesBox->setObjectName(QStringLiteral("commentReplies"));
        auto *repliesLayout = new QVBoxLayout(repliesBox);
        repliesLayout->setContentsMargins(48, 0, 0, 0);
        repliesLayout->setSpacing(2);
        bool hasRepliesBox = false;
        for (const CommentItem &reply : item.replies) {
            repliesLayout->addWidget(buildCommentRow(reply, item.rpid, true));
            hasRepliesBox = true;
        }
        if (item.replyCount > item.replies.size()) {
            auto *more = new QPushButton(
                m_replyPages.contains(item.rpid)
                    ? QStringLiteral("加载更多回复（剩余 %1 条）")
                          .arg(item.replyCount - item.replies.size())
                    : QStringLiteral("查看全部 %1 条回复").arg(item.replyCount),
                repliesBox);
            more->setObjectName(QStringLiteral("commentReplyMore"));
            more->setCursor(Qt::PointingHandCursor);
            connect(more, &QPushButton::clicked, this,
                    [this, root = item.rpid]() { loadRepliesForComment(root); });
            repliesLayout->addWidget(more);
            hasRepliesBox = true;
        }
        if (hasRepliesBox)
            threadLayout->addWidget(repliesBox);
        m_commentLayout->addWidget(thread);
    }

    const bool hasMore = !m_commentEnd;
    m_commentMoreButton->setVisible(hasMore);
    m_commentMoreButton->setEnabled(hasMore && !m_commentsLoading);
}

QWidget *MainWindow::buildCommentRow(const CommentItem &item, const QString &rootRpid,
                                     bool nested)
{
    auto *row = new QWidget(m_commentInput);
    row->setObjectName(QStringLiteral("commentRow"));
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 4, 0, 4);
    layout->setSpacing(10);

    const int avatarSize = nested ? 28 : 36;
    layout->addWidget(makeCommentAvatar(m_imageLoader, item.avatar, item.userName, avatarSize, row),
                      0, Qt::AlignTop);

    auto *body = new QVBoxLayout;
    body->setSpacing(4);
    auto *head = new QHBoxLayout;
    head->setSpacing(8);
    auto *author = new QLabel(item.userName, row);
    author->setObjectName(QStringLiteral("commentAuthor"));
    head->addWidget(author);
    auto *time = new QLabel(item.timeText, row);
    time->setObjectName(QStringLiteral("commentTime"));
    head->addWidget(time);
    head->addStretch(1);
    body->addLayout(head);

    auto *text = new QLabel(item.message, row);
    text->setObjectName(QStringLiteral("commentText"));
    text->setWordWrap(true);
    text->setTextFormat(Qt::PlainText);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    body->addWidget(text);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(6);
    auto *like = new QPushButton(
        QStringLiteral("%1 %2")
            .arg(item.action == 0 ? QStringLiteral("赞") : QStringLiteral("已赞"),
                 util::formatCount(item.likeCount)),
        row);
    like->setObjectName(QStringLiteral("commentAction"));
    like->setCursor(Qt::PointingHandCursor);
    connect(like, &QPushButton::clicked, this, [this, item]() { handleCommentLike(item); });
    actions->addWidget(like);

    auto *reply = new QPushButton(QStringLiteral("回复"), row);
    reply->setObjectName(QStringLiteral("commentAction"));
    reply->setCursor(Qt::PointingHandCursor);
    connect(reply, &QPushButton::clicked, this,
            [this, item, rootRpid]() { handleCommentReply(item, rootRpid); });
    actions->addWidget(reply);

    actions->addStretch(1);
    body->addLayout(actions);
    layout->addLayout(body, 1);
    return row;
}

void MainWindow::handleCommentLike(const CommentItem &item)
{
    if (!m_detailLoaded || !ensureLoggedIn())
        return;
    const QString aid = m_detail.video.aid;
    const int serial = m_commentSerial;
    const int action = item.action == 0 ? 1 : 0;
    const QString rpid = item.rpid;
    m_client->likeComment(
        aid, rpid, action,
        [this, aid, serial, action, rpid](bool ok, const QString &message) {
            if (serial != m_commentSerial || !m_detailLoaded || aid != m_detail.video.aid)
                return;
            if (!ok) {
                statusBar()->showMessage(message);
                return;
            }
            CommentItem *target = findComment(m_comments, rpid);
            if (target) {
                target->action = action;
                target->likeCount += action == 1 ? 1 : -1;
                if (target->likeCount < 0)
                    target->likeCount = 0;
                rebuildComments();
            } else {
                refreshComments();
            }
            statusBar()->showMessage(message);
        });
}

void MainWindow::handleCommentReply(const CommentItem &item, const QString &rootRpid)
{
    if (!m_detailLoaded || !ensureLoggedIn())
        return;

    bool ok = false;
    const QString text = QInputDialog::getMultiLineText(
        this, QStringLiteral("回复评论"),
        QStringLiteral("回复 @%1").arg(item.userName), QString(), &ok);
    if (!ok || text.trimmed().isEmpty())
        return;

    const QString root = rootRpid.isEmpty() ? item.rpid : rootRpid;
    const QString parent = item.rpid;
    const QString aid = m_detail.video.aid;
    const int serial = m_commentSerial;
    m_client->postComment(
        aid, text.trimmed(), root, parent,
        [this, aid, serial](bool success, const QString &message) {
            if (serial != m_commentSerial || !m_detailLoaded || aid != m_detail.video.aid)
                return;
            statusBar()->showMessage(message);
            if (success)
                refreshComments();
            else
                QMessageBox::warning(this, QStringLiteral("回复失败"), message);
        });
}

void MainWindow::onCommentSend()
{
    if (!m_detailLoaded || !ensureLoggedIn())
        return;
    const QString text = m_commentInput->toPlainText().trimmed();
    if (text.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("评论内容不能为空"));
        return;
    }

    const QString aid = m_detail.video.aid;
    const int serial = m_commentSerial;
    m_commentSendButton->setEnabled(false);
    m_client->postComment(
        aid, text, {}, {},
        [this, aid, serial](bool success, const QString &message) {
            if (serial != m_commentSerial || !m_detailLoaded || aid != m_detail.video.aid)
                return;
            m_commentSendButton->setEnabled(true);
            if (!success) {
                statusBar()->showMessage(message);
                QMessageBox::warning(this, QStringLiteral("发表评论失败"), message);
                return;
            }
            m_commentInput->clear();
            statusBar()->showMessage(message);
            refreshComments();
        });
}

void MainWindow::showUserError(const QString &title, const QString &message)
{
    statusBar()->showMessage(message);
    QMessageBox::warning(this, title, message);
}

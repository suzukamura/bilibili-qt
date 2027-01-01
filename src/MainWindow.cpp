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
#include <QDesktopServices>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTextEdit>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <climits>
#include <cmath>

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

QPixmap sidebarIconPixmap(int kind, const QColor &color)
{
    QPixmap pixmap(24, 24);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    switch (kind) {
    case 0: { // 首页
        QPainterPath path;
        path.moveTo(12, 3);
        path.lineTo(21, 11);
        path.lineTo(19, 11);
        path.lineTo(19, 20);
        path.lineTo(14.5, 20);
        path.lineTo(14.5, 14.5);
        path.lineTo(9.5, 14.5);
        path.lineTo(9.5, 20);
        path.lineTo(5, 20);
        path.lineTo(5, 11);
        path.lineTo(3, 11);
        path.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(path);
        break;
    }
    case 1: { // 精选
        QPainterPath path;
        path.moveTo(5, 4);
        path.lineTo(19, 4);
        path.lineTo(19, 21);
        path.lineTo(12, 16.5);
        path.lineTo(5, 21);
        path.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(path);
        painter.setBrush(Qt::white);
        QPainterPath triangle;
        triangle.moveTo(9.5, 8.5);
        triangle.lineTo(15, 11.5);
        triangle.lineTo(9.5, 14.5);
        triangle.closeSubpath();
        painter.drawPath(triangle);
        break;
    }
    case 2: { // 动态
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (int i = 0; i < 4; ++i) {
            painter.save();
            painter.translate(12, 12);
            painter.rotate(90 * i);
            QPainterPath petal;
            petal.moveTo(0, 0);
            petal.cubicTo(9, -1, 9, -9, 2, -10);
            petal.cubicTo(-3, -10, -4, -3, 0, 0);
            petal.closeSubpath();
            painter.drawPath(petal);
            painter.restore();
        }
        break;
    }
    case 3: { // 我的
        painter.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(color);
        painter.drawRoundedRect(QRectF(3, 7, 18, 12), 3, 3);
        painter.drawLine(QPointF(8, 7), QPointF(6, 3.5));
        painter.drawLine(QPointF(16, 7), QPointF(18, 3.5));
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.drawEllipse(QPointF(8.5, 13.5), 1.8, 1.8);
        painter.drawEllipse(QPointF(15.5, 13.5), 1.8, 1.8);
        break;
    }
    case 4: { // 投稿
        painter.setPen(QPen(color, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(12, 4), QPointF(12, 15));
        painter.drawLine(QPointF(7, 9), QPointF(12, 4));
        painter.drawLine(QPointF(17, 9), QPointF(12, 4));
        painter.drawLine(QPointF(4.5, 15), QPointF(4.5, 20));
        painter.drawLine(QPointF(4.5, 20), QPointF(19.5, 20));
        painter.drawLine(QPointF(19.5, 20), QPointF(19.5, 15));
        break;
    }
    case 5: { // 消息
        painter.setPen(QPen(color, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(3.5, 6, 17, 13), 2.5, 2.5);
        painter.drawLine(QPointF(4, 7), QPointF(12, 13.5));
        painter.drawLine(QPointF(20, 7), QPointF(12, 13.5));
        break;
    }
    case 6: { // 夜间模式
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(4, 2.5, 15, 18));
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        painter.drawEllipse(QRectF(9, 1.5, 15, 18));
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        break;
    }
    case 7: { // 设置
        painter.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        QPainterPath gear;
        for (int i = 0; i < 16; ++i) {
            const double angle = 3.14159265358979323846 * i / 8.0;
            const double radius = (i % 2 == 0) ? 9.5 : 7.0;
            const QPointF point(12.0 + radius * std::cos(angle),
                                12.0 + radius * std::sin(angle));
            if (i == 0)
                gear.moveTo(point);
            else
                gear.lineTo(point);
        }
        gear.closeSubpath();
        painter.drawPath(gear);
        painter.drawEllipse(QPointF(12, 12), 3.2, 3.2);
        break;
    }
    default:
        break;
    }
    return pixmap;
}

QIcon sidebarNavIcon(int kind)
{
    QIcon icon;
    icon.addPixmap(sidebarIconPixmap(kind, QColor(QStringLiteral("#61666d"))),
                   QIcon::Normal, QIcon::Off);
    icon.addPixmap(sidebarIconPixmap(kind, QColor(QStringLiteral("#9499a0"))),
                   QIcon::Active, QIcon::Off);
    icon.addPixmap(sidebarIconPixmap(kind, QColor(QStringLiteral("#fb7299"))),
                   QIcon::Normal, QIcon::On);
    icon.addPixmap(sidebarIconPixmap(kind, QColor(QStringLiteral("#fb7299"))),
                   QIcon::Active, QIcon::On);
    return icon;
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

QIcon makeDanmakuToolIcon(bool settings, bool checked)
{
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen border(QColor(QStringLiteral("#61666d")));
    border.setWidthF(2.4);
    border.setJoinStyle(Qt::RoundJoin);
    painter.setPen(border);
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(4, 6, 36, 28), 7, 7);

    QFont font = painter.font();
    font.setPixelSize(20);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(QColor(QStringLiteral("#61666d")));
    painter.drawText(QRectF(4, 6, 36, 28), Qt::AlignCenter, QStringLiteral("弹"));

    if (settings) {
        painter.setPen(QPen(QColor(QStringLiteral("#61666d")), 2.0));
        painter.setBrush(QColor(QStringLiteral("#ffffff")));
        painter.drawEllipse(QPointF(38, 37), 6, 6);
        painter.setPen(QPen(QColor(QStringLiteral("#61666d")), 2.0));
        painter.drawLine(QPointF(38, 33), QPointF(38, 36));
    } else if (checked) {
        QPen check(QColor(QStringLiteral("#00aeec")));
        check.setWidthF(3.0);
        check.setCapStyle(Qt::RoundCap);
        check.setJoinStyle(Qt::RoundJoin);
        painter.setPen(check);
        painter.drawLine(QPointF(29, 35), QPointF(34, 40));
        painter.drawLine(QPointF(34, 40), QPointF(44, 29));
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
    loadPerformanceSettings();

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
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    root->addWidget(createSidebar(central));

    auto *mainArea = new QWidget(central);
    mainArea->setObjectName(QStringLiteral("mainArea"));
    auto *mainLayout = new QVBoxLayout(mainArea);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    mainLayout->addWidget(createHeader(mainArea));

    m_stack = new QStackedWidget(mainArea);
    m_stack->setObjectName(QStringLiteral("mainStack"));

    m_browsePage = new QWidget(m_stack);
    m_browsePage->setObjectName(QStringLiteral("browsePage"));
    setupBrowsePage(m_browsePage);

    m_videoPage = new QWidget(m_stack);
    m_videoPage->setObjectName(QStringLiteral("videoPage"));
    setupVideoPage(m_videoPage);

    m_dynamicPage = new QWidget(m_stack);
    m_dynamicPage->setObjectName(QStringLiteral("dynamicPage"));
    setupDynamicPage(m_dynamicPage);

    m_profilePage = new QWidget(m_stack);
    m_profilePage->setObjectName(QStringLiteral("profilePage"));
    setupProfilePage(m_profilePage);

    m_settingsPage = new QWidget(m_stack);
    m_settingsPage->setObjectName(QStringLiteral("settingsPage"));
    setupSettingsPage(m_settingsPage);

    m_stack->addWidget(m_browsePage);
    m_stack->addWidget(m_videoPage);
    m_stack->addWidget(m_dynamicPage);
    m_stack->addWidget(m_profilePage);
    m_stack->addWidget(m_settingsPage);
    m_stack->setCurrentWidget(m_browsePage);
    mainLayout->addWidget(m_stack, 1);
    root->addWidget(mainArea, 1);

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

QWidget *MainWindow::createSidebar(QWidget *parent)
{
    auto *side = new QFrame(parent);
    side->setObjectName(QStringLiteral("sideBar"));
    side->setFixedWidth(76);

    auto *layout = new QVBoxLayout(side);
    layout->setContentsMargins(0, 12, 0, 12);
    layout->setSpacing(4);
    layout->setAlignment(Qt::AlignHCenter);

    m_sidebarGroup = new QButtonGroup(this);
    m_sidebarGroup->setExclusive(true);

    auto addNav = [&](int kind, const QString &text, int id, QToolButton **target) {
        auto *button = new QToolButton(side);
        button->setObjectName(QStringLiteral("sidebarButton"));
        button->setCheckable(true);
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setIcon(sidebarNavIcon(kind));
        button->setIconSize(QSize(26, 26));
        button->setText(text);
        button->setToolTip(text);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedSize(64, 60);
        button->setAutoRaise(true);
        m_sidebarGroup->addButton(button, id);
        layout->addWidget(button, 0, Qt::AlignHCenter);
        *target = button;
    };

    addNav(0, QStringLiteral("首页"), 0, &m_sidebarHomeButton);
    addNav(1, QStringLiteral("精选"), 1, &m_sidebarFeaturedButton);
    addNav(2, QStringLiteral("动态"), 2, &m_sidebarDynamicButton);
    addNav(3, QStringLiteral("我的"), 3, &m_sidebarProfileButton);

    layout->addStretch(1);

    m_sidebarAvatarButton = new QToolButton(side);
    m_sidebarAvatarButton->setObjectName(QStringLiteral("sidebarAvatarButton"));
    m_sidebarAvatarButton->setIconSize(QSize(34, 34));
    m_sidebarAvatarButton->setFixedSize(48, 48);
    m_sidebarAvatarButton->setToolTip(QStringLiteral("未登录"));
    m_sidebarAvatarButton->setCursor(Qt::PointingHandCursor);
    m_sidebarAvatarButton->setAutoRaise(true);
    m_sidebarAvatarButton->setIcon(QIcon(makeAvatarPlaceholder(
        34, QStringLiteral("游"), QColor(QStringLiteral("#e3e5e7")),
        QColor(QStringLiteral("#7d838b")))));
    connect(m_sidebarAvatarButton, &QToolButton::clicked, this, [this]() {
        if (m_account.loggedIn)
            showProfilePage();
        else
            openLogin();
    });
    layout->addWidget(m_sidebarAvatarButton, 0, Qt::AlignHCenter);

    auto addBottom = [&](int kind, const QString &tip, QToolButton **target) {
        auto *button = new QToolButton(side);
        button->setObjectName(QStringLiteral("sidebarIconButton"));
        button->setIcon(sidebarNavIcon(kind));
        button->setIconSize(QSize(22, 22));
        button->setFixedSize(44, 40);
        button->setToolTip(tip);
        button->setCursor(Qt::PointingHandCursor);
        button->setAutoRaise(true);
        layout->addWidget(button, 0, Qt::AlignHCenter);
        *target = button;
        return button;
    };

    addBottom(4, QStringLiteral("投稿"), &m_sidebarUploadButton);
    addBottom(5, QStringLiteral("消息"), &m_sidebarMessageButton);
    addBottom(6, QStringLiteral("夜间模式"), &m_sidebarMoonButton);
    addBottom(7, QStringLiteral("设置"), &m_sidebarSettingsButton);

    connect(m_sidebarUploadButton, &QToolButton::clicked, this, []() {
        QDesktopServices::openUrl(
            QUrl(QStringLiteral("https://member.bilibili.com/platform/upload/video/frame")));
    });
    connect(m_sidebarMessageButton, &QToolButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://message.bilibili.com/")));
    });
    connect(m_sidebarMoonButton, &QToolButton::clicked, this, [this]() {
        statusBar()->showMessage(QStringLiteral("夜间模式暂未接入"));
    });
    connect(m_sidebarSettingsButton, &QToolButton::clicked, this,
            &MainWindow::showSettingsPage);

    connect(m_sidebarGroup, &QButtonGroup::idClicked, this, [this](int id) {
        switch (id) {
        case 0:
            goHome();
            break;
        case 1:
            goFeatured();
            break;
        case 2:
            showDynamicPage();
            break;
        case 3:
            showProfilePage();
            break;
        default:
            break;
        }
    });

    m_sidebarHomeButton->setChecked(true);
    return side;
}

void MainWindow::setupDynamicPage(QWidget *parent)
{
    auto *layout = new QVBoxLayout(parent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_dynamicScroll = new QScrollArea(parent);
    m_dynamicScroll->setObjectName(QStringLiteral("dynamicScroll"));
    m_dynamicScroll->setWidgetResizable(true);
    m_dynamicScroll->setFrameShape(QFrame::NoFrame);
    m_dynamicScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *content = new QWidget(m_dynamicScroll);
    content->setObjectName(QStringLiteral("dynamicContent"));
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(28, 18, 28, 24);
    contentLayout->setSpacing(12);

    auto *title = new QLabel(QStringLiteral("动态"), content);
    title->setObjectName(QStringLiteral("pageTitle"));
    contentLayout->addWidget(title);

    m_dynamicStatus = new QLabel(content);
    m_dynamicStatus->setObjectName(QStringLiteral("dynamicStatus"));
    m_dynamicStatus->setAlignment(Qt::AlignCenter);
    m_dynamicStatus->setWordWrap(true);
    contentLayout->addWidget(m_dynamicStatus);

    m_dynamicLoginButton = new QPushButton(QStringLiteral("登录后查看动态"), content);
    m_dynamicLoginButton->setObjectName(QStringLiteral("loginButton"));
    m_dynamicLoginButton->setCursor(Qt::PointingHandCursor);
    m_dynamicLoginButton->setVisible(false);
    connect(m_dynamicLoginButton, &QPushButton::clicked, this, &MainWindow::openLogin);
    contentLayout->addWidget(m_dynamicLoginButton, 0, Qt::AlignHCenter);

    m_dynamicLayout = new QVBoxLayout;
    m_dynamicLayout->setSpacing(12);
    contentLayout->addLayout(m_dynamicLayout);

    m_dynamicMoreButton = new QPushButton(QStringLiteral("加载更多"), content);
    m_dynamicMoreButton->setObjectName(QStringLiteral("moreButton"));
    m_dynamicMoreButton->setCursor(Qt::PointingHandCursor);
    m_dynamicMoreButton->setVisible(false);
    connect(m_dynamicMoreButton, &QPushButton::clicked, this,
            [this]() { loadDynamicFeed(true); });
    contentLayout->addWidget(m_dynamicMoreButton, 0, Qt::AlignHCenter);
    contentLayout->addStretch(1);

    m_dynamicScroll->setWidget(content);
    layout->addWidget(m_dynamicScroll);
}

void MainWindow::setupProfilePage(QWidget *parent)
{
    auto *pageLayout = new QVBoxLayout(parent);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);

    m_profileRootStack = new QStackedWidget(parent);
    m_profileRootStack->setObjectName(QStringLiteral("profileRootStack"));

    // 未登录时的提示页
    auto *loginPage = new QWidget(m_profileRootStack);
    loginPage->setObjectName(QStringLiteral("profileLoginPage"));
    auto *loginLayout = new QVBoxLayout(loginPage);
    loginLayout->addStretch(1);
    auto *loginHint = new QLabel(QStringLiteral("登录后查看个人主页"), loginPage);
    loginHint->setObjectName(QStringLiteral("profileLoginHint"));
    loginHint->setAlignment(Qt::AlignCenter);
    loginLayout->addWidget(loginHint);
    m_profileLoginButton = new QPushButton(QStringLiteral("登录"), loginPage);
    m_profileLoginButton->setObjectName(QStringLiteral("loginButton"));
    m_profileLoginButton->setCursor(Qt::PointingHandCursor);
    connect(m_profileLoginButton, &QPushButton::clicked, this, &MainWindow::openLogin);
    loginLayout->addWidget(m_profileLoginButton, 0, Qt::AlignHCenter);
    loginLayout->addStretch(1);
    m_profileRootStack->addWidget(loginPage);

    // 已登录后的个人主页
    m_profileScroll = new QScrollArea(m_profileRootStack);
    m_profileScroll->setObjectName(QStringLiteral("profileScroll"));
    m_profileScroll->setWidgetResizable(true);
    m_profileScroll->setFrameShape(QFrame::NoFrame);
    m_profileScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *holder = new QWidget(m_profileScroll);
    holder->setObjectName(QStringLiteral("profileHolder"));
    auto *holderLayout = new QHBoxLayout(holder);
    holderLayout->setContentsMargins(0, 0, 0, 24);
    holderLayout->setSpacing(0);

    auto *content = new QWidget(holder);
    content->setObjectName(QStringLiteral("profileContent"));
    content->setFixedWidth(860);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 12);
    layout->setSpacing(12);

    m_profileBanner = new QLabel(content);
    m_profileBanner->setObjectName(QStringLiteral("profileBanner"));
    m_profileBanner->setFixedHeight(150);
    m_profileBanner->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_profileBanner);

    auto *headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(24, 0, 24, 0);
    headerRow->setSpacing(16);

    m_profileAvatar = new QLabel(content);
    m_profileAvatar->setObjectName(QStringLiteral("profileAvatar"));
    m_profileAvatar->setFixedSize(84, 84);
    m_profileAvatar->setAlignment(Qt::AlignCenter);
    headerRow->addWidget(m_profileAvatar, 0, Qt::AlignTop);

    auto *infoCol = new QVBoxLayout;
    infoCol->setSpacing(6);
    auto *nameRow = new QHBoxLayout;
    nameRow->setSpacing(8);
    m_profileName = new QLabel(content);
    m_profileName->setObjectName(QStringLiteral("profileName"));
    nameRow->addWidget(m_profileName);
    m_profileLevel = new QLabel(content);
    m_profileLevel->setObjectName(QStringLiteral("profileLevel"));
    nameRow->addWidget(m_profileLevel);
    m_profileUid = new QLabel(content);
    m_profileUid->setObjectName(QStringLiteral("profileUid"));
    nameRow->addWidget(m_profileUid);
    m_profileVip = new QLabel(QStringLiteral("大会员"), content);
    m_profileVip->setObjectName(QStringLiteral("profileVip"));
    nameRow->addWidget(m_profileVip);
    nameRow->addStretch(1);
    infoCol->addLayout(nameRow);
    m_profileSign = new QLabel(content);
    m_profileSign->setObjectName(QStringLiteral("profileSign"));
    m_profileSign->setWordWrap(true);
    infoCol->addWidget(m_profileSign);
    headerRow->addLayout(infoCol, 1);

    auto *statsRow = new QHBoxLayout;
    statsRow->setSpacing(26);
    auto addStat = [&](QLabel *&value, const QString &labelText) {
        auto *column = new QVBoxLayout;
        column->setSpacing(2);
        value = new QLabel(QStringLiteral("0"), content);
        value->setObjectName(QStringLiteral("profileStatNumber"));
        value->setAlignment(Qt::AlignCenter);
        column->addWidget(value);
        auto *label = new QLabel(labelText, content);
        label->setObjectName(QStringLiteral("profileStatLabel"));
        label->setAlignment(Qt::AlignCenter);
        column->addWidget(label);
        statsRow->addLayout(column);
    };
    addStat(m_profileFollowing, QStringLiteral("关注数"));
    addStat(m_profileFans, QStringLiteral("粉丝数"));
    addStat(m_profileLikes, QStringLiteral("获赞数"));
    headerRow->addLayout(statsRow);
    layout->addLayout(headerRow);

    auto *tabsRow = new QHBoxLayout;
    tabsRow->setContentsMargins(24, 0, 24, 0);
    tabsRow->setSpacing(26);
    m_profileTabGroup = new QButtonGroup(this);
    m_profileTabGroup->setExclusive(true);
    const QStringList tabNames = {QStringLiteral("动态"), QStringLiteral("投稿"),
                                  QStringLiteral("合集和系列")};
    for (int i = 0; i < tabNames.size(); ++i) {
        auto *tab = new QPushButton(tabNames.at(i), content);
        tab->setObjectName(QStringLiteral("profileTab"));
        tab->setCheckable(true);
        tab->setChecked(i == 0);
        tab->setCursor(Qt::PointingHandCursor);
        m_profileTabGroup->addButton(tab, i);
        tabsRow->addWidget(tab);
    }
    tabsRow->addStretch(1);
    layout->addLayout(tabsRow);
    connect(m_profileTabGroup, &QButtonGroup::idClicked, this,
            &MainWindow::onProfileTabClicked);

    m_profileTabStack = new QStackedWidget(content);
    m_profileTabStack->setObjectName(QStringLiteral("profileTabStack"));

    // 动态
    auto *dynTab = new QWidget(m_profileTabStack);
    auto *dynLayout = new QVBoxLayout(dynTab);
    dynLayout->setContentsMargins(0, 0, 0, 0);
    dynLayout->setSpacing(12);
    m_profileDynamicStatus = new QLabel(dynTab);
    m_profileDynamicStatus->setObjectName(QStringLiteral("dynamicStatus"));
    m_profileDynamicStatus->setAlignment(Qt::AlignCenter);
    m_profileDynamicStatus->setWordWrap(true);
    dynLayout->addWidget(m_profileDynamicStatus);
    m_profileDynamicLayout = new QVBoxLayout;
    m_profileDynamicLayout->setSpacing(12);
    dynLayout->addLayout(m_profileDynamicLayout);
    m_profileMoreButton = new QPushButton(QStringLiteral("加载更多"), dynTab);
    m_profileMoreButton->setObjectName(QStringLiteral("moreButton"));
    m_profileMoreButton->setCursor(Qt::PointingHandCursor);
    m_profileMoreButton->setVisible(false);
    connect(m_profileMoreButton, &QPushButton::clicked, this,
            [this]() { loadProfileDynamics(true); });
    dynLayout->addWidget(m_profileMoreButton, 0, Qt::AlignHCenter);
    dynLayout->addStretch(1);
    m_profileTabStack->addWidget(dynTab);

    // 投稿
    auto *videoTab = new QWidget(m_profileTabStack);
    auto *videoLayout = new QVBoxLayout(videoTab);
    videoLayout->setContentsMargins(24, 0, 24, 0);
    videoLayout->setSpacing(10);
    m_profileVideoStatus = new QLabel(videoTab);
    m_profileVideoStatus->setObjectName(QStringLiteral("dynamicStatus"));
    m_profileVideoStatus->setAlignment(Qt::AlignCenter);
    m_profileVideoStatus->setWordWrap(true);
    videoLayout->addWidget(m_profileVideoStatus);
    m_profileGrid = new VideoGrid(m_imageLoader, videoTab);
    m_profileGrid->setObjectName(QStringLiteral("videoGrid"));
    m_profileGrid->setEmptyText(QStringLiteral("暂无投稿"));
    connect(m_profileGrid, &VideoGrid::videoActivated, this, &MainWindow::openVideo);
    videoLayout->addWidget(m_profileGrid);
    m_profileVideoMoreButton = new QPushButton(QStringLiteral("加载更多"), videoTab);
    m_profileVideoMoreButton->setObjectName(QStringLiteral("moreButton"));
    m_profileVideoMoreButton->setCursor(Qt::PointingHandCursor);
    m_profileVideoMoreButton->setVisible(false);
    connect(m_profileVideoMoreButton, &QPushButton::clicked, this,
            [this]() { loadProfileVideos(true); });
    videoLayout->addWidget(m_profileVideoMoreButton, 0, Qt::AlignHCenter);
    m_profileTabStack->addWidget(videoTab);

    // 合集和系列
    auto *collectionTab = new QWidget(m_profileTabStack);
    auto *collectionLayout = new QVBoxLayout(collectionTab);
    auto *collectionHint = new QLabel(QStringLiteral("合集和系列暂未接入"), collectionTab);
    collectionHint->setObjectName(QStringLiteral("dynamicStatus"));
    collectionHint->setAlignment(Qt::AlignCenter);
    collectionLayout->addStretch(1);
    collectionLayout->addWidget(collectionHint);
    collectionLayout->addStretch(1);
    m_profileTabStack->addWidget(collectionTab);

    layout->addWidget(m_profileTabStack);
    layout->addStretch(1);

    holderLayout->addStretch(1);
    holderLayout->addWidget(content);
    holderLayout->addStretch(1);
    m_profileScroll->setWidget(holder);
    m_profileRootStack->addWidget(m_profileScroll);
    pageLayout->addWidget(m_profileRootStack);
}

void MainWindow::setupSettingsPage(QWidget *parent)
{
    auto *layout = new QVBoxLayout(parent);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *scroll = new QScrollArea(parent);
    scroll->setObjectName(QStringLiteral("settingsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("settingsContent"));
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(60, 24, 60, 32);
    contentLayout->setSpacing(14);

    auto *title = new QLabel(QStringLiteral("设置"), content);
    title->setObjectName(QStringLiteral("pageTitle"));
    contentLayout->addWidget(title);

    auto *section = new QLabel(QStringLiteral("性能"), content);
    section->setObjectName(QStringLiteral("settingsSection"));
    contentLayout->addWidget(section);

    auto addComboRow = [&](const QString &labelText, QComboBox *&combo,
                           const QList<QPair<QString, int>> &items) {
        auto *row = new QHBoxLayout;
        row->setSpacing(16);
        auto *label = new QLabel(labelText, content);
        label->setObjectName(QStringLiteral("settingsLabel"));
        row->addWidget(label);
        row->addStretch(1);
        combo = new QComboBox(content);
        combo->setObjectName(QStringLiteral("settingsCombo"));
        combo->setMinimumWidth(190);
        for (const QPair<QString, int> &item : items)
            combo->addItem(item.first, item.second);
        row->addWidget(combo);
        contentLayout->addLayout(row);
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this](int) { applyPerformanceSettings(); });
    };

    addComboRow(QStringLiteral("弹幕刷新帧率上限"), m_danmakuFpsCombo,
                {{QStringLiteral("跟随显示器"), 0},
                 {QStringLiteral("30 FPS"), 30},
                 {QStringLiteral("60 FPS"), 60},
                 {QStringLiteral("120 FPS"), 120}});
    addComboRow(QStringLiteral("弹幕同屏密度"), m_danmakuDensityCombo,
                {{QStringLiteral("低（4 行）"), 4},
                 {QStringLiteral("中（8 行）"), 8},
                 {QStringLiteral("高（12 行）"), 12}});
    addComboRow(QStringLiteral("弹幕缓存上限"), m_danmakuMaxCombo,
                {{QStringLiteral("2000 条"), 2000},
                 {QStringLiteral("5000 条"), 5000},
                 {QStringLiteral("10000 条"), 10000}});
    addComboRow(QStringLiteral("视频画面缩放"), m_videoScaleCombo,
                {{QStringLiteral("平滑（质量优先）"), 1},
                 {QStringLiteral("快速（性能优先）"), 0}});
    addComboRow(QStringLiteral("封面图片缓存上限"), m_imageCacheCombo,
                {{QStringLiteral("64 MB"), 64},
                 {QStringLiteral("128 MB"), 128},
                 {QStringLiteral("256 MB"), 256},
                 {QStringLiteral("512 MB"), 512}});

    auto *clearRow = new QHBoxLayout;
    clearRow->setSpacing(16);
    auto *hint = new QLabel(
        QStringLiteral("修改后立即生效；弹幕缓存上限在下次打开视频时应用。"), content);
    hint->setObjectName(QStringLiteral("settingsHint"));
    hint->setWordWrap(true);
    clearRow->addWidget(hint, 1);
    m_clearImageCacheButton = new QPushButton(QStringLiteral("清除图片缓存"), content);
    m_clearImageCacheButton->setObjectName(QStringLiteral("actionButton"));
    m_clearImageCacheButton->setCursor(Qt::PointingHandCursor);
    connect(m_clearImageCacheButton, &QPushButton::clicked, this, [this]() {
        if (m_imageLoader) {
            m_imageLoader->clearCache();
            statusBar()->showMessage(QStringLiteral("图片缓存已清除"));
        }
    });
    clearRow->addWidget(m_clearImageCacheButton);
    contentLayout->addLayout(clearRow);
    contentLayout->addStretch(1);

    scroll->setWidget(content);
    layout->addWidget(scroll);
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

    auto *danmakuBar = new QHBoxLayout;
    danmakuBar->setSpacing(6);

    m_danmakuToggle = new QToolButton(content);
    m_danmakuToggle->setObjectName(QStringLiteral("danmakuToolButton"));
    m_danmakuToggle->setCheckable(true);
    m_danmakuToggle->setChecked(true);
    m_danmakuToggle->setIcon(makeDanmakuToolIcon(false, true));
    m_danmakuToggle->setIconSize(QSize(22, 22));
    m_danmakuToggle->setAutoRaise(true);
    m_danmakuToggle->setToolTip(QStringLiteral("显示/隐藏弹幕"));
    m_danmakuToggle->setCursor(Qt::PointingHandCursor);
    danmakuBar->addWidget(m_danmakuToggle);

    m_danmakuSettings = new QToolButton(content);
    m_danmakuSettings->setObjectName(QStringLiteral("danmakuToolButton"));
    m_danmakuSettings->setIcon(makeDanmakuToolIcon(true, false));
    m_danmakuSettings->setIconSize(QSize(22, 22));
    m_danmakuSettings->setAutoRaise(true);
    m_danmakuSettings->setToolTip(QStringLiteral("弹幕设置"));
    m_danmakuSettings->setCursor(Qt::PointingHandCursor);
    m_danmakuSettings->setPopupMode(QToolButton::InstantPopup);
    auto *danmakuMenu = new QMenu(m_danmakuSettings);
    const QList<QPair<QString, int>> densities = {
        {QStringLiteral("低密度（4 行）"), 4},
        {QStringLiteral("中密度（8 行）"), 8},
        {QStringLiteral("高密度（12 行）"), 12}
    };
    for (const QPair<QString, int> &density : densities) {
        QAction *action = danmakuMenu->addAction(density.first);
        action->setCheckable(true);
        action->setChecked(density.second == 8);
        connect(action, &QAction::triggered, this, [this, lanes = density.second]() {
            if (m_videoSurface)
                m_videoSurface->setDanmakuDensity(lanes);
        });
    }
    m_danmakuSettings->setMenu(danmakuMenu);
    danmakuBar->addWidget(m_danmakuSettings);

    m_danmakuInput = new QLineEdit(content);
    m_danmakuInput->setObjectName(QStringLiteral("danmakuInput"));
    m_danmakuInput->setPlaceholderText(QStringLiteral("发个友善的弹幕见证当下"));
    m_danmakuInput->setMaxLength(100);
    m_danmakuInput->setClearButtonEnabled(true);
    danmakuBar->addWidget(m_danmakuInput, 1);

    auto *etiquette = new QPushButton(QStringLiteral("弹幕礼仪 >"), content);
    etiquette->setObjectName(QStringLiteral("danmakuEtiquette"));
    etiquette->setCursor(Qt::PointingHandCursor);
    etiquette->setFlat(true);
    connect(etiquette, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(
            QUrl(QStringLiteral("https://www.bilibili.com/blackboard/help.html#/?qid=359&pid=357")));
    });
    danmakuBar->addWidget(etiquette);

    m_danmakuSendButton = new QPushButton(QStringLiteral("发送"), content);
    m_danmakuSendButton->setObjectName(QStringLiteral("danmakuSendButton"));
    m_danmakuSendButton->setCursor(Qt::PointingHandCursor);
    danmakuBar->addWidget(m_danmakuSendButton);

    layout->addLayout(danmakuBar);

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
    connect(m_danmakuToggle, &QToolButton::toggled, this, [this](bool checked) {
        if (m_videoSurface)
            m_videoSurface->setDanmakuVisible(checked);
        if (m_danmakuToggle)
            m_danmakuToggle->setIcon(makeDanmakuToolIcon(false, checked));
    });
    connect(m_danmakuSendButton, &QPushButton::clicked, this, &MainWindow::sendDanmaku);
    connect(m_danmakuInput, &QLineEdit::returnPressed, this, &MainWindow::sendDanmaku);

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

        if (!m_stack)
            return;
        if (m_stack->currentWidget() == m_profilePage) {
            if (m_account.loggedIn)
                showProfilePage();
            else if (m_profileRootStack)
                m_profileRootStack->setCurrentIndex(0);
        }
        if (m_stack->currentWidget() == m_dynamicPage)
            showDynamicPage();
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
    if (m_sidebarAvatarButton) {
        m_sidebarAvatarButton->setToolTip(
            m_account.loggedIn
                ? (m_account.uname.isEmpty() ? m_account.mid : m_account.uname)
                : QStringLiteral("未登录"));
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
        if (m_sidebarAvatarButton) {
            m_sidebarAvatarButton->setIcon(QIcon(makeAvatarPlaceholder(
                34, QStringLiteral("游"), QColor(QStringLiteral("#e3e5e7")),
                QColor(QStringLiteral("#7d838b")))));
        }
        return;
    }

    const QString name = m_account.uname.isEmpty() ? m_account.mid : m_account.uname;
    m_avatarLabel->setPixmap(
        makeAvatarPlaceholder(36, name.isEmpty() ? QStringLiteral("我") : name,
                              QColor(QStringLiteral("#ffe4ec")),
                              QColor(QStringLiteral("#fb7299"))));
    if (m_sidebarAvatarButton) {
        m_sidebarAvatarButton->setIcon(QIcon(makeAvatarPlaceholder(
            34, name.isEmpty() ? QStringLiteral("我") : name,
            QColor(QStringLiteral("#ffe4ec")), QColor(QStringLiteral("#fb7299")))));
    }

    if (m_account.face.isEmpty())
        return;

    m_imageLoader->load(
        m_account.face, this,
        [this, serial](const QPixmap &pixmap) {
            if (serial != m_avatarSerial || pixmap.isNull())
                return;
            m_avatarLabel->setPixmap(makeCircularPixmap(pixmap, 36));
            if (m_sidebarAvatarButton)
                m_sidebarAvatarButton->setIcon(QIcon(makeCircularPixmap(pixmap, 34)));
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
    ++m_profileSerial;
    ++m_profileDynSerial;
    ++m_profileVideoSerial;
    ++m_dynamicSerial;
    m_profile = {};
    m_profileLoaded = false;
    m_profileMid.clear();
    m_profileDynLoading = false;
    m_profileVideoLoading = false;
    m_profileDynOffset.clear();
    m_profileVideoOffset.clear();
    m_profileDynHasMore = false;
    m_profileVideoPage = 0;
    m_profileVideoHasMore = false;
    m_dynamicLoading = false;
    m_dynamicOffset.clear();
    m_dynamicHasMore = false;
    clearWidgets(m_dynamicLayout);
    clearWidgets(m_profileDynamicLayout);
    m_profileGrid->clear();
    updateAccountUi();
    statusBar()->showMessage(QStringLiteral("已退出登录"));
    refreshAccount();
}

void MainWindow::rememberRecommendScroll()
{
    if (m_browseMode == BrowseMode::Recommend && m_browseScroll && m_grid && m_grid->count() > 0)
        m_recommendScroll = m_browseScroll->verticalScrollBar()->value();
}

void MainWindow::goHome()
{
    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    showBrowsePage();
    selectSidebarPage(0);
    checkCategory(kRecommendCategoryId);

    // 首页已经显示着推荐流时，只切回来，不重新请求。
    if (m_browseMode == BrowseMode::Recommend && m_grid && m_grid->count() > 0)
        return;

    m_searchKeyword.clear();
    m_searchTids = 0;
    if (m_searchEdit)
        m_searchEdit->clear();

    if (!m_recommendCache.isEmpty()) {
        m_browseMode = BrowseMode::Recommend;
        m_searchLoading = false;
        m_popularLoading = false;
        m_recommendLoading = false;
        m_grid->clear();
        m_seen.clear();
        for (const VideoItem &video : m_recommendCache) {
            if (!video.bvid.isEmpty())
                m_seen.insert(video.bvid);
        }
        m_grid->addVideos(m_recommendCache);
        if (m_browseScroll)
            m_browseScroll->verticalScrollBar()->setValue(m_recommendScroll);
        statusBar()->showMessage(QStringLiteral("已显示推荐视频"));
        return;
    }

    loadRecommend(false);
}

void MainWindow::showBrowsePage()
{
    m_stack->setCurrentWidget(m_browsePage);
}

void MainWindow::goFeatured()
{
    rememberRecommendScroll();
    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    m_searchKeyword.clear();
    m_searchTids = 0;
    if (m_searchEdit)
        m_searchEdit->clear();
    checkCategory(0);
    loadPopular(false);
    showBrowsePage();
    selectSidebarPage(1);
}

void MainWindow::showDynamicPage()
{
    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    m_stack->setCurrentWidget(m_dynamicPage);
    selectSidebarPage(2);

    if (!m_account.loggedIn) {
        clearWidgets(m_dynamicLayout);
        m_dynamicOffset.clear();
        m_dynamicHasMore = false;
        m_dynamicMoreButton->hide();
        m_dynamicStatus->setText(QStringLiteral("登录后查看关注动态"));
        m_dynamicStatus->show();
        m_dynamicLoginButton->show();
        return;
    }

    m_dynamicLoginButton->hide();
    if (m_dynamicLayout->count() == 0 && m_dynamicOffset.isEmpty() && !m_dynamicLoading)
        loadDynamicFeed(false);
}

void MainWindow::showProfilePage()
{
    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    m_stack->setCurrentWidget(m_profilePage);
    selectSidebarPage(3);

    if (!m_account.loggedIn) {
        m_profileRootStack->setCurrentIndex(0);
        return;
    }

    m_profileRootStack->setCurrentIndex(1);
    if (m_profileMid != m_account.mid || !m_profileLoaded)
        loadProfilePage(true);
}

void MainWindow::showSettingsPage()
{
    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    m_stack->setCurrentWidget(m_settingsPage);
    selectSidebarPage(-1);
}

void MainWindow::selectSidebarPage(int id)
{
    if (!m_sidebarGroup)
        return;
    m_sidebarGroup->setExclusive(false);
    for (QAbstractButton *button : m_sidebarGroup->buttons())
        button->setChecked(false);
    if (id >= 0) {
        if (QAbstractButton *button = m_sidebarGroup->button(id))
            button->setChecked(true);
    }
    m_sidebarGroup->setExclusive(true);
}

void MainWindow::loadDynamicFeed(bool more)
{
    if (!m_account.loggedIn) {
        showDynamicPage();
        return;
    }
    if (more) {
        if (m_dynamicLoading || !m_dynamicHasMore)
            return;
    } else {
        m_dynamicOffset.clear();
        m_dynamicHasMore = false;
        clearWidgets(m_dynamicLayout);
        m_dynamicMoreButton->hide();
    }

    const int serial = ++m_dynamicSerial;
    m_dynamicLoading = true;
    statusBar()->showMessage(QStringLiteral("正在加载动态..."));
    m_dynamicStatus->hide();

    m_client->loadFollowingDynamics(
        m_dynamicOffset, [this, serial, more](const DynamicPage &page, const QString &error) {
            if (serial != m_dynamicSerial)
                return;
            m_dynamicLoading = false;
            if (!error.isEmpty()) {
                statusBar()->showMessage(error);
                if (m_dynamicLayout->count() == 0) {
                    m_dynamicStatus->setText(error);
                    m_dynamicStatus->show();
                }
                return;
            }
            for (const DynamicItem &item : page.items) {
                QWidget *card = buildDynamicCard(item);
                m_dynamicLayout->addWidget(card, 0, Qt::AlignHCenter);
            }
            if (page.items.isEmpty() && m_dynamicLayout->count() == 0) {
                m_dynamicStatus->setText(QStringLiteral("暂时没有动态"));
                m_dynamicStatus->show();
            }
            m_dynamicOffset = page.offset;
            m_dynamicHasMore = page.hasMore;
            m_dynamicMoreButton->setVisible(page.hasMore);
            statusBar()->showMessage(QStringLiteral("动态已更新"));
        });
}

void MainWindow::addDynamicMedia(QVBoxLayout *layout, const QList<DynamicImage> &images,
                                 const QString &bvid, const QString &title, const QString &cover,
                                 const QString &duration, const QString &stat, QWidget *parent)
{
    if (!images.isEmpty()) {
        auto *grid = new QGridLayout;
        grid->setSpacing(6);
        const int maxImages = qMin<int>(images.size(), 9);
        for (int i = 0; i < maxImages; ++i) {
            const DynamicImage &image = images.at(i);
            auto *label = new QLabel(parent);
            label->setObjectName(QStringLiteral("dynamicImage"));
            label->setFixedSize(150, 150);
            label->setAlignment(Qt::AlignCenter);
            if (!image.url.isEmpty()) {
                m_imageLoader->load(
                    image.url, label,
                    [label](const QPixmap &pixmap) {
                        if (pixmap.isNull() || !label)
                            return;
                        label->setPixmap(pixmap.scaled(label->size(),
                                                       Qt::KeepAspectRatioByExpanding,
                                                       Qt::SmoothTransformation));
                    },
                    QSize(300, 300));
            }
            grid->addWidget(label, i / 3, i % 3);
        }
        layout->addLayout(grid);
    }

    if (!bvid.isEmpty()) {
        auto *button = new QPushButton(parent);
        button->setObjectName(QStringLiteral("dynamicVideoButton"));
        button->setCursor(Qt::PointingHandCursor);
        QString text = title.isEmpty() ? QStringLiteral("视频") : title;
        if (!duration.isEmpty() || !stat.isEmpty()) {
            QStringList meta;
            if (!duration.isEmpty())
                meta.append(duration);
            if (!stat.isEmpty())
                meta.append(stat);
            text += QStringLiteral("\n") + meta.join(QStringLiteral("  "));
        }
        button->setText(text);
        button->setIconSize(QSize(140, 80));
        button->setMinimumHeight(88);
        if (!cover.isEmpty()) {
            m_imageLoader->load(
                cover, button,
                [button](const QPixmap &pixmap) {
                    if (pixmap.isNull() || !button)
                        return;
                    const QPixmap scaled = pixmap.scaled(button->iconSize(),
                                                         Qt::KeepAspectRatioByExpanding,
                                                         Qt::SmoothTransformation);
                    button->setIcon(QIcon(scaled));
                },
                QSize(320, 180));
        }
        connect(button, &QPushButton::clicked, this, [this, bvid]() { openVideo(bvid); });
        layout->addWidget(button);
    }
}

QWidget *MainWindow::buildDynamicCard(const DynamicItem &item)
{
    auto *card = new QFrame;
    card->setObjectName(QStringLiteral("dynamicCard"));
    card->setMaximumWidth(720);

    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(18, 14, 18, 14);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    header->setSpacing(10);
    auto *avatar = new QLabel(card);
    avatar->setObjectName(QStringLiteral("dynamicAvatar"));
    avatar->setFixedSize(40, 40);
    avatar->setAlignment(Qt::AlignCenter);
    const QString authorName = item.authorName.isEmpty() ? QStringLiteral("用户") : item.authorName;
    avatar->setPixmap(makeAvatarPlaceholder(40, authorName, QColor(QStringLiteral("#ffe4ec")),
                                           QColor(QStringLiteral("#fb7299"))));
    if (!item.authorFace.isEmpty()) {
        m_imageLoader->load(
            item.authorFace, avatar,
            [avatar](const QPixmap &pixmap) {
                if (pixmap.isNull() || !avatar)
                    return;
                avatar->setPixmap(makeCircularPixmap(pixmap, 40));
            },
            QSize(96, 96));
    }
    header->addWidget(avatar);

    auto *authorCol = new QVBoxLayout;
    authorCol->setSpacing(2);
    auto *nameLabel = new QLabel(authorName, card);
    nameLabel->setObjectName(QStringLiteral("dynamicAuthor"));
    authorCol->addWidget(nameLabel);
    auto *timeLabel = new QLabel(item.pubTimeText, card);
    timeLabel->setObjectName(QStringLiteral("dynamicTime"));
    authorCol->addWidget(timeLabel);
    header->addLayout(authorCol);
    header->addStretch(1);

    if (item.type == QStringLiteral("DYNAMIC_TYPE_FORWARD")) {
        auto *typeLabel = new QLabel(QStringLiteral("转发动态"), card);
        typeLabel->setObjectName(QStringLiteral("dynamicType"));
        header->addWidget(typeLabel);
    }
    layout->addLayout(header);

    if (!item.text.trimmed().isEmpty()) {
        auto *textLabel = new QLabel(item.text, card);
        textLabel->setObjectName(QStringLiteral("dynamicText"));
        textLabel->setWordWrap(true);
        textLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        textLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        textLabel->ensurePolished();
        const int textHeight = textLabel->heightForWidth(682);
        if (textHeight > 0)
            textLabel->setFixedHeight(textHeight);
        layout->addWidget(textLabel);
    }

    addDynamicMedia(layout, item.images, item.videoBvid, item.videoTitle, item.videoCover,
                    item.videoDuration, item.videoStat, card);

    if (item.hasOrig) {
        auto *orig = new QFrame(card);
        orig->setObjectName(QStringLiteral("dynamicOrig"));
        auto *origLayout = new QVBoxLayout(orig);
        origLayout->setContentsMargins(12, 10, 12, 10);
        origLayout->setSpacing(6);
        auto *origAuthor = new QLabel(item.origAuthorName, orig);
        origAuthor->setObjectName(QStringLiteral("dynamicOrigAuthor"));
        origLayout->addWidget(origAuthor);
        if (!item.origText.trimmed().isEmpty()) {
            auto *origText = new QLabel(item.origText, orig);
            origText->setObjectName(QStringLiteral("dynamicText"));
            origText->setWordWrap(true);
            origText->setAlignment(Qt::AlignLeft | Qt::AlignTop);
            origText->ensurePolished();
            const int textHeight = origText->heightForWidth(658);
            if (textHeight > 0)
                origText->setFixedHeight(textHeight);
            origLayout->addWidget(origText);
        }
        addDynamicMedia(origLayout, item.origImages, item.origVideoBvid, item.origVideoTitle,
                        item.origVideoCover, item.origVideoDuration, item.origVideoStat, orig);
        layout->addWidget(orig);
    }

    auto *stats = new QLabel(
        QStringLiteral("转发 %1   评论 %2   点赞 %3")
            .arg(util::formatCount(item.forwardCount))
            .arg(util::formatCount(item.commentCount))
            .arg(util::formatCount(item.likeCount)),
        card);
    stats->setObjectName(QStringLiteral("dynamicStats"));
    layout->addWidget(stats);
    return card;
}

void MainWindow::loadProfilePage(bool force)
{
    if (!m_account.loggedIn || m_account.mid.isEmpty())
        return;
    if (!force && m_profileLoaded && m_profileMid == m_account.mid)
        return;

    const int serial = ++m_profileSerial;
    m_profileMid = m_account.mid;
    m_profileLoaded = false;
    m_profile = {};

    ++m_profileDynSerial;
    ++m_profileVideoSerial;
    m_profileDynLoading = false;
    m_profileVideoLoading = false;
    m_profileDynOffset.clear();
    m_profileDynHasMore = false;
    m_profileVideoOffset.clear();
    m_profileVideoPage = 0;
    m_profileVideoHasMore = false;
    clearWidgets(m_profileDynamicLayout);
    m_profileGrid->clear();
    m_profileMoreButton->hide();
    m_profileVideoMoreButton->hide();

    const QString name =
        m_account.uname.isEmpty() ? m_account.mid : m_account.uname;
    m_profileName->setText(name);
    m_profileLevel->setText(QStringLiteral("LV0"));
    m_profileUid->setText(QStringLiteral("UID:%1").arg(m_account.mid));
    m_profileVip->setVisible(false);
    m_profileSign->setText(QStringLiteral("这个人很神秘，什么都没有写"));
    m_profileFollowing->setText(QStringLiteral("0"));
    m_profileFans->setText(QStringLiteral("0"));
    m_profileLikes->setText(QStringLiteral("0"));
    m_profileAvatar->setPixmap(makeAvatarPlaceholder(84, name,
                                                     QColor(QStringLiteral("#ffe4ec")),
                                                     QColor(QStringLiteral("#fb7299"))));
    m_profileBanner->clear();
    m_profileDynamicStatus->setText(QStringLiteral("正在加载..."));
    m_profileDynamicStatus->show();
    m_profileVideoStatus->hide();

    statusBar()->showMessage(QStringLiteral("正在加载个人资料..."));
    m_client->loadUserProfile(m_profileMid, [this, serial](const UserProfile &profile,
                                                           const QString &error) {
        if (serial != m_profileSerial)
            return;
        if (!error.isEmpty()) {
            statusBar()->showMessage(error);
            m_profileDynamicStatus->setText(error);
            m_profileDynamicStatus->show();
            return;
        }
        m_profile = profile;
        m_profileLoaded = true;
        updateProfileHeader();
        loadProfileDynamics(false);
        statusBar()->showMessage(QStringLiteral("个人主页已加载"));
    });
}

void MainWindow::updateProfileHeader()
{
    if (!m_profileName)
        return;
    const QString name = m_profile.name.isEmpty() ? m_account.uname : m_profile.name;
    const QString mid = m_profile.mid.isEmpty() ? m_account.mid : m_profile.mid;
    m_profileName->setText(name);
    m_profileLevel->setText(QStringLiteral("LV%1").arg(m_profile.level));
    m_profileUid->setText(QStringLiteral("UID:%1").arg(mid));
    m_profileVip->setVisible(m_profile.vip);
    m_profileSign->setText(m_profile.sign.isEmpty()
                               ? QStringLiteral("这个人很神秘，什么都没有写")
                               : m_profile.sign);
    m_profileFollowing->setText(util::formatCount(m_profile.following));
    m_profileFans->setText(util::formatCount(m_profile.fans));
    m_profileLikes->setText(util::formatCount(m_profile.likes));

    m_profileAvatar->setPixmap(makeAvatarPlaceholder(
        84, name, QColor(QStringLiteral("#ffe4ec")), QColor(QStringLiteral("#fb7299"))));
    const int serial = m_profileSerial;
    const QString face = m_profile.face.isEmpty() ? m_account.face : m_profile.face;
    if (!face.isEmpty()) {
        m_imageLoader->load(
            face, m_profileAvatar,
            [this, serial](const QPixmap &pixmap) {
                if (serial != m_profileSerial || pixmap.isNull() || !m_profileAvatar)
                    return;
                m_profileAvatar->setPixmap(makeCircularPixmap(pixmap, 84));
            },
            QSize(168, 168));
    }
    if (!m_profile.banner.isEmpty()) {
        m_imageLoader->load(
            m_profile.banner, m_profileBanner,
            [this, serial](const QPixmap &pixmap) {
                if (serial != m_profileSerial || pixmap.isNull() || !m_profileBanner)
                    return;
                const int width = qMax(1, m_profileBanner->width());
                const int height = qMax(1, m_profileBanner->height());
                const QPixmap scaled = pixmap.scaled(width, height,
                                                     Qt::KeepAspectRatioByExpanding,
                                                     Qt::SmoothTransformation);
                const QRect crop((scaled.width() - width) / 2, (scaled.height() - height) / 2,
                                 width, height);
                m_profileBanner->setPixmap(scaled.copy(crop));
            },
            QSize(1720, 300));
    }
}

void MainWindow::loadProfileDynamics(bool more)
{
    if (m_profileMid.isEmpty())
        return;
    if (more) {
        if (m_profileDynLoading || !m_profileDynHasMore)
            return;
    } else {
        m_profileDynOffset.clear();
        m_profileDynHasMore = false;
        clearWidgets(m_profileDynamicLayout);
        m_profileMoreButton->hide();
    }

    const int serial = ++m_profileDynSerial;
    m_profileDynLoading = true;
    m_profileDynamicStatus->setText(QStringLiteral("正在加载动态..."));
    m_profileDynamicStatus->show();

    m_client->loadSpaceDynamics(
        m_profileMid, m_profileDynOffset, [this, serial, more](const DynamicPage &page,
                                                              const QString &error) {
            if (serial != m_profileDynSerial)
                return;
            m_profileDynLoading = false;
            if (!error.isEmpty()) {
                m_profileDynamicStatus->setText(error);
                m_profileDynamicStatus->show();
                statusBar()->showMessage(error);
                return;
            }
            for (const DynamicItem &item : page.items) {
                QWidget *card = buildDynamicCard(item);
                m_profileDynamicLayout->addWidget(card, 0, Qt::AlignHCenter);
            }
            if (page.items.isEmpty() && m_profileDynamicLayout->count() == 0) {
                m_profileDynamicStatus->setText(QStringLiteral("这个人很神秘，什么都没有发"));
                m_profileDynamicStatus->show();
            } else {
                m_profileDynamicStatus->hide();
            }
            m_profileDynOffset = page.offset;
            m_profileDynHasMore = page.hasMore;
            m_profileMoreButton->setVisible(page.hasMore);
        });
}

void MainWindow::loadProfileVideos(bool more)
{
    if (m_profileMid.isEmpty())
        return;
    if (more) {
        if (m_profileVideoLoading || !m_profileVideoHasMore)
            return;
    } else {
        m_profileVideoOffset.clear();
        m_profileVideoHasMore = false;
        m_profileGrid->clear();
        m_profileVideoMoreButton->hide();
    }

    const int serial = ++m_profileVideoSerial;
    m_profileVideoLoading = true;
    m_profileVideoStatus->setText(QStringLiteral("正在加载投稿..."));
    m_profileVideoStatus->show();

    // 空间投稿接口风控较严，这里从空间动态里筛出视频卡片来展示投稿。
    m_client->loadSpaceDynamics(
        m_profileMid, m_profileVideoOffset,
        [this, serial](const DynamicPage &page, const QString &error) {
            if (serial != m_profileVideoSerial)
                return;
            m_profileVideoLoading = false;
            if (!error.isEmpty()) {
                m_profileVideoStatus->setText(error);
                m_profileVideoStatus->show();
                m_profileVideoMoreButton->hide();
                statusBar()->showMessage(error);
                return;
            }
            QList<VideoItem> videos;
            for (const DynamicItem &item : page.items) {
                if (item.videoBvid.isEmpty())
                    continue;
                VideoItem video;
                video.bvid = item.videoBvid;
                video.title = item.videoTitle;
                video.pic = item.videoCover;
                video.author = item.authorName;
                video.durationText = item.videoDuration;
                video.views = 0;
                video.danmaku = 0;
                video.pubdate = item.pubTs;
                video.desc = item.videoStat;
                videos.append(video);
            }
            m_profileGrid->addVideos(videos);
            m_profileVideoOffset = page.offset;
            m_profileVideoHasMore = page.hasMore;
            if (m_profileGrid->count() == 0) {
                m_profileVideoStatus->setText(QStringLiteral("暂无投稿"));
                m_profileVideoStatus->show();
            } else {
                m_profileVideoStatus->hide();
            }
            m_profileVideoMoreButton->setVisible(page.hasMore);
        });
}

void MainWindow::onProfileTabClicked(int id)
{
    if (!m_profileTabStack)
        return;
    m_profileTabStack->setCurrentIndex(id);
    if (id == 0 && m_profileDynamicLayout->count() == 0 && !m_profileDynLoading) {
        loadProfileDynamics(false);
    } else if (id == 1 && m_profileGrid->count() == 0 && !m_profileVideoLoading) {
        loadProfileVideos(false);
    }
}

void MainWindow::loadPerformanceSettings()
{
    QSettings settings;
    auto setCombo = [](QComboBox *combo, int value) {
        if (!combo)
            return;
        const int index = combo->findData(value);
        if (index >= 0) {
            QSignalBlocker blocker(combo);
            combo->setCurrentIndex(index);
        }
    };
    setCombo(m_danmakuFpsCombo,
             settings.value(QStringLiteral("performance/danmakuFps"), 0).toInt());
    setCombo(m_danmakuDensityCombo,
             settings.value(QStringLiteral("performance/danmakuDensity"), 8).toInt());
    setCombo(m_danmakuMaxCombo,
             settings.value(QStringLiteral("performance/danmakuMaxItems"), 5000).toInt());
    const bool smooth = settings.value(QStringLiteral("performance/smoothScaling"), true).toBool();
    setCombo(m_videoScaleCombo, smooth ? 1 : 0);
    setCombo(m_imageCacheCombo,
             settings.value(QStringLiteral("performance/imageCacheMB"), 256).toInt());
    applyPerformanceSettings();
}

void MainWindow::applyPerformanceSettings()
{
    if (!m_danmakuFpsCombo)
        return;
    const int fps = m_danmakuFpsCombo->currentData().toInt();
    const int density = m_danmakuDensityCombo->currentData().toInt();
    const int maxItems = m_danmakuMaxCombo->currentData().toInt();
    const bool smooth = m_videoScaleCombo->currentData().toInt() != 0;
    const int cacheMB = m_imageCacheCombo->currentData().toInt();

    if (m_videoSurface) {
        m_videoSurface->setRefreshRateCap(fps);
        m_videoSurface->setDanmakuDensity(density);
        m_videoSurface->setMaxStoredDanmaku(maxItems);
        m_videoSurface->setSmoothScaling(smooth);
    }
    if (m_imageLoader)
        m_imageLoader->setDiskCacheLimit(static_cast<qint64>(cacheMB) * 1024 * 1024);

    QSettings settings;
    settings.setValue(QStringLiteral("performance/danmakuFps"), fps);
    settings.setValue(QStringLiteral("performance/danmakuDensity"), density);
    settings.setValue(QStringLiteral("performance/danmakuMaxItems"), maxItems);
    settings.setValue(QStringLiteral("performance/smoothScaling"), smooth);
    settings.setValue(QStringLiteral("performance/imageCacheMB"), cacheMB);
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
    QWidget *target = m_returnPage ? m_returnPage : m_browsePage;
    m_returnPage = nullptr;
    if (target == m_browsePage)
        showBrowsePage();
    else
        m_stack->setCurrentWidget(target);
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

    if (m_stack->currentWidget() != m_videoPage)
        m_returnPage = m_stack->currentWidget();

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
    rememberRecommendScroll();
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
    rememberRecommendScroll();
    if (m_stack->currentWidget() == m_videoPage)
        leaveVideoPage();

    if (id == kRecommendCategoryId) {
        m_searchKeyword.clear();
        m_searchTids = 0;
        m_searchEdit->clear();
        loadRecommend(false);
        showBrowsePage();
        selectSidebarPage(0);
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
    selectSidebarPage(1);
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
        m_recommendCache.clear();
        m_recommendScroll = 0;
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
            m_recommendCache.append(fresh);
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
    if (m_videoSurface)
        m_videoSurface->setPlaying(state == QMediaPlayer::PlayingState);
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
        m_videoSurface->setDanmakuVisible(!m_danmakuToggle || m_danmakuToggle->isChecked());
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

void MainWindow::sendDanmaku()
{
    if (!m_detailLoaded || m_detail.pages.isEmpty() || !m_danmakuInput)
        return;

    const QString text = m_danmakuInput->text().trimmed();
    if (text.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("弹幕内容不能为空"));
        return;
    }
    if (text.size() > 100) {
        statusBar()->showMessage(QStringLiteral("弹幕最多 100 个字符"));
        return;
    }
    if (!ensureLoggedIn())
        return;

    const int pageIndex = qBound(0, m_pageCombo->currentIndex(), m_detail.pages.size() - 1);
    const QString cid = m_detail.pages.at(pageIndex).cid;
    if (cid.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("当前分P没有可用的 CID"));
        return;
    }

    const int progressMs = m_player ? static_cast<int>(qMax<qint64>(0, m_player->position())) : 0;
    m_danmakuSendButton->setEnabled(false);
    m_client->sendDanmaku(
        m_detail.video.aid, cid, m_selectedBvid, text, progressMs, 1,
        [this, text, progressMs](bool ok, const QString &message) {
            if (m_danmakuSendButton)
                m_danmakuSendButton->setEnabled(true);
            if (!ok) {
                statusBar()->showMessage(message);
                return;
            }
            if (m_videoSurface) {
                DanmakuItem item;
                item.time = static_cast<double>(progressMs) / 1000.0;
                item.mode = 1;
                item.fontSize = 25;
                item.color = 0xffffff;
                item.text = text;
                m_videoSurface->addDanmaku(item);
            }
            if (m_danmakuInput)
                m_danmakuInput->clear();
            statusBar()->showMessage(message.isEmpty() ? QStringLiteral("弹幕已发送") : message);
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

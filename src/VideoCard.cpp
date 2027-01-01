#include "VideoCard.h"

#include "ImageLoader.h"
#include "Util.h"

#include <QGridLayout>
#include <QFontMetrics>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QVBoxLayout>

namespace {

constexpr int kCardWidth = 230;
constexpr int kCardHeight = 202;
constexpr int kCoverHeight = 130;
constexpr int kHorizontalSpacing = 16;
constexpr int kVerticalSpacing = 22;

} // namespace

CoverWidget::CoverWidget(const QString &durationText, qint64 views, qint64 danmaku,
                         QWidget *parent)
    : QWidget(parent)
    , m_duration(durationText)
{
    QStringList stats;
    if (views > 0)
        stats.append(QStringLiteral("▶ %1").arg(util::formatCount(views)));
    if (danmaku > 0)
        stats.append(QStringLiteral("弹 %1").arg(util::formatCount(danmaku)));
    m_stats = stats.join(QStringLiteral("   "));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void CoverWidget::setPixmap(const QPixmap &pixmap)
{
    m_pixmap = pixmap;
    update();
}

void CoverWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPainterPath clip;
    clip.addRoundedRect(rect(), 8, 8);
    painter.setClipPath(clip);

    if (m_pixmap.isNull()) {
        QLinearGradient placeholder(0, 0, width(), height());
        placeholder.setColorAt(0.0, QColor(QStringLiteral("#f3f4f6")));
        placeholder.setColorAt(1.0, QColor(QStringLiteral("#e3e5e7")));
        painter.fillRect(rect(), placeholder);

        const QPointF center(width() / 2.0, height() / 2.0);
        QPainterPath triangle;
        triangle.moveTo(center.x() - 10, center.y() - 15);
        triangle.lineTo(center.x() + 17, center.y());
        triangle.lineTo(center.x() - 10, center.y() + 15);
        triangle.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(QStringLiteral("#c9ccd1")));
        painter.drawPath(triangle);
    } else {
        const QPixmap scaled =
            m_pixmap.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        painter.drawPixmap((width() - scaled.width()) / 2,
                           (height() - scaled.height()) / 2, scaled);
    }

    QLinearGradient shade(0, height() * 0.55, 0, height());
    shade.setColorAt(0.0, QColor(0, 0, 0, 0));
    shade.setColorAt(1.0, QColor(0, 0, 0, 185));
    painter.fillRect(rect(), shade);

    QFont font = painter.font();
    font.setPixelSize(12);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setPen(Qt::white);

    const QRect statsRect(9, height() - 26, width() - 18, 20);
    const QFontMetrics metrics(font);
    const int durationWidth =
        m_duration.isEmpty() ? 0 : metrics.horizontalAdvance(m_duration);
    if (!m_stats.isEmpty()) {
        const int available = qMax(0, statsRect.width() - durationWidth
                                          - (durationWidth > 0 ? 8 : 0));
        const QString stats =
            metrics.elidedText(m_stats, Qt::ElideRight, available);
        painter.drawText(statsRect, Qt::AlignLeft | Qt::AlignVCenter, stats);
    }
    if (!m_duration.isEmpty())
        painter.drawText(statsRect, Qt::AlignRight | Qt::AlignVCenter, m_duration);
}

VideoCard::VideoCard(const VideoItem &video, ImageLoader *loader, QWidget *parent)
    : QFrame(parent)
    , m_bvid(video.bvid)
{
    setObjectName(QStringLiteral("videoCard"));
    setFixedSize(kCardWidth, kCardHeight);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);
    setAttribute(Qt::WA_StyledBackground, true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    m_cover = new CoverWidget(video.durationText, video.views, video.danmaku, this);
    m_cover->setFixedSize(kCardWidth, kCoverHeight);
    layout->addWidget(m_cover);

    auto *title = new QLabel(video.title, this);
    title->setObjectName(QStringLiteral("cardTitle"));
    title->setWordWrap(true);
    title->setTextFormat(Qt::PlainText);
    title->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    title->setFixedHeight(38);
    title->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(title);
    m_titleLabel = title;

    QString meta = video.author;
    const QString date = util::formatDate(video.pubdate);
    if (!date.isEmpty()) {
        if (!meta.isEmpty())
            meta += QStringLiteral(" · ");
        meta += date;
    }
    auto *metaLabel = new QLabel(meta, this);
    metaLabel->setObjectName(QStringLiteral("cardMeta"));
    metaLabel->setTextFormat(Qt::PlainText);
    metaLabel->setFixedHeight(18);
    metaLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(metaLabel);

    setToolTip(video.title + (video.author.isEmpty() ? QString()
                                                     : QStringLiteral("\nUP：%1").arg(video.author)));

    if (loader && !video.pic.isEmpty()) {
        loader->load(video.pic, this, [this](const QPixmap &pixmap) {
            if (!pixmap.isNull())
                m_cover->setPixmap(pixmap);
        });
    }
}

void VideoCard::setCardWidth(int width)
{
    width = qMax(160, width);
    const int coverHeight = qMax(80, width * 9 / 16);
    m_cardHeight = coverHeight + 6 + 38 + 6 + 18 + 4;
    setFixedSize(width, m_cardHeight);
    if (m_cover)
        m_cover->setFixedSize(width, coverHeight);
    if (m_titleLabel)
        m_titleLabel->setFixedHeight(38);
}

void VideoCard::mouseReleaseEvent(QMouseEvent *event)
{
    QFrame::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
        emit clicked(m_bvid);
}

VideoGrid::VideoGrid(ImageLoader *loader, QWidget *parent)
    : QWidget(parent)
    , m_loader(loader)
    , m_layout(new QGridLayout(this))
    , m_emptyLabel(new QLabel(this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setHorizontalSpacing(kHorizontalSpacing);
    m_layout->setVerticalSpacing(kVerticalSpacing);

    m_emptyLabel->setObjectName(QStringLiteral("emptyLabel"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    m_emptyLabel->hide();

    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    setEmptyText(QStringLiteral("暂时没有内容"));
}

void VideoGrid::clear()
{
    for (VideoCard *card : m_cards) {
        m_layout->removeWidget(card);
        delete card;
    }
    m_cards.clear();
    m_columns = 0;
    m_emptyLabel->setText(m_emptyText);
    m_emptyLabel->show();
    setMinimumHeight(230);
    m_emptyLabel->setGeometry(0, 0, width(), 230);
}

void VideoGrid::addVideos(const QList<VideoItem> &videos)
{
    if (videos.isEmpty())
        return;

    m_emptyLabel->hide();
    for (const VideoItem &video : videos) {
        if (video.bvid.isEmpty())
            continue;
        auto *card = new VideoCard(video, m_loader, this);
        connect(card, &VideoCard::clicked, this, &VideoGrid::videoActivated);
        m_cards.append(card);
    }
    relayout();
}

void VideoGrid::setEmptyText(const QString &text)
{
    m_emptyText = text;
    if (m_cards.isEmpty()) {
        m_emptyLabel->setText(m_emptyText);
        m_emptyLabel->show();
        m_emptyLabel->setGeometry(0, 0, width(), qMax(height(), 230));
    }
}

void VideoGrid::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    relayout();
}

void VideoGrid::relayout()
{
    if (m_cards.isEmpty()) {
        m_columns = 0;
        setMinimumHeight(230);
        m_emptyLabel->show();
        m_emptyLabel->setText(m_emptyText);
        m_emptyLabel->setGeometry(0, 0, width(), 230);
        return;
    }

    m_emptyLabel->hide();

    const int available = width();
    // 每行固定 4 个视频，卡片宽度按可用宽度均分，窗口放大也不会挤成更多列。
    const int columns = qMin(4, m_cards.size());
    const int cardWidth = qMax(160, (available - (columns - 1) * kHorizontalSpacing) / columns);

    const bool reposition = (columns != m_columns) || (m_layout->count() != m_cards.size());
    if (reposition) {
        for (VideoCard *card : m_cards)
            m_layout->removeWidget(card);
        for (int i = 0; i < m_cards.size(); ++i) {
            m_layout->addWidget(m_cards.at(i), i / columns, i % columns,
                                Qt::AlignLeft | Qt::AlignTop);
        }
        m_columns = columns;
    }
    for (VideoCard *card : m_cards)
        card->setCardWidth(cardWidth);
    m_layout->setContentsMargins(0, 0, 0, 0);

    const int cardHeight = m_cards.first()->cardHeight();
    const int rows = (m_cards.size() + columns - 1) / columns;
    setMinimumHeight(rows * cardHeight + (rows - 1) * kVerticalSpacing);
    updateGeometry();
}

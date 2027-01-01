#include "VideoSurface.h"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QResizeEvent>
#include <QScreen>
#include <QTimer>
#include <QVideoFrame>
#include <QVideoSink>
#include <QVector>

#include <algorithm>

namespace {

// 弹幕密度控制：每条轨道同一时间只放一条弹幕，装不下的直接丢弃。
// 轨道数量和行高决定了同屏密度，调大这两个值画面会更热闹，调小更清爽。
constexpr int kFontPixelSize = 20;
constexpr int kLineHeight = 34;      // 比字号高一些，避免上下两行文字压在一起
constexpr int kMaxScrollLanes = 8;   // 滚动弹幕最多 8 行
constexpr int kMaxTopLanes = 2;      // 顶部固定弹幕最多 2 行
constexpr int kMaxBottomLanes = 2;   // 底部固定弹幕最多 2 行
constexpr double kScrollLifetime = 8.0;
constexpr double kFixedLifetime = 4.5;
constexpr int kMaxSprites = 512;
constexpr int kClickDelayMs = 220;   // 单击/双击判定窗口

bool isScrollMode(int mode)
{
    return mode == 1 || mode == 2 || mode == 3 || mode == 6;
}

int firstFreeLane(QVector<double> &freeAt, double time)
{
    for (int i = 0; i < freeAt.size(); ++i) {
        if (freeAt.at(i) <= time)
            return i;
    }
    return -1;
}

} // namespace

VideoSurface::VideoSurface(QWidget *parent)
    : QWidget(parent)
    , m_sink(new QVideoSink(this))
{
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMinimumHeight(200);
    setCursor(Qt::PointingHandCursor);

    // 弹幕运动由显示刷新率驱动的定时器重绘，位置用本地时钟在播放器回传的
    // position 之间插值，避免按播放器 position 更新频率一格一格地跳。
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setTimerType(Qt::PreciseTimer);
    updateRefreshRate();
    connect(m_refreshTimer, &QTimer::timeout, this, [this]() {
        if (m_playing && m_danmakuVisible && !m_rendered.isEmpty())
            update();
    });

    connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        if (!frame.isValid())
            return;
        const QImage image = frame.toImage();
        if (image.isNull())
            return;
        m_frame = image;
        ++m_frameSerial;
        update();
    });
}

void VideoSurface::setDanmaku(const QList<DanmakuItem> &items)
{
    // 长视频可能加载出上万条弹幕，全部保存既占内存也会拉长搜索区间。
    // 超出上限时按时间等距抽样，保证整段视频都有弹幕覆盖。
    if (m_maxStoredDanmaku > 0 && items.size() > m_maxStoredDanmaku) {
        const double step = static_cast<double>(items.size()) / m_maxStoredDanmaku;
        m_danmaku.clear();
        m_danmaku.reserve(m_maxStoredDanmaku);
        for (int i = 0; i < m_maxStoredDanmaku; ++i)
            m_danmaku.append(items.at(static_cast<int>(i * step)));
    } else {
        m_danmaku = items;
    }

    std::sort(m_danmaku.begin(), m_danmaku.end(),
              [](const DanmakuItem &left, const DanmakuItem &right) {
                  return left.time < right.time;
              });

    rebuildRendered();
    update();
}

void VideoSurface::addDanmaku(const DanmakuItem &item)
{
    m_danmaku.append(item);
    std::sort(m_danmaku.begin(), m_danmaku.end(),
              [](const DanmakuItem &left, const DanmakuItem &right) {
                  return left.time < right.time;
              });
    rebuildRendered();
    update();
}

void VideoSurface::clearDanmaku()
{
    m_danmaku.clear();
    m_rendered.clear();
    m_spriteCache.clear();
    update();
}

void VideoSurface::setDanmakuVisible(bool visible)
{
    if (m_danmakuVisible == visible)
        return;
    m_danmakuVisible = visible;
    update();
}

void VideoSurface::setPosition(qint64 positionMs)
{
    m_basePositionMs = qMax<qint64>(0, positionMs);
    m_positionClock.restart();
    update();
}

void VideoSurface::setPlaying(bool playing)
{
    if (m_playing == playing)
        return;
    if (playing) {
        m_playing = true;
        m_positionClock.restart();
        updateRefreshRate();
        if (m_refreshTimer)
            m_refreshTimer->start();
    } else {
        // 暂停时把插值位置固定下来，继续播放时从这里接着走
        m_basePositionMs = currentPositionMs();
        m_playing = false;
        if (m_refreshTimer)
            m_refreshTimer->stop();
        update();
    }
}

void VideoSurface::setDanmakuDensity(int maxScrollLanes)
{
    m_maxScrollLanes = qBound(1, maxScrollLanes, 32);
    rebuildRendered();
    update();
}

void VideoSurface::setMaxStoredDanmaku(int count)
{
    m_maxStoredDanmaku = qMax(100, count);
}

void VideoSurface::setRefreshRateCap(int hz)
{
    m_refreshRateCap = qMax(0, hz);
    updateRefreshRate();
}

void VideoSurface::setSmoothScaling(bool smooth)
{
    if (m_smoothScaling == smooth)
        return;
    m_smoothScaling = smooth;
    m_scaledSerial = -1;
    update();
}

void VideoSurface::updateRefreshRate()
{
    if (!m_refreshTimer)
        return;
    qreal hz = 60.0;
    if (QScreen *screen = this->screen())
        hz = screen->refreshRate();
    if (hz < 24.0 || hz > 360.0)
        hz = 60.0;
    if (m_refreshRateCap > 0)
        hz = qMin(hz, static_cast<qreal>(m_refreshRateCap));
    m_refreshTimer->setInterval(qMax(1, qRound(1000.0 / hz)));
}

qint64 VideoSurface::currentPositionMs() const
{
    qint64 position = m_basePositionMs;
    if (m_playing && m_positionClock.isValid())
        position += m_positionClock.elapsed();
    return qMax<qint64>(0, position);
}

bool VideoSurface::event(QEvent *event)
{
    if (event->type() == QEvent::ScreenChangeInternal)
        updateRefreshRate();
    return QWidget::event(event);
}

void VideoSurface::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_assignedHeight != height())
        rebuildRendered();
}

void VideoSurface::rebuildRendered()
{
    m_rendered.clear();
    m_assignedHeight = height();
    if (m_danmaku.isEmpty())
        return;

    const int available = qMax(1, (height() - 12) / kLineHeight);
    const int scrollLanes = qMin(available, m_maxScrollLanes);
    const int topLanes = qMin(available, kMaxTopLanes);
    const int bottomLanes = qMin(available, kMaxBottomLanes);

    QVector<double> scrollFree(scrollLanes, -1.0e9);
    QVector<double> topFree(topLanes, -1.0e9);
    QVector<double> bottomFree(bottomLanes, -1.0e9);

    // 按时间顺序一次性分配轨道：每条弹幕占住一行直到自己完全离开屏幕，
    // 期间同一条轨道不再接受新弹幕，装不下的这条就被丢掉。
    for (const DanmakuItem &item : m_danmaku) {
        if (item.text.trimmed().isEmpty())
            continue;

        const bool scrolling = isScrollMode(item.mode);
        const bool top = item.mode == 5;
        const bool bottom = item.mode == 4;
        if (!scrolling && !top && !bottom)
            continue;

        QVector<double> &freeAt = scrolling ? scrollFree : (top ? topFree : bottomFree);
        const int lane = firstFreeLane(freeAt, item.time);
        if (lane < 0)
            continue; // 这一行还在用，直接吞掉这条弹幕

        const double lifetime = scrolling ? kScrollLifetime : kFixedLifetime;
        freeAt[lane] = item.time + lifetime;

        RenderedDanmaku rendered;
        rendered.time = item.time;
        rendered.lifetime = lifetime;
        rendered.lane = lane;
        rendered.scrolling = scrolling;
        rendered.top = top;
        rendered.color = item.color;
        rendered.text = item.text;
        m_rendered.append(rendered);
    }
}

QRect VideoSurface::videoRect() const
{
    if (m_frame.isNull())
        return rect();
    const QSize scaled = m_frame.size().scaled(size(), Qt::KeepAspectRatio);
    return QRect(QPoint((width() - scaled.width()) / 2, (height() - scaled.height()) / 2),
                 scaled);
}

QPixmap VideoSurface::danmakuSprite(const QString &text, quint32 color)
{
    const QString key = QStringLiteral("%1|%2").arg(text).arg(color);
    const auto cached = m_spriteCache.constFind(key);
    if (cached != m_spriteCache.constEnd())
        return cached.value();

    if (m_spriteCache.size() > kMaxSprites)
        m_spriteCache.clear();

    QFont font = this->font();
    font.setPixelSize(kFontPixelSize);
    font.setWeight(QFont::DemiBold);
    const QFontMetrics metrics(font);

    const int padding = 4;
    const int width = metrics.horizontalAdvance(text) + padding * 2;
    const int height = metrics.height() + padding * 2;

    QPixmap sprite(width, height);
    sprite.fill(Qt::transparent);

    QPainter painter(&sprite);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    path.addText(padding, padding + metrics.ascent(), font, text);
    painter.setPen(QPen(QColor(0, 0, 0, 205), 2.0, Qt::SolidLine, Qt::RoundCap,
                        Qt::RoundJoin));
    painter.setBrush(QColor::fromRgb(color));
    painter.drawPath(path);
    painter.end();

    m_spriteCache.insert(key, sprite);
    return sprite;
}

void VideoSurface::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        // 单击要等一小会儿再确认：如果是双击，就只发 doubleClicked，
        // 避免“暂停一下又切全屏”这种别扭行为。
        if (!m_clickPending) {
            m_clickPending = true;
            QTimer::singleShot(kClickDelayMs, this, [this]() {
                if (!m_clickPending)
                    return;
                m_clickPending = false;
                emit clicked();
            });
        }
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void VideoSurface::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_clickPending = false;
        emit doubleClicked();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void VideoSurface::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);

    if (!m_frame.isNull()) {
        const QSize target = m_frame.size().scaled(size(), Qt::KeepAspectRatio);
        if (m_scaledFrame.isNull() || m_scaledFrameSize != target
            || m_scaledSerial != m_frameSerial) {
            m_scaledFrame = m_frame.scaled(
                target, Qt::IgnoreAspectRatio,
                m_smoothScaling ? Qt::SmoothTransformation : Qt::FastTransformation);
            m_scaledFrameSize = target;
            m_scaledSerial = m_frameSerial;
        }
        painter.drawImage(videoRect().topLeft(), m_scaledFrame);
    }

    if (!m_danmakuVisible || m_rendered.isEmpty())
        return;

    const double now = static_cast<double>(currentPositionMs()) / 1000.0;

    // 轨道已经固定，这里只按时间窗取出正在显示的那几条。
    const auto begin = std::lower_bound(m_rendered.cbegin(), m_rendered.cend(),
                                        now - kScrollLifetime,
                                        [](const RenderedDanmaku &item, double value) {
                                            return item.time < value;
                                        });

    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

    for (auto it = begin; it != m_rendered.cend() && it->time <= now; ++it) {
        const RenderedDanmaku &item = *it;
        if (now >= item.time + item.lifetime)
            continue;

        const QPixmap sprite = danmakuSprite(item.text, item.color);
        const int y = 8 + item.lane * kLineHeight;
        if (item.scrolling) {
            const double progress = (now - item.time) / item.lifetime;
            const int x = static_cast<int>(width() - progress * (width() + sprite.width()));
            painter.drawPixmap(x, y - 4, sprite);
        } else {
            const int x = (width() - sprite.width()) / 2;
            if (item.top)
                painter.drawPixmap(x, y - 4, sprite);
            else
                painter.drawPixmap(x, height() - 8 - (item.lane + 1) * kLineHeight - 4,
                                   sprite);
        }
    }
}

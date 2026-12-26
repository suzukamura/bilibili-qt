#pragma once

#include "Models.h"

#include <QHash>
#include <QImage>
#include <QList>
#include <QPixmap>
#include <QWidget>

class QVideoSink;

// 视频画面 + 弹幕叠加层。
// 画面帧先缩放到控件尺寸并缓存，弹幕文本也预先渲染成小图，
// 这样每次重绘只做贴图，弹幕密集时不会拖垮主线程。
class VideoSurface : public QWidget
{
    Q_OBJECT

public:
    explicit VideoSurface(QWidget *parent = nullptr);

    QVideoSink *videoSink() const { return m_sink; }

signals:
    void clicked();
    void doubleClicked();

public:
    void setDanmaku(const QList<DanmakuItem> &items);
    void clearDanmaku();
    void setDanmakuVisible(bool visible);
    void setPosition(qint64 positionMs);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    // 加载时就把每条弹幕固定到某一行轨道上，装不下的直接丢弃。
    // 轨道只在加载（或控件尺寸变化）时分配一次，播放过程中不会再变，
    // 否则弹幕会随着时间窗滑动而整体跳行。
    struct RenderedDanmaku
    {
        double time = 0.0;
        double lifetime = 0.0;
        int lane = 0;
        bool scrolling = false;
        bool top = false;
        quint32 color = 0xffffff;
        QString text;
    };

    void rebuildRendered();
    void scheduleRepaint();
    QPixmap danmakuSprite(const QString &text, quint32 color);
    QRect videoRect() const;

    QVideoSink *m_sink = nullptr;
    QImage m_frame;
    QImage m_scaledFrame;
    QSize m_scaledFrameSize;
    qint64 m_frameSerial = 0;
    qint64 m_scaledSerial = -1;

    QList<DanmakuItem> m_danmaku;
    QList<RenderedDanmaku> m_rendered;
    int m_assignedHeight = -1;
    QHash<QString, QPixmap> m_spriteCache;

    qint64 m_positionMs = 0;
    bool m_danmakuVisible = true;
    bool m_repaintPending = false;
    bool m_clickPending = false;
};

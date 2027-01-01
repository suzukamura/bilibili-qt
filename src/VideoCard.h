#pragma once

#include "Models.h"

#include <QFrame>
#include <QList>
#include <QPixmap>
#include <QString>
#include <QWidget>

class ImageLoader;
class QGridLayout;
class QLabel;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;

class CoverWidget : public QWidget
{
public:
    CoverWidget(const QString &durationText, qint64 views, qint64 danmaku,
                QWidget *parent = nullptr);

    void setPixmap(const QPixmap &pixmap);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QPixmap m_pixmap;
    QString m_stats;
    QString m_duration;
};

class VideoCard : public QFrame
{
    Q_OBJECT

public:
    explicit VideoCard(const VideoItem &video, ImageLoader *loader, QWidget *parent = nullptr);
    QString bvid() const { return m_bvid; }
    void setCardWidth(int width);
    int cardHeight() const { return m_cardHeight; }

signals:
    void clicked(const QString &bvid);

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QString m_bvid;
    CoverWidget *m_cover = nullptr;
    QLabel *m_titleLabel = nullptr;
    int m_cardHeight = 202;
};

class VideoGrid : public QWidget
{
    Q_OBJECT

public:
    explicit VideoGrid(ImageLoader *loader, QWidget *parent = nullptr);

    void clear();
    void addVideos(const QList<VideoItem> &videos);
    int count() const { return m_cards.size(); }
    void setEmptyText(const QString &text);

signals:
    void videoActivated(const QString &bvid);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void relayout();

    ImageLoader *m_loader = nullptr;
    QGridLayout *m_layout = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QList<VideoCard *> m_cards;
    QString m_emptyText;
    int m_columns = 0;
};

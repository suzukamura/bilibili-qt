#pragma once

#include <QSlider>

// 普通 QSlider 只有拖住滑块才能改值，点击轨道不会跳转。
// 播放器里的进度条和音量条都希望“点哪跳到哪、按住还能继续拖”。
class ClickableSlider : public QSlider
{
    Q_OBJECT

public:
    explicit ClickableSlider(Qt::Orientation orientation, QWidget *parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int valueAt(int x) const;

    bool m_pressed = false;
};

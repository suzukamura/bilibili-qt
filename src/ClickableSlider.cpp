#include "ClickableSlider.h"

#include <QMouseEvent>
#include <QStyle>

ClickableSlider::ClickableSlider(Qt::Orientation orientation, QWidget *parent)
    : QSlider(orientation, parent)
{
    setMinimumHeight(22);
}

int ClickableSlider::valueAt(int x) const
{
    const int handle = 11;
    const int span = qMax(1, width() - handle);
    const int position = qBound(0, x - handle / 2, span);
    return QStyle::sliderValueFromPosition(minimum(), maximum(), position, span);
}

void ClickableSlider::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || maximum() <= minimum()) {
        QSlider::mousePressEvent(event);
        return;
    }

    m_pressed = true;
    emit sliderPressed();
    setValue(valueAt(static_cast<int>(event->position().x())));
    event->accept();
}

void ClickableSlider::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_pressed) {
        QSlider::mouseMoveEvent(event);
        return;
    }

    setValue(valueAt(static_cast<int>(event->position().x())));
    event->accept();
}

void ClickableSlider::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_pressed) {
        QSlider::mouseReleaseEvent(event);
        return;
    }

    m_pressed = false;
    setValue(valueAt(static_cast<int>(event->position().x())));
    emit sliderReleased();
    event->accept();
}

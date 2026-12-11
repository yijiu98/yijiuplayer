#include "seekslider.h"

#include <QMouseEvent>
#include <QPainter>
#include <QStyleOptionSlider>
#include <QToolTip>

#include <cmath>

SeekSlider::SeekSlider(QWidget *parent)
    : QSlider(Qt::Horizontal, parent)
{
    setMouseTracking(true);
    setMinimumHeight(22);
    setCursor(Qt::PointingHandCursor);
}

void SeekSlider::setDuration(double seconds)
{
    m_duration = seconds;
}

double SeekSlider::valueAtX(qreal x) const
{
    const qreal ratio = width() > 0 ? qBound<qreal>(0.0, x / width(), 1.0) : 0.0;
    return minimum() + ratio * (maximum() - minimum());
}

void SeekSlider::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const bool active = m_hovered || m_dragging || isSliderDown();
    const qreal grooveHeight = active ? 6.0 : 4.0;
    const qreal margin = active ? 7.0 : 2.0;
    const QRectF groove(margin, (height() - grooveHeight) / 2.0,
                        width() - 2.0 * margin, grooveHeight);

    const double span = maximum() > minimum() ? double(maximum() - minimum()) : 1.0;
    const qreal ratio = qBound(0.0, (value() - minimum()) / span, 1.0);

    painter.setPen(Qt::NoPen);
    painter.setBrush(palette().color(QPalette::Mid));
    painter.drawRoundedRect(groove, grooveHeight / 2.0, grooveHeight / 2.0);

    if (ratio > 0.0) {
        const qreal fillWidth = qMax(grooveHeight, groove.width() * ratio);
        painter.setBrush(QColor(59, 130, 246));
        painter.drawRoundedRect(QRectF(groove.left(), groove.top(), fillWidth, groove.height()),
                                grooveHeight / 2.0, grooveHeight / 2.0);
    }

    if (active) {
        const qreal cx = groove.left() + groove.width() * ratio;
        const qreal cy = height() / 2.0;
        painter.setBrush(QColor(59, 130, 246));
        painter.setPen(QPen(QColor(255, 255, 255), 2.0));
        painter.drawEllipse(QPointF(cx, cy), 6.5, 6.5);
    }
}

void SeekSlider::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const qreal x = event->position().x();
        const QPoint globalPos = event->globalPosition().toPoint();
#else
        const qreal x = event->x();
        const QPoint globalPos = event->globalPos();
#endif
        setValue(qRound(valueAtX(x)));
        emit sliderPressed();
        emit sliderMoved(value());
        updateHoverTip(globalPos, x);
        update();
        event->accept();
        return;
    }
    QSlider::mousePressEvent(event);
}

void SeekSlider::mouseMoveEvent(QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const qreal x = event->position().x();
    const QPoint globalPos = event->globalPosition().toPoint();
#else
    const qreal x = event->x();
    const QPoint globalPos = event->globalPos();
#endif
    m_hoverX = x;
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        setValue(qRound(valueAtX(x)));
        emit sliderMoved(value());
        updateHoverTip(globalPos, x);
        update();
        event->accept();
        return;
    }
    if (m_hovered)
        updateHoverTip(globalPos, x);
    update();
    QSlider::mouseMoveEvent(event);
}

void SeekSlider::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        update();
        emit sliderReleased();
        event->accept();
        return;
    }
    QSlider::mouseReleaseEvent(event);
}

void SeekSlider::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    m_hoverX = event->position().x();
#else
    m_hoverX = event->x();
#endif
    update();
    QSlider::enterEvent(event);
}

void SeekSlider::leaveEvent(QEvent *event)
{
    m_hovered = false;
    if (!m_dragging)
        QToolTip::hideText();
    update();
    QSlider::leaveEvent(event);
}

void SeekSlider::updateHoverTip(const QPoint &globalPos, qreal x)
{
    if (m_duration <= 0)
        return;
    const double ratio = width() > 0 ? qBound(0.0, x / width(), 1.0) : 0.0;
    QToolTip::showText(globalPos, formatTime(ratio * m_duration), this);
}

QString SeekSlider::formatTime(double seconds)
{
    if (seconds < 0 || !std::isfinite(seconds))
        seconds = 0;
    const int total = int(seconds + 0.5);
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h)
            .arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

#include "iconbutton.h"

#include <QPainter>

namespace {
constexpr int kSize = 36;
constexpr int kIcon = 22;
}

IconButton::IconButton(const QIcon &icon, const QString &toolTip, QWidget *parent)
    : QAbstractButton(parent)
{
    setIcon(icon);
    setToolTip(toolTip);
    setAccessibleName(toolTip);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    // Tamaño fijo directo: llamar aquí a sizeHint(), que es virtual, no
    // usaría la versión de una posible clase derivada.
    setFixedSize(kSize, kSize);
}

void IconButton::setHighlighted(bool on, const QColor &color)
{
    if (m_highlighted == on && m_highlightColor == color)
        return;
    m_highlighted = on;
    m_highlightColor = color;
    update();
}

QSize IconButton::sizeHint() const
{
    return {kSize, kSize};
}

void IconButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    QColor bg(255, 255, 255, 0);
    if (m_highlighted)
        bg = m_highlightColor;
    else if (isDown())
        bg = QColor(255, 255, 255, 90);
    else if (m_hover && isEnabled())
        bg = QColor(255, 255, 255, 55);

    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawEllipse(rect().adjusted(1, 1, -1, -1));

    const int s = isDown() ? kIcon - 2 : kIcon;
    const QRect r((width() - s) / 2, (height() - s) / 2, s, s);
    p.setOpacity(isEnabled() ? 1.0 : 0.35);
    icon().paint(&p, r, Qt::AlignCenter);
}

void IconButton::enterEvent(QEnterEvent *event)
{
    m_hover = true;
    update();
    QAbstractButton::enterEvent(event);
}

void IconButton::leaveEvent(QEvent *event)
{
    m_hover = false;
    update();
    QAbstractButton::leaveEvent(event);
}

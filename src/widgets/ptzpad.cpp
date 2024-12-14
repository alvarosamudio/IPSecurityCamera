#include "ptzpad.h"

#include "iconbutton.h"
#include "svgicon.h"

#include <QGridLayout>

using namespace Qt::StringLiterals;

PtzPad::PtzPad(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(u"ptzPad"_s);
    setStyleSheet(u"#ptzPad{background:rgba(0,0,0,130);border-radius:14px;}"_s);

    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(4, 4, 4, 4);
    grid->setSpacing(0);

    struct Button { const char *icon; const char *tip; int key; int row; int col; };
    const Button buttons[] = {
        {"ptz-up",    QT_TR_NOOP("Up"),       Qt::Key_Up,    0, 1},
        {"ptz-left",  QT_TR_NOOP("Left"),     Qt::Key_Left,  1, 0},
        {"ptz-right", QT_TR_NOOP("Right"),    Qt::Key_Right, 1, 2},
        {"ptz-down",  QT_TR_NOOP("Down"),     Qt::Key_Down,  2, 1},
        {"zoom-in",   QT_TR_NOOP("Zoom in"),  Qt::Key_Plus,  0, 3},
        {"zoom-out",  QT_TR_NOOP("Zoom out"), Qt::Key_Minus, 2, 3},
    };
    for (const Button &b : buttons) {
        auto *btn = new IconButton(svgIcon(u":/icons/actions/%1.svg"_s.arg(QLatin1StringView(b.icon))),
                                   tr(b.tip), this);
        const int key = b.key;
        connect(btn, &IconButton::pressed, this, [this, key] { emit pressed(key); });
        connect(btn, &IconButton::released, this, [this, key] { emit released(key); });
        grid->addWidget(btn, b.row, b.col);
    }
    // Separación entre la cruceta y la columna del zoom.
    grid->setColumnMinimumWidth(3, 44);
    adjustSize();
}

#pragma once

#include <QFrame>

/**
 * Cruceta en pantalla para mover una cámara PTZ:
 *
 *        ▲      [+]
 *     ◀     ▶
 *        ▼      [−]
 *
 * Cada botón emite pressed(tecla) al pulsarlo y released(tecla) al soltarlo
 * (o al sacar el ratón del botón), con las mismas teclas que el teclado
 * (Qt::Key_Up, Qt::Key_Plus...), para tratar igual teclado y ratón.
 */
class PtzPad : public QFrame
{
    Q_OBJECT
public:
    explicit PtzPad(QWidget *parent = nullptr);

signals:
    void pressed(int key);
    void released(int key);
};

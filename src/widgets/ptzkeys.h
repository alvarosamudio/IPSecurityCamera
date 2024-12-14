#pragma once

#include "camera/cameraconfig.h"

#include <QObject>
#include <QSet>

class PtzController;
class QKeyEvent;

/**
 * Traduce el teclado a movimientos PTZ de una cámara:
 *   ← → ↑ ↓  girar / inclinar (dos a la vez = diagonal)
 *   + −      acercar / alejar (también RePág / AvPág)
 * El movimiento dura mientras se mantienen las teclas; al soltarlas se para.
 */
class PtzKeys : public QObject
{
    Q_OBJECT
public:
    explicit PtzKeys(QObject *parent = nullptr);

    void setCamera(const CameraConfig &camera);

    /// true si la tecla es de PTZ y se ha consumido.
    bool keyPress(QKeyEvent *event);
    bool keyRelease(QKeyEvent *event);
    /// Lo mismo que pulsar / soltar una tecla (para los botones en pantalla).
    void press(int key);
    void release(int key);
    /// Suelta todo y para la cámara (al perder el foco, salir, etc.).
    void releaseAll();
    /// Prepara la conexión PTZ por adelantado (p. ej. al abrir la cruceta).
    void warmUp();

    static bool isPtzKey(int key);

signals:
    void message(const QString &text);
    /// La cámara no tiene PTZ: no tiene sentido ofrecer los controles.
    void unsupported();

private:
    void apply();
    void ensureController();

    CameraConfig m_camera;
    PtzController *m_ptz = nullptr;
    QSet<int> m_held;
    bool m_unsupported = false;
};

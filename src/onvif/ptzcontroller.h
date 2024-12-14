#pragma once

#include "camera/cameraconfig.h"

#include <QObject>
#include <QString>

class OnvifClient;
class QTimer;

/**
 * Mueve una cámara por ONVIF PTZ (giro, inclinación y zoom) con movimiento
 * continuo: move() fija la velocidad deseada y stop() la detiene.
 *
 * - La primera orden prepara la conexión: lee el reloj de la cámara y busca
 *   el perfil de vídeo con configuración PTZ. Si no hay, emite unsupported().
 * - Las peticiones van de una en una (el servicio ONVIF de muchas cámaras no
 *   aguanta varias a la vez). Si la velocidad cambia mientras hay una en
 *   curso, sólo se envía la última: no se acumulan órdenes viejas.
 * - Cada movimiento lleva un Timeout corto que se renueva mientras dure: si se
 *   pierde la conexión o la app se cierra, la cámara se para sola.
 */
class PtzController : public QObject
{
    Q_OBJECT
public:
    explicit PtzController(const CameraConfig &camera, QObject *parent = nullptr);

    /// Velocidades entre -1 y 1. pan: + derecha; tilt: + arriba; zoom: + acercar.
    void move(double pan, double tilt, double zoom);
    void stop() { move(0, 0, 0); }
    /// Prepara la conexión (reloj + perfil PTZ) sin mover nada, para que la
    /// primera orden responda en seguida.
    void warmUp();

    /// Token del primer perfil con <PTZConfiguration> en una respuesta
    /// GetProfiles, o vacío si ninguno la tiene.
    static QString ptzProfileToken(const QByteArray &getProfilesXml);

signals:
    void unsupported(const QString &reason);
    void error(const QString &message);

private:
    struct Velocity
    {
        double pan = 0, tilt = 0, zoom = 0;
        bool isZero() const { return pan == 0 && tilt == 0 && zoom == 0; }
        bool operator==(const Velocity &) const = default;
    };

    void prepare();
    void sendNext();
    void sendVelocity(const Velocity &v);
    void sendStop();
    void onReply(const QByteArray &data, const QString &error);

    enum class State { Unprepared, Preparing, Ready, Unsupported };

    CameraConfig m_camera;
    OnvifClient *m_onvif = nullptr;
    QTimer *m_refresh = nullptr;
    State m_state = State::Unprepared;
    QString m_profileToken;
    Velocity m_target; ///< lo que pide el usuario ahora
    Velocity m_sent;   ///< lo último que aceptó la cámara
    bool m_busy = false;
    bool m_forceResend = false; ///< renovar el Timeout aunque no cambie nada
    bool m_errorShown = false;
};

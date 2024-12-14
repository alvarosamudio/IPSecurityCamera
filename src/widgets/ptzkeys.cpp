#include "ptzkeys.h"

#include "onvif/ptzcontroller.h"

#include <QKeyEvent>

#include <algorithm>

namespace {
/// Velocidades sobre 1 (el máximo de la cámara).
constexpr double kSpeed = 0.5;
constexpr double kZoomSpeed = 0.5;
} // namespace

PtzKeys::PtzKeys(QObject *parent)
    : QObject(parent)
{
}

void PtzKeys::setCamera(const CameraConfig &camera)
{
    if (camera == m_camera)
        return;
    releaseAll();
    delete m_ptz;
    m_ptz = nullptr;
    m_unsupported = false;
    m_camera = camera;
}

bool PtzKeys::isPtzKey(int key)
{
    switch (key) {
    case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down:
    case Qt::Key_Plus: case Qt::Key_Minus: case Qt::Key_Equal:
    case Qt::Key_PageUp: case Qt::Key_PageDown:
        return true;
    default:
        return false;
    }
}

bool PtzKeys::keyPress(QKeyEvent *event)
{
    if (!isPtzKey(event->key()) || !m_camera.isValid())
        return false;
    if (event->isAutoRepeat())
        return true; // ya se está moviendo; el controlador renueva la orden
    if (!m_camera.hasOnvif()) {
        if (!m_unsupported)
            emit message(tr("To move this camera with the arrow keys, set its ONVIF port in “Edit camera”"));
        m_unsupported = true;
        return true;
    }
    press(event->key());
    return true;
}

void PtzKeys::press(int key)
{
    if (m_unsupported || !m_camera.hasOnvif() || m_held.contains(key))
        return;
    m_held.insert(key);
    apply();
}

void PtzKeys::release(int key)
{
    if (m_held.remove(key))
        apply();
}

bool PtzKeys::keyRelease(QKeyEvent *event)
{
    if (!isPtzKey(event->key()))
        return false;
    if (!event->isAutoRepeat())
        release(event->key());
    return true;
}

void PtzKeys::releaseAll()
{
    if (m_held.isEmpty())
        return;
    m_held.clear();
    apply();
}

void PtzKeys::warmUp()
{
    if (m_unsupported || !m_camera.hasOnvif())
        return;
    ensureController();
    m_ptz->warmUp();
}

void PtzKeys::ensureController()
{
    if (!m_ptz) {
        m_ptz = new PtzController(m_camera, this);
        connect(m_ptz, &PtzController::unsupported, this, [this](const QString &reason) {
            m_unsupported = true;
            m_held.clear();
            emit message(reason);
            emit unsupported();
        });
        connect(m_ptz, &PtzController::error, this, &PtzKeys::message);
    }
}

void PtzKeys::apply()
{
    if (!m_ptz && (m_held.isEmpty() || !m_camera.hasOnvif()))
        return;
    ensureController();

    const double speed = kSpeed;
    auto held = [this](int k) { return m_held.contains(k) ? 1.0 : 0.0; };
    const double pan = (held(Qt::Key_Right) - held(Qt::Key_Left)) * speed;
    const double tilt = (held(Qt::Key_Up) - held(Qt::Key_Down)) * speed;
    const double zoom = (std::max({held(Qt::Key_Plus), held(Qt::Key_Equal), held(Qt::Key_PageUp)})
                         - std::max(held(Qt::Key_Minus), held(Qt::Key_PageDown)))
                        * kZoomSpeed;
    // Cámara al revés: se invierten giro e inclinación (el zoom no cambia).
    const double dir = m_camera.invertPtz ? -1.0 : 1.0;
    m_ptz->move(pan * dir, tilt * dir, zoom);
}

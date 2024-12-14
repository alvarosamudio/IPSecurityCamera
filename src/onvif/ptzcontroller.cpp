#include "ptzcontroller.h"

#include "onvifclient.h"

#include <QRegularExpression>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {
const QString kPtzNs = u"http://www.onvif.org/ver20/ptz/wsdl"_s;
const QString kMediaNs = u"http://www.onvif.org/ver10/media/wsdl"_s;
const QString kSchemaNs = u"http://www.onvif.org/ver10/schema"_s;

/// Duración de cada orden de movimiento: si no llega otra antes (porque se
/// cortó la red o se cerró la app), la cámara se para sola.
constexpr int kMoveTimeoutSecs = 3;
/// Mientras se mantiene una dirección, se renueva la orden con este intervalo.
constexpr int kRefreshMs = 2000;

QString number(double v)
{
    return QString::number(v, 'f', 2);
}
} // namespace

PtzController::PtzController(const CameraConfig &camera, QObject *parent)
    : QObject(parent)
    , m_camera(camera)
    , m_onvif(new OnvifClient(this))
    , m_refresh(new QTimer(this))
{
    m_onvif->setCredentials(camera.user, camera.password);
    m_refresh->setInterval(kRefreshMs);
    connect(m_refresh, &QTimer::timeout, this, [this] {
        m_forceResend = true;
        sendNext();
    });
}

QString PtzController::ptzProfileToken(const QByteArray &xml)
{
    const QString text = QString::fromUtf8(xml);
    static const QRegularExpression profileTag(
        uR"re(<(?:\w+:)?Profiles\b[^>]*\btoken="([^"]+)")re"_s);
    QList<QRegularExpressionMatch> matches;
    for (auto it = profileTag.globalMatch(text); it.hasNext();)
        matches << it.next();
    for (qsizetype i = 0; i < matches.size(); ++i) {
        const qsizetype from = matches.at(i).capturedEnd();
        const qsizetype to = i + 1 < matches.size() ? matches.at(i + 1).capturedStart()
                                                    : text.size();
        if (QStringView(text).mid(from, to - from).contains(u"PTZConfiguration"))
            return matches.at(i).captured(1);
    }
    return QString();
}

void PtzController::move(double pan, double tilt, double zoom)
{
    m_target = {qBound(-1.0, pan, 1.0), qBound(-1.0, tilt, 1.0), qBound(-1.0, zoom, 1.0)};
    if (m_target.isZero())
        m_refresh->stop();
    else if (!m_refresh->isActive())
        m_refresh->start();

    switch (m_state) {
    case State::Unprepared:
        if (!m_target.isZero())
            prepare();
        break;
    case State::Ready:
        sendNext();
        break;
    case State::Preparing:   // se enviará al terminar de preparar
    case State::Unsupported:
        break;
    }
}

void PtzController::warmUp()
{
    if (m_state == State::Unprepared)
        prepare();
}

void PtzController::prepare()
{
    if (!m_camera.hasOnvif()) {
        m_state = State::Unsupported;
        emit unsupported(tr("Set the ONVIF port of this camera to move it"));
        return;
    }
    m_state = State::Preparing;
    m_busy = true;
    m_onvif->measureClock(m_camera.onvifEndpoint(), [this] {
        m_onvif->call(m_camera.onvifEndpoint(), kMediaNs + u"/GetProfiles"_s,
                      u"<GetProfiles xmlns=\"%1\"/>"_s.arg(kMediaNs), true,
                      [this](const QByteArray &data, const QString &err) {
            m_busy = false;
            if (!err.isEmpty()) {
                // Puede ser algo pasajero: se reintentará con la próxima orden.
                m_state = State::Unprepared;
                m_refresh->stop();
                emit error(err);
                return;
            }
            m_profileToken = ptzProfileToken(data);
            if (m_profileToken.isEmpty()) {
                m_state = State::Unsupported;
                m_refresh->stop();
                emit unsupported(tr("This camera cannot be moved (it has no ONVIF PTZ)"));
                return;
            }
            m_state = State::Ready;
            sendNext();
        });
    });
}

void PtzController::sendNext()
{
    if (m_state != State::Ready || m_busy)
        return;
    if (m_target == m_sent && !m_forceResend)
        return;
    m_forceResend = false;
    if (m_target.isZero())
        sendStop();
    else
        sendVelocity(m_target);
}

void PtzController::sendVelocity(const Velocity &v)
{
    // Sólo se incluye lo que se mueve: algunas cámaras sin zoom rechazan la
    // orden entera si lleva <Zoom>.
    QString velocity;
    if (v.pan != 0 || v.tilt != 0)
        velocity += u"<PanTilt xmlns=\"%1\" x=\"%2\" y=\"%3\"/>"_s
                        .arg(kSchemaNs, number(v.pan), number(v.tilt));
    if (v.zoom != 0)
        velocity += u"<Zoom xmlns=\"%1\" x=\"%2\"/>"_s.arg(kSchemaNs, number(v.zoom));

    const QString body =
        u"<ContinuousMove xmlns=\"%1\"><ProfileToken>%2</ProfileToken>"
        u"<Velocity>%3</Velocity><Timeout>PT%4S</Timeout></ContinuousMove>"_s
            .arg(kPtzNs, m_profileToken.toHtmlEscaped(), velocity)
            .arg(kMoveTimeoutSecs);
    m_busy = true;
    const Velocity sending = v;
    m_onvif->call(m_camera.onvifEndpoint(), kPtzNs + u"/ContinuousMove"_s, body, true,
                  [this, sending](const QByteArray &data, const QString &err) {
        if (err.isEmpty() && OnvifClient::faultMessage(data).isEmpty())
            m_sent = sending;
        onReply(data, err);
    });
}

void PtzController::sendStop()
{
    const QString body =
        u"<Stop xmlns=\"%1\"><ProfileToken>%2</ProfileToken>"
        u"<PanTilt>true</PanTilt><Zoom>true</Zoom></Stop>"_s
            .arg(kPtzNs, m_profileToken.toHtmlEscaped());
    m_busy = true;
    m_onvif->call(m_camera.onvifEndpoint(), kPtzNs + u"/Stop"_s, body, true,
                  [this](const QByteArray &data, const QString &err) {
        if (err.isEmpty())
            m_sent = {}; // aunque falle con Fault, el Timeout la parará
        onReply(data, err);
    });
}

void PtzController::onReply(const QByteArray &data, const QString &err)
{
    m_busy = false;
    QString problem = err;
    if (problem.isEmpty())
        problem = OnvifClient::faultMessage(data);
    if (!problem.isEmpty()) {
        // Un aviso por tanda de errores, no uno por cada tecla.
        if (!m_errorShown)
            emit error(tr("The camera rejected the movement: %1").arg(problem));
        m_errorShown = true;
        // No insistir (ni renovar) hasta que el usuario pida otra cosa: así
        // una orden rechazada no se repite en bucle contra la cámara.
        m_sent = m_target;
        m_refresh->stop();
        return;
    } else {
        m_errorShown = false;
    }
    sendNext(); // por si el usuario cambió de dirección mientras tanto
}

#include "mjpegstream.h"

#include <QCoreApplication>
#include <QMutexLocker>
#include <QTcpSocket>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {
constexpr int kConnectTimeoutMs = 5000;
constexpr int kStallTimeoutMs = 10000;   // sin fotogramas => reconectar
constexpr int kMaxBackoffMs = 30000;
constexpr qsizetype kMaxHeadBytes = 8192;
} // namespace

// ============================================================ MjpegStream

MjpegStream::MjpegStream(QObject *parent)
    : QObject(parent)
{
    m_thread.setObjectName(u"MjpegStream"_s);
    m_worker = new MjpegWorker(this);
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    connect(m_worker, &MjpegWorker::stateChanged, this,
            [this](State s, const QString &msg) {
                m_state = s;
                emit stateChanged(s, msg);
            });
    connect(m_worker, &MjpegWorker::recordingChanged, this,
            [this](bool rec, const QString &path, const QString &err) {
                m_recording = rec;
                emit recordingChanged(rec, path, err);
            });
    m_thread.start();
}

MjpegStream::~MjpegStream()
{
    MjpegWorker *w = m_worker;
    QMetaObject::invokeMethod(w, [w] { w->stop(); }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

void MjpegStream::start(const CameraConfig &config)
{
    MjpegWorker *w = m_worker;
    QMetaObject::invokeMethod(w, [w, config] { w->start(config); });
}

void MjpegStream::stop()
{
    MjpegWorker *w = m_worker;
    QMetaObject::invokeMethod(w, [w] { w->stop(); });
    QMutexLocker lock(&m_mutex);
    m_latest = {};
    m_hasNew = false;
}

void MjpegStream::startRecording(const QString &filePath)
{
    MjpegWorker *w = m_worker;
    QMetaObject::invokeMethod(w, [w, filePath] { w->startRecording(filePath); });
}

void MjpegStream::stopRecording()
{
    MjpegWorker *w = m_worker;
    QMetaObject::invokeMethod(w, [w] { w->stopRecording(); });
}

MjpegStream::Frame MjpegStream::takeFrame()
{
    QMutexLocker lock(&m_mutex);
    m_notifyPending = false;
    if (!m_hasNew)
        return {};
    m_hasNew = false;
    return m_latest;
}

MjpegStream::Frame MjpegStream::lastFrame() const
{
    QMutexLocker lock(&m_mutex);
    return m_latest;
}

void MjpegStream::publishFrame(Frame &&frame)
{
    bool notify = false;
    {
        QMutexLocker lock(&m_mutex);
        m_latest = std::move(frame);
        m_hasNew = true;
        if (!m_notifyPending) {
            m_notifyPending = true;
            notify = true;
        }
    }
    if (notify)
        emit frameAvailable(); // conexión en cola hacia el hilo de la interfaz
}

// ============================================================ MjpegWorker

MjpegWorker::MjpegWorker(MjpegStream *owner)
    : m_owner(owner)
{
}

void MjpegWorker::ensureObjects()
{
    if (m_socket)
        return;

    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &MjpegWorker::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &MjpegWorker::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, [this] {
        onSocketClosed(tr("The camera closed the connection"));
    });
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError err) {
        if (err != QAbstractSocket::RemoteHostClosedError)
            onSocketClosed(m_socket->errorString());
    });

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &MjpegWorker::connectToCamera);

    // Vigila tanto el tiempo de conexión como un flujo que se queda congelado.
    m_watchdog = new QTimer(this);
    m_watchdog->setSingleShot(true);
    connect(m_watchdog, &QTimer::timeout, this, [this] {
        const bool connecting = m_socket->state() != QAbstractSocket::ConnectedState;
        m_socket->abort();
        scheduleReconnect(connecting ? tr("Connection timed out")
                                     : tr("No images received"));
    });
}

void MjpegWorker::start(const CameraConfig &config)
{
    ensureObjects();
    stop();
    m_config = config;
    m_active = true;
    m_attempt = 0;
    connectToCamera();
}

void MjpegWorker::stop()
{
    m_active = false;
    m_streaming = false;
    stopRecording();
    if (!m_socket)
        return;
    m_reconnectTimer->stop();
    m_watchdog->stop();
    m_socket->blockSignals(true);
    m_socket->abort();
    m_socket->blockSignals(false);
    m_parser.reset();
    emit stateChanged(MjpegStream::State::Idle, {});
}

void MjpegWorker::startRecording(const QString &filePath)
{
    QString error;
    if (m_recorder.start(filePath, &error))
        emit recordingChanged(true, filePath, {});
    else
        emit recordingChanged(false, filePath, error);
}

void MjpegWorker::stopRecording()
{
    if (!m_recorder.isRecording())
        return;
    const QString path = m_recorder.filePath();
    m_recorder.stop();
    emit recordingChanged(false, path, {});
}

void MjpegWorker::connectToCamera()
{
    if (!m_active)
        return;
    m_parser.reset();
    m_head.clear();
    m_headChecked = false;
    m_streaming = false;

    emit stateChanged(m_attempt == 0 ? MjpegStream::State::Connecting
                                     : MjpegStream::State::Reconnecting,
                      m_config.url().toDisplayString());
    m_socket->abort();
    m_socket->connectToHost(m_config.host.trimmed(), m_config.port);
    m_watchdog->start(kConnectTimeoutMs);
}

void MjpegWorker::onConnected()
{
    const QUrl url = m_config.url();
    QByteArray target = url.path(QUrl::FullyEncoded).toLatin1();
    if (url.hasQuery())
        target += '?' + url.query(QUrl::FullyEncoded).toLatin1();

    QByteArray req;
    req += "GET " + target + " HTTP/1.1\r\n";
    req += "Host: " + url.host(QUrl::FullyEncoded).toLatin1() + ':'
           + QByteArray::number(m_config.port) + "\r\n";
    req += "User-Agent: IPSecurityCamera/" + QCoreApplication::applicationVersion().toLatin1() + "\r\n";
    req += "Accept: multipart/x-mixed-replace, image/jpeg, */*\r\n";
    req += "Connection: keep-alive\r\n";
    if (!m_config.user.isEmpty()) {
        const QByteArray cred = (m_config.user + u':' + m_config.password).toUtf8();
        req += "Authorization: Basic " + cred.toBase64() + "\r\n";
    }
    req += "\r\n";
    m_socket->write(req);
    m_watchdog->start(kStallTimeoutMs);
}

bool MjpegWorker::checkHttpStatus()
{
    // Algunas cámaras no envían cabecera HTTP: sólo se valida si existe.
    if (m_headChecked)
        return true;
    const qsizetype eol = m_head.indexOf("\r\n");
    if (eol < 0 && m_head.size() < kMaxHeadBytes)
        return true; // esperar más datos
    m_headChecked = true;

    if (!m_head.startsWith("HTTP/"))
        return true;
    const QList<QByteArray> parts = m_head.left(eol).split(' ');
    const int code = parts.size() > 1 ? parts.at(1).toInt() : 0;
    m_head.clear();
    if (code < 400)
        return true;

    QString reason;
    switch (code) {
    case 401:
    case 403: reason = tr("Access denied (HTTP %1). Check the user and password.").arg(code); break;
    case 404: reason = tr("Stream not found (HTTP 404). Check the path.");                   break;
    default:  reason = tr("The camera responded with HTTP error %1").arg(code);             break;
    }
    // Un error de credenciales o ruta no se arregla reintentando.
    m_active = false;
    m_watchdog->stop();
    m_socket->blockSignals(true);
    m_socket->abort();
    m_socket->blockSignals(false);
    stopRecording();
    emit stateChanged(MjpegStream::State::Failed, reason);
    return false;
}

void MjpegWorker::onReadyRead()
{
    const QByteArray data = m_socket->readAll();
    if (!m_headChecked) {
        m_head += data.left(kMaxHeadBytes);
        if (!checkHttpStatus())
            return;
    }

    const QList<QByteArray> frames = m_parser.feed(data);
    for (const QByteArray &jpeg : frames) {
        QImage image = QImage::fromData(jpeg, "JPEG");
        if (image.isNull())
            continue;

        m_watchdog->start(kStallTimeoutMs);
        if (!m_streaming) {
            m_streaming = true;
            m_attempt = 0;
            m_fpsFrames = 0;
            m_fps = 0.0;
            m_fpsClock.start();
            emit stateChanged(MjpegStream::State::Streaming, {});
        }

        ++m_fpsFrames;
        const qint64 ms = m_fpsClock.elapsed();
        if (ms >= 1000) {
            m_fps = m_fpsFrames * 1000.0 / double(ms);
            m_fpsFrames = 0;
            m_fpsClock.restart();
        }

        m_recorder.write(jpeg);
        m_owner->publishFrame({std::move(image), jpeg, m_fps});
    }
}

void MjpegWorker::onSocketClosed(const QString &reason)
{
    if (!m_active)
        return;
    scheduleReconnect(reason);
}

void MjpegWorker::scheduleReconnect(const QString &reason)
{
    m_watchdog->stop();
    if (!m_active)
        return;

    if (!m_config.autoReconnect) {
        m_active = false;
        stopRecording();
        emit stateChanged(MjpegStream::State::Failed, reason);
        return;
    }

    if (m_reconnectTimer->isActive())
        return;
    ++m_attempt;
    // 2 s, 4 s, 8 s... hasta 30 s
    const int delay = qMin(kMaxBackoffMs, 1000 << qMin(m_attempt, 5));
    emit stateChanged(MjpegStream::State::Reconnecting,
                      tr("%1 — retrying in %2 s").arg(reason).arg(delay / 1000));
    m_reconnectTimer->start(delay);
}

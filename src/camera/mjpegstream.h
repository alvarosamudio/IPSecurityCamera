#pragma once

#include "cameraconfig.h"
#include "mjpegparser.h"
#include "recorder.h"

#include <QElapsedTimer>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QThread>

class QTcpSocket;
class QTimer;

class MjpegWorker;

/**
 * Recibe un flujo MJPEG por HTTP en un hilo propio, decodifica los
 * fotogramas fuera del hilo de la interfaz y graba en disco si se pide.
 *
 * La interfaz sólo recibe el último fotograma disponible (frameAvailable),
 * así un equipo lento nunca acumula una cola de imágenes atrasadas.
 */
class MjpegStream : public QObject
{
    Q_OBJECT
public:
    enum class State { Idle, Connecting, Streaming, Reconnecting, Failed };
    Q_ENUM(State)

    struct Frame
    {
        QImage image;
        QByteArray jpeg;
        double fps = 0.0;
    };

    explicit MjpegStream(QObject *parent = nullptr);
    ~MjpegStream() override;

    void start(const CameraConfig &config);
    void stop();

    void startRecording(const QString &filePath);
    void stopRecording();

    State state() const { return m_state; }
    bool isRecording() const { return m_recording; }

    /// Toma el último fotograma decodificado (vacío si no hay uno nuevo).
    Frame takeFrame();
    /// Último fotograma recibido (aunque ya se haya tomado).
    Frame lastFrame() const;

signals:
    void frameAvailable();
    void stateChanged(MjpegStream::State state, const QString &message);
    void recordingChanged(bool recording, const QString &filePath, const QString &error);

private:
    friend class MjpegWorker;
    void publishFrame(Frame &&frame);

    QThread m_thread;
    MjpegWorker *m_worker = nullptr;
    State m_state = State::Idle;
    bool m_recording = false;

    mutable QMutex m_mutex;
    Frame m_latest;
    bool m_hasNew = false;
    bool m_notifyPending = false;
};

/// Detalle interno: vive en el hilo de MjpegStream.
class MjpegWorker : public QObject
{
    Q_OBJECT
public:
    explicit MjpegWorker(MjpegStream *owner);

public slots:
    void start(const CameraConfig &config);
    void stop();
    void startRecording(const QString &filePath);
    void stopRecording();

signals:
    void stateChanged(MjpegStream::State state, const QString &message);
    void recordingChanged(bool recording, const QString &filePath, const QString &error);

private:
    void connectToCamera();
    void onConnected();
    void onReadyRead();
    void onSocketClosed(const QString &reason);
    void scheduleReconnect(const QString &reason);
    bool checkHttpStatus();
    void ensureObjects();

    MjpegStream *m_owner;
    CameraConfig m_config;
    QTcpSocket *m_socket = nullptr;
    QTimer *m_reconnectTimer = nullptr;
    QTimer *m_watchdog = nullptr;
    MjpegParser m_parser;
    Recorder m_recorder;
    QByteArray m_head;
    bool m_headChecked = false;
    bool m_active = false;
    bool m_streaming = false;
    int m_attempt = 0;

    QElapsedTimer m_fpsClock;
    int m_fpsFrames = 0;
    double m_fps = 0.0;
};

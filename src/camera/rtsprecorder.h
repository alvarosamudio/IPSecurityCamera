#pragma once

#include <functional>

#include <QObject>
#include <QProcess>
#include <QUrl>

class QTimer;

/**
 * Graba un stream RTSP a MP4 con ffmpeg copiando el vídeo/audio tal cual
 * (sin recodificar), así que apenas usa CPU. El MP4 es fragmentado: si la
 * grabación se corta de golpe, lo grabado hasta ese momento sigue siendo
 * reproducible.
 */
class RtspRecorder : public QObject
{
    Q_OBJECT
public:
    explicit RtspRecorder(QObject *parent = nullptr);
    ~RtspRecorder() override;

    static bool isAvailable();   ///< ffmpeg instalado

    /// Guarda un fotograma JPEG del flujo RTSP (con ffmpeg, en segundo plano).
    /// done(ok, error) se llama en el hilo de context; nunca si context muere.
    static void grabFrame(const QUrl &source, const QString &filePath, QObject *context,
                          std::function<void(bool ok, const QString &error)> done);

    bool start(const QUrl &source, const QString &filePath, QString *error = nullptr);
    void stop();
    bool isRecording() const;
    QString filePath() const { return m_filePath; }

signals:
    /// recording=false con error no vacío si ffmpeg terminó por un fallo.
    void recordingChanged(bool recording, const QString &filePath, const QString &error);

private:
    QProcess *m_process = nullptr;
    QTimer *m_killTimer = nullptr;
    QString m_filePath;
    bool m_stopping = false;
};

#pragma once

#include "camera/cameraconfig.h"
#include "camera/mjpegstream.h"
#include "camera/motiondetector.h"

#include <QElapsedTimer>

#include <QIcon>
#include <QImage>
#include <QVideoFrame>
#include <QWidget>

class QMediaPlayer;
class QVideoSink;
class QTimer;
class RtspRecorder;

/**
 * Superficie de reproducción que abstrae el transporte:
 *  - MJPEG por HTTP  -> MjpegStream (hilo propio)
 *  - RTSP (ONVIF)    -> QMediaPlayer (FFmpeg) hacia un QVideoSink
 *
 * En ambos casos el fotograma se pinta aquí mismo, así los controles
 * superpuestos de la ficha siempre quedan por encima del vídeo.
 */
class VideoView : public QWidget
{
    Q_OBJECT
public:
    explicit VideoView(QWidget *parent = nullptr);
    ~VideoView() override;

    /// lowQuality: reproducir el flujo secundario si la cámara lo tiene.
    /// La grabación usa siempre el principal (alta calidad).
    void play(const CameraConfig &config, bool lowQuality = false);
    bool isLowQuality() const { return m_lowQuality; }
    void stop();
    bool isPlaying() const { return m_playing; }

    bool startRecording(const QString &filePath);
    void stopRecording();
    bool isRecording() const;

    /// Icono y texto que se muestran cuando no hay imagen.
    void setPlaceholder(const QIcon &icon, const QString &text = {});

    QImage snapshot() const;   ///< fotograma actual para guardar
    QString statusText() const { return m_statusText; }
    QSize videoSize() const { return m_videoSize; }   ///< vacío si aún no hay vídeo

signals:
    void stateChanged(const QString &text, bool streaming, bool failed);
    void recordingChanged(bool recording);
    void videoSizeChanged(const QSize &size);
    /// Empieza o termina el movimiento delante de la cámara.
    void motionChanged(bool moving);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void onMjpegFrame();
    void onMjpegState(MjpegStream::State state, const QString &message);
    void onRtspFrame(const QVideoFrame &frame);
    void rtspRetryOrFail(const QString &reason);
    void setStatus(const QString &text, bool streaming, bool failed);
    void updateVideoSize(const QSize &size);
    void checkMotion(const QImage &frame);

    CameraConfig m_config;
    QUrl m_playUrl;           ///< lo que se reproduce (principal o secundario)
    bool m_lowQuality = false;
    bool m_playing = false;
    bool m_isRtsp = false;

    // MJPEG
    MjpegStream *m_mjpeg = nullptr;
    QImage m_image;

    // RTSP
    QMediaPlayer *m_player = nullptr;
    QVideoSink *m_sink = nullptr;
    QTimer *m_rtspRetry = nullptr;
    RtspRecorder *m_rtspRecorder = nullptr;
    QVideoFrame m_frame;        ///< se convierte a imagen sólo al pintar
    bool m_rtspStreaming = false;

    QIcon m_placeholderIcon;
    QString m_placeholderText;
    QString m_statusText;
    QSize m_videoSize;

    MotionDetector m_motion;
    QElapsedTimer m_motionClock;
};

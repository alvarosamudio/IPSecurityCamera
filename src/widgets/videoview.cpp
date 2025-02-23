#include "videoview.h"

#include "camera/rtsprecorder.h"

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QPainter>
#include <QTimer>
#include <QVideoSink>

namespace {
constexpr int kRtspRetryMs = 5000;
}

VideoView::VideoView(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(96, 54);
    setAttribute(Qt::WA_OpaquePaintEvent);

    // --- MJPEG ---
    m_mjpeg = new MjpegStream(this);
    connect(m_mjpeg, &MjpegStream::frameAvailable, this, &VideoView::onMjpegFrame);
    connect(m_mjpeg, &MjpegStream::stateChanged, this, &VideoView::onMjpegState);
    connect(m_mjpeg, &MjpegStream::recordingChanged, this,
            [this](bool rec, const QString &, const QString &) { emit recordingChanged(rec); });

    // --- RTSP ---
    m_rtspRecorder = new RtspRecorder(this);
    connect(m_rtspRecorder, &RtspRecorder::recordingChanged, this,
            [this](bool rec, const QString &, const QString &error) {
                emit recordingChanged(rec);
                if (!error.isEmpty())
                    setStatus(tr("Recording failed: %1").arg(error), m_rtspStreaming, false);
            });

    m_player = new QMediaPlayer(this);
    m_sink = new QVideoSink(this);
    m_player->setVideoSink(m_sink);
    auto *audio = new QAudioOutput(this);
    audio->setMuted(true); // vigilancia: sin sonido por defecto
    m_player->setAudioOutput(audio);
    connect(m_sink, &QVideoSink::videoFrameChanged, this, &VideoView::onRtspFrame);

    m_rtspRetry = new QTimer(this);
    m_rtspRetry->setSingleShot(true);
    connect(m_rtspRetry, &QTimer::timeout, this, [this] {
        if (!m_playing || !m_isRtsp)
            return;
        setStatus(tr("Reconnecting…"), false, false);
        m_player->setSource(m_playUrl);
        m_player->play();
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error, const QString &msg) {
                rtspRetryOrFail(tr("RTSP error: %1").arg(msg));
            });
    connect(m_player, &QMediaPlayer::mediaStatusChanged, this,
            [this](QMediaPlayer::MediaStatus st) {
                if (st == QMediaPlayer::EndOfMedia)
                    rtspRetryOrFail(tr("The stream ended"));
            });
}

VideoView::~VideoView()
{
    m_player->stop();
}

void VideoView::setStatus(const QString &text, bool streaming, bool failed)
{
    m_statusText = text;
    emit stateChanged(text, streaming, failed);
}

void VideoView::updateVideoSize(const QSize &size)
{
    if (size.isEmpty() || size == m_videoSize)
        return;
    m_videoSize = size;
    emit videoSizeChanged(size);
}

void VideoView::play(const CameraConfig &config, bool lowQuality)
{
    stop();
    m_config = config;
    m_playing = true;
    m_isRtsp = config.isRtsp();
    m_lowQuality = lowQuality && config.hasSubStream();
    m_playUrl = m_lowQuality ? config.subUrlWithCredentials() : config.urlWithCredentials();
    m_videoSize = QSize(); // el secundario puede tener otra proporción
    m_motion.setSensitivity(config.motionSensitivity);
    m_motion.reset();
    m_motionClock.restart();
    m_lastPaintedMs = -1;

    if (m_isRtsp) {
        setStatus(tr("Connecting (RTSP)…"), false, false);
        m_player->setSource(m_playUrl);
        m_player->play();
    } else {
        m_mjpeg->start(config);
    }
    update();
}

void VideoView::stop()
{
    m_playing = false;
    m_rtspStreaming = false;
    m_rtspRetry->stop();
    m_rtspRecorder->stop();
    m_mjpeg->stop();
    m_player->stop();
    if (m_motion.isActive())
        emit motionChanged(false);
    m_motion.reset();
    m_player->setSource(QUrl());
    m_image = QImage();
    m_frame = QVideoFrame();
    frameChanged();
    m_statusText.clear();
    update();
}

bool VideoView::startRecording(const QString &filePath)
{
    if (m_isRtsp) {
        QString error;
        if (m_rtspRecorder->start(m_config.urlWithCredentials(), filePath, &error))
            return true;
        setStatus(error, m_rtspStreaming, false);
        return false;
    }
    m_mjpeg->startRecording(filePath);
    return true;
}

void VideoView::stopRecording()
{
    m_rtspRecorder->stop();
    m_mjpeg->stopRecording();
}

bool VideoView::isRecording() const
{
    return m_mjpeg->isRecording() || m_rtspRecorder->isRecording();
}

void VideoView::setPlaceholder(const QIcon &icon, const QString &text)
{
    m_placeholderIcon = icon;
    m_placeholderText = text;
    update();
}

QImage VideoView::snapshot() const
{
    return currentImage();
}

const QImage &VideoView::currentImage() const
{
    if (!m_isRtsp)
        return m_image;
    if (!m_frameConverted) {
        m_frameConverted = true;
        m_frameImage = m_frame.isValid() ? m_frame.toImage() : QImage();
    }
    return m_frameImage;
}

void VideoView::requestPaint()
{
    if (m_displayIntervalMs > 0 && m_motionClock.isValid()) {
        const qint64 now = m_motionClock.elapsed();
        if (m_lastPaintedMs >= 0 && now - m_lastPaintedMs < m_displayIntervalMs)
            return; // demasiado pronto: este fotograma no se dibuja
        m_lastPaintedMs = now;
    }
    update();
}

void VideoView::frameChanged()
{
    // Invalida la conversión del fotograma anterior.
    m_frameConverted = false;
    m_frameImage = QImage();
}

void VideoView::onMjpegFrame()
{
    const MjpegStream::Frame frame = m_mjpeg->takeFrame();
    if (frame.image.isNull())
        return;
    frameChanged();
    m_image = frame.image;
    updateVideoSize(m_image.size());
    checkMotion(m_image);
    requestPaint();
}

void VideoView::onMjpegState(MjpegStream::State state, const QString &message)
{
    switch (state) {
    case MjpegStream::State::Idle:
        m_statusText.clear();
        emit stateChanged({}, false, false);
        break;
    case MjpegStream::State::Connecting:
        setStatus(tr("Connecting…"), false, false);
        break;
    case MjpegStream::State::Reconnecting:
        setStatus(message.isEmpty() ? tr("Reconnecting…") : message, false, false);
        break;
    case MjpegStream::State::Streaming:
        setStatus(tr("Streaming"), true, false);
        break;
    case MjpegStream::State::Failed:
        m_image = QImage();
        update();
        setStatus(message, false, true);
        break;
    }
}

void VideoView::onRtspFrame(const QVideoFrame &frame)
{
    if (!m_playing || !m_isRtsp || !frame.isValid())
        return;
    frameChanged();
    m_frame = frame;
    updateVideoSize(frame.size());
    // La conversión se reaprovecha al pintar: no se hace dos veces.
    if (m_config.motionDetection && m_motionClock.isValid()
        && m_motion.wantsFrame(m_motionClock.elapsed()))
        checkMotion(currentImage());
    if (!m_rtspStreaming) {
        m_rtspStreaming = true;
        setStatus(m_lowQuality ? tr("Streaming (RTSP, low quality)")
                               : tr("Streaming (RTSP)"), true, false);
    }
    requestPaint();
}

void VideoView::checkMotion(const QImage &frame)
{
    if (!m_config.motionDetection || !m_playing || frame.isNull())
        return;
    if (!m_motionClock.isValid())
        m_motionClock.start();
    const bool was = m_motion.isActive();
    const bool now = m_motion.feed(frame, m_motionClock.elapsed());
    if (now != was)
        emit motionChanged(now);
}

void VideoView::rtspRetryOrFail(const QString &reason)
{
    if (!m_playing || !m_isRtsp || m_rtspRetry->isActive())
        return;
    m_rtspStreaming = false;
    if (m_config.autoReconnect) {
        setStatus(tr("%1 — retrying in %2 s").arg(reason).arg(kRtspRetryMs / 1000), false, false);
        m_player->stop();
        m_rtspRetry->start(kRtspRetryMs);
    } else {
        setStatus(reason, false, true);
    }
}

void VideoView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(18, 18, 20));
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    // RTSP: lo pinta Qt directamente desde el fotograma de vídeo. Es el doble
    // de rápido que convertirlo a imagen y dibujarlo (0,44 ms frente a 0,84 ms
    // con un cuadro de 2304x1296), y así la conversión sólo se hace cuando de
    // verdad hace falta: capturas y detección de movimiento.
    if (m_isRtsp && m_frame.isValid()) {
        QVideoFrame::PaintOptions options;
        options.aspectRatioMode = Qt::KeepAspectRatio;
        m_frame.paint(&p, rect(), options);
        return;
    }

    const QImage &img = currentImage();
    if (!img.isNull()) {
        QSize target = img.size();
        target.scale(size(), Qt::KeepAspectRatio);
        // Escalar al dibujar es mucho más rápido que QImage::scaled suave
        // (0,2 ms frente a 1,7 ms al reducir un 2304x1296 a una ficha).
        p.drawImage(QRect(QPoint((width() - target.width()) / 2,
                                 (height() - target.height()) / 2),
                          target),
                    img);
        return;
    }

    // Sin imagen: icono vectorial centrado + texto (estado o error) debajo.
    const int side = qBound(32, qMin(width(), height()) / 4, 72);
    QFont f = font();
    f.setPixelSize(qBound(12, side / 5, 15));
    const QFontMetrics fm(f);
    const QRect textArea(16, 0, width() - 32, height());
    const QRect textBounds = m_placeholderText.isEmpty()
        ? QRect()
        : fm.boundingRect(textArea, Qt::AlignHCenter | Qt::TextWordWrap, m_placeholderText);
    const int gap = textBounds.isEmpty() ? 0 : 10;
    const int total = side + gap + textBounds.height();
    const QRect iconRect((width() - side) / 2, (height() - total) / 2, side, side);

    p.setOpacity(0.55);
    m_placeholderIcon.paint(&p, iconRect);
    if (!textBounds.isEmpty()) {
        p.setOpacity(0.8);
        p.setFont(f);
        p.setPen(QColor(230, 230, 230));
        p.drawText(QRect(16, iconRect.bottom() + gap, width() - 32, textBounds.height()),
                   Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, m_placeholderText);
    }
}

#include "rtsprecorder.h"

#include <QProcess>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace {
constexpr int kGracefulStopMs = 5000;

QString ffmpegPath()
{
    return QStandardPaths::findExecutable(u"ffmpeg"_s);
}
} // namespace

RtspRecorder::RtspRecorder(QObject *parent)
    : QObject(parent)
    , m_process(new QProcess(this))
    , m_killTimer(new QTimer(this))
{
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    m_killTimer->setSingleShot(true);
    connect(m_killTimer, &QTimer::timeout, m_process, &QProcess::kill);

    connect(m_process, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status) {
        m_killTimer->stop();
        QString error;
        if (!m_stopping && (status != QProcess::NormalExit || exitCode != 0)) {
            error = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
            if (error.isEmpty())
                error = tr("ffmpeg stopped unexpectedly (code %1)").arg(exitCode);
            // Sólo la última línea: suele ser la causa real.
            error = error.section(u'\n', -1);
        }
        m_stopping = false;
        emit recordingChanged(false, m_filePath, error);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            emit recordingChanged(false, m_filePath, tr("Could not start ffmpeg"));
    });
}

RtspRecorder::~RtspRecorder()
{
    if (isRecording()) {
        m_stopping = true;
        m_process->write("q");
        if (!m_process->waitForFinished(kGracefulStopMs))
            m_process->kill();
    }
}

void RtspRecorder::recordClip(const QUrl &source, const QString &filePath, int seconds,
                              QObject *context,
                              std::function<void(bool, const QString &)> done)
{
    const QString ffmpeg = ffmpegPath();
    if (ffmpeg.isEmpty()) {
        done(false, tr("ffmpeg is not installed"));
        return;
    }
    QDir().mkpath(QFileInfo(filePath).absolutePath());
    auto *process = new QProcess(context);
    QObject::connect(process, &QProcess::finished, context,
                     [process, filePath, done](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        const bool ok = status == QProcess::NormalExit && code == 0
                        && QFileInfo(filePath).size() > 0;
        done(ok, ok ? QString()
                    : QString::fromLocal8Bit(process->readAllStandardError()).trimmed());
    });
    QObject::connect(process, &QProcess::errorOccurred, context,
                     [process, done](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart)
            return;
        process->deleteLater();
        done(false, process->errorString());
    });
    // Margen generoso por si la cámara tarda en abrir el flujo.
    QTimer::singleShot((seconds + 20) * 1000, process, [process] { process->kill(); });
    process->start(ffmpeg, {
        u"-hide_banner"_s, u"-nostats"_s, u"-loglevel"_s, u"error"_s,
        u"-rtsp_transport"_s, u"tcp"_s,
        u"-fflags"_s, u"+genpts+discardcorrupt"_s,
        u"-i"_s, source.toString(QUrl::FullyEncoded),
        u"-t"_s, QString::number(seconds),
        u"-map"_s, u"0:v:0"_s, u"-an"_s, u"-c:v"_s, u"copy"_s,
        // faststart: Telegram puede empezar a reproducirlo sin descargarlo entero.
        u"-movflags"_s, u"+faststart"_s,
        u"-y"_s, filePath,
    });
}

void RtspRecorder::grabFrame(const QUrl &source, const QString &filePath, QObject *context,
                             std::function<void(bool, const QString &)> done)
{
    const QString ffmpeg = ffmpegPath();
    if (ffmpeg.isEmpty()) {
        done(false, tr("ffmpeg is not installed"));
        return;
    }
    QDir().mkpath(QFileInfo(filePath).absolutePath());
    auto *process = new QProcess(context);
    QObject::connect(process, &QProcess::finished, context,
                     [process, filePath, done](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        const bool ok = status == QProcess::NormalExit && code == 0
                        && QFileInfo(filePath).size() > 0;
        done(ok, ok ? QString()
                    : QString::fromLocal8Bit(process->readAllStandardError()).trimmed());
    });
    QObject::connect(process, &QProcess::errorOccurred, context,
                     [process, done](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart)
            return; // el resto llega también por finished()
        process->deleteLater();
        done(false, process->errorString());
    });
    // Límite por si la cámara no responde: ffmpeg no se queda colgado.
    QTimer::singleShot(15000, process, [process] { process->kill(); });
    process->start(ffmpeg, {
        u"-hide_banner"_s, u"-nostats"_s, u"-loglevel"_s, u"error"_s,
        u"-rtsp_transport"_s, u"tcp"_s,
        u"-i"_s, source.toString(QUrl::FullyEncoded),
        u"-frames:v"_s, u"1"_s, u"-q:v"_s, u"2"_s,
        u"-y"_s, filePath,
    });
}

bool RtspRecorder::isAvailable()
{
    return !ffmpegPath().isEmpty();
}

bool RtspRecorder::isRecording() const
{
    return m_process->state() != QProcess::NotRunning;
}

bool RtspRecorder::start(const QUrl &source, const QString &filePath, QString *error)
{
    if (isRecording())
        stop();

    const QString ffmpeg = ffmpegPath();
    if (ffmpeg.isEmpty()) {
        if (error)
            *error = tr("ffmpeg is not installed; it is needed to record RTSP cameras");
        return false;
    }

    QDir().mkpath(QFileInfo(filePath).absolutePath());
    m_filePath = filePath;
    m_stopping = false;

    const QStringList args = {
        u"-hide_banner"_s, u"-nostats"_s, u"-loglevel"_s, u"error"_s,
        u"-rtsp_transport"_s, u"tcp"_s,
        // Regenera marcas de tiempo que falten y descarta paquetes corruptos:
        // un corte de red momentáneo no debe estropear el MP4.
        u"-fflags"_s, u"+genpts+discardcorrupt"_s,
        u"-i"_s, source.toString(QUrl::FullyEncoded),
        u"-map"_s, u"0:v:0"_s, u"-map"_s, u"0:a?"_s,   // vídeo + audio si existe
        u"-c"_s, u"copy"_s,
        u"-movflags"_s, u"+frag_keyframe+empty_moov+default_base_moof"_s,
        u"-y"_s, filePath,
    };
    m_process->start(ffmpeg, args);
    if (!m_process->waitForStarted(3000)) {
        if (error)
            *error = tr("Could not start ffmpeg");
        return false;
    }
    emit recordingChanged(true, filePath, {});
    return true;
}

void RtspRecorder::stop()
{
    if (!isRecording())
        return;
    m_stopping = true;
    // "q" por stdin = cierre limpio del archivo; si no responde, se mata.
    m_process->write("q");
    m_process->closeWriteChannel();
    m_killTimer->start(kGracefulStopMs);
}

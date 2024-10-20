#pragma once

#include <QFile>
#include <QString>

/**
 * Graba los fotogramas JPEG recibidos tal cual (sin recodificar) en un
 * archivo .mjpeg. Se reproduce con VLC, mpv o ffplay, y se puede convertir
 * con: ffmpeg -f mjpeg -i video.mjpeg -c:v libx264 video.mp4
 */
class Recorder
{
public:
    bool start(const QString &filePath, QString *error = nullptr);
    void stop();
    void write(const QByteArray &jpeg);

    bool isRecording() const { return m_file.isOpen(); }
    QString filePath() const { return m_file.fileName(); }
    qint64 framesWritten() const { return m_frames; }

private:
    QFile m_file;
    qint64 m_frames = 0;
};

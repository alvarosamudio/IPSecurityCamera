#include "recorder.h"

#include <QDir>
#include <QFileInfo>

bool Recorder::start(const QString &filePath, QString *error)
{
    stop();
    QDir().mkpath(QFileInfo(filePath).absolutePath());
    m_file.setFileName(filePath);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = m_file.errorString();
        return false;
    }
    m_frames = 0;
    return true;
}

void Recorder::stop()
{
    if (m_file.isOpen()) {
        m_file.flush();
        m_file.close();
    }
}

void Recorder::write(const QByteArray &jpeg)
{
    if (!m_file.isOpen())
        return;
    if (m_file.write(jpeg) == jpeg.size())
        ++m_frames;
}

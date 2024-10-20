#include "mjpegparser.h"

namespace {

const QByteArray kSoi("\xFF\xD8", 2);
const QByteArray kEoi("\xFF\xD9", 2);

/// Busca "Content-Length: N" (sin distinguir mayúsculas) en [0, end).
qsizetype contentLengthBefore(const QByteArray &buf, qsizetype end)
{
    static const QByteArray key("content-length:");
    const QByteArray header = buf.left(end).toLower();
    const qsizetype k = header.lastIndexOf(key);
    if (k < 0)
        return -1;

    qsizetype i = k + key.size();
    while (i < header.size() && (header[i] == ' ' || header[i] == '\t'))
        ++i;
    qsizetype j = i;
    while (j < header.size() && header[j] >= '0' && header[j] <= '9')
        ++j;
    if (j == i)
        return -1;

    bool ok = false;
    const qlonglong n = header.mid(i, j - i).toLongLong(&ok);
    return (ok && n > 0 && n <= MjpegParser::kMaxBuffer) ? qsizetype(n) : -1;
}

} // namespace

QList<QByteArray> MjpegParser::feed(const QByteArray &data)
{
    m_buffer.append(data);

    QList<QByteArray> frames;
    QByteArray frame;
    while (extractOne(frame))
        frames.append(frame);

    if (m_buffer.size() > kMaxBuffer)
        m_buffer.clear();
    return frames;
}

void MjpegParser::reset()
{
    m_buffer.clear();
}

bool MjpegParser::extractOne(QByteArray &frame)
{
    const qsizetype soi = m_buffer.indexOf(kSoi);
    if (soi < 0) {
        // Conservar sólo lo que pueda ser parte de una cabecera o de un SOI
        // partido en dos lecturas.
        if (m_buffer.size() > 4096)
            m_buffer.remove(0, m_buffer.size() - 4096);
        return false;
    }

    const qsizetype length = contentLengthBefore(m_buffer, soi);
    if (length > 0) {
        if (m_buffer.size() < soi + length)
            return false; // faltan datos
        frame = m_buffer.mid(soi, length);
        m_buffer.remove(0, soi + length);
        return true;
    }

    const qsizetype eoi = m_buffer.indexOf(kEoi, soi + 2);
    if (eoi < 0)
        return false;
    frame = m_buffer.mid(soi, eoi + 2 - soi);
    m_buffer.remove(0, eoi + 2);
    return true;
}

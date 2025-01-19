#include "motiondetector.h"

#include <cmath>

namespace {
/// Tamaño de la miniatura que se compara. Suficiente para ver a una persona
/// y lo bastante pequeño para que el ruido de compresión se promedie.
constexpr int kThumbWidth = 64;
constexpr int kThumbHeight = 48;
/// Diferencia de gris (0-255) a partir de la cual un píxel cuenta como cambiado.
constexpr int kPixelThreshold = 24;
/// Análisis seguidos con cambio para dar el movimiento por bueno.
constexpr int kFramesToStart = 2;
/// Por encima de esta superficie, con salto de brillo, es un cambio de luz.
constexpr double kSceneChangeFraction = 0.9;
constexpr int kSceneChangeBrightness = 32;
} // namespace

MotionDetector::MotionDetector(int sensitivity)
{
    setSensitivity(sensitivity);
}

void MotionDetector::setSensitivity(int sensitivity)
{
    sensitivity = qBound(1, sensitivity, 100);
    if (sensitivity == m_sensitivity)
        return;
    m_sensitivity = sensitivity;
    m_consecutive = 0;
}

double MotionDetector::areaThresholdFor(int sensitivity)
{
    // De 8 % de la imagen (sensibilidad 1) a 0,25 % (sensibilidad 100), en
    // progresión geométrica: así los pasos se notan parecidos en toda la escala.
    const double t = (qBound(1, sensitivity, 100) - 1) / 99.0;
    return 0.08 * std::pow(0.0025 / 0.08, t);
}

void MotionDetector::reset()
{
    m_previous = QImage();
    m_lastAnalysisMs = -1;
    m_lastMotionMs = -1;
    m_consecutive = 0;
    m_active = false;
    m_lastFraction = 0;
}

bool MotionDetector::wantsFrame(qint64 nowMs) const
{
    return m_lastAnalysisMs < 0 || nowMs - m_lastAnalysisMs >= m_intervalMs;
}

QImage MotionDetector::toThumbnail(const QImage &frame)
{
    // El escalado suavizado promedia el ruido; a escala de grises el cambio de
    // luz cuenta una vez por píxel, no tres.
    return frame.scaled(kThumbWidth, kThumbHeight, Qt::IgnoreAspectRatio,
                        Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_Grayscale8);
}

bool MotionDetector::feed(const QImage &frame, qint64 nowMs)
{
    if (frame.isNull())
        return m_active;
    if (!wantsFrame(nowMs))
        return m_active;
    m_lastAnalysisMs = nowMs;

    const QImage current = toThumbnail(frame);
    if (m_previous.isNull() || m_previous.size() != current.size()) {
        m_previous = current;   // primera referencia: aún no se puede comparar
        return m_active;
    }

    qint64 changed = 0;
    qint64 sumDiff = 0;
    const int w = current.width();
    const int h = current.height();
    for (int y = 0; y < h; ++y) {
        const uchar *a = m_previous.constScanLine(y);
        const uchar *b = current.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const int diff = int(b[x]) - int(a[x]);
            sumDiff += diff;
            if (std::abs(diff) > kPixelThreshold)
                ++changed;
        }
    }
    const double total = double(w) * h;
    m_lastFraction = changed / total;
    m_previous = current;

    // Luz encendida/apagada o salto a infrarrojos: cambia casi todo y además
    // el brillo medio se desplaza. No es movimiento; se parte de cero.
    if (m_lastFraction > kSceneChangeFraction
        && std::abs(sumDiff / total) > kSceneChangeBrightness) {
        m_consecutive = 0;
        return m_active;
    }

    if (m_lastFraction >= areaThresholdFor(m_sensitivity)) {
        ++m_consecutive;
        m_lastMotionMs = nowMs;
        if (m_consecutive >= kFramesToStart)
            m_active = true;
    } else {
        m_consecutive = 0;
        if (m_active && m_lastMotionMs >= 0 && nowMs - m_lastMotionMs >= m_cooldownMs)
            m_active = false;
    }
    return m_active;
}

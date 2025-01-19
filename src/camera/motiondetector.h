#pragma once

#include <QImage>

/**
 * Detección de movimiento por comparación de fotogramas, sin depender de que
 * la cámara la soporte: cada fotograma se reduce a una miniatura en escala de
 * grises y se compara con el anterior. Si cambia bastante superficie, hay
 * movimiento.
 *
 * Decisiones pensadas para cámaras de vigilancia reales:
 *  - Sólo se analiza un fotograma cada pocos cientos de ms (wantsFrame): basta
 *    para detectar a una persona y deja la CPU libre.
 *  - Hacen falta dos análisis seguidos con cambio para empezar: un fotograma
 *    suelto suele ser ruido del compresor o grano nocturno.
 *  - El movimiento no termina al instante, sino tras unos segundos sin cambios
 *    (cooldown), para no encender y apagar el aviso continuamente.
 *  - Un cambio brusco de toda la imagen con salto de brillo (luz encendida,
 *    paso a infrarrojos) no es movimiento: se reinicia la referencia.
 */
class MotionDetector
{
public:
    /// sensitivity: 1 (sólo cambios grandes) … 100 (muy sensible).
    explicit MotionDetector(int sensitivity = 50);

    void setSensitivity(int sensitivity);
    int sensitivity() const { return m_sensitivity; }

    /// Tiempo sin cambios tras el cual se da por terminado el movimiento.
    void setCooldownMs(int ms) { m_cooldownMs = ms; }
    /// Separación mínima entre fotogramas analizados.
    void setIntervalMs(int ms) { m_intervalMs = ms; }

    /// true si toca analizar: permite no convertir el fotograma en balde.
    bool wantsFrame(qint64 nowMs) const;

    /// Analiza un fotograma y devuelve si hay movimiento en curso.
    /// nowMs es un reloj monótono en milisegundos.
    bool feed(const QImage &frame, qint64 nowMs);

    /// Olvida la referencia y apaga el movimiento (al parar o cambiar de flujo).
    void reset();

    bool isActive() const { return m_active; }
    /// Fracción de la imagen que cambió en el último análisis (0…1).
    double lastChangeFraction() const { return m_lastFraction; }

    /// Fracción de superficie que hay que superar para contar como cambio.
    static double areaThresholdFor(int sensitivity);

private:
    static QImage toThumbnail(const QImage &frame);

    int m_sensitivity = 50;
    int m_cooldownMs = 5000;
    int m_intervalMs = 300;

    QImage m_previous;        ///< miniatura del último análisis
    qint64 m_lastAnalysisMs = -1;
    qint64 m_lastMotionMs = -1;
    int m_consecutive = 0;    ///< análisis seguidos con cambio
    bool m_active = false;
    double m_lastFraction = 0;
};

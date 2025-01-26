#pragma once

#include "objectdetector.h"

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QThread;
class VisionWorker;

Q_DECLARE_METATYPE(QList<Detection>)

/**
 * Reconocimiento de objetos compartido por todas las cámaras: carga el modelo
 * una sola vez y lo ejecuta en un hilo propio, porque cada análisis tarda
 * decenas de milisegundos y bloquearía la interfaz.
 *
 * Sólo se analiza un fotograma a la vez: si llega otra petición mientras hay
 * una en curso, se descarta. Los avisos de movimiento son esporádicos y es
 * preferible perder uno antes que acumular trabajo viejo.
 */
class VisionService : public QObject
{
    Q_OBJECT
public:
    static VisionService *instance();

    /// true si la app se compiló con ONNX Runtime.
    static bool isSupported() { return ObjectDetector::isSupported(); }
    /// true si además hay un modelo cargado y listo.
    bool isReady() const { return m_ready; }
    /// Texto para Preferencias: modelo cargado, no encontrado, error…
    QString statusText() const { return m_status; }
    QString modelPath() const { return m_modelPath; }

    /// Carga (o recarga) el modelo en segundo plano.
    void setModelPath(const QString &path);

    /// Analiza un fotograma. done se llama en el hilo de context, que además
    /// cancela la petición si desaparece. Devuelve false si se descartó.
    bool analyze(const QImage &frame, QObject *context,
                 std::function<void(const QList<Detection> &)> done);

signals:
    void statusChanged();

private:
    VisionService();
    ~VisionService() override;

    void setStatus(const QString &text, bool ready);

    QThread *m_thread = nullptr;
    VisionWorker *m_worker = nullptr;
    QString m_modelPath;
    QString m_status;
    bool m_ready = false;
    bool m_busy = false;
};

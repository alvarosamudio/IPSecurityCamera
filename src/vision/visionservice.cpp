#include "visionservice.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QThread>

using namespace Qt::StringLiterals;

/// Vive en el hilo de trabajo; es el único que toca el modelo.
class VisionWorker : public QObject
{
    Q_OBJECT
public slots:
    void load(const QString &path)
    {
        const bool ok = m_detector.load(path);
        emit loaded(ok, ok ? QString() : m_detector.error());
    }

    void analyze(const QImage &frame, float threshold)
    {
        emit analyzed(m_detector.detect(frame, threshold));
    }

signals:
    void loaded(bool ok, const QString &error);
    void analyzed(const QList<Detection> &detections);

private:
    ObjectDetector m_detector;
};

VisionService *VisionService::instance()
{
    static VisionService service;
    return &service;
}

VisionService::VisionService()
{
    qRegisterMetaType<QList<Detection>>();
    setStatus(isSupported()
                  ? tr("No model loaded")
                  : tr("This build has no object recognition (ONNX Runtime missing)"),
              false);
    if (!isSupported())
        return;

    m_thread = new QThread;
    m_thread->setObjectName(u"vision"_s);
    m_worker = new VisionWorker;
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &VisionWorker::loaded, this, [this](bool ok, const QString &error) {
        if (ok)
            setStatus(tr("Model ready: %1").arg(QFileInfo(m_modelPath).fileName()), true);
        else
            setStatus(error, false);
    });
    m_thread->start();
}

VisionService::~VisionService()
{
    if (m_thread) {
        m_thread->quit();
        m_thread->wait(3000);
        delete m_thread;
    }
}

void VisionService::setStatus(const QString &text, bool ready)
{
    if (text == m_status && ready == m_ready)
        return;
    m_status = text;
    m_ready = ready;
    emit statusChanged();
}

void VisionService::setModelPath(const QString &path)
{
    if (!isSupported())
        return;
    m_modelPath = path.trimmed();
    m_ready = false;
    if (m_modelPath.isEmpty()) {
        setStatus(tr("No model: download one and choose it here"), false);
        return;
    }
    setStatus(tr("Loading model…"), false);
    QMetaObject::invokeMethod(m_worker, "load", Qt::QueuedConnection,
                              Q_ARG(QString, m_modelPath));
}

bool VisionService::analyze(const QImage &frame, QObject *context,
                            std::function<void(const QList<Detection> &)> done)
{
    if (!m_ready || m_busy || frame.isNull() || !context)
        return false;
    m_busy = true;

    // Conexión de un solo uso: así no se acumulan respuestas de peticiones
    // anteriores y la petición muere con el objeto que la pidió.
    auto *guard = new QObject(this);
    QPointer<QObject> alive(context);
    connect(m_worker, &VisionWorker::analyzed, guard,
            [this, guard, alive, done](const QList<Detection> &detections) {
        m_busy = false;
        guard->deleteLater();
        if (alive)
            done(detections);
    });
    connect(context, &QObject::destroyed, guard, [this, guard] {
        m_busy = false;
        guard->deleteLater();
    });

    QMetaObject::invokeMethod(m_worker, "analyze", Qt::QueuedConnection,
                              Q_ARG(QImage, frame), Q_ARG(float, 0.35f));
    return true;
}

#include "visionservice.moc"

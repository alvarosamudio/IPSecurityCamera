#include "objectdetector.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <cstdio>

#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <unistd.h>
#endif

#ifdef HAVE_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>
#endif

using namespace Qt::StringLiterals;

namespace {

/// Clases del conjunto COCO, en el orden que usa el modelo.
const char *const kCocoClasses[] = {
    "person", "bicycle", "car", "motorcycle", "airplane", "bus", "train", "truck",
    "boat", "traffic light", "fire hydrant", "stop sign", "parking meter", "bench",
    "bird", "cat", "dog", "horse", "sheep", "cow", "elephant", "bear", "zebra",
    "giraffe", "backpack", "umbrella", "handbag", "tie", "suitcase", "frisbee",
    "skis", "snowboard", "sports ball", "kite", "baseball bat", "baseball glove",
    "skateboard", "surfboard", "tennis racket", "bottle", "wine glass", "cup",
    "fork", "knife", "spoon", "bowl", "banana", "apple", "sandwich", "orange",
    "broccoli", "carrot", "hot dog", "pizza", "donut", "cake", "chair", "couch",
    "potted plant", "bed", "dining table", "toilet", "tv", "laptop", "mouse",
    "remote", "keyboard", "cell phone", "microwave", "oven", "toaster", "sink",
    "refrigerator", "book", "clock", "vase", "scissors", "teddy bear",
    "hair drier", "toothbrush",
};
constexpr int kCocoCount = int(std::size(kCocoClasses));

/// Nombres en español de lo que de verdad interesa en una cámara; el resto se
/// muestra con su nombre en inglés.
QString translatedLabel(int classId)
{
    switch (classId) {
    case 0:  return QCoreApplication::translate("ObjectDetector", "person");
    case 14: return QCoreApplication::translate("ObjectDetector", "bird");
    case 15: return QCoreApplication::translate("ObjectDetector", "cat");
    case 16: return QCoreApplication::translate("ObjectDetector", "dog");
    case 17: return QCoreApplication::translate("ObjectDetector", "horse");
    case 18: return QCoreApplication::translate("ObjectDetector", "sheep");
    case 19: return QCoreApplication::translate("ObjectDetector", "cow");
    case 1:  return QCoreApplication::translate("ObjectDetector", "bicycle");
    case 2:  return QCoreApplication::translate("ObjectDetector", "car");
    case 3:  return QCoreApplication::translate("ObjectDetector", "motorcycle");
    case 5:  return QCoreApplication::translate("ObjectDetector", "bus");
    case 7:  return QCoreApplication::translate("ObjectDetector", "truck");
    default:
        return classId >= 0 && classId < kCocoCount
                   ? QString::fromLatin1(kCocoClasses[classId])
                   : QString();
    }
}

#ifdef HAVE_ONNXRUNTIME
float iou(const QRectF &a, const QRectF &b)
{
    const QRectF i = a.intersected(b);
    if (i.isEmpty())
        return 0;
    const double inter = i.width() * i.height();
    const double uni = a.width() * a.height() + b.width() * b.height() - inter;
    return uni > 0 ? float(inter / uni) : 0;
}

/// Se queda con la mejor caja de cada grupo solapado (misma clase).
QList<Detection> nonMaxSuppression(QList<Detection> boxes, float iouThreshold)
{
    std::sort(boxes.begin(), boxes.end(),
              [](const Detection &a, const Detection &b) { return a.confidence > b.confidence; });
    QList<Detection> kept;
    for (const Detection &d : std::as_const(boxes)) {
        const bool overlapped = std::any_of(kept.cbegin(), kept.cend(), [&](const Detection &k) {
            return k.classId == d.classId && iou(k.box, d.box) > iouThreshold;
        });
        if (!overlapped)
            kept.append(d);
    }
    return kept;
}
#endif

/// Calla la salida de error mientras exista (sólo en Unix).
class SilenceStderr
{
public:
    SilenceStderr()
    {
#ifdef Q_OS_UNIX
        std::fflush(stderr);
        m_saved = dup(STDERR_FILENO);
        const int null = open("/dev/null", O_WRONLY);
        if (null >= 0) {
            dup2(null, STDERR_FILENO);
            close(null);
        }
#endif
    }
    ~SilenceStderr()
    {
#ifdef Q_OS_UNIX
        std::fflush(stderr);
        if (m_saved >= 0) {
            dup2(m_saved, STDERR_FILENO);
            close(m_saved);
        }
#endif
    }
    SilenceStderr(const SilenceStderr &) = delete;
    SilenceStderr &operator=(const SilenceStderr &) = delete;

private:
    int m_saved = -1;
};

} // namespace

bool Detection::isPerson() const
{
    return ObjectDetector::isPersonClass(classId);
}

bool Detection::isAnimal() const
{
    return ObjectDetector::isAnimalClass(classId);
}

bool ObjectDetector::isPersonClass(int classId)
{
    return classId == 0;
}

bool ObjectDetector::isAnimalClass(int classId)
{
    // pájaro, gato, perro, caballo, oveja, vaca, elefante, oso, cebra, jirafa
    return classId >= 14 && classId <= 23;
}

QString ObjectDetector::labelFor(int classId)
{
    return translatedLabel(classId);
}

QString ObjectDetector::modelsDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/models"_s;
}

QString ObjectDetector::defaultModelPath()
{
    const QDir dir(modelsDir());
    const QStringList found = dir.entryList({u"*.onnx"_s}, QDir::Files, QDir::Name);
    if (found.isEmpty())
        return QString();
    // Si hay varios, se prefiere el más grande: suele ser el más preciso.
    QString best;
    qint64 bestSize = -1;
    for (const QString &name : found) {
        const qint64 size = QFileInfo(dir.filePath(name)).size();
        if (size > bestSize) {
            bestSize = size;
            best = dir.filePath(name);
        }
    }
    return best;
}

#ifdef HAVE_ONNXRUNTIME

struct ObjectDetector::Private
{
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "ipsecuritycamera"};
    std::unique_ptr<Ort::Session> session;
    std::string inputName;
    std::string outputName;
    int inputW = 416;
    int inputH = 416;
};

bool ObjectDetector::isSupported()
{
    return true;
}

ObjectDetector::ObjectDetector()
    : d(std::make_unique<Private>())
{
}

ObjectDetector::~ObjectDetector() = default;

bool ObjectDetector::isLoaded() const
{
    return d->session != nullptr;
}

bool ObjectDetector::load(const QString &modelPath)
{
    d->session.reset();
    m_error.clear();
    if (modelPath.isEmpty() || !QFileInfo::exists(modelPath)) {
        m_error = QCoreApplication::translate("ObjectDetector", "Model file not found: %1")
                      .arg(modelPath);
        return false;
    }
    try {
        // La biblioteca del sistema escupe cientos de líneas "Schema error"
        // al crear la sesión (registra dos veces los esquemas de ONNX). No
        // indican ningún problema, así que se silencian: los errores de
        // verdad llegan igual por la excepción.
        SilenceStderr quiet;
        Ort::SessionOptions options;
        // Dos hilos bastan: el análisis es esporádico y no debe comerse la CPU
        // que necesita la decodificación de vídeo.
        options.SetIntraOpNumThreads(2);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        d->session = std::make_unique<Ort::Session>(
            d->env, modelPath.toUtf8().constData(), options);

        Ort::AllocatorWithDefaultOptions allocator;
        d->inputName = d->session->GetInputNameAllocated(0, allocator).get();
        d->outputName = d->session->GetOutputNameAllocated(0, allocator).get();

        const auto shape = d->session->GetInputTypeInfo(0)
                               .GetTensorTypeAndShapeInfo().GetShape();
        if (shape.size() == 4 && shape[2] > 0 && shape[3] > 0) {
            d->inputH = int(shape[2]);
            d->inputW = int(shape[3]);
        }
    } catch (const Ort::Exception &e) {
        d->session.reset();
        m_error = QCoreApplication::translate("ObjectDetector", "The model could not be loaded: %1")
                      .arg(QString::fromUtf8(e.what()));
        return false;
    }
    return true;
}

QList<Detection> ObjectDetector::detect(const QImage &frame, float threshold)
{
    if (!isLoaded() || frame.isNull())
        return {};

    // --- Preparación: escalar conservando la proporción y rellenar con 114,
    // que es lo que espera YOLOX; los píxeles van en BGR y sin normalizar.
    const double ratio = std::min(double(d->inputW) / frame.width(),
                                  double(d->inputH) / frame.height());
    const int newW = std::max(1, int(frame.width() * ratio));
    const int newH = std::max(1, int(frame.height() * ratio));
    const QImage resized = frame.scaled(newW, newH, Qt::IgnoreAspectRatio,
                                        Qt::SmoothTransformation)
                               .convertToFormat(QImage::Format_BGR888);

    const size_t plane = size_t(d->inputW) * d->inputH;
    std::vector<float> input(plane * 3, 114.0f);
    for (int y = 0; y < resized.height(); ++y) {
        const uchar *line = resized.constScanLine(y);
        for (int x = 0; x < resized.width(); ++x) {
            const size_t at = size_t(y) * d->inputW + x;
            input[at] = line[x * 3];                      // B
            input[plane + at] = line[x * 3 + 1];          // G
            input[2 * plane + at] = line[x * 3 + 2];      // R
        }
    }

    std::vector<Detection> raw;
    try {
        const std::array<int64_t, 4> shape{1, 3, d->inputH, d->inputW};
        auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value tensor = Ort::Value::CreateTensor<float>(
            memory, input.data(), input.size(), shape.data(), shape.size());

        const char *inputNames[] = {d->inputName.c_str()};
        const char *outputNames[] = {d->outputName.c_str()};
        auto outputs = d->session->Run(Ort::RunOptions{nullptr}, inputNames, &tensor, 1,
                                       outputNames, 1);

        const auto outShape = outputs[0].GetTensorTypeAndShapeInfo().GetShape();
        if (outShape.size() != 3 || outShape[2] < 6)
            return {};
        const int rows = int(outShape[1]);
        const int stride = int(outShape[2]);
        const int classes = stride - 5;
        const float *out = outputs[0].GetTensorData<float>();

        // --- Decodificación: YOLOX entrega las cajas relativas a su rejilla,
        // una por cada paso (8, 16 y 32 píxeles).
        int row = 0;
        for (const int step : {8, 16, 32}) {
            const int gridH = d->inputH / step;
            const int gridW = d->inputW / step;
            for (int gy = 0; gy < gridH && row < rows; ++gy) {
                for (int gx = 0; gx < gridW && row < rows; ++gx, ++row) {
                    const float *p = out + size_t(row) * stride;
                    const float objectness = p[4];
                    if (objectness < threshold)
                        continue; // ni en el mejor caso llegaría al umbral

                    int bestClass = 0;
                    float bestScore = 0;
                    for (int c = 0; c < classes; ++c) {
                        if (p[5 + c] > bestScore) {
                            bestScore = p[5 + c];
                            bestClass = c;
                        }
                    }
                    const float score = objectness * bestScore;
                    if (score < threshold)
                        continue;

                    const double cx = (p[0] + gx) * step;
                    const double cy = (p[1] + gy) * step;
                    const double w = std::exp(p[2]) * step;
                    const double h = std::exp(p[3]) * step;

                    Detection det;
                    det.classId = bestClass;
                    det.confidence = score;
                    det.label = translatedLabel(bestClass);
                    // De la imagen escalada de vuelta a la original.
                    det.box = QRectF((cx - w / 2) / ratio, (cy - h / 2) / ratio,
                                     w / ratio, h / ratio)
                                  .intersected(QRectF(QPointF(0, 0), frame.size()));
                    if (!det.box.isEmpty())
                        raw.push_back(det);
                }
            }
        }
    } catch (const Ort::Exception &e) {
        m_error = QString::fromUtf8(e.what());
        return {};
    }

    return nonMaxSuppression(QList<Detection>(raw.cbegin(), raw.cend()), 0.45f);
}

#else // sin ONNX Runtime: la app funciona, pero sólo detecta movimiento

struct ObjectDetector::Private
{
};

bool ObjectDetector::isSupported()
{
    return false;
}

ObjectDetector::ObjectDetector() = default;
ObjectDetector::~ObjectDetector() = default;

bool ObjectDetector::isLoaded() const
{
    return false;
}

bool ObjectDetector::load(const QString &)
{
    m_error = QCoreApplication::translate(
        "ObjectDetector", "This build has no object recognition (ONNX Runtime missing)");
    return false;
}

QList<Detection> ObjectDetector::detect(const QImage &, float)
{
    return {};
}

#endif

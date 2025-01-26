#pragma once

#include <QImage>
#include <QList>
#include <QRectF>
#include <QString>

#include <memory>

/// Un objeto reconocido en un fotograma.
struct Detection
{
    int classId = -1;
    QString label;        ///< nombre traducible ya resuelto ("Persona", "Perro"…)
    float confidence = 0; ///< 0…1
    QRectF box;           ///< en coordenadas de la imagen original

    bool isPerson() const;
    bool isAnimal() const;
};

/**
 * Reconoce personas, animales y vehículos en un fotograma con un modelo
 * YOLOX en formato ONNX (Apache-2.0), ejecutado en la CPU.
 *
 * Se usa como segundo paso de MotionDetector: el movimiento es barato y
 * dispara el análisis; el modelo sólo se ejecuta en esos fotogramas, así que
 * la CPU queda libre mientras no pasa nada.
 *
 * Esta clase es sincrónica y no es apta para varios hilos a la vez: el
 * servicio que la usa (VisionService) la mantiene en un hilo propio.
 */
class ObjectDetector
{
public:
    ObjectDetector();
    ~ObjectDetector();
    ObjectDetector(const ObjectDetector &) = delete;
    ObjectDetector &operator=(const ObjectDetector &) = delete;

    /// false si la app se compiló sin ONNX Runtime: no hay reconocimiento.
    static bool isSupported();
    /// Carpeta donde la app espera los modelos (~/.local/share/…/models).
    static QString modelsDir();
    /// Modelo que se usará: el elegido en Preferencias o el de modelsDir().
    static QString defaultModelPath();

    /// Carga el modelo. Devuelve false y deja el motivo en error().
    bool load(const QString &modelPath);
    bool isLoaded() const;
    QString error() const { return m_error; }

    /// Objetos reconocidos con confianza >= threshold, ya filtrados por NMS.
    QList<Detection> detect(const QImage &frame, float threshold = 0.35f);

    /// Nombre traducible de una clase COCO (0-79).
    static QString labelFor(int classId);
    static bool isPersonClass(int classId);
    static bool isAnimalClass(int classId);

private:
    struct Private;
    std::unique_ptr<Private> d;
    QString m_error;
};

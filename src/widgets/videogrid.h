#pragma once

#include "camera/cameraconfig.h"

#include <QList>
#include <QWidget>

class VideoTile;

/**
 * Rejilla adaptable de fichas de cámara. Reparte el ancho en columnas y da
 * a cada ficha el alto que corresponde a la proporción de su vídeo (sin
 * estirar). Mantiene siempre una ficha vacía "+" para añadir.
 */
class VideoGrid : public QWidget
{
    Q_OBJECT
public:
    explicit VideoGrid(QWidget *parent = nullptr);

    void addCamera(const CameraConfig &config);
    QList<CameraConfig> cameras() const;
    void clear();
    int cameraCount() const;
    /// true si alguna cámara está grabando ahora mismo.
    bool anyRecording() const;
    /// Fichas con cámara configurada, en el orden en que se ven.
    QList<VideoTile *> tiles() const { return m_tiles; }

public slots:
    /// Abre el diálogo para añadir una cámara (igual que la ficha "+").
    void requestAddCamera();
    /// Igual, pero directamente en la pestaña de búsqueda ONVIF.
    void requestDiscoverCamera();

signals:
    void statusMessage(const QString &message);
    void camerasChanged();
    void motionAlert(VideoTile *tile, const QString &what);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    VideoTile *createTile();
    void relayout();
    void editTile(VideoTile *tile);
    void openCameraDialog(VideoTile *tile, bool discover);
    void removeTile(VideoTile *tile);
    void showFullScreen(VideoTile *tile);

    QList<VideoTile *> m_tiles;
    VideoTile *m_addTile = nullptr;
};

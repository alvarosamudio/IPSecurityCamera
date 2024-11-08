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
    /// Fichas con cámara configurada, en el orden en que se ven.
    QList<VideoTile *> tiles() const { return m_tiles; }

public slots:
    /// Abre el diálogo para añadir una cámara (igual que la ficha "+").
    void requestAddCamera();

signals:
    void statusMessage(const QString &message);
    void camerasChanged();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    VideoTile *createTile();
    void relayout();
    void editTile(VideoTile *tile);
    void removeTile(VideoTile *tile);
    void showFullScreen(VideoTile *tile);

    QList<VideoTile *> m_tiles;
    VideoTile *m_addTile = nullptr;
};

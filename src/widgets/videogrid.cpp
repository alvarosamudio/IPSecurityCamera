#include "videogrid.h"

#include <algorithm>

#include "dialogs/cameradialog.h"
#include "fullscreenview.h"
#include "videotile.h"

#include <QResizeEvent>

namespace {
constexpr int kTileMinWidth = 320;   // por debajo de esto se reduce una columna
constexpr int kMaxColumns = 4;
constexpr int kMargin = 8;
constexpr int kSpacing = 8;
}

VideoGrid::VideoGrid(QWidget *parent)
    : QWidget(parent)
{
    // Ficha vacía permanente para añadir cámaras.
    m_addTile = createTile();
    relayout();
}

VideoTile *VideoGrid::createTile()
{
    auto *tile = new VideoTile(this);
    connect(tile, &VideoTile::editRequested, this, &VideoGrid::editTile);
    connect(tile, &VideoTile::configChanged, this, &VideoGrid::camerasChanged);
    connect(tile, &VideoTile::motionAlert, this, &VideoGrid::motionAlert);
    connect(tile, &VideoTile::closeRequested, this, &VideoGrid::removeTile);
    connect(tile, &VideoTile::fullScreenRequested, this, &VideoGrid::showFullScreen);
    connect(tile, &VideoTile::statusMessage, this, &VideoGrid::statusMessage);
    connect(tile, &VideoTile::aspectRatioChanged, this, &VideoGrid::relayout);
    tile->show();
    return tile;
}

void VideoGrid::addCamera(const CameraConfig &config)
{
    if (!config.isValid())
        return;
    m_addTile->configure(config);
    m_tiles.append(m_addTile);
    m_addTile = createTile();
    relayout();
    emit camerasChanged();
}

void VideoGrid::requestAddCamera()
{
    openCameraDialog(m_addTile, false);
}

void VideoGrid::requestDiscoverCamera()
{
    openCameraDialog(m_addTile, true);
}

bool VideoGrid::anyRecording() const
{
    return std::any_of(m_tiles.cbegin(), m_tiles.cend(),
                       [](const VideoTile *t) { return t->isRecording(); });
}

void VideoGrid::editTile(VideoTile *tile)
{
    openCameraDialog(tile, false);
}

void VideoGrid::openCameraDialog(VideoTile *tile, bool discover)
{
    CameraDialog dialog(this);
    if (tile->isConfigured())
        dialog.setConfig(tile->config());
    if (discover)
        dialog.showDiscoverTab();
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QList<CameraConfig> chosen = dialog.selectedCameras();
    if (chosen.isEmpty())
        return;

    if (tile == m_addTile) {
        for (const CameraConfig &c : chosen)
            addCamera(c);
    } else {
        tile->configure(chosen.first());
        // Si el diálogo (ONVIF) devolvió varias, se añaden como nuevas.
        for (int i = 1; i < chosen.size(); ++i)
            addCamera(chosen.at(i));
        emit camerasChanged();
    }
}

void VideoGrid::removeTile(VideoTile *tile)
{
    if (tile == m_addTile)
        return;
    m_tiles.removeOne(tile);
    tile->deleteLater();
    relayout();
    emit camerasChanged();
}

void VideoGrid::showFullScreen(VideoTile *tile)
{
    if (!tile->isConfigured())
        return;
    FullScreenView view(tile->config(), window());
    view.exec();
}

QList<CameraConfig> VideoGrid::cameras() const
{
    QList<CameraConfig> list;
    for (VideoTile *tile : m_tiles)
        list.append(tile->config());
    return list;
}

int VideoGrid::cameraCount() const
{
    return int(m_tiles.size());
}

void VideoGrid::clear()
{
    for (VideoTile *tile : std::as_const(m_tiles))
        tile->deleteLater();
    m_tiles.clear();
    relayout();
    emit camerasChanged();
}

void VideoGrid::relayout()
{
    QList<VideoTile *> all = m_tiles;
    all.append(m_addTile);

    const int avail = qMax(1, width() - 2 * kMargin);
    const int fit = qMax(1, (avail + kSpacing) / (kTileMinWidth + kSpacing));
    const int cols = qBound(1, qMin(fit, int(all.size())), kMaxColumns);
    const int tileW = (avail - (cols - 1) * kSpacing) / cols;

    // Cada ficha mide exactamente lo que pide su vídeo; la fila toma el alto
    // de su ficha más alta y las demás se alinean arriba.
    int y = kMargin;
    for (int row = 0; row * cols < all.size(); ++row) {
        int rowH = 0;
        for (int c = 0; c < cols; ++c) {
            const int i = row * cols + c;
            if (i >= all.size())
                break;
            VideoTile *tile = all.at(i);
            const int h = qRound(tileW / tile->aspectRatio());
            tile->setGeometry(kMargin + c * (tileW + kSpacing), y, tileW, h);
            rowH = qMax(rowH, h);
        }
        y += rowH + kSpacing;
    }

    // El área de desplazamiento usa este mínimo para saber cuánto hay que hacer scroll.
    const int total = y - kSpacing + kMargin;
    if (minimumHeight() != total)
        setMinimumHeight(total);
}

void VideoGrid::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (event->size().width() != event->oldSize().width())
        relayout();
}

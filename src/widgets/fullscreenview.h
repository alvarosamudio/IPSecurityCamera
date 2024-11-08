#pragma once

#include "camera/cameraconfig.h"

#include <QDialog>

class VideoView;
class PtzKeys;
class QLabel;
class QTimer;

/// Reproduce una cámara a pantalla completa. Esc o doble clic para salir;
/// las flechas (y + −) mueven la cámara si admite ONVIF PTZ.
class FullScreenView : public QDialog
{
    Q_OBJECT
public:
    explicit FullScreenView(const CameraConfig &config, QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    void showMessage(const QString &text);
    void exitFullScreen();

    VideoView *m_view = nullptr;
    PtzKeys *m_ptzKeys = nullptr;
    QLabel *m_message = nullptr;
    QTimer *m_messageTimer = nullptr;
};

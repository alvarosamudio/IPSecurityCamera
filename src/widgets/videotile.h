#pragma once

#include "camera/cameraconfig.h"

#include <QDateTime>
#include <QFrame>

#include <functional>

class IconButton;
class VideoView;
class QLabel;
class OnvifClient;
class PtzKeys;
class PtzPad;

/**
 * Ficha de una cámara: muestra el vídeo y una barra inferior translúcida
 * con los controles (reproducir, capturar, grabar, pantalla completa, cerrar).
 * Los controles aparecen al pasar el ratón por encima. Con el ratón encima,
 * las flechas del teclado mueven la cámara (ONVIF PTZ).
 */
class VideoTile : public QFrame
{
    Q_OBJECT
public:
    explicit VideoTile(QWidget *parent = nullptr);

    void configure(const CameraConfig &config);
    const CameraConfig &config() const { return m_config; }
    bool isConfigured() const { return m_config.isValid(); }

    /// Ancho/alto del vídeo de la cámara (16:9 hasta recibir el primer fotograma).
    double aspectRatio() const;

    /// Resolución del flujo que se está viendo ("Full HD · 2304×1296").
    /// Vacío hasta que llega el primer fotograma.
    QString resolutionText() const;

    // --- Control externo (p. ej. el bot de Telegram) ---
    bool isPlaying() const { return m_playing; }
    bool isRecording() const;
    QString statusText() const;
    /// Empieza o detiene la grabación. Devuelve false si no se pudo empezar.
    bool setRecording(bool on);
    /// Hace una captura (a resolución completa si es posible) y la guarda en
    /// la carpeta de capturas. done(fichero, error) recibe uno de los dos.
    void captureSnapshot(std::function<void(const QString &file, const QString &error)> done);
    /// Mueve la cámara (PTZ) en la dirección de `key` (Qt::Key_Left...)
    /// durante `ms` milisegundos, respetando "Invertir movimiento".
    void ptzNudge(int key, int ms);

    /// true si se puede grabar un clip (cámara RTSP y ffmpeg instalado).
    bool canRecordClip() const;
    /// Graba un clip corto del flujo principal, aparte de lo que se ve.
    void captureClip(int seconds,
                     std::function<void(const QString &file, const QString &error)> done);

signals:
    void closeRequested(VideoTile *tile);
    void editRequested(VideoTile *tile);
    /// La configuración cambió desde la propia ficha (hay que guardarla).
    void configChanged(VideoTile *tile);
    void fullScreenRequested(VideoTile *tile);
    void statusMessage(const QString &message);
    void aspectRatioChanged();
    /// Algo se movió y merece aviso. `what` es lo reconocido ("persona",
    /// "perro"…) o está vacío si sólo se sabe que hubo movimiento.
    void motionAlert(VideoTile *tile, const QString &what);

protected:
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void buildUi();
    void setOverlayVisible(bool visible);
    void updateControls();
    void togglePlay();
    void takeSnapshot();
    void toggleRecording();
    void onStateChanged(const QString &text, bool streaming, bool failed);
    void onMotion(bool moving);
    void raiseMotionAlert(const QString &what);
    void updateMotionBadge();
    void updateTitle();
    void showSettingsMenu();
    void confirmRemove();
    void setLowQuality(bool low);
    void togglePtzPad();
    void placePtzPad();
    void syncCameraTime();
    void rebootCamera();
    OnvifClient *onvif();

    CameraConfig m_config;
    VideoView *m_view = nullptr;
    QFrame *m_topBar = nullptr;
    QFrame *m_toolbar = nullptr;
    QLabel *m_title = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_recBadge = nullptr;
    QLabel *m_motionBadge = nullptr;
    bool m_motionActive = false;
    QString m_motionWhat;
    QDateTime m_lastMotionAlert;
    IconButton *m_playBtn = nullptr;
    IconButton *m_snapshotBtn = nullptr;
    IconButton *m_recordBtn = nullptr;
    IconButton *m_fullScreenBtn = nullptr;
    IconButton *m_qualityBtn = nullptr;
    IconButton *m_ptzBtn = nullptr;
    PtzPad *m_ptzPad = nullptr;
    bool m_ptzPadOn = false;
    bool m_ptzUnsupported = false;
    IconButton *m_closeBtn = nullptr;
    IconButton *m_editBtn = nullptr;
    OnvifClient *m_onvif = nullptr; ///< se crea al usar una acción ONVIF
    PtzKeys *m_ptzKeys = nullptr;
    bool m_onvifBusy = false;
    bool m_playing = false;
};

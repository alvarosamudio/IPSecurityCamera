#include "videotile.h"
#include "svgicon.h"

#include "appsettings.h"
#include "iconbutton.h"
#include "videoview.h"
#include "ptzkeys.h"
#include "ptzpad.h"
#include "camera/rtsprecorder.h"
#include "camera/resolution.h"
#include "vision/visionservice.h"
#include "onvif/onvifclient.h"

#include <DDialog>
#include <DMenu>

#include <QDateTime>
#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace {
QIcon themed(const QString &name)
{
    return svgIcon(u":/icons/actions/%1.svg"_s.arg(name));
}

} // namespace

VideoTile::VideoTile(QWidget *parent)
    : QFrame(parent)
{
    setFrameShape(QFrame::NoFrame);
    setMinimumSize(160, 90);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    // Foco al hacer clic o al pasar el ratón (ver enterEvent): así las
    // flechas mueven la cámara que se está mirando.
    setFocusPolicy(Qt::ClickFocus);
    m_ptzKeys = new PtzKeys(this);
    connect(m_ptzKeys, &PtzKeys::message, this, [this](const QString &msg) {
        emit statusMessage(u"%1: %2"_s.arg(m_config.displayName(), msg));
    });
    connect(m_ptzKeys, &PtzKeys::unsupported, this, [this] {
        m_ptzUnsupported = true; // ocultar los controles de movimiento
        updateControls();
        setOverlayVisible(underMouse());
    });
    buildUi();
    m_view->setPlaceholder(themed(u"add"_s), tr("Add camera"));
    updateControls();
}

void VideoTile::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    m_view = new VideoView(this);
    m_view->setDisplayFpsCap(10); // en la rejilla no hace falta más
    root->addWidget(m_view);
    connect(m_view, &VideoView::stateChanged, this, &VideoTile::onStateChanged);
    connect(m_view, &VideoView::videoSizeChanged, this, [this] {
        emit aspectRatioChanged();
        updateTitle();      // ya se sabe la resolución real
        updateControls();   // y el botón de calidad puede detallarla
    });
    connect(m_view, &VideoView::motionChanged, this, &VideoTile::onMotion);
    connect(m_view, &VideoView::recordingChanged, this, [this](bool rec) {
        m_recordBtn->setHighlighted(rec);
        m_recordBtn->setIcon(themed(rec ? u"record-stop"_s : u"record"_s));
        m_recordBtn->setToolTip(rec ? tr("Stop recording") : tr("Record"));
        m_recBadge->setVisible(rec);
        m_recBadge->raise();
    });

    // Barra superior: título + editar + cerrar
    m_topBar = new QFrame(m_view);
    m_topBar->setObjectName(u"topBar"_s);
    m_topBar->setStyleSheet(uR"(#topBar{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 rgba(0,0,0,190),stop:1 rgba(0,0,0,40));})"_s);
    auto *topLayout = new QHBoxLayout(m_topBar);
    topLayout->setContentsMargins(10, 6, 6, 6);

    m_title = new QLabel(tr("Click to add a camera"), m_topBar);
    m_title->setStyleSheet(u"color:white;font-weight:600;"_s);
    topLayout->addWidget(m_title, 1);

    m_editBtn = new IconButton(themed(u"settings"_s), tr("Settings"), m_topBar);
    m_closeBtn = new IconButton(themed(u"close"_s), tr("Remove"), m_topBar);
    topLayout->addWidget(m_editBtn);
    topLayout->addWidget(m_closeBtn);
    connect(m_editBtn, &IconButton::clicked, this, &VideoTile::showSettingsMenu);
    connect(m_closeBtn, &IconButton::clicked, this, &VideoTile::confirmRemove);

    // Barra inferior: controles de reproducción + estado
    m_toolbar = new QFrame(m_view);
    m_toolbar->setObjectName(u"toolbar"_s);
    m_toolbar->setStyleSheet(uR"(#toolbar{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 rgba(0,0,0,40),stop:1 rgba(0,0,0,200));})"_s);
    auto *bottom = new QHBoxLayout(m_toolbar);
    bottom->setContentsMargins(10, 6, 10, 6);
    bottom->setSpacing(8);

    m_playBtn = new IconButton(themed(u"play"_s), tr("Play"), m_toolbar);
    m_snapshotBtn = new IconButton(themed(u"snapshot"_s), tr("Snapshot"), m_toolbar);
    m_recordBtn = new IconButton(themed(u"record"_s), tr("Record"), m_toolbar);
    m_fullScreenBtn = new IconButton(themed(u"fullscreen"_s), tr("Fullscreen"), m_toolbar);
    bottom->addWidget(m_playBtn);
    bottom->addWidget(m_snapshotBtn);
    bottom->addWidget(m_recordBtn);
    bottom->addWidget(m_fullScreenBtn);
    // Sólo aparecen si la cámara tiene dos calidades / puerto ONVIF.
    m_qualityBtn = new IconButton(themed(u"quality-sd"_s), QString(), m_toolbar);
    m_ptzBtn = new IconButton(themed(u"move"_s), tr("Move camera"), m_toolbar);
    bottom->addWidget(m_qualityBtn);
    bottom->addWidget(m_ptzBtn);

    m_status = new QLabel(m_toolbar);
    m_status->setStyleSheet(u"color:#dddddd;"_s);
    m_status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    bottom->addWidget(m_status, 1);

    connect(m_playBtn, &IconButton::clicked, this, &VideoTile::togglePlay);
    connect(m_snapshotBtn, &IconButton::clicked, this, &VideoTile::takeSnapshot);
    connect(m_recordBtn, &IconButton::clicked, this, &VideoTile::toggleRecording);
    connect(m_fullScreenBtn, &IconButton::clicked, this,
            [this] { emit fullScreenRequested(this); });
    connect(m_qualityBtn, &IconButton::clicked, this,
            [this] { setLowQuality(!m_config.lowQualityInGrid); });
    connect(m_ptzBtn, &IconButton::clicked, this, &VideoTile::togglePtzPad);

    // Cruceta de movimiento sobre el vídeo (se abre con m_ptzBtn).
    m_ptzPad = new PtzPad(m_view);
    m_ptzPad->hide();
    connect(m_ptzPad, &PtzPad::pressed, m_ptzKeys, &PtzKeys::press);
    connect(m_ptzPad, &PtzPad::released, m_ptzKeys, &PtzKeys::release);

    // Indicador de grabación: siempre visible mientras se graba.
    m_recBadge = new QLabel(tr("● REC"), m_view);
    m_recBadge->setStyleSheet(u"color:white;background:rgba(220,30,30,220);"
                              u"border-radius:4px;padding:2px 8px;font-weight:700;"_s);
    m_recBadge->adjustSize();
    m_recBadge->hide();

    // Aviso de movimiento, debajo del de grabación.
    m_motionBadge = new QLabel(m_view);
    m_motionBadge->setStyleSheet(u"color:white;background:rgba(0,129,255,220);"
                                 u"border-radius:4px;padding:2px 8px;font-weight:700;"_s);
    m_motionBadge->hide();

    m_closeBtn->hide();   // la ficha "+" no se puede quitar
    setOverlayVisible(false);
}

void VideoTile::configure(const CameraConfig &config)
{
    const bool wasPlaying = m_playing;
    if (wasPlaying)
        togglePlay();
    m_config = config;
    m_ptzKeys->setCamera(config);
    m_ptzUnsupported = false;
    m_ptzPadOn = false;
    m_motionActive = false;
    m_motionWhat.clear();
    m_lastMotionAlert = QDateTime();
    updateMotionBadge();
    setCursor(config.isValid() ? Qt::ArrowCursor : Qt::PointingHandCursor);
    m_closeBtn->setVisible(config.isValid());
    m_view->setPlaceholder(themed(config.isValid() ? u"no-signal"_s : u"add"_s),
                           config.isValid() ? tr("No signal") : tr("Add camera"));
    updateTitle();
    updateControls();
    if (config.isValid())
        togglePlay(); // empieza a reproducir al configurar
}

void VideoTile::showSettingsMenu()
{
    if (!isConfigured()) {
        emit editRequested(this);
        return;
    }
    Dtk::Widget::DMenu menu(this);
    // En el menú los iconos van del color del tema, no blancos como sobre el vídeo.
    auto menuIcon = [](const QString &name) {
        return svgIcon(u":/icons/actions/%1.svg"_s.arg(name), menuIconColor());
    };
    QAction *editAct = menu.addAction(menuIcon(u"settings"_s), tr("Edit camera…"));
    QAction *fullAct = menu.addAction(menuIcon(u"fullscreen"_s), tr("Fullscreen"));
    fullAct->setEnabled(m_playing);
    menu.addSeparator();
    QAction *timeAct = menu.addAction(tr("Sync camera time"));
    QAction *rebootAct = menu.addAction(tr("Restart camera…"));
    QAction *invertAct = nullptr;
    if (m_config.hasOnvif() && !m_ptzUnsupported) {
        menu.addSeparator();
        invertAct = menu.addAction(tr("Invert movement (upside-down camera)"));
        invertAct->setCheckable(true);
        invertAct->setChecked(m_config.invertPtz);
    }
    const bool onvifReady = m_config.hasOnvif() && !m_onvifBusy;
    timeAct->setEnabled(onvifReady);
    rebootAct->setEnabled(onvifReady);
    if (!m_config.hasOnvif()) {
        QAction *hint = menu.addAction(tr("Set the ONVIF port in “Edit camera” to use these"));
        hint->setEnabled(false);
    }

    menu.addSeparator();
    QAction *removeAct = menu.addAction(menuIcon(u"close"_s), tr("Remove this camera…"));

    QAction *chosen = menu.exec(m_editBtn->mapToGlobal(QPoint(0, m_editBtn->height())));
    if (chosen == editAct)
        emit editRequested(this);
    else if (chosen == fullAct)
        emit fullScreenRequested(this);
    else if (chosen == removeAct)
        confirmRemove();
    else if (chosen == timeAct)
        syncCameraTime();
    else if (chosen == rebootAct)
        rebootCamera();
    else if (invertAct && chosen == invertAct) {
        m_config.invertPtz = invertAct->isChecked();
        m_ptzKeys->setCamera(m_config);
        emit configChanged(this);
    }
}

OnvifClient *VideoTile::onvif()
{
    if (!m_onvif) {
        m_onvif = new OnvifClient(this);
        connect(m_onvif, &OnvifClient::actionFinished, this, [this](const QString &msg) {
            m_onvifBusy = false;
            emit statusMessage(u"%1: %2"_s.arg(m_config.displayName(), msg));
        });
        connect(m_onvif, &OnvifClient::failed, this, [this](const QString &error) {
            m_onvifBusy = false;
            emit statusMessage(u"%1: %2"_s.arg(m_config.displayName(), error));
        });
    }
    return m_onvif;
}

void VideoTile::confirmRemove()
{
    // Quitar una cámara borra su dirección y su contraseña: mejor preguntar.
    Dtk::Widget::DDialog confirm(this);
    confirm.setIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s));
    confirm.setTitle(tr("Remove “%1”?").arg(m_config.displayName()));
    confirm.setMessage(tr("Its address and password will be deleted from the app. "
                          "Recordings and snapshots are kept."));
    confirm.addButton(tr("Cancel"));
    confirm.addButton(tr("Remove"), true, Dtk::Widget::DDialog::ButtonWarning);
    if (confirm.exec() == 1)
        emit closeRequested(this);
}

void VideoTile::syncCameraTime()
{
    m_onvifBusy = true;
    emit statusMessage(tr("%1: setting the clock…").arg(m_config.displayName()));
    onvif()->syncTime(m_config.onvifEndpoint(), m_config.user, m_config.password);
}

void VideoTile::rebootCamera()
{
    Dtk::Widget::DDialog confirm(this);
    confirm.setIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s));
    confirm.setTitle(tr("Restart “%1”?").arg(m_config.displayName()));
    confirm.setMessage(tr("The camera will stop sending video for a minute or two while it restarts. "
                          "Any recording in progress will stop."));
    confirm.addButton(tr("Cancel"));
    confirm.addButton(tr("Restart"), true, Dtk::Widget::DDialog::ButtonWarning);
    if (confirm.exec() != 1)
        return;

    if (m_view->isRecording())
        toggleRecording();
    m_onvifBusy = true;
    emit statusMessage(tr("%1: sending restart…").arg(m_config.displayName()));
    onvif()->reboot(m_config.onvifEndpoint(), m_config.user, m_config.password);
}

double VideoTile::aspectRatio() const
{
    const QSize s = m_view->videoSize();
    if (s.isEmpty())
        return 16.0 / 9.0;
    // Límites razonables para que una cámara rara no rompa la rejilla.
    return qBound(0.5, double(s.width()) / s.height(), 4.0);
}

void VideoTile::setLowQuality(bool low)
{
    if (!m_config.hasSubStream() || m_config.lowQualityInGrid == low)
        return;
    m_config.lowQualityInGrid = low;
    if (m_playing)
        m_view->play(m_config, low);
    updateControls();
    emit configChanged(this);
}

void VideoTile::togglePtzPad()
{
    m_ptzPadOn = !m_ptzPadOn;
    if (m_ptzPadOn)
        m_ptzKeys->warmUp();
    else
        m_ptzKeys->releaseAll();
    updateControls();
    setOverlayVisible(true);
}

void VideoTile::placePtzPad()
{
    // Abajo a la derecha, encima de la barra: así no tapa el centro de la
    // imagen, que es justo lo que se mira al apuntar la cámara.
    const QSize pad = m_ptzPad->sizeHint();
    const int x = qMax(0, m_view->width() - pad.width() - 12);
    const int y = qMax(0, m_view->height() - 48 - pad.height() - 8);
    m_ptzPad->setGeometry(x, y, pad.width(), pad.height());
}

void VideoTile::updateControls()
{
    const bool ready = m_config.isValid();

    m_qualityBtn->setVisible(ready && m_config.hasSubStream());
    const bool low = m_config.lowQualityInGrid;
    m_qualityBtn->setIcon(themed(low ? u"quality-sd"_s : u"quality-hd"_s));
    const QString res = resolutionText();
    const QString detail = res.isEmpty() ? QString() : u" (%1)"_s.arg(res);
    m_qualityBtn->setToolTip((low ? tr("Low quality — click for high quality")
                                  : tr("High quality — click for low quality"))
                             + detail);

    const bool ptzAvailable = ready && m_config.hasOnvif() && !m_ptzUnsupported;
    if (!ptzAvailable)
        m_ptzPadOn = false;
    m_ptzBtn->setVisible(ptzAvailable);
    m_ptzBtn->setHighlighted(m_ptzPadOn, IconButton::accentColor());
    m_ptzBtn->setToolTip(m_ptzPadOn ? tr("Hide movement controls")
                                    : tr("Move camera (also with the arrow keys)"));

    m_playBtn->setEnabled(ready);
    m_snapshotBtn->setEnabled(ready && m_playing);
    m_recordBtn->setEnabled(ready && m_playing);
    m_fullScreenBtn->setEnabled(ready && m_playing);
    m_playBtn->setIcon(themed(m_playing ? u"pause"_s : u"play"_s));
    m_playBtn->setToolTip(m_playing ? tr("Pause") : tr("Play"));
}

void VideoTile::togglePlay()
{
    if (!m_config.isValid())
        return;
    if (m_playing) {
        m_view->stop();
        m_playing = false;
        m_status->clear();
        m_view->setPlaceholder(themed(u"no-signal"_s), tr("Paused"));
    } else {
        m_view->play(m_config, m_config.lowQualityInGrid);
        m_playing = true;
    }
    updateControls();
}

void VideoTile::takeSnapshot()
{
    if (m_view->isLowQuality() && RtspRecorder::isAvailable())
        emit statusMessage(tr("Taking a full-resolution snapshot…"));
    captureSnapshot([this](const QString &file, const QString &error) {
        emit statusMessage(file.isEmpty() ? error : tr("Snapshot saved: %1").arg(file));
    });
}

void VideoTile::captureSnapshot(std::function<void(const QString &, const QString &)> done)
{
    const QImage img = m_view->snapshot();
    const QString stamp = QDateTime::currentDateTime().toString(u"yyyyMMdd-hhmmss-zzz"_s);
    const QString file = u"%1/snapshot-%2.jpg"_s.arg(AppSettings::snapshotsDir(), stamp);

    // RTSP: la captura se saca del flujo principal con ffmpeg, a resolución
    // completa, aunque se esté viendo la baja calidad o la ficha esté en
    // pausa. Si falla, se guarda lo que se ve.
    if (m_config.isRtsp() && RtspRecorder::isAvailable()
        && (m_view->isLowQuality() || img.isNull())) {
        RtspRecorder::grabFrame(m_config.urlWithCredentials(), file, this,
                                [img, file, done](bool ok, const QString &) {
            if (ok || (!img.isNull() && img.save(file, "JPEG", 92)))
                done(file, {});
            else
                done({}, tr("Could not save the snapshot"));
        });
        return;
    }
    if (img.isNull()) {
        done({}, tr("No image to capture yet"));
        return;
    }
    if (img.save(file, "JPEG", 92))
        done(file, {});
    else
        done({}, tr("Could not save the snapshot"));
}

QString VideoTile::resolutionText() const
{
    return resolutionDescription(m_view->videoSize());
}

void VideoTile::updateTitle()
{
    if (!isConfigured()) {
        m_title->setText(tr("Click to add a camera"));
        return;
    }
    const QString name = resolutionName(m_view->videoSize());
    m_title->setText(name.isEmpty() ? m_config.displayName()
                                    : u"%1 · %2"_s.arg(m_config.displayName(), name));
}

void VideoTile::updateMotionBadge()
{
    m_motionBadge->setText(m_motionWhat.isEmpty()
                               ? tr("● MOTION")
                               : u"● %1"_s.arg(m_motionWhat.toUpper()));
    m_motionBadge->adjustSize();
    m_motionBadge->setVisible(m_motionActive);
    m_motionBadge->move(m_view->width() - m_motionBadge->width() - 10,
                        m_recBadge->isVisible() ? 48 + m_recBadge->height() + 6 : 48);
    m_motionBadge->raise();
}

void VideoTile::onMotion(bool moving)
{
    m_motionActive = moving;
    if (!moving) {
        m_motionWhat.clear();
        updateMotionBadge();
        return;
    }
    updateMotionBadge();

    // Un aviso por cámara cada X segundos: si no, una persona paseando
    // dispararía decenas de mensajes.
    const int interval = AppSettings::motionAlertIntervalSecs();
    if (m_lastMotionAlert.isValid()
        && m_lastMotionAlert.secsTo(QDateTime::currentDateTime()) < interval)
        return;

    const auto mode = AppSettings::motionAlertMode();
    VisionService *vision = VisionService::instance();
    // Sin modelo cargado se avisa igual: más vale un aviso de más que ninguno.
    if (mode == AppSettings::MotionAlert::AnyMotion || !vision->isReady()) {
        raiseMotionAlert({});
        return;
    }

    const QImage frame = m_view->snapshot();
    if (frame.isNull()) {
        raiseMotionAlert({});
        return;
    }
    const bool queued = vision->analyze(frame, this, [this, mode](const QList<Detection> &found) {
        QStringList what;
        for (const Detection &d : found) {
            if (d.isPerson()
                || (mode == AppSettings::MotionAlert::PersonOrAnimal && d.isAnimal()))
                what << d.label;
        }
        what.removeDuplicates();
        if (what.isEmpty())
            return; // era una sombra, una rama o un coche: no se avisa
        m_motionWhat = what.join(u", "_s);
        updateMotionBadge();
        raiseMotionAlert(m_motionWhat);
    });
    if (!queued)
        return; // el reconocedor estaba ocupado; ya avisará el siguiente
}

void VideoTile::raiseMotionAlert(const QString &what)
{
    m_lastMotionAlert = QDateTime::currentDateTime();
    emit motionAlert(this, what);
}

bool VideoTile::canRecordClip() const
{
    return m_config.isRtsp() && RtspRecorder::isAvailable();
}

void VideoTile::captureClip(int seconds,
                            std::function<void(const QString &, const QString &)> done)
{
    if (!canRecordClip()) {
        done({}, tr("Clips need an RTSP camera and ffmpeg"));
        return;
    }
    const QString stamp = QDateTime::currentDateTime().toString(u"yyyyMMdd-hhmmss"_s);
    const QString file = u"%1/alerta-%2.mp4"_s.arg(AppSettings::alertsDir(), stamp);
    RtspRecorder::recordClip(m_config.urlWithCredentials(), file, seconds, this,
                             [file, done](bool ok, const QString &error) {
        done(ok ? file : QString(), error);
    });
}

bool VideoTile::isRecording() const
{
    return m_view->isRecording();
}

QString VideoTile::statusText() const
{
    if (!m_playing)
        return tr("Paused");
    return m_view->statusText();
}

bool VideoTile::setRecording(bool on)
{
    if (on == isRecording())
        return true;
    if (on && !m_playing)
        togglePlay(); // para grabar hay que estar recibiendo vídeo
    toggleRecording();
    return isRecording() == on;
}

void VideoTile::ptzNudge(int key, int ms)
{
    m_ptzKeys->press(key);
    QTimer::singleShot(ms, m_ptzKeys, [this, key] { m_ptzKeys->release(key); });
}

void VideoTile::toggleRecording()
{
    if (m_view->isRecording()) {
        m_view->stopRecording();
        emit statusMessage(tr("Recording stopped"));
    } else {
        const QString stamp = QDateTime::currentDateTime().toString(u"yyyyMMdd-hhmmss"_s);
        // RTSP: MP4 copiando H.264/H.265 tal cual. MJPEG: JPEG concatenados.
        const QString ext = m_config.isRtsp() ? u"mp4"_s : u"mjpeg"_s;
        const QString file = u"%1/rec-%2.%3"_s.arg(AppSettings::recordingsDir(), stamp, ext);
        if (m_view->startRecording(file))
            emit statusMessage(tr("Recording: %1").arg(file));
        else
            emit statusMessage(m_view->statusText());
    }
}

void VideoTile::onStateChanged(const QString &text, bool streaming, bool)
{
    m_status->setText(text);
    // Sin imagen, el estado se muestra también en el centro de la ficha.
    if (!streaming && isConfigured())
        m_view->setPlaceholder(themed(u"no-signal"_s),
                               text.isEmpty() ? tr("No signal") : text);
}

void VideoTile::setOverlayVisible(bool visible)
{
    m_topBar->setVisible(visible);
    // La ficha "+" no tiene nada que reproducir: sólo título y ajustes.
    m_toolbar->setVisible(visible && isConfigured());
    m_ptzPad->setVisible(visible && isConfigured() && m_ptzPadOn);
    if (m_ptzPad->isVisible()) {
        placePtzPad();
        m_ptzPad->raise();
    }
    m_toolbar->raise();
    m_topBar->raise();
}

void VideoTile::enterEvent(QEnterEvent *event)
{
    setOverlayVisible(true);
    // Sólo si la ventana ya está activa: no robar el foco a otras ventanas.
    if (isConfigured() && window()->isActiveWindow())
        setFocus(Qt::MouseFocusReason);
    QFrame::enterEvent(event);
}

void VideoTile::leaveEvent(QEvent *event)
{
    setOverlayVisible(false);
    m_ptzKeys->releaseAll(); // nunca dejar una cámara girando sin control
    QFrame::leaveEvent(event);
}

void VideoTile::keyPressEvent(QKeyEvent *event)
{
    if (!m_ptzKeys->keyPress(event))
        QFrame::keyPressEvent(event);
}

void VideoTile::keyReleaseEvent(QKeyEvent *event)
{
    if (!m_ptzKeys->keyRelease(event))
        QFrame::keyReleaseEvent(event);
}

void VideoTile::focusOutEvent(QFocusEvent *event)
{
    m_ptzKeys->releaseAll();
    QFrame::focusOutEvent(event);
}

void VideoTile::mouseReleaseEvent(QMouseEvent *event)
{
    // La ficha vacía funciona como botón "Añadir cámara".
    if (!isConfigured() && event->button() == Qt::LeftButton)
        emit editRequested(this);
    QFrame::mouseReleaseEvent(event);
}

void VideoTile::mouseDoubleClickEvent(QMouseEvent *)
{
    if (m_playing)
        emit fullScreenRequested(this);
}

void VideoTile::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);
    const int w = m_view->width();
    m_topBar->setGeometry(0, 0, w, 40);
    m_toolbar->setGeometry(0, m_view->height() - 48, w, 48);
    m_recBadge->move(w - m_recBadge->width() - 10, 48);
    m_motionBadge->move(w - m_motionBadge->width() - 10,
                        m_recBadge->isVisible() ? 48 + m_recBadge->height() + 6 : 48);
    placePtzPad();
}

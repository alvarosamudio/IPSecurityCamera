#include "mainwindow.h"
#include "widgets/svgicon.h"

#include "dialogs/preferencesdialog.h"
#include "appsettings.h"
#include "widgets/videogrid.h"
#include "widgets/videotile.h"
#include "telegram/telegrambot.h"
#include "vision/visionservice.h"

#include <DDialog>
#include <DLabel>
#include <DMenu>
#include <DScrollArea>
#include <DTitlebar>

#include <QAction>
#include <QCloseEvent>
#include <QDateTime>
#include <QApplication>
#include <QSettings>
#include <QDesktopServices>
#include <QSystemTrayIcon>
#include <QWindow>
#include <QTimer>

#include <memory>

DWIDGET_USE_NAMESPACE
using namespace Qt::StringLiterals;

MainWindow::MainWindow(QWidget *parent)
    : DMainWindow(parent)
{
    setWindowTitle(tr("IP Security Camera"));
    setWindowIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s));
    setMinimumSize(640, 480);
    resize(960, 640);

    auto *scroll = new DScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_grid = new VideoGrid(scroll);
    scroll->setWidget(m_grid);
    setCentralWidget(scroll);

    // Avisos (captura guardada, grabación...) como mensaje flotante de DTK.
    connect(m_grid, &VideoGrid::statusMessage, this, [this](const QString &msg) {
        notify(msg);
    });
    connect(m_grid, &VideoGrid::camerasChanged, this, &MainWindow::saveCameras);
    connect(m_grid, &VideoGrid::motionAlert, this, &MainWindow::onMotionAlert);

    // El bot se crea antes del menú (Preferencias lo necesita) y arranca
    // cuando ya están las cámaras.
    // Reconocimiento de personas y animales (si hay modelo y soporte).
    VisionService::instance()->setModelPath(AppSettings::visionModelPath());

    m_telegram = new TelegramBot(m_grid, this);
    connect(m_telegram, &TelegramBot::userPaired, this, [this](const QString &name) {
        notify(tr("Telegram: %1 can now control the app").arg(name));
    });
    setupTitlebar();
    setupTray();
    loadCameras();
    m_telegram->reload();
}

MainWindow::~MainWindow() = default;

void MainWindow::setupTitlebar()
{
    DTitlebar *tb = titlebar();
    // Sin icono a la izquierda: ese hueco lo ocupa la fecha y hora.
    tb->setIcon(QIcon());
    tb->setTitle(tr("IP Security Camera"));

    auto icon = [](const QString &name) {
        return svgIcon(u":/icons/actions/%1.svg"_s.arg(name), menuIconColor());
    };
    auto *menu = new DMenu(this);
    // Añadir cámaras
    QAction *addAction = menu->addAction(icon(u"add"_s), tr("Add camera…"));
    QAction *findAction = menu->addAction(icon(u"search"_s), tr("Find cameras (ONVIF)…"));
    menu->addSeparator();
    // Acciones sobre todas a la vez
    QAction *recordAction = menu->addAction(icon(u"record"_s), tr("Record all"));
    QAction *snapshotAction = menu->addAction(icon(u"snapshot"_s), tr("Snapshot of every camera"));
    menu->addSeparator();
    // Dónde quedan los archivos
    QAction *snapsDirAction = menu->addAction(icon(u"folder"_s), tr("Open snapshots folder"));
    QAction *recsDirAction = menu->addAction(icon(u"folder"_s), tr("Open recordings folder"));
    menu->addSeparator();
    QAction *clearAction = menu->addAction(icon(u"close"_s), tr("Remove all cameras…"));
    QAction *prefsAction = menu->addAction(icon(u"settings"_s), tr("Preferences…"));
    // "Acerca de", "Ayuda", "Tema" y "Salir" los añade DTK automáticamente.
    tb->setMenu(menu);

    addAction->setShortcut(QKeySequence::New);
    findAction->setShortcut(QKeySequence::Find);
    recordAction->setShortcut(QKeySequence(u"Ctrl+R"_s));
    snapshotAction->setShortcut(QKeySequence(u"Ctrl+P"_s));
    prefsAction->setShortcut(QKeySequence(u"Ctrl+,"_s)); // en Linux no hay estándar
    // El estilo de Deepin no dibuja el atajo al lado del texto, así que se
    // añade a mano: tras un tabulador, Qt lo alinea a la derecha.
    for (QAction *a : {addAction, findAction, recordAction, snapshotAction, prefsAction}) {
        if (!a->shortcut().isEmpty())
            a->setText(a->text() + u'\t' + a->shortcut().toString(QKeySequence::NativeText));
    }
    // Sin esto los atajos sólo funcionarían con el menú abierto.
    for (QAction *a : {addAction, findAction, recordAction, snapshotAction, prefsAction})
        this->addAction(a);

    // Lo que no tiene sentido sin cámaras se desactiva al abrir el menú.
    connect(menu, &DMenu::aboutToShow, this, [=, this] {
        const bool any = m_grid->cameraCount() > 0;
        const bool recording = m_grid->anyRecording();
        recordAction->setEnabled(any);
        snapshotAction->setEnabled(any);
        clearAction->setEnabled(any);
        recordAction->setText((recording ? tr("Stop all recordings") : tr("Record all"))
                              + u'\t' + recordAction->shortcut().toString(QKeySequence::NativeText));
        recordAction->setIcon(icon(recording ? u"record-stop"_s : u"record"_s));
    });

    connect(addAction, &QAction::triggered, m_grid, &VideoGrid::requestAddCamera);
    connect(findAction, &QAction::triggered, m_grid, &VideoGrid::requestDiscoverCamera);
    connect(recordAction, &QAction::triggered, this,
            [this] { setRecordingAll(!m_grid->anyRecording()); });
    connect(snapshotAction, &QAction::triggered, this, &MainWindow::snapshotAll);
    connect(snapsDirAction, &QAction::triggered, this,
            [] { openFolder(AppSettings::snapshotsDir()); });
    connect(recsDirAction, &QAction::triggered, this,
            [] { openFolder(AppSettings::recordingsDir()); });
    connect(clearAction, &QAction::triggered, this, &MainWindow::removeAllCameras);
    connect(prefsAction, &QAction::triggered, this, &MainWindow::openPreferences);

    // Fecha y hora a la izquierda de la barra de título.
    m_clock = new DLabel(this);
    m_clock->setContentsMargins(12, 0, 0, 0);
    QFont clockFont = m_clock->font();
    clockFont.setWeight(QFont::DemiBold);
    m_clock->setFont(clockFont);
    tb->addWidget(m_clock, Qt::AlignLeft | Qt::AlignVCenter);
    m_clockTimer = new QTimer(this);
    connect(m_clockTimer, &QTimer::timeout, this, [this] {
        m_clock->setText(QDateTime::currentDateTime().toString(u"dd/MM/yyyy  hh:mm:ss"_s));
    });
    m_clockTimer->start(1000);
    m_clock->setText(QDateTime::currentDateTime().toString(u"dd/MM/yyyy  hh:mm:ss"_s));
}

void MainWindow::onMotionAlert(VideoTile *tile, const QString &what)
{
    const QString name = tile->config().displayName();
    const QString text = what.isEmpty() ? tr("%1: movement detected").arg(name)
                                        : tr("%1: %2 detected").arg(name, what);
    notify(text);

    if (!AppSettings::motionTelegramAlert() || !m_telegram->isRunning())
        return;
    const QString caption = u"%1 · %2"_s.arg(
        text, QDateTime::currentDateTime().toString(u"dd/MM HH:mm:ss"_s));

    // Primero una foto, que llega enseguida; el clip tarda lo que dura.
    tile->captureSnapshot([this, caption](const QString &file, const QString &) {
        m_telegram->notifyMotion(caption, file, false);
    });
    if (AppSettings::motionTelegramClip() && tile->canRecordClip()) {
        tile->captureClip(AppSettings::motionClipSeconds(),
                          [this, name](const QString &file, const QString &) {
            if (!file.isEmpty())
                m_telegram->notifyMotion(tr("%1 · clip").arg(name), file, true);
        });
    }
}

void MainWindow::setupTray()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return; // sin bandeja no hay forma de volver: se cierra como siempre

    m_tray = new QSystemTrayIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s), this);
    m_tray->setToolTip(tr("IP Security Camera"));

    auto *menu = new DMenu(this);
    QAction *showAction = menu->addAction(tr("Show window"));
    QAction *addAction = menu->addAction(tr("Add camera…"));
    QAction *snapshotAction = menu->addAction(tr("Snapshot of every camera"));
    menu->addSeparator();
    QAction *prefsAction = menu->addAction(tr("Preferences…"));
    menu->addSeparator();
    QAction *quitAction = menu->addAction(tr("Quit"));

    connect(snapshotAction, &QAction::triggered, this, &MainWindow::snapshotAll);
    connect(prefsAction, &QAction::triggered, this, &MainWindow::openPreferences);
    connect(menu, &DMenu::aboutToShow, this, [this, snapshotAction] {
        snapshotAction->setEnabled(m_grid->cameraCount() > 0);
    });
    m_tray->setContextMenu(menu);

    connect(showAction, &QAction::triggered, this, &MainWindow::showFromTray);
    connect(addAction, &QAction::triggered, this, [this] {
        showFromTray();
        m_grid->requestAddCamera();
    });
    connect(quitAction, &QAction::triggered, this, &MainWindow::quitApp);
    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            if (isReallyVisible() && !isMinimized())
                hideToTray();
            else
                showFromTray();
        }
    });
    updateTray();
}

void MainWindow::updateTray()
{
    const bool background = AppSettings::runInBackground();
    // Sólo en segundo plano se evita que cerrar la ventana termine la app:
    // con Alt+F4 el escritorio no manda ningún evento de cierre, así que es
    // Qt quien debe decidir, y por defecto debe salir.
    qApp->setQuitOnLastWindowClosed(!background);
    if (!m_tray)
        return;
    m_tray->setVisible(background);
    if (!background && !isVisible())
        showFromTray(); // que no quede escondida sin forma de volver
}

void MainWindow::openPreferences()
{
    showFromTray(); // el diálogo necesita una ventana donde apoyarse
    PreferencesDialog dialog(m_telegram, this);
    dialog.exec();
    updateTray(); // puede haber cambiado el modo segundo plano
}

void MainWindow::openFolder(const QString &dir)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void MainWindow::snapshotAll()
{
    const auto tiles = m_grid->tiles();
    if (tiles.isEmpty())
        return;
    // Un solo aviso al final, en vez de uno por cámara.
    auto done = std::make_shared<int>(0);
    auto saved = std::make_shared<int>(0);
    const int total = int(tiles.size());
    for (VideoTile *tile : tiles) {
        tile->captureSnapshot([this, done, saved, total](const QString &file, const QString &) {
            if (!file.isEmpty())
                ++*saved;
            if (++*done < total)
                return;
            notify(*saved == 0
                       ? tr("No snapshot could be taken")
                       : tr("%n snapshot(s) saved in %1", nullptr, *saved)
                             .arg(AppSettings::snapshotsDir(false)));
        });
    }
}

void MainWindow::setRecordingAll(bool on)
{
    int changed = 0;
    for (VideoTile *tile : m_grid->tiles()) {
        if (tile->isRecording() != on && tile->setRecording(on))
            ++changed;
    }
    if (changed == 0)
        return;
    notify(on ? tr("Recording %n camera(s)", nullptr, changed)
              : tr("%n recording(s) stopped", nullptr, changed));
}

void MainWindow::removeAllCameras()
{
    const int count = m_grid->cameraCount();
    if (count == 0)
        return;
    // Quitarlas borra sus direcciones y contraseñas: mejor preguntar.
    DDialog confirm(this);
    confirm.setIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s));
    confirm.setTitle(tr("Remove all cameras?"));
    confirm.setMessage(tr("The %n camera(s) will disappear from the app, with their "
                          "addresses and passwords. Recordings and snapshots are kept.",
                          nullptr, count));
    confirm.addButton(tr("Cancel"));
    confirm.addButton(tr("Remove"), true, DDialog::ButtonWarning);
    if (confirm.exec() == 1)
        m_grid->clear();
}

void MainWindow::warnBackgroundOnce()
{
    if (m_warnedBackground || !m_tray)
        return;
    m_warnedBackground = true;
    m_tray->showMessage(tr("IP Security Camera"),
                        tr("Still watching in the background. Use the tray icon "
                           "to open it again or to quit."),
                        svgIcon(u":/icons/ipsecuritycamera.svg"_s));
}

void MainWindow::hideToTray()
{
    m_hiding = true;
    hide();
    // Cuando el cierre viene del gestor de ventanas (Alt+F4), dxcb se come el
    // hide(): si la ventana sigue ahí, se suelta la ventana nativa.
    QTimer::singleShot(0, this, [this] {
        if (!isVisible())
            return;
        if (QWindow *handle = windowHandle())
            handle->destroy();
        QWidget::hide();
        m_hiding = false;
    });
    QTimer::singleShot(0, this, [this] { m_hiding = false; });
}

bool MainWindow::isReallyVisible() const
{
    return isVisible() && windowHandle() && windowHandle()->isExposed();
}

void MainWindow::showFromTray()
{
    // Si el gestor de ventanas fuerza el cierre (Alt+F4), deja la ventana
    // desmapeada mientras Qt la sigue creyendo visible; entonces show() no
    // haría nada y habría que rehacer la ventana nativa.
    if (isVisible() && !isReallyVisible() && !isMinimized()) {
        if (QWindow *handle = windowHandle())
            handle->destroy();
        QWidget::hide();
    }
    show();
    setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    raise();
    activateWindow();
}

void MainWindow::quitApp()
{
    m_quitting = true;
    saveCameras();
    qApp->quit();
}

void MainWindow::notify(const QString &text)
{
    // Con la ventana oculta, el aviso va por la bandeja del sistema.
    if (m_tray && m_tray->isVisible() && !isVisible())
        m_tray->showMessage(tr("IP Security Camera"), text,
                            svgIcon(u":/icons/ipsecuritycamera.svg"_s));
    else
        sendMessage(svgIcon(u":/icons/ipsecuritycamera.svg"_s), text);
}

void MainWindow::loadCameras()
{
    QSettings settings;
    const QList<CameraConfig> cameras = CameraConfig::loadAll(settings);
    for (const CameraConfig &c : cameras)
        m_grid->addCamera(c);
}

void MainWindow::saveCameras()
{
    QSettings settings;
    CameraConfig::saveAll(settings, m_grid->cameras());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveCameras();
    // En segundo plano la ventana sólo se esconde: las cámaras siguen
    // grabando, vigilando el movimiento y atendiendo a Telegram.
    if (!m_quitting && m_tray && AppSettings::runInBackground()) {
        event->ignore();
        hideToTray();
        warnBackgroundOnce();
        return;
    }
    DMainWindow::closeEvent(event);
    qApp->quit();
}

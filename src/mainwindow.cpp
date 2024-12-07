#include "mainwindow.h"
#include "widgets/svgicon.h"

#include "dialogs/preferencesdialog.h"
#include "widgets/videogrid.h"
#include "telegram/telegrambot.h"

#include <DLabel>
#include <DMenu>
#include <DScrollArea>
#include <DTitlebar>

#include <QAction>
#include <QCloseEvent>
#include <QDateTime>
#include <QSettings>
#include <QTimer>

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
        sendMessage(svgIcon(u":/icons/ipsecuritycamera.svg"_s), msg);
    });
    connect(m_grid, &VideoGrid::camerasChanged, this, &MainWindow::saveCameras);

    // El bot se crea antes del menú (Preferencias lo necesita) y arranca
    // cuando ya están las cámaras.
    m_telegram = new TelegramBot(m_grid, this);
    connect(m_telegram, &TelegramBot::userPaired, this, [this](const QString &name) {
        sendMessage(svgIcon(u":/icons/ipsecuritycamera.svg"_s),
                    tr("Telegram: %1 can now control the app").arg(name));
    });
    setupTitlebar();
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

    auto *menu = new DMenu(this);
    QAction *addAction = menu->addAction(tr("Add camera"));
    QAction *clearAction = menu->addAction(tr("Remove all"));
    menu->addSeparator();
    QAction *prefsAction = menu->addAction(tr("Preferences…"));
    // "Acerca de", "Ayuda", "Tema" y "Salir" los añade DTK automáticamente.
    tb->setMenu(menu);

    addAction->setShortcut(QKeySequence::New);
    this->addAction(addAction);
    connect(addAction, &QAction::triggered, m_grid, &VideoGrid::requestAddCamera);
    connect(clearAction, &QAction::triggered, m_grid, &VideoGrid::clear);
    connect(prefsAction, &QAction::triggered, this, [this] {
        PreferencesDialog dialog(m_telegram, this);
        dialog.exec();
    });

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
    DMainWindow::closeEvent(event);
}

#include "preferencesdialog.h"

#include "appsettings.h"
#include "telegram/telegrambot.h"
#include "vision/visionservice.h"
#include "widgets/svgicon.h"

#include <DFileChooserEdit>
#include <DPasswordEdit>
#include <DMessageManager>

#include <QCheckBox>
#include <QFileDialog>
#include <QSystemTrayIcon>
#include <QFileInfo>
#include <QFormLayout>
#include <QComboBox>
#include <QTabWidget>
#include <QHBoxLayout>
#include <QSpinBox>
#include <QLabel>
#include <QPushButton>

DWIDGET_USE_NAMESPACE
using namespace Qt::StringLiterals;

namespace {
DFileChooserEdit *makeDirChooser(const QString &dir, QWidget *parent)
{
    auto *edit = new DFileChooserEdit(parent);
    edit->setFileMode(QFileDialog::Directory);
    edit->setText(dir);
    edit->setDirectoryUrl(QUrl::fromLocalFile(dir));
    edit->setMinimumWidth(340);
    return edit;
}
} // namespace

PreferencesDialog::PreferencesDialog(TelegramBot *bot, QWidget *parent)
    : DDialog(parent)
    , m_bot(bot)
{
    setTitle(tr("Preferences"));
    setMinimumWidth(560);
    setIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s));

    // Tres pestañas: la lista seguida se había hecho demasiado larga.
    auto *tabs = new QTabWidget(this);
    m_content = tabs; // antes de construir las pestañas: refreshTelegram() lo usa
    auto *general = new QWidget(tabs);
    auto *motion = new QWidget(tabs);
    auto *telegram = new QWidget(tabs);
    buildGeneralTab(general);
    buildMotionTab(motion);
    buildTelegramTab(telegram);
    tabs->addTab(general, tr("General"));
    tabs->addTab(motion, tr("Movement"));
    tabs->addTab(telegram, tr("Telegram"));

    addContent(tabs);
    addButton(tr("Cancel"));
    addButton(tr("Save"), true, DDialog::ButtonRecommend);
    setOnButtonClickedClose(false);

    connect(this, &DDialog::buttonClicked, this, [this](int index, const QString &) {
        if (index == 1)
            save();
        else
            reject();
    });
}

QFormLayout *PreferencesDialog::pageForm(QWidget *page)
{
    auto *form = new QFormLayout(page);
    form->setContentsMargins(4, 12, 4, 8);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    return form;
}

void PreferencesDialog::buildGeneralTab(QWidget *page)
{
    QFormLayout *form = pageForm(page);

    m_snapshots = makeDirChooser(AppSettings::snapshotsDir(false), page);
    m_recordings = makeDirChooser(AppSettings::recordingsDir(false), page);
    form->addRow(tr("Snapshots folder:"), m_snapshots);
    form->addRow(tr("Recordings folder:"), m_recordings);

    m_initialHw = AppSettings::hardwareDecoding();
    m_hwDecoding = new QCheckBox(tr("Hardware video decoding"), page);
    m_hwDecoding->setChecked(m_initialHw);
    form->addRow(QString(), m_hwDecoding);

    auto *hint = new QLabel(tr("Turn it off if RTSP cameras show errors or a black image.\n"
                               "Applies after restarting the app."), page);
    hint->setEnabled(false); // texto atenuado
    form->addRow(QString(), hint);

    m_background = new QCheckBox(tr("Keep watching in the background when the window is closed"),
                                 page);
    m_background->setChecked(AppSettings::runInBackground());
    form->addRow(QString(), m_background);

    m_startMinimized = new QCheckBox(tr("Start hidden, with only the tray icon"), page);
    m_startMinimized->setChecked(AppSettings::startMinimized());
    m_startMinimized->setEnabled(m_background->isChecked());
    connect(m_background, &QCheckBox::toggled, m_startMinimized, &QWidget::setEnabled);
    form->addRow(QString(), m_startMinimized);

    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        // Sin bandeja la ventana oculta no se podría recuperar.
        m_background->setEnabled(false);
        m_startMinimized->setEnabled(false);
        auto *noTray = new QLabel(tr("This desktop has no tray icons, so the app\n"
                                     "cannot run in the background."), page);
        noTray->setEnabled(false);
        form->addRow(QString(), noTray);
    }
}

void PreferencesDialog::buildMotionTab(QWidget *page)
{
    QFormLayout *form = pageForm(page);

    m_motionMode = new QComboBox(page);
    m_motionMode->addItem(tr("Only people and animals"), int(AppSettings::MotionAlert::PersonOrAnimal));
    m_motionMode->addItem(tr("Only people"), int(AppSettings::MotionAlert::PersonOnly));
    m_motionMode->addItem(tr("Anything that moves"), int(AppSettings::MotionAlert::AnyMotion));
    m_motionMode->setCurrentIndex(m_motionMode->findData(int(AppSettings::motionAlertMode())));
    form->addRow(tr("Warn about:"), m_motionMode);

    m_motionInterval = new QSpinBox(page);
    m_motionInterval->setRange(5, 3600);
    m_motionInterval->setSuffix(tr(" s"));
    m_motionInterval->setValue(AppSettings::motionAlertIntervalSecs());
    form->addRow(tr("Wait between alerts:"), m_motionInterval);

    auto *motionHint = new QLabel(tr("Movement is detected per camera, in «Edit camera»."), page);
    motionHint->setEnabled(false);
    form->addRow(QString(), motionHint);

    m_motionTelegram = new QCheckBox(tr("Send the alert to Telegram"), page);
    m_motionTelegram->setChecked(AppSettings::motionTelegramAlert());
    form->addRow(QString(), m_motionTelegram);

    auto *clipRow = new QHBoxLayout;
    m_motionClip = new QCheckBox(tr("Attach a video clip of"), page);
    m_motionClip->setChecked(AppSettings::motionTelegramClip());
    m_clipSeconds = new QSpinBox(page);
    m_clipSeconds->setRange(3, 60);
    m_clipSeconds->setSuffix(tr(" s"));
    m_clipSeconds->setValue(AppSettings::motionClipSeconds());
    clipRow->addWidget(m_motionClip);
    clipRow->addWidget(m_clipSeconds);
    clipRow->addStretch(1);
    form->addRow(QString(), clipRow);
    connect(m_motionTelegram, &QCheckBox::toggled, m_motionClip, &QWidget::setEnabled);
    connect(m_motionClip, &QCheckBox::toggled, m_clipSeconds, &QWidget::setEnabled);
    m_motionClip->setEnabled(m_motionTelegram->isChecked());
    m_clipSeconds->setEnabled(m_motionClip->isChecked() && m_motionClip->isEnabled());

    m_modelPath = new DFileChooserEdit(page);
    m_modelPath->setFileMode(QFileDialog::ExistingFile);
    m_modelPath->setNameFilters({tr("Models (*.onnx)")});
    m_modelPath->setText(AppSettings::visionModelPath());
    m_modelPath->setMinimumWidth(340);
    form->addRow(tr("Recognition model:"), m_modelPath);

    m_visionStatus = new QLabel(page);
    form->addRow(QString(), m_visionStatus);
    connect(VisionService::instance(), &VisionService::statusChanged,
            this, &PreferencesDialog::refreshVision);
    refreshVision();
}

void PreferencesDialog::buildTelegramTab(QWidget *page)
{
    QFormLayout *form = pageForm(page);

    m_tgEnabled = new QCheckBox(tr("Control the app from Telegram"), page);
    m_tgEnabled->setChecked(AppSettings::telegramEnabled());
    form->addRow(QString(), m_tgEnabled);

    auto *tokenRow = new QHBoxLayout;
    m_tgToken = new DPasswordEdit(page);
    m_tgToken->setPlaceholderText(tr("Bot token from @BotFather (123456789:AA…)"));
    m_tgToken->setText(AppSettings::telegramToken());
    m_tgConnect = new QPushButton(tr("Connect"), page);
    tokenRow->addWidget(m_tgToken, 1);
    tokenRow->addWidget(m_tgConnect);
    form->addRow(tr("Bot token:"), tokenRow);

    // Sin ajuste de línea: dentro de DDialog las etiquetas que se parten no
    // calculan bien su alto y se cortan. Los textos llevan sus propios saltos.
    m_tgStatus = new QLabel(page);
    form->addRow(tr("Status:"), m_tgStatus);

    m_tgPair = new QLabel(page);
    m_tgPair->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(QString(), m_tgPair);

    auto *usersRow = new QHBoxLayout;
    m_tgUsers = new QLabel(page);
    m_tgRevoke = new QPushButton(tr("Remove access"), page);
    usersRow->addWidget(m_tgUsers, 1);
    usersRow->addWidget(m_tgRevoke);
    form->addRow(tr("Authorized:"), usersRow);

    auto *tgHelp = new QLabel(tr("1. In Telegram, open @BotFather, send /newbot and follow the steps.\n"
                                 "2. Paste the token it gives you here and press Connect.\n"
                                 "3. Send your bot the /vincular command shown above.\n"
                                 "Only linked accounts can use it."), page);
    tgHelp->setEnabled(false);
    form->addRow(QString(), tgHelp);

    connect(m_tgConnect, &QPushButton::clicked, this, [this] {
        m_tgEnabled->setChecked(true);
        applyTelegram();
    });
    connect(m_tgRevoke, &QPushButton::clicked, this, [this] {
        AppSettings::setTelegramUsers({});
        refreshTelegram();
    });
    if (m_bot) {
        connect(m_bot, &TelegramBot::statusChanged, this, &PreferencesDialog::refreshTelegram);
        connect(m_bot, &TelegramBot::userPaired, this, &PreferencesDialog::refreshTelegram);
    }
    refreshTelegram();
}

void PreferencesDialog::save()
{
    // Valida que las carpetas existan o se puedan crear y escribir.
    for (DFileChooserEdit *edit : {m_snapshots, m_recordings}) {
        const QString dir = edit->text().trimmed();
        edit->setAlert(false);
        if (dir.isEmpty())
            continue; // vacío = carpeta por defecto
        QDir().mkpath(dir);
        const QFileInfo info(dir);
        if (!info.isDir() || !info.isWritable()) {
            edit->setAlert(true);
            edit->showAlertMessage(tr("This folder cannot be used: it does not exist "
                                      "or you cannot write to it"));
            return;
        }
    }

    AppSettings::setSnapshotsDir(m_snapshots->text());
    AppSettings::setRecordingsDir(m_recordings->text());
    AppSettings::setHardwareDecoding(m_hwDecoding->isChecked());
    AppSettings::setRunInBackground(m_background->isChecked());
    AppSettings::setStartMinimized(m_startMinimized->isChecked());
    AppSettings::setMotionAlertMode(AppSettings::MotionAlert(m_motionMode->currentData().toInt()));
    AppSettings::setMotionAlertIntervalSecs(m_motionInterval->value());
    AppSettings::setMotionTelegramAlert(m_motionTelegram->isChecked());
    AppSettings::setMotionTelegramClip(m_motionClip->isChecked());
    AppSettings::setMotionClipSeconds(m_clipSeconds->value());
    if (m_modelPath->text().trimmed() != AppSettings::visionModelPath()) {
        AppSettings::setVisionModelPath(m_modelPath->text());
        VisionService::instance()->setModelPath(AppSettings::visionModelPath());
    }
    applyTelegram();

    if (m_hwDecoding->isChecked() != m_initialHw && parentWidget())
        DMessageManager::instance()->sendMessage(
            parentWidget()->window(), svgIcon(u":/icons/ipsecuritycamera.svg"_s),
            tr("The decoding change will apply the next time the app starts"));
    accept();
}

void PreferencesDialog::applyTelegram()
{
    AppSettings::setTelegramEnabled(m_tgEnabled->isChecked());
    AppSettings::setTelegramToken(m_tgToken->text());
    if (m_bot)
        m_bot->reload();
    refreshTelegram();
}

void PreferencesDialog::refreshTelegram()
{
    m_tgStatus->setText(m_bot ? m_bot->statusText() : QString());

    const bool connected = m_bot && m_bot->isRunning() && !m_bot->botUsername().isEmpty();
    m_tgPair->setVisible(connected);
    if (connected)
        m_tgPair->setText(tr("To link your Telegram account, send this to @%1:<br><b>/vincular %2</b>")
                              .arg(m_bot->botUsername(), m_bot->pairingCode()));

    const auto users = AppSettings::telegramUsers();
    QStringList names;
    for (const auto &u : users)
        names << (u.name.isEmpty() ? QString::number(u.id) : u.name);
    m_tgUsers->setText(names.isEmpty() ? tr("Nobody yet") : names.join(u", "_s));
    m_tgRevoke->setEnabled(!users.isEmpty());
    // El contenido puede haber crecido (p. ej. aparece el código): DDialog no
    // lo recalcula solo y apretaría las filas.
    if (!m_content)
        return; // todavía se está construyendo el diálogo
    m_content->setMinimumHeight(m_content->sizeHint().height());
    adjustSize();
}

void PreferencesDialog::refreshVision()
{
    m_visionStatus->setText(VisionService::instance()->statusText());
    const bool supported = VisionService::isSupported();
    m_modelPath->setEnabled(supported);
    if (!supported)
        m_motionMode->setToolTip(
            tr("Without ONNX Runtime the app warns about any movement, "
               "without telling people from animals."));
}

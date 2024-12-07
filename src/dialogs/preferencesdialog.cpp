#include "preferencesdialog.h"

#include "appsettings.h"
#include "telegram/telegrambot.h"
#include "widgets/svgicon.h"

#include <DFileChooserEdit>
#include <DPasswordEdit>
#include <DMessageManager>

#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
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

    auto *content = new QWidget(this);
    m_content = content;
    auto *form = new QFormLayout(content);
    form->setContentsMargins(0, 8, 0, 0);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

    m_snapshots = makeDirChooser(AppSettings::snapshotsDir(false), content);
    m_recordings = makeDirChooser(AppSettings::recordingsDir(false), content);
    form->addRow(tr("Snapshots folder:"), m_snapshots);
    form->addRow(tr("Recordings folder:"), m_recordings);

    m_initialHw = AppSettings::hardwareDecoding();
    m_hwDecoding = new QCheckBox(tr("Hardware video decoding"), content);
    m_hwDecoding->setChecked(m_initialHw);
    form->addRow(QString(), m_hwDecoding);

    auto *hint = new QLabel(tr("Turn it off if RTSP cameras show errors or a black image. "
                               "Applies after restarting the app."), content);
    hint->setWordWrap(true);
    hint->setEnabled(false); // texto atenuado
    form->addRow(QString(), hint);

    // --- Telegram ---
    auto *tgTitle = new QLabel(tr("Telegram"), content);
    QFont titleFont = tgTitle->font();
    titleFont.setWeight(QFont::DemiBold);
    tgTitle->setFont(titleFont);
    tgTitle->setContentsMargins(0, 12, 0, 0);
    form->addRow(tgTitle);

    m_tgEnabled = new QCheckBox(tr("Control the app from Telegram"), content);
    m_tgEnabled->setChecked(AppSettings::telegramEnabled());
    form->addRow(QString(), m_tgEnabled);

    auto *tokenRow = new QHBoxLayout;
    m_tgToken = new DPasswordEdit(content);
    m_tgToken->setPlaceholderText(tr("Bot token from @BotFather (123456789:AA…)"));
    m_tgToken->setText(AppSettings::telegramToken());
    m_tgConnect = new QPushButton(tr("Connect"), content);
    tokenRow->addWidget(m_tgToken, 1);
    tokenRow->addWidget(m_tgConnect);
    form->addRow(tr("Bot token:"), tokenRow);

    // Sin ajuste de línea: dentro de DDialog las etiquetas que se parten no
    // calculan bien su alto y se cortan. Los textos llevan sus propios saltos.
    m_tgStatus = new QLabel(content);
    form->addRow(tr("Status:"), m_tgStatus);

    m_tgPair = new QLabel(content);
    m_tgPair->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(QString(), m_tgPair);

    auto *usersRow = new QHBoxLayout;
    m_tgUsers = new QLabel(content);
    m_tgRevoke = new QPushButton(tr("Remove access"), content);
    usersRow->addWidget(m_tgUsers, 1);
    usersRow->addWidget(m_tgRevoke);
    form->addRow(tr("Authorized:"), usersRow);

    auto *tgHelp = new QLabel(tr("1. In Telegram, open @BotFather, send /newbot and follow the steps.\n"
                                 "2. Paste the token it gives you here and press Connect.\n"
                                 "3. Send your bot the /vincular command shown above.\n"
                                 "Only linked accounts can use it."), content);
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

    addContent(content);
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
    m_content->setMinimumHeight(m_content->sizeHint().height());
    adjustSize();
}

#pragma once

#include <DDialog>

DWIDGET_BEGIN_NAMESPACE
class DFileChooserEdit;
class DPasswordEdit;
DWIDGET_END_NAMESPACE

class QCheckBox;
class QLabel;
class QPushButton;
class TelegramBot;

/// Preferencias: carpetas de capturas y grabaciones, decodificación de vídeo
/// y bot de Telegram.
class PreferencesDialog : public Dtk::Widget::DDialog
{
    Q_OBJECT
public:
    explicit PreferencesDialog(TelegramBot *bot, QWidget *parent = nullptr);

private:
    void save();
    void applyTelegram();
    void refreshTelegram();

    Dtk::Widget::DFileChooserEdit *m_snapshots = nullptr;
    Dtk::Widget::DFileChooserEdit *m_recordings = nullptr;
    QCheckBox *m_hwDecoding = nullptr;
    bool m_initialHw = true;

    QWidget *m_content = nullptr;
    TelegramBot *m_bot = nullptr;
    QCheckBox *m_tgEnabled = nullptr;
    Dtk::Widget::DPasswordEdit *m_tgToken = nullptr;
    QPushButton *m_tgConnect = nullptr;
    QLabel *m_tgStatus = nullptr;
    QLabel *m_tgPair = nullptr;
    QLabel *m_tgUsers = nullptr;
    QPushButton *m_tgRevoke = nullptr;
};

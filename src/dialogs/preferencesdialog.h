#pragma once

#include <DDialog>

#include <QPointer>

DWIDGET_BEGIN_NAMESPACE
class DFileChooserEdit;
class DPasswordEdit;
DWIDGET_END_NAMESPACE

class QCheckBox;
class QComboBox;
class QSpinBox;
class QLabel;
class QPushButton;
class QFormLayout;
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
    void buildGeneralTab(QWidget *page);
    void buildMotionTab(QWidget *page);
    void buildTelegramTab(QWidget *page);
    static QFormLayout *pageForm(QWidget *page);
    void applyTelegram();
    void refreshVision();
    void refreshTelegram();

    Dtk::Widget::DFileChooserEdit *m_snapshots = nullptr;
    Dtk::Widget::DFileChooserEdit *m_recordings = nullptr;
    QCheckBox *m_hwDecoding = nullptr;
    QCheckBox *m_background = nullptr;
    QCheckBox *m_startMinimized = nullptr;
    QComboBox *m_motionMode = nullptr;
    QSpinBox *m_motionInterval = nullptr;
    QCheckBox *m_motionTelegram = nullptr;
    QCheckBox *m_motionClip = nullptr;
    QSpinBox *m_clipSeconds = nullptr;
    Dtk::Widget::DFileChooserEdit *m_modelPath = nullptr;
    QLabel *m_visionStatus = nullptr;
    bool m_initialHw = true;

    QWidget *m_content = nullptr;
    QPointer<TelegramBot> m_bot;  // puede desaparecer antes que el diálogo
    QCheckBox *m_tgEnabled = nullptr;
    Dtk::Widget::DPasswordEdit *m_tgToken = nullptr;
    QPushButton *m_tgConnect = nullptr;
    QLabel *m_tgStatus = nullptr;
    QLabel *m_tgPair = nullptr;
    QLabel *m_tgUsers = nullptr;
    QPushButton *m_tgRevoke = nullptr;
};

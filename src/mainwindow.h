#pragma once

#include <DMainWindow>

#include <QWindow>

QT_BEGIN_NAMESPACE
class QSystemTrayIcon;
QT_END_NAMESPACE

class VideoGrid;
class VideoTile;
class TelegramBot;
class QTimer;

DWIDGET_BEGIN_NAMESPACE
class DLabel;
DWIDGET_END_NAMESPACE

/// Ventana principal: barra de título DTK con menú y una rejilla de cámaras.
class MainWindow : public Dtk::Widget::DMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    /// Muestra la ventana y la trae al frente (bandeja, segunda instancia…).
    void showFromTray();
    /// Relee las preferencias de ventana (la llama el diálogo al guardar).
    void updateTray();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void setupTitlebar();
    void setupTray();
    void notify(const QString &text);
    void quitApp();
    /// Visible de verdad en pantalla, no sólo según Qt (ver showFromTray).
    bool isReallyVisible() const;
    /// Esconde la ventana dejando la app vigilando en la bandeja.
    void hideToTray();
    void warnBackgroundOnce();
    void openPreferences();
    void snapshotAll();
    void setRecordingAll(bool on);
    void removeAllCameras();
    static void openFolder(const QString &dir);
    void onMotionAlert(VideoTile *tile, const QString &what);
    void loadCameras();
    void saveCameras();

    VideoGrid *m_grid = nullptr;
    TelegramBot *m_telegram = nullptr;
    Dtk::Widget::DLabel *m_clock = nullptr;
    QTimer *m_clockTimer = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    bool m_quitting = false;
    bool m_warnedBackground = false;
    bool m_hiding = false;          ///< dentro de hideToTray()
};

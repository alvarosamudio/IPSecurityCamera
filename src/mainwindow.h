#pragma once

#include <DMainWindow>

class VideoGrid;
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

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void setupTitlebar();
    void loadCameras();
    void saveCameras();

    VideoGrid *m_grid = nullptr;
    TelegramBot *m_telegram = nullptr;
    Dtk::Widget::DLabel *m_clock = nullptr;
    QTimer *m_clockTimer = nullptr;
};

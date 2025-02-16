#pragma once

#include "camera/cameraconfig.h"
#include "onvif/onvifdiscovery.h"

#include <DDialog>
#include <QList>

QT_BEGIN_NAMESPACE
class QStackedWidget;
class QListWidget;
class QTabWidget;
class QCheckBox;
class QSlider;
class QLabel;
class QLabel;
QT_END_NAMESPACE

DWIDGET_BEGIN_NAMESPACE
class DLineEdit;
class DComboBox;
class DPasswordEdit;
class DSpinner;
class DSuggestButton;
DWIDGET_END_NAMESPACE

class OnvifClient;

/**
 * Diálogo para añadir o editar una cámara. Dos pestañas:
 *  - Manual: host, puerto, ruta, protocolo (MJPEG/RTSP) y credenciales.
 *  - Buscar (ONVIF): descubre cámaras en la red (o se indica su IP y puerto
 *    ONVIF a mano) y resuelve su RTSP.
 *
 * selectedCameras() devuelve una o varias cámaras (ONVIF puede dar varios
 * perfiles de la misma cámara).
 */
class CameraDialog : public Dtk::Widget::DDialog
{
    Q_OBJECT
public:
    explicit CameraDialog(QWidget *parent = nullptr);

    void setConfig(const CameraConfig &config);
    /// Abre el diálogo en la pestaña «Buscar (ONVIF)» y lanza la búsqueda.
    void showDiscoverTab();
    QList<CameraConfig> selectedCameras() const { return m_result; }

private:
    void buildManualTab(QWidget *page);
    void buildDiscoverTab(QWidget *page);
    bool validateManual();
    void startScan();
    void onDeviceFound(const OnvifDevice &device);
    void onDeviceSelected(int row);
    bool resolveOnvif();
    void setOnvifBusy(bool busy, const QString &message = {});
    QString onvifEndpoint() const;
    void accept();

    QStackedWidget *m_pages = nullptr;
    QTabWidget *m_tabs = nullptr;   // DTabWidget es un alias de QTabWidget

    // Manual
    Dtk::Widget::DComboBox *m_brand = nullptr;
    Dtk::Widget::DComboBox *m_protocol = nullptr;
    Dtk::Widget::DLineEdit *m_name = nullptr;
    Dtk::Widget::DLineEdit *m_host = nullptr;
    Dtk::Widget::DLineEdit *m_port = nullptr;
    Dtk::Widget::DLineEdit *m_path = nullptr;
    Dtk::Widget::DLineEdit *m_manualOnvifPort = nullptr;
    Dtk::Widget::DLineEdit *m_subStream = nullptr;
    QCheckBox *m_motion = nullptr;
    QSlider *m_sensitivity = nullptr;
    QLabel *m_sensitivityValue = nullptr;
    bool m_lowQualityInGrid = true; ///< se conserva al editar
    bool m_invertPtz = false;       ///< se conserva al editar
    Dtk::Widget::DLineEdit *m_user = nullptr;
    Dtk::Widget::DPasswordEdit *m_password = nullptr;

    // ONVIF
    OnvifDiscovery *m_discovery = nullptr;
    OnvifClient *m_onvif = nullptr;
    QListWidget *m_deviceList = nullptr;
    Dtk::Widget::DSpinner *m_spinner = nullptr;
    Dtk::Widget::DSuggestButton *m_scanBtn = nullptr;
    Dtk::Widget::DLineEdit *m_onvifHost = nullptr;
    Dtk::Widget::DLineEdit *m_onvifPort = nullptr;
    QLabel *m_onvifStatus = nullptr;
    Dtk::Widget::DLineEdit *m_onvifUser = nullptr;
    Dtk::Widget::DPasswordEdit *m_onvifPassword = nullptr;
    QList<OnvifDevice> m_devices;

    QList<CameraConfig> m_result;
    int m_tabIndex = 0;
    bool m_autoReconnect = true; ///< se conserva al editar (no tiene campo propio)
};

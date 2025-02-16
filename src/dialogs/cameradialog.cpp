#include "cameradialog.h"
#include "widgets/svgicon.h"

#include "onvif/onvifclient.h"

#include <DComboBox>
#include <DLineEdit>
#include <QListWidget>
#include <DPasswordEdit>
#include <DSpinner>
#include <DSuggestButton>
#include <DTabWidget>

#include <QFormLayout>
#include <iterator>
#include <QHBoxLayout>
#include <QCheckBox>
#include <QIntValidator>
#include <QSlider>
#include <QLabel>
#include <QAbstractButton>
#include <QUrl>
#include <QVBoxLayout>

DWIDGET_USE_NAMESPACE
using namespace Qt::StringLiterals;

namespace {
/// Rutas RTSP habituales por fabricante. Al elegir uno se rellenan los campos
/// (todos se pueden cambiar después).
struct BrandPreset
{
    const char *name;
    quint16 port;
    const char *path;      ///< alta calidad
    const char *subPath;   ///< baja calidad ("" = no tiene)
    const char *user;      ///< usuario de fábrica ("" = no se sugiere)
    quint16 onvifPort;     ///< 0 = sin ONVIF
};
const BrandPreset kBrandPresets[] = {
    {"AJCloud / NAV",     554,   "/live/ch0", "/live/ch1", "", 8899},
    {"XMeye (Xiongmai)",  554,   "/user=admin&password=&channel=1&stream=0.sdp?real_stream",
                                 "/user=admin&password=&channel=1&stream=1.sdp?real_stream", "admin", 8899},
    {"Zmodo",             10554, "/tcp/av0_0", "/tcp/av0_1", "admin", 0},
    {"Hikvision",         554,   "/Streaming/Channels/101", "/Streaming/Channels/102", "admin", 80},
    {"Dahua / Amcrest",   554,   "/cam/realmonitor?channel=1&subtype=0",
                                 "/cam/realmonitor?channel=1&subtype=1", "admin", 80},
    {"Reolink",           554,   "/h264Preview_01_main", "/h264Preview_01_sub", "admin", 8000},
};

constexpr quint16 kDefaultOnvifPort = 80; // estándar ONVIF; las XM usan 8899
const QString kDefaultOnvifPath = u"/onvif/device_service"_s;
}

CameraDialog::CameraDialog(QWidget *parent)
    : DDialog(parent)
{
    setWindowTitle(tr("Camera"));
    setFixedWidth(460);
    setIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s));

    auto *tabs = new DTabWidget(this);
    m_tabs = tabs;
    auto *manualPage = new QWidget(tabs);
    auto *discoverPage = new QWidget(tabs);
    buildManualTab(manualPage);
    buildDiscoverTab(discoverPage);
    tabs->addTab(manualPage, tr("Manual"));
    tabs->addTab(discoverPage, tr("Discover (ONVIF)"));
    connect(tabs, &DTabWidget::currentChanged, this,
            [this](int i) { m_tabIndex = i; });

    addContent(tabs);
    addSpacing(8);
    addButton(tr("Cancel"));
    addButton(tr("Add"), true, DDialog::ButtonRecommend);
    setOnButtonClickedClose(false);

    connect(this, &DDialog::buttonClicked, this, [this](int index, const QString &) {
        if (index == 1)
            accept();
        else
            reject();
    });
}

void CameraDialog::showDiscoverTab()
{
    m_tabs->setCurrentIndex(1);
    m_tabIndex = 1;
    startScan(); // una pulsación menos: ya está buscando al abrirse
}

void CameraDialog::buildManualTab(QWidget *page)
{
    auto *form = new QFormLayout(page);
    form->setContentsMargins(4, 8, 4, 4);

    m_brand = new DComboBox(page);
    m_brand->addItem(tr("Generic / other"), -1);
    for (int i = 0; i < int(std::size(kBrandPresets)); ++i)
        m_brand->addItem(QString::fromUtf8(kBrandPresets[i].name), i);

    m_protocol = new DComboBox(page);
    m_protocol->addItem(tr("MJPEG over HTTP"), int(CameraConfig::Protocol::Mjpeg));
    m_protocol->addItem(tr("RTSP (H.264/H.265)"), int(CameraConfig::Protocol::Rtsp));

    m_name = new DLineEdit(page);
    m_name->setPlaceholderText(tr("Optional"));
    m_host = new DLineEdit(page);
    m_host->setPlaceholderText(tr("IP or full URL (rtsp://user:pass@ip:554/path)"));
    // Al pegar una URL completa se rellenan el resto de campos.
    connect(m_host, &DLineEdit::editingFinished, this, [this] {
        const QString t = m_host->text().trimmed();
        if (!t.contains(u"://"_s))
            return;
        const CameraConfig c = CameraConfig::fromUrl(t);
        if (!c.isValid())
            return;
        m_protocol->setCurrentIndex(c.isRtsp() ? 1 : 0);
        m_host->setText(c.host);
        m_port->setText(QString::number(c.port));
        m_path->setText(c.path);
        if (!c.user.isEmpty()) {
            m_user->setText(c.user);
            m_password->setText(c.password);
        }
    });
    m_port = new DLineEdit(page);
    m_port->lineEdit()->setValidator(new QIntValidator(1, 65535, m_port));
    m_port->setText(u"8080"_s);
    m_path = new DLineEdit(page);
    m_path->setText(u"/"_s);
    m_user = new DLineEdit(page);
    m_user->setPlaceholderText(tr("Optional"));
    m_password = new DPasswordEdit(page);
    // Flujo secundario (baja calidad), opcional: ruta o URL RTSP completa.
    m_subStream = new DLineEdit(page);
    m_subStream->setPlaceholderText(tr("Optional: path or URL, e.g. /live/ch1"));
    // Opcional: permite reiniciar y poner en hora la cámara desde la ficha.
    m_manualOnvifPort = new DLineEdit(page);
    m_manualOnvifPort->lineEdit()->setValidator(new QIntValidator(1, 65535, m_manualOnvifPort));
    m_manualOnvifPort->setPlaceholderText(tr("Optional (XM/XMeye cameras: 8899)"));

    form->addRow(tr("Brand:"), m_brand);
    form->addRow(tr("Protocol:"), m_protocol);
    form->addRow(tr("Name:"), m_name);
    form->addRow(tr("Host / IP:"), m_host);
    form->addRow(tr("Port:"), m_port);
    form->addRow(tr("Path:"), m_path);
    form->addRow(tr("Low quality:"), m_subStream);
    form->addRow(tr("User:"), m_user);
    form->addRow(tr("Password:"), m_password);
    form->addRow(tr("ONVIF port:"), m_manualOnvifPort);

    // Detección de movimiento: el aviso y lo que se reconoce se configuran
    // para todas las cámaras en Preferencias.
    m_motion = new QCheckBox(tr("Detect movement in this camera"), page);
    form->addRow(QString(), m_motion);

    auto *sensitivityRow = new QHBoxLayout;
    m_sensitivity = new QSlider(Qt::Horizontal, page);
    m_sensitivity->setRange(1, 100);
    m_sensitivity->setValue(50);
    m_sensitivityValue = new QLabel(page);
    m_sensitivityValue->setMinimumWidth(96);
    sensitivityRow->addWidget(m_sensitivity, 1);
    sensitivityRow->addWidget(m_sensitivityValue);
    form->addRow(tr("Sensitivity:"), sensitivityRow);

    auto showSensitivity = [this](int v) {
        m_sensitivityValue->setText(v <= 33   ? tr("%1 · low").arg(v)
                                    : v <= 66 ? tr("%1 · medium").arg(v)
                                              : tr("%1 · high").arg(v));
    };
    connect(m_sensitivity, &QSlider::valueChanged, this, showSensitivity);
    showSensitivity(m_sensitivity->value());
    connect(m_motion, &QCheckBox::toggled, m_sensitivity, &QWidget::setEnabled);
    connect(m_motion, &QCheckBox::toggled, m_sensitivityValue, &QWidget::setEnabled);
    m_sensitivity->setEnabled(false);
    m_sensitivityValue->setEnabled(false);

    auto applyDefaults = [this](int) {
        const auto proto = CameraConfig::Protocol(m_protocol->currentData().toInt());
        const bool rtsp = proto == CameraConfig::Protocol::Rtsp;
        if (m_port->text() == u"8080"_s || m_port->text() == u"554"_s)
            m_port->setText(rtsp ? u"554"_s : u"8080"_s);
        if (m_path->text() == u"/"_s && rtsp)
            m_path->setText(u"/"_s);
    };
    connect(m_protocol, &DComboBox::currentIndexChanged, this, applyDefaults);

    connect(m_brand, &DComboBox::currentIndexChanged, this, [this](int) {
        const int i = m_brand->currentData().toInt();
        if (i < 0)
            return; // "Genérica": no se toca nada
        const BrandPreset &b = kBrandPresets[i];
        m_protocol->setCurrentIndex(1); // RTSP
        m_port->setText(QString::number(b.port));
        m_path->setText(QString::fromUtf8(b.path));
        m_subStream->setText(QString::fromUtf8(b.subPath));
        m_manualOnvifPort->setText(b.onvifPort ? QString::number(b.onvifPort) : QString());
        if (m_user->text().isEmpty())
            m_user->setText(QString::fromUtf8(b.user));
    });
}

void CameraDialog::buildDiscoverTab(QWidget *page)
{
    m_discovery = new OnvifDiscovery(this);
    m_onvif = new OnvifClient(this);

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 8, 4, 4);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    m_scanBtn = new DSuggestButton(tr("Scan network"), page);
    m_spinner = new DSpinner(page);
    m_spinner->setFixedSize(20, 20);
    m_spinner->hide();
    header->addWidget(m_scanBtn);
    header->addWidget(m_spinner);
    header->addStretch(1);
    layout->addLayout(header);

    m_deviceList = new QListWidget(page);
    m_deviceList->setMinimumHeight(140);
    layout->addWidget(m_deviceList);

    auto *credForm = new QFormLayout;
    m_onvifHost = new DLineEdit(page);
    m_onvifHost->setPlaceholderText(tr("IP of the camera (or pick one from the list)"));
    m_onvifPort = new DLineEdit(page);
    m_onvifPort->lineEdit()->setValidator(new QIntValidator(1, 65535, m_onvifPort));
    m_onvifPort->setText(QString::number(kDefaultOnvifPort));
    m_onvifPort->setPlaceholderText(tr("80 (XM/XMeye cameras: 8899)"));
    m_onvifUser = new DLineEdit(page);
    m_onvifUser->setText(u"admin"_s);
    m_onvifPassword = new DPasswordEdit(page);
    credForm->addRow(tr("Host / IP:"), m_onvifHost);
    credForm->addRow(tr("ONVIF port:"), m_onvifPort);
    credForm->addRow(tr("User:"), m_onvifUser);
    credForm->addRow(tr("Password:"), m_onvifPassword);
    layout->addLayout(credForm);

    m_onvifStatus = new QLabel(page);
    m_onvifStatus->setWordWrap(true);
    m_onvifStatus->hide();
    layout->addWidget(m_onvifStatus);

    connect(m_scanBtn, &DSuggestButton::clicked, this, &CameraDialog::startScan);
    connect(m_discovery, &OnvifDiscovery::deviceFound, this, &CameraDialog::onDeviceFound);
    connect(m_deviceList, &QListWidget::currentRowChanged, this, &CameraDialog::onDeviceSelected);
    connect(m_discovery, &OnvifDiscovery::finished, this, [this] {
        m_spinner->stop();
        m_spinner->hide();
        m_scanBtn->setEnabled(true);
        if (m_deviceList->count() == 0)
            m_deviceList->addItem(tr("No ONVIF cameras found"));
    });

    connect(m_onvif, &OnvifClient::streamsResolved, this,
            [this](const QList<CameraConfig> &streams) {
        setOnvifBusy(false);
        m_result = streams;
        DDialog::accept();
    });
    connect(m_onvif, &OnvifClient::failed, this, [this](const QString &error) {
        setOnvifBusy(false, error);
    });
}

void CameraDialog::setOnvifBusy(bool busy, const QString &message)
{
    m_scanBtn->setEnabled(!busy);
    getButton(1)->setEnabled(!busy);
    if (busy) {
        m_spinner->show();
        m_spinner->start();
    } else {
        m_spinner->stop();
        m_spinner->hide();
    }
    m_onvifStatus->setText(message);
    m_onvifStatus->setVisible(!message.isEmpty());
}

void CameraDialog::onDeviceSelected(int row)
{
    if (row < 0 || row >= m_devices.size())
        return;
    // Rellena IP y puerto con lo que anuncia la cámara; se pueden cambiar.
    const QUrl url(m_devices.at(row).endpoint);
    m_onvifHost->setText(url.host());
    m_onvifPort->setText(QString::number(url.port(kDefaultOnvifPort)));
}

QString CameraDialog::onvifEndpoint() const
{
    const QString host = m_onvifHost->text().trimmed();
    quint16 port = static_cast<quint16>(m_onvifPort->text().toUInt());
    if (port == 0)
        port = kDefaultOnvifPort;

    // Si es una cámara descubierta, se respeta su ruta (y esquema);
    // sólo se cambian la IP y el puerto por los del formulario.
    QUrl url;
    const int row = m_deviceList->currentRow();
    if (row >= 0 && row < m_devices.size())
        url = QUrl(m_devices.at(row).endpoint);
    if (!url.isValid() || url.host() != host) {
        url = QUrl();
        url.setScheme(u"http"_s);
        url.setPath(kDefaultOnvifPath);
    }
    url.setHost(host);
    url.setPort(port);
    return url.toString();
}

void CameraDialog::startScan()
{
    m_deviceList->clear();
    m_devices.clear();
    m_spinner->show();
    m_spinner->start();
    m_scanBtn->setEnabled(false);
    m_discovery->start(4000);
}

void CameraDialog::onDeviceFound(const OnvifDevice &device)
{
    m_devices.append(device);
    QString label = device.name.isEmpty() ? device.host() : device.name;
    if (!device.hardware.isEmpty())
        label += u" · "_s + device.hardware;
    label += u"  ("_s + device.host() + u')';
    m_deviceList->addItem(label);
    if (m_deviceList->currentRow() < 0)
        m_deviceList->setCurrentRow(0);
}

bool CameraDialog::resolveOnvif()
{
    m_onvifHost->setAlert(false);
    if (m_onvifHost->text().trimmed().isEmpty()) {
        m_onvifHost->setAlert(true);
        m_onvifHost->showAlertMessage(tr("Pick a camera from the list or enter its IP"));
        return false;
    }
    const QString endpoint = onvifEndpoint();
    setOnvifBusy(true, tr("Connecting to %1…").arg(endpoint));
    m_onvif->fetchStreams(endpoint, m_onvifUser->text().trimmed(), m_onvifPassword->text());
    return true;
}

bool CameraDialog::validateManual()
{
    m_host->setAlert(false);
    if (m_host->text().trimmed().isEmpty()) {
        m_host->setAlert(true);
        m_host->showAlertMessage(tr("Enter the host or IP address"));
        return false;
    }

    CameraConfig c;
    const QString hostText = m_host->text().trimmed();
    if (hostText.contains(u"://"_s)) {
        // URL completa pegada en el campo de host.
        c = CameraConfig::fromUrl(hostText);
        if (!c.isValid()) {
            m_host->setAlert(true);
            m_host->showAlertMessage(tr("Invalid URL"));
            return false;
        }
        if (c.user.isEmpty()) {
            c.user = m_user->text().trimmed();
            c.password = m_password->text();
        }
    } else {
        c.protocol = CameraConfig::Protocol(m_protocol->currentData().toInt());
        c.host = hostText;
        c.port = static_cast<quint16>(m_port->text().toUInt());
        if (c.port == 0)
            c.port = c.isRtsp() ? 554 : 8080;
        c.path = m_path->text().trimmed().isEmpty() ? u"/"_s : m_path->text().trimmed();
        c.user = m_user->text().trimmed();
        c.password = m_password->text();
    }
    c.name = m_name->text().trimmed();
    c.onvifPort = static_cast<quint16>(m_manualOnvifPort->text().toUInt());
    c.subStreamUrl = c.isRtsp() ? m_subStream->text().trimmed() : QString();
    c.lowQualityInGrid = m_lowQualityInGrid;
    c.invertPtz = m_invertPtz;
    c.motionDetection = m_motion->isChecked();
    c.motionSensitivity = m_sensitivity->value();
    c.autoReconnect = m_autoReconnect;
    m_result = {c};
    return true;
}

void CameraDialog::accept()
{
    if (m_tabIndex == 0) {
        if (validateManual())
            DDialog::accept();
    } else {
        resolveOnvif(); // acepta al resolver el stream
    }
}

void CameraDialog::setConfig(const CameraConfig &config)
{
    m_protocol->setCurrentIndex(config.isRtsp() ? 1 : 0);
    m_name->setText(config.name);
    m_host->setText(config.host);
    m_port->setText(QString::number(config.port));
    QString path = config.path;
    if (!config.streamUrl.trimmed().isEmpty()) {
        // Cámaras añadidas por ONVIF: la ruta real está en la URL del stream.
        const QUrl u(config.streamUrl.trimmed(), QUrl::TolerantMode);
        path = u.path(QUrl::FullyEncoded);
        if (u.hasQuery())
            path += u'?' + u.query(QUrl::FullyEncoded);
    }
    m_path->setText(path.isEmpty() ? u"/"_s : path);
    m_user->setText(config.user);
    m_password->setText(config.password);
    m_manualOnvifPort->setText(config.onvifPort ? QString::number(config.onvifPort) : QString());
    m_autoReconnect = config.autoReconnect;
    m_subStream->setText(config.subStreamUrl);
    m_lowQualityInGrid = config.lowQualityInGrid;
    m_invertPtz = config.invertPtz;
    m_motion->setChecked(config.motionDetection);
    m_sensitivity->setValue(config.motionSensitivity);
}

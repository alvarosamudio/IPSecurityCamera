#pragma once

#include <QList>
#include <QString>
#include <QUrl>

class QSettings;

/// Parámetros de conexión de una cámara IP que emite MJPEG por HTTP.
struct CameraConfig
{
    enum class Protocol { Mjpeg, Rtsp };

    QString name;
    QString host;
    quint16 port = 8080;
    QString path = QStringLiteral("/");
    QString user;
    QString password;
    Protocol protocol = Protocol::Mjpeg;
    QString streamUrl;   ///< URL completa (p. ej. rtsp://...) si se conoce
    /// Flujo secundario de baja calidad (sólo RTSP): URL completa o sólo la
    /// ruta (p. ej. "/live/ch1", con el mismo host y puerto). Vacío = no hay.
    QString subStreamUrl;
    bool lowQualityInGrid = true; ///< en la rejilla, ver el secundario si existe
    bool autoReconnect = true;
    quint16 onvifPort = 0; ///< puerto del servicio ONVIF; 0 = sin ONVIF
    /// Cámara montada al revés (imagen girada 180°): sus motores siguen sin
    /// girar, así que izquierda/derecha y arriba/abajo hay que invertirlos.
    bool invertPtz = false;
    bool motionDetection = false; ///< avisar cuando algo se mueva
    int motionSensitivity = 50;   ///< 1 (sólo cambios grandes) … 100

    bool isValid() const;
    QString displayName() const;   ///< name, o host:port si no hay nombre
    QUrl url() const;              ///< URL del stream (http:// o rtsp://)
    QUrl urlWithCredentials() const; ///< igual que url() pero con user:pass embebidos
    bool isRtsp() const { return protocol == Protocol::Rtsp; }
    bool hasSubStream() const { return isRtsp() && !subStreamUrl.trimmed().isEmpty(); }
    /// URL del flujo secundario con credenciales (vacía si no hay).
    QUrl subUrlWithCredentials() const;
    bool hasOnvif() const { return onvifPort != 0 && !host.trimmed().isEmpty(); }
    /// http://host:onvifPort/onvif/device_service, o vacío si no hay ONVIF.
    QString onvifEndpoint() const;

    /// Interpreta textos como "192.168.0.4:8080/video" o "http://host/path".
    static CameraConfig fromUrl(const QString &text);

    void save(QSettings &settings) const;
    static CameraConfig load(const QSettings &settings);

    static QList<CameraConfig> loadAll(QSettings &settings);
    static void saveAll(QSettings &settings, const QList<CameraConfig> &cameras);

    bool operator==(const CameraConfig &other) const = default;
};

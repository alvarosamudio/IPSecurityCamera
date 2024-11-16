#pragma once

#include <QHostAddress>
#include <QObject>
#include <QString>

class QUdpSocket;
class QTimer;

/// Un dispositivo ONVIF encontrado por WS-Discovery.
struct OnvifDevice
{
    QString endpoint;   ///< XAddr: http://host:puerto/onvif/device_service
    QString name;
    QString hardware;
    QHostAddress address;

    QString host() const;
    quint16 port() const;
};

/**
 * Descubre cámaras ONVIF enviando una sonda WS-Discovery por multicast
 * (UDP 239.255.255.250:3702) en todas las interfaces IPv4 activas.
 */
class OnvifDiscovery : public QObject
{
    Q_OBJECT
public:
    explicit OnvifDiscovery(QObject *parent = nullptr);
    ~OnvifDiscovery() override;

    void start(int durationMs = 4000);
    void stop();
    bool isRunning() const;

signals:
    void deviceFound(const OnvifDevice &device);
    void finished();

private:
    void sendProbe();
    void onDatagram();

    QList<QUdpSocket *> m_sockets;
    QTimer *m_timer = nullptr;
    QStringList m_seen;
};

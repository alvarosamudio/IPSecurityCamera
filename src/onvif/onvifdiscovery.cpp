#include "onvifdiscovery.h"

#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QTimer>
#include <QUdpSocket>
#include <QUrl>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace {
const QHostAddress kMulticast(u"239.255.255.250"_s);
constexpr quint16 kPort = 3702;

QString probeMessage()
{
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return uR"(<?xml version="1.0" encoding="UTF-8"?>)"
           uR"(<e:Envelope xmlns:e="http://www.w3.org/2003/05/soap-envelope")"
           uR"( xmlns:w="http://schemas.xmlsoap.org/ws/2004/08/addressing")"
           uR"( xmlns:d="http://schemas.xmlsoap.org/ws/2005/04/discovery")"
           uR"( xmlns:dn="http://www.onvif.org/ver10/network/wsdl">)"
           uR"(<e:Header><w:MessageID>uuid:%1</w:MessageID>)"
           uR"(<w:To e:mustUnderstand="true">urn:schemas-xmlsoap-org:ws:2005:04:discovery</w:To>)"
           uR"(<w:Action e:mustUnderstand="true">http://schemas.xmlsoap.org/ws/2005/04/discovery/Probe</w:Action>)"
           uR"(</e:Header><e:Body><d:Probe><d:Types>dn:NetworkVideoTransmitter</d:Types>)"
           uR"(</d:Probe></e:Body></e:Envelope>)"_s.arg(id);
}

QString extractScope(const QString &body, const QString &key)
{
    const QRegularExpression re(u"onvif://www\\.onvif\\.org/%1/([^\\s<]+)"_s.arg(key));
    const auto m = re.match(body);
    return m.hasMatch() ? QUrl::fromPercentEncoding(m.captured(1).toUtf8()) : QString();
}
} // namespace

QString OnvifDevice::host() const
{
    return QUrl(endpoint).host();
}

quint16 OnvifDevice::port() const
{
    const int p = QUrl(endpoint).port(80);
    return static_cast<quint16>(p);
}

OnvifDiscovery::OnvifDiscovery(QObject *parent)
    : QObject(parent)
{
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &OnvifDiscovery::stop);
}

OnvifDiscovery::~OnvifDiscovery()
{
    stop();
}

bool OnvifDiscovery::isRunning() const
{
    return m_timer->isActive();
}

void OnvifDiscovery::start(int durationMs)
{
    stop();
    m_seen.clear();

    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        if (!iface.flags().testFlag(QNetworkInterface::IsUp)
            || !iface.flags().testFlag(QNetworkInterface::IsRunning)
            || iface.flags().testFlag(QNetworkInterface::IsLoopBack))
            continue;

        for (const QNetworkAddressEntry &entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() != QAbstractSocket::IPv4Protocol)
                continue;

            auto *socket = new QUdpSocket(this);
            if (!socket->bind(addr, 0, QUdpSocket::ShareAddress)) {
                socket->deleteLater();
                continue;
            }
            socket->setMulticastInterface(iface);
            connect(socket, &QUdpSocket::readyRead, this, &OnvifDiscovery::onDatagram);
            m_sockets.append(socket);
        }
    }

    sendProbe();
    // Reenvía la sonda a la mitad del tiempo para captar respuestas perdidas.
    QTimer::singleShot(durationMs / 2, this, [this] {
        if (isRunning())
            sendProbe();
    });
    m_timer->start(durationMs);
}

void OnvifDiscovery::stop()
{
    const bool wasRunning = m_timer->isActive() || !m_sockets.isEmpty();
    m_timer->stop();
    qDeleteAll(m_sockets);
    m_sockets.clear();
    if (wasRunning)
        emit finished();
}

void OnvifDiscovery::sendProbe()
{
    const QByteArray msg = probeMessage().toUtf8();
    for (QUdpSocket *socket : std::as_const(m_sockets))
        socket->writeDatagram(msg, kMulticast, kPort);
}

void OnvifDiscovery::onDatagram()
{
    auto *socket = qobject_cast<QUdpSocket *>(sender());
    if (!socket)
        return;

    while (socket->hasPendingDatagrams()) {
        const QNetworkDatagram dg = socket->receiveDatagram();
        const QString body = QString::fromUtf8(dg.data());

        const QRegularExpression re(u"<[^>]*XAddrs[^>]*>([^<]+)<"_s);
        const auto m = re.match(body);
        if (!m.hasMatch())
            continue;

        const QString xaddr = m.captured(1).trimmed().split(u' ').first();
        if (xaddr.isEmpty() || m_seen.contains(xaddr))
            continue;
        m_seen.append(xaddr);

        OnvifDevice dev;
        dev.endpoint = xaddr;
        dev.address = dg.senderAddress();
        dev.name = extractScope(body, u"name"_s);
        dev.hardware = extractScope(body, u"hardware"_s);
        emit deviceFound(dev);
    }
}

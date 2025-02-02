#include "cameraconfig.h"

#include <QSettings>

using namespace Qt::StringLiterals;

namespace {
constexpr auto kGroup = "cameras";
}

bool CameraConfig::isValid() const
{
    return !host.trimmed().isEmpty() && port != 0;
}

QString CameraConfig::displayName() const
{
    if (!name.trimmed().isEmpty())
        return name.trimmed();
    return u"%1:%2"_s.arg(host).arg(port);
}

QUrl CameraConfig::url() const
{
    // Si hay una URL de stream explícita (ONVIF/RTSP), se usa tal cual.
    if (!streamUrl.trimmed().isEmpty()) {
        QUrl u(streamUrl.trimmed(), QUrl::TolerantMode);
        u.setUserInfo(QString());
        return u;
    }

    QUrl u;
    u.setScheme(protocol == Protocol::Rtsp ? u"rtsp"_s : u"http"_s);
    u.setHost(host.trimmed());
    u.setPort(port);
    QString p = path.trimmed();
    if (p.isEmpty() || !p.startsWith(u'/'))
        p.prepend(u'/');
    // La ruta puede incluir una consulta (?action=stream).
    const qsizetype q = p.indexOf(u'?');
    if (q >= 0) {
        u.setPath(p.left(q));
        u.setQuery(p.mid(q + 1));
    } else {
        u.setPath(p);
    }
    return u;
}

QUrl CameraConfig::subUrlWithCredentials() const
{
    if (!hasSubStream())
        return {};
    const QString sub = subStreamUrl.trimmed();
    CameraConfig other = *this;
    other.subStreamUrl.clear();
    if (sub.contains(u"://"_s)) {
        other.streamUrl = sub;            // URL completa (p. ej. de ONVIF)
    } else {
        other.streamUrl.clear();          // sólo la ruta: mismo host y puerto
        other.path = sub;
    }
    return other.urlWithCredentials();
}

QString CameraConfig::onvifEndpoint() const
{
    if (!hasOnvif())
        return QString();
    QUrl u;
    u.setScheme(u"http"_s);
    u.setHost(host.trimmed());
    u.setPort(onvifPort);
    u.setPath(u"/onvif/device_service"_s);
    return u.toString();
}

QUrl CameraConfig::urlWithCredentials() const
{
    QUrl u = url();
    if (!user.isEmpty()) {
        u.setUserName(user);
        if (!password.isEmpty())
            u.setPassword(password);
    }
    return u;
}

CameraConfig CameraConfig::fromUrl(const QString &text)
{
    QString t = text.trimmed();
    if (!t.contains(u"://"_s))
        t.prepend(u"http://"_s);

    const QUrl u(t, QUrl::TolerantMode);
    CameraConfig c;
    if (!u.isValid())
        return c;
    const bool rtsp = u.scheme().compare(u"rtsp"_s, Qt::CaseInsensitive) == 0;
    c.protocol = rtsp ? Protocol::Rtsp : Protocol::Mjpeg;
    c.host = u.host();
    c.port = static_cast<quint16>(u.port(rtsp ? 554 : 80));
    c.path = u.path().isEmpty() ? u"/"_s : u.path();
    if (u.hasQuery())
        c.path += u'?' + u.query();
    c.user = u.userName();
    c.password = u.password();
    return c;
}

void CameraConfig::save(QSettings &s) const
{
    s.setValue(u"name"_s, name);
    s.setValue(u"host"_s, host);
    s.setValue(u"port"_s, port);
    s.setValue(u"path"_s, path);
    s.setValue(u"protocol"_s, int(protocol));
    s.setValue(u"streamUrl"_s, streamUrl);
    s.setValue(u"user"_s, user);
    s.setValue(u"password"_s, password);
    s.setValue(u"autoReconnect"_s, autoReconnect);
    s.setValue(u"onvifPort"_s, onvifPort);
    s.setValue(u"subStreamUrl"_s, subStreamUrl);
    s.setValue(u"lowQualityInGrid"_s, lowQualityInGrid);
    s.setValue(u"invertPtz"_s, invertPtz);
    s.setValue(u"motionDetection"_s, motionDetection);
    s.setValue(u"motionSensitivity"_s, motionSensitivity);
}

CameraConfig CameraConfig::load(const QSettings &s)
{
    CameraConfig c;
    c.name = s.value(u"name"_s).toString();
    c.host = s.value(u"host"_s).toString();
    c.port = static_cast<quint16>(s.value(u"port"_s, 8080).toUInt());
    c.path = s.value(u"path"_s, u"/"_s).toString();
    c.protocol = static_cast<Protocol>(s.value(u"protocol"_s, 0).toInt());
    c.streamUrl = s.value(u"streamUrl"_s).toString();
    c.user = s.value(u"user"_s).toString();
    c.password = s.value(u"password"_s).toString();
    c.autoReconnect = s.value(u"autoReconnect"_s, true).toBool();
    c.onvifPort = static_cast<quint16>(s.value(u"onvifPort"_s, 0).toUInt());
    c.subStreamUrl = s.value(u"subStreamUrl"_s).toString();
    c.lowQualityInGrid = s.value(u"lowQualityInGrid"_s, true).toBool();
    c.invertPtz = s.value(u"invertPtz"_s, false).toBool();
    c.motionDetection = s.value(u"motionDetection"_s, false).toBool();
    c.motionSensitivity = s.value(u"motionSensitivity"_s, 50).toInt();
    return c;
}

QList<CameraConfig> CameraConfig::loadAll(QSettings &s)
{
    QList<CameraConfig> list;
    const int n = s.beginReadArray(QLatin1StringView(kGroup));
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        CameraConfig c = load(s);
        if (c.isValid())
            list.append(c);
    }
    s.endArray();
    return list;
}

void CameraConfig::saveAll(QSettings &s, const QList<CameraConfig> &cameras)
{
    s.remove(QLatin1StringView(kGroup));
    s.beginWriteArray(QLatin1StringView(kGroup), int(cameras.size()));
    for (int i = 0; i < cameras.size(); ++i) {
        s.setArrayIndex(i);
        cameras.at(i).save(s);
    }
    s.endArray();
}

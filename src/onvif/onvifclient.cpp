#include "onvifclient.h"

#include <QCryptographicHash>
#include <QLocale>
#include <QTcpSocket>
#include <QTimer>
#include <QRegularExpression>
#include <QTimeZone>
#include <QUrl>
#include <QUuid>

#include <algorithm>
#include <cstdlib>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

constexpr int kRequestTimeoutMs = 6000;
/// Diferencias menores se ignoran (latencia de red, redondeo a segundos).
constexpr qint64 kClockToleranceSecs = 2;

const QString kDeviceNs = u"http://www.onvif.org/ver10/device/wsdl"_s;
const QString kMediaNs = u"http://www.onvif.org/ver10/media/wsdl"_s;

QString soapEnvelope(const QString &action, const QString &to,
                     const QString &security, const QString &inner)
{
    // WS-Addressing: muchas cámaras (XM sobre todo) lo esperan aunque el
    // WSDL de ONVIF no lo exija. Sin mustUnderstand, para no obligar a nadie.
    const QString addressing =
        uR"(<wsa:Action>%1</wsa:Action>)"
        uR"(<wsa:MessageID>urn:uuid:%2</wsa:MessageID>)"
        uR"(<wsa:To>%3</wsa:To>)"_s
            .arg(action.toHtmlEscaped(),
                 QUuid::createUuid().toString(QUuid::WithoutBraces),
                 to.toHtmlEscaped());

    return uR"(<?xml version="1.0" encoding="UTF-8"?>)"
           uR"(<s:Envelope xmlns:s="http://www.w3.org/2003/05/soap-envelope")"
           uR"( xmlns:wsa="http://www.w3.org/2005/08/addressing">)"
           u"<s:Header>%1%2</s:Header><s:Body>%3</s:Body></s:Envelope>"_s
               .arg(addressing, security, inner);
}

QString tag(const QString &xml, const QString &name)
{
    // Acepta cualquier prefijo de espacio de nombres (tt:, trt:, sin prefijo...).
    const QRegularExpression re(
        u"<(?:\\w+:)?%1(?:\\s[^>]*)?>([^<]*)</(?:\\w+:)?%1>"_s.arg(name));
    const auto m = re.match(xml);
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

QString tag(const QByteArray &xml, const QString &name)
{
    return tag(QString::fromUtf8(xml), name);
}

QString xmlUnescape(QString s)
{
    s.replace(u"&lt;"_s, u"<"_s).replace(u"&gt;"_s, u">"_s)
     .replace(u"&quot;"_s, u"\""_s).replace(u"&apos;"_s, u"'"_s);
    return s.replace(u"&amp;"_s, u"&"_s); // el último, para no desescapar dos veces
}

/// Texto del error de una respuesta SOAP Fault, o vacío si no es un Fault.
QString faultText(const QByteArray &xml)
{
    if (!xml.contains(":Fault>") && !xml.contains("<Fault>"))
        return QString();
    const QString text = tag(xml, u"Text"_s);
    return text.isEmpty() ? QStringLiteral("SOAP Fault") : text;
}

/// Contenido del primer elemento `name` (con hijos), sin las etiquetas.
QString section(const QString &xml, const QString &name)
{
    const QRegularExpression re(
        u"<(?:\\w+:)?%1(?:\\s[^>]*)?>(.*?)</(?:\\w+:)?%1>"_s.arg(name),
        QRegularExpression::DotMatchesEverythingOption);
    const auto m = re.match(xml);
    return m.hasMatch() ? m.captured(1) : QString();
}

} // namespace

OnvifClient::OnvifClient(QObject *parent)
    : QObject(parent)
{
}

QDateTime OnvifClient::parseSystemDateTime(const QByteArray &xml)
{
    const QString utc = section(QString::fromUtf8(xml), u"UTCDateTime"_s);
    if (utc.isEmpty())
        return {};
    const QString date = section(utc, u"Date"_s);
    const QString time = section(utc, u"Time"_s);

    bool ok = true;
    auto num = [&ok](const QString &xmlPart, const QString &name) {
        bool partOk = false;
        const int v = tag(xmlPart, name).toInt(&partOk);
        ok = ok && partOk;
        return v;
    };
    const QDate d(num(date, u"Year"_s), num(date, u"Month"_s), num(date, u"Day"_s));
    const QTime t(num(time, u"Hour"_s), num(time, u"Minute"_s), num(time, u"Second"_s));
    if (!ok || !d.isValid() || !t.isValid())
        return {};
    return QDateTime(d, t, QTimeZone::UTC);
}

QString OnvifClient::securityHeader() const
{
    if (m_user.isEmpty())
        return QString();

    const QByteArray nonce = QUuid::createUuid().toRfc4122();
    // Se firma con la hora de la cámara: si su reloj va desfasado respecto al
    // del PC, un Created "del futuro" o caducado haría fallar la autenticación.
    const QByteArray created = QDateTime::currentDateTimeUtc()
                                   .addSecs(m_clockOffsetSecs)
                                   .toString(Qt::ISODate)
                                   .toUtf8();

    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(nonce);
    hash.addData(created);
    hash.addData(m_password.toUtf8());
    const QByteArray digest = hash.result().toBase64();

    return uR"(<Security xmlns="http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-secext-1.0.xsd">)"
           u"<UsernameToken><Username>%1</Username>"
           uR"(<Password Type="http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-username-token-profile-1.0#PasswordDigest">%2</Password>)"
           uR"(<Nonce EncodingType="http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-soap-message-security-1.0#Base64Binary">%3</Nonce>)"
           uR"(<Created xmlns="http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd">%4</Created>)"
           u"</UsernameToken></Security>"_s
        .arg(m_user.toHtmlEscaped(), QString::fromUtf8(digest),
             QString::fromUtf8(nonce.toBase64()), QString::fromUtf8(created));
}

bool OnvifClient::parseHttpResponse(const QByteArray &raw, int *status, QByteArray *body)
{
    const qsizetype headerEnd = raw.indexOf("\r\n\r\n");
    if (headerEnd < 0 || !raw.startsWith("HTTP/"))
        return false;
    const QList<QByteArray> lines = raw.left(headerEnd).split('\n');
    const QList<QByteArray> statusLine = lines.first().trimmed().split(' ');
    bool ok = false;
    *status = statusLine.size() >= 2 ? statusLine.at(1).toInt(&ok) : 0;
    if (!ok)
        return false;

    bool chunked = false;
    qsizetype contentLength = -1;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const qsizetype colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        const QByteArray name = line.left(colon).trimmed().toLower();
        const QByteArray value = line.mid(colon + 1).trimmed();
        if (name == "transfer-encoding" && value.toLower().contains("chunked"))
            chunked = true;
        else if (name == "content-length")
            contentLength = value.toLongLong();
    }

    QByteArray data = raw.mid(headerEnd + 4);
    if (chunked) {
        QByteArray decoded;
        qsizetype pos = 0;
        while (pos < data.size()) {
            const qsizetype eol = data.indexOf("\r\n", pos);
            if (eol < 0)
                break;
            const qsizetype size = data.mid(pos, eol - pos).split(';').first().trimmed().toLongLong(&ok, 16);
            if (!ok || size == 0)
                break;
            decoded += data.mid(eol + 2, size);
            pos = eol + 2 + size + 2; // datos + CRLF
        }
        data = decoded;
    } else if (contentLength >= 0 && contentLength < data.size()) {
        data.truncate(contentLength);
    }
    *body = data;
    return true;
}

void OnvifClient::sendRequest(const QString &endpoint, const QString &action,
                              const QString &body, bool authenticate,
                              std::function<void(const QByteArray &)> onOk)
{
    const quint64 generation = m_generation;
    call(endpoint, action, body, authenticate,
         [this, onOk, generation](const QByteArray &data, const QString &error) {
        if (generation != m_generation || m_failed)
            return; // respuesta de una búsqueda anterior o ya fallida
        if (!error.isEmpty())
            fail(error);
        else
            onOk(data);
    });
}

void OnvifClient::call(const QString &endpoint, const QString &action,
                       const QString &body, bool authenticate,
                       std::function<void(const QByteArray &data, const QString &error)> done)
{
    // HTTP escrito a mano sobre QTcpSocket, en vez de QNetworkAccessManager.
    // Motivo: Qt 6.7+ envía los nombres de cabecera en minúsculas
    // ("content-length:"), y el servidor ONVIF de algunas cámaras (AJCloud,
    // XM...) sólo reconoce "Content-Length:": se queda esperando un cuerpo que
    // nunca termina y el servicio ONVIF entero se cuelga hasta reiniciar la
    // cámara. Aquí la petición sale exactamente como la mandan curl o Python:
    // una conexión por petición, cabeceras clásicas y todo en un único envío.
    const QUrl url(endpoint);
    const QString host = url.host();
    const quint16 port = static_cast<quint16>(url.port(80));
    QByteArray path = url.path(QUrl::FullyEncoded).toUtf8();
    if (path.isEmpty())
        path = "/";
    if (url.hasQuery())
        path += '?' + url.query(QUrl::FullyEncoded).toUtf8();

    const QByteArray payload = soapEnvelope(action, endpoint,
                                            authenticate ? securityHeader() : QString(),
                                            body).toUtf8();
    QByteArray request;
    request += "POST " + path + " HTTP/1.1\r\n";
    request += "Host: " + host.toUtf8() + (port != 80 ? ':' + QByteArray::number(port) : QByteArray()) + "\r\n";
    // SOAP 1.2 indica la acción también en el Content-Type.
    request += "Content-Type: application/soap+xml; charset=utf-8; action=\"" + action.toUtf8() + "\"\r\n";
    request += "Content-Length: " + QByteArray::number(payload.size()) + "\r\n";
    request += "Accept-Encoding: identity\r\n";
    request += "Connection: close\r\n\r\n";
    request += payload;

    auto *socket = new QTcpSocket(this);
    auto *timer = new QTimer(socket);
    timer->setSingleShot(true);
    auto buffer = std::make_shared<QByteArray>();
    auto finished = std::make_shared<bool>(false);

    // Se llama una sola vez: al cerrar la cámara la conexión, al vencer el
    // tiempo o ante un error de red.
    auto finish = [this, socket, buffer, finished, done](const QString &netError) {
        if (*finished)
            return;
        *finished = true;
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();

        int status = 0;
        QByteArray data;
        const bool parsed = parseHttpResponse(*buffer, &status, &data);
        if (!parsed || (status / 100 != 2 && !data.contains("Envelope"))) {
            if (!netError.isEmpty())
                done({}, netError);
            else if (!parsed)
                done({}, tr("The camera did not respond. Its ONVIF service may be "
                            "stuck; restarting the camera usually fixes it."));
            else
                done({}, status == 401 ? tr("Incorrect user or password")
                                       : tr("The camera answered with HTTP error %1").arg(status));
            return;
        }
        if (data.contains("NotAuthorized")) {
            done({}, tr("Incorrect user or password"));
            return;
        }
        done(data, {});
    };

    connect(socket, &QTcpSocket::connected, socket, [socket, request, timer] {
        socket->write(request);
        timer->start(kRequestTimeoutMs); // tiempo para responder, ya conectado
    });
    connect(socket, &QTcpSocket::readyRead, socket, [socket, buffer] {
        *buffer += socket->readAll();
    });
    connect(socket, &QTcpSocket::disconnected, this, [socket, buffer, finish] {
        *buffer += socket->readAll();
        finish({});
    });
    connect(socket, &QTcpSocket::errorOccurred, this,
            [socket, buffer, finish](QAbstractSocket::SocketError err) {
        if (err == QAbstractSocket::RemoteHostClosedError) {
            *buffer += socket->readAll();
            finish({}); // cierre normal tras "Connection: close"
        } else {
            finish(socket->errorString());
        }
    });
    connect(timer, &QTimer::timeout, this, [buffer, finish] {
        // Si ya llegó la respuesta completa pero la cámara no cerró, vale.
        int status = 0;
        QByteArray data;
        if (parseHttpResponse(*buffer, &status, &data) && data.contains("Envelope>"))
            finish({});
        else
            finish(tr("The camera did not respond. Its ONVIF service may be "
                      "stuck; restarting the camera usually fixes it."));
    });

    timer->start(kRequestTimeoutMs); // tiempo para conectar
    socket->connectToHost(host, port);
}

void OnvifClient::setCredentials(const QString &user, const QString &password)
{
    m_user = user;
    m_password = password;
}

void OnvifClient::measureClock(const QString &deviceEndpoint, std::function<void()> done)
{
    call(deviceEndpoint, kDeviceNs + u"/GetSystemDateAndTime"_s,
         u"<GetSystemDateAndTime xmlns=\"%1\"/>"_s.arg(kDeviceNs), /*authenticate=*/false,
         [this, done](const QByteArray &data, const QString &) {
        const QDateTime camera = parseSystemDateTime(data);
        if (camera.isValid()) {
            const qint64 diff = QDateTime::currentDateTimeUtc().secsTo(camera);
            m_clockOffsetSecs = std::abs(diff) > kClockToleranceSecs ? diff : 0;
        }
        done();
    });
}

QStringList OnvifClient::profilesByResolution(const QByteArray &getProfilesXml)
{
    const QString text = QString::fromUtf8(getProfilesXml);
    static const QRegularExpression profileTag(
        uR"re(<(?:\w+:)?Profiles\b[^>]*\btoken="([^"]+)")re"_s);
    QList<QRegularExpressionMatch> matches;
    for (auto it = profileTag.globalMatch(text); it.hasNext();)
        matches << it.next();

    struct Profile { QString token; qint64 pixels; };
    QList<Profile> profiles;
    for (qsizetype i = 0; i < matches.size(); ++i) {
        const QString token = matches.at(i).captured(1);
        if (std::any_of(profiles.cbegin(), profiles.cend(),
                        [&](const Profile &p) { return p.token == token; }))
            continue;
        const qsizetype from = matches.at(i).capturedEnd();
        const qsizetype to = i + 1 < matches.size() ? matches.at(i + 1).capturedStart()
                                                    : text.size();
        const QString encoder = section(text.mid(from, to - from), u"VideoEncoderConfiguration"_s);
        const QString resolution = section(encoder, u"Resolution"_s);
        const qint64 pixels = qint64(tag(resolution, u"Width"_s).toInt())
                              * tag(resolution, u"Height"_s).toInt();
        profiles.append({token, pixels});
    }
    // Mayor resolución primero; a igualdad, el orden de la cámara.
    std::stable_sort(profiles.begin(), profiles.end(),
                     [](const Profile &a, const Profile &b) { return a.pixels > b.pixels; });
    QStringList tokens;
    for (const Profile &p : profiles)
        tokens << p.token;
    return tokens;
}

QString OnvifClient::faultMessage(const QByteArray &xml)
{
    return faultText(xml);
}

void OnvifClient::fail(const QString &error)
{
    if (m_failed)
        return;
    m_failed = true;
    emit failed(error);
}

void OnvifClient::fetchStreams(const QString &deviceEndpoint,
                               const QString &user, const QString &password)
{
    start(Task::Streams, deviceEndpoint, user, password);
}

void OnvifClient::syncTime(const QString &deviceEndpoint,
                           const QString &user, const QString &password)
{
    start(Task::SyncTime, deviceEndpoint, user, password);
}

void OnvifClient::reboot(const QString &deviceEndpoint,
                         const QString &user, const QString &password)
{
    start(Task::Reboot, deviceEndpoint, user, password);
}

void OnvifClient::start(Task task, const QString &deviceEndpoint,
                        const QString &user, const QString &password)
{
    ++m_generation;
    m_task = task;
    m_cameraUsesNtp = false;
    m_daylightSavings = false;
    m_endpoint = deviceEndpoint;
    m_mediaEndpoint = deviceEndpoint; // la mayoría comparten endpoint
    m_user = user;
    m_password = password;
    m_clockOffsetSecs = 0;
    m_tokens.clear();
    m_tokenIndex = 0;
    m_result.clear();
    m_failed = false;
    requestSystemTime();
}

void OnvifClient::requestSystemTime()
{
    // Sin autenticar: ONVIF exige que esta operación sea pública. Si la
    // cámara la rechaza (Fault), se sigue sin ajustar el reloj.
    sendRequest(m_endpoint, kDeviceNs + u"/GetSystemDateAndTime"_s,
                u"<GetSystemDateAndTime xmlns=\"%1\"/>"_s.arg(kDeviceNs),
                /*authenticate=*/false,
                [this](const QByteArray &data) {
        const QDateTime camera = parseSystemDateTime(data);
        qint64 diff = 0;
        if (camera.isValid()) {
            diff = QDateTime::currentDateTimeUtc().secsTo(camera);
            m_clockOffsetSecs = std::abs(diff) > kClockToleranceSecs ? diff : 0;
        }
        m_cameraUsesNtp = tag(data, u"DateTimeType"_s).compare(u"NTP"_s, Qt::CaseInsensitive) == 0;
        m_daylightSavings = tag(data, u"DaylightSavings"_s) == u"true"_s;

        switch (m_task) {
        case Task::Streams:
            requestProfiles();
            break;
        case Task::Reboot:
            requestReboot();
            break;
        case Task::SyncTime:
            if (m_cameraUsesNtp) {
                // Ponerla en "Manual" desactivaría su NTP: mejor no tocarla.
                emit actionFinished(
                    camera.isValid()
                        ? tr("The camera sets its clock via NTP, so it was not changed "
                             "(difference with this PC: %1).").arg(formatDuration(diff))
                        : tr("The camera sets its clock via NTP, so it was not changed."));
            } else {
                requestSetTime();
            }
            break;
        }
    });
}

QString OnvifClient::formatDuration(qint64 secs)
{
    secs = std::abs(secs);
    if (secs < 90)
        return tr("%1 s").arg(secs);
    if (secs < 90 * 60)
        return tr("%1 min").arg((secs + 30) / 60);
    if (secs < 48 * 3600)
        return tr("%1 h").arg(QLocale().toString(secs / 3600.0, 'f', secs % 3600 < 180 ? 0 : 1));
    return tr("%1 days").arg((secs + 43200) / 86400);
}

void OnvifClient::requestSetTime()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString schema = u"http://www.onvif.org/ver10/schema"_s;
    // Sin TimeZone: la cámara conserva su zona horaria.
    const QString body =
        u"<SetSystemDateAndTime xmlns=\"%1\">"
        u"<DateTimeType>Manual</DateTimeType>"
        u"<DaylightSavings>%2</DaylightSavings>"
        u"<UTCDateTime>"
        u"<Date xmlns=\"%3\"><Year>%4</Year><Month>%5</Month><Day>%6</Day></Date>"
        u"<Time xmlns=\"%3\"><Hour>%7</Hour><Minute>%8</Minute><Second>%9</Second></Time>"
        u"</UTCDateTime></SetSystemDateAndTime>"_s
            .arg(kDeviceNs, m_daylightSavings ? u"true"_s : u"false"_s, schema)
            .arg(now.date().year()).arg(now.date().month()).arg(now.date().day())
            .arg(now.time().hour()).arg(now.time().minute()).arg(now.time().second());

    const qint64 offset = m_clockOffsetSecs;
    sendRequest(m_endpoint, kDeviceNs + u"/SetSystemDateAndTime"_s, body,
                /*authenticate=*/true,
                [this, offset](const QByteArray &data) {
        if (const QString fault = faultText(data); !fault.isEmpty()) {
            fail(tr("The camera rejected the new time: %1").arg(fault));
            return;
        }
        m_clockOffsetSecs = 0;
        emit actionFinished(offset == 0
            ? tr("Camera clock set (it was already correct)")
            : tr("Camera clock set (it was %1 off)").arg(formatDuration(offset)));
    });
}

void OnvifClient::requestReboot()
{
    sendRequest(m_endpoint, kDeviceNs + u"/SystemReboot"_s,
                u"<SystemReboot xmlns=\"%1\"/>"_s.arg(kDeviceNs),
                /*authenticate=*/true,
                [this](const QByteArray &data) {
        if (const QString fault = faultText(data); !fault.isEmpty()) {
            fail(tr("The camera refused to restart: %1").arg(fault));
            return;
        }
        emit actionFinished(tr("The camera is restarting; the video will come back in a minute or two"));
    });
}

void OnvifClient::requestProfiles()
{
    sendRequest(m_mediaEndpoint, kMediaNs + u"/GetProfiles"_s,
                u"<GetProfiles xmlns=\"%1\"/>"_s.arg(kMediaNs),
                /*authenticate=*/true,
                [this](const QByteArray &data) {
        const QStringList tokens = profilesByResolution(data);
        if (tokens.isEmpty()) {
            fail(tr("The device did not return any media profiles"));
            return;
        }
        m_tokens = tokens;
        m_tokenIndex = 0;
        requestNextStreamUri();
    });
}

void OnvifClient::requestNextStreamUri()
{
    if (m_tokenIndex >= m_tokens.size()) {
        if (m_result.isEmpty()) {
            fail(tr("No RTSP stream URLs could be obtained"));
            return;
        }
        // Una sola cámara: el perfil de más resolución es el principal (alta
        // calidad) y el de menos, el secundario (baja calidad).
        CameraConfig camera = m_result.first();
        const QString lowest = m_result.last().streamUrl;
        if (m_result.size() > 1 && lowest != camera.streamUrl)
            camera.subStreamUrl = lowest;
        emit streamsResolved({camera});
        return;
    }

    const int index = m_tokenIndex++;
    const QString token = m_tokens.at(index);
    const QString body =
        u"<GetStreamUri xmlns=\"%1\">"
        uR"(<StreamSetup><Stream xmlns="http://www.onvif.org/ver10/schema">RTP-Unicast</Stream>)"
        uR"(<Transport xmlns="http://www.onvif.org/ver10/schema"><Protocol>RTSP</Protocol></Transport>)"
        u"</StreamSetup><ProfileToken>%2</ProfileToken></GetStreamUri>"_s
            .arg(kMediaNs, token.toHtmlEscaped());

    // De una en una: la siguiente sólo cuando llega la respuesta de ésta.
    sendRequest(m_mediaEndpoint, kMediaNs + u"/GetStreamUri"_s, body,
                /*authenticate=*/true,
                [this](const QByteArray &data) {
        const QString uri = xmlUnescape(tag(data, u"Uri"_s));
        if (!uri.isEmpty()) {
            const QUrl url(uri);
            CameraConfig c;
            c.protocol = CameraConfig::Protocol::Rtsp;
            c.streamUrl = uri;
            c.user = m_user;
            c.password = m_password;
            c.name = QUrl(m_endpoint).host();
            c.host = url.host();
            c.port = static_cast<quint16>(url.port(554));
            // Para poder reiniciar / poner en hora la cámara más adelante.
            if (QUrl(m_endpoint).host() == c.host)
                c.onvifPort = static_cast<quint16>(QUrl(m_endpoint).port(80));
            m_result.append(c);
        }
        requestNextStreamUri();
    });
}

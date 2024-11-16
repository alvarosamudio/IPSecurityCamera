#include "onvif/onvifclient.h"

#include <QTest>
#include <QTimeZone>

using namespace Qt::StringLiterals;

class TestOnvifClient : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { QLocale::setDefault(QLocale::c()); }

    void parsesUtcAndIgnoresLocal()
    {
        // Respuesta real (abreviada) de una cámara XM: LocalDateTime va antes
        // y no debe confundirse con la UTC.
        const QByteArray xml =
            "<s:Envelope><s:Body><tds:GetSystemDateAndTimeResponse><tds:SystemDateAndTime>"
            "<tt:DateTimeType>NTP</tt:DateTimeType>"
            "<tt:LocalDateTime><tt:Time><tt:Hour>22</tt:Hour><tt:Minute>5</tt:Minute>"
            "<tt:Second>1</tt:Second></tt:Time><tt:Date><tt:Year>2026</tt:Year>"
            "<tt:Month>11</tt:Month><tt:Day>18</tt:Day></tt:Date></tt:LocalDateTime>"
            "<tt:UTCDateTime><tt:Time><tt:Hour>3</tt:Hour><tt:Minute>5</tt:Minute>"
            "<tt:Second>1</tt:Second></tt:Time><tt:Date><tt:Year>2026</tt:Year>"
            "<tt:Month>11</tt:Month><tt:Day>19</tt:Day></tt:Date></tt:UTCDateTime>"
            "</tds:SystemDateAndTime></tds:GetSystemDateAndTimeResponse></s:Body></s:Envelope>";
        QCOMPARE(OnvifClient::parseSystemDateTime(xml),
                 QDateTime(QDate(2026, 11, 19), QTime(3, 5, 1), QTimeZone::UTC));
    }

    void rejectsMissingOrBroken()
    {
        QVERIFY(!OnvifClient::parseSystemDateTime("<s:Fault/>").isValid());
        QVERIFY(!OnvifClient::parseSystemDateTime(
                     "<UTCDateTime><Time><Hour>x</Hour></Time></UTCDateTime>").isValid());
    }

    void parsesHttpWithContentLength()
    {
        int status = 0;
        QByteArray body;
        QVERIFY(OnvifClient::parseHttpResponse(
            "HTTP/1.1 200 OK\r\nContent-Type: application/soap+xml\r\n"
            "Content-Length: 5\r\nConnection: close\r\n\r\nhello+basura",
            &status, &body));
        QCOMPARE(status, 200);
        QCOMPARE(body, QByteArray("hello"));
    }

    void parsesChunkedHttp()
    {
        int status = 0;
        QByteArray body;
        QVERIFY(OnvifClient::parseHttpResponse(
            "HTTP/1.1 500 Internal\r\ntransfer-encoding: chunked\r\n\r\n"
            "4\r\n<Env\r\n6\r\nelope>\r\n0\r\n\r\n",
            &status, &body));
        QCOMPARE(status, 500);
        QCOMPARE(body, QByteArray("<Envelope>"));
    }

    void rejectsIncompleteHttp()
    {
        int status = 0;
        QByteArray body;
        QVERIFY(!OnvifClient::parseHttpResponse("", &status, &body));
        QVERIFY(!OnvifClient::parseHttpResponse("HTTP/1.1 200 OK\r\nContent-Le", &status, &body));
    }

    void sortsProfilesByResolution()
    {
        // Como la .8: el perfil 1 es 2304x1296 y el 2 es 640x360, pero aquí
        // vienen al revés para comprobar que se ordenan por resolución.
        const QByteArray xml =
            "<trt:Profiles token=\"low\"><tt:VideoEncoderConfiguration token=\"e2\">"
            "<tt:Encoding>H264</tt:Encoding><tt:Resolution><tt:Width>640</tt:Width>"
            "<tt:Height>360</tt:Height></tt:Resolution></tt:VideoEncoderConfiguration>"
            "</trt:Profiles>"
            "<trt:Profiles fixed=\"true\" token=\"high\"><tt:VideoEncoderConfiguration token=\"e1\">"
            "<tt:Resolution><tt:Width>2304</tt:Width><tt:Height>1296</tt:Height></tt:Resolution>"
            "</tt:VideoEncoderConfiguration></trt:Profiles>"
            "<trt:Profiles token=\"unknown\"></trt:Profiles>";
        QCOMPARE(OnvifClient::profilesByResolution(xml),
                 QStringList({u"high"_s, u"low"_s, u"unknown"_s}));
    }

    void formatsDurations()
    {
        QCOMPARE(OnvifClient::formatDuration(-12), u"12 s"_s);
        QCOMPARE(OnvifClient::formatDuration(300), u"5 min"_s);
        QCOMPARE(OnvifClient::formatDuration(-10800), u"3 h"_s);
        QCOMPARE(OnvifClient::formatDuration(5400), u"1.5 h"_s);
        QCOMPARE(OnvifClient::formatDuration(3 * 86400), u"3 days"_s);
    }
};

QTEST_GUILESS_MAIN(TestOnvifClient)
#include "tst_onvifclient.moc"

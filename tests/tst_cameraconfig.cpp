#include "camera/cameraconfig.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TstCameraConfig : public QObject
{
    Q_OBJECT
private slots:
    void fromUrlHttp()
    {
        const auto c = CameraConfig::fromUrl(u"192.168.0.4:8080/video?x=1"_s);
        QCOMPARE(c.host, u"192.168.0.4"_s);
        QCOMPARE(c.port, quint16(8080));
        QCOMPARE(c.path, u"/video?x=1"_s);
        QVERIFY(!c.isRtsp());
        QCOMPARE(c.url().toString(), u"http://192.168.0.4:8080/video?x=1"_s);
    }

    void fromUrlRtsp()
    {
        const auto c = CameraConfig::fromUrl(u"rtsp://admin:pw@10.0.0.2/stream1"_s);
        QVERIFY(c.isRtsp());
        QCOMPARE(c.port, quint16(554));
        QCOMPARE(c.user, u"admin"_s);
        QCOMPARE(c.urlWithCredentials().toString(), u"rtsp://admin:pw@10.0.0.2:554/stream1"_s);
        QVERIFY(!c.url().toString().contains(u"pw"_s));
    }

    void streamUrlWins()
    {
        CameraConfig c;
        c.host = u"h"_s;
        c.protocol = CameraConfig::Protocol::Rtsp;
        c.streamUrl = u"rtsp://u:p@cam:554/onvif1"_s;
        QCOMPARE(c.url().toString(), u"rtsp://cam:554/onvif1"_s);
    }

    void roundTrip()
    {
        QTemporaryDir dir;
        QSettings s(dir.filePath(u"t.ini"_s), QSettings::IniFormat);
        CameraConfig a;
        a.name = u"Puerta"_s; a.host = u"1.2.3.4"_s; a.port = 81;
        CameraConfig b = CameraConfig::fromUrl(u"rtsp://5.6.7.8/live"_s);
        b.streamUrl = u"rtsp://5.6.7.8/live"_s;
        b.subStreamUrl = u"/live/ch1"_s;
        b.lowQualityInGrid = false;
        b.onvifPort = 8899;
        b.invertPtz = true;
        CameraConfig::saveAll(s, {a, b});
        const auto back = CameraConfig::loadAll(s);
        QCOMPARE(back.size(), 2);
        QVERIFY(back.at(0) == a);
        QVERIFY(back.at(1) == b);
    }

    void subStreamFromPath()
    {
        // Sólo la ruta: mismo host, puerto y credenciales que el principal.
        CameraConfig c = CameraConfig::fromUrl(u"rtsp://u:p@192.168.100.8:554/live/ch0"_s);
        c.subStreamUrl = u"/live/ch1"_s;
        QVERIFY(c.hasSubStream());
        QCOMPARE(c.subUrlWithCredentials(), QUrl(u"rtsp://u:p@192.168.100.8:554/live/ch1"_s));
        // La principal no cambia.
        QCOMPARE(c.urlWithCredentials(), QUrl(u"rtsp://u:p@192.168.100.8:554/live/ch0"_s));
    }

    void subStreamFullUrl()
    {
        // URL completa (como la da ONVIF, con su consulta).
        CameraConfig c = CameraConfig::fromUrl(u"rtsp://192.168.100.8:554/live/ch0"_s);
        c.user = u"u"_s; c.password = u"p"_s;
        c.subStreamUrl = u"rtsp://192.168.100.8:554/live/ch1?token=abc"_s;
        QCOMPARE(c.subUrlWithCredentials(),
                 QUrl(u"rtsp://u:p@192.168.100.8:554/live/ch1?token=abc"_s));
    }

    void noSubStreamForMjpeg()
    {
        CameraConfig c = CameraConfig::fromUrl(u"http://1.2.3.4:8080/video"_s);
        c.subStreamUrl = u"/low"_s;
        QVERIFY(!c.hasSubStream());
        QVERIFY(c.subUrlWithCredentials().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstCameraConfig)
#include "tst_cameraconfig.moc"

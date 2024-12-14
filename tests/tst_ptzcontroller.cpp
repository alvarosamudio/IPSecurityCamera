#include "onvif/ptzcontroller.h"

#include <QTest>

class TestPtzController : public QObject
{
    Q_OBJECT
private slots:
    void picksProfileWithPtz()
    {
        // El primer perfil no tiene PTZ; el segundo sí.
        const QByteArray xml =
            "<trt:GetProfilesResponse>"
            "<trt:Profiles fixed=\"true\" token=\"Profile_token1\"><tt:Name>main</tt:Name>"
            "<tt:VideoEncoderConfiguration token=\"enc1\"/></trt:Profiles>"
            "<trt:Profiles token=\"Profile_token2\"><tt:Name>sub</tt:Name>"
            "<tt:PTZConfiguration token=\"ptz\"><tt:NodeToken>n</tt:NodeToken></tt:PTZConfiguration>"
            "</trt:Profiles></trt:GetProfilesResponse>";
        QCOMPARE(PtzController::ptzProfileToken(xml), QStringLiteral("Profile_token2"));
    }

    void emptyWithoutPtz()
    {
        QVERIFY(PtzController::ptzProfileToken(
                    "<trt:Profiles token=\"a\"><tt:Name>x</tt:Name></trt:Profiles>").isEmpty());
        QVERIFY(PtzController::ptzProfileToken("").isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPtzController)
#include "tst_ptzcontroller.moc"

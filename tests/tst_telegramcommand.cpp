#include "telegram/telegramcommand.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestTelegramCommand : public QObject
{
    Q_OBJECT
private slots:
    void parsesNameAndArgs()
    {
        const auto c = TelegramCommand::parse(u"/foto 2"_s);
        QCOMPARE(c.name, u"foto"_s);
        QCOMPARE(c.args, QStringList{u"2"_s});
    }
    void accentsCaseAndAliases()
    {
        QCOMPARE(TelegramCommand::parse(u"/Cámaras"_s).name, u"camaras"_s);
        QCOMPARE(TelegramCommand::parse(u"/photo"_s).name, u"foto"_s);
        QCOMPARE(TelegramCommand::parse(u"  /GRABAR   1  "_s).args, QStringList{u"1"_s});
    }
    void botSuffix()
    {
        QCOMPARE(TelegramCommand::parse(u"/foto@MiCamBot 1"_s, u"micambot"_s).name, u"foto"_s);
        QVERIFY(!TelegramCommand::parse(u"/foto@OtroBot"_s, u"MiCamBot"_s).isValid());
    }
    void notACommand()
    {
        QVERIFY(!TelegramCommand::parse(u"hola"_s).isValid());
        QVERIFY(!TelegramCommand::parse(u""_s).isValid());
    }
};

QTEST_GUILESS_MAIN(TestTelegramCommand)
#include "tst_telegramcommand.moc"

#include "camera/resolution.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestResolution : public QObject
{
    Q_OBJECT
private slots:
    void names_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<QString>("name");
        QTest::newRow("flujo secundario") << QSize(640, 360) << u"SD"_s;
        QTest::newRow("PAL") << QSize(704, 576) << u"SD"_s;
        QTest::newRow("720p") << QSize(1280, 720) << u"HD"_s;
        QTest::newRow("1080p") << QSize(1920, 1080) << u"Full HD"_s;
        QTest::newRow("3 MP (la .8)") << QSize(2304, 1296) << u"Full HD"_s;
        QTest::newRow("1440p") << QSize(2560, 1440) << u"2K"_s;
        QTest::newRow("4 MP") << QSize(2688, 1520) << u"2K"_s;
        QTest::newRow("2160p") << QSize(3840, 2160) << u"4K"_s;
        QTest::newRow("8K") << QSize(7680, 4320) << u"8K"_s;
    }
    void names()
    {
        QFETCH(QSize, size);
        QFETCH(QString, name);
        QCOMPARE(resolutionName(size), name);
    }

    void emptyHasNoName()
    {
        QVERIFY(resolutionName({}).isEmpty());
        QVERIFY(resolutionDescription({}).isEmpty());
        QCOMPARE(megapixels({}), 0.0);
    }

    void describesAndCounts()
    {
        QCOMPARE(resolutionDescription({2304, 1296}), u"Full HD · 2304×1296"_s);
        QCOMPARE(qRound(megapixels({2304, 1296}) * 10) / 10.0, 3.0);
    }
};

QTEST_GUILESS_MAIN(TestResolution)
#include "tst_resolution.moc"

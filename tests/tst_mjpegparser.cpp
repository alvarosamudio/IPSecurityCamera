#include "camera/mjpegparser.h"

#include <QBuffer>
#include <QImage>
#include <QTest>

class TstMjpegParser : public QObject
{
    Q_OBJECT

    static QByteArray jpeg(int w, int h, QColor color)
    {
        QImage img(w, h, QImage::Format_RGB32);
        img.fill(color);
        QByteArray bytes;
        QBuffer buf(&bytes);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "JPEG");
        return bytes;
    }

    static QByteArray part(const QByteArray &jpg, bool withLength)
    {
        QByteArray p = "--boundary\r\nContent-Type: image/jpeg\r\n";
        if (withLength)
            p += "Content-Length: " + QByteArray::number(jpg.size()) + "\r\n";
        return p + "\r\n" + jpg + "\r\n";
    }

private slots:
    void multipartWithContentLength()
    {
        const QByteArray a = jpeg(32, 24, Qt::red), b = jpeg(16, 16, Qt::blue);
        MjpegParser p;
        const auto frames = p.feed("HTTP/1.0 200 OK\r\nContent-Type: multipart/x-mixed-replace;boundary=boundary\r\n\r\n"
                                   + part(a, true) + part(b, true));
        QCOMPARE(frames.size(), 2);
        QCOMPARE(frames.at(0), a);
        QCOMPARE(frames.at(1), b);
    }

    void multipartWithoutContentLength()
    {
        const QByteArray a = jpeg(32, 24, Qt::green);
        MjpegParser p;
        const auto frames = p.feed(part(a, false) + part(a, false));
        QCOMPARE(frames.size(), 2);
        QVERIFY(!QImage::fromData(frames.at(0), "JPEG").isNull());
    }

    void splitAcrossReads()
    {
        const QByteArray a = jpeg(64, 48, Qt::yellow);
        const QByteArray stream = part(a, true) + part(a, true);
        MjpegParser p;
        QList<QByteArray> frames;
        for (qsizetype i = 0; i < stream.size(); i += 7)
            frames += p.feed(stream.mid(i, 7));
        // Comparar la lista entera en vez de un índice suelto: comprueba de
        // paso que los dos fotogramas salieron completos e iguales.
        QCOMPARE(frames, QList<QByteArray>({a, a}));
    }

    void garbageIsBounded()
    {
        MjpegParser p;
        p.feed(QByteArray(100000, 'x'));
        QVERIFY(p.buffered() <= 4096);
    }
};

QTEST_GUILESS_MAIN(TstMjpegParser)
#include "tst_mjpegparser.moc"

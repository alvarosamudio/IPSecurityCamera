#include "camera/motiondetector.h"

#include <QPainter>
#include <QTest>

namespace {
/// Escena de prueba: fondo liso y, opcionalmente, un objeto claro.
QImage scene(int background, QRect object = {})
{
    QImage img(320, 240, QImage::Format_RGB32);
    img.fill(QColor(background, background, background));
    if (!object.isNull()) {
        QPainter p(&img);
        p.fillRect(object, QColor(245, 245, 245));
    }
    return img;
}
} // namespace

class TestMotionDetector : public QObject
{
    Q_OBJECT
private slots:
    void quietSceneHasNoMotion()
    {
        MotionDetector d(50);
        const QImage still = scene(100);
        QVERIFY(!d.feed(still, 0));
        for (qint64 t = 300; t <= 3000; t += 300)
            QVERIFY(!d.feed(still, t));
    }

    void movingObjectStartsAndStops()
    {
        MotionDetector d(50);
        QVERIFY(!d.feed(scene(100), 0));                              // referencia
        QVERIFY(!d.feed(scene(100, {10, 80, 60, 60}), 300));          // 1er cambio: aún no
        QVERIFY(d.feed(scene(100, {90, 80, 60, 60}), 600));           // 2º seguido: movimiento

        // El objeto se queda quieto: sigue activo hasta pasar el cooldown.
        const QImage parked = scene(100, {90, 80, 60, 60});
        QVERIFY(d.feed(parked, 900));
        QVERIFY(d.feed(parked, 3000));
        QVERIFY(!d.feed(parked, 6000));
    }

    void lightSwitchIsNotMotion()
    {
        MotionDetector d(50);
        d.feed(scene(60), 0);
        // Toda la imagen se aclara de golpe (luz encendida o paso a infrarrojos).
        QVERIFY(!d.feed(scene(170), 300));
        QVERIFY(!d.feed(scene(170), 600));
    }

    void onlyAnalysesOncePerInterval()
    {
        MotionDetector d(50);
        d.setIntervalMs(300);
        QVERIFY(d.wantsFrame(0));
        d.feed(scene(100), 0);
        QVERIFY(!d.wantsFrame(100));   // demasiado pronto
        QVERIFY(d.wantsFrame(400));

        // Un fotograma dentro del intervalo no cambia nada aunque traiga cambio.
        d.feed(scene(100, {10, 80, 60, 60}), 100);
        QCOMPARE(d.lastChangeFraction(), 0.0);
    }

    void sensitivityOrdersThresholds()
    {
        QVERIFY(MotionDetector::areaThresholdFor(1) > MotionDetector::areaThresholdFor(50));
        QVERIFY(MotionDetector::areaThresholdFor(50) > MotionDetector::areaThresholdFor(100));

        // Un objeto pequeño (~1 % de la imagen) pasa con sensibilidad alta
        // y no con sensibilidad baja.
        const QImage empty = scene(100);
        const QImage small = scene(100, {150, 110, 32, 24});
        MotionDetector low(1), high(100);
        low.feed(empty, 0);  high.feed(empty, 0);
        low.feed(small, 300); high.feed(small, 300);
        low.feed(empty, 600); high.feed(empty, 600);
        QVERIFY(!low.isActive());
        QVERIFY(high.isActive());
    }

    void resetForgetsEverything()
    {
        MotionDetector d(50);
        d.feed(scene(100), 0);
        d.feed(scene(100, {10, 80, 60, 60}), 300);
        d.feed(scene(100, {90, 80, 60, 60}), 600);
        QVERIFY(d.isActive());
        d.reset();
        QVERIFY(!d.isActive());
        QVERIFY(d.wantsFrame(610));
    }
};

QTEST_GUILESS_MAIN(TestMotionDetector)
#include "tst_motiondetector.moc"

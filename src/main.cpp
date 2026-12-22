#include "appsettings.h"
#include "mainwindow.h"
#include "widgets/svgicon.h"

#include <DApplication>
#include <DWidgetUtil>

#include <QLibraryInfo>
#include <QLocale>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSettings>
#include <QTranslator>

DWIDGET_USE_NAMESPACE
using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    // La decodificación por hardware se decide antes de cargar el backend
    // FFmpeg de Qt Multimedia, que lee esta variable una sola vez. Si el
    // usuario ya la definió en el entorno, se respeta.
    {
        QSettings settings(u"alvarosamudio"_s, QStringLiteral(APP_ID));
        const bool hw = settings.value(u"video/hardwareDecoding"_s, true).toBool();
        if (!hw && !qEnvironmentVariableIsSet("QT_FFMPEG_DECODING_HW_DEVICE_TYPES"))
            // Un tipo inexistente deja la lista vacía => sólo software.
            // (Una cadena vacía no sirve: Qt la trata como "sin definir".)
            qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "none");
    }

    DApplication app(argc, argv);
    app.setOrganizationName(u"alvarosamudio"_s);
    app.setApplicationName(QStringLiteral(APP_ID));
    app.setApplicationHomePage(QStringLiteral(APP_HOMEPAGE));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setProductIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s));
    app.setWindowIcon(svgIcon(u":/icons/ipsecuritycamera.svg"_s));

    // Traducciones de DTK (los menús "Tema", "Acerca de" y "Salir" los pone
    // la propia biblioteca).
    app.loadTranslator();

    // Traducciones embebidas por qt_add_translations en :/i18n
    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral(APP_ID), u"_"_s, u":/i18n"_s))
        app.installTranslator(&translator);
    // Textos propios de Qt (errores de red como «Conexión rehusada», etc.).
    QTranslator qtTranslator;
    if (qtTranslator.load(QLocale(), u"qt"_s, u"_"_s,
                          QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qtTranslator);

    // --- Diálogo "Acerca de" (lo monta DTK con estos datos) ---
    app.setProductName(QObject::tr("IP Security Camera"));
    app.setApplicationDisplayName(QObject::tr("IP Security Camera"));
    // El texto no puede ser mucho más largo: el diálogo de DTK lo recorta.
    app.setApplicationDescription(QObject::tr(
        "Viewer for IP security cameras.\n\n"
        "Several cameras at once, with recording and snapshots. MJPEG over HTTP "
        "and RTSP (H.264/H.265), ONVIF discovery, PTZ control and motion alerts "
        "that tell people from animals.\n\n"
        "Built with Qt and DTK. Recording and snapshots use ffmpeg."));
    // DTK la muestra en su propio apartado del diálogo.
    app.setApplicationLicense(u"GPL-3.0-or-later"_s);
    // Sin esto DTK ofrece su propia página de agradecimientos, ajena a la app.
    app.setApplicationAcknowledgementVisible(false);

    // Una sola copia por usuario. Se hace con un socket local propio en vez
    // de DApplication::setSingleInstance porque su aviso newInstanceStarted
    // no llega de forma fiable, y aquí hace falta para recuperar la ventana
    // cuando la app está en segundo plano.
    const QString instanceKey =
        QStringLiteral(APP_ID "-") + qEnvironmentVariable("USER", u"user"_s);
    {
        QLocalSocket probe;
        probe.connectToServer(instanceKey);
        if (probe.waitForConnected(500)) {
            // Ya hay una copia abierta: se le pide que se muestre y salimos.
            probe.write("show");
            probe.waitForBytesWritten(500);
            return 0;
        }
    }
    // Si la copia anterior se cerró de golpe, el socket queda huérfano.
    QLocalServer::removeServer(instanceKey);
    QLocalServer instanceServer;
    instanceServer.listen(instanceKey);

    MainWindow window;
    if (!AppSettings::startMinimized()) {
        window.show();
        Dtk::Widget::moveToCenter(&window);
    }
    // Si se lanza una segunda copia, se muestra la que ya estaba abierta.
    QObject::connect(&instanceServer, &QLocalServer::newConnection, &window, [&] {
        while (QLocalSocket *client = instanceServer.nextPendingConnection()) {
            client->deleteLater();
            window.showFromTray();
        }
    });

    return app.exec();
}

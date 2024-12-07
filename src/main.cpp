#include "mainwindow.h"
#include "widgets/svgicon.h"

#include <DApplication>
#include <DWidgetUtil>

#include <QLibraryInfo>
#include <QLocale>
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

    // Traducciones embebidas por qt_add_translations en :/i18n
    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral(APP_ID), u"_"_s, u":/i18n"_s))
        app.installTranslator(&translator);
    // Textos propios de Qt (errores de red como «Conexión rehusada», etc.).
    QTranslator qtTranslator;
    if (qtTranslator.load(QLocale(), u"qt"_s, u"_"_s,
                          QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qtTranslator);

    app.setProductName(QObject::tr("IP Security Camera"));
    app.setApplicationDisplayName(QObject::tr("IP Security Camera"));
    app.setApplicationDescription(
        QObject::tr("Viewer for IP cameras: MJPEG over HTTP and ONVIF/RTSP."));

    // Una sola instancia por usuario.
    if (!app.setSingleInstance(QStringLiteral(APP_ID)))
        return 0;

    MainWindow window;
    window.show();
    Dtk::Widget::moveToCenter(&window);

    return app.exec();
}

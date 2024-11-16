#pragma once

#include "camera/cameraconfig.h"

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>


/**
 * Cliente ONVIF mínimo: obtiene las URLs de stream RTSP de un dispositivo
 * usando el perfil de medios. Implementa la autenticación WS-UsernameToken
 * con PasswordDigest (SHA-1), que es lo que piden casi todas las cámaras.
 *
 * Operaciones (todas empiezan con GetSystemDateAndTime sin autenticar, para
 * conocer el reloj de la cámara, y van siempre de una petición en una):
 *  - fetchStreams: GetProfiles → GetStreamUri de cada perfil.
 *  - syncTime:     SetSystemDateAndTime con la hora UTC de este PC.
 *  - reboot:       SystemReboot.
 *
 * Varias decisiones vienen de cámaras XM/XMeye, cuyo servicio ONVIF es frágil:
 *  - Las peticiones van en serie: con varias simultáneas el servicio se cuelga.
 *  - Cada petición lleva cabeceras WS-Addressing (Action, MessageID, To).
 *  - El token se firma con la hora de la cámara, no con la del PC: si sus
 *    relojes no coinciden, la cámara rechaza la contraseña.
 *  - Ninguna cabecera lleva mustUnderstand="1".
 */
class OnvifClient : public QObject
{
    Q_OBJECT
public:
    explicit OnvifClient(QObject *parent = nullptr);

    /// Resuelve las URLs de vídeo del dispositivo. Devuelve UNA cámara: el
    /// perfil de más resolución como flujo principal y el de menos como
    /// secundario (CameraConfig::subStreamUrl), si son distintos.
    void fetchStreams(const QString &deviceEndpoint,
                      const QString &user,
                      const QString &password);

    /// Pone en hora la cámara con la de este PC. Si la cámara se sincroniza
    /// por NTP no se toca (se perdería esa configuración) y sólo se informa.
    void syncTime(const QString &deviceEndpoint,
                  const QString &user, const QString &password);

    /// Reinicia la cámara.
    void reboot(const QString &deviceEndpoint,
                const QString &user, const QString &password);

    // --- Uso de bajo nivel (p. ej. PTZ): peticiones sueltas, sin la lógica
    // de "una sola tarea" de las operaciones de arriba. ---

    /// Credenciales para call(); las operaciones de arriba las fijan solas.
    void setCredentials(const QString &user, const QString &password);
    /// Pide la hora a la cámara (sin autenticar) y ajusta la firma de call().
    void measureClock(const QString &deviceEndpoint, std::function<void()> done);
    /// Envía una petición SOAP. done recibe la respuesta o un texto de error
    /// (red, tiempo agotado, contraseña). Un SOAP Fault llega como respuesta:
    /// usa faultMessage() para detectarlo.
    void call(const QString &endpoint, const QString &action, const QString &body,
              bool authenticate,
              std::function<void(const QByteArray &data, const QString &error)> done);
    /// Tokens de los perfiles de una respuesta GetProfiles, de mayor a menor
    /// resolución de vídeo.
    static QStringList profilesByResolution(const QByteArray &getProfilesXml);

    /// Texto de un SOAP Fault, o vacío si la respuesta no es un Fault.
    static QString faultMessage(const QByteArray &xml);

    /// Extrae la hora UTC de una respuesta GetSystemDateAndTime.
    /// Devuelve un QDateTime inválido si no la contiene.
    static QDateTime parseSystemDateTime(const QByteArray &xml);

    /// Separa una respuesta HTTP/1.1 cruda en código y cuerpo (admite
    /// Content-Length y Transfer-Encoding: chunked). false si no es HTTP.
    static bool parseHttpResponse(const QByteArray &raw, int *status, QByteArray *body);

    /// Diferencia de reloj legible: "12 s", "5 min", "3 h", "2 días".
    static QString formatDuration(qint64 secs);

signals:
    /// streams: lista de cámaras ya configuradas y listas para reproducir.
    void streamsResolved(const QList<CameraConfig> &streams); // siempre una
    /// syncTime / reboot terminaron bien; message describe el resultado.
    void actionFinished(const QString &message);
    void failed(const QString &error);

private:
    void sendRequest(const QString &endpoint, const QString &action,
                     const QString &body, bool authenticate,
                     std::function<void(const QByteArray &)> onOk);
    QString securityHeader() const;
    enum class Task { Streams, SyncTime, Reboot };

    void start(Task task, const QString &deviceEndpoint,
               const QString &user, const QString &password);
    void requestSystemTime();
    void requestSetTime();
    void requestReboot();
    void requestProfiles();
    void requestNextStreamUri();
    void fail(const QString &error);

    QString m_endpoint;
    QString m_mediaEndpoint;
    QString m_user;
    QString m_password;
    qint64 m_clockOffsetSecs = 0; ///< hora de la cámara − hora del PC
    bool m_cameraUsesNtp = false;
    bool m_daylightSavings = false;
    Task m_task = Task::Streams;

    QStringList m_tokens; ///< perfiles pendientes de GetStreamUri
    int m_tokenIndex = 0;
    QList<CameraConfig> m_result;
    bool m_failed = false;
    quint64 m_generation = 0; ///< invalida respuestas de una búsqueda anterior
};

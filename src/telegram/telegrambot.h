#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
class VideoGrid;
class VideoTile;
struct TelegramCommand;

/**
 * Bot de Telegram para controlar la app a distancia: lista de cámaras,
 * capturas, grabación y movimiento PTZ (con botones en el chat).
 *
 * - Sin servidor ni puertos abiertos: la app pregunta a Telegram por los
 *   mensajes nuevos (long polling de getUpdates) mientras está abierta.
 * - Sólo obedece a usuarios autorizados (AppSettings::telegramUsers). Para
 *   autorizarse hay que enviar "/vincular CÓDIGO" con el código que muestra
 *   Preferencias; tras 5 intentos fallidos el código cambia.
 * - Sólo chats privados: en grupos no responde.
 * - El token nunca aparece en mensajes de error (Qt incluye la URL, que lo
 *   contiene; ver sanitize()).
 */
class TelegramBot : public QObject
{
    Q_OBJECT
public:
    explicit TelegramBot(VideoGrid *grid, QObject *parent = nullptr);
    ~TelegramBot() override;

    /// Vuelve a leer token y activación de AppSettings y (re)arranca o para.
    void reload();

    bool isRunning() const { return m_running; }
    QString statusText() const { return m_status; }
    QString botUsername() const { return m_username; }
    /// Avisa a todas las cuentas vinculadas de un movimiento. filePath puede
    /// ser una foto, un vídeo (isVideo) o estar vacío (sólo texto).
    void notifyMotion(const QString &caption, const QString &filePath, bool isVideo);

    /// Código que hay que enviar con /vincular para autorizar una cuenta.
    QString pairingCode() const { return m_pairCode; }

signals:
    /// Cambió el estado (conectado, token incorrecto...) o el código.
    void statusChanged();
    void userPaired(const QString &name);

private:
    using Callback = std::function<void(const QJsonObject &result, const QString &error)>;

    void start();
    void stop();
    void setStatus(const QString &text);
    void newPairingCode();
    void poll();
    void scheduleRetry(int ms);

    void handleUpdate(const QJsonObject &update);
    void handleMessage(const QJsonObject &message);
    void handleCallback(const QJsonObject &callback);
    void runCommand(qint64 chatId, const TelegramCommand &cmd);
    void tryPair(qint64 chatId, const QJsonObject &from, const QString &code);

    void cmdHelp(qint64 chatId);
    void cmdCameras(qint64 chatId);
    void cmdPhoto(qint64 chatId, const QStringList &args);
    void cmdRecord(qint64 chatId, const QStringList &args, bool on);
    void cmdMove(qint64 chatId, const QStringList &args);
    /// Cámara indicada por número (1, 2...) o la única que haya. Si no se
    /// puede decidir, responde al usuario y devuelve -1.
    int cameraIndex(qint64 chatId, const QStringList &args, const QString &usage);
    VideoTile *tileAt(int index) const;

    void api(const QString &method, const QJsonObject &params, Callback done = {});
    void sendMessage(qint64 chatId, const QString &text, const QJsonObject &markup = {});
    void sendPhoto(qint64 chatId, const QString &file, const QString &caption);
    void sendVideo(qint64 chatId, const QString &file, const QString &caption);
    void sendFile(qint64 chatId, const QString &method, const QString &field,
                  const QString &mimeType, const QString &file, const QString &caption);
    QUrl methodUrl(const QString &method) const;
    QString sanitize(QString text) const;
    static bool isAuthorized(qint64 userId);

    VideoGrid *m_grid;
    QNetworkAccessManager *m_net;
    QPointer<QNetworkReply> m_poll;
    QTimer *m_retry;
    QString m_token;
    QString m_username;
    QString m_status;
    QString m_pairCode;
    int m_failedPairings = 0;
    qint64 m_offset = 0;
    quint64 m_generation = 0; ///< invalida respuestas tras reload()/stop()
    bool m_running = false;
};

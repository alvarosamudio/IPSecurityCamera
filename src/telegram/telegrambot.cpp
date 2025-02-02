#include "telegrambot.h"

#include "appsettings.h"
#include "telegramcommand.h"
#include "widgets/videogrid.h"
#include "widgets/videotile.h"

#include <QFile>
#include <QHash>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrlQuery>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
constexpr int kPollTimeoutSecs = 50;   ///< espera máxima de cada getUpdates
constexpr int kNudgeMs = 700;          ///< duración de cada toque de movimiento
constexpr int kMaxFailedPairings = 5;

QJsonObject button(const QString &text, const QString &data)
{
    return {{u"text"_s, text}, {u"callback_data"_s, data}};
}
} // namespace

TelegramBot::TelegramBot(VideoGrid *grid, QObject *parent)
    : QObject(parent)
    , m_grid(grid)
    , m_net(new QNetworkAccessManager(this))
    , m_retry(new QTimer(this))
{
    m_retry->setSingleShot(true);
    connect(m_retry, &QTimer::timeout, this, &TelegramBot::poll);
    newPairingCode();
    setStatus(tr("Off"));
}

TelegramBot::~TelegramBot()
{
    stop();
}

void TelegramBot::reload()
{
    const bool enabled = AppSettings::telegramEnabled();
    const QString token = AppSettings::telegramToken();
    if (enabled && !token.isEmpty()) {
        if (!m_running || token != m_token) {
            stop();
            m_token = token;
            start();
        }
    } else {
        stop();
        setStatus(enabled ? tr("Paste the bot token to connect") : tr("Off"));
    }
}

void TelegramBot::start()
{
    m_running = true;
    m_username.clear();
    m_offset = 0;
    const quint64 generation = ++m_generation;
    setStatus(tr("Connecting to Telegram…"));

    api(u"getMe"_s, {}, [this, generation](const QJsonObject &me, const QString &error) {
        if (generation != m_generation)
            return;
        if (!error.isEmpty()) {
            if (error.contains(u"401"_s) || error.contains(u"Unauthorized"_s)
                || error.contains(u"404"_s)) {
                stop();
                setStatus(tr("Incorrect token: check it in @BotFather"));
            } else {
                setStatus(tr("No connection with Telegram (%1); retrying…").arg(error));
                QTimer::singleShot(10000, this, [this, generation] {
                    if (generation == m_generation && m_running) {
                        m_running = false;
                        start();
                    }
                });
            }
            return;
        }
        m_username = me.value(u"username"_s).toString();
        // Menú de órdenes que muestra Telegram al escribir "/".
        const QJsonArray commands = {
            QJsonObject{{u"command"_s, u"camaras"_s}, {u"description"_s, tr("List cameras and their status")}},
            QJsonObject{{u"command"_s, u"foto"_s}, {u"description"_s, tr("Snapshot: /foto or /foto 2")}},
            QJsonObject{{u"command"_s, u"grabar"_s}, {u"description"_s, tr("Start recording: /grabar 1")}},
            QJsonObject{{u"command"_s, u"parar"_s}, {u"description"_s, tr("Stop recording: /parar 1")}},
            QJsonObject{{u"command"_s, u"mover"_s}, {u"description"_s, tr("Movement buttons: /mover 1")}},
            QJsonObject{{u"command"_s, u"ayuda"_s}, {u"description"_s, tr("Help")}},
        };
        api(u"setMyCommands"_s, {{u"commands"_s, commands}});
        setStatus(tr("Connected as @%1").arg(m_username));
        poll();
    });
}

void TelegramBot::stop()
{
    ++m_generation;
    m_running = false;
    m_retry->stop();
    if (m_poll)
        m_poll->abort();
}

void TelegramBot::setStatus(const QString &text)
{
    if (text == m_status)
        return;
    m_status = text;
    emit statusChanged();
}

void TelegramBot::newPairingCode()
{
    m_pairCode = QString::number(QRandomGenerator::system()->bounded(100000, 1000000));
    m_failedPairings = 0;
    emit statusChanged();
}

void TelegramBot::scheduleRetry(int ms)
{
    if (m_running)
        m_retry->start(ms);
}

void TelegramBot::poll()
{
    if (!m_running || m_poll)
        return;
    QUrl url = methodUrl(u"getUpdates"_s);
    QUrlQuery q;
    q.addQueryItem(u"timeout"_s, QString::number(kPollTimeoutSecs));
    q.addQueryItem(u"offset"_s, QString::number(m_offset));
    q.addQueryItem(u"allowed_updates"_s, uR"(["message","callback_query"])"_s);
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setTransferTimeout((kPollTimeoutSecs + 15) * 1000);

    const quint64 generation = m_generation;
    m_poll = m_net->get(req);
    connect(m_poll, &QNetworkReply::finished, this, [this, reply = m_poll.data(), generation] {
        reply->deleteLater();
        if (m_poll == reply)
            m_poll = nullptr; // si no, poll() creería que sigue en curso
        if (generation != m_generation)
            return;
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
        if (http == 401 || http == 404) {
            stop();
            setStatus(tr("Incorrect token: check it in @BotFather"));
            return;
        }
        if (http == 409) {
            // Otra app (u otra copia de ésta) está leyendo el mismo bot.
            setStatus(tr("Another program is using this bot; retrying…"));
            scheduleRetry(30000);
            return;
        }
        if (reply->error() != QNetworkReply::NoError || !root.value(u"ok"_s).toBool()) {
            setStatus(tr("No connection with Telegram (%1); retrying…")
                          .arg(sanitize(reply->errorString())));
            scheduleRetry(5000);
            return;
        }
        if (!m_username.isEmpty())
            setStatus(tr("Connected as @%1").arg(m_username));
        const QJsonArray updates = root.value(u"result"_s).toArray();
        for (const QJsonValue &u : updates) {
            const QJsonObject update = u.toObject();
            m_offset = qMax(m_offset, qint64(update.value(u"update_id"_s).toDouble()) + 1);
            handleUpdate(update);
        }
        poll();
    });
}

void TelegramBot::handleUpdate(const QJsonObject &update)
{
    if (update.contains(u"message"_s))
        handleMessage(update.value(u"message"_s).toObject());
    else if (update.contains(u"callback_query"_s))
        handleCallback(update.value(u"callback_query"_s).toObject());
}

bool TelegramBot::isAuthorized(qint64 userId)
{
    const auto users = AppSettings::telegramUsers();
    return std::any_of(users.cbegin(), users.cend(),
                       [userId](const AppSettings::TelegramUser &u) { return u.id == userId; });
}

void TelegramBot::handleMessage(const QJsonObject &message)
{
    const QJsonObject chat = message.value(u"chat"_s).toObject();
    if (chat.value(u"type"_s).toString() != u"private"_s)
        return; // sólo chats privados
    const qint64 chatId = qint64(chat.value(u"id"_s).toDouble());
    const QJsonObject from = message.value(u"from"_s).toObject();
    const qint64 userId = qint64(from.value(u"id"_s).toDouble());

    const TelegramCommand cmd = TelegramCommand::parse(message.value(u"text"_s).toString(),
                                                       m_username);
    if (!isAuthorized(userId)) {
        // "/vincular 123456" o el enlace de inicio "/start 123456".
        if ((cmd.name == u"vincular"_s || cmd.name == u"start"_s) && !cmd.args.isEmpty()) {
            tryPair(chatId, from, cmd.args.first());
            return;
        }
        sendMessage(chatId, tr("🔒 This bot is private.\n\nTo use it, open the IP Security Camera "
                               "app on the computer, go to Preferences → Telegram and send here:\n"
                               "/vincular CODE"));
        return;
    }
    if (!cmd.isValid()) {
        cmdHelp(chatId);
        return;
    }
    runCommand(chatId, cmd);
}

void TelegramBot::tryPair(qint64 chatId, const QJsonObject &from, const QString &code)
{
    if (code.trimmed() != m_pairCode) {
        if (++m_failedPairings >= kMaxFailedPairings)
            newPairingCode(); // contra intentos a ciegas
        sendMessage(chatId, tr("❌ Incorrect code. Check it in the app: Preferences → Telegram."));
        return;
    }
    QString name = from.value(u"first_name"_s).toString();
    const QString last = from.value(u"last_name"_s).toString();
    if (!last.isEmpty())
        name += u' ' + last;
    const QString handle = from.value(u"username"_s).toString();
    if (!handle.isEmpty())
        name += u" (@%1)"_s.arg(handle);

    auto users = AppSettings::telegramUsers();
    users.append({qint64(from.value(u"id"_s).toDouble()), name});
    AppSettings::setTelegramUsers(users);
    newPairingCode(); // un código sirve para una sola cuenta
    emit userPaired(name);
    sendMessage(chatId, tr("✅ Linked. You can now control the cameras from here."));
    cmdHelp(chatId);
}

void TelegramBot::runCommand(qint64 chatId, const TelegramCommand &cmd)
{
    if (cmd.name == u"camaras"_s)
        cmdCameras(chatId);
    else if (cmd.name == u"foto"_s)
        cmdPhoto(chatId, cmd.args);
    else if (cmd.name == u"grabar"_s)
        cmdRecord(chatId, cmd.args, true);
    else if (cmd.name == u"parar"_s)
        cmdRecord(chatId, cmd.args, false);
    else if (cmd.name == u"mover"_s)
        cmdMove(chatId, cmd.args);
    else if (cmd.name == u"vincular"_s)
        sendMessage(chatId, tr("This account is already linked."));
    else
        cmdHelp(chatId);
}

void TelegramBot::cmdHelp(qint64 chatId)
{
    sendMessage(chatId, tr("📹 IP Security Camera\n\n"
                           "/camaras — cameras and their status\n"
                           "/foto — snapshot of every camera (/foto 2: only camera 2)\n"
                           "/grabar 1 — start recording camera 1\n"
                           "/parar 1 — stop recording camera 1\n"
                           "/mover 1 — buttons to move camera 1"));
}

VideoTile *TelegramBot::tileAt(int index) const
{
    const auto tiles = m_grid->tiles();
    return index >= 0 && index < tiles.size() ? tiles.at(index) : nullptr;
}

int TelegramBot::cameraIndex(qint64 chatId, const QStringList &args, const QString &usage)
{
    const int count = int(m_grid->tiles().size());
    if (count == 0) {
        sendMessage(chatId, tr("There are no cameras in the app."));
        return -1;
    }
    if (args.isEmpty()) {
        if (count == 1)
            return 0;
        sendMessage(chatId, tr("Which camera? Example: %1\nSee the numbers with /camaras").arg(usage));
        return -1;
    }
    bool ok = false;
    const int n = args.first().toInt(&ok);
    if (!ok || n < 1 || n > count) {
        sendMessage(chatId, tr("There is no camera %1. See the numbers with /camaras").arg(args.first()));
        return -1;
    }
    return n - 1;
}

void TelegramBot::cmdCameras(qint64 chatId)
{
    const auto tiles = m_grid->tiles();
    if (tiles.isEmpty()) {
        sendMessage(chatId, tr("There are no cameras in the app."));
        return;
    }
    QStringList lines;
    for (int i = 0; i < tiles.size(); ++i) {
        const VideoTile *t = tiles.at(i);
        QString line = u"%1. %2 — %3"_s.arg(i + 1).arg(t->config().displayName(), t->statusText());
        if (!t->resolutionText().isEmpty())
            line += u"  ("_s + t->resolutionText() + u')';
        if (t->isRecording())
            line += u"  ⏺ "_s + tr("recording");
        if (t->config().hasOnvif())
            line += u"  🕹"_s;
        lines << line;
    }
    sendMessage(chatId, lines.join(u'\n'));
}

void TelegramBot::cmdPhoto(qint64 chatId, const QStringList &args)
{
    QList<int> indexes;
    if (args.isEmpty()) {
        for (int i = 0; i < m_grid->tiles().size(); ++i)
            indexes << i;
        if (indexes.isEmpty()) {
            sendMessage(chatId, tr("There are no cameras in the app."));
            return;
        }
    } else {
        const int i = cameraIndex(chatId, args, u"/foto 1"_s);
        if (i < 0)
            return;
        indexes << i;
    }
    api(u"sendChatAction"_s, {{u"chat_id"_s, chatId}, {u"action"_s, u"upload_photo"_s}});
    for (int i : std::as_const(indexes)) {
        VideoTile *tile = tileAt(i);
        const QString name = tile->config().displayName();
        tile->captureSnapshot([this, chatId, name](const QString &file, const QString &error) {
            if (file.isEmpty())
                sendMessage(chatId, u"%1: %2"_s.arg(name, error));
            else
                sendPhoto(chatId, file, name);
        });
    }
}

void TelegramBot::cmdRecord(qint64 chatId, const QStringList &args, bool on)
{
    const int i = cameraIndex(chatId, args, on ? u"/grabar 1"_s : u"/parar 1"_s);
    if (i < 0)
        return;
    VideoTile *tile = tileAt(i);
    const QString name = tile->config().displayName();
    const bool was = tile->isRecording();
    if (!tile->setRecording(on)) {
        sendMessage(chatId, tr("%1: could not start recording (%2)").arg(name, tile->statusText()));
        return;
    }
    if (on)
        sendMessage(chatId, was ? tr("%1 was already recording ⏺").arg(name)
                                : tr("⏺ Recording %1. Stop with /parar %2").arg(name).arg(i + 1));
    else
        sendMessage(chatId, was ? tr("⏹ Recording of %1 stopped. The file is on the computer.").arg(name)
                                : tr("%1 was not recording").arg(name));
}

void TelegramBot::cmdMove(qint64 chatId, const QStringList &args)
{
    const int i = cameraIndex(chatId, args, u"/mover 1"_s);
    if (i < 0)
        return;
    VideoTile *tile = tileAt(i);
    if (!tile->config().hasOnvif()) {
        sendMessage(chatId, tr("%1 cannot be moved: set its ONVIF port in the app (Edit camera).")
                                .arg(tile->config().displayName()));
        return;
    }
    // Botones en el propio mensaje; callback_data = "m:<cámara>:<dirección>".
    const QString c = QString::number(i);
    const QJsonObject keyboard{{u"inline_keyboard"_s, QJsonArray{
        QJsonArray{button(u"⬆️"_s, u"m:%1:U"_s.arg(c))},
        QJsonArray{button(u"⬅️"_s, u"m:%1:L"_s.arg(c)), button(u"📷"_s, u"p:%1"_s.arg(c)),
                   button(u"➡️"_s, u"m:%1:R"_s.arg(c))},
        QJsonArray{button(u"⬇️"_s, u"m:%1:D"_s.arg(c))},
        QJsonArray{button(u"🔍+"_s, u"m:%1:I"_s.arg(c)), button(u"🔍−"_s, u"m:%1:O"_s.arg(c))},
    }}};
    sendMessage(chatId, tr("🕹 %1\nEach tap moves the camera a little. 📷 sends a snapshot.")
                            .arg(tile->config().displayName()), keyboard);
}

void TelegramBot::handleCallback(const QJsonObject &callback)
{
    const QString id = callback.value(u"id"_s).toString();
    const qint64 userId = qint64(callback.value(u"from"_s).toObject().value(u"id"_s).toDouble());
    const qint64 chatId = qint64(callback.value(u"message"_s).toObject()
                                     .value(u"chat"_s).toObject().value(u"id"_s).toDouble());
    auto answer = [this, id](const QString &text) {
        api(u"answerCallbackQuery"_s, {{u"callback_query_id"_s, id}, {u"text"_s, text}});
    };
    if (!isAuthorized(userId)) {
        answer(tr("Not authorized"));
        return;
    }
    const QStringList parts = callback.value(u"data"_s).toString().split(u':');
    VideoTile *tile = parts.size() >= 2 ? tileAt(parts.at(1).toInt()) : nullptr;
    if (!tile) {
        answer(tr("That camera no longer exists"));
        return;
    }
    if (parts.first() == u"p"_s) {
        answer(tr("Taking snapshot…"));
        cmdPhoto(chatId, {QString::number(parts.at(1).toInt() + 1)});
        return;
    }
    if (parts.first() == u"m"_s && parts.size() == 3) {
        static const QHash<QString, int> keys = {
            {u"U"_s, Qt::Key_Up}, {u"D"_s, Qt::Key_Down}, {u"L"_s, Qt::Key_Left},
            {u"R"_s, Qt::Key_Right}, {u"I"_s, Qt::Key_Plus}, {u"O"_s, Qt::Key_Minus},
        };
        if (keys.contains(parts.at(2))) {
            tile->ptzNudge(keys.value(parts.at(2)), kNudgeMs);
            answer(QString());
            return;
        }
    }
    answer(QString());
}

QUrl TelegramBot::methodUrl(const QString &method) const
{
    // IPCAM_TELEGRAM_API sólo sirve para pruebas (un servidor local que imita
    // a Telegram); normalmente es la API oficial.
    static const QString base = qEnvironmentVariable("IPCAM_TELEGRAM_API",
                                                     u"https://api.telegram.org"_s);
    return QUrl(u"%1/bot%2/%3"_s.arg(base, m_token, method));
}

QString TelegramBot::sanitize(QString text) const
{
    if (!m_token.isEmpty())
        text.replace(m_token, u"<token>"_s);
    return text;
}

void TelegramBot::api(const QString &method, const QJsonObject &params, Callback done)
{
    QNetworkRequest req(methodUrl(method));
    req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    req.setTransferTimeout(30000);
    QNetworkReply *reply = m_net->post(req, QJsonDocument(params).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, done] {
        reply->deleteLater();
        const QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
        if (!done)
            return;
        if (root.value(u"ok"_s).toBool()) {
            done(root.value(u"result"_s).toObject(), {});
            return;
        }
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString error = root.value(u"description"_s).toString();
        if (error.isEmpty())
            error = sanitize(reply->errorString());
        done({}, http ? u"%1 %2"_s.arg(http).arg(error) : error);
    });
}

void TelegramBot::sendMessage(qint64 chatId, const QString &text, const QJsonObject &markup)
{
    QJsonObject params{{u"chat_id"_s, chatId}, {u"text"_s, text}};
    if (!markup.isEmpty())
        params.insert(u"reply_markup"_s, markup);
    api(u"sendMessage"_s, params);
}

void TelegramBot::notifyMotion(const QString &caption, const QString &filePath, bool isVideo)
{
    if (!m_running)
        return;
    const auto users = AppSettings::telegramUsers();
    for (const AppSettings::TelegramUser &user : users) {
        if (filePath.isEmpty())
            sendMessage(user.id, caption);
        else if (isVideo)
            sendVideo(user.id, filePath, caption);
        else
            sendPhoto(user.id, filePath, caption);
    }
}

void TelegramBot::sendPhoto(qint64 chatId, const QString &file, const QString &caption)
{
    sendFile(chatId, u"sendPhoto"_s, u"photo"_s, u"image/jpeg"_s, file, caption);
}

void TelegramBot::sendVideo(qint64 chatId, const QString &file, const QString &caption)
{
    sendFile(chatId, u"sendVideo"_s, u"video"_s, u"video/mp4"_s, file, caption);
}

void TelegramBot::sendFile(qint64 chatId, const QString &method, const QString &field,
                           const QString &mimeType, const QString &path, const QString &caption)
{
    auto *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    auto text = [multi](const QString &name, const QByteArray &value) {
        QHttpPart part;
        part.setHeader(QNetworkRequest::ContentDispositionHeader,
                       u"form-data; name=\"%1\""_s.arg(name));
        part.setBody(value);
        multi->append(part);
    };
    text(u"chat_id"_s, QByteArray::number(chatId));
    text(u"caption"_s, caption.toUtf8());
    if (field == u"video"_s)
        text(u"supports_streaming"_s, "true");

    auto *data = new QFile(path, multi);
    if (!data->open(QIODevice::ReadOnly)) {
        delete multi;
        sendMessage(chatId, u"%1: %2"_s.arg(caption, tr("Could not read the file")));
        return;
    }
    QHttpPart part;
    part.setHeader(QNetworkRequest::ContentTypeHeader, mimeType);
    part.setHeader(QNetworkRequest::ContentDispositionHeader,
                   u"form-data; name=\"%1\"; filename=\"%2\""_s
                       .arg(field, QFileInfo(path).fileName()));
    part.setBodyDevice(data);
    multi->append(part);

    QNetworkRequest req(methodUrl(method));
    req.setTransferTimeout(300000); // un clip puede tardar en subir
    QNetworkReply *reply = m_net->post(req, multi);
    multi->setParent(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, chatId, caption] {
        reply->deleteLater();
        const QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
        if (!root.value(u"ok"_s).toBool())
            sendMessage(chatId, u"%1: %2"_s.arg(caption, tr("could not be sent")));
    });
}

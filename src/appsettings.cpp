#include "appsettings.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

const auto kSnapshotsKey = u"storage/snapshotsDir"_s;
const auto kRecordingsKey = u"storage/recordingsDir"_s;
const auto kHwDecodingKey = u"video/hardwareDecoding"_s;
const auto kTelegramEnabledKey = u"telegram/enabled"_s;
const auto kTelegramTokenKey = u"telegram/token"_s;
const auto kTelegramUsersKey = u"telegram/users"_s;

QString storedDir(const QString &key, const QString &fallback, bool create)
{
    QString dir = QSettings().value(key).toString().trimmed();
    if (dir.isEmpty())
        dir = fallback;
    if (create)
        QDir().mkpath(dir);
    return dir;
}

} // namespace

namespace AppSettings {

QString defaultSnapshotsDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
           + u"/IPSecurityCamera"_s;
}

QString defaultRecordingsDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)
           + u"/IPSecurityCamera"_s;
}

QString snapshotsDir(bool create)
{
    return storedDir(kSnapshotsKey, defaultSnapshotsDir(), create);
}

void setSnapshotsDir(const QString &dir)
{
    QSettings().setValue(kSnapshotsKey, dir.trimmed());
}

QString recordingsDir(bool create)
{
    return storedDir(kRecordingsKey, defaultRecordingsDir(), create);
}

void setRecordingsDir(const QString &dir)
{
    QSettings().setValue(kRecordingsKey, dir.trimmed());
}

bool hardwareDecoding()
{
    return QSettings().value(kHwDecodingKey, true).toBool();
}

void setHardwareDecoding(bool enabled)
{
    QSettings().setValue(kHwDecodingKey, enabled);
}

bool telegramEnabled()
{
    return QSettings().value(kTelegramEnabledKey, false).toBool();
}

void setTelegramEnabled(bool enabled)
{
    QSettings().setValue(kTelegramEnabledKey, enabled);
}

QString telegramToken()
{
    return QSettings().value(kTelegramTokenKey).toString().trimmed();
}

void setTelegramToken(const QString &token)
{
    QSettings().setValue(kTelegramTokenKey, token.trimmed());
}

QList<TelegramUser> telegramUsers()
{
    // Formato: "id|nombre" por usuario.
    QList<TelegramUser> users;
    const QStringList list = QSettings().value(kTelegramUsersKey).toStringList();
    for (const QString &entry : list) {
        const qsizetype bar = entry.indexOf(u'|');
        bool ok = false;
        const qint64 id = entry.left(bar).toLongLong(&ok);
        if (ok && id != 0)
            users.append({id, bar >= 0 ? entry.mid(bar + 1) : QString()});
    }
    return users;
}

void setTelegramUsers(const QList<TelegramUser> &users)
{
    QStringList list;
    for (const TelegramUser &u : users)
        list << u"%1|%2"_s.arg(u.id).arg(u.name);
    QSettings().setValue(kTelegramUsersKey, list);
}

} // namespace AppSettings

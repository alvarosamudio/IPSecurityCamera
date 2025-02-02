#include "appsettings.h"

#include "vision/objectdetector.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

const auto kSnapshotsKey = u"storage/snapshotsDir"_s;
const auto kRecordingsKey = u"storage/recordingsDir"_s;
const auto kHwDecodingKey = u"video/hardwareDecoding"_s;
const auto kBackgroundKey = u"window/runInBackground"_s;
const auto kStartMinimizedKey = u"window/startMinimized"_s;
const auto kMotionModeKey = u"motion/alertMode"_s;
const auto kMotionIntervalKey = u"motion/alertIntervalSecs"_s;
const auto kMotionTelegramKey = u"motion/telegramAlert"_s;
const auto kMotionClipKey = u"motion/telegramClip"_s;
const auto kMotionClipSecsKey = u"motion/clipSeconds"_s;
const auto kVisionModelKey = u"motion/modelPath"_s;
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

bool runInBackground()
{
    return QSettings().value(kBackgroundKey, false).toBool();
}

void setRunInBackground(bool enabled)
{
    QSettings().setValue(kBackgroundKey, enabled);
}

bool startMinimized()
{
    return runInBackground() && QSettings().value(kStartMinimizedKey, false).toBool();
}

void setStartMinimized(bool enabled)
{
    QSettings().setValue(kStartMinimizedKey, enabled);
}

MotionAlert motionAlertMode()
{
    const int v = QSettings().value(kMotionModeKey, int(MotionAlert::PersonOrAnimal)).toInt();
    return v >= 0 && v <= 2 ? MotionAlert(v) : MotionAlert::PersonOrAnimal;
}

void setMotionAlertMode(MotionAlert mode)
{
    QSettings().setValue(kMotionModeKey, int(mode));
}

int motionAlertIntervalSecs()
{
    return qBound(5, QSettings().value(kMotionIntervalKey, 60).toInt(), 3600);
}

void setMotionAlertIntervalSecs(int secs)
{
    QSettings().setValue(kMotionIntervalKey, qBound(5, secs, 3600));
}

bool motionTelegramAlert()
{
    return QSettings().value(kMotionTelegramKey, true).toBool();
}

void setMotionTelegramAlert(bool enabled)
{
    QSettings().setValue(kMotionTelegramKey, enabled);
}

bool motionTelegramClip()
{
    return QSettings().value(kMotionClipKey, true).toBool();
}

void setMotionTelegramClip(bool enabled)
{
    QSettings().setValue(kMotionClipKey, enabled);
}

int motionClipSeconds()
{
    return qBound(3, QSettings().value(kMotionClipSecsKey, 10).toInt(), 60);
}

void setMotionClipSeconds(int seconds)
{
    QSettings().setValue(kMotionClipSecsKey, qBound(3, seconds, 60));
}

QString alertsDir(bool create)
{
    const QString dir = recordingsDir(false) + u"/Alertas"_s;
    if (create)
        QDir().mkpath(dir);
    return dir;
}

QString visionModelPath()
{
    const QString stored = QSettings().value(kVisionModelKey).toString().trimmed();
    return stored.isEmpty() ? ObjectDetector::defaultModelPath() : stored;
}

void setVisionModelPath(const QString &path)
{
    QSettings().setValue(kVisionModelKey, path.trimmed());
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

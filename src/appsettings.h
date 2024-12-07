#pragma once

#include <QList>
#include <QString>

/// Preferencias de la aplicación guardadas en QSettings.
namespace AppSettings {

/// Carpeta de capturas. Con create=true la crea si no existe (al guardar).
QString snapshotsDir(bool create = true);
void setSnapshotsDir(const QString &dir);
QString defaultSnapshotsDir();

/// Carpeta de grabaciones. Con create=true la crea si no existe (al grabar).
QString recordingsDir(bool create = true);
void setRecordingsDir(const QString &dir);
QString defaultRecordingsDir();

bool hardwareDecoding();
void setHardwareDecoding(bool enabled);

// --- Bot de Telegram ---
struct TelegramUser
{
    qint64 id = 0;   ///< id numérico de Telegram (no cambia aunque cambie el nombre)
    QString name;    ///< para mostrarlo en Preferencias
};
bool telegramEnabled();
void setTelegramEnabled(bool enabled);
QString telegramToken();
void setTelegramToken(const QString &token);
/// Usuarios autorizados a controlar la app (vinculados con el código).
QList<TelegramUser> telegramUsers();
void setTelegramUsers(const QList<TelegramUser> &users);

} // namespace AppSettings

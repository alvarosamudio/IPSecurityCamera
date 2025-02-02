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

// --- Ventana ---
/// Al cerrar la ventana, seguir vigilando con el icono de la bandeja.
bool runInBackground();
void setRunInBackground(bool enabled);
/// Arrancar sin ventana, sólo con el icono de la bandeja.
bool startMinimized();
void setStartMinimized(bool enabled);

// --- Detección de movimiento ---
/// Qué merece un aviso cuando algo se mueve.
enum class MotionAlert {
    PersonOrAnimal = 0, ///< sólo personas y animales reconocidos
    PersonOnly = 1,     ///< sólo personas
    AnyMotion = 2,      ///< cualquier movimiento
};
MotionAlert motionAlertMode();
void setMotionAlertMode(MotionAlert mode);
/// Segundos mínimos entre dos avisos de la misma cámara.
int motionAlertIntervalSecs();
void setMotionAlertIntervalSecs(int secs);
bool motionTelegramAlert();
void setMotionTelegramAlert(bool enabled);
/// Enviar además un clip de vídeo del movimiento.
bool motionTelegramClip();
void setMotionTelegramClip(bool enabled);
int motionClipSeconds();
void setMotionClipSeconds(int seconds);
/// Carpeta de los clips de aviso (dentro de la de grabaciones).
QString alertsDir(bool create = true);
/// Modelo ONNX para reconocer personas y animales.
QString visionModelPath();
void setVisionModelPath(const QString &path);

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

#pragma once

#include <QString>
#include <QStringList>

/**
 * Orden recibida por el bot de Telegram, ya separada: "/foto@MiBot 2" →
 * name "foto", args {"2"}. El nombre se normaliza a minúsculas y sin tildes
 * ("/cámaras" = "/camaras") y se traducen los alias en inglés.
 */
struct TelegramCommand
{
    QString name;      ///< vacío si el texto no es una orden
    QStringList args;

    bool isValid() const { return !name.isEmpty(); }

    /// botUsername: si la orden va dirigida a otro bot ("/foto@OtroBot"),
    /// se ignora (devuelve una orden vacía).
    static TelegramCommand parse(const QString &text, const QString &botUsername = {});
};

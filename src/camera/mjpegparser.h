#pragma once

#include <QByteArray>
#include <QList>

/**
 * Extrae fotogramas JPEG de un flujo MJPEG (multipart/x-mixed-replace o
 * JPEG concatenados). No depende de la red, así que se puede probar aislado.
 *
 * Si la cabecera de la parte trae Content-Length se usa; si no, se buscan
 * los marcadores SOI (FF D8) y EOI (FF D9).
 */
class MjpegParser
{
public:
    /// Tamaño máximo del búfer interno antes de descartarlo (protección).
    static constexpr qsizetype kMaxBuffer = 16 * 1024 * 1024;

    /// Añade datos y devuelve los fotogramas JPEG completos encontrados.
    QList<QByteArray> feed(const QByteArray &data);

    void reset();
    qsizetype buffered() const { return m_buffer.size(); }

private:
    bool extractOne(QByteArray &frame);

    QByteArray m_buffer;
};

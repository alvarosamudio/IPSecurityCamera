#pragma once

#include <QIcon>
#include <QString>

/**
 * Crea un QIcon que dibuja el SVG directamente con QSvgRenderer.
 *
 * No usa los plugins de motores de iconos del sistema: en Deepin existen
 * dos para SVG (el de Qt y el de DTK) y, según la sesión, el que se elige
 * puede no dibujar los iconos de la app. Así se ven siempre igual y nítidos
 * a cualquier escala de pantalla.
 */
QIcon svgIcon(const QString &resourcePath);

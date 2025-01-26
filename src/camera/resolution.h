#pragma once

#include <QSize>
#include <QString>

/**
 * Nombre comercial de una resolución de vídeo (SD, HD, Full HD, 2K, 4K, 8K).
 * Se decide por el ancho, que es como se anuncian las cámaras: así un
 * 2304x1296 (3 MP) y un 1920x1080 caen ambos en Full HD.
 */
QString resolutionName(const QSize &size);

/// "Full HD · 1920×1080", o sólo las medidas si no encaja en ninguna clase.
QString resolutionDescription(const QSize &size);

/// Megapíxeles redondeados, para informar ("3,0 MP").
double megapixels(const QSize &size);

#include "resolution.h"

#include <QCoreApplication>
#include <QLocale>

using namespace Qt::StringLiterals;

QString resolutionName(const QSize &size)
{
    if (size.isEmpty())
        return QString();
    const int w = size.width();
    if (w >= 7680)
        return QStringLiteral("8K");
    if (w >= 3840)
        return QStringLiteral("4K");
    if (w >= 2560)
        return QStringLiteral("2K");
    if (w >= 1920)
        return QStringLiteral("Full HD");
    if (w >= 1280)
        return QStringLiteral("HD");
    return QStringLiteral("SD");
}

double megapixels(const QSize &size)
{
    if (size.isEmpty())
        return 0;
    return double(size.width()) * size.height() / 1'000'000.0;
}

QString resolutionDescription(const QSize &size)
{
    if (size.isEmpty())
        return QString();
    return u"%1 · %2×%3"_s.arg(resolutionName(size))
        .arg(size.width())
        .arg(size.height());
}

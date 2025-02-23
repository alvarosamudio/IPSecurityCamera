#include "svgicon.h"

#include <QFile>
#include <QGuiApplication>
#include <QIconEngine>
#include <QPalette>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

class SvgIconEngine final : public QIconEngine
{
public:
    explicit SvgIconEngine(const QString &path, const QColor &color = {})
        : m_path(path)
        , m_color(color)
    {
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        QSvgRenderer &renderer = sharedRenderer();
        if (!renderer.isValid())
            return;
        // Mantiene la proporción del SVG dentro del rectángulo pedido.
        QSizeF size = renderer.defaultSize();
        size.scale(rect.size(), Qt::KeepAspectRatio);
        const QRectF target(rect.x() + (rect.width() - size.width()) / 2.0,
                            rect.y() + (rect.height() - size.height()) / 2.0,
                            size.width(), size.height());
        painter->save();
        if (mode == QIcon::Disabled)
            painter->setOpacity(painter->opacity() * 0.4);
        renderer.render(painter, target);
        painter->restore();
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state,
                         qreal scale) override
    {
        const QSize px = (QSizeF(size) * scale).toSize();
        if (px.isEmpty())
            return {};
        QImage image(px, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        {
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            paint(&p, QRect(QPoint(0, 0), px), mode, state);
        }
        QPixmap pm = QPixmap::fromImage(std::move(image));
        pm.setDevicePixelRatio(scale);
        return pm;
    }

    QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override
    {
        return size;
    }

    QIconEngine *clone() const override { return new SvgIconEngine(m_path, m_color); }
    QString key() const override { return u"ipsecuritycamera-svg"_s; }
    bool isNull() override { return !QSvgRenderer(m_path).isValid(); }

private:
    /// Intérprete del SVG. Analizar el XML en cada repintado era caro y los
    /// iconos se repintan a cada paso del ratón, así que se guarda.
    QSvgRenderer &sharedRenderer() const
    {
        if (!m_renderer)
            m_renderer = std::make_unique<QSvgRenderer>(svgData());
        return *m_renderer;
    }

    /// Contenido del SVG, con el color sustituido si se pidió uno.
    QByteArray svgData() const
    {
        if (!m_cached.isEmpty())
            return m_cached;
        QFile file(m_path);
        if (!file.open(QIODevice::ReadOnly))
            return {};
        m_cached = file.readAll();
        if (m_color.isValid())
            m_cached.replace("#ffffff", m_color.name(QColor::HexRgb).toUtf8());
        return m_cached;
    }

    QString m_path;
    QColor m_color;
    mutable QByteArray m_cached;
    mutable std::unique_ptr<QSvgRenderer> m_renderer;
};

} // namespace

QIcon svgIcon(const QString &resourcePath)
{
    return QIcon(new SvgIconEngine(resourcePath));
}

QIcon svgIcon(const QString &resourcePath, const QColor &color)
{
    return QIcon(new SvgIconEngine(resourcePath, color));
}

QColor menuIconColor()
{
    // El color del texto del tema: así los iconos se ven igual de bien en
    // tema claro y en oscuro.
    return qApp ? qApp->palette().color(QPalette::WindowText) : QColor(Qt::black);
}

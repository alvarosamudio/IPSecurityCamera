#include "svgicon.h"

#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

using namespace Qt::StringLiterals;

namespace {

class SvgIconEngine final : public QIconEngine
{
public:
    explicit SvgIconEngine(const QString &path)
        : m_path(path)
    {
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        QSvgRenderer renderer(m_path);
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

    QIconEngine *clone() const override { return new SvgIconEngine(m_path); }
    QString key() const override { return u"ipsecuritycamera-svg"_s; }
    bool isNull() override { return !QSvgRenderer(m_path).isValid(); }

private:
    QString m_path;
};

} // namespace

QIcon svgIcon(const QString &resourcePath)
{
    return QIcon(new SvgIconEngine(resourcePath));
}

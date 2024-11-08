#pragma once

#include <QAbstractButton>
#include <QColor>

/// Botón redondo translúcido para la barra superpuesta del vídeo.
class IconButton : public QAbstractButton
{
    Q_OBJECT
public:
    explicit IconButton(const QIcon &icon, const QString &toolTip, QWidget *parent = nullptr);

    /// Resalta el botón con un fondo de color: rojo para grabar; azul
    /// (accentColor()) para opciones activadas.
    void setHighlighted(bool on, const QColor &color = QColor(220, 40, 40, 200));
    static QColor accentColor() { return QColor(0, 129, 255, 210); }

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    bool m_hover = false;
    bool m_highlighted = false;
    QColor m_highlightColor;
};

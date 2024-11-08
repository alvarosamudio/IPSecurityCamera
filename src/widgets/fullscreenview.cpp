#include "fullscreenview.h"

#include "ptzkeys.h"
#include "videoview.h"

#include <QKeyEvent>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

FullScreenView::FullScreenView(const CameraConfig &config, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(config.displayName());
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_view = new VideoView(this);
    layout->addWidget(m_view);

    // Avisos (p. ej. "esta cámara no se puede mover") sobre el vídeo.
    m_message = new QLabel(this);
    m_message->setStyleSheet(u"background:rgba(0,0,0,170);color:white;"
                             u"padding:8px 14px;border-radius:8px;"_s);
    m_message->hide();
    m_messageTimer = new QTimer(this);
    m_messageTimer->setSingleShot(true);
    m_messageTimer->setInterval(4000);
    connect(m_messageTimer, &QTimer::timeout, m_message, &QLabel::hide);

    m_ptzKeys = new PtzKeys(this);
    m_ptzKeys->setCamera(config);
    connect(m_ptzKeys, &PtzKeys::message, this, &FullScreenView::showMessage);

    showFullScreen();
    m_view->play(config);
}

void FullScreenView::showMessage(const QString &text)
{
    m_message->setText(text);
    m_message->adjustSize();
    m_message->move((width() - m_message->width()) / 2, height() - m_message->height() - 40);
    m_message->show();
    m_message->raise();
    m_messageTimer->start();
}

void FullScreenView::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    if (m_message->isVisible())
        m_message->move((width() - m_message->width()) / 2, height() - m_message->height() - 40);
}

void FullScreenView::exitFullScreen()
{
    m_ptzKeys->releaseAll();
    m_view->stop();
    accept();
}

void FullScreenView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        exitFullScreen();
        return;
    }
    if (!m_ptzKeys->keyPress(event))
        QDialog::keyPressEvent(event);
}

void FullScreenView::keyReleaseEvent(QKeyEvent *event)
{
    if (!m_ptzKeys->keyRelease(event))
        QDialog::keyReleaseEvent(event);
}

void FullScreenView::changeEvent(QEvent *event)
{
    // Al cambiar a otra ventana no llegan las teclas soltadas: parar ya.
    if (event->type() == QEvent::ActivationChange && !isActiveWindow())
        m_ptzKeys->releaseAll();
    QDialog::changeEvent(event);
}

void FullScreenView::mouseDoubleClickEvent(QMouseEvent *)
{
    exitFullScreen();
}

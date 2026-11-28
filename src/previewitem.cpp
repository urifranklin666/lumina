#include "previewitem.h"

#include <QPainter>

PreviewItem::PreviewItem(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
    setRenderTarget(QQuickPaintedItem::Image);
}

void PreviewItem::setFrame(const QImage &image) {
    m_frame = image;
    emit frameChanged();
    update();
}

QRectF PreviewItem::targetRect() const {
    if (m_frame.isNull() || width() <= 0 || height() <= 0)
        return QRectF(0, 0, width(), height());
    const double frameAspect = double(m_frame.width()) / double(std::max(1, m_frame.height()));
    const double itemAspect = width() / height();
    double drawW = width();
    double drawH = height();
    if (itemAspect > frameAspect) {
        drawW = height() * frameAspect;
    } else {
        drawH = width() / frameAspect;
    }
    return QRectF((width() - drawW) * 0.5, (height() - drawH) * 0.5, drawW, drawH);
}

QPointF PreviewItem::picturePoint(double itemX, double itemY) const {
    const QRectF rect = targetRect();
    if (rect.width() <= 1.0 || rect.height() <= 1.0 || !rect.contains(QPointF(itemX, itemY)))
        return QPointF(-1.0, -1.0);
    return QPointF((itemX - rect.left()) / rect.width(), (itemY - rect.top()) / rect.height());
}

void PreviewItem::paint(QPainter *painter) {
    painter->fillRect(boundingRect(), QColor("#09090b"));
    if (m_frame.isNull())
        return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawImage(targetRect(), m_frame);
}

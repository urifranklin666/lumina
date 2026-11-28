#pragma once

#include <QImage>
#include <QQuickPaintedItem>

// Displays the live GPU-rendered shader frame inside QML while preserving aspect ratio.
class PreviewItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QImage frame READ frame WRITE setFrame NOTIFY frameChanged)

public:
    explicit PreviewItem(QQuickItem *parent = nullptr);

    QImage frame() const { return m_frame; }
    void setFrame(const QImage &image);

    // Converts a point inside this item into normalized (0..1, 0..1) picture coordinates,
    // or (-1, -1) when outside the drawn frame.
    Q_INVOKABLE QPointF picturePoint(double itemX, double itemY) const;

    void paint(QPainter *painter) override;

signals:
    void frameChanged();

private:
    QRectF targetRect() const;
    QImage m_frame;
};

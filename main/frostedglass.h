#pragma once
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QPainter>

namespace FrostedGlass {
// Blur once at a bounded resolution. Both views share this pixmap, even when resized.
inline QPixmap blur(const QImage &cover)
{
    if (cover.isNull()) return {};
    const int side = qMin(cover.width(), cover.height());
    const auto square = cover.copy((cover.width()-side)/2, (cover.height()-side)/2, side, side);
    QGraphicsScene scene;
    auto *item = scene.addPixmap(QPixmap::fromImage(square.scaled(256, 256, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
    auto *effect = new QGraphicsBlurEffect;
    effect->setBlurRadius(22);
    effect->setBlurHints(QGraphicsBlurEffect::QualityHint);
    item->setGraphicsEffect(effect);
    QPixmap result(216,216);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    scene.render(&painter, QRectF(result.rect()), QRectF(20,20,216,216));
    return result;
}

inline void paint(QPainter &p, const QRect &bounds, const QPixmap &art, bool dark)
{
    QLinearGradient wash(bounds.topLeft(), bounds.bottomRight());
    wash.setColorAt(0, QColor("#a38df9"));
    wash.setColorAt(0.48, QColor("#f4c1d7"));
    wash.setColorAt(1, QColor("#74c5ed"));
    p.fillRect(bounds, wash);
    if (!art.isNull()) {
        const int side = qMax(bounds.width(), bounds.height());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawPixmap((bounds.width()-side)/2, (bounds.height()-side)/2, side, side, art);
    }
    QLinearGradient tint(bounds.topLeft(),bounds.bottomLeft());
    tint.setColorAt(0, dark ? QColor(19,16,38,172) : QColor(250,248,255,173));
    tint.setColorAt(0.56, dark ? QColor(17,15,33,212) : QColor(255,255,255,209));
    tint.setColorAt(1, dark ? QColor(14,14,32,180) : QColor(243,244,255,163));
    p.fillRect(bounds,tint);
}
}

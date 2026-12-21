#include "ui/AtlasLogo.h"
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace sb {

void AtlasLogo::paint(QPainter& p, const QRectF& r, const QColor& ink, qreal stroke) {
    const qreal side = std::min(r.width(), r.height());
    const qreal k = side / 24.0;
    const QPointF c = r.center();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(c);
    p.scale(k, k);                                 // from here on: a 24px grid centred on (0,0)
    const qreal sw = stroke;                       // in grid units, so 1.75px at 24px

    // Outer circle
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(ink, sw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawEllipse(QPointF(0, 0), 8.6, 8.6);

    // Meridian arc: the right half of a narrow ellipse, softer than the ring
    QColor soft = ink;
    soft.setAlphaF(ink.alphaF() * 0.45);
    p.setPen(QPen(soft, sw * 0.75, Qt::SolidLine, Qt::RoundCap));
    QPainterPath meridian;
    meridian.arcMoveTo(QRectF(-5.2, -8.6, 10.4, 17.2), 90);
    meridian.arcTo(QRectF(-5.2, -8.6, 10.4, 17.2), 90, -180);
    p.drawPath(meridian);

    // Tilted needle (40deg): solid north half, outlined south half
    p.rotate(40);
    QPainterPath north;
    north.moveTo(0, -5.6);
    north.lineTo(1.6, 0);
    north.lineTo(-1.6, 0);
    north.closeSubpath();
    QPainterPath south;
    south.moveTo(1.6, 0);
    south.lineTo(0, 5.6);
    south.lineTo(-1.6, 0);
    p.setPen(QPen(ink, sw * 0.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(ink);
    p.drawPath(north);
    p.setBrush(Qt::NoBrush);
    p.drawPath(south);
    p.restore();
}

QPixmap AtlasLogo::tile(int px, qreal dpr) {
    QPixmap pm(int(px * dpr), int(px * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(0.5, 0.5, px - 1.0, px - 1.0);
    QPainterPath bg;
    bg.addRoundedRect(r, px * 0.23, px * 0.23);
    p.fillPath(bg, QColor("#4F46E5"));
    // Small sizes get a slightly heavier stroke so the ring survives 16px
    paint(p, r.adjusted(px * 0.1, px * 0.1, -px * 0.1, -px * 0.1), Qt::white, px <= 24 ? 2.3 : 1.75);
    return pm;
}

QIcon AtlasLogo::appIcon() {
    QIcon icon;
    for (int s : {16, 20, 24, 32, 48, 64, 128, 256}) icon.addPixmap(tile(s, 1.0));
    return icon;
}

} // namespace sb

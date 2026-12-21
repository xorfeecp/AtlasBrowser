#pragma once
#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QRectF>

class QPainter;

namespace sb {

// The Atlas mark: a clean circle with a faint meridian arc and a tilted compass needle, drawn with QPainterPath on a
// 24px grid (1.75px stroke at 24px, scaled with the rect). resources/app.ico is rendered from the same geometry.
class AtlasLogo {
public:
    // Monochrome mark in `ink` on a transparent background.
    static void paint(QPainter& p, const QRectF& r, const QColor& ink, qreal stroke = 1.75);
    // Window / taskbar icon: white mark on a rounded #4F46E5 tile, 16..256px.
    static QIcon appIcon();
    static QPixmap tile(int px, qreal dpr = 2.0);
};

} // namespace sb

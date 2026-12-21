#pragma once
#include <QColor>
#include <QIcon>
#include <QRectF>
#include "ui/Theme.h"

class QPainter;

namespace sb {

// Every UI icon is a real Lucide SVG (24x24 viewBox, 1.75 stroke, round caps/joins) rendered by
// QSvgRenderer. Pixmaps are rasterised at 2x (32x32 backing buffer -> 16x16 logical) so they stay
// crisp on HiDPI screens, and in-paintEvent drawing renders the vector directly.
class SvgIconFactory {
public:
    // Draw the glyph's vector paths into r (any painter, any device pixel ratio).
    static void paint(QPainter& p, Theme::Glyph g, const QRectF& r, const QColor& color, qreal strokeWidth = 1.75);
    // 2x HiDPI pixmap of px x px logical size.
    static QPixmap pixmap(Theme::Glyph g, int px, const QColor& color, qreal strokeWidth = 1.75);
    // Window caption glyph (minus / square / copy / x): the shape is cropped to its bounds and
    // stroked at 1 device-independent pixel so a 10x10 glyph reads like the native Windows ones.
    static QIcon caption(Theme::Glyph g, int px, const QColor& color, const QColor& activeColor = {});
    static QByteArray svg(Theme::Glyph g, const QColor& color, qreal strokeWidth, const QString& viewBox = QStringLiteral("0 0 24 24"));
    static bool has(Theme::Glyph g);
};

} // namespace sb

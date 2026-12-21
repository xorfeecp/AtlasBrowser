#include "ui/SvgIconFactory.h"

#include <QCache>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace sb {

namespace {
struct Entry { Theme::Glyph g; const char* body; };
const Entry kIcons[] = {
#include "ui/SvgIconData.inc"
};

const QHash<int, const char*>& table() {
    static const QHash<int, const char*> t = [] {
        QHash<int, const char*> h;
        for (const auto& e : kIcons) h.insert(int(e.g), e.body);
        return h;
    }();
    return t;
}

// Renderers are cheap to keep and costly to re-parse in paintEvents.
QSvgRenderer* renderer(const QByteArray& svg) {
    static QHash<QByteArray, QSvgRenderer*> cache;
    if (auto* r = cache.value(svg)) return r;
    if (cache.size() > 400) { qDeleteAll(cache); cache.clear(); }
    auto* r = new QSvgRenderer(svg);
    cache.insert(svg, r);
    return r;
}
} // namespace

bool SvgIconFactory::has(Theme::Glyph g) { return table().contains(int(g)); }

QByteArray SvgIconFactory::svg(Theme::Glyph g, const QColor& color, qreal strokeWidth, const QString& viewBox) {
    const char* body = table().value(int(g), "<circle cx=\"12\" cy=\"12\" r=\"9\" />");
    return QStringLiteral(
               "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"%1\" fill=\"none\" "
               "stroke=\"%2\" stroke-opacity=\"%3\" stroke-width=\"%4\" stroke-linecap=\"round\" stroke-linejoin=\"round\">%5</svg>")
        .arg(viewBox, color.name(QColor::HexRgb), QString::number(color.alphaF(), 'f', 3),
             QString::number(strokeWidth, 'f', 3), QString::fromUtf8(body))
        .toUtf8();
}

void SvgIconFactory::paint(QPainter& p, Theme::Glyph g, const QRectF& r, const QColor& color, qreal strokeWidth) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    renderer(svg(g, color, strokeWidth))->render(&p, r);
    p.restore();
}

QPixmap SvgIconFactory::pixmap(Theme::Glyph g, int px, const QColor& color, qreal strokeWidth) {
    const qreal dpr = 2.0;
    QPixmap pm(int(px * dpr), int(px * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    paint(p, g, QRectF(0, 0, px, px), color, strokeWidth);
    return pm;
}

QIcon SvgIconFactory::caption(Theme::Glyph g, int px, const QColor& color, const QColor& activeColor) {
    // Lucide draws x / minus / square inside 3..21 (or 6..18): crop to that box and pick a stroke
    // that lands on ~1 logical pixel at the requested size.
    QString vb = QStringLiteral("3 3 18 18");
    qreal units = 18;
    if (g == Theme::Close || g == Theme::Minimize) { vb = QStringLiteral("5 5 14 14"); units = 14; }
    if (g == Theme::Restore) { vb = QStringLiteral("1.5 1.5 21 21"); units = 21; }
    const qreal stroke = units / px;   // 1 logical px
    auto render = [&](const QColor& c) {
        const qreal dpr = 2.0;
        QPixmap pm(int(px * dpr), int(px * dpr));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        renderer(svg(g, c, stroke, vb))->render(&p, QRectF(0, 0, px, px));
        return pm;
    };
    QIcon icon(render(color));
    if (activeColor.isValid()) icon.addPixmap(render(activeColor), QIcon::Active);
    return icon;
}

} // namespace sb

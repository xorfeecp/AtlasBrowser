#include "ui/SvgIconFactory.h"

#include <QCache>
#include <QHash>
#include <QPainter>
#include <QImage>
#include <QPainterPath>
#include <QPixmap>
#include <QSvgRenderer>
#include <algorithm>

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

// ---- QPainter fallback -------------------------------------------------------------------------------------------
// If QtSvg ever fails (plugin missing, parser error, blank raster), every glyph is drawn by hand on the same 24x24 grid:
// antialiased, round caps and joins, so the toolbar can never show empty boxes.
void paintFallback(QPainter& p, Theme::Glyph g, const QRectF& r, const QColor& color, qreal strokeWidth) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(r.topLeft());
    p.scale(r.width() / 24.0, r.height() / 24.0);
    QPen pen(color, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    auto line = [&](qreal x1, qreal y1, qreal x2, qreal y2) { p.drawLine(QPointF(x1, y1), QPointF(x2, y2)); };
    auto poly = [&](std::initializer_list<QPointF> pts) {
        QPainterPath path;
        bool first = true;
        for (const QPointF& pt : pts) { if (first) path.moveTo(pt); else path.lineTo(pt); first = false; }
        p.drawPath(path);
    };
    auto rrect = [&](qreal x, qreal y, qreal w, qreal h, qreal rad) { p.drawRoundedRect(QRectF(x, y, w, h), rad, rad); };
    switch (g) {
    case Theme::Back: line(19, 12, 5, 12); poly({{12, 19}, {5, 12}, {12, 5}}); break;
    case Theme::Forward: line(5, 12, 19, 12); poly({{12, 5}, {19, 12}, {12, 19}}); break;
    case Theme::Refresh: p.drawArc(QRectF(3, 3, 18, 18), 30 * 16, 300 * 16); poly({{21, 3}, {21, 8.5}, {15.5, 8.5}}); break;
    case Theme::Add: line(5, 12, 19, 12); line(12, 5, 12, 19); break;
    case Theme::Close: line(6, 6, 18, 18); line(18, 6, 6, 18); break;
    case Theme::Minimize: line(5, 12, 19, 12); break;
    case Theme::Maximize: rrect(4, 4, 16, 16, 2); break;
    case Theme::Restore: rrect(8, 8, 13, 13, 2); poly({{4, 16}, {3, 15}, {3, 4}, {4, 3}, {15, 3}, {16, 4}}); break;
    case Theme::Sidebar: rrect(3, 3, 18, 18, 2.5); line(9, 3, 9, 21); break;
    case Theme::Split: rrect(3, 3, 18, 18, 2.5); line(12, 3, 12, 21); break;
    case Theme::Boost:                 // sliders
        line(3, 5, 10, 5); line(14, 5, 21, 5); line(14, 3, 14, 7);
        line(3, 12, 8, 12); line(12, 12, 21, 12); line(8, 10, 8, 14);
        line(3, 19, 12, 19); line(16, 19, 21, 19); line(16, 17, 16, 21);
        break;
    case Theme::Bookmark: {
        QPainterPath path;
        path.moveTo(7, 3); path.lineTo(17, 3); path.quadTo(19, 3, 19, 5); path.lineTo(19, 20.5);
        path.lineTo(12, 16.5); path.lineTo(5, 20.5); path.lineTo(5, 5); path.quadTo(5, 3, 7, 3);
        p.drawPath(path);
        break;
    }
    case Theme::Puzzle: {
        rrect(4, 7, 13, 13, 2);
        p.drawArc(QRectF(8, 2.5, 5, 5), 0, 180 * 16);       // top knob
        p.drawArc(QRectF(15, 11, 5, 5), -90 * 16, 180 * 16); // right knob
        break;
    }
    case Theme::Download: line(12, 3, 12, 15); poly({{7, 10}, {12, 15}, {17, 10}}); poly({{3, 15}, {3, 19}, {5, 21}, {19, 21}, {21, 19}, {21, 15}}); break;
    case Theme::Search: p.drawEllipse(QPointF(11, 11), 7, 7); line(16.5, 16.5, 21, 21); break;
    case Theme::Settings: p.drawEllipse(QPointF(12, 12), 3, 3); p.drawEllipse(QPointF(12, 12), 8, 8); break;
    case Theme::Menu: line(4, 6, 20, 6); line(4, 12, 20, 12); line(4, 18, 20, 18); break;
    case Theme::ChevronDown: poly({{6, 9}, {12, 15}, {18, 9}}); break;
    case Theme::ChevronRight: poly({{9, 6}, {15, 12}, {9, 18}}); break;
    case Theme::Check: poly({{5, 12.5}, {10, 17}, {19, 7}}); break;
    case Theme::Lock: rrect(4, 11, 16, 10, 2); p.drawArc(QRectF(7, 4, 10, 12), 0, 180 * 16); line(7, 10, 7, 11); line(17, 10, 17, 11); break;
    case Theme::Globe: p.drawEllipse(QPointF(12, 12), 9, 9); p.drawEllipse(QRectF(8, 3, 8, 18)); line(3, 12, 21, 12); break;
    case Theme::Folder: poly({{3, 6}, {3, 19}, {21, 19}, {21, 8}, {12, 8}, {10, 5}, {4, 5}, {3, 6}}); break;
    case Theme::Leaf: { QPainterPath path; path.moveTo(5, 19); path.cubicTo(5, 9, 11, 4, 20, 4); path.cubicTo(20, 13, 15, 19, 5, 19); p.drawPath(path); line(5, 19, 13, 11); break; }
    case Theme::Volume: poly({{3, 9}, {7, 9}, {11, 5}, {11, 19}, {7, 15}, {3, 15}, {3, 9}}); p.drawArc(QRectF(11, 8, 6, 8), -60 * 16, 120 * 16); break;
    case Theme::Mute: poly({{3, 9}, {7, 9}, {11, 5}, {11, 19}, {7, 15}, {3, 15}, {3, 9}}); line(16, 9.5, 21, 14.5); line(21, 9.5, 16, 14.5); break;
    default: p.drawEllipse(QPointF(12, 12), 8, 8); break;
    }
    p.restore();
}

bool hasInk(const QPixmap& pm) {
    const QImage im = pm.toImage();
    for (int y = 0; y < im.height(); ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(im.constScanLine(y));
        if (im.format() == QImage::Format_ARGB32 || im.format() == QImage::Format_ARGB32_Premultiplied) {
            for (int x = 0; x < im.width(); ++x) if (qAlpha(row[x]) > 8) return true;
        } else {
            for (int x = 0; x < im.width(); ++x) if (qAlpha(im.pixel(x, y)) > 8) return true;
        }
    }
    return false;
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
    QSvgRenderer* rr = renderer(svg(g, color, strokeWidth));
    static const bool forceFallback = qEnvironmentVariableIsSet("SB_ICON_FALLBACK");   // diagnostics: hand-drawn set only
    if (forceFallback || !rr || !rr->isValid()) { paintFallback(p, g, r, color, strokeWidth); return; }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    rr->render(&p, r);
    p.restore();
}

QPixmap SvgIconFactory::pixmap(Theme::Glyph g, int px, const QColor& color, qreal strokeWidth) {
    const qreal dpr = 2.0;
    QPixmap pm(int(px * dpr), int(px * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        paint(p, g, QRectF(0, 0, px, px), color, strokeWidth);
    }
    if (!hasInk(pm)) {                     // blank raster (QtSvg missing or broken): hand-drawn glyph instead
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paintFallback(p, g, QRectF(0, 0, px, px), color, std::max<qreal>(strokeWidth, 1.6));
    }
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
        {
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            QSvgRenderer* rr = renderer(svg(g, c, stroke, vb));
            if (rr && rr->isValid()) rr->render(&p, QRectF(0, 0, px, px));
        }
        if (!hasInk(pm)) {
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            paintFallback(p, g, QRectF(-1, -1, px + 2, px + 2), c, 24.0 / px);   // ~1 logical px
        }
        return pm;
    };
    QIcon icon(render(color));
    if (activeColor.isValid()) icon.addPixmap(render(activeColor), QIcon::Active);
    return icon;
}

} // namespace sb

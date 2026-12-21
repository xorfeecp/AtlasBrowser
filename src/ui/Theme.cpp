#include "ui/Theme.h"
#include "storage/Database.h"
#include <QApplication>
#include <QDirIterator>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyleHints>
#include <QWidget>
#include <dwmapi.h>

namespace sb {

Theme* Theme::instance() {
    static Theme* t = new Theme;
    return t;
}

static QString pickFamily(const QStringList& wanted) {
    const QStringList have = QFontDatabase::families();
    for (const auto& f : wanted) if (have.contains(f, Qt::CaseInsensitive)) return f;
    return "Segoe UI";
}

void Theme::init() {
    // Bundled static fonts (resources/fonts -> :/fonts): Inter 400/500/600, Plus Jakarta Sans 600/700.
    QDirIterator it(":/fonts", {"*.ttf", "*.otf"}, QDir::Files);
    while (it.hasNext()) QFontDatabase::addApplicationFont(it.next());

    m_header = pickFamily({"Plus Jakarta Sans", "Segoe UI Variable Display", "Segoe UI"});
    m_ui = pickFamily({"Inter", "Segoe UI Variable Text", "Segoe UI"});

    // macOS-like grayscale smoothing: no hinting, tight tracking.
    QFont f(m_ui);
    f.setPixelSize(13);
    f.setHintingPreference(QFont::PreferNoHinting);
    f.setStyleStrategy(QFont::PreferAntialias);
    f.setLetterSpacing(QFont::AbsoluteSpacing, -0.2);
    qApp->setFont(f);

    m_mode = Mode(Database::setting("ui.themeMode", 1).toInt());   // default: Light
    m_mica = Database::setting("ui.mica", false).toBool();
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { recompute(); });
    recompute();
}

void Theme::recompute() {
    const bool sysDark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    m_dark = m_mode == Mode::Dark || (m_mode == Mode::System && sysDark);
    qApp->setStyleSheet(styleSheet());
    emit changed();
}

void Theme::setMode(Mode m) {
    m_mode = m;
    Database::setSetting("ui.themeMode", int(m));
    recompute();
}

void Theme::setMicaEnabled(bool on) {
    m_mica = on;
    Database::setSetting("ui.mica", on);
    recompute();
}

void Theme::setAccent(const QColor& c) {
    if (!c.isValid() || c == m_accent) return;
    m_accent = c;
    recompute();
}

QColor Theme::canvas() const { return m_dark ? QColor("#1b1b1e") : (m_tint.isValid() ? m_tint : QColor("#F9FAFB")); }

QList<Theme::Tint> Theme::spaceTints() {
    return {{"Crisp White", "#F9FAFB"}, {"Warm Sand", "#F7F4F0"}, {"Mist Blue", "#EEF3F9"}, {"Sage", "#EFF5F1"}, {"Soft Lavender", "#F3F0F8"}};
}
int Theme::profileTintIndex(const QString& profileId) {
    return Database::setting("profile.tint." + profileId, -1).toInt();
}
void Theme::setProfileTintIndex(const QString& profileId, int index) {
    Database::setSetting("profile.tint." + profileId, index);
}
void Theme::setTint(const QColor& c) {
    if (c == m_tint || (!c.isValid() && !m_tint.isValid())) return;
    m_tint = c;
    recompute();
}
QColor Theme::surface() const { return m_dark ? QColor("#232327") : QColor("#FFFFFF"); }
QColor Theme::fill() const { return m_dark ? QColor(255, 255, 255, 18) : QColor("#F3F4F6"); }
QColor Theme::fillHover() const { return m_dark ? QColor(255, 255, 255, 30) : QColor("#E5E7EB"); }
QColor Theme::text() const { return m_dark ? QColor("#ECECEF") : QColor("#111318"); }
QColor Theme::text2() const { return m_dark ? QColor("#B4B8C2") : QColor("#5E6472"); }
QColor Theme::muted() const { return m_dark ? QColor("#8C92A0") : QColor("#8C92A0"); }
QColor Theme::hairline() const { return m_dark ? QColor(255, 255, 255, 22) : QColor("#E5E7EB"); }  // crisp 1px hairline
QColor Theme::hover() const { return m_dark ? QColor(255, 255, 255, 18) : QColor("#F3F4F6"); }
QColor Theme::selected() const { return m_dark ? QColor(255, 255, 255, 30) : QColor("#FFFFFF"); }

QFont Theme::headerFont(int px, int weight) const {
    QFont f(m_header); f.setPixelSize(px); f.setWeight(QFont::Weight(weight));
    f.setHintingPreference(QFont::PreferNoHinting); f.setStyleStrategy(QFont::PreferAntialias);
    f.setLetterSpacing(QFont::AbsoluteSpacing, -0.3);
    return f;
}
QFont Theme::uiFont(int px, int weight) const {
    QFont f(m_ui); f.setPixelSize(px); f.setWeight(QFont::Weight(weight));
    f.setHintingPreference(QFont::PreferNoHinting); f.setStyleStrategy(QFont::PreferAntialias);
    f.setLetterSpacing(QFont::AbsoluteSpacing, -0.2);
    return f;
}

void Theme::drawGlyph(QPainter& p, Glyph g, const QRectF& r, const QColor& color) {
    // Icons are authored on a 16x16 grid with a 1.5px round-capped stroke.
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(r.topLeft());
    p.scale(r.width() / 16.0, r.height() / 16.0);
    QPen pen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    auto line = [&](qreal x1, qreal y1, qreal x2, qreal y2) { p.drawLine(QPointF(x1, y1), QPointF(x2, y2)); };
    auto poly = [&](std::initializer_list<QPointF> pts) {
        QPainterPath path; bool first = true;
        for (const auto& pt : pts) { if (first) path.moveTo(pt); else path.lineTo(pt); first = false; }
        p.drawPath(path);
    };
    auto fillBrush = [&] { p.setBrush(color); p.setPen(Qt::NoPen); };
    switch (g) {
    case Back: line(13, 8, 3.5, 8); poly({{7.5, 4}, {3.5, 8}, {7.5, 12}}); break;
    case Forward: line(3, 8, 12.5, 8); poly({{8.5, 4}, {12.5, 8}, {8.5, 12}}); break;
    case Refresh:
        p.drawArc(QRectF(2.5, 2.5, 11, 11), 40 * 16, 280 * 16);
        poly({{10.2, 2.2}, {13, 4.2}, {10.8, 6.6}});
        break;
    case Add: line(8, 3, 8, 13); line(3, 8, 13, 8); break;
    case Close: line(4, 4, 12, 12); line(12, 4, 4, 12); break;
    case Minimize: pen.setWidthF(1.25); p.setPen(pen); line(3.5, 8, 12.5, 8); break;
    case Maximize: pen.setWidthF(1.25); p.setPen(pen); p.drawRoundedRect(QRectF(3.5, 3.5, 9, 9), 1.2, 1.2); break;
    case Restore:
        p.drawRoundedRect(QRectF(3.5, 5.5, 7, 7), 1.5, 1.5);
        poly({{6, 5.5}, {6, 3.5}, {12.5, 3.5}, {12.5, 10}, {10.5, 10}});
        break;
    case Pin: poly({{5.2, 2.8}, {10.8, 2.8}, {10, 7.6}, {12.2, 9.8}, {3.8, 9.8}, {6, 7.6}, {5.2, 2.8}}); line(8, 9.8, 8, 13.5); break;
    case Folder:
        poly({{2.5, 5}, {2.5, 12}, {13.5, 12}, {13.5, 5.5}, {7.5, 5.5}, {6.5, 4}, {2.5, 4}, {2.5, 5}});
        break;
    case Play: fillBrush(); { QPainterPath t; t.moveTo(5, 3.5); t.lineTo(12.5, 8); t.lineTo(5, 12.5); t.closeSubpath(); p.drawPath(t); } break;
    case Pause: fillBrush(); p.drawRoundedRect(QRectF(4, 3.5, 2.8, 9), 1, 1); p.drawRoundedRect(QRectF(9.2, 3.5, 2.8, 9), 1, 1); break;
    case Next: fillBrush(); { QPainterPath t; t.moveTo(3.5, 3.5); t.lineTo(10, 8); t.lineTo(3.5, 12.5); t.closeSubpath(); p.drawPath(t); }
        p.drawRoundedRect(QRectF(11, 3.5, 2, 9), 1, 1); break;
    case Volume: poly({{2.5, 6.5}, {5, 6.5}, {8.5, 3.5}, {8.5, 12.5}, {5, 9.5}, {2.5, 9.5}, {2.5, 6.5}});
        p.drawArc(QRectF(7, 5, 6, 6), -50 * 16, 100 * 16); break;
    case Mute: poly({{2.5, 6.5}, {5, 6.5}, {8.5, 3.5}, {8.5, 12.5}, {5, 9.5}, {2.5, 9.5}, {2.5, 6.5}});
        line(10.5, 6, 13.5, 10); line(13.5, 6, 10.5, 10); break;
    case Search: p.drawEllipse(QRectF(2.5, 2.5, 8, 8)); line(9.2, 9.2, 13.3, 13.3); break;
    case Settings:
        line(2.5, 5, 13.5, 5); line(2.5, 11, 13.5, 11);
        p.setBrush(instance()->canvas());
        p.drawEllipse(QRectF(9.2, 3, 4, 4)); p.drawEllipse(QRectF(2.8, 9, 4, 4));
        break;
    case Menu: line(3, 4.5, 13, 4.5); line(3, 8, 13, 8); line(3, 11.5, 13, 11.5); break;
    case Globe: p.drawEllipse(QRectF(2.5, 2.5, 11, 11)); line(2.5, 8, 13.5, 8);
        p.drawEllipse(QRectF(5.6, 2.5, 4.8, 11)); break;
    case ChevronDown: poly({{4, 6}, {8, 10}, {12, 6}}); break;
    case ChevronRight: poly({{6, 4}, {10, 8}, {6, 12}}); break;
    case Sidebar: p.drawRoundedRect(QRectF(2.25, 2.75, 11.5, 10.5), 2, 2); line(6.25, 2.75, 6.25, 13.25); break;   // panel-left
    case Lock: p.drawRoundedRect(QRectF(3.5, 7, 9, 6), 1.8, 1.8);
        p.drawArc(QRectF(5, 2.8, 6, 6.4), 0, 180 * 16); break;
    case Reading: {   // book-open
        QPainterPath b;
        b.moveTo(8, 4.6); b.cubicTo(6.6, 3.4, 4.6, 3, 2.2, 3.2); b.lineTo(2.2, 12); b.cubicTo(4.6, 11.8, 6.6, 12.2, 8, 13.2);
        b.cubicTo(9.4, 12.2, 11.4, 11.8, 13.8, 12); b.lineTo(13.8, 3.2); b.cubicTo(11.4, 3, 9.4, 3.4, 8, 4.6); b.closeSubpath();
        p.drawPath(b); line(8, 4.6, 8, 13.2);
        break;
    }
    case Camera: p.drawRoundedRect(QRectF(2.5, 4.5, 11, 8), 2, 2); p.drawEllipse(QRectF(5.8, 6.3, 4.4, 4.4)); break;
    case Shield: poly({{8, 2.5}, {13, 4.3}, {12.6, 9}, {8, 13.5}, {3.4, 9}, {3, 4.3}, {8, 2.5}}); break;
    case Eye: p.drawEllipse(QRectF(2, 4.5, 12, 7)); p.drawEllipse(QRectF(6.3, 6.3, 3.4, 3.4)); break;
    case Split: p.drawRoundedRect(QRectF(2.5, 3, 11, 10), 2, 2); line(8, 3, 8, 13); break;
    case Private: p.drawArc(QRectF(3, 4, 10, 8), 0, 180 * 16); line(2, 8, 14, 8); p.drawEllipse(QRectF(4, 9.4, 2.6, 2.6));
        p.drawEllipse(QRectF(9.4, 9.4, 2.6, 2.6)); break;
    case Star: poly({{8, 2.5}, {9.8, 6.2}, {13.8, 6.6}, {10.8, 9.3}, {11.7, 13.3}, {8, 11.2}, {4.3, 13.3}, {5.2, 9.3},
                     {2.2, 6.6}, {6.2, 6.2}, {8, 2.5}}); break;
    case Download: line(8, 2.5, 8, 10); poly({{4.8, 7}, {8, 10.2}, {11.2, 7}}); line(3, 13, 13, 13); break;
    case Boost:     // sliders-horizontal
        line(2.5, 4.5, 13.5, 4.5); line(2.5, 8, 13.5, 8); line(2.5, 11.5, 13.5, 11.5);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(10.2, 4.5), 1.6, 1.6); p.drawEllipse(QPointF(5.6, 8), 1.6, 1.6); p.drawEllipse(QPointF(9, 11.5), 1.6, 1.6);
        break;
    case Puzzle: {  // lucide "puzzle"
        QPainterPath z;
        z.moveTo(3, 6); z.lineTo(5.6, 6); z.cubicTo(5.6, 3.2, 9.4, 3.2, 9.4, 6); z.lineTo(12, 6); z.lineTo(12, 8.4);
        z.cubicTo(14.8, 8.4, 14.8, 12.2, 12, 12.2); z.lineTo(12, 13.5); z.lineTo(3, 13.5); z.lineTo(3, 11.4);
        z.cubicTo(5.6, 11.4, 5.6, 8, 3, 8); z.closeSubpath();
        p.drawPath(z);
        break;
    }
    case Moon: { QPainterPath m; m.moveTo(12.8, 9.6); m.arcTo(QRectF(2.5, 2.5, 11, 11), -30, 300); m.cubicTo(5, 8, 8, 12.4, 12.8, 9.6); p.drawPath(m); break; }
    case Capture:
        poly({{2.5, 5.5}, {2.5, 2.5}, {5.5, 2.5}}); poly({{10.5, 2.5}, {13.5, 2.5}, {13.5, 5.5}});
        poly({{13.5, 10.5}, {13.5, 13.5}, {10.5, 13.5}}); poly({{5.5, 13.5}, {2.5, 13.5}, {2.5, 10.5}});
        p.drawEllipse(QRectF(5.5, 5.5, 5, 5)); break;
    case Zap: p.drawEllipse(QRectF(2.5, 2.5, 11, 11)); line(8, 1.5, 8, 4); line(8, 12, 8, 14.5); line(1.5, 8, 4, 8); line(12, 8, 14.5, 8); break;
    case Home: poly({{2.5, 8}, {8, 3}, {13.5, 8}}); poly({{4, 7}, {4, 13}, {12, 13}, {12, 7}}); break;
    case Copy: p.drawRoundedRect(QRectF(5.5, 5.5, 8, 8), 1.6, 1.6); poly({{3, 10.5}, {2.5, 10.5}, {2.5, 2.5}, {10.5, 2.5}, {10.5, 3}}); break;
    case ExternalLink: poly({{9, 2.5}, {13.5, 2.5}, {13.5, 7}}); line(13.5, 2.5, 7.5, 8.5);
        poly({{11.5, 9.5}, {11.5, 13}, {3, 13}, {3, 4.5}, {6.5, 4.5}}); break;
    case Check: poly({{3.2, 8.4}, {6.4, 11.5}, {12.8, 4.6}}); break;
    case Bookmark: poly({{4, 2.5}, {12, 2.5}, {12, 13.5}, {8, 10.6}, {4, 13.5}, {4, 2.5}}); break;
    case History: p.drawArc(QRectF(2.5, 2.5, 11, 11), 200 * 16, -320 * 16); poly({{8, 5}, {8, 8.2}, {10.2, 9.6}});
        poly({{2.2, 4.4}, {2.8, 7}, {5.2, 6.2}}); break;
    case Swap: line(3, 5.5, 13, 5.5); poly({{10.5, 3}, {13, 5.5}, {10.5, 8}}); line(13, 10.5, 3, 10.5); poly({{5.5, 8}, {3, 10.5}, {5.5, 13}}); break;
    case Fullscreen: poly({{2.5, 6}, {2.5, 2.5}, {6, 2.5}}); poly({{10, 2.5}, {13.5, 2.5}, {13.5, 6}});
        poly({{13.5, 10}, {13.5, 13.5}, {10, 13.5}}); poly({{6, 13.5}, {2.5, 13.5}, {2.5, 10}}); break;
    case Link: p.drawRoundedRect(QRectF(1.8, 5.6, 7.2, 4.8), 2.4, 2.4); p.drawRoundedRect(QRectF(7, 5.6, 7.2, 4.8), 2.4, 2.4); break;
    case Text: poly({{3, 12.5}, {6.6, 3.5}, {10.2, 12.5}}); line(4.4, 9.5, 8.8, 9.5); line(11, 7, 13.5, 7); line(12.2, 7, 12.2, 12.5); break;
    case Sparkle: {   // AI: four-point star + small star
        QPainterPath st;
        st.moveTo(7, 2); st.quadTo(7.6, 6.4, 12, 7); st.quadTo(7.6, 7.6, 7, 12); st.quadTo(6.4, 7.6, 2, 7); st.quadTo(6.4, 6.4, 7, 2);
        p.drawPath(st);
        line(12.5, 10.5, 12.5, 14); line(10.75, 12.25, 14.25, 12.25);
        break;
    }
    case Key: p.drawEllipse(QRectF(2.5, 7.5, 5.5, 5.5)); line(7.2, 8.3, 13.2, 2.8); line(11.2, 4.6, 12.8, 6.2); line(9.6, 6.1, 10.8, 7.3); break;
    case Qr:
        p.drawRoundedRect(QRectF(2.5, 2.5, 4.5, 4.5), 1, 1); p.drawRoundedRect(QRectF(9, 2.5, 4.5, 4.5), 1, 1);
        p.drawRoundedRect(QRectF(2.5, 9, 4.5, 4.5), 1, 1);
        line(9.5, 9.5, 9.5, 10.2); line(12.8, 9.5, 12.8, 10.2); line(11.2, 11.4, 11.2, 12.1); line(9.5, 13.1, 9.5, 13.5); line(12.8, 13.1, 12.8, 13.5);
        break;
    case Undo: poly({{5.5, 3.5}, {2.5, 6.5}, {5.5, 9.5}}); { QPainterPath u; u.moveTo(2.5, 6.5); u.lineTo(9.5, 6.5);
                 u.cubicTo(15, 6.5, 15, 13, 9.5, 13); u.lineTo(6, 13); p.drawPath(u); } break;
    case Keyboard:
        p.drawRoundedRect(QRectF(1.5, 4, 13, 8.5), 1.8, 1.8);
        line(4, 6.8, 4.4, 6.8); line(6.6, 6.8, 7, 6.8); line(9.2, 6.8, 9.6, 6.8); line(11.8, 6.8, 12.2, 6.8); line(5, 9.8, 11, 9.8);
        break;
    case Leaf: { QPainterPath l; l.moveTo(3, 13); l.cubicTo(3, 5, 8, 2.5, 13.5, 2.5); l.cubicTo(13.5, 9, 10, 13, 3, 13); p.drawPath(l);
                 line(3, 13, 9.5, 6.5); break; }
    }
    p.restore();
}

// 2x supersampled backing pixmap, drawn with antialiasing; 1.5px round-capped strokes on a 16px grid.
QIcon Theme::glyph(Glyph g, int px, QColor color) const {
    const bool themed = !color.isValid();
    if (themed) color = m_dark ? QColor("#D1D5DB") : QColor("#374151");     // slate ink
    auto render = [&](const QColor& c) {
        const qreal dpr = 2.0;
        QPixmap pm(int(px * dpr), int(px * dpr));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        drawGlyph(p, g, QRectF(0, 0, px, px), c);
        return pm;
    };
    QIcon icon(render(color));
    if (themed) {
        icon.addPixmap(render(m_dark ? QColor("#6B7280") : QColor("#9CA3AF")), QIcon::Disabled);
        icon.addPixmap(render(m_dark ? QColor("#F9FAFB") : QColor("#111827")), QIcon::Active);
    }
    return icon;
}

QIcon Theme::feedIcon(int px) {
    QPixmap pm(px * 2, px * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor("#F26522"));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(0.5, 0.5, px - 1, px - 1), px * 0.22, px * 0.22);
    QPen pen(Qt::white, px * 0.11, Qt::SolidLine, Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const QPointF o(px * 0.28, px * 0.72);
    p.drawArc(QRectF(o.x() - px * 0.28, o.y() - px * 0.28, px * 0.56, px * 0.56), 0, 90 * 16);
    p.drawArc(QRectF(o.x() - px * 0.48, o.y() - px * 0.48, px * 0.96, px * 0.96), 0, 90 * 16);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(o, px * 0.08, px * 0.08);
    return QIcon(pm);
}

QIcon Theme::letterIcon(const QString& text, const QColor& bg, int px) {
    QPixmap pm(px * 2, px * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(bg);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(0, 0, px, px), px * 0.25, px * 0.25);
    QFont f = instance()->uiFont(int(px * 0.6), QFont::Bold);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(QRectF(0, 0, px, px), Qt::AlignCenter, text.left(1).toUpper());
    return QIcon(pm);
}

QString Theme::styleSheet() const {
    const auto c = [](const QColor& col) { return col.name(QColor::HexArgb); };
    QString s = QStringLiteral(R"(
* { outline: none; }
QDialog:focus, QFrame:focus, QWidget#Main:focus { border: none; }
QWidget#Main { background: %CANVAS%; }
QToolTip { color: %TEXT%; background: %SURFACE%; border: 1px solid %HAIR%; padding: 5px 9px; border-radius: 8px; }
QMenu { background: %SURFACE%; color: %TEXT%; border: 1px solid %HAIR%; border-radius: 12px; padding: 6px; }
QMenu::item { padding: 7px 24px 7px 12px; border-radius: 7px; }
QMenu::item:selected { background: %FILL%; }
QMenu::separator { height: 1px; background: %HAIR%; margin: 5px 8px; }
QScrollBar:vertical { width: 8px; background: transparent; margin: 2px; }
QScrollBar::handle:vertical { background: %HAIR%; border-radius: 3px; min-height: 24px; }
QScrollBar::handle:vertical:hover { background: %MUTED%; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { height: 0; background: none; }
QScrollBar:horizontal { height: 0; }

/* shell */
#Sidebar { background: %CANVAS%; }
#TopBar { background: %CANVAS%; }
#ContentFrame { background: %SURFACE%; border: 1px solid %HAIR%; border-radius: 12px; }
#ContentFrame[split="true"] { background: transparent; border: none; }
#ContentFrame[edge="true"] { border: none; border-radius: 0px; }
#SpaceBar { background: %CANVAS%; border-top: 1px solid %HAIR%; }
#AccountBar { background: %CANVAS%; border-top: 1px solid %HAIR%; }
QWidget#PaneHeader { background: %SURFACE%; border-top-left-radius: 12px; border-top-right-radius: 12px; }
QPushButton#BoostZap { border: 1px solid %HAIR%; border-radius: 8px; background: %FILL%; text-align: left; padding: 6px 12px; font-weight: 500; }
QPushButton#BoostZap:hover { background: %FILLHOVER%; }
QToolButton#Chrome { border: none; border-radius: 8px; padding: 4px; color: %TEXT%; background: transparent; }
QToolButton#Chrome:hover { background: %FILL%; }
QToolButton#Chrome:pressed { background: %FILLHOVER%; }
QToolButton#Chrome:disabled { color: %MUTED%; }
QToolButton#WinClose { border: none; border-radius: 8px; padding: 4px; color: %TEXT%; background: transparent; }
QToolButton#WinClose:hover { background: #FEE2E2; color: #DC2626; }
QToolButton#WinClose:pressed { background: #FECACA; }

/* omnibox / pills */
QLineEdit#Omnibox { background: %SURFACE%; color: %TEXT%; border: 1px solid %HAIR%; border-radius: 8px;
  padding: 0 6px 0 8px; min-height: 26px; max-height: 26px; selection-background-color: #DBEAFE; selection-color: #1E3A8A; }
QLineEdit#Omnibox:hover { border: 1px solid #D1D5DB; }
QLineEdit#Omnibox:focus { background: %SURFACE%; border: 1px solid #93C5FD; }
#Header { background: %CANVAS%; border-bottom: 1px solid %HAIR%; }
QFrame#HeaderDivider { background: %HAIR%; border: none; }
QToolButton#Caption { border: none; border-radius: 0; background: transparent; }
QToolButton#Caption:hover { background: %FILLHOVER%; }
QToolButton#Caption:pressed { background: #D1D5DB; }
QToolButton#CaptionClose { border: none; border-radius: 0; background: transparent; }
QToolButton#CaptionClose:hover { background: #E81123; }
QToolButton#CaptionClose:pressed { background: #F1707A; }
QPushButton#Flat { text-align: left; border: none; border-radius: 8px; padding: 7px 10px; color: %TEXT2%; background: transparent; }
QPushButton#Flat:hover { background: %FILL%; color: %TEXT%; }
QFrame#Card { background: %SURFACE%; border: 1px solid %HAIR%; border-radius: 14px; }
QFrame#MediaPill { background: %SURFACE%; border: 1px solid %HAIR%; border-radius: 10px; }
QListWidget#Popup { background: %SURFACE%; color: %TEXT%; border: 1px solid %HAIR%; border-radius: 12px; padding: 6px; }
QListWidget#Popup::item { border-radius: 8px; }
QSplitter::handle { background: transparent; }
QSplitter, QStackedWidget { outline: none; border: none; }
QToolButton#PinnedTab { border: 1px solid transparent; border-radius: 8px; background: transparent; padding: 0; }
QToolButton#PinnedTab:hover { background: %FILL%; }
QToolButton#PinnedTab:checked { background: %SELECTED%; border: 1px solid %HAIR%; }
QTabBar#TopTabs::tab { background: transparent; color: %TEXT2%; padding: 6px 14px; margin: 4px 2px;
  border-radius: 9px; max-width: 220px; }
QTabBar#TopTabs::tab:selected { background: %SELECTED%; color: %TEXT%; font-weight: 600; }
QTabBar#TopTabs::tab:hover:!selected { background: %FILL%; }

/* dialogs & form controls */
QDialog, QWidget#Dialog { background: %SURFACE%; color: %TEXT%; }
QPlainTextEdit, QTextEdit, QLineEdit, QSpinBox, QComboBox, QTableWidget, QListWidget { background: %FILL%; color: %TEXT%;
  border: 1px solid transparent; border-radius: 8px; padding: 5px 8px; selection-background-color: %ACCENT%; selection-color: white; }
QPlainTextEdit:focus, QTextEdit:focus, QLineEdit:focus, QSpinBox:focus, QComboBox:focus { background: %SURFACE%; border: 1px solid %ACCENT%; }
QComboBox { padding-right: 26px; }
QComboBox::drop-down { border: none; width: 24px; }
QComboBox::down-arrow { image: url(:/icons/chevron-down.svg); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: %SURFACE%; border: 1px solid %HAIR%; border-radius: 10px; padding: 4px;
  selection-background-color: %FILL%; selection-color: %TEXT%; outline: none; }
QPushButton { background: %FILL%; color: %TEXT%; border: none; border-radius: 8px; padding: 7px 14px; }
QPushButton:hover { background: %FILLHOVER%; }
QPushButton:disabled { color: %MUTED%; }
QPushButton#Primary, QPushButton:default { background: %ACCENT%; color: white; border: none; border-radius: 16px; padding: 8px 18px; }
QPushButton#Primary:hover, QPushButton:default:hover { background: %ACCENTHOVER%; }
QPushButton#Primary:disabled { background: %FILLHOVER%; color: %MUTED%; }
QLabel { color: %TEXT%; background: transparent; }
QLabel#Muted { color: %MUTED%; }
QLabel#Section { color: %MUTED%; font-size: 11px; font-weight: 600; }
QCheckBox { color: %TEXT%; spacing: 8px; }
QProgressBar { background: %TRACK%; border: none; border-radius: 2px; max-height: 4px; min-height: 4px; }
QProgressBar::chunk { background: %ACCENT%; border-radius: 2px; }
QHeaderView::section { background: transparent; color: %MUTED%; border: none; padding: 4px 6px; }
QTableWidget { gridline-color: %HAIR%; }

/* settings */
QFrame#SettingsCard { background: %CARD%; border: 1px solid %HAIR%; border-radius: 12px; }
QFrame#NavRail { background: %CANVAS%; border: none; border-right: 1px solid %HAIR%; border-top-left-radius: 14px; border-bottom-left-radius: 14px; }
QPushButton#NavItem { background: transparent; color: %TEXT2%; text-align: left; border-radius: 8px; padding: 8px 10px; font-weight: 500; }
QPushButton#NavItem:hover { background: %FILL%; }
QPushButton#NavItem:checked { background: %TRACK%; color: %TEXT%; font-weight: 600; }
)");
    s.replace("%CANVAS%", c(canvas())).replace("%SURFACE%", c(surface())).replace("%FILLHOVER%", c(fillHover()))
     .replace("%FILL%", c(fill())).replace("%TEXT2%", c(text2())).replace("%TEXT%", c(text())).replace("%MUTED%", c(muted()))
     .replace("%HAIR%", c(hairline())).replace("%SELECTED%", c(selected()))
     .replace("%ACCENTHOVER%", c(accent().darker(112))).replace("%ACCENT%", c(accent()))
     .replace("%TRACK%", c(m_dark ? QColor(255, 255, 255, 36) : QColor("#E9EAEE")))
     .replace("%CARD%", c(m_dark ? QColor(255, 255, 255, 10) : QColor("#F9F9FB")));
    return s;
}

void Theme::applyWindowEffects(QWidget* w) const {
    const HWND hwnd = reinterpret_cast<HWND>(w->winId());
    const BOOL dark = m_dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof dark);
    // Rounded corners (Windows 11)
    const int round = 2; /*DWMWCP_ROUND*/
    { const COLORREF border = dark ? RGB(0x2A, 0x2D, 0x34) : RGB(0xE5, 0xE7, 0xEB);   // no accent colour bleeds into the frame
      DwmSetWindowAttribute(hwnd, 34 /*DWMWA_BORDER_COLOR*/, &border, sizeof border); }
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &round, sizeof round);
    // Mica backdrop. DWMWA_SYSTEMBACKDROP_TYPE = 38; 2 = Mica, 1 = none.
    const int backdrop = m_mica ? 2 : 1;
    DwmSetWindowAttribute(hwnd, 38, &backdrop, sizeof backdrop);
    if (m_mica) {
        MARGINS m{-1, -1, -1, -1};
        DwmExtendFrameIntoClientArea(hwnd, &m);
    } else {
        // Paint the caption in the sidebar colour (Windows 11 22000+)
        const QColor s = sidebar();
        const COLORREF cap = RGB(s.red(), s.green(), s.blue());
        DwmSetWindowAttribute(hwnd, 35 /*DWMWA_CAPTION_COLOR*/, &cap, sizeof cap);
    }
}

} // namespace sb

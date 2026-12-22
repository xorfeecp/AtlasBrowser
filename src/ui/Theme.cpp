#include "ui/Theme.h"
#include "ui/SvgIconFactory.h"
#include "ui/design/SmoothSurfaces.h"
#include <QHash>
#include "storage/Database.h"
#include "app/Edition.h"
#include <algorithm>
#include <cmath>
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
    // One typeface everywhere: Windows' own Segoe UI Variable (Windows 11; Segoe UI on Windows 10). It is drawn by
    // DirectWrite with the system's ClearType and hinting, so it is crisp at 12-14 px, where the bundled Inter drawn
    // without hinting and with tightened tracking looked soft and smeared. The optical sizes do the rest: "Text" for
    // interface sizes, "Display" for headings. Nothing is bundled, so there is no font licence to carry.
    // MiSans when the build carries it (their choice); Windows' Segoe UI Variable otherwise.
    m_baseUi = pickFamily({"MiSans", "MiSans Normal", "Segoe UI Variable Text", "Segoe UI Variable", "Segoe UI"});
    m_header = m_baseUi.startsWith("MiSans") ? m_baseUi : pickFamily({"Segoe UI Variable Display", "Segoe UI Variable", "Segoe UI"});
    applyFonts();

    m_mode = Mode(Database::setting("ui.themeMode", 0).toInt());   // default: follow Windows
    m_mica = Database::setting("ui.mica", false).toBool();
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { recompute(); });
    recompute();
}

void Theme::recompute() {
    const bool sysDark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    m_dark = m_mode == Mode::Dark || (m_mode == Mode::System && sysDark);
    const QColor oldCanvas = m_pal.canvas;
    buildTokens();
    const QString sheet = styleSheet();
    if (sheet == m_sheet) {                 // only the canvas tint moved: repaint, don't re-style
        if (oldCanvas != m_pal.canvas) emit canvasChanged();
        return;
    }
    m_sheet = sheet;
    qApp->setStyleSheet(sheet);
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

QList<Theme::Tint> Theme::spaceTints() {
    return {{"Crisp White", "#F6F7F9"}, {"Warm Sand", "#F7F4F0"}, {"Mist Blue", "#EEF3F9"}, {"Sage", "#EFF5F1"}, {"Soft Lavender", "#F3F0F8"}};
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

// ---------------------------------------------------------------------------------------------- tokens
QList<Theme::Preset> Theme::presets() {
    //            canvas     surface    text       text2      hairline   accent
    return {
        // Atlas (default, every edition): cool paper and white cards with one clear blue in light; deep navy in dark.
        {"atlas", "Atlas",
         {"#EDF1F6", "#FFFFFF", "#0F172A", "#5B6476", "#E1E6EE", "#2F6BFF"},
         {"#0B1020", "#131A2B", "#E8EDF7", "#97A3BA", "#222B40", "#5B8CFF"},
         {"#E6EDF9", "#F3F5F9", "#141C33", "#0B1020"}},
        // Meridian: the 0.4 look, warm stone and graphite with one restrained violet.
        {"meridian", "Meridian",
         {"#EFEEEB", "#FFFFFF", "#18181B", "#5D5D66", "#E2E1DD", "#6E56CF"},
         {"#151517", "#1D1D20", "#EDEDEF", "#A1A1AA", "#2B2B30", "#A08CF8"},
         {"#F3F1ED", "#ECEAE5", "#1A191D", "#131315"}},
        {"aurora", "Aurora",
         {"#F3F6FA", "#FFFFFF", "#0B1324", "#43506B", "#E2E8F0", "#6366F1"},
         {"#0A1020", "#121A2E", "#E8EEFC", "#9FB0D0", "#22304D", "#818CF8"},
         {"#E0F2FE", "#EEF2FF", "#0B3B4F", "#1E1B4B"}},
        {"midnight", "Midnight",
         {"#F4F6FB", "#FFFFFF", "#0B1220", "#46536B", "#E3E8F0", "#2563EB"},
         {"#070B16", "#0F1526", "#E6ECF8", "#94A3C0", "#1C2540", "#3B82F6"},
         {"#DBEAFE", "#F4F6FB", "#0B1430", "#070B16"}},
        {"sunset", "Sunset",
         {"#FFF8F3", "#FFFFFF", "#1F140E", "#6B5244", "#F1E4DA", "#EA580C"},
         {"#17100D", "#211814", "#F7ECE5", "#C2A897", "#3A2A22", "#FB923C"},
         {"#FFE4D6", "#FDE2E4", "#3B1D16", "#17100D"}},
        {"sage", "Sage",
         {"#F4F7F3", "#FFFFFF", "#111A14", "#4C5D52", "#E1E8E2", "#15803D"},
         {"#0E1410", "#161E18", "#E7F0E9", "#A2B5A8", "#243029", "#22C55E"},
         {"#DCFCE7", "#F4F7F3", "#10261A", "#0E1410"}},
        {"graphite", "Graphite",
         {"#F5F5F6", "#FFFFFF", "#111113", "#52525B", "#E4E4E7", "#3F3F46"},
         {"#111113", "#1A1A1D", "#EDEDEF", "#A1A1AA", "#2A2A2E", "#A1A1AA"},
         {"#E4E4E7", "#F5F5F6", "#1A1A1D", "#111113"}},
    };
}

QList<QPair<QString, QString>> Theme::accentChoices() {
    return {{"Violet", "#7C3AED"}, {"Indigo", "#4F46E5"}, {"Blue", "#2563EB"}, {"Teal", "#0D9488"},
            {"Green", "#16A34A"}, {"Orange", "#EA580C"}, {"Pink", "#DB2777"}};
}

static QColor mix(const QColor& a, const QColor& b, double t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

static double luminance(const QColor& c) {
    auto ch = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * ch(c.redF()) + 0.7152 * ch(c.greenF()) + 0.0722 * ch(c.blueF());
}

double Theme::contrast(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// Protected token: text must stay readable whatever the custom colours are.
static QColor readableOn(const QColor& want, const QColor& bg, double ratio) {
    if (Theme::contrast(want, bg) >= ratio) return want;
    const QColor toward = luminance(bg) > 0.4 ? QColor("#000000") : QColor("#FFFFFF");
    for (double t = 0.1; t <= 1.0; t += 0.1) {
        const QColor c = mix(want, toward, t);
        if (Theme::contrast(c, bg) >= ratio) return c;
    }
    return toward;
}

QString Theme::accentChoice() const { return Database::setting("appearance.accent").toString(); }
void Theme::setAccentChoice(const QString& hex) {
    if (hex.isEmpty()) Database::exec("DELETE FROM settings WHERE key='appearance.accent'");
    else Database::setSetting("appearance.accent", hex);
    recompute();
}

void Theme::setPreset(const QString& id) {
    Database::setSetting("appearance.preset", id);
    recompute();
}

QVariant Theme::custom(const QString& key) const {
    if (!EditionManager::instance()->allows(Feature::CustomTheme)) return {};
    return EditionManager::instance()->setting("appearance.custom." + key);
}

void Theme::setCustom(const QString& key, const QVariant& value) {
    if (!value.isValid() || (value.typeId() == QMetaType::QString && value.toString().isEmpty()))
        Database::exec("DELETE FROM settings WHERE key=?", {"appearance.custom." + key});
    else
        Database::setSetting("appearance.custom." + key, value);
    if (key == "font") applyFonts();
    recompute();
}

void Theme::resetAppearance() {
    // Only appearance: never bookmarks, history, sessions or other data.
    Database::exec("DELETE FROM settings WHERE key LIKE 'appearance.%' AND key <> 'appearance.reduceMotion'");
    Database::exec("DELETE FROM settings WHERE key IN ('ui.themeMode','ui.mica')");
    m_mode = Mode::System;
    m_mica = false;
    applyFonts();
    recompute();
}

QString Theme::backgroundImage() const { return custom("background").toString(); }

int Theme::motion(int nominalMs) const { return EditionManager::instance()->motion(nominalMs); }

void Theme::applyFonts() {
    m_ui = m_baseUi;
    const QString want = custom("font").toString();
    // Inter and Plus Jakarta Sans were earlier choices: they no longer ship, so a saved pick falls back to the default.
    if (!want.isEmpty() && !want.startsWith("Inter") && !want.startsWith("Plus Jakarta")
        && QFontDatabase::families().contains(want, Qt::CaseInsensitive)) m_ui = want;
    qApp->setFont(tuned(QFont(m_ui), 13, QFont::Normal));
}

void Theme::buildTokens() {
    auto* em = EditionManager::instance();
    const Edition ed = em->edition();
    Palette p;
    Metrics m;
    {
        // Minimal shares the design: editions differ in features and effects, not in how well Atlas is drawn.
        (void)ed;
        QString pid = em->setting("appearance.preset").toString();
        const auto all = presets();
        Preset pr = all.first();
        for (const auto& x : all) if (x.id == pid) pr = x;
        m_preset = pr.id;
        const char* const* c = m_dark ? pr.dark : pr.light;
        p.canvas = QColor(c[0]); p.surface = QColor(c[1]); p.text = QColor(c[2]); p.text2 = QColor(c[3]);
        p.hairline = QColor(c[4]); p.accent = QColor(c[5]);
        // Premium overrides (each one individually resettable)
        if (em->allows(Feature::CustomTheme)) {
            const QColor cc(custom("canvas").toString()), cs(custom("surface").toString()), ct(custom("text").toString());
            if (cc.isValid()) p.canvas = cc;
            if (cs.isValid()) p.surface = cs;
            if (ct.isValid()) p.text = ct;
        }
        p.surface2 = mix(p.surface, p.canvas, 0.5);
        p.fill = m_dark ? QColor(255, 255, 255, 16) : mix(p.canvas, p.text, 0.035);
        p.fillHover = m_dark ? QColor(255, 255, 255, 28) : mix(p.canvas, p.text, 0.075);
        p.hover = p.fill;
        p.selected = m_dark ? QColor(255, 255, 255, 26) : p.surface;
        // Quieter than text2, but still readable as small text: 4.5:1 on the canvas (WCAG AA), lightened only that far.
        p.muted = p.text2;
        for (qreal t = 0.35; t > 0.0; t -= 0.025)
            if (contrast(mix(p.text2, p.canvas, t), p.canvas) >= 4.5) { p.muted = mix(p.text2, p.canvas, t); break; }
        p.track = m_dark ? QColor(255, 255, 255, 34) : mix(p.canvas, p.text, 0.09);
        p.card = m_dark ? QColor(255, 255, 255, 8) : mix(p.surface, p.canvas, 0.6);
        p.ntpTop = QColor(m_dark ? pr.ntp[2] : pr.ntp[0]);
        p.ntpBottom = QColor(m_dark ? pr.ntp[3] : pr.ntp[1]);
        if (ed == Edition::Premium) m = {8, 10, 12, 16, 32, 32, 8, true, true};
        else m = {8, 10, 12, 16, 32, 32, 8, ed != Edition::Minimal, false};
        if (em->allows(Feature::CustomTheme)) {
            const QVariant r = custom("radius");
            if (r.isValid()) {
                const double k = std::clamp(r.toDouble(), 0.0, 2.0);
                m.radiusSm = int(std::round(m.radiusSm * k)); m.radiusMd = int(std::round(m.radiusMd * k));
                m.radiusLg = int(std::round(m.radiusLg * k)); m.radiusXl = int(std::round(m.radiusXl * k));
            }
            const QString dens = custom("density").toString();
            if (dens == "compact") { m.controlH -= 4; m.rowH -= 4; }
            else if (dens == "comfortable") { m.controlH += 4; m.rowH += 4; }
            const QVariant g = custom("gradients");
            if (g.isValid()) m.gradients = g.toBool();
        }
    }
    // Accent: basic choice (every edition), then Premium's free colour.
    const QColor choice(accentChoice());
    if (choice.isValid()) p.accent = choice;
    if (em->allows(Feature::CustomTheme)) {
        const QColor ca(custom("accent").toString());
        if (ca.isValid()) p.accent = ca;
    }
    if (m_dark && luminance(p.accent) < 0.08) p.accent = p.accent.lighter(150);       // keep dark-mode accents visible
    // ---- protected tokens
    p.text = readableOn(p.text, p.surface, 7.0);
    p.text2 = readableOn(p.text2, p.surface, 4.5);
    p.accentHover = m_dark ? p.accent.lighter(112) : p.accent.darker(110);
    p.accentSoft = m_dark ? QColor(p.accent.red(), p.accent.green(), p.accent.blue(), 46) : mix(p.surface, p.accent, 0.12);
    p.accentText = contrast(QColor("#FFFFFF"), p.accent) >= 3.0 ? QColor("#FFFFFF") : QColor("#0F172A");
    p.success = m_dark ? QColor("#34D399") : QColor("#059669");
    p.warning = m_dark ? QColor("#FBBF24") : QColor("#D97706");
    p.danger = m_dark ? QColor("#F87171") : QColor("#DC2626");
    m.controlH = std::max(m.controlH, 24);
    m.rowH = std::max(m.rowH, 26);
    if (em->leanActive()) { m.shadows = false; m.gradients = false; }
    // The Space's colour tints only the canvas (painted by MainWindow). Every other token comes from the untinted
    // canvas, so switching Spaces never rebuilds the style sheet: that rebuild re-styled every widget (230-300 ms).
    p.canvasBase = p.canvas;
    if (m_tint.isValid()) p.canvas = mix(p.canvas, m_tint, m_dark ? 0.10 : 0.16);
    m_pal = p;
    m_met = m;
}

// System rendering: DirectWrite's default hinting and ClearType, normal tracking. Pixel sizes keep text the same
// physical size at every scale factor.
QFont Theme::tuned(QFont f, int px, int weight) {
    f.setPixelSize(px);
    f.setWeight(QFont::Weight(weight));
    f.setHintingPreference(QFont::PreferDefaultHinting);
    f.setStyleStrategy(QFont::PreferDefault);
    f.setLetterSpacing(QFont::PercentageSpacing, 100);
    return f;
}
// ---- one type scale for all of Atlas
// Every font in the app comes through uiFont / headerFont, so the scale lives here rather than in each widget:
//   11 caption · 12 footnote · 13 body · 15 callout · 17 headline · 20 title 2 · 26 title 1 · 34+ display
// Requested sizes snap to the nearest step (nothing below 11 px), weights stay light: Regular for text, Medium for
// small emphasis, Semibold for headings; Bold only at display sizes. Letter spacing tightens a little on large sizes
// and opens a little on the smallest, as Apple's and Microsoft's own type ramps do.
static int typeStep(int px) {
    static const int steps[] = {11, 12, 13, 15, 17, 20, 26, 34};
    if (px <= 11) return 11;
    if (px >= 34) return px;                       // display sizes (New Tab name, clock) as asked
    int best = steps[0];
    for (int s : steps) if (std::abs(s - px) < std::abs(best - px) || (std::abs(s - px) == std::abs(best - px) && s > best)) best = s;
    return best;
}
static int typeWeight(int px, int weight) {
    if (weight >= QFont::Bold && px < 26) return QFont::DemiBold;          // no bold UI text
    if (weight >= QFont::DemiBold && px <= 12) return QFont::Medium;       // small semibold reads heavy on Windows
    return weight;
}
// MiSans may register each weight as a family of its own ("MiSans Medium"); ask for that one when it is so.
static QString weighted(const QString& family, int weight) {
    if (!family.startsWith("MiSans") || QFontDatabase::styles("MiSans").contains("Medium")) return family;
    static const QStringList have = QFontDatabase::families();
    const char* name = weight >= QFont::Bold ? "MiSans Bold" : weight >= QFont::DemiBold ? "MiSans Semibold"
                     : weight >= QFont::Medium ? "MiSans Medium" : "MiSans Regular";
    return have.contains(name) ? QString(name) : family;
}
static QFont typed(const QString& family, int px, int weight) {
    const int size = typeStep(px);
    QFont f = Theme::tuned(QFont(weighted(family, typeWeight(size, weight))), size, typeWeight(size, weight));
    if (size >= 20) f.setLetterSpacing(QFont::PercentageSpacing, 98.5);
    else if (size <= 11) f.setLetterSpacing(QFont::AbsoluteSpacing, 0.2);
    return f;
}
QFont Theme::headerFont(int px, int weight) const {
    // Display optical size from 18 px up; below that the Text cut reads better.
    return typed(typeStep(px) >= 18 ? m_header : m_ui, px, weight);
}
QFont Theme::uiFont(int px, int weight) const { return typed(m_ui, px, weight); }

void Theme::drawGlyph(QPainter& p, Glyph g, const QRectF& r, const QColor& color) {
    SvgIconFactory::paint(p, g, r, color);
}

// Lucide SVGs via QSvgRenderer onto 2x HiDPI pixmaps (32x32 backing buffer for a 16x16 icon).
QIcon Theme::glyph(Glyph g, int px, QColor color) const {
    // Icons are requested on every chrome rebuild: render each (glyph, size, colour, theme) once.
    static QHash<QString, QIcon> cache;
    const QString key = QStringLiteral("%1/%2/%3/%4").arg(int(g)).arg(px).arg(color.isValid() ? color.name(QColor::HexArgb) : QString()).arg(m_dark);
    if (auto it = cache.constFind(key); it != cache.constEnd()) return *it;
    if (cache.size() > 2000) cache.clear();
    QIcon built = glyphUncached(g, px, color);
    cache.insert(key, built);
    return built;
}

QIcon Theme::glyphUncached(Glyph g, int px, QColor color) const {
    const bool themed = !color.isValid();
    if (themed) color = m_dark ? QColor("#D1D5DB") : QColor("#374151");     // slate ink
    auto render = [&](const QColor& c) {
        return SvgIconFactory::pixmap(g, px, c);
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
    if (text.trimmed().isEmpty()) {   // a colour swatch: a round dot, as the Spaces show it in the sidebar
        const qreal d = px * 0.62;
        p.drawEllipse(QRectF((px - d) / 2, (px - d) / 2, d, d));
        return QIcon(pm);
    }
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
QWidget#Main { background: transparent; }
QToolTip { color: %TEXT%; background: %SURFACE%; border: %POPBORDER%; padding: 5px 9px; border-radius: 0; }
QMenu { background: transparent; color: %TEXT%; border: none; padding: 6px; margin: 8px 10px 12px 10px; }
QMenu::item { padding: 7px 24px 7px 12px; border-radius: 6px; }
QMenu::item:selected { background: %FILL%; }
QMenu::item:disabled { color: %MUTED%; }
QMenu::separator { height: 1px; background: %HAIR%; margin: 5px 8px; }
QMenu::right-arrow { image: url(:/icons/chevron-right.svg); width: 12px; height: 12px; margin-right: 6px; }
QScrollBar:vertical { width: 8px; background: transparent; margin: 2px; }
QScrollBar::handle:vertical { background: %HAIR%; border-radius: 3px; min-height: 24px; }
QScrollBar::handle:vertical:hover { background: %MUTED%; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { height: 0; background: none; }
QScrollBar:horizontal { height: 0; }

/* shell */
#Sidebar { background: transparent; }
#TopBar { background: transparent; }
/* the tab list sits straight on the chrome surface: no white inner box (QTreeWidget's default base colour) */
QTreeWidget#Tree, QTreeWidget#Tree > QWidget { background: transparent; border: none; }
/* #ContentFrame is painted by RoundedSurface (antialiased 12px card); QSS would clip its corners without AA */
#ContentFrame { background: transparent; border: none; }
#SpaceBar { background: transparent; border-top: 1px solid %HAIR%; }
#AccountBar { background: transparent; border: none; }
QWidget#PaneHeader { background: %SURFACE%; border-top-left-radius: 9px; border-top-right-radius: 9px; }
QPushButton#BoostZap { border: 1px solid transparent; border-radius: 8px; background: transparent; text-align: left; padding: 6px 12px; font-weight: 500; }
QPushButton#BoostZap:hover { background: transparent; }
QToolButton#Chrome { border: none; border-radius: 8px; padding: 4px; color: %TEXT%; background: transparent; }
QToolButton#Chrome:hover { background: transparent; }
QToolButton#Chrome:pressed { background: transparent; }
QToolButton#Chrome:disabled { color: %MUTED%; }
QToolButton#WinClose { border: none; border-radius: 8px; padding: 4px; color: %TEXT%; background: transparent; }
QToolButton#WinClose:hover { background: transparent; color: #DC2626; }
QToolButton#WinClose:pressed { background: transparent; }

/* omnibox / pills */
/* the pill itself is painted by RoundedSurface (10px, antialiased); QSS only lays out the text */
QLineEdit#Omnibox { background: transparent; color: %TEXT%; border: 1px solid transparent; border-radius: 10px;
  padding: 0 6px 0 8px; min-height: 26px; max-height: 26px; selection-background-color: #DBEAFE; selection-color: #1E3A8A; }
QLineEdit#Omnibox:hover, QLineEdit#Omnibox:focus { background: transparent; border: 1px solid transparent; }
/* one continuous chrome surface: no divider under the header, the page card carries its own border */
#Header { background: transparent; border: none; }
QFrame#HeaderDivider { background: %HAIR%; border: none; }
QToolButton#Caption { border: none; border-radius: 0; background: transparent; }
QToolButton#Caption:hover { background: transparent; }
QToolButton#Caption:pressed { background: transparent; }
QToolButton#CaptionClose { border: none; border-radius: 0; background: transparent; }
QToolButton#CaptionClose:hover { background: transparent; }
QToolButton#CaptionClose:pressed { background: transparent; }
QPushButton#Flat { text-align: left; border: none; border-radius: 8px; padding: 7px 10px; color: %TEXT2%; background: transparent; }
QPushButton#Flat:hover { background: transparent; color: %TEXT%; }
QFrame#Card { background: transparent; border: 1px solid transparent; border-radius: 14px; }
QListWidget#Popup { background: %SURFACE%; color: %TEXT%; border: 1px solid %HAIR%; border-radius: 12px; padding: 6px; }
QListWidget#Popup::item { border-radius: 8px; }
QSplitter::handle { background: transparent; }
QSplitter, QStackedWidget { outline: none; border: none; }
QToolButton#PinnedTab { border: 1px solid transparent; border-radius: 8px; background: transparent; padding: 0; }
QToolButton#PinnedTab:hover { background: transparent; }
QToolButton#PinnedTab:checked { background: transparent; border: 1px solid transparent; }
QTabBar#TopTabs::tab { background: transparent; color: %TEXT2%; padding: 6px 14px; margin: 4px 2px;
  border-radius: 9px; max-width: 220px; }
QTabBar#TopTabs::tab:selected { background: %SELECTED%; color: %TEXT%; font-weight: 500; }
QTabBar#TopTabs::tab:hover:!selected { background: %FILL%; }

/* dialogs & form controls */
QDialog, QWidget#Dialog { background: %SURFACE%; color: %TEXT%; }
QPlainTextEdit, QTextEdit, QTableWidget, QListWidget { background: %FILL%; color: %TEXT%;
  border: 1px solid transparent; border-radius: 8px; padding: 5px 8px; selection-background-color: %ACCENT%; selection-color: white; }
QLineEdit, QSpinBox, QComboBox { background: transparent; color: %TEXT%;
  border: 1px solid transparent; border-radius: 8px; padding: 5px 8px; selection-background-color: %ACCENT%; selection-color: white; }
QPlainTextEdit:focus, QTextEdit:focus { background: %SURFACE%; border: 1px solid %ACCENT%; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { background: transparent; border: 1px solid transparent; }
QComboBox { padding-right: 26px; }
QComboBox::drop-down { border: none; width: 24px; }
QComboBox::down-arrow { image: url(:/icons/chevron-down.svg); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: %SURFACE%; border: %POPBORDER%; border-radius: 0; padding: 4px;
  selection-background-color: %FILL%; selection-color: %TEXT%; outline: none; }
QPushButton { background: transparent; color: %TEXT%; border: none; border-radius: 8px; padding: 7px 14px; }
QPushButton:hover { background: transparent; }
QPushButton:disabled { color: %MUTED%; }
QPushButton#Primary, QPushButton:default { background: transparent; color: white; border: none; border-radius: 16px; padding: 8px 18px; }
QPushButton#Primary:hover, QPushButton:default:hover { background: transparent; }
QPushButton#Primary:disabled { background: transparent; color: %MUTED%; }
QLabel { color: %TEXT%; background: transparent; }
QLabel#Muted { color: %MUTED%; }
QLabel#Section { color: %MUTED%; font-size: 11px; font-weight: 500; letter-spacing: 0.3px; }
QCheckBox { color: %TEXT%; spacing: 8px; }
QProgressBar { background: %TRACK%; border: none; border-radius: 2px; max-height: 4px; min-height: 4px; }
QProgressBar::chunk { background: %ACCENT%; border-radius: 2px; }
QHeaderView::section { background: transparent; color: %MUTED%; border: none; padding: 4px 6px; }
QTableWidget { gridline-color: %HAIR%; }

/* settings */
QFrame#SettingsCard { background: transparent; border: 1px solid transparent; border-radius: 12px; }
QFrame#NavRail { background: %CANVASBASE%; border: none; border-right: 1px solid %HAIR%; border-top-left-radius: 14px; border-bottom-left-radius: 14px; }
QPushButton#NavItem { background: transparent; color: %TEXT2%; text-align: left; border-radius: 8px; padding: 8px 10px; font-weight: 400; }
QPushButton#NavItem:hover { background: transparent; }
QPushButton#NavItem:checked { background: transparent; color: %TEXT%; font-weight: 500; }

/* ---- redesign components (Balanced / Premium tokens; Minimal maps to the classic values) */
QPushButton#Primary { border-radius: %RPRIMARY%px; min-height: %CTRLH%px; padding: 0 16px; color: %ACCENTTEXT%; font-weight: 500; }
QPushButton#Secondary { background: transparent; color: %TEXT%; border: 1px solid transparent; border-radius: %RMD%px; min-height: %CTRLH%px; padding: 0 14px; }
QPushButton#Secondary:hover { background: transparent; }
QPushButton#Ghost { background: transparent; color: %TEXT2%; border: none; border-radius: %RMD%px; min-height: %CTRLH%px; padding: 0 12px; }
QPushButton#Ghost:hover { background: transparent; color: %TEXT%; }
QPushButton#Danger { background: transparent; color: white; border: none; border-radius: %RMD%px; min-height: %CTRLH%px; padding: 0 16px; font-weight: 600; }
QPushButton#Chip { background: transparent; color: %TEXT2%; border: 1px solid transparent; border-radius: 13px; padding: 4px 12px; }
QPushButton#Chip:hover { background: transparent; color: %TEXT%; }
QPushButton#Chip:checked { background: transparent; color: %ACCENT%; border: 1px solid transparent; font-weight: 600; }
QFrame#RdCard { background: transparent; border: 1px solid transparent; border-radius: %RLG%px; }
QFrame#RdCardSoft { background: transparent; border: 1px solid transparent; border-radius: %RLG%px; }
QFrame#RdRow { background: transparent; border: none; border-bottom: 1px solid %HAIR%; }
QLabel#H1 { font-size: 26px; font-weight: 600; color: %TEXT%; }
QLabel#H2 { font-size: 20px; font-weight: 600; color: %TEXT%; }
QLabel#H3 { font-size: 17px; font-weight: 600; color: %TEXT%; }
QLabel#Body { font-size: 14px; color: %TEXT%; }
QLabel#Sub { font-size: 13px; color: %TEXT2%; }
QLabel#Caption { font-size: 12px; color: %MUTED%; }
QLabel#Badge { background: transparent; color: %ACCENT%; border-radius: 9px; padding: 2px 8px; font-size: 11px; font-weight: 500; }
QLineEdit#Search { background: transparent; border: 1px solid transparent; border-radius: %RMD%px; padding: 0 10px; min-height: %CTRLH%px; }
QLineEdit#Search:focus { background: transparent; border: 1px solid transparent; }
QListWidget#RdList { background: transparent; border: none; padding: 0; }
QListWidget#RdList::item { border-radius: %RMD%px; padding: 6px 8px; color: %TEXT%; }
QListWidget#RdList::item:hover { background: %FILL%; }
QListWidget#RdList::item:selected { background: %ACCENTSOFT%; color: %TEXT%; }
QTreeWidget#RdTree { background: transparent; border: none; }
QTreeWidget#RdTree::item { min-height: %ROWH%px; border-radius: %RSM%px; color: %TEXT%; }
QTreeWidget#RdTree::item:hover { background: %FILL%; }
QTreeWidget#RdTree::item:selected { background: %ACCENTSOFT%; color: %TEXT%; }
QScrollArea#RdScroll, QScrollArea#RdScroll > QWidget > QWidget { background: transparent; border: none; }
QSlider::groove:horizontal { height: 4px; background: %TRACK%; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %ACCENT%; border-radius: 2px; }
QSlider::handle:horizontal { width: 16px; height: 16px; margin: -6px 0; border-radius: 8px; background: %SURFACE%; border: 2px solid %ACCENT%; }
QRadioButton, QCheckBox { color: %TEXT%; }
)");
    const auto& p = m_pal;
    const auto& m = m_met;
    s.replace("%CANVASBASE%", c(p.canvasBase)).replace("%CANVAS%", c(p.canvasBase)).replace("%SURFACE%", c(p.surface)).replace("%FILLHOVER%", c(p.fillHover))
     .replace("%FILL%", c(p.fill)).replace("%TEXT2%", c(p.text2)).replace("%TEXT%", c(p.text)).replace("%MUTED%", c(p.muted))
     .replace("%HAIR%", c(p.hairline)).replace("%SELECTED%", c(p.selected))
     .replace("%ACCENTHOVER%", c(p.accentHover)).replace("%ACCENTSOFT%", c(p.accentSoft)).replace("%ACCENTTEXT%", c(p.accentText))
     .replace("%POPBORDER%", SmoothSurfaces::roundedWindows() ? QStringLiteral("none") : QStringLiteral("1px solid %1").arg(c(p.hairline)))
     .replace("%ACCENT%", c(p.accent)).replace("%DANGER%", c(p.danger))
     .replace("%TRACK%", c(p.track)).replace("%CARD%", c(p.card))
     .replace("%RSM%", QString::number(m.radiusSm)).replace("%RMD%", QString::number(m.radiusMd))
     .replace("%RLG%", QString::number(m.radiusLg)).replace("%CTRLH%", QString::number(m.controlH))
     .replace("%ROWH%", QString::number(m.rowH))
     .replace("%RPRIMARY%", QString::number(EditionManager::instance()->is(Edition::Minimal) ? 16 : m.radiusMd));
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

#include "ui/Theme.h"
#include "ui/SvgIconFactory.h"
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
    // Bundled static fonts (resources/fonts -> :/fonts): Inter 400/500/600, Plus Jakarta Sans 600/700.
    QDirIterator it(":/fonts", {"*.ttf", "*.otf"}, QDir::Files);
    while (it.hasNext()) QFontDatabase::addApplicationFont(it.next());

    // Minimal keeps the original pairing (Plus Jakarta Sans headings); Balanced and Premium use Inter throughout.
    m_baseUi = pickFamily({"Inter", "Segoe UI Variable Text", "Segoe UI"});
    m_header = EditionManager::instance()->is(Edition::Minimal)
        ? pickFamily({"Plus Jakarta Sans", "Segoe UI Variable Display", "Segoe UI"}) : m_baseUi;
    applyFonts();          // macOS-like grayscale smoothing: no hinting, tight tracking; Premium may pick another family

    m_mode = Mode(Database::setting("ui.themeMode", 0).toInt());   // default: follow Windows
    m_mica = Database::setting("ui.mica", false).toBool();
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] { recompute(); });
    recompute();
}

void Theme::recompute() {
    const bool sysDark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    m_dark = m_mode == Mode::Dark || (m_mode == Mode::System && sysDark);
    buildTokens();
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
        {"atlas", "Atlas",
         {"#F7F7FB", "#FFFFFF", "#0F172A", "#475569", "#E5E7EB", "#7C3AED"},
         {"#0E0F1A", "#171827", "#EEF0F8", "#A6ACC2", "#262840", "#8B5CF6"},
         {"#EDE9FE", "#F7F7FB", "#1B1534", "#0E0F1A"}},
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
    if (!want.isEmpty() && QFontDatabase::families().contains(want, Qt::CaseInsensitive)) m_ui = want;
    QFont f(m_ui);
    f.setPixelSize(13);
    f.setHintingPreference(QFont::PreferNoHinting);
    f.setStyleStrategy(QFont::PreferAntialias);
    f.setLetterSpacing(QFont::AbsoluteSpacing, -0.2);
    qApp->setFont(f);
}

void Theme::buildTokens() {
    auto* em = EditionManager::instance();
    const Edition ed = em->edition();
    Palette p;
    Metrics m;
    if (ed == Edition::Minimal) {
        // The original Atlas look, unchanged: Minimal is the classic interface at its leanest.
        if (m_dark) {
            p.canvas = QColor("#1b1b1e"); p.surface = QColor("#232327"); p.surface2 = QColor("#2A2A2F");
            p.fill = QColor(255, 255, 255, 18); p.fillHover = QColor(255, 255, 255, 30);
            p.text = QColor("#ECECEF"); p.text2 = QColor("#B4B8C2"); p.muted = QColor("#8C92A0");
            p.hairline = QColor(255, 255, 255, 22); p.hover = QColor(255, 255, 255, 18); p.selected = QColor(255, 255, 255, 30);
            p.track = QColor(255, 255, 255, 36); p.card = QColor(255, 255, 255, 10);
        } else {
            p.canvas = m_tint.isValid() ? m_tint : QColor("#F6F7F9"); p.surface = QColor("#FFFFFF"); p.surface2 = QColor("#FAFAFB");
            p.fill = QColor("#F3F4F6"); p.fillHover = QColor("#E5E7EB");
            p.text = QColor("#111318"); p.text2 = QColor("#5E6472"); p.muted = QColor("#8C92A0");
            p.hairline = QColor("#E5E7EB"); p.hover = QColor("#F3F4F6"); p.selected = QColor("#FFFFFF");
            p.track = QColor("#E9EAEE"); p.card = QColor("#F9F9FB");
        }
        p.accent = QColor("#4F46E5");
        p.ntpTop = p.canvas; p.ntpBottom = p.canvas;
        m = {6, 8, 12, 14, 28, 30, 8, true, false};
    } else {
        QString pid = em->setting("appearance.preset").toString();
        const auto all = presets();
        Preset pr = all.first();
        for (const auto& x : all) if (x.id == pid) pr = x;
        m_preset = pr.id;
        const char* const* c = m_dark ? pr.dark : pr.light;
        p.canvas = QColor(c[0]); p.surface = QColor(c[1]); p.text = QColor(c[2]); p.text2 = QColor(c[3]);
        p.hairline = QColor(c[4]); p.accent = QColor(c[5]);
        if (!m_dark && m_tint.isValid()) p.canvas = mix(p.canvas, m_tint, 0.6);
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
        p.muted = mix(p.text2, p.canvas, 0.35);
        p.track = m_dark ? QColor(255, 255, 255, 34) : mix(p.canvas, p.text, 0.09);
        p.card = m_dark ? QColor(255, 255, 255, 8) : mix(p.surface, p.canvas, 0.6);
        p.ntpTop = QColor(m_dark ? pr.ntp[2] : pr.ntp[0]);
        p.ntpBottom = QColor(m_dark ? pr.ntp[3] : pr.ntp[1]);
        if (ed == Edition::Balanced) m = {8, 10, 12, 16, 32, 32, 8, true, false};
        else m = {8, 12, 14, 18, 34, 34, 8, true, true};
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
    m_pal = p;
    m_met = m;
}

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
/* the tab list sits straight on the chrome surface: no white inner box (QTreeWidget's default base colour) */
QTreeWidget#Tree, QTreeWidget#Tree > QWidget { background: transparent; border: none; }
/* #ContentFrame is painted by RoundedSurface (antialiased 12px card); QSS would clip its corners without AA */
#ContentFrame { background: transparent; border: none; }
#SpaceBar { background: %CANVAS%; border-top: 1px solid %HAIR%; }
#AccountBar { background: %CANVAS%; border: none; }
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
/* the pill itself is painted by RoundedSurface (10px, antialiased); QSS only lays out the text */
QLineEdit#Omnibox { background: transparent; color: %TEXT%; border: 1px solid transparent; border-radius: 10px;
  padding: 0 6px 0 8px; min-height: 26px; max-height: 26px; selection-background-color: #DBEAFE; selection-color: #1E3A8A; }
QLineEdit#Omnibox:hover, QLineEdit#Omnibox:focus { background: transparent; border: 1px solid transparent; }
/* one continuous chrome surface: no divider under the header, the page card carries its own border */
#Header { background: %CANVAS%; border: none; }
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

/* ---- redesign components (Balanced / Premium tokens; Minimal maps to the classic values) */
QPushButton#Primary { border-radius: %RPRIMARY%px; min-height: %CTRLH%px; padding: 0 16px; color: %ACCENTTEXT%; font-weight: 600; }
QPushButton#Secondary { background: %SURFACE%; color: %TEXT%; border: 1px solid %HAIR%; border-radius: %RMD%px; min-height: %CTRLH%px; padding: 0 14px; }
QPushButton#Secondary:hover { background: %FILL%; }
QPushButton#Ghost { background: transparent; color: %TEXT2%; border: none; border-radius: %RMD%px; min-height: %CTRLH%px; padding: 0 12px; }
QPushButton#Ghost:hover { background: %FILL%; color: %TEXT%; }
QPushButton#Danger { background: %DANGER%; color: white; border: none; border-radius: %RMD%px; min-height: %CTRLH%px; padding: 0 16px; font-weight: 600; }
QPushButton#Chip { background: %FILL%; color: %TEXT2%; border: 1px solid transparent; border-radius: 13px; padding: 4px 12px; }
QPushButton#Chip:hover { background: %FILLHOVER%; color: %TEXT%; }
QPushButton#Chip:checked { background: %ACCENTSOFT%; color: %ACCENT%; border: 1px solid %ACCENT%; font-weight: 600; }
QFrame#RdCard { background: %SURFACE%; border: 1px solid %HAIR%; border-radius: %RLG%px; }
QFrame#RdCardSoft { background: %CARD%; border: 1px solid %HAIR%; border-radius: %RLG%px; }
QFrame#RdRow { background: transparent; border: none; border-bottom: 1px solid %HAIR%; }
QLabel#H1 { font-size: 28px; font-weight: 700; color: %TEXT%; }
QLabel#H2 { font-size: 22px; font-weight: 600; color: %TEXT%; }
QLabel#H3 { font-size: 18px; font-weight: 600; color: %TEXT%; }
QLabel#Body { font-size: 14px; color: %TEXT%; }
QLabel#Sub { font-size: 13px; color: %TEXT2%; }
QLabel#Caption { font-size: 12px; color: %MUTED%; }
QLabel#Badge { background: %ACCENTSOFT%; color: %ACCENT%; border-radius: 9px; padding: 2px 8px; font-size: 11px; font-weight: 600; }
QLineEdit#Search { background: %FILL%; border: 1px solid transparent; border-radius: %RMD%px; padding: 0 10px; min-height: %CTRLH%px; }
QLineEdit#Search:focus { background: %SURFACE%; border: 1px solid %ACCENT%; }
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
    s.replace("%CANVAS%", c(p.canvas)).replace("%SURFACE%", c(p.surface)).replace("%FILLHOVER%", c(p.fillHover))
     .replace("%FILL%", c(p.fill)).replace("%TEXT2%", c(p.text2)).replace("%TEXT%", c(p.text)).replace("%MUTED%", c(p.muted))
     .replace("%HAIR%", c(p.hairline)).replace("%SELECTED%", c(p.selected))
     .replace("%ACCENTHOVER%", c(p.accentHover)).replace("%ACCENTSOFT%", c(p.accentSoft)).replace("%ACCENTTEXT%", c(p.accentText))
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

#include "ui/Theme.h"
#include "ui/SvgIconFactory.h"
#include <QHash>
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

QColor Theme::canvas() const { return m_dark ? QColor("#1b1b1e") : (m_tint.isValid() ? m_tint : QColor("#F6F7F9")); }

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

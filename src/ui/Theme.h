#pragma once
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QRectF>
#include <QObject>
#include <QVariant>

class QWidget;
class QPainter;

namespace sb {

// Design tokens, fonts, Lucide icons, QSS and Windows 11 effects (Mica backdrop, dark title bar).
//
// The redesign derives every colour, radius, density and motion value from one token set (Palette + Metrics), built
// from: the edition (Minimal keeps the original Atlas look; Balanced and Premium use the new violet system), the
// light/dark/system mode, a curated preset (Balanced, Premium), the accent choice (all editions) and Premium's custom
// overrides. Protected tokens are recomputed after customisation: text always keeps >= 4.5:1 contrast on its surface,
// controls keep their minimum size, and the window caption buttons keep their system meaning (red close).
class Theme : public QObject {
    Q_OBJECT
public:
    enum class Mode { System, Light, Dark };

    struct Palette {
        QColor canvas, canvasBase, surface, surface2, fill, fillHover, text, text2, muted, hairline, hover, selected;
        QColor accent, accentHover, accentSoft, accentText, track, card, success, warning, danger;
        QColor ntpTop, ntpBottom;           // New Tab backdrop gradient
    };
    struct Metrics {
        int radiusSm = 6, radiusMd = 8, radiusLg = 12, radiusXl = 14;
        int controlH = 28;                  // buttons / fields
        int rowH = 30;                      // list rows (tabs, settings rows)
        int space = 8;                      // base spacing unit
        bool shadows = true;
        bool gradients = false;
    };
    struct Preset {
        QString id, name;
        const char* light[6];               // canvas, surface, text, text2, hairline, accent
        const char* dark[6];
        const char* ntp[4];                 // light top, light bottom, dark top, dark bottom
    };

    static Theme* instance();
    void init();

    bool dark() const { return m_dark; }
    Mode mode() const { return m_mode; }
    void setMode(Mode m);
    bool micaEnabled() const { return m_mica; }
    void setMicaEnabled(bool on);

    const Palette& palette() const { return m_pal; }
    const Metrics& metrics() const { return m_met; }

    QColor canvas() const { return m_pal.canvas; }
    QColor tint() const { return m_tint; }          // the current Space's colour (invalid = none)       // window / sidebar / gutters
    QColor surface() const { return m_pal.surface; }     // cards, popovers, active pill
    QColor fill() const { return m_pal.fill; }           // idle secondary pill
    QColor fillHover() const { return m_pal.fillHover; }
    QColor window() const { return surface(); }
    QColor sidebar() const { return canvas(); }
    QColor text() const { return m_pal.text; }
    QColor text2() const { return m_pal.text2; }
    QColor muted() const { return m_pal.muted; }
    QColor hairline() const { return m_pal.hairline; }
    QColor hover() const { return m_pal.hover; }
    QColor selected() const { return m_pal.selected; }
    QColor accent() const { return m_pal.accent; }
    QColor accentSoft() const { return m_pal.accentSoft; }
    QColor spaceColor() const { return m_accent; }
    void setAccent(const QColor& c);  // current Space colour
    // Pastel chrome tint per Google account / profile (sidebar, top bar, gutters). Index into spaceTints(); -1 = default.
    struct Tint { const char* name; const char* hex; };
    static QList<Tint> spaceTints();
    static int profileTintIndex(const QString& profileId);
    static void setProfileTintIndex(const QString& profileId, int index);
    void setTint(const QColor& c);    // invalid = default canvas

    // ---- redesign customisation
    static QList<Preset> presets();                 // curated (Balanced, Premium)
    QString presetId() const { return m_preset; }
    void setPreset(const QString& id);
    static QList<QPair<QString, QString>> accentChoices();   // (name, hex) basic accents (every edition)
    QString accentChoice() const;                   // "" = edition default
    void setAccentChoice(const QString& hex);
    // Premium: "accent", "canvas", "surface", "text", "font", "radius" (0..2), "density" (compact|regular|comfortable),
    // "background" (image path), "gradients" (bool)
    QVariant custom(const QString& key) const;
    void setCustom(const QString& key, const QVariant& value);   // invalid value = reset that one setting
    void resetAppearance();                          // preset, accent, custom, theme mode back to defaults
    QString backgroundImage() const;                 // Premium New Tab image ("" = gradient)
    int motion(int nominalMs) const;                 // edition + reduced-motion aware duration
    static double contrast(const QColor& a, const QColor& b);

    QString headerFamily() const { return m_header; }  // Segoe UI Variable Display (Segoe UI on Windows 10)
    QString uiFamily() const { return m_ui; }          // Segoe UI Variable Text
    static QFont tuned(QFont f, int px, int weight);
    QFont headerFont(int px, int weight = QFont::DemiBold) const;
    QFont uiFont(int px, int weight = QFont::Normal) const;

    // Segoe Fluent Icons / MDL2 glyph -> icon
    enum Glyph : ushort {
        Back = 0xE72B, Forward = 0xE72A, Refresh = 0xE72C, Add = 0xE710, Close = 0xE8BB,
        Pin = 0xE718, Folder = 0xE8B7, Play = 0xE768, Pause = 0xE769, Next = 0xE893,
        Mute = 0xE74F, Volume = 0xE767, Search = 0xE721, Settings = 0xE713, Menu = 0xE700,
        Globe = 0xE774, ChevronDown = 0xE70D, ChevronRight = 0xE76C, Sidebar = 0xE89F,
        Lock = 0xE72E, Reading = 0xE736, Camera = 0xE722, Shield = 0xEA18, Eye = 0xE7B3,
        Split = 0xE8A9, Private = 0xE727, Star = 0xE734,
        Minimize = 0xE921, Maximize = 0xE922, Restore = 0xE923, Download = 0xE896, Boost = 0xE945,
        Zap = 0xE7C1, Home = 0xE80F, Copy = 0xE8C8, ExternalLink = 0xE8A7, Text = 0xE8D2, Check = 0xE73E,
        Puzzle = 0xEA86, Moon = 0xE708, Capture = 0xE7C5,
        Bookmark = 0xE8A4, History = 0xE81C, Swap = 0xE8AB, Fullscreen = 0xE740, Link = 0xE71B,
        Sparkle = 0xE945 + 0x100, Key = 0xE8D7, Qr = 0xED14, Undo = 0xE7A7, Keyboard = 0xE765, Leaf = 0xEC0A,
        ZoomIn = 0xE8A3, ZoomOut = 0xE71F, Translate = 0xF2B7, Layers = 0xF2B8, Command = 0xF2B9,
        Sun = 0xF300, Monitor = 0xF301, Crown = 0xF302, Grid = 0xF303, Bell = 0xF304, User = 0xF305, Trash = 0xF306, Tag = 0xF307, Note = 0xF308, Clock = 0xF309, Activity = 0xF30A, Swatch = 0xF30B, Info = 0xF30C, CheckSquare = 0xF30D, Inbox = 0xF30E, Database = 0xF30F, Image = 0xF310, Reset = 0xF311, Timer = 0xF312, Collection = 0xF313, Cpu = 0xF314, Filter = 0xF315, Music = 0xF316, Repeat = 0xF317, SkipBack = 0xF318, SkipForward = 0xF319, MoreVertical = 0xF31A, AudioLines = 0xF31B
    };
    // Lucide SVG icons (1.75 stroke on a 24px grid) rendered by SvgIconFactory / QSvgRenderer.
    QIcon glyph(Glyph g, int px = 16, QColor color = {}) const;   // cached per (glyph, size, colour, theme)
    static void drawGlyph(QPainter& p, Glyph g, const QRectF& r, const QColor& color);
    static QIcon feedIcon(int px = 16);
    static QIcon letterIcon(const QString& text, const QColor& bg, int px = 16);

    QString styleSheet() const;
    void applyWindowEffects(QWidget* topLevel) const;

signals:
    void changed();
    void canvasChanged();          // only the Space tint of the window canvas changed: repaint, nothing else

private:
    Theme() = default;
    void recompute();
    void buildTokens();
    void applyFonts();
    QIcon glyphUncached(Glyph g, int px, QColor color) const;
    bool m_dark = false;
    bool m_mica = false;
    Mode m_mode = Mode::System;
    QColor m_accent{"#E8A0AE"};
    QColor m_tint;
    QString m_sheet;
    QString m_header, m_ui, m_baseUi;
    QString m_preset;
    Palette m_pal;
    Metrics m_met;
};

} // namespace sb

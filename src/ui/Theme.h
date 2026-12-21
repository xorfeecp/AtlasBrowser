#pragma once
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QRectF>
#include <QObject>

class QWidget;
class QPainter;

namespace sb {

// Design tokens, fonts, Segoe Fluent glyph icons, QSS and Windows 11 effects
// (Mica backdrop, dark title bar). Follows the Windows light/dark setting.
class Theme : public QObject {
    Q_OBJECT
public:
    enum class Mode { System, Light, Dark };

    static Theme* instance();
    void init();

    bool dark() const { return m_dark; }
    Mode mode() const { return m_mode; }
    void setMode(Mode m);
    bool micaEnabled() const { return m_mica; }
    void setMicaEnabled(bool on);

    // Tokens (White Mode: canvas #F6F6F8, surface #FFFFFF, fill #ECECEF, accent #4F46E5)
    QColor canvas() const;      // window / sidebar / gutters
    QColor surface() const;     // cards, popovers, active pill
    QColor fill() const;        // idle secondary pill
    QColor fillHover() const;
    QColor window() const { return surface(); }
    QColor sidebar() const { return canvas(); }
    QColor text() const;        // primary
    QColor text2() const;       // secondary
    QColor muted() const;       // labels
    QColor hairline() const;
    QColor hover() const;
    QColor selected() const;    // active-row fill
    QColor accent() const { return QColor("#4F46E5"); }
    QColor spaceColor() const { return m_accent; }
    void setAccent(const QColor& c);  // current Space colour
    // Pastel chrome tint per Google account / profile (sidebar, top bar, gutters). Index into spaceTints(); -1 = default.
    struct Tint { const char* name; const char* hex; };
    static QList<Tint> spaceTints();
    static int profileTintIndex(const QString& profileId);
    static void setProfileTintIndex(const QString& profileId, int index);
    void setTint(const QColor& c);    // invalid = default canvas

    QString headerFamily() const { return m_header; }  // Plus Jakarta Sans
    QString uiFamily() const { return m_ui; }          // Inter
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
        ZoomIn = 0xE8A3, ZoomOut = 0xE71F, Translate = 0xF2B7, Layers = 0xF2B8, Command = 0xF2B9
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

private:
    Theme() = default;
    void recompute();
    QIcon glyphUncached(Glyph g, int px, QColor color) const;
    bool m_dark = false;
    bool m_mica = false;
    Mode m_mode = Mode::System;
    QColor m_accent{"#E8A0AE"};
    QColor m_tint;
    QString m_header, m_ui;
};

} // namespace sb

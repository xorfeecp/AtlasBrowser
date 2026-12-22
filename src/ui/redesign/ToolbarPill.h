#pragma once
#include <QAbstractButton>
#include "ui/Theme.h"

namespace sb {

// Toolbar capsule used for the media, Zen and memory buttons: 30px tall, 1px hairline, icon + optional label.
// "active" fills it with the soft accent (media playing, popover open); a small dot marks live state.
class ToolbarPill : public QAbstractButton {
    Q_OBJECT
public:
    explicit ToolbarPill(Theme::Glyph glyph, const QString& text = {}, QWidget* parent = nullptr);
    void setGlyph(Theme::Glyph g) { m_glyph = g; update(); }
    void setLabel(const QString& t);
    QString label() const { return m_label; }
    void setActive(bool on) { if (m_active != on) { m_active = on; update(); } }
    void setDot(bool on) { if (m_dot != on) { m_dot = on; update(); } }
    void setIconColor(const QColor& c) { m_iconColor = c; update(); }   // invalid: text colour (accent when active)
    void setWarning(bool on) { if (m_warn != on) { m_warn = on; update(); } }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }   // never squeezed: the toolbar moves it instead
protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override { m_hover = true; update(); }
    void leaveEvent(QEvent*) override { m_hover = false; update(); }
private:
    Theme::Glyph m_glyph;
    QString m_label;
    QColor m_iconColor;
    bool m_active = false, m_dot = false, m_hover = false, m_warn = false;
};

} // namespace sb

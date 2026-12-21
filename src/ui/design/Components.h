#pragma once
#include "ui/Theme.h"
#include <QAbstractButton>
#include <QDialog>
#include <QFrame>
#include <QPointer>
#include <functional>

class QHBoxLayout;
class QLabel;
class QPushButton;
class QVBoxLayout;

namespace sb {

class ToggleSwitch;

// Shared redesign components. Every one reads its colours, radii and heights from Theme tokens at paint time, so the
// three editions (and Premium's custom theme) restyle them without code changes.
namespace ui {

QLabel* heading(const QString& text, int level, QWidget* parent);   // 1: 28/32, 2: 22/28, 3: 18/24
QLabel* body(const QString& text, QWidget* parent, bool secondary = false);
QLabel* caption(const QString& text, QWidget* parent);
QPushButton* primary(const QString& text, QWidget* parent);
QPushButton* secondary(const QString& text, QWidget* parent);
QPushButton* ghost(const QString& text, QWidget* parent);
QFrame* card(QWidget* parent, bool soft = false);
QPixmap glyphBadge(Theme::Glyph g, int px, const QColor& tint, bool filled = true);
QWidget* hline(QWidget* parent);

}

// A selectable card (mode choice, appearance choice, radio option). Paints its own border / selected ring.
class OptionCard : public QAbstractButton {
    Q_OBJECT
public:
    OptionCard(QWidget* parent = nullptr);
    void setIcon(Theme::Glyph g) { m_glyph = int(g); update(); }
    void setTitle(const QString& t) { m_title = t; updateGeometry(); update(); }
    void setSubtitle(const QString& s) { m_sub = s; updateGeometry(); update(); }
    void setBullets(const QStringList& b) { m_bullets = b; updateGeometry(); update(); }
    void setBadge(const QString& b) { m_badge = b; update(); }
    void setFooter(const QString& f) { m_footer = f; updateGeometry(); update(); }
    void setRadioStyle(bool on) { m_radio = on; update(); }     // compact row with a radio dot on the left
    void setPreview(std::function<void(QPainter&, const QRectF&)> fn) { m_preview = std::move(fn); update(); }
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override { m_hover = true; update(); }
    void leaveEvent(QEvent*) override { m_hover = false; update(); }
private:
    int m_glyph = -1;
    QString m_title, m_sub, m_badge, m_footer;
    QStringList m_bullets;
    bool m_hover = false, m_radio = false;
    std::function<void(QPainter&, const QRectF&)> m_preview;
};

// A settings row: title + description on the left, a control on the right, an optional reset link.
class SettingRow : public QWidget {
    Q_OBJECT
public:
    SettingRow(const QString& title, const QString& description, QWidget* control, QWidget* parent = nullptr);
    void setResetAction(std::function<void()> reset);     // shows a small "Reset" link
    QString searchText() const { return m_search; }
private:
    QString m_search;
    QHBoxLayout* m_lay;
};

// Frameless modal card used by the redesign (mode switch, confirmations, setup).
class RdDialog : public QDialog {
    Q_OBJECT
public:
    RdDialog(QWidget* parent, const QString& title, const QString& subtitle = {}, int glyph = -1);
    QVBoxLayout* content() const { return m_content; }
    QHBoxLayout* footer() const { return m_footer; }
    QPushButton* addButton(const QString& text, int role);   // role: 0 secondary, 1 primary, 2 ghost (left side)
    void setCardWidth(int w);
protected:
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
private:
    QWidget* m_card;
    QVBoxLayout* m_content;
    QHBoxLayout* m_footer;
    QPoint m_drag;
};

} // namespace sb

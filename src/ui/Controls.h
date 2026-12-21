#pragma once
#include <QAbstractButton>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QVariantAnimation>
#include <QTimer>
#include <functional>
#include <QStringList>
#include <QWidget>

class QToolButton;

namespace sb {

// 36x20 macOS-style pill switch. The painted state always follows isChecked() (the authoritative per-site boolean the
// owner sets): a click, setChecked() or a reload on tab switch all slide the thumb (120 ms OutCubic) and repaint at
// once. OFF = #E5E7EB track, white thumb left; ON = #4F46E5 track, white thumb right.
class ToggleSwitch : public QAbstractButton {
    Q_OBJECT
    Q_PROPERTY(qreal thumb READ thumb WRITE setThumb)
public:
    explicit ToggleSwitch(QWidget* parent = nullptr);
    QSize sizeHint() const override { return {36, 20}; }
    qreal thumb() const { return m_pos; }
    void setThumb(qreal p) { m_pos = p; update(); }
protected:
    void paintEvent(QPaintEvent*) override;
    void checkStateSet() override;
    void showEvent(QShowEvent*) override;
private:
    void syncThumb(bool animate);
    qreal m_pos = 0;
    QPropertyAnimation m_anim;
};

// Segmented pill selector ("Light | Dark | Auto", "15 min | 30 min | 1 hr").
class SegmentedControl : public QWidget {
    Q_OBJECT
public:
    explicit SegmentedControl(const QStringList& labels, QWidget* parent = nullptr);
    int currentIndex() const { return m_index; }
    void setCurrentIndex(int i, bool emitSignal = false);
    QSize sizeHint() const override;
signals:
    void currentIndexChanged(int index);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
private:
    QRectF segmentRect(int i) const;
    QStringList m_labels;
    int m_index = 0;
};

// Minimise / maximise / close, drawn with the line icons.
class WindowControls : public QWidget {
    Q_OBJECT
public:
    explicit WindowControls(QWidget* window, QWidget* parent = nullptr);
    void sync();   // update the maximise/restore glyph
    void setButtonHeight(int h);   // 34px normally, 28px in the Zen strip
private:
    QWidget* m_window;
    QToolButton* m_max;
    int m_maxState = -1;
};

// Chrome-style download ring: an animated 1.5px #4F46E5 arc drawn around a toolbar button while files download.
// Lays itself over its parent button and ignores the mouse. Unknown size: a spinning 90deg arc.
class ProgressRing : public QWidget {
    Q_OBJECT
public:
    explicit ProgressRing(QWidget* button);
    void setProgress(bool active, double fraction);   // fraction < 0 = unknown total
protected:
    void paintEvent(QPaintEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    bool m_active = false;
    double m_target = 0, m_shown = 0;
    qreal m_spin = 0;
    QVariantAnimation m_anim;   // eases the arc toward the new fraction
    QTimer* m_spinTimer = nullptr;
};

// Antialiased pill / card button (the shared White Mode tokens). QSS border-radius clips backgrounds without
// antialiasing, which left jagged corners on chips and cards; this paints everything with QPainter::Antialiasing.
//   radius < 0      -> full pill (999px)
//   setElevate(true)-> soft shadow that lifts on hover (150 ms), for cards
class PillButton : public QPushButton {
    Q_OBJECT
public:
    explicit PillButton(QWidget* parent = nullptr);
    PillButton(const QString& text, QWidget* parent = nullptr);
    PillButton(const QIcon& icon, const QString& text, QWidget* parent = nullptr);
    void setRadius(qreal r) { m_radius = r; update(); }
    void setElevate(bool on) { m_elevate = on; updateGeometry(); update(); }
    void setTextAlignment(Qt::Alignment a) { m_align = a; update(); }
    void setPadding(int px) { m_pad = px; updateGeometry(); update(); }
    // Invalid colours fall back to the tokens: #FFFFFF fill, #F3F4F6 hover, #E5E7EB hairline, #374151 text.
    void setColors(const QColor& fill, const QColor& hover, const QColor& border, const QColor& text);
    void setCheckedColors(const QColor& fill, const QColor& border, const QColor& text);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    void changeEvent(QEvent*) override;
private:
    void init();
    QMargins shadowMargins() const;
    qreal m_radius = -1;
    bool m_elevate = false;
    int m_pad = 12;
    Qt::Alignment m_align = Qt::AlignCenter;
    QColor m_fill, m_hover, m_border, m_text, m_cFill, m_cBorder, m_cText;
    qreal m_hp = 0;                 // hover progress 0..1
    QVariantAnimation m_anim;
};

// Paints an antialiased rounded surface behind any widget (installed as an event filter, so it works for plain
// QWidget / QFrame / QLineEdit alike). Callbacks are read at paint time, so theme or state changes just need update().
class RoundedSurface : public QObject {
public:
    struct Style {
        std::function<qreal()> radius;
        std::function<QColor()> fill;
        std::function<QColor()> border;      // invalid = no border
        bool shadow = false;                 // soft drop shadow (needs ~6px of margin around the card)
        QMargins inset;                      // card rect = widget rect minus inset
    };
    static RoundedSurface* install(QWidget* w, Style s);
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    RoundedSurface(QWidget* w, Style s) : QObject(w), m_style(std::move(s)) {}
    Style m_style;
};

} // namespace sb

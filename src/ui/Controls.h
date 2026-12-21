#pragma once
#include <QAbstractButton>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QVariantAnimation>
#include <functional>
#include <QStringList>
#include <QWidget>

class QToolButton;

namespace sb {

// 36x20 macOS-style pill switch with an animated thumb.
class ToggleSwitch : public QAbstractButton {
    Q_OBJECT
    Q_PROPERTY(qreal pos READ pos WRITE setPos)
public:
    explicit ToggleSwitch(QWidget* parent = nullptr);
    QSize sizeHint() const override { return {36, 20}; }
    qreal pos() const { return m_pos; }
    void setPos(qreal p) { m_pos = p; update(); }
protected:
    void paintEvent(QPaintEvent*) override;
    void nextCheckState() override;
    void checkStateSet() override;
private:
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

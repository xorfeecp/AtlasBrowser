#pragma once
#include <QAbstractButton>
#include <QPropertyAnimation>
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

} // namespace sb

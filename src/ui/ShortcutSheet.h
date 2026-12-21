#pragma once
#include <QWidget>

namespace sb {

// Ctrl+/ : every keyboard shortcut on one floating white card (two columns of keycap rows, grouped), built from the
// live command list so Settings › Keyboard Shortcuts overrides show up. Esc, Ctrl+/ again or a click outside closes it.
class ShortcutSheet : public QWidget {
    Q_OBJECT
public:
    static void toggle(QWidget* owner);

protected:
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void hideEvent(QHideEvent*) override;
    bool event(QEvent*) override;

private:
    explicit ShortcutSheet(QWidget* owner);
    QWidget* m_owner;
};

} // namespace sb

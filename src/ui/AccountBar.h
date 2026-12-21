#pragma once
#include <QWidget>

namespace sb {

// 44px footer: coloured avatar + active profile ("Personal • you@gmail.com"), chevron and a quick "+".
// Clicking opens an upward Account Switcher popover. Each profile owns an isolated WebView2 user-data folder
// (%LOCALAPPDATA%/SearchBrowser/Profiles/<id>), so switching profiles swaps tabs, favourites and the signed-in session.
class AccountBar : public QWidget {
    Q_OBJECT
public:
    explicit AccountBar(QWidget* parent = nullptr);

    void openPopover();
    static void switchToProfile(const QString& profileId);   // jumps to that profile's last-used Space (creating one if needed)
    static QString addProfileInteractive(QWidget* parent);   // asks for a name in a modal, creates profile + Space, switches

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    QRect plusRect() const;
    bool m_hover = false, m_hoverPlus = false;
};

} // namespace sb

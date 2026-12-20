#pragma once
#include <QFrame>
#include <QPointer>

class QLabel;
class QToolButton;

namespace sb {

class BrowserTab;

// "What's Playing": a compact controller for whichever tab is making sound.
class MediaPill : public QFrame {
    Q_OBJECT
public:
    explicit MediaPill(QWidget* parent = nullptr);
    void setTab(BrowserTab* tab);              // nullptr hides the pill
    BrowserTab* tab() const { return m_tab; }
    void updateState(const QString& title, const QString& artist, bool playing, bool canNext);
    void setCompact(bool compact);

signals:
    void jumpToTab(BrowserTab* tab);

protected:
    void mousePressEvent(QMouseEvent*) override;

private:
    void refreshButtons();
    QPointer<BrowserTab> m_tab;
    QLabel* m_art;
    QLabel* m_title;
    QLabel* m_artist;
    QToolButton* m_play;
    QToolButton* m_next;
    QToolButton* m_mute;
    bool m_playing = true;
};

} // namespace sb

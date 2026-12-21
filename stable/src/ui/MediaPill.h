#pragma once
#include <QFrame>
#include <QPointer>

class QLabel;
class QToolButton;

namespace sb {

class BrowserTab;

// "What's Playing": a controller for whichever tab is making sound. Two shapes:
//   * Card  (sidebar footer, expanded sidebar): 30px art, elided title / channel, play · next · mute, hover-revealed x.
//   * Pill  (header, every other layout): a 28px pill that lines up with the header's 28px buttons and 24px Zen pill,
//           favicon + elided title + play/pause + hover-revealed x. Never taller than the 36px header.
// Clicking the art / title jumps to the playing tab; x pauses playback and dismisses the player until that tab (or
// another) starts playing again. Settings › General "Mini Media Player" (ui.enableMiniMediaPlayer) hides it entirely.
class MediaPill : public QFrame {
    Q_OBJECT
public:
    explicit MediaPill(QWidget* parent = nullptr);
    void setTab(BrowserTab* tab);              // nullptr hides the player
    BrowserTab* tab() const;
    void updateState(const QString& title, const QString& artist, bool playing, bool canNext);
    void setPillMode(bool pill);               // true = 28px header pill, false = sidebar card
    bool pillMode() const { return m_pill; }
    void setCompact(bool compact) { setPillMode(compact); }

    static bool enabledByUser();               // ui.enableMiniMediaPlayer (default on)
    void syncVisibility();                     // shown only with a tab, when enabled and not dismissed

    // x: the player stays away for this tab until its audio stops and starts again.
    bool isDismissedFor(BrowserTab* t) const;
    void clearDismissal(BrowserTab* t);

signals:
    void jumpToTab(BrowserTab* tab);
    void dismissed(BrowserTab* tab);

protected:
    void mousePressEvent(QMouseEvent*) override;
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void paintEvent(QPaintEvent*) override;

private:
    void refreshButtons();
    void refreshText();
    void placeClose();
    QPointer<BrowserTab> m_tab;
    QPointer<BrowserTab> m_dismissed;
    QLabel* m_art;
    QLabel* m_title;
    QLabel* m_artist;
    QToolButton* m_play;
    QToolButton* m_next;
    QToolButton* m_mute;
    QToolButton* m_close;
    QString m_fullTitle, m_fullArtist;
    bool m_playing = true;
    bool m_pill = false;
    bool m_hover = false;
};

} // namespace sb

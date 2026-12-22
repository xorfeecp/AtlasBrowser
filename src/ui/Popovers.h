#pragma once
#include <QHash>
#include <QPointer>
#include <QTimer>
#include <QFrame>
#include <QWidget>

class QLabel;
class QPainter;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QVBoxLayout;
class QToolButton;

namespace sb {

class WebView;
class ToggleSwitch;
class SegmentedControl;

// Base for floating pills / popovers. Always a top-level window, because the
// WebView2 child HWND would otherwise cover any ordinary Qt widget drawn above it.
// Popover mode (Site Boosts, Extensions, Downloads list): Qt::Popup, so a click outside or Esc dismisses it, and only
// one popover is open at a time (showing one hides the others). Cards are clamped 8px inside the screen.
class FloatCard : public QFrame {
    Q_OBJECT
public:
    explicit FloatCard(QWidget* owner, int cardWidth, bool popover = false);
    QVBoxLayout* body() const { return m_body; }
    void showAt(const QPoint& topLeftOfCard);   // global coordinates of the card's top-left
    void showAnchoredTopRight(const QRect& contentGlobalRect, int margin = 12);
    void setPopover(bool on);                   // only while hidden
    bool isPopover() const { return m_popover; }
    // True right after an outside click closed the popover: lets the anchor button's click act as "close", not "reopen".
    bool justClosed() const;
    static void closeAllPopovers();
    QRectF cardRect() const;                    // the painted card inside the shadow margin
    // Shared card look: soft painted shadow + antialiased rounded #FFFFFF fill + 1px #E5E7EB hairline.
    static void paintCard(QPainter& p, const QRectF& card, qreal radius = 12, const QColor& fill = {});
    // For other translucent top-level hosts: `host` paints the same shadow + card behind child `card` (which stays
    // transparent), replacing QGraphicsDropShadowEffect + QSS border-radius.
    static void paintCardBehind(QWidget* host, QWidget* card, qreal radius = 12, const QColor& fill = {});
    void setCardMargins(int l, int t, int r, int b);   // padding inside the card (the shadow margin is added)
    void fitHeight(int maxH = 0);                      // height for the fixed width (wrapped text measured right)
    static constexpr int kShadow = 14;
protected:
    void paintEvent(QPaintEvent*) override;
    void hideEvent(QHideEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
private:
    QVBoxLayout* m_body;
    int m_cardWidth;
    bool m_popover = false;
    qint64 m_hiddenAt = 0;
};

// URL-bar zoom pill popover: [ - | 80% | + | Fit | Reset ].
class ZoomPopover : public FloatCard {
    Q_OBJECT
public:
    explicit ZoomPopover(QWidget* owner);
    void openAt(const QRect& pillGlobalRect, double factor, bool autoFit, const QString& host);
    void setZoom(double factor, bool autoFit);
signals:
    void step(int dir);     // -1 / +1
    void fit();
    void reset();
private:
    QLabel* m_value;
    QLabel* m_note;
    QToolButton* m_fit;
};

// Ctrl+F: 320px pill anchored to the top-right of the page.
class FindPill : public FloatCard {
    Q_OBJECT
public:
    explicit FindPill(QWidget* owner);
    void openFor(WebView* view, const QRect& contentGlobalRect);
protected:
    void keyPressEvent(QKeyEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    void search(bool backwards, bool fresh);
    void clearHighlights();
    QPointer<WebView> m_view;
    QLineEdit* m_edit;
    QLabel* m_count;
    QTimer m_debounce;
};

// Ctrl+Shift+H: Site Boosts (reader, custom CSS, element zapper) for the current site.
class BoostsPopover : public FloatCard {
    Q_OBJECT
public:
    explicit BoostsPopover(QWidget* owner);
    void openFor(const QString& host, bool readerOn, const QPoint& anchorGlobalBottomLeft, int blockedCount = 0,
                 bool shieldOn = true);
    // Live "X ad(s) & tracker(s) blocked on this page" while the popover is open (WebResourceRequested count).
    void setBlockedCount(int count);
    QString host() const { return m_host; }
signals:
    void readerToggled(bool on);
    void manageRequested();
    void zapRequested();
    void shieldToggled(const QString& host, bool on);
private:
    QString m_host;
    QLabel* m_title;
    QLabel* m_host_label;
    ToggleSwitch* m_hide;
    ToggleSwitch* m_font;
    ToggleSwitch* m_theme;      // force clean light/dark: off / dark when on (light is the page default)
    ToggleSwitch* m_css;
    ToggleSwitch* m_shield;     // Ad & Tracker Shield (WebResourceRequested blocking) for this site
    QLabel* m_blocked;
    int m_blockedCount = 0;
    QPlainTextEdit* m_cssEdit;
    QTimer m_save;
    bool m_loading = false;
    void applyFlags();
};

// Ctrl+Shift+E / header puzzle button: extensions installed in the current profile.
class ExtensionsPopover : public FloatCard {
    Q_OBJECT
public:
    explicit ExtensionsPopover(QWidget* owner);
    void openFor(WebView* view, const QPoint& anchorTopRightGlobal);
    // No page open (New Tab): the extensions of this profile, listed without a page.
    void openForProfile(const QString& profileId, const QPoint& anchorTopRightGlobal);
    void refresh() { if (isVisible()) reload(); }
signals:
    void openUrl(const QUrl& url);
    void loadUnpacked();
    void installFromStore();     // Chrome Web Store link / id, or the store page that is open
    void openPopup(const QUrl& url);   // chrome-extension://<id>/<default_popup>
private:
    void reload();
    QPointer<WebView> m_view;
    QString m_profile;
    QWidget* m_list = nullptr;
    QLabel* m_empty = nullptr;
    QPoint m_anchor;
};

// Download progress list, floating at the top-right of the page.
class DownloadsPill : public FloatCard {
    Q_OBJECT
public:
    explicit DownloadsPill(QWidget* owner);
    void started(const QString& id, const QString& name, qint64 total, const QRect& contentGlobalRect,
                 const QString& sourceUrl = {});
    void progress(const QString& id, qint64 received, qint64 total);
    void finished(const QString& id, bool ok, const QString& path);
    void openList(const QPoint& anchorTopRightGlobal);   // header Downloads button: recent downloads as a popover
signals:
    // Downloads in flight and their combined progress (fraction < 0 = unknown size): drives the header ring.
    void activityChanged(bool active, double fraction);
protected:
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
private:
    struct Row {
        QWidget* box = nullptr; QLabel* sub = nullptr; QProgressBar* bar = nullptr; QWidget* actions = nullptr;
        QString name, path, url;
        qint64 got = 0, total = 0;
        bool done = false;
    };
    void emitActivity();
    QHash<QString, Row> m_rows;
    QLabel* m_title;
    QLabel* m_none = nullptr;
    QTimer m_hideTimer;
};

} // namespace sb

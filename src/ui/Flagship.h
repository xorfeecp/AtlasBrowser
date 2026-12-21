#pragma once
#include "ui/Popovers.h"
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QWidget>

class QLabel;
class QPushButton;
class QToolButton;
class QVariantAnimation;

namespace sb {

class WebView;

// Ctrl+Shift+U: lists the elements zapped on this site. Hovering a row previews the element (outlined, temporarily
// visible); each row restores one element; the footer has Undo Last and Restore All.
class HiddenElementsPopover : public FloatCard {
    Q_OBJECT
public:
    explicit HiddenElementsPopover(QWidget* owner);
    void openFor(WebView* view, const QString& host, const QPoint& anchorGlobal);
    void rebuild();
signals:
    void restoreOne(const QString& host, const QString& selector);
    void restoreAll(const QString& host);
    void undoLast(const QString& host);
protected:
    void hideEvent(QHideEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    void preview(const QString& selector);
    QPointer<WebView> m_view;
    QString m_host;
    QLabel* m_sub = nullptr;
    QWidget* m_list = nullptr;
    QPushButton* m_undo = nullptr;
    QPushButton* m_all = nullptr;
};

// Ctrl+E: right-hand AI side panel (ChatGPT / Claude / Gemini) in its own WebView, resizable 320-520px.
class AiPanel : public QWidget {
    Q_OBJECT
public:
    explicit AiPanel(QWidget* parent = nullptr);
    void showFor(const QString& profileId);
    void unload();                       // destroys the WebView (Zen mode / closing frees its renderer)
    bool isLoaded() const { return bool(m_view); }
    WebView* view() const { return m_view; }
    static QUrl providerUrl(int i);
signals:
    void openInTab(const QUrl& url);
    void closeRequested();
protected:
    bool eventFilter(QObject* o, QEvent* e) override;
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
private:
    void setProvider(int i);
    QPointer<WebView> m_view;
    QWidget* m_host = nullptr;           // holds the WebView
    QWidget* m_grip = nullptr;
    QList<QPushButton*> m_pills;
    int m_provider = 0;
    QString m_profile;
};

// Bottom-centre tip pill with a "Got it" button; fades out after 8 s.
class TipPill : public QWidget {
    Q_OBJECT
public:
    static void showTip(QWidget* window, const QString& text, const QString& settingKey = {});
private:
    explicit TipPill(QWidget* window, const QString& text, const QString& settingKey);
    void fadeOut();
    QPointer<QWidget> m_window;
    QString m_key;
};

// Transparent overlay that draws keycap number badges (Ctrl held for 300 ms).
class CtrlBadges : public QWidget {
public:
    struct Badge { QRect global; QString label; bool corner; };   // corner: top-right of a favourite tile
    CtrlBadges();
    void showBadges(const QList<Badge>& badges);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    QList<Badge> m_badges;
};

// QR code for the current page (from the omnibox).
class QrPopover : public FloatCard {
    Q_OBJECT
public:
    explicit QrPopover(QWidget* owner);
    void openFor(const QUrl& url, const QPoint& anchorGlobal);
signals:
    void copied();
private:
    QLabel* m_img = nullptr;
    QLabel* m_url = nullptr;
    QPixmap m_pix;
};

// Small action pill near the top-right of the page: "Save password for github.com?"  [Never] [Save]
class ActionPill : public FloatCard {
    Q_OBJECT
public:
    explicit ActionPill(QWidget* owner);
    void ask(const QRect& contentGlobalRect, const QString& title, const QString& text,
             const QString& okText, const QString& noText, std::function<void(bool)> done, int timeoutMs = 14000);
private:
    QLabel* m_title = nullptr;
    QLabel* m_text = nullptr;
    QPushButton* m_ok = nullptr;
    QPushButton* m_no = nullptr;
    std::function<void(bool)> m_done;
    QTimer m_timer;
};

QPixmap renderQr(const QString& text, int px);

} // namespace sb

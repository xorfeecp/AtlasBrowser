#pragma once
#include <QHash>
#include <QPointer>
#include <QTimer>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QVBoxLayout;

namespace sb {

class WebView;
class ToggleSwitch;
class SegmentedControl;

// Base for floating pills / popovers. Always a top-level window, because the
// WebView2 child HWND would otherwise cover any ordinary Qt widget drawn above it.
class FloatCard : public QWidget {
    Q_OBJECT
public:
    explicit FloatCard(QWidget* owner, int cardWidth);
    QVBoxLayout* body() const { return m_body; }
    void showAt(const QPoint& topLeftOfCard);   // global coordinates of the card's top-left
    void showAnchoredTopRight(const QRect& contentGlobalRect, int margin = 12);
protected:
    void paintEvent(QPaintEvent*) override;
private:
    QVBoxLayout* m_body;
    int m_cardWidth;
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
    void openFor(const QString& host, bool readerOn, const QPoint& anchorGlobalBottomLeft);
signals:
    void readerToggled(bool on);
    void manageRequested();
    void zapRequested();
private:
    QString m_host;
    QLabel* m_title;
    QLabel* m_host_label;
    ToggleSwitch* m_hide;
    ToggleSwitch* m_font;
    ToggleSwitch* m_theme;      // force clean light/dark: off / dark when on (light is the page default)
    ToggleSwitch* m_css;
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
signals:
    void openUrl(const QUrl& url);
    void loadUnpacked();
private:
    void reload();
    QPointer<WebView> m_view;
    QWidget* m_list = nullptr;
    QLabel* m_empty = nullptr;
    QPoint m_anchor;
};

// Download progress list, floating at the top-right of the page.
class DownloadsPill : public FloatCard {
    Q_OBJECT
public:
    explicit DownloadsPill(QWidget* owner);
    void started(const QString& id, const QString& name, qint64 total, const QRect& contentGlobalRect);
    void progress(const QString& id, qint64 received, qint64 total);
    void finished(const QString& id, bool ok, const QString& path);
protected:
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    struct Row { QWidget* box; QLabel* sub; QProgressBar* bar; QString name; QString path; };
    QHash<QString, Row> m_rows;
    QLabel* m_title;
    QTimer m_hideTimer;
};

} // namespace sb

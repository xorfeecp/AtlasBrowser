#include "ui/ExtensionToolbar.h"
#include "core/WebView.h"
#include "features/Extensions.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QTimer>
#include <QDateTime>
#include <QJsonArray>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>

namespace sb {

static constexpr int kShadow = 12;      // transparent margin around the card for the soft shadow
static QPointer<ExtensionPopupHost> g_popup;
static QUrl g_lastClosedUrl;           // the press that closed a popup must not reopen it on release
static qint64 g_lastClosedAt = 0;

// ================================================================ popup host
ExtensionPopupHost::ExtensionPopupHost(const QString& profileId, const QUrl& url, QWidget* owner)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), m_url(url), m_owner(owner) {
    // Qt::Tool rather than Qt::Popup: a Qt popup grabs the mouse, and clicks inside the WebView2 child window (owned by
    // the browser process) would count as "outside" and close it. Outside clicks / focus loss are tracked by hand.
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_ShowWithoutActivating, false);
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(kShadow + 1, kShadow + 1, kShadow + 1, kShadow + 1);
    WebView::Options o;
    o.profileId = profileId;          // same profile => same ICoreWebView2Environment + user-data folder as the tabs
    o.initialUrl = url;
    o.fixedZoom = true;
    m_view = new WebView(std::move(o), this);
    m_view->setCornerRadius(10);
    lay->addWidget(m_view);
    m_view->setAcceleratorOverride([this](const QKeySequence& k) {
        if (k == QKeySequence(Qt::Key_Escape)) { close(); return true; }
        return false;
    });
    connect(m_view, &WebView::navigationCompleted, this, [this](bool) {
        for (int ms : {30, 250, 700, 1500}) QTimer::singleShot(ms, this, &ExtensionPopupHost::fitToContent);
    });
    connect(m_view, &WebView::closeRequested, this, &QWidget::close);        // window.close() from the popup
    connect(m_view, &WebView::webMessage, this, [this](const QJsonObject& m) {
        if (m.value("type").toString() == "popup-size") fitToContent();     // bootstrap.js may report size changes
    });
    // A link the popup opens goes to a normal tab of the owner window.
    connect(m_view, &WebView::newWindowRequested, this, [this](const QUrl& u, com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args) {
        if (args) args->put_Handled(TRUE);
        if (openUrlHandler && u.isValid()) openUrlHandler(u);
        QTimer::singleShot(0, this, &QWidget::close);
    });
    qApp->installEventFilter(this);
    connect(qApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow* w) {
        if (!isVisible() || !w) return;
        QWindow* top = w;
        while (top->parent()) top = top->parent();
        if (top != windowHandle()) close();
    });
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (s != Qt::ApplicationActive) close();
    });
    resize(m_content + QSize(2 * (kShadow + 1), 2 * (kShadow + 1)));
}

void ExtensionPopupHost::open(const QString& profileId, const QUrl& popupUrl, const QRect& anchorGlobal, QWidget* owner) {
    if (g_popup) {
        const bool same = g_popup->m_url == popupUrl;
        g_popup->close();
        if (same) return;                     // second click on the same button: toggle closed
    }
    if (g_lastClosedUrl == popupUrl && QDateTime::currentMSecsSinceEpoch() - g_lastClosedAt < 300) return;
    FloatCard::closeAllPopovers();
    auto* h = new ExtensionPopupHost(profileId, popupUrl, owner);
    h->m_anchor = anchorGlobal;
    g_popup = h;
    h->place();
    h->show();
    h->raise();
    h->activateWindow();
    QTimer::singleShot(0, h, [h] { if (h->m_view) h->m_view->focusPage(); });
}

void ExtensionPopupHost::closeAll() { if (g_popup) g_popup->close(); }
bool ExtensionPopupHost::isOpenFor(const QUrl& url) { return g_popup && g_popup->m_url == url; }

// Chrome sizes an action popup to its content: 25..800 px wide, 25..600 px tall.
void ExtensionPopupHost::fitToContent() {
    if (!m_view) return;
    QPointer<ExtensionPopupHost> self(this);
    m_view->executeScript(
        "(function(){var d=document.documentElement,b=document.body;if(!b)return null;"
        "var r=b.getBoundingClientRect(),cs=getComputedStyle(b);"
        "var mw=parseFloat(cs.marginLeft)+parseFloat(cs.marginRight),mh=parseFloat(cs.marginTop)+parseFloat(cs.marginBottom);"
        "var w=Math.max(b.scrollWidth,Math.ceil(r.width+mw),d.scrollWidth>innerWidth?d.scrollWidth:0);"
        "var h=Math.max(b.scrollHeight+mh,Math.ceil(r.height+mh),d.scrollHeight);"
        "if(cs.width&&cs.width.endsWith('px')&&b.style.width==='')w=Math.max(w,Math.ceil(parseFloat(cs.width)+mw));"
        "return [w,h];})()",
        [self](const QString& json) {
            if (!self) return;
            const QJsonValue v = com::decodeScriptResult(json);
            if (!v.isArray()) return;
            const QJsonArray a = v.toArray();
            if (a.size() != 2) return;
            const QSize want(std::clamp(a.at(0).toInt(), 25, 800), std::clamp(a.at(1).toInt(), 25, 600));
            if (want == self->m_content) return;
            self->m_content = want;
            self->place();
        });
}

void ExtensionPopupHost::place() {
    const QSize full = m_content + QSize(2 * (kShadow + 1), 2 * (kShadow + 1));
    QPoint tl(m_anchor.right() - full.width() + kShadow + 4, m_anchor.bottom() + 6 - kShadow);   // right-aligned, 6px gap
    if (QScreen* sc = QGuiApplication::screenAt(m_anchor.center())) {
        const QRect a = sc->availableGeometry();
        tl.setX(std::clamp(tl.x(), a.left() - kShadow + 4, std::max(a.left(), a.right() - full.width() + kShadow - 4)));
        tl.setY(std::clamp(tl.y(), a.top(), std::max(a.top(), a.bottom() - full.height())));
    }
    setGeometry(QRect(tl, full));
}

void ExtensionPopupHost::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    FloatCard::paintCard(p, QRectF(rect()).adjusted(kShadow, kShadow, -kShadow, -kShadow), 11, Theme::instance()->surface());
}

void ExtensionPopupHost::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) { close(); return; }
    QWidget::keyPressEvent(e);
}

void ExtensionPopupHost::hideEvent(QHideEvent* e) {
    qApp->removeEventFilter(this);
    g_lastClosedUrl = m_url;
    g_lastClosedAt = QDateTime::currentMSecsSinceEpoch();
    QWidget::hideEvent(e);
}

bool ExtensionPopupHost::eventFilter(QObject* o, QEvent* e) {
    if (e->type() == QEvent::MouseButtonPress && isVisible()) {
        auto* w = qobject_cast<QWidget*>(o);
        if (w && w->window() != this) {
            // A press on the toolbar button itself is left to the button (it toggles the popup closed).
            QTimer::singleShot(0, this, &QWidget::close);
        }
    }
    return QWidget::eventFilter(o, e);
}

// ================================================================ toolbar
ExtensionToolbar::ExtensionToolbar(QWidget* parent) : QWidget(parent) {
    m_lay = new QHBoxLayout(this);
    m_lay->setContentsMargins(0, 0, 0, 0);
    m_lay->setSpacing(2);
    connect(Extensions::instance(), &Extensions::changed, this, [this](const QString& pid) { if (pid == m_profile) rebuild(); });
    connect(Theme::instance(), &Theme::changed, this, &ExtensionToolbar::rebuild);
    hide();
}

void ExtensionToolbar::setProfile(const QString& profileId) {
    if (profileId == m_profile) return;
    m_profile = profileId;
    rebuild();
    Extensions::instance()->syncOnLaunch(profileId);   // loads anything missing, then emits changed()
}

void ExtensionToolbar::rebuild() {
    while (auto* it = m_lay->takeAt(0)) { if (auto* w = it->widget()) w->deleteLater(); delete it; }
    int shown = 0;
    for (const Extensions::Info& e : Extensions::instance()->cached(m_profile)) {
        if (!e.enabled || (e.popup.isEmpty() && e.options.isEmpty())) continue;
        if (++shown > 6) break;
        auto* b = new QToolButton(this);
        b->setObjectName("Chrome");
        b->setAutoRaise(true);
        b->setFixedSize(28, 28);
        b->setIconSize({18, 18});
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
        b->setIcon(e.icon.isNull() ? Theme::letterIcon(e.name, QColor("#6366F1"), 18) : e.icon);
        b->setAccessibleName(e.name);
        b->setToolTip(e.name);
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        const QString id = e.id, popup = e.popup, options = e.options, name = e.name;
        auto extUrl = [id](const QString& rel) {
            return QUrl(QString("chrome-extension://%1/%2").arg(id, rel.startsWith('/') ? rel.mid(1) : rel));
        };
        connect(b, &QToolButton::clicked, this, [this, b, popup, options, extUrl] {
            if (!popup.isEmpty())
                ExtensionPopupHost::open(m_profile, extUrl(popup), QRect(b->mapToGlobal(QPoint(0, 0)), b->size()), window());
            else emit openUrl(extUrl(options));
        });
        connect(b, &QWidget::customContextMenuRequested, this, [this, b, id, options, name, extUrl](const QPoint& pos) {
            QMenu m(b);
            if (!options.isEmpty()) m.addAction(tr("Options"), this, [this, options, extUrl] { emit openUrl(extUrl(options)); });
            m.addAction(tr("Disable %1").arg(name), this, [this, id] { Extensions::instance()->setEnabled(m_profile, id, false); });
            m.addSeparator();
            m.addAction(tr("Remove from Atlas"), this, [this, id] { Extensions::instance()->remove(m_profile, id); });
            m.exec(b->mapToGlobal(pos));
        });
        m_lay->addWidget(b);
    }
    m_shown = shown;
    refreshVisibility();
}

void ExtensionToolbar::refreshVisibility() { setVisible(m_shown > 0 && !property("zen").toBool()); }

} // namespace sb

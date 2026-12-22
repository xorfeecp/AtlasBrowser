#include "ui/ExtensionToolbar.h"
#include "core/WebView.h"
#include "features/Extensions.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include <QAction>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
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
#include <QJsonDocument>
#include <windows.h>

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
    if (activePageProvider) m_view->addDocumentScript(activeTabShim(activePageProvider()));
    // Dynamic popups: Atlas opens the manifest's default_popup, then asks the extension (chrome.action.getPopup, for
    // the page's tab) whether it set another one with setPopup, and switches to it. Runs once per popup window.
    m_view->addDocumentScript(QStringLiteral(
        "(function(){try{if(window.top!==window||sessionStorage.getItem('atlasPopupChecked'))return;"
        "sessionStorage.setItem('atlasPopupChecked','1');if(!self.chrome||!chrome.action||!chrome.action.getPopup)return;"
        "var go=function(d){chrome.action.getPopup(d,function(p){if(p&&p.split('#')[0]!==location.href.split('#')[0])location.replace(p);});};"
        "if(chrome.tabs&&chrome.tabs.query)chrome.tabs.query({active:true,currentWindow:true},function(t){"
        "go(t&&t[0]&&t[0].id!==undefined?{tabId:t[0].id}:{});});else go({});}catch(e){}})();"));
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
    m_openedAt = QDateTime::currentMSecsSinceEpoch();
    m_fgPoll = new QTimer(this);
    m_fgPoll->setInterval(150);
    connect(m_fgPoll, &QTimer::timeout, this, &ExtensionPopupHost::pollForeground);
    m_fgPoll->start();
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
ExtensionPopupHost* ExtensionPopupHost::current() { return g_popup; }

// Is `fg` the popup, or a window it owns (alert, file picker, permission prompt)?
static bool belongsToPopup(HWND fg, HWND popup) {
    for (HWND h = fg; h; h = GetWindow(h, GW_OWNER))
        if (h == popup || GetAncestor(h, GA_ROOT) == popup) return true;
    return false;
}

void ExtensionPopupHost::pollForeground() {
    if (!isVisible()) return;
    if (QDateTime::currentMSecsSinceEpoch() - m_openedAt < 450) return;      // activation is still settling
    const HWND popup = reinterpret_cast<HWND>(winId());
    const HWND fg = GetForegroundWindow();
    bool away = fg && !belongsToPopup(fg, popup);
    if (away) {
        // A dialog the extension opened lives in the WebView2 browser process and may not be owned by us yet.
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        const HWND ownerTop = m_owner ? reinterpret_cast<HWND>(m_owner->window()->winId()) : nullptr;
        if (fg != ownerTop && pid != GetCurrentProcessId()) {
            wchar_t cls[64] = {};
            GetClassNameW(fg, cls, 64);
            if (QString::fromWCharArray(cls) == QLatin1String("#32770")) away = false;   // standard dialog box
        }
    }
    m_awayTicks = away ? m_awayTicks + 1 : 0;
    if (m_awayTicks >= 2) close();                                           // ~300 ms away: the user moved on
}

// chrome.tabs.query({active:true, currentWindow|lastFocusedWindow:true}) from the popup -> the page's tab.
QString ExtensionPopupHost::activeTabShim(const QUrl& pageUrl) {
    const QByteArray target = QJsonDocument(QJsonArray{pageUrl.toString(QUrl::FullyEncoded)}).toJson(QJsonDocument::Compact);
    return QStringLiteral(R"JS((function(){
  try {
    if (location.protocol !== 'chrome-extension:' || !self.chrome || !chrome.tabs || !chrome.tabs.query) return;
    var target = %1[0];
    var origQuery = chrome.tabs.query.bind(chrome.tabs);
    var asks = function (q) { return q && q.active === true && (q.currentWindow === true || q.lastFocusedWindow === true); };
    var originOf = function (u) { try { return new URL(u).origin; } catch (e) { return ''; } };
    var pick = function (all) {
      var mine = location.href;
      all = (all || []).filter(function (t) { return t && t.url !== mine && (t.url || '').indexOf(location.origin) !== 0; });
      var exact = all.filter(function (t) { return t.url === target || t.pendingUrl === target; });
      if (exact.length) return [exact[exact.length - 1]];
      var o = originOf(target);
      var same = all.filter(function (t) { return o && originOf(t.url) === o; });
      return same.length ? [same[same.length - 1]] : [];
    };
    var query = function (q, cb) {
      if (!asks(q)) return origQuery.apply(null, arguments);
      var p = new Promise(function (resolve) {
        origQuery({}, function (all) {
          var hit = pick(all);
          if (hit.length) resolve(hit); else origQuery(q, function (r) { resolve(r || []); });
        });
      });
      if (typeof cb === 'function') { p.then(cb); return; }
      return p;
    };
    chrome.tabs.query = query;
    window.__atlasActiveTabShim = true;
  } catch (e) {}
})();)JS").arg(QString::fromUtf8(target));
}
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
namespace {
// A toolbar button that also draws the extension's badge (text + colour read through the compatibility bridge).
class ExtButton : public QToolButton {
public:
    using QToolButton::QToolButton;
    void setBadge(const QString& text, const QColor& color) {
        if (text == m_badge && color == m_badgeColor) return;
        m_badge = text; m_badgeColor = color; update();
    }
    QString badge() const { return m_badge; }
protected:
    void paintEvent(QPaintEvent* e) override {
        QToolButton::paintEvent(e);
        if (m_badge.isEmpty()) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = Theme::instance()->uiFont(9, QFont::Bold);
        p.setFont(f);
        const QString t = m_badge.left(4);
        const int w = std::max(14, QFontMetrics(f).horizontalAdvance(t) + 6);
        const QRectF r(width() - w, height() - 13, w, 12);
        p.setPen(QPen(Theme::instance()->palette().canvasBase, 1.5));
        p.setBrush(m_badgeColor.isValid() ? m_badgeColor : QColor("#5F6368"));
        p.drawRoundedRect(r, 6, 6);
        const QColor bg = m_badgeColor.isValid() ? m_badgeColor : QColor("#5F6368");
        p.setPen(qGray(bg.rgb()) > 160 ? QColor("#111111") : QColor(Qt::white));
        p.drawText(r, Qt::AlignCenter, t);
    }
private:
    QString m_badge;
    QColor m_badgeColor;
};

QColor colorFrom(const QJsonValue& v) {
    if (v.isArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() >= 3) return QColor(a[0].toInt(), a[1].toInt(), a[2].toInt(), a.size() > 3 ? a[3].toInt(255) : 255);
    }
    if (v.isString()) return QColor(v.toString());
    return {};
}
} // namespace

ExtensionToolbar::ExtensionToolbar(QWidget* parent) : QWidget(parent) {
    // Badges are re-read every 20 s while the window is in use (and right after a click); never while minimised.
    m_badgeTimer.setSingleShot(true);
    connect(&m_badgeTimer, &QTimer::timeout, this, [this] {
        if (window() && window()->isActiveWindow() && isVisible()) refreshBadges();
        if (!m_buttons.isEmpty()) m_badgeTimer.start(20000);
    });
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

QKeySequence ExtensionToolbar::chromeKey(const QString& chromeSyntax) {
    QString t = chromeSyntax.trimmed();
    t.replace("MacCtrl", "Ctrl").replace("Command", "Ctrl").replace("Comma", ",").replace("Period", ".");
    return QKeySequence::fromString(t, QKeySequence::PortableText);
}

QStringList ExtensionToolbar::shortcutKeys() const {
    QStringList out;
    for (QAction* a : m_shortcuts) out << a->shortcut().toString(QKeySequence::PortableText);
    return out;
}

void ExtensionToolbar::activate(const QString& id, QWidget* anchor) {
    Extensions::Info e;
    bool found = false;
    for (const auto& i : Extensions::instance()->cached(m_profile)) if (i.id == id) { e = i; found = true; }
    if (!found) return;
    auto extUrl = [&](const QString& rel) {
        return QUrl(QString("chrome-extension://%1/%2").arg(id, rel.startsWith('/') ? rel.mid(1) : rel));
    };
    if (!anchor) anchor = this;
    if (!e.popup.isEmpty())
        ExtensionPopupHost::open(m_profile, extUrl(e.popup), QRect(anchor->mapToGlobal(QPoint(0, 0)), anchor->size()), window());
    else if (e.hasAction && e.compat) {
        // No popup: Chrome would fire chrome.action.onClicked. The compatibility layer delivers it (and an
        // extension with no listener at all falls back to its side panel or options, as before).
        const QUrl page = ExtensionPopupHost::activePageProvider ? ExtensionPopupHost::activePageProvider() : QUrl();
        QPointer<ExtensionToolbar> self(this);
        const QString side = e.sidePanel, options = e.options;
        Extensions::instance()->bridge(m_profile, id, QStringLiteral("click"), page, {}, [self, side, options, extUrl, id](const QJsonObject& r) {
            if (!self) return;
            if (r.value("listeners").toInt() == 0) {
                if (!side.isEmpty()) emit self->openSidePanel(extUrl(side));
                else if (!options.isEmpty()) emit self->openUrl(extUrl(options));
            }
            QTimer::singleShot(400, self, [self] { if (self) self->refreshBadges(); });
        });
    }
    else if (!e.sidePanel.isEmpty()) emit openSidePanel(extUrl(e.sidePanel));
    else if (!e.options.isEmpty()) emit openUrl(extUrl(e.options));
}

// Badges: read through the bridge for each shown extension that has the compatibility layer, one after another.
void ExtensionToolbar::refreshBadges() {
    QPointer<ExtensionToolbar> self(this);
    // Every shown extension with the layer, in the » menu too (its badge shows there as "Name  3").
    for (const auto& info : Extensions::instance()->cached(m_profile)) {
        if (!info.enabled || !info.compat || !info.hasAction) continue;
        const QString id = info.id;
        const QUrl page = ExtensionPopupHost::activePageProvider ? ExtensionPopupHost::activePageProvider() : QUrl();
        Extensions::instance()->bridge(m_profile, id, QStringLiteral("badge"), page, {}, [self, id](const QJsonObject& r) {
            if (!self || !r.value("ok").toBool()) return;
            if (auto* b = dynamic_cast<ExtButton*>(self->m_buttons.value(id).data())) b->setBadge(r.value("text").toString(), colorFrom(r.value("color")));
            self->m_badges.insert(id, r.value("text").toString());
        });
    }
}

QString ExtensionToolbar::badgeFor(const QString& id) const { return m_badges.value(id); }

void ExtensionToolbar::rebuild() {
    while (auto* it = m_lay->takeAt(0)) { if (auto* w = it->widget()) w->deleteLater(); delete it; }
    qDeleteAll(m_shortcuts);          // deleting an action takes it off the window too
    m_shortcuts.clear();
    m_overflowNames.clear();
    m_buttons.clear();

    // Extensions with something to open. One that only reacts to chrome.action.onClicked gets a button when the
    // compatibility layer is in place (store copies); otherwise it stays in the puzzle popover, as a dead button would.
    QList<Extensions::Info> items;
    for (const Extensions::Info& e : Extensions::instance()->cached(m_profile))
        if (e.enabled && (!e.popup.isEmpty() || !e.options.isEmpty() || !e.sidePanel.isEmpty() || (e.hasAction && e.compat)))
            items << e;
    constexpr int kMax = 6;
    const bool overflow = items.size() > kMax;
    const int direct = overflow ? kMax - 1 : int(items.size());
    QHash<QString, QPointer<QToolButton>> buttons;
    QToolButton* more = nullptr;

    auto fillMenu = [this](QMenu& m, const Extensions::Info& e) {
        const QString id = e.id, options = e.options, side = e.sidePanel, name = e.name;
        auto extUrl = [id](const QString& rel) {
            return QUrl(QString("chrome-extension://%1/%2").arg(id, rel.startsWith('/') ? rel.mid(1) : rel));
        };
        if (!options.isEmpty()) m.addAction(tr("Options"), this, [this, options, extUrl] { emit openUrl(extUrl(options)); });
        if (!side.isEmpty()) m.addAction(tr("Open side panel"), this, [this, side, extUrl] { emit openSidePanel(extUrl(side)); });
        m.addAction(tr("Disable %1").arg(name), this, [this, id] { Extensions::instance()->setEnabled(m_profile, id, false); });
        m.addSeparator();
        m.addAction(tr("Remove from Atlas"), this, [this, id] { Extensions::instance()->remove(m_profile, id); });
    };

    for (int n = 0; n < direct; ++n) {
        const Extensions::Info e = items.at(n);
        auto* b = new ExtButton(this);
        b->setObjectName("Chrome");
        b->setAutoRaise(true);
        b->setFixedSize(28, 28);
        b->setIconSize({18, 18});
        if (m_badges.contains(e.id)) b->setBadge(m_badges.value(e.id), {});
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
        b->setIcon(e.icon.isNull() ? Theme::instance()->glyph(Theme::Puzzle, 18, Theme::instance()->text2()) : e.icon);
        b->setAccessibleName(e.name);
        b->setToolTip(e.actionShortcut.isEmpty() ? e.name
                      : QStringLiteral("%1 (%2)").arg(e.name, chromeKey(e.actionShortcut).toString(QKeySequence::NativeText)));
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        const QString id = e.id;
        connect(b, &QToolButton::clicked, this, [this, b, id] { activate(id, b); });
        connect(b, &QWidget::customContextMenuRequested, this, [this, b, e, fillMenu](const QPoint& pos) {
            QMenu m(b);
            fillMenu(m, e);
            m.exec(b->mapToGlobal(pos));
        });
        m_lay->addWidget(b);
        buttons.insert(id, b);
        m_buttons.insert(id, b);
    }
    if (overflow) {
        more = new QToolButton(this);
        more->setObjectName("Chrome");
        more->setAutoRaise(true);
        more->setFixedSize(28, 28);
        more->setFocusPolicy(Qt::NoFocus);
        more->setCursor(Qt::PointingHandCursor);
        more->setText(QStringLiteral("\u00BB"));
        const int rest = int(items.size()) - direct;
        more->setToolTip(tr("%n more extension(s)", nullptr, rest));
        more->setAccessibleName(tr("More extensions"));
        QList<Extensions::Info> extra = items.mid(direct);
        for (const auto& e : extra) m_overflowNames << e.name;
        connect(more, &QToolButton::clicked, this, [this, more, extra, fillMenu] {
            QMenu m(more);
            for (const Extensions::Info& e : extra) {
                const QIcon ic = e.icon.isNull() ? Theme::instance()->glyph(Theme::Puzzle, 18, Theme::instance()->text2()) : e.icon;
                const QString badge = m_badges.value(e.id);
                const QString label = badge.isEmpty() ? e.name : QStringLiteral("%1   %2").arg(e.name, badge);
                if (!e.options.isEmpty() || !e.sidePanel.isEmpty()) {
                    // A submenu keeps Options / side panel / Disable / Remove reachable for extensions in the overflow.
                    QMenu* sub = m.addMenu(ic, label);
                    const QString id = e.id;
                    sub->addAction(e.popup.isEmpty() ? tr("Open") : tr("Open popup"), this, [this, more, id] { activate(id, more); });
                    sub->addSeparator();
                    fillMenu(*sub, e);
                } else {
                    const QString id = e.id;
                    QAction* a = m.addAction(ic, label, this, [this, more, id] { activate(id, more); });
                    if (!e.actionShortcut.isEmpty()) a->setShortcut(chromeKey(e.actionShortcut));
                }
            }
            m.exec(more->mapToGlobal(QPoint(0, more->height())));
        });
        m_lay->addWidget(more);
    }

    // "_execute_action" shortcuts: the manifest's suggested key opens the popup (or panel), as in Chrome. Keys that
    // Atlas already uses keep their Atlas meaning. MainWindow::routeShortcut also runs these while a page has focus.
    if (QWidget* win = window(); win && win != this) {
        QList<QKeySequence> taken;
        for (QAction* a : win->actions()) taken += a->shortcuts();
        for (const Extensions::Info& e : items) {
            if (e.actionShortcut.isEmpty()) continue;
            const QKeySequence k = chromeKey(e.actionShortcut);
            if (k.isEmpty() || taken.contains(k)) continue;
            taken << k;
            auto* a = new QAction(e.name, this);
            a->setShortcut(k);
            a->setShortcutContext(Qt::WindowShortcut);
            const QString id = e.id;
            QPointer<QToolButton> b = buttons.value(id);
            QPointer<QToolButton> mo = more;
            connect(a, &QAction::triggered, this, [this, id, b, mo] {
                activate(id, b ? static_cast<QWidget*>(b) : mo ? static_cast<QWidget*>(mo) : static_cast<QWidget*>(this));
            });
            win->addAction(a);
            m_shortcuts << a;
        }
        // The extension's other commands (chrome.commands.onCommand), through the compatibility layer.
        for (const Extensions::Info& e : items) {
            if (!e.compat) continue;
            for (const auto& [name, key] : e.commands) {
                const QKeySequence k = chromeKey(key);
                if (k.isEmpty() || taken.contains(k)) continue;
                taken << k;
                auto* a = new QAction(e.name + " · " + name, this);
                a->setShortcut(k);
                a->setShortcutContext(Qt::WindowShortcut);
                const QString id = e.id, cmd = name;
                connect(a, &QAction::triggered, this, [this, id, cmd] {
                    const QUrl page = ExtensionPopupHost::activePageProvider ? ExtensionPopupHost::activePageProvider() : QUrl();
                    Extensions::instance()->bridge(m_profile, id, QStringLiteral("command"), page, cmd, [](const QJsonObject&) {});
                });
                win->addAction(a);
                m_shortcuts << a;
            }
        }
    }
    m_shown = direct + (overflow ? 1 : 0);
    refreshVisibility();
    if (!m_buttons.isEmpty()) m_badgeTimer.start(1500);      // first badge read shortly after the buttons exist
}

void ExtensionToolbar::refreshVisibility() { emit contentChanged(); }

} // namespace sb

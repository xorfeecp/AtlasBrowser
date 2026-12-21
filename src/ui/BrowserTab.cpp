#include "ui/BrowserTab.h"
#include <QJsonObject>
#include "storage/Database.h"
#include "ui/StartPage.h"
#include <QStackedLayout>

namespace sb {

BrowserTab::BrowserTab(const QString& spaceId, const QString& profileId, const QUrl& url, bool inPrivate,
                       QWidget* parent)
    : QWidget(parent), m_spaceId(spaceId), m_profileId(profileId), m_private(inPrivate), m_url(url) {
    init();
}

BrowserTab::BrowserTab(const QString& spaceId, WebView* adopt, QWidget* parent)
    : QWidget(parent), m_spaceId(spaceId), m_profileId(adopt->profileId()), m_private(adopt->isInPrivate()) {
    init();
    adoptView(adopt);
}

BrowserTab::BrowserTab(const QString& spaceId, const QString& profileId, bool inPrivate,
                       com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args, QWidget* parent)
    : QWidget(parent), m_spaceId(spaceId), m_profileId(profileId), m_private(inPrivate),
      m_newWindowArgs(std::move(args)) {
    init();
    ensureView();
}

void BrowserTab::init() {
    m_id = Database::newId();
    m_lastActive = QDateTime::currentDateTime();
    m_stack = new QStackedLayout(this);
    m_stack->setContentsMargins(0, 0, 0, 0);
    m_stack->setStackingMode(QStackedLayout::StackOne);
    setAttribute(Qt::WA_NativeWindow); // native parent keeps reparenting (split/PiP) cheap
    m_start = new StartPage(this);
    m_stack->addWidget(m_start);
    connect(m_start, &StartPage::navigate, this, [this](const QUrl& u) {
        if (m_view) { m_view->navigate(u); return; }
        m_url = u;
        ensureView();
    });
    connect(m_start, &StartPage::action, this, &BrowserTab::startAction);
}

QUrl BrowserTab::url() const { return m_view && !m_view->url().isEmpty() ? m_view->url() : m_url; }

QString BrowserTab::title() const {
    if (!m_customTitle.isEmpty()) return m_customTitle;
    if (m_view && !m_view->title().isEmpty()) return m_view->title();
    if (!m_title.isEmpty()) return m_title;
    const QUrl u = url();
    return u.isEmpty() ? tr("New Tab") : u.host();
}

QIcon BrowserTab::icon() const { return m_view ? m_view->favicon() : QIcon(); }

WebView* BrowserTab::ensureView() {
    if (m_view) return m_view;
    // Instant page: adopt the pre-warmed controller when one is waiting for this profile.
    if (!m_private && !m_newWindowArgs && !m_url.isEmpty()) {
        if (WebView* warm = WebView::takeWarm(m_profileId)) {
            adoptView(warm);
            if (auto* c = warm->controller()) c->NotifyParentWindowPositionChanged();
            warm->navigate(m_url);
            WebView::warmSoon(m_profileId);
            return m_view;
        }
    }
    if (!m_private) WebView::warmSoon(m_profileId);
    WebView::Options o;
    o.profileId = m_profileId;
    o.inPrivate = m_private;
    o.initialUrl = m_url;
    if (m_newWindowArgs) {
        o.newWindowArgs = m_newWindowArgs;
        com::ComPtr<ICoreWebView2Deferral> d;
        m_newWindowArgs->GetDeferral(d.put());
        o.newWindowDeferral = d;
        m_newWindowArgs.reset();
    }
    adoptView(new WebView(std::move(o), this));
    return m_view;
}

void BrowserTab::adoptView(WebView* v) {
    m_view = v;
    v->setParent(this);
    m_stack->insertWidget(0, v);
    m_stack->setCurrentWidget(v);
    connect(v, &WebView::titleChanged, this, &BrowserTab::changed);
    connect(v, &WebView::iconChanged, this, &BrowserTab::changed);
    connect(v, &WebView::urlChanged, this, [this](const QUrl& u) { m_url = u; emit changed(); });
    connect(v, &WebView::audioChanged, this, &BrowserTab::changed);
    connect(v, &WebView::suspendedChanged, this, &BrowserTab::changed);
    v->show();
    emit viewCreated(v);
}

WebView* BrowserTab::takeView() {
    WebView* v = m_view;
    if (!v) return nullptr;
    m_stack->removeWidget(v);
    v->setParent(nullptr);
    return v;
}

void BrowserTab::restoreView(WebView* v) {
    if (!v) return;
    v->setParent(this);
    m_stack->insertWidget(0, v);
    m_stack->setCurrentWidget(readerShown() ? static_cast<QWidget*>(m_reader) : v);
    v->show();
}

void BrowserTab::activate() {
    m_lastActive = QDateTime::currentDateTime();
    if (isBlank() && !m_newWindowArgs) {      // empty "New Tab": show the start page, don't spin up a renderer
        m_start->refresh();
        m_stack->setCurrentWidget(m_start);
        return;
    }
    ensureView()->setPageVisible(true);
}

void BrowserTab::deactivate() {
    m_lastActive = QDateTime::currentDateTime();
    if (m_view) m_view->setPageVisible(false);
}

bool BrowserTab::readerShown() const { return m_reader && m_stack->currentWidget() == m_reader; }

void BrowserTab::showReader(const QString& html) {
    if (!m_reader) {
        WebView::Options o;
        o.profileId = m_profileId;
        o.inPrivate = m_private;
        m_reader = new WebView(std::move(o), this);
        m_stack->addWidget(m_reader);
        connect(m_reader, &WebView::webMessage, this, [this](const QJsonObject& m) {
            if (m.value("type").toString() == "closeReader") hideReader();
        });
        // Clicking a link inside the reader opens it in the real page.
        connect(m_reader, &WebView::newWindowRequested, this, [this](const QUrl& u, com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args) {
            args->put_Handled(TRUE);
            hideReader();
            if (m_view) m_view->navigate(u);
        });
    }
    m_reader->navigateToString(html);
    m_stack->setCurrentWidget(m_reader);
    if (m_view) m_view->setPageVisible(false);
    m_reader->setPageVisible(true);
    emit changed();
}

void BrowserTab::hideReader() {
    if (!m_reader) return;
    m_reader->setPageVisible(false);
    if (m_view) { m_stack->setCurrentWidget(m_view); m_view->setPageVisible(true); }
    emit changed();
}

} // namespace sb

// MainWindow: the flagship layer — Normal / Ultra-Low RAM Minimalistic (Zen) mode, AI side panel, undo, Ctrl-hold
// badges, Space routing, Copy Clean Link / QR, zoom badge, password vault pills and extra windows.
#include "ui/MainWindow.h"
#include "perf/AdaptivePerformance.h"
#include "ui/redesign/ResourceIndicator.h"
#include "ui/ExtensionToolbar.h"
#include "core/Engine.h"
#include "core/WebView.h"
#include "features/CleanUrl.h"
#include "features/LiveFolderWorker.h"
#include "features/SiteStore.h"
#include "features/Vault.h"
#include "storage/Database.h"
#include "ui/BrowserTab.h"
#include "ui/Controls.h"
#include "ui/Flagship.h"
#include "ui/QuickSwitcher.h"
#include "ui/Overlays.h"
#include <QVariantAnimation>
#include "ui/SplitView.h"
#include "ui/TabSwitcher.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLocale>
#include <QJsonDocument>
#include <QLabel>
#include <QPixmapCache>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <algorithm>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
#endif

namespace sb {

static QString jsLiteral(const QString& s) {
    const QByteArray a = QJsonDocument(QJsonArray{s}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(a.mid(1, a.size() - 2));
}

static void trimWorkingSet() {
    QPixmapCache::clear();
#ifdef _WIN32
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
#endif
}

// ============================================================ Zen mode
void MainWindow::setZenMode(bool on) {
    if (on == m_zen) return;
    m_zen = on;
    WebView::s_poolEnabled = !on;                      // Zen = lowest RAM: no pre-warmed page waiting in the background
    if (on) WebView::dropWarm();
    if (!s_ephemeral) Database::setSetting("ui.mode", on ? "zen" : "normal");
    FloatCard::closeAllPopovers();
    if (m_badges) m_badges->hide();
    if (on) {
        m_preZenDrawer = m_drawer;
        m_preZenTopTabs = m_topTabsMode;
        if (!s_ephemeral) {
            Database::setSetting("zen.preDrawer", m_drawer);
            Database::setSetting("zen.preTopTabs", m_topTabsMode);
        }
        if (m_topTabsMode) setTopTabs(false);
        if (m_sidebarAnim) m_sidebarAnim->stop();
        m_drawer = true;                                   // sidebar 0px; the 8px left edge slides the frosted drawer out
        if (m_ai) { m_ai->unload(); m_ai->setProperty("open", false); m_ai->hide(); }
        m_feeds->stop();                                   // no RSS polling
        SidebarTree::s_previewsEnabled = false;            // no hover preview cards
    } else {
        if (!s_ephemeral) {
            m_preZenDrawer = Database::setting("zen.preDrawer", m_preZenDrawer).toBool();
            m_preZenTopTabs = Database::setting("zen.preTopTabs", m_preZenTopTabs).toBool();
        }
        m_drawer = m_preZenDrawer;
        if (!s_ephemeral) Database::setSetting("ui.sidebarMode", m_drawer ? 2 : 0);
        m_feeds->start();
        SidebarTree::s_previewsEnabled = true;
        for (auto* t : m_tabs) if (t->view()) t->view()->setMemoryTargetLow(false);
    }
    // 36px header <-> 28px strip (domain pill + RAM badge + caption buttons)
    m_header->setFixedHeight(on ? 28 : kHeaderH);
    if (m_extBar) m_extBar->setProperty("zen", on);
    relayoutHeader();                       // the toolbar shows / hides its items for Zen
    m_zenCenter->setVisible(on);
    m_winControls->setButtonHeight(on ? 28 : 34);
    if (!on) updateZoomBadge(); else if (m_zoomPop) m_zoomPop->hide();
    applyShellLayout();
    if (!on && m_preZenTopTabs) setTopTabs(true);
    rebuildChrome();
    if (on) {
        m_ramBadge->setText(tr("Zen • …"));
        QTimer::singleShot(350, this, &MainWindow::zenSqueeze);
        toast(tr("Minimalistic Mode · background tabs sleep · Ctrl+Shift+M for Normal"));
    } else {
        QTimer::singleShot(0, this, &MainWindow::updateRamBadge);
        toast(tr("Normal Mode"));
    }
}

// Live memory figure: the Zen strip's RAM badge, and the "Zen • 51 MB" toggle pill in Normal Mode.
void MainWindow::updateRamBadge() {
    if (isMinimized() || !isVisible()) return;
    const auto smp = AdaptivePerformance::instance()->last();
    if (smp.sysTotalMb == 0) return;                 // no sample yet
    const quint64 mb = smp.atlasMb + smp.engineMb;
    if (m_zen) m_ramBadge->setText(tr("Zen • %1").arg(ResourceIndicator::format(mb)));
    updateResourceIndicator();
}

static bool tabOnScreen(BrowserTab* t, BrowserTab* active, SplitView* sv, QStackedWidget* stack) {
    if (t == active) return true;
    return sv && sv->contains(t) && stack->currentWidget() == sv;
}

// Entering Zen: suspend every background tab, LOW memory target, drop caches, trim the working set.
void MainWindow::zenSqueeze() {
    if (!m_zen) return;
    for (auto* t : m_tabs) {
        WebView* v = t->view();
        if (!v || tabOnScreen(t, m_active, splitFor(t->spaceId()), m_stack)) continue;
        v->setMemoryTargetLow(true);
        if (!t->isPlayingAudio() && !t->keepAwake() && !(m_pip && m_pip->tab() == t)) v->trySuspend();
    }
    trimWorkingSet();
    QTimer::singleShot(1500, this, [] { AdaptivePerformance::instance()->sampleNow(); });
}

void MainWindow::scheduleZenSuspend(BrowserTab* left) {
    QPointer<BrowserTab> tp(left);
    QTimer::singleShot(3000, this, [this, tp] {
        if (!m_zen || !tp || !m_tabs.contains(tp.data()) || !tp->view()) return;
        if (tabOnScreen(tp, m_active, splitFor(tp->spaceId()), m_stack)) return;
        tp->view()->setMemoryTargetLow(true);
        if (!tp->isPlayingAudio() && !tp->keepAwake() && !(m_pip && m_pip->tab() == tp)) tp->view()->trySuspend();
        trimWorkingSet();
    });
}

void MainWindow::showModeTip() {
    TipPill::showTip(this, tr("Tip: Press Ctrl+Shift+M anytime to switch between Normal Mode and Ultra-Low RAM Minimalistic Mode"),
                     "tips.modeShown");
}

// ============================================================ AI side panel
void MainWindow::toggleAiPanel() {
    if (m_zen) { toast(tr("The AI panel stays unloaded in Minimalistic Mode · Ctrl+Shift+M for Normal")); return; }
    if (!m_ai) {
        m_ai = new AiPanel(m_central);
        m_hbox->addWidget(m_ai);
        connect(m_ai, &AiPanel::openInTab, this, [this](const QUrl& u) { newTab(u, true); });
        connect(m_ai, &AiPanel::closeRequested, this, [this] { m_ai->setProperty("open", false); m_ai->hide(); });
    }
    const bool open = !m_ai->property("open").toBool();
    m_ai->setProperty("open", open);
    if (!open) { m_ai->hide(); if (auto* v = activeView()) v->focusPage(); return; }
    m_ai->showFor(Workspace::instance()->currentSpace().profileId);
    applyShellLayout();
    QTimer::singleShot(0, this, [this] { if (m_ai && m_ai->view()) m_ai->view()->focusPage(); });
}

// ============================================================ undo (zaps, unpins)
bool MainWindow::undoLast(bool onlyRecent) {
    if (m_undo.isEmpty()) return false;
    const UndoItem it = m_undo.last();
    if (onlyRecent && QDateTime::currentMSecsSinceEpoch() - it.at > 20000) return false;
    m_undo.removeLast();
    if (it.kind == 0) {
        SiteStore::instance()->removeHideRule(it.host, it.selector);
        toast(tr("Restored the last hidden element"));
    } else {
        m_undoing = true;
        const Pin p = Workspace::instance()->addPin(it.pin.spaceId, it.pin.title, it.pin.url, it.pin.folderId, it.pin.favorite);
        m_undoing = false;
        for (auto* t : m_tabs)
            if (t->spaceId() == p.spaceId && t->pinId().isEmpty() && t->url().toString() == p.url) { t->setPinId(p.id); break; }
        toast(it.pin.favorite ? tr("Favourite restored") : tr("Pin restored"));
    }
    if (m_hiddenPop && m_hiddenPop->isVisible()) m_hiddenPop->rebuild();
    return true;
}

// ============================================================ Ctrl-hold badges
void MainWindow::pollCtrl() {
#ifdef _WIN32
    auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    bool held = isActiveWindow() && !isMinimized() && down(VK_CONTROL) && !down(VK_SHIFT) && !down(VK_MENU) && !down(VK_LWIN);
#else
    bool held = false;
#endif
    if (!held) {
        m_ctrlTimer.stop();   // polling runs only while Ctrl is held; the key hook starts it again
        m_ctrlSince = 0;
        m_ctrlUsed = false;
        if (m_badges && m_badges->isVisible()) m_badges->hide();
        return;
    }
#ifdef _WIN32
    for (int vk = '0'; vk <= 'Z' && !m_ctrlUsed; ++vk) if ((vk <= '9' || vk >= 'A') && down(vk)) m_ctrlUsed = true;   // Ctrl+<key> chord
    if (down(VK_TAB) || down(VK_LBUTTON) || down(VK_RBUTTON) || down(VK_MBUTTON)) m_ctrlUsed = true;
#endif
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_ctrlSince) { m_ctrlSince = now; return; }
    const bool blocked = m_ctrlUsed || QApplication::activePopupWidget() || QApplication::activeModalWidget()
                         || (m_switcher && m_switcher->isVisible()) || (m_palette && m_palette->isVisible());
    if (blocked) { if (m_badges && m_badges->isVisible()) m_badges->hide(); return; }
    if (now - m_ctrlSince < 300 || (m_badges && m_badges->isVisible())) return;

    QList<CtrlBadges::Badge> list;
    const auto pills = m_sidebar->workspacePillRects();               // Ctrl+1..3: workspaces
    for (int i = 0; i < pills.size() && i < 3; ++i) list.push_back({pills[i], QString::number(i + 1), false});
    int n = 3;                                                          // Ctrl+4..8: favourites / tabs
    for (const auto& t : m_sidebar->slotTargets()) {
        if (t.kind == SlotTarget::NewTab) { list.push_back({t.global, "9", false}); continue; }
        if (++n > 8) continue;
        list.push_back({t.global, QString::number(n), t.kind == SlotTarget::Favorite});
    }
    if (list.isEmpty() && m_topTabsMode && m_topBar->isVisible()) {       // tabs on top: favicon tabs, then the tab strip
        for (int i = 0; i < m_topPins->count() && n < 8; ++i)
            if (auto* b = qobject_cast<QToolButton*>(m_topPins->itemAt(i)->widget()))
                list.push_back({QRect(b->mapToGlobal(QPoint(0, 0)), b->size()), QString::number(++n), true});
        for (int i = 0; i < m_topTabs->count() && n < 8; ++i) {
            const QRect r = m_topTabs->tabRect(i);
            list.push_back({QRect(m_topTabs->mapToGlobal(r.topLeft()), r.size()), QString::number(++n), true});
        }
    }
    if (list.isEmpty()) return;
    if (!m_badges) m_badges = new CtrlBadges;
    m_badges->showBadges(list);
}

// ============================================================ Space routing
// Settings › Spaces & Profiles: one rule per line, "github.com -> Work" (subdomains match too).
QString MainWindow::routedSpace(const QUrl& url) const {
    const QString host = url.host().toLower();
    if (host.isEmpty()) return {};
    const QString rules = Database::setting("routing.rules").toString();
    if (rules.trimmed().isEmpty()) return {};
    for (const QString& line : rules.split('\n', Qt::SkipEmptyParts)) {
        QString l = line.trimmed();
        if (l.startsWith('#')) continue;
        const int arrow = l.indexOf("->");
        if (arrow <= 0) continue;
        QString dom = l.left(arrow).trimmed().toLower();
        const QString space = l.mid(arrow + 2).trimmed();
        if (dom.contains("://")) dom = QUrl(dom).host();
        if (dom.startsWith("*.")) dom = dom.mid(2);
        if (dom.startsWith("www.")) dom = dom.mid(4);
        while (dom.endsWith('/')) dom.chop(1);
        if (dom.isEmpty() || space.isEmpty()) continue;
        if (host != dom && !host.endsWith("." + dom)) continue;
        for (const auto& s : Workspace::instance()->spaces())
            if (s.name.compare(space, Qt::CaseInsensitive) == 0) return s.id;
    }
    return {};
}

// ============================================================ Copy Clean Link, QR, zoom badge
void MainWindow::copyCleanLink() {
    WebView* v = activeView();
    const QUrl u = v && !v->url().isEmpty() ? v->url() : (m_active ? m_active->url() : QUrl());
    if (u.isEmpty()) { toast(tr("Open a page first")); return; }
    QApplication::clipboard()->setText(stripTrackers(u, true).toString(QUrl::FullyEncoded));
    toast(tr("Copied clean link!"));
}

void MainWindow::showQr() {
    WebView* v = activeView();
    const QUrl u = v && !v->url().isEmpty() ? v->url() : (m_active ? m_active->url() : QUrl());
    if (u.isEmpty() || !u.scheme().startsWith("http")) { toast(tr("Open a web page first")); return; }
    if (!m_qr) {
        m_qr = new QrPopover(this);
        connect(m_qr, &QrPopover::copied, this, [this] { toast(tr("QR code copied")); });
    }
    if (m_qr->isVisible()) { m_qr->hide(); return; }
    if (m_qr->justClosed()) return;
    const QPoint anchor = m_omnibox->isVisible() ? m_omnibox->mapToGlobal(QPoint(m_omnibox->width() - 20, m_omnibox->height()))
                                                 : contentGlobalRect().topRight() + QPoint(-140, 0);
    m_qr->openFor(stripTrackers(u, true), anchor);
}

// Zoom pill inside the URL bar + its popover follow the active view.
void MainWindow::updateZoomBadge() {
    if (!m_omnibox) return;
    WebView* v = activeView();
    const double z = v && v->isReady() ? v->zoom() : 1.0;
    const bool autoFit = v && v->zoomIsAutoFit();
    m_omnibox->setZoom(m_zen || !v ? 1.0 : z, autoFit);
    // Translate shows for pages in another language; the key shows when the vault has a login for this site.
    const QString lang = m_active ? m_pageLang.value(m_active) : QString();
    const QString target = Database::setting("translate.target", QLocale().name().left(2)).toString().left(2);
    m_omnibox->setTranslateVisible(!m_zen && !lang.isEmpty() && lang != "en" && lang != target);
    m_omnibox->setKeyVisible(!m_zen && m_active && !m_active->isPrivate()
                             && !Vault::find(m_active->profileId(), m_active->url().host()).isEmpty());
    if (m_zoomPop && m_zoomPop->isVisible()) {
        if (!v) m_zoomPop->hide(); else m_zoomPop->setZoom(z, autoFit);
    }
}

// ============================================================ password vault pills
void MainWindow::offerFill(BrowserTab* tab) {
    if (!tab || tab->isPrivate() || !tab->view()) return;
    const QString host = tab->url().host();
    const auto entries = Vault::find(tab->profileId(), host);
    if (entries.isEmpty()) return;
    if (!m_pwPill) m_pwPill = new ActionPill(this);
    const Vault::Entry e = entries.first();
    QPointer<BrowserTab> tp(tab);
    const QString who = e.username.isEmpty() ? tr("your saved account") : e.username;
    m_pwPill->ask(contentGlobalRect(), tr("Sign in to %1").arg(Vault::originKey(host)),
                  entries.size() > 1 ? tr("Fill the password for %1? (%2 saved accounts)").arg(who).arg(entries.size())
                                     : tr("Fill the saved password for %1?").arg(who),
                  tr("Fill"), tr("Not now"), [this, tp, e, host](bool ok) {
        if (!ok || !tp || !tp->view() || tp->url().host() != host) return;     // page moved on: never fill elsewhere
        const QString pw = Vault::password(e.id);
        if (pw.isEmpty()) { toast(tr("Couldn't unlock that password")); return; }
        tp->view()->executeScript(QString("window.__sbFill&&window.__sbFill(%1,%2)").arg(jsLiteral(e.username), jsLiteral(pw)));
    });
}

void MainWindow::offerSave(BrowserTab* tab, const QString& user, const QString& pass) {
    if (!tab || tab->isPrivate() || pass.isEmpty() || !Database::setting("vault.offer", true).toBool()) return;
    const QString origin = Vault::originKey(tab->url().host());
    if (origin.isEmpty() || Vault::isNever(tab->profileId(), origin) || Vault::has(tab->profileId(), origin, user, pass)) return;
    const QString key = origin + '\n' + user + '\n' + QString::number(qHash(pass));
    if (key == m_lastPwOffer) return;
    m_lastPwOffer = key;
    if (!m_pwPill) m_pwPill = new ActionPill(this);
    const QString profile = tab->profileId();
    m_pwPill->ask(contentGlobalRect(), tr("Save password for %1?").arg(origin),
                  tr("Save the password for %1 on %2 in your encrypted vault?").arg(user.isEmpty() ? tr("this account") : user, origin),
                  tr("Save"), tr("Never for this site"), [this, profile, origin, user, pass](bool ok) {
        if (!ok) { Vault::setNever(profile, origin); return; }
        toast(Vault::save(profile, origin, user, pass) ? tr("Password saved (encrypted with Windows DPAPI)") : tr("Couldn't save the password"));
        updateZoomBadge();                                   // the key appears in the URL pill
    }, 20000);
}

// ============================================================ extra windows
void MainWindow::openNewWindow(const QStringList& args) {
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), args))
        toast(tr("Couldn't open a new window"));
}

} // namespace sb

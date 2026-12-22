// MainWindow: the header toolbar as one layout system.
//
// Every header item is registered once with a priority and a "wanted" rule (mode, Zen, layout, content). On every
// resize or content change relayoutHeader() decides what is shown:
//   1. essentials (sidebar toggle, back, forward, reload, address bar, window buttons) always stay;
//   2. the address bar gets 200-480 px, shrinking first when space runs short;
//   3. the remaining items are added by priority while they fit at their natural width;
//   4. anything that doesn't fit, or that Settings > Toolbar hides, is in the ⋮ menu at the right, so nothing is
//      squeezed, clipped or overlapped and everything stays reachable.
// Widgets keep their natural size (no compression below sizeHint), which is what clipped the old "Zen • 512 MB" pill.
#include "ui/MainWindow.h"
#include "app/Edition.h"
#include "perf/AdaptivePerformance.h"
#include "storage/Database.h"
#include "ui/Controls.h"
#include "ui/ExtensionToolbar.h"
#include "ui/QuickSwitcher.h"
#include "ui/Theme.h"
#include "ui/redesign/MediaController.h"
#include "ui/redesign/ResourceIndicator.h"
#include "ui/redesign/ToolbarPill.h"
#include "ui/redesign/ToolbarPrefs.h"
#include "ui/BrowserTab.h"
#include "model/Workspace.h"
#include <QEvent>
#include <QHBoxLayout>
#include <QMenu>
#include <QTimer>
#include <QToolButton>
#include <algorithm>

namespace sb {

namespace {
// Re-fits the toolbar when the header is resized or a child asks for a new size (e.g. the memory text grew).
class HeaderWatcher : public QObject {
public:
    HeaderWatcher(QObject* parent, std::function<void()> fn) : QObject(parent), m_fn(std::move(fn)) {
        m_timer.setSingleShot(true);
        m_timer.setInterval(0);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] { m_fn(); });
    }
    bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::Resize || e->type() == QEvent::LayoutRequest || e->type() == QEvent::Show) m_timer.start();
        return false;
    }
private:
    std::function<void()> m_fn;
    QTimer m_timer;
};
}

QWidget* MainWindow::anchorFor(QWidget* b) const {
    if (b && b->isVisible()) return b;
    if (m_moreBtn && m_moreBtn->isVisible()) return m_moreBtn;
    return b;
}

bool MainWindow::ramIndicatorWanted() const { return !m_zen && ToolbarPrefs::shows("ram"); }

void MainWindow::updateResourceIndicator() {
    if (!m_ramInd) return;
    const auto s = AdaptivePerformance::instance()->last();
    if (s.sysTotalMb == 0) return;
    const auto& t = AdaptivePerformance::instance()->thresholds();
    const bool pressure = (t.engineWarnMb && s.engineMb >= t.engineWarnMb)
                          || (t.freeRamWarn > 0 && s.sysAvailMb < quint64(double(s.sysTotalMb) * t.freeRamWarn));
    m_ramInd->setSample(s, pressure);
}

void MainWindow::initToolbar() {
    auto* hl = qobject_cast<QHBoxLayout*>(m_header->layout());
    if (!hl) return;
    auto mkBtn = [this](Theme::Glyph g, const QString& tip) {
        auto* b = new QToolButton(m_header);
        b->setObjectName("Chrome");
        b->setIcon(Theme::instance()->glyph(g, 16));
        b->setIconSize({16, 16});
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setAutoRaise(true);
        b->setFixedSize(30, 30);
        b->setFocusPolicy(Qt::NoFocus);
        b->setProperty("glyph", int(g));
        return b;
    };
    // The old "Zen • 512 MB" pill was a toggle and a readout in one, and got clipped. Now: a Zen pill and a
    // separate RAM pill, both at their natural width.
    const int pillAt = m_modePill ? hl->indexOf(m_modePill) : hl->count();
    if (m_modePill) {
        hl->removeWidget(m_modePill);
        m_normalOnly.removeAll(m_modePill);
        m_modePill->hide();
        m_modePill->deleteLater();
        m_modePill = nullptr;
    }
    m_zenBtn = new ToolbarPill(Theme::Leaf, tr("Zen"), m_header);
    m_zenBtn->setIconColor(Theme::instance()->palette().success);
    connect(Theme::instance(), &Theme::changed, m_zenBtn, [this] { m_zenBtn->setIconColor(Theme::instance()->palette().success); });
    m_zenBtn->setToolTip(tr("Zen: Ultra-Low RAM Minimalistic Mode (Ctrl+Shift+M)"));
    connect(m_zenBtn, &QAbstractButton::clicked, this, [this] { setZenMode(!m_zen); });
    m_ramInd = new ResourceIndicator(m_header);
    m_ramInd->windowRect = [this] { return QRect(mapToGlobal(QPoint(0, 0)), size()); };
    m_ramInd->openMore = [this] {
        if (EditionManager::instance()->allows(Feature::ResourceDiagnostics)) openDiagnostics(); else openSettingsPage("performance");
    };
    hl->insertWidget(pillAt, m_zenBtn, 0, Qt::AlignVCenter);
    hl->insertWidget(pillAt + 1, m_ramInd, 0, Qt::AlignVCenter);
    // ⋮ : always there, just before the divider and the window buttons. Holds what the toolbar doesn't show.
    m_moreBtn = mkBtn(Theme::MoreVertical, tr("More (everything the toolbar doesn't show)"));
    QFrame* div = m_header->findChild<QFrame*>("HeaderDivider");
    hl->insertWidget(div ? hl->indexOf(div) : hl->count() - 1, m_moreBtn, 0, Qt::AlignVCenter);
    connect(m_moreBtn, &QToolButton::clicked, this, &MainWindow::openToolbarOverflow);
    if (m_extBar) connect(m_extBar, &ExtensionToolbar::contentChanged, this, &MainWindow::relayoutHeader);
    if (m_mediaCtl) {
        m_mediaCtl->describeTab = [this](BrowserTab* t) -> QString {
            if (!t) return {};
            if (t == m_active) return tr("This tab");
            const auto list = spaceTabs(t->spaceId());
            const int i = int(list.indexOf(t));
            const QString n = i >= 0 ? tr("Tab %1").arg(i + 1) : tr("Another tab");
            if (t->spaceId() != Workspace::instance()->currentSpaceId()) return Workspace::instance()->space(t->spaceId()).name + QStringLiteral(" · ") + n;
            return n;
        };
    }

    QWidget* sideToggle = m_normalOnly.value(0);
    auto normal = [this] { return !m_zen; };
    auto pref = [this](const QString& id) { return [this, id] { return !m_zen && ToolbarPrefs::shows(id); }; };
    auto click = [](QAbstractButton* b) { return [b](QWidget*) { if (b) b->click(); }; };
    m_tb = {
        {{}, sideToggle, 100, normal, {}, 0, {}},
        {{}, m_hBack, 100, normal, {}, 0, {}},
        {{}, m_hForward, 100, normal, {}, 0, {}},
        {{}, m_hReload, 100, normal, {}, 0, {}},
        {{}, m_omnibox, 100, normal, {}, 0, {}},
        {{}, m_moreBtn, 100, [] { return true; }, {}, 0, {}},
        {{}, div, 100, normal, {}, 0, {}},
        {"media", m_mediaCtl ? m_mediaCtl->button() : nullptr, 90,
         [this] { return m_mediaCtl && m_mediaCtl->hasSessions() && ToolbarPrefs::shows("media"); },
         tr("Media controls"), int(Theme::Music), [this](QWidget* a) { if (m_mediaCtl) m_mediaCtl->openPopover(a); }},
        {{}, m_hNewTab, 85, [this] { return m_topTabsMode && !m_zen; }, tr("New Tab"), int(Theme::Add), click(m_hNewTab)},
        {"extensions", m_hExt, 80, pref("extensions"), tr("Extensions"), int(Theme::Puzzle), click(m_hExt)},
        {"downloads", m_hDownloads, 75, pref("downloads"), tr("Downloads"), int(Theme::Download), click(m_hDownloads)},
        {"zen", m_zenBtn, 70, pref("zen"), tr("Zen Mode"), int(Theme::Leaf), click(m_zenBtn)},
        {"ram", m_ramInd, 65, [this] { return ramIndicatorWanted(); }, tr("RAM"), int(Theme::Cpu),
         [this](QWidget* a) { if (m_ramInd) m_ramInd->openDetails(a); }},
        {"bookmarks", m_hBookmarks, 50, pref("bookmarks"), tr("Bookmarks"), int(Theme::Bookmark), click(m_hBookmarks)},
        {"split", m_hSplit, 45, pref("split"), tr("Split View"), int(Theme::Split), click(m_hSplit)},
        {"extbar", m_extBar, 40, [this] { return !m_zen && m_extBar && m_extBar->buttonCount() > 0 && ToolbarPrefs::shows("extbar"); },
         {}, int(Theme::Puzzle), {}},                         // its extensions are reachable from Extensions
        {"boosts", m_hBoosts, 30, pref("boosts"), tr("Site Boosts"), int(Theme::Boost), click(m_hBoosts)},
    };
    m_header->installEventFilter(new HeaderWatcher(this, [this] { relayoutHeader(); }));
    connect(Theme::instance(), &Theme::changed, this, [this] { relayoutHeader(); });
    updateResourceIndicator();
    relayoutHeader();
}

void MainWindow::relayoutHeader() {
    if (m_tb.isEmpty() || !m_header || m_inRelayout) return;
    m_inRelayout = true;
    auto* hl = qobject_cast<QHBoxLayout*>(m_header->layout());
    const int spacing = hl ? std::max(0, hl->spacing()) : 4;
    const QMargins mg = hl ? hl->contentsMargins() : QMargins();
    const int avail = m_header->width() - mg.left() - mg.right();
    // Fixed parts: window buttons, the explicit gaps in the layout, and a drag zone to move the window by.
    const int kDragMin = 56, kOmniMin = 200, kOmniMax = 480, kGaps = 6 + 4 + 6 + 4;
    int used = kDragMin + kGaps + (m_winControls ? m_winControls->sizeHint().width() + spacing : 0);
    auto width = [spacing](QWidget* w) { return w->sizeHint().width() + spacing; };

    QList<int> optional;
    bool omni = false;
    for (int i = 0; i < m_tb.size(); ++i) {
        const auto& it = m_tb[i];
        if (!it.w) continue;
        const bool want = it.wanted ? it.wanted() : true;
        if (!want) continue;
        if (it.priority >= 100) {
            if (it.w == m_omnibox) { omni = true; used += kOmniMin + spacing; }
            else used += width(it.w);
        } else {
            optional << i;
        }
    }
    std::stable_sort(optional.begin(), optional.end(), [this](int a, int b) { return m_tb[a].priority > m_tb[b].priority; });
    int optionalTotal = 0;
    for (int i : optional) optionalTotal += width(m_tb[i].w);
    QSet<int> show;
    m_tbOverflow.clear();
    if (used + optionalTotal <= avail) {
        for (int i : optional) show.insert(i);
    } else {
        int room = avail - used;
        for (int i : optional) {
            const int w = width(m_tb[i].w);
            if (w <= room) { show.insert(i); room -= w; }
            else m_tbOverflow << i;
        }
    }
    int shownWidth = used - (omni ? kOmniMin + spacing : 0);
    for (int i = 0; i < m_tb.size(); ++i) {
        auto& it = m_tb[i];
        if (!it.w) continue;
        const bool want = it.wanted ? it.wanted() : true;
        const bool visible = want && (it.priority >= 100 || show.contains(i));
        if (it.w->isVisibleTo(m_header) != visible) it.w->setVisible(visible);
        if (visible && it.priority < 100) shownWidth += width(it.w);
    }
    if (m_moreBtn) {
        QStringList names;
        for (int i : m_tbOverflow) if (!m_tb[i].label.isEmpty()) names << m_tb[i].label;
        m_moreBtn->setToolTip(names.isEmpty() ? tr("More") : tr("More: %1").arg(names.join(", ")));
        m_moreBtn->setProperty("overflow", !names.isEmpty());
    }
    // The address bar takes what is left (minus the drag zone), between 200 and 480 px.
    if (omni && m_omnibox) {
        const int w = std::clamp(avail - shownWidth - spacing, kOmniMin, kOmniMax);
        if (m_omnibox->width() != w || m_omnibox->minimumWidth() != w) m_omnibox->setFixedWidth(w);
    }
    m_inRelayout = false;
}

void MainWindow::openToolbarOverflow() {
    // ⋮ menu: first whatever the toolbar isn't showing right now (no room, or turned off in Settings > Toolbar, or
    // the mode's default), then the everyday places, then More tools.
    auto* th = Theme::instance();
    QMenu m(this);
    auto icon = [th](int g) { return th->glyph(Theme::Glyph(g), 16, th->text2()); };
    bool any = false;
    QList<int> order;
    for (int i = 0; i < m_tb.size(); ++i) if (m_tb[i].priority < 100 && !m_tb[i].label.isEmpty()) order << i;
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) { return m_tb[a].priority > m_tb[b].priority; });
    for (int i : order) {
        const auto& it = m_tb[i];
        if (!it.w || it.w->isVisibleTo(m_header) || !it.trigger) continue;
        if (it.id == "media" && !(m_mediaCtl && m_mediaCtl->hasSessions())) continue;   // nothing playing
        if (it.w == m_hNewTab && !m_topTabsMode) continue;
        if (m_zen && it.id != "media" && it.id != "zen" && it.id != "ram") continue;
        QString text = it.label;
        if (it.w == m_ramInd && m_ramInd) text = m_ramInd->summary();
        if (it.w == m_zenBtn && m_zen) text = tr("Leave Zen Mode");
        auto trigger = it.trigger;
        m.addAction(icon(it.glyph), text, this, [this, trigger] { if (trigger) trigger(m_moreBtn); });
        any = true;
    }
    if (any) m.addSeparator();
    m.addAction(icon(Theme::History), tr("History"), this, [this] { openLibrary("history"); })->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    m.addAction(icon(Theme::Bookmark), tr("Library"), this, [this] { openLibrary("bookmarks"); })->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    m.addSeparator();
    auto* tools = m.addMenu(icon(Theme::Settings), tr("More tools"));
    tools->addAction(icon(Theme::Command), tr("Command palette"), this, [this] { m_palette->open(); })->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    tools->addAction(icon(Theme::Grid), tr("Customise toolbar…"), this, [this] { openSettingsPage("toolbar"); });
    if (EditionManager::instance()->allows(Feature::ResourceDiagnostics))
        tools->addAction(icon(Theme::Activity), tr("Diagnostics"), this, [this] { openDiagnostics(); });
    tools->addAction(icon(Theme::Settings), tr("Settings"), this, [this] { openSettingsPage("general"); });
    m_moreBtn->setDown(true);
    m.exec(m_moreBtn->mapToGlobal(QPoint(m_moreBtn->width() - m.sizeHint().width(), m_moreBtn->height() + 4)));
    m_moreBtn->setDown(false);
}

} // namespace sb

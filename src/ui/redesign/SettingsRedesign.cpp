// Settings pages added by the redesign: Atlas Mode, theme presets and customisation, Performance, Downloads,
// Atlas Intelligence, Backup & Reset, Updates, and the privacy consent rows. They share CardBox / pageShell with
// the original pages in Dialogs.cpp, so the whole window reads as one design.
#include "ui/Dialogs.h"
#include "ui/StartPage.h"
#include "app/BackupManager.h"
#include "app/Diagnostics.h"
#include "app/Edition.h"
#include "app/Paths.h"
#include "app/UpdateManager.h"
#include "perf/AdaptivePerformance.h"
#include "storage/Database.h"
#include "storage/Migrations.h"
#include "ui/Controls.h"
#include "ui/Modal.h"
#include "ui/SettingsParts.h"
#include "ui/Theme.h"
#include "ui/design/Components.h"
#include "ui/redesign/ToolbarPrefs.h"
#include <QButtonGroup>
#include <QColorDialog>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>

namespace sb {
using namespace settingsui;

static PillButton* pill(const QString& text) {
    auto* b = new PillButton(text);
    b->setFixedHeight(30);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

static QLabel* note(const QString& text) {
    auto* l = new QLabel(text);
    l->setWordWrap(true);
    l->setFont(Theme::instance()->uiFont(12));
    l->setStyleSheet(QString("color:%1;").arg(Theme::instance()->muted().name()));
    return l;
}

// ------------------------------------------------------------------ Atlas Mode
QWidget* SettingsDialog::modePage() {
    return pageShell(tr("Atlas Mode"), [this](QVBoxLayout* v) {
        auto* em = EditionManager::instance();
        const auto hw = AdaptivePerformance::instance()->hardware();
        const Edition rec = EditionPolicy::recommended(hw.totalRamMb, hw.cores);
        v->addWidget(note(tr("All three modes are free. Your bookmarks, history, passwords, profiles, Spaces and sessions "
                             "are kept when you switch. Switching restarts Atlas and reopens your tabs.")));
        auto* row = new QHBoxLayout;
        row->setSpacing(12);
        struct M { Edition e; Theme::Glyph g; QString blurb; };
        const QList<M> modes{{Edition::Minimal, Theme::Leaf, tr("The page and nothing else. Lowest memory use.")},
                             {Edition::Balanced, Theme::Layers, tr("Everyday productivity with curated themes.")},
                             {Edition::Premium, Theme::Crown, tr("Every tool, widgets, workflows and full customisation.")}};
        for (const M& m : modes) {
            auto* c = new OptionCard;
            c->setIcon(m.g);
            c->setTitle(EditionPolicy::displayName(m.e));
            c->setSubtitle(m.blurb);
            if (m.e == em->edition()) c->setBadge(tr("Current"));
            else if (m.e == rec) c->setBadge(tr("Recommended"));
            if (em->hasPendingSwitch() && em->pendingEdition() == m.e) c->setFooter(tr("Starts at the next restart"));
            c->setChecked(m.e == em->edition());
            c->setMinimumHeight(150);
            const Edition e = m.e;
            connect(c, &QAbstractButton::clicked, this, [this, e, c] {
                c->setChecked(e == EditionManager::instance()->edition());
                if (e == EditionManager::instance()->edition()) return;
                emit modeSwitchRequested(int(e));
                accept();
            });
            row->addWidget(c);
        }
        v->addLayout(row);
        v->addWidget(note(tr("This PC: %1 GB of memory, %2 processor threads. We recommend %3.")
                              .arg(QString::number(hw.totalRamMb / 1024.0, 'f', 0)).arg(hw.cores).arg(EditionPolicy::displayName(rec))));
        if (em->hasPendingSwitch()) {
            auto* card = new CardBox;
            auto* cancel = pill(tr("Cancel switch"));
            connect(cancel, &QPushButton::clicked, this, [cancel] {
                EditionManager::instance()->cancelPendingSwitch();
                cancel->setEnabled(false);
                cancel->setText(QObject::tr("Cancelled"));
            });
            card->row(tr("%1 starts next time").arg(EditionPolicy::displayName(em->pendingEdition())),
                      tr("Restart Atlas to switch now, or cancel to stay in %1.").arg(EditionPolicy::displayName(em->edition())), cancel);
            auto* restart = pill(tr("Restart now"));
            connect(restart, &QPushButton::clicked, this, [this] { emit restartRequested(); accept(); });
            card->row(tr("Restart"), tr("Your tabs reopen after the restart."), restart);
            v->addWidget(card);
        }
        auto* lean = new CardBox;
        auto* t = new ToggleSwitch;
        t->setChecked(em->leanActive());
        connect(t, &QAbstractButton::toggled, this, [](bool on) {
            auto* em = EditionManager::instance();
            if (em->is(Edition::Minimal)) em->setMinimalLean(on); else em->setLeanOption(on);
        });
        lean->row(em->is(Edition::Minimal) ? tr("Lean (instead of Compact)") : tr("Lean Mode"),
                  tr("Hides the sidebar until you need it, turns off previews, shadows and pre-loading, and sleeps idle tabs "
                     "sooner. Your mode stays the same."), t);
        v->addWidget(lean);
    });
}

// ------------------------------------------------------------------ Appearance: theme (top card)
QWidget* SettingsDialog::themeCard() {
    auto* em = EditionManager::instance();
    auto* th = Theme::instance();
    auto* card = new CardBox;
    // Accent (every mode)
    auto* accents = new QWidget;
    auto* al = new QHBoxLayout(accents);
    al->setContentsMargins(0, 0, 0, 0);
    al->setSpacing(6);
    auto* group = new QButtonGroup(accents);
    auto addSwatch = [&](const QString& name, const QString& hex) {
        auto* b = new QPushButton;
        b->setCheckable(true);
        b->setFixedSize(24, 24);
        b->setToolTip(name);
        b->setCursor(Qt::PointingHandCursor);
        const QString fill = hex.isEmpty() ? th->palette().accent.name() : hex;
        b->setStyleSheet(QString("QPushButton{background:%1;border-radius:12px;border:2px solid transparent;}"
                                 "QPushButton:checked{border:2px solid %2;}").arg(fill, th->text().name()));
        b->setChecked(th->accentChoice().compare(hex, Qt::CaseInsensitive) == 0);
        connect(b, &QPushButton::clicked, this, [hex] { Theme::instance()->setAccentChoice(hex); });
        group->addButton(b);
        al->addWidget(b);
    };
    addSwatch(tr("Default"), QString());
    for (const auto& [name, hex] : Theme::accentChoices()) addSwatch(name, hex);
    card->row(tr("Accent colour"), tr("Buttons, selection and focus rings. The Atlas logo keeps its own colours."), accents);

    if (em->allows(Feature::PresetThemes)) {
        auto* presets = new QWidget;
        auto* pl = new QHBoxLayout(presets);
        pl->setContentsMargins(0, 0, 0, 0);
        pl->setSpacing(6);
        auto* pg = new QButtonGroup(presets);
        for (const auto& p : Theme::presets()) {
            auto* b = new QPushButton(p.name);
            b->setObjectName("Chip");
            b->setCheckable(true);
            b->setChecked(th->presetId() == p.id);
            const QString id = p.id;
            connect(b, &QPushButton::clicked, this, [id] { Theme::instance()->setPreset(id); });
            pg->addButton(b);
            pl->addWidget(b);
        }
        card->row(tr("Theme"), tr("Curated palettes, each with a light and a dark version."), presets, true);
    }
    if (em->allows(Feature::CustomTheme)) {
        // Premium: individual colours, corner radius, density, font, background, gradients. Each has its own reset.
        auto colourRow = [&](const QString& key, const QString& title) {
            auto* w = new QWidget;
            auto* l = new QHBoxLayout(w);
            l->setContentsMargins(0, 0, 0, 0);
            l->setSpacing(6);
            auto* pick = pill(th->custom(key).toString().isEmpty() ? tr("Theme default") : th->custom(key).toString());
            connect(pick, &QPushButton::clicked, this, [this, key, pick] {
                const QColor c = QColorDialog::getColor(QColor(Theme::instance()->custom(key).toString()), this, tr("Choose a colour"));
                if (!c.isValid()) return;
                Theme::instance()->setCustom(key, c.name());
                pick->setText(c.name());
            });
            auto* reset = new QPushButton(tr("Reset"));
            reset->setObjectName("Ghost");
            connect(reset, &QPushButton::clicked, this, [key, pick] {
                Theme::instance()->setCustom(key, QVariant());
                pick->setText(QObject::tr("Theme default"));
            });
            l->addWidget(pick);
            l->addWidget(reset);
            card->row(title, {}, w);
        };
        colourRow("accent", tr("Custom accent"));
        colourRow("canvas", tr("Window background"));
        colourRow("surface", tr("Cards and panels"));
        colourRow("text", tr("Text colour"));
        auto* radius = new SegmentedControl({tr("Sharp"), tr("Rounded"), tr("Soft")});
        radius->setCurrentIndex(th->custom("radius").isValid() ? th->custom("radius").toInt() : 1);
        connect(radius, &SegmentedControl::currentIndexChanged, this, [](int i) { Theme::instance()->setCustom("radius", i); });
        card->row(tr("Corners"), {}, radius);
        auto* density = new SegmentedControl({tr("Compact"), tr("Regular"), tr("Comfortable")});
        const QString d = th->custom("density").toString();
        density->setCurrentIndex(d == "compact" ? 0 : d == "comfortable" ? 2 : 1);
        connect(density, &SegmentedControl::currentIndexChanged, this, [](int i) {
            Theme::instance()->setCustom("density", i == 0 ? "compact" : i == 2 ? "comfortable" : "regular");
        });
        card->row(tr("Density"), tr("Row and control heights across Atlas."), density);
        auto* font = new QComboBox;
        font->addItems({tr("Segoe UI Variable (default)"), "Segoe UI", "Bahnschrift", "Consolas"});
        const QString f = th->custom("font").toString();
        if (int i = font->findText(f); i > 0) font->setCurrentIndex(i);
        connect(font, &QComboBox::currentIndexChanged, this, [font](int i) {
            Theme::instance()->setCustom("font", i == 0 ? QVariant() : QVariant(font->currentText()));
        });
        card->row(tr("Interface font"), tr("Text inside pages is not affected."), font);
        auto* grad = new ToggleSwitch;
        grad->setChecked(th->custom("gradients").toBool());
        connect(grad, &QAbstractButton::toggled, this, [](bool on) { Theme::instance()->setCustom("gradients", on); });
        card->row(tr("Soft gradients"), tr("Subtle gradients on cards and the New Tab page."), grad);
        auto* bg = new QWidget;
        auto* bl = new QHBoxLayout(bg);
        bl->setContentsMargins(0, 0, 0, 0);
        auto* choose = pill(th->backgroundImage().isEmpty() ? tr("Choose image") : QFileInfo(th->backgroundImage()).fileName());
        connect(choose, &QPushButton::clicked, this, [this, choose] {
            const QString f = QFileDialog::getOpenFileName(this, tr("New Tab background"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                                                           tr("Images (*.png *.jpg *.jpeg *.webp)"));
            if (f.isEmpty()) return;
            Theme::instance()->setCustom("background", f);
            choose->setText(QFileInfo(f).fileName());
        });
        auto* clear = new QPushButton(tr("Reset"));
        clear->setObjectName("Ghost");
        connect(clear, &QPushButton::clicked, this, [choose] { Theme::instance()->setCustom("background", QVariant()); choose->setText(QObject::tr("Choose image")); });
        bl->addWidget(choose);
        bl->addWidget(clear);
        card->row(tr("New Tab background"), {}, bg);
        auto* layout = new SegmentedControl({tr("Standard"), tr("Minimal")});
        layout->setCurrentIndex(em->setting("ntp.layout", "standard").toString() == "minimal" ? 1 : 0);
        connect(layout, &SegmentedControl::currentIndexChanged, this, [](int i) { Database::setSetting("ntp.layout", i == 1 ? "minimal" : "standard"); });
        card->row(tr("New Tab layout"), tr("Minimal shows only the search box and your shortcuts."), layout);
        auto* widgets = new QWidget;
        auto* wl = new QHBoxLayout(widgets);
        wl->setContentsMargins(0, 0, 0, 0);
        wl->setSpacing(6);
        const QList<QPair<QString, QString>> ws{{"continue", tr("Continue browsing")}, {"notes", tr("Notes")}, {"tasks", tr("Today's tasks")}, {"focus", tr("Focus timer")}};
        for (const auto& [key, name] : ws) {
            auto* b = new QPushButton(name);
            b->setObjectName("Chip");
            b->setCheckable(true);
            b->setChecked(em->setting("ntp.widgets." + key, true).toBool());
            connect(b, &QPushButton::toggled, this, [key](bool on) { Database::setSetting("ntp.widgets." + key, on); });
            wl->addWidget(b);
        }
        card->row(tr("New Tab widgets"), tr("Shown on every new tab. Applies to tabs you open next."), widgets, true);
    } else if (em->allows(Feature::DashboardNewTab)) {
        auto* layout = new SegmentedControl({tr("Dashboard"), tr("Minimal")});
        layout->setCurrentIndex(Database::setting("ntp.layout", "standard").toString() == "minimal" ? 1 : 0);
        connect(layout, &SegmentedControl::currentIndexChanged, this, [](int i) { Database::setSetting("ntp.layout", i == 1 ? "minimal" : "standard"); });
        card->row(tr("New Tab"), tr("Dashboard adds the date, recent pages and notes under the search box."), layout);
    }
    auto* reset = pill(tr("Reset appearance"));
    connect(reset, &QPushButton::clicked, this, [this] {
        if (!CustomModalDialog::question(this, tr("Reset appearance?"),
                                         tr("Theme, accent, colours, corners, density, font and background go back to the defaults "
                                            "of this mode. Your browsing data is not touched."), tr("Reset"), true))
            return;
        Theme::instance()->resetAppearance();
        accept();
    });
    card->row(tr("Reset appearance"), tr("Back to this mode's default look."), reset);
    return card;
}

// ------------------------------------------------------------------ Performance
QWidget* SettingsDialog::performancePage() {
    return pageShell(tr("Performance"), [this](QVBoxLayout* v) {
        auto* ap = AdaptivePerformance::instance();
        const auto hw = ap->hardware();
        const auto& t = ap->thresholds();
        v->addWidget(note(tr("Atlas watches its own memory and processor use and adjusts automatically. Small changes "
                             "(lighter animations, trimmed caches) happen on their own; bigger ones, like Lean Mode or putting tabs "
                             "to sleep, are always offered first and never change your mode.")));
        auto* card = new CardBox;
        const auto s = ap->last();
        auto* now = new QLabel(tr("Atlas %1 MB · pages %2 MB · %3% CPU · %4 of %5 GB free")
                                   .arg(s.atlasMb).arg(s.engineMb).arg(QString::number(s.cpuPercent, 'f', 0))
                                   .arg(QString::number(s.sysAvailMb / 1024.0, 'f', 1)).arg(QString::number(s.sysTotalMb / 1024.0, 'f', 1)));
        now->setFont(Theme::instance()->uiFont(12, QFont::Medium));
        card->row(tr("Right now"), tr("Atlas's own interface is measured separately from the web pages it shows."), now);
        auto* tier = new QLabel(t.tier);
        card->row(tr("Hardware profile"), tr("%1 GB memory, %2 threads. Atlas picks its limits from this; there's nothing to tune.")
                                              .arg(QString::number(hw.totalRamMb / 1024.0, 'f', 0)).arg(hw.cores), tier);
        auto* motion = new ToggleSwitch;
        motion->setChecked(Database::setting("appearance.reduceMotion", false).toBool());
        connect(motion, &QAbstractButton::toggled, this, [](bool on) { EditionManager::instance()->setReducedMotion(on); });
        card->row(tr("Reduce animations"), tr("Fades and slides become instant."), motion);
        auto* tb = pill(tr("Toolbar settings"));
        connect(tb, &QPushButton::clicked, this, [this] { openPage("toolbar"); });
        card->row(tr("RAM indicator"), tr("Show or hide it in Settings > Toolbar."), tb);
        v->addWidget(card);
        if (EditionManager::instance()->allows(Feature::ResourceDiagnostics)) {
            auto* d = new CardBox;
            auto* open = pill(tr("Open diagnostics"));
            connect(open, &QPushButton::clicked, this, [this] { emit diagnosticsRequested(); accept(); });
            d->row(tr("Diagnostics"), tr("Live memory, CPU and interface responsiveness for the last 15 minutes, with export."), open);
            v->addWidget(d);
        }
    });
}

// ------------------------------------------------------------------ Toolbar
QWidget* SettingsDialog::toolbarPage() {
    return pageShell(tr("Toolbar"), [this](QVBoxLayout* v) {
        auto* em = EditionManager::instance();
        v->addWidget(note(tr("Choose which buttons to show on the toolbar in %1. Anything you hide, or that doesn't fit in a "
                             "narrow window, is still one click away in the ⋮ menu.").arg(EditionPolicy::displayName(em->edition()))));
        auto* card = new CardBox;
        for (const auto& it : ToolbarPrefs::items()) {
            auto* t = new ToggleSwitch;
            t->setChecked(ToolbarPrefs::shows(it.id));
            const QString id = it.id;
            connect(t, &QAbstractButton::toggled, this, [id](bool on) { ToolbarPrefs::setShows(id, on); });
            card->row(it.label, it.hint, t);
        }
        v->addWidget(card);
        {
            auto* bm = new CardBox;
            auto* t = new ToggleSwitch;
            t->setChecked(StartPage::showsBookmarks());
            connect(t, &QAbstractButton::toggled, this, [](bool on) { StartPage::setShowsBookmarks(on); });
            bm->row(tr("Bookmarks on the New Tab page"),
                    tr("Shown under the search box. When off, find them with Ctrl+K or Ctrl+Shift+B."), t);
            v->addWidget(bm);
        }
        if (em->is(Edition::Premium)) {
            auto* look = new CardBox;
            auto* style = new SegmentedControl({tr("Memory"), tr("Memory and CPU"), tr("Atlas + pages")});
            const QString st = Database::setting("toolbar.ramStyle", "memory").toString();
            style->setCurrentIndex(st == "cpu" ? 1 : st == "split" ? 2 : 0);
            connect(style, &SegmentedControl::currentIndexChanged, this, [](int i) {
                Database::setSetting("toolbar.ramStyle", i == 1 ? "cpu" : i == 2 ? "split" : "memory");
            });
            look->row(tr("RAM indicator shows"), tr("Click the indicator for the full breakdown."), style);
            v->addWidget(look);
        }
        auto* reset = new CardBox;
        auto* b = pill(tr("Reset"));
        connect(b, &QPushButton::clicked, this, [this] {
            ToolbarPrefs::reset();
            CustomModalDialog::info(this, tr("Toolbar"), tr("The toolbar is back to the %1 defaults.")
                                                             .arg(EditionPolicy::displayName(EditionManager::instance()->edition())));
            accept();
        });
        reset->row(tr("Reset toolbar"), tr("Back to this mode's default buttons."), b);
        v->addWidget(reset);
    });
}

// ------------------------------------------------------------------ Downloads
QWidget* SettingsDialog::downloadsPage() {
    return pageShell(tr("Downloads"), [this](QVBoxLayout* v) {
        auto* card = new CardBox;
        auto* folder = pill(Database::setting("downloads.folder").toString().isEmpty() ? tr("Windows Downloads folder")
                                                                                       : QDir::toNativeSeparators(Database::setting("downloads.folder").toString()));
        connect(folder, &QPushButton::clicked, this, [this, folder] {
            const QString d = QFileDialog::getExistingDirectory(this, tr("Save downloads to"), Database::setting("downloads.folder").toString());
            if (d.isEmpty()) return;
            Database::setSetting("downloads.folder", d);
            folder->setText(QDir::toNativeSeparators(d));
        });
        auto* def = new QPushButton(tr("Reset"));
        def->setObjectName("Ghost");
        connect(def, &QPushButton::clicked, this, [folder] { Database::setSetting("downloads.folder", QString()); folder->setText(QObject::tr("Windows Downloads folder")); });
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(folder);
        l->addWidget(def);
        card->row(tr("Save files to"), {}, w);
        auto* keep = new SegmentedControl({tr("30 days"), tr("90 days"), tr("Forever")});
        const int days = Database::setting("downloads.keepDays", 90).toInt();
        keep->setCurrentIndex(days == 30 ? 0 : days == 0 ? 2 : 1);
        connect(keep, &SegmentedControl::currentIndexChanged, this, [](int i) { Database::setSetting("downloads.keepDays", i == 0 ? 30 : i == 1 ? 90 : 0); });
        card->row(tr("Keep download history"), tr("Only the list in the Library; your files are never deleted."), keep);
        v->addWidget(card);
        v->addWidget(note(tr("Pause, resume, cancel and open downloads from the downloads pill or Library (Ctrl+J).")));
    });
}

// ------------------------------------------------------------------ Atlas Intelligence
QWidget* SettingsDialog::intelligencePage() {
    return pageShell(tr("Atlas Intelligence"), [this](QVBoxLayout* v) {
        v->addWidget(note(tr("Atlas Intelligence opens the AI assistant you already use in a side panel (Ctrl+E), signed in "
                             "with your own account. Atlas has no AI server and sends nothing on its own; it only loads when you open it.")));
        auto* card = new CardBox;
        auto* provider = new SegmentedControl({"ChatGPT", "Claude", "Gemini"});
        provider->setCurrentIndex(std::clamp(Database::setting("ai.provider", 0).toInt(), 0, 2));
        connect(provider, &SegmentedControl::currentIndexChanged, this, [](int i) { Database::setSetting("ai.provider", i); });
        card->row(tr("Assistant"), tr("Change it any time from the panel's header."), provider);
        auto* ctx = new ToggleSwitch;
        ctx->setChecked(Database::setting("ai.pageContext", false).toBool());
        connect(ctx, &QAbstractButton::toggled, this, [](bool on) { Database::setSetting("ai.pageContext", on); });
        card->row(tr("Let me send page text"), tr("Adds \u201CSummarise page\u201D and \u201CExplain selection\u201D to Ctrl+K. Each one "
                                                  "puts the text in the assistant's message box; nothing is sent until you press send."), ctx);
        v->addWidget(card);
    });
}

// ------------------------------------------------------------------ Backup & Reset
QWidget* SettingsDialog::dataPage() {
    return pageShell(tr("Backup & Reset"), [this](QVBoxLayout* v) {
        v->addWidget(note(tr("Atlas keeps everything on this PC. A backup is one file you can keep anywhere. Passwords and "
                             "cookies are never in it; they stay protected by Windows in your profile.")));
        auto* card = new CardBox;
        auto* exp = pill(tr("Export…"));
        connect(exp, &QPushButton::clicked, this, [this] {
            const QString f = QFileDialog::getSaveFileName(this, tr("Export Atlas backup"),
                                                           QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(BackupManager::suggestedFileName()),
                                                           tr("Atlas backup (*.atlasbackup)"));
            if (f.isEmpty()) return;
            const auto r = BackupManager::exportTo(f);
            CustomModalDialog::info(this, tr("Export backup"), r.ok ? tr("Saved %1 items to %2.").arg(r.rows).arg(QDir::toNativeSeparators(r.path))
                                                                   : tr("The backup wasn't saved: %1").arg(r.error));
        });
        card->row(tr("Export a backup"), tr("Bookmarks, history, Spaces, profiles, collections, notes, sessions, settings and extension list."), exp);
        auto* imp = pill(tr("Import…"));
        connect(imp, &QPushButton::clicked, this, [this] {
            const QString f = QFileDialog::getOpenFileName(this, tr("Import Atlas backup"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
                                                           tr("Atlas backup (*.atlasbackup)"));
            if (f.isEmpty()) return;
            const auto r = BackupManager::importFrom(f);
            CustomModalDialog::info(this, tr("Import backup"),
                                    r.ok ? tr("Added %1 items. Nothing you already had was changed. Restart Atlas to see everything.").arg(r.rows)
                                         : tr("Nothing was imported: %1").arg(r.error));
        });
        card->row(tr("Import a backup"), tr("Adds what's missing and keeps what you have. A copy of your data is saved first."), imp);
        auto* folder = pill(tr("Open folder"));
        connect(folder, &QPushButton::clicked, this, [] { QDir().mkpath(Paths::backupsDir()); QDesktopServices::openUrl(QUrl::fromLocalFile(Paths::backupsDir())); });
        card->row(tr("Automatic safety copies"), tr("Taken before every database upgrade and import. The last six are kept."), folder);
        v->addWidget(card);

        auto* reset = new CardBox;
        auto addReset = [&](const QString& title, const QString& sub, const QString& confirmText, std::function<void()> run) {
            auto* b = pill(tr("Reset"));
            connect(b, &QPushButton::clicked, this, [this, title, confirmText, run] {
                if (!CustomModalDialog::question(this, title + "?", confirmText, tr("Reset"), true)) return;
                run();
                emit restartRequested();
                accept();
            });
            reset->row(title, sub, b);
        };
        addReset(tr("Reset layout"), tr("Sidebar width and style, tab position and New Tab layout."),
                 tr("Atlas restarts with the default layout of this mode. Tabs, bookmarks and history are kept."), [] {
                     for (const char* k : {"ui.sidebarWidth", "ui.sidebarRail", "ui.topTabs", "ui.edgeToEdge", "edition.layoutApplied",
                                           "ntp.layout", "ui.sidebarDrawer"})
                         Database::exec("DELETE FROM settings WHERE key=?", {QString::fromLatin1(k)});
                     Database::exec("DELETE FROM settings WHERE key LIKE 'ntp.widgets.%'");
                 });
        addReset(tr("Reset all customisations"), tr("Appearance, layout, shortcuts and New Tab, for every mode."),
                 tr("Appearance, layout, keyboard shortcuts and New Tab go back to the defaults. Bookmarks, history, passwords, "
                    "profiles, Spaces and sessions are not touched. Atlas restarts."), [] {
                     Theme::instance()->resetAppearance();
                     for (const char* p : {"ui.%", "appearance.%", "ntp.%", "shortcut.%", "shortcuts.%", "newtab.%", "edition.layoutApplied"})
                         Database::exec("DELETE FROM settings WHERE key LIKE ?", {QString::fromLatin1(p)});
                 });
        v->addWidget(reset);
    });
}

// ------------------------------------------------------------------ Updates
QWidget* SettingsDialog::updatesPage() {
    return pageShell(tr("Updates"), [this](QVBoxLayout* v) {
        auto* card = new CardBox;
        auto* ver = new QLabel(QStringLiteral(SB_VERSION) + (UpdateManager::buildCommit().isEmpty() ? QString() : " (" + UpdateManager::buildCommit().left(7) + ")"));
        card->row(tr("Version"), tr("Atlas Redesign, %1").arg(EditionPolicy::displayName(EditionManager::instance()->edition())), ver);
        auto* check = pill(tr("Check now"));
        connect(check, &QPushButton::clicked, this, [this] { emit checkUpdatesRequested(); accept(); });
        card->row(tr("Check for updates"),
                  tr("When an update is ready Atlas tells you, with what's new. You can install it now or later; after a few days it "
                     "downloads by itself and installs the next time you open Atlas. Atlas never restarts on its own."), check);
        v->addWidget(card);
        const QString db = Paths::dataRoot() + "/browser.db";
        v->addWidget(note(tr("Data schema v%1. Upgrades keep a copy of your data first and never remove anything.")
                              .arg(Migrations::latestVersion())));
        if (Theme::instance()->uiFamily().startsWith("MiSans"))   // its licence asks the app to say it uses MiSans
            v->addWidget(note(tr("Interface font: MiSans by Xiaomi, used under the MiSans font licence (in the fonts folder).")));
        Q_UNUSED(db);
    });
}

// ------------------------------------------------------------------ Privacy (consent rows)
QWidget* SettingsDialog::privacyExtras() {
    auto* card = new CardBox;
    auto* crash = new ToggleSwitch;
    crash->setChecked(Diagnostics::crashReportsAllowed());
    connect(crash, &QAbstractButton::toggled, this, [](bool on) { Diagnostics::setCrashReportsAllowed(on); });
    card->row(tr("Offer to send crash reports"),
              tr("Off by default. After a crash Atlas asks first, and the report opens for you to review. It never includes pages or history."), crash);
    auto* perf = new ToggleSwitch;
    perf->setChecked(Diagnostics::perfDiagnosticsAllowed());
    connect(perf, &QAbstractButton::toggled, this, [](bool on) { Diagnostics::setPerfDiagnosticsAllowed(on); });
    card->row(tr("Include performance figures"), tr("Adds anonymous memory and timing numbers to crash reports you choose to send."), perf);
    card->row(tr("Telemetry"), tr("Atlas has no analytics or tracking. Nothing leaves this PC unless you send it."), nullptr);
    return card;
}

} // namespace sb

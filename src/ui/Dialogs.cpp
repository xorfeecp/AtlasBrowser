#include "ui/Dialogs.h"
#include "ui/SettingsParts.h"
#include "app/Edition.h"
#include "features/DefaultBrowser.h"
#include "ui/Theme.h"
#include "ui/Controls.h"
#include "ui/FirefoxImportCard.h"
#include "core/AdBlocker.h"
#include "core/Engine.h"
#include "core/WebView.h"
#include "features/Search.h"
#include "features/SiteStore.h"
#include "features/Extensions.h"
#include "features/CrxInstaller.h"
#include "ui/Sidebar.h"
#include <QToolButton>
#include <QDir>
#include <QFileInfo>
#include "model/Workspace.h"
#include "storage/Database.h"
#include <QBoxLayout>
#include <QButtonGroup>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QWindow>
#include <functional>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include "ui/Modal.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QDir>
#include <QFileInfo>
#include <QKeySequenceEdit>
#include <QGridLayout>
#include <memory>
#include <QRegularExpressionValidator>
#include <QPainter>
#include <QPainterPath>
#include "features/Commands.h"
#include "features/Vault.h"
#include <QVBoxLayout>

namespace sb {

// ------------------------------------------------------------- CSS editor
CssEditorDialog::CssEditorDialog(const QString& host, WebView* preview, QWidget* parent)
    : QDialog(parent), m_host(host), m_preview(preview) {
    setWindowTitle(tr("Style for %1").arg(host));
    auto* lay = new QVBoxLayout(this);
    auto* hint = new QLabel(tr("CSS applied to <b>%1</b> and its subdomains, before the page paints.").arg(host), this);
    lay->addWidget(hint);
    m_edit = new QPlainTextEdit(this);
    QFont mono("Cascadia Code");
    mono.setStyleHint(QFont::Monospace);
    mono.setPixelSize(13);
    m_edit->setFont(mono);
    m_edit->setPlaceholderText("body { font-family: Inter, sans-serif; }\n.sidebar { display: none; }");
    m_edit->setPlainText(SiteStore::instance()->css(host));
    m_edit->setTabStopDistance(QFontMetricsF(mono).horizontalAdvance(' ') * 2);
    lay->addWidget(m_edit, 1);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, this);
    lay->addWidget(box);

    // Live preview: write into a dedicated <style> without persisting.
    connect(m_edit, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_preview) return;
        const QString css = QString::fromUtf8(QJsonDocument(QJsonArray{m_edit->toPlainText()}).toJson(QJsonDocument::Compact));
        m_preview->executeScript(QString(
            "(function(c){var s=document.getElementById('__sb_preview');"
            "if(!s){s=document.createElement('style');s.id='__sb_preview';document.documentElement.appendChild(s);}"
            "s.textContent=c;})(%1[0]);").arg(css));
    });
    auto clearPreview = [this] {
        if (m_preview) m_preview->executeScript("var s=document.getElementById('__sb_preview'); if(s) s.remove();");
    };
    connect(box, &QDialogButtonBox::accepted, this, [this, clearPreview] {
        clearPreview();
        SiteStore::instance()->setCss(m_host, m_edit->toPlainText());
        accept();
    });
    connect(box, &QDialogButtonBox::rejected, this, [this, clearPreview] { clearPreview(); reject(); });
    connect(box->button(QDialogButtonBox::Reset), &QPushButton::clicked, this, [this] { m_edit->clear(); });
    resize(620, 460);
}

// ---------------------------------------------------------------- Space
SpaceDialog::SpaceDialog(const QString& spaceId, QWidget* parent) : QDialog(parent), m_spaceId(spaceId) {
    auto* ws = Workspace::instance();
    const Space s = ws->space(spaceId);
    setWindowTitle(spaceId.isEmpty() ? tr("New Space") : tr("Edit Space"));
    auto* form = new QFormLayout(this);
    m_name = new QLineEdit(s.name, this);
    m_name->setPlaceholderText(tr("Work, Personal, Study…"));
    form->addRow(tr("Name"), m_name);

    m_color = s.color.isValid() ? s.color : Workspace::palette()[ws->spaces().size() % 8];
    auto* colors = new QHBoxLayout;
    auto* group = new QList<QToolButton*>;
    for (const auto& c : Workspace::palette()) {
        auto* b = new QToolButton(this);
        b->setFixedSize(22, 22);
        b->setCheckable(true);
        b->setChecked(c == m_color);
        auto style = [c](bool on) {
            return QString("QToolButton{border-radius:11px;background:%1;border:%2;}")
                .arg(c.name(), on ? "2px solid palette(text)" : "1px solid rgba(0,0,0,40)");
        };
        b->setStyleSheet(style(b->isChecked()));
        connect(b, &QToolButton::clicked, this, [this, b, c, group] {
            m_color = c;
            for (auto* o : *group) { o->setChecked(o == b); }
            for (int i = 0; i < group->size(); ++i)
                (*group)[i]->setStyleSheet(QString("QToolButton{border-radius:11px;background:%1;border:%2;}")
                    .arg(Workspace::palette()[i].name(), (*group)[i] == b ? "2px solid palette(text)" : "1px solid rgba(0,0,0,40)"));
        });
        group->push_back(b);
        colors->addWidget(b);
    }
    connect(this, &QObject::destroyed, [group] { delete group; });
    colors->addStretch();
    form->addRow(tr("Colour"), colors);

    m_profile = new QComboBox(this);
    for (const auto& p : ws->profiles()) m_profile->addItem(p.name, p.id);
    m_profile->addItem(tr("Own isolated container (separate sign-ins)"), QString("__container__"));
    m_profile->addItem(tr("New profile…"), QString("__new__"));
    m_profile->setToolTip(tr("Spaces that share a profile share cookies and sign-ins. An isolated container keeps its own "
                             "WebView2 data folder, so another Google or work account stays signed in at the same time."));
    const int idx = m_profile->findData(s.profileId);
    m_profile->setCurrentIndex(idx >= 0 ? idx : 0);
    form->addRow(tr("Profile"), m_profile);
    form->addRow(new QLabel(tr("<small>Spaces linked to different profiles keep separate sign-ins, cookies and history.</small>"), this));

    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (!spaceId.isEmpty() && ws->spaces().size() > 1) {
        auto* del = box->addButton(tr("Delete Space"), QDialogButtonBox::DestructiveRole);
        connect(del, &QPushButton::clicked, this, [this] {
            Workspace::instance()->removeSpace(m_spaceId);
            m_spaceId.clear();
            QDialog::reject();
        });
    }
    form->addRow(box);
    connect(box, &QDialogButtonBox::accepted, this, &SpaceDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    resize(420, 0);
}

void SpaceDialog::accept() {
    auto* ws = Workspace::instance();
    QString profileId = m_profile->currentData().toString();
    if (profileId == "__container__") {
        const QString base = m_name->text().trimmed().isEmpty() ? tr("Space") : m_name->text().trimmed();
        profileId = ws->addProfile(tr("%1 container").arg(base)).id;      // its own user-data folder
    } else if (profileId == "__new__") {
        bool ok = false;
        const QString n = CustomModalDialog::getText(this, tr("New Profile"), tr("Profile name"), {}, &ok);
        if (!ok || n.trimmed().isEmpty()) return;
        profileId = ws->addProfile(n.trimmed()).id;
    }
    const QString name = m_name->text().trimmed().isEmpty() ? tr("Space") : m_name->text().trimmed();
    if (m_spaceId.isEmpty()) {
        m_spaceId = ws->addSpace(name, m_color, profileId).id;
    } else {
        Space s = ws->space(m_spaceId);
        s.name = name; s.color = m_color; s.profileId = profileId;
        ws->updateSpace(s);
    }
    QDialog::accept();
}

// ------------------------------------------------------------- Settings
// ------------------------------------------------------------- Settings
using namespace settingsui;

namespace {

// Keyboard shortcut drawn as keycaps: [Ctrl] + [Shift] + [M]. Click to record a new one.
class Keycaps : public QWidget {
public:
    std::function<void()> onClick;
    explicit Keycaps(QWidget* parent = nullptr) : QWidget(parent) { setCursor(Qt::PointingHandCursor); setFixedHeight(26); }
    void setSequence(const QKeySequence& k) {
        m_parts = k.isEmpty() ? QStringList{QObject::tr("Not set")} : k.toString(QKeySequence::NativeText).split('+', Qt::SkipEmptyParts);
        if (!k.isEmpty() && k.toString(QKeySequence::NativeText).endsWith("++")) m_parts << "+";
        m_empty = k.isEmpty();
        QFont f = Theme::instance()->uiFont(11, QFont::DemiBold);
        int w = 0;
        for (const auto& p : m_parts) w += QFontMetrics(f).horizontalAdvance(p) + 16 + 6;
        setFixedWidth(std::max(40, w));
        update();
    }
protected:
    void mousePressEvent(QMouseEvent*) override { if (onClick) onClick(); }
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f = th->uiFont(11, QFont::DemiBold);
        p.setFont(f);
        int x = 0;
        for (const auto& part : m_parts) {
            const int w = QFontMetrics(f).horizontalAdvance(part) + 16;
            const QRectF r(x + 0.5, 1.5, w - 1, height() - 5);
            QPainterPath path;
            path.addRoundedRect(r, 6, 6);
            if (!m_empty) p.fillPath(path.translated(0, 1.5), QColor("#E5E7EB"));       // keycap lip
            p.fillPath(path, m_empty ? th->canvas() : th->surface());
            p.setPen(QPen(th->hairline(), 1));
            p.drawPath(path);
            p.setPen(m_empty ? th->muted() : th->text());
            p.drawText(r, Qt::AlignCenter, part);
            x += w + 6;
        }
    }
private:
    QStringList m_parts;
    bool m_empty = false;
};

} // namespace

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    auto* th = Theme::instance();
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 24, 24, 24);
    auto* shell = new QFrame(this);
    shell->setObjectName("DialogShell");
    shell->setStyleSheet(QString("QFrame#DialogShell{background:%1;border:1px solid %2;border-radius:14px;}")
                             .arg(th->surface().name(), th->hairline().name(QColor::HexArgb)));
    auto* shadow = new QGraphicsDropShadowEffect(shell);
    shadow->setBlurRadius(44);
    shadow->setOffset(0, 14);
    shadow->setColor(QColor(0, 0, 0, 64));
    shell->setGraphicsEffect(shadow);
    outer->addWidget(shell);

    auto* root = new QHBoxLayout(shell);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- left nav rail
    auto* rail = new QFrame(shell);
    rail->setObjectName("NavRail");
    rail->setFixedWidth(210);
    auto* rl = new QVBoxLayout(rail);
    rl->setContentsMargins(10, 52, 10, 12);
    rl->setSpacing(2);
    auto* stack = new QStackedWidget(shell);
    m_stack = stack;
    // Search across every setting: filters the page list by the words on each page.
    auto* search = new QLineEdit(rail);
    search->setObjectName("Search");
    search->setPlaceholderText(tr("Search settings"));
    search->setClearButtonEnabled(true);
    search->addAction(th->glyph(Theme::Search, 14, th->muted()), QLineEdit::LeadingPosition);
    rl->addWidget(search);
    rl->addSpacing(8);
    connect(search, &QLineEdit::textChanged, this, &SettingsDialog::filterNav);
    auto* em = EditionManager::instance();
    struct Nav { QString key, name; Theme::Glyph glyph; QWidget* page; };
    QList<Nav> navs = {
        {"general", tr("General"), Theme::Settings, generalPage()},
        {"mode", tr("Atlas Mode"), Theme::Layers, modePage()},
        {"appearance", tr("Appearance"), Theme::Swatch, appearancePage()},
        {"toolbar", tr("Toolbar"), Theme::Grid, toolbarPage()},
        {"search", tr("Search"), Theme::Search, searchPage()},
        {"privacy", tr("Privacy & Security"), Theme::Shield, privacyPage()},
        {"spaces", tr("Spaces & Profiles"), Theme::Folder, profilesPage()},
        {"extensions", tr("Extensions"), Theme::Puzzle, extensionsPage()},
        {"downloads", tr("Downloads"), Theme::Download, downloadsPage()},
        {"performance", tr("Performance"), Theme::Activity, performancePage()},
        {"intelligence", tr("Atlas Intelligence"), Theme::Sparkle, intelligencePage()},
        {"shortcuts", tr("Keyboard Shortcuts"), Theme::Keyboard, shortcutsPage()},
        {"import", tr("Import Data"), Theme::Inbox, importPage()},
        {"data", tr("Backup & Reset"), Theme::Database, dataPage()},
        {"updates", tr("Updates"), Theme::Refresh, updatesPage()},
    };
    Q_UNUSED(em);
    auto* group = new QButtonGroup(this);
    group->setExclusive(true);
    for (int i = 0; i < navs.size(); ++i) {
        auto* b = new QPushButton(rail);
        b->setIcon(th->glyph(navs[i].glyph, 16, th->text2()));
        b->setText("  " + QString(navs[i].name).replace(QLatin1Char('&'), QStringLiteral("&&")));   // a lone & is a mnemonic
        b->setObjectName("NavItem");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setChecked(i == 0);
        group->addButton(b, i);
        rl->addWidget(b);
        m_navButtons << b;
        m_navKeys << navs[i].key;
        QStringList words{navs[i].name};
        for (auto* l : navs[i].page->findChildren<QLabel*>()) words << l->text();
        for (auto* b2 : navs[i].page->findChildren<QAbstractButton*>()) words << b2->text();
        m_navText << words.join(' ');
        auto* scroll = new QScrollArea(stack);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setStyleSheet("QScrollArea,QScrollArea>QWidget>QWidget{background:transparent;}");
        auto* holder = new QWidget;
        auto* hl = new QVBoxLayout(holder);
        hl->setContentsMargins(28, 24, 28, 24);
        hl->addWidget(navs[i].page);
        scroll->setWidget(holder);
        stack->addWidget(scroll);
    }
    rl->addStretch(1);
    connect(group, &QButtonGroup::idClicked, stack, &QStackedWidget::setCurrentIndex);
    root->addWidget(rail);

    // ---- right: draggable 44px header + content
    auto* right = new QVBoxLayout;
    right->setContentsMargins(0, 0, 0, 0);
    right->setSpacing(0);
    auto* header = new QWidget(shell);
    header->setFixedHeight(44);
    auto* hh = new QHBoxLayout(header);
    hh->setContentsMargins(20, 0, 10, 0);
    auto* ht = new QLabel(tr("Settings"), header);
    ht->setFont(th->uiFont(12, QFont::Medium));
    ht->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    hh->addWidget(ht);
    hh->addStretch(1);
    auto* close = new QToolButton(header);
    close->setObjectName("Chrome");
    close->setIcon(th->glyph(Theme::Close, 14, th->text2()));
    close->setFixedSize(28, 28);
    close->setToolTip(tr("Close (Esc)"));
    connect(close, &QToolButton::clicked, this, &QDialog::accept);
    hh->addWidget(close);
    right->addWidget(header);
    right->addWidget(stack, 1);
    root->addLayout(right, 1);

    m_applyTimer.setSingleShot(true);
    m_applyTimer.setInterval(250);
    connect(&m_applyTimer, &QTimer::timeout, this, &SettingsDialog::apply);
    m_loading = false;
    resize(900 + 48, 640 + 48);
}

void SettingsDialog::openPage(const QString& key) {
    const int i = m_navKeys.indexOf(key);
    if (i < 0) return;
    m_navButtons[i]->setChecked(true);
    m_stack->setCurrentIndex(i);
}

void SettingsDialog::filterNav(const QString& text) {
    const QStringList words = text.simplified().split(' ', Qt::SkipEmptyParts);
    int first = -1;
    for (int i = 0; i < m_navButtons.size(); ++i) {
        bool match = true;
        for (const QString& w : words) if (!m_navText[i].contains(w, Qt::CaseInsensitive)) { match = false; break; }
        m_navButtons[i]->setVisible(match);
        if (match && first < 0) first = i;
    }
    if (first >= 0 && !m_navButtons[m_stack->currentIndex()]->isVisible()) {
        m_navButtons[first]->setChecked(true);
        m_stack->setCurrentIndex(first);
    }
}

void SettingsDialog::paintEvent(QPaintEvent*) {}

void SettingsDialog::showEvent(QShowEvent* e) {
    // Each page is as wide as its content measures in the font in use (cards, rows, labels): the window grows to the
    // widest page instead of the page sliding sideways under the nav rail when a control takes focus.
    int page = 0;
    for (int i = 0; i < m_stack->count(); ++i)
        if (auto* s = qobject_cast<QScrollArea*>(m_stack->widget(i)); s && s->widget()) {
            s->widget()->ensurePolished();
            s->setMinimumWidth(s->widget()->minimumSizeHint().width() + s->verticalScrollBar()->sizeHint().width());
            page = std::max(page, s->minimumWidth());
        }
    // Set on the window itself, now: the nested layouts would only pass the new minimum up after the first paint.
    const QMargins m = layout()->contentsMargins();
    setMinimumWidth(m.left() + m.right() + 210 /* nav rail */ + page);
    if (width() < minimumWidth()) resize(minimumWidth(), height());
    QDialog::showEvent(e);
}

void SettingsDialog::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && e->position().y() < 24 + 44 && windowHandle()) windowHandle()->startSystemMove();
}

QWidget* SettingsDialog::generalPage() {
    return pageShell(tr("General"), [this](QVBoxLayout* v) {
        auto* appearance = new CardBox;
        m_theme = new SegmentedControl({tr("Light"), tr("Dark"), tr("Auto")});
        const auto mode = Theme::instance()->mode();
        m_theme->setCurrentIndex(mode == Theme::Mode::Light ? 0 : mode == Theme::Mode::Dark ? 1 : 2);
        connect(m_theme, &SegmentedControl::currentIndexChanged, this, [this] { changed(); });
        appearance->row(tr("Appearance"), tr("Auto follows your Windows light or dark setting."), m_theme);
        m_mica = new ToggleSwitch;
        m_mica->setChecked(Theme::instance()->micaEnabled());
        connect(m_mica, &QAbstractButton::toggled, this, [this] { changed(); });
        appearance->row(tr("Mica window backdrop"), tr("Translucent Windows 11 material. Applies after a restart."), m_mica);
        v->addWidget(appearance);

        auto* look = new CardBox;
        m_layout = new SegmentedControl({tr("Expanded"), tr("Compact · 52px"), tr("Tabs on top")});
        m_layout->setCurrentIndex(Database::setting("ui.topTabs", false).toBool() ? 2
                                  : Database::setting("ui.sidebarRail", false).toBool() ? 1 : 0);
        connect(m_layout, &SegmentedControl::currentIndexChanged, this, [this] { changed(); });
        look->row(tr("Layout"), tr("Ctrl+S switches Expanded / Compact, Ctrl+Alt+S hides the sidebar, Ctrl+Shift+S puts tabs on top."), m_layout);
        auto* media = new ToggleSwitch;
        media->setChecked(Database::setting("ui.enableMiniMediaPlayer", true).toBool());
        connect(media, &QAbstractButton::toggled, this, [this](bool on) {
            Database::setSetting("ui.enableMiniMediaPlayer", on);
            emit layoutSettingsChanged();
        });
        look->row(tr("Media controls in the toolbar"), tr("A button appears while a tab plays audio or video; click it for play, pause, track, progress and volume."), media);
        auto* prev = new ToggleSwitch;
        prev->setChecked(Database::setting("ui.tabPreviews", true).toBool());
        connect(prev, &QAbstractButton::toggled, this, [](bool on) {
            Database::setSetting("ui.tabPreviews", on);
            SidebarTree::s_previewsEnabled = on;
        });
        look->row(tr("Hover tab previews"), tr("Thumbnail, full title, address and sleep state when you hover a tab."), prev);
        auto* tour = new PillButton(tr("Replay Welcome Tour"));
        tour->setFixedHeight(30);
        tour->setCursor(Qt::PointingHandCursor);
        connect(tour, &QPushButton::clicked, this, [this] { emit replayTourRequested(); accept(); });
        look->row(tr("Welcome tour"), tr("See the four-step Atlas introduction again: import, layout, smart features and the highlights."), tour);
        m_letters = new ToggleSwitch;
        m_letters->setChecked(Database::setting("ui.letterFavicons", false).toBool());
        connect(m_letters, &QAbstractButton::toggled, this, [this] { changed(); });
        look->row(tr("Favicons as letters"), tr("Show a clean monogram instead of each site's icon."), m_letters);
        m_wall = new SegmentedControl({tr("White"), tr("Dawn"), tr("Mist"), tr("Sand"), tr("Sage")});
        static const char* walls[] = {"", "dawn", "mist", "sand", "sage"};
        const QString wk = Database::setting("newtab.wall", QString()).toString();
        int wi = 0; for (int i = 0; i < 5; ++i) if (wk == QLatin1String(walls[i])) wi = i;
        m_wall->setCurrentIndex(wi);
        connect(m_wall, &SegmentedControl::currentIndexChanged, this, [this] { changed(); });
        look->row(tr("Wall for new tabs"), tr("Or drag any image onto a new tab."), m_wall);
        v->addWidget(look);

        auto* tabs = new CardBox;
        m_suspend = new SegmentedControl({tr("15 min"), tr("30 min"), tr("1 hr"), tr("Never")});
        const int sm = Database::setting("tabs.suspendMinutes", 15).toInt();
        m_suspend->setCurrentIndex(sm == 0 ? 3 : sm <= 15 ? 0 : sm <= 30 ? 1 : 2);
        connect(m_suspend, &SegmentedControl::currentIndexChanged, this, [this] { changed(); });
        tabs->row(tr("Sleep background tabs"), tr("A tab you haven't used for this long releases its memory and wakes on the same page."), m_suspend);
        m_restore = new ToggleSwitch;
        m_restore->setChecked(Database::setting("tabs.restore", true).toBool());
        connect(m_restore, &QAbstractButton::toggled, this, [this] { changed(); });
        tabs->row(tr("Reopen tabs from last time"), {}, m_restore);
        m_autoClose = new SegmentedControl({tr("Never"), tr("12 h"), tr("24 h")});
        const int ah = Database::setting("tabs.autoCloseHours", 0).toInt();
        m_autoClose->setCurrentIndex(ah == 12 ? 1 : ah == 24 ? 2 : 0);
        connect(m_autoClose, &SegmentedControl::currentIndexChanged, this, [this] { changed(); });
        tabs->row(tr("Close tabs you leave alone"), tr("Pinned tabs and favourites are never closed."), m_autoClose);
        m_autoPip = new ToggleSwitch;
        m_autoPip->setChecked(Database::setting("media.autoPip", true).toBool());
        connect(m_autoPip, &QAbstractButton::toggled, this, [this] { changed(); });
        tabs->row(tr("Float videos when you leave their tab"), tr("A playing video pops into a floating window."), m_autoPip);
        m_feed = new SegmentedControl({tr("15 min"), tr("30 min"), tr("1 hr")});
        const int fm = Database::setting("feeds.minutes", 30).toInt();
        m_feed->setCurrentIndex(fm <= 15 ? 0 : fm <= 30 ? 1 : 2);
        connect(m_feed, &SegmentedControl::currentIndexChanged, this, [this] { changed(); });
        tabs->row(tr("Refresh Live Folders"), tr("How often RSS and Atom folders check for news."), m_feed);
        v->addWidget(tabs);

        auto* sys = new CardBox;
        auto* def = new QPushButton(DefaultBrowser::isRegistered() ? tr("Open Default Apps") : tr("Make Default"));
        def->setCursor(Qt::PointingHandCursor);
        connect(def, &QPushButton::clicked, this, [def] {
            DefaultBrowser::registerForCurrentUser();
            DefaultBrowser::openDefaultAppsSettings();
            def->setText(tr("Open Default Apps"));
        });
        sys->row(tr("Default browser"), tr("Registers Search for links and .html files, then opens Windows Settings."), def);
        auto* upd = new ToggleSwitch;
        upd->setChecked(Database::setting("updates.check", true).toBool());
        connect(upd, &QAbstractButton::toggled, this, [](bool on) { Database::setSetting("updates.check", on); });
        sys->row(tr("Update notifier"), tr("Shows an “Update Ready” pill in the sidebar footer when GitHub has a newer build."), upd);
        v->addWidget(sys);

        auto* tr_ = new CardBox;
        m_translateLang = new QLineEdit(Database::setting("translate.target", QLocale().name().left(2)).toString());
        m_translateLang->setFixedWidth(80);
        connect(m_translateLang, &QLineEdit::textEdited, this, [this] { changed(); });
        tr_->row(tr("Translate pages into"), tr("Two-letter language code, e.g. en, uz, ru."), m_translateLang);
        m_translateTpl = new QLineEdit(Database::setting("translate.template",
            "https://translate.google.com/translate?sl=auto&tl={lang}&u={url}").toString());
        m_translateTpl->setToolTip(tr("{lang} = target language, {url} = page address."));
        connect(m_translateTpl, &QLineEdit::textEdited, this, [this] { changed(); });
        tr_->row(tr("Translator URL"), tr("Use {lang} and {url} as placeholders."), m_translateTpl, true);
        v->addWidget(tr_);
    });
}

QWidget* SettingsDialog::searchPage() {
    return pageShell(tr("Search"), [this](QVBoxLayout* v) {
        auto* th = Theme::instance();
        auto* card = new CardBox;
        auto badge = [th](const QString& text, bool accent) {
            auto* l = new QLabel(text);
            l->setFont(th->uiFont(12, QFont::DemiBold));
            l->setStyleSheet(accent ? QString("color:white;background:%1;border-radius:10px;padding:3px 10px;").arg(th->accent().name())
                                    : QString("color:%1;background:%2;border-radius:10px;padding:3px 10px;").arg(th->text2().name(), th->fill().name()));
            return l;
        };
        card->row(tr("Google"), tr("Type anything in the address bar, or start with g and a space."), badge(tr("Default"), true));
        card->row(tr("YouTube"), tr("Start with yt and a space: yt lo-fi beats."), badge(tr("yt"), false));
        v->addWidget(card);
        auto* note = new QLabel(tr("Suggestions appear as you type."));
        note->setFont(th->uiFont(12));
        note->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
        v->addWidget(note);
    });
}

QWidget* SettingsDialog::privacyPage() {
    return pageShell(tr("Privacy & Security"), [this](QVBoxLayout* v) {
        auto* ab = AdBlocker::instance();
        auto* card = new CardBox;
        m_adblock = new ToggleSwitch;
        m_adblock->setChecked(ab->enabled());
        connect(m_adblock, &QAbstractButton::toggled, this, [this] { changed(); });
        auto* ruleLbl = new QLabel(tr("Block ads and trackers"));
        Q_UNUSED(ruleLbl);
        card->row(tr("Block ads and trackers"), tr("The big ad networks, checked by the engine itself"), m_adblock);
        auto* thorough = new ToggleSwitch;
        thorough->setChecked(AdBlocker::thorough());
        connect(thorough, &QAbstractButton::toggled, this, [](bool on) { Database::setSetting("adblock.thorough", on); });
        card->row(tr("Thorough blocking"),
                  tr("Checks every request against the %1 filter-list rules. Pages and video load slower; new tabs use it. "
                     "uBlock Origin Lite blocks as thoroughly without the slowdown.").arg(ab->ruleCount()), thorough);
        m_lists = new QPlainTextEdit(ab->listUrls().join('\n'));
        m_lists->setFixedHeight(84);
        connect(m_lists, &QPlainTextEdit::textChanged, this, [this] { changed(); });
        card->row(tr("Filter lists"), tr("One URL per line."), m_lists, true);
        auto* update = new QPushButton(tr("Update lists now"));
        connect(update, &QPushButton::clicked, this, [this, update] {
            AdBlocker::instance()->setListUrls(m_lists->toPlainText().split('\n', Qt::SkipEmptyParts));
            AdBlocker::instance()->updateLists(true);
            update->setText(tr("Updating…"));
        });
        connect(ab, &AdBlocker::listsUpdated, update, [update](int) { update->setText(tr("Updated")); });
        card->row(tr("Refresh filter lists"), {}, update);
        auto* notif = new ToggleSwitch;
        notif->setChecked(Database::setting("privacy.blockNotifications", true).toBool());
        connect(notif, &QAbstractButton::toggled, this, [](bool on) { Database::setSetting("privacy.blockNotifications", on); });
        card->row(tr("Block notification requests"), tr("Sites can't ask to send notifications; the request is denied automatically."), notif);
        auto* strip = new ToggleSwitch;
        strip->setChecked(Database::setting("privacy.stripTrackers", true).toBool());
        connect(strip, &QAbstractButton::toggled, this, [](bool on) { Database::setSetting("privacy.stripTrackers", on); });
        card->row(tr("Strip tracking parameters"), tr("Removes utm_*, fbclid, gclid and mc_eid from links before they load."), strip);
        v->addWidget(card);

        // ---- password vault (per profile, DPAPI-encrypted)
        auto* pw = new CardBox;
        const QString profile = Workspace::instance()->currentSpace().profileId;
        auto* countLbl = new QLabel;
        countLbl->setFont(Theme::instance()->uiFont(12));
        countLbl->setStyleSheet(QString("color:%1;").arg(Theme::instance()->muted().name()));
        auto refreshCount = [countLbl, profile] {
            countLbl->setText(tr("%n saved", nullptr, Vault::count(profile)));
        };
        refreshCount();
        pw->row(tr("Saved passwords"), tr("Encrypted with Windows DPAPI for this profile (%1). Autofill and save prompts appear on sign-in pages.")
                                           .arg(Workspace::instance()->currentSpace().name), countLbl);
        auto* offer = new ToggleSwitch;
        offer->setChecked(Database::setting("vault.offer", true).toBool());
        connect(offer, &QAbstractButton::toggled, this, [](bool on) { Database::setSetting("vault.offer", on); });
        pw->row(tr("Offer to save passwords"), {}, offer);
        auto* btns = new QWidget;
        auto* bl = new QHBoxLayout(btns);
        bl->setContentsMargins(0, 0, 0, 0);
        auto* imp = new QPushButton(tr("Import CSV…"));
        auto* clr = new QPushButton(tr("Clear Vault"));
        bl->addWidget(imp);
        bl->addWidget(clr);
        connect(imp, &QPushButton::clicked, this, [this, profile, refreshCount] {
            const QString f = QFileDialog::getOpenFileName(this, tr("Import passwords (CSV from Chrome, Edge, Firefox or Bitwarden)"),
                                                           QString(), tr("CSV files (*.csv)"), nullptr, QFileDialog::DontUseNativeDialog);
            if (f.isEmpty()) return;
            QString err;
            const int n = Vault::importCsv(f, profile, &err);
            CustomModalDialog::info(this, tr("Import Passwords"), n ? tr("Imported %n password(s) into the vault.", nullptr, n) : err);
            refreshCount();
        });
        connect(clr, &QPushButton::clicked, this, [this, profile, refreshCount] {
            if (!CustomModalDialog::question(this, tr("Clear Vault"), tr("Delete every saved password for this profile?"), tr("Delete"), true)) return;
            Vault::clear(profile);
            refreshCount();
        });
        pw->row(tr("Import or clear"), tr("Firefox passwords are imported from Settings › Import Data."), btns);
        v->addWidget(pw);

        auto* eng = new CardBox;
        m_browserArgs = new QLineEdit(Database::setting("engine.args").toString());
        m_browserArgs->setPlaceholderText("--lang=en --force-dark-mode");
        connect(m_browserArgs, &QLineEdit::textEdited, this, [this] { changed(); });
        eng->row(tr("Extra engine flags"), tr("Passed to WebView2. Needs a restart."), m_browserArgs, true);
        // Raw Chromium switches live behind an expandable row so they don't clutter the page.
        auto* adv = new QPushButton(Theme::instance()->glyph(Theme::ChevronRight, 12, Theme::instance()->muted()),
                                    tr("  Advanced Engine Flags"));
        adv->setObjectName("Flat");
        adv->setCursor(Qt::PointingHandCursor);
        adv->setFocusPolicy(Qt::NoFocus);
        eng->setVisible(false);
        connect(adv, &QPushButton::clicked, this, [adv, eng] {
            const bool open = !eng->isVisible();
            eng->setVisible(open);
            adv->setIcon(Theme::instance()->glyph(open ? Theme::ChevronDown : Theme::ChevronRight, 12, Theme::instance()->muted()));
        });
        v->addWidget(adv);
        v->addWidget(eng);

        auto* note = new QLabel(tr("Atlas sends no telemetry. Private tabs (Ctrl+Shift+N) use an in-memory "
                                   "InPrivate session that is wiped when the last private tab closes. Passkeys and "
                                   "Windows Hello use the native Windows Security prompt."));
        note->setWordWrap(true);
        note->setFont(Theme::instance()->uiFont(12));
        note->setStyleSheet(QString("color:%1;").arg(Theme::instance()->muted().name()));
        v->addWidget(note);
        v->addWidget(privacyExtras());
    });
}

QWidget* SettingsDialog::profilesPage() {
    return pageShell(tr("Spaces & Profiles"), [this](QVBoxLayout* v) {
        auto* card = new CardBox;
        auto* lay = card->lay();
        auto* hint = new QLabel(tr("Each profile keeps its own cookies and logins in <small>%1\\Workspaces\\&lt;id&gt;</small> (older ones: Profiles).")
                                    .arg(Engine::dataRoot()), card);
        hint->setWordWrap(true);
        hint->setStyleSheet(QString("color:%1;padding:10px 0;").arg(Theme::instance()->muted().name()));
        lay->addWidget(hint);
        m_profiles = new QListWidget(card);
        m_profiles->setFrameShape(QFrame::NoFrame);
        m_profiles->setMinimumHeight(150);
        auto fill = [this] {
            m_profiles->clear();
            for (const auto& p : Workspace::instance()->profiles()) {
                auto* it = new QListWidgetItem(Theme::letterIcon(QString(), p.color, 16), p.name);
                it->setData(Qt::UserRole, p.id);
                m_profiles->addItem(it);
            }
        };
        fill();
        lay->addWidget(m_profiles);
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 8, 0, 8);
        auto* add = new QPushButton(tr("Add"), card);
        auto* rename = new QPushButton(tr("Rename"), card);
        auto* remove = new QPushButton(tr("Remove"), card);
        auto* ext = new QPushButton(tr("Load unpacked extension…"), card);
        row->addWidget(add); row->addWidget(rename); row->addWidget(remove); row->addStretch(); row->addWidget(ext);
        lay->addLayout(row);
        connect(add, &QPushButton::clicked, this, [this, fill] {
            bool ok = false;
            const QString n = CustomModalDialog::getText(this, tr("New Profile"), tr("Name"), {}, &ok);
            if (ok && !n.trimmed().isEmpty()) { Workspace::instance()->addProfile(n.trimmed()); fill(); }
        });
        connect(rename, &QPushButton::clicked, this, [this, fill] {
            auto* it = m_profiles->currentItem();
            if (!it) return;
            bool ok = false;
            const QString n = CustomModalDialog::getText(this, tr("Rename Profile"), tr("Name"), it->text(), &ok);
            if (ok && !n.trimmed().isEmpty()) { Workspace::instance()->renameProfile(it->data(Qt::UserRole).toString(), n.trimmed()); fill(); }
        });
        connect(remove, &QPushButton::clicked, this, [this, fill] {
            auto* it = m_profiles->currentItem();
            if (it) { Workspace::instance()->removeProfile(it->data(Qt::UserRole).toString()); fill(); }
        });
        connect(ext, &QPushButton::clicked, this, [this] {
            const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose an unpacked extension folder (with manifest.json)"));
            if (!dir.isEmpty()) emit loadExtensionRequested(dir);
        });
        v->addWidget(card);

        auto* routing = new CardBox;
        auto* rules = new QPlainTextEdit(Database::setting("routing.rules").toString());
        rules->setPlaceholderText("github.com -> Work\nyoutube.com -> Personal\nmail.google.com -> Work");
        rules->setFixedHeight(96);
        QFont mono("Cascadia Mono");
        mono.setStyleHint(QFont::Monospace);
        mono.setPixelSize(12);
        rules->setFont(mono);
        connect(rules, &QPlainTextEdit::textChanged, this, [rules] { Database::setSetting("routing.rules", rules->toPlainText()); });
        QStringList names;
        for (const auto& sp : Workspace::instance()->spaces()) names << sp.name;
        routing->row(tr("Space routing rules"), tr("One rule per line: domain -> Space. Links to that site (and its subdomains) "
                                                   "open in the named Space. Your Spaces: %1").arg(names.join(", ")), rules, true);
        v->addWidget(routing);
        auto* note = new QLabel(tr("WebView2 can load unpacked Chrome extensions into the current tab's profile. "
                                   "It can't install from the Chrome Web Store."));
        note->setWordWrap(true);
        note->setFont(Theme::instance()->uiFont(12));
        note->setStyleSheet(QString("color:%1;").arg(Theme::instance()->muted().name()));
        v->addWidget(note);
    });
}

QWidget* SettingsDialog::importPage() {
    return pageShell(tr("Import Data"), [this](QVBoxLayout* v) {
        const auto det = FirefoxImporter::detect();
        if (det.found) {
            auto* card = new FirefoxImportCard(det);
            connect(card, &FirefoxImportCard::importRequested, this,
                    [this, card](const FirefoxImporter::Options& o) { emit firefoxImportRequested(o, card); });
            v->addWidget(card);
        } else {
            auto* none = new CardBox;
            none->row(tr("Firefox"), tr("No Firefox profile was found on this PC."), nullptr);
            v->addWidget(none);
        }
        auto* note = new QLabel(tr("Other browsers: open the command bar (Ctrl+K) and type <b>&gt; import chrome</b>, "
                                   "<b>edge</b>, <b>brave</b> or <b>arc</b>."));
        note->setWordWrap(true);
        note->setFont(Theme::instance()->uiFont(12));
        note->setStyleSheet(QString("color:%1;").arg(Theme::instance()->muted().name()));
        v->addWidget(note);
    });
}

QWidget* SettingsDialog::appearancePage() {
    return pageShell(tr("Appearance"), [this](QVBoxLayout* v) {
        auto* th = Theme::instance();
        v->addWidget(themeCard());
        auto* frame = new CardBox;
        auto* style = new SegmentedControl({tr("Card (12px)"), tr("Edge-to-Edge")});
        style->setCurrentIndex(Database::setting("ui.edgeToEdge", false).toBool() ? 1 : 0);
        connect(style, &SegmentedControl::currentIndexChanged, this, [](int i) { Database::setSetting("ui.edgeToEdge", i == 1); });
        frame->row(tr("Page frame"), tr("Card floats the page in a 12px rounded card with an 8px gutter; Edge-to-Edge runs it to the window edges."), style);
        auto* fit = new ToggleSwitch;
        fit->setChecked(Database::setting("zoom.autoFit", true).toBool());
        connect(fit, &QAbstractButton::toggled, this, [](bool on) { Database::setSetting("zoom.autoFit", on); });
        frame->row(tr("Auto-Fit Wide Pages"),
                   tr("When the page is narrower than 1180px (or split), desktop sites are scaled down (75–100%) so they fit "
                      "without a horizontal scrollbar. A zoom you set by hand is remembered per site and always wins."), fit);
        v->addWidget(frame);

        // ---- New Tab gradient: presets + two hex fields
        auto* grad = new CardBox;
        struct Preset { const char* name; const char* a; const char* b; };
        static const Preset presets[] = {
            {"Sunset Blush", "#FDE2E4", "#FFF1E6"}, {"Morning Mist", "#E0F2FE", "#F5F3FF"}, {"Soft Sage", "#E3F1E8", "#F7FBF2"},
            {"Lavender Dream", "#EDE9FE", "#FCE7F3"}, {"Pure Minimalist", "#FFFFFF", "#F9FAFB"},
        };
        auto* swatches = new QWidget;
        auto* sl = new QGridLayout(swatches);
        sl->setContentsMargins(0, 0, 0, 0);
        sl->setHorizontalSpacing(10);
        sl->setVerticalSpacing(4);
        const QString cur = Database::setting("newtab.wall").toString();
        QString ca = "#FFFFFF", cb = "#F9FAFB";
        if (cur.startsWith("grad:")) { const auto parts = cur.mid(5).split(','); if (parts.size() == 2) { ca = parts[0]; cb = parts[1]; } }
        auto* hexA = new QLineEdit(ca);
        auto* hexB = new QLineEdit(cb);
        for (auto* e : {hexA, hexB}) {
            e->setFixedWidth(96);
            e->setValidator(new QRegularExpressionValidator(QRegularExpression("#[0-9A-Fa-f]{6}"), e));
        }
        auto* previewSw = new QLabel;
        previewSw->setFixedSize(64, 36);
        auto paint = [](QWidget* w, const QString& a, const QString& b, bool selected) {
            w->setStyleSheet(QString("background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 %1,stop:1 %2);"
                                     "border:%3;border-radius:10px;").arg(a, b, selected ? "2px solid " + Theme::instance()->accent().name() : "1px solid " + Theme::instance()->hairline().name()));
        };
        auto save = [hexA, hexB, previewSw, paint] {
            if (!hexA->hasAcceptableInput() || !hexB->hasAcceptableInput()) return;
            paint(previewSw, hexA->text(), hexB->text(), false);
            Database::setSetting("newtab.wall", QString("grad:%1,%2").arg(hexA->text().toUpper(), hexB->text().toUpper()));
        };
        auto sws = std::make_shared<QList<QPushButton*>>();
        for (int i = 0; i < 5; ++i) {
            auto* b = new QPushButton;
            b->setFixedSize(64, 40);
            b->setCursor(Qt::PointingHandCursor);
            b->setToolTip(QString::fromLatin1(presets[i].name));
            paint(b, presets[i].a, presets[i].b, cur == QString("grad:%1,%2").arg(presets[i].a, presets[i].b));
            auto* cap = new QLabel(QString::fromLatin1(presets[i].name));
            cap->setFont(th->uiFont(11));
            cap->setAlignment(Qt::AlignCenter);
            cap->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
            sl->addWidget(b, 0, i, Qt::AlignHCenter);
            sl->addWidget(cap, 1, i, Qt::AlignHCenter);
            *sws << b;
            connect(b, &QPushButton::clicked, this, [=] {
                hexA->setText(presets[i].a);
                hexB->setText(presets[i].b);
                for (int k = 0; k < sws->size(); ++k) paint((*sws)[k], presets[k].a, presets[k].b, k == i);
                save();
            });
        }
        grad->row(tr("New Tab gradient"), tr("A soft two-colour pastel wash behind new tabs."), swatches, true);
        auto* hexRow = new QWidget;
        auto* hr = new QHBoxLayout(hexRow);
        hr->setContentsMargins(0, 0, 0, 0);
        hr->setSpacing(8);
        hr->addWidget(previewSw);
        hr->addWidget(hexA);
        auto* arrow = new QLabel("→");
        arrow->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
        hr->addWidget(arrow);
        hr->addWidget(hexB);
        paint(previewSw, ca, cb, false);
        connect(hexA, &QLineEdit::textEdited, this, save);
        connect(hexB, &QLineEdit::textEdited, this, save);
        grad->row(tr("Custom colours"), tr("Two hex colours, top-left to bottom-right."), hexRow);
        auto* clear = new QPushButton(tr("Use the plain wall"));
        connect(clear, &QPushButton::clicked, this, [] { Database::setSetting("newtab.wall", QString()); });
        grad->row(tr("No gradient"), tr("Back to the wall chosen in General."), clear);
        v->addWidget(grad);
    });
}

QWidget* SettingsDialog::shortcutsPage() {
    return pageShell(tr("Keyboard Shortcuts"), [this](QVBoxLayout* v) {
        auto* th = Theme::instance();
        auto* top = new QHBoxLayout;
        auto* hint = new QLabel(tr("Click a shortcut to record a new one. Backspace clears it."));
        hint->setFont(th->uiFont(12));
        hint->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
        top->addWidget(hint, 1);
        auto* resetAll = new QPushButton(tr("Reset All Defaults"));
        top->addWidget(resetAll);
        v->addLayout(top);
        auto* card = new CardBox;
        auto current = [](const Command& c) {
            const QString ov = Database::setting("keys." + c.id).toString().trimmed();
            if (ov.isEmpty()) return c.defaultShortcut;
            if (ov == "none") return QKeySequence();
            return QKeySequence(ov, QKeySequence::PortableText);
        };
        QList<std::function<void()>> refreshers;
        auto cmds = Commands::instance()->all();
        std::stable_sort(cmds.begin(), cmds.end(), [](const Command& a, const Command& b) { return a.title.localeAwareCompare(b.title) < 0; });
        for (const Command& c : cmds) {
            if (c.defaultShortcut.isEmpty() && Database::setting("keys." + c.id).toString().trimmed().isEmpty()) continue;
            if (c.id.startsWith("goto-") || c.id.startsWith("space-") || c.id.startsWith("alt-space-")) continue;   // number rows: fixed
            auto* box = new QWidget;
            auto* bl = new QHBoxLayout(box);
            bl->setContentsMargins(0, 0, 0, 0);
            bl->setSpacing(6);
            auto* caps = new Keycaps(box);
            auto* edit = new QKeySequenceEdit(box);
            edit->setFixedWidth(150);
            edit->hide();
            auto* reset = new QToolButton(box);
            reset->setObjectName("Chrome");
            reset->setIcon(th->glyph(Theme::Undo, 14, th->text2()));
            reset->setFixedSize(26, 26);
            reset->setToolTip(tr("Reset to default (%1)").arg(c.defaultShortcut.isEmpty() ? tr("none") : c.defaultShortcut.toString(QKeySequence::NativeText)));
            bl->addWidget(caps);
            bl->addWidget(edit);
            bl->addWidget(reset);
            const QString id = c.id;
            const QKeySequence def = c.defaultShortcut;
            auto refresh = [caps, reset, current, c] {
                const QKeySequence k = current(c);
                caps->setSequence(k);
                reset->setVisible(k != c.defaultShortcut);
            };
            refresh();
            refreshers << refresh;
            caps->onClick = [caps, edit] { caps->hide(); edit->show(); edit->clear(); edit->setFocus(); };
            connect(edit, &QKeySequenceEdit::editingFinished, this, [caps, edit, id, def, refresh] {
                const QKeySequence k = edit->keySequence();
                if (!k.isEmpty() && k[0].key() != Qt::Key_Escape) {      // Esc cancels recording
                    const QKeySequence first(k[0]);
                    if (first[0].key() == Qt::Key_Backspace && first[0].keyboardModifiers() == Qt::NoModifier)
                        Database::setSetting("keys." + id, "none");
                    else Database::setSetting("keys." + id, first == def ? QString() : first.toString(QKeySequence::PortableText));
                }
                edit->hide();
                caps->show();
                refresh();
            });
            connect(reset, &QToolButton::clicked, this, [id, refresh] { Database::setSetting("keys." + id, QString()); refresh(); });
            card->row(c.title, {}, box);
        }
        connect(resetAll, &QPushButton::clicked, this, [refreshers] {
            for (const auto& c : Commands::instance()->all()) Database::setSetting("keys." + c.id, QString());
            for (const auto& r : refreshers) r();
        });
        v->addWidget(card);
        auto* note = new QLabel(tr("Fixed: Ctrl+1…8 (favourites / tabs), Ctrl+9 (New Tab), Ctrl+Alt+1…9 (Spaces), Alt+1…5 (Spaces / "
                                   "profiles), Ctrl+Z (undo the last zap or unpin), Esc."));
        note->setWordWrap(true);
        note->setFont(th->uiFont(12));
        note->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
        v->addWidget(note);
    });
}

// Settings › Extensions: every extension of the current Space's profile with Enable / Options / Remove, plus
// "Load Unpacked Extension…". Changes go through the profile's ICoreWebView2Profile7 (EnableAsync / RemoveAsync).
QWidget* SettingsDialog::extensionsPage() {
    return pageShell(tr("Extensions"), [this](QVBoxLayout* v) {
        auto* th = Theme::instance();
        auto* top = new CardBox;
        auto* load = new PillButton(tr("Load Unpacked Extension…"));
        load->setFixedHeight(30);
        load->setCursor(Qt::PointingHandCursor);
        connect(load, &QPushButton::clicked, this, [this] {
            const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder with manifest.json"));
            if (dir.isEmpty()) return;
            if (!QFileInfo::exists(QDir(dir).filePath("manifest.json"))) {
                m_extNote->setText(tr("That folder has no manifest.json. Pick the extension's top folder."));
                return;
            }
            m_extNote->setText(tr("Loading…"));
            emit loadExtensionRequested(dir);
        });
        top->row(tr("Load unpacked"), tr("A folder with a manifest.json, e.g. an extension you are building or unzipped."), load);
        auto* store = new PillButton(tr("Open Chrome Web Store"));
        store->setFixedHeight(30);
        store->setCursor(Qt::PointingHandCursor);
        connect(store, &QPushButton::clicked, this, [this] {
            emit openUrlRequested(QUrl("https://chromewebstore.google.com/category/extensions"));
            accept();
        });
        top->row(tr("Chrome Web Store"), tr("Click “Add to Chrome” on any extension: Atlas downloads and installs it."), store);
        v->addWidget(top);

        auto* listCard = new CardBox;
        m_extList = new QWidget(listCard);
        auto* ll = new QVBoxLayout(m_extList);
        ll->setContentsMargins(0, 6, 0, 6);
        ll->setSpacing(2);
        listCard->lay()->addWidget(m_extList);
        m_extNote = new QLabel(listCard);
        m_extNote->setFont(th->uiFont(12));
        m_extNote->setWordWrap(true);
        m_extNote->setStyleSheet(QString("color:%1;padding:8px 0;").arg(th->muted().name()));
        listCard->lay()->addWidget(m_extNote);
        v->addWidget(listCard);
        connect(Extensions::instance(), &Extensions::changed, this, [this](const QString& pid) {
            if (pid == Workspace::instance()->currentSpace().profileId) reloadExtensions();
        });
        reloadExtensions();
    });
}

void SettingsDialog::reloadExtensions() {
    if (!m_extList) return;
    auto* th = Theme::instance();
    const QString pid = Workspace::instance()->currentSpace().profileId;
    m_extNote->setText(tr("Loading…"));
    QPointer<SettingsDialog> self(this);
    Extensions::instance()->list(pid, [self, th, pid](bool ok, const QList<Extensions::Info>& list) {
        if (!self || !self->m_extList) return;
        auto* ll = static_cast<QVBoxLayout*>(self->m_extList->layout());
        while (auto* it = ll->takeAt(0)) { if (auto* w = it->widget()) w->deleteLater(); delete it; }
        if (!ok) { self->m_extNote->setText(tr("This WebView2 runtime doesn't support extensions. Update Microsoft Edge WebView2.")); return; }
        self->m_extNote->setText(list.isEmpty() ? tr("No extensions in %1 yet.").arg(Workspace::instance()->profile(pid).name)
                                                : tr("Extensions belong to the profile of the current Space (%1).")
                                                      .arg(Workspace::instance()->profile(pid).name));
        for (const auto& e : list) {
            auto* row = new QWidget(self->m_extList);
            auto* rl = new QHBoxLayout(row);
            rl->setContentsMargins(0, 6, 0, 6);
            rl->setSpacing(10);
            auto* ic = new QLabel(row);
            ic->setPixmap((e.icon.isNull() ? Theme::instance()->glyph(Theme::Puzzle, 24, Theme::instance()->text2()) : e.icon).pixmap(24, 24));
            rl->addWidget(ic);
            auto* col = new QVBoxLayout;
            col->setSpacing(0);
            auto* name = new QLabel(e.name, row);
            name->setFont(th->uiFont(13, QFont::Medium));
            auto* sub = new QLabel(e.id, row);
            sub->setFont(th->uiFont(11));
            sub->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
            col->addWidget(name);
            col->addWidget(sub);
            rl->addLayout(col, 1);
            const QString id = e.id;
            if (!e.options.isEmpty()) {
                auto* opt = new PillButton(tr("Options"), row);
                opt->setFixedHeight(28);
                opt->setCursor(Qt::PointingHandCursor);
                const QUrl url(QString("chrome-extension://%1/%2").arg(id, e.options.startsWith('/') ? e.options.mid(1) : e.options));
                QObject::connect(opt, &QPushButton::clicked, self, [self, url] { emit self->openUrlRequested(url); self->accept(); });
                rl->addWidget(opt);
            }
            auto* sw = new ToggleSwitch(row);
            sw->setChecked(e.enabled);
            sw->setAccessibleName(tr("Enable %1").arg(e.name));
            QObject::connect(sw, &QAbstractButton::toggled, self, [pid, id](bool on) { Extensions::instance()->setEnabled(pid, id, on); });
            rl->addWidget(sw);
            auto* rm = new PillButton(tr("Remove"), row);
            rm->setFixedHeight(28);
            rm->setCursor(Qt::PointingHandCursor);
            const QString n = e.name;
            QObject::connect(rm, &QPushButton::clicked, self, [self, pid, id, n] {
                if (!CustomModalDialog::question(self, tr("Remove %1?").arg(n),
                                                 tr("It is removed from this profile. Its settings and data go with it."),
                                                 tr("Remove"), true)) return;
                Extensions::instance()->remove(pid, id);
            });
            rl->addWidget(rm);
            ll->addWidget(row);
        }
    });
}

// Live apply: called 250 ms after the last change.
void SettingsDialog::apply() {
    if (m_loading) return;
    static const int suspendMins[] = {15, 30, 60, 0};
    static const int feedMins[] = {15, 30, 60};
    Theme::instance()->setMode(m_theme->currentIndex() == 0 ? Theme::Mode::Light
                               : m_theme->currentIndex() == 1 ? Theme::Mode::Dark : Theme::Mode::System);
    if (m_mica->isChecked() != Theme::instance()->micaEnabled()) Theme::instance()->setMicaEnabled(m_mica->isChecked());
    Database::setSetting("tabs.suspendMinutes", suspendMins[m_suspend->currentIndex()]);
    Database::setSetting("tabs.restore", m_restore->isChecked());
    Database::setSetting("ui.topTabs", m_layout->currentIndex() == 2);
    Database::setSetting("ui.sidebarRail", m_layout->currentIndex() == 1);
    Database::setSetting("ui.letterFavicons", m_letters->isChecked());
    { static const char* walls[] = {"", "dawn", "mist", "sand", "sage"};
      const QString cur = Database::setting("newtab.wall", QString()).toString();
      if (!((cur.startsWith("file:") || cur.startsWith("grad:")) && m_wall->currentIndex() == 0)) Database::setSetting("newtab.wall", QString::fromLatin1(walls[m_wall->currentIndex()])); }
    static const int closeHours[] = {0, 12, 24};
    Database::setSetting("tabs.autoCloseHours", closeHours[m_autoClose->currentIndex()]);
    Database::setSetting("media.autoPip", m_autoPip->isChecked());
    Database::setSetting("feeds.minutes", feedMins[m_feed->currentIndex()]);
    Database::setSetting("translate.target", m_translateLang->text().trimmed());
    Database::setSetting("translate.template", m_translateTpl->text().trimmed());
    Database::setSetting("engine.args", m_browserArgs->text().trimmed());

    AdBlocker::instance()->setEnabled(m_adblock->isChecked());
    AdBlocker::instance()->setListUrls(m_lists->toPlainText().split('\n', Qt::SkipEmptyParts));
    emit layoutSettingsChanged();
}

} // namespace sb

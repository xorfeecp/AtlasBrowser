#include "ui/Dialogs.h"
#include "features/DefaultBrowser.h"
#include "ui/Theme.h"
#include "ui/Controls.h"
#include "ui/FirefoxImportCard.h"
#include "core/AdBlocker.h"
#include "core/Engine.h"
#include "core/WebView.h"
#include "features/Search.h"
#include "features/SiteStore.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include <QBoxLayout>
#include <QButtonGroup>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QScrollArea>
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
    m_profile->addItem(tr("New profile…"), QString("__new__"));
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
    if (profileId == "__new__") {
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
namespace {

// A titled card: rows are added with row(); every row is "title + subtitle ........ control".
class CardBox : public QFrame {
public:
    explicit CardBox(QWidget* parent = nullptr) : QFrame(parent) {
        setObjectName("SettingsCard");
        m_lay = new QVBoxLayout(this);
        m_lay->setContentsMargins(16, 6, 16, 6);
        m_lay->setSpacing(0);
    }
    QVBoxLayout* lay() const { return m_lay; }
    void row(const QString& title, const QString& sub, QWidget* control, bool stack = false) {
        auto* th = Theme::instance();
        if (m_count++) {
            auto* line = new QFrame(this);
            line->setFixedHeight(1);
            line->setStyleSheet(QString("background:%1;border:none;").arg(th->hairline().name(QColor::HexArgb)));
            m_lay->addWidget(line);
        }
        auto* w = new QWidget(this);
        auto* box = new QBoxLayout(stack ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, w);
        box->setContentsMargins(0, 12, 0, 12);
        box->setSpacing(stack ? 8 : 16);
        auto* col = new QVBoxLayout;
        col->setSpacing(2);
        auto* t = new QLabel(title, w);
        t->setFont(th->uiFont(13, QFont::Medium));
        col->addWidget(t);
        if (!sub.isEmpty()) {
            auto* s = new QLabel(sub, w);
            s->setWordWrap(true);
            s->setFont(th->uiFont(12));
            s->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
            col->addWidget(s);
        }
        box->addLayout(col, stack ? 0 : 1);
        if (control) box->addWidget(control, 0, stack ? Qt::Alignment() : Qt::AlignVCenter);
        m_lay->addWidget(w);
    }
private:
    QVBoxLayout* m_lay;
    int m_count = 0;
};

QLabel* pageTitle(const QString& text, QWidget* parent) {
    auto* l = new QLabel(text, parent);
    l->setFont(Theme::instance()->headerFont(20, QFont::DemiBold));
    return l;
}

QWidget* pageShell(const QString& title, const std::function<void(QVBoxLayout*)>& fill) {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(14);
    v->addWidget(pageTitle(title, page));
    fill(v);
    v->addStretch(1);
    return page;
}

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
    rail->setFixedWidth(180);
    auto* rl = new QVBoxLayout(rail);
    rl->setContentsMargins(10, 52, 10, 12);
    rl->setSpacing(2);
    auto* stack = new QStackedWidget(shell);
    struct Nav { QString name; Theme::Glyph glyph; QWidget* page; };
    const QList<Nav> navs = {
        {tr("General"), Theme::Settings, generalPage()},
        {tr("Search"), Theme::Search, searchPage()},
        {tr("Privacy"), Theme::Shield, privacyPage()},
        {tr("Spaces & Profiles"), Theme::Folder, profilesPage()},
        {tr("Import Data"), Theme::Download, importPage()},
    };
    auto* group = new QButtonGroup(this);
    group->setExclusive(true);
    for (int i = 0; i < navs.size(); ++i) {
        auto* b = new QPushButton(navs[i].glyph != Theme::Settings ? QString() : QString(), rail);
        b->setIcon(th->glyph(navs[i].glyph, 16, th->text2()));
        b->setText("  " + navs[i].name);
        b->setObjectName("NavItem");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setChecked(i == 0);
        group->addButton(b, i);
        rl->addWidget(b);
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
    resize(860 + 48, 620 + 48);
}

void SettingsDialog::paintEvent(QPaintEvent*) {}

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
        appearance->row(tr("Appearance"), tr("Light is the default. Auto follows Windows."), m_theme);
        m_mica = new ToggleSwitch;
        m_mica->setChecked(Theme::instance()->micaEnabled());
        connect(m_mica, &QAbstractButton::toggled, this, [this] { changed(); });
        appearance->row(tr("Mica window backdrop"), tr("Translucent Windows 11 material. Applies after a restart."), m_mica);
        v->addWidget(appearance);

        auto* look = new CardBox;
        m_layout = new SegmentedControl({tr("Sidebar"), tr("Icons only"), tr("Tabs on top")});
        m_layout->setCurrentIndex(Database::setting("ui.topTabs", false).toBool() ? 2
                                  : Database::setting("ui.sidebarRail", false).toBool() ? 1 : 0);
        connect(m_layout, &SegmentedControl::currentIndexChanged, this, [this] { changed(); });
        look->row(tr("Layout"), tr("Ctrl+Shift+S switches tabs on top. Double-click the sidebar edge for icons only."), m_layout);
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
        const int sm = Database::setting("tabs.suspendMinutes", 30).toInt();
        m_suspend->setCurrentIndex(sm == 0 ? 3 : sm <= 15 ? 0 : sm <= 30 ? 1 : 2);
        connect(m_suspend, &SegmentedControl::currentIndexChanged, this, [this] { changed(); });
        tabs->row(tr("Suspend background tabs"), tr("Frees memory from tabs you haven't looked at."), m_suspend);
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
    return pageShell(tr("Privacy"), [this](QVBoxLayout* v) {
        auto* ab = AdBlocker::instance();
        auto* card = new CardBox;
        m_adblock = new ToggleSwitch;
        m_adblock->setChecked(ab->enabled());
        connect(m_adblock, &QAbstractButton::toggled, this, [this] { changed(); });
        auto* ruleLbl = new QLabel(tr("Block ads and trackers"));
        Q_UNUSED(ruleLbl);
        card->row(tr("Block ads and trackers"), tr("%1 rules loaded").arg(ab->ruleCount()), m_adblock);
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
        v->addWidget(card);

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

        auto* note = new QLabel(tr("SearchBrowser sends no telemetry. Private tabs (Ctrl+Shift+N) use an in-memory "
                                   "InPrivate session that is wiped when the last private tab closes. Passkeys and "
                                   "Windows Hello use the native Windows Security prompt."));
        note->setWordWrap(true);
        note->setFont(Theme::instance()->uiFont(12));
        note->setStyleSheet(QString("color:%1;").arg(Theme::instance()->muted().name()));
        v->addWidget(note);
    });
}

QWidget* SettingsDialog::profilesPage() {
    return pageShell(tr("Spaces & Profiles"), [this](QVBoxLayout* v) {
        auto* card = new CardBox;
        auto* lay = card->lay();
        auto* hint = new QLabel(tr("Each profile keeps its own cookies and logins in <small>%1\\Profiles\\&lt;id&gt;</small>.")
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
                auto* it = new QListWidgetItem(Theme::letterIcon(p.name, p.color, 16), p.name);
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
      if (!(cur.startsWith("file:") && m_wall->currentIndex() == 0)) Database::setSetting("newtab.wall", QString::fromLatin1(walls[m_wall->currentIndex()])); }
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

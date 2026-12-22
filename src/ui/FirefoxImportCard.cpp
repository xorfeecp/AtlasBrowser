#include "ui/FirefoxImportCard.h"
#include "ui/Controls.h"
#include "model/Workspace.h"
#include "ui/Theme.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

namespace sb {

namespace {
// [icon] Title / subtitle ........... count  [switch]
QWidget* selectionRow(ToggleSwitch* sw, Theme::Glyph g, const QString& title, const QString& sub, const QString& count,
                      QWidget* parent) {
    auto* th = Theme::instance();
    auto* w = new QFrame(parent);
    w->setObjectName("SelectRow");
    w->setStyleSheet(QString("QFrame#SelectRow{background:%1;border-radius:10px;}").arg(th->surface().name()));
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(12, 10, 12, 10);
    l->setSpacing(12);
    auto* ic = new QLabel(w);
    ic->setFixedSize(30, 30);
    ic->setAlignment(Qt::AlignCenter);
    ic->setStyleSheet(QString("background:%1;border-radius:8px;").arg(th->fill().name()));
    ic->setPixmap(th->glyph(g, 16, th->text2()).pixmap(16, 16));
    l->addWidget(ic);
    auto* col = new QVBoxLayout;
    col->setSpacing(1);
    auto* t = new QLabel(title, w);
    t->setFont(th->uiFont(13, QFont::DemiBold));
    auto* s = new QLabel(sub, w);
    s->setFont(th->uiFont(12));
    s->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    col->addWidget(t);
    col->addWidget(s);
    l->addLayout(col, 1);
    auto* c = new QLabel(count, w);
    c->setObjectName("count");
    c->setFont(th->uiFont(12, QFont::Medium));
    c->setStyleSheet(QString("color:%1;background:%2;border-radius:9px;padding:2px 8px;").arg(th->text2().name(), th->fill().name()));
    l->addWidget(c);
    l->addWidget(sw);
    return w;
}
} // namespace

FirefoxImportCard::FirefoxImportCard(const FirefoxImporter::Detection& det, QWidget* parent) : QFrame(parent) {
    setObjectName("SettingsCard");
    auto* th = Theme::instance();
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(8);

    // header: Firefox badge + title + profile picker
    auto* head = new QHBoxLayout;
    head->setSpacing(12);
    auto* badge = new QLabel(this);
    badge->setPixmap(Theme::instance()->glyph(Theme::Inbox, 36, FirefoxImporter::firefoxColor()).pixmap(36, 36));
    head->addWidget(badge);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(1);
    auto* h1 = new QLabel(tr("Import from Firefox"), this);
    h1->setFont(th->headerFont(16, QFont::DemiBold));
    auto* h2 = new QLabel(tr("Pick what to bring over — nothing leaves this PC."), this);
    h2->setFont(th->uiFont(12));
    h2->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    titles->addWidget(h1);
    titles->addWidget(h2);
    head->addLayout(titles, 1);
    lay->addLayout(head);

    // Which Firefox profile to read, and which Atlas profile (Google account) receives it.
    auto* pick = new QHBoxLayout;
    pick->setSpacing(10);
    auto column = [&](const QString& label, QComboBox* box) {
        auto* c = new QVBoxLayout;
        c->setSpacing(4);
        auto* l = new QLabel(label, this);
        l->setFont(th->uiFont(12, QFont::Medium));
        l->setStyleSheet(QString("color:%1;").arg(th->text2().name()));
        c->addWidget(l);
        c->addWidget(box);
        pick->addLayout(c, 1);
    };
    m_fxProfile = new QComboBox(this);
    const auto fxProfiles = FirefoxImporter::listProfiles();
    int sel = 0;
    for (int i = 0; i < fxProfiles.size(); ++i) {
        m_fxProfile->addItem(fxProfiles[i].name + (fxProfiles[i].isDefault ? tr(" (Active)") : QString()), fxProfiles[i].path);
        if (fxProfiles[i].path == det.profilePath) sel = i;
    }
    if (fxProfiles.isEmpty()) m_fxProfile->addItem(det.profileName.isEmpty() ? tr("Default profile") : det.profileName, det.profilePath);
    m_fxProfile->setCurrentIndex(sel);
    m_target = new QComboBox(this);
    const QString curProfile = Workspace::instance()->currentSpace().profileId;
    for (const auto& p : Workspace::instance()->profiles()) {
        m_target->addItem(Theme::letterIcon(QString(), p.color, 16), p.name, p.id);
        if (p.id == curProfile) m_target->setCurrentIndex(m_target->count() - 1);
    }
    column(tr("Select Firefox Profile"), m_fxProfile);
    column(tr("Import into Browser Profile"), m_target);
    lay->addLayout(pick);
    lay->addSpacing(2);
    auto* what = new QLabel(tr("What to import"), this);
    what->setFont(th->uiFont(12, QFont::Medium));
    what->setStyleSheet(QString("color:%1;").arg(th->text2().name()));
    lay->addWidget(what);

    m_sessions = new ToggleSwitch(this);
    m_bookmarks = new ToggleSwitch(this);
    m_cookies = new ToggleSwitch(this);
    m_logins = new ToggleSwitch(this);
    m_all = {m_sessions, m_bookmarks, m_cookies, m_logins};
    for (auto* s : m_all) s->setChecked(true);

    lay->addWidget(selectionRow(m_sessions, Theme::Globe, tr("Open Tabs & Tab Groups"),
                                tr("Restored into a new Firefox Space"), tr("%n tab(s)", nullptr, det.tabs), this));
    lay->addWidget(selectionRow(m_bookmarks, Theme::Star, tr("Bookmarks & Folders"),
                                tr("Folder tree, pins and history"), tr("%n item(s)", nullptr, det.bookmarks), this));
    lay->addWidget(selectionRow(m_cookies, Theme::Shield, tr("Website sessions & cookies"),
                                tr("Keep active logins for Google, GitHub and other sites"), tr("%n site(s)", nullptr, det.cookies), this));
    const bool locked = det.primaryPassword;
    lay->addWidget(selectionRow(m_logins, Theme::Lock, tr("Saved Passwords"),
                                locked ? tr("A Primary Password is set, so these can't be read")
                                       : tr("Moved to Windows Credential Manager"),
                                locked ? tr("Locked") : tr("%n account(s)", nullptr, det.logins), this));
    if (locked) { m_logins->setChecked(false); m_logins->setEnabled(false); }

    // Switching Firefox profile re-scans it and refreshes the counts.
    connect(m_fxProfile, &QComboBox::currentIndexChanged, this, [this] {
        const auto d = FirefoxImporter::detect(m_fxProfile->currentData().toString());
        const QStringList counts = {tr("%n tab(s)", nullptr, d.tabs), tr("%n item(s)", nullptr, d.bookmarks),
                                    tr("%n site(s)", nullptr, d.cookies),
                                    d.primaryPassword ? tr("Locked") : tr("%n account(s)", nullptr, d.logins)};
        const auto labels = findChildren<QLabel*>("count");
        for (int i = 0; i < labels.size() && i < counts.size(); ++i) labels[i]->setText(counts[i]);
    });

    lay->addSpacing(4);
    m_bar = new QProgressBar(this);
    m_bar->setTextVisible(false);
    m_bar->setFixedHeight(4);
    m_bar->setRange(0, 100);
    m_bar->hide();
    lay->addWidget(m_bar);
    m_status = new QLabel(this);
    m_status->setFont(th->uiFont(12));
    m_status->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    m_status->setWordWrap(true);
    m_status->hide();
    lay->addWidget(m_status);

    auto* foot = new QHBoxLayout;
    foot->addStretch(1);
    m_import = new QPushButton(tr("Import Selected"), this);
    m_import->setObjectName("Primary");
    m_import->setFont(th->headerFont(13, QFont::DemiBold));
    m_import->setCursor(Qt::PointingHandCursor);
    foot->addWidget(m_import);
    lay->addLayout(foot);

    connect(m_import, &QPushButton::clicked, this, [this] {
        m_import->setEnabled(false);
        for (auto* s : m_all) s->setEnabled(false);
        m_bar->show();
        m_status->show();
        emit importRequested(options());
    });
}

FirefoxImporter::Options FirefoxImportCard::options() const {
    FirefoxImporter::Options o;
    o.sessions = m_sessions->isChecked();
    o.bookmarks = m_bookmarks->isChecked();
    o.cookies = m_cookies->isChecked();
    o.logins = m_logins->isChecked();
    o.profilePath = m_fxProfile->currentData().toString();
    o.targetProfileId = m_target->currentData().toString();
    return o;
}

void FirefoxImportCard::setProgress(const QString& text, int percent) {
    m_bar->show();
    m_status->show();
    m_status->setText(text);
    m_bar->setValue(percent);
}

void FirefoxImportCard::importFinished(const QString& summary) {
    m_bar->setValue(100);
    m_status->show();
    m_status->setText(summary);
    m_import->setText(tr("Done"));
    m_import->setEnabled(true);
    disconnect(m_import, nullptr, this, nullptr);
    connect(m_import, &QPushButton::clicked, this, [this] { window()->close(); });
}

} // namespace sb

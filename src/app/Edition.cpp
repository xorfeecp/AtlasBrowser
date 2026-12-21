#include "app/Edition.h"
#include "storage/Database.h"
#include <QCoreApplication>
#include <QSqlQuery>
#include <algorithm>

namespace sb {

namespace EditionPolicy {

QString id(Edition e) {
    switch (e) {
    case Edition::Minimal: return QStringLiteral("minimal");
    case Edition::Premium: return QStringLiteral("premium");
    default: return QStringLiteral("balanced");
    }
}

Edition fromId(const QString& s, Edition fallback) {
    const QString v = s.trimmed().toLower();
    if (v == "minimal") return Edition::Minimal;
    if (v == "balanced") return Edition::Balanced;
    if (v == "premium") return Edition::Premium;
    return fallback;
}

QString displayName(Edition e) {
    switch (e) {
    case Edition::Minimal: return QCoreApplication::translate("Edition", "Atlas Minimal");
    case Edition::Premium: return QCoreApplication::translate("Edition", "Atlas Premium");
    default: return QCoreApplication::translate("Edition", "Atlas Balanced");
    }
}

static Edition minimumFor(Feature f) {
    switch (f) {
    case Feature::CustomTheme:
    case Feature::WidgetNewTab:
    case Feature::SecurityDiagnostics:
    case Feature::BookmarkAdvanced:
    case Feature::DownloadAdvanced:
    case Feature::ShortcutEditor:
    case Feature::Workflows:
    case Feature::DeveloperTools:
    case Feature::ResourceDiagnostics:
    case Feature::RichMotion:
        return Edition::Premium;
    case Feature::PresetThemes:
    case Feature::DashboardNewTab:
    case Feature::AdvancedTabs:
    case Feature::AdvancedSplit:
    case Feature::AdvancedWorkspaces:
    case Feature::SitePermissions:
    case Feature::GranularPrivacy:
    case Feature::BookmarkCollections:
    case Feature::DownloadOrganisation:
    case Feature::SessionManager:
        return Edition::Balanced;
    }
    return Edition::Premium;
}

bool allows(Edition e, Feature f) { return int(e) >= int(minimumFor(f)); }

// prefix -> lowest edition that uses it
static const QList<QPair<QString, Edition>>& scoped() {
    static const QList<QPair<QString, Edition>> list{
        {QStringLiteral("appearance.custom."), Edition::Premium},
        {QStringLiteral("ntp.widgets."), Edition::Premium},
        {QStringLiteral("ntp.layout"), Edition::Premium},
        {QStringLiteral("workflows."), Edition::Premium},
        {QStringLiteral("diag.panel."), Edition::Premium},
        {QStringLiteral("shortcuts.behaviour."), Edition::Premium},
        {QStringLiteral("security.advanced."), Edition::Premium},
        {QStringLiteral("appearance.preset"), Edition::Balanced},
        {QStringLiteral("ntp.dashboard."), Edition::Balanced},
        {QStringLiteral("privacy.granular."), Edition::Balanced},
        {QStringLiteral("downloads.organise."), Edition::Balanced},
        {QStringLiteral("tabs.advanced."), Edition::Balanced},
    };
    return list;
}

QStringList editionScopedPrefixes() {
    QStringList out;
    for (const auto& p : scoped()) out << p.first;
    return out;
}

bool keyAllowed(const QString& key, Edition e) {
    for (const auto& p : scoped())
        if (key.startsWith(p.first)) return int(e) >= int(p.second);
    return true;                                 // every other key is shared by all editions
}

QStringList incompatibleKeys(const QStringList& keys, Edition target) {
    QStringList out;
    for (const QString& k : keys) if (!keyAllowed(k, target)) out << k;
    return out;
}

int motionMs(Edition e, int nominalMs, bool reduced) {
    if (reduced || nominalMs <= 0) return 0;
    switch (e) {
    case Edition::Minimal: return std::min(80, nominalMs / 3);         // almost instantaneous
    case Edition::Balanced: return int(nominalMs * 0.8);               // subtle
    default: return nominalMs;                                         // full, polished
    }
}

Edition recommended(quint64 totalRamMb, int cores) {
    if (totalRamMb > 0 && totalRamMb <= 4600) return Edition::Minimal;   // "4 GB" machines report ~3.8-4.0 GB
    if (cores > 0 && cores <= 2) return Edition::Minimal;
    return Edition::Balanced;                                            // recommended for most PCs
}

QString recommendationReason(quint64 totalRamMb, int cores, Edition chosen) {
    const double gb = totalRamMb / 1024.0;
    if (chosen == Edition::Premium && totalRamMb > 0 && totalRamMb <= 4600)
        return QCoreApplication::translate("Edition",
            "This PC has %1 GB of memory. Balanced or Minimal will feel faster here. You can still use Premium.")
            .arg(QString::number(gb, 'f', 0));
    if (chosen == Edition::Premium && cores > 0 && cores <= 2)
        return QCoreApplication::translate("Edition",
            "This PC has %1 processor cores. Balanced or Minimal will feel faster here. You can still use Premium.").arg(cores);
    if (chosen == Edition::Balanced && totalRamMb > 0 && totalRamMb <= 4600)
        return QCoreApplication::translate("Edition",
            "This PC has %1 GB of memory. Minimal uses the least. Balanced will work, with fewer tabs open at once.")
            .arg(QString::number(gb, 'f', 0));
    return {};
}

} // namespace EditionPolicy

// ===================================================================================== manager
EditionManager* EditionManager::instance() {
    static EditionManager* m = new EditionManager;
    return m;
}

void EditionManager::load() {
    // A switch chosen in Settings takes effect now, at start-up, before anything edition-specific is built.
    const QString pending = Database::setting("edition.pending").toString();
    if (!pending.isEmpty()) {
        const Edition from = EditionPolicy::fromId(Database::setting("edition.current").toString());
        const Edition to = EditionPolicy::fromId(pending, from);
        if (Database::setting("edition.pendingPolicy").toString() == "reset") {
            QStringList keys;
            QSqlQuery q = Database::exec("SELECT key FROM settings");
            while (q.next()) keys << q.value(0).toString();
            for (const QString& k : EditionPolicy::incompatibleKeys(keys, to))
                Database::exec("DELETE FROM settings WHERE key=?", {k});
            if (to != Edition::Premium) Database::exec("DELETE FROM workflows");   // Premium-only configuration
        }
        Database::setSetting("edition.current", EditionPolicy::id(to));
        Database::setSetting("edition.lastSwitchFrom", EditionPolicy::id(from));
        Database::exec("DELETE FROM settings WHERE key IN ('edition.pending','edition.pendingPolicy')");
        m_switchedFrom = int(from);
    }
    m_edition = EditionPolicy::fromId(Database::setting("edition.current").toString(), Edition::Balanced);
    m_minimalLean = Database::setting("edition.minimalLean", false).toBool();
    m_leanOption = Database::setting("edition.lean", false).toBool();
}

bool EditionManager::chosen() const { return Database::setting("edition.chosen", false).toBool(); }

void EditionManager::setMinimalLean(bool lean) {
    const bool before = leanActive();
    m_minimalLean = lean;
    Database::setSetting("edition.minimalLean", lean);
    if (before != leanActive()) { emit leanChanged(leanActive()); emit motionChanged(); }
}

void EditionManager::setLeanOption(bool on) {
    const bool before = leanActive();
    m_leanOption = on;
    Database::setSetting("edition.lean", on);
    if (before != leanActive()) { emit leanChanged(leanActive()); emit motionChanged(); }
}

bool EditionManager::reducedMotion() const {
    return m_adaptiveReduced || leanActive() || Database::setting("appearance.reduceMotion", false).toBool();
}

void EditionManager::setReducedMotion(bool on) {
    Database::setSetting("appearance.reduceMotion", on);
    emit motionChanged();
}

void EditionManager::setAdaptiveReducedMotion(bool on) {
    if (m_adaptiveReduced == on) return;
    m_adaptiveReduced = on;
    emit motionChanged();
}

QVariant EditionManager::setting(const QString& key, const QVariant& fallback) const {
    if (!EditionPolicy::keyAllowed(key, m_edition)) return fallback;
    return Database::setting(key, fallback);
}

void EditionManager::chooseInitial(Edition e) {
    m_edition = e;
    Database::setSetting("edition.current", EditionPolicy::id(e));
    Database::setSetting("edition.chosen", true);
}

bool EditionManager::requestSwitch(Edition e, SwitchPolicy policy) {
    if (e == m_edition) { cancelPendingSwitch(); return false; }
    Database::setSetting("edition.pending", EditionPolicy::id(e));
    Database::setSetting("edition.pendingPolicy", policy == SwitchPolicy::ResetIncompatible ? "reset" : "preserve");
    return true;
}

Edition EditionManager::pendingEdition() const {
    return EditionPolicy::fromId(Database::setting("edition.pending").toString(), m_edition);
}

bool EditionManager::hasPendingSwitch() const { return !Database::setting("edition.pending").toString().isEmpty(); }

void EditionManager::cancelPendingSwitch() {
    Database::exec("DELETE FROM settings WHERE key IN ('edition.pending','edition.pendingPolicy')");
}

} // namespace sb

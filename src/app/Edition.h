#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace sb {

// The three Atlas editions. All three are free and share one browser core; they differ in presentation, motion,
// customisation depth and which advanced surfaces are offered. Choosing one never deletes browsing data.
enum class Edition { Minimal = 0, Balanced = 1, Premium = 2 };

// Everything an edition can switch on or off. Gating decides which *controls and surfaces* exist; it never disables
// core browsing (tabs, Spaces, Profiles, split view, extensions, privacy protection, downloads, bookmarks, history).
enum class Feature {
    PresetThemes,           // curated theme presets (Balanced, Premium)
    CustomTheme,            // colours, fonts, backgrounds, radius (Premium)
    DashboardNewTab,        // productivity New Tab (Balanced, Premium)
    WidgetNewTab,           // configurable widget dashboard (Premium)
    AdvancedTabs,           // tab groups UI, tab search, previews (Balanced, Premium)
    AdvancedSplit,          // split layouts beyond two side-by-side panes (Balanced, Premium)
    AdvancedWorkspaces,     // Space routing rules, per-Space defaults (Balanced, Premium)
    SitePermissions,        // per-site permission manager (Balanced, Premium)
    GranularPrivacy,        // extra tracking controls (Balanced, Premium)
    SecurityDiagnostics,    // TLS / certificate / mixed-content report (Premium)
    BookmarkCollections,    // collections and tags (Balanced, Premium)
    BookmarkAdvanced,       // advanced filtering / bulk management (Premium)
    DownloadOrganisation,   // categories, search, history, locations (Balanced, Premium)
    DownloadAdvanced,       // filters and previews (Premium)
    ShortcutEditor,         // rebind any command (Premium)
    Workflows,              // custom multi-step browser workflows (Premium)
    DeveloperTools,         // diagnostics panel, engine arguments, DevTools shortcuts surfaced (Premium)
    ResourceDiagnostics,    // detailed CPU / memory view (Premium)
    SessionManager,         // named saved sessions with restore (Balanced basic, Premium advanced)
    RichMotion,             // polished transitions and micro-interactions (Premium; Balanced subtle)
};

namespace EditionPolicy {
QString id(Edition e);                         // "minimal" | "balanced" | "premium"
Edition fromId(const QString& id, Edition fallback = Edition::Balanced);
QString displayName(Edition e);                // "Atlas Minimal" ...
bool allows(Edition e, Feature f);
// Settings keys that only mean something in some editions (prefix match). Used to deactivate / reset them on a switch.
QStringList editionScopedPrefixes();
bool keyAllowed(const QString& key, Edition e);
// The subset of `keys` that `target` doesn't support (what "Reset incompatible configurations" removes).
QStringList incompatibleKeys(const QStringList& keys, Edition target);
// Animation length for a nominal duration: Minimal ~instant, Balanced subtle, Premium full; 0 when reduced.
int motionMs(Edition e, int nominalMs, bool reduced);
// Hardware recommendation for onboarding (RAM in MB, logical cores).
Edition recommended(quint64 totalRamMb, int cores);
QString recommendationReason(quint64 totalRamMb, int cores, Edition chosen);   // empty when the choice fits
}

// Process-wide edition state (Database settings "edition.*"). The edition is fixed for the life of the process:
// switching writes a pending choice and takes effect after a restart, never silently.
class EditionManager : public QObject {
    Q_OBJECT
public:
    enum class SwitchPolicy { Preserve, ResetIncompatible };

    static EditionManager* instance();
    void load();                                  // applies a pending switch first (call after Database::open)

    Edition edition() const { return m_edition; }
    bool is(Edition e) const { return m_edition == e; }
    bool allows(Feature f) const { return EditionPolicy::allows(m_edition, f); }
    bool chosen() const;                          // false until onboarding picked an edition

    // Minimal's two configurations; Lean is also an opt-in performance setting in Balanced and Premium.
    bool minimalLean() const { return m_minimalLean; }
    void setMinimalLean(bool lean);               // Minimal only: Compact (false) / Lean (true)
    bool leanOption() const { return m_leanOption; }
    void setLeanOption(bool on);                  // Balanced / Premium opt-in
    bool leanActive() const { return m_edition == Edition::Minimal ? m_minimalLean : m_leanOption; }

    bool reducedMotion() const;                   // user setting or Lean or the adaptive system asked for it
    void setReducedMotion(bool on);
    void setAdaptiveReducedMotion(bool on);       // Level-1 optimisation (not persisted)
    int motion(int nominalMs) const { return EditionPolicy::motionMs(m_edition, nominalMs, reducedMotion()); }

    // Edition-scoped setting: returns `fallback` when the key isn't active in this edition (kept, not deleted).
    QVariant setting(const QString& key, const QVariant& fallback = {}) const;

    // Tests / CI screenshots: use `e` for this process only (nothing is written).
    void forceForSession(Edition e) { m_edition = e; }
    // First choice during onboarding (no restart: nothing edition-specific is built yet).
    void chooseInitial(Edition e);
    // Settings switch: stores the target + policy; restart() then relaunches. Returns false if e is current.
    bool requestSwitch(Edition e, SwitchPolicy policy);
    Edition pendingEdition() const;
    bool hasPendingSwitch() const;
    void cancelPendingSwitch();
    // After a restart that applied a switch: the edition we came from (for the "Mode updated" notice), else -1.
    int justSwitchedFrom() const { return m_switchedFrom; }

signals:
    void leanChanged(bool active);
    void motionChanged();

private:
    EditionManager() = default;
    Edition m_edition = Edition::Balanced;
    bool m_minimalLean = false;
    bool m_leanOption = false;
    bool m_adaptiveReduced = false;
    int m_switchedFrom = -1;
};

} // namespace sb

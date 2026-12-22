#include "ui/redesign/ToolbarPrefs.h"
#include "app/Edition.h"
#include "storage/Database.h"
#include <QCoreApplication>

namespace sb::ToolbarPrefs {

static QString tr(const char* s) { return QCoreApplication::translate("Toolbar", s); }

QList<Item> items() {
    return {
        {"media", tr("Media controller"), Theme::Music, tr("Appears while a tab plays audio or video")},
        {"ram", tr("RAM indicator"), Theme::Cpu, tr("Memory used by Atlas and its pages")},
        {"zen", tr("Zen Mode"), Theme::Leaf, tr("Ultra-low memory mode (Ctrl+Shift+M)")},
        {"extensions", tr("Extensions button"), Theme::Puzzle, {}},
        {"extbar", tr("Extension icons"), Theme::Puzzle, tr("One icon per extension, for its popup")},
        {"downloads", tr("Downloads button"), Theme::Download, {}},
        {"bookmarks", tr("Bookmarks button"), Theme::Bookmark, {}},
        {"split", tr("Split View button"), Theme::Split, {}},
        {"boosts", tr("Site Boosts button"), Theme::Boost, {}},
    };
}

static bool defaultFor(const QString& id, Edition e) {
    if (id == "media") return true;
    if (id == "boosts") return false;
    if (e == Edition::Minimal) return false;
    // A calm bar by default: the RAM readout and Zen live in the ⋯ menu (and Ctrl+Shift+M) unless turned on here.
    if (id == "ram" || id == "zen") return false;
    if (e == Edition::Balanced) return id == "extensions" || id == "extbar" || id == "split";
    return true;   // Premium
}

static QString key(const QString& id) { return "toolbar.show." + id + "." + EditionPolicy::id(EditionManager::instance()->edition()); }

bool shows(const QString& id) {
    // The media controller keeps its older setting name, shared by every mode.
    if (id == "media") return Database::setting("ui.enableMiniMediaPlayer", true).toBool();
    return Database::setting(key(id), defaultFor(id, EditionManager::instance()->edition())).toBool();
}

void setShows(const QString& id, bool on) {
    if (id == "media") { Database::setSetting("ui.enableMiniMediaPlayer", on); return; }
    Database::setSetting(key(id), on);
}

void reset() {
    for (const auto& it : items()) if (it.id != "media") Database::exec("DELETE FROM settings WHERE key=?", {key(it.id)});
}

} // namespace sb::ToolbarPrefs

#pragma once
#include <QList>
#include <QString>
#include "ui/Theme.h"

namespace sb::ToolbarPrefs {

// Which optional buttons the toolbar shows (Settings > Toolbar). Stored per mode, so switching modes keeps each
// mode's own choice. Defaults follow the mode: Minimal keeps only the essentials (everything else is in the ⋮
// menu), Balanced adds media, Zen, memory, extensions and split view, Premium shows everything but Site Boosts.
struct Item { QString id; QString label; Theme::Glyph glyph; QString hint; };
QList<Item> items();
bool shows(const QString& id);
void setShows(const QString& id, bool on);
void reset();                                   // back to this mode's defaults

} // namespace sb::ToolbarPrefs

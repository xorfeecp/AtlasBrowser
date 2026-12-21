#pragma once
#include <QString>
#include <QStringList>

class QCoreApplication;

namespace sb {

// Localisation: every user-visible string goes through tr()/QCoreApplication::translate (Qt Linguist contexts), so a
// language is added by dropping atlas_<code>.qm into the qrc (:/i18n) or <data>\translations, with no code change.
// English is built in. The chosen language is the setting "ui.language" ("" = follow Windows).
namespace Localization {
QStringList availableLanguages();               // "en" plus every atlas_<code>.qm found
QString nativeName(const QString& code);         // "English", "Oʻzbekcha", ...
// Loads the translation for `code` (or the Windows UI language when empty). Returns the language in use.
QString install(QCoreApplication* app, const QString& code);
}

} // namespace sb

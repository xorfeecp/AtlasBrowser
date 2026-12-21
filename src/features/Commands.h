#pragma once
#include <QIcon>
#include <QKeySequence>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <functional>

namespace sb {

// Browser actions available from the address bar ("> split") and the
// Ctrl+K quick switcher.
struct Command {
    QString id;
    QString title;
    QStringList aliases;     // "split", "split view", ...
    QKeySequence shortcut;           // current (after Settings › Keyboard Shortcuts overrides)
    QKeySequence defaultShortcut;    // as shipped
    std::function<void(const QString& arg)> run;   // arg = text after the command words
};

class Commands {
public:
    static Commands* instance();
    void add(Command c);
    const QList<Command>& all() const { return m_all; }
    QList<Command> match(const QString& text, int limit = 8) const;
    bool run(const QString& text);   // "dark mode", "new space Work", ...
    void setShortcut(const QString& id, const QKeySequence& k);
private:
    QList<Command> m_all;
};

// One row in the omnibox / quick switcher results.
struct QuickEntry {
    enum Kind { Go, Search, Suggestion, Tab, Pin, History, Bookmark, Cmd } kind = Go;
    QString title;
    QString detail;
    QString payload;        // url / tab id / command id / pin id
    QIcon icon;
};

// Provided by MainWindow so the switcher can list open tabs.
struct OpenTabInfo { QString id, title, url; QIcon icon; };
using OpenTabsProvider = std::function<QList<OpenTabInfo>()>;

QList<QuickEntry> buildQuickEntries(const QString& text, const QStringList& suggestions,
                                    const OpenTabsProvider& tabs, bool includeTabs);

} // namespace sb

#include "features/Commands.h"
#include "features/Search.h"
#include "features/FaviconCache.h"
#include "model/Workspace.h"
#include "ui/Theme.h"
#include <QObject>
#include <algorithm>

namespace sb {

Commands* Commands::instance() {
    static Commands* c = new Commands;
    return c;
}

void Commands::add(Command c) {
    if (c.defaultShortcut.isEmpty()) c.defaultShortcut = c.shortcut;
    m_all.push_back(std::move(c));
}

void Commands::setShortcut(const QString& id, const QKeySequence& k) {
    for (auto& c : m_all) if (c.id == id) c.shortcut = k;
}

static int score(const Command& c, const QString& q) {
    if (q.isEmpty()) return 1;
    int best = 0;
    QStringList names = c.aliases;
    names << c.title.toLower() << c.id;
    for (const auto& n : names) {
        if (n == q) best = std::max(best, 100);
        else if (q.startsWith(n + ' ')) best = std::max(best, 90);   // "new space Work"
        else if (n.startsWith(q)) best = std::max(best, 70);
        else if (n.contains(q)) best = std::max(best, 40);
    }
    return best;
}

QList<Command> Commands::match(const QString& text, int limit) const {
    const QString q = text.trimmed().toLower();
    QList<QPair<int, Command>> scored;
    for (const auto& c : m_all) if (int s = score(c, q)) scored.push_back({s, c});
    std::stable_sort(scored.begin(), scored.end(), [](auto& a, auto& b) { return a.first > b.first; });
    QList<Command> out;
    for (int i = 0; i < scored.size() && i < limit; ++i) out.push_back(scored[i].second);
    return out;
}

bool Commands::run(const QString& text) {
    const QString q = text.trimmed().toLower();
    if (q.isEmpty()) return false;
    const Command* best = nullptr;
    int bestScore = 0;
    QString arg;
    for (const auto& c : m_all) {
        QStringList names = c.aliases;
        names << c.title.toLower() << c.id;
        for (const auto& n : names) {
            int s = 0;
            QString a;
            if (q == n) s = 100;
            else if (q.startsWith(n + ' ')) { s = 90 + int(n.size()); a = text.trimmed().mid(n.size()).trimmed(); }
            else if (n.startsWith(q)) s = 50;
            if (s > bestScore) { bestScore = s; best = &c; arg = a; }
        }
    }
    if (!best) return false;
    best->run(arg);
    return true;
}

QList<QuickEntry> buildQuickEntries(const QString& raw, const QStringList& suggestions,
                                    const OpenTabsProvider& tabs, bool includeTabs) {
    auto* th = Theme::instance();
    QList<QuickEntry> out;
    const QString text = raw.trimmed();
    auto* search = Search::instance();

    if (text.startsWith('>') || text.isEmpty()) {
        for (const auto& c : Commands::instance()->match(text.mid(text.startsWith('>') ? 1 : 0), text.isEmpty() ? 6 : 10))
            out.push_back({QuickEntry::Cmd, c.title, c.shortcut.toString(QKeySequence::NativeText), c.id,
                           th->glyph(Theme::Zap, 16, th->muted())});
        if (text.startsWith('>')) return out;
    }
    if (text.isEmpty() && !includeTabs) return out;

    if (!text.isEmpty()) {
        const auto r = search->resolve(text);
        if (r.kind == Search::Resolved::Url) {
            if (r.engineName.isEmpty())
                out.push_back({QuickEntry::Go, r.url.toString(), QObject::tr("Open"), r.url.toString(),
                               FaviconCache::instance()->icon(r.url)});
            else
                out.push_back({QuickEntry::Search, text, QObject::tr("Search %1").arg(r.engineName), r.url.toString(),
                               th->glyph(Theme::Search, 16, th->muted())});
        }
    }

    const QString lower = text.toLower();
    if (includeTabs && tabs) {
        int n = 0;
        for (const auto& t : tabs()) {
            if (!lower.isEmpty() && !t.title.toLower().contains(lower) && !t.url.toLower().contains(lower)) continue;
            out.push_back({QuickEntry::Tab, t.title, QObject::tr("Switch to tab"), t.id,
                           t.icon.isNull() ? FaviconCache::instance()->icon(QUrl(t.url)) : t.icon});
            if (++n >= 6) break;
        }
    }
    if (!lower.isEmpty()) {
        auto* ws = Workspace::instance();
        int n = 0;
        for (const auto& s : ws->spaces())
            for (const Pin& p : ws->favorites(s.id) + ws->pins(s.id)) {
                if (n >= 4 || (!p.title.toLower().contains(lower) && !p.url.toLower().contains(lower))) continue;
                out.push_back({QuickEntry::Pin, p.title, QObject::tr("Pinned in %1").arg(s.name), p.id,
                               FaviconCache::instance()->icon(QUrl(p.url))});
                ++n;
            }
        for (const auto& s : suggestions)
            if (s.compare(text, Qt::CaseInsensitive) != 0)
                out.push_back({QuickEntry::Suggestion, s, {}, s, th->glyph(Theme::Search, 16, th->muted())});
        for (const auto& h : search->historyMatches(text, 5))
            out.push_back({QuickEntry::History, h.title.isEmpty() ? h.url : h.title, h.url, h.url,
                           FaviconCache::instance()->icon(QUrl(h.url))});
        for (const auto& b : search->bookmarkMatches(text, 3))
            out.push_back({QuickEntry::Bookmark, b.title.isEmpty() ? b.url : b.title, b.url, b.url,
                           th->glyph(Theme::Star, 16, th->muted())});
        // Actions: an exact name ("split view", "bookmarks", "reader mode") goes to the very top so Enter runs it instead
        // of a web search; partial matches are listed at the bottom.
        int front = 0;
        for (const auto& c : Commands::instance()->match(text, 4)) {
            const int sc = score(c, lower);
            if (sc < 70) continue;
            QuickEntry e{QuickEntry::Cmd, c.title, c.shortcut.toString(QKeySequence::NativeText), c.id,
                         th->glyph(Theme::Zap, 16, th->muted())};
            if (sc >= 100) out.insert(front++, e); else out.push_back(e);
        }
    }
    return out;
}

} // namespace sb

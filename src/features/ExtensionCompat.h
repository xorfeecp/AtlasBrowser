#pragma once
#include <QString>

namespace sb {

// Quiet compatibility layer for Chrome extensions installed into Atlas's own Extensions folder (store installs).
//
// WebView2 runs the extension but has no way for the browser to deliver three things Chrome delivers:
// chrome.action.onClicked (the toolbar icon of an extension without a popup), chrome.commands.onCommand (an
// extension's keyboard shortcuts) and nothing to read badges from. At install (and again on every launch, so updates
// keep it) Atlas adds a small shim to the unpacked copy:
//   _atlas/sw.js      the extension's service worker entry: loads compat.js, then the extension's own worker
//   _atlas/compat.js  records the listeners the extension adds to action.onClicked and commands.onCommand and runs
//                     them when Atlas asks (a runtime message only Atlas's bridge page sends)
//   _atlas/bridge.html / bridge.js
//                     an extension page Atlas opens in a hidden view of the same profile to ask for a click, a
//                     command or the badge (chrome.action.getBadgeText works from any extension page)
// The extension's own files are not changed, apart from manifest.json's background entry pointing at _atlas/sw.js
// (the original entry is kept in _atlas/original.json). Nothing is shown to the user; the permissions an extension
// asks for are still shown at install as before. Folders outside Atlas's data folder (a developer's own unpacked
// extension) are never modified.
namespace ExtensionCompat {
    bool apply(const QString& folder, QString* why = nullptr);   // idempotent; refreshes the shim files
    bool isApplied(const QString& folder);
    QString bridgePath();                                         // "_atlas/bridge.html"
}

} // namespace sb

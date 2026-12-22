# Atlas Redesign: reliability audit and regression plan (0.3.3)

What was checked, what was wrong and why, what changed, and how every fix is tested. "CI" means the test ran inside
the real `AtlasBrowser-Redesign.exe` on GitHub's Windows Server 2022 runner (WebView2 Evergreen runtime, real
windows, real page processes) in every run of `.github/workflows/build.yml`. "Your PC" means it needs a person at a
real Windows desktop and is listed in the manual checklist at the end.

## 1. Problems found

| Area | Problem | Seen how |
|---|---|---|
| Tabs / split | Closing the focused pane of a two-pane split re-activated the closing tab on its way out (recreating its page for a moment), and `unsplit()` always acted on the *current* Space, not the tab's | Code reading, then the split checks |
| Tabs | `closeTab()` ran again on a tab that was already closing (window.close() plus a click, repeat clicks): a second "recently closed" entry and a second activation | CI log: 19 closes for 12 tabs |
| Tabs | The remembered "active tab of this Space" kept the id of a closed tab | Code reading |
| Tabs | The recently-closed title map grew forever | Code reading |
| Session | No guard against the same tab id being written or restored twice; nothing saved on Windows sign-out / shutdown (no close event there) | Code reading |
| Session | Every title change while a page loads rewrote the whole open_tabs table about once a second | Code reading |
| Crash | Resizing the window with a New Tab open could crash (access violation in Qt) | CI crash dumps, resolved with Qt's symbols |
| Media | A tab that navigated away from the playing page kept its media session; a page without the media script left a stale session forever | Code reading |
| Bookmarks | Two separate stores: the sidebar drawer read pin folders, the Library read a flat `bookmarks` table that only importers filled. A bookmark deleted in the Library stayed in the sidebar, and there was no way to bookmark a page at all without importing first | Code reading |
| Bookmarks / performance | The sidebar read a setting from the database for every pin on every redraw (redraws happen on every tab or title change) | Code reading |
| Extensions | The Extensions panel refused to list anything on a New Tab ("open a page first"); its popups opened in a peek window instead of the toolbar's popup host | Code reading |
| Extensions | A store download that returned nothing said only "The store returned no file" | Real-extension CI |
| CI | Smoke failures didn't stop a release; a crash left no report | Workflow reading |

## 2. Root causes

* **Split close:** `closeTab()` called `unsplit()` before clearing `m_active`, so `unsplit()` treated the closing tab
  as the one to keep and activated it.
* **Double close:** `closeTab()` didn't check that the tab was still in the tab list; `deleteLater()` leaves the
  object alive until the event loop runs, so a second request found it and ran the whole close again.
* **Resize crash:** stack (with Qt symbols): `QWidgetPrivate::setVisible -> isWindow` on freed memory. Showing a New
  Tab quick-link button activates its parents' layouts; that resized the start page, whose `resizeEvent` deleted and
  rebuilt the same buttons while one of them was still being shown.
* **Bookmarks:** the redesign's Library was written against the importer's flat mirror table, while every other
  surface used the pin-folder tree.
* **Slow sidebar:** `Workspace::isBookmarkRoot()` queried `settings` each call and `isInBookmarks()` walked parent
  folders with linear scans.
* **Media:** sessions were only dropped on tab close or when the page reported "no media"; a new document that never
  reports kept the old session.

## 3. Changes

* `MainWindow::closeTab()` is idempotent; split panes are taken out first and `unsplitSpace(space, keep, closing)` never
  re-activates the closing tab; the split partner becomes active; stale active-tab ids are dropped.
* Sessions: `sessionSnapshot()` (one row per tab id) + `writeSession()`; restore skips ids already open; saves are
  skipped when the rows are unchanged; `commitDataRequest` saves on Windows sign-out.
* Start page re-grids on the next event-loop turn; rebuilt rows (start page, media sessions, extensions list, pinned
  tabs, sidebar dots) are hidden and `deleteLater()`'d, never deleted inside their own event.
* `MediaController::pageNavigated()` re-queries after each cross-document load; an empty answer ends the session.
* One bookmark store: pins inside bookmark roots. `Workspace::ensureBookmarksRoot()` makes a "Bookmarks" folder on first
  use; the address-bar star, the new bookmarks popover (Ctrl+Shift+B and the toolbar button: search, folders, open, open
  in new tab, rename, move, delete, new folder, "this page" with title/folder/remove), the sidebar section, the Library
  (favourites and tags moved to `pin_meta`, migration v4) and Ctrl+K all read it. Optional bookmarks row on the New Tab
  page (Settings > Toolbar, off by default); when it is off, Ctrl+K and Ctrl+Shift+B still reach every bookmark.
* Bookmark-folder membership is cached and rebuilt after any folder change.
* Extensions panel lists the profile's extensions on a New Tab; its popups use the toolbar's popup host (anchored,
  sized to content, `chrome.tabs.query({active:true})` answers with the page's tab).
* CI: smoke report written after every check, crash breadcrumb (`smokeStep`) in the crash record, PDB beside the build,
  crash stacks printed (with Qt's symbols when a crash happened), releases only when the smoke tests pass, the packaged
  installer's exit code gates the release.

## 4. Regression plan

### Automated, every CI run (all three modes, plus Balanced at 150% scale, plus the installed copy)

| Check | What it proves |
|---|---|
| tabs: open 12 and close them, 3 rounds (active, background, last, middle, and repeat closes) | Tab list, page stack and live tab objects return to their starting counts; repeat closes are ignored; no stale active tab; one session row per open tab |
| tabs: closed tabs release their page processes | WebView2 renderer count returns to where it was |
| tabs: Atlas memory returns after 36 tabs | Atlas's own memory grows by at most a few MB (measured: 0 to 1 MB) |
| tabs: closing every tab leaves an empty, clean window | No ghost tab, no active tab, no session row, no media session |
| split: closing the active / a background pane | Split ends, the right page stays visible and parented correctly |
| session: restore brings back exactly the saved tabs, once | Same ids, no duplicates even when restore runs twice, the right tab active |
| navigation: 12 loads then Back | History works after repeated navigation |
| tabs: reopen closed tab | Ctrl+Shift+T brings back the last address |
| bookmarks: star, popover, Ctrl+K, New Tab row on/off, remove | One store behind every surface; the setting is respected |
| toolbar fits at maximised, 1600, 1280, 1024, 860, 760 px, compact/hidden sidebar, tabs on top, Zen | No overlap, nothing outside the bar, RAM pill never clipped, the ⋮ menu lists what didn't fit |
| media: sessions, two tabs, tab switch, popover inside the window, pause/resume, next, close tab | Media controller targets the right tab and follows tab lifecycle |
| extension harness (fixture extension): 29 checks | Install, content scripts, service worker, storage, messaging, popup, options, disable/enable, profiles, remove/reinstall, persistence after restart |
| real extensions from the Chrome Web Store | See section 5 (reported, not a release gate: a store outage must not block a build) |
| unit tests (8) | Migrations, editions, search, backup, performance policy, manifests, instance lock, bookmark store |
| launch order with classic Atlas.exe, shared data folder | The two programs never run on the same data at once |

### Needs your PC (manual checklist)

1. Real sites with sign-ins and heavy media: YouTube, Spotify Web, Netflix (DRM) in two tabs; media keys and the Windows
   media flyout follow the tab you pick in the popover.
2. Long session: a working day with 30+ tabs and sleeping tabs; RAM pill and its details stay plausible; no slowdown.
3. Multiple monitors with different scaling; drag the window between them; the toolbar re-fits.
4. A new window (Ctrl+K › New Window), a private window (Ctrl+Shift+N), a tab torn off into its own window. Tabs in extra windows are not saved when those windows close (only the main window's session is).
5. Your own extensions, especially password managers (section 5 lists what CI could not prove, and which extension features WebView2 doesn't allow).
6. Restart Windows with Atlas open; the tabs come back.
7. Light and dark theme in each mode; Zen on and off.

## 5. Extensions: what works and what doesn't

Atlas runs Chrome extensions through WebView2's own extension support (ICoreWebView2Profile7). WebView2 runs the
extension (service worker, content scripts, chrome.storage, runtime messaging, declarativeNetRequest, context-menu
items); Atlas supplies the browser parts WebView2 doesn't have (toolbar buttons, the action popup, the extension list,
store installs, shortcuts, the side panel window).

### Real extensions from the Chrome Web Store (CI, every run)

* **Dark Reader:** downloads, installs, darkens a real page (its markers present, background rgb(24,26,27)), popup
  renders, disable and remove work.
* **Google Translate:** downloads, installs, popup renders, disable and remove work.
* **uBlock Origin Lite:** downloads, installs, popup renders, disable and remove work, and **it blocks in Atlas.** Read
  from its own page: six rulesets on (ublock-filters, easylist, easyprivacy, pgl, ublock-badware, urlhaus-full), room
  for 310,044 static rules. With it, requests to ib.adnxs.com and ad.doubleclick.net fail; without it (a second profile
  on the same page) they load. The 0.3.2 test that "failed" asked for pagead2.googlesyndication.com/adsbygoogle.js,
  which uBlock's filters swap for a harmless stand-in instead of blocking, so the page saw it load either way. That was
  the test, not the engine. (google-analytics.com/analytics.js behaves the same; static.ads-twitter.com loaded with and
  without it; the Facebook pixel failed with and without it, so neither proves anything.)
* **Bitwarden:** the Chrome Web Store returned no file to the CI runner (HTTP 204), so nothing about it is verified.

### Beyond the basics: what WebView2 allows (CI, `--phase=4` with tests/extensions/fixtures/atlas-api-probe)

| Feature | Engine (WebView2) | Atlas now |
|---|---|---|
| More than six toolbar buttons | n/a (Atlas UI) | Five buttons and a » menu with the rest; each keeps Options / side panel / Disable / Remove |
| `commands` `_execute_action` key | Lists it (`commands.getAll`) but doesn't act on it | Atlas registers the key and opens the popup (tested: Alt+Shift+Y opens the probe's popup). Keys Atlas already uses keep their Atlas meaning |
| Other `commands` (`commands.onCommand`) | Not delivered: Alt+Shift+U in the page never reached the extension | Can't: WebView2 gives the host app no call to fire `onCommand` |
| `action.onClicked` (icon click, no popup) | No call for the host app to fire it | Can't. Such extensions stay in the Extensions panel instead of showing a dead button |
| `action.openPopup` | Fails: "Could not find an active browser window" | Atlas opens popups itself (button, overflow menu, shortcut) |
| Dynamic popups (`action.setPopup`) | Works inside the extension (`getPopup` returns the new page) | Atlas opens the popup the extension set for the current page (tested) |
| Badges (`action.setBadgeText`) | Stored, readable from the extension's own pages (`getBadgeText` -> "7") | Not shown. WebView2 gives the host app no way to read or watch a badge; showing them would mean running a hidden page of every extension and polling it (one more page process per extension). Left out on purpose |
| Context menus (`contextMenus`) | Works: the item appears in the page's right-click menu, and choosing it reaches `contextMenus.onClicked` (tested) | Works (Atlas uses WebView2's own menu) |
| Side panel (`side_panel`, `sidePanel`) | API present (`getOptions` returns the panel); no panel UI in WebView2 | The panel page opens in a peek window beside the page (button when there's no popup, or right-click › Open side panel). A path changed later with `setOptions` isn't followed |
| declarativeNetRequest | Works (fixture rule blocks; uBlock Origin Lite blocks) | Works |
| API surface | 41 of 42 probed `chrome.*` functions exist in the page or service worker; missing: `identity.getAuthToken` (Google sign-in for extensions) | Extensions needing that sign-in can't use it |

## 6. Performance: how it was measured, and the numbers

Measured inside the real `AtlasBrowser-Redesign.exe` on the CI runner (GitHub windows-2022, 16 GB) by the smoke run's
`SmokePerf` step, in each mode and for the installed copy:

* **Startup:** time from process creation (GetProcessTimes) to each phase mark in `main.cpp`, and to the window being shown.
* **Idle wake-ups:** an application-wide event filter counts timer events for 10 s with the window active and nothing
  happening, then 8 s minimised, and names the objects that woke.
* **CPU:** GetProcessTimes over Atlas and every WebView2 process of the session, over the same windows, as % of one core.
* **Background processes:** the WebView2 processes by kind (ICoreWebView2Environment8 process list) and their memory.
* **Load:** five pages opened at once; time until all have loaded and the CPU used meanwhile.

Results (the 0.3.3 release run; Minimal / Balanced / Premium / installed copy):

| | Result |
|---|---|
| Process start to window shown | 220 ms (Minimal, first run: creates the database) / 102 / 100 / 194 ms (installed copy, from Program Files); 111 ms at 150% scale |
| Idle CPU, window active | Atlas 0.0%, WebView2 0.0% of one core (every mode) |
| Idle wake-ups, window active | 2.2 to 2.4 per second; 1.9 of them are the text cursor blinking in the focused address bar |
| Idle wake-ups, minimised | 0.4 to 0.5 per second; 0.0% CPU |
| Background processes, 2 tabs (1 awake) | 6 WebView2 processes: 1 browser, 1 GPU, 2 renderer, 2 utility; pages 36 to 39 MB, engine 67 MB |
| Atlas's own memory | 52 to 69 MB |
| Five pages loading at once | All five in 314 to 327 ms; Atlas 5 to 20% of one core, WebView2 268 to 287% while loading |
| Memory after opening and closing 36 tabs | Atlas grows 0 to 1 MB; page processes return to the starting count |

What was fixed in this round, found by reading the timers that ran at idle (not measured before the fix, because the
measurement is new): a 50 ms Ctrl-badge poll that ran all the time (now only while Ctrl is held), a 70 ms sidebar
drawer poll that ran whenever the sidebar was hidden (now only while the window is active), and a 200 ms UI-lag timer
(now measured from the event dispatcher instead). Together they could wake Atlas up to about 39 times a second; the measured idle
rate is now about 2 per second, nearly all of it the blinking cursor.

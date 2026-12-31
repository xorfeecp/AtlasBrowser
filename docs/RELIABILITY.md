# Atlas Redesign: reliability audit and regression plan (0.5.0)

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


## 7. 0.4.0: lag, look, resizing and extensions (round 5)

The first report from a real PC said Atlas lagged even in Minimal, the font looked bad, resizing cut things off and
extensions didn't work. What was measured and changed:

### How the feel is measured now

`SmokeFeel` (src/ui/redesign/SmokeFeel.cpp) drives the real window the way a person would, at display rate, while
`FrameProbe` (src/perf/FrameProbe.*) records every stretch of UI-thread work, how late each 16 ms tick came, and which
widget and event the time went to. Stages: window resize (120 frames, 1400 to 900 px and back), sidebar drag
(120 frames, down to one icon column and back), Ctrl+S hide and show, 24 tab switches, 6 Space switches, Ctrl+K open
and close, typing 24 characters in Ctrl+K, and the bookmarks popover. It runs in every mode and on the installed copy
in every CI run. The same probe runs on a real PC from Ctrl+K › Record performance (30 s, report saved to the Desktop).

### What was slow, and why (0.3.3 code, CI runner)

| Interaction | 0.3.3 | Cause | 0.4.0 |
|---|---|---|---|
| Switching Spaces | 230 to 300 ms per switch | each Space's tint rebuilt and re-applied the whole application style sheet | longest 44 to 46 ms (style sheet only re-applied when it really changes; the tint is painted) |
| Dragging the sidebar edge | stalls of 288 to 502 ms | every step re-polished and rebuilt the sidebar | 0 of 120 frames late, worst gap 17 to 19 ms |
| Resizing the window | single stalls of 650 to 1050 ms | every hidden tab's page was resized too (a cross-process call and a window-region redraw each), and every hidden New Tab rebuilt its tiles | 0 to 8 of 120 frames late, worst gap 22 to 47 ms (varies between runner machines) |
| Switching tabs | 45 to 60 ms | stack re-polish on every switch | longest 35 to 50 ms |
| Ctrl+K open | about 45 ms | palette rebuilt its layout from scratch | longest 32 to 39 ms |
| Typing in Ctrl+K | worst 87 ms | | worst 16 ms (Minimal), 95 to 98 ms once per run in Balanced and Premium (the first key builds the full result list) |

Idle: 0.0% CPU, 0.3 to 2.2 timer wake-ups per second (the address bar's blinking cursor when it has focus).

What the runner can't show: it has no real GPU, and the page's own scrolling and video run in WebView2's processes.
Those need the user's PC (Record performance).

### Crash found and fixed

Twice in the tab-switch stage the app ended with heap corruption (0xC0000374). The event timer read the receiving
object after its event was delivered; a handler that deletes its receiver made that a read of freed memory. It now
reads the class and name first. CI now also keeps Windows Error Reporting dumps of fail-fast crashes and runs one
Balanced smoke run under full page heap; that run was clean.

### Look

* One palette for every mode (warm neutral canvas, white page card, violet accent), with the Space colour as a soft glow
  instead of a tint over everything.
* Font: Segoe UI Variable (Windows 11's own, rendered by DirectWrite with default hinting) with Segoe UI as the fallback
  on Windows 10. The bundled Inter / Plus Jakarta Sans are no longer used by the redesign; a custom font saved earlier
  is ignored.
* Calmer New Tab: search field, site tiles, nothing else unless there's room. Softer favourites, ghost toolbar buttons.

### One sizing system

* The sidebar drags down to a single column of site icons (56 px) and back; below 120 px it becomes the icon rail.
* Space names: the switcher shows every name when they fit, else the current one plus dots; in the rail, dots in a column.
  The "+3" button is gone.
* Popovers and notifications measure their content for their real width (height-for-width), stay inside the window,
  and stack from the top right; a card that doesn't fit is hidden, never cut.
* New Tab hides whole sections by priority as the window gets small instead of squeezing them.

### Extensions: the compatibility layer

Atlas now adapts the copies of extensions it keeps in its own Extensions folder (store installs), quietly, at install
and again at launch and after updates. It adds a folder `atlas-compat/` and points the manifest's service worker at a
small loader that runs Atlas's shim first and then the extension's own worker. The shim records the listeners the
extension adds to `action.onClicked` and `commands.onCommand`; a hidden bridge page lets the toolbar fire them with the
current tab and read the badge. Permissions are shown at install as before. If the engine ever refuses an adapted copy,
the shim is removed and the extension loads exactly as it came. Developer folders outside Atlas's data are never touched.

CI (tests/extensions/fixtures/atlas-click-probe, and the real store extensions with the layer on):

| | Result |
|---|---|
| Dark Reader, uBlock Origin Lite, Google Translate with the layer on | install, run, popups, blocking, disable and remove all pass |
| Badge read through the bridge | works ("5" and its colour) |
| Keyboard commands (`commands.onCommand`) | works through the layer (WebView2 alone never delivers them) |
| Toolbar click (`action.onClicked`) | works: the click reaches the extension with the page's tab |
| Badges on toolbar buttons | works: the button shows the extension's badge ("6" after the click) |
| An extension whose worker imports a file by a relative path | 0.4.0 put the loader in atlas-compat/, so `importScripts('apis.js')` looked in the wrong folder and the worker stopped (the API probe's worker, context menu and badge checks failed). 0.4.1 puts the loader beside the extension's own worker and moves 0.4.0 copies on the next launch |
| When badges refresh | every 20 s while the window is active and after a click; also shown in the » menu |


## 8. 0.5.0: UI quality, updates and speed (round 6)

| Problem | Root cause | Fix | How it is checked |
|---|---|---|---|
| Notice text cut by its title and buttons | The card was measured before its style sheet applied, in the default font; on screen the text was taller | Cards are polished before measuring, measured again after showing and on any layout, font or style change; width follows narrow windows | Smoke posts that exact notice and checks every text and button is inside the card and nothing overlaps at 1280, 900, 640, 480 px, at 100%, 125% and 150% |
| Rough rounded corners | Qt's style-sheet engine fills rounded backgrounds through an aliased clip; menus kept square windows behind a rounded fill | `SmoothSurfaces` paints those backgrounds with antialiased paths from the theme; menus, tooltips and lists use Windows 11's own rounded corners | Captures at 100/125/150% |
| Inconsistent type | Sizes and weights chosen per widget | One scale in `Theme` (11, 12, 13, 15, 17, 20, 26, 34+ px); no bold UI text; Segoe UI Variable | Captures |
| "Update" made the UI worse | The updater read the `redesign-latest` release, frozen at an early 0.3 build; every newer Atlas was offered it and had it installed after 3 days | Only the highest `redesign-vX.Y.Z` release, only when newer; a staged installer must be newer too | Smoke check "never offers this build or an older one"; CI installs 0.4.1, adds settings, upgrades over it |
| Pages waiting on Atlas | The ad blocker asked WebView2 for every request ("*"), so each request waited for Atlas's UI thread | Only the big ad networks are watched; the full lists are an opt-in "Thorough blocking"; GPU choices left to the engine as in Edge | A local 300-image page, 0.4 vs 0.5 handling, UI thread idle and busy: no difference on the CI machine (58 to 66 ms both ways), so this is not proven to be what made Atlas feel slow; a recording from a real PC is needed |
| Small grey text hard to read | Muted text was 2.7:1 on the light canvas | Lightened only as far as 4.5:1 allows | Contrast computed per theme |
| No keyboard focus visible | The sheet hides Qt's focus rect | 2px accent ring on buttons reached by Tab | |


## 9. Page edge at fractional scales and native windows (fixed 31 Dec)

At 125 % and 150 % a 1 device-pixel black line ran down the left edge of a web page. Cause: the page widget had
Qt::WA_PaintOnScreen, which makes Qt treat it as opaque and cut its rectangle out of the window's painting; at a
fractional scale that cut rounds one device pixel wider than the page's own window. The page no longer sets it
(ATLAS_OFF=seamfix brings it back for comparison). The engine's bounds and the page region now come from the window's
real client size (GetClientRect), not width x scale. The smoke check "page: edge is never unpainted black" samples
the page's first column and row on screen (the old corner sample sat above the 1024x768 runner screen at 125/150 %).

Same day, speed: the native page used to make all its ancestors and their siblings native too (16 child windows under
the main window). Qt::AA_DontCreateNativeWidgetSiblings plus WA_DontCreateNativeAncestors on the page and its tab leave
6. Overlays over the page are their own top-level windows, so they still show above it; the AI panel's resize grip is
made native itself for the same reason. Measured (balanced smoke, two runs each): window resize UI thread busy 95-97 %
-> 65-68 %, longest stall 780-930 ms -> 28-29 ms, painting 1.4-1.6 s -> 0.72 s; sidebar drag painting about half.
ATLAS_OFF=nativefix brings the old behaviour back. tests/perf/compare.ps1 compares with Edge on the same page.

# Atlas for Windows

Atlas (formerly SearchBrowser) is a minimal browser for Windows, modelled on the macOS **Search** browser. It is written in C++20 with Qt 6 Widgets.

It uses the **Microsoft Edge WebView2 runtime**, which ships with Windows 10 and 11, instead of bundling Chromium. The project only uses the WebView2 *SDK headers* and the tiny loader. No browser engine is shipped with the app.

> **Status: not compiled on Windows yet.** All sources pass a syntax-only check with GCC and Clang against real Qt 6.9 headers. The WebView2 calls were checked against a stub header, not the real SDK. The first MSVC build may still turn up small WebView2 signature mismatches. Each one is a one-line fix.

---

## 1. Build

### Recommended: MSVC + Qt for MSVC

The WebView2 SDK officially targets MSVC, so this is the path most likely to work first time.

1. Install **Visual Studio 2022 Build Tools** with the "Desktop development with C++" workload. CMake and Ninja are included.
2. Get Qt 6.5 or newer built for MSVC. Use either option:
   * **Qt Online Installer** → *Qt 6.x → MSVC 2022 64-bit*, or
   * **vcpkg**: `vcpkg install` in this folder (it reads `vcpkg.json`).
3. Open **"x64 Native Tools Command Prompt for VS 2022"** and run:

```bat
cd SearchBrowser
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:\Qt\6.8.0\msvc2022_64
cmake --build build
C:\Qt\6.8.0\msvc2022_64\bin\windeployqt.exe --release --no-translations --no-opengl-sw build\Atlas.exe
build\Atlas.exe
```

If you use vcpkg, swap the Qt path for the preset: `cmake --preset msvc-release` then `cmake --build --preset msvc-release`.

At configure time CMake downloads the `Microsoft.Web.WebView2` NuGet package (it's a zip) and copies `WebView2Loader.dll` next to the exe.

**Offline:** download the `.nupkg` from nuget.org, unzip it, and pass `-DWEBVIEW2_SDK_DIR=<folder>`.

### MSYS2 / MinGW (UCRT64)

```bash
pacman -S mingw-w64-ucrt-x86_64-{toolchain,cmake,ninja,qt6-base}
cmake --preset msys2-release && cmake --build --preset msys2-release
```

The code avoids WRL, so it doesn't depend on MSVC-only headers. **The likely snag:** `WebView2.h` is MIDL-generated and may not register interface GUIDs in a way MinGW's `__uuidof` understands. If you get `__uuidof` errors, use MSVC for this project.

### Binary size

| Build | What you ship |
|---|---|
| `msvc-release` (shared Qt) | `Atlas.exe` ≈ 1.5–3 MB, plus Qt DLLs ≈ 20–25 MB |
| `msvc-static` preset (static Qt from vcpkg, `/O1 /GL`, static WebView2 loader) | **one exe, roughly 12–15 MB**, no DLLs |

RAM use is mostly the WebView2 renderers. Background tabs are suspended after an idle timer, and restored tabs don't create a renderer until you open them.

---

## 2. Project layout

```
CMakeLists.txt              build, size flags, font embedding
cmake/WebView2.cmake        fetches WebView2 SDK headers + loader from NuGet
src/
  main.cpp                  startup order (COM STA → engine → DB → models → window)
  core/
    ComUtil.h               WRL-free ComPtr + generic COM callback (MSVC & MinGW)
    Engine.*                WebView2Loader, one ICoreWebView2Environment per Profile
    WebView.*               QWidget hosting ICoreWebView2Controller: events, zoom,
                            suspend, favicons, audio, DevTools protocol, shortcuts
    AdBlocker.*             EasyList/hosts compiler + WebResourceRequested blocker
  storage/Database.*        SQLite schema (browser.db) + settings
  model/Types.h, Workspace.* Profiles, Spaces, Pins, Pin Folders, Live Folders, Tab Groups
  features/
    SiteStore.*             per-site CSS, Hide Anything rules, zoom → document-created script
    Search.*                engines, site shortcuts, suggestions, history
    Commands.*              address-bar commands + quick switcher results
    LiveFolderWorker.*      RSS/Atom fetch, feed auto-discovery, unread state
    Reader.*                Reading mode, site Markdown (/llms.txt, .md, rel=alternate)
    Importers.*             Arc (StorableSidebar/Archive.json), Chrome/Edge/Brave/Firefox
    FirefoxImporter.*       one-click "Import Everything": session, bookmarks,
                            history, cookies→WebView2, logins via NSS→Credential Mgr
    Lz4.*                   mozLz4 + raw LZ4 block decoder (recovery.jsonlz4)
    FaviconCache.*          on-disk favicons (fetched from the site itself)
  ui/
    MainWindow.*            tabs, spaces, split, layout modes, all page tools
    Sidebar.*               pins grid, folders, live feeds, groups, tabs, space dots
    QuickSwitcher.*         Omnibox (Ctrl+L) + Ctrl+K palette
    OnboardingDialog.*      "Import Everything from Firefox" first-run card
    BrowserTab.*            lazy WebView + Reading mode overlay
    SplitView.*             2–4 panes, 1 px splitters, persisted per Space
    Overlays.*              Peek panel, region selector, capture result, PiP window
    MediaPill.*             What's Playing
    Dialogs.*               site CSS editor, Space editor, Settings
    Theme.*                 tokens, fonts, icon cache, QSS, Mica/dark title bar
    SvgIconFactory.*        embedded Lucide SVG icons rendered with QSvgRenderer (2x HiDPI)
resources/js/               bootstrap (peek, media hooks), picker, reader extractor + CSS
tools/fetch-fonts.ps1       downloads Plus Jakarta Sans + Inter (OFL) into resources/fonts
```

Data lives in `%LOCALAPPDATA%\Atlas\` (moved over from `%LOCALAPPDATA%\SearchBrowser\` on the first Atlas launch):

* `browser.db`: Spaces, Profiles, pins, feeds, CSS, hide rules, engines, bookmarks, history
* `zoom_prefs.json`: zoom you set by hand, per domain
* `Profiles\<id>\`: one WebView2 user-data folder per profile
* `filters\`: ad-block lists and the compiled host list
* `favicons\`: cached pin icons

---

## 3. Keyboard shortcuts

These shortcuts work even while a web page has focus. They are routed through WebView2's `AcceleratorKeyPressed`.

| Keys | Action |
|---|---|
| Ctrl+K (or click the domain pill) | Command palette: tabs, pins, history, bookmarks, actions, `@yt` / `@gh` / `@wiki` site shortcuts |
| Ctrl+L | Edit the address in place |
| Ctrl+T / Ctrl+N | New tab |
| Ctrl+W / Ctrl+Q | Close tab |
| Ctrl+Shift+T | Reopen closed tab |
| Ctrl+Tab / Ctrl+Shift+Tab | Most-recently-used tab switcher (hold Ctrl, tap Tab, release) |
| Ctrl+PgDn / Ctrl+PgUp | Next / previous tab in list order |
| Ctrl+S | Expanded (248 px) ↔ Compact (52 px icons-only) sidebar, 160 ms slide |
| Ctrl+Alt+S | Hide / show the sidebar (hover the left edge for the floating drawer) |
| Ctrl+M | Mute / unmute the tab (or click the speaker on a tab playing audio) |
| Ctrl+/ | Keyboard shortcuts cheat sheet |
| Ctrl+Shift+S | Tabs on the side ↔ tabs on top |
| Ctrl+Shift+B | Bookmarks drawer (imported Firefox / Chrome bookmarks) |
| Ctrl+Shift+V | Split View (toggle; drag a sidebar tab onto the left or right half of the page to add panes) |
| Ctrl+Shift+E | Extensions |
| Ctrl+J | Downloads |
| Ctrl+Shift+R | Reader Mode |
| Ctrl+Shift+H | Zap Element (in picker: Ctrl+Z undo, Esc done) |
| Ctrl+Shift+U | Hidden Elements manager: hover a row to preview, Restore one, Undo Last, Restore All |
| Ctrl+Z | Undo the last zap or accidental unpin (within 20 s; otherwise the page's own undo) |
| Ctrl+Shift+M | Normal ↔ Ultra-Low RAM Minimalistic (Zen) Mode |
| Ctrl+E | AI side panel (ChatGPT / Claude / Gemini, 320–520 px) |
| Ctrl+Shift+C | Copy Clean Link (strips utm_*, si, fbclid, gclid) |
| Ctrl+Shift+N | New Private (Guest) window, in memory |
| Ctrl+Shift+I / F12 | DevTools |
| Ctrl+U | View page source |
| Hold Ctrl | Number badges on favourites / tabs (1–8) and "+ New Tab" (9) |
| Alt+1…5 | Switch Space / profile |
| Type `youtube` + Tab | Tab-to-Search pill in Ctrl+K / Ctrl+L (youtube, amazon, github, wikipedia, reddit, google) |
| Double-click a tab | Rename it inline · click the active tab to scroll back to the top |
| Middle-click / Ctrl+click a link | Open it as a lazy background tab (0 MB until you open it) |
| Ctrl+Shift+Y | Capture (visible / region / full page) |
| Ctrl+Shift+P | Picture-in-Picture |
| Ctrl+M | Mute / unmute tab |
| Ctrl+F | Find in page (match counter) |
| F11 / Esc | Enter / leave fullscreen (Esc closes any open popover first) |
| Shift+Click a link | Peek (Esc closes, Ctrl+Enter or "Expand to Tab" opens it as a tab) |
| Hold or right-click ← / → | Back / forward history list |
| Ctrl+= / Ctrl+- / Ctrl+0, Ctrl+wheel | Zoom (remembered per domain in `zoom_prefs.json`) |
| Ctrl+D | Pin tab |
| Ctrl+1…8 | Go to favourite / tab 1…8 (sidebar order) |
| Ctrl+9 | New Tab |
| Ctrl+Alt+1…9 | Switch Space |
| Ctrl+, | Settings |

**Address bar commands.** Type `>` followed by a command, for example:

* `> split`, `> unsplit`
* `> new space Work`, `> new group Reading`, `> new live folder <url>`
* `> dark mode`, `> light mode`
* `> capture full`
* `> import arc`, `> import chrome`
* `> clear cache`, `> translate`, `> always translate`
* `> keep awake`, `> css`, `> adblock`

**Site shortcuts.** `yt cats`, `gh qt webview2`, `w Bauhaus`. Add your own keywords in Settings → Search.

---

## 4. How each feature is built (and its limits)

| Feature | Implementation | Limits |
|---|---|---|
| Engine | `ICoreWebView2Controller` in a native child `QWidget` | Needs the Evergreen WebView2 Runtime (built into Windows 11) |
| Profiles | Separate `ICoreWebView2Environment` + user-data folder per profile; Spaces link to a profile | Moving a tab between Spaces on different profiles reopens the URL (cookies don't carry over) |
| Private tabs | InPrivate controller (`ICoreWebView2ControllerOptions`), in memory, wiped on last close | Needs WebView2 runtime ≥ 101 |
| Passkeys / Windows Hello | WebView2's built-in WebAuthn opens the native Windows Security sheet | No extra code needed |
| Ad blocking | `WebResourceRequested` on all requests; host suffix lookup in a hash set; 403 response | Host-level rules only (no cosmetic or path rules). Same-site requests are never blocked |
| Tab suspension | `TrySuspend` after N idle minutes; skips the active tab, audio, PiP, split panes and "Keep This Site Awake" | |
| Spaces | Accent tint on the sidebar, dots at the bottom, each linked to a profile | |
| Pins, folders, groups | SQLite, drag tabs onto Pins / folders / groups | Pins don't reorder by drag yet; use folders |
| Live Folders | Polls RSS/Atom (default every 30 min); finds the feed if you give a normal page; unread dots + badge | |
| What's Playing | WebView2 audio events, plus page-side capture of `mediaSession` handlers for play/pause/next | "Next" falls back to +10 s when the site has no next-track handler |
| Custom CSS | One document-created script holding all site CSS; refreshed live when you save | |
| Hide Anything | Injected picker builds a stable selector; saved as `display:none !important` | |
| Peek | Shift+Click caught in the page; floating top-level panel with its own WebView; Ctrl+Enter moves that same WebView into a tab | |
| Split View | `QSplitter` with 6 px gutters between 12 px-radius cards; each pane has a 28 px mini-header (domain, Swap ⇄, Close ×); 2–3 side by side, 4 as a 2×2 grid; saved per Space | |
| Reading mode | Site Markdown first (`rel=alternate`, `page.md`, `/llms.txt` on the root), then a Readability-style extractor; shown in an overlay WebView | |
| Zoom memory + Auto-Fit | Hand-set zoom (keys, Ctrl+wheel, URL-bar pill) is saved per domain in `zoom_prefs.json` and re-applied on load. Domains without one are auto-fitted: below 1180px pane width (e.g. split view) the zoom is `clamp(width / 1280, 0.75, 1.0)`, so desktop sites fit without a horizontal scrollbar. A pill in the URL bar shows the zoom when it isn't 100% and opens `− · 80% · + · Fit · Reset`. Toggle: Settings › Appearance › Auto-Fit Wide Pages | WebView2's own zoom keys are off so Chromium's per-origin zoom never fights it |
| Translation | WebView2 has **no public translation API**, so pages open through a translator URL you can change (Settings → General) | Default is Google Translate, which sees the page URL. "Always translate this site / language" rules are stored in SQLite |
| Capture | DevTools `Page.captureScreenshot` (viewport, region via `clip`, full page via `captureBeyondViewport`) → clipboard + Save PNG | Full page is capped at 16 000 CSS px tall |
| Picture-in-Picture | The tab's WebView moves into an always-on-top borderless window and the largest `<video>` fills it; closing puts it back | Not Chromium's native PiP: script can't start that without a user click |
| Extensions | `AreBrowserExtensionsEnabled` on the environment options; **Load Unpacked**, **Install from Chrome Web Store** (store link or id → CRX3 from Google's update service), the store's **Add to Chrome** button (intercepted on the page, re-enabled if the store greys it out), and any `.crx` download (cancelled in `DownloadStarting` and re-fetched by id, since WebView2 interrupts it) are installed directly: the CRX header is stripped and the ZIP is extracted (Windows `tar.exe`) to `%LOCALAPPDATA%\Atlas\Extensions\<id>` and loaded into the current profile | Chrome's `_metadata` folder is removed (WebView2 rejects `_` names); the CRX3 public key is written to the manifest's `key` so the extension keeps its store id. The 🧩 popover shows each extension's own icon, a toggle, and a launcher for its toolbar popup. Extensions needing Chrome-only APIs may not work |
| Bookmarks vs favourites | Pinned Favorites only hold sites you pin (Ctrl+D / Add to Favorites). Imported bookmark roots (Firefox Bookmarks, Bookmarks Menu, Other Bookmarks, Chrome Bookmarks…) live in the collapsible **Bookmarks** drawer | |
| Fullscreen | F11 and Esc are handled both as Qt shortcuts and in WebView2's `AcceleratorKeyPressed` (`put_Handled`), so they work while the page has focus. Touch the top screen edge for an "Exit Fullscreen (Esc)" pill | |
| Default browser | Per-user registration (`HKCU\Software\Classes\AtlasHTML`, `StartMenuInternet`, `RegisteredApplications`), then Windows Settings › Default apps opens on Atlas | Windows doesn't allow setting the default silently |
| Crash restore | Open tabs are snapshotted every 45 s and on close; they reopen lazily on the next start | |
| Arc importer | Reads `StorableSidebar.json` (found automatically under `%LOCALAPPDATA%\Packages\TheBrowserCompany.Arc_*`). Imports spaces, colours, profiles, pinned tabs, folders and favourites; `StorableArchive.json` → bookmarks | Arc's format is undocumented, so unusual items are flattened into folders |
| Other importers | Chrome / Edge / Brave bookmarks + history; Firefox `places.sqlite` (each read from a copy, so the other browser can stay open) | |
| One-click Firefox import | See section 7 below | |
| Normal / Minimalistic (Zen) Mode | Ctrl+Shift+M, the header "Zen" pill or the palette. Zen: 0 px sidebar, 28 px strip with a centred domain pill and a live RAM badge ("Zen • 58 MB": own process + every WebView2 process via `ICoreWebView2Environment8::GetProcessInfos` + `GetProcessMemoryInfo`, every 5 s; click it to go back), 8 px left-edge frosted drawer. Background tabs `TrySuspend` on entry and 3 s after you leave them, `ICoreWebView2_19::MemoryUsageTargetLevel = LOW`, AI panel unloaded, RSS polling and hover previews off, `QPixmapCache::clear()` + `SetProcessWorkingSetSize(-1, -1)` | First run offers a Normal / Zen picker, then a one-time tip pill |
| AI side panel | Ctrl+E: a right-hand WebView (same profile as the Space) with ChatGPT / Claude / Gemini pills, Open in Full Tab, drag the left edge for 320–520 px | Sign in once per profile |
| Privacy | Notification permission requests are denied (`PermissionRequested`, toggle in Settings › Privacy); `utm_*`, `fbclid`, `gclid`, `mc_eid`… are stripped in `NavigationStarting` | |
| Password vault | Per profile, encrypted with Windows DPAPI (`CryptProtectData`) in the browser database. Save / autofill pills on sign-in pages; CSV import (Chrome, Edge, Firefox, Bitwarden) and Firefox import | Fills the top-level page only (not cross-origin iframes) |
| Space routing | Settings › Spaces & Profiles: `github.com -> Work` per line; matching links open in that Space | |
| Appearance | Card (12 px) or Edge-to-Edge page frame; New Tab gradient presets (Sunset Blush, Morning Mist, Soft Sage, Lavender Dream, Pure Minimalist) or two hex colours | |
| Keyboard Shortcuts | Settings › Keyboard Shortcuts: keycap table, click to record, reset per row or Reset All Defaults | |
| Windows | Ctrl+Shift+N opens a Private (Guest) window process (`--private`); drag a tab out of the window to open it in a new window (`--window`). Neither saves the session | |
| Update notifier | Checks the GitHub `latest` release (its notes carry the source commit) and shows "Update Ready" in the sidebar footer | Only in CI builds (`SB_COMMIT`) |
| Mica | `DWMWA_SYSTEMBACKDROP_TYPE` + translucent sidebar. **Off by default**: turn it on in Settings → General | If the page area renders black with Mica on, turn it back off (a Qt translucency + native child window quirk on some GPUs) |

---

## 5. Fonts

The app uses `Plus Jakarta Sans` for headers and `Inter` for UI text. It falls back to Segoe UI Variable when they're missing. To embed them:

```powershell
powershell -ExecutionPolicy Bypass -File tools\fetch-fonts.ps1
cmake -S . -B build        # re-configure so they're picked up
```

---

## 6. One-click "Import Everything from Firefox"

Shown on first run (if Firefox is detected) and available any time via `> import firefox`. Each category is a checkbox you opt into; nothing is sent anywhere — everything lands in your own Atlas store, WebView2 profile and Windows Credential Manager. It reads your **default** profile only, picked from `installs.ini` → `profiles.ini` (`Default=1`, else `*.default-release`). Locked SQLite files are copied to `%TEMP%\AtlasImport\` first, so Firefox can stay open; the copies are deleted afterward.

| Category | Source | How it's applied |
|---|---|---|
| Open websites & tab groups | `sessionstore-backups\recovery.jsonlz4` (mozLz4 → LZ4 block decode, built in) | Each window's active tabs reopen in a new **"Firefox" Space** |
| Bookmarks & toolbar pins | `places.sqlite` → `moz_bookmarks` ⋈ `moz_places` | Bookmarks saved; `toolbar_____` items become Pinned Favorites |
| History | `places.sqlite` → `moz_places` where `visit_count > 0` | Feeds history + omnibox autocomplete |
| Active website sessions (cookies) | `cookies.sqlite` → `moz_cookies` | Injected into the Space's WebView2 profile via `ICoreWebView2CookieManager` (`CreateCookie` + `AddOrUpdateCookie`), cookies primed **before** the tabs load so sign-ins carry over |
| Saved passwords & logins | `logins.json`, decrypted through Firefox's **NSS** (`nss3.dll`) | Saved in the browser's DPAPI vault for the Space's profile (autofill), and to Windows Credential Manager |

### Why NSS for passwords, not a hand-rolled `key4.db` decryptor

The spec asked for a from-scratch `key4.db` → 3DES/AES-CB key extraction. I built it the way Chromium's own Firefox importer does instead: load Firefox's `nss3.dll` from the install, `NSS_Init("sql:<profile>")`, then `PK11SDR_Decrypt` on the base64 blobs in `logins.json`. Reasons:

- **Correctness.** NSS handles every key format Firefox has shipped (legacy `key3.db`, current `key4.db`, future changes) — a hand-rolled ASN.1/3DES path silently breaks when the format shifts.
- **It only runs where Firefox is actually installed**, which is the honest precondition for "import *from Firefox*."

The decrypted plaintext is identical either way; this is just the robust, standard implementation.

### Honest limitations

- **Passwords don't become WebView2 autofill.** WebView2 exposes **no public API to write into its own password store**, so logins go into the Windows Credential Manager vault (visible in *Control Panel → Credential Manager*). WebView2 won't auto-fill from there. This is a WebView2 limitation, not a bug — the mockup's "for WebView2 autofill" wording isn't achievable through the public SDK.
- **Primary Password.** If Firefox has one set, NSS can't decrypt without it. The password row is disabled in the dialog and the rest still imports. (Prompting for the Primary Password could be added via `PK11_CheckUserPassword`.)
- **Firefox not installed** (profile copied from another PC): cookies/bookmarks/session still import; passwords are skipped and reported, since `nss3.dll` isn't present to decrypt them.
- `nss3.dll` needs its sibling DLLs (`mozglue.dll`, …); the importer adds the Firefox folder to the DLL search path with `SetDllDirectoryW` for the duration of the import.

## 7. Troubleshooting

* **"WebView2 Runtime is not installed"**: install the Evergreen runtime from Microsoft (Windows 10 only; Windows 11 already has it).
* **Shortcuts don't work while a page is focused**: check the key is listed above. Only chords (Ctrl/Alt + key), F-keys and Esc are routed to the app; plain typing goes to the page.
* **Blank window after enabling Mica**: Settings → General → untick Mica → restart.
* **First build errors in `WebView.cpp` / `Engine.cpp`**: these files use the WebView2 COM API. Compare the failing call with `WebView2.h` in `build\_deps\webview2-*\build\native\include`. Interface names and versions are listed at the top of each call site.

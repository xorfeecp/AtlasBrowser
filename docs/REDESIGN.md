# Atlas Redesign (Minimal, Balanced, Premium)

The redesign ships as a second program, **AtlasBrowser-Redesign.exe**, next to the existing **Atlas.exe**.
Both open the same browser data, so you can try the redesign without losing or copying anything.

| | Atlas (classic) | Atlas Redesign |
|---|---|---|
| Executable | `Atlas.exe` | `AtlasBrowser-Redesign.exe` |
| Source | `stable/` (frozen at 4b4c311) | `src/` |
| Installer | `Atlas-Setup.exe` (release `latest`) | `Atlas-Redesign-Setup.exe` (release `redesign-latest`) |
| Portable | | `AtlasBrowser-Redesign-portable.zip` (release `redesign-latest`) |
| Installed to | `%ProgramFiles%\Atlas` | `%ProgramFiles%\Atlas Redesign` |
| Data | `%LOCALAPPDATA%\Atlas` | the same folder |
| Updates from | release `latest` | release `redesign-latest` |

## Running both

* Only one of the two can run at a time, because both use the same WebView2 profile folders and `browser.db`.
  Opening the second one brings the running one's window forward or asks you to close it first.
  Several windows of the same program still work as before.
* The lock is `atlas.instance.lock` in the data folder (byte-range locks: classic range, redesign range, gate).
* **Limitation:** an `Atlas.exe` installed before this change has no lock. The redesign detects it by process name
  and refuses to start, but that old `Atlas.exe` cannot see a running redesign. Install the new `Atlas-Setup.exe`
  (same asset name, so the classic updater picks it up) to get the shared lock on both sides.

## Data safety

* The database schema is versioned (`PRAGMA user_version`). v1 is the classic schema; the redesign adds v2
  (bookmark tags and favourites, collections, notes, saved sessions, download history, tasks, site permissions)
  and v3 (Premium workflows). Every change is additive: no existing table or column is altered or removed,
  so the classic Atlas.exe keeps working on the same file.
* Before any upgrade a copy of `browser.db` goes to `%LOCALAPPDATA%\Atlas\backups` (the last six are kept).
  Each step runs in a transaction; a failed step is rolled back and the version stays where it was.
* Switching mode never deletes bookmarks, history, passwords, profiles, Spaces or sessions. "Reset incompatible
  settings" only removes the settings that belong to the mode you leave (for example Premium's custom colours).
* Backups (Settings > Backup & Reset) are JSON `.atlasbackup` files without passwords or cookies. Import merges and
  takes a safety copy first.

## Architecture (src/)

| Area | Files |
|---|---|
| Editions and feature gates | `app/Edition.*` |
| Paths, backups, localisation, diagnostics, updates | `app/Paths.*`, `app/BackupManager.*`, `app/Localization.*`, `app/Diagnostics.*`, `app/UpdateManager.*` |
| Migrations | `storage/Migrations.*`, `storage/Database.*` |
| Adaptive performance | `perf/PerfPolicy.*` (pure rules, unit tested), `perf/AdaptivePerformance.*` (Windows sampling) |
| Design tokens and theme | `ui/Theme.*` (Palette, Metrics, presets, accents, Premium overrides, contrast guards) |
| Components | `ui/design/Components.*`, `ui/design/Notifications.*` |
| Setup, settings, library, diagnostics | `ui/redesign/SetupFlow.*`, `ui/Dialogs.cpp` + `ui/redesign/SettingsRedesign.cpp`, `ui/redesign/LibraryWindow.*`, `ui/redesign/DiagnosticsPanel.*`, `ui/redesign/ModeSwitchDialog.*` |
| Window integration | `ui/MainWindowRedesign.cpp` |
| Extension manifest parsing | `features/ExtensionManifest.*` |
| Lock shared by both programs | `shared/InstanceLock.*` |

## Tests

* Unit tests (`tests/`, run in CI with `ctest -R ^tst_`): instance lock, migrations (a database in the classic v1 format, backup, rollback),
  editions and switch policy, search shortcuts, backup export/import, performance policy, extension manifests.
* Extension harness (`tests/extensions`, real WebView2 engine in CI): install, content scripts, service worker,
  storage, messaging, popup open, interaction, stay-open and close, options page, disable/enable, profile isolation,
  remove/reinstall, and a second process for persistence after restart.
* Smoke test (`tests/smoke/run-smoke.ps1`): the redesign in each mode (page renders, schema, data folder, Settings,
  Library, Diagnostics, every setup page, a real resource sample, screenshots), the classic exe on the migrated
  data, and both launch orders of the lock.

CI runs on a Windows Server runner without a signed-in desktop user, so it cannot judge how things look or feel.

## Windows test checklist

1. Install `Atlas-Redesign-Setup.exe` from the `redesign-latest` release (or unzip the portable build).
2. Close Atlas, open Atlas Redesign: the setup flow shows (welcome, two tour pages, mode, appearance).
   Press Ctrl+K on the second tour page and type `@gh atlas`.
3. Pick Balanced. Check your bookmarks, history, Spaces and open tabs are all there.
4. Open a new tab: date, greeting, recent pages and notes appear.
5. Ctrl+K: type `settings appearance`, `library`, `summarise`, `switch to premium`.
6. Settings > Atlas Mode > Premium > Restart now: Atlas restarts in Premium with your tabs back.
7. In Premium: Settings > Appearance (preset, accent, custom colours, reset), Ctrl+K > Diagnostics.
8. Extensions: install one from the Chrome Web Store, open its popup, click inside it, switch tabs, restart Atlas.
9. Downloads: download a large file, pause and resume it from the Library (Ctrl+Shift+O > Downloads).
10. With Atlas Redesign open, start classic Atlas: it should bring the redesign forward instead of opening.
11. Switch to Minimal: the original look, compact rail; Settings > Atlas Mode > Lean hides the sidebar.

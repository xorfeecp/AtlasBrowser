# Atlas for Android

A small browser on top of the phone's own web engine (Android System WebView), written with the Android SDK alone: no
libraries, no bundled engine. Android 11 and later.

* The address bar is at the bottom. Swipe it sideways to change tabs, up to see them all.
* Two pages stay awake at most (four on phones with more than 4 GB), and the one behind sleeps after 20 seconds; other tabs are an address and a saved state, and come back where
  they were. Android's low-memory signals put the rest to sleep too. Nothing runs in the background.
* `Parse.java` has no Android in it and is covered by `ParseTest`. `tests/phone.py` drives the real app on an emulator.

## Building

`.github/workflows/android.yml` builds and tests every push to the `android-app` branch and puts the unsigned `.apk`, the screenshots and
the measurements on `android-captures` branches. MiSans Latin is downloaded at build time and never committed, because its licence bars
handing the files out on their own.

The release key is **not** here. The build is unsigned; it is signed outside the repo with `apksigner`, always with the same key, because
Android only installs an update signed like the version it replaces.

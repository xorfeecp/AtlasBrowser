# Builds the browser several times, each with one suspect taken out. Run from android/.
set -e
J=app/src/main/java/uz/atlas/browser; mkdir -p /tmp/v /tmp/clean; cp -r $J/. /tmp/clean
b() { ./gradlew --no-daemon -q assembleRelease -Psuffix=.$1; B=$(ls -d $ANDROID_HOME/build-tools/* | sort -V | tail -1); $B/zipalign -f 4 app/build/outputs/apk/release/app-release-unsigned.apk /tmp/a.apk; $B/apksigner sign --ks /tmp/t.p12 --ks-pass pass:throwaway --out /tmp/v/$1.apk /tmp/a.apk; rm -f /tmp/v/*.idsig; cp -r /tmp/clean/. $J; }
keytool -genkeypair -keystore /tmp/t.p12 -storepass throwaway -alias t -keyalg RSA -keysize 2048 -validity 30 -dname CN=test
b v0                                                                                             # 0.1.0 as handed out
sed -i 's/    void scrolled(int dy, int y) {/&\n        if (y > -9) return;/' $J/Main.java; b fixedbar   # the bar never slides away
sed -i 's/    private void saveSoon() {/&\n        if (live > 0) return;/' $J/Main.java; b nosave           # tabs aren't saved while browsing
python3 - $J/Main.java <<'P'
import sys
p=sys.argv[1];s=open(p).read();a="        store = Store.get(this);\n";assert a in s
s=s.replace(a,a+"        if (store != null) { Ui.init(this, false); WebView w = new WebView(this); w.getSettings().setJavaScriptEnabled(true); w.getSettings().setDomStorageEnabled(true); w.getSettings().setUseWideViewPort(true); w.setWebViewClient(new android.webkit.WebViewClient()); setContentView(w); w.loadUrl(getIntent().getDataString()); return; }\n",1)
open(p,'w').write(s)
P
b bare                                                                                           # the phone's web engine alone in an empty window
ls -l /tmp/v

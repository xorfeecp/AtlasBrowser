# Builds the browser several times, each with one suspect taken out. Run from android/.
set -e
J=app/src/main/java/uz/atlas/browser; mkdir -p /tmp/v /tmp/clean; cp -r $J/. /tmp/clean
b() { ./gradlew --no-daemon -q assembleRelease -Psuffix=.$1; B=$(ls -d $ANDROID_HOME/build-tools/* | sort -V | tail -1); $B/zipalign -f 4 app/build/outputs/apk/release/app-release-unsigned.apk /tmp/a.apk; $B/apksigner sign --ks /tmp/t.p12 --ks-pass pass:throwaway --out /tmp/v/$1.apk /tmp/a.apk; rm -f /tmp/v/*.idsig; cp -r /tmp/clean/. $J; }
keytool -genkeypair -keystore /tmp/t.p12 -storepass throwaway -alias t -keyalg RSA -keysize 2048 -validity 30 -dname CN=test
b v0                                                                                             # 0.1.0 as handed out
# the page kept out of reach of accessibility services
sed -i 's/        w.setWebViewClient(new Client(m, t));/&\n        w.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);/' $J/Web.java; b hidden
# an accessibility service like the one behind a home screen app's own bars: it looks at each window that opens
M=app/src/main/AndroidManifest.xml; cp $M /tmp/M.xml; mkdir -p app/src/main/res/xml
cat > app/src/main/res/xml/acc.xml <<'X'
<accessibility-service xmlns:android="http://schemas.android.com/apk/res/android" android:accessibilityEventTypes="typeWindowStateChanged|typeWindowsChanged|typeWindowContentChanged" android:accessibilityFeedbackType="feedbackGeneric" android:notificationTimeout="200" android:canRetrieveWindowContent="true" android:accessibilityFlags="flagRetrieveInteractiveWindows"/>
X
cat > $J/Acc.java <<'X'
package uz.atlas.browser;
public final class Acc extends android.accessibilityservice.AccessibilityService {
    @Override public void onAccessibilityEvent(android.view.accessibility.AccessibilityEvent e) {
        android.view.accessibility.AccessibilityNodeInfo r = getRootInActiveWindow();
        if (r != null) walk(r, 0);
    }
    private void walk(android.view.accessibility.AccessibilityNodeInfo n, int depth) {
        if (depth < 8) for (int i = 0; i < n.getChildCount(); i++) { android.view.accessibility.AccessibilityNodeInfo c = n.getChild(i); if (c != null) walk(c, depth + 1); }
    }
    @Override public void onInterrupt() {}
}
X
sed -i 's#    </application>#<service android:name="uz.atlas.browser.Acc" android:exported="true" android:permission="android.permission.BIND_ACCESSIBILITY_SERVICE"><intent-filter><action android:name="android.accessibilityservice.AccessibilityService"/></intent-filter><meta-data android:name="android.accessibilityservice" android:resource="@xml/acc"/></service></application>#' $M; b service; rm $J/Acc.java
ls -l /tmp/v

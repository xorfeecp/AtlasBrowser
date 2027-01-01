# Builds the browser several times, each with one suspect taken out. Run from android/.
set -e
J=app/src/main/java/uz/atlas/browser; mkdir -p /tmp/v /tmp/clean; cp -r $J/. /tmp/clean
b() { ./gradlew --no-daemon -q assembleRelease -Psuffix=.$1; B=$(ls -d $ANDROID_HOME/build-tools/* | sort -V | tail -1); $B/zipalign -f 4 app/build/outputs/apk/release/app-release-unsigned.apk /tmp/a.apk; $B/apksigner sign --ks /tmp/t.p12 --ks-pass pass:throwaway --out /tmp/v/$1.apk /tmp/a.apk; rm -f /tmp/v/*.idsig; cp -r /tmp/clean/. $J; }
keytool -genkeypair -keystore /tmp/t.p12 -storepass throwaway -alias t -keyalg RSA -keysize 2048 -validity 30 -dname CN=test
b new
git show 3d6463db3e39cfbd87f14938dafa49cf1b976b9a:android/$J/Main.java > $J/Main.java; git show 3d6463db3e39cfbd87f14938dafa49cf1b976b9a:android/$J/Web.java > $J/Web.java; b old     # 0.1.0 as handed out
ls -l /tmp/v

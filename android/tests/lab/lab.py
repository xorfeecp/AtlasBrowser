import json, os, re, statistics, subprocess, sys, time
SITE = 'http://10.0.2.2:8000/feed.html?n='
os.makedirs('out', exist_ok=True)
def adb(*a, t=120): return subprocess.run(['adb', *a], capture_output=True, text=True, timeout=t, errors='replace').stdout.strip()
def sh(c, t=120): return adb('shell', c, t=t)
def shot(n):
    with open(f'out/{n}.png', 'wb') as f: subprocess.run(['adb', 'exec-out', 'screencap', '-p'], stdout=f)
print(sh('getprop ro.build.version.release; nproc; grep MemTotal /proc/meminfo'), sh('dumpsys webviewupdate | grep Current'))
sh('settings put system screen_off_timeout 1800000; svc power stayon true; cmd uimode night no; input keyevent WAKEUP; wm dismiss-keyguard; cmd overlay enable com.android.internal.systemui.navbar.threebutton')
sh('echo "chrome --disable-fre --no-default-browser-check --no-first-run" > /data/local/tmp/chrome-command-line; am set-debug-app --persistent com.android.chrome; pm grant com.android.chrome android.permission.POST_NOTIFICATIONS')
# reading a feed: mostly down, now and then a little back up
sh("""cat > /data/local/tmp/read.sh <<'X'
i=0
while [ $i -lt 7 ]; do
input swipe 360 1150 360 350 140; sleep 0.5; input swipe 360 1150 360 350 140; sleep 0.5; input swipe 360 1150 360 350 140; sleep 0.6; input swipe 360 600 360 1000 200; sleep 0.6
i=$((i+1)); done
X""")
def prefs(pkg, **k):
    """Writes Atlas's own settings before it starts, as the Settings screen would."""
    x = "<?xml version='1.0' encoding='utf-8' standalone='yes' ?><map>" + ''.join(f'<boolean name="{a}" value="{str(v).lower()}" />' if isinstance(v, bool) else f'<int name="{a}" value="{v}" />' for a, v in k.items()) + '</map>'
    open('/tmp/p.xml', 'w').write(x); adb('push', '/tmp/p.xml', '/data/local/tmp/p.xml')
    sh(f'D=/data/data/{pkg}; U=$(stat -c %u $D); mkdir -p $D/shared_prefs; cp /data/local/tmp/p.xml $D/shared_prefs/atlas.xml; chown -R $U:$U $D/shared_prefs; restorecon -R $D/shared_prefs')
cases = {}
for f in sorted(os.listdir(sys.argv[1])):
    if f.endswith('.apk'):
        v = f[:-4]; adb('install', '-r', f'{sys.argv[1]}/{f}'); cases[v] = (f'uz.atlas.browser.{v}', {})
cases = {'old': cases['old'], 'new': cases['new'], 'old+behind': cases['old'], 'new+behind': cases['new'], 'chrome': ('com.android.chrome', None), 'chrome+behind': ('com.android.chrome', None)}
only = sys.argv[2].split(',') if len(sys.argv) > 2 else None
if only: cases = {k: v for k, v in cases.items() if k in only}
res = {k: [] for k in cases}
def run(name, pkg, k):
    sh(f'am force-stop {pkg}')
    if k is not None: sh(f'pm clear {pkg}'); prefs(pkg, welcomed=True, **k)
    open('/tmp/report.jsonl', 'w').close()
    if name.endswith('behind'): # another feed stays open in the tab behind
        sh(f"am start -W -a android.intent.action.VIEW -d '{SITE}other' --es com.android.browser.application_id a -p {pkg}"); time.sleep(8)
    sh(f"am start -W -a android.intent.action.VIEW -d '{SITE}{name.replace('+', '-')}' --es com.android.browser.application_id b -p {pkg}"); time.sleep(26 if name.endswith('behind') else 9)
    sh(f'dumpsys gfxinfo {pkg} reset'); sh('sh /data/local/tmp/read.sh')
    for _ in range(30):
        time.sleep(1); r = open('/tmp/report.jsonl').read().split('\n')[0]
        if r: break
    g = sh(f'dumpsys gfxinfo {pkg}'); p = lambda x: (re.search(x, g) or [0, ''])[1]
    d = json.loads(r) if r else {}
    d.update(ui_p50=p(r'50th percentile: (\d+)ms'), ui_p90=p(r'90th percentile: (\d+)ms'), ui_p99=p(r'99th percentile: (\d+)ms'), ui_frames=p(r'Total frames rendered: (\d+)'))
    m = sh('dumpsys meminfo', t=200); part = m[m.index('Total PSS by process'):m.index('Total PSS by OOM')]
    d['mb'] = round(sum(int(a.replace(',', '')) for a, b in re.findall(r'([\d,]+)K: (\S+)', part) if pkg in b or (k is not None and 'webview' in b)) / 1024)
    sh(f'am force-stop {pkg}'); return d
sh('am start -a android.intent.action.VIEW -d about:blank -p com.android.chrome'); time.sleep(8)
for r in range(int(os.environ.get('ROUNDS', 3))):
    for name, (pkg, k) in cases.items():
        try: d = run(name, pkg, k)
        except Exception as e: d = {'error': str(e)}
        res[name].append(d); print(r, name, json.dumps(d), flush=True)
        if r == 0: shot('lab-' + name)
        json.dump(res, open('out/lab.json', 'w'), indent=1)
keys = ['fps', 'p50', 'p95', 'p99', 'worst', 'over100', 'blocked', 'longest', 'sizes', 'ui_p50', 'ui_p90', 'ui_p99', 'ui_frames', 'mb', 'posts']
print(f"{'middle of the rounds':22}" + ''.join(f'{k:>9}' for k in keys))
for n, rows in res.items():
    print(f'{n:22}' + ''.join(f"{(lambda v: statistics.median(v) if v else '-')([float(x[k]) for x in rows if x.get(k)]):>9}" for k in keys))

# the real thing, as far as it goes without an account
for name in ('old', 'new'):
    pkg = 'uz.atlas.browser.' + name; sh(f'pm clear {pkg}'); sh(f"am start -W -a android.intent.action.VIEW -d https://www.instagram.com/instagram/ -p {pkg}"); time.sleep(20); shot('insta-1-' + name)
    sh(f'dumpsys gfxinfo {pkg} reset; sh /data/local/tmp/read.sh'); g = sh(f'dumpsys gfxinfo {pkg}'); shot('insta-2-' + name)
    print('instagram.com', name, [(re.search(x, g) or ['?'])[0] for x in (r'Total frames rendered: \d+', r'50th percentile: \d+ms', r'90th percentile: \d+ms', r'99th percentile: \d+ms')])

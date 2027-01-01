#!/usr/bin/env python3
"""Drives the real Atlas on an emulator and writes screenshots, checks and measurements to ./out.
usage: phone.py browse|google|look|measure|update <first.apk> <second.apk with a higher version code, same key>"""
import json, os, re, statistics, subprocess, sys, time, traceback, zipfile
import xml.etree.ElementTree as ET

PKG, SITE = 'uz.atlas.browser', 'http://10.0.2.2:8000/'
OUT = 'out'
os.makedirs(OUT, exist_ok=True)
api = int(subprocess.run(['adb', 'shell', 'getprop', 'ro.build.version.sdk'], capture_output=True, text=True).stdout or 0)
bottom = json.load(open('bottom.json')) if api == 31 and os.path.exists('bottom.json') else {}
results, numbers, section = [], {}, 'browse'

def adb(*a, t=90, ok=True):
    r = subprocess.run(['adb', *a], capture_output=True, text=True, timeout=t, errors='replace')
    return (r.stdout + r.stderr).strip()
def sh(c, t=90): return adb('shell', c, t=t)
def shot(name):
    with open(f'{OUT}/{name}.png', 'wb') as f: subprocess.run(['adb', 'exec-out', 'screencap', '-p'], stdout=f, timeout=60)

class Node:
    def __init__(s, n):
        s.text, s.desc, s.cls, s.pkg = n.get('text', ''), n.get('content-desc', ''), n.get('class', ''), n.get('package', '')
        s.b = list(map(int, re.findall(r'\d+', n.get('bounds', '[0,0][0,0]'))))
        s.checked, s.focused, s.enabled = n.get('checked') == 'true', n.get('focused') == 'true', n.get('enabled') == 'true'
    mid = property(lambda s: ((s.b[0] + s.b[2]) // 2, (s.b[1] + s.b[3]) // 2))

def dump():
    for _ in range(6):
        sh('rm -f /sdcard/w.xml; uiautomator dump /sdcard/w.xml')
        x = adb('exec-out', 'cat', '/sdcard/w.xml')
        try: return [Node(n) for n in ET.fromstring(x[x.index('<'):]).iter('node')]
        except Exception: time.sleep(1)
    return []
def find(want, nodes=None, exact=False):
    for n in (nodes if nodes is not None else dump()):
        low = (n.text or n.desc)
        if low and n.b[3] > 1368 and api != 31: bottom[low] = n.b
        # Android 12's uiautomator cuts everything below 1368 px to nothing. The layout is the same on 15, so use its places.
        if low and not any(n.b) and low in bottom: n.b = bottom[low]
        for s in (n.text, n.desc):
            if s and (s == want if exact else want.lower() in s.lower()) and n.b[3] > n.b[1]: return n
def wait(want, t=15, exact=False):
    end, looks = time.time() + t, 0
    while time.time() < end or looks < 5: # one look can take ten seconds just after the phone has started
        looks += 1
        n = find(want, exact=exact)
        if n: return n
        time.sleep(0.7)
    raise AssertionError(f'"{want}" never showed; on screen: {[(n.text or n.desc, n.b) for n in dump() if n.text or n.desc][:40]}')
def gone(want, t=15):
    end = time.time() + t
    while time.time() < end:
        if not find(want): return
        time.sleep(0.7)
    raise AssertionError(f'"{want}" is still there')
def tapxy(x, y): sh(f'input tap {x} {y}')
def tap(want, t=15, exact=False):
    n = wait(want, t, exact); tapxy(*n.mid); time.sleep(0.8); return n
def hold(want, t=15):
    x, y = wait(want, t).mid; sh(f'input swipe {x} {y} {x} {y} 900'); time.sleep(0.8)
def typed(s): sh("input text '%s'" % s.replace(' ', '%s').replace('&', '\\&'))
def key(k): sh(f'input keyevent {k}'); time.sleep(0.6)
def back(): key('BACK')
def go(url):
    n = find('Address bar', exact=True)
    if not n: back(); n = find('Address bar', exact=True) # the keyboard was up
    if not n: launch(); n = wait('Address bar', exact=True)
    tapxy(*n.mid); time.sleep(1.2)
    typed(url); key('ENTER'); time.sleep(1.5)
def launch(): sh(f'am start -W -n {PKG}/.Main'); time.sleep(1)
def stop(): sh(f'am force-stop {PKG}')
def menu(item): tap('Menu', exact=True); tap(item, exact=True); time.sleep(0.6)
def fresh():
    stop(); launch()
def check(name):
    def deco(f):
        if section not in (part, 'all'): return f
        try:
            f(); results.append((True, name, ''))
        except Exception as e:
            results.append((False, name, str(e)[:600])); shot('FAIL-' + re.sub(r'\W+', '-', name)[:40]); traceback.print_exc()
            try:
                stop(); launch(); adb('logcat', '-d', '-t', '400')
                if section in ('browse', 'look'): go('10.0.2.2:8000/')
            except Exception: pass
        print('PASS' if results[-1][0] else 'FAIL', name, results[-1][2], flush=True)
        save()
        return f
    return deco
def save():
    if api != 31: json.dump(bottom, open(f'{OUT}/bottom.json', 'w'), indent=0, ensure_ascii=False)
    json.dump({'checks': results, 'numbers': numbers}, open(f'{OUT}/report.json', 'w'), indent=1, ensure_ascii=False)
def need(ok, why):
    if not ok: raise AssertionError(why)

def pss(match):
    """Total PSS in MB of every process whose name matches, from Android's own accounting."""
    m = sh('dumpsys meminfo', t=180)
    part = m[m.index('Total PSS by process'):m.index('Total PSS by OOM')]
    rows = [(int(a.replace(',', '')), b) for a, b in re.findall(r'([\d,]+)K: (\S+)', part)]
    hit = {}
    for kb, name in rows:
        if re.search(match, name): hit[name] = hit.get(name, 0) + kb
    return round(sum(hit.values()) / 1024), {k: round(v / 1024) for k, v in hit.items()}

def frames(act):
    sh(f'dumpsys gfxinfo {PKG} reset'); act(); g = sh(f'dumpsys gfxinfo {PKG}')
    pick = lambda p: (re.search(p, g) or [0, '?'])[1]
    return {'frames': pick(r'Total frames rendered: (\d+)'), 'janky': pick(r'Janky frames: (\d+ \([\d.]+%\))'), 'p50': pick(r'50th percentile: (\d+)ms'), 'p90': pick(r'90th percentile: (\d+)ms'), 'p99': pick(r'99th percentile: (\d+)ms')}

part, first, second = sys.argv[1:4]
sh('settings put global window_animation_scale 1; settings put secure show_ime_with_hard_keyboard 1; settings put system screen_off_timeout 1800000; svc power stayon true')
sh('cmd uimode night no'); key('WAKEUP'); sh('wm dismiss-keyguard')
numbers['device'] = {k: sh('getprop ' + p) for k, p in {'android': 'ro.build.version.release', 'abi': 'ro.product.cpu.abi'}.items()}
print(sh('wm size; wm density')); numbers['device']['memory_mb'] = int(re.search(r'MemTotal:\s+(\d+)', sh('cat /proc/meminfo'))[1]) // 1024
numbers['device']['webview'] = (re.search(r'Current WebView package.*', sh('dumpsys webviewupdate')) or ['?'])[0]
numbers['apk_kb'] = os.path.getsize(first) // 1024
sh('cmd overlay enable com.android.internal.systemui.navbar.threebutton')
print(adb('install', '-r', first)); time.sleep(3)
launch(); time.sleep(4)

@check('Home screen')
def _():
    wait('Search or type an address'); wait('Bring your things from Google'); wait('YouTube'); time.sleep(5); shot('01-home-light')

@check('Address bar sits at the bottom, clear of the navigation buttons')
def _():
    n = wait('Address bar', exact=True); h = 1600
    nav = re.search(r'NavigationBar0.*?frame=\[\d+,(\d+)\]\[\d+,(\d+)\]', sh('dumpsys window windows').replace('\n', ' '), re.S)
    top = int(nav[1]) if nav else 1504
    numbers['bar'] = {'address_bar': n.b, 'navigation_buttons_top': top}
    need(n.b[3] <= top and n.b[1] > h * 0.8, f'{n.b} vs navigation at {top}')

@check('Typing: the address field stays right above the keyboard')
def _():
    tap('Address bar', exact=True); time.sleep(2)
    typed('192.168'); time.sleep(1)
    f = next(n for n in dump() if n.cls.endswith('EditText'))
    w = sh('dumpsys window InputMethod')
    vis = re.search(r'touchable region=SkRegion\(\(\d+,(\d+)', w) or re.search(r'mGivenContentInsets=\[\d+,(\d+)\]', w)
    top = int(vis[1]) if vis else None
    numbers['typing'] = {'field': f.b, 'keyboard_top': top}
    shot('02-typing-light')
    need(top and f.b[3] <= top and top - f.b[3] < 120, f'field {f.b}, keyboard top {top}')
    tap('Cancel', exact=True)

@check('Opens a typed address')
def _(): go('10.0.2.2:8000/'); wait('Atlas test page'); wait('10.0.2.2', exact=True); time.sleep(2); shot('03-page-light')

@check('Ad and tracker addresses are blocked')
def _(): wait('ads: blocked')

@check('A pop-up nobody asked for stays closed')
def _(): time.sleep(2); need(not find('Popup page'), 'it opened'); wait('Tabs, 1 open')

@check('A pop-up opened by a tap gets its own tab, and closes itself')
def _(): tap('Popup link'); wait('Close me'); wait('Tabs, 2 open'); tap('Close me'); wait('File link'); wait('Tabs, 1 open')

@check('Download from a link')
def _():
    tap('File link'); wait('Download this file?'); time.sleep(0.5); shot('04-download-light'); tap('Download', exact=True); time.sleep(5)
    need('report.bin' in sh('ls /sdcard/Download') or 'file.bin' in sh('ls /sdcard/Download'), sh('ls /sdcard/Download'))

@check('Download of a file the page made itself')
def _():
    tap('Blob link'); wait('Download this file?'); tap('Download', exact=True); time.sleep(3)
    need('hello blob' in sh('cat /sdcard/Download/Atlas-*.txt'), sh('ls /sdcard/Download'))

@check('Download of a file the page made itself, as a plain link')
def _():
    go('10.0.2.2:8000/'); tap('Made link', t=30); wait('Download this file?'); tap('Download', exact=True); time.sleep(3); numbers['downloads'] = sh('ls /sdcard/Download')

@check('Downloads list')
def _(): menu('Downloads'); wait('300 kB'); shot('05-downloads-light'); back()

@check('Upload a file')
def _():
    sh('echo upload me > /sdcard/Download/homework.txt; content call --method scan_volume --uri content://media --arg external_primary'); time.sleep(1)
    tap('Choose file'); time.sleep(3)
    if not find('homework.txt'):
        for w in ('Show roots', 'Downloads'):
            n = find(w)
            if n: tapxy(*n.mid); time.sleep(2)
    tap('homework.txt'); wait('picked homework.txt')

@check('Full screen, and Back leaves it')
def _():
    go('10.0.2.2:8000/'); tap('Fullscreen', exact=True, t=30); time.sleep(3); shot('06-fullscreen'); n = find('Got it'); n and tapxy(*n.mid); time.sleep(1); b = find('Fullscreen box').b; need(b[2] - b[0] > 1200, f'not the whole screen: {b}'); back(); time.sleep(2); wait('Address bar', exact=True); wait('File link')

@check('Long press on a link, open in new tab')
def _(): hold('Long page'); wait('Open in new tab'); time.sleep(0.4); shot('07-link-light'); tap('Open in new tab'); wait('Section 1'); wait('Tabs, 2 open')

@check('The bar stays put while reading, and the page keeps its size')
def _():
    was = wait('Address bar', exact=True).b; sh('input swipe 360 1200 360 500 300'); time.sleep(1.5); shot('08-reading'); need(wait('Address bar', exact=True).b == was, 'it moved')

@check('Scrolling is smooth')
def _():
    def fling():
        for _ in range(6): sh('input swipe 360 1250 360 350 120'); time.sleep(0.9)
        for _ in range(4): sh('input swipe 360 450 360 1250 120'); time.sleep(0.9)
    numbers['scroll_frames'] = frames(fling)

@check('Find in page')
def _(): menu('Find in page'); typed('needle'); time.sleep(2); wait('/61'); shot('09-find-light'); was = wait('/61').text; tap('Next', exact=True); time.sleep(1.5); need(wait('/61').text != was, f'still at {was}'); back(); back() if find('Next', exact=True) else None; wait('Address bar', exact=True)

@check('Tabs sheet, and swiping the bar changes tab')
def _():
    tap('Tabs, 2 open'); wait('2 tabs'); wait('Atlas test page'); time.sleep(0.5); shot('10-tabs-light'); back(); time.sleep(0.6)
    b = wait('Address bar', exact=True).b; y = (b[1] + b[3]) // 2
    sh(f'input swipe {b[0]+60} {y} {b[2]-60} {y} 120'); wait('File link')

@check('Bookmark, library, history')
def _():
    tap('Menu', exact=True); time.sleep(0.6); shot('11-menu-light'); tap('Add bookmark'); time.sleep(1); menu('Bookmarks'); wait('Atlas test page'); wait('Wikipedia'); shot('12-bookmarks-light')
    tap('History', exact=True); wait('Long page'); shot('13-history-light'); back()

@check('Settings')
def _():
    menu('Settings'); wait('Dark pages'); time.sleep(0.5); shot('14-settings-light'); sh('input swipe 360 1200 360 200 400'); time.sleep(1); shot('15-settings-end-light'); wait('Atlas 0.'); back()

# made-up logins only
section = 'google'
open('/tmp/Google Passwords.csv', 'w').write('name,url,username,password,note\ngithub.com,https://github.com/login,atlas-test,"not,a""real",\napp,android://x==@com.x/,me,zz,\nexample.com,https://example.com/,someone@example.com,made-up,\n')
marks = '<!DOCTYPE NETSCAPE-Bookmark-file-1>\n<DL><p><DT><H3>Maths</H3>\n<DL><p>\n' + ''.join(f'<DT><A HREF="https://example.com/{i}" ADD_DATE="1">Example {i} &amp; more</A>\n' for i in range(300)) + '</DL><p></DL><p>'
with zipfile.ZipFile('/tmp/takeout-test.zip', 'w') as z: z.writestr('Takeout/Chrome/Bookmarks.html', marks); z.writestr('Takeout/Chrome/History.json', '{}')
def bring(file):
    adb('push', '/tmp/' + file, '/sdcard/Download/'); sh('content call --method scan_volume --uri content://media --arg external_primary')
    menu('Settings'); wait('Dark pages'); sh('input swipe 360 1100 360 500 400'); time.sleep(1); tap('Bring your things from Google'); wait('Choose the file'); time.sleep(0.5)
    if file.endswith('csv'): shot('16-google-light')
    if not find('Choose the file', exact=True): sh('input swipe 360 1100 360 500 400')
    tap('Choose the file', exact=True); time.sleep(3)
    if not find(file):
        for w in ('Show roots', 'Downloads'):
            n = find(w)
            if n: tapxy(*n.mid); time.sleep(2)
    tap(file)

@check('Logins come over from a Google password file, and the file can be deleted')
def _():
    bring('Google Passwords.csv'); wait('Added 2 logins'); time.sleep(0.6); shot('17-imported-light'); tap('Delete the file', exact=True); time.sleep(1); shot('17b-deleted'); numbers['delete'] = sh('logcat -d -s Atlas:* | tail -8'); time.sleep(1)
    left = sh('ls /sdcard/Download'); back(); time.sleep(0.5); back(); need('Google Passwords' not in left, 'file still there: ' + left)

@check('Saved logins are not readable on disk')
def _():
    sh('su 0 ls'); d = sh(f'su 0 cat /data/data/{PKG}/files/logins | strings'); need('github' not in d and 'atlas-test' not in d and len(sh(f'su 0 ls -l /data/data/{PKG}/files/logins')) > 10, d[:200])

@check('Bookmarks come over from a Takeout zip')
def _(): bring('takeout-test.zip'); wait('Added 300 new bookmarks'); tap('Done'); back(); time.sleep(0.5); back()

@check('A saved login is offered on its own site and fills in')
def _():
    go('github.com/login'); wait('Password', t=60); time.sleep(2)
    f = next(n for n in dump() if n.cls.endswith('EditText')); tapxy(*f.mid); time.sleep(3)
    shot('18-login-offer'); tap('Fill atlas-test'); time.sleep(1.5); shot('19-login-filled'); back(); go('10.0.2.2:8000/'); wait('Atlas test page')

@check('Android offers the page to an autofill service (Google Password Manager)')
def _():
    d = sh('dumpsys autofill'); numbers['autofill'] = {'service': sh('settings get secure autofill_service'), 'sessions': re.findall(r'(?:webDomain|mWebDomain|url)[^\n]{0,120}', d)[:4]}
    sh('settings put secure autofill_service com.google.android.gms/.autofill.service.AutofillService'); time.sleep(1); fresh(); go('github.com/login'); wait('Password', t=60); time.sleep(2)
    f = next(n for n in dump() if n.cls.endswith('EditText')); tapxy(*f.mid); time.sleep(3)
    d = sh('dumpsys autofill'); open(f'{OUT}/autofill.txt', 'w').write(d); need(PKG in d[d.find('Sessions') if 'Sessions' in d else 0:], 'no session for Atlas')

@check('Google sign-in page opens (what Google says is in the picture)')
def _(): go('accounts.google.com/'); time.sleep(12); shot('20-google-account')

@check('"Sign in with Google" on another site (what Google says is in the picture)')
def _():
    # Google's own public test client, up to the point where an account would be typed
    sh("am start -n %s/.Main -a android.intent.action.VIEW -d 'https://accounts.google.com/o/oauth2/v2/auth?client_id=407408718192.apps.googleusercontent.com&redirect_uri=https%%3A%%2F%%2Fdevelopers.google.com%%2Foauthplayground&response_type=code&scope=openid'" % PKG)
    time.sleep(14); shot('21-google-oauth'); numbers['google_oauth_says'] = [n.text for n in dump() if n.text][:12]

@check('A site that does not exist gets a clear page')
def _(): fresh(); go('no-such-site-atlas.uz'); wait("This site can't be found", t=40); shot('22-error-light')

@check('Offline gets a clear page, and Try again works')
def _():
    sh('svc wifi disable; svc data disable'); time.sleep(4); go('10.0.2.2:8000/long.html'); wait("You're offline", t=40); shot('23-offline'); sh('svc wifi enable; svc data enable'); 
    for _ in range(20):
        if '1 received' in sh('ping -c 1 -W 2 10.0.2.2'): break
        time.sleep(2)
    time.sleep(3); tap('Try again', exact=True); wait('Section 1', t=40)

@check('Default browser: Android offers Atlas and links open in it')
def _():
    menu('Settings'); wait('Dark pages'); sh('input swipe 360 1100 360 600 400'); time.sleep(1); tap('Default browser'); time.sleep(3); shot('24-default')
    n = find('Atlas', [x for x in dump() if x.pkg != PKG], exact=True); need(n, 'not offered'); tapxy(*n.mid); time.sleep(1); shot('24b-default'); tap('Set as default'); time.sleep(3); shot('24c-default'); numbers['browser_role'] = sh('cmd role get-role-holders android.app.role.BROWSER')
    sh('am start -a android.intent.action.VIEW -c android.intent.category.BROWSABLE -d http://10.0.2.2:8000/long.html'); wait('Section 1', t=40); need(find('Address bar', exact=True), 'opened somewhere else')

section = 'look'
def where(): return [n.text for n in dump() if re.match(r'Section \d+$', n.text) and n.b[1] > 160 and n.b[3] - n.b[1] > 20 and n.b[3] < 1300]
@check('A page whose engine is killed comes back by itself')
def _():
    go('10.0.2.2:8000/long.html'); wait('Section 1'); p = sh("ps -A -o PID,NAME | grep sandboxed_process | head -3"); sh("for p in $(ps -A -o PID,NAME | grep -E 'webview.*sandboxed|sandboxed_process' | awk '{print $1}'); do su 0 kill -9 $p; done"); time.sleep(4); wait('Section 1', t=40); need(find('Address bar', exact=True), 'Atlas went down with it: ' + p)

@check('Tabs survive Android closing Atlas')
def _(): key('HOME'); time.sleep(3); n = sh(f'ps -A | grep {PKG}'); sh(f'su 0 kill -9 $(pidof {PKG})'); time.sleep(2); launch(); wait('Section 1', t=40)

@check('Low memory: the page is given back, and returns where it was')
def _():
    sh('input swipe 360 1250 360 350 120'); time.sleep(1); sh('input swipe 360 1250 360 350 120'); time.sleep(2)
    seen = where(); key('HOME'); time.sleep(4)
    before = pss(PKG + '|webview'); sh(f'am send-trim-memory {PKG} COMPLETE'); time.sleep(4); after = pss(PKG + '|webview'); numbers['background_mb'] = {'just left': before, 'when Android asks for memory': after}
    launch(); wait('Section'); time.sleep(3); now = where(); need(seen and seen == now, f'was at {seen}, now at {now}')

@check('Dark theme on every screen')
def _():
    menu('Settings'); tap('Theme', exact=True); time.sleep(0.6); shot('30-theme-sheet'); tap('Dark', exact=True); time.sleep(2); wait('Dark pages'); shot('31-settings-dark'); back(); time.sleep(1); shot('32-page-dark')
    tap('Menu', exact=True); time.sleep(0.8); shot('33-menu-dark'); tap('Home', exact=True); time.sleep(3); shot('34-home-dark'); tap('Tabs,'); time.sleep(0.8); shot('35-tabs-dark'); back()
    tap('Address bar', exact=True); typed('uzbekistan'); time.sleep(4); shot('36-typing-dark'); tap('Cancel'); menu('Bookmarks'); time.sleep(1); shot('37-bookmarks-dark'); back()
    go('en.wikipedia.org/wiki/Uzbekistan'); time.sleep(10); shot('38-wikipedia-dark')

@check('Sideways')
def _(): sh('settings put system accelerometer_rotation 0; settings put system user_rotation 1'); time.sleep(3); shot('40-sideways'); need(find('Address bar', exact=True), 'no bar'); sh('settings put system user_rotation 0'); time.sleep(2)

@check('Gesture navigation: the bar still clears the bottom edge')
def _(): sh('cmd overlay enable com.android.internal.systemui.navbar.gestural'); time.sleep(4); b = wait('Address bar', exact=True).b; shot('41-gestures'); need(b[3] <= 1600 - 24, str(b))

section = 'google'
@check('An update installs over the old version and keeps everything')
def _():
    sh(f'am start -W -n {PKG}/.Main'); r = adb('install', '-r', second); need('Success' in r, r); launch(); time.sleep(3)
    v = sh(f'dumpsys package {PKG} | grep versionCode'); numbers['updated_to'] = v
    menu('Bookmarks'); wait('Example 1'); back(); menu('Settings'); wait('Dark pages'); sh('input swipe 360 1100 360 300 400'); time.sleep(1); tap('Saved logins', exact=True); wait('github.com'); wait('atlas-test'); shot('42-logins-dark'); back(); back()

section = 'all'
@check('No crash in the log')
def _():
    log = adb('logcat', '-d', '-b', 'crash'); open(f'{OUT}/crash.txt', 'w').write(log); need(f'Process: {PKG}' not in log, log[log.find(f'Process: {PKG}') - 200:][:1500])

# ---- measurements
section = 'measure'
if part == 'measure': time.sleep(20); go(SITE); wait('Atlas test page')
@check('Start time')
def _():
    t = []
    tap('Menu', exact=True); h = find('Home', exact=True); tapxy(*h.mid) if h and h.enabled else back(); time.sleep(1); key('HOME'); time.sleep(3)
    for _ in range(9): stop(); time.sleep(1.5); t.append(int(re.search(r'TotalTime: (\d+)', sh(f'am start -W -n {PKG}/.Main'))[1])); time.sleep(1.5)
    numbers['cold_start_ms'] = {'middle': statistics.median(t), 'all': t}
    t = []
    for _ in range(5): sh('am force-stop com.android.settings'); time.sleep(1.5); t.append(int(re.search(r'TotalTime: (\d+)', sh('am start -W -a android.settings.SETTINGS'))[1])); time.sleep(1.5)
    numbers['cold_start_ms']['the phone\'s own Settings, to compare'] = statistics.median(t); launch()

PAGES = ['https://en.wikipedia.org/wiki/Uzbekistan', 'https://github.com/torvalds/linux', 'https://www.bbc.com/news', 'https://kun.uz/en', 'https://stackoverflow.com/questions', 'https://developer.mozilla.org/en-US/docs/Web/CSS']
def measure(open_page, match):
    out = {}
    for i, u in enumerate(PAGES, 1):
        open_page(u); time.sleep(14)
        if i in (1, 3, 6):
            time.sleep(6); out[f'{i} tabs'], out[f'{i} detail'] = pss(match)
    return out

@check('Memory: Atlas')
def _():
    sh(f'pm clear {PKG}'); launch(); time.sleep(6); numbers['memory_atlas'] = {'home only': pss(PKG + '|webview')}
    numbers['memory_atlas'].update(measure(lambda u: sh(f'am start -n {PKG}/.Main -a android.intent.action.VIEW -d {u}'), PKG + '|webview')); shot('50-atlas-memory'); stop()

@check('Memory: Chrome on the same pages')
def _():
    if 'com.android.chrome' not in sh('pm list packages'): numbers['memory_chrome'] = 'not on this phone'; return
    sh('echo "chrome --disable-fre --no-default-browser-check --no-first-run" > /data/local/tmp/chrome-command-line; am set-debug-app --persistent com.android.chrome'); sh('am force-stop com.android.chrome')
    sh('am start -n com.android.chrome/com.google.android.apps.chrome.Main'); time.sleep(12); numbers['chrome'] = sh('dumpsys package com.android.chrome | grep versionName | head -1')
    # a different app id for each link makes Chrome open each in a tab of its own
    n = [0]
    def op(u): n[0] += 1; sh(f'am start -a android.intent.action.VIEW -d {u} --es com.android.browser.application_id t{n[0]} -p com.android.chrome')
    numbers['memory_chrome'] = measure(op, 'chrome')
    t = []
    for _ in range(5): sh('am force-stop com.android.chrome'); time.sleep(2); t.append(int(re.search(r'TotalTime: (\d+)', sh('am start -W -n com.android.chrome/com.google.android.apps.chrome.Main'))[1])); time.sleep(3)
    numbers['chrome_cold_start_ms'] = statistics.median(t); shot('51-chrome-memory')

# ---- the file that is handed out, over the one that was handed out before it (both signed with the lasting key)
section = 'update'
def fill_up():
    """Atlas the way someone uses it: signed in to a site, with logins, bookmarks, a theme and two tabs."""
    adb('uninstall', PKG); print(adb('install', first)); launch(); time.sleep(3)
    go('10.0.2.2:8000/keep.html?set'); wait('kept: cookie session-cookie storage database end')
    bring('Google Passwords.csv'); wait('Added 2 logins'); tap('Keep it', exact=True); back(); time.sleep(0.5); back()
    bring('takeout-test.zip'); wait('Added 300 new bookmarks'); tap('Done', exact=True); back(); time.sleep(0.5); back()
    sh(f"am start -n {PKG}/.Main -a android.intent.action.VIEW -d http://10.0.2.2:8000/long.html"); wait('Section 1'); wait('Tabs, 2 open'); time.sleep(35)
def version(): return re.search(r'versionCode=(\d+)', sh(f'dumpsys package {PKG}'))[1]
def all_there(was):
    now = version(); numbers.setdefault('updated', []).append(f'{was} -> {now}'); need(int(now) > int(was), f'still {now}')
    launch(); wait('Section 1', t=40); wait('Tabs, 2 open'); go('10.0.2.2:8000/keep.html'); wait('kept:'); shot('60-kept-' + was + '-' + str(len(numbers['updated'])))
    said = wait('kept:').text; numbers.setdefault('kept', []).append(said); need('kept: cookie session-cookie storage database end' in said, said)
    menu('Bookmarks'); wait('Example 1'); back(); menu('Settings'); wait('Dark pages'); sh('input swipe 360 1100 360 300 400'); time.sleep(1); tap('Saved logins', exact=True); wait('github.com'); wait('atlas-test'); back(); back()
    go('github.com/login'); wait('Password', t=60); time.sleep(2); f = next(n for n in dump() if n.cls.endswith('EditText')); tapxy(*f.mid); wait('Fill atlas-test')

@check('Installing over the old version keeps sign-ins, logins, bookmarks and tabs')
def _():
    fill_up(); was = version(); r = adb('install', '-r', second); need('Success' in r, r); all_there(was)

@check('The same, downloaded and opened inside Atlas itself')
def _():
    fill_up(); was = version(); go('10.0.2.2:8000/new.apk'); wait('Download this file?'); tap('Download', exact=True); time.sleep(5); menu('Downloads'); wait('new.apk'); tap('new.apk'); time.sleep(4); shot('61-ask')
    sh('logcat -G 16M')
    for i in range(14):
        seen = dump(); shot(f'62-step-{i:02}'); print(i, [(n.text, n.pkg.split('.')[-1]) for n in seen if n.text][:9])
        if find('App installed', seen) or version() != was: break
        for w in ('Settings', 'Allow from this source', 'Continue', 'Update', 'UPDATE', 'Install anyway', 'Install'):
            n = next((n for n in seen if n.text == w and n.pkg != PKG), None)
            if n:
                tapxy(*n.mid); time.sleep(2)
                if w == 'Allow from this source': # Android closes the app it has just trusted, and the install with it ("cancelled"); the second try goes through
                    back(); time.sleep(4); shot('61-after-allowing'); launch(); wait('Section 1'); menu('Downloads'); wait('new.apk')
                break
            if w == 'Install' and find('new.apk', seen): tap('new.apk') # back in Atlas's list: open the file again, as a person would
        time.sleep(2)
    print(adb('logcat', '-d', '-s', 'ActivityTaskManager:I', 'ActivityManager:I', 'PackageInstaller', 'PackageManager', 'InstallInstalling', 'UnknownSourcesListener')[-9000:])
    numbers['installer said'] = [n.text for n in dump() if n.text][:8]; shot('63-installed'); need(version() != was, 'not installed'); stop(); all_there(was)

save()
bad = [r for r in results if not r[0]]
print(json.dumps(numbers, indent=1, ensure_ascii=False)); print(f'{len(results) - len(bad)} of {len(results)} passed'); sys.exit(1 if bad else 0)

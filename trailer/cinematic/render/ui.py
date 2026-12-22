"""Real Atlas windows as pieces in space. One world unit = 450 logical pixels, so a 1440x900 window is 3.2 x 2.0."""
import json, os; from kit import *
UI = os.environ.get("ATLAS_UI", "/home/claude/work/ui4"); LAY = json.load(open(UI + "/layout.json")); U = 1 / 450; R0 = 10 * U
CH_L, CH_D = lin("#F6F5FA"), lin("#12121E")
def tex(r, k, full=False):
    if full == "s":
        n = "s:" + k; return r.tex[n] if n in r.tex else r.texture(n, Image.open(f"{UI}/{k}.webp"), maxs=1440)
    return r.texture(f"{UI}/{k}.webp", maxs=None if full else 2880) if not full else _full(r, k)
def _full(r, k):
    n = "full:" + k
    return r.tex[n] if n in r.tex else r.texture(n, Image.open(f"{UI}/{k}.webp"))
def size(k): w, h = LAY[k]["size"]; return w * U, h * U
def part(k, cls=None, name=None, tip=None, n=0):
    p = [x[3] for x in LAY[k]["parts"] if (cls is None or x[0] == cls) and (name is None or x[1] == name) and (tip is None or x[2].startswith(tip))]
    return p[n] if len(p) > n or n < 0 and p else None
class Stack:
    """painter's algorithm: collect, then draw from far to near"""
    def __init__(s, r): s.r, s.q = r, []
    def add(s, M, fn, bias=0.0): s.q.append((float(np.linalg.norm(M[:3, 3] - s.r.eye)) - bias, len(s.q), fn))
    def flush(s):
        for _, _, f in sorted(s.q, key=lambda a: (-a[0], a[1])): f()
        s.q = []
def quad(r, M, k, rect=None, z=0.0, radius=0.0, alpha=1.0, bright=1.0, gloss=.5, rough=.22, edge=0.0, edge_col=(1, 1, 1), full=False, wipe=None, rad4=None, at=None, shade=0.0, tint=(1, 1, 1), scale=1.0):
    """a rectangle of a capture (logical px), at its own place in the window unless `at` gives another centre"""
    W, H = LAY[k]["size"]; x, y, w, h = rect or (0, 0, W, H); c = at or ((x + w / 2 - W / 2) * U, (H / 2 - y - h / 2) * U); L = M @ T(c[0], c[1], z)
    if scale != 1: L = L @ Sc(scale, scale, 1)
    r.panel(L, (w * U, h * U), tex(r, k, full), (x / W, y / H, w / W, h / H), radius, alpha, bright, gloss, rough, edge, edge_col, tint, wipe, shade, rad4); return L
def window(r, M, k, alpha=1.0, light=None, shadow=.5, gloss=.55, full=False, bright=1.0, edge=None, wipe=None, rim=None, sig=.16, shade=0.0, rough=.2):
    light = k.endswith("light") if light is None else light; w, h = size(k)
    if float(np.dot(M[:3, 2], r.eye - M[:3, 3])) < 0:                    # seen from behind: a plain white back with the mark on it
        if shadow: r.shadow(M @ T(0, -.10, .02), (w * .98, h * .98), sig, .06, shadow * alpha, SHD)
        B = M @ R("y", 180); r.panel(B, (w, h), radius=R0, tint=(.94, .94, .96) if light else (.022, .021, .032), alpha=alpha, gloss=.5, rough=.25, edge=.008, edge_col=(.5, .48, .6)); r.panel(B @ T(0, 0, .002), (h * .30, h * .30), back_mark(r), tint=tuple(VI) if light else tuple(VL), alpha=alpha); return
    if shadow: r.shadow(M @ T(0, -.10, -.02), (w * .98, h * .98), sig, .06, shadow * alpha, SHD if light else (0, 0, 0))
    quad(r, M, k, None, 0, R0, alpha, bright, gloss, rough, edge if edge is not None else .006, rim if rim is not None else ((.5, .48, .6) if light else (.42, .38, .62)), full, wipe, shade=shade)
def back_mark(r):
    if "back-mark" not in r.tex:
        n = 1024; im = Image.new("L", (n, n), 0); d = ImageDraw.Draw(im); k = n / 24; c = n / 2; w = int(1.75 * k); a = 8.6 * k + w / 2
        d.ellipse((c - a, c - a, c + a, c + a), outline=255, width=w); d.arc((c - 5.2 * k, c - 8.6 * k, c + 5.2 * k, c + 8.6 * k), -90, 90, 115, int(w * .75))
        rt = lambda x, y: (c + (x * math.cos(math.radians(40)) - y * math.sin(math.radians(40))) * k, c + (x * math.sin(math.radians(40)) + y * math.cos(math.radians(40))) * k)
        d.polygon([rt(0, -6.4), rt(2.1, 0), rt(-2.1, 0)], 255); d.line([rt(1.6, 0), rt(0, 5.6), rt(-1.6, 0)], 255, int(w * .7), "curve"); w_ = Image.new("RGBA", (n, n), (255, 255, 255, 0)); w_.putalpha(im); r.texture("back-mark", w_.resize((512, 512), Image.LANCZOS), srgb=False)
    return r.tex["back-mark"]
def cam(t, keys):
    """keys: [(time, eye, at, fov, roll, focus distance or None, aperture)] - smooth motion through every key"""
    n = len(keys); K = [np.array([*k[1], *k[2], k[3], k[4] if len(k) > 4 else 0], float) for k in keys]; ts = [k[0] for k in keys]
    if t <= ts[0]: v = K[0]
    elif t >= ts[-1]: v = K[-1]
    else:
        i = max(j for j in range(n) if ts[j] <= t); m = lambda j: np.zeros(8) if j in (0, n - 1) else (K[j + 1] - K[j - 1]) / (ts[j + 1] - ts[j - 1]); h = ts[i + 1] - ts[i]; s = (t - ts[i]) / h
        v = K[i] * (2 * s**3 - 3 * s**2 + 1) + m(i) * h * (s**3 - 2 * s**2 + s) + K[i + 1] * (-2 * s**3 + 3 * s**2) + m(i + 1) * h * (s**3 - s**2)
    return v[:3], v[3:6], v[6], v[7]
def light_bg(r, k=1.0, warm=0.0):
    a, b = mixv(lin("#FBFAFE"), lin("#FBF7FF"), warm), mixv(lin("#D9D7E4"), lin("#DCCFF3"), warm); r.bg(tuple(x * k for x in a), tuple(x * k for x in b), (r.asp * .5, .62, .7, .6), (.10 * k, .10 * k, .10 * k))
def dark_bg(r, x=.5, y=.5, k=1.0, col=None, w=.55): c = VI if col is None else col; r.bg((.0085, .0078, .0135), (.0030, .0028, .0050), (r.asp * x, y, w * r.asp / 1.78, .42), tuple(np.asarray(c) * .035 * k), (r.asp * (1 - x), .1, .9, .3), tuple(np.asarray(c) * .008 * k))
def snap(t, t0, d=.30, lead=.10): return smoother((t - t0 + lead) / d)          # arrives just after the beat it belongs to

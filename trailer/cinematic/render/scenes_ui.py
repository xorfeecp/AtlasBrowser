"""The product scenes: 10 s to 64 s."""
from ui import *; import cues as C
FN, OR, AX, SP, AL, ST = "fieldnotes", "orbit", "axiom", "specimen", "almanac", "stillwave"
W_ = lambda n, m="dark", e="balanced": f"{e}-win-{n}-{m}"
def text(st, r, M, s, em, t, a, b=1e9, col=WHITE, bias=0.0, **k): st.add(M, lambda: line(r, M, s, em, t, a, b, col=np.asarray(col), **k), bias)

# ------------------------------------------------------------------ 10-18  the browser builds itself
def assemble(r, t):
    A = C.ASSEMBLE; k = W_(FN, "light"); done = spring(t - A["done"], 3.4, .62) if t > A["done"] else 0; z = lambda v: v * (1 - done)
    r.lights(studio_light(1.0 + .5 * pulse(t, A["done"], .4)), (.55, .55, .6), (.30, .29, .36))
    e, a, f, ro = cam(t, [(10.0, (-2.3, -1.0, 3.3), (-.1, .05, 0), 34, -7), (11.0, (-2.2, -.55, 3.0), (-.35, .1, 0), 33, -5), (12.0, (-2.35, .25, 2.55), (-.95, .20, .1), 32, -3), (13.0, (-1.1, .95, 2.7), (-.35, .42, .1), 32, -1), (14.0, (.55, .45, 4.6), (0, .05, 0), 32, 0), (15.0, (.85, .12, 5.35), (0, .25, 0), 31, 0), (16.6, (-.5, .32, 5.6), (0, .25, 0), 31, 0), (17.5, (-1.0, .7, 4.8), (-.5, .3, 0), 31, -1), (18.02, (-1.30, .86, .30), (-1.32, .85, 0), 31, 5)])
    r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(a - e)) * .98, aperture=mix(.030, .012, seg(t, 13.5, 15))); light_bg(r)
    M = T(0, -.10 * inout(seg(t, 14, 15))) @ R("y", 9 * math.sin((t - 14) * .55) * seg(t, 14, 15.2) * (1 - seg(t, 16.9, 17.9))); st = Stack(r)
    title = lambda: line(r, T(0, 1.14, -.05), "INTRODUCING ATLAS.", .37, t, A["title"], 17.15, col=INK, stagger=.020, dur=.7, out=.3, sweep=((1, .2, mix(-4, 5, seg(t, 14.6, 16.2)), .6), tuple(VI * 1.4)))
    title()
    if t >= A["done"] + .55: window(r, M, k, shadow=.42, full=t > 17.2, gloss=.35); return dict(bloom=.10, grain=.006, vig=.10)
    # plate
    u = outE((t - A["plate"]) / .95, 6); P = M @ T(0, 0, -2.4 * (1 - u)) @ R("x", 78 * (1 - u)) @ R("z", -10 * (1 - u)); r.shadow(P @ T(0, -.16, -.25), (3.1, 1.9), .24, .06, .34 * u, (.05, .035, .10)); r.panel(P, (3.2, 2.0), radius=R0, tint=tuple(CH_L), gloss=.6, rough=.2, edge=.008, edge_col=(.6, .58, .7))
    def fly(rect, t0, dz, rx=0, ry=0, dx=0, dy=0, d=.62, rad=4 * U, zz=.05, sh=.30, sc=0, rad4=None, k_=5.5):
        if t < t0 - .30: return
        u = outE((t - t0 + .26) / d, k_); q = 1 - u; x, y, w, h = rect; c = ((x + w / 2 - 720) * U, (450 - y - h / 2) * U); L = M @ T(c[0] + dx * q, c[1] + dy * q, z(zz) + .002 + dz * q) @ R("x", rx * q) @ R("y", ry * q)
        if sc: g = mix(sc, 1, spring(t - t0 + .10, 3.4, .5)); L = L @ Sc(max(g, .001), max(g, .001), 1)
        def dr():
            hgt = z(zz) + abs(dz * q); r.shadow(M @ T(c[0] + dx * q - .02, c[1] + dy * q - .05 * min(1, hgt * 5) - .012, .001), (w * U, h * U), .02 + .10 * min(hgt, 1.2), min(rad + .01, .05), sh * min(1, hgt * 9) * math.exp(-hgt * 1.1), (.05, .035, .10))
            r.panel(L, (w * U, h * U), tex(r, k, True), (x / 1440, y / 900, w / 1440, h / 900), rad, smooth((t - t0 + .30) / .12), gloss=.5, rough=.2, edge=.004 * min(1, hgt * 8), edge_col=(.7, .68, .8), rad4=rad4)
        st.add(L, dr)
    tree = part(k, name="Tree"); sbw = tree[0] + tree[2] + 10; ys = LAY[k]["rows"]; page = part(k, name="ContentFrame")
    fly(page, A["page"], 2.6, ry=-62, dx=1.7, d=.95, rad=12 * U, zz=.07, k_=6)
    fly((0, 38, sbw, tree[1] - 40), A["sidebar"], .8, ry=-105, dx=-.9, d=.9, zz=.05)
    ab = part(k, "AccountBar"); fly((ab[0], ab[1], ab[2], ab[3]), A["sidebar"] + .25, .6, rx=70, dy=-.5, zz=.05)
    om = part(k, "Omnibox"); fly((0, 0, om[0] - 4, 36), A["toolbar"], .9, rx=95, dy=.5, d=.8, zz=.06); fly((1296, 0, 144, 36), A["toolbar"] + .06, .9, rx=95, dy=.5, d=.8, zz=.06)
    n = len(ys)
    for i, y in enumerate(ys):
        t0 = A["rows"][0] + min(i, 7) * .125 + max(0, i - 7) * .06; fly((tree[0], y - 15, tree[2], 30), t0, 1.25, ry=40 * (-1) ** i, rx=-50, dx=-.9 + .25 * (i % 3), dy=-.25, d=.62, zz=.06, sh=.22)
    fly(om, A["address"], 1.1, rx=-100, dy=.35, d=.7, rad=14 * U, zz=.09, k_=6)
    hx = sorted([p[3] for p in LAY[k]["parts"] if p[0] in ("QToolButton", "ToolbarPill", "ResourceIndicator") and p[3][1] < 8 and om[0] + om[2] < p[3][0] < 1296])
    for i, b in enumerate(hx): fly(b, A["buttons"][min(i, 4)] + max(0, i - 4) * .05, .30, rad=min(b[3] / 2, 8) * U, zz=.08, sc=.01, d=.4)
    st.flush(); return dict(bloom=.10, grain=.006, vig=.10)

# ------------------------------------------------------------------ 18-26  spaces, tabs, split view, layouts
def spaces(r, t):
    st = Stack(r); idx = sum(snap(t, b, .34, .12) for b in C.SPACES[1:]); wins = [FN, OR, AX, FN]; ang = 58; Rr = 3.3; q = t - 18
    r.lights(studio_dark(.75, tilt=.35 - .25 * q), (.03, .028, .045), (.006, .006, .01)); D = mix(2.6, 4.75, outE(q / .8, 6)) + .06 * q
    r.camera((.35 - .25 * q, .32, D), (0, -.17, 0), 32, roll=1.5 * math.sin(q * 1.4), focus=D, aperture=.03); dark_bg(r, .5, .55, 1.2)
    for i in range(-1, 5):
        a = (i - idx) * ang
        if abs(a) > 130: continue
        M = T(0, 0, -Rr) @ R("y", a) @ T(0, .06, Rr) @ R("y", -a * .25); f = max(0, 1 - abs(a) / ang); k = W_(wins[i % 3]); br = mix(.28, 1.0, smooth(f))
        st.add(M, lambda M=M, k=k, br=br, f=f: window(r, M, k, bright=br, gloss=.7, shadow=.6, rim=tuple(VL * (.25 + .5 * f))))
    M = T(0, -1.24, .45); text(st, r, M, "YOUR WORKSPACE.", .33, t, 18.06, 19.86, stagger=.014, dur=.5, out=.12, bias=1); st.flush(); return dict(bloom=.6, grain=.009, vig=.35)
def tabs(r, t):
    seq = [W_(FN), W_(AL), W_(ST), W_(OR), W_(SP), W_(AX), W_(OR), W_(FN)]; B = [20.0] + C.TABS; q = t - 20; i = max(j for j in range(8) if B[j] <= t + .10) if t + .1 >= B[0] else 0; u = snap(t, B[i], .20, .10) if i else 1
    r.lights(studio_dark(.8, tilt=-.5 + .4 * q), (.03, .028, .045), (.006, .006, .01)); e, a, f, ro = cam(t, [(20.0, (-1.95, .95, 1.15), (-1.05, .72, 0), 33, -5), (21.0, (-2.0, .25, 1.45), (-.95, .30, 0), 33, -3), (21.7, (-1.35, -.05, 2.2), (-.6, .1, 0), 33, -1), (22.05, (-.1, .02, 4.3), (0, 0, 0), 32, 0)])
    foc = np.array([-1.25, a[1], 0]); r.camera(e, a, f, roll=ro, focus=foc if t < 21.5 else float(np.linalg.norm(a - e)), aperture=.035 * (1 - seg(t, 21.3, 21.9))); dark_bg(r, .35, .5, 1.1); M = R("y", 4 * math.sin(q)); k, p = seq[i], seq[max(0, i - 1)]
    window(r, M, k if u > .5 else p, gloss=.8, full=True); pg = part(k, name="ContentFrame"); x, y, w, h = pg; c = ((x + w / 2 - 720) * U, (450 - y - h / 2) * U)
    if 0 < u < 1:   # the pages change like cards on a wheel
        H = h * U
        for kk, s in ((p, u), (k, u - 1)):
            cr = (y + max(0, s) * h) if s > 0 else y; vis = h * (1 - abs(s)); yy = c[1] + (s * H / 2)
            quad(r, M, kk, (x, y + (s * h if s > 0 else 0), w, vis), .004, 0, full=True, gloss=.8, at=(c[0], c[1] + s * H / 2 if s < 0 else c[1] + s * H / 2))
    return dict(bloom=.5, grain=.009, vig=.35)
def split(r, t):
    q = t - 22; a2, a4 = "balanced-split2-dark", "balanced-split4-dark"; o = W_(OR); r.lights(studio_dark(.8, tilt=.4 - .3 * q), (.03, .028, .045), (.006, .006, .01))
    e, a, f, ro = cam(t, [(22.0, (-.15, .02, 4.3), (0, 0, 0), 32, 0), (23.0, (1.1, .30, 3.8), (.14, .02, 0), 32, 1), (23.8, (.2, .40, 4.0), (.05, 0, 0), 32, 0), (24.05, (0, .1, 4.4), (0, 0, 0), 32, -2)]); r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(a - e)), aperture=.02); dark_bg(r, .6, .5, 1.15); M = R("y", -7 * smooth(q / .8) + 5 * q * .6); st = Stack(r)
    p2 = [[255, 44, 586, 848], [847, 44, 585, 848]]; p4 = [[255, 44, 586, 421], [847, 44, 585, 421], [255, 471, 586, 421], [847, 471, 585, 421]]; f0 = part(a2, name="ContentFrame"); p2 = _panes(a2) or p2; p4 = _panes(a4) or p4
    u = outE((t - 22 + .10) / .55, 6); v = outE((t - 23 + .10) / .6, 6); full = [f0[0], f0[1], f0[2], f0[3]]
    def base(): window(r, M, a2 if v <= 0 else a4, gloss=.7); r.panel(M @ T((f0[0] + f0[2] / 2 - 720) * U, (450 - f0[1] - f0[3] / 2) * U, .001), (f0[2] * U, f0[3] * U), radius=10 * U, tint=tuple(CH_D), gloss=.4)
    base(); cen = lambda b: ((b[0] + b[2] / 2 - 720) * U, (450 - b[1] - b[3] / 2) * U)
    def pane(k, b, z, M2=np.eye(4), al=1.0):
        c = cen(b); L = M @ T(c[0], c[1], .003 + z) @ M2
        def d():
            if z > .01: r.shadow(M @ T(c[0], c[1] - .05, .002), (b[2] * U, b[3] * U), .05 + .1 * z, .03, .5, (0, 0, 0))
            r.panel(L, (b[2] * U, b[3] * U), tex(r, k, True), (b[0] / 1440, b[1] / 900, b[2] / 1440, b[3] / 900), 10 * U, al, gloss=.7, edge=.006, edge_col=tuple(VL * (.3 + 1.2 * min(1, z * 3))))
        st.add(L, d)
    if v <= 0:
        if u < 1: w = mix(full[2], p2[0][2], u); b = [full[0], full[1], w, full[3]]; k = o if u < .35 else a2; pane(k, b if k == o else [p2[0][0], p2[0][1], p2[0][2], p2[0][3]], .0)
        else: pane(a2, p2[0], 0)
        pane(a2, p2[1], 1.5 * (1 - u), T(1.7 * (1 - u), 0, 0) @ R("y", -75 * (1 - u)))
    else:
        for i, b in enumerate(p4):
            d = [(-1, 1), (1, 1), (-1, -1), (1, -1)][i]; ui = outE((t - 23 + .12 - (.06 * i)) / .6, 6)
            if ui > 0: pane(a4, b, 1.25 * (1 - ui), T(d[0] * 1.1 * (1 - ui), d[1] * .7 * (1 - ui), 0) @ R("y", 40 * d[0] * (1 - ui)) @ R("x", -40 * d[1] * (1 - ui)))
    st.flush(); return dict(bloom=.55, grain=.009, vig=.35)
def _panes(k):
    b = [x[3] for x in LAY[k]["parts"] if x[0] == "BrowserTab"]; return sorted([[x[0], x[1] - 28, x[2], x[3] + 28] for x in b], key=lambda c: (c[1], c[0])) or None
def layouts(r, t):
    q = t - 24; F = [W_(FN), W_("rail"), W_("toptabs"), W_("hidden")]; n = sum(snap(t, b, .36, .13) for b in C.LAYOUTS[1:]) + 0; r.lights(studio_dark(.85, tilt=-.4 + .3 * q), (.03, .028, .045), (.006, .006, .01))
    en = outE(q / .7, 6); ex = inE(seg(t, 25.75, 26.0), 4); D = mix(4.2, 5.0, en) - .08 * q; r.camera((-.9 + .35 * q, .42, D), (-.06, 0, 0), 32, focus=D - 1, aperture=.025, roll=2 - 1.2 * q + 14 * ex); dark_bg(r, .6, .5, 1.2); st = Stack(r); h = 1.0
    B = T(.98 + 2.2 * ex, 0, -h - .05 - 5 * ex) @ R("y", -15) @ R("x", n * 90 - 60 * (1 - en))
    for i in range(4):
        L = B @ R("x", -90 * i) @ T(0, 0, h); nz = (L[:3, :3] @ np.array([0, 0, 1.0])); vis = float(np.dot(nz, norm(r.eye - L[:3, 3])))
        if vis > .02: st.add(L, lambda L=L, i=i, vis=vis: window(r, L, F[i], shadow=0, gloss=.9, bright=mix(.35, 1.0, smooth(vis * 1.3)), rim=tuple(VL * .7)))
    st.flush(); st = Stack(r)
    for j, (s, a) in enumerate((("YOUR", 24.05), ("RULES.", 24.25))): line(r, T(-2.26, .08 - .44 * j, .30) @ R("y", 8), s, .40, t, a, 25.7, align=-1, stagger=.02, dur=.5, out=.16)
    return dict(bloom=.6, grain=.009, vig=.35)

# ------------------------------------------------------------------ 26-34  one shortcut
import mark
CAP = .92
def build(r): mark.slab(r, "cap", CAP, CAP, .17, .30, .035); mark.slab(r, "capw", 1.52, CAP, .17, .30, .035); mark.slab(r, "bed", 3.4, 1.7, .26, .10, .02)
PS = 2.25                                                              # palettes are shown this much larger than life
def pal_key(i, t):
    n, s, t0 = C.QUERIES[i]; c = min(len(s), max(0, int((t - t0) / C.CHAR) + 1)) if t >= t0 else 0; m = "light" if i % 2 else "dark"
    return f"balanced-{n}-" + ("end" if t > t0 + len(s) * C.CHAR + .16 else f"{c:02d}") + f"-{m}"
def palette_panel(r, M, k, alpha=1.0, gloss=.6, bright=1.0, full=True, shadow=True):
    """anchored at the top edge, so the list grows downwards as it does in the app"""
    w, h = size(k); L = M @ T(0, -h / 2 * PS + .62 * PS * .92, 0) @ Sc(PS, PS, 1); r.panel(L, (w, h), tex(r, k, full), alpha=alpha, bright=bright)
def keys(r, t):
    q = t - 26; K = C.KEYS; r.lights(studio_dark(1.15, tilt=-.35 + .25 * q), (.03, .028, .045), (.006, .006, .01)); go = inout(seg(t, 27.02, 27.62), 2.6)
    e, a, f, ro = cam(t, [(26.0, (-1.15, -.75, 2.9), (-.35, -.08, 0), 32, -7), (26.95, (.10, -1.25, 4.3), (.0, .22, 0), 32, 1), (27.6, (0, -.05, 4.8), (0, 0, 0), 32, 0), (28.0, (0, 0, 4.7), (0, 0, 0), 32, 0)])
    r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(a - e)), aperture=.03 * (1 - go)); dark_bg(r, .5, .45, 1.2 + 1.5 * pulse(t, 26.25, .5)); B = T(0, -.12 - 3.2 * go, -.3 * go) @ R("x", -34 + 10 * go)
    pr = lambda t0: smooth((t - t0 + .05) / .07) * (1 - spring(t - K["up"], 4, .5) if t > K["up"] else 1); al = 1 - smooth(seg(t, 27.45, 27.7))
    for key, x, t0, lab, em, w in (("capw", -.72, K["ctrl"], "Ctrl", .25, 1.52), ("cap", .60, K["k"], "K", .40, CAP)):
        d = pr(t0); isk = key == "cap"; lift = go if isk else 0
        if isk and go > 0: continue
        M = B @ T(x, 0, .20 - .13 * d); gl = d * (.65 + 1.6 * pulse(t, t0, .35))
        r.shadow(B @ T(x, 0, -.05), (w * 1.0, CAP), .16, .17, min(1, gl) * .9, tuple(VH * 1.5 * max(gl, .001))); r.shadow(B @ T(x, -.02, .0), (w, CAP), .05, .17, .8, (0, 0, 0))
        r.draw(key, M, base=(.055, .052, .070), metal=.0, rough=.42, coat=.55, emis=tuple(VI * .02 * gl), occ=1.0)
        plain(r, M @ T(-w / 2 + .15 if not isk else -.125, -.10 if isk else -.28, .1525), lab, em, MED, col=mixv(lin("#D9D5EA"), WHITE * 1.3, d), align=-1, alpha=1)
    if t < 27.6: line(r, T(0, .80, 0), "ONE SHORTCUT.", .38, t, 26.42, 27.05, stagger=.018, dur=.5, out=.16)
    if go > 0:      # the key turns into the palette
        k0 = pal_key(0, t); w, h = size(k0); mg = 26 * U; g = go; s0 = (CAP, CAP); s1 = ((w - 2 * mg) * PS, (h - 2 * mg) * PS); sz = (mix(s0[0], s1[0], g), mix(s0[1], s1[1], g)); p0 = (B0 := T(0, -.12, 0) @ R("x", -34) @ T(.60, 0, .20)); P1 = T(0, -h / 2 * PS + .62 * PS * .92, 0)
        L = T(*mixv(p0[:3, 3], P1[:3, 3], g)) @ T(0, .25 * math.sin(math.pi * g), .5 * math.sin(math.pi * g)) @ R("x", -34 * (1 - g)) @ R("y", 14 * math.sin(math.pi * g)); fa = smooth(seg(t, 27.36, 27.60))
        r.shadow(L @ T(0, 0, -.02), sz, .20, .1, .7 * (1 - g) + .35, tuple(VI * .9)); r.panel(L, sz, radius=mix(.17, 12 * U * PS, g), tint=mixv((.055, .052, .07), lin("#161822"), g), gloss=.8, edge=.010, edge_col=tuple(VL * .9))
        plain(r, L @ T(-.125, -.10, .002), "K", .40, MED, col=WHITE * 1.2, align=-1, alpha=1 - smooth(seg(t, 27.1, 27.34)))
        if fa > 0: palette_panel(r, L @ np.linalg.inv(P1) , k0, alpha=fa)
    return dict(bloom=.7, grain=.009, vig=.35)
def palette(r, t):
    q = t - 27.7; i = max(j for j in range(4) if t >= C.QUERIES[j][2] - .16) if t >= C.QUERIES[0][2] - .16 else 0; fl = snap(t, C.QUERIES[i][2], .26, .16) if i else 1
    r.lights(studio_dark(.95, tilt=.3 * math.sin(q * .8)), (.03, .028, .045), (.006, .006, .01)); e, a, f, ro = cam(t, [(27.7, (0, 0, 4.75), (0, 0, 0), 32, 0), (28.9, (-1.05, .18, 3.75), (-.12, .12, 0), 32, -2), (29.8, (-.35, .1, 4.4), (0, 0, 0), 32, 0), (30.9, (1.05, .25, 3.8), (.05, .10, 0), 32, 2), (31.7, (.2, .5, 4.2), (0, .12, 0), 32, 0), (32.6, (-.7, .1, 4.1), (0, 0, 0), 32, -1), (33.05, (0, .0, 4.6), (0, 0, 0), 32, 0)])
    j_ = lambda x: max(j for j in range(4) if x >= C.QUERIES[j][2] - .16) if x >= C.QUERIES[0][2] - .16 else 0
    hs = sum(size(pal_key(j_(t + .05 * n), t + .05 * n))[1] * (1 - abs(n) / 9) for n in range(-8, 9)) / 9; cy = (.62 * PS * .92 - hs / 2 * PS) * smooth(seg(t, 27.7, 28.0)); zm = mix(1.0, mix(.72, 1.02, cl((hs - .44) / .75)), smooth(seg(t, 27.7, 28.1)))
    e = np.array([e[0] * zm, e[1] + cy, e[2] * zm]); a = np.array([a[0], cy + .3 * a[1], 0])      # the camera follows the card as it grows and shrinks
    r.camera(e, a, f, roll=ro, focus=np.array([a[0] - .4, a[1], 0]), aperture=.014); dark_bg(r, .5, .5, 1.4)
    k = pal_key(i, t); M = np.eye(4)
    if fl < .5: p = pal_key(i - 1, C.QUERIES[i][2] - .17); palette_panel(r, T(0, 0, -.6 * math.sin(math.pi * fl)) @ R("x", -180 * fl), p)
    else: palette_panel(r, T(0, 0, -.6 * math.sin(math.pi * fl)) @ R("x", 180 * (1 - fl)), k)
    return dict(bloom=.6, grain=.009, vig=.35)
CASC = ["pal-google-end-dark", "pal-yt-end-light", "pal-gh-end-dark", "pal-split-end-light", "pal-settings-end-dark", "pal-mode-end-light", "pal-yt-end-dark", "pal-settings-end-light", "pal-google-end-light", "pal-mode-end-dark"]
def endless(r, t):
    q = t - 33; r.lights(studio_dark(1.0, tilt=.4 * q), (.03, .028, .045), (.006, .006, .01)); r.camera((.5 - .9 * q, .25, 4.9 - .5 * q), (0, .05, 0), 34, roll=-2 + 4 * q, focus=4.6, aperture=.03); dark_bg(r, .5, .5, 1.5); st = Stack(r)
    for i, k in enumerate(CASC):
        k = "balanced-" + k.replace("light", "dark"); z = -i * 1.05 + 5.2 * inout(cl(q * .98), 1.25) - .1; sd = (-1) ** i; out = smooth((z + 1.6) / 2.6); M = T(sd * (.95 + 1.5 * out), (.30 - .32 * (i % 3)) * (1 + out), z) @ R("y", -16 * sd) @ Sc(.72)
        if z < 3.6: st.add(M, lambda M=M, k=k, z=z: palette_panel(r, M, k, alpha=smooth((3.4 - z) / .9), bright=mix(1, .35, cl(-z / 7)), full=False))
    st.flush(); line(r, T(0, .06, 1.2), "ENDLESS", .40, t, 33.02, 33.86, stagger=.016, dur=.42, out=.12); line(r, T(0, -.36, 1.2), "POSSIBILITIES.", .40, t, 33.12, 33.86, stagger=.014, dur=.42, out=.12); return dict(bloom=.6, grain=.009, vig=.35)

# ------------------------------------------------------------------ 34-46  three modes
def label(r, M, s, t, a, b, col, em=.115): line(r, M, s, em, t, a, b, font=SEMI, track=.0, col=col, stagger=.012, dur=.6, out=.2)
def minimal(r, t):
    q = t - 34; r.lights(studio_light(.9), (.6, .6, .64), (.4, .39, .45)); w = outE(q / 1.6, 5); D = 6.6 - .20 * q - .25 * (1 - w); r.camera((.22 * math.sin(q * .4 - .8), .05, D), (0, .16, 0), 30, focus=D, aperture=.008); r.bg((.93, .93, .95), (.80, .80, .845), (r.asp / 2, .6, .8, .6), (.05, .05, .05))
    M = T(0, -.26 - .25 * (1 - w)) @ R("x", 10 * (1 - w)); a, b = "minimal-win-fieldnotes-light", "minimal-win-hidden-light"; u = inout(seg(t, 34.9, 35.6), 2.8); al = smooth(q / .25); sb = part(a, name="Sidebar"); X = sb[0] + sb[2] + 5
    window(r, M, b if u > 0 else a, alpha=al, shadow=.34, gloss=.25, sig=.24)
    if 0 < u < 1:      # the sidebar folds away and the page takes its place
        r.panel(M @ T(0, -18 * U, .001), (1440 * U, 864 * U), radius=R0, tint=tuple(CH_L), rad4=(.0, R0, .0, R0)); pr = part(b, name="ContentFrame"); pa = part(a, name="ContentFrame"); x0 = mix(pa[0], pr[0], u); wd = 1434 - x0; cx = (x0 + wd / 2 - 720) * U; cy = (450 - pr[1] - pr[3] / 2) * U
        r.panel(M @ T(cx, cy, .002), (wd * U, pr[3] * U), tex(r, b, True), (pr[0] / 1440, pr[1] / 900, pr[2] / 1440, pr[3] / 900), 10 * U)
        r.panel(M @ T(cx, cy, .003), (wd * U, pr[3] * U), tex(r, a, True), (pa[0] / 1440, pa[1] / 900, pa[2] / 1440, pa[3] / 900), 10 * U, alpha=1 - smooth((u - .30) / .22))
        S_ = M @ T(-720 * U - .02 * u, 0, .004) @ R("y", -96 * u) @ T(720 * U, 0, 0); quad(r, S_, a, (0, 38, X, 860), 0, 8 * U, alpha=1 - smooth(seg(u, .55, .95)), gloss=.4, full=True)
    label(r, T(0, 1.42), "Atlas Minimal", t, 34.5, 37.6, VI * 1.1); line(r, T(0, 1.02), "LESS DISTRACTION.", .30, t, 35.5, 37.6, col=INK, stagger=.022, dur=.9); return dict(bloom=.05, grain=.005, vig=.06, fade=1.0)
def balanced(r, t):
    q = t - 38; k = "balanced-win-newtab-light"; r.lights(studio_light(1.0), (.58, .55, .64), (.36, .33, .44)); e, a, f, ro = cam(t, [(38.0, (-2.1, .8, 5.2), (0, .16, 0), 30, -3), (39.5, (-1.5, .50, 5.25), (0, .20, .1), 30, -1), (41.0, (1.4, .35, 5.35), (0, .20, .1), 30, 1), (42.02, (2.4, .5, 4.2), (.1, .1, .1), 30, 3)]); r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(a - e)) - .2, aperture=.016); light_bg(r, 1.0, 1.0); u = outE(q / .7, 6); M = T(0, -.24, -1.5 * (1 - u)) @ R("y", 30 * (1 - u)); st = Stack(r)
    window(r, M, k, shadow=.45, gloss=.4, full=True, sig=.22); cards = [x[3] for x in LAY[k]["parts"] if x[1] == "RdCard"]; fg = part(k, "FavoritesGrid"); sf = part(k, name="StartField"); tr = part(k, name="Tree"); ys = [y for y in LAY[k]["rows"]]
    P = [(sf, 38.5, .42, 16)] + [(c, 39.0 + .5 * i, .55 - .12 * i, 12) for i, c in enumerate(cards[:2])] + [([fg[0], fg[1], fg[2], fg[3]], 40.0, .40, 8), ([tr[0], tr[1], tr[2], (ys[-1] - tr[1] + 18) if ys else 300], 40.25, .55, 8)]
    for i, (b, t0, z, rad) in enumerate(P):
        g = spring(t - t0 + .08, 2.1, .55)
        if t < t0 - .08: continue
        zz = z * g + .012 * math.sin(t * 2 + i); c = ((b[0] + b[2] / 2 - 720) * U, (450 - b[1] - b[3] / 2) * U); L = M @ T(c[0], c[1], zz + .002)
        def d(L=L, b=b, zz=zz, c=c, rad=rad):
            r.panel(M @ T(c[0], c[1], .0006), (b[2] * U + .02, b[3] * U + .02), tex(r, k, True), ((b[0] - 5) / 1440, (b[1] + b[3] / 2) / 900, 2 / 1440, 2 / 900), rad * U)
            r.shadow(M @ T(c[0] + .02, c[1] - .10 * zz / .4, .001), (b[2] * U, b[3] * U), .03 + .13 * abs(zz), .04, .30, (.12, .05, .26)); r.panel(L @ T(0, 0, -.001), (b[2] * U + .012, b[3] * U + .012), radius=rad * U + .006, tint=tuple(CH_L * 1.0), edge=.004, edge_col=(.75, .7, .9)); r.panel(L, (b[2] * U, b[3] * U), tex(r, k, True), (b[0] / 1440, b[1] / 900, b[2] / 1440, b[3] / 900), rad * U, gloss=.5)
        st.add(L, d)
    st.flush(); label(r, T(0, 1.34), "Atlas Balanced", t, 38.35, 41.7, VI * 1.1); line(r, T(0, .98), "MORE CONTROL.", .30, t, 38.75, 41.7, col=INK, stagger=.022, dur=.7, out=.2); return dict(bloom=.06, grain=.006, vig=.10)
def vis(k): w, h = size(k); return (w, h * .478) if "-diag-" in k else (w, h)
def whole(r, L, k, full=False, **kw):
    """a floating panel; Diagnostics is framed on its two memory graphs (the other two only show how busy the build machine was)"""
    if "-diag-" in k:
        W, H = LAY[k]["size"]; q = 16; r.panel(L, ((W - 2 * q) * U, (H * .478 - q) * U), tex(r, k, full), (q / W, q / H, 1 - 2 * q / W, .478 - q / H), 10 * U, **kw)
    else: r.panel(L, size(k), tex(r, k, full), **kw)
ORB = [("premium-diag-dark", 1.15), ("premium-set-shortcuts-dark", 1.0), ("premium-set-appearance-dark", 1.0), ("premium-pop-ram-dark", 1.5), ("premium-preset-aurora-dark", .72), ("premium-set-toolbar-dark", 1.0), ("premium-pop-extensions-dark", 1.4), ("premium-preset-graphite-dark", .72)]
SPOT = [(2.02, .66, .40), (-2.06, .52, .35), (2.10, -.50, .05), (-1.92, -.52, .60), (1.75, 1.08, -1.2), (-2.35, .10, -.8), (2.75, .10, -.7), (-1.65, 1.10, -1.3)]
def premium(r, t):
    q = t - 42; r.lights(studio_dark(1.0, tilt=-.5 + .28 * q), (.03, .028, .045), (.006, .006, .01)); D = mix(3.0, 5.35, outE(q / 1.8, 4)) - .06 * max(0, q - 1); r.camera((1.3 - .72 * q, .50 - .1 * q, D), (0, -.10, 0), 34, roll=3 * math.exp(-q * 2) - .5, focus=D, aperture=.022); dark_bg(r, .5, .5, 1.8); st = Stack(r); ex = inE(seg(t, 45.6, 46.0), 3)
    M = T(0, .16, 0) @ R("y", 6 * math.sin(q * .7)) @ Sc(.92); st.add(M, lambda: window(r, M, "premium-win-newtab-dark", gloss=.8, shadow=.6, full=True, rim=tuple(VL * .9)))
    for i, (k, s) in enumerate(ORB):
        t0 = 42.25 + i * .25; g = spring(t - t0 + .08, 2.2, .6)
        if t < t0 - .08: continue
        x0, y0, z0 = SPOT[i]; o = .25 + .75 * g; x, y, z = x0 * o * (1 + .012 * q) + 1.1 * ex * np.sign(x0), .16 + (y0 - .16) * o + .02 * math.sin(t * 1.5 + i * 1.7), z0 - 1.9 * (1 - g); al = smooth((t - t0 + .08) / .14)
        L = T(x, y, z) @ R("y", -7.5 * x0 * g + 40 * np.sign(x0) * (1 - g)) @ Sc(.80 * s * cl(.5 + .5 * g)); w, h = vis(k)
        def d(L=L, k=k, w=w, h=h, al=al, z=z): r.shadow(L @ T(0, -.08, -.02), (w, h), .14, .05, .6 * al); r.shadow(L @ T(0, 0, -.03), (w * .96, h * .96), .10, .05, .30 * al, tuple(VI * 1.2)); whole(r, L, k, radius=10 * U, alpha=al, bright=mix(.75, 1.15, cl((z + 2) / 3))) if "preset" in k else whole(r, L, k, alpha=al, bright=mix(.75, 1.15, cl((z + 2) / 3)))
        st.add(L, d)
    st.flush(); label(r, T(0, -.90, 1.0), "Atlas Premium", t, 42.5, 45.6, VL * 1.3, .10); line(r, T(0, -1.26, 1.0), "YOUR WAY.", .36, t, 43.0, 45.6, stagger=.03, dur=.7, out=.2); return dict(bloom=.7, grain=.009, vig=.35)

# ------------------------------------------------------------------ 46-54  details
def tag(r, s, t, a, b, dark, x=-2.18, y=-.10): line(r, T(x, y, .2), s, .34, t, a, b, font=SEMI, track=-.02, col=WHITE if dark else INK, align=-1, stagger=.014, dur=.42, out=.12)
def flips(r, t):
    q = t - 46; B = [46.0, 46.5, 47.0, 47.5]; n = sum(snap(t, b, .30, .13) for b in B[1:]) + (1 - outE(q / .35, 5)) * -.4; dark = (int(round(n)) % 2) == 1; m = abs(((n + .5) % 1) - .5) * 2 if False else 0
    (r.lights(studio_dark(.9), (.03, .028, .045), (.006, .006, .01)), dark_bg(r, .5, .5, 1.5)) if dark else (r.lights(studio_light(1.0), (.55, .55, .6), (.3, .29, .36)), light_bg(r)); r.camera((.5 - .35 * q, .25, 5.0 - .22 * q), (0, .0, 0), 31, roll=1.5 - q, focus=4.9, aperture=.015); (dark_bg(r, .5, .5, 1.5) if dark else light_bg(r))
    a = n * 180; f = a % 360; back = 90 < f < 270; M = T(0, 0, .5 * abs(math.sin(math.radians(a)))) @ R("y", a - (180 if back else 0)); window(r, M, W_(FN, "dark" if back else "light"), gloss=.7, shadow=.4); return dict(bloom=.6 if dark else .08, grain=.008, vig=.3 if dark else .1)
def detail(r, t):
    D_ = [("media", 48.0, "Media", 1), ("extensions", 49.0, "Extensions", 0), ("bookmarks", 50.0, "Bookmarks", 1), ("privacy", 51.0, "Privacy", 0), ("memory", 52.0, "Memory", 1), ("themes", 53.0, "Themes", 0)]; i = max(j for j in range(6) if t >= D_[j][1]); n, t0, s, dk = D_[i]; q = t - t0; m = "dark" if dk else "light"
    r.lights(studio_dark(.95, tilt=.3 - .5 * q), (.03, .028, .045), (.006, .006, .01)) if dk else r.lights(studio_light(1.0), (.55, .55, .6), (.3, .29, .36)); sg = (-1) ** i; r.camera((-.6 + .5 * q, .12 * sg, 5.0 - .28 * q), (-.12, 0, 0), 31, roll=sg * (1.6 - 1.4 * q), focus=4.7, aperture=.018); (dark_bg(r, .66, .5, 1.6) if dk else light_bg(r, 1.0, .35 if i == 3 else 0)); u = outE((q + .10) / .62, 6); st = Stack(r); ex = inE(seg(q, .86, 1.0), 3)
    def card(k, sc, x=.95, y=0, z=0, ry=0, rx=0, dx=0, dy=0, dz=0, rot=0, de=0, rad=0, sh=.45):
        g = outE((q + .10 - de) / .62, 6); w, h = size(k); L = T(x + dx * (1 - g), y + dy * (1 - g) + 1.6 * ex * sg, z + dz * (1 - g)) @ R("y", ry + rot * (1 - g)) @ R("x", rx * (1 - g)) @ Sc(sc)
        st.add(L, lambda: (r.shadow(L @ T(0, -.06, -.02), (w * .9, h * .9), .12, .05, sh, (.05, .035, .1) if not dk else (0, 0, 0)), r.panel(L, (w, h), tex(r, k, True), radius=rad, gloss=0)))
    if n == "media":
        al = r.texture("album", Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../pages/assets/album.jpg"))); L = T(1.45 + .8 * (1 - u), .22, -1.0) @ R("y", -24 - 40 * (1 - u)) @ R("z", 4); st.add(L, lambda: r.panel(L, (2.5, 2.5), al, radius=.12, gloss=1.0, bright=.62, edge=.012, edge_col=tuple(VL)))
        k = "balanced-pop-media-dark"; card(k if k in LAY else "balanced-pop-ram-dark", 2.3, .80, -.12, .35, ry=-10, rot=70, dx=1.2, dz=.8)
    if n == "extensions": card("balanced-pop-extensions-light", 2.5, 1.0, 0, .1, ry=-12, rx=-80, dy=-1.6)
    if n == "bookmarks": card("balanced-pop-bookmarks-dark", 2.0, .95, 0, .1, ry=-14, rot=-80, dx=1.5) if "balanced-pop-bookmarks-dark" in LAY else card("balanced-lib-bookmarks-dark", 1.22, .98, 0, 0, ry=-14, rot=-80, dx=1.5)
    if n == "privacy": card("balanced-set-privacy-light", 1.22, .98, 0, 0, ry=-12, rx=80, dy=1.6)
    if n == "memory": card("balanced-pop-ram-dark", 2.7, 1.0, 0, .1, ry=-12, rot=90, dz=1.5)
    if n == "themes":
        for j, p in enumerate(("atlas", "aurora", "midnight", "sunset", "sage", "graphite")):
            tj = C.PRESETS[j]; g = outE((t - tj + .08) / .5, 6)
            if t < tj - .08: continue
            k = f"balanced-preset-{p}-" + ("light" if j in (0, 3, 4) else "dark"); cx, cy = .02 + 1.40 * (j % 2), .89 * (1 - j // 2); L = T(cx + .9 * (1 - g), cy - .5 * (1 - g), .10 - .9 * (1 - g)) @ R("y", -13 - 60 * (1 - g)) @ Sc(.405); st.add(L, lambda L=L, k=k: window(r, L, k, gloss=.5, shadow=.4, full="s" if r.W < 1000 else False), -j * .01)
    st.flush(); tag(r, s, t, t0 + .02, t0 + .82, dk); return dict(bloom=.6 if dk else .08, grain=.008, vig=.3 if dk else .1)

# ------------------------------------------------------------------ 54-64  everything at once, gathered into the compass
_g = np.random.default_rng(21); NW = 30; _names = [FN, OR, AX, SP, AL, ST, "newtab", "rail", "toptabs"]
CLOUD = []
for _i in range(NW): _a = _i * 137.508 + _g.uniform(-12, 12); _rad = 1.75 + 1.5 * _g.random(); CLOUD.append(dict(a=_a, x=_rad * 1.45 * math.cos(math.radians(_a)), y=_rad * .82 * math.sin(math.radians(_a)), z=-_i * .92 - 1.5, ry=_g.uniform(-22, 22), rx=_g.uniform(-12, 12), s=_g.uniform(.62, .95), n=_names[_i % 9], e=("balanced", "premium", "minimal")[_i % 3]))
def compass_slots():
    S_ = [];
    for i in range(20): a = math.radians(i * 18); S_.append((1.62 * math.sin(a), 1.62 * math.cos(a), 0, -math.degrees(a)))
    h = math.radians(mark.HEADING)
    for i, d in enumerate((-1.0, -.74, -.40, .02, .44, .78, 1.04)): S_.append((-math.sin(h) * d * 1.0, math.cos(h) * d * 1.0, .05, mark.HEADING))
    return S_
SLOTS = compass_slots(); SPD = 4.1
def climax(r, t):
    Cx = C.CLIMAX; q = t - 54; dk = snap(t, Cx["flip"], .30, .14); dark = dk > .5; gat = lambda i: inout(seg(t, Cx["gather"] - .1 + .018 * i, Cx["gather"] + 1.35 + .018 * i), 2.6); col = inE(seg(t, 63.0, 63.75), 4)
    tr = SPD * min(q, 6) + 7 * (1 - math.exp(-q * 2.6)) + (1.0 * (SPD / 2.9) * (1 - math.exp(-(t - 60) * 2.9)) if t > 60 else 0); hang = t - 62
    def bgx(): dark_bg(r, .5, .5, 1.6 + 1.6 * smooth(seg(t, 60, 62)) * (1 - col)) if dark else light_bg(r, 1.0, .5)
    r.lights(studio_dark(1.1, tilt=.2 * math.sin(q)), (.03, .028, .045), (.006, .006, .01)) if dark else r.lights(studio_light(1.0), (.55, .55, .6), (.3, .29, .36)); gg = smoother(seg(t, 60, 62)); r.camera((.35 * math.sin(q * .9) * (1 - gg) + .5 * gg * math.sin(hang * .5), .2 * math.sin(q * .7) * (1 - gg), 5.2 + 1.35 * gg - .35 * seg(t, 62, 63)), (0, 0, 0), 34, roll=4 * math.sin(q * .55) * (1 - gg), focus=5.2 + 1.35 * gg - .35 * seg(t, 62, 63), aperture=.028 * (1 - .6 * gg)); bgx(); st = Stack(r); rot = 10 * gg * max(0, t - 61.0) * .8 + 160 * col
    for i, c in enumerate(CLOUD):
        z = c["z"] + tr; span = NW * .92
        while z > 5.0 and t < 60.0: z -= span
        if t >= 60.0:
            zz = c["z"] + SPD * 6 + 7
            while zz > 5.0: zz -= span
            z = zz + (tr - SPD * 6 - 7)
        g = gat(i) if i < len(SLOTS) else 0; fade = smooth((4.6 - z) / 1.0) * smooth((z + 24) / mix(12, 6, dk)); fade = mix(fade, 1, g) if i < len(SLOTS) else fade * (1 - smooth(seg(t, 60, 60.7)))
        if fade <= .01: continue
        clr = 1.0; pos = np.array([c["x"] * (1 + .10 * clr), c["y"] * (1 + .42 * clr) + .28 * clr * np.sign(c["y"]), z]); ry, rx, rz, s = c["ry"], c["rx"], 0, c["s"]
        if g > 0:
            sl = SLOTS[i]; a = math.radians(-rot); X, Y = sl[0] * math.cos(a) - sl[1] * math.sin(a), sl[0] * math.sin(a) + sl[1] * math.cos(a); tgt = np.array([X, Y, sl[2]]) * (1 - col); mid = np.array([0, 0, 1.2 * math.sin(math.pi * g)]); pos = pos * (1 - g) + tgt * g + mid; ry, rx = ry * (1 - g) + 360 * 0, rx * (1 - g); rz = (sl[3] - rot) * g; s = mix(s, (.170 if i < 20 else (.095, .150, .205, .245, .205, .150, .095)[i - 20]) * (1 - .97 * col), g)
        fl = snap(t - .012 * (i % 7), Cx["flip"], .34, .14); m = "dark" if fl > .5 else "light"; k = f"{c['e']}-win-{c['n']}-{m}"; k = k if k in LAY else W_(FN, m); M = T(*pos) @ R("z", rz) @ R("y", ry + 180 * (fl if fl <= .5 else fl - 1)) @ R("x", rx) @ Sc(s)
        st.add(M, lambda M=M, k=k, f=fade, g=g: window(r, M, k, alpha=f, shadow=.35 * (1 - g), gloss=.7, full="s", rim=tuple(VL * mix(.6, 1.6, g)) if dark else None, edge=mix(.006, .03, g)))
    hz = lambda y, w, h, a, b, c: st.add(T(0, y, .98), lambda: r.shadow(T(0, y, .98), (w, h), .30, .1, .80 * smooth(seg(t, a, a + .5)) * (1 - smooth(seg(t, b, b + .4))), c), 2.4)
    if t < 57.95: hz(.05, 3.5, .62, Cx["one"] - .2, 57.45, (.90, .89, .935)); hz(.05, 3.2, .30, Cx["one"] - .2, 57.45, (.90, .89, .935)); M = T(0, -.13, 1.0); text(st, r, M, "ONE BROWSER.", .54, t, Cx["one"], 57.5, col=INK, stagger=.022, dur=.7, bias=2.5)
    else:
        hz(-.02, 2.9, 1.0, Cx["world"] - .15, 60.3, (.010, .008, .018)); hz(-.02, 2.5, .8, Cx["world"] - .15, 60.3, (.010, .008, .018)); text(st, r, T(0, .10, 1.0), "YOUR ENTIRE", .56, t, Cx["world"], 60.35, stagger=.02, dur=.6, bias=2.5); text(st, r, T(0, -.50, 1.0), "WORLD.", .56, t, Cx["world"] + .25, 60.35, stagger=.02, dur=.6, bias=2.5)
    st.flush(); fl = math.exp(-q * 9) * .8; return dict(bloom=mix(.08, .8, dk), grain=.008, vig=mix(.1, .35, dk), flash=(fl, fl, fl) if t < 56 else tuple(VL * .04 * inE(seg(t, 63.3, 63.75), 3) * (1 - seg(t, 63.75, 63.8))), fade=1 - seg(t, 63.72, 63.8))

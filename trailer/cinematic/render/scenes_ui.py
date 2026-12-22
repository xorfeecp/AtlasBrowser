"""The product scenes, 10 s to 64 s: one idea per shot, on white."""
from ui import *; import cues as C
FN, OR, AX, SP, AL, ST = "fieldnotes", "orbit", "axiom", "specimen", "almanac", "stillwave"
W_ = lambda n, m="dark", e="balanced": f"{e}-win-{n}-{m}"
def text(st, r, M, s, em, t, a, b=1e9, col=WHITE, bias=0.0, **k): st.add(M, lambda: line(r, M, s, em, t, a, b, col=np.asarray(col), **k), bias)

# ------------------------------------------------------------------ 10-18  the browser builds itself
def assemble(r, t):
    A = C.ASSEMBLE; k = W_(FN, "light"); done = spring(t - A["done"], 3.4, .62) if t > A["done"] else 0; z = lambda v: v * (1 - done)
    r.lights(studio_light(1.0), (.55, .55, .6), (.30, .29, .36))
    e, a, f, ro = cam(t, [(10.0, (-2.6, -1.5, 3.0), (-.1, .05, 0), 36, -24), (11.0, (-2.3, -.45, 3.0), (-.35, .1, 0), 33, -8), (12.0, (-2.35, .35, 2.5), (-.95, .20, .1), 32, -3), (13.0, (-.6, 1.25, 2.6), (-.35, .42, .1), 33, 5), (14.0, (.55, .45, 4.6), (0, .05, 0), 32, 0), (15.0, (.65, .12, 5.35), (0, .27, 0), 31, 0), (16.2, (-.3, .25, 5.5), (0, .27, 0), 31, 0), (17.3, (-.2, .3, 5.0), (-.1, .1, 0), 31, 3), (18.02, (.33, -.62, .16), (.33, -.62, 0), 31, 14)])
    r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(a - e)) * .98, aperture=mix(.030, .010, seg(t, 13.5, 15))); white(r)
    M = T(0, -.13 * inout(seg(t, 14, 15)) * (1 - inout(seg(t, 16.6, 17.4)))) @ R("y", 7 * math.sin((t - 14) * .9) * seg(t, 14, 15) * (1 - seg(t, 15.8, 16.2)) + 360 * inout(seg(t, 16.0, 17.35), 3.4)) @ R("x", 10 * math.sin(math.pi * inout(seg(t, 16.0, 17.35), 3.4))); st = Stack(r)
    title = lambda: line(r, T(0, 1.10, -.05), "INTRODUCING ATLAS.", .40, t, A["title"], 15.95, col=INK, stagger=.016, dur=.7, out=.22)
    title()
    if t >= A["done"] + .55: window(r, M, k, shadow=.34, full=t > 17.2, gloss=.35, sig=.2); return post()
    # plate
    u = outE((t - A["plate"]) / .95, 6); P = M @ T(0, 0, -2.4 * (1 - u)) @ R("x", 78 * (1 - u)) @ R("z", -10 * (1 - u)); r.shadow(P @ T(0, -.16, -.25), (3.1, 1.9), .24, .06, .34 * u, SHD); r.panel(P, (3.2, 2.0), radius=R0, tint=tuple(CH_L), gloss=.6, rough=.2, edge=.008, edge_col=(.6, .58, .7))
    def fly(rect, t0, dz, rx=0, ry=0, dx=0, dy=0, d=.62, rad=4 * U, zz=.05, sh=.30, sc=0, rad4=None, k_=5.5):
        if t < t0 - .30: return
        u = outE((t - t0 + .26) / d, k_); q = 1 - u; x, y, w, h = rect; c = ((x + w / 2 - 720) * U, (450 - y - h / 2) * U); L = M @ T(c[0] + dx * q, c[1] + dy * q, z(zz) + .002 + dz * q) @ R("x", rx * q) @ R("y", ry * q)
        if sc: g = mix(sc, 1, spring(t - t0 + .10, 3.4, .5)); L = L @ Sc(max(g, .001), max(g, .001), 1)
        def dr():
            hgt = z(zz) + abs(dz * q); r.shadow(M @ T(c[0] + dx * q - .02, c[1] + dy * q - .05 * min(1, hgt * 5) - .012, .001), (w * U, h * U), .02 + .10 * min(hgt, 1.2), min(rad + .01, .05), sh * min(1, hgt * 9) * math.exp(-hgt * 1.1), SHD)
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
    st.flush(); return post()

# ------------------------------------------------------------------ 18-26  spaces, tabs, split view, layouts
WL = lambda n, e="balanced": f"{e}-win-{n}-light"
def lit(r, tilt=0.0): r.lights(studio_light(1.0), (.55, .55, .6), (.30, .29, .36))
def spaces(r, t):
    """an endless zoom: through the O of WORKSPACE into one space, and through its page into the next, a quarter turn each time"""
    lit(r); r.camera((0, 0, 4.6), (0, 0, 0), 32, focus=4.6); white(r); v = r.asp < 1; em = .465 if not v else .208; wins = [FN, OR, AX]; fit = 1.10 if not v else .455
    if not v: s = "YOUR WORKSPACE."; xs, W = r.layout(SEMI, s, -.03); ii = 6; xO, yO = (-W / 2 + xs[ii] + .39) * em, 0.0
    else: s = "WORKSPACE."; xs, W = r.layout(SEMI, s, -.03); ii = 1; xO, yO = (-W / 2 + xs[ii] + .39) * em, -.10
    pg = part(WL(FN), name="ContentFrame"); pc = ((pg[0] + pg[2] / 2 - 720) * U, (450 - pg[1] - pg[3] / 2) * U); so = .44 * em / 3.2
    turn = [90, -90, 90]; A1 = T(xO, yO, .002) @ R("z", turn[0]) @ Sc(so / fit, so / fit, 1); A2 = lambda i: T(pc[0], pc[1], .002) @ R("z", turn[i]) @ Sc(.20, .20, 1)
    B = C.SPACES[1:]; us = [seg(t, b - .13, b + .20) for b in B]; j = sum(t >= b - .13 for b in B); links = [T(0, 0, 0) @ A1 @ Sc(fit), A2(1), A2(2)]
    def G(i, u):
        """similarity that undoes link i as u goes 0 -> 1, turning and zooming about its fixed point"""
        L = links[i] if i else A1; k = np.linalg.norm(L[:2, 0]); th = math.degrees(math.atan2(L[1, 0], L[0, 0])); c = L[:2, 3]; S2 = L[:2, :2]; p = np.linalg.solve(np.eye(2) - S2, c); return T(p[0], p[1]) @ R("z", -th * u) @ Sc(k ** -u, k ** -u, 1) @ T(-p[0], -p[1])
    e = inout(us[j - 1], 2.6) if j else 0; drift = 1 + .05 * ((t - (B[j - 1] if j else 18)))
    def word(M):
        for i_, ch in enumerate(s):
            u = outE((t - 17.98 - .010 * abs(i_ - ii)) / .30, 7)
            if u > 0: r.glyph_quad(M @ T((-W / 2 + xs[i_]) * em, yO - .36 * em, .4 * (1 - u)), SEMI, ch, em, tuple(INK), smooth(u * 2))
        if v: xs2, W2 = r.layout(SEMI, "YOUR", -.03); [r.glyph_quad(M @ T((-W2 / 2 + xs2[i_]) * em, .20 - .36 * em, 0), SEMI, ch, em, tuple(INK), smooth(outE((t - 17.98) / .3, 7) * 2)) for i_, ch in enumerate("YOUR")]
    def win(M, i, u): window(r, M, WL(wins[i]), shadow=.30 * u, full=True, gloss=.2, alpha=smooth(u / .18), sig=.2)
    D_ = Sc(drift, drift, 1)
    if j == 0: word(D_)
    else:
        base = G(j - 1, e); i = j - 1
        if e < .999: word(D_ @ base) if i == 0 else win(D_ @ T(0, 0, 0) @ base @ Sc(1), i - 1, 1) if False else (win(D_ @ (Sc(fit) @ base), i - 1, 1) if i else None)
        if i == 0: win(D_ @ base @ A1 @ Sc(fit), 0, e)
        else: win(D_ @ Sc(fit) @ base @ links[i], i, e)
    return post(ca=.006 * math.sin(math.pi * e) if j else 0)
def tabs(r, t):
    """the open pages sit on a drum that turns one page per beat"""
    lit(r); v = r.asp < 1; q = t - 20; seq = [FN, AL, ST, OR, SP, AX, ST, FN]; B = C.TABS; n = sum(snap(t, b, .22, .10) for b in B); pg = part(WL(FN), name="ContentFrame"); w, h = pg[2] * U, pg[3] * U; Rr = h * 1.05 / 2 / math.tan(math.radians(22.5)); en = 1 - outE(q / .7, 6)
    e, a, f, ro = cam(t, [(20.0, (-3.9, 2.2, 2.4), (0, .15, -.6), 38, -16), (20.9, (-2.9, .9, 4.3), (0, .02, -.4), 34, -6), (21.7, (-.6, .15, 4.7), (0, 0, 0), 32, -1), (22.05, (-.1, .02, 4.4), (0, 0, 0), 32, 0)])
    if v: e = e * np.array([.8, 1, 1.75])
    r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(e - np.array([0, 0, 0]))), aperture=.03 * (1 - seg(t, 21.3, 21.9))); white(r); st = Stack(r); B0 = T(0, 0, -Rr) @ R("x", n * 45 - 25 * en)
    off = part(WL(FN), name="ContentFrame"); ox = (off[0] + off[2] / 2 - 720) * U; oy = (450 - off[1] - off[3] / 2) * U; dock = inout(seg(t, 21.72, 22.0), 2.6)
    for i in range(8):
        L = T(ox * dock, oy * dock, 0) @ B0 @ R("x", -45 * i) @ T(0, 0, Rr); nz = L[:3, 2]; vis = float(np.dot(nz, norm(r.eye - L[:3, 3])))
        al = 1 if i == 7 else 1 - smooth(seg(t, 21.70, 21.88))
        if vis < .02 or al <= 0: continue
        k = WL(seq[i]); st.add(L, lambda L=L, k=k, vis=vis, al=al: r.panel(L, (w, h), tex(r, k, True), (pg[0] / 1440, pg[1] / 900, pg[2] / 1440, pg[3] / 900), 12 * U, al, gloss=.3, bright=mix(.80, 1.0, smooth(vis * 1.4)), edge=.006, edge_col=(.6, .58, .7)))
    
    if dock > 0: M = Sc(mix(1.35, 1, dock)); window(r, T(0, 0, -.004) @ M, WL(FN), alpha=smooth(dock * 1.5), shadow=.3, sig=.2, full=True)
    st.flush(); return post()
def split(r, t):
    """the window is cut in two, then in four; the pieces fly apart and spring back"""
    lit(r); v = r.asp < 1; q = t - 22; a2, a4 = "balanced-split2-light", "balanced-split4-light"; o = WL(FN); ex = seg(t, 23.72, 24.0)
    e, a, f, ro = cam(t, [(22.0, (-.1, .02, 4.4), (0, 0, 0), 32, 0), (22.45, (1.5, .5, 4.3), (.1, .02, 0), 32, 6), (22.95, (.5, .1, 4.4), (.1, 0, 0), 32, 0), (23.4, (-1.5, .7, 4.5), (.05, 0, 0), 32, -7), (24.03, (-.2, .1, 4.5), (0, 0, 0), 32, 0)])
    if v: e = e * np.array([1, 1, 1.9])
    r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(a - e)), aperture=.014); white(r); M = np.eye(4); st = Stack(r); p2, p4, f0 = _panes(a2), _panes(a4), part(a2, name="ContentFrame"); cen = lambda b: ((b[0] + b[2] / 2 - 720) * U, (450 - b[1] - b[3] / 2) * U)
    kick = lambda x: 0 if x < 0 else outE(x / .10, 4) * math.exp(-max(0, x - .06) * 7.5) * math.cos(max(0, x - .06) * 6.5) * 1.15
    four = t >= 23.0; k_ = a4 if four else a2; ps = p4 if four else p2; cut = kick(t - (23.0 if four else 22.0)); u0 = t >= 22.0
    window(r, M, k_, gloss=.2, shadow=.34, sig=.2, full=True); r.panel(M @ T((f0[0] + f0[2] / 2 - 720) * U, (450 - f0[1] - f0[3] / 2) * U, .001), (f0[2] * U + .004, f0[3] * U + .004), radius=10 * U, tint=tuple(CH_L))
    for i, b in enumerate(ps):
        sx, sy = (1 if i % 2 else -1), (0 if not four else 1 if i < 2 else -1); c = cen(b); g = cut; L = M @ T(c[0] + sx * .46 * g, c[1] + sy * .36 * g, .003 + abs(g) * (.55 + .12 * i)) @ R("y", sx * 34 * g) @ R("x", -sy * 26 * g) @ R("z", (-4 * sx * (sy or 1)) * g)
        def d(L=L, b=b, g=g, c=c): r.shadow(M @ T(c[0] + sx * .4 * g, c[1] - .08 * abs(g) + sy * .3 * g, .002), (b[2] * U, b[3] * U), .03 + .14 * abs(g), .03, .30 * min(1, abs(g) * 6), SHD); r.panel(L, (b[2] * U, b[3] * U), tex(r, k_, True), (b[0] / 1440, b[1] / 900, b[2] / 1440, b[3] / 900), 10 * U, gloss=.3, edge=.005, edge_col=(.65, .62, .75))
        st.add(L, d)
    st.flush()
    for t0, hor in ((22.0, 0), (23.0, 1)):                                   # the violet blade
        x = t - t0
        if -.10 < x < .14: l = outE((x + .10) / .12, 4); s_ = inE(seg(x, .0, .14), 2); c = cen(f0); Ln = (f0[2] * U * 1.5, .014) if hor else (.014, f0[3] * U * 1.5); r.panel(M @ T(c[0] + (Ln[0] * (l - 1) / 2 + Ln[0] * s_ / 2 if hor else 0), c[1] + (0 if hor else Ln[1] * (1 - l) / 2 - Ln[1] * s_ / 2), .75), (Ln[0] * max(.001, l - s_) if hor else Ln[0], Ln[1] if hor else Ln[1] * max(.001, l - s_)), radius=.006, tint=tuple(VI))
    return post(ca=.006 * abs(cut))
def _panes(k):
    b = [x[3] for x in LAY[k]["parts"] if x[0] == "BrowserTab"]; return sorted([[x[0], x[1] - 28, x[2], x[3] + 28] for x in b], key=lambda c: (c[1], c[0])) or None
def layouts(r, t):
    """four layouts on the four sides of one block"""
    lit(r); v = r.asp < 1; q = t - 24; F = [WL(FN), WL("rail"), WL("toptabs"), WL("hidden")]; n = sum(snap(t, b, .34, .13) for b in C.LAYOUTS[1:]); en = outE(q / .6, 6); ex = inE(seg(t, 25.72, 26.0), 4); D = mix(4.4, 5.0, en) - .10 * q
    r.camera((-.9 + .5 * q, .42, D), (-.06, 0, 0), 32, focus=D - 1, aperture=.015, roll=3 - 2.0 * q - 20 * ex); white(r); st = Stack(r); h = 1.0
    B = T(1.04 + 3.4 * ex, 0, -h + .07) @ R("y", -17 - 60 * ex) @ R("x", n * 90 - 90 * (1 - en)); r.shadow(T(1.0 + 3.4 * ex, -.35, -2.4), (3.3, 2.0), .4, .2, .30 * en, SHD)
    for i in range(4):
        L = B @ Sc(.88) @ R("x", -90 * i) @ T(0, 0, h); vis = float(np.dot(L[:3, 2], norm(r.eye - L[:3, 3])))
        if vis > .02: st.add(L, lambda L=L, i=i, vis=vis: quad(r, L, F[i], None, 0, R0, 1, mix(.72, 1.0, smooth(vis * 1.3)), .3, .2, .006, (.6, .58, .7), False))
    st.flush()
    for j, (s, a) in enumerate((("YOUR", 24.02), ("RULES.", 24.22))): line(r, T(-2.20 - 2.5 * ex, .08 - .46 * j, .30) @ R("y", 8), s, .43, t, a, 25.9, align=-1, stagger=.016, dur=.45, out=.16, col=INK, track=-.03)
    return post()

# ------------------------------------------------------------------ 26-34  one shortcut
CAP = .92
def build(r): mark.slab(r, "cap", CAP, CAP, .15, .34, .05); mark.slab(r, "capw", 1.52, CAP, .15, .34, .05)
PS = 2.25                                                              # palettes are shown this much larger than life
def pal_key(i, t):
    n, s, t0 = C.QUERIES[i]; c = min(len(s), max(0, int((t - t0) / C.CHAR) + 1)) if t >= t0 else 0
    return f"balanced-{n}-" + ("end" if t > t0 + len(s) * C.CHAR + .16 else f"{c:02d}") + "-light"
def pal_i(t): return max(j for j in range(4) if t >= C.QUERIES[j][2] - .16) if t >= C.QUERIES[0][2] - .16 else 0
def palette_panel(r, M, k, alpha=1.0, gloss=.6, bright=1.0, full=True, shadow=.34):
    """anchored at the top edge, so the list grows downwards as it does in the app"""
    w, h = size(k); L = M @ T(0, -h / 2 * PS + .62 * PS * .92, 0) @ Sc(PS, PS, 1); mg = 26 * U
    if shadow: r.shadow(L @ T(0, -.05, -.03), (w - 2 * mg, h - 2 * mg), .10, .05, shadow * alpha, SHD)
    r.panel(L, (w, h), tex(r, k, full), alpha=alpha, bright=bright)
def palette_size(k): w, h = size(k); mg = 26 * U; return (w - 2 * mg) * PS, (h - 2 * mg) * PS, T(0, -h / 2 * PS + .62 * PS * .92, 0)
KP = 1.0; KEYS_ = [(c, w) for c in range(-9, 10) for w in range(-6, 9)]
def keyfield(r, t, B, gone, lead=0.0):
    """a white keyboard to the horizon; every press sends a wave through it"""
    K = C.KEYS; pr = lambda t0: smooth((t - t0 + .05) / .07) * (1 - spring(t - K["up"], 4, .5) if t > K["up"] else 1); eye = r.eye
    def z_(x, y):
        o = 0
        for t0, sx in ((K["ctrl"], -.72), (K["k"], .60)):
            d = math.hypot(x - sx, y); s = t - t0 - d * .085
            if s > 0: o += .42 * math.exp(-s * 5.2) * math.sin(s * 17) * math.exp(-d * .10) * min(1, d * .9)
        return o
    Q = []
    for (c, w) in KEYS_:
        if w == 0 and c in (-1, 0): x, y, key = -.72, 0, "capw"
        elif w == 0: x, y, key = (.60 + (c - 1) * KP if c > 0 else -2.0 + (c + 2) * KP), 0, "cap"
        else: x, y, key = c * KP + .5 * (w % 2) - .4, w * KP, "cap"
        if w == 0 and c == 0: continue
        Q.append((x, y, key, c, w))
    for x, y, key, c, w in sorted(Q, key=lambda k: -k[1]):
        me = "ctrl" if key == "capw" else "k" if w == 0 and c == 1 else None; isk = me == "k"
        if isk and gone > 0: continue
        d = pr(K[me]) if me else 0; dist = math.hypot(x - .6, y); go = inE(cl(gone * 1.5 - dist * .035), 2.5) if gone else 0; z = (z_(x, y) if not me else .5 * z_(x, y)) - .20 * d - 9 * go
        L = B @ T(x, y, z) @ R("x", 60 * go * (1 if (c + w) % 2 else -1)) @ R("y", 40 * go * (1 if c % 2 else -1)); fog = max(smooth((y - .7) / 3.6), smooth((abs(x) - 4.2) / 4))
        if fog > .985 or go > .98: continue
        col = mixv((.80, .80, .84), VI * 1.05, cl(d) if me else 0); r.draw(key, L, base=col, metal=0, rough=.5, coat=.35, emis=mixv(tuple(np.asarray(col) * .28), (.925, .925, .94), fog), occ=mix(1.0, .82, cl(-z * 2)) * (1 - fog))
        if me and go < .4: wd = 1.52 if not isk else CAP; plain(r, L @ T(-wd / 2 + .15 if not isk else -.135, -.10 if isk else -.28, .175), "Ctrl" if not isk else "K", .25 if not isk else .42, SEMI, col=mixv(INK, WHITE, cl(d)), align=-1)
def keys(r, t):
    v = r.asp < 1; q = t - 26; K = C.KEYS; go = inout(seg(t, 27.0, 27.62), 2.6); r.lights(studio_light(.9), (.62, .62, .66), (.36, .35, .42))
    path = [(26.0, (-1.7, -1.5, 2.2), (-.35, -.05, 0), 36, -16), (26.35, (-.1, -1.5, 3.7), (.0, .30, 0), 34, 3), (26.95, (.15, -1.4, 4.9), (.0, .52, 0), 33, 1), (27.55, (0, -.05, 4.8), (0, 0, 0), 32, 0), (28.0, (0, 0, 4.7), (0, 0, 0), 32, 0)]
    if v: path = [(26.0, (-1.3, -1.7, 3.8), (-.2, .1, 0), 36, -12), (26.35, (-.25, -1.9, 6.4), (-.22, .5, 0), 34, 3), (26.95, (-.2, -1.9, 8.0), (-.22, .8, 0), 33, 1), (27.55, (0, -.05, 9.2), (0, 0, 0), 32, 0), (28.0, (0, 0, 9.2), (0, 0, 0), 32, 0)]
    e, a, f, ro = cam(t, path); hit = .05 * (math.exp(-max(0, t - K["k"]) * 9) * math.sin((t - K["k"]) * 60) if t > K["k"] else 0); r.camera(e + np.array([0, 0, hit]), a, f, roll=ro, focus=float(np.linalg.norm(a - e)), aperture=.03 * (1 - go)); white(r); B = T(0, -.15, -.3) @ R("x", -24)
    r.ctx.enable(r.ctx.DEPTH_TEST) if False else None
    if t < 27.75: keyfield(r, t, B, seg(t, 26.98, 27.6))
    if not v and t < 27.6:
        fd = float(np.linalg.norm(a - e)); line(r, hud(r, 0, .168 * fd, fd), "ONE SHORTCUT.", .104 * fd, t, 26.38, 27.12, stagger=.012, dur=.45, out=.16, col=INK, track=-.03)
    if v:
        fd = float(np.linalg.norm(a - e)); [line(r, hud(r, 0, (.222 - .064 * i) * fd, fd), s, .056 * fd, t, 26.36 + .08 * i, 27.12, stagger=.012, dur=.45, out=.16, col=INK, track=-.03) for i, s in enumerate(("ONE", "SHORTCUT."))]
    if go > 0:      # the key turns into the palette
        k0 = pal_key(0, t); w1, h1, P1 = palette_size(k0); g = go; sz = (mix(CAP, w1, g), mix(CAP, h1, g)); p0 = B @ T(.60, 0, .17)
        L = T(*mixv(p0[:3, 3], P1[:3, 3], g)) @ T(0, .25 * math.sin(math.pi * g), .7 * math.sin(math.pi * g)) @ R("x", -26 * (1 - g)) @ R("y", 360 * g); fa = smooth(seg(t, 27.40, 27.60)); back = float(np.dot(L[:3, 2], r.eye - L[:3, 3])) < 0
        r.shadow(L @ T(0, -.05, -.03), sz, .16, .1, .34, SHD); r.panel(L, sz, radius=mix(.15, 12 * U * PS, g), tint=mixv(VI * 1.05, (1, 1, 1), smooth(seg(t, 27.1, 27.45))), gloss=.4)
        if not back: plain(r, L @ T(-.135, -.10, .002), "K", .42, SEMI, col=WHITE, align=-1, alpha=1 - smooth(seg(t, 27.1, 27.28)))
        if fa > 0: palette_panel(r, L @ np.linalg.inv(P1), k0, alpha=fa, shadow=0)
    return post(ca=.010 * pulse(t, K["k"], .3))
def palette(r, t):
    """the camera reads along with the caret, then steps back for the results"""
    v = r.asp < 1; tf = math.floor(t * 60 + 1e-4) / 60; i = pal_i(tf); fl = snap(t, C.QUERIES[i][2], .28, .17) if i else 1; lit(r)
    def ease_(f, w):
        """moving average over a fixed time grid: the camera glides although letters and list sizes jump"""
        m0, m1 = math.ceil((t - w) / .02), math.floor((t + w) / .02); g = [(m * .02, 1 - abs(m * .02 - t) / w) for m in range(m0, m1 + 1)]; return sum(k * np.asarray(f(x), float) for x, k in g) / sum(k for _, k in g)
    def typing(x):
        j = pal_i(x); s, t0 = C.QUERIES[j][1], C.QUERIES[j][2]; on = float(t0 - .05 < x < t0 + len(s) * C.CHAR + .02); return on, on * cl((x - t0) / C.CHAR + 1, 0, len(s)), on * (1 if j % 2 == 0 else -1)
    hs = float(ease_(lambda x: size(pal_key(pal_i(x), x))[1], .42)); cy = (.62 * PS * .92 - hs / 2 * PS) * smooth(seg(t, 27.7, 28.0)); zm = mix(1.0, mix(.74, 1.02, cl((hs - .44) / .75)), smooth(seg(t, 27.7, 28.1)))
    n0, c0, d0 = ease_(typing, .30); cx, side = (c0 / n0, d0 / n0) if n0 > 1e-6 else (0, 0); near = smooth(n0) * smooth(seg(t, 27.8, 28.2)); sw = .5 * math.sin((t - 27.7) * 1.25)
    w1, h1, P1 = palette_size(pal_key(i, tf)); fh = size(pal_key(i, tf))[1]; ky = P1[1, 3] + fh / 2 * PS - 60 * U * PS; at = np.array([mix(0, (46 + cx * 7.1 * .62 + 34 - 304) * U * PS, near), mix(cy, ky, near), 0]); D = (4.75 * zm if not v else 9.2) * mix(1, .30 if not v else .33, near)
    e = at + np.array([sw * D * mix(.22, .50, near) * mix(1, side, near), D * .10 * near, D * mix(1, .88, near)]); r.camera(e, at, 32, roll=-6 * sw * near * side, focus=at + np.array([.0, 0, 0]), aperture=.012 + .022 * near); white(r)
    if fl < .5: palette_panel(r, T(0, 0, -.8 * math.sin(math.pi * fl)) @ R("x", -180 * fl), pal_key(i - 1, C.QUERIES[i][2] - .18))
    else: palette_panel(r, T(0, 0, -.8 * math.sin(math.pi * fl)) @ R("x", 180 * (1 - fl)), pal_key(i, tf))
    return post()
def endless(r, t):
    """the words echo away into depth and snap shut again"""
    v = r.asp < 1; q = t - 33; lit(r); op = outE(seg(t, 33.05, 33.5), 5) * (1 - inout(seg(t, 33.62, 33.98), 2.6)); r.camera((2.0 * math.sin(q * 2.6 - .5) * op, 1.5 * math.cos(q * 3.0) * op, (4.6 if not v else 7.4) - .3 * q), (0, 0, -.8 * op), 34, roll=8 * math.sin(q * 3.1) * op, focus=4.6 if not v else 7.4, aperture=.008); white(r)
    N = 22; em = .60 if not v else .50; z = lambda i: -i * .42 * op
    for i in range(N - 1, -1, -1):
        if i and op < .02: continue
        u = i / N; col = INK if i == 0 else mixv(VI, (.90, .89, .95), smooth(u * 1.15)); al = 1.0 if i == 0 else 1 - smooth((u - .5) * 2)
        for s, y in (("ENDLESS", .07), ("POSSIBILITIES.", -.56 * em / .60 - .02)):
            if i == 0: line(r, T(0, y, 0), s, em, t, 32.97 if y > 0 else 33.03, 1e9, stagger=.010, dur=.34, col=INK, track=-.03)
            else: xs, W = r.layout(SEMI, s, -.03); [r.glyph_quad(T((-W / 2 + xs[j]) * em, y, z(i)), SEMI, c, em, tuple(col), al * smooth(op * 3)) for j, c in enumerate(s)]
    return post()

# ------------------------------------------------------------------ 34-46  three modes
def label(r, M, s, t, a, b, em=.125): line(r, M, s, em, t, a, b, font=SEMI, track=.0, col=VI, stagger=.010, dur=.5, out=.2)
def minimal(r, t):
    q = t - 34; r.lights(studio_light(.9), (.6, .6, .64), (.4, .39, .45)); w = outE(q / 1.4, 5); D = 6.9 - .24 * q - 2.2 * (1 - w); r.camera((.22 * math.sin(q * .4 - .8), .05, D), (0, .16, 0), 30, focus=D, aperture=.008); white(r)
    M = T(0, -.30 - .1 * (1 - w)) @ R("x", 30 * (1 - w)); a, b = "minimal-win-fieldnotes-light", "minimal-win-hidden-light"; u = inout(seg(t, 34.9, 35.5), 3.0); al = smooth(q / .12); sb = part(a, name="Sidebar"); X = sb[0] + sb[2] + 5
    window(r, M, b if u > 0 else a, alpha=al, shadow=.32, gloss=.25, sig=.24)
    if 0 < u < 1:      # the sidebar folds away and the page takes its place
        r.panel(M @ T(0, -18 * U, .001), (1440 * U, 864 * U), radius=R0, tint=tuple(CH_L), rad4=(.0, R0, .0, R0)); pr = part(b, name="ContentFrame"); pa = part(a, name="ContentFrame"); x0 = mix(pa[0], pr[0], u); wd = 1434 - x0; cx = (x0 + wd / 2 - 720) * U; cy = (450 - pr[1] - pr[3] / 2) * U
        r.panel(M @ T(cx, cy, .002), (wd * U, pr[3] * U), tex(r, b, True), (pr[0] / 1440, pr[1] / 900, pr[2] / 1440, pr[3] / 900), 10 * U)
        r.panel(M @ T(cx, cy, .003), (wd * U, pr[3] * U), tex(r, a, True), (pa[0] / 1440, pa[1] / 900, pa[2] / 1440, pa[3] / 900), 10 * U, alpha=1 - smooth((u - .30) / .22))
        S_ = M @ T(-720 * U - .02 * u, 0, .004) @ R("y", -96 * u) @ T(720 * U, 0, 0); quad(r, S_, a, (0, 38, X, 860), 0, 8 * U, alpha=1 - smooth(seg(u, .55, .95)), gloss=.4, full=True)
    label(r, T(0, 1.50), "Atlas Minimal", t, 34.4, 37.35); line(r, T(0, 1.02), "LESS DISTRACTION.", .37, t, 35.45, 37.35, col=INK, stagger=.018, dur=.8, track=-.03); return post()
def balanced(r, t):
    q = t - 38; k = "balanced-win-newtab-light"; lit(r); e, a, f, ro = cam(t, [(38.0, (-3.4, 1.4, 3.4), (0, .1, 0), 32, -14), (38.6, (-2.4, .7, 5.0), (0, .18, 0), 31, -4), (39.6, (-1.3, .50, 5.5), (0, .20, .1), 31, -1), (40.8, (1.3, .40, 5.6), (0, .20, .1), 31, 1), (41.5, (1.8, .4, 5.3), (0, .18, .1), 31, 2), (42.02, (3.6, 1.0, 2.6), (.1, .1, .1), 32, 16)]); r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(a - e)) - .2, aperture=.012); white(r); M = T(0, -.27, 0); st = Stack(r)
    window(r, M, k, shadow=.36, gloss=.3, full=True, sig=.22); cards = [x[3] for x in LAY[k]["parts"] if x[1] == "RdCard"]; fg = part(k, "FavoritesGrid"); sf = part(k, name="StartField"); tr = part(k, name="Tree"); ys = [y for y in LAY[k]["rows"]]
    P = [(sf, 38.5, .62, 16)] + [(c, 39.0 + .5 * i, .36, 12) for i, c in enumerate(cards[:2])] + [([fg[0], fg[1], fg[2], fg[3]], 40.0, .60, 8), ([tr[0], tr[1], tr[2], (ys[-1] - tr[1] + 18) if ys else 300], 40.25, .80, 8)]
    for i, (b, t0, z, rad) in enumerate(P):
        g = spring(t - t0 + .08, 2.4, .42)
        if t < t0 - .08: continue
        zz = z * g + .015 * math.sin(t * 2 + i); c = ((b[0] + b[2] / 2 - 720) * U, (450 - b[1] - b[3] / 2) * U); L = M @ T(c[0], c[1], zz + .002)
        def d(L=L, b=b, zz=zz, c=c, rad=rad):
            r.panel(M @ T(c[0], c[1], .0006), (b[2] * U + .02, b[3] * U + .02), tex(r, k, True), ((b[0] - 5) / 1440, (b[1] + b[3] / 2) / 900, 2 / 1440, 2 / 900), rad * U)
            r.shadow(M @ T(c[0] + .02, c[1] - .10 * zz / .4, .001), (b[2] * U, b[3] * U), .03 + .13 * abs(zz), .04, .30, SHD); r.panel(L @ T(0, 0, -.001), (b[2] * U + .012, b[3] * U + .012), radius=rad * U + .006, tint=tuple(CH_L * 1.0), edge=.004, edge_col=(.75, .7, .9)); r.panel(L, (b[2] * U, b[3] * U), tex(r, k, True), (b[0] / 1440, b[1] / 900, b[2] / 1440, b[3] / 900), rad * U, gloss=.4)
        st.add(L, d)
    st.flush(); label(r, T(0, 1.42, .1), "Atlas Balanced", t, 38.35, 41.6); line(r, T(0, 1.02, .1), "MORE CONTROL.", .37, t, 38.75, 41.6, col=INK, stagger=.018, dur=.7, out=.2, track=-.03); return post()
def vis(k): w, h = size(k); return (w, h * .478) if "-diag-" in k else (w, h)
def whole(r, L, k, full=False, **kw):
    """a floating panel; Diagnostics is framed on its two memory graphs (the other two only show how busy the build machine was)"""
    if "-diag-" in k:
        W, H = LAY[k]["size"]; q = 16; r.panel(L, ((W - 2 * q) * U, (H * .478 - q) * U), tex(r, k, full), (q / W, q / H, 1 - 2 * q / W, .478 - q / H), 10 * U, **kw)
    else: r.panel(L, size(k), tex(r, k, full), **kw)
ORB = [("premium-set-appearance-light", .86), ("premium-pop-media-light", 1.7), ("premium-set-shortcuts-light", .86), ("premium-pop-extensions-light", 1.45)]
LOOKS = ["premium-win-newtab-light", "premium-preset-sunset-light", "premium-preset-aurora-light", "premium-preset-sage-light"]
def premium(r, t):
    """everything the mode adds is thrown out of the window and caught in a slow orbit around it"""
    v = r.asp < 1; q = t - 42; lit(r); D = (mix(2.4, 5.7, outE(q / 1.4, 5)) - .10 * max(0, q - 1)) * (1 if not v else 1.7); ex = inE(seg(t, 45.62, 46.0), 3.4); sp = 24 * math.sin(q * .8 - 1.1) + 300 * ex; r.camera((-.5 + .25 * q, .55 - .1 * q, D), (0, -.12, 0), 34, roll=-22 * math.exp(-q * 3) + 2 - q * .8, focus=D, aperture=.016); white(r); st = Stack(r)
    M = T(0, .34, 0) @ R("y", 16 * math.sin(q * .8 - .6) + 200 * math.exp(-q * 3.6) + 200 * ex) @ Sc(.86 * (1 - .9 * ex)); nb = [snap(t, b, .36, .14) for b in C.PREMIUM]; k0 = LOOKS[sum(u > .5 for u in nb)]; kick = sum(math.sin(math.pi * u) for u in nb)      # a whole turn and a new look on every beat
    M = M @ T(0, 0, .5 * kick) @ R("y", 360 * nb[0]) @ R("x", 360 * nb[1]) @ R("y", -360 * nb[2]); st.add(M, lambda: window(r, M, k0, gloss=.4, shadow=.34, full=True, sig=.2))
    for i, (k, s) in enumerate(ORB):
        t0 = 42.25 + i * .25; g = spring(t - t0 + .08, 1.9, .58)
        if t < t0 - .08: continue
        an = math.radians((-76, 72, 116, -122)[i] + sp); rad = mix(.2, 2.25 if not v else 1.25, g) * (1 + .16 * kick) * (1 - .8 * ex); x, y, z = rad * math.sin(an), .34 + (.30, -.26, .22, -.28)[i] * g, rad * math.cos(an) * (.62 if not v else 1.2)
        L = T(x, y, z) @ R("y", 26 * math.sin(an) + 180 * (1 - cl(g))) @ Sc(.62 * s * cl(.4 + .6 * g) * (1 - .8 * ex)); w, h = vis(k); al = smooth((t - t0 + .08) / .12); fg = mix(1, .55, smooth(-z / 1.6))
        def d(L=L, k=k, w=w, h=h, al=al, fg=fg): r.shadow(L @ T(0, -.08, -.03), (w * .94, h * .94), .14, .05, .34 * al, SHD); whole(r, L, k, True, alpha=al)
        st.add(L, d)
    st.flush()
    if not v: label(r, T(0, -.74, 1.3), "Atlas Premium", t, 42.5, 45.5, .105); line(r, T(0, -1.11, 1.3), "YOUR WAY.", .38, t, 43.0, 45.5, stagger=.02, dur=.6, out=.2, col=INK, track=-.03)
    return post()

# ------------------------------------------------------------------ 46-54  details
def flips(r, t):
    """light, dark, light, dark: the room turns with the window. The only dark moments of the film, because they are the feature"""
    v = r.asp < 1; q = t - 46; B = [46.0, 46.5, 47.0, 47.5]; n = sum(snap(t, b, .30, .13) for b in B[1:]) - (1 - outE(q / .35, 5)) * .5; i = max(j for j in range(4) if t >= B[j] - (.06 if j else 0)); u = outE((t - B[i] + .06) / .34, 4); dk = i % 2
    lit(r); D = (4.7 if not v else 7.8) - .3 * q; r.camera((.6 * math.cos(t * math.pi), .25, D), (0, 0, 0), 32, roll=3 * math.cos(t * math.pi * 2), focus=D, aperture=.012); white(r); W_c, D_c = (.935, .935, .945), (.016, .0145, .024)
    if i: r.panel(T(0, 0, -3), (30, 30), tint=D_c if not dk else W_c); disc(r, T(0, 0, -2.9), .2 + 9 * u, D_c if dk else W_c)
    a = n * 180; f = a % 360; back = 90 < f < 270; M = T(0, 0, .6 * abs(math.sin(math.radians(a)))) @ R("y", a - (180 if back else 0)) @ R("x", 14 * math.sin(math.radians(a))); window(r, M, WL(FN).replace("light", "dark" if back else "light"), gloss=.4, shadow=.4, full=True, sig=.2); return post()
SEQ = [("media", 48.0, "Media"), ("extensions", 49.0, "Extensions"), ("bookmarks", 50.0, "Bookmarks"), ("privacy", 51.0, "Privacy"), ("memory", 52.0, "Memory"), ("themes", 53.0, "Themes")]
PATH = np.cumsum([(0, 0), (6.2, 0), (0, -3.8), (6.2, 0), (0, 3.8), (6.2, 0)], 0)
ITEM = dict(media=("balanced-pop-media-light", 2.5), extensions=("balanced-pop-extensions-light", 2.25), bookmarks=("balanced-pop-bookmarks-light", 2.15), privacy=("balanced-set-privacy-light", 1.2), memory=("balanced-pop-ram-light", 2.75))
def detail(r, t):
    """one long camera move past six small things"""
    v = r.asp < 1; lit(r); fr = sum(snap(t, SEQ[j][1], .26, .13) for j in range(1, 6)); i0 = int(min(4, fr)); w = fr - i0; c = PATH[i0] * (1 - w) + PATH[i0 + 1] * w; i = max(j for j in range(6) if t >= SEQ[j][1] - (.02 if j else 0)); q = t - SEQ[i][1]; en = (1 - outE((t - 48) / .4, 5)); ws = math.sin(math.pi * w) if 0 < w < 1 else 0
    r.camera((c[0] - .7 + .5 * q, c[1] + .15, 5.0 - .28 * q + 1.2 * ws + 2 * en), (c[0] - .05, c[1], 0), 31, roll=(14 * ws if i0 % 2 else -14 * ws) + 1.0 - q, focus=4.9 + 1.2 * ws, aperture=.012); white(r); st = Stack(r)
    for j in {i0, i0 + 1} if w > 0 else {i0}:
        n, t0, s = SEQ[j]; O = T(*PATH[j]); g = outE((t - t0 + .10) / .60, 6) if j else outE((t - t0 + .02) / .5, 6); x = t - t0
        if n != "themes":
            k, sc = ITEM[n]; wd, h = size(k); L = O @ T(1.02, 0, 0) @ R("y", -13 + 95 * (1 - g) - 5 * x) @ R("x", 4 + 20 * (1 - g)) @ Sc(sc)
            st.add(L, lambda L=L, k=k, wd=wd, h=h: (r.shadow(L @ T(0, -.05, -.03), (wd * .92, h * .92), .09, .05, .36, SHD), r.panel(L, (wd, h), tex(r, k, True))))
        else:
            for m, p in enumerate(("atlas", "aurora", "sunset", "sage", "midnight", "graphite")):
                tj = C.PRESETS[m]; gg = spring(t - tj + .10, 2.6, .55) if t > tj - .10 else 0
                if gg <= 0: continue
                k = f"balanced-preset-{p}-light"; L = O @ T(.47 + .21 * m + .3 * (1 - gg), .34 - .10 * m, -1.1 + .24 * m) @ R("y", 16) @ R("x", 70 * (1 - gg)) @ Sc(.56); st.add(L, lambda L=L, k=k, gg=gg: window(r, L, k, gloss=.3, shadow=.34, full="s" if v else False, alpha=smooth(gg * 2)), m * .05)
        line(r, O @ T(-2.06, -.15, .2), s, .40, t, t0 - .02 if j else t0, t0 + (.96 if j < 5 else .86), font=SEMI, track=-.03, col=INK, align=-1, stagger=.010, dur=.36, out=.12)
    st.flush(); return post(ca=.008 * ws)

# ------------------------------------------------------------------ 54-64  one browser, a world, the compass
_g = np.random.default_rng(21); _names = [FN, OR, AX, SP, AL, ST, "newtab", "rail", "toptabs"]; NW = 18; SPD = 5.2; PITCH = 1.15
def globe_slots():
    S_ = []
    for la, n, o in ((0, 12, 0), (19, 11, .5), (-19, 11, .5), (38, 9, 0), (-38, 9, 0), (57, 6, .5), (-57, 6, .5), (77, 3, 0), (-77, 3, 0)): S_ += [(la, (j + o) * 360 / n) for j in range(n)]
    return S_
GL = globe_slots(); _o = sorted(range(len(GL)), key=lambda i: (i * 37) % len(GL)); GL = [GL[i] for i in _o]
def compass_slots():
    S_ = []
    for i in range(24): a = math.radians(i * 15); S_.append((1.62 * math.sin(a), 1.62 * math.cos(a), 0, -math.degrees(a), .175))
    return S_
SLOTS = compass_slots(); GR = 1.42; GATHER = [60.0, 1.0]                # when the globe opens, and how fast (the vertical film opens it later)
def climax(r, t):
    """a flight through a spiral of windows; they close into a globe; the globe opens into the compass"""
    v = r.asp < 1; q = t - 54; lit(r); gl = smoother(seg(t, 57.55, 58.15)); G0, Gf = GATHER; cp = smoother(seg(t, G0, G0 + 1.4 * Gf)); col = inE(seg(t, 63.0, 63.72), 4); gx = 1.12 if not v else 0; gy = 0 if not v else .62
    ctr = np.array([gx * (1 - inout(seg(t, G0, G0 + Gf), 2.4)), gy * (1 - inout(seg(t, G0, G0 + Gf), 2.4)), 0]); D = mix(mix(3.4, 5.2, outE(q / 1.0, 5)), 5.3, gl) + 1.0 * cp - .4 * seg(t, 62, 63); D *= 1 if not v else 1.75; roll = 9 * math.sin(q * 1.1) * (1 - gl) + 40 * math.exp(-q * 3) + 12 * math.sin(math.pi * seg(t, 57.5, 58.4))
    r.camera((.45 * math.sin(q * 1.3) * (1 - gl) + .6 * cp * math.sin((t - 62) * .8), .3 * math.sin(q * .9) * (1 - gl) + .15 * gl, D), (0, 0, 0), 34, roll=roll, focus=D, aperture=.020 * (1 - .6 * gl)); white(r); st = Stack(r); tr = SPD * q + 9 * (1 - math.exp(-q * 2.6)) + 14 * inE(seg(t, 57.1, 58.1), 3); spin = 58 * (t - 58) + 200 * math.exp(-max(0, t - 57.6) * 3.2) * (1 if t > 57.6 else 1); rot = 14 * max(0, t - 61.0) + 260 * col + 90 * cp * (1 - cp) * 2; span = NW * PITCH
    if gl > 0: s_ = .55 * gl * (1 - cp); r.shadow(T(*ctr) @ T(.12, -.45, -1.6), (2.3 * GR, 2.3 * GR), .42, 1.1 * GR, s_ * .6, SHD)
    N = len(GL) if gl > 0 else NW
    for i in range(N):
        n = _names[(i * 5) % 9]; ed = ("balanced", "premium", "minimal")[i % 3]; k = f"{ed}-win-{n}-light"; k = k if k in LAY else WL(FN); a0 = math.radians(i * 68.75 + 46 * q); al = 1.0; g = inout(cl(seg(t, 57.52 + .30 * ((i * 7) % N) / N, 57.98 + .30 * ((i * 7) % N) / N)), 2.6)
        if i < NW:
            z = -((i * PITCH - tr) % span) + 4.4; rad = 2.75 + .25 * math.sin(i * 2.4); P0 = np.array([rad * 1.30 * math.cos(a0), rad * .92 * math.sin(a0), z]) * (np.array([1, 1, 1]) if not v else np.array([.72, 1.75, 1])); Q0 = R("z", 0) @ R("y", -34 * math.cos(a0)) @ R("x", 30 * math.sin(a0)); s0 = .60; f0 = smooth((4.3 - z) / .9) * smooth((z + 12.5) / 7) * mix(1, smooth(abs(math.sin(a0)) * 2.4 - .5), smooth((1.5 - z) / 3))
        else: P0 = np.array([0, 0, -9.0]); Q0 = R("y", 180); s0 = .05; f0 = smooth(g * 4)
        la, lo = GL[i]; lo2 = math.radians(lo + spin); la2 = math.radians(la); nrm = np.array([math.cos(la2) * math.sin(lo2), math.sin(la2), math.cos(la2) * math.cos(lo2)]); P1 = ctr + GR * nrm; Q1 = R("y", math.degrees(lo2)) @ R("x", -la); s1 = .205 * GR
        A3, B3 = Q0[:3, :3], Q1[:3, :3]; P_ = P0 * (1 - g) + P1 * g; 
        if g <= 0: Q = Q0
        elif g >= 1: Q = Q1
        else: Q = np.eye(4); Q[:3, :3] = _slerp(A3, B3, g)
        s = mix(s0, s1, g); f = mix(f0, 1, g); tint = (1, 1, 1); c_ = 0
        if t > G0:
            c_ = inout(cl(seg(t, G0 + .5 * Gf * ((i * 11) % N) / N, G0 + Gf * (.85 + .5 * ((i * 11) % N) / N))), 2.6)
            if i < len(SLOTS):
                X, Y, Z, az, sc = SLOTS[i]; ra = math.radians(-rot); x_, y_ = X * math.cos(ra) + Y * math.sin(ra), -X * math.sin(ra) + Y * math.cos(ra); P2 = np.array([x_, y_, Z]) * (1 - col); Q2 = R("z", az - rot * -1 if False else az + math.degrees(-ra) * -1 if False else az - math.degrees(ra)); P_ = P_ * (1 - c_) + P2 * c_ + np.array([0, 0, .9 * math.sin(math.pi * c_)]); Q3 = np.eye(4); Q3[:3, :3] = _slerp(Q[:3, :3], Q2[:3, :3], c_) if 0 < c_ < 1 else (Q2 if c_ >= 1 else Q)[:3, :3]; Q = Q3; s = mix(s, sc * (1 - .97 * col), c_); pass
            else: P_ = P_ * (1 - c_); s = s * (1 - c_); f *= 1 - smooth((c_ - .5) * 2.4)
        if f <= .01 or s < .002: continue
        M = T(*P_) @ Q @ Sc(s); sh = .34 * (1 - g) + .30 * (c_ if i < len(SLOTS) else 0)
        def d(M=M, k=k, f=f, sh=sh, g=g, tint=tint, c_=c_):
            if float(np.dot(M[:3, 2], r.eye - M[:3, 3])) < 0: B_ = M @ R("y", 180); r.panel(B_, (3.2, 2.0), radius=R0 * 2, tint=(.80, .78, .87), alpha=f * .9); return
            if sh > .01: r.shadow(M @ T(0, -.12, -.03), (3.1, 1.9), .2, .06, sh * f, SHD)
            quad(r, M, k, None, 0, mix(R0, .16, max(g, c_)), f, 1, .25, .2, mix(.006, .02, max(g, c_)), (.62, .58, .78), "s", tint=tint)
        st.add(M, d)
    if t < 57.9:
        if not v: st.add(T(0, 0, 1.0), lambda: line(r, hud(r, 0, -.052 * D, D), "ONE BROWSER.", .132 * D, t, C.CLIMAX["one"] - .1, 57.35, col=INK, stagger=.018, dur=.6, track=-.03, out=.2), 3)
        else: st.add(T(0, 0, 1.0), lambda: [line(r, hud(r, 0, (.022 - .072 * j) * D, D), s_, .066 * D, t, 54.4 + .1 * j, 57.35, col=INK, stagger=.018, dur=.6, track=-.03, out=.2) for j, s_ in enumerate(("ONE", "BROWSER."))], 3)
    st.flush()
    tn = G0 + .95 * Gf
    if t > tn - .1:                                                            # out of the centre comes the needle
        g = spring(t - tn, 2.0, .5) if t > tn else 0; an = mark.HEADING + 540 * math.exp(-max(0, t - tn) * 2.6) - 900 * col; s = 1.42 * max(g, .001) * (1 - .97 * col); M = R("y", 30 * math.sin((t - 61) * 1.5)) @ Sc(s)
        if g > .01: compass_shadow(r, M, an, alpha=.30 * cl(g), ring=0); compass(r, M, an, ring=0, mer=0, glow=.10, light=True)
    if 58 < t < G0 + .6:
        if not v: [line(r, T(-2.50, .42 - .59 * j, .2), s_, .53, t, 58.35 + .12 * j, G0, align=-1, col=INK, stagger=.016, dur=.55, track=-.03, out=.2) for j, s_ in enumerate(("YOUR", "ENTIRE", "WORLD."))]
        else: [line(r, T(0, -1.25 - .56 * j, .2), s_, .46, t, (59.9 if G0 > 60 else 58.35) + .10 * j, G0, col=INK, stagger=.016, dur=.55, track=-.03, out=.2) for j, s_ in enumerate(("YOUR ENTIRE", "WORLD."))]
    return post(ca=.012 * math.exp(-q * 5))
def _slerp(A, B, u):
    Rm = A.T @ B; an = math.acos(cl((np.trace(Rm) - 1) / 2, -1, 1))
    if an < 1e-4: return B
    if an > math.pi - 1e-3: ax = norm(np.array([Rm[2, 1] + 1e-3, 1.0, 0]))
    else: ax = np.array([Rm[2, 1] - Rm[1, 2], Rm[0, 2] - Rm[2, 0], Rm[1, 0] - Rm[0, 1]]) / (2 * math.sin(an))
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]]); w = an * u; return A @ (np.eye(3) + math.sin(w) * K + (1 - math.cos(w)) * K @ K)

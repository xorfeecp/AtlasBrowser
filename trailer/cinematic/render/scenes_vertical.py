"""The 9:16 film: its own compositions, tall Atlas windows, and the same musical moments in a shorter order."""
from ui import *; import cues as C, scenes_ui as S, scenes_brand as SB
# (start in the short film, start in the score, length): cuts sit on bar lines, audio/vertical.py uses the same table
EDIT = [(0, 2, 4), (4, 6, 4), (8, 26, 4), (12, 18, 4), (16, 42, 4), (20, 60, 4), (24, 64, 5.5)]; LENGTH = 29.5
def words(r, L, em, t, t0, t1, y, col=WHITE, lead=1.12, z=.0, gap=.14, **k):
    for i, s in enumerate(L): line(r, T(0, y - i * em * lead, z), s, em, t, t0 + gap * i, t1, col=np.asarray(col), **{**dict(stagger=.018, dur=.5, out=.14), **k})
def keys(r, t):
    q = t - 26; K = C.KEYS; r.lights(studio_dark(1.15, tilt=-.35 + .25 * q), (.03, .028, .045), (.006, .006, .01)); go = inout(seg(t, 27.02, 27.62), 2.6)
    e, a, f, ro = cam(t, [(26.0, (-.9, -.6, 5.2), (0, .1, 0), 32, -5), (26.95, (.1, -.9, 6.6), (0, .15, 0), 32, 1), (27.6, (0, -.05, 6.4), (0, 0, 0), 32, 0), (28.9, (-.75, .1, 6.0), (0, -.05, 0), 32, -1), (30.02, (.6, .1, 5.7), (0, -.05, 0), 32, 1)])
    r.camera(e, a, f, roll=ro, focus=float(np.linalg.norm(a - e)), aperture=.03 * (1 - go)); dark_bg(r, .5, .5, 1.4, w=1.2); B = T(0, -.35 - 4.2 * go, -.3 * go) @ R("x", -30 + 10 * go); PS0 = S.PS; S.PS = 1.42
    pr = lambda t0: smooth((t - t0 + .05) / .07) * (1 - spring(t - K["up"], 4, .5) if t > K["up"] else 1)
    try:
        for key, x, y, t0, lab, em, w in (("capw", 0, .55, K["ctrl"], "Ctrl", .25, 1.52), ("cap", 0, -.55, K["k"], "K", .40, S.CAP)):
            d = pr(t0); isk = key == "cap"
            if isk and go > 0: continue
            M = B @ T(x, y, .20 - .13 * d); gl = d * (.65 + 1.6 * pulse(t, t0, .35)); r.shadow(B @ T(x, y, -.05), (w, S.CAP), .16, .17, min(1, gl) * .9, tuple(VH * 1.5 * max(gl, .001))); r.shadow(B @ T(x, y - .02, 0), (w, S.CAP), .05, .17, .8)
            r.draw(key, M, base=(.055, .052, .070), metal=.0, rough=.42, coat=.55, emis=tuple(VI * .02 * gl)); plain(r, M @ T(-w / 2 + .15 if not isk else -.125, -.10 if isk else -.28, .1525), lab, em, MED, col=mixv(lin("#D9D5EA"), WHITE * 1.3, d), align=-1)
        words(r, ["ONE", "SHORTCUT."], .34, t, 26.42, 27.9, 1.42)
        if go > 0:
            k = S.pal_key(0, t); w, h = size(k); mg = 26 * U; g = go; w1, h1 = (w - 2 * mg) * S.PS, (h - 2 * mg) * S.PS; p0 = T(0, -.35, 0) @ R("x", -30) @ T(0, -.55, .20); P1 = T(0, -h / 2 * S.PS + .62 * S.PS * .92, 0); L = T(*mixv(p0[:3, 3], P1[:3, 3], g)) @ T(0, .1 * math.sin(math.pi * g), .5 * math.sin(math.pi * g)) @ R("x", -30 * (1 - g)) @ R("y", 14 * math.sin(math.pi * g)); fa = smooth(seg(t, 27.36, 27.60)); sz = (mix(S.CAP, w1, g), mix(S.CAP, h1, g))
            r.shadow(L @ T(0, 0, -.02), sz, .20, .1, .7 * (1 - g) + .4, tuple(VI * .9))
            if fa < 1: r.panel(L, sz, radius=mix(.17, 12 * U * S.PS, g), tint=mixv((.055, .052, .07), lin("#161822"), g), gloss=.8, edge=.010, edge_col=tuple(VL * .9)); plain(r, L @ T(-.125, -.10, .002), "K", .40, MED, col=WHITE * 1.2, align=-1, alpha=1 - smooth(seg(t, 27.1, 27.34)))
            if fa > 0: S.palette_panel(r, L @ np.linalg.inv(P1), k, alpha=fa)
        words(r, ["ENDLESS", "POSSIBILITIES."], .245, t, 28.25, 29.8, -1.12)
    finally: S.PS = PS0
    return dict(bloom=.7, grain=.009, vig=.3)
def spaces(r, t):
    st = Stack(r); q = t - 18; idx = sum(snap(t, b, .34, .12) for b in C.SPACES[1:]); wins = [S.FN, S.OR, S.AX, S.FN]; r.lights(studio_dark(.8, tilt=.35 - .25 * q), (.03, .028, .045), (.006, .006, .01)); D = mix(4.0, 6.3, outE(q / .8, 6)) + .06 * q
    r.camera((.5 - .35 * q, .1, D), (0, .12, 0), 32, roll=-3 + 1.2 * q, focus=D, aperture=.03); dark_bg(r, .5, .5, 1.3, w=1.2)
    for i in range(-2, 7):
        d = i - idx
        if abs(d) > 2.4: continue
        f = max(0, 1 - abs(d)); M = T(0, .12 - d * 1.24, -.55 * min(abs(d), 1.5)) @ R("x", -18 * cl(d, -1.4, 1.4)) @ Sc(.58); st.add(M, lambda M=M, k=S.W_(wins[i % 3]), f=f: window(r, M, k, bright=mix(.30, 1.0, smooth(f)), gloss=.7, rim=tuple(VL * (.25 + .6 * f))))
    st.flush(); r.shadow(T(0, -1.10, .48), (1.7, .5), .28, .1, .85 * smooth(seg(t, 18, 18.3)), (.004, .003, .008))
    for j, s in enumerate(("YOUR", "WORKSPACE.")): line(r, T(0, -1.04 - .29 * j, .5), s, .25, t, 18.06 + .1 * j, 19.86, stagger=.014, dur=.5, out=.12)
    return dict(bloom=.6, grain=.009, vig=.35)
def tabs(r, t):
    keep = S.cam
    def tall(t, keys): e, a, f, ro = keep(t, [(20.0, (-1.95, .70, 2.35), (-1.22, .45, 0), 33, -4), (21.0, (-1.75, .20, 2.6), (-1.16, .15, 0), 33, -2), (22.02, (-1.1, -.15, 3.0), (-1.08, .0, 0), 33, 2)]); return e, a, f, ro
    S.cam = tall
    try: p = S.tabs(r, t)
    finally: S.cam = keep
    words(r, ["YOUR", "RULES."], .22, t, 20.55, 21.86, -.40, z=.55) if False else None; r.camera((0, 0, 6), (0, 0, 0), 32); r.shadow(T(-.30, -1.14, 0), (1.3, .5), .26, .1, .92 * smooth(seg(t, 20.4, 20.7)) * (1 - smooth(seg(t, 21.8, 22))), (.004, .003, .008))
    for j, w in enumerate(("YOUR", "RULES.")): line(r, T(-.80, -1.08 - .30 * j, 0), w, .27, t, 20.5 + .1 * j, 21.80, align=-1, stagger=.018, dur=.5, out=.12)
    return p
def modes(r, t):
    i = 0 if t < 43 else 1 if t < 44 else 2; t0 = (42, 43, 44)[i]; q = t - t0; dk = i == 2; e = ("minimal", "balanced", "premium")[i]; k = f"{e}-tall-{'rail' if i == 0 else 'fieldnotes'}-{'dark' if dk else 'light'}"; u = outE((q + .06) / .7, 6)
    r.lights(studio_dark(1.0, tilt=-.4 + .5 * q), (.03, .028, .045), (.006, .006, .01)) if dk else r.lights(studio_light(1.0), (.56, .55, .62), (.33, .31, .40)); r.camera((.55 * (-1) ** i * (1 - .7 * q), .05, 6.3 - .25 * q), (0, 0, 0), 32, roll=(-1) ** i * (1.5 - q), focus=6.2, aperture=.015); dark_bg(r, .5, .5, 1.9, w=1.2) if dk else (light_bg(r, 1.0, 1.0) if i else r.bg((.93, .93, .95), (.80, .80, .845)))
    st = Stack(r); M = T(0, .34, 0) @ T(0, (-1.4 if i == 0 else 0) * (1 - u), (1.6 if i == 1 else -2.0 if i == 2 else 0) * (1 - u)) @ R("y", (0, 40, -60)[i] * (1 - u) + (0, 5, -5)[i]) @ Sc(.86); st.add(M, lambda: window(r, M, k, gloss=.5, full=True, shadow=.45, sig=.2, rim=tuple(VL * .9) if dk else None))
    if dk:
        for j, (kk, x, y, s) in enumerate((("premium-diag-dark", -.30, 1.12, .56), ("premium-pop-extensions-dark", .42, .62, .82), ("premium-set-appearance-dark", -.26, -.10, .52), ("premium-pop-ram-dark", .42, -.44, .78))):
            tj = 44.25 + .25 * j; g = spring(t - tj + .08, 2.2, .6)
            if t < tj - .08: continue
            w, h = S.vis(kk); L = T(x * (1 + .8 * (1 - g)), y, .45 + .12 * j - .8 * (1 - g)) @ R("y", (-12, 12)[j % 2]) @ Sc(max(.01, s * g)); st.add(L, lambda L=L, kk=kk, w=w, h=h: (r.shadow(L @ T(0, -.05, -.03), (w * .95, h * .95), .12, .05, .65), r.shadow(L @ T(0, 0, -.02), (w * .95, h * .95), .08, .05, .3, tuple(VI * 1.2)), S.whole(r, L, kk, True)))
    st.flush(); ink = WHITE if dk else INK; end = t0 + (.86 if i < 2 else 1.86); line(r, T(0, -.86, .5), ("Atlas Minimal", "Atlas Balanced", "Atlas Premium")[i], .105, t, t0 + .02, end, font=SEMI, track=0, col=VL * 1.3 if dk else VI * 1.1, stagger=.008, dur=.4, out=.1)
    for j, s in enumerate((("LESS", "DISTRACTION."), ("MORE", "CONTROL."), ("YOUR", "WAY."))[i]): line(r, T(0, -1.10 - .25 * j, .5), s, .215, t, t0 + .06 + .08 * j, end, col=ink, stagger=.010, dur=.42, out=.1)
    return dict(bloom=.7 if dk else .06, grain=.008, vig=.3 if dk else .08)
def gather(r, t):
    keep = Renderer.camera
    def far(s, eye, at, fov=32, **k): e = np.array(eye, float); e[2] *= 1.80; k["focus"] = e[2]; return keep(s, e, at, fov, **k)
    line0 = S.line; S.line = lambda *a, **k: None; Renderer.camera = far
    try: p = S.climax(r, t)
    finally: S.line = line0; Renderer.camera = keep
    r.shadow(T(0, 0, .95), (2.3, .9), .4, .1, .8 * smooth(seg(t, 59.8, 60.1)) * (1 - smooth(seg(t, 61.3, 61.6))), (.006, .005, .012))
    for j, s in enumerate(("ONE BROWSER.", "YOUR ENTIRE", "WORLD.")): line(r, T(0, .30 - .42 * j, 1.0), s, .345, t, 59.85 + .12 * j, 61.35, stagger=.012, dur=.45, out=.16)
    return p
PLAN = [SB.hook, SB.logo, keys, lambda r, t: spaces(r, t) if t < 20 else tabs(r, t), modes, gather, SB.final]
def source(v): i = max(j for j in range(len(EDIT)) if v >= EDIT[j][0] - 1e-6) if v >= 0 else 0; return i, EDIT[i][1] + v - EDIT[i][0]
def vertical(r, v):
    i, t = source(max(v, 0)); p = PLAN[i](r, t); p["fade"] = p.get("fade", 1) * (1 - smooth(seg(v, 28.3, 29.3))); return p

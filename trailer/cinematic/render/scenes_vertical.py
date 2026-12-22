"""The 9:16 film: its own compositions, tall Atlas windows, and the same musical moments in a shorter order."""
from ui import *; import cues as C, scenes_ui as S, scenes_brand as SB
# (start in the short film, start in the score, length): cuts sit on bar lines, audio/vertical.py uses the same table
EDIT = [(0, 2, 4), (4, 6, 4), (8, 26, 4), (12, 18, 4), (16, 42, 4), (20, 60, 4), (24, 64, 5.5)]; LENGTH = 29.5
def shortcut(r, t): return S.keys(r, t) if t < 27.7 else S.palette(r, t)
def places(r, t): return S.spaces(r, t) if t < 20 else S.tabs(r, t)
MODES = [("minimal", "rail", 42.0, 43.0, ("LESS", "DISTRACTION.")), ("balanced", "fieldnotes", 43.0, 44.0, ("MORE", "CONTROL.")), ("premium", "fieldnotes", 44.0, 46.0, ("YOUR", "WAY."))]
def modes(r, t):
    """one tall window that turns over once per mode"""
    S.lit(r); i = 0 if t < 43 else 1 if t < 44 else 2; e, w, t0, t1, L = MODES[i]; q = t - t0; n = sum(snap(t, b, .36, .15) for b in (43.0, 44.0)); r.camera((.5 * math.sin((t - 42) * 1.3), .05, 7.3 - .16 * q), (0, 0, 0), 32, roll=2.5 * math.sin((t - 42) * 1.7) + 24 * math.exp(-(t - 42) * 4), focus=7.2, aperture=.012); white(r); st = Stack(r)
    a = n * 360 + 190 * math.exp(-(t - 42) * 4.2) + 200 * inE(seg(t, 45.65, 46.0), 3); ex = inE(seg(t, 45.65, 46.0), 3); j = 0 if n < .5 else 1 if n < 1.5 else 2; k = f"{MODES[j][0]}-tall-{MODES[j][1]}-light"; hop = math.sin(math.pi * (n % 1)) if 0 < n % 1 < 1 else 0
    n2 = [snap(t, b, .36, .14) for b in C.PREMIUM[1:]]; hop += sum(math.sin(math.pi * u) for u in n2); a += 360 * (n2[0] - n2[1])
    M = T(0, .52, .5 * hop) @ R("y", a + 6 * math.sin((t - 42) * 1.1)) @ R("x", 12 * hop) @ Sc(.92 * (1 - .9 * ex)); st.add(M, lambda: window(r, M, k, gloss=.3, full=True, shadow=.36, sig=.2))
    if i == 2:
        for m, (kk, x, y, s) in enumerate((("premium-set-appearance-light", -.42, 1.38, .60), ("premium-pop-media-light", .48, .62, 1.15), ("premium-pop-extensions-light", -.50, -.12, .92))):
            tj = 44.25 + .25 * m; g = spring(t - tj + .08, 2.2, .55)
            if t < tj - .08: continue
            wd, h = S.vis(kk); L_ = T(x * (1 + .8 * (1 - g)) * (1 + 2 * ex), y, .55 + .10 * m - .8 * (1 - g)) @ R("y", (-14, 14)[m % 2] + 90 * (1 - g)) @ Sc(max(.01, s * g * (1 - ex))); st.add(L_, lambda L_=L_, kk=kk, wd=wd, h=h: (r.shadow(L_ @ T(0, -.06, -.03), (wd * .92, h * .92), .12, .05, .36, SHD), S.whole(r, L_, kk, True)))
    st.flush(); D = 7.3 - .16 * q; end = t1 - .16 if i < 2 else 45.6
    line(r, hud(r, 0, -.128 * D, D), ("Atlas Minimal", "Atlas Balanced", "Atlas Premium")[i], .0185 * D, t, t0 + .02, end, font=SEMI, track=0, col=VI, stagger=.006, dur=.36, out=.1)
    for m, s in enumerate(L): line(r, hud(r, 0, (-.178 - .049 * m) * D, D), s, .045 * D, t, t0 + .05 + .07 * m, end, col=INK, stagger=.008, dur=.38, out=.1, track=-.03)
    return post()
def gather(r, t):
    keep = list(S.GATHER); S.GATHER[:] = [61.0, .72]
    try: return S.climax(r, t)
    finally: S.GATHER[:] = keep
PLAN = [SB.hook, SB.logo, shortcut, places, modes, gather, SB.final]
def source(v): i = max(j for j in range(len(EDIT)) if v >= EDIT[j][0] - 1e-6) if v >= 0 else 0; return i, EDIT[i][1] + v - EDIT[i][0]
def vertical(r, v):
    i, t = source(max(v, 0)); return PLAN[i](r, t)

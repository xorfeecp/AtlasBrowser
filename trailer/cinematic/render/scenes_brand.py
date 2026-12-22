"""Hook, logo and final lockup."""
from kit import *
TICKS = needle_ticks(); _r = np.random.default_rng(8)
STEPS = [66, -118, 152, -84, 131, -97, 118] ; STEPS += [96 + 5.0 * i for i in range(len(TICKS) - len(STEPS))]
def needle_angle(t):
    a = 24 * math.sin(t * .9) * (1 - seg(t, 1.6, 2.0))
    for tk, s in zip(TICKS, STEPS):
        if t > tk: a += s * (spring(t - tk, 6.5, .42) if abs(s) != s or tk < 4.0 else outE((t - tk) / .06, 3))
    return a + 20
def black(r, k=1.0): r.bg((.0065 * k, .006 * k, .010 * k), (.0025 * k, .0025 * k, .004 * k), (r.asp / 2, .5, .55, .42), tuple(VI * .016 * k))
WORDS = [("THE INTERNET", 2.0, 2.86), ("DESERVES", 3.0, 3.86), ("BETTER.", 4.0, 99)]
def hook(r, t):
    v = r.asp < 1; push = inE(seg(t, 1.6, 5.75), 2.6); dist = mix(mix(9.4, 7.7, smoother(seg(t, 0, 3))), 5.7, push) * (1.75 if v else 1); sp = seg(t, 4.55, 5.6)
    r.lights(studio_dark(mix(.25, 1.0, seg(t, .4, 2.2)) * 1.0, tilt=.5 * math.sin(t * .55) - .3), (.012, .011, .018), (.003, .003, .005))
    r.camera((math.sin(t * .23) * .9 * (1 - push), .30 * (1 - push), dist), (0, 0, 0), 30, roll=mix(-3, 0, push), focus=dist, aperture=.05 * (1 - .5 * push)); black(r, mix(.3, 1, seg(t, 0, 2)))
    if t >= 5.735: return dict(bloom=.6, grain=.010, fade=1.0, vig=.3)
    # type sits behind the needle; the last word is pulled onto the circle the needle draws
    em = .86 if not v else .44; by = -1.62
    lift = .42 * (1 - smoother(seg(t, 4.6, 5.3))); r.camera((math.sin(t * .23) * .7 * (1 - push), .25 * (1 - push) - lift, dist), (0, -lift, 0), 30, roll=mix(-2, 0, push), focus=dist, aperture=.05 * (1 - .5 * push))
    for w, a, b in WORDS[:2]: line(r, T(0, by, 0), w, em, t, a, b, stagger=.018, dur=.42, out=.14, outdir=1, col=WHITE * .92, sweep=((math.cos(.3), math.sin(.3), mix(-5, 6, seg(t, a, a + .7)), .5), tuple(VL * 1.0)))
    w, a, _ = WORDS[2]; xs, W = r.layout(SEMI, w, -.025); n = len(w)
    if t < 4.62: line(r, T(0, by, 0), w, em, t, a, stagger=.018, dur=.42, col=WHITE * .92, sweep=((math.cos(.3), math.sin(.3), mix(-5, 6, seg(t, a, a + .7)), .5), tuple(VL * 1.0)))
    else:
        for i, ch in enumerate(w):
            u = smoother((t - 4.6 - .02 * i) / .55); lx, ly = (-W / 2 + xs[i]) * em, by; th0 = math.radians(150 - i * 360 / n); th = th0 - inE(seg(t, 4.62, 5.735), 3.2) * 21; e2 = em * mix(1, .32, u); px, py = 1.0 * math.cos(th), 1.0 * math.sin(th)
            M = T(mix(lx, px, u), mix(ly, py, u), 0) @ R("z", math.degrees(th) * u - 90 * u) @ T(-.3 * e2 * u, -.33 * e2 * u)
            r.glyph_quad(M, SEMI, ch, e2, mixv(WHITE * .92, VL * 1.6, sp), 1.0)
    k = outE(seg(t, .45, 1.5), 5); s = k * mix(.55, 1.0, smoother(seg(t, 1.2, 4.6))); M = Sc(max(s, .001)) @ R("y", 26 * math.cos(t * .8) * (1 - push)) @ R("x", -14 * (1 - push))
    if t > .45: compass(r, M, needle_angle(t), ring=0, mer=0, glow=mix(.16, .75, push) + .5 * pulse(t, .5, .5))
    return dict(bloom=mix(.55, .95, push), grain=.011, vig=.35)

def wordmark(r, M, em, t, times, col=WHITE, track=.10, alpha=1.0, dx=-.55):
    """A T L A S: each letter slides out from behind the ring and locks"""
    xs, W = r.layout(SEMI, "ATLAS", track)
    for i, ch in enumerate("ATLAS"):
        u = outE((t - times[i]) / .55, 7)
        if u > 0: r.glyph_quad(M @ T((xs[i] + dx * (1 - u)) * em, 0, 0) @ T(.3 * em, 0) @ R("y", -55 * (1 - u)) @ T(-.3 * em, 0), SEMI, ch, em, tuple(col), alpha * smooth(u * 1.6), sweep=(1, .25, mix(-1, 7, seg(t, times[0], times[4] + 1.1)), .35), sweep_col=tuple(VL * .9))
    return W * em
def logo(r, t):
    v = r.asp < 1; q = t - 6.0; shake = math.exp(-q * 5.5) * .045; sx, sy = shake * math.sin(q * 83), shake * math.cos(q * 71)
    shift = 0 if v else inout(seg(t, 7.72, 8.5), 2.6); dive = inE(seg(t, 9.02, 10.0), 4.2); em = .80 if not v else .62; Wm = r.layout(SEMI, "ATLAS", .10)[1] * em; ox = -(Wm + .42) / 2 * shift
    turn = -34 * math.exp(-q * 1.15) * math.cos(q * .9); D = mix(3.9, 6.9, outE(seg(t, 6, 7.4), 5)) * (1.62 if v else 1) + .18 * (t - 7); D *= (1 - dive) ; cx = mix(0, ox, inout(seg(t, 8.95, 9.7), 2.4))
    r.lights(studio_dark(1 + 1.2 * math.exp(-q * 3), tilt=-.7 + min(q * .32, .80)), (.018, .017, .027), (.004, .004, .007))
    r.camera((cx + sx + (.55 if not v else .12) * math.exp(-q * .8), sy + .12 * math.exp(-q), max(D, -.6) + .02), (cx + sx, sy, max(D, -.6) - 3), 30, roll=-3 * math.exp(-q * 2.2) + 26 * dive, focus=max(D, .3), aperture=.035 * (1 - dive)); black(r, 1 + 2.5 * math.exp(-q * 3.4))
    rp = (.0 + q * .62, .05 + .05 * q, 1.9 * math.exp(-q * .9) + 1.6 * pulse(t, 7.0, .5), 1); mp = (seg(t, 7.36, 7.95) * 1.2 - .1, .10, 1.8 * seg(t, 7.3, 7.4) * (1 - seg(t, 7.9, 8.3)), 0)
    M = T(ox, 0 if not v else .45) @ R("y", turn) @ R("x", 5 * math.exp(-q)); needle = mark.HEADING + 210 * math.exp(-q * 2.1) * math.cos(q * 7.0) * (1 - smooth(seg(t, 7.2, 7.75)))
    if v: wordmark(r, T(-Wm / 2, -1.32), em, t, (8.0, 8.06, 8.12, 8.18, 8.24))
    else: wordmark(r, T(ox + 1.36, -.36 * em), em, t, (7.95, 8.02, 8.09, 8.16, 8.23), alpha=1 - seg(t, 9.45, 9.7))
    po = smooth(seg(t, 9.12, 9.72))
    if po > 0: r.panel(M @ T(0, 0, -.06), (1.96, 1.96), radius=.98, alpha=po, tint=tuple(lin("#EDEBF3") * mix(1.5, 1.0, po)))
    compass(r, M, needle, rp, mp, glow=.30 + 1.6 * math.exp(-q * 4) + .9 * pulse(t, 7.75, .4), mer=smooth(seg(t, 6.0, 6.2)), north=1 - .0 * dive)
    fl = math.exp(-q * 24) * .30
    return dict(bloom=.75 + 1.1 * math.exp(-q * 4), grain=.010, vig=.32, flash=tuple(VP * fl) if t >= 6 else (0, 0, 0), ca=.012 * math.exp(-q * 6))

def final(r, t):
    v = r.asp < 1; q = t - 64.0; amp = 96 * math.exp(-q * 1.55); ang = mark.HEADING + amp * math.cos(q * 2 * math.pi * 1.42)
    if q > 2.375: ang = mark.HEADING + (ang - mark.HEADING) * (1 - smooth((q - 2.2) / .4))
    shake = math.exp(-q * 5.5) * .04; D = (7.6 if not v else 10.8) - .16 * min(q, 6) + 1.3 * (math.exp(-q * 2.4)) * -1; lift = inout(seg(t, 64.55, 65.35), 2.6)
    r.lights(studio_dark(1 + 1.4 * math.exp(-q * 2.6), tilt=-.55 + .16 * q), (.018, .017, .027), (.004, .004, .007)); r.camera((shake * math.sin(q * 80), shake * math.cos(q * 67) + .0, D), (0, 0, 0), 30, focus=D, aperture=.02); black(r, 1 + 2.2 * math.exp(-q * 3))
    M = T(0, .74 * lift) @ Sc(mix(1.0, .78, lift)) @ R("y", -26 * math.exp(-q * 1.3)); lock = pulse(t, 66.375, .8)
    compass(r, M, ang, (.12 + q * .5, .07, 2.0 * math.exp(-q * 1.1) + 1.5 * lock, 1), (seg(t, 65.6, 66.3) * 1.2 - .1, .12, 1.4 * seg(t, 65.55, 65.7) * (1 - seg(t, 66.2, 66.6)), 0), glow=.32 + 1.2 * math.exp(-q * 3) + 1.0 * lock)
    em = .62; xs, W = r.layout(SEMI, "ATLAS", .20); times = (65.25, 65.44, 65.62, 65.81, 66.0)
    for i, ch in enumerate("ATLAS"):
        u = outE((t - times[i]) / .8, 6)
        if u > 0: r.glyph_quad(T((-W / 2 + xs[i]) * em, -.72 - .10 * (1 - u), .9 * (1 - u)), SEMI, ch, em, tuple(WHITE * .95), smooth(u * 1.4), sweep=(1, .25, mix(-3, 4, seg(t, 66.2, 67.6)), .3), sweep_col=tuple(VL * 1.0))
    line(r, T(0, -1.13), "Your browser. Your way.", .215, t, 66.75, font=MED, track=.0, col=lin("#B9B4CC"), stagger=.012, dur=.8)
    line(r, T(0, -1.58), "EXPERIENCE ATLAS.", .098, t, 68.0, font=SEMI, track=.24, col=VL * 1.05, stagger=.016, dur=.8)
    return dict(bloom=.7 + 1.0 * math.exp(-q * 3.6), grain=.010, vig=.32, flash=tuple(VP * .30 * math.exp(-q * 24)), ca=.012 * math.exp(-q * 6), fade=1 - smooth(seg(t, 69.7, 70.8)))

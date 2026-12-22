"""Hook, logo and final lockup, on white."""
from kit import *
TICKS = needle_ticks(); GREY = lin("#6E6A7C")
STEPS = [0, 180, 127, -96, 141, -108, 128]; STEPS += [96 + 5.0 * i for i in range(len(TICKS) - len(STEPS))]
def needle_angle(t):
    a = 16 * math.sin(t * 2.3) * (1 - smooth(seg(t, 1.55, 1.98)))
    for tk, s in zip(TICKS, STEPS):
        if t > tk: a += s * (spring(t - tk, 5.2, .50) if tk < 4.0 else outE((t - tk) / .06, 3))
    return a
WORDS = [("THE INTERNET", 1.94, 2.80), ("DESERVES", 2.94, 3.80), ("BETTER.", 3.94, 99)]
def hook(r, t):
    """A violet needle alone on white. It turns out to be the I of INTERNET, breaks loose and winds the last word up around itself."""
    v = r.asp < 1; r.lights(studio_white(1, tilt=.5 * math.sin(t * .7) - .3), *AMB_W)
    if t >= 5.735: r.camera((0, 0, 8), (0, 0, 0), 30); white(r); return post()
    em = 1.02 if not v else .50; L1 = "THE INTERNET"; xs, W = r.layout(SEMI, L1, -.03); ii = 4; iw = r.font(SEMI).getlength("I") / 360; ch = .727 * em
    lines = [("THE", None), ("INTERNET", 0)] if v else None
    if v: xs2, W2 = r.layout(SEMI, "INTERNET", -.03); xI = (-W2 / 2 + iw / 2) * em
    else: xI = (-W / 2 + xs[ii] + iw / 2) * em
    free = inout(seg(t, 2.80, 3.16), 2.4); push = inE(seg(t, 4.5, 5.74), 2.6); D0, D1 = (4.4, mix(8.5, 8.9, smoother(seg(t, 2.72, 3.1)))) if not v else (5.6, 10.6)
    pull = outE(seg(t, 1.72, 2.5), 5); dist = mix(D0 - .25 * min(t, 1.8), D1 - .22 * (t - 2), pull) - 2.5 * push * (1.25 if v else 1); cx = mix(xI, 0, pull); roll = -5 * (1 - pull) + 2.2 * math.sin((t - 2) * 1.7) * seg(t, 2, 2.4) * (1 - push) + 34 * push
    r.camera((cx + .9 * math.sin(t * .8 - .5) * (1 - push) * mix(.7, 1, pull), .25 * math.cos(t * .9) * (1 - push), dist), (cx, 0, 0), 30, roll=roll, focus=dist, aperture=.045 * (1 - .6 * pull)); white(r)
    base = -ch / 2; k = dict(stagger=.012, dur=.34, out=.12, col=INK, track=-.03); w1 = 1.36 * em if not v else em
    # first word: the I stays empty, the needle stands there
    if t < 3.2:
        def spaced(M, s, em_, skip):
            xs_, W_ = r.layout(SEMI, s, -.03); bc, tc = up_clip(M, -.235 * em_), dn_clip(M, .98 * em_)
            for i, c in enumerate(s):
                if i == skip: continue
                far_ = abs(i - (skip if skip is not None else 1)); u = outE((t - WORDS[0][1] - .016 * far_) / .40, 7); o = inE((t - WORDS[0][2] - .010 * far_) / .16, 4)
                if u > 0 and o < 1: r.glyph_quad(M @ T((-W_ / 2 + xs_[i] + (0 if skip is None else .085 * (1.5 if v else 1) if i > skip else -.03)) * em_, -1.05 * em_ * (1 - u) + 1.05 * em_ * o), SEMI, c, em_, tuple(INK), clip=bc, clip2=tc)
        if v: spaced(T(0, base + 1.10 * em, 0), "THE", em, None); spaced(T(0, base, 0), "INTERNET", em, 0)
        else: spaced(T(0, base, 0), L1, em, ii)
    line(r, T(0, base - (.62 if not v else .75) * 1.0, 0), "DESERVES", w1 if not v else .555, t, WORDS[1][1], WORDS[1][2], **k)
    # last word: rises, then is pulled onto the circle that the needle draws
    by = base - (.62 if not v else .75); w = "BETTER."; e0 = w1 if not v else .70; xs, W = r.layout(SEMI, w, -.03); n = len(w); a0 = WORDS[2][1]; sp = seg(t, 4.6, 5.6)
    if t < 4.56: line(r, T(0, by, 0), w, e0, t, a0, **k)
    else:
        for i, c in enumerate(w):
            u = smoother((t - 4.54 - .02 * i) / .55); th0 = math.radians(150 - i * 360 / n); th = th0 - inE(seg(t, 4.56, 5.735), 3.2) * 23; e2 = mix(e0, .62 if not v else .42, u); rad = mix(1.45, 1.25, sp) if not v else 1.05; px, py = rad * math.cos(th), rad * math.sin(th)
            M = T(mix((-W / 2 + xs[i]) * e0, px, u), mix(by, py, u), 0) @ R("z", math.degrees(th) * u - 90 * u) @ T(-.3 * e2 * u, -.33 * e2 * u); r.glyph_quad(M, SEMI, c, e2, mixv(INK, VI, sp))
    k_ = outE(seg(t, .42, 1.3), 5); s = .72 * em * (1.18 if v else 1); s = mix(s, .98 if not v else .72, smoother(seg(t, 2.85, 3.5))) * k_ ; s = mix(s, 1.0 if not v else .84, sp)
    ny = mix(0, (1.02 if not v else 1.05), free) * (1 - smoother(seg(t, 4.55, 5.2))); nx = mix(xI, 0, free)
    M = T(nx, ny + .035 * (1 - free), .02 + 1.3 * math.sin(math.pi * free)) @ R("y", 34 * math.sin(t * 1.3) * (1 - pull) + 28 * math.sin((t - 3) * 2.1) * free * (1 - push) + 360 * inout(seg(t, 2.78, 3.4), 2.2)) @ R("x", -12 * free * (1 - push)) @ Sc(max(s, .001)); an = needle_angle(t)
    if t > .42: compass_shadow(r, M, an, drop=(.10, -.16, -.4), alpha=.34, ring=0); compass(r, M, an, ring=0, mer=0, glow=.10, light=True, occ=1.0)
    return post(ca=.004 * push)

def violet_hit(r, t, t0, c=(0, 0, 0), D=7.0):
    """the impact on white: the whole frame turns violet and is swallowed by the mark. Returns how violet the picture still is where the ring stands"""
    q = t - t0; R_ = mix(1.55 * D, .0, inout(seg(q, .10, .92), 2.7))
    if R_ > .01: disc(r, T(c[0], c[1], c[2] - .12), R_, VI * 1.02)
    return smooth(seg(R_, .86, 1.2)), R_
def wordmark(r, M, em, t, times, col=INK, track=.10, alpha=1.0, dx=-.55, spin=-90):
    xs, W = r.layout(SEMI, "ATLAS", track)
    for i, ch in enumerate("ATLAS"):
        u = outE((t - times[i]) / .6, 7)
        if u > 0: r.glyph_quad(M @ T((xs[i] + dx * (1 - u)) * em, 0, 0) @ T(.3 * em, 0) @ R("y", spin * (1 - u)) @ T(-.3 * em, 0), SEMI, ch, em, tuple(col), alpha * smooth(u * 1.8))
    return W * em
def logo(r, t):
    v = r.asp < 1; q = t - 6.0; shake = math.exp(-q * 5.5) * .06; sx, sy = shake * math.sin(q * 83), shake * math.cos(q * 71)
    shift = 0 if v else inout(seg(t, 7.62, 8.35), 2.8); dive = inE(seg(t, 9.02, 10.0), 4.2); em = .92 if not v else .74; Wm = r.layout(SEMI, "ATLAS", .06)[1] * em; ox = -(Wm + .46) / 2 * shift
    D = mix(2.7, 6.6, outE(seg(t, 6, 7.2), 5)) * (1.62 if v else 1) + .12 * (t - 7); D *= (1 - dive); cx = mix(0, ox, inout(seg(t, 8.95, 9.7), 2.4)); turn = 540 * math.exp(-q * 2.5) - 30 * math.exp(-q * 1.0) * math.cos(q * 1.3) * (1 - smooth(seg(t, 7.3, 7.9)))
    r.lights(studio_white(1, tilt=-.8 + min(q * .5, 1.1) + 1.4 * math.exp(-q * 2)), *AMB_W)
    cy = .52 * inout(seg(t, 8.9, 9.6), 2.4) if v else 0
    r.camera((cx + sx + (.8 if not v else .2) * math.exp(-q * 1.1), sy + cy + .25 * math.exp(-q), max(D, -.6) + .02), (cx + sx, sy + cy, max(D, -.6) - 3), 30, roll=-14 * math.exp(-q * 2.2) + 150 * dive, focus=max(D, .3), aperture=.03 * (1 - dive)); white(r)
    M = T(ox, 0 if not v else .52) @ R("y", turn) @ R("x", 14 * math.exp(-q * 1.6)); inv, R_ = violet_hit(r, t, 6.0, (ox, 0 if not v else .52, 0), 7.6)
    needle = mark.HEADING + 330 * math.exp(-q * 1.7) * math.cos(q * 6.4) * (1 - smooth(seg(t, 7.2, 7.75)))
    if v: wordmark(r, T(-Wm / 2, -1.36), em, t, (8.0, 8.06, 8.12, 8.18, 8.24), track=.06)
    else: wordmark(r, T(ox + 1.40, -.363 * em), em, t, (7.95, 8.02, 8.09, 8.16, 8.23), alpha=1 - seg(t, 9.45, 9.7), track=.06)
    if inv < 1: compass_shadow(r, M, needle, alpha=.30 * (1 - inv) * (1 - seg(t, 9.3, 9.7)))
    rp = (.0 + q * .62, .06, .9 * math.exp(-q * .9) * (1 - inv) + 1.1 * pulse(t, 7.0, .5), 1); mp = (seg(t, 7.36, 7.95) * 1.2 - .1, .10, 1.0 * seg(t, 7.3, 7.4) * (1 - seg(t, 7.9, 8.3)), 0)
    compass(r, M, needle, rp, mp, glow=.10 + .5 * pulse(t, 7.75, .4), light=True, inv=inv)
    return post(ca=.012 * math.exp(-q * 6))
def final(r, t):
    v = r.asp < 1; q = t - 64.0; amp = 110 * math.exp(-q * 1.55); ang = mark.HEADING + amp * math.cos(q * 2 * math.pi * 1.42)
    if q > 2.375: ang = mark.HEADING + (ang - mark.HEADING) * (1 - smooth((q - 2.2) / .4))
    shake = math.exp(-q * 5.5) * .05; D = (7.6 if not v else 10.8) - .12 * min(q, 6) - 3.2 * math.exp(-q * 3.2); lift = inout(seg(t, 64.7, 65.4), 2.8)
    r.lights(studio_white(1, tilt=-.55 + .16 * q + math.exp(-q * 2)), *AMB_W); r.camera((shake * math.sin(q * 80), shake * math.cos(q * 67), D), (0, 0, 0), 30, focus=D, aperture=.02, roll=20 * math.exp(-q * 2.6)); white(r)
    M = T(0, .85 * lift) @ Sc(mix(1.0, .74, lift)) @ R("y", 360 * math.exp(-q * 2.4)); lock = pulse(t, 66.375, .8); inv, R_ = violet_hit(r, t, 64.0, (0, .85 * lift, 0), 8)
    if inv < 1: compass_shadow(r, M, ang, alpha=.28 * (1 - inv))
    compass(r, M, ang, (.12 + q * .5, .07, .8 * math.exp(-q * 1.1) * (1 - inv) + .9 * lock, 1), glow=.10 + .6 * lock, light=True, inv=inv)
    em = .70; W = r.layout(SEMI, "ATLAS", .12)[1]; wordmark(r, T(-W / 2 * em, -.60), em, t, (65.25, 65.44, 65.62, 65.81, 66.0), track=.12, dx=0)
    line(r, T(0, -1.06), "Your browser. Your way.", .235, t, 66.75, font=MED, track=-.01, col=GREY, stagger=.012, dur=.8)
    line(r, T(0, -1.50), "EXPERIENCE ATLAS.", .092, t, 67.3 if v else 68.0, font=SEMI, track=.22, col=VI, stagger=.016, dur=.8)
    return post(ca=.012 * math.exp(-q * 6), flash=((smooth(seg(t, 68.7, 69.7)) if v else smooth(seg(t, 69.7, 71.2))) * 1.8,) * 3)

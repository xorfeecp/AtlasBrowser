"""Easing, typography and shared looks."""
import math, json, os, sys, numpy as np
from gl import *; import mark
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "audio")); from score import needle_ticks, T as BARS
cl = lambda x, a=0.0, b=1.0: max(a, min(b, x))
seg = lambda t, a, b: cl((t - a) / (b - a)) if b > a else float(t >= a)
mix = lambda a, b, u: a + (b - a) * u
def mixv(a, b, u): return tuple(x + (y - x) * u for x, y in zip(a, b))
def smooth(u): u = cl(u); return u * u * (3 - 2 * u)
def smoother(u): u = cl(u); return u ** 3 * (u * (6 * u - 15) + 10)
def outE(u, k=9.0): u = cl(u); return (1 - math.exp(-k * u)) / (1 - math.exp(-k))         # fast start, long settle
def inE(u, k=6.0): u = cl(u); return (math.exp(k * u) - 1) / (math.exp(k) - 1)
def inout(u, p=3.2): u = cl(u); return u ** p / (u ** p + (1 - u) ** p) if 0 < u < 1 else u
def spring(t, f=3.2, d=.55):
    """0 -> 1 with a controlled overshoot; t in seconds"""
    if t <= 0: return 0.0
    w = 2 * math.pi * f; wd = w * math.sqrt(1 - d * d); return 1 - math.exp(-d * w * t) * (math.cos(wd * t) + d / math.sqrt(1 - d * d) * math.sin(wd * t))
def pulse(t, t0, dec=.25, att=.012): x = t - t0; return 0.0 if x < -att else (1 + x / att if x < 0 else math.exp(-x / dec * 2.2))
VI, VH, VL, VP = lin("#7C3AED"), lin("#8B5CF6"), lin("#A78BFA"), lin("#EDE9FE"); WHITE = np.array([1.0, 1, 1]); INK = lin("#15131F")
SEMI, MED, REG, BOLD = "InterDisplay-SemiBold", "InterDisplay-Medium", "InterDisplay-Regular", "InterDisplay-Bold"
def up_clip(M, y): n = norm(M[:3, 1]); p = (M @ np.array([0, y, 0, 1]))[:3]; return (*n, -float(np.dot(n, p)))
def dn_clip(M, y): a = up_clip(M, y); return tuple(-x for x in a)
def line(r, M, text, em, t, t0, t1=1e9, font=SEMI, track=-.025, col=WHITE, stagger=.022, dur=.55, out=.28, align=0.0, rise=1.05, alpha=1.0, order="lr", sweep=None, twist=0.0, depth=0.0, outdir=1):
    """One line of kinetic type: every letter climbs out of an invisible edge on its own beat and leaves the same way.
    M: line centre (align 0), left (-1) or right (1) edge on the baseline."""
    if t < t0 - .05 or t > t1 + out + len(text) * stagger + .1: return
    xs, W = r.layout(font, text, track); x0 = {0.0: -W / 2, -1.0: 0, 1.0: -W}[float(align)]; n = len(text); base = up_clip(M, -.235 * em); top = dn_clip(M, .98 * em)
    for i, ch in enumerate(text):
        k = {"lr": i, "rl": n - 1 - i, "mid": abs(i - (n - 1) / 2) * 1.4}[order]; u = outE((t - t0 - k * stagger) / dur, 8); v = inE((t - t1 - k * stagger * .5) / out, 4); y = -rise * em * (1 - u) + outdir * rise * em * v
        if u <= 0 or v >= 1: continue
        L = M @ T((x0 + xs[i]) * em, y, depth * (1 - u))
        if twist: L = L @ R("x", twist * (1 - u))
        r.glyph_quad(L, font, ch, em, tuple(col), alpha, clip=base, clip2=top, sweep=sweep[0] if sweep else (1, 0, 0, 1), sweep_col=sweep[1] if sweep else (0, 0, 0))
def plain(r, M, text, em, font=MED, track=-.01, col=WHITE, alpha=1.0, align=0.0):
    xs, W = r.layout(font, text, track); x0 = {0.0: -W / 2, -1.0: 0, 1.0: -W}[float(align)]
    for i, ch in enumerate(text): r.glyph_quad(M @ T((x0 + xs[i]) * em, 0), font, ch, em, tuple(col), alpha)
def studio_dark(k=1.0, tilt=0.0):
    c, s = math.cos(tilt), math.sin(tilt); rot = lambda v: (v[0] * c + v[2] * s, v[1], -v[0] * s + v[2] * c)
    return [(rot((-.5, .75, .6)), (1, 0, 0), .9, .28, (1, .98, 1), 4.6 * k), (rot((.9, .1, .5)), (0, 1, 0), .9, .16, (.84, .80, 1), 3.6 * k), (rot((-1, -.1, .15)), (0, 1, 0), 1.2, .22, (.55, .38, 1), 4.2 * k), ((.1, -.9, .5), (1, 0, 0), 1.3, .12, (.5, .42, .9), 1.4 * k), (rot((0, .25, 1)), (1, 0, 0), .5, .05, (1, 1, 1), 1.0 * k)]
def studio_light(k=1.0): return [((-.4, .9, .5), (1, 0, 0), 1.4, .6, (1, 1, 1), 1.5 * k), ((1, .2, .4), (0, 1, 0), 1.0, .4, (.96, .95, 1), 1.2 * k), ((-1, .1, .3), (0, 1, 0), 1.0, .3, (.9, .87, 1), 1.1 * k), ((0, 0, 1), (1, 0, 0), 1.0, .08, (1, 1, 1), .8 * k)]
def compass(r, M, needle=mark.HEADING, ring_pulse=(0, .06, 0, 1), mer_pulse=(0, .1, 0, 1), glow=.35, ring=1.0, mer=1.0, north=1.0, south=1.0, draw_ring=9.0, draw_mer=9.0, occ=1.0, light=False, bright=1.0):
    pc = tuple(VI * 1.0 + VL * .12); steel = (.52, .50, .56) if not light else (.16, .15, .20); dark = (.24, .22, .30) if not light else (.30, .28, .36)
    if ring > 0: r.draw("ring", M, base=steel, rough=.22, pulse=ring_pulse, pulse_col=pc, coat=.5, draw=draw_ring, alpha=ring, occ=occ * bright)
    if mer > 0: r.draw("meridian", M, base=dark, rough=.28, coat=.35, pulse=mer_pulse, pulse_col=pc, draw=draw_mer, alpha=mer, occ=occ * bright)
    N = M @ T(0, 0, .015) @ R("z", needle)
    if south > 0: r.draw("south", N, base=(.62, .60, .66) if not light else (.2, .19, .25), rough=.2, coat=.5, alpha=south, occ=occ * bright)
    if north > 0: r.draw("north", N, base=tuple(VI * 1.15 + .015), metal=.6, rough=.27, coat=.9, emis=tuple(VI * glow), alpha=north, occ=max(occ, .6) * bright)

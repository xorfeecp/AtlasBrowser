"""Sound design, one layer per visible event. python3 sfx.py <out dir> -> sfx.wav plus single files in library/"""
import sys, os, numpy as np, soundfile as sf
from synth import *; from cues import *
OUT = sys.argv[1]; LIB = OUT + "/library"; os.makedirs(LIB, exist_ok=True); D = 72.0; X = Bus(D); W = Bus(D); lib = {}
hall = room(2.6, .016, 5600, .5, 240, 21); tight_ = room(.5, .003, 7000, .6, 260, 22, .8)
def save(name, x): 
    if name not in lib: lib[name] = 1; p = np.abs(x).max(); sf.write(f"{LIB}/{name}.wav", x / p * .7, SR, subtype="PCM_24")
def P(name, x, t, g=1.0, p=0.0, wet=.12):
    x = st(x); save(name, x); y = x.copy()
    if p: y = np.stack([x[:, 0] * min(1, 1 - p), x[:, 1] * min(1, 1 + p)], 1)
    X.add(y, t, g); W.add(y, t, g * wet)
def tick(k=0, f=3100):
    n = n_(.05); t = np.arange(n) / SR; r = rng(k); x = sum(np.sin(2 * np.pi * f * m * (1 + r.normal(0, .01)) * t) * perc(n, d) * g for m, d, g in ((1, .018, 1), (1.83, .010, .6), (2.7, .006, .5))) + hp(noise(n, k, False), 3500) * perc(n, .003) * 1.4 + np.sin(2 * np.pi * 420 * t) * perc(n, .012) * .6; return x * .4
def whoosh(dur=.5, f0=300, f1=3000, at=.6, seed=0, q=1.1, body=.4, spin=0.0):
    n = n_(dur); u = np.arange(n) / n; e = np.where(u < at, (u / at) ** 2.2, np.exp(-(u - at) / (1 - at) * 4.2) * (1 - (u - at) / (1 - at))); c = f0 * (f1 / f0) ** (1 - np.abs(u - at) / max(at, 1 - at)); w = noise(n, seed)
    x = svf(w, c, q, "bp") * 1.5 + lp(w, 260) * body * 2.2; a = (u - .5) * 1.4; x = np.stack([x[:, 0] * (1 - .55 * a), x[:, 1] * (1 + .55 * a)], 1); 
    if spin: x *= (.55 + .45 * np.sin(2 * np.pi * np.cumsum(np.linspace(3, spin, n)) / SR))[:, None]
    return x * e[:, None]
def lock(k=0, size=1.0):
    n = n_(.32); t = np.arange(n) / SR; r = rng(40 + k); x = np.sin(2 * np.pi * (118 / size) * t * (1 + .5 * np.exp(-t / .006))) * perc(n, .085 * size) * 1.1
    for i, f in enumerate((910, 1730, 2680, 4120, 5900)): x += np.sin(2 * np.pi * f * (1 + r.normal(0, .02)) / size ** .5 * t) * perc(n, .05 / (1 + i * .5)) * .22
    c = np.zeros(n); j = n_(.022); c[:n - j] = 0; x += hp(noise(n, k, False), 1800) * perc(n, .008) * .9; y = tick(k, 2300); x[j:j + len(y)] += y * .8; return pan(sat(x * .8, 1.4), r.uniform(-.3, .3))
def key(down=True, k=0, size=1.0):
    n = n_(.26); t = np.arange(n) / SR; b = np.sin(2 * np.pi * (142 if down else 235) / size * t * (1 + .4 * np.exp(-t / .004))) * perc(n, .060 if down else .035) * (1.3 if down else .5); m = bp(noise(n, 70 + k, False), 700, 3200) * perc(n, .016) * 1.6; c = hp(noise(n, 71 + k, False), 4200) * perc(n, .005) * .9
    s = np.sin(2 * np.pi * 2480 * t) * perc(n, .07) * .05; return sat(st((b + m + c + s) * (1 if down else .6)), 1.3)
def typ(k): 
    r = rng(200 + k); n = n_(.07); t = np.arange(n) / SR; f = r.uniform(.9, 1.12); return pan((bp(noise(n, 200 + k, False), 1100 * f, 5200 * f) * perc(n, .010) * 1.4 + np.sin(2 * np.pi * 310 * f * t) * perc(n, .014) * .5) * r.uniform(.75, 1), r.uniform(-.25, .25))
def blip(f0, f1, d=.10, k=0): n = n_(d * 1.6); t = np.arange(n) / SR; f = f0 + (f1 - f0) * (1 - np.exp(-t / (d * .25))); return st(np.sin(2 * np.pi * np.cumsum(f) / SR) * perc(n, d, .003) * .5 + np.sin(4 * np.pi * np.cumsum(f) / SR) * perc(n, d * .5, .003) * .12)
def popup(k=0): x = np.zeros((n_(.34), 2)); a = blip(260, 620, .16); x[:len(a)] += a; w = whoosh(.30, 900, 5200, .35, 90 + k, .9, .1); x[:len(w)] += w * .7; return x
def toggle(on=True): x = np.zeros((n_(.22), 2)); a, b = tick(5, 2500), blip(520, 780, .07) if on else blip(660, 430, .07); x[:len(a)] += st(a) * .9; x[n_(.03):n_(.03) + len(b)] += b; return x
def shimmer(d=1.4, base=1174.7, seed=0, up=True):
    r = rng(seed); x = np.zeros((n_(d + .6), 2))
    for i in range(26): u = (i + r.random()) / 26; f = base * 2 ** (r.choice([0, 2, 7, 9, 12, 14, 19]) / 12) * (1 if r.random() < .6 else 2); y = pan(perc(n_(.35), .3, .004) * np.sin(2 * np.pi * f * np.arange(n_(.35)) / SR), r.uniform(-.8, .8)); j = n_((u if up else 1 - u) * d); x[j:j + len(y)] += y * .06 * math.sin(math.pi * u) ** .6
    return x
def data(d=.5, seed=0):
    r = rng(300 + seed); x = np.zeros((n_(d + .1), 2)); tt = 0
    while tt < d: l = r.choice([.012, .018, .03]); y = pan(np.sin(2 * np.pi * r.choice([1244, 1864, 2489, 3729, 4978]) * np.arange(n_(l)) / SR) * np.hanning(n_(l)), r.uniform(-.7, .7)); j = n_(tt); x[j:j + len(y)] += y * .10; tt += r.choice([.03125, .0625])
    return x
def sweep_tone(d, m0, m1, seed=0): n = n_(d + .4); f = curve([(0, float(mtof(m0))), (d, float(mtof(m1)))], n, "exp"); return svf(supersaw(f, d + .4, 5, 8, seed)[:n], curve([(0, 600), (d * .7, 5200), (d + .4, 700)], n, "exp"), 2.0, "bp") * adsr(n, d * .5, .3, .8, .35, d)[:, None]
def thud(f=52, d=.5): n = n_(d * 1.3); t = np.arange(n) / SR; return st(sat(np.sin(2 * np.pi * np.cumsum(f * (1 + 1.6 * np.exp(-t / .02))) / SR) * perc(n, d), 1.6)) + lp(noise(n, 88), 700) * perc(n, .04)[:, None] * .7

# ---- hook
P("needle_appear", shimmer(1.2, 1174.7, 1), .35, .55, wet=.6)
for i, t in enumerate(TICKS): P(f"ratchet_{i%4}", tick(i % 4, 2500 + 34 * i), t, .16 + .010 * i, .35 * math.sin(i * 1.3), .25)
for i, t in enumerate((2.0, 3.0, 4.0)): P(f"word_rise_{i}", whoosh(.42, 240, 1700, .45, 10 + i, .9), t - .16, .20, wet=.2)
P("needle_spin", whoosh(1.55, 180, 4200, .97, 14, 1.2, .5, 17), 4.2, .62, wet=.12); P("needle_stop", lock(1, .9), 5.735, .50, wet=.5)
# ---- logo
P("logo_steel", metal(392, 2.6, 31, 1.13, 26), 6.0, .55, wet=.5); P("logo_glass", hp(metal(1244, 1.8, 32, .7, 18), 1500), 6.0, .5, wet=.6); P("logo_air", whoosh(1.4, 400, 6500, .06, 33, .7, .2), 5.96, .5, wet=.4)
P("light_ring", sweep_tone(.7, 74, 86, 1), 7.0, .085, wet=.7); P("light_meridian", sweep_tone(.55, 81, 88, 2), 7.375, .075, wet=.7); P("needle_lock", lock(2, 1.2), 7.75, .42, wet=.35)
for i in range(5): P(f"letter_{i%3}", tick(10 + i % 3, 2100 + 120 * i), 7.99 + .07 * i, .22, -.4 + .2 * i, .3)
P("dive", whoosh(1.7, 120, 3800, .62, 34, .8, .9), 8.95, .62, wet=.2)
# ---- assembly
A = ASSEMBLE
for i, (t, s) in enumerate(((A["plate"], 1.5), (A["page"], 1.25), (A["sidebar"], 1.05), (A["toolbar"], .95), (A["address"], .85))): P(f"panel_fly_{i}", whoosh(.46, 260, 2600 + 300 * i, .86, 40 + i, 1.0, .5), t - .40, .34, (-1) ** i * .4, .15); P(f"panel_lock_{i}", lock(i, s), t, .62, wet=.22)
for i, t in enumerate(A["rows"]): P(f"row_{i%4}", tick(20 + i % 4, 1900 + 140 * i), t, .34, -.35, .2)
for i, t in enumerate(A["buttons"]): P(f"button_{i%3}", blip(700 + 90 * i, 980 + 90 * i, .05), t, .20, .35, .25)
P("title_rise", whoosh(.6, 220, 2400, .5, 46), A["title"] - .2, .26, wet=.25); P("orbit", whoosh(2.2, 110, 1500, .86, 47, .8, 1.0), 15.9, .52, wet=.15)
# ---- workspace
P("theme_flip", toggle(True), 18.0, .5, wet=.2)
for i, t in enumerate(SPACES): P(f"card_slide_{i}", whoosh(.34, 420, 3600, .55, 50 + i, 1.0, .35), t - .10, .34, (-1) ** i * .5, .15); i and P(f"card_lock_{i%2}", lock(8 + i % 2, .8), t + .12, .30, wet=.2)
P("zoom_in", whoosh(.6, 200, 2600, .75, 54), 19.65, .36, wet=.15)
for i, t in enumerate(TABS): P(f"tab_snap_{i%3}", tick(30 + i % 3, 1500 + 120 * i), t, .34, -.2, .2); P("tab_soft", blip(300, 420, .05), t, .16)
for i, t in enumerate(SPLIT): P(f"split_slice_{i}", whoosh(.22, 1800, 7500, .8, 58 + i, 1.3, .1), t - .17, .36, wet=.15); P(f"split_lock_{i}", lock(12 + i, 1.0), t + .02, .55, wet=.2); i and P("split_lock_b", lock(14, .8), t + .14, .32, .3, .2)
for i, t in enumerate(LAYOUTS): P(f"layout_{i%2}", whoosh(.26, 500, 4200, .5, 62 + i % 2, 1.0, .25), t - .06, .30, (-1) ** i * .4, .12); P("layout_tick", tick(36, 1700), t + .10, .26)
# ---- palette
P("key_ctrl", key(True, 0, 1.15), KEYS["ctrl"], 1.0, -.2, .25); P("key_k", key(True, 1, 1.0), KEYS["k"], 1.1, .2, .3); P("key_up", key(False, 2), KEYS["up"], .5, 0, .2); P("key_glow", shimmer(1.0, 587.3, 5), KEYS["k"], .55, wet=.6)
P("palette_open", popup(1), KEYS["open"] - .05, .62, wet=.3); P("palette_morph", whoosh(.55, 300, 4800, .8, 70), KEYS["open"] - .45, .34, wet=.15)
j = 0
for q, s, t in QUERIES:
    if q != "pal-google": P("clear", whoosh(.16, 2400, 6500, .5, 72, 1.2, 0), t - .09, .22)
    for i in range(len(s)): P(f"type_{j%6}", typ(j % 6), t + i * CHAR, .42, 0, .10); j += 1
    P("result", blip(880, 1320, .09), t + len(s) * CHAR + .03, .26, .2, .35)
P("cascade", data(.9, 3), 32.9, .7, wet=.35); P("cascade_air", whoosh(1.0, 300, 5200, .9, 74, .9, .6), 33.0, .42, wet=.15)
# ---- modes
P("minimal_bloom", shimmer(1.6, 1760, 9), 34.0, .35, wet=.8); P("minimal_soft", thud(48, .7), 34.0, .35, wet=.3); P("minimal_word", whoosh(.7, 500, 2200, .5, 80, .8, .05), 35.4, .10, wet=.5)
P("balanced_in", whoosh(.8, 200, 3200, .8, 81), 37.35, .42, wet=.2); P("balanced_lock", lock(16, 1.2), 38.0, .5, wet=.25)
for i, t in enumerate((38.5, 39.0, 39.5, 40.0)): P(f"module_{i%2}", popup(2 + i % 2), t - .03, .26, (-1) ** i * .45, .25)
P("premium_in", whoosh(1.0, 140, 4200, .86, 83, .8, .9), 41.15, .60, wet=.2); P("premium_steel", metal(330, 1.8, 35, 1.0, 20), 42.0, .30, wet=.5)
for i in range(4): P(f"premium_panel_{i%3}", lock(20 + i % 3, .9), 42.0 + .25 * (i + 1), .34, (-1) ** i * .5, .22)
for i, t in enumerate(PREMIUM): P(f"look_turn_{i%2}", whoosh(.40, 320, 4600, .62, 120 + i % 2, 1.0, .5), t - .22, .46, (-1) ** i * .4, .15); P(f"look_lock_{i%2}", lock(26 + i % 2, 1.1), t + .10, .40, wet=.2)
# ---- details
for i, (k, t) in enumerate(DETAILS):
    if k in ("light", "dark"): P(f"switch_{k}", toggle(k == "light"), t, .72, wet=.2); P("switch_wipe", whoosh(.24, 700, 5200, .45, 90, 1.0, .2), t - .06, .30, (-1) ** i * .5)
    elif k != "themes": P(f"detail_{k}", popup(4 + i), t - .03, .5, (-1) ** i * .3, .25); P("detail_cut", whoosh(.20, 900, 5600, .8, 91 + i % 2, 1.1, .2), t - .17, .30, (-1) ** i * .4)
for i in range(6): P("pause_play", tick(50, 1300), 48.5, .3) if i == 0 else None
P("shield", metal(880, .7, 41, .8, 12), 51.0, .16, wet=.4); P("meter", data(.6, 7), 52.15, .55, wet=.2)
for i, t in enumerate(PRESETS): P(f"preset_{i%3}", blip(520 * 2 ** (i / 6), 700 * 2 ** (i / 6), .06), t, .34, (-1) ** i * .5, .2); P("preset_tick", tick(60, 2200 + 150 * i), t, .30)
# ---- climax
for i, t in enumerate((54.35, 54.9, 55.5, 56.0, 56.6, 57.2, 57.7, 58.6, 59.2, 59.8)): P(f"flyby_{i%5}", whoosh(.62, 160, 1500 + 420 * (i % 5), .5, 100 + i % 5, .85, 1.1), t - .31, .40, (-1) ** i * .8, .12)
P("world_flip", whoosh(.9, 260, 6200, .55, 108, .8, .6), 57.6, .5, wet=.2); P("globe_lock", lock(24, 1.5), 58.02, .50, wet=.4); P("needle_out", whoosh(.5, 700, 5200, .35, 111, 1.0, .1, 9), 60.85, .30, wet=.3)
P("gather", whoosh(2.1, 140, 5200, .97, 109, .9, .9, 11), 59.95, .60, wet=.15); P("hang_steel", metal(262, 1.7, 43, .9, 18), 62.0, .30, wet=.6); P("collapse", whoosh(.95, 200, 6800, .97, 110, 1.0, .5, 22), 63.02, .55, wet=.1)
# ---- final
P("logo_steel", metal(392, 2.6, 31, 1.13, 26), 64.0, .50, wet=.5); P("logo_glass", hp(metal(1244, 1.8, 32, .7, 18), 1500), 64.0, .5, wet=.6); P("logo_air", whoosh(1.4, 400, 6500, .06, 33, .7, .2), 63.96, .5, wet=.4)
for i in range(6): P(f"ratchet_{i%4}", tick(i % 4, 2300), 64.0 + (i + 1) * .352, .30 * .72 ** i, .5 * (-1) ** i, .4)
P("north", lock(2, 1.3), 66.375, .34, wet=.6); P("light_ring", sweep_tone(.7, 74, 86, 1), 66.3, .07, wet=.8); P("tail", shimmer(2.2, 1174.7, 12, False), 66.4, .40, wet=.9)
out = X.x + hp(verb(W.x, hall, False)[:len(X.x)], 160) * .9
sf.write(f"{OUT}/sfx_raw.wav", out.astype("f4"), SR, subtype="FLOAT"); print(len(lib), "sounds, peak", round(float(np.abs(out).max()), 2))

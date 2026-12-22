"""Original score for the Atlas trailer. python3 music.py <out dir>  ->  stems and mix_music.wav"""
import sys, os, numpy as np, soundfile as sf
from synth import *; import synth as S, sampler as O
from score import *
OUT = sys.argv[1]; os.makedirs(OUT, exist_ok=True); D = DUR + 1.0; N = n_(D)
hall = room(3.4, .024, 4600, .42, 170, 1); big = room(6.0, .034, 3600, .36, 120, 2, 1.15); plate = room(1.7, .008, 7600, .62, 300, 3); small = room(.7, .004, 6500, .6, 220, 4)
B = {k: Bus(D) for k in "kick drums perc bass sub pad arp lead orch fx".split()}
SEND = {k: Bus(D) for k in "hall big plate small".split()}
def put(bus, x, t, g=1.0, hall_=0, big_=0, plate_=0, small_=0):
    B[bus].add(x, t, g)
    for k, v in (("hall", hall_), ("big", big_), ("plate", plate_), ("small", small_)):
        if v: SEND[k].add(x, t, g * v)
KICKS = []
def K(t, g=1.0, **kw): put("kick", kick(**kw), t, g, small_=.05); KICKS.append(t)
K_ = dict(); SN = snare(); SN2 = snare(172, .30, 1.1, 9); CL = clap(); HATS = [hat(.038, 30 + i, 1 + .02 * i) for i in range(6)]; OH = hat(.22, 40, open_=True); SH = [shaker(.055, 50 + i) for i in range(4)]; RIM = rim(1)
TOMS = {f: [tom(f, .75, f + i) for i in range(2)] for f in (62, 78, 98, 124)}
R = rng(77)
hum = lambda s=.004: float(R.normal(0, s))

# ================================================================= 0-6 s  hook: a needle looking for north
n = n_(6.4); t = np.arange(n) / SR
air = svf(pink(n, 1), curve([(0, 260), (3, 700), (5.75, 5200), (6.4, 5200)], n, "exp"), 1.4, "bp") * curve([(0, 0), (1.6, .10), (4, .16), (5.72, .55), (5.78, 0), (6.4, 0)], n)[:, None]
put("fx", air, 0, .5, hall_=.35)
drone = st(np.sin(2 * np.pi * 36.71 * t) * .8 + np.sin(2 * np.pi * 73.42 * t + .6 * np.sin(2 * np.pi * .21 * t)) * .32) * curve([(0, 0), (2.2, .55), (5.4, .8), (5.74, .9), (5.8, 0), (6.4, 0)], n)[:, None]
put("sub", drone, 0, .42)
glassy = strings([74, 81, 88], 5.0, a=3.4, r=.5, cut=7000, seed=3, vib=5, hold=5.2); put("pad", hp(glassy, 500), .6, .16, big_=.9)
low = svf(supersaw(36.71, 6.0, 5, 9, 4), curve([(0, 70), (3, 130), (5.6, 1500), (6, 1500)], n_(6.0), "exp"), 1.6) * curve([(0, 0), (2.5, .1), (5.0, .5), (5.72, 1.0), (5.77, 0), (6, 0)], n_(6.0))[:, None]; put("bass", low, 0, .30, hall_=.15)
for tt, m, v in ((.5, 74, .55), (2.0, 81, .34), (3.5, 74, .30), (4.5, 81, .26)):
    b = bell(float(mtof(m)), 3.4, .8, m); put("lead", b + delay(b, .375, .42, 5)[:len(b)], tt, v, big_=.8)
for k, tt in enumerate((2.0, 3.0, 4.0, 4.5, 5.0, 5.25, 5.5)): put("kick", lp(kick(110, 40, .5, .12, 1.3), 900), tt, .34 + .05 * k, hall_=.22)
# riser: two octaves in two seconds, plus the hit's own room played backwards
m_ = n_(2.3); f = curve([(0, 110), (2.3, 880)], m_, "exp"); ris = svf(supersaw(f, 2.3, 7, 22, 5), curve([(0, 300), (2.3, 9000)], m_, "exp"), 1.2, "bp") * (np.linspace(0, 1, m_) ** 2.4)[:, None]; put("fx", ris, 3.45, .30, hall_=.3)

# ================================================================= 6-10 s  the hit and the theme
def HIT(tt, g=1.0, root=26, major=False, long=3.2):
    put("sub", subdrop(118, 29.5, long), tt, .95 * g); put("kick", kick(210, 41, .75, .9, 2.6), tt, 1.05 * g, big_=.12); KICKS.append(tt)
    put("fx", braam(root, long * .95, 7), tt, .50 * g, big_=.30, hall_=.15)
    cr = hp(noise(n_(3.4), 61), 1500) * perc(n_(3.4), 3.0, .001, .62)[:, None]; put("fx", shelf(cr, 6500, -4), tt, .15 * g, big_=.35)
    put("fx", metal(146.8, 3.8, 9, .92), tt, .42 * g, big_=.55); put("fx", lp(noise(n_(.5), 62), 420) * perc(n_(.5), .3)[:, None], tt, 1.0 * g, big_=.25)
    for i, f_ in enumerate((62, 78)): put("perc", TOMS[f_][0], tt, .6 * g, big_=.3)
def SWELL(tt, dur, g=1.0, src=None):
    """reverse room: the coming hit heard backwards"""
    s = verb(st(np.r_[hp(noise(n_(.12), 63, False), 500) * perc(n_(.12), .08), np.zeros(10)]) + 0, big, True)[:n_(dur)]; s /= np.abs(s).max(); s = s[::-1] * (np.linspace(0, 1, len(s)) ** 1.6)[:, None]; put("fx", s, tt - dur, g)
SWELL(5.985, 1.5, .40); HIT(6.0, 1.0)
def THEME(tt, notes, steps, g=1.0, oct=12, long=3.4, piano=True, big_=.55):
    for k, (m, s) in enumerate(zip(notes, steps)):
        L = long if k == len(notes) - 1 else long * .72; b = bell(float(mtof(m + oct)), L, 1.0, 3 * m) + .5 * bell(float(mtof(m)), L, .6, m)
        put("lead", b, tt + s, .50 * g * (1 + .10 * k), big_=big_, plate_=.15)
    if piano: put("lead", O.play([(O.PIANO, m + o, s, 3.0, 74 + 5 * k) for k, (m, s) in enumerate(zip(notes, steps)) for o in (0, 12)], 6.5), tt, .62 * g, hall_=.45, big_=.2)
STEPS = [0, .375, .75, 1.0]
THEME(7.0, MOTIF, STEPS, 1.0)
put("orch", O.play([(O.STRINGS, x, 0, 3.9, 66) for x in (38, 50, 57, 62, 64, 69)] + [(O.HORNS, x, 0, 2.6, 58) for x in (50, 57)], 6), 6.02, .85, big_=.5)
put("pad", strings([50, 57, 62, 64, 69], 3.8, a=.03, r=.9, cut=2600, seed=9), 6.0, .34, big_=.4)

# ================================================================= 10-18 s  the window comes together
PAT = [0, 2, 1, 3, 2, 4, 3, 1, 0, 2, 4, 3, 1, 3, 2, 4]            # 16ths over the chord
def ARP(b0, b1, cut0, cut1, g0, g1, d=.34, res=1.3, dly=.30, oct=12, every=1, gate=None):
    for b in range(b0, b1):
        root, v = CH[b]; notes = v + [v[0] + 12]
        for i in range(0, 16, every):
            if gate and not gate[i % len(gate)]: continue
            tt = T(b, i / 4); u = (tt - T(b0)) / (T(b1) - T(b0)); m = notes[PAT[i]] + oct; ac = 1.0 if i % 4 == 0 else .72 if i % 2 == 0 else .58
            p = pluck(float(mtof(m)), d, cut0 * (cut1 / cut0) ** u, (b * 16 + i) % 12, res) ; put("arp", pan(p, .55 * math.sin(i * 1.9)) * .5 + p * .5, tt, (g0 + (g1 - g0) * u) * ac, hall_=dly, plate_=.1)
ARP(5, 9, 500, 3600, .22, .36)
for b in range(5, 9):
    r, v = CH[b]; put("pad", strings([r + 12] + v, 2.0, a=.5, r=.5, cut=1500 + 700 * (b - 5), seed=20 + b), T(b), .22 + .03 * (b - 5), hall_=.35)
    put("orch", O.play([(O.STRINGS, x, 0, 2.05, 46 + 8 * (b - 5)) for x in [r + 12, v[0], v[2], v[3] + 0]] + [(O.CELLO, r, 0, 2.05, 60)], 3), T(b), .62, hall_=.4)
    s = n_(1.9); put("sub", st(np.sin(2 * np.pi * float(mtof(r if r < 40 else r - 12)) * np.arange(s) / SR)) * adsr(s, .02, 1, .8, .2)[:, None], T(b), .40)
    for i in range(16):
        if b >= 6 and (i % 2 == 0 or b == 8): put("perc", SH[i % 4], T(b, i / 4) + hum(.002), (.16 if i % 4 == 2 else .09) * (1 + .3 * (b - 6)), plate_=.1)
for tt in (10, 11, 12, 13): put("kick", lp(kick(130, 43, .4, .3, 1.6), 2200), tt, .55); KICKS.append(tt)
for i in range(7): K(14 + i * .5, .62 + .03 * i)
for i in range(8): put("drums", RIM, 14.25 + i * .5 + hum(.002), .16, hall_=.25)
def ROLL(t0, t1, g0, g1, div=.125, dbl=None):
    tt = t0; k = 0
    while tt < t1 - .01:
        u = (tt - t0) / (t1 - t0); s = hp(SN, 200 + 500 * (1 - u)); put("drums", s, tt, (g0 + (g1 - g0) * u ** 1.4) * (1 if k % 2 == 0 else .72), plate_=.25, hall_=.1); d = div / 2 if dbl and tt >= dbl else div; tt += d; k += 1
def NOISE_RISE(t0, t1, g=1.0, f0=400, f1=11000):
    m = n_(t1 - t0); x = svf(noise(m, int(t0 * 10)), curve([(0, f0), (t1 - t0, f1)], m, "exp"), 1.5, "bp") * (np.linspace(0, 1, m) ** 2.2)[:, None]; put("fx", x, t0, .55 * g, hall_=.25)
ROLL(16.0, 17.75, .06, .38, .25, 17.0); NOISE_RISE(15.5, 17.75, .8); SWELL(17.99, 1.0, .30)

# ================================================================= the groove
def BASS(b, pattern, g=1.0, cut=900, drive=2.2, oct=0):
    """pattern: [(16th, length in 16ths, semitone offset, accent)]"""
    r = CH[b][0] + oct
    for i, l, o, a in pattern:
        dur = l * .125; m = n_(dur + .05); f = float(mtof(r + o)); f = f * 2 if f < 40 else f; e = adsr(m, .004, .16, .62, .035, dur - .012); te = perc(m, .30, .001, .9)
        x = supersaw(f, dur + .05, 5, 11, 3 + i, .6)[:m] + .7 * supersaw(f / 2 if f > 70 else f, dur + .05, 1, 0, 1, 0)[:m]; x = svf(x, 110 + cut * a * te ** 1.5, 1.5); x = sat(x * 1.1, drive) * e[:, None]; put("bass", hp(x, 62), T(b, i / 4), .40 * g * (.75 + .25 * a), small_=.06)
        fs = f if f < 62 else f / 2; put("sub", st(np.sin(2 * np.pi * fs * np.arange(m) / SR)) * e[:, None], T(b, i / 4), .46 * g)
P_A = [(0, 3, 0, 1), (3, 3, 0, .7), (6, 2, 12, .9), (8, 2, 0, .8), (11, 3, 0, 1), (14, 2, 7, .7)]
P_B = [(0, 3, 0, 1), (3, 2, 0, .7), (6, 2, 12, .8), (10, 2, 0, .9), (12, 2, 3, .8), (14, 2, 7, .9)]
def DRUMS(b, kicks=(0, 6, 10), snares=(4, 12), hats=1.0, g=1.0, open_=(14,), ghosts=(7, 15), clap_=True, perc_=True):
    for i in kicks: K(T(b, i / 4), .98 * g if i == 0 else .86 * g)
    for i in snares: put("drums", SN2, T(b, i / 4), .74 * g, plate_=.22, hall_=.08); clap_ and put("drums", CL, T(b, i / 4) + .004, .34 * g, plate_=.3)
    for i in ghosts: put("drums", hp(SN, 400), T(b, i / 4) + hum(.003), .10 * g, plate_=.2)
    for i in range(16):
        if hats and i not in open_: put("drums", HATS[(b * 5 + i) % 6], T(b, i / 4) + (.006 if i % 2 else 0) + hum(.0015), hats * g * (.30 if i % 4 == 2 else .20 if i % 4 == 0 else .13), small_=.08)
    for i in open_: hats and put("drums", OH, T(b, i / 4), .20 * g * hats, plate_=.1)
    if perc_:
        for i, f_ in ((3, 124), (9, 98), (11, 78)): put("perc", TOMS[f_][b % 2], T(b, i / 4) + hum(.003), .22 * g, hall_=.25)
def STABS(b, hits=(0, 3, 6, 11), cut=2600, g=1.0, seed=0):
    r, v = CH[b]
    for i in hits:
        m = n_(.42); x = sum(supersaw(float(mtof(q)), .42, 7, 15, seed + q) for q in v) * .4; e = perc(m, .30, .002)
        x = svf(x[:m], 260 + cut * e ** 1.7, 1.2) * e[:, None]; x = peak(x, 1400, 2, 1); put("pad", x, T(b, i / 4), .30 * g, hall_=.28, plate_=.15)
def CRASH(tt, g=1.0): c = hp(noise(n_(2.6), 71), 3200) * perc(n_(2.6), 2.2, .001, .6)[:, None]; put("drums", shelf(c, 9000, -3), tt, .16 * g, hall_=.3)
def FILL(tt, g=1.0):
    for k, (o, f_) in enumerate(((0, 124), (.125, 124), (.25, 98), (.375, 78), (.4375, 78))): put("perc", TOMS[f_][k % 2], tt + o, (.42 + .06 * k) * g, hall_=.25)

# 18-26 s workspace: each bar is a new arrangement of the window
put("fx", braam(38, 1.4, 21, 1800), 18.0, .26, hall_=.3); CRASH(18.0)
put("sub", subdrop(90, 36.7, 1.0), 18.0, .5)
for b in range(9, 13):
    DRUMS(b, (0, 6, 10) if b % 2 else (0, 3, 6, 10), g=.96); BASS(b, P_A if b % 2 else P_B); STABS(b, seed=b)
    r, v = CH[b]; put("pad", strings([x for x in v] + [v[1] + 12], 2.0, a=.12, r=.25, cut=3000, seed=40 + b), T(b), .15, hall_=.35)
ARP(9, 13, 2600, 4200, .20, .24, .26)
for k, (m, s) in enumerate(zip([62, 69, 76, 77, 76, 72], [0, .75, 1.5, 2.0, 3.0, 3.5])): put("lead", bell(float(mtof(m + 12)), 1.8, 1, k), 22 + s, .22, hall_=.5, plate_=.2)
FILL(25.5, .9); SWELL(25.99, .8, .22)

# 26-34 s palette: one key, then precision
put("sub", subdrop(100, 32, 2.2), 26.0, .85); put("kick", kick(190, 40, .7, 1.0, 2.6), 26.0, 1.0, hall_=.15); KICKS.append(26.0); put("fx", metal(293.7, 2.2, 13, 1.1), 26.0, .22, big_=.5)
put("orch", O.play([(O.PIZZ, CH[b][1][k % 4] + 12, (b - 13) * 2 + i * .125, .12, 74 + (12 if i % 4 == 0 else 0)) for b in range(13, 17) for k, i in enumerate(range(16)) if (i in (0, 3, 6, 8, 11, 14) or b > 14)], 9), 26.0, .95, hall_=.35)
for b in range(13, 17):
    r, v = CH[b]
    for i in range(16):
        if (b, i) != (13, 0): put("drums", HATS[i % 6], T(b, i / 4), (.20 if i % 4 == 0 else .10) * (.8 if b == 13 else 1), small_=.1)
    if b >= 14: put("drums", SN2, T(b, 2), .66, plate_=.3, hall_=.15); put("drums", CL, T(b, 2), .3, plate_=.3); K(T(b), .9); K(T(b, 2.75), .7) if b == 15 else None
    if b == 13: put("drums", RIM, T(b, 2), .30, hall_=.4); put("drums", RIM, T(b, 3.5), .2, hall_=.4)
    BASS(b, [(0, 6, 0, .7), (8, 3, 0, .6), (12, 3, 7, .6)] if b < 15 else P_A, .9, 700)
    put("pad", strings([r + 12] + v, 2.0, a=.25, r=.4, cut=1500 + 500 * (b - 13), seed=60 + b), T(b), .20, hall_=.4)
ARP(15, 17, 1800, 5200, .20, .30, .24); K(T(16, 1.5), .8); K(T(16, 2.5), .8)
ROLL(33.0, 33.75, .10, .34, .125, 33.5); NOISE_RISE(32.0, 33.8, .55); SWELL(33.99, .7, .18)

# 34-38 s minimal: almost nothing
put("kick", lp(kick(120, 41, .6, .2, 1.4), 1500), 34.0, .8, hall_=.2); KICKS.append(34.0); put("sub", subdrop(60, 36.7, 3.4, 1.1), 34.0, .42)
THEME(34.5, [62, 69, 76], [0, .5, 1.0], .62, 12, 3.2, True, .7); THEME(36.5, [77, 76, 69], [0, .5, 1.0], .46, 12, 2.6, True, .7)
for i in range(8): put("drums", RIM, 34.5 + i * .5, .055, hall_=.6)
put("pad", hp(strings([74, 76, 81], 3.6, a=1.2, r=.6, cut=6000, seed=80, vib=6), 500), 34.2, .10, big_=.8)
SWELL(37.99, .9, .16)
# 38-42 s balanced: warm, everyday, moving
for b in (19, 20):
    DRUMS(b, (0, 6, 10), hats=.9, g=.86, perc_=False); BASS(b, P_A, .92, 620, 1.7); r, v = CH[b]
    put("orch", O.play([(O.STRINGS, x, 0, 2.0, 62) for x in [r + 12] + v] + [(O.PIANO, x + 12, i * .125, .5, 62 + (10 if i == 0 else 0)) for i in (0, 3, 6, 11, 14) for x in v[1:]], 3), T(b), .72, hall_=.35)
    STABS(b, (0, 3, 6, 11), 1500, .55, b)
CRASH(38.0, .6); FILL(41.5, .7); SWELL(41.99, .7, .2); NOISE_RISE(41.0, 41.95, .35)
# 42-46 s premium: wide and tall
put("sub", subdrop(95, 32.7, 1.4), 42.0, .6); put("fx", braam(31, 1.8, 23, 2200), 42.0, .30, big_=.3); CRASH(42.0)
for b in (21, 22):
    DRUMS(b, (0, 3, 6, 10), g=.98); BASS(b, P_B); STABS(b, (0, 3, 6, 8, 11, 14), 3200, .8, b); r, v = CH[b]
    for i in (0, 6, 10, 12, 14): put("perc", TOMS[62 if i % 4 == 0 else 78][i % 2], T(b, i / 4), .36, hall_=.3)
ARP(21, 23, 3000, 5200, .24, .30, .26)
MEL = [(74, 0, .75), (76, .75, .75), (77, 1.5, .5), (79, 2.0, .75), (76, 2.75, .75), (72, 3.5, .5)]
put("orch", O.play([(O.STRINGS, m + o, s, l + .06, 92) for m, s, l in MEL for o in (0, -12)] + [(O.HORNS, m - 12, s, l, 78) for m, s, l in MEL], 5), 42.0, 1.05, hall_=.45)
for m, s, l in MEL: put("lead", strings([m, m - 12], l, a=.05, r=.18, cut=6500, seed=m), 42.0 + s, .24, hall_=.4)

# 46-54 s details: pulse, one accent for every beat, constant climb
OST = [0, 0, 3, 0, 2, 0, 3, 2, 0, 0, 3, 0, 2, 3, 4, 3]
ev = []
for b in range(23, 27):
    r, v = CH[b]; q = v + [v[0] + 12]
    for i in range(16): ev.append((O.STRINGS, q[OST[i]], (b - 23) * 2 + i * .125, .10, 88 + (22 if i % 4 == 0 else 0) + 3 * (b - 23))); ev.append((O.CELLO, q[OST[i]] - 12, (b - 23) * 2 + i * .125, .10, 84 + (20 if i % 4 == 0 else 0)))
    if b < 26:
        for i in (0, 4, 8, 12): K(T(b, i / 4), .92)
        put("drums", SN2, T(b, 1), .62, plate_=.2); put("drums", SN2, T(b, 3), .68, plate_=.2); put("drums", CL, T(b, 1), .3, plate_=.2); put("drums", CL, T(b, 3), .3, plate_=.2)
    else:
        for i in range(0, 12, 2): K(T(b, i / 4), .82)
    for i in range(16):
        if b < 26 or i < 14: put("drums", HATS[i % 6], T(b, i / 4), .24 if i % 4 == 2 else .15, small_=.08)
        x = supersaw(float(mtof(CH[b][0] + (12 if CH[b][0] < 36 else 0))), .13, 5, 12, i, .6); e = perc(len(x), .12, .002)
        if b < 26 or i < 14: put("bass", hp(sat(svf(x, 200 + (500 + 350 * (b - 23)) * e, 1.4) * 1.2, 2.2) * e[:, None], 62), T(b, i / 4), .40); fs = float(mtof(CH[b][0])); fs = fs / 2 if fs > 62 else fs; put("sub", st(np.sin(2 * np.pi * fs * np.arange(len(x)) / SR)) * e[:, None], T(b, i / 4), .40)
    put("pad", strings([x + 12 for x in v], 2.0 if b < 26 else 1.7, a=.3, r=.15, cut=2400 + 1300 * (b - 23), seed=90 + b), T(b), .15 + .03 * (b - 23), hall_=.35)
    for k in range(4):
        if b < 26: put("lead", pluck(float(mtof(q[(k * 2 + b) % 5] + 24)), .35, 6000, k), T(b, k), .13, plate_=.3, hall_=.3)
put("orch", O.play(ev, 9), 46.0, 1.0, hall_=.28); CRASH(46.0, .8)
ROLL(52.0, 53.72, .10, .52, .125, 53.0); NOISE_RISE(50.0, 53.74, 1.0, 300, 13000); m_ = n_(3.7); f = curve([(0, 146.8), (3.7, 1174.7)], m_, "exp")
put("fx", svf(supersaw(f, 3.7, 7, 24, 8), curve([(0, 500), (3.7, 12000)], m_, "exp"), 1.1, "bp") * (np.linspace(0, 1, m_) ** 2.6)[:, None], 50.03, .34, hall_=.2); SWELL(53.99, 1.0, .30)

# ================================================================= 54-62 s climax: the theme, full size
HIT(54.0, .80, 34, long=2.4)
LEAD = [(62, 0, .75), (69, .75, .75), (76, 1.5, .5), (77, 2.0, 1.5), (76, 3.5, .5), (62, 4.0, .75), (69, 4.75, .75), (76, 5.5, .5), (77, 6.0, .75), (79, 6.75, .75), (81, 7.5, .5)]
for b in range(27, 31):
    DRUMS(b, (0, 3, 6, 10) if b % 2 else (0, 4, 6, 10, 14), g=1.0, hats=1.1); BASS(b, P_A if b % 2 else P_B, 1.05, 1300, 2.6); STABS(b, (0, 3, 6, 8, 11, 14), 4200, .8, b); r, v = CH[b]
    put("pad", strings([r + 12] + v + [x + 12 for x in v[1:3]], 2.0, a=.03, r=.25, cut=5200, seed=100 + b), T(b), .26, hall_=.3)
    put("pad", choir([v[1], v[2], v[3], v[1] + 12], 2.0, a=.12, r=.4, seed=b), T(b), .22, big_=.35)
    for i in (0, 3, 6, 8, 10, 11, 14, 15): put("perc", TOMS[62 if i in (0, 8) else 78 if i % 2 == 0 else 98][i % 2], T(b, i / 4) + hum(.002), .46 if i in (0, 8) else .30, hall_=.3)
    CRASH(T(b), .9 if b in (27, 29) else .5)
ARP(27, 31, 4200, 6800, .24, .30, .28)
put("orch", O.play([(O.STRINGS, m + o, s, l + .08, 108) for m, s, l in LEAD for o in (0, 12)] + [(O.HORNS, m, s, l, 100) for m, s, l in LEAD] + [(O.BRASS, m - 12, s, l, 92) for m, s, l in LEAD]
    + [(O.STRINGS, (CH[b][1] + [CH[b][1][0] + 12])[OST[i]], (b - 27) * 2 + i * .125, .10, 92 + (18 if i % 4 == 0 else 0)) for b in range(27, 31) for i in range(16)] + [(O.TIMPANI, CH[b][0] + (12 if CH[b][0] < 38 else 0), (b - 27) * 2 + s, .4, 100) for b in range(27, 31) for s in (0, 1.5)], 9.4), 54.0, 1.0, hall_=.40, big_=.12)
for m, s, l in LEAD:
    x = supersaw(float(mtof(m)), l + .22, 9, 17, m, .95, 7) + .6 * supersaw(float(mtof(m + 12)), l + .22, 7, 14, m + 3, .9, 7); k = len(x); x = svf(x, curve([(0, 2200), (.08, 7500), (l + .22, 3800)], k, "exp"), .9) * adsr(k, .012, .8, .8, .18, l)[:, None]; put("lead", x, 54 + s, .27, hall_=.35, plate_=.15)
    put("lead", bell(float(mtof(m + 12)), 1.6, 1, m), 54 + s, .17, hall_=.4)
FILL(61.5, 1.0); SWELL(61.99, .8, .25)

# 62-64 s: the floor falls away
HIT(62.0, .62, 31, long=1.7)
hang = strings([67, 69, 74, 77, 81], 1.6, a=.02, r=.12, cut=6000, seed=130); put("pad", hang, 62.0, .24, big_=.5); put("orch", O.play([(O.TREMOLO, x, 0, 1.62, 70) for x in (62, 69, 74, 81)] + [(O.STRINGS, x, 0, 1.62, 84) for x in (43, 55, 62, 69)], 2.6), 62.0, .9, big_=.35)
NOISE_RISE(62.2, 63.74, .9, 500, 12000); SWELL(63.99, 1.4, .42)
# ================================================================= 64-71 s: north
HIT(64.0, .95, 26, True, 4.2)
put("orch", O.play([(O.STRINGS, x, 0, 4.6, 92) for x in (38, 45, 50, 57, 62, 66, 69, 76)] + [(O.HORNS, x, 0, 3.6, 84) for x in (50, 57, 62, 66)] + [(O.CHOIR, x, 0, 4.2, 70) for x in (62, 66, 69)], 7), 64.0, 1.0, big_=.55, hall_=.2)
put("pad", strings([50, 57, 62, 64, 66, 69, 74], 4.0, a=.02, r=2.2, cut=4600, seed=140), 64.0, .36, big_=.4); put("pad", choir([62, 66, 69, 74], 3.6, a=.3, r=2.0, seed=141), 64.0, .20, big_=.5)
THEME(65.25, MOTIF_END, [0, .375, .75, 1.125], 1.15, 12, 4.6, True, .6)
s = n_(6.2); put("sub", st(np.sin(2 * np.pi * 36.71 * np.arange(s) / SR)) * curve([(0, 0), (.5, .5), (3, .4), (6.0, 0), (6.2, 0)], s)[:, None], 64.4, .5)

# raw buses for mix.py
for k in B: sf.write(f"{OUT}/raw_{k}.wav", B[k].x[:N].astype("f4"), SR, subtype="FLOAT")
for k, ir, g in (("hall", hall, .5), ("big", big, .52), ("plate", plate, .42), ("small", small, .4)): sf.write(f"{OUT}/raw_rv_{k}.wav", (verb(SEND[k].x, ir, False)[:N] * g).astype("f4"), SR, subtype="FLOAT")
np.save(f"{OUT}/kicks.npy", np.array(sorted(KICKS)))

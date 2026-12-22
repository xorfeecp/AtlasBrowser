"""Small offline synthesis toolkit for the Atlas trailer: oscillators, filters, drums, rooms, effects.
Everything is float64 stereo arrays shaped (n, 2) at 48 kHz."""
import numpy as np, math
from numba import njit
from scipy.signal import fftconvolve, butter, sosfilt, sosfiltfilt
SR = 48000
def n_(s): return int(round(s * SR))
def mtof(m): return 440.0 * 2 ** ((np.asarray(m, float) - 69) / 12)
def rng(seed): return np.random.default_rng(seed)
def st(x): return x if x.ndim == 2 else np.stack([x, x], 1)
def pan(x, p):  # -1..1 equal power
    a = (p + 1) * math.pi / 4; x = x if x.ndim == 1 else x.mean(1); return np.stack([x * math.cos(a), x * math.sin(a)], 1) * 1.2
def db(v): return 10 ** (v / 20)
def curve(points, n, kind="lin"):
    """points: [(t, v)], t in seconds"""
    t = np.arange(n) / SR; xs, ys = zip(*points)
    if kind == "exp": return np.exp(np.interp(t, xs, np.log(np.maximum(ys, 1e-6))))
    return np.interp(t, xs, ys)

@njit(cache=True)
def _saws(f, ph, det, vibr, vibd, vph, gl, gr, sr):
    n = f.shape[0]; v = det.shape[0]; out = np.zeros((n, 2))
    for k in range(v):
        p = ph[k]
        for i in range(n):
            fr = f[i] * det[k] * (1 + vibd[k] * math.sin(6.283185307 * vibr[k] * i / sr + vph[k])); dt = fr / sr
            x = 2 * p - 1
            if p < dt: t = p / dt; x -= t + t - t * t - 1
            elif p > 1 - dt: t = (p - 1) / dt; x -= t * t + t + t + 1
            out[i, 0] += x * gl[k]; out[i, 1] += x * gr[k]; p += dt
            if p >= 1: p -= 1
    return out
def supersaw(f, dur, voices=7, cents=14, seed=0, spread=.9, vib=0.0, vibrate=5.2):
    n = n_(dur); r = rng(seed); f = np.full(n, float(f)) if np.isscalar(f) else np.asarray(f, float)
    c = np.linspace(-1, 1, voices) if voices > 1 else np.zeros(1); det = 2 ** (c * cents / 1200 + r.normal(0, .8 / 1200, voices))
    p = (np.roll(c, 1) if voices > 1 else c) * spread; a = (p + 1) * math.pi / 4; g = 1 / math.sqrt(voices)
    return _saws(f, r.random(voices), det, vibrate * (1 + r.uniform(-.14, .14, voices)), vib / 1200 * .6931 * r.uniform(.6, 1.3, voices), r.random(voices) * 6.28, np.cos(a) * g * 1.3, np.sin(a) * g * 1.3, SR)

@njit(cache=True)
def _svf(x, g, k, mode):
    out = np.empty_like(x)
    for c in range(x.shape[1]):
        a = b = 0.0
        for i in range(x.shape[0]):
            gi = g[i]; h = 1 / (1 + gi * (gi + k[i])); v0 = x[i, c]
            v3 = v0 - b; v1 = h * a + gi * h * v3; v2 = b + gi * v1; a = 2 * v1 - a; b = 2 * v2 - b
            out[i, c] = v2 if mode == 0 else (v1 * k[i] if mode == 1 else v0 - k[i] * v1 - v2)
    return out
def svf(x, fc, q=.75, mode="lp"):
    x = st(x); n = len(x); fc = np.full(n, float(fc)) if np.isscalar(fc) else fc; q = np.full(n, float(q)) if np.isscalar(q) else q
    return _svf(x, np.tan(np.pi * np.clip(fc, 12, SR * .45) / SR), 1 / q, {"lp": 0, "bp": 1, "hp": 2}[mode])
def lp(x, f, o=2): return sosfilt(butter(o, min(f, SR * .49), "low", fs=SR, output="sos"), x, axis=0)
def hp(x, f, o=2): return sosfilt(butter(o, f, "high", fs=SR, output="sos"), x, axis=0)
def bp(x, a, b, o=2): return sosfilt(butter(o, [a, b], "band", fs=SR, output="sos"), x, axis=0)
def peak(x, f, gain, q=1.0):
    A = 10 ** (gain / 40); w = 2 * math.pi * f / SR; al = math.sin(w) / (2 * q); c = math.cos(w); a0 = 1 + al / A
    return sosfilt(np.array([[(1 + al * A) / a0, -2 * c / a0, (1 - al * A) / a0, 1, -2 * c / a0, (1 - al / A) / a0]]), x, axis=0)
def shelf(x, f, gain, high=True):
    A = 10 ** (gain / 40); w = 2 * math.pi * f / SR; c = math.cos(w); s = math.sin(w) / 2 * math.sqrt(2); r = 2 * math.sqrt(A) * s; k = 1 if high else -1
    b = [A * ((A + 1) + k * (A - 1) * c + r), -2 * k * A * ((A - 1) + k * (A + 1) * c), A * ((A + 1) + k * (A - 1) * c - r)]
    a = [(A + 1) - k * (A - 1) * c + r, 2 * k * ((A - 1) - k * (A + 1) * c), (A + 1) - k * (A - 1) * c - r]
    return sosfilt(np.array([[b[0] / a[0], b[1] / a[0], b[2] / a[0], 1, a[1] / a[0], a[2] / a[0]]]), x, axis=0)

def adsr(n, a, d, s, r, hold=None):
    """hold = note length in s, release after it"""
    t = np.arange(n) / SR; hold = (n / SR - r) if hold is None else hold
    e = np.where(t < a, 1 - (1 - np.clip(t / max(a, 1e-5), 0, 1)) ** 2, s + (1 - s) * np.exp(-np.clip(t - a, 0, None) / max(d, 1e-5) * 3))
    rel = np.exp(-np.clip(t - hold, 0, None) / max(r, 1e-5) * 5); e = np.where(t > hold, e * rel, e)
    k = min(n, 240); e[-k:] *= np.linspace(1, 0, k); return e
def perc(n, d, a=.001, p=1.0):
    t = np.arange(n) / SR; e = np.exp(-(t / d) ** p * 5); m = max(1, n_(a)); e[:m] *= np.linspace(0, 1, m); k = min(n, 480); e[-k:] *= np.linspace(1, 0, k); return e
def noise(n, seed, stereo=True): return rng(seed).normal(0, .33, (n, 2) if stereo else n)
def pink(n, seed):
    x = rng(seed).normal(0, 1, (n, 2)); X = np.fft.rfft(x, axis=0); f = np.fft.rfftfreq(n, 1 / SR); X /= np.sqrt(np.maximum(f, 20))[:, None]; y = np.fft.irfft(X, n, axis=0); return y / np.std(y) * .25
def sat(x, drive=1.0, bias=0.0): return (np.tanh(x * drive + bias) - math.tanh(bias)) / math.tanh(drive)
def fold(x, d): return np.sin(x * d)

# ---------------------------------------------------------------- rooms
_ir = {}
def room(dur=2.8, pre=.018, dark=5200, bright_decay=.45, low=180, seed=1, width=1.0, er=True):
    key = (dur, pre, dark, bright_decay, low, seed, width, er)
    if key in _ir: return _ir[key]
    n = n_(dur * 1.25); r = rng(seed); t = np.arange(n) / SR; out = np.zeros((n, 2))
    edges = [60, 200, 500, 1200, 2800, 6000, 12000, 20000]
    for i in range(len(edges) - 1):                      # frequency dependent decay
        c = math.sqrt(edges[i] * edges[i + 1]); rt = dur * (1.08 if c < 300 else 1.0 if c < 1000 else 1 - (1 - bright_decay) * min(1, math.log2(c / 1000) / 3.6))
        w = r.normal(0, 1, (n, 2)); w = bp(w, edges[i], min(edges[i + 1], 22000)); g = 1 / (1 + (c / dark) ** 1.6)
        out += w * np.exp(-6.9 * t / rt)[:, None] * g
    build = 1 - np.exp(-t / .022); out *= build[:, None]
    if er:
        for k in range(14):
            d = .006 + .075 * r.random() ** 1.3; g = .9 * math.exp(-d * 22) * r.choice([-1, 1]); i = n_(d); w = 90; ch = r.integers(0, 2)
            out[i:i + w, ch] += g * 5 * np.hanning(w) * r.normal(1, .3, w); out[i + 31:i + 31 + w, 1 - ch] += g * 2.6 * np.hanning(w)
    m = out.mean(1, keepdims=True); out = m + (out - m) * width; out = hp(out, low, 2); out /= np.sqrt((out ** 2).sum(0).mean())
    out = np.concatenate([np.zeros((n_(pre), 2)), out]); _ir[key] = out; return out
def verb(x, ir, tail=True):
    x = st(x); y = np.stack([fftconvolve(x[:, c], ir[:, c]) for c in (0, 1)], 1) * .5; return y if tail else y[:len(x)]
def delay(x, time, fb=.4, n=6, ping=True, cut=4200, low=260):
    x = st(x); d = n_(time); out = np.zeros((len(x) + d * n, 2)); y = x.copy()
    for k in range(1, n + 1):
        y = hp(lp(y, cut, 1), low, 1) * fb; z = y[:, ::-1] if (ping and k % 2) else y; out[d * k:d * k + len(z)] += z
    return out
def chorus(x, depth=.004, rate=.35, mix=.5, seed=0):
    x = st(x); n = len(x); t = np.arange(n); out = x * (1 - mix * .5)
    for c in (0, 1):
        for k in range(2):
            d = (.011 + depth * np.sin(2 * np.pi * rate * (1 + .23 * k) * t / SR + c * 1.7 + k * 2.4 + seed)) * SR; p = np.clip(t - d, 0, n - 1); i = p.astype(int); f = p - i
            out[:, c] += mix * .5 * (x[i, c] * (1 - f) + x[np.minimum(i + 1, n - 1), c] * f)
    return out
class Bus:
    def __init__(s, dur): s.x = np.zeros((n_(dur), 2))
    def add(s, y, t, g=1.0):
        y = st(y); i = n_(t)
        if i < 0: y = y[-i:]; i = 0
        m = min(len(y), len(s.x) - i)
        if m > 0: s.x[i:i + m] += y[:m] * g
        return s
def duck(n, times, depth=.6, hold=.03, rel=.22):
    e = np.ones(n); m = n_(hold + rel * 2.2); t = np.arange(m) / SR; s = 1 - depth * np.where(t < hold, 1, np.exp(-(np.clip(t - hold, 0, None) / rel) ** 1.4 * 3))
    a = n_(.004); s[:a] = np.linspace(1, s[a], a)
    for x in times:
        i = n_(x); k = min(m, n - i)
        if k > 0 and i >= 0: e[i:i + k] = np.minimum(e[i:i + k], s[:k])
    return e[:, None]

# ---------------------------------------------------------------- drums
def kick(f0=168, f1=46, d=.42, click=.5, drive=2.0, sweep=.032):
    n = n_(d * 1.3); t = np.arange(n) / SR; f = f1 + (f0 - f1) * np.exp(-t / sweep) + 1400 * np.exp(-t / .0018); ph = 2 * np.pi * np.cumsum(f) / SR
    x = np.sin(ph) * perc(n, d, .0006, 1.35); x = sat(x, drive); c = hp(noise(n, 5, False), 2400) * perc(n, .012) * click; k = bp(noise(n, 6, False), 180, 900) * perc(n, .05) * .35 * click
    return st(lp(x, 7000) + c + k) * .9
def snare(tone=186, d=.24, bright=1.0, seed=8, body=.8):
    n = n_(d * 2); t = np.arange(n) / SR; b = sum(np.sin(2 * np.pi * tone * r * t * (1 + .25 * np.exp(-t / .012))) * g for r, g in ((1, 1), (1.62, .55), (2.33, .25))) * perc(n, .11) * body
    w = noise(n, seed); s = bp(w, 900, 9500) * perc(n, d, .0008, .8)[:, None] * 1.4 * bright + hp(w, 6500) * perc(n, d * .5)[:, None] * bright
    return sat(st(b) * .8 + s, 1.6) * .75
def clap(d=.2, seed=18):
    n = n_(d * 2); w = bp(noise(n, seed), 800, 5200); e = np.zeros(n); t = np.arange(n) / SR
    for k, o in enumerate((0, .011, .021, .033)): e += np.where(t >= o, np.exp(-(t - o) / (.006 if k < 3 else d * .28)), 0) * (.7 if k < 3 else 1)
    return w * e[:, None] * 1.3
def hat(d=.045, seed=3, tone=1.0, open_=False):
    n = n_(d * 3 if not open_ else d * 2.2); t = np.arange(n) / SR; m = sum(np.sign(np.sin(2 * np.pi * f * tone * t + k)) for k, f in enumerate((2050, 3072, 3666, 4333, 5402, 6187)))
    x = hp(m * .12 + noise(n, seed, False) * .8, 7600, 4); r = rng(seed); return pan(x * perc(n, d, .0004, .85), r.uniform(-.35, .35))
def shaker(d=.06, seed=0):
    n = n_(d * 2); x = bp(noise(n, seed, False), 5200, 13000); t = np.arange(n) / SR; e = np.minimum(t / (d * .35), 1) * np.exp(-np.clip(t - d * .35, 0, None) / (d * .3)); return pan(x * e * .8, .3)
def tom(f=82, d=.7, seed=0, hard=.7):
    n = n_(d * 1.5); t = np.arange(n) / SR; r = rng(seed); x = np.zeros(n)
    for m, g, dd in ((1, 1, 1), (1.59, .5, .55), (2.14, .32, .42), (2.65, .2, .3), (3.16, .14, .22)):
        x += g * np.sin(2 * np.pi * f * m * np.cumsum(1 + .35 * np.exp(-t / .02)) / SR + r.random()) * perc(n, d * dd)
    x = sat(x * .8, 1.5) + bp(noise(n, seed + 1, False), 300, 3500) * perc(n, .03) * hard; return pan(x, r.uniform(-.4, .4))
def rim(seed=0, f=1650):
    n = n_(.09); t = np.arange(n) / SR; x = (np.sin(2 * np.pi * f * t) + .6 * np.sin(2 * np.pi * f * 1.47 * t)) * perc(n, .025) + hp(noise(n, seed, False), 3000) * perc(n, .008) * .6; return pan(x * .7, -.25)

# ---------------------------------------------------------------- struck and bowed things
def bell(f, d=2.6, bright=1.0, seed=0, glass=.5):
    """Atlas motif voice: glassy struck bar with a soft felt attack"""
    n = n_(d * 1.15); t = np.arange(n) / SR; r = rng(seed); x = np.zeros((n, 2))
    for k, (m, g, dd) in enumerate(((1, 1, 1), (2.0, .42, .7), (3.01, .20, .5), (4.02, .22 * bright, .34), (5.43, .16 * glass, .22), (6.8, .10 * bright, .16), (9.1, .07 * glass * bright, .1))):
        if f * m > 18000: continue
        det = 1 + r.normal(0, .0007); e = perc(n, d * dd, .0025 if k else .004)
        x[:, 0] += g * e * np.sin(2 * np.pi * f * m * det * t); x[:, 1] += g * e * np.sin(2 * np.pi * f * m / det * t + .4 * k)
    a = bp(noise(n, seed + 90), f * 1.5, min(f * 7, 16000)) * perc(n, .018)[:, None] * .35; return (x + a) * .5
def pluck(f, d=.5, cut=3800, seed=0, res=1.1):
    n = n_(d * 1.3); x = supersaw(f, d * 1.3 + .001, 3, 7, seed, .7)[:n]; t = np.arange(n) / SR; x += st(np.sin(2 * np.pi * f * t)) * .6
    env = perc(n, d * .5); return svf(x, 180 + cut * env ** 1.6, res) * perc(n, d, .002)[:, None] * .8
def strings(midis, dur, a=.35, r=.6, cut=5200, seed=0, vib=9, voices=9, hold=None):
    n = n_(dur + r); x = np.zeros((n, 2))
    for k, m in enumerate(midis):
        v = supersaw(float(mtof(m)), dur + r, voices, 11, seed + 7 * k, .95, vib, 5.3)[:n]
        if len(v) < n: v = np.pad(v, ((0, n - len(v)), (0, 0)))
        v = lp(v, min(cut, float(mtof(m)) * 9), 2); x += v * (1.0 if m < 55 else .8)
    x = peak(peak(peak(x, 320, 3, 1.2), 1150, 2.5, 1.4), 2700, 3, 1.6); x = hp(x, 70) + bp(noise(n, seed + 50), 2500, 8000) * .012 * len(midis)
    return x * adsr(n, a, 1.2, .85, r, dur if hold is None else hold)[:, None] / math.sqrt(max(1, len(midis))) * .5
def choir(midis, dur, a=.6, r=1.0, seed=0, vowel=((620, 6), (1080, 4), (2600, 2.5), (3300, 2))):
    n = n_(dur + r); x = np.zeros((n, 2))
    for k, m in enumerate(midis): x += supersaw(float(mtof(m)), dur + r, 7, 16, seed + 11 * k, .95, 16, 5.0)[:n]
    y = lp(x, 520, 1) * .5
    for f, g in vowel: y += svf(x, f, 7.0, "bp") * g * .16
    y += bp(noise(n, seed + 9), 1800, 6500) * .02; return y * adsr(n, a, 1, .9, r, dur)[:, None] / math.sqrt(len(midis)) * .5
def braam(root, dur=2.6, seed=0, open_=2600):
    n = n_(dur); t = np.arange(n) / SR; bend = 2 ** (-(.35 * np.exp(-t / .05)) / 12); x = np.zeros((n, 2))
    for m, g in ((root, 1), (root + 12, .9), (root + 19, .55), (root + 24, .5)): x += supersaw(float(mtof(m)) * bend, dur, 7, 13, seed + m, .8)[:n] * g
    env = perc(n, dur * .8, .02, 1.1); x = svf(sat(x * .5, 1.8), 120 + open_ * env ** 1.3, .9); x = peak(peak(x, 260, 3, 1), 900, 2.5, 1.2); return x * perc(n, dur, .012, 1.1)[:, None]
def subdrop(f0=95, f1=27, d=2.4, drive=1.4):
    n = n_(d); t = np.arange(n) / SR; f = f1 + (f0 - f1) * np.exp(-t / (d * .16)); return st(sat(np.sin(2 * np.pi * np.cumsum(f) / SR) * perc(n, d, .002, 1.2), drive))
def metal(f=210, d=2.5, seed=0, inharm=1.0, n_modes=22):
    n = n_(d); t = np.arange(n) / SR; r = rng(seed); x = np.zeros((n, 2))
    for k in range(n_modes):
        m = f * (1 + k * .83 * inharm + r.random() * .9 * k ** .5); g = 1 / (1 + k * .35); dd = d * (.9 / (1 + k * .22)); p = r.uniform(-.8, .8)
        if m < 16000: x += pan(np.sin(2 * np.pi * m * t + r.random() * 6) * perc(n, dd, .0008), p) * g
    return x * .12

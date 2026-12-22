"""Mix and master. python3 mix.py <raw dir> <out dir> [sfx.wav]  ->  stems, music.wav, sfx.wav, mix.wav (48 kHz / 24 bit)"""
import sys, os, numpy as np, soundfile as sf
from synth import *; from pedalboard import Pedalboard, Compressor, Limiter
from scipy.signal import resample_poly, sosfiltfilt, butter
from scipy.ndimage import maximum_filter1d, uniform_filter1d
RAW, OUT = sys.argv[1], sys.argv[2]; os.makedirs(OUT, exist_ok=True)
R_ = {f[4:-4]: sf.read(f"{RAW}/{f}")[0] for f in os.listdir(RAW) if f.startswith("raw_")}; N = len(R_["kick"]); KICKS = np.load(f"{RAW}/kicks.npy")
def auto(*pts):  # section automation in dB, 60 ms ramps
    t, v = [], []
    for a, g in pts: t += [a - .03, a + .03]; v += [v[-1] if v else g, g]
    return db(np.interp(np.arange(N) / SR, t, v))[:, None]
def wide(x, w): m = x.mean(1, keepdims=True); s = x - m; s = hp(s, 160, 1); return m + s * w
def comp(x, th, ratio, a, r): return Pedalboard([Compressor(th, ratio, a, r)])(x.T.astype("f4"), SR).T.astype(float)
def tight(x, ceil): return np.where(np.abs(x) > ceil * .7, np.sign(x) * (ceil * .7 + ceil * .3 * np.tanh((np.abs(x) - ceil * .7) / (ceil * .3))), x)   # soft clip for transients
sc = duck(N, KICKS, .60, .035, .16); sc2 = duck(N, KICKS, .34, .02, .13)
drums = tight(R_["kick"] * .60, .62) + tight(shelf(hp(R_["drums"], 120), 7000, 3.5) * .66, .50) + tight(R_["perc"] * .62, .45)
drums = comp(drums, -14, 2.2, 14, 110) * 1.12
bass = R_["bass"] * sc; bass = peak(peak(bass, 95, 1.5, .8), 950, 4.5, .9); bass = wide(comp(bass, -20, 3, 12, 120), 1.4) * .82 + R_["sub"] * sc ** 1.25 * .56
harm = wide(chorus(shelf(hp(R_["pad"], 140), 2600, 6), .003, .3, .4), 1.9) * sc2 * 2.3
arp = wide(shelf(hp(R_["arp"], 240), 3000, 6), 1.8) * sc2 * 2.1
orch = wide(peak(shelf(hp(R_["orch"], 70), 2400, 5), 420, 1.5, .8), 1.25) * sc2 ** .6 * 2.5
theme = wide(shelf(hp(R_["lead"], 180), 4200, 5), 1.25) * 1.0
fx = shelf(shelf(hp(R_["fx"], 32), 3500, 4), 8500, 5) * .80
wet = shelf(hp(sum(R_[k] for k in R_ if k.startswith("rv_")), 170), 4500, 5) * sc2 ** .8 * 1.45
#            hook      logo     assemble          workspace  palette   minimal    balanced   premium   details   climax   hang     final
A = {"drums": auto((0, -4), (6, .5), (10, -1), (18, 2.2), (26, 1.2), (34, -4), (38, 1.6), (42, 1.6), (46, 2.4), (54, 1.8), (62, 1)),
     "bass": auto((0, -10), (6, 2), (10, 0), (18, 2), (26, 1.5), (34, -5), (38, 1), (42, 2.5), (46, 1.8), (54, 2.6), (62, 2), (64, 2.5)),
     "harmony": auto((0, -4), (6, 0), (10, .5), (18, 1.5), (26, 1), (34, -3), (38, 2), (42, 0), (46, 1.2), (54, -2.6), (62, -1), (64, -2)),
     "orchestra": auto((0, 0), (6, -.5), (10, .5), (18, 0), (26, 0), (38, 1.2), (42, 0), (46, 1.6), (54, -1.2), (62, 0), (64, -1.5)),
     "theme": auto((0, -8), (6, -1), (10, 0), (18, 0), (26, 0), (34, -5), (38, 0), (54, -1.6), (62, 0), (64, -1)),
     "impacts": auto((0, -8), (4.6, -4), (5.4, -1.5), (6, -1), (10, -2), (54, 0)), "rooms": auto((0, -6), (6, -2), (10, -1), (18, 0), (34, -5), (38, 0), (42, -1.5), (54, -3), (62, -2), (64, -3))}
stems = {"drums": drums, "bass": bass, "harmony": harm + arp, "orchestra": orch, "theme": theme, "impacts": fx, "rooms": wet}; stems = {k: v * A[k] for k, v in stems.items()}
def lufs(x):
    y = sosfilt(np.array([[1.53512485958697, -2.69169618940638, 1.19839281085285, 1, -1.69065929318241, .73248077421585], [1, -2, 1, 1, -1.99004745483398, .99007225036621]]), x, axis=0)
    w, h = int(.4 * SR), int(.1 * SR); c = np.vstack([np.zeros((1, 2)), np.cumsum(y ** 2, 0)]); i = np.arange(0, len(y) - w, h); p = (c[i + w] - c[i]).sum(1) / w; L = -.691 + 10 * np.log10(p + 1e-12); a = p[L > -70].mean(); return -.691 + 10 * np.log10(p[(L > -70) & (L > 10 * np.log10(a) - 10.691)].mean())
def limiter(x, ceil=-1.2, look=.004, rel=.09):
    """look-ahead true-peak limiter (4x detection)"""
    c = db(ceil); up = np.abs(resample_poly(x, 4, 1, axis=0)).max(1)[:len(x) * 4].reshape(-1, 4).max(1); need = np.minimum(1, c / np.maximum(up, 1e-9)); w = n_(look)
    g = -maximum_filter1d(-need, 2 * w + 1); r = np.exp(-1 / (rel * SR)); g = _rel(g, r); g = uniform_filter1d(g, w, mode="nearest"); return x * g[:, None], g
@njit(cache=True)
def _rel(g, r):
    o = g.copy(); s = 1.0
    for i in range(len(g)): s = min(g[i], 1 - (1 - s) * r); o[i] = s
    return o
BR = auto((0, -2), (6, 0), (54, -3.2), (62, -3.2), (64, -1.6))              # brightness ride: the loudest bars need less air
def master(x, target, tone=True, BR=BR):
    x = x * db(-17 - lufs(x)); x = x + sosfiltfilt(butter(1, [2300, 9500], 'band', fs=SR, output='sos'), x, axis=0) * (BR - 1)
    x = comp(x, -15, 1.6, 30, 180); h_ = sosfiltfilt(butter(2, 3000, 'high', fs=SR, output='sos'), x, axis=0); x = x + sosfiltfilt(butter(2, 6000, 'high', fs=SR, output='sos'), np.tanh(h_ * 9) / 9, axis=0) * .55; x = peak(peak(peak(shelf(x, 9000, .8), 5200, 3.2, .7), 300, -.6, .7), 780, -1.6, .8); g = db(target - lufs(x)); y, red = limiter(tight(x * g, 1.15))
    g *= db(target - lufs(y)); y, red = limiter(tight(x * g, 1.15)); print("limiter max reduction dB", round(20 * np.log10(red.min()), 1), " time over 3 dB:", round(float((red < db(-3)).mean() * 100), 2), "%"); return y
music = sum(stems.values()); fade = np.ones(N); k = n_(1.4); fade[n_(71.0) - k:n_(71.0)] = np.linspace(1, 0, k) ** 1.5; fade[n_(71.0):] = 0; music = music * fade[:, None]
for k_, v in stems.items(): sf.write(f"{OUT}/stem_{k_}.wav", (v * db(-6))[:n_(71)], SR, subtype="PCM_24")
m = master(music, -13.5); sf.write(f"{OUT}/music.wav", m[:n_(71)], SR, subtype="PCM_24")
if len(sys.argv) > 3:
    s = sf.read(sys.argv[3])[0]; s = np.pad(s, ((0, max(0, N - len(s))), (0, 0)))[:N] * auto((0, 0), (6, 1.5), (10, .5), (18, 4), (26, 1.5), (34, -4.5), (38, 1), (42, 4), (46, 3), (54, 3.5), (64, 2)); mm = music * db(-17 - lufs(music)); e = lambda a: np.sqrt(uniform_filter1d((a ** 2).mean(1), n_(.05)))[::n_(.01)]; es, em = e(s * db(-17 - lufs(music))), e(mm)
    for nm, a, b in (("hook", 0, 6), ("logo", 6, 10), ("assemble", 10, 18), ("workspace", 18, 26), ("palette", 26, 34), ("minimal", 34, 38), ("balanced", 38, 42), ("premium", 42, 46), ("details", 46, 54), ("climax", 54, 64), ("final", 64, 71)): q = es[a * 100:b * 100]; print(f"{nm:10s} sfx peaks vs music, dB:", round(float(20 * np.log10(np.percentile(q, 97) / (np.percentile(em[a * 100:b * 100], 60) + 1e-9))), 1))
    full = music * db(-17 - lufs(music)) + s * db(-17 - lufs(music) + 0) * 1.0
    sf.write(f"{OUT}/premaster.wav", (full * db(-6))[:n_(71)], SR, subtype="FLOAT"); m = master(full, -13.0); sf.write(f"{OUT}/mix.wav", m[:n_(71)], SR, subtype="PCM_24")
    import subprocess; subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "vertical.py"), OUT], check=True); v = sf.read(f"{OUT}/vertical_pre.wav")[0]; v = np.pad(v, ((0, n_(1)), (0, 0)))
    src = [(0, 2, 4), (4, 6, 4), (8, 26, 4), (12, 18, 4), (16, 42, 4), (20, 60, 4), (24, 64, 5.5)]; b = np.ones((len(v), 1))
    for a, z, d in src: b[n_(a):n_(a + d)] = BR[n_(z):n_(z) + n_(a + d) - n_(a)]
    m = master(v, -13.0, BR=b); sf.write(f"{OUT}/vertical_mix.wav", m[:n_(29.5)], SR, subtype="PCM_24"); os.remove(f"{OUT}/vertical_pre.wav")

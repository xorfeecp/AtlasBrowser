"""Measures a mix: loudness over time, spectral balance against a -4.5 dB/oct target, stereo, clipping. python3 analyse.py file.wav [out.png]"""
import sys, numpy as np, soundfile as sf
from scipy.signal import resample_poly, spectrogram, sosfilt
x, sr = sf.read(sys.argv[1], always_2d=True)
def lufs_blocks(x, sr, win=.4, hop=.1):
    k1 = np.array([[1.53512485958697, -2.69169618940638, 1.19839281085285, 1, -1.69065929318241, .73248077421585]]); k2 = np.array([[1, -2, 1, 1, -1.99004745483398, .99007225036621]])
    y = sosfilt(k2, sosfilt(k1, x, axis=0), axis=0); w, h = int(win * sr), int(hop * sr); c = np.vstack([np.zeros((1, 2)), np.cumsum(y ** 2, 0)]); i = np.arange(0, len(y) - w, h); return i / sr, (c[i + w] - c[i]).sum(1) / w
t, p = lufs_blocks(x, sr); L = -.691 + 10 * np.log10(p + 1e-12); g = p[L > -70]; g = p[(L > -70) & (L > -.691 + 10 * np.log10(g.mean()) - 10)]; I = -.691 + 10 * np.log10(g.mean())
tp = 20 * np.log10(max(np.abs(resample_poly(x[a:a + sr * 5], 4, 1, axis=0)).max() for a in range(0, len(x), sr * 5)) + 1e-9)
print(f"integrated {I:.1f} LUFS  true peak {tp:.2f} dBTP  clipped {int((np.abs(x) >= .9999).sum())}  crest {20*np.log10(np.abs(x).max()/np.sqrt((x**2).mean())):.1f} dB")
secs = dict(hook=(0, 6), logo=(6, 10), assemble=(10, 18), workspace=(18, 26), palette=(26, 34), minimal=(34, 38), balanced=(38, 42), premium=(42, 46), details=(46, 54), climax=(54, 62), hang=(62, 64), final=(64, 71))
bands = [(25, 60), (60, 120), (120, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000)]
print("section      LUFS  side/mid corr | dB per band (relative to -4.5 dB/oct slope)"); 
for k, (a, b) in secs.items():
    s = x[int(a * sr):int(b * sr)]
    if len(s) < sr: continue
    l = -.691 + 10 * np.log10(p[(t >= a) & (t < b)].mean() + 1e-12); X = (np.abs(np.fft.rfft(s, axis=0)) ** 2).sum(1); f = np.fft.rfftfreq(len(s), 1 / sr)
    e = np.array([10 * np.log10(X[(f >= lo) & (f < hi)].sum() / np.log2(hi / lo) + 1e-12) for lo, hi in bands]); e += 1.5 * np.log2([np.sqrt(lo * hi) / 1000 for lo, hi in bands]); e -= e[1:7].mean()
    m, d = s.mean(1), (s[:, 0] - s[:, 1]) / 2; print(f"{k:10s} {l:6.1f}  {np.sqrt((d**2).mean()/((m**2).mean()+1e-12)):.2f}  {np.corrcoef(s.T)[0,1]:.2f} | " + " ".join(f"{v:5.1f}" for v in e))

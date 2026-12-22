"""Cuts the vertical film's soundtrack from the stems of the long one, at bar lines: python3 vertical.py <mix dir>  ->  vertical_mix.wav"""
import sys, os, numpy as np, soundfile as sf
sys.argv = [sys.argv[0], *sys.argv[1:]]; D = sys.argv[1]; SR = 48000
EDIT = [(0, 2, 4), (4, 6, 4), (8, 26, 4), (12, 18, 4), (16, 42, 4), (20, 60, 4), (24, 64, 5.5)]; L = 29.5
x, _ = sf.read(f"{D}/premaster.wav"); n = int(L * SR); o = np.zeros((n, 2)); xf = int(.012 * SR)
for i, (v, s, d) in enumerate(EDIT):
    a, b = int(s * SR) - xf, int((s + d) * SR) + xf; p = x[max(a, 0):b].copy(); w = np.ones(len(p))
    joined = lambda j, k: abs(EDIT[j][1] + EDIT[j][2] - EDIT[k][1]) < 1e-6
    w[:2 * xf] = np.sin(np.linspace(0, np.pi / 2, 2 * xf)) ** 2; w[-2 * xf:] = np.cos(np.linspace(0, np.pi / 2, 2 * xf)) ** 2
    q = int(v * SR) - xf; k0 = max(0, -q); e = min(n, q + len(p)); o[q + k0:e] += (p * w[:, None])[k0:e - q]
f = np.ones(n); k = int(1.5 * SR); f[-k:] = np.linspace(1, 0, k) ** 1.6; sf.write(f"{D}/vertical_pre.wav", o * f[:, None], SR, subtype="PCM_24")

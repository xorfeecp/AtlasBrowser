#!/usr/bin/env python3
"""
Atlas flagship film soundtrack: a 50 second, 124 BPM keynote cue with UI foley.

Everything is synthesized from oscillators and noise with numpy + scipy.
No samples, loops or recordings are used.

Outputs
  public/flagship_soundtrack.wav  48 kHz, 16-bit, stereo
  src/flagship/beats.ts           frame numbers (60 fps) for every kick, snare, hat,
                                  foley hit and choreography cue
  src/flagship/audioBands.ts      per-frame level + 16-band spectrum of the final mix,
                                  so on-screen waveforms react to the real audio

Timing
  One beat is 60/124 s = 483.87 ms = 29.03 frames. Beat k sits at 7.0 + k * beat,
  so beat 0 is the drop at 7.0 s (frame 420). The intro runs on negative beats.
  Scenes start on bar or beat lines: k = 0, 12, 24, 40, 54, 68, 78.
  The swell starts at k = 76 (43.77 s) and cuts to silence at k = 84 (47.65 s),
  where the glass chime rings over the final logo.

Run:  python3 scripts/flagship_music.py   (from anywhere)
"""
import json
import os
import subprocess
import sys

import numpy as np
from scipy import signal
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

SR = 48000
FPS = 60
BPM = 124
BEAT = 60.0 / BPM
DUR = 50.0
N = int(SR * DUR)
DROP = 7.0
SCENES = {"hook": -15, "tour": 0, "sidebar": 12, "palette": 24, "split": 40, "extensions": 54, "sleep": 68, "finale": 78}
SWELL_K = 76
CUT_K = 84

rng = np.random.default_rng(124)


def kt(k):
    """Time (s) of beat k. Beat 0 is the drop at 7.0 s."""
    return DROP + k * BEAT


def fr(t):
    return int(round(t * FPS))


def midi(n):
    return 440.0 * 2.0 ** ((n - 69) / 12.0)


NOTE = {"C": 0, "Db": 1, "D": 2, "Eb": 3, "E": 4, "F": 5, "Gb": 6, "G": 7, "Ab": 8, "A": 9, "Bb": 10, "B": 11}


def nm(name):
    p, o = name[:-1], int(name[-1])
    return 12 * (o + 1) + NOTE[p]


# --------------------------------------------------------------------------- buses
BUS = {k: np.zeros((2, N)) for k in ("drums", "bass", "music", "fx", "send", "delay")}


def place(bus, sig, t, gain=1.0, pan=0.0, send=0.0, delay=0.0):
    start = int(round(t * SR))
    if sig.ndim == 1:
        a = (pan + 1) * np.pi / 4
        st = np.vstack([sig * np.cos(a), sig * np.sin(a)])
    else:
        st = sig
    if start < 0:
        st = st[:, -start:]
        start = 0
    end = min(N, start + st.shape[1])
    if end <= start:
        return
    st = st[:, : end - start] * gain
    BUS[bus][:, start:end] += st
    if send:
        BUS["send"][:, start:end] += st * send
    if delay:
        BUS["delay"][:, start:end] += st * delay


def tt(dur):
    return np.arange(int(dur * SR)) / SR


def noise(dur):
    return rng.standard_normal(int(dur * SR))


def sos(kind, fc, order=2):
    if kind == "band":
        return signal.butter(order, [fc[0] / (SR / 2), min(fc[1], SR * 0.45) / (SR / 2)], "bandpass", output="sos")
    return signal.butter(order, min(fc, SR * 0.45) / (SR / 2), kind, output="sos")


def filt(x, kind, fc, order=2):
    return signal.sosfilt(sos(kind, fc, order), x, axis=-1)


def sweep_filter(x, kind, fc_curve, block=256, order=2):
    y = np.zeros_like(x)
    zi = None
    for i in range(0, len(x), block):
        fc = float(np.clip(fc_curve[min(i, len(fc_curve) - 1)], 30, SR * 0.45))
        s = sos(kind, fc, order)
        if zi is None:
            zi = signal.sosfilt_zi(s) * 0.0
        y[i : i + block], zi = signal.sosfilt(s, x[i : i + block], zi=zi)
    return y


def svf_lowpass(x, fc_curve, q=4.0):
    """Resonant state-variable lowpass (per-sample loop, used for the modular plucks)."""
    y = np.zeros_like(x)
    low = band = 0.0
    damp = 1.0 / q
    for i in range(len(x)):
        f = 2.0 * np.sin(np.pi * min(fc_curve[i], SR * 0.2) / SR)
        high = x[i] - low - damp * band
        band += f * high
        low += f * band
        y[i] = low
    return y


def env(n, a=0.002, decay=0.2, hold=0.0):
    t = np.arange(n) / SR
    e = np.minimum(1.0, t / max(a, 1e-4))
    d = np.where(t > a + hold, np.exp(-(t - a - hold) / decay), 1.0)
    return e * d


def adsr(n, a, d, s, r_start, r):
    t = np.arange(n) / SR
    e = np.where(t < a, t / max(a, 1e-4), s + (1 - s) * np.exp(-(t - a) / max(d, 1e-4)))
    rel = np.where(t > r_start, np.exp(-(t - r_start) / max(r, 1e-4)), 1.0)
    return e * rel


def saw(freq, dur, phase=0.0, fmax=14000.0):
    t = tt(dur)
    K = max(1, int(fmax / freq))
    out = np.zeros_like(t)
    w = 2 * np.pi * freq * t + phase
    for k in range(1, K + 1):
        out += ((-1) ** (k + 1)) * np.sin(k * w) / k
    return out * (2 / np.pi)


def stereo(x, ms=0.0):
    if ms <= 0:
        return np.vstack([x, x])
    d = int(ms * SR / 1000)
    return np.vstack([x, np.concatenate([np.zeros(d), x[:-d]])])


# --------------------------------------------------------------------------- drums
def kick(dur=0.45, f0=150, f1=45, decay=0.28):
    t = tt(dur)
    f = f1 + (f0 - f1) * np.exp(-t / 0.03)
    body = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / decay) * (1 - np.exp(-t / 0.0012))
    click = filt(noise(dur), "band", (2000, 9000)) * np.exp(-t / 0.003) * 0.3
    return np.tanh(1.7 * (body + click)) / np.tanh(1.7)


def rimshot(dur=0.12):
    t = tt(dur)
    tone = (np.sin(2 * np.pi * 1720 * t) + 0.6 * np.sin(2 * np.pi * 470 * t)) * np.exp(-t / 0.012)
    crack = filt(noise(dur), "band", (2500, 11000)) * np.exp(-t / 0.006)
    return np.tanh(1.5 * (tone * 0.7 + crack)) * 0.9


def snare(dur=0.3, tone=196):
    t = tt(dur)
    body = (np.sin(2 * np.pi * tone * t) * 0.6 + np.sin(2 * np.pi * tone * 1.6 * t) * 0.3) * np.exp(-t / 0.05)
    nz = filt(noise(dur), "band", (1500, 10000)) * np.exp(-t / 0.12)
    clap = np.zeros_like(t)
    for j, o in enumerate((0.0, 0.008, 0.017)):
        m = t >= o
        clap[m] += np.exp(-(t[m] - o) / (0.005 if j < 2 else 0.045))
    clap = filt(noise(dur), "band", (1000, 4500)) * clap * 0.7
    return np.tanh(1.3 * (body + nz + clap)) / np.tanh(1.3)


def hat(open_=False):
    dur = 0.24 if open_ else 0.05
    t = tt(dur)
    x = filt(noise(dur), "highpass", 7500, 4) + 0.5 * filt(noise(dur), "band", (9500, 15000))
    return x * np.exp(-t / (0.08 if open_ else 0.014)) * 0.5


def shaker():
    t = tt(0.07)
    return filt(noise(0.07), "band", (5000, 12000)) * np.sin(np.pi * np.clip(t / 0.07, 0, 1)) ** 2 * 0.35


def crash(dur=3.0):
    t = tt(dur)
    e = np.exp(-t / 1.0) * (1 - np.exp(-t / 0.002))
    return np.vstack([filt(noise(dur), "highpass", 3800) * e, filt(noise(dur), "highpass", 3800) * e]) * 0.2


def tom(f0=110, dur=0.5):
    t = tt(dur)
    f = f0 * (1 + 0.5 * np.exp(-t / 0.04))
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.22) + filt(noise(dur), "lowpass", 900) * np.exp(-t / 0.03) * 0.3


def heartbeat(dur=0.5, f0=70):
    t = tt(dur)
    f = 38 + (f0 - 38) * np.exp(-t / 0.05)
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.12) * (1 - np.exp(-t / 0.006))
    return np.tanh(1.6 * x)


def sub_drop(dur=2.2):
    t = tt(dur)
    f = 30 + 70 * np.exp(-t / 0.35)
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.9) * (1 - np.exp(-t / 0.003))
    return np.tanh(1.8 * x) / np.tanh(1.8)


# --------------------------------------------------------------------------- tonal
def rhodes(m, dur=0.9, vel=1.0):
    """Two-operator FM electric piano: warm body plus a short metallic tine."""
    t = tt(dur)
    f = midi(m)
    idx = (1.2 + 1.6 * vel) * np.exp(-t / 0.35)
    body = np.sin(2 * np.pi * f * t + idx * np.sin(2 * np.pi * f * t))
    tine = np.sin(2 * np.pi * f * 14.0 * t) * np.exp(-t / 0.018) * 0.25 * vel
    trem = 1 + 0.08 * np.sin(2 * np.pi * 5.2 * t)
    e = env(len(t), 0.003, 0.8) * np.minimum(1, np.maximum(0, (dur - t) / 0.06))
    return (body + tine) * e * trem


def pluck(m, dur=0.22, cut=2600, q=5.0, vel=1.0):
    t = tt(dur)
    f = midi(m)
    x = saw(f, dur, fmax=10000) * 0.7 + np.sign(np.sin(2 * np.pi * f * 1.003 * t)) * 0.25
    fc = 250 + cut * vel * np.exp(-t / 0.045)
    y = svf_lowpass(x, fc, q)
    return y * env(len(t), 0.001, 0.09) * 0.8


def glass(m, dur=1.4, bright=1.0):
    """FM glass bell: inharmonic ratio 3.5, quick shimmer."""
    t = tt(dur)
    f = midi(m)
    idx = 2.4 * bright * np.exp(-t / 0.12)
    x = np.sin(2 * np.pi * f * t + idx * np.sin(2 * np.pi * f * 3.5 * t))
    x += 0.3 * np.sin(2 * np.pi * f * 2.0 * t) * np.exp(-t / 0.4)
    return x * env(len(t), 0.001, 0.55) * 0.5


def sub_note(m, dur):
    t = tt(dur)
    f = midi(m)
    x = np.sin(2 * np.pi * f * t) + 0.2 * np.sin(4 * np.pi * f * t)
    x = np.tanh(1.4 * x)
    return x * adsr(len(t), 0.004, 0.2, 0.8, dur - 0.03, 0.02)


def supersaw_chord(notes, dur, voices=7, detune=16.0, cutoff_curve=None, attack=0.6):
    n = int(dur * SR)
    out = np.zeros((2, n))
    offs = np.linspace(-detune, detune, voices)
    pans = np.linspace(-0.9, 0.9, voices)
    for m in notes:
        for c, p in zip(offs, pans):
            s = saw(midi(m) * 2 ** (c / 1200.0), dur, phase=rng.uniform(0, 2 * np.pi), fmax=9000)
            if cutoff_curve is not None:
                s = sweep_filter(s, "lowpass", cutoff_curve, block=512)
            a = (p + 1) * np.pi / 4
            out[0] += s * np.cos(a)
            out[1] += s * np.sin(a)
    out /= len(notes) * np.sqrt(voices)
    t = np.arange(n) / SR
    return out * np.minimum(1, t / attack)


def riser(dur, lo=300, hi=9000):
    n = int(dur * SR)
    u = np.arange(n) / n
    fc = lo * (hi / lo) ** (u ** 1.6)
    x = sweep_filter(noise(dur), "lowpass", fc, block=256)
    x = x - sweep_filter(x, "lowpass", fc * 0.3, block=256)
    pitch = 120 * (8 ** (u ** 1.3))
    tone = np.sin(2 * np.pi * np.cumsum(pitch) / SR) * 0.15
    return (x + tone) * u ** 2.2


def reverse_swell(dur=1.2):
    t = tt(dur)
    x = filt(noise(dur), "band", (1500, 9000)) * np.exp(-t / 0.35)
    return x[::-1] * 0.5


# --------------------------------------------------------------------------- foley
def fx_key(dur=0.06, heavy=False):
    """Mechanical keystroke: plastic tick, switch thock, spring ping."""
    t = tt(dur)
    tick = filt(noise(dur), "band", (2800, 8000)) * np.exp(-t / 0.0035)
    thock = np.sin(2 * np.pi * (230 if heavy else 300) * t) * np.exp(-t / 0.012) * 0.7
    ping = np.sin(2 * np.pi * 2350 * t) * np.exp(-t / 0.02) * 0.08
    bottom = np.zeros_like(t)
    m = t > 0.009
    bottom[m] = filt(noise(dur), "band", (1200, 4000))[m] * np.exp(-(t[m] - 0.009) / 0.004) * 0.5
    return (tick + thock + ping + bottom) * 0.9


def fx_snap(dur=0.35):
    """Magnetic snap: sub knock, metallic click, short ring that falls in pitch."""
    t = tt(dur)
    knock = np.sin(2 * np.pi * np.cumsum(55 + 90 * np.exp(-t / 0.02)) / SR) * np.exp(-t / 0.07)
    click = filt(noise(dur), "band", (3000, 12000)) * np.exp(-t / 0.002) * 0.8
    ring = np.sin(2 * np.pi * np.cumsum(3200 * (1 - 0.15 * np.minimum(1, t / 0.08))) / SR) * np.exp(-t / 0.05) * 0.12
    return stereo(np.tanh(1.4 * (knock * 0.9 + click + ring)), 3.0)


def fx_whoosh(dur=0.45, lo=500, hi=8000, peak=0.55, pan_from=-0.8, pan_to=0.8):
    n = int(dur * SR)
    u = np.arange(n) / n
    fc = lo * (hi / lo) ** np.clip(u / peak, 0, 1) * np.where(u > peak, (1 - (u - peak) / (1 - peak)) * 0.6 + 0.4, 1)
    x = noise(dur)
    y = sweep_filter(x, "lowpass", fc, block=128) - sweep_filter(x, "lowpass", fc * 0.35, block=128)
    shape = np.where(u < peak, (u / peak) ** 2.2, np.exp(-(u - peak) / 0.12))
    y = y * shape
    pan = pan_from + (pan_to - pan_from) * u
    a = (pan + 1) * np.pi / 4
    return np.vstack([y * np.cos(a), y * np.sin(a)]) * 1.4


def fx_pop(dur=0.25):
    """Laser-clean pop for the Element Zapper."""
    t = tt(dur)
    f = 3200 * np.exp(-t / 0.02) + 160
    zap = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.06)
    pop = filt(noise(dur), "band", (800, 6000)) * np.exp(-t / 0.004)
    sparkle = filt(noise(dur), "highpass", 9000) * np.exp(-t / 0.05) * 0.25
    return stereo(np.tanh(1.3 * (zap * 0.8 + pop + sparkle)), 6.0)


def fx_tick(dur=0.025, lo=2500, hi=8000):
    t = tt(dur)
    return filt(noise(dur), "band", (lo, hi)) * np.exp(-t / 0.002) * 0.6


def fx_flip(dur=0.12):
    """Prism tile flip: airy flick with a glassy edge tick."""
    t = tt(dur)
    air = filt(noise(dur), "band", (3000, 10000)) * np.sin(np.pi * np.clip(t / dur, 0, 1)) * 0.4
    edge = np.sin(2 * np.pi * 2960 * t) * np.exp(-t / 0.015) * 0.25
    return air + edge


def fx_ping(f=2637.0, dur=0.35):
    t = tt(dur)
    return (np.sin(2 * np.pi * f * t) + 0.3 * np.sin(2 * np.pi * f * 2.7 * t) * np.exp(-t / 0.05)) * np.exp(-t / 0.12) * 0.3


def fx_shimmer(dur=1.6):
    t = tt(dur)
    x = np.zeros_like(t)
    for f in (2093, 2637, 3136, 3951, 4699):
        x += np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * (0.5 + 0.5 * np.sin(2 * np.pi * rng.uniform(1.5, 4) * t))
    return x * np.sin(np.pi * np.clip(t / dur, 0, 1)) * 0.05


def glass_chime(f=1174.66, dur=2.6):
    """Resonant glass chime for the final mark: inharmonic free-bar partials."""
    t = tt(dur)
    x = np.zeros_like(t)
    for ratio, amp, dec in ((1.0, 1.0, 1.6), (2.756, 0.55, 0.9), (5.404, 0.3, 0.5), (8.933, 0.14, 0.3), (2.0, 0.25, 1.2)):
        x += amp * np.sin(2 * np.pi * f * ratio * t + rng.uniform(0, 6.28)) * np.exp(-t / dec)
    strike = filt(noise(dur), "highpass", 6000) * np.exp(-t / 0.004) * 0.4
    x = (x + strike) * (1 - np.exp(-t / 0.0008)) * 0.4
    return stereo(x, 9.0)


# --------------------------------------------------------------------------- events
KICKS, SNARES, HATS, STABS, FOLEY, KEYS = [], [], [], [], [], []
CUES = {}


def cue(name, k):
    CUES[name] = kt(k)


def foley(kind, k, vel=1.0, pan=0.0, **kw):
    t = kt(k)
    FOLEY.append((kind, t))
    if kind == "key":
        KEYS.append(t)
        place("fx", fx_key(heavy=kw.get("heavy", False)), t, 0.5 * vel, pan=pan, send=0.05)
    elif kind == "snap":
        place("fx", fx_snap(), t, 0.55 * vel, send=0.12)
    elif kind == "whoosh":
        d = kw.get("dur", 0.45)
        pk = kw.get("peak", 0.55)
        place("fx", fx_whoosh(d, kw.get("lo", 500), kw.get("hi", 8000), pk, kw.get("pf", -0.8), kw.get("pt", 0.8)), t - d * pk, 0.36 * vel, send=0.12)
    elif kind == "pop":
        place("fx", fx_pop(), t, 0.5 * vel, send=0.15)
    elif kind == "tick":
        place("fx", fx_tick(), t, 0.4 * vel, pan=pan)
    elif kind == "click":
        place("fx", fx_key(0.04), t, 0.42 * vel, pan=pan, send=0.05)
    elif kind == "flip":
        place("fx", fx_flip(), t, 0.5 * vel, pan=pan, send=0.15)
    elif kind == "ping":
        place("fx", fx_ping(kw.get("f", 2637.0)), t, 0.35 * vel, pan=pan, send=0.25)
    elif kind == "shimmer":
        place("fx", stereo(fx_shimmer(kw.get("dur", 1.6)), 11.0), t, 0.8 * vel, send=0.4)
    elif kind == "thump":
        place("fx", heartbeat(0.5, 90), t, 0.45 * vel)


def do_kick(k, gain=1.0):
    KICKS.append(kt(k))
    place("drums", kick(), kt(k), 0.95 * gain)


def do_snare(k, gain=1.0, send=0.16):
    SNARES.append(kt(k))
    place("drums", filt(snare(), "lowpass", 7000), kt(k), 0.46 * gain, send=send)


def do_hat(k, gain=1.0, open_=False, pan=0.18):
    HATS.append(kt(k))
    place("drums", hat(open_), kt(k), 0.12 * gain, pan=pan)


# --------------------------------------------------------------------------- harmony
# vi - IV - I - V in D major, one chord per bar
PROG = [
    {"name": "Bm9", "root": "B1", "tones": ["B3", "D4", "F#4", "A4", "C#5"], "arp": ["B4", "D5", "F#5", "A5", "C#6", "F#5"]},
    {"name": "Gmaj9", "root": "G1", "tones": ["G3", "B3", "D4", "F#4", "A4"], "arp": ["G4", "B4", "D5", "F#5", "A5", "D5"]},
    {"name": "Dmaj9", "root": "D2", "tones": ["D4", "F#4", "A4", "C#5", "E5"], "arp": ["D5", "F#5", "A5", "C#6", "E6", "A5"]},
    {"name": "Aadd9", "root": "A1", "tones": ["A3", "C#4", "E4", "B4", "E5"], "arp": ["A4", "C#5", "E5", "B5", "E6", "C#5"]},
]
NOTE["F#"] = 6
NOTE["C#"] = 1


def nmx(name):
    return nm(name) if name[1] not in "#" else 12 * (int(name[-1]) + 1) + NOTE[name[:-1]]


def chord_at(k):
    return PROG[int(np.floor(k / 4)) % 4]


GAP = (-0.5, 0.0)  # pre-drop dropout
in_gap = lambda k: GAP[0] <= k < GAP[1]

# ---------------- intro 0 .. 7 s: heartbeat + glass arpeggio + riser
K0 = (0.0 - DROP) / BEAT  # about -14.47
for k in np.arange(-14, -4, 2.0):
    v = 0.55 + 0.45 * (k + 14) / 10
    place("drums", heartbeat(), kt(k), 0.8 * v)
    place("drums", heartbeat(0.4, 60), kt(k + 0.32), 0.55 * v)
for k in np.arange(-4, -0.5, 1.0):
    place("drums", heartbeat(), kt(k), 0.95)
    place("drums", heartbeat(0.4, 60), kt(k + 0.3), 0.6)
cue("heart0", -14)

# glass arpeggio: 8ths from the start, 16ths from k = -8, opening up
for k in np.arange(-14.5, -0.5, 0.25):
    step = int(round((k - np.floor(k)) * 4))
    if k < -8 and step % 2:
        continue
    ch = chord_at(k)
    idx = int(round((k + 16) * 4))
    note = ch["arp"][idx % len(ch["arp"])]
    prog = (k + 14.5) / 14
    place("music", glass(nmx(note) + 12 * (idx % 7 == 3), 1.2, 0.4 + 0.8 * prog), kt(k), 0.06 + 0.1 * prog,
          pan=0.5 * np.sin(idx * 1.3), send=0.35, delay=0.25)
# soft pad under the intro
for bar in range(-4, 0):
    ch = PROG[bar % 4]
    d = 4 * BEAT
    n = int(d * SR)
    cc = np.full(n, 600 + 300 * (bar + 4))
    pad = supersaw_chord([nmx(x) for x in ch["tones"][:4]], d + 0.3, voices=5, detune=12, cutoff_curve=cc, attack=0.8)
    place("music", pad, kt(bar * 4), 0.10, send=0.3)
# hats
for k in np.arange(-8, -0.5, 0.5):
    do_hat(k, 0.35 + 0.3 * (k + 8) / 8)
for k in np.arange(-4, -0.5, 0.25):
    if (k * 4) % 2:
        do_hat(k, 0.3, pan=-0.2)
place("fx", stereo(riser(kt(-0.5) - 2.8, 250, 10000), 8), 2.8, 0.22, send=0.2)
place("fx", stereo(reverse_swell(1.0), 6), kt(0) - 1.0, 0.45, send=0.2)
foley("shimmer", -14.2, vel=0.9, dur=3.0)
foley("shimmer", -8, vel=0.8, dur=2.4)
cue("hook", -15)

# ---------------- the drop at 7.0 s
cue("drop", 0)
place("drums", rimshot(), kt(0), 0.75, send=0.2)
place("drums", sub_drop(), kt(0), 0.85)
place("drums", crash(), kt(0), 0.9, send=0.2)
foley("snap", 0, vel=1.0)
foley("snap", 0.5, vel=0.7)
foley("snap", 1.0, vel=0.85)
foley("whoosh", 0, dur=0.6, peak=0.75, lo=300, hi=9000)

# ---------------- groove k = 0 .. 76
for k in range(0, SWELL_K):
    do_kick(k, 1.0 if k else 0.9)
    if k % 4 in (1, 3):
        do_snare(k)
    for s in range(4):
        kk = k + s / 4
        if s == 2:
            do_hat(kk, 0.9, open_=(k % 2 == 1))
        else:
            do_hat(kk, 0.55 if s in (1, 3) else 0.35, pan=0.25 if s == 1 else -0.15)
    if k % 8 == 7:
        place("drums", shaker(), kt(k + 0.75), 0.4, pan=0.4)

# sub bass: off-beat 8ths with 16th pickups
for k in range(0, SWELL_K):
    ch = chord_at(k)
    root = nmx(ch["root"])
    place("bass", sub_note(root, BEAT * 0.42), kt(k + 0.5), 0.55)
    if k % 4 == 3:
        place("bass", sub_note(root + 12, BEAT * 0.18), kt(k + 0.75), 0.4)
    if k % 2 == 0:
        place("bass", sub_note(root, BEAT * 0.18), kt(k + 0.25), 0.28)

# Rhodes stabs (syncopated), warm, mid register
STAB_PATTERN = [0.0, 0.75, 1.5, 2.5, 3.25]
for bar in range(0, SWELL_K // 4):
    ch = PROG[bar % 4]
    for j, off in enumerate(STAB_PATTERN):
        k = bar * 4 + off
        STABS.append(kt(k))
        vel = 1.0 if j in (0, 2) else 0.75
        d = 0.32 if j != 0 else 0.6
        for i, note in enumerate(ch["tones"]):
            place("music", rhodes(nmx(note), d, vel), kt(k) + i * 0.004, 0.13 * vel, pan=(i - 2) * 0.2, send=0.18)

# modular plucks: 16th arp with a gate pattern, from k = 8, featured in the palette scene
GATE = [1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1]
for k16 in range(8 * 4, SWELL_K * 4):
    if not GATE[k16 % 16]:
        continue
    k = k16 / 4
    ch = chord_at(k)
    note = ch["arp"][(k16 * 3) % len(ch["arp"])]
    feature = 24 <= k < 40 or 54 <= k < 68
    accent = 1.0 if k16 % 4 == 0 else 0.7
    place("music", pluck(nmx(note), 0.2, 2200 + 1400 * feature, 5.0, accent), kt(k),
          (0.16 if feature else 0.1) * accent, pan=0.45 if k16 % 2 else -0.45, send=0.12, delay=0.2)

# lighter glass layer over the second half
for k16 in range(40 * 4, SWELL_K * 4, 2):
    k = k16 / 4
    ch = chord_at(k)
    if (k16 // 2) % 3:
        continue
    note = ch["arp"][(k16 // 2) % len(ch["arp"])]
    place("music", glass(nmx(note) + 12, 1.0, 0.6), kt(k), 0.035, pan=0.6 * np.sin(k16), send=0.4, delay=0.3)

# section punctuation
for k in (12, 24, 40, 54, 68):
    place("drums", crash(2.2), kt(k), 0.55, send=0.15)

# ---------------- build into the finale: riser + snare roll
place("fx", stereo(riser(kt(76) - kt(68), 300, 11000), 9), kt(68), 0.2, send=0.2)
for k16 in range(72 * 4, 76 * 4):
    k = k16 / 4
    g = 0.25 + 0.75 * ((k - 72) / 4) ** 1.5
    if k16 % 4 == 0 or k >= 74:
        do_snare(k, g * 0.8, send=0.2)

# ---------------- finale swell k = 76 .. 84, cut to silence at 84
cue("swell", SWELL_K)
cue("cut", CUT_K)
SW_D = kt(CUT_K) - kt(SWELL_K)
place("drums", crash(3.0), kt(76), 1.0, send=0.25)
place("drums", sub_drop(1.6), kt(76), 0.7)
for k in range(76, 84):
    do_kick(k, 1.0)
    if k % 2 == 1:
        do_snare(k, 0.9)
    for s in range(4):
        do_hat(k + s / 4, 0.4 + 0.4 * (s == 2))
for k16 in range(80 * 4, 84 * 4):
    k = k16 / 4
    g = 0.4 + 0.6 * (k - 80) / 4
    place("drums", tom(98 if k16 % 2 else 82), kt(k), 0.45 * g, pan=-0.3 if k16 % 2 else 0.3)
for k in np.arange(76, 84, 0.5):
    place("bass", sub_note(nmx("D2"), BEAT * 0.45), kt(k + 0.25), 0.55)

n_sw = int(SW_D * SR)
u = np.arange(n_sw) / n_sw
strings = supersaw_chord([nm("D3"), nmx("A3"), nmx("D4"), nmx("F#4"), nmx("A4"), nmx("E5")], SW_D, 7, 18,
                         cutoff_curve=500 + 9000 * u ** 1.8, attack=0.4)
strings *= (0.35 + 0.65 * u ** 1.4)
place("music", strings, kt(76), 0.55, send=0.3)
brass_notes = [nmx("D3"), nmx("A3"), nmx("D4"), nmx("F#4")]
for k in (76, 78, 80, 82, 83):
    d = BEAT * (1.6 if k < 83 else 1.0)
    nn = int(d * SR)
    cc = 400 + 4000 * np.exp(-np.arange(nn) / SR / 0.25) + 1500 * (k - 76) / 7
    br = supersaw_chord(brass_notes, d, 3, 8, cutoff_curve=cc, attack=0.02)
    place("music", br * adsr(nn, 0.02, 0.3, 0.7, d - 0.08, 0.04), kt(k), 0.38 + 0.05 * (k - 76), send=0.25)
for k in range(76, 84):
    ch_note = ["D6", "A5", "F#6", "E6", "D6", "A6", "F#6", "E6"][k - 76]
    place("music", glass(nmx(ch_note), 0.9, 1.0), kt(k), 0.07, pan=0.4 * np.sin(k), send=0.4)

# ---------------- choreography and foley (frames come out in beats.ts)
# scene 2: welcome tour + spaces
cue("tour", 0)
cue("assemble1", 0)
cue("assemble2", 0.5)
cue("assemble3", 1.0)
for i in range(3):
    foley("flip", 2 + i * 0.5, vel=0.8, pan=-0.4 + 0.4 * i)
cue("tourFan", 2)
cue("importStreak", 4.5)
foley("whoosh", 4.5, dur=0.5, peak=0.5, pf=-0.6, pt=0.9, vel=0.9)
foley("tick", 5.5)
cue("spacesTilt", 6)
foley("whoosh", 6, dur=0.5, peak=0.6, lo=300, hi=4000, vel=0.6)
for i, k in enumerate((8, 9, 10)):
    foley("flip", k, vel=1.0, pan=-0.2 + 0.2 * i)
    foley("ping", k, f=[1760.0, 2217.5, 2637.0][i], vel=0.5)
cue("spaceZen", 8)
cue("spaceWork", 9)
cue("spacePersonal", 10)
# scene 3: sidebar collapse + mini player
cue("sidebar", 12)
foley("key", 12.5, heavy=True)
foley("key", 13.0)
cue("ctrlS", 12.5)
cue("collapse", 13)
foley("whoosh", 13, dur=0.42, peak=0.45, pf=0.6, pt=-0.6, lo=400, hi=6000)
cue("rackFocus", 16)
cue("mediaHover", 19)
foley("tick", 19, vel=0.5)
cue("mediaMute", 21)
foley("click", 21, vel=0.9)
cue("mediaDismiss", 22.5)
foley("click", 22.5, vel=0.6)
# scene 4: command palette
cue("palette", 24)
cue("whipPalette", 25)
foley("whoosh", 25, dur=0.32, peak=0.5, lo=700, hi=9000, pf=0.9, pt=-0.9)
foley("key", 25.75, heavy=True)
foley("key", 26.0)
cue("ctrlK", 25.75)
cue("paletteOpen", 26)
foley("snap", 26, vel=0.6)
TYPE1 = [27.0, 27.25, 27.5, 27.75, 28.0]
for k in TYPE1:
    foley("key", k, vel=0.8, pan=0.1)
cue("type1", 27)
cue("pills1", 28)
foley("tick", 28.5, vel=0.6)
foley("key", 30.5, heavy=True)  # enter
cue("enter1", 30.5)
foley("key", 31.5, vel=0.7)    # clear
cue("clear", 31.5)
TYPE2 = [32.0, 32.25, 32.5, 32.75, 33.0]
for k in TYPE2:
    foley("key", k, vel=0.8, pan=-0.1)
cue("type2", 32)
cue("pills2", 33)
foley("tick", 33.5, vel=0.6)
foley("key", 36.0, heavy=True)
cue("enter2", 36)
cue("paletteClose", 38)
foley("whoosh", 38, dur=0.4, peak=0.5, pf=0.0, pt=0.0, lo=300, hi=3000, vel=0.6)
# scene 5: split view
cue("split", 40)
foley("whoosh", 40, dur=0.6, peak=0.6, lo=250, hi=3500, vel=0.6)
cue("grab", 42)
foley("click", 42, vel=0.9)
cue("dragStart", 42.5)
foley("whoosh", 44, dur=1.0, peak=0.6, lo=300, hi=2500, pf=-0.5, pt=0.6, vel=0.6)
cue("dropTab", 46)
foley("snap", 46, vel=1.0)
cue("cleave", 46)
cue("splitterDrag", 49)
for k in (49.0, 49.5, 50.0, 50.5, 51.0):
    foley("tick", k, vel=0.4)
cue("splitterRelease", 51.5)
foley("snap", 51.5, vel=0.5)
# scene 6: extensions + zapper
cue("extensions", 54)
cue("whipStore", 55)
foley("whoosh", 55, dur=0.32, peak=0.5, lo=700, hi=9000, pf=-0.9, pt=0.9)
cue("addClick", 57)
foley("click", 57, vel=1.0)
cue("badgeFly", 57.25)
foley("whoosh", 57.6, dur=0.5, peak=0.7, lo=900, hi=10000, pf=0.0, pt=0.7, vel=0.7)
cue("badgeLand", 58.25)
foley("snap", 58.25, vel=0.6)
foley("ping", 58.25, f=2637.0, vel=0.6)
cue("popupOpen", 59)
foley("whoosh", 59, dur=0.35, peak=0.4, lo=500, hi=6000, pf=0.5, pt=0.5, vel=0.5)
cue("zapperKeys", 62)
foley("key", 62.0, heavy=True)
foley("key", 62.25)
foley("key", 62.5)
cue("reticle", 62.75)
foley("whoosh", 63.5, dur=1.0, peak=0.5, lo=1200, hi=5000, pf=-0.7, pt=0.7, vel=0.35)
cue("zap", 65)
foley("pop", 65, vel=1.0)
# scene 7: tab sleeping + shield HUD
cue("sleep", 68)
for i in range(12):
    foley("tick", 68 + i * 0.125, vel=0.35 + 0.03 * i, pan=-0.6 + 0.1 * i)
cue("cardsStacked", 70)
cue("sleepDim", 70)
foley("whoosh", 70, dur=0.6, peak=0.4, lo=200, hi=2500, pf=0, pt=0, vel=0.5)
cue("counterStart", 70.5)
cue("counterEnd", 73.5)
for i in range(12):
    foley("tick", 70.5 + i * 0.25, vel=0.3, pan=0.3)
foley("ping", 73.5, f=3136.0, vel=0.6)
cue("shield", 71)
for k in (71.5, 72.25, 72.75, 73.25, 74.0, 74.5):
    foley("ping", k, f=float(rng.choice([2093, 2349, 2637, 3136])), vel=0.3, pan=float(rng.uniform(-0.6, 0.6)))
# scene 8
cue("finale", 78)
cue("headline", 80)
foley("whoosh", 80, dur=0.4, peak=0.5, lo=400, hi=7000, vel=0.6)
cue("headline2", 81)
cue("logo", CUT_K)
cue("end", (DUR - DROP) / BEAT)

# =========================================================================== mix
def sidechain_curve(kicks, depth, release=0.1):
    g = np.ones(N)
    for k_ in kicks:
        a = int(k_ * SR)
        if a >= N:
            continue
        span = min(N - a, int(release * 6 * SR))
        x = np.arange(span) / SR
        duck = 1 - depth * np.minimum(1, x / 0.003) * np.exp(-x / release)
        g[a : a + span] = np.minimum(g[a : a + span], duck)
    return g


# pre-drop dropout: everything but fx and the reverse swell goes quiet for half a beat
gap = np.ones(N)
g0, g1 = int(kt(GAP[0]) * SR), int(kt(GAP[1]) * SR)
gap[g0:g1] = 0.0
gap[g0 - 240 : g0] = np.linspace(1, 0, 240)
BUS["music"] *= gap
BUS["drums"][:, g0:g1] *= 0.0
BUS["drums"][:, g0 - 240 : g0] *= np.linspace(1, 0, 240)
BUS["delay"] *= gap

sc = sidechain_curve(KICKS, 0.8)
bass = BUS["bass"] * sc
music = BUS["music"] * sidechain_curve(KICKS, 0.45, 0.12)

# ping-pong delay (dotted 8th)
dly = int(BEAT * 0.75 * SR)
dl = np.zeros((2, N))
src = filt(BUS["delay"], "band", (400, 7000))
fb = 0.42
for i in range(1, 6):
    off = dly * i
    if off >= N:
        break
    ch = i % 2
    dl[ch, off:] += (src[0, : N - off] + src[1, : N - off]) * 0.5 * fb ** (i - 1)

# convolution reverb, synthetic stereo IR
rt = 2.2
nir = int(2.8 * SR)
tir = np.arange(nir) / SR
irs = []
for _ in range(2):
    ir = rng.standard_normal(nir) * np.exp(-6.9 * tir / rt)
    ir = filt(filt(ir, "lowpass", 7500), "highpass", 220)
    ir = np.concatenate([np.zeros(int(0.02 * SR)), ir])
    irs.append(ir / np.sqrt(np.sum(ir ** 2)))
send = BUS["send"] + dl * 0.3
wet = np.vstack([signal.fftconvolve(send[0], irs[0])[:N], signal.fftconvolve(send[1], irs[1])[:N]]) * 0.85

mix = BUS["drums"] + bass + music + dl * 0.55 + BUS["fx"] + wet
mix = filt(mix, "highpass", 24)


def compressor(x, thresh_db=-16, ratio=2.2, attack=0.006, release=0.14):
    lvl = np.max(np.abs(x), axis=0)
    a_a = np.exp(-1 / (attack * SR))
    a_r = np.exp(-1 / (release * SR))
    e1 = signal.lfilter([1 - a_r], [1, -a_r], lvl)
    e = np.maximum(e1, signal.lfilter([1 - a_a], [1, -a_a], lvl))
    db = 20 * np.log10(np.maximum(e, 1e-9))
    gr = -np.maximum(0, db - thresh_db) * (1 - 1 / ratio)
    return x * 10 ** (gr / 20), float(np.min(gr))


def true_peak(x):
    return float(np.max(np.abs(signal.resample_poly(x, 4, 1, axis=-1))))


def k_weight(x):
    """ITU-R BS.1770 K-weighting at 48 kHz (pre-filter + RLB high-pass)."""
    b1, a1 = [1.53512485958697, -2.69169618940638, 1.19839281085285], [1.0, -1.69065929318241, 0.73248077421585]
    b2, a2 = [1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621]
    return signal.lfilter(b2, a2, signal.lfilter(b1, a1, x, axis=-1), axis=-1)


def lufs_integrated(x):
    y = k_weight(x)
    blk, hop = int(0.4 * SR), int(0.1 * SR)
    ms = []
    for i in range(0, y.shape[1] - blk, hop):
        ms.append(np.sum(np.mean(y[:, i : i + blk] ** 2, axis=1)))
    ms = np.array(ms)
    l = -0.691 + 10 * np.log10(np.maximum(ms, 1e-12))
    ms = ms[l > -70]
    rel = -0.691 + 10 * np.log10(np.mean(ms)) - 10
    ms = ms[(-0.691 + 10 * np.log10(ms)) > rel]
    return float(-0.691 + 10 * np.log10(np.mean(ms)))


cut_i = int(kt(CUT_K) * SR)
mix = mix / (np.max(np.abs(mix)) + 1e-9) * 0.9
mix, max_gr = compressor(mix)
mix = np.tanh(1.3 * mix) / np.tanh(1.3)
# abrupt cut into silence (3 ms ramp so it doesn't click)
ramp = int(0.003 * SR)
mix[:, cut_i - ramp : cut_i] *= np.linspace(1, 0, ramp)
mix[:, cut_i:] = 0.0

# loudness: aim for about -14 LUFS with true peak at or under -1 dBTP
TARGET_LUFS = -14.0
TP_CEIL = 10 ** (-1.0 / 20)
for _ in range(4):
    g = 10 ** ((TARGET_LUFS - lufs_integrated(mix)) / 20)
    mix = mix * g
    # peak control: soft-knee limit anything over the ceiling, then check true peak again
    over = np.abs(mix) > 0.85
    if np.any(over):
        mix = np.where(over, np.sign(mix) * (0.85 + 0.13 * np.tanh((np.abs(mix) - 0.85) / 0.13)), mix)
    tp = true_peak(mix)
    if tp > TP_CEIL:
        mix *= TP_CEIL / tp * 0.995

# the final chime rings in the silence, added after the bus so nothing pumps it
CH_D = (N - cut_i) / SR + 0.01
chime = glass_chime(1174.66, CH_D)
chime += glass_chime(1760.0, CH_D) * 0.35
chime = chime[:, : N - cut_i]
chime_wet = np.vstack([signal.fftconvolve(chime[0], irs[0])[: chime.shape[1]], signal.fftconvolve(chime[1], irs[1])[: chime.shape[1]]])
chime = chime + chime_wet * 0.5
chime *= 0.6 * TP_CEIL / true_peak(chime)
mix[:, cut_i:] += chime
FOLEY.append(("chime", kt(CUT_K)))
fade_n = int(0.4 * SR)
mix[:, -fade_n:] *= np.linspace(1, 0, fade_n) ** 2

dither = (rng.random(mix.shape) - rng.random(mix.shape)) / 32768.0
pcm = np.clip(np.round((mix + dither) * 32767), -32768, 32767).astype(np.int16)
os.makedirs(os.path.join(ROOT, "public"), exist_ok=True)
wav_path = os.path.join(ROOT, "public", "flagship_soundtrack.wav")
wavfile.write(wav_path, SR, pcm.T)

f = pcm.astype(np.float64) / 32768.0
clipped = int(np.sum(np.abs(pcm.astype(np.int32)) >= 32767))
report = {
    "file": os.path.relpath(wav_path, ROOT),
    "duration_s": round(pcm.shape[1] / SR, 3),
    "integrated_lufs": round(lufs_integrated(f), 2),
    "true_peak_dbtp_4x": round(20 * np.log10(true_peak(f)), 2),
    "sample_peak_dbfs": round(20 * np.log10(np.max(np.abs(f))), 2),
    "clipped_samples": clipped,
    "bus_compressor_max_gain_reduction_db": round(max_gr, 2),
    "lr_correlation": round(float(np.corrcoef(f[0], f[1])[0, 1]), 3),
    "after_cut_peak_dbfs": round(20 * np.log10(np.max(np.abs(f[:, cut_i:])) + 1e-9), 2),
}
print(json.dumps(report, indent=2))

# --------------------------------------------------------------------------- per-frame bands
TOTAL_F = int(DUR * FPS)
mono = f.mean(axis=0)
win = int(SR / FPS * 2)
edges = np.geomspace(40, 14000, 17)
freqs = np.fft.rfftfreq(win, 1 / SR)
han = np.hanning(win)
levels, bands = [], []
for i in range(TOTAL_F):
    c = int((i + 0.5) * SR / FPS)
    a = max(0, c - win // 2)
    seg = mono[a : a + win]
    if len(seg) < win:
        seg = np.pad(seg, (0, win - len(seg)))
    rms = np.sqrt(np.mean(seg ** 2))
    levels.append(rms)
    spec = np.abs(np.fft.rfft(seg * han))
    row = []
    for b in range(16):
        m = (freqs >= edges[b]) & (freqs < edges[b + 1])
        row.append(np.sqrt(np.mean(spec[m] ** 2)) if np.any(m) else 0.0)
    bands.append(row)
levels = np.array(levels)
bands = 20 * np.log10(np.array(bands) + 1e-6)
bands = np.clip((bands - (np.max(bands) - 60)) / 60, 0, 1)
levels = np.clip(levels / (np.percentile(levels, 99) + 1e-9), 0, 1)

os.makedirs(os.path.join(ROOT, "src", "flagship"), exist_ok=True)
with open(os.path.join(ROOT, "src", "flagship", "audioBands.ts"), "w") as fh:
    fh.write("// AUTO-GENERATED by scripts/flagship_music.py from the final mix. Do not edit.\n")
    fh.write("// LEVELS[frame] 0..99, BANDS is 16 values per frame (40 Hz .. 14 kHz, log spaced), 0..99.\n")
    fh.write("export const LEVELS: number[] = " + json.dumps([int(v * 99) for v in levels]) + ";\n")
    flat = [int(v * 99) for row in bands for v in row]
    fh.write("const B: number[] = " + json.dumps(flat) + ";\n")
    fh.write("export const band = (frame: number, i: number): number => (B[Math.max(0, Math.min(" + str(TOTAL_F - 1) + ", Math.round(frame))) * 16 + i] ?? 0) / 99;\n")
    fh.write("export const level = (frame: number): number => (LEVELS[Math.max(0, Math.min(" + str(TOTAL_F - 1) + ", Math.round(frame)))] ?? 0) / 99;\n")


# --------------------------------------------------------------------------- beats.ts
def frames(ts):
    return sorted({fr(t_) for t_ in ts if 0 <= t_ <= DUR})


foley_f = sorted(({"frame": fr(t_), "type": k_} for k_, t_ in FOLEY if 0 <= t_ <= DUR), key=lambda e: e["frame"])
scene_f = {k_: (0 if v < 0 else fr(kt(v))) for k_, v in SCENES.items()}
lines = [
    "// AUTO-GENERATED by scripts/flagship_music.py. Do not edit by hand:",
    "// change the music script and run it again, so audio and picture stay locked.",
    "// Values are frames at 60 fps. Beat k sits at frame (7 + k * 60/124) * 60; beat 0 is the drop.",
    "",
    f"export const FPS = {FPS};",
    f"export const BPM = {BPM};",
    f"export const BEAT_FRAMES = {BEAT * FPS};",
    f"export const DURATION_FRAMES = {TOTAL_F};",
    f"/** Exact (fractional) frame of beat k. */",
    f"export const kf = (k: number): number => ({DROP} + k * {BEAT}) * {FPS};",
    "",
    f"export const KICKS: number[] = {json.dumps(frames(KICKS))};",
    f"export const SNARES: number[] = {json.dumps(frames(SNARES))};",
    f"export const HATS: number[] = {json.dumps(frames(HATS))};",
    f"export const STABS: number[] = {json.dumps(frames(STABS))};",
    f"export const KEYS: number[] = {json.dumps(frames(KEYS))};",
    "",
    "export type FoleyType = 'key' | 'snap' | 'whoosh' | 'pop' | 'tick' | 'click' | 'flip' | 'ping' | 'shimmer' | 'thump' | 'chime';",
    "export const FOLEY: {frame: number; type: FoleyType}[] = [",
] + [f"  {{frame: {e['frame']}, type: '{e['type']}'}}," for e in foley_f] + [
    "];",
    "",
    "export const SCENE = {",
] + [f"  {k_}: {v}," for k_, v in scene_f.items()] + [
    "} as const;",
    "",
    "/** Choreography cues (frames). */",
    "export const CUE = {",
] + [f"  {k_}: {fr(v)},  // {v:.4f} s" for k_, v in CUES.items() if 0 <= v <= DUR + 1] + [
    "} as const;",
    "",
]
with open(os.path.join(ROOT, "src", "flagship", "beats.ts"), "w") as fh:
    fh.write("\n".join(lines))
print(f"wrote {report['file']}, src/flagship/beats.ts, src/flagship/audioBands.ts; kicks {len(KICKS)}, snares {len(SNARES)}, keys {len(KEYS)}")

# independent check with ffmpeg's EBU R128 meter
try:
    out = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", wav_path, "-af", "ebur128=peak=true", "-f", "null", "-"],
                         capture_output=True, text=True).stderr
    tail = out[out.rfind("Summary:"):]
    print("ffmpeg ebur128", " ".join(tail.split()))
except FileNotFoundError:
    pass

if clipped or true_peak(f) > 10 ** (-0.9 / 20):
    print("LEVEL CHECK FAILED", file=sys.stderr)
    sys.exit(1)

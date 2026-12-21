#!/usr/bin/env python3
"""
Atlas launch film soundtrack: 57 s, 124 BPM electronic-orchestral cue with UI foley,
locked to the approved 8-frame storyboard (29 bars).

Everything is synthesized from oscillators and noise with numpy + scipy (the synth
voices are shared with scripts/launch_music.py). No samples or recordings.

Outputs
  public/launch_soundtrack.wav  48 kHz, 16-bit, stereo
  src/launch/beats.ts           frames (60 fps) of kicks, snares, foley and cues
  src/launch/audioBands.ts      per-frame level + 16-band spectrum of the final mix

Timing: beat k sits at k * 60/124 s (beat 0 is frame 0). One bar = 4 beats = 1.935 s.
  F1 cold open 0-12 | F2 meet 12-24 | F3 spaces 24-40 | F4 palette 40-56
  F5 split 56-72    | F6 focus 72-88 | F7 montage 88-100 | F8 hero 100-116
The music cuts at beat 112 and the glass chime rings over the end card.

Run:  python3 scripts/launch_music.py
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
DUR = 57.0
N = int(SR * DUR)
DROP = 0.0
SCENES = {"open": 0, "meet": 12, "spaces": 24, "palette": 40, "split": 56, "focus": 72, "montage": 88, "hero": 100}
CUT_K = 112

rng = np.random.default_rng(2026)


def kt(k):
    """Time (s) of beat k."""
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




GAP = (99.5, 100.0)  # half a beat of silence before the hero reveal
in_gap = lambda k: GAP[0] <= k < GAP[1]
GAP0 = (11.5, 12.0)  # blackout before the drop


def pad(chord_tones, k, bars, gain, c0=500, c1=2400, attack=0.8, send=0.3):
    d = bars * 4 * BEAT
    n = int(d * SR)
    u = np.arange(n) / n
    p = supersaw_chord([nmx(x) for x in chord_tones], d + 0.25, voices=5, detune=12, cutoff_curve=c0 + (c1 - c0) * u, attack=attack)
    place("music", p, kt(k), gain, send=send)


def brass(notes, k, beats=1.6, gain=0.36):
    d = BEAT * beats
    nn = int(d * SR)
    cc = 400 + 4200 * np.exp(-np.arange(nn) / SR / 0.25)
    br = supersaw_chord([nmx(x) for x in notes], d, 3, 8, cutoff_curve=cc, attack=0.02)
    place("music", br * adsr(nn, 0.02, 0.3, 0.7, d - 0.08, 0.04), kt(k), gain, send=0.25)


# ========================================================== F1 cold open, beats 0..12
for k in np.arange(0, 8, 2.0):
    v = 0.6 + 0.4 * k / 8
    place("drums", heartbeat(), kt(k), 0.85 * v)
    place("drums", heartbeat(0.4, 60), kt(k + 0.32), 0.55 * v)
for k in np.arange(8, 11.5, 1.0):
    place("drums", heartbeat(), kt(k), 0.95)
    place("drums", heartbeat(0.4, 60), kt(k + 0.3), 0.6)
# glass FM pluck arpeggio: 8ths, then 16ths from beat 6, opening up
for k in np.arange(0.5, 11.5, 0.25):
    step = int(round((k - np.floor(k)) * 4))
    if k < 6 and step % 2:
        continue
    ch = chord_at(k)
    idx = int(round(k * 4))
    note = ch["arp"][idx % len(ch["arp"])]
    prog = k / 11.5
    place("music", glass(nmx(note) + 12 * (idx % 7 == 3), 1.2, 0.4 + 0.8 * prog), kt(k), 0.06 + 0.1 * prog,
          pan=0.5 * np.sin(idx * 1.3), send=0.35, delay=0.25)
for bar in range(0, 3):
    pad(PROG[bar % 4]["tones"][:4], bar * 4, 1, 0.09, 400 + 300 * bar, 900 + 400 * bar)
for k in np.arange(6, 11.5, 0.5):
    do_hat(k, 0.3 + 0.3 * (k - 6) / 6)
place("fx", stereo(riser(kt(11.5) - kt(5), 250, 10000), 8), kt(5), 0.24, send=0.2)
place("fx", stereo(reverse_swell(1.0), 6), kt(12) - 1.0, 0.5, send=0.2)
foley("shimmer", 0.2, vel=0.9, dur=3.0)
for i, k in enumerate((6, 7, 8, 9, 10)):
    cue(f"word{i}", k)
    foley("ping", k, f=[1760.0, 2217.5, 2637.0, 2960.0, 3520.0][i], vel=0.45, pan=-0.4 + 0.2 * i)
cue("wordsOut", 11)
foley("whoosh", 11.4, dur=0.5, peak=0.8, lo=400, hi=9000, vel=0.7)
cue("blackout", 11.5)

# ========================================================== the drop, beat 12
cue("drop", 12)
place("drums", rimshot(), kt(12), 0.75, send=0.2)
place("drums", sub_drop(), kt(12), 0.85)
place("drums", crash(), kt(12), 0.9, send=0.2)
foley("whoosh", 12, dur=0.6, peak=0.7, lo=300, hi=9000)
for i, k in enumerate((12, 12.5, 13, 13.5)):
    cue(f"layer{i}", k)
    foley("snap", k, vel=0.55 + 0.15 * (i == 3))
    foley("click", k + 0.02, vel=0.6, pan=-0.3 + 0.2 * i)

# ========================================================== groove, beats 12..99.5
for k in range(12, 100):
    if k >= 99:
        do_kick(k, 0.9)
        continue
    do_kick(k, 1.0)
    if k % 4 in (1, 3) and not (96 <= k < 100):
        do_snare(k)
    for s in range(4):
        kk = k + s / 4
        if in_gap(kk):
            continue
        if s == 2:
            do_hat(kk, 0.9, open_=(k % 2 == 1))
        else:
            do_hat(kk, 0.55 if s in (1, 3) else 0.35, pan=0.25 if s == 1 else -0.15)
    if k % 8 == 7:
        place("drums", shaker(), kt(k + 0.75), 0.4, pan=0.4)

for k in range(12, 100):
    ch = chord_at(k)
    root = nmx(ch["root"])
    place("bass", sub_note(root, BEAT * 0.42), kt(k + 0.5), 0.55)
    if k % 4 == 3:
        place("bass", sub_note(root + 12, BEAT * 0.18), kt(k + 0.75), 0.4)
    if k % 2 == 0:
        place("bass", sub_note(root, BEAT * 0.18), kt(k + 0.25), 0.28)

STAB_PATTERN = [0.0, 0.75, 1.5, 2.5, 3.25]
for bar in range(3, 25):
    ch = PROG[bar % 4]
    for j, off in enumerate(STAB_PATTERN):
        k = bar * 4 + off
        if k >= 99.5:
            continue
        STABS.append(kt(k))
        vel = 1.0 if j in (0, 2) else 0.75
        d = 0.32 if j != 0 else 0.6
        for i, note in enumerate(ch["tones"]):
            place("music", rhodes(nmx(note), d, vel), kt(k) + i * 0.004, 0.12 * vel, pan=(i - 2) * 0.2, send=0.18)

GATE = [1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1]
for k16 in range(24 * 4, 99 * 4):
    if not GATE[k16 % 16]:
        continue
    k = k16 / 4
    ch = chord_at(k)
    note = ch["arp"][(k16 * 3) % len(ch["arp"])]
    feature = 40 <= k < 56 or 72 <= k < 88
    accent = 1.0 if k16 % 4 == 0 else 0.7
    place("music", pluck(nmx(note), 0.2, 2200 + 1400 * feature, 5.0, accent), kt(k),
          (0.16 if feature else 0.09) * accent, pan=0.45 if k16 % 2 else -0.45, send=0.12, delay=0.2)

# orchestral bed: strings under every section, brass hits on section downbeats
for bar in range(6, 25):
    pad(PROG[bar % 4]["tones"], bar * 4, 1, 0.07 + 0.03 * (bar >= 14), 600, 1800 + 600 * (bar >= 14), attack=0.3)
for k in (24, 40, 56, 72, 88):
    ch = chord_at(k)
    brass([ch["root"][0] + "3", ch["tones"][1], ch["tones"][2], ch["tones"][3]], k, 1.6, 0.3)
    place("drums", crash(2.2), kt(k), 0.55, send=0.15)
for k16 in range(56 * 4, 99 * 4, 2):
    k = k16 / 4
    if (k16 // 2) % 3:
        continue
    ch = chord_at(k)
    note = ch["arp"][(k16 // 2) % len(ch["arp"])]
    place("music", glass(nmx(note) + 12, 1.0, 0.6), kt(k), 0.035, pan=0.6 * np.sin(k16), send=0.4, delay=0.3)

# montage build: riser, snare roll, reverse swell, half-beat silence
place("fx", stereo(riser(kt(99.5) - kt(92), 300, 11000), 9), kt(92), 0.22, send=0.2)
for k16 in range(96 * 4, int(99.5 * 4)):
    k = k16 / 4
    g = 0.3 + 0.7 * ((k - 96) / 3.5) ** 1.5
    do_snare(k, g * 0.8, send=0.2)
place("fx", stereo(reverse_swell(1.1), 6), kt(100) - 1.1, 0.55, send=0.25)

# ========================================================== F8 hero, beats 100..112
place("drums", crash(3.0), kt(100), 1.0, send=0.25)
place("drums", sub_drop(1.6), kt(100), 0.75)
for k in range(100, CUT_K):
    do_kick(k, 0.95 if k < 108 else 0.8)
    if k % 2 == 1:
        do_snare(k, 0.75)
    for s in range(4):
        do_hat(k + s / 4, 0.35 + 0.35 * (s == 2))
for k in np.arange(100, CUT_K, 0.5):
    place("bass", sub_note(nmx("D2"), BEAT * 0.45), kt(k + 0.25), 0.5)
SW_D = kt(CUT_K) - kt(100)
n_sw = int(SW_D * SR)
u = np.arange(n_sw) / n_sw
strings = supersaw_chord([nm("D3"), nmx("A3"), nmx("D4"), nmx("F#4"), nmx("A4"), nmx("E5")], SW_D, 7, 18,
                         cutoff_curve=900 + 8000 * u ** 1.5, attack=0.3)
strings *= 0.55 + 0.45 * u
place("music", strings, kt(100), 0.5, send=0.3)
for k in (100, 102, 104, 106, 108, 110):
    brass(["D3", "A3", "D4", "F#4"], k, 1.6, 0.3 + 0.02 * (k - 100) / 2)
for k in range(100, CUT_K):
    nn_ = ["D6", "A5", "F#6", "E6", "D6", "A6", "F#6", "E6", "D6", "C#6", "A5", "D6"][k - 100]
    place("music", glass(nmx(nn_), 0.9, 1.0), kt(k), 0.07, pan=0.4 * np.sin(k), send=0.4)

# ========================================================== choreography + foley
# F3 spaces
foley("whoosh", 24, dur=0.55, peak=0.6, lo=300, hi=5000, pf=-0.7, pt=0.7, vel=0.8)
for name, k in (("ctrl1", 25), ("ctrl2", 28), ("ctrl3", 31)):
    cue(name, k)
    foley("key", k, heavy=True)
    foley("key", k + 0.25)
    foley("whoosh", k + 0.25, dur=0.35, peak=0.4, lo=800, hi=7000, pf=-0.4, pt=0.4, vel=0.55)
cue("personal", 25.25)
cue("work", 28.25)
cue("study", 31.25)
cue("ctrlS", 35)
foley("key", 35, heavy=True)
foley("key", 35.25)
cue("collapse", 35.5)
foley("whoosh", 35.5, dur=0.42, peak=0.45, pf=0.6, pt=-0.6, lo=400, hi=6000)
foley("thump", 36, vel=0.9)
# F4 palette
cue("palette", 40)
foley("whoosh", 40, dur=0.34, peak=0.5, lo=700, hi=9000, pf=0.9, pt=-0.9)
cue("findIt", 41)
cue("ctrlK", 43.5)
foley("key", 43.5, heavy=True)
foley("key", 43.75)
cue("paletteOpen", 44)
foley("snap", 44, vel=0.5)
for i, k in enumerate((45.0, 45.5, 46.0)):
    cue(f"type{i}", k)
    foley("key", k, vel=0.8, pan=0.1)
cue("rows", 46.25)
for i in range(5):
    foley("tick", 46.25 + i * 0.125, vel=0.45, pan=-0.3 + 0.15 * i)
for i, k in enumerate((48.0, 49.0)):
    cue(f"down{i}", k)
    foley("key", k, vel=0.65, pan=0.15)
    foley("tick", k + 0.02, vel=0.4)
cue("enter", 50)
foley("key", 50, heavy=True)
foley("click", 50, vel=0.9)
foley("ping", 50.25, f=2637.0, vel=0.7)
foley("ping", 50.5, f=3520.0, vel=0.5)
cue("paletteClose", 51)
foley("whoosh", 51, dur=0.4, peak=0.5, lo=300, hi=3000, vel=0.6)
cue("toIso", 54)
foley("whoosh", 54, dur=0.8, peak=0.6, lo=250, hi=3500, pf=-0.5, pt=0.5, vel=0.6)
# F5 split
cue("split", 56)
cue("splitIt", 57)
cue("ctrlShiftV", 59)
for j in range(3):
    foley("key", 59 + 0.25 * j, heavy=(j == 0))
cue("cleave", 60)
foley("snap", 60, vel=1.0)
foley("thump", 60, vel=0.8)
cue("grab", 62)
foley("click", 62, vel=0.9)
foley("whoosh", 64.4, dur=1.2, peak=0.6, lo=300, hi=2500, pf=-0.5, pt=0.6, vel=0.6)
cue("drop2", 65)
foley("snap", 65, vel=1.0)
foley("thump", 65, vel=0.7)
cue("splitter", 67)
for k in (67.0, 67.5, 68.0, 68.5, 69.0):
    foley("tick", k, vel=0.45, lo=900, hi=3000)
cue("splitterRelease", 69.5)
foley("snap", 69.5, vel=0.45)
# F6 focus tools
cue("focus", 72)
cue("zapIt", 73)
for i in range(8):
    foley("tick", 72.5 + i * 0.375, vel=0.3 + 0.03 * i, pan=0.5)
cue("ctrlShiftH", 75)
for j in range(3):
    foley("key", 75 + 0.25 * j, heavy=(j == 0))
cue("reticle", 76)
for i, k in enumerate((77.5, 79.0, 80.5)):
    cue(f"zap{i}", k)
    foley("pop", k, vel=1.0)
cue("playIt", 83)
cue("pill", 84)
foley("pop", 84, vel=0.5)
foley("ping", 84, f=1760.0, vel=0.6)
place("music", pluck(nmx("A5"), 0.3, 3200, 5.0, 1.0), kt(84.5), 0.18, send=0.2, delay=0.2)
place("fx", stereo(riser(kt(88) - kt(85), 400, 9000), 6), kt(85), 0.15, send=0.2)
# F7 montage: six shots on the 2-beat grid, each opened by a triple cut
cue("montage", 88)
for i in range(6):
    k = 88 + 2 * i
    cue(f"shot{i}", k)
    foley("whoosh", k, dur=0.3, peak=0.5, lo=800, hi=9000, pf=(0.8 if i % 2 else -0.8), pt=(-0.8 if i % 2 else 0.8), vel=0.75)
    for j in range(3):
        foley("tick", k + j * 0.25, vel=0.5 + 0.15 * j)
cue("silence", 99.5)
# F8 hero
cue("hero", 100)
foley("whoosh", 100, dur=0.9, peak=0.3, lo=250, hi=6000, pf=0, pt=0, vel=0.7)
cue("pullBack", 101)
cue("draw", 102)
foley("shimmer", 102, vel=1.0, dur=2.6)
cue("needle", 104)
foley("flip", 104.5, vel=0.8)
cue("wordmark", 105)
foley("snap", 105, vel=0.45)
cue("tagline", 107)
foley("whoosh", 107, dur=0.4, peak=0.5, lo=400, hi=7000, vel=0.5)
cue("pillCta", 109)
foley("click", 109, vel=0.7)
cue("cut", CUT_K)
cue("end", DUR / BEAT)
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


# dropouts: everything but fx goes quiet (blackout before the drop, half a beat before the hero)
gap = np.ones(N)
for a_, b_ in (GAP0, GAP):
    g0, g1 = int(kt(a_) * SR), int(kt(b_) * SR)
    gap[g0:g1] = 0.0
    gap[g0 - 240 : g0] = np.minimum(gap[g0 - 240 : g0], np.linspace(1, 0, 240))
for b_ in ("music", "drums", "bass", "delay"):
    BUS[b_] *= gap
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
wav_path = os.path.join(ROOT, "public", "launch_soundtrack.wav")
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

os.makedirs(os.path.join(ROOT, "src", "launch"), exist_ok=True)
with open(os.path.join(ROOT, "src", "launch", "audioBands.ts"), "w") as fh:
    fh.write("// AUTO-GENERATED by scripts/launch_music.py from the final mix. Do not edit.\n")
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
    "// AUTO-GENERATED by scripts/launch_music.py. Do not edit by hand:",
    "// change the music script and run it again, so audio and picture stay locked.",
    "// Values are frames at 60 fps. Beat k sits at frame k * 60/124 * 60.",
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
with open(os.path.join(ROOT, "src", "launch", "beats.ts"), "w") as fh:
    fh.write("\n".join(lines))
print(f"wrote {report['file']}, src/launch/beats.ts, src/launch/audioBands.ts; kicks {len(KICKS)}, snares {len(SNARES)}, keys {len(KEYS)}")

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

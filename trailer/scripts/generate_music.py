#!/usr/bin/env python3
"""
Atlas launch film soundtrack: a 26 second, 128 BPM future-bass / tech-house cue.

Everything here is synthesized from oscillators and noise with numpy + scipy.
No samples, loops or recordings are used.

Outputs
  public/soundtrack.wav   48 kHz, 16-bit, stereo
  src/beatMap.ts          frame numbers (60 fps) for every kick, snare, riser,
                          drop, foley hit and choreography cue, so the visuals
                          lock to exactly the same grid the audio was written on.

Timing
  One beat is 60/128 s = 468.75 ms = 28.125 frames.
  Grid A starts at 0.25 s so that beat 8 lands on the drop at 4.0 s (frame 240).
  The final impact sits at 21.5 s (frame 1290): the build ends on the bar line
  at 20.875 s, a short pre-drop gap with a reverse swell follows, and the outro
  grid restarts at the impact.

Run:  python3 scripts/generate_music.py   (from the trailer/ folder or anywhere)
"""
import json
import os
import sys

import numpy as np
from scipy import signal
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

SR = 48000
FPS = 60
BPM = 128
BEAT = 60.0 / BPM          # 0.46875 s
DUR = 26.0
N = int(SR * DUR)
ORIGIN = 0.25              # grid A: beat 8 == 4.0 s
IMPACT = 21.5              # grid B (outro) restarts here

rng = np.random.default_rng(128)


def bt(n):
    """Time of grid-A beat n (fractional beats allowed)."""
    return ORIGIN + n * BEAT


def ot(n):
    """Time of outro-grid beat n."""
    return IMPACT + n * BEAT


def fr(t):
    return int(round(t * FPS))


def midi(n):
    return 440.0 * 2.0 ** ((n - 69) / 12.0)


NOTE = {"C": 0, "Db": 1, "D": 2, "Eb": 3, "E": 4, "F": 5, "Gb": 6, "G": 7, "Ab": 8, "A": 9, "Bb": 10, "B": 11}


def nm(name):
    """'F4' -> midi number."""
    p, o = name[:-1], int(name[-1])
    return 12 * (o + 1) + NOTE[p]


# --------------------------------------------------------------------------- buses
BUS = {k: np.zeros((2, N)) for k in ("drums", "music", "fx", "send")}


def place(bus, sig, t, gain=1.0, pan=0.0, send=0.0):
    """Mix a mono (n,) or stereo (2,n) signal into a bus at time t (s)."""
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


def tt(dur):
    return np.arange(int(dur * SR)) / SR


def noise(dur):
    return rng.standard_normal(int(dur * SR))


def sos(kind, fc, order=2):
    if kind == "band":
        return signal.butter(order, [fc[0] / (SR / 2), fc[1] / (SR / 2)], "bandpass", output="sos")
    return signal.butter(order, min(fc, SR * 0.45) / (SR / 2), kind, output="sos")


def filt(x, kind, fc, order=2):
    return signal.sosfilt(sos(kind, fc, order), x, axis=-1)


def sweep_filter(x, kind, fc_curve, block=256, q_order=2):
    """Time-varying Butterworth filter, coefficients updated every `block` samples."""
    y = np.zeros_like(x)
    zi = None
    for i in range(0, len(x), block):
        fc = float(np.clip(fc_curve[min(i, len(fc_curve) - 1)], 30, SR * 0.45))
        s = sos(kind, fc, q_order)
        if zi is None:
            zi = signal.sosfilt_zi(s) * 0.0
        y[i : i + block], zi = signal.sosfilt(s, x[i : i + block], zi=zi)
    return y


def env(n, a=0.002, decay=0.2, hold=0.0):
    t = np.arange(n) / SR
    e = np.minimum(1.0, t / max(a, 1e-4))
    d = np.where(t > a + hold, np.exp(-(t - a - hold) / decay), 1.0)
    return e * d


def saw(freq, dur, phase=0.0, fmax=15000.0):
    """Band-limited sawtooth (additive)."""
    t = tt(dur)
    K = max(1, int(fmax / freq))
    out = np.zeros_like(t)
    w = 2 * np.pi * freq * t + phase
    for k in range(1, K + 1):
        out += ((-1) ** (k + 1)) * np.sin(k * w) / k
    return out * (2 / np.pi)


def supersaw(notes, dur, voices=5, detune=18.0, width=0.8, fmax=12000.0):
    """Stereo supersaw chord. notes: list of midi numbers."""
    n = int(dur * SR)
    out = np.zeros((2, n))
    offs = np.linspace(-detune, detune, voices) if voices > 1 else np.array([0.0])
    pans = np.linspace(-width, width, voices) if voices > 1 else np.array([0.0])
    for m in notes:
        f0 = midi(m)
        for c, p in zip(offs, pans):
            s = saw(f0 * 2 ** (c / 1200.0), dur, phase=rng.uniform(0, 2 * np.pi), fmax=fmax)
            a = (p + 1) * np.pi / 4
            out[0] += s * np.cos(a)
            out[1] += s * np.sin(a)
    return out / (len(notes) * np.sqrt(voices))


def stereo(x, width_delay_ms=0.0):
    if width_delay_ms <= 0:
        return np.vstack([x, x])
    d = int(width_delay_ms * SR / 1000)
    r = np.concatenate([np.zeros(d), x[:-d]])
    return np.vstack([x, r])


# --------------------------------------------------------------------------- instruments
def kick(dur=0.5, f0=165, f1=47, decay=0.30, punch=1.0):
    t = tt(dur)
    f = f1 + (f0 - f1) * np.exp(-t / 0.032)
    ph = 2 * np.pi * np.cumsum(f) / SR
    body = np.sin(ph) * np.exp(-t / decay) * (1 - np.exp(-t / 0.0015))
    click = filt(noise(dur), "highpass", 2500) * np.exp(-t / 0.0035) * 0.35 * punch
    x = np.tanh(1.8 * (body + click)) / np.tanh(1.8)
    return x


def snare(dur=0.32, tone=188, bright=1.0):
    t = tt(dur)
    body = (np.sin(2 * np.pi * tone * t) * 0.7 + np.sin(2 * np.pi * tone * 1.78 * t) * 0.35) * np.exp(-t / 0.055)
    nz = filt(noise(dur), "band", (1400, 9500)) * np.exp(-t / 0.15) * 1.1 * bright
    # three-burst clap layer for snap
    clap = np.zeros_like(t)
    for k, o in enumerate((0.0, 0.009, 0.019)):
        m = t >= o
        clap[m] += np.exp(-(t[m] - o) / (0.006 if k < 2 else 0.05))
    clap = filt(noise(dur), "band", (900, 4200)) * clap * 0.6
    x = body + nz + clap
    return np.tanh(1.3 * x) / np.tanh(1.3)


def hat(open_=False, dur=None):
    dur = dur or (0.22 if open_ else 0.06)
    t = tt(dur)
    x = filt(noise(dur), "highpass", 7200, 4)
    x += filt(noise(dur), "band", (9000, 14000)) * 0.6
    return x * np.exp(-t / (0.09 if open_ else 0.018)) * 0.5


def pluck(m, dur=0.42, cutoff=1500.0):
    s = saw(midi(m), dur, fmax=9000) * 0.6 + saw(midi(m) * 1.004, dur, fmax=9000) * 0.4
    n = len(s)
    # filter envelope: open fast then close
    fc = cutoff * (1 + 2.2 * np.exp(-np.arange(n) / SR / 0.05))
    s = sweep_filter(s, "lowpass", fc, block=128)
    return s * env(n, 0.002, 0.15)


def sub_thump(dur=0.35, f0=110, f1=52):
    t = tt(dur)
    f = f1 + (f0 - f1) * np.exp(-t / 0.05)
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.16) * (1 - np.exp(-t / 0.002))
    return np.tanh(2.0 * x) / np.tanh(2.0)


# ---- UI foley
def fx_click(dur=0.05, pitch=3400):
    t = tt(dur)
    tick = filt(noise(dur), "band", (pitch * 0.7, pitch * 1.6)) * np.exp(-t / 0.0045)
    body = np.sin(2 * np.pi * 900 * t) * np.exp(-t / 0.008) * 0.5   # switch housing
    bottom = np.zeros_like(t)
    m = t > 0.012
    bottom[m] = filt(noise(dur), "band", (1800, 5000))[m] * np.exp(-(t[m] - 0.012) / 0.004) * 0.6  # bottom-out
    return (tick + body + bottom) * 0.8


def fx_whoosh(dur=0.38, lo=600, hi=7000, peak=0.55):
    """Glass whoosh; peak loudness at peak*dur (seconds into the sound)."""
    n = int(dur * SR)
    x = noise(dur)
    u = np.arange(n) / n
    fc = lo * (hi / lo) ** np.clip(u / peak, 0, 1) * np.where(u > peak, (1 - (u - peak) / (1 - peak)) * 0.6 + 0.4, 1)
    y = sweep_filter(x, "lowpass", fc, block=128) - sweep_filter(x, "lowpass", fc * 0.35, block=128)
    shape = np.where(u < peak, (u / peak) ** 2.2, np.exp(-(u - peak) / 0.12))
    y = y * shape
    # glassy ring
    t = np.arange(n) / SR
    ring = (np.sin(2 * np.pi * 2637 * t) + 0.5 * np.sin(2 * np.pi * 3951 * t)) * shape * 0.05
    out = np.vstack([y + ring, y + ring])
    # pan sweep left -> right
    pan = np.clip(u * 1.6 - 0.8, -0.8, 0.8)
    a = (pan + 1) * np.pi / 4
    out[0] *= np.cos(a) * 1.4
    out[1] *= np.sin(a) * 1.4
    return out


def fx_chime(base=1568.0, dur=0.9):
    t = tt(dur)
    mod = np.sin(2 * np.pi * base * 3.5 * t) * 2.0 * np.exp(-t / 0.08)
    a = np.sin(2 * np.pi * base * t + mod) * np.exp(-t / 0.35)
    b = np.sin(2 * np.pi * base * 1.5 * t) * np.exp(-t / 0.25) * 0.5
    c = np.sin(2 * np.pi * base * 2.0 * t) * np.exp(-t / 0.12) * 0.3
    x = (a + b + c) * (1 - np.exp(-t / 0.001)) * 0.35
    return stereo(x, 7.0)


def fx_laser(dur=0.42):
    t = tt(dur)
    f = 900 * (6.0 ** (t / dur))
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.2) * (1 - np.exp(-t / 0.005)) * 0.18
    return stereo(x, 11.0)


def fx_tick(dur=0.02):
    t = tt(dur)
    return filt(noise(dur), "band", (2500, 7000)) * np.exp(-t / 0.002) * 0.5


def crash(dur=2.6):
    t = tt(dur)
    x = filt(noise(dur), "highpass", 3500, 2) + 0.5 * filt(noise(dur), "band", (5000, 12000))
    e = np.exp(-t / 0.9) * (1 - np.exp(-t / 0.002))
    return np.vstack([x * e, filt(noise(dur), "highpass", 3500, 2) * e]) * 0.35


# --------------------------------------------------------------------------- harmony
CHORDS = {
    "Fm9": ["F3", "Ab3", "C4", "Eb4", "G4"],
    "Dbmaj7": ["Db3", "F3", "Ab3", "C4", "F4"],
    "Ebadd9": ["Eb3", "G3", "Bb3", "F4", "G4"],
    "Fadd9": ["F3", "C4", "F4", "A4", "G4", "C5"],
}
ROOT_808 = {"Fm9": "F1", "Dbmaj7": "Db2", "Ebadd9": "Eb2"}

# --------------------------------------------------------------------------- event lists
KICKS, SNARES, HATS, STABS, WORDS, FOLEY = [], [], [], [], [], []
CUES = {}


def cue(name, t):
    CUES[name] = t


def foley(kind, t, **kw):
    FOLEY.append((kind, t))
    if kind == "click":
        place("fx", fx_click(pitch=kw.get("pitch", 3400)), t, 0.55 * kw.get("vel", 1.0), pan=kw.get("pan", 0.0), send=0.08)
    elif kind == "whoosh":
        d = kw.get("dur", 0.38)
        pk = kw.get("peak", 0.55)
        place("fx", fx_whoosh(d, kw.get("lo", 600), kw.get("hi", 7000), pk), t - d * pk, 0.32 * kw.get("vel", 1.0), send=0.15)
    elif kind == "chime":
        place("fx", fx_chime(kw.get("base", 1568.0)), t, 0.32 * kw.get("vel", 1.0), send=0.3)
    elif kind == "laser":
        place("fx", fx_laser(), t, 0.5, send=0.2)
    elif kind == "tick":
        place("fx", fx_tick(), t, 0.35 * kw.get("vel", 1.0), pan=kw.get("pan", 0.0))
    elif kind == "thump":
        place("fx", sub_thump(0.45, 90, 40), t, 0.55 * kw.get("vel", 1.0))


def do_kick(t, gain=1.0, **kw):
    KICKS.append(t)
    place("drums", kick(**kw), t, 0.95 * gain)


def do_snare(t, gain=1.0, tone=188, send=0.18):
    SNARES.append(t)
    place("drums", snare(tone=tone), t, 0.48 * gain, pan=0.0, send=send)


def do_hat(t, gain=1.0, open_=False, pan=0.15):
    HATS.append(t)
    place("drums", hat(open_), t, 0.22 * gain, pan=pan)


# =========================================================================== 0.0 - 4.0 INTRO
cue("start", 0.0)
cue("riserStart", ORIGIN)
cue("riserPeak", 3.9)
cue("drop", bt(8))  # 4.0 s

# accelerating white-noise + pitch-sweep riser, peak at 3.9 s
r0, r1 = ORIGIN, 3.9
d = r1 - r0
n = int(d * SR)
u = np.arange(n) / n
x = noise(d)
center = 350 * (11000 / 350) ** (u ** 1.8)
nz = sweep_filter(x, "highpass", center * 0.55, block=256)
nz = sweep_filter(nz, "lowpass", center * 1.6, block=256)
# gate that accelerates: 8ths -> 16ths -> 32nds
rate = (2 / BEAT) * (1 + 3 * u ** 2)        # pulses per second
gph = np.cumsum(rate) / SR
gate = 0.55 + 0.45 * (0.5 + 0.5 * np.cos(2 * np.pi * gph))
amp = u ** 1.7
pitch = 110 * (16.0 ** (u ** 2.0))
sw = np.sin(2 * np.pi * np.cumsum(pitch) / SR) * 0.35
sw2 = np.sin(2 * np.pi * np.cumsum(pitch * 1.5) / SR) * 0.15
riser = (nz * 0.6 + sw + sw2) * amp * gate
fade = np.ones(n)
fade[-int(0.03 * SR):] = np.linspace(1, 0, int(0.03 * SR))
riser *= fade
place("fx", np.vstack([riser, np.roll(riser, 240)]), r0, 0.30, send=0.2)

# filtered arpeggiated pluck: Fm9 (beats 0-4) -> Dbmaj7 (4-6) -> Ebadd9 (6-8)
arp_plan = [("Fm9", 0, 4), ("Dbmaj7", 4, 6), ("Ebadd9", 6, 8)]
pattern = [0, 2, 1, 3, 2, 4, 3, 1]
step = 0
for name, b0, b1 in arp_plan:
    tones = [nm(n_) + 12 for n_ in CHORDS[name]]
    s = b0
    while s < b1 - 1e-9:
        t0 = bt(s)
        prog = (t0 - ORIGIN) / (4.0 - ORIGIN)
        cutoff = 650 * (5200 / 650) ** prog            # filter opens across the intro
        m = tones[pattern[step % len(pattern)] % len(tones)]
        p = pluck(m, 0.45, cutoff)
        vel = 0.9 if step % 4 == 0 else 0.65
        pan = -0.35 if step % 2 == 0 else 0.35
        place("music", p, t0, 0.30 * vel, pan=pan, send=0.25)
        # dotted-8th ping-pong echo
        for k in range(1, 4):
            place("music", p, t0 + k * 0.75 * BEAT, 0.30 * vel * 0.38 ** k, pan=-pan if k % 2 else pan, send=0.2)
        s += 0.25
        step += 1

# crisp 16th hat ticks
s = 0.0
while s < 8 - 1e-9:
    acc = 1.0 if (s * 4) % 4 == 2 else (0.7 if (s * 4) % 2 == 0 else 0.45)
    do_hat(bt(s), 0.8 * acc * (0.6 + 0.4 * s / 8), pan=0.2 if (s * 4) % 2 else -0.1)
    s += 0.25

# cold-open word slams on 8th notes, each with a bass pulse
for b in (0, 0.5, 1, 2.5, 3, 3.5, 5, 5.5, 6):
    t0 = bt(b)
    WORDS.append(t0)
    place("music", sub_thump(0.4, 120, 49), t0, 0.62)
    place("fx", fx_click(pitch=2600), t0, 0.22, send=0.05)

cue("word1", bt(0))
cue("word2", bt(2.5))
cue("word3", bt(5))

# =========================================================================== 4.0 - 15.25 DROP
DROP_BARS = ["Fm9", "Dbmaj7", "Ebadd9", "Fm9", "Dbmaj7", "Ebadd9"]
DROP_START, DROP_END = 8, 32          # grid beats
cue("breakdown", bt(DROP_END))        # 15.25 s

do_kick(bt(8), 1.15, punch=1.4)
place("fx", crash(2.4), bt(8), 0.9, send=0.25)
place("music", sub_thump(0.8, 70, 36), bt(8), 0.7)
for b in range(DROP_START + 1, DROP_END):
    do_kick(bt(b))
for b in range(DROP_START, DROP_END):
    if (b - DROP_START) % 2 == 1:
        do_snare(bt(b))
    # hats: closed 16ths, open on the off-beat
    for q in range(4):
        tq = bt(b + q * 0.25)
        if q == 2:
            do_hat(tq, 1.0, open_=True, pan=0.25)
        else:
            do_hat(tq, 0.55 if q else 0.7, pan=-0.2 if q % 2 else 0.1)

# 808 sub with glide (one continuous oscillator so glides are seamless)
t0s, t1s = bt(DROP_START), bt(DROP_END)
n = int((t1s - t0s) * SR)
tl = np.arange(n) / SR
freq = np.zeros(n)
ampc = np.zeros(n)
for i, name in enumerate(DROP_BARS):
    f_this = midi(nm(ROOT_808[name]))
    a = int(i * 4 * BEAT * SR)
    bnd = int((i + 1) * 4 * BEAT * SR)
    freq[a:bnd] = f_this
    if i + 1 < len(DROP_BARS):                        # 70 ms glide into the next root
        f_next = midi(nm(ROOT_808[DROP_BARS[i + 1]]))
        g = int(0.07 * SR)
        freq[bnd - g : bnd] = f_this * (f_next / f_this) ** np.linspace(0, 1, g)
    for hb, hl in ((0, 1.4), (1.5, 1.0), (3.0, 1.0)):   # rhythm per bar (beats)
        hs = a + int(hb * BEAT * SR)
        he = min(n, hs + int(hl * BEAT * SR))
        k = np.arange(he - hs) / SR
        e = np.minimum(1, k / 0.004) * (0.75 + 0.25 * np.exp(-k / 0.15))
        e[-int(0.03 * SR):] *= np.linspace(1, 0, int(0.03 * SR))
        ampc[hs:he] = np.maximum(ampc[hs:he], e)
ph = 2 * np.pi * np.cumsum(freq) / SR
bass = np.sin(ph) * ampc
bass = np.tanh(2.2 * bass) / np.tanh(2.2)              # saturation: audible on small speakers
bass = filt(bass, "lowpass", 900)
place("music", bass, t0s, 0.62)

# bright supersaw chord stabs on the off-beats
for i, name in enumerate(DROP_BARS):
    notes = [nm(x_) + 12 for x_ in CHORDS[name]]
    for pos in (0.5, 1.5, 2.5, 3.25, 3.75):
        tq = bt(DROP_START + i * 4 + pos)
        STABS.append(tq)
        st = supersaw(notes, 0.32, voices=5, detune=22, width=0.9, fmax=10000)
        st = filt(st, "lowpass", 6500)
        st = st * env(st.shape[1], 0.002, 0.12)
        place("music", st, tq, 0.55, send=0.22)
# a sustained wide pad under the drop, low in the mix
for i, name in enumerate(DROP_BARS):
    notes = [nm(x_) for x_ in CHORDS[name]]
    p = supersaw(notes, 4 * BEAT + 0.05, voices=5, detune=14, width=1.0, fmax=6000)
    p = filt(p, "lowpass", 2600)
    p = p * env(p.shape[1], 0.04, 3.0)
    place("music", p, bt(DROP_START + i * 4), 0.20, send=0.25)

# --- scene 2 choreography + foley (rig slam, Z explosion, mode morphs)
cue("rigSlam", bt(8))
foley("thump", bt(8), vel=1.0)
foley("whoosh", bt(8), dur=0.5, lo=300, hi=9000, peak=0.85, vel=1.1)
cue("explodeStart", bt(9))
foley("whoosh", bt(9.4), dur=0.6, lo=500, hi=6000, peak=0.6, vel=0.8)
cue("explodePeak", bt(10.5))
cue("explodeSnap", bt(12))
foley("thump", bt(12), vel=0.9)
foley("chime", bt(12), base=1046.5, vel=0.8)
cue("morphOptimized", bt(15))
foley("click", bt(15), pitch=3000)
foley("chime", bt(15), base=1396.9)
cue("morphMinimal", bt(17))
foley("click", bt(17), pitch=3300)
foley("chime", bt(17), base=1760.0)

# --- scene 3: whip-pan to split view
cue("whip1", bt(19))               # whip midpoint == snare
foley("whoosh", bt(19), dur=0.36, lo=800, hi=9000, peak=0.5, vel=1.2)
cue("keyCtrl", bt(20))
cue("keyShift", bt(20.25))
cue("keyV", bt(20.5))
foley("click", bt(20), pitch=3000, pan=-0.3)
foley("click", bt(20.25), pitch=3200, pan=0.0)
foley("click", bt(20.5), pitch=3500, pan=0.3, vel=1.2)
cue("splitOpen", bt(21))
foley("laser", bt(21))
foley("chime", bt(21), base=1174.7)
cue("laserDone", bt(22.5))
cue("activeRight", bt(25))
foley("click", bt(25), pitch=2800, vel=0.7, pan=0.4)
foley("chime", bt(25), base=1568.0, vel=0.5)
cue("activeLeft", bt(29))
foley("click", bt(29), pitch=2800, vel=0.7, pan=-0.4)
foley("chime", bt(29), base=1318.5, vel=0.5)

# --- scene 4 entry
cue("whip2", bt(31))
foley("whoosh", bt(31), dur=0.36, lo=800, hi=9000, peak=0.5, vel=1.2)

# =========================================================================== 15.25 - 20.875 BREAKDOWN
cue("diveStart", bt(32))
foley("whoosh", bt(32.2), dur=0.9, lo=200, hi=2500, peak=0.4, vel=0.8)
for b, name, length in ((32, "Dbmaj7", 4), (36, "Ebadd9", 4), (40, "Fm9", 4)):
    notes = [nm(x_) for x_ in CHORDS[name]] + [nm(CHORDS[name][0]) + 12]
    dur = length * BEAT + 0.6
    p = supersaw(notes, dur, voices=7, detune=20, width=1.0, fmax=7000)
    nsm = p.shape[1]
    fc = 500 * (4200 / 500) ** (np.arange(nsm) / nsm)
    p = np.vstack([sweep_filter(p[0], "lowpass", fc, 512), sweep_filter(p[1], "lowpass", fc, 512)])
    p = p * env(nsm, 0.9, 2.0, hold=length * BEAT - 0.9)
    place("music", p, bt(b), 0.42, send=0.45)
    # held sub under the pad
    sub = np.sin(2 * np.pi * midi(nm(ROOT_808.get(name, "F1"))) * tt(dur)) * env(int(dur * SR), 0.3, 1.0, hold=length * BEAT - 0.3)
    place("music", sub, bt(b), 0.32)

# half-time groove: kick on 1, snare on 3 (the Site Boost toggles snap on these snares)
for b in (32, 36):
    do_kick(bt(b), 0.9, decay=0.38)
    do_snare(bt(b + 2), 1.05, tone=180, send=0.45)
    for q in range(8):
        do_hat(bt(b + q * 0.5), 0.35 if q % 2 else 0.5, pan=0.2)

cue("toggleShorts", bt(34))
foley("click", bt(34), pitch=3200, vel=1.1)
foley("chime", bt(34), base=1568.0)
cue("rollerStart", bt(35))
cue("rollerEnd", bt(37.5))
# mechanical slot-roller ticks, decelerating
k = 0
tk = bt(35)
while tk < bt(37.5):
    u_ = (tk - bt(35)) / (bt(37.5) - bt(35))
    foley("tick", tk, vel=0.9 - 0.5 * u_, pan=0.25)
    tk += 0.035 + 0.16 * u_ ** 2
    k += 1
foley("chime", bt(37.5), base=2093.0, vel=0.6)
cue("toggleShield", bt(38))
foley("click", bt(38), pitch=3400, vel=1.1)
foley("chime", bt(38), base=1760.0)
cue("telemetry", bt(38.5))

# snare roll 40 -> 44: 8ths, 16ths, then 32nds, rising in pitch and level
cue("rollStart", bt(40))
roll = [40 + i * 0.5 for i in range(4)] + [42 + i * 0.25 for i in range(4)] + [43 + i * 0.125 for i in range(8)]
for i, b in enumerate(roll):
    u_ = i / (len(roll) - 1)
    do_snare(bt(b), 0.45 + 0.6 * u_, tone=180 + 140 * u_, send=0.25)
cue("rollEnd", bt(44))   # 20.875 s

# second riser across the roll
r0, r1 = bt(40), bt(44)
d = r1 - r0
n = int(d * SR)
u = np.arange(n) / n
x = noise(d)
center = 600 * (12000 / 600) ** (u ** 1.5)
nz = sweep_filter(sweep_filter(x, "highpass", center * 0.6, 256), "lowpass", center * 1.5, 256)
pitch = 220 * (8.0 ** (u ** 1.6))
sw = np.sin(2 * np.pi * np.cumsum(pitch) / SR) * 0.3
place("fx", np.vstack([(nz * 0.6 + sw) * u ** 1.5, np.roll((nz * 0.6 + sw) * u ** 1.5, 300)]), r0, 0.30, send=0.25)

# pre-drop gap: reverse crash swell into the impact
rev = crash(0.6)[:, ::-1]
rev = rev * np.linspace(0, 1, rev.shape[1]) ** 2
place("fx", rev, IMPACT - 0.6, 1.0, send=0.3)

# =========================================================================== 21.5 - 26.0 HERO OUTRO
cue("impact", IMPACT)
do_kick(IMPACT, 1.25, decay=0.5, punch=1.6)
place("music", sub_thump(2.2, 80, 36) * np.exp(-tt(2.2) / 1.2), IMPACT, 0.75)
place("fx", crash(3.2), IMPACT, 1.0, send=0.4)
foley("thump", IMPACT, vel=1.0)

# wide stereo major-lift chord (F minor home key lifts to F major add9)
outro_len = DUR - IMPACT
notes = [nm(x_) for x_ in CHORDS["Fadd9"]]
pad = supersaw(notes, outro_len, voices=9, detune=26, width=1.0, fmax=9000)
nsm = pad.shape[1]
fc = 7000 * np.exp(-np.arange(nsm) / SR / 2.0) + 1400
pad = np.vstack([sweep_filter(pad[0], "lowpass", fc, 512), sweep_filter(pad[1], "lowpass", fc, 512)])
pad = pad * env(nsm, 0.01, 2.2)
place("music", pad, IMPACT, 0.62, send=0.5)
# low octave anchor
place("music", np.tanh(1.5 * np.sin(2 * np.pi * midi(nm("F1")) * tt(outro_len))) * env(int(outro_len * SR), 0.01, 1.6), IMPACT, 0.38)
# shimmer: octave-up partials that bloom then fade
t = tt(outro_len)
shim = np.zeros_like(t)
for k_, m in enumerate([nm("C6"), nm("F6"), nm("A6"), nm("G6")]):
    shim += np.sin(2 * np.pi * midi(m) * t + k_) * (0.6 + 0.4 * np.sin(2 * np.pi * (3 + k_) * t))
shim *= np.minimum(1, t / 0.8) * np.exp(-t / 1.8) * 0.08
place("music", stereo(shim, 13.0), IMPACT, 1.0, send=0.9)
# a short pluck answer on the outro grid
for b, m in ((2, "C6"), (2.5, "F6"), (3, "A6")):
    place("music", pluck(nm(m), 0.6, 3800), ot(b), 0.18, pan=0.3 if b != 2.5 else -0.3, send=0.5)

cue("logoDraw", IMPACT)
foley("chime", ot(1), base=1396.9, vel=0.7)
cue("wordmark", ot(2))
foley("chime", ot(2), base=1760.0, vel=0.8)
foley("click", ot(2), pitch=3000, vel=0.6)
cue("subtitle", ot(3))
foley("tick", ot(3), vel=0.7)
cue("button", ot(4))
foley("click", ot(4), pitch=3300, vel=0.8)
foley("chime", ot(4.0), base=2093.0, vel=0.5)
cue("end", DUR)

# =========================================================================== mix
def sidechain_curve(kicks, depth, release=0.11):
    g = np.ones(N)
    for k_ in kicks:
        a = int(k_ * SR)
        if a >= N:
            continue
        span = min(N - a, int(release * 6 * SR))
        tt_ = np.arange(span) / SR
        atk = np.minimum(1, tt_ / 0.004)
        duck = 1 - depth * atk * np.exp(-tt_ / release)
        # small pre-dip before the hit so the kick transient is clean
        g[a : a + span] = np.minimum(g[a : a + span], duck)
    return g


sc = sidechain_curve(KICKS, 0.78)
music = BUS["music"] * sc

# convolution reverb with a synthetic stereo impulse response
rt = 2.4
nir = int(3.0 * SR)
tir = np.arange(nir) / SR
irL = rng.standard_normal(nir) * np.exp(-6.9 * tir / rt)
irR = rng.standard_normal(nir) * np.exp(-6.9 * tir / rt)
irL = filt(filt(irL, "lowpass", 7000), "highpass", 250)
irR = filt(filt(irR, "lowpass", 7000), "highpass", 250)
predelay = int(0.018 * SR)
irL = np.concatenate([np.zeros(predelay), irL])
irR = np.concatenate([np.zeros(predelay), irR])
irL /= np.sqrt(np.sum(irL ** 2))
irR /= np.sqrt(np.sum(irR ** 2))
send = BUS["send"]
wet = np.vstack([
    signal.fftconvolve(send[0], irL)[:N],
    signal.fftconvolve(send[1], irR)[:N],
]) * 0.9

mix = BUS["drums"] + music + BUS["fx"] + wet
mix = filt(mix, "highpass", 25)


def compressor(x, thresh_db=-14, ratio=2.5, attack=0.005, release=0.12):
    lvl = np.max(np.abs(x), axis=0)
    a_a = np.exp(-1 / (attack * SR))
    a_r = np.exp(-1 / (release * SR))
    # envelope follower (vectorised two-stage approximation: fast peak hold + smoothing)
    e1 = signal.lfilter([1 - a_r], [1, -a_r], lvl)
    e = np.maximum(e1, signal.lfilter([1 - a_a], [1, -a_a], lvl))
    db = 20 * np.log10(np.maximum(e, 1e-9))
    over = np.maximum(0, db - thresh_db)
    gr = -over * (1 - 1 / ratio)
    gain = 10 ** (gr / 20)
    return x * gain, float(np.min(gr))


mix = mix / (np.max(np.abs(mix)) + 1e-9) * 0.9
mix, max_gr = compressor(mix)
mix = np.tanh(1.25 * mix) / np.tanh(1.25)            # gentle soft clip on the bus

# end fade (lets the reverb tail shimmer, then reaches silence by 26.0 s)
fade_n = int(0.9 * SR)
mix[:, -fade_n:] *= np.linspace(1, 0, fade_n) ** 1.6


def true_peak(x):
    up = signal.resample_poly(x, 4, 1, axis=-1)
    return float(np.max(np.abs(up)))


TARGET_TP_DB = -1.0
tp = true_peak(mix)
mix *= 10 ** (TARGET_TP_DB / 20) / tp

# 16-bit with TPDF dither
dither = (rng.random(mix.shape) - rng.random(mix.shape)) / 32768.0
pcm = np.clip(np.round((mix + dither) * 32767), -32768, 32767).astype(np.int16)

os.makedirs(os.path.join(ROOT, "public"), exist_ok=True)
wav_path = os.path.join(ROOT, "public", "soundtrack.wav")
wavfile.write(wav_path, SR, pcm.T)

# --------------------------------------------------------------------------- level report
f = pcm.astype(np.float64) / 32768.0
sample_peak = float(np.max(np.abs(f)))
tp_final = true_peak(f)
clipped = int(np.sum(np.abs(pcm.astype(np.int32)) >= 32767))
rms = float(np.sqrt(np.mean(f ** 2)))
# rough short-term loudness over the drop (RMS of K-ish weighted signal)
hp = filt(f, "highpass", 100)
drop_rms = float(np.sqrt(np.mean(hp[:, int(4.0 * SR) : int(15.25 * SR)] ** 2)))
report = {
    "file": os.path.relpath(wav_path, ROOT),
    "sample_rate": SR,
    "channels": 2,
    "duration_s": 0,
    "sample_peak_dbfs": round(20 * np.log10(sample_peak), 2),
    "true_peak_dbtp_4x": round(20 * np.log10(tp_final), 2),
    "clipped_samples": clipped,
    "rms_dbfs": round(20 * np.log10(rms), 2),
    "drop_rms_dbfs_hp100": round(20 * np.log10(drop_rms), 2),
    "bus_compressor_max_gain_reduction_db": round(max_gr, 2),
    "lr_correlation": round(float(np.corrcoef(f[0], f[1])[0, 1]), 3),
}
report["duration_s"] = round(pcm.shape[1] / SR, 3)
print(json.dumps(report, indent=2))

# --------------------------------------------------------------------------- beatMap.ts
def frames(ts):
    return sorted({fr(t_) for t_ in ts if 0 <= t_ <= DUR})


grid_beats = [fr(bt(b)) for b in range(0, 45)]
outro_beats = [fr(ot(b)) for b in range(0, 10) if ot(b) <= DUR]
cues_f = {k_: fr(v) for k_, v in CUES.items()}
foley_f = sorted(({"frame": fr(t_), "type": k_} for k_, t_ in FOLEY), key=lambda e: e["frame"])

ts_lines = [
    "// AUTO-GENERATED by scripts/generate_music.py. Do not edit by hand:",
    "// change the music script and run it again, so audio and picture stay locked.",
    "// All values are frames at 60 fps unless the name ends in _S (seconds) or _MS.",
    "",
    f"export const FPS = {FPS};",
    f"export const BPM = {BPM};",
    f"export const BEAT_MS = {BEAT * 1000};",
    f"export const BEAT_FRAMES = {BEAT * FPS};",
    f"export const DURATION_FRAMES = {int(DUR * FPS)};",
    f"export const GRID_ORIGIN_S = {ORIGIN};",
    f"export const OUTRO_ORIGIN_S = {IMPACT};",
    "",
    "/** Exact (fractional) frame of grid-A beat n. Beat 8 is the drop at frame 240. */",
    f"export const beat = (n: number): number => ({ORIGIN} + n * {BEAT}) * {FPS};",
    "/** Exact (fractional) frame of outro-grid beat n. Beat 0 is the impact at frame 1290. */",
    f"export const outroBeat = (n: number): number => ({IMPACT} + n * {BEAT}) * {FPS};",
    "",
    f"export const GRID_BEATS: number[] = {json.dumps(grid_beats)};",
    f"export const OUTRO_BEATS: number[] = {json.dumps(outro_beats)};",
    f"export const KICKS: number[] = {json.dumps(frames(KICKS))};",
    f"export const SNARES: number[] = {json.dumps(frames(SNARES))};",
    f"export const HATS: number[] = {json.dumps(frames(HATS))};",
    f"export const STABS: number[] = {json.dumps(frames(STABS))};",
    f"export const WORD_HITS: number[] = {json.dumps(frames(WORDS))};",
    f"export const RISERS = [{{start: {fr(ORIGIN)}, peak: {fr(3.9)}}}, {{start: {fr(bt(40))}, peak: {fr(bt(44))}}}];",
    "",
    "export type FoleyType = 'click' | 'whoosh' | 'chime' | 'laser' | 'tick' | 'thump';",
    "export const FOLEY: {frame: number; type: FoleyType}[] = [",
] + [f"  {{frame: {e['frame']}, type: '{e['type']}'}}," for e in foley_f] + [
    "];",
    "",
    "export const CUES = {",
] + [f"  {k_}: {v},  // {CUES[k_]:.4f} s" for k_, v in cues_f.items()] + [
    "} as const;",
    "",
    "export const SECTIONS = {",
    f"  intro: {{from: 0, to: {cues_f['drop']}}},",
    f"  drop: {{from: {cues_f['drop']}, to: {cues_f['breakdown']}}},",
    f"  breakdown: {{from: {cues_f['breakdown']}, to: {cues_f['impact']}}},",
    f"  outro: {{from: {cues_f['impact']}, to: {int(DUR * FPS)}}},",
    "} as const;",
    "",
]
bm_path = os.path.join(ROOT, "src", "beatMap.ts")
os.makedirs(os.path.dirname(bm_path), exist_ok=True)
with open(bm_path, "w") as fh:
    fh.write("\n".join(ts_lines))
print(f"wrote {os.path.relpath(wav_path, ROOT)} and {os.path.relpath(bm_path, ROOT)}")
print(f"drop frame {cues_f['drop']}, impact frame {cues_f['impact']}, kicks {len(KICKS)}, snares {len(SNARES)}")

if clipped or tp_final > 10 ** (-0.5 / 20):
    print("LEVEL CHECK FAILED", file=sys.stderr)
    sys.exit(1)

"""Recorded orchestral layers: MuseScore General soundfont (MIT; its ensemble strings are VSCO 2 CE, CC0; grand piano public domain)."""
import mido, subprocess, tempfile, os, numpy as np, soundfile as sf
SF = "/usr/share/sounds/sf3/MuseScore_General.sf3"; SR = 48000
STRINGS, STRINGS_SLOW, TREMOLO, PIZZ, TIMPANI, CHOIR, HORNS, BRASS, PIANO, TAIKO, CELLO, BASS = 48, 49, 44, 45, 47, 52, 60, 61, 0, 116, 42, 43
def play(events, dur, gain=.5):
    """events: [(program, midi, start s, length s, velocity)] -> stereo array"""
    mid = mido.MidiFile(ticks_per_beat=960); ms = []; progs = sorted({e[0] for e in events}); ch = {p: (i if i < 9 else i + 1) for i, p in enumerate(progs)}
    for p in progs: ms.append((0, 0, mido.Message("program_change", program=p, channel=ch[p])))
    for p, m, t, l, v in events:
        a = int(t * 1920); ms.append((a, 2, mido.Message("note_on", note=int(m), velocity=int(v), channel=ch[p]))); ms.append((int((t + l) * 1920), 1, mido.Message("note_off", note=int(m), channel=ch[p])))
    ms.sort(key=lambda x: (x[0], x[1])); tr = mido.MidiTrack(); mid.tracks.append(tr); tr.append(mido.MetaMessage("set_tempo", tempo=500000)); last = 0
    for a, _, m in ms: tr.append(m.copy(time=a - last)); last = a
    with tempfile.TemporaryDirectory() as d:
        mid.save(d + "/a.mid"); subprocess.run(["fluidsynth", "-ni", "-q", "-R", "0", "-C", "0", "-g", str(gain), "-r", str(SR), "-O", "float", "-T", "wav", "-F", d + "/a.wav", SF, d + "/a.mid"], check=True, capture_output=True)
        x, _ = sf.read(d + "/a.wav", always_2d=True)
    n = int(dur * SR); return np.pad(x, ((0, max(0, n - len(x))), (0, 0)))[:n]

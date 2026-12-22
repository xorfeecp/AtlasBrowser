"""The composition: tempo, harmony, themes and the event times shared with the picture (beatmap.json)."""
import json, math, sys
BPM = 120; BEAT = 60 / BPM; BAR = 4 * BEAT
def T(bar, beat=0.0): return bar * BAR + beat * BEAT
DUR = 71.0
SECTIONS = dict(hook=(0, 6), logo=(6, 10), assemble=(10, 18), workspace=(18, 26), palette=(26, 34), minimal=(34, 38), balanced=(38, 42), premium=(42, 46), details=(46, 54), climax=(54, 62), hang=(62, 64), final=(64, 71))
# chords: bar -> (bass root, voicing). D minor, the theme ends on F natural until the last logo, where it opens to F sharp.
Dm9 = (38, [57, 60, 64, 65]); Bb = (34, [57, 60, 62, 65]); F = (41, [57, 60, 65, 67]); C = (36, [55, 60, 62, 64]); Gm9 = (43, [58, 62, 65, 69]); DmF = (41, [57, 62, 64, 69]); Asus = (33, [57, 62, 64, 69]); A = (33, [57, 61, 64, 69]); FA = (33, [60, 65, 67, 69]); DmC = (36, [57, 62, 64, 65]); Dmaj = (38, [57, 62, 64, 66])
CH = {3: Dm9, 4: Dm9, 5: Dm9, 6: Bb, 7: F, 8: C, 9: Dm9, 10: Bb, 11: F, 12: C, 13: Gm9, 14: DmF, 15: Bb, 16: Asus, 17: Dm9, 18: Dm9, 19: Bb, 20: FA, 21: Gm9, 22: C, 23: Dm9, 24: DmC, 25: Bb, 26: Asus, 27: Bb, 28: C, 29: Dm9, 30: FA, 31: Gm9, 32: Dmaj, 33: Dmaj, 34: Dmaj}
MOTIF = [62, 69, 76, 77]; MOTIF_END = [62, 69, 76, 78]     # D A E F  ->  D A E F#
# the searching needle: seconds of each tick while it accelerates, then silence before the hit
def needle_ticks():
    t, out, step = 2.0, [], .5
    while t < 5.62: out.append(round(t, 4)); step = max(.036, step * .865); t += step
    return out
def settle_ticks():
    """zero crossings of the damped swing at the end"""
    return [round(64.0 + .20 + k * .30 * (1 - .02 * k), 3) for k in range(6)]
if __name__ == "__main__":
    json.dump(dict(bpm=BPM, duration=DUR, sections=SECTIONS, needle_ticks=needle_ticks(), settle=settle_ticks()), open(sys.argv[1], "w"), indent=1); print(len(needle_ticks()), needle_ticks()[-1])

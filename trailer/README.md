# Atlas launch film

A 26-second, 1920×1080, 60 fps launch film built with [Remotion](https://www.remotion.dev/), cut to a
128 BPM soundtrack that is synthesized from scratch by `scripts/generate_music.py` (numpy + scipy, no samples).

## Render

```bash
cd trailer
npm install
python3 -m pip install numpy scipy
bash scripts/render.sh          # REMOTION_BROWSER=/path/to/chrome-headless-shell if Remotion can't download one
```

`render.sh` runs the music script, renders `dist/atlas_launch_film.mp4` (H.264 CRF 16, AAC 320k), then a
two-pass Telegram cut `dist/atlas_launch_telegram.mp4` that stays under 15 MB, and prints `ffprobe` for both.

`npm run studio` opens the live editor.

## How the sync works

`generate_music.py` writes the music *and* `src/beatMap.ts`. Every kick, snare, hat, riser, foley hit and
choreography cue is defined once in the Python script; the TSX scenes only read `CUES`, `KICKS`, `SNARES` …
from the generated map. Change timing in the script, run it again, and picture and sound move together.

- One beat = 468.75 ms = 28.125 frames. Grid origin 0.25 s, so beat 8 is the drop at 4.0 s (frame 240).
- Whip-pans last 14 frames and their peak velocity sits exactly on a snare (`CUES.whip1`, `CUES.whip2`).
- The breakdown starts on the bar line at 15.25 s; the build ends at 20.875 s, a short gap with a reverse
  swell follows, and the final impact lands at 21.5 s (frame 1290), where the outro grid restarts.

| Time | Music | Picture |
|---|---|---|
| 0.0–4.0 s | F minor 9 → D♭maj7 → E♭add9 pluck arp, 16th hats, accelerating riser | Words slam in on 8ths with bass pulses |
| 4.0–15.25 s | Drop: 4-on-the-floor, sidechained 808 with glides, snares on 2 & 4, off-beat stabs | Rig slam, Z-axis layer explosion and snap, mode morphs, whip to Split View |
| 15.25–21.5 s | Half-time pad swell, snare roll, second riser, reverse swell | Macro dive onto Site Boosts, toggles on snares, counters |
| 21.5–26.0 s | Impact, wide F major add9 lift, shimmer tail | Compass draws, wordmark, subtitle, download pill |

All on-screen words live in `src/copy.ts`.

---

# Atlas flagship film (50 s, 4K)

A second composition, `AtlasFlagshipFilm`: 50 seconds, 3840×2160, 60 fps, cut to a 124 BPM keynote cue that
`scripts/flagship_music.py` synthesizes from scratch (numpy + scipy, no samples). The 26-second film above is unchanged.

```bash
cd trailer
npm install
python3 -m pip install numpy scipy
bash scripts/render_flagship.sh   # REMOTION_BROWSER=/path/to/chrome-headless-shell if Remotion can't download one
```

`render_flagship.sh` writes `dist/atlas_flagship_film_4k.mp4` (rendered with `--scale 2`, so every layer is rasterised
natively at 4K) and a two-pass `dist/atlas_flagship_film_1080p.mp4` that stays under 30 MB.

- **3D stage:** every scene sits in `perspective: 1400px` with `preserve-3d`, and a camera that dollies, tilts, pans and
  rolls on springs plus a slow drift, so no frame is static. Browser layers float at 20 to 80 px on Z with ambient
  occlusion shadows and 1 px specular hairlines (`src/flagship/kit.tsx`, `src/flagship/Browser.tsx`).
- **Springs:** UI entrances, pops and the split snap use `mass 0.8, stiffness 380, damping 26` (`UI_SPRING`).
- **Sync:** the music script writes `src/flagship/beats.ts` (kicks, snares, keystrokes, foley and every choreography
  cue) and `src/flagship/audioBands.ts` (per-frame level and 16-band spectrum of the final mix) that drive the
  waveforms and beat pulses. Beat k sits at 7.0 s + k × 0.4839 s; beat 0 is the drop.

| Time | Music | Picture |
|---|---|---|
| 0:00–0:07 | Sub heartbeat, glass FM arpeggio, riser | Macro glide along a glowing hairline, "Not just a window. A workspace." |
| 0:07–0:13 | Rimshot + sub drop into the groove | Atlas assembles with magnetic snaps, 3-Step Welcome Tour cards, import streak, Spaces prism |
| 0:13–0:19 | Groove, Rhodes stabs | Ctrl+S collapses the sidebar 248 → 52 px, rack focus to the mini media player |
| 0:19–0:26 | Modular plucks featured | Whip-pan on a snare, Ctrl+K palette, "split" and "boost" typed with fuzzy matches |
| 0:26–0:33 | Groove | Isometric drag of a tab into a drop zone, Split View cleaves, splitter flexes |
| 0:33–0:40 | Groove | Snap-zoom to the store, badge flies to the toolbar, popup unfolds, Element Zapper vaporizes a banner |
| 0:40–0:45 | Riser and snare roll | 54 tab cards sleep, RAM counter 2.4 GB → 142 MB, tracker shield deflects particles |
| 0:44–0:50 | Synth-orchestral swell, hard cut, glass chime | Hero shot "Atlas. Built for flow.", cut to the Atlas mark |

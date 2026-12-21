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

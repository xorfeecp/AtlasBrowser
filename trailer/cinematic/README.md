# Atlas cinematic trailer: editable project

Everything in the film is made by the code in this folder, so any part can be changed and rendered again.

| Folder | What it holds |
| --- | --- |
| `audio/` | The score (`score.py`, `synth.py`, `sampler.py`, `music.py`), the sound effects (`sfx.py`), the shared cue sheet (`cues.py`), the mix (`mix.py`) and the vertical edit (`vertical.py`) |
| `render/` | The 3D renderer (`gl.py`), the white room, light and type (`kit.py`), the compass, hook and ending (`mark.py`, `scenes_brand.py`), the product scenes (`scenes_ui.py`), the vertical film (`scenes_vertical.py`) |
| `capture/` | The code that photographs the real Atlas interface. It is compiled only into a throw-away build on GitHub (`.github/workflows/trailer-capture.yml`), never into the released app |
| `pages/` | The demo websites shown inside the browser, with their art and fonts |
| `storyboard/` | The storyboard PDF generator |

## Render it again

```bash
sudo apt install ffmpeg fluidsynth musescore-general-soundfont fonts-inter libegl1
pip install numpy scipy numba soundfile pedalboard mido moderngl pillow reportlab fonttools

# 1. sound (about two minutes)
cd audio
python3 music.py raw && python3 sfx.py out && python3 mix.py raw out out/sfx_raw.wav

# 2. interface textures from the captures (branch trailer-captures)
git clone --depth 1 -b trailer-captures https://github.com/xorfeecp/AtlasBrowser shots
python3 ../render/prep.py shots ui

# 3. pictures
cd ../render
export ATLAS_UI=../audio/ui
python3 still.py 8.7 28.9 59.5            # single frames
./cut.sh main /tmp/main 1.0 ../audio/out/mix.wav Atlas_trailer_1080p.mp4
python3 logo_assets.py /tmp/logo                 # transparent logo files
./cut.sh vertical /tmp/vertical 1.0 ../audio/out/vertical_mix.wav Atlas_trailer_vertical_1080x1920.mp4
```

## The look

White room, ink type, one violet accent, one idea per shot. Dark appears only from 46.5 to 47.0 s and 47.5 to 48.0 s, to show dark mode. An earlier dark version of every scene is in the git history of this branch.

## New screens for a newer Atlas

The scenes never contain screenshots: they read them from the folder in `ATLAS_UI`. To show a newer interface, run the capture workflow on this branch, run `prep.py` into a new folder, point `ATLAS_UI` at it and render again. The hook, the logo and the ending do not show the app and can be kept.

## Render settings

- Main film: 1920 x 1080, 60 fps, 71 s, H.264 High, CRF 14, Rec.709, AAC 320 kbit/s 48 kHz.
- Vertical film: 1080 x 1920, 60 fps, 29.5 s, same settings.
- Every frame is the average of 12 to about 170 sub-frames, chosen by how fast the picture moves. That gives motion blur, depth of field and anti-aliasing together.
- Sound: 48 kHz, 24 bit stems. Master about -13 LUFS integrated, true peak below -1 dBTP.

## Where to change things

- A word on screen: search for it in `scenes_ui.py` or `scenes_brand.py`.
- When something happens: `audio/cues.py`. Picture and sound both read it.
- Colours: top of `render/kit.py`. Logo shape: `render/mark.py` (proportions from `src/ui/AtlasLogo.cpp`).

## What is real and what is made for the film

- Every browser window, panel and palette is the real Atlas interface, painted by the app itself at 2x to 5x size on a Windows build machine. The capture build changes no layout or colour; it draws icons at a higher resolution, shortens two labels that were clipped, lets short button names use their full width, hides the menu arrow on the small + button and keeps the tab close buttons out of the tabs-on-top picture.
- The websites (`fieldnotes`, `orbit`, `axiom`, `stillwave`, `specimen`, `almanac`) are demo pages with invented content.
- While text is typed into the search palette, the app is still settling its size; those frames are stacked to the resting layout that follows a moment later.
- Two window shapes show the page picture of a normal-width window, because very wide pages could not be photographed in one piece.
- The compass in 3D, the keyboard, the plain window backs with the compass on them, the globe and the camera moves are made for the film.

## Licences

- Music and sound effects: original, synthesised by the code here. Orchestral layers use the MuseScore General soundfont (MIT licence).
- Typeface: Inter Display (SIL Open Font Licence), the closest open match to SF Pro. Apple licenses SF Pro only for mock-ups of app interfaces, so it is not used. Instrument Serif on one demo page (SIL Open Font Licence).
- Mountain and album pictures: rendered for this film.

#!/usr/bin/env bash
# Builds the 124 BPM soundtrack + beat map, renders the 50 s flagship film in 4K (3840x2160, 60 fps),
# then a 1080p60 copy under 30 MB for chat uploads.
# Optional: REMOTION_BROWSER=/path/to/chrome-headless-shell to use a browser you already have.
set -euo pipefail
cd "$(dirname "$0")/.."

python3 scripts/flagship_music.py
mkdir -p dist

BROWSER_ARG=()
if [ -n "${REMOTION_BROWSER:-}" ]; then BROWSER_ARG=(--browser-executable "$REMOTION_BROWSER"); fi

# Authored at 1920x1080; --scale 2 makes Chrome rasterise every layer natively at 3840x2160.
npx remotion render AtlasFlagshipFilm dist/atlas_flagship_film_4k.mp4 \
  --scale 2 --codec h264 --crf 18 --pixel-format yuv420p --x264-preset medium \
  --audio-codec aac --audio-bitrate 320k \
  --concurrency "${CONCURRENCY:-4}" "${BROWSER_ARG[@]}"

# 1080p60 copy: two-pass x264 aimed at 28 MB so it stays under the 30 MB chat limit.
DUR=$(ffprobe -v error -show_entries format=duration -of csv=p=0 dist/atlas_flagship_film_4k.mp4)
AUDIO_K=192
TARGET_BYTES=${HD_TARGET_BYTES:-28000000}
VIDEO_K=$(python3 -c "print(int($TARGET_BYTES*8/1000/$DUR - $AUDIO_K - 40))")
for attempt in 1 2 3; do
  echo "1080p pass, video ${VIDEO_K}k"
  ffmpeg -hide_banner -loglevel error -y -i dist/atlas_flagship_film_4k.mp4 -an \
    -vf scale=1920:1080:flags=lanczos -c:v libx264 -preset slow -tune animation -profile:v high -pix_fmt yuv420p -r 60 \
    -b:v "${VIDEO_K}k" -pass 1 -passlogfile dist/.x264pass -f mp4 /dev/null
  ffmpeg -hide_banner -loglevel error -y -i dist/atlas_flagship_film_4k.mp4 \
    -vf scale=1920:1080:flags=lanczos -c:v libx264 -preset slow -tune animation -profile:v high -pix_fmt yuv420p -r 60 \
    -b:v "${VIDEO_K}k" -maxrate "$((VIDEO_K * 2))k" -bufsize "$((VIDEO_K * 2))k" -pass 2 -passlogfile dist/.x264pass \
    -c:a aac -b:a "${AUDIO_K}k" -ar 48000 -movflags +faststart dist/atlas_flagship_film_1080p.mp4
  SIZE=$(stat -c %s dist/atlas_flagship_film_1080p.mp4)
  if [ "$SIZE" -lt 30000000 ]; then break; fi
  VIDEO_K=$((VIDEO_K * 92 / 100))
done
rm -f dist/.x264pass*

for f in dist/atlas_flagship_film_4k.mp4 dist/atlas_flagship_film_1080p.mp4; do
  echo "== $f ($(stat -c %s "$f") bytes)"
  ffprobe -v error -show_entries stream=codec_type,codec_name,width,height,r_frame_rate,nb_frames,sample_rate,channels,bit_rate:format=duration,size,bit_rate -of default=nw=1 "$f"
done

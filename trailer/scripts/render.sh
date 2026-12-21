#!/usr/bin/env bash
# Builds the soundtrack + beat map, renders the master film, then a Telegram cut under 15 MB.
# Optional: REMOTION_BROWSER=/path/to/chrome-headless-shell to use a browser you already have.
set -euo pipefail
cd "$(dirname "$0")/.."

python3 scripts/generate_music.py
mkdir -p dist

BROWSER_ARG=()
if [ -n "${REMOTION_BROWSER:-}" ]; then BROWSER_ARG=(--browser-executable "$REMOTION_BROWSER"); fi

npx remotion render AtlasLaunchFilm dist/atlas_launch_film.mp4 \
  --codec h264 --crf 16 --pixel-format yuv420p --x264-preset slow \
  --audio-codec aac --audio-bitrate 320k \
  --concurrency "${CONCURRENCY:-4}" "${BROWSER_ARG[@]}"

# Telegram cut: two-pass x264 at a bitrate that lands under 15 MB (15,000,000 bytes) with headroom.
DUR=$(ffprobe -v error -show_entries format=duration -of csv=p=0 dist/atlas_launch_film.mp4)
AUDIO_K=128
TARGET_BYTES=${TELEGRAM_TARGET_BYTES:-14300000}
VIDEO_K=$(python3 -c "print(int($TARGET_BYTES*8/1000/$DUR - $AUDIO_K - 40))")
for attempt in 1 2 3; do
  echo "telegram pass, video ${VIDEO_K}k"
  ffmpeg -hide_banner -loglevel error -y -i dist/atlas_launch_film.mp4 -an \
    -c:v libx264 -preset slow -tune animation -profile:v high -pix_fmt yuv420p -r 60 \
    -b:v "${VIDEO_K}k" -pass 1 -passlogfile dist/.x264pass -f mp4 /dev/null
  ffmpeg -hide_banner -loglevel error -y -i dist/atlas_launch_film.mp4 \
    -c:v libx264 -preset slow -tune animation -profile:v high -pix_fmt yuv420p -r 60 \
    -b:v "${VIDEO_K}k" -maxrate "$((VIDEO_K * 2))k" -bufsize "$((VIDEO_K * 2))k" -pass 2 -passlogfile dist/.x264pass \
    -c:a aac -b:a "${AUDIO_K}k" -ar 48000 -movflags +faststart dist/atlas_launch_telegram.mp4
  SIZE=$(stat -c %s dist/atlas_launch_telegram.mp4)
  if [ "$SIZE" -lt 15000000 ]; then break; fi
  VIDEO_K=$((VIDEO_K * 92 / 100))
done
rm -f dist/.x264pass*

for f in dist/atlas_launch_film.mp4 dist/atlas_launch_telegram.mp4; do
  echo "== $f ($(stat -c %s "$f") bytes)"
  ffprobe -v error -show_entries stream=codec_type,codec_name,width,height,r_frame_rate,avg_frame_rate,nb_frames,sample_rate,channels,bit_rate:format=duration,size,bit_rate -of default=nw=1 "$f"
done

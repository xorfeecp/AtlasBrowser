#!/usr/bin/env bash
# Atlas launch film (57 s, 60 fps, 124 BPM) from the approved storyboard.
#   bash scripts/render_launch.sh        -> dist/atlas_launch_1080p.mp4 (1920x1080 as authored)
#   bash scripts/render_launch.sh 4k     -> dist/atlas_launch_4k.mp4    (--scale 2, 3840x2160)
# Optional: REMOTION_BROWSER=/path/to/chrome-headless-shell, CONCURRENCY=n
set -euo pipefail
cd "$(dirname "$0")/.."

python3 scripts/launch_music.py
mkdir -p dist
BROWSER_ARG=()
if [ -n "${REMOTION_BROWSER:-}" ]; then BROWSER_ARG=(--browser-executable "$REMOTION_BROWSER"); fi

if [ "${1:-1080}" = "4k" ]; then
  OUT=dist/atlas_launch_4k.mp4; SCALE=2
else
  OUT=dist/atlas_launch_1080p.mp4; SCALE=1
fi
npx remotion render AtlasLaunch "$OUT" \
  --scale "$SCALE" --codec h264 --crf 16 --pixel-format yuv420p --x264-preset medium \
  --audio-codec aac --audio-bitrate 320k \
  --concurrency "${CONCURRENCY:-4}" "${BROWSER_ARG[@]}"
ffprobe -v error -show_entries stream=codec_name,width,height,r_frame_rate,nb_frames:format=duration,size -of default=nw=1 "$OUT"

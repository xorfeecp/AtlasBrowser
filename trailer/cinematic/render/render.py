"""python3 render.py <main|vertical|module:function> <from> <to> <out.mkv> [quality]   (seconds; renders 60 fps, nearly lossless segments)
Fast moments get more sub-frames than calm ones, so motion blur stays smooth without wasting time."""
import sys, os, subprocess, time, numpy as np
from gl import Renderer; import film, scenes_vertical
name, a, b, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]; q = float(sys.argv[5]) if len(sys.argv) > 5 else 1.0; FPS = int(os.environ.get("FPS", 60)); scale = float(os.environ.get("SCALE", 1))
W, H = (1080, 1920) if name == "vertical" else (1920, 1080); fn = getattr(film, name); r = Renderer(W, H, scale); film.setup(r)
BOOST = [(4.7, 5.75, 3.2), (6.0, 6.35, 2.2)]                       # the needle spins fastest here: thin silver lines need many more sub-frames to melt into a smooth fan
def boost(t):
    if name == "vertical": t = scenes_vertical.source(t)[1]
    return max([m for a, b, m in BOOST if a <= t < b] or [1])
def samples(t):
    x, y = [r.frame(fn, t + s * .25 / 60, samples=1, shutter=0, seed=0)[::12, ::12].astype(float) for s in (-1, 1)]; a = np.abs(x - y).max(2); d, e = np.percentile(a, 90), np.percentile(a, 99.3); return int(np.clip((12 + max(d * 1.1, e * .11)) * q, 12, 40))
f0, f1 = round(a * FPS), round(b * FPS); p = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{r.W}x{r.H}", "-r", str(FPS), "-i", "-", "-vf", "scale=out_color_matrix=bt709:out_range=tv,format=yuv444p", "-c:v", "libx264", "-preset", "veryfast", "-crf", "8" if scale == 1 else "18", "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-threads", "2", out], stdin=subprocess.PIPE); T0 = time.time(); tot = 0
for f in range(f0, f1):
    t = f / FPS; n = round(samples(t) * boost(t)) if q > 0 else 6; tot += n; p.stdin.write(r.frame(fn, t, fps=FPS, samples=n, seed=f).tobytes())
    if (f - f0) % 30 == 29: print(f"{f - f0 + 1}/{f1 - f0} {(time.time() - T0) / (f - f0 + 1):.2f} s/frame, {tot / (f - f0 + 1):.0f} samples", flush=True)
p.stdin.close(); p.wait(); print("done", out, flush=True)

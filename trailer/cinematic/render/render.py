"""python3 render.py <main|vertical|module:function> <from> <to> <out.mkv> [quality]   (seconds; renders 60 fps, nearly lossless segments)
Fast moments get more sub-frames than calm ones, so motion blur stays smooth without wasting time."""
import sys, os, subprocess, time, numpy as np
from gl import Renderer; import film
name, a, b, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]; q = float(sys.argv[5]) if len(sys.argv) > 5 else 1.0; FPS = int(os.environ.get("FPS", 60)); scale = float(os.environ.get("SCALE", 1))
W, H = (1080, 1920) if name == "vertical" else (1920, 1080); fn = getattr(film, name); r = Renderer(W, H, scale); film.setup(r); probe = Renderer(W, H, 160 / max(W, H)); film.setup(probe) if q > 0 else None
def samples(t):
    x, y = [probe.frame(fn, t + s * .25 / 60, samples=1, shutter=0, seed=0).astype(float) for s in (-1, 1)]; d = float(np.percentile(np.abs(x - y).max(2), 90)); return int(np.clip((14 + d * 1.6) * q, 12, 64))
f0, f1 = round(a * FPS), round(b * FPS); p = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{r.W}x{r.H}", "-r", str(FPS), "-i", "-", "-vf", "scale=out_color_matrix=bt709:out_range=tv,format=yuv444p", "-c:v", "libx264", "-preset", "veryfast", "-crf", "8" if scale == 1 else "18", "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-threads", "2", out], stdin=subprocess.PIPE); T0 = time.time(); tot = 0
for f in range(f0, f1):
    t = f / FPS; n = samples(t) if q > 0 else 6; tot += n; p.stdin.write(r.frame(fn, t, fps=FPS, samples=n, seed=f).tobytes())
    if (f - f0) % 30 == 29: print(f"{f - f0 + 1}/{f1 - f0} {(time.time() - T0) / (f - f0 + 1):.2f} s/frame, {tot / (f - f0 + 1):.0f} samples", flush=True)
p.stdin.close(); p.wait(); print("done", out, flush=True)

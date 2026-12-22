"""python3 still.py scene:time [scene:time ...] -> contact sheet"""
import sys, time; from gl import *; import mark, importlib, film
W, H = (1920, 1080) if "-v" not in sys.argv else (1080, 1920); sc = .5 if "-f" not in sys.argv else 1.0; ts = [float(a) for a in sys.argv[1:] if a[0] != "-"]; out = next((a[2:] for a in sys.argv if a.startswith("-o")), "/home/claude/work/sheet.png")
r = Renderer(W, H, sc); film.setup(r); ims = []
for t in ts: a = time.time(); ims.append(Image.fromarray(r.frame(film.vertical if "-v" in sys.argv else film.main, t, samples=12 if sc < 1 else 24, seed=int(t * 60)))); print(t, round(time.time() - a, 2), end=" | ")
c = min(len(ims), 3 if W > H else 6); w, h = ims[0].size; k = min(1, 1980 / (c * w)); w, h = int(w * k), int(h * k); S = Image.new("RGB", (c * w, h * math.ceil(len(ims) / c)))
for i, im in enumerate(ims): S.paste(im.resize((w, h), Image.LANCZOS), (i % c * w, i // c * h))
S.save(out)

"""python3 strip.py from to step [cols] [-v]: dense little frames in a row, to judge motion and transitions"""
import sys; from gl import *; import film, numpy as np
v = "-v" in sys.argv; a = [x for x in sys.argv[1:] if x[0] != "-"]; c = int(a[3]) if len(a) > 3 else 8; r = Renderer(1080 if v else 1920, 1920 if v else 1080, .128 if not v else .14); film.setup(r); ims = []
for rg in a[0].split(","):
    x, y = map(float, rg.split(":")); t = x
    while t < y - 1e-6: ims.append(Image.fromarray(r.frame(film.vertical if v else film.main, t, samples=8, seed=int(t * 60)))); t += float(a[1])
w, h = ims[0].size; S = Image.new("RGB", (c * w, h * math.ceil(len(ims) / c)))
for i, m in enumerate(ims): S.paste(m, (i % c * w, i // c * h))
S.save(next((x[2:] for x in sys.argv if x.startswith("-o")), "/home/claude/work/sheet.png")); print(len(ims), S.size)

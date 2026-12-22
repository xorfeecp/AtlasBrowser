"""Turns the raw captures into ready textures: python3 -I prep.py <captures dir> <out dir>
Very wide web pages cannot be photographed in one piece on the build machine, so those windows show the standard-width page scaled to fit.
Window grabs have a hole where the web page sits (WebView2 draws it), so the matching page picture goes underneath."""
import json, os, re, sys, numpy as np
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
src, out = sys.argv[1], sys.argv[2]; os.makedirs(out, exist_ok=True); L = {}
PAGE = lambda ed, n, t: [f"page-{n}-{t}.jpg", f"page-{n}.jpg"]
def rows(im, rect, dpr):
    x, y, w, h = [int(v * dpr) for v in rect]; a = np.asarray(im.convert("L")).astype(int)[y:y + h, x + int(8 * dpr):x + w - int(8 * dpr)]
    ink = (a.max(1) - a.min(1)) > 40; r, s = [], None
    for i, k in enumerate(list(ink) + [False]):
        if k and s is None: s = i
        if not k and s is not None:
            if r and s - r[-1][1] < 3 * dpr: r[-1][1] = i
            else: r.append([s, i])
            s = None
    return [round(rect[1] + (p + q) / 2 / dpr, 1) for p, q in r if (q - p) > 4 * dpr]
def job(a):
    ed, k, idx = a; f = f"{src}/{ed}/{k}.png"
    if not os.path.exists(f): return
    im = Image.open(f).convert("RGBA"); e = idx[k]; dpr = im.width / e["size"][0]; o = f"{out}/{ed}-{k}.webp"; rr = []
    m = re.match(r"(win|tall|preset|split\d)-(.+?)-?(light|dark)$", k) or re.match(r"(split\d)()-(light|dark)$", k)
    if m:
        kind, n, t = m[1], m[2], m[3]; base = Image.new("RGBA", im.size, (246, 245, 250, 255) if t == "light" else (18, 18, 30, 255))
        spots = []
        if kind.startswith("split"):
            for j in range(4):
                pn = f"page-{kind}-{j}-{t}"
                if pn + "-rect" in idx: spots.append((pn + ".jpg", idx[pn + "-rect"]))
        else:
            v = [p for p in e["parts"] if p["class"] == "sb::BrowserTab"]; c = [p for p in e["parts"] if "WebView" in p["class"]] or v
            nm = {"tall": f"page-tall-{n}-{t}.jpg", "preset": f"page-fieldnotes-{t}.jpg"}.get(kind) or next((q for q in PAGE(ed, n, t) if os.path.exists(f"{src}/{ed}/{q}")), None)
            if nm is None and n in ("zen", "ext"): nm = f"page-{'hidden' if n == 'zen' else 'fieldnotes'}-{t}.jpg"
            if n in ("toptabs", "hidden", "zen", "rail") and kind == "win": nm = f"page-fieldnotes-{t}.jpg"
            if c and nm: spots.append((nm, c[-1]["rect"]))
        for nm, r in spots:
            q = f"{src}/{ed}/{nm}"
            if not os.path.exists(q): continue
            pg = Image.open(q).convert("RGBA"); W, H = round(r[2] * dpr), round(r[3] * dpr); sc = W / pg.width; pg = pg.resize((W, round(pg.height * sc)), Image.LANCZOS).crop((0, 0, W, H)); base.paste(pg, (round(r[0] * dpr), round(r[1] * dpr)))
        base.alpha_composite(im); im = base
        for p in e["parts"]:
            if p["name"] == "Tree": rr = rows(im, p["rect"], dpr)
    if k.startswith("pal-") and "-end-" not in k:      # while typing, the card is still settling: stack its two parts as they rest a moment later
        P = {p["name"]: p["rect"] for p in e["parts"] if p["name"] in ("Omnibox", "Popup")}
        if "Popup" in P and P["Omnibox"][1] > 40:
            a = np.asarray(im); y = lambda v: int(round(v * dpr)); (_, oy, _, oh), (_, py, _, ph) = P["Omnibox"], P["Popup"]; H = e["size"][1]
            im = Image.fromarray(np.vstack([a[:y(36)], a[y(oy - 2):y(oy + oh + 2)], a[y(oy + oh + 2):y(oy + oh + 10)], a[y(py):y(py + ph)], a[y(H) - y(36):]])); e = {**e, "size": [e["size"][0], im.height / dpr]}
    im.save(o, "WEBP", quality=93, method=2); L[f"{ed}-{k}"] = dict(size=e["size"], px=im.size, rows=rr, parts=[[p["class"].replace("sb::", ""), p["name"], p["tip"], p["rect"]] for p in e["parts"]])
jobs = []
for ed in ("balanced", "minimal", "premium"):
    idx = json.load(open(f"{src}/{ed}/index.json")); print(ed, idx.get("_log"))
    for k in idx:
        if k.startswith(("page-", "_")): continue
        if ed != "balanced" and k.startswith(("pal-", "preset-atlas", "setup")): continue
        if os.environ.get("ONLY") and not re.search(os.environ["ONLY"], k): continue      # redo a few pictures without touching the rest
        jobs.append((ed, k, idx))
with ThreadPoolExecutor(4) as ex: list(ex.map(job, jobs))
if os.environ.get("ONLY") and os.path.exists(f"{out}/layout.json"): L = {**json.load(open(f"{out}/layout.json")), **L}
json.dump(L, open(f"{out}/layout.json", "w")); print(len(L), "textures")

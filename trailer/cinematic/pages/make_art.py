"""Procedural artwork for the demo web pages shown inside Atlas (no stock footage, no third-party images)."""
import numpy as np, sys
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import gaussian_filter, zoom
OUT = sys.argv[1] if len(sys.argv) > 1 else "assets"

def fbm1(n, rng, octs=9, pers=0.5, base=3):
    x = np.linspace(0, 1, n); y = np.zeros(n); a = 1.0
    for o in range(octs):
        k = base * 2 ** o + 1
        pts = rng.standard_normal(k + 1)
        t = x * (k - 1); i = t.astype(int); f = t - i; f = f * f * (3 - 2 * f)
        y += a * (pts[i] * (1 - f) + pts[np.minimum(i + 1, k)] * f); a *= pers
    return y / np.abs(y).max()

def fbm2(h, w, rng, octs=6, pers=0.5, base=3, stretch=3.0):
    out = np.zeros((h, w)); a = 1.0
    for o in range(octs):
        gy, gx = int(base * 2 ** o) + 2, int(base * 2 ** o * w / h / stretch) + 2
        out += a * zoom(rng.standard_normal((gy, gx)), (h / gy, w / gx), order=3)[:h, :w]; a *= pers
    return (out - out.min()) / (out.max() - out.min())

def hexc(s): return np.array([int(s[i:i+2], 16) for i in (1, 3, 5)]) / 255.0

def scene(name, w, h, sky, far, near, sun, seed, ridges=6, horizon=0.56, water=False, stars=False, rough=0.55, amp=0.2):
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:h, 0:w]; v = yy / h; u = xx / w
    stops = np.linspace(0, horizon + 0.05, len(sky)); img = np.stack([np.interp(v, stops, [hexc(c)[k] for c in sky]) for k in range(3)], -1)
    if stars:
        s = np.zeros((h, w)); n = int(w * h / 5200); ys = rng.integers(0, int(h * horizon * .9), n); xs = rng.integers(0, w, n)
        s[ys, xs] = rng.random(n) ** 4; s = gaussian_filter(s, 0.8) * 5; img += (s * np.clip(1 - v / horizon, 0, 1) ** .6)[..., None]
    cl = fbm2(h, w, rng, stretch=5); cl = np.clip((cl - .5) * 2.6, 0, 1) * np.clip(1 - np.abs(v - horizon * .55) / .4, 0, 1)
    img += cl[..., None] * (hexc(sun[3]) - img) * .35
    sx, sy, sr = sun[0] * w, sun[1] * h, sun[2] * h
    d = np.hypot(xx - sx, yy - sy)
    glow = np.exp(-d / (h * .22)) * .75 + np.exp(-d / (h * .06)) * .5
    img += glow[..., None] * hexc(sun[3]) * .8
    disc = np.clip((sr - d) / 1.6 + .5, 0, 1); img = img * (1 - disc[..., None]) + disc[..., None] * np.clip(hexc(sun[3]) * .4 + .72, 0, 1)
    base_img = None
    for i in range(ridges):
        t = i / (ridges - 1); y0 = horizon + (t ** 1.35) * (0.44 if not water else .06)
        line = fbm1(w, rng, pers=rough, base=2 + i); a = amp * (1 - .45 * t) * (.55 + .45 * rng.random())
        ridge = (y0 - a * (.35 + .65 * np.clip(line * .5 + .5, 0, 1) ** 1.4)) * h
        depth = np.clip((yy - ridge[None, :]) / 1.4 + .5, 0, 1)
        col = hexc(far) * (1 - t) + hexc(near) * t
        # slope light from the sun side plus rock texture; mist gathers in the valleys
        g = np.gradient(gaussian_filter(ridge, 5)) * (1 if sun[0] > .5 else -1)
        tex = fbm2(h, w, rng, octs=7, pers=.62, base=5, stretch=.7)
        below = np.clip((yy - ridge[None, :]) / (h * .2), 0, 1)
        lit = np.clip(.5 + g[None, :] * .55, 0, 1) * (1 - below) * (tex * 1.1 + .25)
        shade = col[None, None, :] * (.72 + .5 * tex[..., None]) + lit[..., None] * hexc(sun[3]) * (.42 - .16 * t)
        mist = below ** 1.6 * (.75 * (1 - t))
        skyc = hexc(sky[-1]); shade = shade * (1 - mist[..., None]) + skyc * mist[..., None]
        img = img * (1 - depth[..., None]) + shade * depth[..., None]
    if water:
        hy = int((horizon + .07) * h); top = img[:hy][::-1]; hh = h - hy
        idx = np.clip((np.arange(hh) * 1.0).astype(int), 0, hy - 1); ref = top[idx]
        wob = (fbm2(hh, w, rng, stretch=14, base=9) - .5)
        sh = (wob * 46 * (np.arange(hh) / hh + .15)[:, None]).astype(int)
        ref = ref[np.arange(hh)[:, None], np.clip(np.arange(w)[None] + sh, 0, w - 1)]
        ref = gaussian_filter(ref, (2.2, 5, 0)); k = (.86 - .4 * np.arange(hh) / hh)[:, None, None]
        img[hy:] = ref * k + hexc(near) * (1 - k) * .8
    img += rng.normal(0, .006, (h, w, 1))
    vig = 1 - .22 * ((u - .5) ** 2 + (v - .5) ** 2) * 2; img *= vig[..., None]
    Image.fromarray((np.clip(img, 0, 1) * 255).astype('u1')).save(f"{OUT}/{name}.jpg", quality=93)

if __name__ == "__main__":
    # album art
    s = 1000; yy, xx = np.mgrid[0:s, 0:s] / s; rng = np.random.default_rng(3)
    f = np.sin((yy * 9 + 1.6 * np.sin(xx * 4.2) + .8 * fbm2(s, s, rng, stretch=1)) * 3.1) * .5 + .5
    a, b, c = hexc("#1B1140"), hexc("#7C3AED"), hexc("#F2B8C6")
    img = a + (b - a) * f[..., None] + (c - b) * (np.clip(f * 1.6 - .9, 0, 1) * np.clip(1.25 - yy * 1.3, 0, 1))[..., None]
    Image.fromarray((np.clip(img, 0, 1) * 255).astype('u1')).save(f"{OUT}/album.jpg", quality=94)
    # favicons (128 px, flat marks)
    def fav(n, bg, draw):
        S = 512; im = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); d.rounded_rectangle((8, 8, S - 8, S - 8), 124, fill=bg); draw(d); im.resize((128, 128), Image.LANCZOS).save(f"{OUT}/fav-{n}.png")
    W = "#FFFFFF"
    fav("fieldnotes", "#2B2350", lambda d: (d.polygon([(90, 380), (220, 170), (300, 290), (345, 230), (430, 380)], fill=W), d.ellipse((330, 100, 410, 180), fill="#F6A56B")))
    fav("orbit", "#111827", lambda d: (d.ellipse((120, 120, 392, 392), outline=W, width=34), d.ellipse((322, 92, 420, 190), fill="#8B5CF6")))
    fav("axiom", "#0F766E", lambda d: (d.line([(110, 390), (110, 120)], fill=W, width=30), d.line([(110, 390), (400, 390)], fill=W, width=30), d.line([(110, 390), (370, 170)], fill="#FDE68A", width=38)))
    fav("stillwave", "#7C3AED", lambda d: [d.rounded_rectangle((106 + i * 66, 256 - q, 142 + i * 66, 256 + q), 18, fill=W) for i, q in enumerate((60, 130, 90, 150, 70))])
    fav("specimen", "#B45309", lambda d: (d.polygon([(130, 400), (230, 110), (282, 110), (382, 400), (318, 400), (256, 200), (194, 400)], fill=W), d.rectangle((190, 296, 322, 340), fill=W)))
    fav("almanac", "#1D4ED8", lambda d: (d.pieslice((130, 130, 382, 382), 90, 270, fill=W), d.arc((130, 130, 382, 382), 0, 360, fill=W, width=26)))

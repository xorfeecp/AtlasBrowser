"""python3 logo_assets.py <out dir>   the finished mark and lockups as transparent PNG files"""
import sys, os; from gl import *; from kit import *; import film, scenes_brand as SB
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
def shot(name, w, h, draw, D):
    r = Renderer(w, h); film.setup(r)
    def fn(bg):
        def f(r, t): r.lights(studio_white(1, tilt=.3), *AMB_W); r.camera((0, 0, D), (0, 0, 0), 30); r.bg((bg,) * 3, (bg,) * 3); draw(r); return dict(bloom=0, grain=0, vig=0, knee=.999)
        return f
    L = lambda a: np.where(a <= .04045, a / 12.92, ((a + .055) / 1.055) ** 2.4)
    b, w_ = [L(r.frame(fn(x), 0, samples=64, shutter=0).astype(float) / 255) for x in (0.0, 1.0)]; al = np.clip(1 - (w_ - b).mean(2), 0, 1); al[al < .004] = 0; c = np.clip(b / np.maximum(al, .004)[..., None], 0, 1); c = np.where(c <= .0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - .055)
    Image.fromarray((np.dstack([c, al]) * 255 + .5).astype("u1"), "RGBA").save(f"{out}/{name}.png"); r.ctx.release()
which = sys.argv[2] if len(sys.argv) > 2 else None
def word(r, x, y, em, track): SB.wordmark(r, T(x, y), em, 99, (0, 0, 0, 0, 0), track=track, dx=0)
def mark_(r): compass(r, np.eye(4), light=True)
def wide(r): em = .92; W = r.layout(SEMI, "ATLAS", .06)[1] * em; ox = -(W + .46) / 2; compass(r, T(ox, 0), light=True); word(r, ox + 1.40, -.363 * em, em, .06)
def tall(r): em = .70; W = r.layout(SEMI, "ATLAS", .12)[1]; compass(r, T(0, .60) @ Sc(.74), light=True); word(r, -W / 2 * em, -.85, em, .12)
S = dict(atlas_compass=(2048, 2048, mark_, 4.6), atlas_logo_horizontal=(2880, 1200, wide, 4.6), atlas_logo_stacked=(2048, 2048, tall, 5.6))
for k in ([which] if which else S): shot(k, *S[k])

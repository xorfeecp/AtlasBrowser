import time, sys; from gl import *; import mark
r = Renderer(1920, 1080); mark.build(r)
VI = lin("#7C3AED"); VL = lin("#A78BFA")
def logo(r, M, needle=mark.HEADING, pulse=0, glow=1.0):
    r.draw("ring", M, base=(.52, .50, .56), rough=.22, pulse=(pulse, .06, 5 * glow, 1), pulse_col=VI, coat=.5)
    r.draw("meridian", M, base=(.20, .18, .26), rough=.30, coat=.3)
    N = M @ T(0, 0, .02) @ R("z", needle); r.draw("south", N, base=(.62, .60, .66), rough=.2, coat=.5); r.draw("north", N, base=tuple(VI * 1.1 + .02), metal=.75, rough=.24, coat=1.0, emis=tuple(VI * .35 * glow))
def fn(r, t):
    r.lights([((-.5, .75, .6), (1, 0, 0), .9, .28, (1, .98, 1), 5.0), ((.9, .1, .5), (0, 1, 0), .9, .16, (.80, .74, 1), 4.0), ((-1, -.1, .15), (0, 1, 0), 1.2, .22, (.55, .35, 1), 5.0), ((.1, -.9, .5), (1, 0, 0), 1.3, .12, (.5, .4, .9), 1.6), ((0, .2, 1), (1, 0, 0), .5, .06, (1, 1, 1), 1.2)], (.030, .028, .045), (.006, .005, .010))
    r.camera((1.2, .5, 5.2), (0, 0, 0), 30, focus=5.1, aperture=.03); r.bg((.010, .009, .016), (.004, .004, .007), (r.asp / 2, .5, .7, .5), tuple(VI * .045)); logo(r, R("y", -18) @ R("x", 6), pulse=.12)
    return dict(bloom=.7, grain=.012)
for S in (16,): a = time.time(); im = r.frame(fn, 0, samples=S); print(S, time.time() - a)
Image.fromarray(im).save("/home/claude/work/logo.png")

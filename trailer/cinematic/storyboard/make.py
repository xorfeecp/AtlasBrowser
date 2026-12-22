"""Storyboard PDF: real style frames from the renderer, the real loudness curve of the soundtrack, one page per scene.
python3 make.py frames <dir>   renders the frames;   python3 make.py pdf <dir> <music.wav> <out.pdf>   lays out the pages"""
import sys, os, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE + "/../render")
S = [  # start, end, title, frames (first = large), words on screen, picture, motion, sound, note
 (0, 6, "The needle wakes", [3.45, 1.4, 4.3, 5.35], "THE INTERNET / DESERVES / BETTER.", "Darkness. One small violet compass needle, alone, looking for north. No window, no logo yet.",
  "The needle jumps with every click. The clicks speed up, the letters of BETTER. are pulled onto a circle and spin into a ring.", "A clock-like tick over a low note. It speeds up until everything stops: a quarter second of real silence."),
 (6, 10, "The mark", [8.7, 6.12, 7.4, 9.75], "ATLAS", "The compass from the app in polished metal. The Atlas needle settles and the name slides out from behind the ring.",
  "Hard impact, one slow turn. Light runs around the ring. The camera then dives through the ring into a bright room.", "The first big hit on 6.0 s, then the four-note Atlas theme for the first time."),
 (10, 18, "The browser builds itself", [15.3, 10.75, 12.5, 13.6], "INTRODUCING ATLAS.", "The real interface arrives in pieces: window, page, sidebar, toolbar, tabs, address bar, buttons.",
  "Every piece lands on a beat with real weight and shadow. At 14.0 s all layers snap flat and the finished window turns.", "Light plucks and soft clicks, one per piece. The groove starts when the window is complete."),
 (18, 26, "Your workspace, your rules", [18.42, 20.7, 23.65, 25.3], "YOUR WORKSPACE. / YOUR RULES.", "Personal, Work and Study spaces, tabs, Split View with two and four pages, then four sidebar layouts.",
  "Spaces turn like a carousel, tabs flip on every quarter beat, pages fly into Split View, layouts roll as sides of one solid block.", "Full drums and bass. Each turn, flip and landing has its own sound."),
 (26, 34, "One shortcut", [29.45, 26.6, 27.25, 33.5], "ONE SHORTCUT. / ENDLESS POSSIBILITIES.", "Ctrl and K as two physical keys. The K key becomes the real search palette and answers four different requests.",
  "Keys press with light under them. K lifts, turns and opens into the palette. Letters are typed in time with the music.", "Two deep key presses, then typing as percussion. The music thins out and builds again."),
 (34, 46, "Three ways to browse", [36.5, 40.6, 44.2, 43.0], "LESS DISTRACTION. / MORE CONTROL. / YOUR WAY.", "Atlas Minimal in white silence, Atlas Balanced with its dashboard lifted out, Atlas Premium with its tools around it.",
  "Minimal hardly moves. Balanced opens in warm layers. Premium is dark and fast, with a new panel every quarter second.", "Almost nothing, then warm strings, then the heaviest beat so far. The music changes character with the mode."),
 (46, 54, "The details", [48.45, 46.6, 49.45, 53.7], "Media / Extensions / Bookmarks / Privacy / Memory / Themes", "Light and dark, then one real panel per second, and a stack of theme presets.",
  "The window spins between light and dark twice a second. Panels enter from a new direction each time.", "Tight cuts on the beat. The drums drop out just before 54 s."),
 (54, 62, "Everything at once", [59.5, 54.9, 57.0, 61.3], "ONE BROWSER. / YOUR ENTIRE WORLD.", "Dozens of real Atlas windows fill the space. At 58.0 s they all turn from light to dark.",
  "The camera flies through them. Then the windows gather and form the compass.", "The peak: full drums, brass, strings and the theme at its largest."),
 (62, 64, "The breath", [62.5, 61.8, 63.3], "", "A compass made only of Atlas windows, hanging in the dark.", "It turns slowly, then falls into a single point.", "The music lets go. One held note and a rising breath."),
 (64, 71, "North", [68.9, 64.15, 65.6, 66.6], "ATLAS / Your browser. Your way. / EXPERIENCE ATLAS.", "The compass alone. The needle swings and finds north, the name settles under it.",
  "Everything slows down. Light crosses the letters once, then a clean fade.", "Final impact, then the theme ends on a warm open chord and rings out to silence."),
]
def frames(d):
    from gl import Renderer; import film; from PIL import Image; os.makedirs(d, exist_ok=True); r = Renderer(1920, 1080); film.setup(r); part = int(os.environ.get("PART", 0)); of = int(os.environ.get("OF", 1)); L = [(t, i == 0) for s in S for i, t in enumerate(s[3])]
    for j, (t, big) in enumerate(L):
        if j % of == part: Image.fromarray(r.frame(film.main, t, samples=32 if big else 24, seed=int(t * 60))).save(f"{d}/{t:.2f}.jpg", quality=93)
def fonts():
    from fontTools.ttLib import TTFont, newTable; from fontTools.pens.cu2quPen import Cu2QuPen; from fontTools.pens.ttGlyphPen import TTGlyphPen; from reportlab.pdfbase import pdfmetrics; from reportlab.pdfbase.ttfonts import TTFont as RL
    for n in ("InterDisplay-SemiBold", "InterDisplay-Medium", "Inter-Regular", "Inter-Medium"):
        o = f"/tmp/{n}.ttf"
        if not os.path.exists(o):
            f = TTFont(f"/usr/share/fonts/opentype/inter/{n}.otf"); gs = f.getGlyphSet(); order = f.getGlyphOrder(); G = {}
            for g in order: p = TTGlyphPen(gs); gs[g].draw(Cu2QuPen(p, 1.0, reverse_direction=True)); G[g] = p.glyph()
            f["loca"] = newTable("loca"); f["glyf"] = gl = newTable("glyf"); gl.glyphOrder = order; gl.glyphs = G; del f["CFF "]
            if "VORG" in f: del f["VORG"]
            gl.compile(f); m = f["maxp"]; m.tableVersion = 0x00010000
            for k, v in dict(maxZones=1, maxTwilightPoints=0, maxStorage=0, maxFunctionDefs=0, maxInstructionDefs=0, maxStackElements=0, maxSizeOfInstructions=0, maxComponentElements=max([len(g.components) if hasattr(g, "components") else 0 for g in G.values()] + [0])).items(): setattr(m, k, v)
            f["post"].formatType = 3.0; f.sfntVersion = "\000\001\000\000"; f.save(o)
        pdfmetrics.registerFont(RL(n, o))
def pdf(d, wav, out):
    from reportlab.pdfgen import canvas; from reportlab.pdfbase.pdfmetrics import stringWidth as sw; from reportlab.lib.colors import HexColor as H; import soundfile as sf; fonts(); W, Hh = 1280, 720; c = canvas.Canvas(out, (W, Hh)); c.setTitle("Atlas launch trailer: storyboard"); c.setAuthor("Atlas")
    INK, SUB, LINE, VIO, PAPER = H("#17151F"), H("#6E6A7C"), H("#DEDBE6"), H("#7C3AED"), H("#FAF9FC"); SB, MD, RG, RM = "InterDisplay-SemiBold", "InterDisplay-Medium", "Inter-Regular", "Inter-Medium"
    a, sr = sf.read(wav); a = a.mean(1) if a.ndim > 1 else a; n = 284; seg = len(a) // n; rms = np.array([np.sqrt((a[i * seg:(i + 1) * seg] ** 2).mean()) for i in range(n)]); rms = (rms / rms.max()) ** .8
    def wrap(s, f, z, w):
        o, l = [], ""
        for x in s.split():
            if sw(l + " " + x, f, z) > w and l: o.append(l); l = x
            else: l = (l + " " + x).strip()
        return o + [l]
    def para(s, x, y, w, f=RG, z=13.5, lead=20, col=INK):
        c.setFont(f, z); c.setFillColor(col)
        for l in wrap(s, f, z, w): c.drawString(x, y, l); y -= lead
        return y
    def img(t, x, y, w, rad=8):
        h = w * 9 / 16; c.saveState(); p = c.beginPath(); p.roundRect(x, y, w, h, rad); c.clipPath(p, stroke=0); c.drawImage(f"{d}/{t:.2f}.jpg", x, y, w, h); c.restoreState(); return h
    def wave(x, y, w, h, s0=None, s1=None):
        bw = w / n
        for i, v in enumerate(rms):
            t = (i + .5) * 71 / n; on = s0 is None or s0 <= t < s1; c.setFillColor(VIO if on else H("#D3CFDF")); hh = max(1.2, v * h); c.roundRect(x + i * bw, y + (h - hh) / 2, bw * .62, hh, min(bw * .31, hh / 2), stroke=0, fill=1)
        c.setFont(RM, 9.5); c.setFillColor(SUB)
        for s in S: c.drawString(x + s[0] / 71 * w, y - 14, f"{s[0]}")
        c.drawRightString(x + w, y - 14, "71 s")
    # overview
    c.setFillColor(H("#0B0A10")); c.rect(0, 0, W, Hh, stroke=0, fill=1); c.drawImage(f"{d}/8.70.jpg", 0, 0, W, Hh); c.setFillColor(H("#FFFFFF")); c.setFont(MD, 21); c.drawString(64, 78, "Launch trailer: storyboard"); c.setFont(RG, 14); c.setFillColor(H("#A9A4BC")); c.drawString(64, 52, "71 seconds, 1920 x 1080, 60 frames per second. Every picture here comes from the film's own 3D scenes."); c.showPage()
    c.setFillColor(PAPER); c.rect(0, 0, W, Hh, stroke=0, fill=1); c.setFillColor(INK); c.setFont(SB, 34); c.drawString(64, 628, "One needle looks for north, and finds Atlas."); para("The film starts with a lost compass needle, builds the real browser around it, and ends when all the windows gather into the compass and the needle settles. The music is written first: 120 beats per minute, and every cut and landing sits on its beat grid.", 64, 594, 760, RG, 14.5, 22, SUB)
    w = 212; gx = 23.0
    for i, s in enumerate(S):
        x = 64 + (i % 5) * (w + gx); y = 356 - (i // 5) * 186; img(s[3][0], x, y, w, 6); c.setFont(RM, 11); c.setFillColor(VIO); c.drawString(x, y - 17, f"{s[0]} to {s[1]} s"); c.setFont(RM, 11.5); c.setFillColor(INK); c.drawString(x + 62, y - 17, s[2])
    c.setFont(RG, 11); wave(64, 62, W - 128, 40); c.showPage()
    for i, s in enumerate(S):
        s0, s1, title, fr, words, pic, mot, snd = s; c.setFillColor(PAPER); c.rect(0, 0, W, Hh, stroke=0, fill=1); X = 40; Y = 236; ww = 784; img(fr[0], X, Y, ww, 10); m = len(fr) - 1; g = 14; tw = (784 - 2 * g) / 3
        for j, t in enumerate(fr[1:]): img(t, X + j * (tw + g), Y - g - tw * 9 / 16, tw, 7)
        x = 864; y = 646; tw_ = 368; c.setFillColor(VIO); c.setFont(MD, 15); c.drawString(x, y, f"{s0} to {s1} seconds"); y -= 40; c.setFillColor(INK)
        for l in wrap(title, SB, 32, tw_): c.setFont(SB, 32); c.drawString(x, y, l); y -= 37
        y -= 12
        for lab, tx in (("Words", words), ("Picture", pic), ("Motion", mot), ("Sound", snd)):
            if not tx: continue
            c.setStrokeColor(LINE); c.setLineWidth(1); c.line(x, y + 17, x + tw_, y + 17); c.setFont(RM, 11.5); c.setFillColor(SUB); c.drawString(x, y - 2, lab); y = para(tx.replace(" / ", "  ·  "), x + 66, y - 2, tw_ - 66, RM if lab == "Words" else RG, 14, 21.5, INK) - 15
        wave(40, 34, W - 80, 30, s0, s1); c.showPage()
    c.setFillColor(PAPER); c.rect(0, 0, W, Hh, stroke=0, fill=1); c.setFillColor(INK); c.setFont(SB, 32); c.drawString(64, 628, "Sound and the vertical version"); y = 580
    for lab, tx in (("Music", "Original, written for this film: a four-note theme, electronic drums, bass, strings, brass and piano. The final chord turns from minor to major when the needle finds north."), ("Sound effects", "115 designed sounds: ticks, mechanical clicks, key presses, landings, air movement and impacts, all placed on the picture."), ("What is real", "Every browser screen is photographed from the redesigned Atlas itself, in light and dark. The websites inside it are demo pages made for the film, so no other brand's site appears. The metal compass, the two keys and the flying layers are built for the film."), ("Vertical version", "1080 x 1920, about 26 seconds, recomposed and not cropped: needle hook, compass, Ctrl+K, spaces, three modes, the gathering, the logo. It uses tall Atlas windows and its own cut of the music.")):
        c.setStrokeColor(LINE); c.line(64, y + 20, W - 64, y + 20); c.setFont(RM, 13); c.setFillColor(VIO); c.drawString(64, y, lab); y = para(tx, 220, y, 860, RG, 15, 23) - 24
    wave(64, 62, W - 128, 40); c.showPage(); c.save()
if __name__ == "__main__": frames(sys.argv[2]) if sys.argv[1] == "frames" else pdf(*sys.argv[2:5])

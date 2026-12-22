"""Storyboard PDF: real style frames from the renderer, the real loudness curve of the soundtrack, one page per scene.
python3 make.py frames <dir>   renders the frames;   python3 make.py pdf <dir> <music.wav> <out.pdf>   lays out the pages"""
import sys, os, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE + "/../render")
S = [  # start, end, title, frames (first = large), words on screen, picture, motion, sound, note
 (0, 6, "The needle wakes", [2.42, 1.4, 4.3, 5.2], "THE INTERNET / DESERVES / BETTER.", "White. One small violet compass needle, alone, looking for north. It turns out to be the I of INTERNET.",
  "The needle jumps with every click and breaks out of the word. The letters of BETTER. are pulled onto a circle and spin faster and faster around it.", "A clock-like tick over a low note. It speeds up until everything stops: a quarter second of real silence."),
 (6, 10, "The mark", [8.7, 6.08, 6.45, 9.75], "ATLAS", "The whole frame turns violet. The colour is swallowed by the compass from the app, and the name slides out from behind the ring.",
  "Hard impact, one and a half turns, then calm. The camera dives through the ring, rolling.", "The first big hit on 6.0 s, then the four-note Atlas theme for the first time."),
 (10, 18, "The browser builds itself", [15.3, 10.75, 12.6, 16.65], "INTRODUCING ATLAS.", "The real interface arrives in pieces: window, page, sidebar, toolbar, tabs, address bar, buttons.",
  "Every piece lands on a beat. At 16 s the finished window makes one full turn, shows the compass on its back, and the camera falls into the page.", "Light plucks and soft clicks, one per piece. The groove starts when the window is complete."),
 (18, 26, "Your workspace, your rules", [18.8, 18.57, 20.65, 23.17], "YOUR WORKSPACE. / YOUR RULES.", "Personal, Work and Study spaces, open pages on a turning drum, Split View with two and four pages, then four layouts.",
  "An endless zoom: through the O of WORKSPACE into one space, and through its page into the next. A violet blade cuts the window in two, then in four.", "Full drums and bass. Each zoom, turn and cut has its own sound."),
 (26, 34, "One shortcut", [26.75, 27.2, 28.5, 33.5], "ONE SHORTCUT. / ENDLESS POSSIBILITIES.", "A white keyboard without letters, except Ctrl and K. The K key becomes the real search palette and answers four requests.",
  "Every press sends a wave to the horizon. The keyboard drops away and K opens into the palette. The camera reads along with the caret.", "Two deep key presses, then typing as percussion. The music thins out and builds again."),
 (34, 46, "Three ways to browse", [36.5, 40.6, 44.2, 42.1], "LESS DISTRACTION. / MORE CONTROL. / YOUR WAY.", "Atlas Minimal folds its sidebar away, Atlas Balanced lifts its dashboard out, Atlas Premium throws out its tools.",
  "Minimal hardly moves. Balanced opens in layers. Premium arrives spinning.", "Almost nothing, then warm strings, then the heaviest beat so far. The music changes character with the mode."),
 (46, 54, "The details", [49.5, 46.75, 48.5, 53.8], "Media / Extensions / Bookmarks / Privacy / Memory / Themes", "Dark mode for two half seconds, because it is a feature. Then one real panel and one word per second.",
  "The window and the room flip together. Then one long camera move whips from panel to panel.", "Tight cuts on the beat. The drums drop out just before 54 s."),
 (54, 62, "One browser, your entire world", [59.3, 55.6, 57.95, 60.7], "ONE BROWSER. / YOUR ENTIRE WORLD.", "A flight through a spiral of real Atlas windows. At 58.0 s they close into a globe.",
  "The globe turns, then opens. Its windows fly out into a ring.", "The peak: full drums, brass, strings and the theme at its largest."),
 (62, 64, "The breath", [62.5, 61.2, 63.3, 63.55], "", "A compass made of Atlas windows, with the needle back in the middle.", "It hangs, then spins and falls into a single point. White.", "The music lets go. One held note and a rising breath."),
 (64, 71, "North", [68.9, 64.15, 64.6, 66.2], "ATLAS / Your browser. Your way. / EXPERIENCE ATLAS.", "Violet once more, then the compass alone. The needle swings and finds north, the name settles under it.",
  "Everything slows down and the picture fades to clean white.", "Final impact, then the theme ends on a warm open chord and rings out to silence."),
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
    c.setFillColor(H("#0B0A10")); c.rect(0, 0, W, Hh, stroke=0, fill=1); c.drawImage(f"{d}/8.70.jpg", 0, 0, W, Hh); c.setFillColor(H("#17151F")); c.setFont(MD, 21); c.drawString(64, 78, "Launch trailer: storyboard"); c.setFont(RG, 14); c.setFillColor(H("#6E6A7C")); c.drawString(64, 52, "71 seconds, 1920 x 1080, 60 frames per second. Every picture here is a frame of the film."); c.showPage()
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
    for lab, tx in (("Music", "Original, written for this film: a four-note theme, electronic drums, bass, strings, brass and piano. The final chord turns from minor to major when the needle finds north."), ("Sound effects", "117 designed sounds: ticks, mechanical clicks, key presses, landings, air movement and impacts, all placed on the picture."), ("What is real", "Every browser screen is photographed from the redesigned Atlas itself, in light and dark. The websites inside it are demo pages made for the film. The 3D compass, the keyboard and the globe are built for the film."), ("Vertical version", "1080 x 1920, just under 30 seconds, recomposed and not cropped: needle, compass, Ctrl+K, spaces and tabs, three modes, the globe, the logo. It uses tall Atlas windows and its own cut of the music.")):
        c.setStrokeColor(LINE); c.line(64, y + 20, W - 64, y + 20); c.setFont(RM, 13); c.setFillColor(VIO); c.drawString(64, y, lab); y = para(tx, 220, y, 860, RG, 15, 23) - 24
    wave(64, 62, W - 128, 40); c.showPage(); c.save()
if __name__ == "__main__": frames(sys.argv[2]) if sys.argv[1] == "frames" else pdf(*sys.argv[2:5])

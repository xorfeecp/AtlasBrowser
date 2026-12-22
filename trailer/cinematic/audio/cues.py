"""Every moment where picture and sound meet (seconds). Used by the renderer and by sfx.py."""
from score import needle_ticks
TICKS = needle_ticks()
ASSEMBLE = dict(plate=10.0, page=10.5, sidebar=11.0, toolbar=11.5, rows=[12.0 + i * .125 for i in range(8)], address=13.0, buttons=[13.25, 13.375, 13.5, 13.625, 13.75], done=14.0, title=14.5, rise=16.0, launch=17.75)
SPACES = [18.0, 18.5, 19.0, 19.5]; TABS = [20.0 + .25 * i for i in range(1, 8)]; SPLIT = [22.0, 23.0]; LAYOUTS = [24.0, 24.5, 25.0, 25.5]
KEYS = dict(ctrl=26.0, k=26.25, up=26.95, open=27.5)
QUERIES = [("pal-google", "northern lights", 28.0), ("pal-yt", "@yt lofi study mix", 30.0), ("pal-gh", "@gh atlas browser", 31.375), ("pal-mode", "switch to", 32.625)]; CHAR = .0625
MODES = dict(minimal=34.0, balanced=38.0, premium=42.0)
PREMIUM = [44.0, 44.5, 45.0]                                            # the window turns over and changes its look
DETAILS = [("light", 46.0), ("dark", 46.5), ("light", 47.0), ("dark", 47.5), ("media", 48.0), ("extensions", 49.0), ("bookmarks", 50.0), ("privacy", 51.0), ("memory", 52.0), ("themes", 53.0)]
PRESETS = [53.0 + i * .125 for i in range(6)]
CLIMAX = dict(hit=54.0, one=54.5, flip=58.0, world=58.5, gather=60.0, hang=62.0, collapse=63.0); FINAL = 64.0

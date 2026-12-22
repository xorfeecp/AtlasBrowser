import scenes_brand as SB, scenes_ui as SU, mark
def setup(r): mark.build(r); SU.build(r) if hasattr(SU, "build") else None
TABLE = [(0, SB.hook), (6, SB.logo), (10, SU.assemble), (18, SU.spaces), (20, SU.tabs), (22, SU.split), (24, SU.layouts), (26, SU.keys), (27.7, SU.palette), (33, SU.endless), (34, SU.minimal), (38, SU.balanced), (42, SU.premium), (46, SU.flips), (48, SU.detail), (54, SU.climax), (64, SB.final)]
from scenes_vertical import vertical
def main(r, t):
    t = max(t, 0); return [f for a, f in TABLE if t >= a][-1](r, t)

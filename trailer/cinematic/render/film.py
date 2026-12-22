import scenes_brand as SB, mark
def setup(r): mark.build(r)
def main(r, t):
    if t < 6: return SB.hook(r, t)
    if t < 10: return SB.logo(r, t)
    return SB.final(r, max(t, 64))

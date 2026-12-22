"""The Atlas compass in three dimensions. Proportions come from src/ui/AtlasLogo.cpp (24 grid: ring r 8.6, meridian half
ellipse 5.2 x 8.6, needle tip 5.6, half width 1.6, stroke 1.75, needle turned 40 degrees). One unit = ring radius."""
import numpy as np, math
K = 1 / 8.6; SW = 1.75 * K; HEADING = -40.0
def profile(w, d, b, seg=5):
    """rounded rectangle, returns points and outward normals; w across the stroke, d in depth"""
    P, N = [], []
    for cx, cz, a0 in ((w / 2 - b, d / 2 - b, 0), (-w / 2 + b, d / 2 - b, 90), (-w / 2 + b, -d / 2 + b, 180), (w / 2 - b, -d / 2 + b, 270)):
        for i in range(seg + 1): a = math.radians(a0 + 90 * i / seg); P.append((cx + b * math.cos(a), cz + b * math.sin(a))); N.append((math.cos(a), math.sin(a)))
    return np.array(P), np.array(N)
def sweep(path, prof, closed=False, caps=True, taper=None):
    """path (n,2) in the xy plane"""
    path = np.asarray(path, float); n = len(path); nx = np.roll(path, -1, 0) - np.roll(path, 1, 0) if closed else np.gradient(path, axis=0); tan = nx / np.linalg.norm(nx, axis=1, keepdims=True); nor = np.stack([tan[:, 1], -tan[:, 0]], 1)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]; L = s[-1] + (np.linalg.norm(path[0] - path[-1]) if closed else 0); u = s / L; P, Nn = prof; m = len(P); tp = np.ones(n) if taper is None else np.asarray(taper)
    if not closed:   # miter at sharp corners
        d0 = np.diff(path, axis=0); d0 /= np.linalg.norm(d0, axis=1, keepdims=True); mit = np.ones(n)
        for i in range(1, n - 1):
            c = float(np.dot(d0[i - 1], d0[i])); 
            if c < .97: h = d0[i - 1] + d0[i]; h /= np.linalg.norm(h); nor[i] = (h[1], -h[0]); mit[i] = min(3.2, 1 / max(.25, math.sqrt((1 + c) / 2)))
    else: mit = np.ones(n)
    V = np.zeros((n, m, 3)); NN = np.zeros((n, m, 3))
    for i in range(n): V[i, :, :2] = path[i] + nor[i] * (P[:, :1] * mit[i] * tp[i]); V[i, :, 2] = P[:, 1] * tp[i]; NN[i, :, :2] = nor[i] * Nn[:, :1]; NN[i, :, 2] = Nn[:, 1]
    vs, ns, us = [], [], []; rngi = range(n if closed else n - 1)
    for i in rngi:
        j = (i + 1) % n; uj = 1.0 if closed and j == 0 else u[j]
        for a in range(m):
            b = (a + 1) % m
            for q, w in ((i, a), (j, a), (j, b), (i, a), (j, b), (i, b)): vs.append(V[q, w]); ns.append(NN[q, w]); us.append(uj if q == j else u[i])
    if caps and not closed:
        for i, sg in ((0, -1), (n - 1, 1)):
            c = V[i].mean(0); nn = np.array([*(tan[i] * sg), 0])
            for a in range(m): vs += [c, V[i, a], V[i, (a + 1) % m]]; ns += [nn] * 3; us += [u[i]] * 3
    return np.array(vs), np.array(ns), np.array(us)
def facets(tris, us=None):
    v = np.array(tris, float).reshape(-1, 3); a = v.reshape(-1, 3, 3); n = np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0]); n /= np.linalg.norm(n, axis=1, keepdims=True); return v, np.repeat(n, 3, 0), np.clip(v[:, 1] / (6.4 * K), 0, 1)
def build(r):
    a = np.linspace(0, 2 * np.pi, 257)[:-1]; ring = np.stack([np.sin(a), np.cos(a)], 1); r.add_mesh("ring", *sweep(ring, profile(SW, .17, .035), True))
    e = np.linspace(0, np.pi, 129); r.add_mesh("meridian", *sweep(np.stack([5.2 * K * np.sin(e), .985 * np.cos(e)], 1), profile(SW * .72, .085, .02)))
    w, t, h, z = 2.15 * K, 6.45 * K, .105, .0; A, B, C, Rf, Rb = (-w, 0, 0), (w, 0, 0), (0, t, 0), (0, 0, h), (0, 0, -h)
    r.add_mesh("north", *facets([A, Rf, C, Rf, B, C, B, Rb, C, Rb, A, C, A, B, Rf, B, A, Rb]))
    r.add_mesh("south", *sweep([(1.62 * K, -.01), (0, -5.55 * K), (-1.62 * K, -.01)], profile(SW * .62, .10, .022), caps=True))
    r.add_mesh("hub", *sweep([(.028 * math.sin(x), .028 * math.cos(x)) for x in a[::16]], profile(.03, .24, .01), True))
def slab(r, key, w, h, rad, d, b=.004):
    """rounded rectangle plate standing in the xy plane (rim only plus front/back faces)"""
    pts = []
    for cx, cy, a0 in ((w / 2 - rad, h / 2 - rad, 0), (-w / 2 + rad, h / 2 - rad, 90), (-w / 2 + rad, -h / 2 + rad, 180), (w / 2 - rad, -h / 2 + rad, 270)):
        for i in range(9): x = math.radians(a0 + 90 * i / 8); pts.append((cx + rad * math.cos(x), cy + rad * math.sin(x), math.cos(x), math.sin(x)))
    vs, ns = [], []; n = len(pts); prof = [(d / 2 - b, 0, 0, 1), (d / 2, -b, 1, .0)]
    for i in range(n):
        p, q = pts[i], pts[(i + 1) % n]
        rings = [((d / 2, -b), (1, 0)), ((d / 2 - b, 0), (.5, .87)), ((-d / 2 + b, 0), (-.5, .87)), ((-d / 2, -b), (-1, 0))]
        for (z0, o0), (nz0, nr0), (z1, o1), (nz1, nr1) in [(*rings[k], *rings[k + 1]) for k in range(3)]:
            f = lambda s, z, o, nz, nr: ((s[0] + s[2] * o, s[1] + s[3] * o, z), (s[2] * nr, s[3] * nr, nz)); a, bb, c, dd = f(p, z0, o0, nz0, nr0), f(q, z0, o0, nz0, nr0), f(q, z1, o1, nz1, nr1), f(p, z1, o1, nz1, nr1)
            for x in (a, bb, c, a, c, dd): vs.append(x[0]); ns.append(x[1])
        for z, sg in ((d / 2, 1), (-d / 2, -1)): vs += [(0, 0, z), (p[0] - p[2] * b, p[1] - p[3] * b, z), (q[0] - q[2] * b, q[1] - q[3] * b, z)]; ns += [(0, 0, sg)] * 3
    r.add_mesh(key, np.array(vs), np.array(ns))

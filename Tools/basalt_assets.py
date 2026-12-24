# /// script
# requires-python = ">=3.11,<3.13"
# dependencies = ["numpy", "scipy", "numba", "scikit-image", "pillow", "opencv-python-headless"]
# ///
"""Carves the rock of Oceanic Memory v3. Everything is computed here from one seed; nothing is downloaded.

    uv run Tools/basalt_assets.py [monolith] [shards] [relief] [textures]     (no name = all)

Writes raw meshes and 16-bit PNGs to Intermediate/OceanicV3. `LivingCurrent.cmd v3assets` runs this and then
the import commandlet, which turns them into Nanite meshes, textures and materials in Content/OceanicV3.
Units are Unreal centimetres: x into the picture, y right, z up.
"""
import json, sys, time
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
import cv2
import numba
import numpy as np
from numba import njit, prange
from scipy import ndimage, sparse
from scipy.sparse.csgraph import connected_components
from scipy.sparse.linalg import spsolve
from skimage.measure import marching_cubes

OUT = Path(__file__).resolve().parent.parent / "Intermediate/OceanicV3"
SEED = 71
DRAFT = "--draft" in sys.argv      # coarser rock for a quick look

# ---------------------------------------------------------------- noise

@njit(inline="always", cache=True)
def h32(x, y, z, s):
    h = (x * 374761393 + y * 668265263 + z * 2147483647 + s * 1274126177) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    h = ((h ^ (h >> 15)) * 2246822519) & 0xFFFFFFFF
    return h ^ (h >> 16)

@njit(inline="always", cache=True)
def r01(x, y, z, s):
    return h32(x, y, z, s) / 4294967296.0

@njit(inline="always", cache=True)
def fade(t):
    return t * t * t * (t * (t * 6 - 15) + 10)

@njit(inline="always", cache=True)
def ss(a, b, x):
    t = (x - a) / (b - a)
    t = 0.0 if t < 0 else 1.0 if t > 1 else t
    return t * t * (3 - 2 * t)

@njit(cache=True)
def vnoise(x, y, z, s):
    """Value noise, -1 to 1."""
    ix, iy, iz = int(np.floor(x)), int(np.floor(y)), int(np.floor(z))
    fx, fy, fz = fade(x - ix), fade(y - iy), fade(z - iz)
    v = 0.0
    for i in range(2):
        for j in range(2):
            for k in range(2):
                w = (fx if i else 1 - fx) * (fy if j else 1 - fy) * (fz if k else 1 - fz)
                v += w * r01(ix + i, iy + j, iz + k, s)
    return v * 2 - 1

@njit(cache=True)
def fbm(x, y, z, s, n):
    a, v, t = 1.0, 0.0, 0.0
    for o in range(n):
        v += a * vnoise(x, y, z, s + o * 17); t += a
        a *= .5; x = x * 2.03 + 11.3; y = y * 2.03 - 7.1; z = z * 2.03 + 3.7
    return v / t

@njit(cache=True)
def chisel(x, y, z, scale, tilt, seed, width):
    """Flat cleavage planes. Each Voronoi cell is its own tilted face at its own height.
    Returns the face height in units of `scale`-free offset (-1..1) , the tilt term in cm, and the distance to the nearest edge in cm."""
    x /= scale; y /= scale; z /= scale
    ix, iy, iz = int(np.floor(x)), int(np.floor(y)), int(np.floor(z))
    best = 1e9; ba = bb = bc = 0; bx = by = bz = 0.0
    for i in range(-1, 2):
        for j in range(-1, 2):
            for k in range(-1, 2):
                a, b, c = ix + i, iy + j, iz + k
                cx, cy, cz = a + r01(a, b, c, seed), b + r01(a, b, c, seed + 1), c + r01(a, b, c, seed + 2)
                d = (cx - x) ** 2 + (cy - y) ** 2 + (cz - z) ** 2
                if d < best: best = d; ba, bb, bc = a, b, c; bx, by, bz = cx, cy, cz
    edge = 1e9; na, nb, nc = ba, bb, bc; nx, ny, nz = bx, by, bz
    for i in range(-2, 3):
        for j in range(-2, 3):
            for k in range(-2, 3):
                a, b, c = ba + i, bb + j, bc + k
                if i == 0 and j == 0 and k == 0: continue
                cx, cy, cz = a + r01(a, b, c, seed), b + r01(a, b, c, seed + 1), c + r01(a, b, c, seed + 2)
                vx, vy, vz = cx - bx, cy - by, cz - bz
                l = np.sqrt(vx * vx + vy * vy + vz * vz) + 1e-9
                d = ((bx + cx) * .5 - x) * vx / l + ((by + cy) * .5 - y) * vy / l + ((bz + cz) * .5 - z) * vz / l
                if d < edge: edge = d; na, nb, nc = a, b, c; nx, ny, nz = cx, cy, cz
    o1 = r01(ba, bb, bc, seed + 3) * 2 - 1; o2 = r01(na, nb, nc, seed + 3) * 2 - 1
    t1 = ((x - bx) * (r01(ba, bb, bc, seed + 4) - .5) + (y - by) * (r01(ba, bb, bc, seed + 5) - .5) + (z - bz) * (r01(ba, bb, bc, seed + 6) - .5)) * 2
    t2 = ((x - nx) * (r01(na, nb, nc, seed + 4) - .5) + (y - ny) * (r01(na, nb, nc, seed + 5) - .5) + (z - nz) * (r01(na, nb, nc, seed + 6) - .5)) * 2
    edge *= scale
    w = .5 + .5 * ss(0, width, edge)
    return o1 * w + o2 * (1 - w), (t1 * w + t2 * (1 - w)) * tilt * scale, edge

# ---------------------------------------------------------------- the monolith

AXIS = np.array([.10, -.16, 1.0]); AXIS /= np.linalg.norm(AXIS)
SPAN = 460.0                       # the strata table covers -SPAN to SPAN along AXIS
AX, AY, TOP, LOW = 330.0, 520.0, 150.0, 265.0
ZMETRIC = .34

def strata_table():
    """Beds from the bottom up: thickness, how far each stands back, and what it is made of. 0 shale, 1 amber, 2 copper, 3 teal."""
    r = np.random.default_rng(SEED + 5)
    n = 2048
    kind = np.zeros(n, int); inset = np.zeros(n, np.float32); light = np.ones(n, np.float32)
    at, last = 0.0, 0
    while at < n:
        height = (at / n * 2 - 1) * SPAN
        # The crust is plain rock. Color thickens downward from about 60 cm under the top.
        rich = np.clip((112 - height) / 40, 0, 1)
        k = 0
        if r.random() < .80 * rich:
            # Bands gather in groups a hand's breadth to a meter apart, amber highest, so every wall shows all three.
            k = int(r.choice([1, 2, 3], p=[.36, .40, .24]))
            for low, high, group in ((26, 84, 1), (-8, 22, 2), (-34, -8, 3), (-78, -34, 1), (-104, -78, 2), (-132, -104, 3), (-176, -132, 1), (-215, -176, 3)):
                if low < height <= high and r.random() < .72: k = group
            if k == last: k = 0
        last = k
        thick = r.uniform(3, 10) if k == 0 else r.uniform(3, 9) if r.random() < .4 else r.uniform(9, 21)
        cells = max(2, int(thick / (2 * SPAN) * n))
        a, b = int(at), min(n, int(at) + cells)
        kind[a:b] = k; inset[a:b] = r.uniform(0, 1) ** 1.3 * 9 + (2 if k == 0 else 0); light[a:b] = r.uniform(.72, 1.15)
        at += cells
    fine = ndimage.gaussian_filter1d(r.random(n), 1.2); fine = (fine - fine.min()) / np.ptp(fine)
    inset = ndimage.gaussian_filter1d(inset, 1.4) + fine * 1.6
    light = light * (.72 + .5 * fine)
    return kind, inset.astype(np.float32), light.astype(np.float32)

@njit(cache=True)
def strata_at(x, y, z, ax):
    return x * ax[0] + y * ax[1] + z * ax[2] + 15 * vnoise(x / 230, y / 230, z / 230, 901) + 4 * vnoise(x / 60, y / 60, z / 60, 902)

@njit(cache=True)
def hull(x, y, z, planes):
    d = -1e9
    for i in range(planes.shape[0]):
        v = planes[i, 0] * x + planes[i, 1] * y + planes[i, 2] * z - planes[i, 3]
        if v > d: d = v
    return d

@njit(cache=True)
def warp_xy(x, y, z):
    """Where the seams run. Upright angular jogs, so a wall comes out as a row of columns."""
    a, _, _ = chisel(x, y, z * .22, 84., 0., 311, 3.6)
    b, _, _ = chisel(x + 500, y - 300, z * .22, 84., 0., 331, 3.6)
    c, _, _ = chisel(x, y, z * .5, 31., 0., 351, 2.5)
    e, _, _ = chisel(x + 90, y - 70, z * .5, 31., 0., 371, 2.5)
    lx = 26 * vnoise(x / 170, y / 170, z / 240, 411); ly = 26 * vnoise(x / 170, y / 170, z / 240, 412)
    return x + lx + 32 * a + 9 * c, y + ly + 32 * b + 9 * e

@njit(cache=True)
def wall(x, y, z, k, sites, zm):
    """Signed distance to cell k of the shared fracture pattern."""
    wx, wy = warp_xy(x, y, z)
    d = -1e9
    for j in range(sites.shape[0]):
        if j == k: continue
        vx, vy, vz = sites[j, 0] - sites[k, 0], sites[j, 1] - sites[k, 1], (sites[j, 2] - sites[k, 2]) * zm
        l = np.sqrt(vx * vx + vy * vy + vz * vz)
        mx, my, mz = (sites[j, 0] + sites[k, 0]) * .5, (sites[j, 1] + sites[k, 1]) * .5, (sites[j, 2] + sites[k, 2]) * .5
        v = ((wx - mx) * vx + (wy - my) * vy + (z - mz) * zm * vz) / l
        if v > d: d = v
    return d

@njit(cache=True)
def crust(x, y, z, planes):
    """The outer surface: big hull planes, then three sizes of cleavage, chips and hairline cracks. Second value: how deep in a crack."""
    q = 9 * vnoise(x / 90, y / 90, z / 90, 21)
    d = hull(x + q, y - q, z + q, planes)
    o, t, e0 = chisel(x + 8 * vnoise(x / 40, y / 40, z / 40, 31), y + 8 * vnoise(x / 40, y / 40, z / 40, 32), z, 190., .13, 101, 3.2)
    d += 11 * o + t
    o, t, e1 = chisel(x, y, z * 1.25, 74., .125, 131, 2.4)
    d += 3.0 * o + t
    o, t, e2 = chisel(x + 3 * vnoise(x / 14, y / 14, z / 14, 33), y, z * 1.2, 27., .17, 161, 1.6)
    d += (1.3 * o + t) * ss(-.55, .25, vnoise(x / 95, y / 95, z / 95, 61))
    d += .9 * fbm(x / 19, y / 19, z / 19, 41, 3)
    # Hairline cracks follow some of the plate edges and fade out along the way.
    m0 = ss(-.05, .35, vnoise(x / 130, y / 130, z / 130, 51)); m1 = ss(.12, .5, vnoise(x / 80, y / 80, z / 80, 52))
    c = m0 * (1 - ss(.5, 2.2, e0)); c1 = m1 * (1 - ss(.4, 1.6, e1)) * .5
    if c1 > c: c = c1
    return d + 5.0 * c, c

@njit(parallel=True, cache=True)
def coarse(xs, ys, zs, k, planes, sites, zm):
    out = np.empty((xs.size, ys.size, zs.size), np.float32)
    for i in prange(xs.size):
        for j in range(ys.size):
            for l in range(zs.size):
                out[i, j, l] = max(hull(xs[i], ys[j], zs[l], planes), wall(xs[i], ys[j], zs[l], k, sites, zm))
    return out

@njit(cache=True)
def solid(x, y, z, k, planes, sites, zm, inset, ax, span):
    n = inset.size
    o, _ = crust(x, y, z, planes)
    w = wall(x, y, z, k, sites, zm)
    if w > -26:
        s = (strata_at(x, y, z, ax) / span * .5 + .5) * n
        si = min(n - 2, max(0, int(s))); sf = min(1., max(0., s - si))
        ledge = inset[si] * (1 - sf) + inset[si + 1] * sf
        # Beds break off in blocks: how far each stands back changes along the wall.
        b, bt, _ = chisel(x, y, z * 2.2, 24., .13, 511, 1.8)
        deep = ss(2, 40, -o)
        w += .35 + deep * (ledge * (.75 + .6 * b) + 1.4 + 1.6 * b + bt + .8 * fbm(x / 9, y / 9, z / 4, 521, 2))
    return max(o, w)

@njit(parallel=True, cache=True)
def scout(xs, ys, zs, k, planes, sites, zm, inset, ax, span):
    out = np.empty((xs.size, ys.size, zs.size), np.float32)
    for i in prange(xs.size):
        for j in range(ys.size):
            for l in range(zs.size): out[i, j, l] = solid(xs[i], ys[j], zs[l], k, planes, sites, zm, inset, ax, span)
    return out

@njit(parallel=True, cache=True)
def carve(xs, ys, zs, rough, near, step, k, planes, sites, zm, inset, ax, span):
    """Fine distance near the surface only. The scouting pass says where that is."""
    out = np.empty((xs.size, ys.size, zs.size), np.float32)
    for i in prange(xs.size):
        for j in range(ys.size):
            for l in range(zs.size):
                a, b, c = i // step, j // step, l // step
                out[i, j, l] = solid(xs[i], ys[j], zs[l], k, planes, sites, zm, inset, ax, span) if near[a, b, c] else rough[a, b, c]
    return out

@njit(parallel=True, cache=True)
def paint(p, k, planes, sites, zm, ax):
    """Per vertex: inner wall amount, crack, strata coordinate."""
    out = np.empty((p.shape[0], 3), np.float32)
    for i in prange(p.shape[0]):
        x, y, z = p[i]
        o, c = crust(x, y, z, planes)
        w = wall(x, y, z, k, sites, zm)
        out[i, 0] = 1 - ss(5, 13, abs(w)) if o < -2.5 else 0.
        if o >= -2.5: out[i, 0] = 0.
        out[i, 1] = c; out[i, 2] = strata_at(x, y, z, ax)
    return out

def layout():
    r = np.random.default_rng(SEED)
    # Hull: many planes, the upper ones nearly level so that the top is a broken plateau.
    planes = []
    def add(n, squeeze):
        n = np.asarray(n, float); n /= np.linalg.norm(n)
        az = TOP if n[2] > 0 else LOW
        planes.append([*n, squeeze * np.sqrt((AX * n[0]) ** 2 + (AY * n[1]) ** 2 + (az * n[2]) ** 2)])
    for _ in range(5): add([r.normal(0, .23), r.normal(0, .19), 1], r.uniform(.86, 1.0))
    for i in range(15):
        a = (i + r.uniform(-.35, .35)) / 15 * 2 * np.pi
        add([np.cos(a), np.sin(a), r.uniform(-.25, .5)], r.uniform(.84, 1.0))
    for i in range(12):
        a = (i + r.uniform(-.4, .4)) / 12 * 2 * np.pi
        add([np.cos(a) * r.uniform(.5, 1), np.sin(a) * r.uniform(.5, 1), -r.uniform(.55, 1.3)], r.uniform(.80, .97))
    # Chunk centres: spread out, and none on the main fault, so it opens as one clean canyon.
    fault = np.array([-.50, .866]); sites = []
    while len(sites) < 15:
        for _ in range(4000):
            c = np.array([r.uniform(-AX, AX) * .84, r.uniform(-AY, AY) * .88])
            if (c[0] / AX) ** 2 + (c[1] / AY) ** 2 > .74 or abs(c @ fault - 25) < 62: continue
            if all(np.hypot(*(c - s[:2])) > 168 - len(sites) * 1.0 for s in sites): sites.append([*c, r.uniform(-90, 40)]); break
        else: break
        if len(sites) >= 15: break
    return np.array(planes), np.array(sites)

def clean(v, f, n, keep=.02):
    """Drop crumbs that float free of the main piece."""
    g = sparse.coo_matrix((np.ones(len(f) * 2, np.int8), (np.r_[f[:, 0], f[:, 1]], np.r_[f[:, 1], f[:, 2]])), shape=(len(v),) * 2)
    _, lab = connected_components(g, directed=False)
    size = np.bincount(lab); good = size[lab] >= max(size.max() * keep, 500)
    index = np.cumsum(good) - 1
    f = f[good[f].all(1)]
    return v[good], index[f], n[good]

def wind(v, f, n):
    """Unreal is left handed: the front of a triangle is where cross(c-a, b-a) points."""
    a, b, c = v[f[:4000, 0]], v[f[:4000, 1]], v[f[:4000, 2]]
    s = np.einsum("ij,ij->i", np.cross(c - a, b - a), n[f[:4000, 0]]).sum()
    return f if s > 0 else f[:, ::-1]

def save_mesh(name, v, n, uv, color, f, mat):
    with open(OUT / f"{name}.mesh", "wb") as o:
        np.array([len(v), len(f)], np.int32).tofile(o)
        v.astype("<f4").tofile(o); n.astype("<f4").tofile(o); uv.astype("<f4").tofile(o)
        (np.clip(color, 0, 1) * 255 + .5).astype(np.uint8).tofile(o); f.astype("<u4").tofile(o); mat.astype(np.uint8).tofile(o)
    print(f"  {name}: {len(v):,} vertices, {len(f):,} triangles", flush=True)

def openness(vol, lo, h, v, n):
    """How open the rock is around each vertex, and how sharp an edge it sits on, both read from the distance field."""
    def at(q): return ndimage.map_coordinates(vol, ((q - lo) / h).T, order=1, mode="nearest")
    occ = np.zeros(len(v), np.float32)
    for r, w in ((4, .22), (9, .28), (20, .28), (40, .22)):
        occ += w * np.clip(1 - np.clip(at(v + n * r), 0, None) / r, 0, 1)
    edge = np.clip(at(v - n * 6) / 6 + 1, 0, 1) * .6 + np.clip(at(v - n * 14) / 14 + 1, 0, 1) * .4
    return np.clip(1 - occ, 0, 1), np.clip(edge * 1.8, 0, 1)

def chunk(k):
    voxel = 2.4 if DRAFT else 1.3
    numba.set_num_threads(4)
    planes, sites = layout()
    kind, inset, light = strata_table()
    t = time.time()
    g = np.arange(-600, 601, 12.)
    c = coarse(g, g, g, k, planes, sites, ZMETRIC)
    w = np.argwhere(c < 40)
    lo, hi = g[w.min(0)] - 6, g[w.max(0)] + 6
    axes = [np.arange(a, b, voxel) for a, b in zip(lo, hi)]
    step = max(2, round(7.8 / voxel))
    rest = (k, planes, sites, ZMETRIC, inset, AXIS, SPAN)
    rough = scout(*[np.arange(int(np.ceil(len(a) / step))) * step * voxel + a[0] + voxel * step * .5 for a in axes], *rest)
    near = (ndimage.minimum_filter(rough, 3) < 11) & (ndimage.maximum_filter(rough, 3) > -11)
    vol = carve(*axes, rough, near, step, *rest)
    # Slivers thinner than a hand would hang in the water like paper. Sharp ridges may stand out a little, sheets may not.
    r = max(3, round(4.5 / voxel)) * 2 + 1
    vol = np.maximum(vol, ndimage.minimum_filter(ndimage.maximum_filter(vol, r), r) - 2.2)
    v, f, n, _ = marching_cubes(vol, 0.)
    n = -n if np.einsum("ij,ij->i", n[:2000], v[:2000] - v.mean(0)).sum() < 0 else n
    v, f, n = clean(v, f, n)
    v = v * voxel + lo
    occ, edge = openness(vol, lo, voxel, v, n)
    extra = paint(v, k, planes, sites, ZMETRIC, AXIS)
    f = wind(v, f, n)
    inner = extra[:, 0]
    mat = (inner[f].mean(1) > .5).astype(np.uint8)
    color = np.stack([inner, occ, extra[:, 1], edge], 1)
    uv = np.stack([extra[:, 2] / SPAN * .5 + .5, np.full(len(v), (k + .5) / len(sites))], 1)
    centre = v.mean(0)
    save_mesh(f"Chunk{k:02d}", v - centre, n, uv, color, f, mat)
    # Places on the walls where grit and ash can tear loose.
    r = np.random.default_rng(1000 + k); cand = np.flatnonzero((inner > .9) & (occ > .25))
    pick = r.choice(cand, 2048, replace=len(cand) < 2048)
    beds = kind[np.clip(((extra[pick, 2] / SPAN * .5 + .5) * len(kind)).astype(int), 0, len(kind) - 1)]
    print(f"    {time.time() - t:.0f} s, {vol.shape}", flush=True)
    return (np.concatenate([v[pick] - centre, beds[:, None], n[pick], np.full((2048, 1), k)], 1),
        dict(centre=centre.tolist(), site=sites[k].tolist(), radius=float(np.linalg.norm(v - centre, axis=1).max())))

def monolith():
    # Seven chunks at a time: extracting the surface runs on one core each.
    kind, inset, light = strata_table()
    with ProcessPoolExecutor(7) as pool: points, meta = zip(*pool.map(chunk, range(len(layout()[1]))))
    np.concatenate(points).astype("<f4").tofile(OUT / "Emitters.bin")
    (OUT / "Chunks.json").write_text(json.dumps(meta))
    # Strata table: R amber, G copper, B teal, A brightness.
    lut = np.zeros((4, 2048, 4), np.float32)
    for c in (1, 2, 3): lut[..., c - 1] = ndimage.gaussian_filter1d((kind == c).astype(np.float32), .8)
    lut[..., 3] = light / 1.5
    png16("T_StrataTable", lut)

def shards(count=8):
    for k in range(count):
        r = np.random.default_rng(300 + k)
        n = r.normal(size=(15, 3)); n /= np.linalg.norm(n, axis=1)[:, None]
        axes = np.array([1, r.uniform(.6, .95), r.uniform(.45, .8)]) * 82
        planes = np.c_[n, r.uniform(.72, 1, 15) * np.sqrt(((axes * n) ** 2).sum(1))]
        voxel = 1.5; g = np.arange(-125, 125, voxel)
        vol = shard(g, planes, k * 1000.)
        v, f, nn, _ = marching_cubes(vol, 0.)
        nn = -nn if np.einsum("ij,ij->i", nn[:2000], v[:2000] - v.mean(0)).sum() < 0 else nn
        v, f, nn = clean(v, f, nn); v = v * voxel + g[0]
        occ, edge = openness(vol, np.full(3, g[0]), voxel, v, nn)
        # Some shards keep one colored face from the wall they broke off.
        face = n[0]; inner = (nn @ face > .72).astype(np.float32) * (v @ face > .45 * planes[0, 3]) * (k % 2)
        f = wind(v, f, nn)
        color = np.stack([inner, occ, 0 * occ, edge], 1)
        # A shard spans a few beds, whatever its size.
        uv = np.stack([np.clip(.50 - .03 * k + (v @ np.array([.3, .2, .93])) / 900, 0, 1), 0 * occ], 1)
        save_mesh(f"Shard{k:02d}", v, nn, uv, color, f, (inner[f].mean(1) > .5).astype(np.uint8))

@njit(parallel=True, cache=True)
def shard(g, planes, off):
    n = g.size; out = np.empty((n, n, n), np.float32)
    for i in prange(n):
        for j in range(n):
            for l in range(n):
                x, y, z = g[i], g[j], g[l]
                d = hull(x, y, z, planes)
                if d > 18 or d < -22: out[i, j, l] = d; continue
                o, t, _ = chisel(x + off, y, z, 50., .13, 601, 4.); d += 3 * o + t
                o, t, _ = chisel(x + off, y, z, 17., .14, 631, 2.); d += .7 * o + t
                out[i, j, l] = d + .8 * fbm((x + off) / 9, y / 9, z / 9, 661, 2)
    return out

# ---------------------------------------------------------------- the bedrock

WIDE, TALL = 2880.0, 1710.0     # y and z of the slab as the camera sees it: u to the right, v down
LEVEL = -20.0                   # where the surface of a full channel lies

def channel():
    """Centre lines, in parts of the visible 2400 x 1350 picture, and half widths in cm."""
    main = np.array([[-.22, .37, 66], [-.10, .40, 66], [.02, .43, 74], [.10, .47, 66], [.19, .52, 74], [.26, .62, 88], [.33, .70, 104], [.42, .66, 86], [.49, .55, 62], [.56, .46, 78],
                     [.65, .42, 84], [.74, .45, 78], [.81, .54, 72], [.89, .63, 74], [.98, .70, 84], [1.10, .76, 90], [1.24, .80, 90]])
    limb = np.array([[.70, .43, 58], [.725, .33, 56], [.75, .25, 60], [.775, .16, 62], [.81, .08, 48], [.85, -.02, 44], [.89, -.14, 44], [.93, -.26, 44]])
    def curve(p):
        from scipy.interpolate import CubicSpline
        t = np.r_[0, np.cumsum(np.hypot(np.diff(p[:, 0]) * 2400, np.diff(p[:, 1]) * 1350))]
        q = CubicSpline(t, p)(np.linspace(0, t[-1], 260))
        return np.c_[(q[:, 0] - .5) * 2400, (q[:, 1] - .5) * 1350, q[:, 2] * 1.28, np.linspace(0, t[-1], 260)]
    m, l = curve(main), curve(limb)
    join = np.argmin(np.hypot(m[:, 0] - l[0, 0], m[:, 1] - l[0, 1]))
    l[:, 3] += m[join, 3]
    return m, l

@njit(cache=True)
def near(u, v, line):
    best, along = 1e9, 0.
    for i in range(line.shape[0] - 1):
        ax, ay = line[i, 0], line[i, 1]; bx, by = line[i + 1, 0] - ax, line[i + 1, 1] - ay
        t = ((u - ax) * bx + (v - ay) * by) / (bx * bx + by * by + 1e-9)
        t = 0. if t < 0 else 1. if t > 1 else t
        d = np.sqrt((u - ax - bx * t) ** 2 + (v - ay - by * t) ** 2) - (line[i, 2] * (1 - t) + line[i + 1, 2] * t)
        if d < best: best = d; along = line[i, 3] * (1 - t) + line[i + 1, 3] * t
    return best, along

@njit(cache=True)
def plates(u, v, scale, seed, width, steps):
    """2D plates. Returns level (-1..1), tilt in cm, edge distance, and cell centre. The drop between two plates is a short flight of ledges."""
    x, y = u / scale, v / scale
    ix, iy = int(np.floor(x)), int(np.floor(y)); best = 1e9; a0 = b0 = 0; bx = by = 0.
    for i in range(-1, 2):
        for j in range(-1, 2):
            a, b = ix + i, iy + j; cx, cy = a + .02 + .96 * r01(a, b, 0, seed), b + .02 + .96 * r01(a, b, 0, seed + 1)
            d = (cx - x) ** 2 + (cy - y) ** 2
            if d < best: best = d; a0, b0 = a, b; bx, by = cx, cy
    edge = 1e9; a1, b1 = a0, b0; nx, ny = bx, by
    for i in range(-2, 3):
        for j in range(-2, 3):
            if i == 0 and j == 0: continue
            a, b = a0 + i, b0 + j; cx, cy = a + .02 + .96 * r01(a, b, 0, seed), b + .02 + .96 * r01(a, b, 0, seed + 1)
            vx, vy = cx - bx, cy - by; l = np.sqrt(vx * vx + vy * vy) + 1e-9
            d = ((bx + cx) * .5 - x) * vx / l + ((by + cy) * .5 - y) * vy / l
            if d < edge: edge = d; a1, b1 = a, b; nx, ny = cx, cy
    edge *= scale
    w = .5 + .5 * min(1., edge / width)
    # Ledges: a staircase with worn treads instead of one slope.
    s = min(steps * .999, max(0., w * steps + .45 * vnoise(u / 21, v / 21, 0, seed + 11) + .25 * vnoise(u / 8, v / 8, 0, seed + 12))); f = s - np.floor(s); w = (np.floor(s) + ss(.0, .38, f)) / steps
    t1 = ((x - bx) * (r01(a0, b0, 0, seed + 4) - .5) + (y - by) * (r01(a0, b0, 0, seed + 5) - .5)) * 2 * scale
    t2 = ((x - nx) * (r01(a1, b1, 0, seed + 4) - .5) + (y - ny) * (r01(a1, b1, 0, seed + 5) - .5)) * 2 * scale
    big1 = fbm(bx * scale / 520, by * scale / 520, 1.5, seed + 9, 2) * 1.5 + (r01(a0, b0, 0, seed + 3) - .5) * .9
    big2 = fbm(nx * scale / 520, ny * scale / 520, 1.5, seed + 9, 2) * 1.5 + (r01(a1, b1, 0, seed + 3) - .5) * .9
    return big1 * w + big2 * (1 - w), t1 * w + t2 * (1 - w), edge

@njit(parallel=True, cache=True)
def bedrock(us, vs, main, limb, level):
    h = np.empty((vs.size, us.size), np.float32); crack = np.empty_like(h); along = np.empty_like(h); bank = np.empty_like(h)
    for j in prange(vs.size):
        for i in range(us.size):
            u, v = us[i], vs[j]
            wu = u + 16 * vnoise(u / 70, v / 70, 0, 711) + 6 * vnoise(u / 22, v / 22, 0, 712); wv = v + 16 * vnoise(u / 70, v / 70, 0, 713) + 6 * vnoise(u / 22, v / 22, 0, 714)
            wu, wv = wu * .857 - wv * .515, wu * .515 + wv * .857      # off the picture's axes
            a, ta, ea = plates(wu, wv, 350., 721, 30., 3)
            b, tb, eb = plates(wu + 40, wv, 150., 741, 15., 2)
            c, tc, ec = plates(u + 7 * vnoise(u / 20, v / 20, 0, 715), v + 7 * vnoise(u / 20, v / 20, 0, 716), 56., 761, 6., 1)
            d, td, ed = plates(u + 3 * vnoise(u / 8, v / 8, 0, 717), v, 19., 781, 3.5, 1)
            # Broken ground gathers in patches. Between them the plates are whole.
            broken = ss(-.15, .5, vnoise(u / 190, v / 190, 0, 792)); chips = ss(.0, .6, vnoise(u / 110, v / 110, 0, 793))
            y = 74 * a + .12 * ta + (9 + 17 * broken) * b + .17 * tb + (.5 + 3.0 * broken) * c + .10 * tc + (.1 + .9 * chips) * d + (.03 + .14 * chips) * td + 3.2 * fbm(u / 60, v / 60, 0, 791, 4)
            # The channel is cut along whole plates, so its banks are broken edges and not a smooth line.
            m, sm = near(u, v, main); l, sl = near(u, v, limb)
            k, sk = (m, sm) if m < l else (l, sl)
            cut = 1.0 * k - 14 + 46 * vnoise(u / 150, v / 150, 0, 801) + 20 * vnoise(u / 52, v / 52, 0, 802) + 24 * b + 15 * c + 3 * d + 9 * vnoise(u / 19, v / 19, 0, 803)
            shore = level - 34 + 34 * ss(-34, 2, cut) + 7 * ss(1, 6, cut) + 20 * ss(16, 23, cut + 6 * c) + 26 * ss(38, 47, cut + 14 * b) + 90 * ss(66, 88, cut + 16 * b)
            y = y + 22
            if y < level + 6: y = level + 6 + .25 * (y - level - 6)      # nowhere else dips under the surface
            if shore < y: y = shore + (.5 * ((.5 + 3.0 * broken) * c + d) if cut > -8 else 0)
            # Cracks between plates that sit level with each other. Each one starts and dies out.
            q = ss(.08, .38, vnoise(u / 230, v / 230, 0, 811)) * (1 - ss(1.4, 4.6, ea))
            q = max(q, ss(.2, .5, vnoise(u / 150, v / 150, 0, 812)) * (1 - ss(.7, 3.0, eb)) * .8)
            q = max(q, ss(.44, .72, vnoise(u / 90, v / 90, 0, 813)) * (1 - ss(.35, 1.6, ec)) * .3)
            if cut < 0: q = 0.
            y -= 13 * q
            # Loose stones, mostly at the foot of ledges.
            for scale, prob, seed in ((26., .20, 821), (13., .32, 831), (7., .34, 841)):
                x0, y0 = int(np.floor(u / scale)), int(np.floor(v / scale))
                for e in range(-1, 2):
                    for g in range(-1, 2):
                        p, r = x0 + e, y0 + g
                        if r01(p, r, 0, seed) > prob * ss(-.1, .45, vnoise(p * scale / 150, r * scale / 150, 0, seed + 7)): continue
                        cu, cv = (p + .2 + .6 * r01(p, r, 0, seed + 1)) * scale, (r + .2 + .6 * r01(p, r, 0, seed + 2)) * scale
                        rad = scale * (.18 + .24 * r01(p, r, 0, seed + 3)); du, dv = u - cu, v - cv
                        if du * du + dv * dv > rad * rad * 1.7 or cut < 14: continue
                        # A cut stone: the lowest of a few tilted planes.
                        top = rad * .8
                        for s in range(7):
                            an = (s + r01(p, r, s, seed + 4)) / 7 * 6.2832; sl2 = .5 + 1.7 * r01(p, r, s, seed + 5)
                            q2 = rad * sl2 * .9 - (du * np.cos(an) + dv * np.sin(an)) * sl2
                            if q2 < top: top = q2
                        if top > 0: y += top; q *= .2
            h[j, i] = y; crack[j, i] = q; along[j, i] = sk; bank[j, i] = cut
    return h, crack, along, bank

@njit(parallel=True, cache=True)
def shadow(h, l, step):
    """Cast shadows, for the preview only."""
    out = np.ones(h.shape, np.float32); f = np.hypot(l[0], l[1])
    for j in prange(h.shape[0]):
        for i in range(h.shape[1]):
            for q in range(1, 110):
                a, b = int(i + l[0] / f * q), int(j + l[1] / f * q)
                if a < 0 or b < 0 or a >= h.shape[1] or b >= h.shape[0]: break
                if h[b, a] > h[j, i] + q * step * l[2] / f + 1: out[j, i] = 0; break
    return out

def relief():
    step = 1.5 if DRAFT else .75
    main, limb = channel()
    us, vs = np.arange(-WIDE / 2, WIDE / 2 + step, step), np.arange(-TALL / 2, TALL / 2 + step, step)
    t = time.time(); h, crack, along, bank = bedrock(us, vs, main, limb, LEVEL)
    print(f"  bedrock {h.shape} in {time.time() - t:.0f} s, height {np.percentile(h, [1, 50, 99])}", flush=True)
    gv, gu = np.gradient(h, step)
    n = np.stack([-gu, -gv, np.ones_like(h)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
    occ = np.zeros_like(h)
    for r, w in ((3, .25), (9, .3), (26, .25), (60, .2)):
        occ += w * np.clip((ndimage.gaussian_filter(h, r / step) - h) / (r * .55), 0, 1)
    edge = np.clip((h - ndimage.gaussian_filter(h, 4 / step)) / 3.0, 0, 1)
    color = np.stack([ndimage.gaussian_filter((bank < 6).astype(np.float32), 2 / step), 1 - occ, np.clip(crack, 0, 1), edge], -1)
    uu, vv = np.meshgrid(us, vs)
    # Tiles, so that no single mesh is too large to build. The slab lies in x-y with z towards the viewer: x = u, y = v.
    NX, NY = 4, 3
    cx, cy = np.linspace(0, len(us) - 1, NX + 1).astype(int), np.linspace(0, len(vs) - 1, NY + 1).astype(int)
    for a in range(NX):
        for b in range(NY):
            s = np.s_[cy[b]:cy[b + 1] + 1, cx[a]:cx[a + 1] + 1]
            v = np.stack([uu[s], vv[s], h[s]], -1).reshape(-1, 3); q = np.arange(len(v)).reshape(uu[s].shape)
            p00, p01, p10, p11 = q[:-1, :-1].ravel(), q[:-1, 1:].ravel(), q[1:, :-1].ravel(), q[1:, 1:].ravel()
            f = np.concatenate([np.stack([p00, p01, p11], 1), np.stack([p00, p11, p10], 1)])
            f = wind(v, f, n[s].reshape(-1, 3))
            save_mesh(f"Slab{a}{b}", v, n[s].reshape(-1, 3), np.stack([uu[s] / WIDE + .5, vv[s] / TALL + .5], -1).reshape(-1, 2), color[s].reshape(-1, 4), f, np.zeros(len(f), np.uint8))
    gu, gv = np.meshgrid(np.linspace(-WIDE / 2, WIDE / 2, 97), np.linspace(-TALL / 2, TALL / 2, 58)); q = np.arange(gu.size).reshape(gu.shape); flat = np.tile([0., 0., 1.], (gu.size, 1))
    f = np.concatenate([np.stack([q[:-1, :-1].ravel(), q[:-1, 1:].ravel(), q[1:, 1:].ravel()], 1), np.stack([q[:-1, :-1].ravel(), q[1:, 1:].ravel(), q[1:, :-1].ravel()], 1)])
    v = np.stack([gu, gv, np.full_like(gu, LEVEL)], -1).reshape(-1, 3)
    save_mesh("Melt", v, flat, np.stack([gu / WIDE + .5, gv / TALL + .5], -1).reshape(-1, 2), np.ones((gu.size, 4)), wind(v, f, flat), np.zeros(len(f), np.uint8))
    # The flow: stream function between the banks, distance along the channel, distance from the bank.
    W, H = 1440, 855
    small = lambda a: cv2.resize(a.astype(np.float32), (W, H), interpolation=cv2.INTER_AREA)
    hs, al = small(h), small(along)
    wet = ndimage.binary_opening(hs < LEVEL - 1, iterations=2)
    lab, _ = ndimage.label(wet); wet = lab == np.bincount(lab[lab > 0]).argmax()
    dry, m = ndimage.label(~wet)
    value = np.full(m + 1, np.nan)
    for name, (px, py), val in (("above", (W // 3, 2), 1.), ("right", (W - 3, H // 4), .42), ("below", (W // 2, H - 3), 0.)): value[dry[py, px]] = val; print("   ", name, dry[py, px], val)
    fixed = np.where(wet, np.nan, value[dry]); free = np.isnan(fixed); ids = np.cumsum(free).reshape(H, W) - 1
    count = int(free.sum()); rows, cols, vals, rhs, diag = [], [], [], np.zeros(count), np.zeros(count)
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
        y, x = np.nonzero(free); yy, xx = y + dy, x + dx; ok = (yy >= 0) & (yy < H) & (xx >= 0) & (xx < W)
        y, x, yy, xx = y[ok], x[ok], yy[ok], xx[ok]; me = ids[y, x]; np.add.at(diag, me, 1); fr = free[yy, xx]
        rows.append(me[fr]); cols.append(ids[yy, xx][fr]); vals.append(-np.ones(fr.sum())); np.add.at(rhs, me[~fr], fixed[yy, xx][~fr])
    A = sparse.csr_matrix((np.concatenate([*vals, diag]), (np.concatenate([*rows, np.arange(count)]), np.concatenate([*cols, np.arange(count)]))))
    psi = fixed.copy(); psi[free] = spsolve(A.tocsc(), rhs)
    dist = ndimage.distance_transform_edt(wet) * WIDE / W
    al = ndimage.gaussian_filter(np.where(wet, al, 0), 6) / np.maximum(ndimage.gaussian_filter(wet.astype(np.float32), 6), 1e-3)
    al = np.where(ndimage.binary_dilation(wet, iterations=8), al, 0) / main[-1, 3]
    flow = np.stack([psi, np.clip(al, 0, 2), dist / 100, hs / 100], -1).astype(np.float32)
    flow.tofile(OUT / "Flow.bin")
    print("  channel covers", wet.mean(), "widest", dist.max(), "psi", np.nanmin(psi), np.nanmax(psi))
    cv2.imwrite(str(OUT / "check_flow.png"), (np.clip(np.stack([psi, al, dist / 100], -1), 0, 1) * 255).astype(np.uint8))
    light = np.array([-.55, -.62, .50]); light /= np.linalg.norm(light)
    lit = np.clip(n @ light, 0, 1) * shadow(h, light, step) + .12
    k = 1 if DRAFT else 2
    cv2.imwrite(str(OUT / "check_relief.png"), (np.where(h < LEVEL, .35, lit) * (1 - occ) * 210)[::k, ::k].clip(0, 255).astype(np.uint8))

# ---------------------------------------------------------------- textures

@njit(parallel=True, cache=True)
def tile_cells(N, cells, seed, width, sy):
    """Tileable plates: level, tilt and edge distance (in cells). sy stretches the cells sideways."""
    out = np.empty((N, N, 3), np.float32); cy = max(2, int(cells * sy))
    for j in prange(N):
        for i in range(N):
            x, y = i / N * cells, j / N * cy; ix, iy = int(x), int(y); b1 = 1e9; a0 = c0 = 0; bx = by = 0.
            for p in range(-1, 2):
                for q in range(-1, 2):
                    a, c = ix + p, iy + q; ha, hc = a % cells, c % cy; X, Y = a + r01(ha, hc, 0, seed), c + r01(ha, hc, 0, seed + 1)
                    d = (X - x) ** 2 + (Y - y) ** 2
                    if d < b1: b1 = d; a0, c0 = a, c; bx, by = X, Y
            e = 1e9; a1, c1 = a0, c0; nx, ny = bx, by
            for p in range(-2, 3):
                for q in range(-2, 3):
                    if p == 0 and q == 0: continue
                    a, c = a0 + p, c0 + q; ha, hc = a % cells, c % cy; X, Y = a + r01(ha, hc, 0, seed), c + r01(ha, hc, 0, seed + 1)
                    vx, vy = X - bx, Y - by; l = np.sqrt(vx * vx + vy * vy) + 1e-9
                    d = ((bx + X) * .5 - x) * vx / l + ((by + Y) * .5 - y) * vy / l
                    if d < e: e = d; a1, c1 = a, c; nx, ny = X, Y
            g0, k0, g1, k1 = a0 % cells, c0 % cy, a1 % cells, c1 % cy; w = .5 + .5 * ss(0, width, e)
            out[j, i, 0] = r01(g0, k0, 0, seed + 3) * w + r01(g1, k1, 0, seed + 3) * (1 - w)
            t0 = (x - bx) * (r01(g0, k0, 0, seed + 4) - .5) + (y - by) * (r01(g0, k0, 0, seed + 5) - .5)
            t1 = (x - nx) * (r01(g1, k1, 0, seed + 4) - .5) + (y - ny) * (r01(g1, k1, 0, seed + 5) - .5)
            out[j, i, 1] = t0 * w + t1 * (1 - w); out[j, i, 2] = e
    return out

def tile_noise(N, power, seed, stretch=1.):
    r = np.random.default_rng(seed); fy, fx = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.rfftfreq(N) * N, indexing="ij")
    k = np.hypot(fx * stretch, fy); k[0, 0] = 1
    s = np.fft.irfft2(np.fft.rfft2(r.standard_normal((N, N))) * np.where(k < 3, 0, k ** -power), s=(N, N))
    return (s / s.std()).astype(np.float32)

def png16(name, a):
    a = (np.clip(a, 0, 1) * 65535 + .5).astype(np.uint16)
    cv2.imwrite(str(OUT / f"{name}.png"), a[..., [2, 1, 0] + ([3] if a.shape[-1] == 4 else [])], [cv2.IMWRITE_PNG_COMPRESSION, 1])

def pack(name, height, size, crack, rough, depth):
    """height in cm over a tile of `size` cm."""
    N = height.shape[0]; px = size / N
    gy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) / (2 * px); gx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2 * px)
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
    blur = lambda s: ndimage.gaussian_filter(height, s / px, mode="wrap")
    ao = 1 - np.clip((blur(1.2) - height) / .9, 0, 1) * .45 - np.clip((blur(5) - height) / 2.8, 0, 1) * .55
    png16(f"{name}Normal", n * .5 + .5)
    png16(f"{name}Mask", np.stack([np.clip(height / depth * .5 + .5, 0, 1), rough, np.clip(ao, 0, 1), np.clip(crack, 0, 1)], -1))
    light = np.array([-.6, -.5, .62]); light /= np.linalg.norm(light)
    cv2.imwrite(str(OUT / f"check_{name}.png"), (np.clip(n @ light, 0, 1) * np.clip(ao, 0, 1) * 220).astype(np.uint8)[:1400, :1400])

def textures(N=4096):
    size = 240.
    n1, n2, fine = tile_noise(N, 1.7, 5), tile_noise(N, 1.35, 6), tile_noise(N, .75, 7)
    h = np.zeros((N, N), np.float32); crack = np.zeros_like(h)
    warp = tile_noise(N, 2.1, 8), tile_noise(N, 2.1, 9)
    yy, xx = np.meshgrid(np.arange(N, dtype=np.float32), np.arange(N, dtype=np.float32), indexing="ij")
    def bend(a, px): return cv2.remap(a, (xx + warp[0] * px) % (N - 1), (yy + warp[1] * px) % (N - 1), cv2.INTER_LINEAR, borderMode=cv2.BORDER_WRAP)
    for cells, amp, tilt, seed, wide, px in ((7, 1.5, 3.0, 11, .05, 26), (17, .62, 1.5, 21, .08, 14), (43, .24, .62, 31, .10, 6), (110, .085, .24, 41, .14, 2)):
        c = bend(tile_cells(N, cells, seed, wide, 1.), px); h += amp * c[..., 0] + tilt * c[..., 1]
        if cells < 43: crack = np.maximum(crack, (1 - np.clip(c[..., 2] / (.022 * cells / 7), 0, 1)) * np.clip(n1 * (1.0 if cells == 7 else .8) + (.1 if cells == 7 else -.5), 0, 1))
    # Gas bubbles that froze open.
    pits = np.zeros_like(h)
    for cells, prob, seed in ((52, .20, 51), (120, .22, 61)):
        c = tile_cells(N, cells, seed, .01, 1.); i = np.clip(c[..., 2], 0, 1)
        pits += np.where(c[..., 0] < prob, np.clip((i - .16) / .3, 0, 1) ** .6, 0) * (size / cells) * .16 * np.clip(n2 * .9 + .1, 0, 1)
    h += .16 * n1 + .075 * n2 + .030 * fine - pits - crack * 1.5
    pack("T_Basalt", h - h.mean(), size, crack, np.clip(.90 + .025 * n2 + .02 * fine - .03 * (pits > .1), .80, 1), 3.)
    # The broken wall: thin beds, blocky chips, crystals.
    beds = tile_noise(N, 1.5, 71, 14.); lam = tile_noise(N, .9, 72, 30.); r = np.random.default_rng(3)
    h = np.zeros((N, N), np.float32); crack = np.zeros_like(h)
    for cells, amp, tilt, seed, sy, px in ((9, .9, 1.8, 81, 2.6, 14), (24, .45, .9, 91, 2.2, 8), (64, .18, .36, 95, 1.8, 3)):
        c = bend(tile_cells(N, cells, seed, .08, sy), px); h += amp * c[..., 0] + tilt * c[..., 1]
        if cells < 60: crack = np.maximum(crack, (1 - np.clip(c[..., 2] / .035, 0, 1)) * np.clip(n1 * .8, 0, 1))
    h += .34 * bend(beds, 10) + .10 * bend(lam, 6) + .05 * n2 + .035 * fine - crack * .8
    grains = tile_cells(N, 420, 99, .02, 1.)
    pack("T_Strata", h - h.mean(), size, np.clip(grains[..., 0], 0, 1), np.clip(.5 + .16 * bend(beds, 10) + .08 * fine, 0, 1), 2.6)

def wisps(N=512):
    """Sixteen thin curls of ash: a small cloud carried through a swirling field until it draws out into threads."""
    sheet = np.zeros((N * 4, N * 4), np.float32); yy, xx = np.meshgrid(np.arange(N, dtype=np.float32), np.arange(N, dtype=np.float32), indexing="ij")
    for t in range(16):
        r = np.random.default_rng(700 + t); d = np.zeros((N, N), np.float32)
        for _ in range(5):
            a = r.uniform(0, 6.28); c = N / 2 + np.array([np.cos(a), np.sin(a)]) * r.uniform(0, N * .17); q = r.uniform(.06, .13) * N
            d += np.exp(-(((xx - c[0]) / q) ** 2 + ((yy - c[1]) / (q * r.uniform(.35, .8))) ** 2))
        p = sum(w * ndimage.zoom(ndimage.gaussian_filter(r.standard_normal((N // 4,) * 2), s / 4), 4, order=1) * s * s for s, w in ((56, 1.), (24, .75), (11, .5)))
        vy, vx = np.gradient(p.astype(np.float32)); vx, vy = vy, -vx; m = np.hypot(vx, vy); k = 2.2 / m.std()
        for i in range(30): d = cv2.GaussianBlur(cv2.remap(d, xx - vx * k, yy - vy * k, cv2.INTER_CUBIC, borderMode=cv2.BORDER_CONSTANT, borderValue=0).clip(0, None), (0, 0), .75)
        rad = np.hypot(xx - N / 2, yy - N / 2) / (N / 2); d *= np.clip((1 - rad) / .35, 0, 1) ** 1.5
        sheet[(t // 4) * N:(t // 4 + 1) * N, (t % 4) * N:(t % 4 + 1) * N] = (d / np.percentile(d, 99.7)).clip(0, 1) ** 1.15
    png16("T_Wisps", np.repeat(sheet[..., None], 4, -1))
    cv2.imwrite(str(OUT / "check_wisps.png"), cv2.resize(sheet, (1024, 1024), interpolation=cv2.INTER_AREA) * 255)
    # One-dimensional noise for the bands of the melt: ropes, broad color, fine color, streaks.
    r = np.random.default_rng(9); n = 4096; f = np.abs(np.fft.fftfreq(n) * n); out = []
    for lo, hi, p in ((40, 420, .55), (8, 90, .4), (90, 1300, .5), (20, 1600, .8)):
        a = np.fft.ifft(np.fft.fft(r.standard_normal(n)) * np.where((f > lo) & (f < hi), np.maximum(f, 1) ** -p, 0)).real; a = a / a.std()
        out.append(1 - np.abs(a) * .55 if lo == 40 else a * .2 + .5)
    png16("T_Bands", np.repeat(np.stack(out, -1)[None], 4, 0))

if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for name in [a for a in sys.argv[1:] if a[0] != "-"] or ["textures", "wisps", "shards", "relief", "monolith"]:
        t = time.time(); print(name, flush=True); globals()[name](); print(f"{name} took {time.time() - t:.0f} s", flush=True)

# /// script
# requires-python = ">=3.11,<3.13"
# dependencies = ["numpy", "scipy", "numba", "scikit-image", "pillow", "opencv-python-headless"]
# ///
"""Carves the sand rock of Oceanic Memory v3. Everything is computed here from one seed; nothing is downloaded.

    uv run Tools/sandstone_assets.py [textures] [wisps] [monolith] [relief]     (no name = all)
    uv run Tools/sandstone_assets.py look [yaw] [front A] [front B]            quick picture of the carved body

Writes raw meshes, a volume and 16-bit PNGs to Intermediate/OceanicV3. `LivingCurrent.cmd v3assets` runs this and then
the import commandlet, which turns them into Nanite meshes, textures and materials in Content/OceanicV3.
Units are Unreal centimetres: x into the picture, y right, z up.
"""
import sys, time
from pathlib import Path
import cv2
import numba
import numpy as np
from numba import njit, prange
from scipy import ndimage, sparse
from scipy.sparse.csgraph import connected_components
from skimage.measure import marching_cubes
from skimage.morphology import reconstruction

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

LOW, HIGH = np.array([-232., -300., -350.]), np.array([232., 300., 350.])   # the box all fields live in
VOX = 2.0                                                                   # cm, the volume the material reads
LEAN = np.array([.04, .24, 1.0])
CLEAVE = np.radians([214., 151., 92.])      # the three upright directions this rock likes to split along

def columns():
    """One body grown from tall prisms that share their cleavage. Each: planes n.p < d. Returned as [column, plane, 4]."""
    r = np.random.default_rng(SEED + 4)
    #  right  depth  half widths   top   low   how the top tilts (depth, right)
    spec = [(-52,   26, 108, 118,  292, -300, (-.30, .20)),
            (  6,  -44,  84,  96,  238, -320, (-.36, .28)),
            ( 56,   62,  98,  96,  266, -300, (-.22, .30)),
            (138,    0,  88, 108,  120, -290, (-.32, .12)),
            (170,   76,  66,  82,  176, -260, (-.16, .34)),
            (-140,  14,  74, 100,   84, -290, (-.42, -.12)),
            (-172, -48,  54,  70,  -34, -260, (-.36, -.22)),
            (-104, -100, 74,  66,   10, -320, (-.50, .04)),
            ( 66, -112,  92,  66,   44, -330, (-.60, .10)),
            (118, -132,  54,  44,  -84, -300, (-.55, .16)),
            (-30, 100,  120,  64,  180, -300, (.10, .10)),
            (-6,  -20, 120,  90,   40, -340, (0, 0))]
    out = np.full((len(spec), 16, 4), 0.); out[..., 3] = 1e4
    for k, (y, x, ry, rx, top, low, tilt) in enumerate(spec):
        c, n = np.array([x, y, 0.]), 0
        for a in CLEAVE:
            for s in (0, np.pi):
                b = a + s + np.radians(r.normal(0, 5)); q = np.array([np.cos(b), np.sin(b), r.normal(0, .045)]); q /= np.linalg.norm(q)
                q = q - LEAN / (LEAN @ LEAN) * (q @ LEAN) * .8
                out[k, n] = [*q, q @ c + np.hypot(rx * np.cos(b), ry * np.sin(b)) * r.uniform(.84, 1.0)]; n += 1
        q = np.array([tilt[0], tilt[1], 1.]); q /= np.linalg.norm(q); at = c + LEAN * top; out[k, n] = [*q, q @ at]; n += 1
        # A second, steeper cut takes one corner off the top.
        b = CLEAVE[r.integers(3)] + r.normal(0, .3); q = np.array([np.cos(b) * .8, np.sin(b) * .8, .75]); q /= np.linalg.norm(q)
        out[k, n] = [*q, q @ at + min(rx, ry) * r.uniform(.34, .55)]; n += 1
        for i in range(4):
            b = CLEAVE[0] + (i + r.uniform(-.2, .2)) * np.pi / 2; q = np.array([np.cos(b), np.sin(b), -r.uniform(.55, 1.0)]); q /= np.linalg.norm(q)
            out[k, n] = [*q, q @ (c + LEAN * low) + min(rx, ry) * r.uniform(.30, .58)]; n += 1
    # What hangs below is one mass: the same few cuts trim every column to a blunt keel.
    keel = []
    for i in range(9):
        b = np.radians(214) + (i + r.uniform(-.3, .3)) / 9 * 2 * np.pi; q = np.array([np.cos(b), np.sin(b), -r.uniform(.42, .95)]); q /= np.linalg.norm(q)
        keel.append([*q, q @ np.array([-10., 12., -330.]) + r.uniform(84, 132)])
    out = np.concatenate([out, np.repeat(np.array(keel)[None], len(spec), 0)], 1)
    return out

@njit(cache=True)
def crust(x, y, z, cols):
    """The outer surface. Returns the distance, how deep in a crack, and the column it belongs to."""
    q = 3.5 * vnoise(x / 60, y / 60, z / 60, 21) + 1.2 * vnoise(x / 17, y / 17, z / 17, 22)
    # Edges are chipped, not machined: the planes shift a little from place to place.
    o, t, e0 = chisel(x + 5 * vnoise(x / 30, y / 30, z / 44, 31), y + 5 * vnoise(x / 30, y / 30, z / 44, 32), z * .62, 92., .05, 101, 2.4)
    d, second, own = 1e9, 1e9, 0
    for k in range(cols.shape[0]):
        m = -1e9
        for i in range(cols.shape[1]):
            v = cols[k, i, 0] * (x + q) + cols[k, i, 1] * (y - q) + cols[k, i, 2] * (z + q) - cols[k, i, 3]
            if v > m: m = v
        m += 2.2 * o + t
        if m < d: second = d; d = m; own = k
        elif m < second: second = m
    a, b, e1 = chisel(x, y, z * .8, 41., .10, 131, 1.8)
    d += (1.7 * a + b) * ss(-.35, .35, vnoise(x / 85, y / 85, z / 85, 61))
    a, b, e2 = chisel(x + 2 * vnoise(x / 9, y / 9, z / 9, 33), y, z, 15., .15, 161, 1.2)
    d += (.55 * a + b) * ss(-.1, .5, vnoise(x / 60, y / 60, z / 60, 62))
    d += .55 * fbm(x / 13, y / 13, z / 13, 41, 3)
    # Closed seams: where two columns meet at the surface, and a few hairlines between plates.
    c = ss(.05, .5, vnoise(x / 120, y / 120, z / 160, 51)) * (1 - ss(.5, 2.4, e0)) * .8
    s = (1 - ss(.0, 3.2, second - d)) * ss(-.5, .2, vnoise(x / 90, y / 90, z / 90, 53))
    if s > c: c = s
    return d + 4.5 * c, c, own

@njit(cache=True)
def blocks(x, y, z, seed):
    """How the inside breaks: upright angular blocks in three sizes. About -1 to 1 times their size, in cm."""
    a, ta, _ = chisel(x, y, z * .55, 66., .10, seed, 3.)
    b, tb, _ = chisel(x + 4 * vnoise(x / 15, y / 15, z / 15, seed + 9), y, z * .7, 27., .14, seed + 20, 2.)
    c, tc, _ = chisel(x, y, z, 10., .16, seed + 40, 1.)
    return 15 * a + ta + 6.5 * b + tb + 1.9 * c + tc + 1.6 * fbm(x / 8, y / 8, z / 8, seed + 60, 2), a, b

@njit(cache=True)
def fronts(x, y, z):
    """When the erosion reaches a point, as centimetres of travel from the seam it starts in. Two seams, two histories."""
    n, a, b = blocks(x, y, z, 311)
    wob = 26 * vnoise(x / 130, y / 130, z / 130, 401) + 9 * vnoise(x / 40, y / 40, z / 40, 402)
    # First: from the upper right flank down the middle, wide above and closing to a crack below.
    t = (z + 320) / 640.
    yc = -66 + 172 * t + 26 * np.sin(z / 74. + .6) + 14 * np.sin(z / 31.) + .20 * x
    hw = -20 + 68 * ss(.12, .98, t) + 26 * ss(.62, .95, t)
    side = abs(y - yc) - hw
    back = x - (-70 + 235 * ss(.0, .75, t))
    w = side if side > back else back
    if side > 0 and back > 0: w = np.sqrt(side * side + back * back)
    # The flank beside it wears down in the open.
    dx, dy, dz = (x + 20) / 150, (y - 172) / 92, (z - 188) / 120
    f = (np.sqrt(dx * dx + dy * dy + dz * dz) - 1) * 84 + 22
    first = (w if w < f else f) + n + wob + 88
    # Second: the left shoulder and a slanting cut across the lower front.
    yc = -150 + 60 * np.sin((z - 40) / 120.) - .30 * z + .15 * x
    side = abs(y - yc) * .9 - (-26 + 74 * ss(-260, 260, z)); back = x - (-60 + 150 * ss(-200, 300, z))
    w = side if side > back else back
    if side > 0 and back > 0: w = np.sqrt(side * side + back * back)
    dx, dy, dz = (x + 30) / 140, (y + 60) / 110, (z - 300) / 90
    f = (np.sqrt(dx * dx + dy * dy + dz * dz) - 1) * 86 + 26
    second = (w if w < f else f) + n * .95 - wob * .8 + 92
    return max(0., first), max(0., second), a * .6 + b * .4

@njit(parallel=True, cache=True)
def field(xs, ys, zs, cols):
    out = np.empty((xs.size, ys.size, zs.size, 4), np.float32)
    for i in prange(xs.size):
        for j in range(ys.size):
            for l in range(zs.size):
                d, c, own = crust(xs[i], ys[j], zs[l], cols)
                a, b, s = fronts(xs[i], ys[j], zs[l]) if d < 14 else (0., 0., 0.)
                out[i, j, l, 0] = d; out[i, j, l, 1] = a; out[i, j, l, 2] = b; out[i, j, l, 3] = s
    return out

@njit(parallel=True, cache=True)
def skin(xs, ys, zs, near, rough, step, cols):
    """Fine distance near the surface only. The coarse volume says where that is."""
    out = np.empty((xs.size, ys.size, zs.size), np.float32)
    for i in prange(xs.size):
        for j in range(ys.size):
            for l in range(zs.size):
                a, b, c = min(int(i * step), near.shape[0] - 1), min(int(j * step), near.shape[1] - 1), min(int(l * step), near.shape[2] - 1)
                out[i, j, l] = crust(xs[i], ys[j], zs[l], cols)[0] if near[a, b, c] else rough[a, b, c]
    return out

@njit(parallel=True, cache=True)
def along(p, cols):
    out = np.empty((p.shape[0], 4), np.float32)
    for i in prange(p.shape[0]):
        _, c, own = crust(p[i, 0], p[i, 1], p[i, 2], cols); a, b, s = fronts(p[i, 0], p[i, 1], p[i, 2])
        out[i, 0] = c; out[i, 1] = own; out[i, 2] = a; out[i, 3] = b
    return out

def moored(arrive, solid):
    """Nothing may outlast the rock that holds it: a piece goes no later than its last bridge to the core that is still a hand wide."""
    small = ndimage.binary_dilation(solid[::2, ::2, ::2], iterations=2); a = arrive[::2, ::2, ::2]; early = a.min() - 1
    thin = np.where(small, ndimage.minimum_filter(np.where(small, a, 1e6), 7), early)
    seed = np.full_like(thin, early); core = np.unravel_index(np.where(ndimage.binary_erosion(small, iterations=8), thin, early).argmax(), a.shape); seed[core] = thin[core]
    held = np.minimum(a, ndimage.maximum_filter(reconstruction(seed, thin), 7)); lost = np.where(small, a - held, 0)
    print(f"  {(lost > 6)[small].mean() * 100:.1f}% of the body would have been left hanging")
    drop = ndimage.zoom(ndimage.maximum_filter(lost, 3), 2, order=1)[tuple(slice(0, n) for n in arrive.shape)]
    return arrive - np.where(drop > 5, drop - 5, 0)

def crumbs(v):
    """How far the material moves the front at each cell of the half-size grid: the same sum as SandGone in SandRock.ush, seen at the size of a cell."""
    m = cv2.imread(str(OUT / "T_SandMask.png"), cv2.IMREAD_UNCHANGED).astype(np.float32); m = m[..., ::-1] / (65535 if m.max() > 255 else 255)
    x, y, z = np.meshgrid(*[np.arange(a + VOX, b + VOX, 2 * VOX, dtype=np.float32)[:n] for a, b, n in zip(LOW, HIGH, v[::2, ::2, ::2, 0].shape)], indexing="ij")
    def read(a, b, tile, c):
        k = int(2 ** np.round(np.log2(len(m) * 2 * VOX / tile))); t = m[..., c].reshape(len(m) // k, k, -1, k).mean((1, 3)); n = len(t)
        return ndimage.map_coordinates(t, [(b.ravel() * n - .5) % n, (a.ravel() * n - .5) % n], order=1, mode="grid-wrap").reshape(a.shape)
    c = read(y / 150 + x * .0021, z / 150 + x * .0021, 150, 0) + read(x / 87 + y * .0033 + .4, z / 87 + y * .0033 + .4, 87, 0) - 1
    c += .75 * (read(z / 61 + y * .0047 + .7, x / 61 + y * .0047 + .7, 61, 0) + read(x / 44 + z * .0061 + .2, y / 44 + z * .0061 + .2, 44, 2) - 1)
    return 12 * c + 11 * (v[::2, ::2, ::2, 3] - .5) - .5

def moored_together(v, rounds=4, spare=4, step=20, last=341):
    """The same for the two fronts at once. For every pair of places they can have reached, a piece that has come loose is worn away by then."""
    solid = v[::2, ::2, ::2, 0] < 0; small = [v[::2, ::2, ::2, k].copy() for k in (1, 2)]; first = [s.copy() for s in small]; at = np.arange(0, last, step)
    # Tested on the rock as it is drawn, crumbling and all, because that is what can cut a bridge.
    worn = crumbs(v); small = [s - worn for s in small]; first = [s.copy() for s in small]
    print(f"  crumbling moves the front by {worn[solid].std():.1f} cm, at most {np.abs(worn[solid]).max():.1f}")
    for turn in range(rounds):
        loose = 0
        for a in at:
            for b in at[(np.abs(at - a) <= 180) & (at + a > 0)]:
                g = spare * min(1, max(a, b) / 80)
                left = solid & (small[0] > a - g) & (small[1] > b - g)
                part, n = ndimage.label(ndimage.binary_erosion(left))
                if n == 0: continue
                size = np.bincount(part.ravel()); size[0] = 0
                held = ndimage.binary_dilation(part == size.argmax(), iterations=3)
                part, n = ndimage.label(left & ~held)
                if n == 0: continue
                loose += (part > 0).sum()
                for i, w in enumerate(ndimage.find_objects(part)):
                    # It keeps its own order of going, only faster, and goes with the front that is nearer to taking it.
                    m = part[w] == i + 1; share = [max(x - g - 1, .5) / max(s[w][m].max(), .5) for x, s in zip((a, b), small)]
                    k = int(share[1] > share[0]); small[k][w][m] *= min(1, share[k])
        print(f"  round {turn}: {loose} loose cells over all pairs", flush=True)
    for k in (0, 1):
        drop = ndimage.zoom(first[k] - small[k], 2, order=1)[tuple(slice(0, n) for n in v.shape[:3])]
        v[..., k + 1] -= drop
    return v

def volume():
    t = time.time(); axes = [np.arange(a, b, VOX) + VOX / 2 for a, b in zip(LOW, HIGH)]
    v = field(*axes, columns())
    # Inside, the distance is measured again from the finished surface, so the beds follow the crust all the way down.
    deep = ndimage.distance_transform_edt(v[..., 0] < 0) * VOX
    v[..., 0] = np.where(v[..., 0] < -6, -np.maximum(deep - VOX * .5, 6), v[..., 0])
    for k in (1, 2): v[..., k] = moored(v[..., k], v[..., 0] < 0)
    v = moored_together(v)
    print(f"  volume {v.shape} in {time.time() - t:.0f} s, fronts end at {[float(v[..., k][v[..., 0] < 0].max()) for k in (1, 2)]}", flush=True)
    return v

def monolith():
    v = volume()
    # As Unreal stores a volume: x fastest, then y, then z.
    half = v.transpose(2, 1, 0, 3).astype(np.float16); half.tofile(OUT / "Body.vol"); print("  Body.vol", half.shape)
    voxel = 2.2 if DRAFT else 1.05
    cols = columns(); t = time.time()
    axes = [np.arange(a, b, voxel) for a, b in zip(LOW, HIGH)]
    near = ndimage.minimum_filter(np.abs(v[..., 0]), 3) < 7
    vol = skin(*axes, near, v[..., 0], voxel / VOX, cols)
    p, f, n, _ = marching_cubes(vol, 0.)
    n = -n if np.einsum("ij,ij->i", n[:4000], p[:4000] - p.mean(0)).sum() < 0 else n
    p, f, n = clean(p, f, n); p = p * voxel + LOW
    occ, edge = openness(vol, LOW, voxel, p, n); extra = along(p, cols); f = wind(p, f, n)
    for k in (1, 2): extra[:, 1 + k] = np.minimum(extra[:, 1 + k], ndimage.map_coordinates(v[..., k], ((p - LOW) / VOX - .5).T, order=1, mode="nearest"))
    color = np.stack([extra[:, 1] / 16., occ, extra[:, 0], edge], 1)
    save_mesh("Monolith", p, n, np.stack([p[:, 1], p[:, 2]], 1) / 240, color, f, np.zeros(len(f), np.uint8))
    print(f"  surface in {time.time() - t:.0f} s", flush=True)
    # Where matter can leave from, in the order the front gets there. First the rim on the crust, then the inner wall. For each history.
    r = np.random.default_rng(5); parts = []
    solid = np.argwhere(v[..., 0] < -4)
    for h in (1, 2):
        pick = r.choice(len(p), 65536, replace=False); e = np.c_[p[pick], extra[pick, 1 + h], n[pick], extra[pick, 4 - h]]
        parts.append(e[np.argsort(e[:, 3])])
        q = solid[r.choice(len(solid), 65536, replace=False)]; w = v[q[:, 0], q[:, 1], q[:, 2]]
        # Deep inside, the way out is up the slope of the front.
        g = np.stack([v[np.minimum(q[:, 0] + (a == 0), v.shape[0] - 1), np.minimum(q[:, 1] + (a == 1), v.shape[1] - 1), np.minimum(q[:, 2] + (a == 2), v.shape[2] - 1), h] - w[:, h] for a in range(3)], 1)
        g = -g / np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-4)
        e = np.c_[(q + .5) * VOX + LOW, w[:, h], g, -w[:, 0]]; parts.append(e[np.argsort(e[:, 3])])
    np.concatenate(parts).astype("<f4").tofile(OUT / "Emitters.bin")

@njit(cache=True)
def tri(v, x, y, z, c):
    x = min(max((x - LOW[0]) / VOX - .5, 0), v.shape[0] - 1.001); y = min(max((y - LOW[1]) / VOX - .5, 0), v.shape[1] - 1.001); z = min(max((z - LOW[2]) / VOX - .5, 0), v.shape[2] - 1.001)
    i, j, k = int(x), int(y), int(z); a, b, d = x - i, y - j, z - k; s = 0.
    for p in range(2):
        for q in range(2):
            for r in range(2): s += (a if p else 1 - a) * (b if q else 1 - b) * (d if r else 1 - d) * v[i + p, j + q, k + r, c]
    return s

@njit(cache=True)
def body(v, x, y, z, ea, eb):
    if x < LOW[0] or y < LOW[1] or z < LOW[2] or x > HIGH[0] or y > HIGH[1] or z > HIGH[2]: return 20., False
    d = tri(v, x, y, z, 0)
    if d > 12: return d, False
    w = max(ea - tri(v, x, y, z, 1), eb - tri(v, x, y, z, 2))
    return max(d, w), w > d

@njit(parallel=True, cache=True)
def render(v, W, H, yaw, ea, eb, eye, ahead, right, up, tan, light, cols3):
    img = np.zeros((H, W, 3), np.float32); cy, sy = np.cos(yaw), np.sin(yaw)
    def_ = 0
    for j in prange(H):
        for i in range(W):
            a, b = (2 * (i + .5) / W - 1) * tan, (1 - 2 * (j + .5) / H) * tan * H / W
            dx, dy, dz = ahead[0] + a * right[0] + b * up[0], ahead[1] + a * right[1] + b * up[1], ahead[2] + a * right[2] + b * up[2]
            l = np.sqrt(dx * dx + dy * dy + dz * dz); dx, dy, dz = dx / l, dy / l, dz / l
            ox, oy, oz = eye[0], eye[1], eye[2]
            ox, oy = ox * cy + oy * sy, -ox * sy + oy * cy; dx, dy = dx * cy + dy * sy, -dx * sy + dy * cy
            lx, ly, lz = light[0] * cy + light[1] * sy, -light[0] * sy + light[1] * cy, light[2]
            t = 1200.; hit = False; inner = False
            while t < 2200:
                d, inner = body(v, ox + dx * t, oy + dy * t, oz + dz * t, ea, eb)
                if d < .3: hit = True; break
                t += max(.8, d * .6)
            if not hit: img[j, i] = np.array([.004, .010, .016]); continue
            x, y, z = ox + dx * t, oy + dy * t, oz + dz * t; e = 1.4
            nx = body(v, x + e, y, z, ea, eb)[0] - body(v, x - e, y, z, ea, eb)[0]; ny = body(v, x, y + e, z, ea, eb)[0] - body(v, x, y - e, z, ea, eb)[0]; nz = body(v, x, y, z + e, ea, eb)[0] - body(v, x, y, z - e, ea, eb)[0]
            l = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-6; nx, ny, nz = nx / l, ny / l, nz / l
            lit = max(0., nx * lx + ny * ly + nz * lz); s = 3.; q = 4.
            while lit > 0 and q < 420:
                d, _ = body(v, x + nx * 2 + lx * q, y + ny * 2 + ly * q, z + nz * 2 + lz * q, ea, eb)
                if d < 0: lit = 0.; break
                s = min(s, d / q * 40); q += max(2., d * .7)
            lit *= min(1., s)
            occ = 0.
            for r in (6., 16., 40.): occ += min(1., max(0., body(v, x + nx * r, y + ny * r, z + nz * r, ea, eb)[0]) / r) / 3
            c = np.array([.036, .039, .044])
            if inner:
                k = -tri(v, x, y, z, 0) + 12 * tri(v, x, y, z, 3) + 8 * vnoise(x / 40, y / 40, z / 40, 77)
                c = cols3[0] if k < 9 else cols3[3] if k < 34 else cols3[1] if k < 74 else cols3[2] if k < 104 else cols3[0]
            img[j, i] = c * (lit * 3.0 + .10 * occ * (1 + .6 * nz) * 3)
    return img

def look():
    """Small pictures of the body, lit about as the piece lights it. Each view is yaw,front A,front B."""
    views = [[float(x) for x in a.split(",")] for a in sys.argv[2:] if a[0] != "-" or "," in a] or [[0, -99, -99], [0, 100, 0], [0, 0, 100], [30, -99, -99]]
    keep = OUT / "look.npy"
    if "--again" in sys.argv or not keep.exists(): np.save(keep, volume())
    v = np.load(keep); p = np.radians(-33); ahead = np.array([np.cos(p), 0, np.sin(p)]); right = np.array([0., 1, 0]); up = np.array([-np.sin(p), 0, np.cos(p)])
    light = np.array([-.42, -.50, .80]); light /= np.linalg.norm(light); out = []
    c = np.array([[.030, .026, .024], [.62, .27, .035], [.30, .075, .022], [.012, .19, .18]])
    for yaw, ea, eb in views:
        a = render(v, 960, 540, np.radians(yaw), ea, eb, -ahead * 1660, ahead, right, up, .4245, light, c)
        a = np.where(a < .0031308, a * 12.92, 1.055 * np.maximum(a, 1e-6) ** (1 / 2.4) - .055); out.append((a[..., ::-1].clip(0, 1) * 255).astype(np.uint8))
    if len(out) % 2: out.append(out[-1] * 0)
    cv2.imwrite(str(OUT / "look.png"), np.concatenate([np.concatenate(out[i:i + 2], 1) for i in range(0, len(out), 2)], 0))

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

# ---------------------------------------------------------------- the sea of sand

WIDE, TALL = 2880.0, 1710.0     # the bed as the camera sees it: x to the right, y down, z towards the viewer

def relief(nx=1120, ny=665):
    """A flat, dense sheet. The simulation lifts it."""
    u, v = np.meshgrid(np.linspace(-WIDE / 2, WIDE / 2, nx + 1), np.linspace(-TALL / 2, TALL / 2, ny + 1)); q = np.arange(u.size).reshape(u.shape); n = np.tile([0., 0., 1.], (u.size, 1))
    f = np.concatenate([np.stack([q[:-1, :-1].ravel(), q[:-1, 1:].ravel(), q[1:, 1:].ravel()], 1), np.stack([q[:-1, :-1].ravel(), q[1:, 1:].ravel(), q[1:, :-1].ravel()], 1)])
    p = np.stack([u, v, 0 * u], -1).reshape(-1, 3)
    save_mesh("Sea", p, n, np.stack([u / WIDE + .5, v / TALL + .5], -1).reshape(-1, 2), np.ones((u.size, 4)), wind(p, f, n), np.zeros(len(f), np.uint8))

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
    # Pressed sand: worn lumps, then grains of three sizes sitting in each other's gaps, with pits where some fell out.
    for cells, amp, tilt, seed, wide, px in ((9, .50, 1.5, 11, .12, 30), (23, .34, .95, 21, .14, 14), (61, .17, .50, 31, .16, 6)):
        c = bend(tile_cells(N, cells, seed, wide, 1.), px); h += amp * c[..., 0] + tilt * c[..., 1]
    grit = np.zeros_like(h)
    for cells, amp, keep, seed in ((150, .30, .30, 41), (300, .17, .62, 42), (560, .085, .9, 43)):
        c = tile_cells(N, cells, seed, .02, 1.); round_ = np.clip(c[..., 2] / .34, 0, 1); round_ = np.sqrt(1 - (1 - round_) ** 2)
        grit += np.where(c[..., 0] < keep, round_ * (.5 + c[..., 0] / keep * .5), 0) * amp * (240 / cells) * .62
    pits = np.zeros_like(h)
    for cells, prob, seed in ((52, .16, 51), (120, .20, 61)):
        c = tile_cells(N, cells, seed, .01, 1.); i = np.clip(c[..., 2], 0, 1)
        pits += np.where(c[..., 0] < prob, np.clip((i - .14) / .3, 0, 1) ** .7, 0) * (size / cells) * .17 * np.clip(n2 * .9 + .3, 0, 1)
    h += grit * np.clip(.75 + .35 * n1, .25, 1.3) + .13 * n1 + .07 * n2 + .035 * fine - pits
    crack = np.clip(pits / .3, 0, 1)
    pack("T_Sand", h - h.mean(), size, crack, np.clip(.915 + .02 * n2 + .025 * fine, .84, 1), 3.)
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
    for name in ["look"] if "look" in sys.argv else [a for a in sys.argv[1:] if a[0] != "-"] or ["textures", "wisps", "monolith", "relief"]:
        t = time.time(); print(name, flush=True); globals()[name](); print(f"{name} took {time.time() - t:.0f} s", flush=True)

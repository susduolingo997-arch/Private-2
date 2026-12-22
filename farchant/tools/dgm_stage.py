#!/usr/bin/env python3
"""Terrain stage: stream LDBV DGM1 tiles (1 m, 1 km GeoTIFF, NW-corner origin) and build
  terrain_far.bin  - coarse grid over the whole Landkreis bounding box (plus margin)
  packs/<cell>/terrain_near.bin - fine grid per cell
and terrain.json + manifest.json. Each tile is downloaded, sampled and deleted, so disk use stays small.
uint16 little-endian, value = (elevation_m - 500) * 10; rows along local z (south), columns along x (east).

usage: python3 -I dgm_stage.py DATA_DIR TILE_CACHE_DIR [far_step] [near_step] [workers]
Data (c) Bayerische Vermessungsverwaltung, CC BY 4.0.
"""
import sys, os, json, subprocess, numpy as np, tifffile
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import frame

DATA, CACHE = sys.argv[1], sys.argv[2]
FAR = float(sys.argv[3]) if len(sys.argv) > 3 else 40
NEAR = float(sys.argv[4]) if len(sys.argv) > 4 else 4
WORKERS = int(sys.argv[5]) if len(sys.argv) > 5 else 8
info = json.load(open(os.path.join(DATA, 'cells.json')))
x0, x1, z0, z1 = info['bbox']; M = 2500
fx0, fx1, fz0, fz1 = (np.floor((x0 - M) / FAR) * FAR, np.ceil((x1 + M) / FAR) * FAR, np.floor((z0 - M) / FAR) * FAR, np.ceil((z1 + M) / FAR) * FAR)
fxs = np.arange(fx0, fx1 + 1e-6, FAR); fzs = np.arange(fz0, fz1 + 1e-6, FAR)
far = np.full((len(fzs), len(fxs)), np.nan, np.float32)
H = frame.CELL / 2 + 60; BASE = 400      # lowest storable height (m a.s.l.); the engine reads it from terrain.json
near = {}
for c in info['cells']:
    cx, cz = c['i'] * frame.CELL, c['j'] * frame.CELL
    xs = np.arange(cx - H, cx + H + 1e-6, NEAR); zs = np.arange(cz - H, cz + H + 1e-6, NEAR)
    near[c['id']] = (xs, zs, np.full((len(zs), len(xs)), np.nan, np.float32))
# tiles: everything under the far grid
E = lambda x: frame.E0 + x; N = lambda z: frame.N0 - z
tiles = [(e, n) for e in range(int(E(fx0) // 1000), int(E(fx1) // 1000) + 1) for n in range(int(N(fz1) // 1000), int(N(fz0) // 1000) + 1)]
print('far grid', far.shape, 'cells', len(near), 'tiles', len(tiles), flush=True)
os.makedirs(CACHE, exist_ok=True)

def fill(dst, xs, zs, a, e, n):
    """sample tile array a (row 0 = northing n+1000, col 0 = easting e) at grid points that fall inside the tile."""
    ex = E(xs); nz = N(zs)
    ci = np.where((ex >= e) & (ex < e + 1000))[0]; ri = np.where((nz > n) & (nz <= n + 1000))[0]
    if not len(ci) or not len(ri): return
    c = np.clip(ex[ci] - e - .5, 0, 998.999); r = np.clip((n + 1000) - nz[ri] - .5, 0, 998.999)
    c0 = c.astype(int); r0 = r.astype(int); fc = c - c0; fr = r - r0
    v = (a[r0][:, c0] * (1 - fc) * (1 - fr)[:, None] + a[r0][:, c0 + 1] * fc * (1 - fr)[:, None] + a[r0 + 1][:, c0] * (1 - fc) * fr[:, None] + a[r0 + 1][:, c0 + 1] * fc * fr[:, None])
    dst[np.ix_(ri, ci)] = v

def work(t):
    e, n = t[0] * 1000, t[1] * 1000; name = f"{t[0]}_{t[1]}"; path = os.path.join(CACHE, name + '.tif')
    r = subprocess.run(['curl', '-sS', '-f', '--retry', '3', '-m', '300', '-o', path, f'https://download1.bayernwolke.de/a/dgm/dgm1/{name}.tif'], capture_output=True)
    if r.returncode != 0: return name, False
    try:
        a = tifffile.imread(path).astype(np.float32); a[a < -1000] = np.nan
        if a.shape != (1000, 1000):
            print(f'skip {name}: shape {a.shape}', flush=True); return name, False
    except Exception: return name, False
    finally:
        try: os.remove(path)
        except OSError: pass
    fill(far, fxs, fzs, a, e, n)
    for cid, (xs, zs, g) in near.items():
        if E(xs[-1]) < e or E(xs[0]) >= e + 1000 or N(zs[0]) <= n or N(zs[-1]) > n + 1000: continue
        fill(g, xs, zs, a, e, n)
    return name, True

done = miss = 0
with ThreadPoolExecutor(WORKERS) as ex:
    for name, ok in ex.map(work, tiles):
        done += 1; miss += (not ok)
        if done % 100 == 0: print(f'{done}/{len(tiles)} tiles ({miss} missing)', flush=True)
def write(path, v):
    v = np.where(np.isnan(v), np.nanmedian(v) if np.isfinite(np.nanmedian(v)) else 700, v)
    np.clip(np.round((v - BASE) * 10), 0, 65535).astype('<u2').tofile(path)
write(os.path.join(DATA, 'terrain_far.bin'), far)
meta = {'origin': {'E0': frame.E0, 'N0': frame.N0}, 'base_m': BASE, 'scale': 10, 'z_ref': frame.Z_REF,
        'far': {'x0': float(fx0), 'z0': float(fz0), 'nx': len(fxs), 'nz': len(fzs), 'step': FAR, 'file': 'terrain_far.bin'}, 'packs': {}}
for cid, (xs, zs, g) in near.items():
    write(os.path.join(DATA, 'packs', cid, 'terrain_near.bin'), g)
    meta['packs'][cid] = {'x0': float(xs[0]), 'z0': float(zs[0]), 'nx': len(xs), 'nz': len(zs), 'step': NEAR, 'file': f'packs/{cid}/terrain_near.bin'}
json.dump(meta, open(os.path.join(DATA, 'terrain.json'), 'w'))
packs = []
for c in info['cells']:
    p = {'id': c['id'], 'name': c['name'], 'cx': c['i'] * frame.CELL, 'cz': c['j'] * frame.CELL, 'r': round(frame.CELL * .72)}
    if c.get('schul'): p['start'] = True
    packs.append(p)
if not any(p.get('start') for p in packs): packs[0]['start'] = True
packs.sort(key=lambda p: (not p.get('start'), p['name'], p['cz'], p['cx']))
json.dump({'packs': packs, 'far': {'x0': float(fx0), 'x1': float(fx1), 'z0': float(fz0), 'z1': float(fz1), 'step': FAR}}, open(os.path.join(DATA, 'manifest.json'), 'w'), ensure_ascii=False, indent=0)
print('terrain done; missing tiles:', miss, 'far min/max', float(np.nanmin(far)), float(np.nanmax(far)), flush=True)

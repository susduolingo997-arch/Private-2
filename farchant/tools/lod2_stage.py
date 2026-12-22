#!/usr/bin/env python3
"""LoD2 stage: download LDBV Bayern LoD2 CityGML tiles (2 km) covering the grid cells in cells.json, and write
packs/<cell>/lod2.json: every building's surveyed wall/roof triangles plus window/door/chimney placements
(floor count, base and eave are real; window style/spacing are generic). OSM tags are attached by footprint.

usage: python3 -I lod2_stage.py DATA_DIR TILE_CACHE_DIR [workers] [I0:I1]
Data (c) Bayerische Vermessungsverwaltung (LDBV), CC BY 4.0; OSM (c) contributors, ODbL.
"""
import sys, os, json, math, zlib, collections, subprocess, functools, queue, threading, multiprocessing as mp
from concurrent.futures import ThreadPoolExecutor
import numpy as np, mapbox_earcut as earcut
import xml.etree.ElementTree as ET
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import frame

DATA, CACHE = sys.argv[1], sys.argv[2]
WORKERS = int(sys.argv[3]) if len(sys.argv) > 3 else 4
NS = {'b': 'http://www.opengis.net/citygml/building/1.0', 'g': 'http://www.opengis.net/gml', 'gen': 'http://www.opengis.net/citygml/generics/1.0'}
XAL = '{urn:oasis:names:tc:ciq:xsdschema:xAL:2.0}'
q = lambda tag: '{%s}%s' % (NS[tag.split(':')[0]], tag.split(':')[1])
hsh = lambda s: zlib.crc32(s.encode())

def parse_ring(el):
    v = np.array(el.text.split(), float).reshape(-1, 3)
    if len(v) > 1 and np.allclose(v[0], v[-1]): v = v[:-1]
    o = np.empty_like(v); o[:, 0] = v[:, 0] - frame.E0; o[:, 2] = -(v[:, 1] - frame.N0); o[:, 1] = v[:, 2] - frame.Z_REF
    return o
def newell(p):
    x = y = z = 0.0; q_ = p.tolist(); a = q_[0]
    for b in q_[1:] + q_[:1]:
        x += (a[1] - b[1]) * (a[2] + b[2]); y += (a[2] - b[2]) * (a[0] + b[0]); z += (a[0] - b[0]) * (a[1] + b[1]); a = b
    return np.array([x, y, z])
def triangulate(rings):
    verts = np.vstack(rings); ax = int(np.argmax(np.abs(newell(rings[0])))); keep = [i for i in range(3) if i != ax]
    idx = earcut.triangulate_float64(verts[:, keep].astype(np.float64), np.cumsum([len(r) for r in rings]).astype(np.uint32)).reshape(-1, 3)
    return verts, idx
def pip2(u, v, poly):
    c = False
    for i in range(len(poly)):
        a, b = poly[i], poly[i - 1]
        if (a[1] > v) != (b[1] > v) and u < (b[0] - a[0]) * (v - a[1]) / (b[1] - a[1]) + a[0]: c = not c
    return c
def seg_array(segs):
    """(ax, az, dx, dz, length^2) columns of road segments, for nearest()."""
    a = np.array([(p[0], p[1], q_[0], q_[1]) for p, q_ in segs], float).reshape(-1, 4)
    dx, dz = a[:, 2] - a[:, 0], a[:, 3] - a[:, 1]; L = dx * dx + dz * dz
    return a[:, 0], a[:, 1], dx, dz, np.where(L == 0, 1e-9, L)
def nearest(px, pz, segs):
    """distance from a point to the closest road segment"""
    ax, az, dx, dz, L = segs
    if not len(ax): return 1e9
    ex, ez = px - ax, pz - az; t = np.clip((ex * dx + ez * dz) / L, 0, 1)
    return float(np.hypot(ex - t * dx, ez - t * dz).min())

def facade(walls, base, eave, storeys, bc, segs, fid):
    H = eave - base
    if H < 2.3: return [], None
    nF = storeys or max(1, round(H / 2.9)); fh = H / nF; faces = []
    for rings in walls:
        p = rings[0]; n = newell(p); ln = np.linalg.norm(n)
        if ln < 1e-6 or abs(n[1]) / ln > .15: continue
        nh = np.array([n[0], n[2]]); nh /= np.linalg.norm(nh) or 1; ctr = p.mean(axis=0)
        if nh @ np.array([ctr[0] - bc[0], ctr[2] - bc[1]]) < 0: nh = -nh
        t = np.array([-nh[1], nh[0]]); p0 = p[0]
        uv = [((r[0] - p0[0]) * t[0] + (r[2] - p0[2]) * t[1], r[1]) for r in p]; us = [a[0] for a in uv]
        faces.append({'p0': p0, 't': t, 'n': nh, 'uv': uv, 'umin': min(us), 'umax': max(us), 'ctr': ctr})
    if not faces: return [], None
    door, best = None, 1e9
    for f in faces:
        if f['umax'] - f['umin'] < 3: continue
        d = nearest(f['ctr'][0], f['ctr'][2], segs)
        if d < best: best, door = d, f
    W, D = [], None
    for f in faces:
        Wd = f['umax'] - f['umin']
        if Wd < 2.2: continue
        nW = int((Wd - 1.2) // 2.6) + 1; mid = (f['umin'] + f['umax']) / 2; du = None
        if f is door:
            du = mid + ((hsh(fid) & 0xffff) / 65535 - .5) * (Wd - 2.4) * .6
            pos = f['p0'][[0, 2]] + f['t'] * du + f['n'] * .03
            D = [round(float(pos[0]), 2), round(float(base + 1.05), 2), round(float(pos[1]), 2), round(float(f['n'][0]), 3), round(float(f['n'][1]), 3)]
        uv = [(float(a), float(b)) for a, b in f['uv']]
        nx, nz = round(float(f['n'][0]), 3), round(float(f['n'][1]), 3)
        for i in range(nW):
            u = mid + (i - (nW - 1) / 2) * 2.6
            for fl in range(nF):
                v = base + fl * fh + 1.5
                if fl == 0 and du is not None and abs(u - du) < 1.5: continue
                if all(pip2(u + a, v + b, uv) for a, b in ((-.75, -.8), (.75, -.8), (-.75, .8), (.75, .8))):
                    pos = f['p0'][[0, 2]] + f['t'] * u + f['n'] * .03
                    W += [round(float(pos[0]), 2), round(float(v), 2), round(float(pos[1]), 2), nx, nz]
    return W, D
def chimney(roofs, fid):
    if (hsh(fid + 'c') & 0xff) > 150 or not roofs: return None
    vs = np.vstack([r[0] for r in roofs]); ymax = vs[:, 1].max(); top = np.unique(np.round(vs[vs[:, 1] > ymax - .15], 2), axis=0)
    if len(top) < 2: return None
    a = top[0]; b = top[np.argmax([math.hypot(*(t[[0, 2]] - a[[0, 2]])) for t in top])]
    if math.hypot(*(a[[0, 2]] - b[[0, 2]])) < 3: return None
    c = a + (b - a) * (.3 + ((hsh(fid) & 0xff) / 255) * .2)
    return [round(float(c[0]), 2), round(float(ymax - .3), 2), round(float(c[2]), 2)]

def tile_for(e, n): return f"{int(e // 2000) * 2}_{int(n // 2000) * 2}"
def fetch(tile):
    path = os.path.join(CACHE, tile + '.gml')
    if not (os.path.exists(path) and os.path.getsize(path) > 0):
        r = subprocess.run(['curl', '-sS', '-f', '--retry', '3', '-m', '1200', '-o', path + '.part', f'https://download1.bayernwolke.de/a/lod2/citygml/{tile}.gml'])
        if r.returncode == 22: return None      # no such tile (outside Bavaria)
        if r.returncode != 0: raise RuntimeError(f'download of {tile} failed: curl exit {r.returncode}')
        os.replace(path + '.part', path)
    return path

def process_tile(tile):
    """parse one tile and return {cell: [building records]} for cells in the cell set."""
    path = fetch(tile)
    if not path: return tile, {}, 0
    out = collections.defaultdict(list); n = 0
    for ev, el in ET.iterparse(path, events=('end',)):
        if el.tag != q('b:Building'): continue
        polys = {'GroundSurface': [], 'WallSurface': [], 'RoofSurface': []}
        for bs in el.iter(q('b:boundedBy')):
            for kind in polys:
                for s in bs.iter(q('b:' + kind)):
                    for pg in s.iter(q('g:Polygon')):
                        ext = pg.find('g:exterior//g:posList', NS)
                        if ext is None: continue
                        polys[kind].append([parse_ring(ext)] + [parse_ring(i) for i in pg.findall('g:interior//g:posList', NS)])
        if not polys['GroundSurface']: el.clear(); continue
        g0 = polys['GroundSurface'][0][0]; cx, cz = float(g0[:, 0].mean()), float(g0[:, 2].mean())
        cell = frame.cell_of(cx, cz)
        if cell not in CELLS: el.clear(); continue
        vmap, V, Wi, Ri = {}, [], [], []
        def vid(p):
            k = (round(p[0], 2), round(p[1], 2), round(p[2], 2))
            if k not in vmap: vmap[k] = len(V) // 3; V.extend(k)
            return vmap[k]
        gid = el.get('{%s}id' % NS['g'])
        for kind, target in (('WallSurface', Wi), ('RoofSurface', Ri)):
            for rings in polys[kind]:
                try: verts, tri = triangulate(rings)
                except Exception: continue
                vl = verts.tolist(); ids = [vid(p) for p in vl]
                for a, b, c in tri.tolist():
                    pa, pb, pc = vl[a], vl[b], vl[c]
                    ux, uy, uz = pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]; wx, wy, wz = pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]
                    nrm = (uy * wz - uz * wy, uz * wx - ux * wz, ux * wy - uy * wx)
                    flip = nrm[1] < 0 if kind == 'RoofSurface' else (nrm[0] * ((pa[0] + pb[0] + pc[0]) / 3 - cx) + nrm[2] * ((pa[2] + pb[2] + pc[2]) / 3 - cz)) < 0
                    target.extend([ids[a], ids[c], ids[b]] if flip else [ids[a], ids[b], ids[c]])
        def txt(path_):
            e = el.find(path_, NS); return e.text.strip() if e is not None and e.text else None
        gens = {s.get('name'): s.find('gen:value', NS).text for s in el.findall('gen:stringAttribute', NS)}
        rec = {'id': gid, 'fn': txt('b:function'), 'roofType': txt('b:roofType'), 'h': float(txt('b:measuredHeight') or 0),
               'storeys': int(txt('b:storeysAboveGround') or 0) or None, 'base': round(float(gens.get('HoeheGrund', 0)) - frame.Z_REF, 2),
               'ridge': round(float(gens.get('HoeheDach', 0)) - frame.Z_REF, 2), 'eave': round(float(gens.get('NiedrigsteTraufeDesGebaeudes', 0)) - frame.Z_REF, 2),
               'fp': [[round(float(p[0]), 2), round(float(p[2]), 2)] for p in g0], 'v': V, 'wi': Wi, 'ri': Ri}
        st = el.find('.//' + XAL + 'ThoroughfareName'); nu = el.find('.//' + XAL + 'ThoroughfareNumber')
        if st is not None and st.text: rec['addr'] = (st.text + ' ' + (nu.text if nu is not None and nu.text else '')).strip()
        ob = osm_match(cell, cx, cz)
        if ob:
            rec['osm'] = ob['id']
            for k in ('name', 'amenity', 'shop', 'tourism', 'building', 'building:colour', 'roof:colour', 'building:material', 'roof:material', 'roof:shape', 'addr:street', 'addr:housenumber'):
                if k in ob: rec['osm:' + k] = ob[k]
        if rec['eave'] > rec['base'] and rec['fn'] != '31001_2463':
            w_, d_ = facade(polys['WallSurface'], rec['base'], rec['eave'], rec['storeys'], (cx, cz), load_cell(cell)[1], gid)
            if w_: rec['win'] = w_
            if d_: rec['door'] = d_
            if rec['h'] >= 4 and rec['fn'] in ('31001_1000', '31001_2000'):
                ch = chimney(polys['RoofSurface'], gid)
                if ch: rec['chim'] = ch
        out[cell].append(rec); n += 1; el.clear()
    return tile, dict(out), n

def pip(x, z, fp):
    c = False
    for i in range(len(fp)):
        a, b = fp[i], fp[i - 1]
        if (a[1] > z) != (b[1] > z) and x < (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]) + a[0]: c = not c
    return c
def osm_match(cell, x, z):
    for x0, x1, z0, z1, b in load_cell(cell)[0]:
        if x0 <= x <= x1 and z0 <= z <= z1 and pip(x, z, b['footprint']): return b

def init_worker(cells):
    global CELLS
    CELLS = cells
@functools.lru_cache(maxsize=32)
def load_cell(cell):
    """OSM buildings (with their bounding boxes) and road segments of a cell; read on demand so memory stays bounded."""
    w = json.load(open(os.path.join(DATA, 'packs', CELLS[cell], 'world.json')))
    osmb = [(min(p[0] for p in b['footprint']), max(p[0] for p in b['footprint']), min(p[1] for p in b['footprint']), max(p[1] for p in b['footprint']), b) for b in w['buildings']]
    return osmb, seg_array([(a, b) for r in w['roads'] if r['style'] == 'road' for a, b in zip(r['points'], r['points'][1:])])

if __name__ == '__main__':
    info = json.load(open(os.path.join(DATA, 'cells.json')))
    cells = {(c['i'], c['j']): c['id'] for c in info['cells']}
    if len(sys.argv) > 4:      # optional I0:I1 - only cells with I0 <= i < I1
        i0, i1 = (int(v) for v in sys.argv[4].split(':'))
        cells = {k: v for k, v in cells.items() if i0 <= k[0] < i1}
    need = {}                  # cell -> tiles it still waits for
    for (i, j) in cells:
        need[(i, j)] = {tile_for(frame.E0 + i * frame.CELL + dx, frame.N0 - (j * frame.CELL + dz)) for dx in (-560, 560) for dz in (-560, 560)}
    users = collections.defaultdict(list)
    for c, ts in need.items():
        for t in ts: users[t].append(c)
    tiles = sorted(users); os.makedirs(CACHE, exist_ok=True)
    print(len(cells), 'cells,', len(tiles), 'LoD2 tiles', flush=True)
    acc = collections.defaultdict(dict); done = total = 0
    slots = threading.Semaphore(WORKERS * 3)      # tiles downloaded or being parsed: bounds disk use
    def finish(tile, res, n):
        """store a tile's buildings; write every cell whose tiles are now all in (in tile order, so output does not depend on timing)."""
        global done, total
        done += 1
        for c, recs in res.items(): acc[c][tile] = recs
        for c in users[tile]:
            need[c].discard(tile)
            if need[c]: continue
            recs = [r for t in sorted(acc[c]) for r in acc[c][t]]; acc.pop(c, None); total += len(recs)
            json.dump({'meta': {'source': 'LDBV Bayern LoD2 (CC BY 4.0) + OSM tags (ODbL)', 'pack': cells[c]}, 'buildings': recs},
                      open(os.path.join(DATA, 'packs', cells[c], 'lod2.json'), 'w'), separators=(',', ':'))
        try: os.remove(os.path.join(CACHE, tile + '.gml'))
        except OSError: pass
        print(f'[{done}/{len(tiles)}] {tile}: {n} buildings', flush=True)
    def get(tile):
        slots.acquire(); return tile, fetch(tile)
    with mp.Pool(WORKERS, initializer=init_worker, initargs=(cells,)) as pool, ThreadPoolExecutor(WORKERS) as dl:
        def parsed():
            """download in threads while the pool parses, so no worker sits waiting for the network."""
            q_ = queue.Queue()
            def submit(f):
                try:
                    tile, path = f.result()
                    if path: pool.apply_async(process_tile, (tile,), callback=q_.put, error_callback=q_.put)
                    else: q_.put((tile, {}, 0))
                except BaseException as e: q_.put(e)
            for t in tiles: dl.submit(get, t).add_done_callback(submit)
            for _ in tiles: yield q_.get()
        for r in parsed():
            if isinstance(r, BaseException): print('FAILED', repr(r), flush=True); os._exit(1)
            finish(*r); slots.release()
    print('lod2 done:', total, 'buildings', flush=True)

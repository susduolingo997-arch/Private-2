#!/usr/bin/env python3
"""Write the whole site in a compact form for hosts that limit the number of files and the total size (512 files, 256 MiB):
SITE_OUT/index.html, SITE_OUT/data/*.gz.txt (manifest, overview, terrain) and SITE_OUT/data/bundles/<name>.json, each
bundle holding many cells as {"cell": base64(deflate(cell))}. compact.js (inlined into index.html) reads it back.
Compared with package.py: areas are clipped to their cell, terrain is on an 8 m grid, coordinates are integers stored as
differences, and windows, doors and chimneys are left out because the reader derives them from the walls.
usage: python3 -I compact.py DATA_DIR INDEX_HTML SITE_OUT_DIR [MAX_MB] [START_CELL i_j ...]"""
import sys, os, json, gzip, zlib, base64, shutil, math, collections, multiprocessing as mp
import numpy as np, shapely
from shapely.geometry import Polygon, box
DATA, HTML, OUT = sys.argv[1:4]; MAX = float(sys.argv[4]) * 1e6 if len(sys.argv) > 4 else 2e6
CELL = 1000; STEP = 2                                   # STEP: keep every 2nd terrain sample (4 m -> 8 m)
CLASSES = ['forest', 'meadow', 'park', 'pitch', 'playground', 'water']      # the only ones the engine draws
def varint(vals):
    o = bytearray()
    for x in vals:
        while x > 127: o.append(x & 127 | 128); x >>= 7
        o.append(x)
    return bytes(o)
zz = lambda x: -2 * x - 1 if x < 0 else 2 * x
class Streams:
    def __init__(s): s.d = collections.defaultdict(list)
    def u(s, k, *v): s.d[k].extend(v)
    def i(s, k, *v): s.d[k].extend(zz(x) for x in v)
NAMES = ['counts', 'nv', 'xzref', 'xz', 'yref', 'y', 'ntri', 'idx', 'nfp', 'fpref', 'base', 'eave', 'flag', 'road', 'rn', 'rxz', 'an', 'axz']
def buildings(S, bs, ox, oz, misc):
    S.u('counts', len(bs)); px = pz = pb = 0
    for n, b in enumerate(bs):
        v = np.round(np.array(b['v'], float).reshape(-1, 3) * 20).astype(int).tolist(); base = round(b['base'] * 20); eave = round(b['eave'] * 20)
        order, vm = [], {}                               # vertices in order of first use; equal positions merged
        def use(t):
            if t not in vm: vm[t] = len(order); order.append(t)
            return vm[t]
        tri = {'wi': [], 'ri': []}
        for k in tri:
            a = b[k]
            for j in range(0, len(a), 3):
                q = [tuple(v[i]) for i in a[j:j + 3]]
                if len(set(q)) == 3: tri[k].append([use(t) for t in q])
        S.u('nv', len(order)); S.u('ntri', len(tri['wi']), len(tri['ri']))
        S.i('base', base - pb); S.i('eave', eave - base); pb = base
        xz, ys, ny = {}, {base: 0, eave: 1}, 2
        def ref(x, z, k):
            nonlocal px, pz
            if (x, z) in xz: S.u(k, len(xz) - xz[(x, z)])
            else: S.u(k, 0); S.i('xz', x - px, z - pz); xz[(x, z)] = len(xz); px, pz = x, z
        for x, y, z in order:
            ref(x - ox * 20, z - oz * 20, 'xzref')
            if y in ys: S.u('yref', ys[y] + 1)
            else: S.u('yref', 0); S.i('y', y - base); ys[y] = ny; ny += 1
        hw = 0
        for k in ('wi', 'ri'):
            for q in tri[k]:
                for i in q:
                    S.u('idx', hw - i); hw += i == hw
        fp = [(round(p[0] * 20) - ox * 20, round(p[1] * 20) - oz * 20) for p in b['fp']]; fp = [p for i, p in enumerate(fp) if p != fp[i - 1]] or fp[:1]
        S.u('nfp', len(fp))
        for p in fp: ref(*p, 'fpref')
        fn = b['fn'] or ''
        S.u('flag', (b['roofType'] == '1000') | (fn != '31001_2463') << 1 | (b['h'] >= 4 and fn in ('31001_1000', '31001_2000')) << 2 | min(b['storeys'] or 0, 60) << 3)
        col = [b.get('osm:building:colour'), b.get('osm:roof:colour')]
        if any(col): misc.setdefault('col', {})[n] = col
def line(S, pts, ox, oz, kn, kx, q, state):
    p = [(round((x - ox) * q), round((z - oz) * q)) for x, z in pts]; p = [a for i, a in enumerate(p) if not i or a != p[i - 1]]
    S.u(kn, len(p))
    for x, z in p: S.i(kx, x - state[0], z - state[1]); state[0], state[1] = x, z
def rnd(o):
    if isinstance(o, float): return round(o, 1) if o % 1 else int(o)
    if isinstance(o, list): return [rnd(x) for x in o]
    if isinstance(o, dict): return {k: rnd(v) for k, v in o.items() if k != 'id' and v not in (None, '')}
    return o
def cell(c):
    d = os.path.join(DATA, 'packs', c['id']); ox, oz = c['i'] * CELL, c['j'] * CELL; S = Streams()
    w = json.load(open(d + '/world.json')); lod = json.load(open(d + '/lod2.json'))['buildings']
    misc = {k: rnd(w[k]) for k in ('railways', 'water', 'barriers', 'parking', 'power', 'furniture', 'lamps', 'trees', 'bus_stops') if w.get(k)}
    buildings(S, lod, ox, oz, misc)
    types, names, st = [], [], [0, 0]
    ix = lambda l, v: l.index(v) if v in l else (l.append(v), len(l) - 1)[1]
    S.u('counts', len(w['roads']))
    for r in w['roads']:
        S.u('road', ix(types, [r['kind'], r['style'], r['width'], r['sidewalk'], r.get('surface', '')]), ix(names, r['name'])); line(S, r['points'], ox, oz, 'rn', 'rxz', 10, st)
    misc['types'] = types; misc['names'] = names
    clip = box(ox - 580, oz - 580, ox + 580, oz + 580); st = [0, 0]; na = 0
    for a in w['areas']:
        if a['class'] not in CLASSES or len(a['rings'][0]) < 3: continue
        try: g = shapely.make_valid(Polygon(a['rings'][0], [r for r in a['rings'][1:] if len(r) > 2]))
        except Exception: continue
        # water stays whole (a lake's middle may lie in no cell) and is snapped to one global grid so neighbours agree
        g = g.simplify(2 if g.area > 1e6 else .5) if a['class'] == 'water' else g.intersection(clip).simplify(1)
        for p in getattr(g, 'geoms', [g]):
            if p.geom_type != 'Polygon' or p.area < (4 if a['class'] in ('water', 'pitch', 'playground') else 60): continue
            rs = [p.exterior] + [i for i in p.interiors if Polygon(i).area > 20]; na += 1
            S.u('an', CLASSES.index(a['class']), len(rs))
            for r in rs: line(S, list(r.coords)[:-1], ox, oz, 'an', 'axz', 2, st)
    S.u('counts', na)
    t = np.fromfile(d + '/terrain_near.bin', '<u2').astype(np.int64); n = math.isqrt(len(t)); assert n * n == len(t)
    g = t.reshape(n, n)[::STEP, ::STEP]; e = g.copy(); e[:, 1:] -= g[:, :-1]; e[1:, 1:] -= g[:-1, 1:] - g[:-1, :-1]; e[1:, 0] -= g[:-1, 0]
    S.u('counts', len(g)); e = e.ravel(); e = np.where(e < 0, -2 * e - 1, 2 * e).tolist()
    blocks = [json.dumps(misc, ensure_ascii=False, separators=(',', ':')).encode()] + [varint(S.d[k]) for k in NAMES] + [varint(e)]
    raw = varint([len(b) for b in blocks]) + b''.join(blocks); z = zlib.compress(raw, 9)
    return c['id'], base64.b64encode(z).decode(), len(lod)
def morton(c): return sum(((c['i'] + 4096 >> b & 1) << (2 * b + 1)) | ((c['j'] + 4096 >> b & 1) << (2 * b)) for b in range(14))
if __name__ == '__main__':
    num = lambda s: -int(s[1:]) if s.startswith('m') else int(s)
    shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT + '/data/bundles')
    have = {p['id'] for p in json.load(open(DATA + '/manifest.json'))['packs']}
    cells = sorted((c for c in json.load(open(DATA + '/cells.json'))['cells'] if c['id'] in have and os.path.isdir(os.path.join(DATA, 'packs', c['id']))), key=morton)
    only = os.environ.get('CELLS'); cells = [c for c in cells if not only or c['id'] in only.split(',')]
    with mp.Pool() as pool: packed = pool.map(cell, cells, chunksize=4)
    pos = {c['id']: (c['i'], c['j']) for c in cells}; groups, size = [[]], 0
    for p in packed:
        if groups[-1] and size + len(p[1]) > MAX: groups.append([]); size = 0
        groups[-1].append(p); size += len(p[1])
    start = [(0, 0)] + [tuple(num(v) for v in q.split('_')) for q in sys.argv[5:]]
    groups.sort(key=lambda g: min(abs(pos[p[0]][0] - a) + abs(pos[p[0]][1] - b) for p in g for a, b in start))
    index = {}
    for k, g in enumerate(groups):
        json.dump({i: s for i, s, _ in g}, open(f'{OUT}/data/bundles/q{k:03d}.json', 'w'), separators=(',', ':'))
        for i, _, _ in g: index[i] = f'q{k:03d}'
    json.dump(index, open(OUT + '/data/bundles/index.json', 'w'), separators=(',', ':'))
    gz = lambda b: base64.b64encode(gzip.compress(b, 9, mtime=0))
    t = json.load(open(DATA + '/terrain.json'))
    for q in t['packs'].values(): q['nx'] = (q['nx'] + STEP - 1) // STEP; q['nz'] = (q['nz'] + STEP - 1) // STEP; q['step'] *= STEP
    for f, b in (('terrain.json', json.dumps(t, separators=(',', ':')).encode()), ('terrain_far.bin', open(DATA + '/terrain_far.bin', 'rb').read()),
                 ('manifest.json', open(DATA + '/manifest.json', 'rb').read()), ('overview.json', open(DATA + '/overview.json', 'rb').read())): open(f'{OUT}/data/{f}.gz.txt', 'wb').write(gz(b))
    h = open(HTML).read(); mark = '<script>window.__GZTXT=1</script>'; assert mark in h
    js = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'compact.js')).read()
    open(OUT + '/index.html', 'w').write(h.replace(mark, mark + '<script>\n' + js + '</script>', 1))
    tot = sum(os.path.getsize(os.path.join(a, f)) for a, _, fs in os.walk(OUT) for f in fs)
    print(len(cells), 'cells', sum(p[2] for p in packed), 'buildings', len(groups), 'bundles', round(tot / 2**20, 1), 'MiB')

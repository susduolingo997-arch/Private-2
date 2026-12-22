#!/usr/bin/env python3
"""Shrink DATA/overview.json for phones and tablets: drop minor roads (they stay in each cell's world.json) and small
areas, join road pieces of the same street, simplify lines (Douglas-Peucker), round to 1 m, and write a compact form
(v: 2) that index.html expands: lines are flat [x, z, dx, dz, ...] lists and names are indices into a table.
Places are ordered by rank (city, town, village, ...); each named road carries the settlement it belongs to.
usage: python3 -I slim_overview.py DATA_DIR [tolerance_m]"""
import sys, os, json, math, collections
sys.setrecursionlimit(20000)
data = sys.argv[1]; TOL = float(sys.argv[2]) if len(sys.argv) > 2 else 8
p = os.path.join(data, 'overview.json'); o = json.load(open(p))
if o.get('v') == 2: sys.exit('overview.json is already slim')
KEEP = {'motorway', 'trunk', 'primary', 'secondary', 'tertiary', 'motorway_link', 'trunk_link', 'primary_link', 'secondary_link', 'residential', 'unclassified', 'living_street', 'pedestrian'}
def dp(pts, t=TOL):
    if len(pts) < 3: return pts
    a, b = pts[0], pts[-1]; dx, dy = b[0] - a[0], b[1] - a[1]; L = math.hypot(dx, dy)
    d = (lambda q: abs(dy * (q[0] - a[0]) - dx * (q[1] - a[1])) / L) if L > 1e-6 else (lambda q: math.hypot(q[0] - a[0], q[1] - a[1]))
    i, m = max(((k, d(q)) for k, q in enumerate(pts[1:-1], 1)), key=lambda x: x[1])
    return dp(pts[:i + 1], t)[:-1] + dp(pts[i:], t) if m > t else [a, b]
def flat(pts, t=TOL):
    out, px, pz = [], 0, 0
    for x, z in dp(pts, t):
        x, z = round(x), round(z)
        if out and x == px and z == pz: continue
        out += [x - px, z - pz]; px, pz = x, z
    return out if len(out) >= 4 else None
def join(lines):
    """concatenate lines that meet end to end, where exactly two of them meet"""
    key = lambda q: (round(q[0], 1), round(q[1], 1)); ends = collections.defaultdict(list)
    for i, l in enumerate(lines):
        ends[key(l[0])].append(i); ends[key(l[-1])].append(i)
    used, out = set(), []
    for i, l in enumerate(lines):
        if i in used: continue
        used.add(i); l = list(l)
        for _ in range(2):
            while True:
                nxt = [j for j in ends[key(l[-1])] if j not in used]
                if len(ends[key(l[-1])]) != 2 or not nxt: break
                j = nxt[0]; used.add(j); m = lines[j]
                l += m[1:] if key(m[0]) == key(l[-1]) else m[::-1][1:]
            l.reverse()
        out.append(l)
    return out
def area(r): return abs(sum(r[k][0] * r[k - 1][1] - r[k - 1][0] * r[k][1] for k in range(len(r)))) / 2
names, ni = [''], {'': 0}
def nid(s):
    if s not in ni: ni[s] = len(names); names.append(s)
    return ni[s]
# places: most important first, so their labels win
places = sorted(o['places'], key=lambda q: (q.get('rank', 5) if q['kind'] == 'area' else 9, q['name']))
kinds = sorted({q['kind'] for q in places})
# settlement of each road: nearest city/town/village/suburb
grid = collections.defaultdict(list); G = 3000
for i, q in enumerate(places):
    if q['kind'] == 'area' and q.get('rank', 5) <= 3: grid[(q['p'][0] // G, q['p'][1] // G)].append(i)
def town(pt):
    gx, gz = pt[0] // G, pt[1] // G
    c = [i for a in (-1, 0, 1) for b in (-1, 0, 1) for i in grid.get((gx + a, gz + b), ())]
    return min(c, key=lambda i: math.hypot(places[i]['p'][0] - pt[0], places[i]['p'][1] - pt[1]), default=-1)
groups = collections.defaultdict(list)
for x in o['roads']:
    if x['kind'] in KEEP: groups[(x['name'], x['kind'], x['style'])].append(x)
types, ti, roads = [], {}, []
for (name, kind, style), xs in groups.items():
    k = (kind, style, xs[0]['width'], xs[0].get('sidewalk', 0))
    if k not in ti: ti[k] = len(types); types.append(k)
    for l in join([x['points'] for x in xs]):
        f = flat(l)
        if f: roads.append([nid(name), ti[k], town(l[len(l) // 2]) if name else -1, f])
wg = collections.defaultdict(list)
for w in o['water']: wg[(w['name'], w['kind'])].append(w['points'])
water = [[nid(n), int(k == 'river'), f] for (n, k), ls in wg.items() for l in join(ls) for f in [flat(l)] if f]
rails = [f for l in join(o['railways']) for f in [flat(l)] if f]
classes = sorted({a['class'] for a in o['areas']}); areas = []
for a in o['areas']:
    if area(a['rings'][0]) <= (100000 if a['class'] == 'meadow' else 20000): continue
    rs = [flat(r) for i, r in enumerate(a['rings']) if i == 0 or area(r) > 10000]
    if rs[0] and len(rs[0]) >= 6: areas.append([classes.index(a['class']), nid(a.get('name', '')), [r for r in rs if r and len(r) >= 6]])
res = {'v': 2, 'meta': o['meta'], 'names': None, 'kinds': kinds, 'classes': classes, 'types': types, 'roads': roads, 'water': water, 'railways': rails, 'areas': areas,
       'places': [[nid(q['name']), kinds.index(q['kind']), q.get('rank', 9 if q['kind'] != 'area' else 5), round(q['p'][0]), round(q['p'][1])] for q in places], 'buildings': []}
res['names'] = names
json.dump(res, open(p, 'w'), ensure_ascii=False, separators=(',', ':'))
print('overview', len(roads), 'roads', len(areas), 'areas', len(places), 'places', round(os.path.getsize(p) / 1e6, 1), 'MB')

#!/usr/bin/env python3
"""Shrink DATA/overview.json for phones and tablets: drop minor roads (they stay in each cell's world.json),
small areas, simplify lines (Douglas-Peucker) and round coordinates to 1 m.
usage: python3 -I slim_overview.py DATA_DIR [tolerance_m]"""
import sys, os, json, math
data = sys.argv[1]; TOL = float(sys.argv[2]) if len(sys.argv) > 2 else 8
p = os.path.join(data, 'overview.json'); o = json.load(open(p))
KEEP = {'motorway', 'trunk', 'primary', 'secondary', 'tertiary', 'motorway_link', 'trunk_link', 'primary_link', 'secondary_link', 'residential', 'unclassified', 'living_street', 'pedestrian'}
def dp(pts, t=TOL):
    if len(pts) < 3: return pts
    a, b = pts[0], pts[-1]; dx, dy = b[0] - a[0], b[1] - a[1]; L = math.hypot(dx, dy) or 1e-9
    i, m = max(((k, abs(dy * (q[0] - a[0]) - dx * (q[1] - a[1])) / L) for k, q in enumerate(pts[1:-1], 1)), key=lambda x: x[1])
    return dp(pts[:i + 1], t)[:-1] + dp(pts[i:], t) if m > t else [a, b]
r = lambda pts: [[round(x), round(z)] for x, z in dp(pts)]
def area(ring): return abs(sum(ring[k][0] * ring[k - 1][1] - ring[k - 1][0] * ring[k][1] for k in range(len(ring)))) / 2
o['roads'] = [{**x, 'points': r(x['points'])} for x in o['roads'] if x['kind'] in KEEP]
o['railways'] = [r(x) for x in o['railways']]
o['water'] = [{**w, 'points': r(w['points'])} for w in o['water']]
o['areas'] = [{**a, 'rings': [r(g) for g in a['rings']]} for a in o['areas'] if area(a['rings'][0]) > (100000 if a["class"] == "meadow" else 20000)]
json.dump(o, open(p, 'w'), ensure_ascii=False, separators=(',', ':'))
print('overview', len(o['roads']), 'roads', len(o['areas']), 'areas', round(os.path.getsize(p) / 1e6, 1), 'MB')

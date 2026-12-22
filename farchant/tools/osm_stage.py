#!/usr/bin/env python3
"""OSM stage: read an OpenStreetMap .osm.pbf (e.g. Geofabrik oberbayern-latest.osm.pbf), keep the Landkreis
Garmisch-Partenkirchen area, and write one world.json per 1 km grid cell that contains buildings, plus
overview.json (whole area, decimated, for the map / teleport list / location readout) and cells.json.

usage: python3 -I osm_stage.py INPUT.osm.pbf OUT_DATA_DIR [LAT0,LAT1,LON0,LON1]
Data (c) OpenStreetMap contributors, ODbL.
"""
import sys, os, json, math, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import frame
import osmium

src, out = sys.argv[1], sys.argv[2]
LAT0, LAT1, LON0, LON1 = 47.30, 47.82, 10.70, 11.52      # generous box around the Landkreis
BOX = [float(v) for v in sys.argv[3].split(',')] if len(sys.argv) > 3 else None   # optional LAT0,LAT1,LON0,LON1: keep this box instead of the Landkreis
if BOX: LAT0, LAT1, LON0, LON1 = BOX

ROAD = {'motorway': (9, 0, 'road'), 'trunk': (8, 1.8, 'road'), 'primary': (8, 1.8, 'road'), 'secondary': (7, 1.8, 'road'), 'tertiary': (6.5, 1.8, 'road'),
        'motorway_link': (5, 0, 'road'), 'trunk_link': (5, 0, 'road'), 'primary_link': (5, 0, 'road'), 'secondary_link': (5, 0, 'road'),
        'residential': (5.5, 1.6, 'road'), 'unclassified': (4.5, 0, 'road'), 'living_street': (4.5, 0, 'road'),
        'service': (3.5, 0, 'road'), 'track': (2.8, 0, 'track'), 'footway': (1.6, 0, 'path'), 'path': (1.2, 0, 'path'), 'bridleway': (1.5, 0, 'path'),
        'cycleway': (2.2, 0, 'path'), 'steps': (1.5, 0, 'path'), 'pedestrian': (3, 0, 'path')}
NODE_KIND = [(('amenity', 'bench'), 'bench'), (('amenity', 'waste_basket'), 'bin'), (('emergency', 'fire_hydrant'), 'hydrant'), (('amenity', 'post_box'), 'postbox'),
             (('amenity', 'vending_machine'), 'vending'), (('amenity', 'drinking_water'), 'water'), (('amenity', 'bicycle_parking'), 'bikes'), (('amenity', 'fountain'), 'fountain'),
             (('amenity', 'shelter'), 'shelter'), (('leisure', 'picnic_table'), 'picnic'), (('information', 'guidepost'), 'guidepost'), (('information', 'board'), 'board'),
             (('information', 'map'), 'board'), (('historic', 'wayside_shrine'), 'shrine'), (('historic', 'wayside_cross'), 'cross'), (('natural', 'stone'), 'stone'),
             (('power', 'pole'), 'pole'), (('power', 'tower'), 'tower'), (('barrier', 'gate'), 'gate'), (('highway', 'crossing'), 'crossing'), (('amenity', 'charging_station'), 'charger'),
             (('leisure', 'outdoor_seating'), 'seating'), (('amenity', 'lounger'), 'lounger')]
PLACE = {('amenity', 'school'): 'school', ('amenity', 'kindergarten'): 'school', ('amenity', 'place_of_worship'): 'church', ('amenity', 'townhall'): 'townhall',
         ('amenity', 'fire_station'): 'service', ('amenity', 'post_office'): 'service', ('amenity', 'library'): 'service', ('railway', 'station'): 'station',
         ('railway', 'halt'): 'station', ('tourism', 'hotel'): 'hotel', ('amenity', 'restaurant'): 'food', ('amenity', 'cafe'): 'food', ('shop', 'supermarket'): 'shop',
         ('leisure', 'sports_centre'): 'sport', ('leisure', 'swimming_pool'): 'sport', ('tourism', 'viewpoint'): 'viewpoint', ('tourism', 'museum'): 'sight',
         ('tourism', 'attraction'): 'sight', ('amenity', 'theatre'): 'sight', ('amenity', 'hospital'): 'service', ('amenity', 'bus_station'): 'station',
         ('leisure', 'stadium'): 'sport', ('tourism', 'gallery'): 'sight', ('natural', 'peak'): 'peak', ('tourism', 'alpine_hut'): 'hut'}

RANK = {'city': 0, 'town': 1, 'village': 2, 'suburb': 3, 'hamlet': 4, 'quarter': 4, 'neighbourhood': 5, 'isolated_dwelling': 5}   # map label priority
def place_kind(t):
    if t.get('place') in RANK: return 'area'
    if t.get('place') == 'square': return 'square'
    for (k, v), kind in PLACE.items():
        if t.get(k) == v: return kind
def area_class(t):
    if t.get('landuse') == 'forest' or t.get('natural') == 'wood': return 'forest'
    if t.get('natural') == 'water' or t.get('landuse') == 'basin' or t.get('waterway') == 'riverbank': return 'water'
    if t.get('landuse') in ('meadow', 'grass', 'farmland', 'orchard', 'village_green', 'recreation_ground') or t.get('natural') in ('grassland',): return 'meadow'
    if t.get('natural') in ('bare_rock', 'scree'): return 'rock'
    if t.get('leisure') == 'pitch': return 'pitch'
    if t.get('leisure') == 'playground': return 'playground'
    if t.get('railway') == 'platform' or t.get('man_made') == 'platform': return 'platform'
    if t.get('leisure') == 'park': return 'park'
    if t.get('landuse') == 'residential': return 'residential'

inbox = lambda lat, lon: LAT0 <= lat <= LAT1 and LON0 <= lon <= LON1
P = lambda loc: frame.latlon_to_local(loc.lat, loc.lon)

roads, buildings, rails, water, barriers, parking, power, areas, nodes_feat, places, boundary = [], [], [], [], [], [], [], [], [], [], []

class H(osmium.SimpleHandler):
    def node(self, n):
        if not n.tags or not n.location.valid() or not inbox(n.location.lat, n.location.lon): return
        t = {k: v for k, v in n.tags}; p = P(n.location)
        kd = place_kind(t)
        if kd and t.get('name'): places.append({'name': t['name'], 'kind': kd, 'p': list(p), **({'rank': RANK[t['place']]} if kd == 'area' else {})})
        if t.get('highway') == 'street_lamp': nodes_feat.append(('lamp', p, t)); return
        if t.get('natural') == 'tree': nodes_feat.append(('tree', p, t)); return
        if t.get('highway') == 'bus_stop': nodes_feat.append(('bus', p, t)); return
        for (k, v), kind in NODE_KIND:
            if t.get(k) == v: nodes_feat.append((kind, p, t)); return
    def way(self, w):
        t = {k: v for k, v in w.tags}
        if not t: return
        try: locs = [(nd.location.lat, nd.location.lon) for nd in w.nodes]
        except osmium.InvalidLocationError: return
        if not locs or not any(inbox(a, b) for a, b in locs): return
        pts = [frame.latlon_to_local(a, b) for a, b in locs]; closed = w.nodes[0].ref == w.nodes[-1].ref
        hw = t.get('highway')
        if hw in ROAD and t.get('tunnel') not in ('yes', 'building_passage'):
            width, sw, style = ROAD[hw]
            if 'width' in t:
                try: width = float(t['width'].split()[0].replace(',', '.'))
                except ValueError: pass
            if t.get('sidewalk') in ('both', 'left', 'right', 'yes'): sw = max(sw, 1.6)
            if t.get('sidewalk') == 'no': sw = 0
            roads.append({'id': f'way/{w.id}', 'name': t.get('name', ''), 'kind': hw, 'style': style, 'width': width, 'sidewalk': sw, 'surface': t.get('surface', ''), 'points': pts})
        elif 'building' in t and closed and len(pts) >= 4:
            b = {'id': f'way/{w.id}', 'kind': t['building'], 'footprint': [list(p) for p in pts[:-1]]}
            for k in ('name', 'addr:street', 'addr:housenumber', 'amenity', 'shop', 'tourism', 'building:colour', 'roof:colour', 'building:material', 'roof:material', 'roof:shape', 'building:levels', 'height'):
                if k in t: b[k] = t[k]
            buildings.append(b)
        elif t.get('railway') in ('rail', 'light_rail', 'narrow_gauge') and t.get('tunnel') != 'yes':
            rails.append(pts)
        elif t.get('waterway') in ('river', 'stream', 'canal', 'ditch', 'drain') and t.get('tunnel') != 'culvert':
            water.append({'name': t.get('name', ''), 'kind': t['waterway'], 'points': pts})
        if t.get('barrier') in ('wall', 'fence', 'hedge', 'retaining_wall', 'guard_rail'):
            try: hh = float(t['height'].split()[0]) if 'height' in t else None
            except ValueError: hh = None
            barriers.append({'kind': t['barrier'], 'height': hh, 'material': t.get('material', t.get('fence_type', '')), 'points': pts})
        if t.get('amenity') in ('parking', 'parking_space') and closed:
            parking.append({'kind': 'space' if t['amenity'] == 'parking_space' else 'lot', 'points': [list(p) for p in pts[:-1]]})
        if t.get('power') in ('minor_line', 'line'):
            power.append({'kind': t['power'], 'points': pts})
        kd = place_kind(t)
        if kd and (t.get('name') or kd in ('church', 'school', 'townhall')) and kd != 'area':
            c = (round(sum(q[0] for q in pts) / len(pts), 1), round(sum(q[1] for q in pts) / len(pts), 1))
            places.append({'name': t.get('name') or {'church': 'Kirche', 'school': 'Schule', 'townhall': 'Rathaus'}[kd], 'kind': kd, 'p': list(c)})
    def area(self, a):
        t = {k: v for k, v in a.tags}
        if t.get('boundary') == 'administrative' and t.get('admin_level') == '6' and 'Garmisch' in t.get('name', ''):
            for o in a.outer_rings(): boundary.append([(n.lat, n.lon) for n in o])
            return
        if t.get('name') and (t.get('place') == 'square' or t.get('highway') == 'pedestrian'):      # named squares
            try: q = [(n.lat, n.lon) for n in next(iter(a.outer_rings()))]
            except osmium.InvalidLocationError: q = []
            if q and inbox(*q[0]): places.append({'name': t['name'], 'kind': 'square', 'p': list(frame.latlon_to_local(sum(v[0] for v in q) / len(q), sum(v[1] for v in q) / len(q)))})
        c = area_class(t)
        if not c or 'building' in t: return
        for o in a.outer_rings():
            try: ring = [(n.lat, n.lon) for n in o]
            except osmium.InvalidLocationError: continue
            if not any(inbox(la, lo) for la, lo in ring): continue
            rings = [[list(frame.latlon_to_local(la, lo)) for la, lo in ring[:-1]]]
            for inn in a.inner_rings(o):
                try: rings.append([list(frame.latlon_to_local(n.lat, n.lon)) for n in inn][:-1])
                except osmium.InvalidLocationError: pass
            areas.append({'class': c, 'name': t.get('name', ''), 'rings': rings})

print('reading', src, flush=True)
H().apply_file(src, locations=True, idx='flex_mem')
print('roads', len(roads), 'buildings', len(buildings), 'areas', len(areas), 'places', len(places), 'boundary rings', len(boundary), flush=True)

# ---- Landkreis polygon (local frame) ----
ring = max(boundary, key=len) if boundary and not BOX else None
poly = [frame.latlon_to_local(la, lo) for la, lo in ring] if ring else None
def in_poly(x, z, r=poly):
    c = False
    for i in range(len(r)):
        a, b = r[i], r[i - 1]
        if (a[1] > z) != (b[1] > z) and x < (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]) + a[0]: c = not c
    return c
if poly:
    xs = [p[0] for p in poly]; zs = [p[1] for p in poly]; bbox = [min(xs), max(xs), min(zs), max(zs)]
elif BOX:
    cs = [frame.latlon_to_local(la, lo) for la in (LAT0, LAT1) for lo in (LON0, LON1)]
    bbox = [min(c[0] for c in cs), max(c[0] for c in cs), min(c[1] for c in cs), max(c[1] for c in cs)]
else:
    bbox = [-30000, 30000, -30000, 30000]
print('landkreis bbox (local m):', [round(v) for v in bbox], flush=True)

# ---- cells: every 1 km square with at least one building inside the Landkreis ----
cent = lambda fp: (sum(p[0] for p in fp) / len(fp), sum(p[1] for p in fp) / len(fp))
cellb = collections.defaultdict(list)
for b in buildings:
    cx, cz = cent(b['footprint'])
    if poly and not in_poly(cx, cz): continue
    cellb[frame.cell_of(cx, cz)].append(b)
cells = sorted(cellb)
cellset = set(cells)
print('cells with buildings:', len(cells), 'buildings inside:', sum(len(v) for v in cellb.values()), flush=True)

def runs_for(pts, key):
    """split a polyline into the runs whose points fall in cell `key`, keeping one extra point on each side so neighbouring cells join up."""
    flags = [frame.cell_of(p[0], p[1]) == key for p in pts]; out = []; i = 0; n = len(pts)
    while i < n:
        if flags[i]:
            j = i
            while j + 1 < n and flags[j + 1]: j += 1
            out.append([list(p) for p in pts[max(0, i - 1):min(n - 1, j + 1) + 1]]); i = j + 1
        else: i += 1
    return [r for r in out if len(r) > 1]
def cells_touched(pts):
    return {frame.cell_of(p[0], p[1]) for p in pts} & cellset
def bb(pts):
    xs = [p[0] for p in pts]; zs = [p[1] for p in pts]; return min(xs), max(xs), min(zs), max(zs)

W = {c: {'roads': [], 'buildings': cellb[c], 'railways': [], 'water': [], 'areas': [], 'places': [], 'barriers': [], 'parking': [], 'power': [], 'furniture': [], 'lamps': [], 'trees': [], 'bus_stops': []} for c in cells}
for r in roads:
    for c in cells_touched(r['points']):
        for k, run in enumerate(runs_for(r['points'], c)): W[c]['roads'].append({**r, 'id': r['id'] + (f'#{k}' if k else ''), 'points': run})
for p in rails:
    for c in cells_touched(p):
        W[c]['railways'] += runs_for(p, c)
for wv in water:
    for c in cells_touched(wv['points']):
        W[c]['water'] += [{**wv, 'points': run} for run in runs_for(wv['points'], c)]
for bar in barriers:
    for c in cells_touched(bar['points']):
        W[c]['barriers'] += [{**bar, 'points': run} for run in runs_for(bar['points'], c)]
for pw in power:
    for c in cells_touched(pw['points']):
        W[c]['power'] += [{**pw, 'points': run} for run in runs_for(pw['points'], c)]
for pk in parking:
    c = frame.cell_of(*cent(pk['points']))
    if c in cellset: W[c]['parking'].append(pk)
for a in areas:      # an area goes to every cell its bounding box overlaps (land-cover colours are de-duplicated in the engine)
    x0, x1, z0, z1 = bb(a['rings'][0])
    if (x1 - x0) * (z1 - z0) > 4e7: continue      # skip huge polygons per cell; they are in the overview
    for i in range(frame.cell_of(x0, 0)[0] - 1, frame.cell_of(x1, 0)[0] + 2):
        for j in range(frame.cell_of(0, z0)[1] - 1, frame.cell_of(0, z1)[1] + 2):
            if (i, j) in cellset: W[(i, j)]['areas'].append(a)
for kind, p, t in nodes_feat:
    c = frame.cell_of(*p)
    if c not in cellset: continue
    if kind == 'lamp': W[c]['lamps'].append(list(p))
    elif kind == 'tree': W[c]['trees'].append(list(p))
    elif kind == 'bus': W[c]['bus_stops'].append({'p': list(p), 'name': t.get('name', '')})
    else:
        f = {'k': kind, 'p': list(p)}
        if 'direction' in t: f['dir'] = t['direction']
        if kind in ('guidepost', 'board') and t.get('name'): f['name'] = t['name']
        W[c]['furniture'].append(f)
kept = []
for p in places:
    if not any(q['name'] == p['name'] and math.hypot(q['p'][0] - p['p'][0], q['p'][1] - p['p'][1]) < 120 for q in kept): kept.append(p)
places = kept
for p in places:
    c = frame.cell_of(*p['p'])
    if c in cellset: W[c]['places'].append(p)

# ---- names for cells: nearest settlement ----
settle = [p for p in places if p['kind'] == 'area']
def cell_name(c):
    x, z = c[0] * frame.CELL, c[1] * frame.CELL
    best = min(settle, key=lambda p: math.hypot(p['p'][0] - x, p['p'][1] - z)) if settle else None
    return best['name'] if best else f'Cell {c}'

os.makedirs(os.path.join(out, 'packs'), exist_ok=True)
meta = {'source': 'OpenStreetMap contributors (ODbL), Geofabrik extract', 'frame': 'EPSG:25832 minus (E0=%s, N0=%s); x east, z south, y = elevation - %s m' % (frame.E0, frame.N0, frame.Z_REF)}
cellinfo = []
for c in cells:
    cid = frame.cell_id(*c); d = os.path.join(out, 'packs', cid); os.makedirs(d, exist_ok=True)
    w = W[c]; w['roads'].sort(key=lambda r: r['name'] != 'Schulstraße')
    json.dump({'meta': {**meta, 'pack': cid}, **w}, open(os.path.join(d, 'world.json'), 'w'), ensure_ascii=False, separators=(',', ':'))
    cellinfo.append({'id': cid, 'i': c[0], 'j': c[1], 'name': cell_name(c), 'buildings': len(w['buildings']), 'schul': any(r['name'] == 'Schulstraße' for r in w['roads']) and c == (0, 0)})

# ---- overview: decimated whole-area layers ----
def decimate(pts, step):
    if len(pts) < 3: return [list(p) for p in pts]
    o = [pts[0]]
    for p in pts[1:-1]:
        if math.hypot(p[0] - o[-1][0], p[1] - o[-1][1]) >= step: o.append(p)
    o.append(pts[-1]); return [list(p) for p in o]
ov_roads = [{**r, 'points': decimate(r['points'], 10)} for r in roads if r['style'] != 'path' or r['name']]
ov_areas = []
for a in areas:
    if a['class'] not in ('forest', 'water', 'meadow', 'rock'): continue
    x0, x1, z0, z1 = bb(a['rings'][0])
    if (x1 - x0) * (z1 - z0) < 2e4: continue
    ov_areas.append({'class': a['class'], 'name': a['name'], 'rings': [decimate(r, 25) for r in a['rings']]})
ov = {'meta': {**meta, 'pack': 'overview'}, 'roads': ov_roads, 'railways': [decimate(p, 15) for p in rails], 'water': [{**w, 'points': decimate(w['points'], 15)} for w in water if w['kind'] in ('river', 'stream', 'canal')],
      'areas': ov_areas, 'places': places, 'buildings': []}
json.dump(ov, open(os.path.join(out, 'overview.json'), 'w'), ensure_ascii=False, separators=(',', ':'))
json.dump({'bbox': bbox, 'poly': poly, 'cells': cellinfo}, open(os.path.join(out, 'cells.json'), 'w'), ensure_ascii=False)
print('wrote', len(cells), 'cells; overview roads', len(ov_roads), 'areas', len(ov_areas), 'places', len(places), flush=True)

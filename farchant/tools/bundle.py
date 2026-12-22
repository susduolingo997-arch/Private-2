#!/usr/bin/env python3
"""Pack SITE/data/packs/<cell>/*.gz.txt into SITE_OUT/data/bundles/*.json and add a fetch shim to index.html,
so the whole site fits a host that limits the number of files (512) and the size of one file.
Cells are grouped by a quadtree: an 8x8 km block becomes one bundle unless it is over MAX_MB, in which case it
is split into four, down to single cells. data/bundles/index.json maps each cell to its bundle.
usage: python3 -I bundle.py SITE_DIR SITE_OUT_DIR [MAX_MB]"""
import sys, os, json, shutil, collections
site, out = sys.argv[1], sys.argv[2]
MAX = float(sys.argv[3]) * 1e6 if len(sys.argv) > 3 else 12e6
TOP = 8
shutil.rmtree(out, ignore_errors=True); os.makedirs(os.path.join(out, 'data', 'bundles'))
for f in os.listdir(os.path.join(site, 'data')):
    if f.endswith('.gz.txt'): shutil.copy(os.path.join(site, 'data', f), os.path.join(out, 'data', f))
num = lambda s: -int(s[1:]) if s.startswith('m') else int(s)
pk = os.path.join(site, 'data', 'packs')
cells = {}
for cell in os.listdir(pk):
    i, j = (num(s) for s in cell[1:].split('_'))
    files = {f: os.path.join(pk, cell, f) for f in os.listdir(os.path.join(pk, cell))}
    cells[cell] = (i, j, files, sum(os.path.getsize(p) for p in files.values()))
index, nb = {}, [0]
def emit(members, name):
    data = {}
    for c in members:
        for f, p in cells[c][2].items(): data[f'{c}/{f}'] = open(p).read().strip()
    json.dump(data, open(os.path.join(out, 'data', 'bundles', name + '.json'), 'w'), separators=(',', ':'))
    for c in members: index[c] = name
    nb[0] += 1
def place(members, size, i0, j0):
    total = sum(cells[c][3] for c in members)
    if total <= MAX or size == 1:
        emit(members, f"q{size}_{i0}_{j0}".replace('-', 'm')); return
    h = size // 2; quads = collections.defaultdict(list)
    for c in members: quads[(cells[c][0] >= i0 + h, cells[c][1] >= j0 + h)].append(c)
    for (di, dj), m in quads.items(): place(m, h, i0 + h * di, j0 + h * dj)
blocks = collections.defaultdict(list)
for c, (i, j, _, _) in cells.items(): blocks[(i // TOP * TOP, j // TOP * TOP)].append(c)
for (i0, j0), m in blocks.items(): place(m, TOP, i0, j0)
json.dump(index, open(os.path.join(out, 'data', 'bundles', 'index.json'), 'w'), separators=(',', ':'))
shim = """<script>{const F=window.fetch.bind(window),C={};let I=null;
window.fetch=function(u,o){const m=typeof u=='string'&&u.match(/data\\/packs\\/(c[m\\d]+_[m\\d]+)\\/([^?]+)\\.gz\\.txt/);
if(!m)return F(u,o);I=I||F('./data/bundles/index.json').then(r=>{if(!r.ok)throw new Error('bundle index '+r.status);return r.json()});
return I.then(ix=>{const k=ix[m[1]];if(!k)return new Response('',{status:404});
C[k]=C[k]||F('./data/bundles/'+k+'.json').then(r=>{if(!r.ok){delete C[k];throw new Error(k+' '+r.status)}return r.json()});
return C[k].then(b=>{const t=b[m[1]+'/'+m[2]+'.gz.txt'];return t==null?new Response('',{status:404}):new Response(t)})})};
let w=0;setInterval(()=>{const c=document.querySelector('canvas');if(c&&innerWidth&&(c.clientWidth!==innerWidth||c.clientHeight!==innerHeight)&&w!==innerWidth+'x'+innerHeight){w=innerWidth+'x'+innerHeight;dispatchEvent(new Event('resize'))}else if(c&&c.clientWidth===innerWidth)w=0},500)}</script>"""
h = open(os.path.join(site, 'index.html')).read()
h = h.replace('<script>window.__GZTXT=1</script>', '<script>window.__GZTXT=1</script>' + shim, 1)
open(os.path.join(out, 'index.html'), 'w').write(h)
print(nb[0], 'bundles,', len(cells), 'cells')

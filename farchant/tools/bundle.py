#!/usr/bin/env python3
"""Pack SITE/data/packs/<cell>/*.gz.txt into SITE_OUT/data/bundles/*.json and add a fetch shim to index.html,
so the whole site fits a host that limits the number of files (512) and the size of one file.
Cells are taken in Z-order (so bundles stay compact on the map) and packed up to MAX_MB per bundle;
data/bundles/index.json maps each cell to its bundle. Bundles near the origin and the optional START cells come first.
usage: python3 -I bundle.py SITE_DIR SITE_OUT_DIR [MAX_MB] [START_CELL i_j ...]"""
import sys, os, json, shutil
site, out = sys.argv[1], sys.argv[2]
MAX = float(sys.argv[3]) * 1e6 if len(sys.argv) > 3 else 12e6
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
def morton(c):
    i, j = cells[c][0] + 4096, cells[c][1] + 4096
    return sum(((i >> b & 1) << (2 * b + 1)) | ((j >> b & 1) << (2 * b)) for b in range(14))
groups, size = [[]], 0
for c in sorted(cells, key=morton):      # neighbours on the map are neighbours in this order
    if groups[-1] and size + cells[c][3] > MAX: groups.append([]); size = 0
    groups[-1].append(c); size += cells[c][3]
start = [(0, 0)] + [(num(a), num(b)) for a, b in (q.split('_') for q in sys.argv[4:])]      # bundles closest to these cells get the lowest numbers
groups.sort(key=lambda g: min(abs(cells[c][0] - a) + abs(cells[c][1] - b) for c in g for a, b in start))
index = {}
for k, g in enumerate(groups):
    name = f'p{k:03d}'; data = {}
    for c in g:
        index[c] = name
        for f, p in cells[c][2].items(): data[f'{c}/{f}'] = open(p).read().strip()
    json.dump(data, open(os.path.join(out, 'data', 'bundles', name + '.json'), 'w'), separators=(',', ':'))
json.dump(index, open(os.path.join(out, 'data', 'bundles', 'index.json'), 'w'), separators=(',', ':'))
shim = """<script>{const F=window.fetch.bind(window),C={};let I=null,L=[];
window.fetch=function(u,o){const m=typeof u=='string'&&u.match(/data\\/packs\\/(c[m\\d]+_[m\\d]+)\\/([^?]+)\\.gz\\.txt/);
if(!m)return F(u,o);I=I||F('./data/bundles/index.json').then(r=>{if(!r.ok)throw new Error('bundle index '+r.status);return r.json()});
return I.then(ix=>{const k=ix[m[1]];if(!k)return new Response('',{status:404});
C[k]=C[k]||F('./data/bundles/'+k+'.json').then(r=>{if(!r.ok){delete C[k];throw new Error(k+' '+r.status)}return r.json()});
L=[k,...L.filter(q=>q!==k)];while(L.length>5)delete C[L.pop()];return C[k].then(b=>{const t=b[m[1]+'/'+m[2]+'.gz.txt'];return t==null?new Response('',{status:404}):new Response(t)})})};
let w=0;setInterval(()=>{const c=document.querySelector('canvas');if(c&&innerWidth&&(c.clientWidth!==innerWidth||c.clientHeight!==innerHeight)&&w!==innerWidth+'x'+innerHeight){w=innerWidth+'x'+innerHeight;dispatchEvent(new Event('resize'))}else if(c&&c.clientWidth===innerWidth)w=0},500)}</script>"""
h = open(os.path.join(site, 'index.html')).read()
h = h.replace('<script>window.__GZTXT=1</script>', '<script>window.__GZTXT=1</script>' + shim, 1)
open(os.path.join(out, 'index.html'), 'w').write(h)
print(len(groups), 'bundles,', len(cells), 'cells')

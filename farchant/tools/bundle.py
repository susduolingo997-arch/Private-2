#!/usr/bin/env python3
"""Pack SITE/data/packs/<cell>/*.gz.txt into SITE_OUT/data/bundles/b<I>_<J>.json (one per 2x2 km block of cells)
and add a fetch shim to index.html, so the whole site fits a host that limits the number of files.
usage: python3 -I bundle.py SITE_DIR SITE_OUT_DIR"""
import sys, os, json, shutil, re, collections
site, out = sys.argv[1], sys.argv[2]; B = 2
shutil.rmtree(out, ignore_errors=True); os.makedirs(os.path.join(out, 'data', 'bundles'))
for f in os.listdir(os.path.join(site, 'data')):
    if f.endswith('.gz.txt'): shutil.copy(os.path.join(site, 'data', f), os.path.join(out, 'data', f))
num = lambda s: -int(s[1:]) if s.startswith('m') else int(s)
groups = collections.defaultdict(dict)
pk = os.path.join(site, 'data', 'packs')
for cell in os.listdir(pk):
    i, j = (num(s) for s in cell[1:].split('_'))
    key = f"b{i // B}_{j // B}".replace('-', 'm')
    for f in os.listdir(os.path.join(pk, cell)):
        groups[key][f'{cell}/{f}'] = open(os.path.join(pk, cell, f)).read().strip()
for k, v in groups.items(): json.dump(v, open(os.path.join(out, 'data', 'bundles', k + '.json'), 'w'), separators=(',', ':'))
shim = """<script>{const B=%d,F=window.fetch.bind(window),C={},n=s=>s[0]=='m'?-+s.slice(1):+s;
window.fetch=function(u,o){const m=typeof u=='string'&&u.match(/data\\/packs\\/(c(m?\\d+)_(m?\\d+))\\/([^?]+)\\.gz\\.txt/);
if(!m)return F(u,o);const k=('b'+Math.floor(n(m[2])/B)+'_'+Math.floor(n(m[3])/B)).replace(/-/g,'m');
C[k]=C[k]||F('./data/bundles/'+k+'.json').then(r=>{if(!r.ok)throw new Error(k+' '+r.status);return r.json()});
return C[k].then(b=>{const t=b[m[1]+'/'+m[4]+'.gz.txt'];return t==null?new Response('',{status:404}):new Response(t)})};
let w=0;setInterval(()=>{const c=document.querySelector('canvas');if(c&&innerWidth&&(c.clientWidth!==innerWidth||c.clientHeight!==innerHeight)&&w!==innerWidth+'x'+innerHeight){w=innerWidth+'x'+innerHeight;dispatchEvent(new Event('resize'))}else if(c&&c.clientWidth===innerWidth)w=0},500)}</script>""" % B
h = open(os.path.join(site, 'index.html')).read()
h = h.replace('<script>window.__GZTXT=1</script>', '<script>window.__GZTXT=1</script>' + shim, 1)
open(os.path.join(out, 'index.html'), 'w').write(h)
print(len(groups), 'bundles')

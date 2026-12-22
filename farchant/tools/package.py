#!/usr/bin/env python3
"""Turn a data dir (manifest.json, overview.json, terrain*.{json,bin}, packs/*/...) into SITE/data/**.gz.txt
(gzip + base64 text: the form the engine fetches when window.__GZTXT is set).
usage: python3 -I package.py DATA_DIR SITE_DIR"""
import sys, os, gzip, base64, shutil, multiprocessing as mp
data, site = sys.argv[1], sys.argv[2]
out = os.path.join(site, 'data')
def pack(rel):
    b = base64.b64encode(gzip.compress(open(os.path.join(data, rel), 'rb').read(), 9, mtime=0))
    open(os.path.join(out, rel + '.gz.txt'), 'wb').write(b); return len(b)
if __name__ == '__main__':
    shutil.rmtree(out, ignore_errors=True)
    rels = [os.path.relpath(os.path.join(dp, f), data) for dp, _, fn in os.walk(data) for f in fn if f.endswith(('.json', '.bin')) and f != 'cells.json']
    for d in {os.path.dirname(r) for r in rels}: os.makedirs(os.path.join(out, d), exist_ok=True)
    with mp.Pool() as pool: sizes = pool.map(pack, rels, chunksize=16)
    print(len(sizes), 'files', round(sum(sizes) / 1e6, 1), 'MB')

#!/usr/bin/env python3
"""Turn a data dir (manifest.json, overview.json, terrain*.{json,bin}, packs/*/...) into SITE/data/**.gz.txt
(gzip + base64 text: the form the engine fetches when window.__GZTXT is set).
usage: python3 -I package.py DATA_DIR SITE_DIR"""
import sys, os, gzip, base64, shutil
data, site = sys.argv[1], sys.argv[2]
out = os.path.join(site, 'data'); shutil.rmtree(out, ignore_errors=True); n = tot = 0
for dp, dn, fn in os.walk(data):
    for f in fn:
        if not f.endswith(('.json', '.bin')) or f == 'cells.json': continue
        rel = os.path.relpath(os.path.join(dp, f), data); t = os.path.join(out, rel + '.gz.txt'); os.makedirs(os.path.dirname(t), exist_ok=True)
        b = base64.b64encode(gzip.compress(open(os.path.join(dp, f), 'rb').read(), 9, mtime=0)); open(t, 'wb').write(b); n += 1; tot += len(b)
print(n, 'files', round(tot / 1e6, 1), 'MB')

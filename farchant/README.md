# Farchant Walking Simulator (restored)

First-person walk through Farchant, Burgrain, Garmisch-Partenkirchen, Oberau and Eschenlohe,
built from LDBV Bayern LoD2 buildings + DGM1 terrain (CC BY 4.0) and OpenStreetMap (ODbL).

`site/` is the deployable app: `index.html` (bundled engine, three.js inside) and `data/**/*.gz.txt`
(gzip+base64 data packs, 21 regions). Serve `site/` with any static server: `cd site && python3 -m http.server`.

Restored from the published Artifact after the original source was lost with a container.

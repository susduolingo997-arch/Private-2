/* Reader for tools/compact.py: window.__cell(name) returns {world, lod2, terrain} for one cell. */
{
const CLASSES = ['forest', 'meadow', 'park', 'pitch', 'playground', 'water'], bundles = {}, cells = {};
let recent = [], index = null;
const getJSON = async u => { const r = await fetch(u); if (!r.ok) throw new Error(u + ' ' + r.status); return r.json(); };
const hash = (a, b) => { const v = Math.sin(a * 12.9898 + b * 78.233) * 43758.5453; return v - Math.floor(v); };

function decode(buf) {
  let p = 0; const uv = () => { let r = 0, m = 1, b; do { b = buf[p++]; r += (b & 127) * m; m *= 128; } while (b > 127); return r; };
  const len = []; for (let i = 0; i < 20; i++) len.push(uv());
  const misc = JSON.parse(new TextDecoder().decode(buf.subarray(p, p + len[0]))); p += len[0];
  const S = len.slice(1).map(n => { let q = p; p += n; return () => { let r = 0, m = 1, b; do { b = buf[q++]; r += (b & 127) * m; m *= 128; } while (b > 127); return r; }; });
  const [counts, nv, xzref, xz, yref, ys, ntri, idx, nfp, fpref, base, eave, flag, road, rn, rxz, an, axz, ter] = S;
  const s = f => { const v = f(); return v & 1 ? -(v + 1) / 2 : v / 2; };
  return { misc, counts, nv, xzref, xz, yref, ys, ntri, idx, nfp, fpref, base, eave, flag, road, rn, rxz, an, axz, ter, s };
}

function near(x, z, g, keep) {                       /* squared distance to the nearest road piece */
  let d = 1e18; const all = keep ? new Float64Array(g.length / 5) : null;
  for (let i = 0; i < g.length; i += 5) {
    const ex = x - g[i], ez = z - g[i + 1], dx = g[i + 2], dz = g[i + 3]; let k = (ex * dx + ez * dz) / g[i + 4]; k = k < 0 ? 0 : k > 1 ? 1 : k;
    const rx = ex - k * dx, rz = ez - k * dz, q = rx * rx + rz * rz; if (q < d) d = q; if (keep) all[i / 5] = q;
  }
  return { d, all };
}
function facade(b, segs) {
  /* windows, door and chimney from the walls (floor count, base and eave are surveyed; spacing is generic) */
  const H = b.eave - b.base, V = b.v, W = b.wi; if (H < 2.3) return;
  const nF = b.storeys || Math.max(1, Math.round(H / 2.9)), fh = H / nF, faces = []; let g = null;
  for (let t = 0; t < W.length; t += 3) {            /* consecutive triangles in one plane form a wall */
    const i = W[t] * 3, j = W[t + 1] * 3, k = W[t + 2] * 3;
    const ax = V[j] - V[i], ay = V[j + 1] - V[i + 1], az = V[j + 2] - V[i + 2], bx = V[k] - V[i], by = V[k + 1] - V[i + 1], bz = V[k + 2] - V[i + 2];
    const n = [ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx], l = Math.hypot(...n); if (l < 1e-6) continue;
    const shared = g && ((g.s.has(i) ? 1 : 0) + (g.s.has(j) ? 1 : 0) + (g.s.has(k) ? 1 : 0)) > 1;
    const flat = shared && [i, j, k].every(q => Math.abs((V[q] - g.o[0]) * g.n[0] + (V[q + 1] - g.o[1]) * g.n[1] + (V[q + 2] - g.o[2]) * g.n[2]) < .12);
    if (!flat) faces.push(g = { s: new Set(), t: [], o: [V[i], V[i + 1], V[i + 2]], n: n.map(q => q / l), l });
    else if (l > g.l) { g.l = l; g.n = n.map(q => q / l); g.o = [V[i], V[i + 1], V[i + 2]]; }
    g.s.add(i).add(j).add(k); g.t.push(i, j, k);
  }
  const F = []; let door = null, best = 1e9; const bx = b.fp.reduce((a, q) => a + q[0], 0) / b.fp.length, bz = b.fp.reduce((a, q) => a + q[1], 0) / b.fp.length;
  let cand = null; const around = () => {           /* only road pieces that can be the nearest for some wall of this building */
    let R = 0; for (let i = 0; i < V.length; i += 3) R = Math.max(R, Math.hypot(V[i] - bx, V[i + 2] - bz));
    const { d, all } = near(bx, bz, segs, true), lim = Math.sqrt(d) + 2 * R + .01, out = [];
    for (let i = 0; i < all.length; i++) if (Math.sqrt(all[i]) <= lim) for (let k = 0; k < 5; k++) out.push(segs[i * 5 + k]);
    return Float64Array.from(out);
  };
  for (const f of faces) {
    if (Math.abs(f.n[1]) > .15) continue;
    let nx = f.n[0], nz = f.n[2]; const l = Math.hypot(nx, nz), c = [0, 0]; nx /= l; nz /= l;
    for (const q of f.s) { c[0] += V[q] / f.s.size; c[1] += V[q + 2] / f.s.size; }
    if (nx * (c[0] - bx) + nz * (c[1] - bz) < 0) { nx = -nx; nz = -nz; }
    const tx = -nz, tz = nx, u = q => (V[q] - f.o[0]) * tx + (V[q + 2] - f.o[2]) * tz; let lo = 1e9, hi = -1e9;
    for (const q of f.s) { const a = u(q); lo = Math.min(lo, a); hi = Math.max(hi, a); }
    if (hi - lo < 2.2) continue;
    const w = { nx, nz, tx, tz, o: f.o, lo, hi, T: f.t.map(q => [u(q), V[q + 1]]) }; F.push(w);
    if (hi - lo >= 3) { const d = near(c[0], c[1], cand || (cand = around())).d; if (d < best) { best = d; door = w; } }
  }
  const inside = (T, x, y) => { for (let i = 0; i < T.length; i += 3) { const [a, c, d] = [T[i], T[i + 1], T[i + 2]], s1 = (c[0] - a[0]) * (y - a[1]) - (c[1] - a[1]) * (x - a[0]), s2 = (d[0] - c[0]) * (y - c[1]) - (d[1] - c[1]) * (x - c[0]), s3 = (a[0] - d[0]) * (y - d[1]) - (a[1] - d[1]) * (x - d[0]); if (s1 >= 0 && s2 >= 0 && s3 >= 0 || s1 <= 0 && s2 <= 0 && s3 <= 0) return true; } return false; };
  const win = [];
  for (const f of F) {
    const w = f.hi - f.lo, n = Math.floor((w - 1.2) / 2.6) + 1, mid = (f.lo + f.hi) / 2; let du = null;
    const at = (u, y) => [f.o[0] + f.tx * u + f.nx * .03, y, f.o[2] + f.tz * u + f.nz * .03, f.nx, f.nz];
    if (f === door) { du = mid + (hash(bx, bz) - .5) * (w - 2.4) * .6; b.door = at(du, b.base + 1.05); }
    for (let i = 0; i < n; i++) { const u = mid + (i - (n - 1) / 2) * 2.6; for (let k = 0; k < nF; k++) { const y = b.base + k * fh + 1.5; if (!k && du !== null && Math.abs(u - du) < 1.5) continue; if (inside(f.T, u - .75, y - .8) && inside(f.T, u + .75, y - .8) && inside(f.T, u - .75, y + .8) && inside(f.T, u + .75, y + .8)) win.push(...at(u, y)); } }
  }
  if (win.length) b.win = win;
  if (b.chimney && hash(bz, bx) < .59 && b.ri.length) {
    let top = -1e9; for (const i of b.ri) top = Math.max(top, V[i * 3 + 1]);
    const r = [...new Set(b.ri)].filter(i => V[i * 3 + 1] > top - .15).map(i => [V[i * 3], V[i * 3 + 2]]).sort((p, q) => p[0] - q[0]), a = r[0]; let e = a, m = 0;
    for (const q of r) { const d = Math.hypot(q[0] - a[0], q[1] - a[1]); if (d > m) { m = d; e = q; } }
    if (m >= 3) { const k = .3 + hash(bx, bx) * .2; b.chim = [a[0] + (e[0] - a[0]) * k, top - .3, a[1] + (e[1] - a[1]) * k]; }
  }
}

function build(name, D) {
  const num = t => t[0] === 'm' ? -t.slice(1) : +t, [ci, cj] = name.slice(1).split('_').map(num), ox = ci * 1000, oz = cj * 1000, { misc, s } = D;
  /* buildings */
  const B = []; let px = 0, pz = 0, pb = 0;
  for (let n = D.counts(), k = 0; k < n; k++) {
    const nv = D.nv(), nw = D.ntri(), nr = D.ntri(), base = pb += s(D.base), eave = base + s(D.eave), X = [], Y = [base, eave], v = new Array(nv * 3);
    const ref = f => { const r = f(); if (r) return X[X.length - r]; X.push([(px += s(D.xz)) / 20 + ox, (pz += s(D.xz)) / 20 + oz]); return X[X.length - 1]; };
    for (let i = 0; i < nv; i++) { const q = ref(D.xzref), r = D.yref(); let y; if (r) y = Y[r - 1]; else Y.push(y = base + s(D.ys)); v[i * 3] = q[0]; v[i * 3 + 1] = y / 20; v[i * 3 + 2] = q[1]; }
    let hw = 0; const tri = m => Array.from({ length: m * 3 }, () => { const i = hw - D.idx(); if (i === hw) hw++; return i; }), wi = tri(nw), ri = tri(nr);
    const fp = Array.from({ length: D.nfp() }, () => ref(D.fpref)), f = D.flag(), c = misc.col && misc.col[k];
    const b = { fp, v, wi, ri, base: base / 20, eave: eave / 20, storeys: f >> 3, roofType: f & 1 ? '1000' : '', facade: f & 2, chimney: f & 4 };
    if (c) { if (c[0]) b['osm:building:colour'] = c[0]; if (c[1]) b['osm:roof:colour'] = c[1]; }
    B.push(b);
  }
  /* roads and areas */
  const st = [0, 0], line = (n, f, q) => Array.from({ length: n }, () => [(st[0] += s(f)) / q + ox, (st[1] += s(f)) / q + oz]);
  const roads = []; for (let n = D.counts(), k = 0; k < n; k++) { const t = misc.types[D.road()], nm = misc.names[D.road()]; roads.push({ kind: t[0], style: t[1], width: t[2], sidewalk: t[3], surface: t[4], name: nm, points: line(D.rn(), D.rxz, 10) }); }
  st[0] = st[1] = 0; const areas = [];
  for (let n = D.counts(), k = 0; k < n; k++) { const c = CLASSES[D.an()], m = D.an(); areas.push({ class: c, name: '', rings: Array.from({ length: m }, () => line(D.an(), D.axz, 2)) }); }
  const segs = []; for (const r of roads) if (r.style === 'road') for (let i = 1; i < r.points.length; i++) { const a = r.points[i - 1], b = r.points[i], x = b[0] - a[0], z = b[1] - a[1]; segs.push(a[0], a[1], x, z, x * x + z * z || 1e-9); }
  const G = Float64Array.from(segs); for (const b of B) if (b.facade && b.eave > b.base) facade(b, G);
  /* terrain */
  const n = D.counts(), T = new Uint16Array(n * n); for (let i = 0; i < n * n; i++) { const x = i % n, z = i >= n; T[i] = s(D.ter) + (x ? T[i - 1] : 0) + (z ? T[i - n] : 0) - (x && z ? T[i - n - 1] : 0); }
  const world = { roads, areas, buildings: [] }; for (const k of ['railways', 'water', 'barriers', 'parking', 'power', 'furniture', 'lamps', 'trees', 'bus_stops']) world[k] = misc[k] || [];
  return { world, lod2: { buildings: B }, terrain: T.buffer };
}

async function load(name) {
  index = index || getJSON('./data/bundles/index.json').catch(e => { index = null; throw e; });
  const k = (await index)[name]; if (!k) throw new Error('no data for ' + name);
  bundles[k] = bundles[k] || getJSON('./data/bundles/' + k + '.json').catch(e => { delete bundles[k]; throw e; });
  recent = [k, ...recent.filter(q => q !== k)]; while (recent.length > 5) delete bundles[recent.pop()];
  const t = atob((await bundles[k])[name]), u = new Uint8Array(t.length); for (let i = 0; i < t.length; i++) u[i] = t.charCodeAt(i);
  return build(name, decode(new Uint8Array(await new Response(new Blob([u]).stream().pipeThrough(new DecompressionStream('deflate'))).arrayBuffer())));
}
/* the engine asks for a cell's three files; they come out of one decode, kept until the last (terrain) is taken */
window.__cellFile = async path => {
  const m = path.match(/^packs\/([^/]+)\/(world\.json|lod2\.json|terrain_near\.bin)$/); if (!m) return;
  const c = cells[m[1]] = cells[m[1]] || load(m[1]); let r;
  try { r = await c; } catch (e) { delete cells[m[1]]; throw e; }
  if (m[2] === 'terrain_near.bin') delete cells[m[1]];
  return m[2] === 'world.json' ? r.world : m[2] === 'lod2.json' ? r.lod2 : r.terrain;
};
/* iPad: the canvas can start at the wrong size; nudge the engine until it matches */
let w = 0; setInterval(() => { const c = document.querySelector('canvas'); if (c && innerWidth && (c.clientWidth !== innerWidth || c.clientHeight !== innerHeight) && w !== innerWidth + 'x' + innerHeight) { w = innerWidth + 'x' + innerHeight; dispatchEvent(new Event('resize')); } else if (c && c.clientWidth === innerWidth) w = 0; }, 500);
}

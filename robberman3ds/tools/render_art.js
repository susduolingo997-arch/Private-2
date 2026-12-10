// Renders the original Gatekeep Robber Man artwork for the 3DS port.
// It loads the web game in headless Chromium, calls the game's own drawing
// functions and saves the results as PNGs plus a generated C header.
//
//   node tools/render_art.js <path to the game's index.html>
//
// Output: gfx/bg/*.png (one per level area), gfx/sprites/*.png, gfx/*.t3s,
//         source/art.h
const fs = require('fs');
const path = require('path');
const { chromium } = require('playwright');

const ROOT = path.join(__dirname, '..');
const SRC = process.argv[2];
if (!SRC) { console.error('usage: node tools/render_art.js <index.html>'); process.exit(1); }

const S = 18 / 32; // 3DS tile size / original tile size

// Every sprite is drawn into its own cell with the world origin at (ax, ay).
// The game code runs inside the page, so the recipes are strings.
const sprites = []; // {name, sheet, w, h, ax, ay, code}
function spr(sheet, name, w, h, ax, ay, code) { sprites.push({ sheet, name, w, h, ax, ay, code }); }

const SKINS = ['classic', 'ninja', 'pirate', 'disco', 'chef', 'tux', 'santa', 'gold'];
const WALK = 12;
const TWO_PI = Math.PI * 2;

// --- characters (sheet "chars")
SKINS.forEach(sk => {
	spr('chars', `robber_${sk}_idle`, 34, 42, 17, 28, `drawRobber(0,0,1,0,false,0,'${sk}')`);
	for (let f = 0; f < WALK; f++)
		spr('chars', `robber_${sk}_walk${f}`, 34, 42, 17, 28, `drawRobber(0,0,1,${(f / WALK) * (TWO_PI / 12)},true,0,'${sk}')`);
});
for (let s = 1; s <= 6; s++)
	spr('chars', `sack${s}`, 34, 42, 17, 28,
		`ctx.fillStyle='#b9823f';ctx.beginPath();ctx.arc(-9,1,7+${s}*.5,0,7);ctx.fill();ctx.fillStyle='#8a5c26';ctx.fillRect(-11,-7,4,3);ctx.fillStyle='#ffe08a';ctx.font='bold 8px Rubik,sans-serif';ctx.textAlign='center';ctx.fillText('$',-9,4)`);
for (const type of ['cop', 'guard', 'dog']) {
	const rate = type == 'dog' ? 16 : 10;
	const e = (anim, wait) => `{type:'${type}',x:0,y:0,face:1,anim:${anim},stun:0,waiting:${wait},mode:'patrol'}`;
	const fn = type == 'dog' ? 'drawDog' : 'drawCop';
	spr('chars', `${type}_idle`, 40, 42, 20, 28, `${fn}(${e(0, true)})`);
	for (let f = 0; f < WALK; f++)
		spr('chars', `${type}_walk${f}`, 40, 42, 20, 28, `${fn}(${e((f / WALK) * (TWO_PI / rate), false)})`);
}
spr('chars', 'star', 10, 10, 5, 7, `ctx.fillStyle='#ffc83d';ctx.font='9px Rubik,sans-serif';ctx.textAlign='center';ctx.fillText('★',0,3)`);
for (const [n, s, c] of [['tag_chase', '!', '#ff3b4f'], ['tag_search', '?', '#ffc83d']])
	spr('chars', n, 16, 16, 8, 12, `ctx.textAlign='center';ctx.font='bold 13px Bungee,sans-serif';ctx.lineWidth=3;ctx.strokeStyle='#000';ctx.fillStyle='${c}';ctx.strokeText('${s}',0,5);ctx.fillText('${s}',0,5)`);

// --- world objects (sheet "objects"); tile-based ones use the tile's top-left as origin
spr('objects', 'loot', 22, 26, 11, 13,
	`const x=0,y=0;shadow(x,9,8);ctx.fillStyle='#c58b42';ctx.beginPath();ctx.arc(x,y+1,8,0,7);ctx.fill();ctx.fillStyle='#9a6526';ctx.beginPath();ctx.moveTo(x-4,y-6);ctx.lineTo(x+4,y-6);ctx.lineTo(x+2,y-10);ctx.lineTo(x-2,y-10);ctx.fill();ctx.fillStyle='#ffe08a';ctx.font='bold 10px Rubik,sans-serif';ctx.textAlign='center';ctx.fillText('$',x,y+5);ctx.fillStyle='rgba(255,255,255,.65)';ctx.fillRect(x+4,y-4,2,2)`);
for (const berry of [0, 1]) {
	spr('objects', `bush${berry}`, 34, 34, 8, 8, `drawBush({x:0,y:0,s:0,rus:0,berry:${!!berry}},0,false)`);
	for (let f = 0; f < 4; f++)
		spr('objects', `bush${berry}_rus${f}`, 34, 34, 8, 8, `drawBush({x:0,y:0,s:0,rus:1,berry:${!!berry}},${(f / 4) * (TWO_PI / 45)},false)`);
}
for (const face of [1, -1]) {
	spr('objects', `eyes${face > 0 ? 'R' : 'L'}`, 34, 34, 8, 8,
		`G.P.face=${face};const x=16,y=17;ctx.fillStyle='#fff';ell(ctx,x-3,y-1,2.3,2.3);ell(ctx,x+3,y-1,2.3,2.3);ctx.fillStyle='#111';const lk=${face}*.8;circ(ctx,x-3+lk,y-1,1.1);circ(ctx,x+3+lk,y-1,1.1)`);
}
spr('objects', 'eyes_blink', 34, 34, 8, 8, `const x=16,y=17;ctx.fillStyle='#fff';ctx.fillRect(x-5,y-1,4,1);ctx.fillRect(x+1,y-1,4,1)`);
for (const fruit of [0, 1])
	spr('objects', `tree${fruit}`, 38, 42, 9, 18, `drawTree({x:0,y:0,s:0,fruit:${!!fruit}},0)`);
spr('objects', 'tree_head', 38, 42, 9, 18,
	`const hx=20,hy=-2;ctx.fillStyle='#f2c39b';circ(ctx,hx,hy,5);ctx.fillStyle='#16161e';ctx.beginPath();ctx.arc(hx,hy-1.5,5.2,Math.PI,0);ctx.fill();rr(hx-4,hy-1,9,3.2,1.5);ctx.fill();ctx.fillStyle='#fff';ctx.fillRect(hx-1,hy-.4,1.8,1.8);ctx.fillRect(hx+2,hy-.4,1.8,1.8)`);
spr('objects', 'spot', 64, 64, 32, 32,
	`const r=1.8*32,gr=ctx.createRadialGradient(0,0,4,0,0,r);gr.addColorStop(0,'rgba(255,250,200,.5)');gr.addColorStop(.75,'rgba(255,240,150,.22)');gr.addColorStop(1,'rgba(255,240,150,0)');ctx.fillStyle=gr;circ(ctx,0,0,r)`);
spr('objects', 'dronelight', 44, 44, 22, 22,
	`const g2=ctx.createRadialGradient(0,0,2,0,0,1.15*32);g2.addColorStop(0,'rgba(255,250,200,.45)');g2.addColorStop(1,'rgba(255,240,150,0)');ctx.fillStyle=g2;circ(ctx,0,0,1.15*32)`);
spr('objects', 'glow', 124, 124, 62, 62,
	`const g=ctx.createRadialGradient(0,0,0,0,0,3.4*32);g.addColorStop(0,'rgba(255,240,200,.35)');g.addColorStop(.6,'rgba(255,240,200,.18)');g.addColorStop(1,'rgba(255,240,200,0)');ctx.fillStyle=g;circ(ctx,0,0,3.4*32)`);

spr('objects', 'key', 40, 40, 11, 12, `G.keys=[{x:0,y:0,got:false}];drawKeys(0)`);

// --- getaway vehicles (sheet "vehicles"), 4 animation frames, closed/open
const VAN = `(x,y,open,t)=>{if(open){const r=15+Math.sin(t*5)*3;ctx.strokeStyle='rgba(61,220,132,.8)';ctx.lineWidth=3;ctx.beginPath();ctx.arc(x,y,r+4,0,7);ctx.stroke()}
 shadow(x,y+11,16);ctx.fillStyle='#f2f3f7';rr(x-16,y-10,32,20,5);ctx.fill();ctx.fillStyle='#2b2f45';rr(x+6,y-8,8,16,2);ctx.fill();ctx.fillStyle=open?'#3ddc84':'#ff3b4f';ctx.fillRect(x-16,y-1,22,3);
 ctx.fillStyle='rgba(255,255,255,.6)';ctx.fillRect(x+8,y-7,2,5);
 ctx.fillStyle='#111';ctx.fillRect(x-12,y+9,6,3);ctx.fillRect(x+6,y+9,6,3);ctx.fillRect(x-12,y-12,6,3);ctx.fillRect(x+6,y-12,6,3);
 if(open){ctx.fillStyle='#3ddc84';ctx.font='10px Bungee,sans-serif';ctx.textAlign='center';ctx.fillText('GO!',x,y-16+Math.sin(t*6)*2)}}`;
const VEH = { train: `(x,y,open,t)=>{G.state='play';drawTrain(x,y,t)}`, van: VAN, heli: 'drawHeli', jet: 'drawJet', moto: 'drawMoto', truck: 'drawTruck', balloon: 'drawBalloon', treasure: `(x,y,open,t)=>drawTreasure(x,y,t)` };
for (const [k, fn] of Object.entries(VEH))
	for (const open of [0, 1])
		for (let f = 0; f < 4; f++)
			spr('vehicles', `${k}_${open ? 'open' : 'shut'}${f}`, 80, 88, 40, 54, `(${fn})(0,0,${!!open},${f * 0.31})`);

(async () => {
	const html = fs.readFileSync(SRC, 'utf8');
	const k = "const cv=$('cv');let ctx=cv.getContext('2d');";
	if (!html.includes(k)) throw new Error('hook point not found in index.html');
	const hooked = path.join(path.dirname(SRC), '.hooked.html');
	fs.writeFileSync(hooked, html.replace(k, k + 'window.HOOK={ev:s=>eval(s)};'));

	const browser = await chromium.launch();
	const page = await browser.newPage();
	const errs = [];
	page.on('pageerror', e => errs.push(e.message));
	await page.goto('file://' + hooked);
	await page.waitForTimeout(1000);
	if (errs.length) throw new Error('page errors: ' + errs.join('; '));

	const ev = code => page.evaluate(c => HOOK.ev(c), code);
	const png = url => Buffer.from(url.split(',')[1], 'base64');
	const out = d => { const p = path.join(ROOT, d); fs.mkdirSync(p, { recursive: true }); return p; };

	// stop the game's own loop from touching our canvases
	await ev(`paused=true;G={demo:true,climb:null,P:{face:1,x:0,y:0},anim:[],portals:[],areas:[],ai:0};0`);

	// sprites
	const sheets = {};
	for (const s of sprites) {
		const url = await ev(`(()=>{const c=document.createElement('canvas');c.width=${s.w};c.height=${s.h};const old=ctx;ctx=c.getContext('2d');
			ctx.setTransform(${S},0,0,${S},${s.ax},${s.ay});try{${s.code}}finally{ctx=old}return c.toDataURL('image/png')})()`);
		fs.writeFileSync(path.join(out('gfx/sprites/' + s.sheet), s.name + '.png'), png(url));
		(sheets[s.sheet] = sheets[s.sheet] || []).push(s);
	}

	// level backgrounds, one per area
	const bgList = [];
	for (const [LIST, BASE, PRE] of [['LEVELS', 0, 'bg'], ['EXPLORE', 5000, 'ex']]) {
	const areas = await ev(`${LIST}.map((L,i)=>areasOf(L).length)`);
	for (let i = 0; i < areas.length; i++)
		for (let a = 0; a < areas[i]; a++) {
			const url = await ev(`(()=>{const L=${LIST}[${i}],AS=areasOf(L),A=AS[${a}],seed=${BASE}+${i}*977+13+${a}*131;
				const P=parse(A.map);const bg=buildBG(A.theme,P.g,P.rows,${S},seed,A);const c=bg.cv,x=c.getContext('2d');
				const old=ctx;ctx=x;ctx.setTransform(${S},0,0,${S},0,0);
				const th=THEMES[A.theme];
				const portals=[];for(let y=0;y<H;y++)for(let xx=0;xx<W;xx++){const ch=P.rows[y][xx];if(ch=='>')portals.push({x:xx,y,dir:1});if(ch=='<')portals.push({x:xx,y,dir:-1})}
				G.anim=bg.anim;G.portals=portals;G.ai=${a};G.th=th;G.areas=AS.map(B=>({th:THEMES[B.theme],A:B,areaName:B.name}));
				try{drawAnim(0);drawPortals(0)}catch(e){}
				if(th.night){const lc=document.createElement('canvas');lc.width=c.width;lc.height=c.height;const l=lc.getContext('2d');
					l.fillStyle='rgba(4,6,24,.6)';l.fillRect(0,0,c.width,c.height);l.globalCompositeOperation='destination-out';l.setTransform(${S},0,0,${S},0,0);
					const hole=(hx,hy,rad,al)=>{const g=l.createRadialGradient(hx,hy,0,hx,hy,rad);g.addColorStop(0,'rgba(0,0,0,'+al+')');g.addColorStop(.6,'rgba(0,0,0,'+al*.6+')');g.addColorStop(1,'rgba(0,0,0,0)');l.fillStyle=g;l.beginPath();l.arc(hx,hy,rad,0,7);l.fill()};
					for(const li of bg.lights)hole(li.x,li.y,li.r,.9);
					for(let y=0;y<H;y++)for(let xx=0;xx<W;xx++){const ch=P.rows[y][xx];const cx=xx*T+16,cy=y*T+16;
						if('VHJMUAW'.includes(ch))hole(cx,cy,(ch=='W'?2.4:1.6)*T,.9);else if(ch=='K')hole(cx,cy,1.3*T,.85);else if(ch=='$')hole(cx,cy,.9*T,.6);else if(ch=='G')hole(cx,cy,.8*T,.5);else if(ch=='C')hole(cx,cy,1.2*T,.6);else if(ch=='L')hole(cx,cy,.9*T,.6)}
					ctx.setTransform(1,0,0,1,0,0);ctx.drawImage(lc,0,0);ctx.setTransform(${S},0,0,${S},0,0);
					ctx.globalCompositeOperation='lighter';for(const li of bg.lights){const g=ctx.createRadialGradient(li.x,li.y,0,li.x,li.y,li.r*.7);g.addColorStop(0,'rgba('+li.col+',.16)');g.addColorStop(1,'rgba('+li.col+',0)');ctx.fillStyle=g;ctx.beginPath();ctx.arc(li.x,li.y,li.r*.7,0,7);ctx.fill()}ctx.globalCompositeOperation='source-over'}
				ctx=old;return c.toDataURL('image/png')})()`);
			const name = `${PRE}_${String(i).padStart(2, '0')}_${a}`;
			fs.writeFileSync(path.join(out('gfx/bg'), name + '.png'), png(url));
			bgList.push(name);
		}
	}
	// Explorables: huge single-area levels
	const exl = await ev(`EXPLORE.map(L=>{const A=areasOf(L)[0];return {name:L.name,goal:L.goal,tag:L.tag,theme:A.theme,alarm:L.alarm,par:L.par,chop:A.chop||L.chop||0,drones:A.drones||0,map:A.map}})`);
	let xc = '/* Generated by tools/render_art.js: the Explorables from the original game. */\n#include "levels.h"\n\n';
	xc += `const Level EX_LEVELS[${exl.length}] = {\n` + exl.map(L =>
		`\t{${JSON.stringify(L.name)},${L.alarm},${L.par},0,0,1,{{${JSON.stringify(L.name)},${L.theme},${L.chop ? 1 : 0},${L.drones},${L.map[0].length},${L.map.length},{${L.map.map(r => JSON.stringify(r)).join(',')}}}}}`).join(',\n') + '\n};\n';
	xc += `const char *const EX_GOAL[${exl.length}] = {${exl.map(L => JSON.stringify(L.goal)).join(', ')}};\n`;
	xc += `const char *const EX_TAG[${exl.length}] = {${exl.map(L => JSON.stringify(L.tag)).join(', ')}};\n`;
	fs.writeFileSync(path.join(ROOT, 'source', 'ex_levels.c'), xc);

	// --- Infinite Subway: a fixed pool of stations made by the game's own generator
	const INF_N = 30, INF_VAR = 3;
	const infMaps = [];
	for (let n = 1; n <= INF_N; n++)
		for (let v = 0; v < INF_VAR; v++) {
			const seed = 1000 + v * 7777 + n * 31;
			const res = await ev(`(()=>{INF={seed:${seed},st:1,banked:0,map:'subway'};const L=infLevel(${n});
				const P=parse(L.map);const bg=buildBG(L.theme,P.g,P.rows,${S},${n}*977+13,L);const c=bg.cv,x=c.getContext('2d');
				const old=ctx;ctx=x;ctx.setTransform(${S},0,0,${S},0,0);G.anim=bg.anim;try{drawAnim(0)}catch(e){}
				const th=THEMES[L.theme];
				if(th.night){const lc=document.createElement('canvas');lc.width=c.width;lc.height=c.height;const l=lc.getContext('2d');
					l.fillStyle='rgba(4,6,24,.6)';l.fillRect(0,0,c.width,c.height);l.globalCompositeOperation='destination-out';l.setTransform(${S},0,0,${S},0,0);
					const hole=(hx,hy,rad,al)=>{const g=l.createRadialGradient(hx,hy,0,hx,hy,rad);g.addColorStop(0,'rgba(0,0,0,'+al+')');g.addColorStop(.6,'rgba(0,0,0,'+al*.6+')');g.addColorStop(1,'rgba(0,0,0,0)');l.fillStyle=g;l.beginPath();l.arc(hx,hy,rad,0,7);l.fill()};
					for(const li of bg.lights)hole(li.x,li.y,li.r,.9);
					for(let y=0;y<H;y++)for(let xx=0;xx<W;xx++){const ch=P.rows[y][xx];const cx=xx*T+16,cy=y*T+16;
						if('SV'.includes(ch))hole(cx,cy,1.6*T,.9);else if(ch=='$')hole(cx,cy,.9*T,.6);else if(ch=='G')hole(cx,cy,.8*T,.5);else if(ch=='C')hole(cx,cy,1.2*T,.6)}
					ctx.setTransform(1,0,0,1,0,0);ctx.drawImage(lc,0,0);ctx.setTransform(${S},0,0,${S},0,0)}
				ctx=old;return {L:{name:L.name,theme:L.theme,alarm:L.alarm,par:L.par,chop:L.chop,map:P.rows},img:c.toDataURL('image/png')}})()`);
			const name = `inf_${String(n).padStart(2, '0')}_${v}`;
			fs.writeFileSync(path.join(out('gfx/bg'), name + '.png'), png(res.img));
			bgList.push(name);
			infMaps.push(res.L);
		}
	let ic = '/* Generated by tools/render_art.js: Infinite Subway stations from the game\'s own generator. */\n#include "levels.h"\n\n';
	ic += `const Level INF_LEVELS[${infMaps.length}] = {\n` + infMaps.map(L =>
		`\t{${JSON.stringify(L.name)},${L.alarm},${L.par},0,0,1,{{${JSON.stringify(L.name)},${L.theme},${L.chop ? 1 : 0},0,${L.map[0].length},${L.map.length},{${L.map.map(r => JSON.stringify(r)).join(',')}}}}}`).join(',\n') + '\n};\n';
	fs.writeFileSync(path.join(ROOT, 'source', 'inf_levels.c'), ic);

	// --- Bungee bitmap font: white fill glyphs and black outline glyphs
	const GLYPHS = [...(Array.from({ length: 95 }, (_, i) => String.fromCharCode(32 + i)).join('') + '★☆▲▼▶✦·')];
	const fontInfo = await ev(`(()=>{const c=document.createElement('canvas').getContext('2d');c.font='32px Bungee';return ${JSON.stringify(GLYPHS)}.map(ch=>c.measureText(ch).width)})()`);
	const fontDir = out('gfx/sprites/font');
	sheets.font = [];
	for (let i = 0; i < GLYPHS.length; i++) {
		const ch = GLYPHS[i], w = Math.ceil(fontInfo[i]) + 10;
		for (const kind of ['fill', 'line']) {
			const url = await ev(`(()=>{const c=document.createElement('canvas');c.width=${w};c.height=46;const x=c.getContext('2d');x.font='32px Bungee';x.lineJoin='round';
				if('${kind}'=='fill'){x.fillStyle='#fff';x.fillText(${JSON.stringify(ch)},5,36)}else{x.strokeStyle='#000';x.lineWidth=7;x.strokeText(${JSON.stringify(ch)},5,36);x.fillStyle='#000';x.fillText(${JSON.stringify(ch)},5,36)}
				return c.toDataURL('image/png')})()`);
			const nm = `g${i}_${kind}`;
			fs.writeFileSync(path.join(fontDir, nm + '.png'), png(url));
			sheets.font.push({ name: nm, sheet: 'font' });
		}
	}

	// --- menu pieces, screenshotted from the real title screen with 3DS-sized CSS
	await page.addStyleTag({ content: `
		#ovTitle .logo{font-size:40px!important;margin:0!important}
		.wanted{width:118px;padding:6px 6px 8px!important;font-size:8.5px!important}
		.wanted h3{font-size:17px!important}.wanted .nm{font-size:9px!important;margin:1px 0 3px!important}
		.wanted canvas{width:84px!important;height:84px!important}
		.wanted .st,.wanted .bn,.wanted .sm{visibility:hidden}
		.mode{width:154px!important;height:58px!important;min-height:0!important;padding:4px 6px!important;gap:6px!important;border-radius:12px!important}
		.mode svg{width:24px!important;height:24px!important;flex:none}
		.mode b{font-size:11.5px!important}.mode small{font-size:8px!important;line-height:1.15!important}
		.splash{animation:none!important}` });
	await ev(`show('ovTitle');0`);
	await page.waitForTimeout(400);
	const uiDir = out('gfx/sprites/ui');
	sheets.ui = [];
	const shoot = async (sel, name, i = 0) => {
		const el = (await page.$$(sel))[i];
		await el.screenshot({ path: path.join(uiDir, name + '.png'), omitBackground: true, animations: 'disabled' });
		sheets.ui.push({ name, sheet: 'ui' });
	};
	await ev(`$('splash').style.visibility='hidden';0`);
	await shoot('#logo', 'logo');
	await ev(`$('splash').style.visibility='';0`);
	await shoot('.wanted', 'wanted');
	const modes = ['story', 'explore', 'editor', 'infinite'];
	for (let i = 0; i < 4; i++) await shoot('.mode', 'mode_' + modes[i], i);
	const splashes = await ev(`SPLASH`);
	await page.addStyleTag({ content: `.splash{position:fixed!important;left:10px!important;top:300px!important;right:auto!important;max-width:150px!important;font-size:11px!important;transform:rotate(12deg)!important}` });
	for (let i = 0; i < splashes.length; i++) {
		await ev(`$('splash').textContent=${JSON.stringify(splashes[i])};0`);
		await shoot('#splash', 'splash' + i);
	}
	const news = ['Local man slams gate on officer for the 47th time today', 'WEATHER: 100% chance of sirens',
		'POLICE: "We tried going around the gate. It did not work."', 'SPORTS: Police dog wins Goodest Boy award despite zero arrests',
		'MARKETS: Padlock stocks soar', 'TRAFFIC: Getaway van spotted obeying the speed limit. Very suspicious.',
		'SCIENCE: Experts confirm striped shirts are 30% sneakier'];
	fs.writeFileSync(path.join(ROOT, 'source', 'ui_text.h'), '/* Generated by tools/render_art.js */\n#pragma once\n' +
		`#define NUM_SPLASH ${splashes.length}\n#define NUM_NEWS ${news.length}\nstatic const char *const NEWS_LINES[NUM_NEWS] = {${news.map(n => JSON.stringify(n)).join(', ')}};\n` +
		`#define NUM_GLYPHS ${GLYPHS.length}\nstatic const char *const FONT_EXTRA[] = {${GLYPHS.slice(95).map(c => JSON.stringify(c)).join(', ')}};\n` +
		`static const float FONT_ADV[NUM_GLYPHS] = {${fontInfo.map(w => w.toFixed(2)).join(', ')}};\n#define NUM_INF ${infMaps.length}\n#define INF_N ${INF_N}\n#define INF_VAR ${INF_VAR}\n`);
	await browser.close();
	fs.unlinkSync(hooked);

	// tex3ds scripts
	for (const [sheet, list] of Object.entries(sheets))
		fs.writeFileSync(path.join(ROOT, 'gfx', sheet + '.t3s'),
			`--atlas -f rgba8888 -z auto\n` + list.map(s => `sprites/${sheet}/${s.name}.png`).join('\n') + '\n');
	for (const b of bgList)
		fs.writeFileSync(path.join(ROOT, 'gfx', b + '.t3s'), `-f rgb565 -z auto\nbg/${b}.png\n`);

	// C header
	let h = '/* Generated by tools/render_art.js from the original game. Do not edit. */\n#pragma once\n\n';
	h += 'typedef struct { unsigned char sheet, idx; signed char ax, ay; } ArtRef;\n';
	const sheetIds = Object.keys(sheets);
	sheetIds.forEach((s, i) => { h += `#define SHEET_${s.toUpperCase()} ${i}\n`; });
	h += `#define NUM_SHEETS ${sheetIds.length}\n`;
	h += 'static const char *const SHEET_FILES[NUM_SHEETS] = {' + sheetIds.map(s => `"romfs:/gfx/${s}.t3x"`).join(', ') + '};\n\n';
	h += 'enum {\n';
	sprites.forEach(s => { h += `\tART_${s.name.toUpperCase()},\n`; });
	(sheets.ui || []).forEach(s => { h += `\tART_UI_${s.name.toUpperCase()},\n`; });
	h += '\tART_COUNT\n};\n\nstatic const ArtRef ART[ART_COUNT] = {\n';
	sprites.forEach(s => { h += `\t{SHEET_${s.sheet.toUpperCase()}, ${sheets[s.sheet].indexOf(s)}, ${s.ax}, ${s.ay}},\n`; });
	(sheets.ui || []).forEach((s, i) => { h += `\t{SHEET_UI, ${i}, 0, 0},\n`; });
	h += '};\n';
	h += `#define WALK_FRAMES ${WALK}\n#define NUM_BG ${bgList.length}\n`;
	fs.writeFileSync(path.join(ROOT, 'source', 'art.h'), h);
	console.log(`${sprites.length} sprites in ${sheetIds.length} sheets, ${bgList.length} backgrounds`);
})().catch(e => { console.error(e); process.exit(1); });

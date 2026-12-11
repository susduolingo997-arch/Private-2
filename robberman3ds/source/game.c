/* Gameplay rules ported from Gatekeep Robber Man (story mode, ROBBER difficulty). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <sys/stat.h>
#include "game.h"
#include "ui_text.h"
#include "sound.h"

Game G;
Save S;

#define R 0.36f /* player radius: wide enough that the sprite never pokes into a wall */
#define CLIMB_T 6.0f
static const int DIRS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

#define C_GOLD  0xFF3DC8FF
#define C_RED   0xFF4F3BFF
#define C_GREEN 0xFF84DC3D
#define C_PINK  0xFF8A8AFF
#define C_GREY  0xFFD8CCC9
#define C_LILAC 0xFFD8A7AA
#define C_BLUE  0xFFFF7B3F
#define C_WHITE 0xFFFFFFFF

static float frand(void) { return (float)rand() / ((float)RAND_MAX + 1.0f); }
static float hyp(float x, float y) { return sqrtf(x * x + y * y); }
static Area *A(void) { return &G.areas[G.ai]; }

/* ------------------------------------------------------------ save */
#define SAVE_DIR "sdmc:/3ds/robberman"
#define SAVE_PATH SAVE_DIR "/save.dat"
#define SAVE_MAGIC_V1 0x524D4731u
#define SAVE_MAGIC_V2 0x524D4732u
#define SAVE_MAGIC_V3 0x524D4733u
#define SAVE_MAGIC 0x524D4734u
#define SAVE_V3_SIZE (offsetof(Save, exStars))
#define SAVE_V2_SIZE (offsetof(Save, infSt))
#define SAVE_V1_SIZE (offsetof(Save, skins))

const Diff DIFFS[5] = {
	{"PICKPOCKET", "Sleepy, slow cops. Extra-long alarms. Gates stay shut longer.", .75f, .7f, 1.6f, 2, 0xFF84DC3D},
	{"BURGLAR", "A little easier than normal.", .88f, .85f, 1.3f, 1, 0xFF5DE19B},
	{"ROBBER", "The classic way to play.", 1, 1, 1, 0, 0xFF3DC8FF},
	{"MASTER THIEF", "Faster cops with sharper eyes and short alarms.", 1.12f, 1.15f, .8f, -.5f, 0xFF3D8AFF},
	{"MOST WANTED", "Cops on espresso. Tiny alarms. Gates barely hold. Good luck.", 1.25f, 1.3f, .62f, -1, 0xFF4F3BFF},
};
const SkinInfo SKIN_INFO[NUM_SKINS] = {
	{"Classic", 0}, {"Ninja", 1500}, {"Pirate", 2000}, {"Disco", 2500},
	{"Chef", 3000}, {"Tuxedo", 4000}, {"Santa", 5000}, {"Solid Gold", 10000},
};
const ShopItem SHOP[4] = {
	{"Fast Sneakers", "Run 12% faster per level.", 3, {300, 700, 1200}},
	{"Heavy Padlocks", "Gates stay shut 1 second longer per level.", 3, {300, 700, 1200}},
	{"Bigger Sack", "Each loot bag is worth 25% more per level.", 3, {400, 900, 1500}},
	{"Smoke Bomb", "Stuns every cop near you. Carry up to 5.", 5, {150, 150, 150, 150, 150}},
};
#define DF (&DIFFS[S.diff < 0 || S.diff > 4 ? 2 : S.diff])
float lock_time(void) { return fmaxf(1.5f, 3 + S.up[1] + DF->lock); }

bool shop_buy(int k)
{
	int lvl = k == 3 ? S.smoke : S.up[k];
	if (lvl >= SHOP[k].max) return false;
	int price = SHOP[k].price[lvl];
	if (S.cash < price) return false;
	S.cash -= price;
	if (k == 3) S.smoke++; else S.up[k]++;
	save_write();
	return true;
}

void save_read(void)
{
	memset(&S, 0, sizeof S);
	S.unl = 1;
	FILE *f = fopen(SAVE_PATH, "rb");
	bool v2 = false;
	if (f) {
		Save t;
		memset(&t, 0, sizeof t);
		size_t got = fread(&t, 1, sizeof t, f);
		if (t.magic == SAVE_MAGIC && got == sizeof t) { S = t; v2 = true; }
		else if (t.magic == SAVE_MAGIC_V3 && got >= SAVE_V3_SIZE) { memcpy(&S, &t, SAVE_V3_SIZE); v2 = true; }
		else if (t.magic == SAVE_MAGIC_V2 && got >= SAVE_V2_SIZE) { memcpy(&S, &t, SAVE_V2_SIZE); v2 = true; }
		else if (t.magic == SAVE_MAGIC_V1 && got >= SAVE_V1_SIZE) memcpy(&S, &t, SAVE_V1_SIZE);
		fclose(f);
	}
	if (!v2) { S.skins = 1; S.skin = 0; S.smoke = 1; S.diff = 2; memset(S.up, 0, sizeof S.up); }
	S.skins |= 1;
	if (S.skin < 0 || S.skin >= NUM_SKINS || !(S.skins & (1u << S.skin))) S.skin = 0;
	if (S.diff < 0 || S.diff > 4) S.diff = 2;
	S.magic = SAVE_MAGIC;
	if (S.infSt < 0 || S.infBanked < 0) S.infSt = 0;
	if (S.infBest < 0) S.infBest = 0;
	if (S.unl < 1) S.unl = 1;
	if (S.unl > NUM_LEVELS) S.unl = NUM_LEVELS;
}

void save_write(void)
{
	mkdir("sdmc:/3ds", 0777);
	mkdir(SAVE_DIR, 0777);
	FILE *f = fopen(SAVE_PATH, "wb");
	if (!f) return;
	fwrite(&S, sizeof S, 1, f);
	fclose(f);
}

/* ------------------------------------------------------------ fx */
static void pop(const char *txt, float x, float y, uint32_t col, bool big)
{
	if (G.npops >= MAX_POPS) {
		memmove(&G.pops[0], &G.pops[1], sizeof(Pop) * (MAX_POPS - 1));
		G.npops--;
	}
	Pop *p = &G.pops[G.npops++];
	snprintf(p->txt, sizeof p->txt, "%s", txt);
	p->x = x; p->y = y; p->t = 0; p->col = col; p->big = big;
}

static void part(float x, float y, float vx, float vy, float life, float r, uint32_t col, bool smoke)
{
	if (G.nparts >= MAX_PARTS) return;
	Part *p = &G.parts[G.nparts++];
	p->x = x; p->y = y; p->vx = vx; p->vy = vy; p->life = life; p->r = r; p->col = col; p->smoke = smoke;
}

static void burst(float x, float y, uint32_t col, int n, float sp)
{
	for (int k = 0; k < n; k++) {
		float a = frand() * 6.283f, v = (0.5f + frand()) * sp;
		part(x, y, cosf(a) * v, sinf(a) * v, 0.5f + frand() * 0.5f, 1.5f + frand() * 2.5f, col, false);
	}
}

static void leaves(float x, float y, int n)
{
	static const uint32_t c[3] = {0xFF3C9A3A, 0xFF52BF5C, 0xFF327D2F};
	for (int k = 0; k < n; k++) {
		float a = frand() * 6.283f, v = 0.5f + frand() * 2;
		part(x, y, cosf(a) * v, sinf(a) * v - 1, 0.6f + frand() * 0.6f, 1.5f + frand() * 2, c[k % 3], false);
	}
}

/* ------------------------------------------------------------ map */
static char cell(const AreaDef *d, int x, int y)
{
	if (y >= d->h) return '#';
	const char *row = d->rows[y];
	if ((int)strlen(row) <= x) return '#';
	if (x == 0 || y == 0 || x == d->w - 1 || y == d->h - 1) return '#';
	return row[x];
}

static bool solid(int x, int y)
{
	Area *a = A();
	if (x < 0 || y < 0 || x >= a->w || y >= a->h) return true;
	if (a->g[y][x] >= 1) return true;
	int gi = a->gate[y][x];
	return gi >= 0 && a->groups[gi].closed;
}

static bool blocked(float x, float y)
{
	return solid((int)floorf(x - R), (int)floorf(y - R)) || solid((int)floorf(x + R), (int)floorf(y - R)) ||
	       solid((int)floorf(x - R), (int)floorf(y + R)) || solid((int)floorf(x + R), (int)floorf(y + R));
}

static void build_area(Area *a, const AreaDef *d)
{
	memset(a, 0, sizeof *a);
	a->def = d; a->w = d->w; a->h = d->h; a->theme = d->theme; a->chop = d->chop;
	memset(a->gate, -1, sizeof a->gate);
	for (int y = 0; y < a->h; y++)
		for (int x = 0; x < a->w; x++) {
			char ch = cell(d, x, y);
			a->g[y][x] = ch == '#' ? 1 : ch == 'T' ? 2 : 0;
			if (a->g[y][x] == 0 && a->nfloors < MAP_W * MAP_H) { a->fx[a->nfloors] = x; a->fy[a->nfloors] = y; a->nfloors++; }
			if (ch == 'G' || ch == 'X') a->gate[y][x] = 100 + (ch == 'X'); /* grouped below */
			if (ch == '$' && a->nloot < MAX_LOOT) a->loot[a->nloot++] = (Loot){x, y, false, frand() * 6};
			if (ch == 'P') { a->hasStart = true; a->sx = x; a->sy = y; }
			int vk = -1;
			switch (ch) { case 'V': vk = V_VAN; break; case 'H': vk = V_HELI; break; case 'J': vk = V_JET; break;
				case 'M': vk = V_MOTO; break; case 'U': vk = V_TRUCK; break; case 'A': vk = V_BALLOON; break; case 'S': vk = V_TRAIN; break; case 'W': vk = V_TREASURE; break; }
			if (ch == 'K' && a->nkeys < 2) { a->keys[a->nkeys].x = x; a->keys[a->nkeys].y = y; a->keys[a->nkeys].got = false; a->nkeys++; }
			if (vk >= 0) { a->hasV = true; a->vx = x; a->vy = y; a->vkind = vk; }
			if (ch == 'D' && a->ndrones < MAX_DRONES) a->drones[a->ndrones++] = (Drone){x + .5f, y + .5f, a->ndrones % 2 == 1, 1, 0};
			if (ch == 'L' && a->nlasers < MAX_LASERS) {
				bool hz = cell(d, x - 1, y) == '#' || cell(d, x + 1, y) == '#';
				a->lasers[a->nlasers++] = (Laser){x, y, hz, true, ((x + y) % 3) * 1.1f, 0};
			}
			if (ch == 'C' && a->ncams < MAX_CAMS) a->cams[a->ncams++] = (Cam){x, y, frand() * 6, 0, 0, 0, 0};
			if ((ch == '>' || ch == '<') && a->nportals < MAX_PORTALS) a->portals[a->nportals++] = (Portal){x, y, ch == '>' ? 1 : -1};
			if (ch == 'b') a->bush[y][x] = true;
			if (ch == 'T' && a->ntrees < MAX_TREES) a->trees[a->ntrees++] = (Tree){x, y, frand() * 6};
			if ((ch == 'c' || ch == 'd' || ch == 'w') && a->nen < MAX_EN) {
				Enemy *e = &a->en[a->nen++];
				memset(e, 0, sizeof *e);
				e->type = ch == 'd' ? EN_DOG : ch == 'w' ? EN_GUARD : EN_COP;
				e->x = x + .5f; e->y = y + .5f; e->tx = x; e->ty = y; e->face = 1; e->anim = frand() * 9; e->doneId = -1;
			}
		}
	for (int k = a->ndrones; k < d->drones && k < MAX_DRONES; k++) {
		bool v = k % 2 == 1;
		Drone *dr = &a->drones[a->ndrones++];
		dr->x = v ? 5.5f + ((k * 6) % (a->w - 8)) : 8.5f + ((k * 5) % (a->w - 10));
		dr->y = v ? 6.5f : 3.5f + ((k * 4) % (a->h - 5));
		dr->vert = v; dr->dir = k % 3 ? 1 : -1; dr->off = 0;
	}
	for (int i = 0; i < a->ncams; i++) {
		Cam *c = &a->cams[i];
		int best = -1;
		for (int k = 0; k < 4; k++) {
			int n = 0, xx = c->x, yy = c->y;
			while (yy + DIRS[k][1] >= 0 && yy + DIRS[k][1] < a->h && xx + DIRS[k][0] >= 0 && xx + DIRS[k][0] < a->w &&
			       a->g[yy + DIRS[k][1]][xx + DIRS[k][0]] == 0) { xx += DIRS[k][0]; yy += DIRS[k][1]; n++; }
			if (n > best) { best = n; c->base = atan2f(DIRS[k][1], DIRS[k][0]); }
		}
		c->ang = c->base;
	}
	/* flood-fill connected gate tiles into groups */
	for (int y = 0; y < a->h; y++)
		for (int x = 0; x < a->w; x++) {
			if (a->gate[y][x] < 100 || a->ngroups >= MAX_GROUPS) continue;
			int kind = a->gate[y][x];
			int gi = a->ngroups++;
			Group *gr = &a->groups[gi];
			memset(gr, 0, sizeof *gr);
			gr->vault = kind == 101; gr->closed = gr->vault;
			int sx[MAX_GTILES * 2], sy[MAX_GTILES * 2], sp = 0;
			sx[sp] = x; sy[sp] = y; sp++; a->gate[y][x] = gi;
			while (sp) {
				sp--; int cx = sx[sp], cy = sy[sp];
				if (gr->n < MAX_GTILES) { gr->tx[gr->n] = cx; gr->ty[gr->n] = cy; gr->n++; }
				for (int k = 0; k < 4; k++) {
					int nx = cx + DIRS[k][0], ny = cy + DIRS[k][1];
					if (nx < 0 || ny < 0 || nx >= a->w || ny >= a->h) continue;
					if (a->gate[ny][nx] == kind && sp < MAX_GTILES * 2) { a->gate[ny][nx] = gi; sx[sp] = nx; sy[sp] = ny; sp++; }
				}
			}
			/* sort tiles by y then x */
			for (int i = 1; i < gr->n; i++)
				for (int j = i; j > 0 && (gr->ty[j] < gr->ty[j - 1] || (gr->ty[j] == gr->ty[j - 1] && gr->tx[j] < gr->tx[j - 1])); j--) {
					int8_t t = gr->tx[j]; gr->tx[j] = gr->tx[j - 1]; gr->tx[j - 1] = t;
					t = gr->ty[j]; gr->ty[j] = gr->ty[j - 1]; gr->ty[j - 1] = t;
				}
			gr->midx = gr->tx[gr->n / 2]; gr->midy = gr->ty[gr->n / 2];
			gr->hz = gr->n > 1 ? gr->ty[0] == gr->ty[1] : (a->g[y][x - 1] == 1 || a->g[y][x + 1] == 1);
		}
	a->maxEn = a->nen + 3;
}

static float far_of(const Enemy *e, float sx, float sy) { return -(fabsf(e->x - sx) + fabsf(e->y - sy)); }

static void cap_area(Area *a, int i, bool finale)
{
	int capE = (3 + i / 9 < 7 ? 3 + i / 9 : 7) - (finale ? 1 : 0), capC = 1 + i / 14, capL = 1 + i / 14;
	float stx = 1.5f, sty = 1.5f;
	if (a->hasStart) { stx = a->sx + .5f; sty = a->sy + .5f; }
	else for (int k = 0; k < a->nportals; k++) if (a->portals[k].dir < 0) { stx = a->portals[k].x + .5f; sty = a->portals[k].y + .5f; break; }
	if (a->nen > capE) {
		/* farthest first */
		for (int p = 1; p < a->nen; p++)
			for (int q = p; q > 0 && far_of(&a->en[q], stx, sty) < far_of(&a->en[q - 1], stx, sty); q--) {
				Enemy t = a->en[q]; a->en[q] = a->en[q - 1]; a->en[q - 1] = t;
			}
		int maxDogs = capE / 3 > 1 ? capE / 3 : 1;
		Enemy dogs[MAX_EN], rest[MAX_EN]; int nd = 0, nr = 0;
		for (int k = 0; k < a->nen; k++) {
			if (a->en[k].type == EN_DOG) { if (nd < maxDogs) dogs[nd++] = a->en[k]; }
			else rest[nr++] = a->en[k];
		}
		int keepRest = capE - nd; if (keepRest > nr) keepRest = nr; if (keepRest < 0) keepRest = 0;
		a->nen = 0;
		for (int k = 0; k < keepRest; k++) a->en[a->nen++] = rest[k];
		for (int k = 0; k < nd; k++) a->en[a->nen++] = dogs[k];
		a->maxEn = a->nen + 2;
	}
	if (a->ncams > capC) a->ncams = capC;
	if (a->nlasers > capL) a->nlasers = capL;
}

static void load_common(void)
{
	Area *a0 = &G.areas[0];
	G.px = (a0->hasStart ? a0->sx : 1) + .5f; G.py = (a0->hasStart ? a0->sy : 1) + .5f; G.face = 1;
	G.alarmLeft = G.L->alarm; G.state = ST_PLAY;
	G.nearGroup = -1; G.nearTree = -1; G.lsId = 0;
	G.chopX = a0->w / 2.0f; G.chopY = a0->h / 2.0f; G.chopT = frand() * 20; G.chopSpawn = 2;
	G.lastPop = -9;
}

void game_load(int level)
{
	memset(&G, 0, sizeof G);
	G.level = level; G.bgId = level; G.L = &LEVELS[level]; G.nareas = G.L->nareas;
	for (int k = 0; k < G.nareas; k++) {
		build_area(&G.areas[k], &G.L->areas[k]);
		cap_area(&G.areas[k], level, G.L->finale != 0);
		G.totLoot += G.areas[k].nloot;
	}
	G.need = (G.totLoot * 6 + 9) / 10;
	load_common();
	if (G.nareas > 1) pop(G.areas[0].def->name, G.px, G.py - 1, C_GOLD, true);
}

/* Infinite Subway: stations past the pre-built pool reuse the hardest ones */
void game_load_inf(int station, int seed)
{
	memset(&G, 0, sizeof G);
	int n = station > INF_N ? INF_N - (station % 2) : station;
	unsigned v = ((unsigned)seed + (unsigned)station * 7u) % INF_VAR;
	int idx = (n - 1) * INF_VAR + (int)v;
	G.level = 0; G.inf = station; G.bgId = 1000 + idx;
	G.L = &INF_LEVELS[idx]; G.nareas = 1;
	build_area(&G.areas[0], &G.L->areas[0]);
	G.areas[0].maxEn = G.areas[0].nen + 3;
	G.totLoot = G.areas[0].nloot;
	G.need = 0;
	load_common();
	char b[24]; snprintf(b, sizeof b, "STATION %d", station);
	pop(b, G.px, G.py - 1, C_GOLD, true);
}

void game_load_ex(int i)
{
	memset(&G, 0, sizeof G);
	G.level = i; G.ex = i + 1; G.bgId = 2000 + i;
	G.L = &EX_LEVELS[i]; G.nareas = 1;
	build_area(&G.areas[0], &G.L->areas[0]);
	G.areas[0].maxEn = G.areas[0].nen + 3;
	G.totLoot = G.areas[0].nloot;
	G.need = 0;
	load_common();
	pop(G.L->name, G.px, G.py - 1, C_GOLD, true);
}

void inf_run_over(void)
{
	S.infSt = 0; S.infBanked = 0;
	save_write();
}

static void go_area(int dir)
{
	int k = G.ai + dir;
	if (k < 0 || k >= G.nareas) return;
	G.ai = k; G.chopSpawn = 2;
	Area *a = A();
	float dx = 1.5f, dy = 1.5f;
	for (int i = 0; i < a->nportals; i++) if (a->portals[i].dir == -dir) { dx = a->portals[i].x + .5f; dy = a->portals[i].y + .5f; break; }
	G.px = dx; G.py = dy; G.portalLock = true; G.fade = .45f;
	G.lastSeen = false; G.hasSeenTile = false; G.hidden = false; G.nearGroup = -1; G.nearTree = -1; G.nparts = 0; G.npops = 0;
	int left = 0; for (int i = 0; i < a->nloot; i++) if (!a->loot[i].got) left++;
	pop(a->def->name, G.px, G.py - 1.2f, C_GOLD, true);
	if (left) { char b[32]; snprintf(b, sizeof b, "%d loot here", left); pop(b, G.px, G.py - .4f, C_WHITE, false); }
	snd_play(SFX_PORTAL);
}

/* ------------------------------------------------------------ paths */
static bool bfs(int sx, int sy, int gx, int gy, bool useGates, int *ox, int *oy)
{
	Area *a = A();
	if (sx == gx && sy == gy) { *ox = sx; *oy = sy; return true; }
	int W = a->w, H = a->h;
	if (sx < 0 || sy < 0 || sx >= W || sy >= H) return false;
	static int16_t prev[MAP_W * MAP_H]; static int16_t q[MAP_W * MAP_H];
	for (int i = 0; i < W * H; i++) prev[i] = -1;
	int s = sy * W + sx, qh = 0, qt = 0;
	q[qt++] = s; prev[s] = s;
	while (qh < qt) {
		int c = q[qh++], cx = c % W, cy = c / W;
		for (int d = 0; d < 4; d++) {
			int nx = cx + DIRS[d][0], ny = cy + DIRS[d][1];
			if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
			int n = ny * W + nx;
			if (prev[n] != -1 || a->g[ny][nx] >= 1) continue;
			if (useGates) { int gi = a->gate[ny][nx]; if (gi >= 0 && a->groups[gi].closed) continue; }
			prev[n] = c;
			if (nx == gx && ny == gy) { int k = n; while (prev[k] != s) k = prev[k]; *ox = k % W; *oy = k / W; return true; }
			q[qt++] = n;
		}
	}
	return false;
}

static bool los(float x0, float y0, float x1, float y1)
{
	Area *a = A();
	float d = hyp(x1 - x0, y1 - y0); int n = (int)ceilf(d * 4);
	for (int i = 1; i < n; i++) {
		float x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n;
		int ix = (int)x, iy = (int)y;
		if (ix < 0 || iy < 0 || ix >= a->w || iy >= a->h || a->g[iy][ix] >= 1) return false;
	}
	return true;
}

/* ------------------------------------------------------------ events */
static void trigger_alarm(const Enemy *e)
{
	if (G.alarm) return;
	G.alarm = true;
	float base = G.ex ? G.L->alarm : G.inf ? fmaxf(G.L->alarm, 22) : G.L->finale ? G.L->alarm : fmaxf(G.L->alarm, 30 - G.level / 8);
	G.alarmLeft = roundf(base * DF->alarm); G.hideT = 0;
	snd_play(SFX_ALARM);
	if (e) pop(e->type == EN_DOG ? "WOOF!" : e->type == EN_GUARD ? "HEY, YOU!" : "FREEZE!", e->x, e->y - .8f, C_RED, true);
	G.flash = .4f;
}

static void bust(const char *reason)
{
	if (G.state != ST_PLAY) return;
	G.state = ST_END; G.win = false; G.reason = reason; G.endT = 1.1f; G.shake = .4f; G.flash = .6f;
	snd_play(SFX_BUST);
}

static void escape_level(void)
{
	if (G.state != ST_PLAY) return;
	G.state = ST_END; G.win = true; G.endT = .9f;
	Area *a = A();
	burst(a->vx + .5f, a->vy + .5f, C_GOLD, 30, 4);
	snd_play(SFX_WIN);
	if (G.inf) {
		G.endT = 1.6f;
		int v = (int)roundf(G.haul + G.bonus + 50 * G.inf);
		G.banked = v; G.total = v;
		S.cash += v; S.infBanked += v; S.heists++;
		if (G.inf > S.infBest) S.infBest = G.inf;
		S.infSt = G.inf + 1;
		save_write();
		char b[32]; snprintf(b, sizeof b, "+$%d BANKED", v);
		pop(b, a->vx + .5f, a->vy - 1, C_GOLD, true);
		return;
	}
	bool all = G.got == G.totLoot, fast = G.time <= G.L->par;
	G.stars = 1 + all + fast;
	G.total = G.haul + G.bonus + G.stars * 50;
	S.cash += G.total; S.heists++;
	if (G.ex) {
		if (G.stars > S.exStars[G.level]) S.exStars[G.level] = G.stars;
		if (S.exBest[G.level] <= 0 || G.time < S.exBest[G.level]) S.exBest[G.level] = G.time;
		save_write();
		return;
	}
	if (G.stars > S.stars[G.level]) S.stars[G.level] = G.stars;
	if (G.level + 2 > S.unl) S.unl = G.level + 2 > NUM_LEVELS ? NUM_LEVELS : G.level + 2;
	if (S.best[G.level] <= 0 || G.time < S.best[G.level]) S.best[G.level] = G.time;
	save_write();
}

static void eject(Enemy *e, int gx, int gy)
{
	Area *a = A();
	int bx = -1, by = -1; float bd = 1e9f;
	for (int d = 0; d < 4; d++) {
		int nx = gx + DIRS[d][0], ny = gy + DIRS[d][1];
		if (solid(nx, ny) || a->gate[ny][nx] >= 0) continue;
		float sc = hyp(nx + .5f - e->x, ny + .5f - e->y) - hyp(nx + .5f - G.px, ny + .5f - G.py) * .6f;
		if (sc < bd) { bd = sc; bx = nx; by = ny; }
	}
	if (bx >= 0) { e->x = bx + .5f; e->y = by + .5f; e->tx = bx; e->ty = by; }
}

static int near_gate(void)
{
	Area *a = A();
	int best = -1; float bd = G.ex ? 3.6f : 1.6f;
	for (int gi = 0; gi < a->ngroups; gi++) {
		Group *g = &a->groups[gi];
		if (g->vault) continue;
		for (int k = 0; k < g->n; k++) {
			float d = hyp(g->tx[k] + .5f - G.px, g->ty[k] + .5f - G.py);
			if (d < bd) { bd = d; best = gi; }
		}
	}
	return best;
}

static float gate_dist(int gi)
{
	Group *g = &A()->groups[gi]; float bd = 1e9f;
	for (int k = 0; k < g->n; k++) bd = fminf(bd, hyp(g->tx[k] + .5f - G.px, g->ty[k] + .5f - G.py));
	return bd;
}

static int near_tree(void)
{
	Area *a = A();
	int best = -1; float bd = 1.35f;
	for (int i = 0; i < a->ntrees; i++) {
		float d = hyp(a->trees[i].x + .5f - G.px, a->trees[i].y + .5f - G.py);
		if (d < bd) { bd = d; best = i; }
	}
	return best;
}

static void climb_down(const char *msg)
{
	if (!G.climbing) return;
	Tree *t = &A()->trees[G.climbTree];
	G.climbing = false; G.px = G.climbFx; G.py = G.climbFy; G.climbCd = 2;
	leaves(t->x + .5f, t->y, 10); snd_play(SFX_OPEN);
	if (msg && *msg) pop(msg, G.px, G.py - .8f, C_PINK, true);
}

static void climb_up(int ti)
{
	if (G.climbCd > 0) { pop("Catching breath...", G.px, G.py - .8f, C_LILAC, false); snd_play(SFX_DENY); return; }
	Tree *t = &A()->trees[ti];
	G.climbing = true; G.climbTree = ti; G.climbFx = G.px; G.climbFy = G.py; G.climbT = CLIMB_T;
	G.px = t->x + .5f; G.py = t->y + .5f;
	leaves(t->x + .5f, t->y, 16); snd_play(SFX_CLIMB);
	pop("UP THE TREE!", t->x + .5f, t->y - .9f, C_GREEN, true);
}

static void use_gate(void)
{
	Area *a = A();
	int gi = near_gate();
	if (gi < 0) {
		if (G.time - G.lastPop > .6f) { pop("No gate here", G.px, G.py - .8f, C_LILAC, false); G.lastPop = G.time; }
		snd_play(SFX_DENY); return;
	}
	Group *gr = &a->groups[gi];
	if (gr->closed) { gr->closed = false; gr->t = 0; gr->cd = G.ex ? 0 : 1.2f; snd_play(SFX_OPEN); return; }
	if (!G.ex && gr->cd > 0) { pop("Cooling down...", gr->midx + .5f, gr->midy - .2f, C_PINK, false); snd_play(SFX_DENY); return; }
	for (int k = 0; k < gr->n; k++)
		if (G.px + R > gr->tx[k] && G.px - R < gr->tx[k] + 1 && G.py + R > gr->ty[k] && G.py - R < gr->ty[k] + 1) {
			pop("You're in the way!", G.px, G.py - .8f, C_PINK, false); snd_play(SFX_DENY); return;
		}
	int ptx = (int)floorf(G.px), pty = (int)floorf(G.py), ox, oy;
	bool before[MAX_EN];
	for (int k = 0; k < a->nen; k++) {
		Enemy *e = &a->en[k];
		before[k] = e->mode == 1 && e->stun <= 0 && e->gkcd <= 0 && bfs(e->tx, e->ty, ptx, pty, true, &ox, &oy);
	}
	gr->closed = true; gr->t = lock_time();
	snd_play(SFX_SLAM);
	G.shake = gr->n > 1 ? .25f : .15f;
	for (int k = 0; k < gr->n; k++) burst(gr->tx[k] + .5f, gr->ty[k] + .5f, C_GREY, 8, 2.5f);
	if (gr->n > 1) pop("BIG GATE!", gr->midx + .5f, gr->midy - .6f, C_GREY, false);
	for (int k = 0; k < a->nen; k++) {
		Enemy *e = &a->en[k];
		for (int q = 0; q < gr->n; q++) {
			if (fabsf(e->x - (gr->tx[q] + .5f)) < .75f && fabsf(e->y - (gr->ty[q] + .5f)) < .75f) {
				int ex = (int)floorf(e->x), ey = (int)floorf(e->y);
				if (a->gate[ey][ex] == gi) eject(e, ex, ey);
				else { e->tx = ex; e->ty = ey; }
				e->stun = 2.5f; pop("BONK!", e->x, e->y - .8f, C_GOLD, true); snd_play(SFX_BONK); G.bonus += 25;
				break;
			}
		}
	}
	for (int k = 0; k < a->nen; k++) {
		Enemy *e = &a->en[k];
		if (before[k] && !bfs(e->tx, e->ty, ptx, pty, true, &ox, &oy)) {
			G.gk++; G.bonus += 50; e->gkcd = 6;
			pop("GATEKEPT! +$50", e->x, e->y - 1, C_GREEN, true); snd_play(SFX_GK);
		}
	}
}

static void action(void)
{
	if (G.state != ST_PLAY) return;
	if (G.climbing) { climb_down(""); return; }
	int tr = near_tree(), gt = near_gate();
	if (tr >= 0) {
		Tree *t = &A()->trees[tr];
		if (gt < 0 || hyp(t->x + .5f - G.px, t->y + .5f - G.py) <= gate_dist(gt)) { climb_up(tr); return; }
	}
	use_gate();
}

static void use_smoke(void)
{
	if (G.state != ST_PLAY) return;
	Area *a = A();
	if (S.smoke <= 0) { pop("No smoke bombs", G.px, G.py - .8f, C_LILAC, false); snd_play(SFX_DENY); return; }
	S.smoke--; save_write(); snd_play(SFX_SMOKE);
	for (int i = 0; i < a->ncams; i++) if (hyp(a->cams[i].x + .5f - G.px, a->cams[i].y + .5f - G.py) < 4.5f) { a->cams[i].off = 8; pop("CAMERA JAMMED", a->cams[i].x + .5f, a->cams[i].y - .3f, C_GREY, false); }
	for (int i = 0; i < a->nlasers; i++) if (hyp(a->lasers[i].x + .5f - G.px, a->lasers[i].y + .5f - G.py) < 4.5f) { a->lasers[i].off = 8; pop("LASER JAMMED", a->lasers[i].x + .5f, a->lasers[i].y - .3f, C_GREY, false); }
	for (int i = 0; i < a->ndrones; i++) if (hyp(a->drones[i].x - G.px, a->drones[i].y - G.py) < 4.5f) { a->drones[i].off = 6; pop("DRONE JAMMED", a->drones[i].x, a->drones[i].y - .6f, C_GREY, false); }
	for (int k = 0; k < 40; k++) { float an = frand() * 6.283f, v = frand() * 3; part(G.px, G.py, cosf(an) * v, sinf(an) * v, 1 + frand(), 5 + frand() * 7, 0xCCE6CDC8, true); }
	for (int i = 0; i < a->nen; i++) if (hyp(a->en[i].x - G.px, a->en[i].y - G.py) < 3.5f) { a->en[i].stun = 3.5f; pop("*cough*", a->en[i].x, a->en[i].y - .8f, C_GREY, false); }
}

/* ------------------------------------------------------------ enemies */
static void pick_next(Enemy *e, bool hasT, int tx, int ty, bool tIsLast)
{
	Area *a = A();
	e->waiting = false;
	if (hasT && tIsLast && e->tx == tx && e->ty == ty) { e->doneId = G.lsId; hasT = false; }
	int gx, gy;
	if (hasT) { gx = tx; gy = ty; }
	else {
		if (!e->hasGoal || (e->gx == e->tx && e->gy == e->ty)) {
			int r = rand() % a->nfloors; e->gx = a->fx[r]; e->gy = a->fy[r]; e->hasGoal = true;
		}
		gx = e->gx; gy = e->gy;
	}
	int sx, sy;
	if (!bfs(e->tx, e->ty, gx, gy, true, &sx, &sy)) {
		int ax, ay;
		if (bfs(e->tx, e->ty, gx, gy, false, &ax, &ay) && !solid(ax, ay)) { sx = ax; sy = ay; }
		else { e->waiting = true; if (!hasT) e->hasGoal = false; return; }
	}
	e->tx = sx; e->ty = sy;
}

static void up_enemy(Enemy *e, float dt)
{
	Area *a = A();
	{
		int ex = (int)floorf(e->x), ey = (int)floorf(e->y), gi = a->gate[ey][ex];
		if (gi >= 0 && a->groups[gi].closed) eject(e, ex, ey);
	}
	e->anim += dt; if (e->gkcd > 0) e->gkcd -= dt;
	if (e->stun > 0) { e->stun -= dt; return; }
	float d = hyp(G.px - e->x, G.py - e->y);
	bool play = G.state == ST_PLAY;
	if (play) {
		if (e->type == EN_GUARD) {
			if (!G.alarm && !G.hidden && d < 5.5f * DF->vis) {
				float da = atan2f(G.py - e->y, G.px - e->x) - e->dir; da = atan2f(sinf(da), cosf(da));
				if ((fabsf(da) < .5f || d < .9f) && los(e->x, e->y, G.px, G.py)) trigger_alarm(e);
			}
		} else if (!G.alarm && !G.hidden && d < (e->type == EN_DOG ? 3.6f : 4.5f) * DF->vis && los(e->x, e->y, G.px, G.py)) trigger_alarm(e);
		if (!G.alarm && e->type == EN_DOG && G.hidden && !G.climbing && d < 1.3f) { trigger_alarm(e); pop("*sniff sniff*", e->x, e->y - 1.2f, C_GOLD, false); }
		if (!G.climbing && d < .62f) { bust(e->type == EN_DOG ? "A police dog sniffed you out!" : "A cop grabbed you!"); return; }
	}
	bool hasT = false, isLast = false; int tx = 0, ty = 0;
	if (play && G.alarm) {
		if (!G.hidden || (e->type == EN_DOG && !G.climbing && d < 1.6f)) { hasT = true; tx = (int)floorf(G.px); ty = (int)floorf(G.py); }
		else if (G.lastSeen && e->doneId != G.lsId) { hasT = true; isLast = true; tx = G.lsx; ty = G.lsy; }
	}
	e->mode = hasT ? (isLast ? 2 : 1) : 0;
	float sp = DF->spd * (e->type == EN_DOG ? (hasT ? 4.2f : 2.3f) : (hasT ? 3.05f : 1.8f)) * (1 + (G.ex ? .02f + G.level * .015f : fminf(.15f, (G.inf ? G.inf : G.level) * .005f)));
	float cx = e->tx + .5f, cy = e->ty + .5f, dx = cx - e->x, dy = cy - e->y, dd = hyp(dx, dy);
	if (dd < .03f) { e->x = cx; e->y = cy; pick_next(e, hasT, tx, ty, isLast); return; }
	if (solid(e->tx, e->ty) && !((int)floorf(e->x) == e->tx && (int)floorf(e->y) == e->ty)) { e->tx = (int)floorf(e->x); e->ty = (int)floorf(e->y); return; }
	float s = fminf(dd, sp * dt);
	e->x += dx / dd * s; e->y += dy / dd * s;
	if (fabsf(dx) > .01f) e->face = dx > 0 ? 1 : -1;
	float td = atan2f(dy, dx), d2 = td - e->dir; d2 = atan2f(sinf(d2), cosf(d2)); e->dir += d2 * fminf(1, dt * 10);
	int bx = (int)floorf(e->x), by = (int)floorf(e->y);
	if (a->bush[by][bx]) a->rus[by][bx] = .25f;
}

/* ------------------------------------------------------------ player */
static void axis_move(float d, bool xAxis)
{
	if (!d) return;
	float sg = d > 0 ? 1 : -1;
	if (xAxis) {
		G.px += d; if (!blocked(G.px, G.py)) return; G.px -= d;
		int row = (int)floorf(G.py), ahead = (int)floorf(G.px + sg * (R + .12f));
		if (!solid(ahead, row)) { float o = row + .5f - G.py, s = (o > 0 ? 1 : o < 0 ? -1 : 0) * fminf(fabsf(o), fabsf(d)); G.py += s; if (blocked(G.px, G.py)) G.py -= s; }
	} else {
		G.py += d; if (!blocked(G.px, G.py)) return; G.py -= d;
		int col = (int)floorf(G.px), ahead = (int)floorf(G.py + sg * (R + .12f));
		if (!solid(col, ahead)) { float o = col + .5f - G.px, s = (o > 0 ? 1 : o < 0 ? -1 : 0) * fminf(fabsf(o), fabsf(d)); G.px += s; if (blocked(G.px, G.py)) G.px -= s; }
	}
}

void game_update(float dt, float ix, float iy, bool act, bool smoke)
{
	Area *a = A();
	G.time += dt;
	if (G.shake > 0) G.shake -= dt;
	if (G.flash > 0) G.flash -= dt;
	if (G.fade > 0) G.fade -= dt;
	for (int i = 0; i < a->ngroups; i++) {
		Group *gr = &a->groups[i];
		if (gr->vault || G.ex) continue;
		if (gr->closed) { gr->t -= dt; if (gr->t <= 0) { gr->closed = false; gr->cd = 2.5f; } }
		else if (gr->cd > 0) gr->cd -= dt;
	}
	int np = 0;
	for (int i = 0; i < G.nparts; i++) {
		Part *p = &G.parts[i];
		p->x += p->vx * dt; p->y += p->vy * dt; p->vx *= .92f; p->vy *= .92f; p->life -= dt;
		if (p->life > 0) G.parts[np++] = *p;
	}
	G.nparts = np;
	np = 0;
	for (int i = 0; i < G.npops; i++) { G.pops[i].t += dt; if (G.pops[i].t < 1.2f) G.pops[np++] = G.pops[i]; }
	G.npops = np;
	for (int i = 0; i < a->nloot; i++) a->loot[i].b += dt;
	for (int y = 0; y < a->h; y++) for (int x = 0; x < a->w; x++) if (a->rus[y][x] > 0) a->rus[y][x] -= dt;
	if (a->chop) { G.chopT += dt; G.chopX = a->w / 2.0f + (a->w / 2.0f - 2.5f) * sinf(G.chopT * .23f); G.chopY = a->h / 2.0f + (a->h / 2.0f - 2) * sinf(G.chopT * .37f + 1); }
	if (G.state == ST_END) {
		G.endT -= dt;
		for (int i = 0; i < a->nen; i++) a->en[i].anim += dt;
		return;
	}
	if (act) action();
	if (smoke) use_smoke();
	if (G.state != ST_PLAY) return;

	if (G.climbCd > 0) G.climbCd -= dt;
	if (G.climbing) { G.mv = false; G.climbT -= dt; if (G.climbT <= 0) climb_down("Branch snapped!"); }
	else {
		float m = hyp(ix, iy); if (m > 1) { ix /= m; iy /= m; }
		float sp = 3.6f * (1 + .12f * S.up[0]);
		axis_move(ix * sp * dt, true); axis_move(iy * sp * dt, false);
		G.mv = hyp(ix, iy) > .1f;
		if (G.mv) { G.pt += dt; if (fabsf(ix) > .1f) G.face = ix > 0 ? 1 : -1; }
	}
	int ptx = (int)floorf(G.px), pty = (int)floorf(G.py);
	bool inBush = !G.climbing && ptx >= 0 && pty >= 0 && ptx < a->w && pty < a->h && a->bush[pty][ptx];
	bool wasHidden = G.hidden;
	G.hidden = G.climbing || inBush;
	if (inBush && G.mv) a->rus[pty][ptx] = .2f;
	if (G.hidden && !wasHidden && inBush) { snd_play(SFX_HIDE); leaves(ptx + .5f, pty + .5f, 8); pop("HIDDEN", G.px, G.py - 1, C_GREEN, true); }
	if (!G.hidden) { G.lastSeen = false; G.hideT = 0; G.hasSeenTile = true; G.stx = ptx; G.sty = pty; }
	else {
		if (!G.lastSeen && G.hasSeenTile) { G.lastSeen = true; G.lsx = G.stx; G.lsy = G.sty; G.lsId++; }
		G.hideT += dt;
		if (G.alarm && G.hideT > 5) {
			bool clear = true;
			for (int i = 0; i < a->nen; i++) if (hyp(a->en[i].x - G.px, a->en[i].y - G.py) <= 3) clear = false;
			if (clear) {
				G.alarm = false; G.hideT = 0; snd_play(SFX_CLEAR); pop("COAST IS CLEAR", G.px, G.py - 1.2f, C_GREEN, true);
				for (int i = 0; i < a->nen; i++) a->en[i].hasGoal = false;
			}
		}
	}
	if (G.climbing) {
		G.woofT -= dt;
		if (G.woofT <= 0) {
			for (int i = 0; i < a->nen; i++) {
				Enemy *e = &a->en[i];
				if (e->type == EN_DOG && e->stun <= 0 && hyp(e->x - G.px, e->y - G.py) < 2.6f) { pop("WOOF?", e->x, e->y - .9f, C_GOLD, false); snd_play(SFX_WOOF); break; }
			}
			G.woofT = 1.4f;
		}
	}
	G.nearGroup = G.climbing ? -1 : near_gate();
	G.nearTree = G.climbing ? -1 : near_tree();
	if (!G.climbing) {
		for (int i = 0; i < a->nloot; i++) {
			Loot *l = &a->loot[i];
			if (!l->got && hyp(l->x + .5f - G.px, l->y + .5f - G.py) < .55f) {
				int val = (int)roundf(100 * (1 + .25f * S.up[2]));
				l->got = true; G.got++; G.haul += val; snd_play(SFX_LOOT);
				burst(l->x + .5f, l->y + .5f, C_GOLD, 14, 2.5f);
				char vb[16]; snprintf(vb, sizeof vb, "+$%d", val); pop(vb, l->x + .5f, l->y, C_GOLD, false);
				if (G.got == G.need) pop("GETAWAY UNLOCKED!", G.px, G.py - 1.2f, C_GREEN, true);
			}
		}
		for (int k = 0; k < a->nkeys; k++)
			if (!a->keys[k].got && hyp(a->keys[k].x + .5f - G.px, a->keys[k].y + .5f - G.py) < .6f) {
				a->keys[k].got = true; G.key = true; snd_play(SFX_GK);
				burst(a->keys[k].x + .5f, a->keys[k].y + .5f, C_GOLD, 24, 3);
				pop("GOT THE KEY!", G.px, G.py - 1.1f, C_GOLD, true);
			}
		for (int gi = 0; gi < a->ngroups; gi++) {
			Group *gr = &a->groups[gi];
			if (!gr->vault || !gr->closed) continue;
			float dmin = 1e9f;
			for (int k = 0; k < gr->n; k++) dmin = fminf(dmin, hyp(gr->tx[k] + .5f - G.px, gr->ty[k] + .5f - G.py));
			if (dmin >= 1.9f) continue;
			if (G.key) {
				gr->closed = false; G.shake = .4f; snd_play(SFX_SLAM); snd_play(SFX_CLEAR);
				for (int k = 0; k < gr->n; k++) burst(gr->tx[k] + .5f, gr->ty[k] + .5f, C_GREY, 12, 3);
				pop("VAULT OPEN!", gr->midx + .5f, gr->midy - .5f, C_GREEN, true);
			} else if (G.time - G.lastPop > 1.6f) { pop("LOCKED! Find the key", G.px, G.py - .9f, C_PINK, false); G.lastPop = G.time; snd_play(SFX_DENY); }
		}
		if (G.ex) {
			int cx = (int)G.px, cy = (int)G.py;
			for (int y = cy - 6; y <= cy + 6; y++)
				for (int x = cx - 8; x <= cx + 8; x++)
					if (x >= 0 && y >= 0 && x < a->w && y < a->h) a->seen[y][x] = 1;
		}
		if (G.portalLock) {
			bool on = false;
			for (int i = 0; i < a->nportals; i++) if (hyp(a->portals[i].x + .5f - G.px, a->portals[i].y + .5f - G.py) < .8f) on = true;
			if (!on) G.portalLock = false;
		} else
			for (int i = 0; i < a->nportals; i++)
				if (hyp(a->portals[i].x + .5f - G.px, a->portals[i].y + .5f - G.py) < .45f) { go_area(a->portals[i].dir); return; }
		if (a->hasV && hyp(a->vx + .5f - G.px, a->vy + .5f - G.py) < .7f) {
			if (G.got >= G.need) { escape_level(); return; }
			else if (G.time - G.lastPop > 1.5f) { char b[32]; snprintf(b, sizeof b, "Need %d more loot!", G.need - G.got); pop(b, G.px, G.py - .9f, C_PINK, false); G.lastPop = G.time; }
		}
	}
	for (int i = 0; i < a->nen; i++) { up_enemy(&a->en[i], dt); if (G.state != ST_PLAY) return; }
	for (int i = 0; i < a->ndrones; i++) {
		Drone *d = &a->drones[i];
		if (d->off > 0) { d->off -= dt; continue; }
		float sp = 1.5f * DF->spd;
		if (!d->vert) { d->x += d->dir * sp * dt; if (d->x > a->w - 1.5f || d->x < 1.5f) { d->dir *= -1; d->x = fmaxf(1.5f, fminf(a->w - 1.5f, d->x)); } }
		else { d->y += d->dir * sp * dt; if (d->y > a->h - 1.5f || d->y < 1.5f) { d->dir *= -1; d->y = fmaxf(1.5f, fminf(a->h - 1.5f, d->y)); } }
		if (!G.alarm && !G.hidden && hyp(d->x - G.px, d->y - G.py) < 1.15f * fminf(1.15f, DF->vis)) { trigger_alarm(NULL); pop("DRONE SPOTTED YOU!", G.px, G.py - 1, C_RED, true); }
	}
	for (int i = 0; i < a->nlasers; i++) {
		Laser *l = &a->lasers[i];
		if (l->off > 0) { l->off -= dt; l->on = false; continue; }
		l->on = fmodf(G.time + l->ph, 3.2f) < 2;
		if (l->on && !G.alarm && !G.climbing && ptx == l->x && pty == l->y) { trigger_alarm(NULL); pop("LASER!", l->x + .5f, l->y - .4f, C_RED, true); }
	}
	for (int i = 0; i < a->ncams; i++) {
		Cam *c = &a->cams[i];
		c->ang = c->base + sinf(G.time * .9f + c->ph) * .75f;
		if (c->off > 0) { c->off -= dt; continue; }
		if (G.hidden) continue;
		float cx = c->x + .5f, cy = c->y + .5f, dx = G.px - cx, dy = G.py - cy, d = hyp(dx, dy);
		if (d > 5 * fminf(1.15f, DF->vis)) { c->seeT = 0; continue; }
		float da = atan2f(dy, dx) - c->ang; da = atan2f(sinf(da), cosf(da));
		if (fabsf(da) < .42f && los(cx, cy, G.px, G.py)) {
			c->seeT += dt;
			if (!G.alarm && c->seeT > .15f) { trigger_alarm(NULL); pop("CAMERA!", cx, cy - .8f, C_RED, true); }
		} else c->seeT = 0;
	}
	if (a->chop && !G.hidden && hyp(G.chopX - G.px, G.chopY - G.py) < 1.8f) {
		if (!G.alarm) { trigger_alarm(NULL); pop("SPOTTED!", G.px, G.py - 1, C_RED, true); }
		G.chopSpawn -= dt;
		if (G.chopSpawn <= 0 && a->nen < a->maxEn && a->nen < MAX_EN) {
			G.chopSpawn = 6;
			int cand[MAP_W * MAP_H], nc = 0;
			for (int i = 0; i < a->nfloors; i++)
				if (hyp(a->fx[i] - G.px, a->fy[i] - G.py) > 7 && a->gate[(int)a->fy[i]][(int)a->fx[i]] < 0) cand[nc++] = i;
			if (nc) {
				int f = cand[rand() % nc];
				Enemy *e = &a->en[a->nen++];
				memset(e, 0, sizeof *e);
				e->type = EN_COP; e->x = a->fx[f] + .5f; e->y = a->fy[f] + .5f; e->tx = a->fx[f]; e->ty = a->fy[f]; e->face = 1; e->doneId = -1;
				pop("BACKUP!", a->fx[f] + .5f, a->fy[f], C_BLUE, true);
			}
		}
	}
	if (G.alarm) {
		G.alarmLeft -= dt;
		if (G.alarmLeft <= 0) bust("Time ran out and the SWAT team rolled in!");
	}
}

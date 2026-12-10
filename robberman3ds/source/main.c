/* Gatekeep Robber Man for Nintendo 3DS: rendering, menus and input. */
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "sound.h"

#define TOP_W 400
#define BOT_W 320
#define SCR_H 240
#define TS 18.0f
#define K (TS / 32.0f) /* original sprites were drawn for 32px tiles */
#define LOCK_TIME_UI 3.0f

#define RGBA(r, g, b, a) C2D_Color32(r, g, b, a)
#define WHITE RGBA(255, 255, 255, 255)
#define BLACK RGBA(0, 0, 0, 255)
#define GOLD RGBA(255, 200, 61, 255)
#define RED RGBA(255, 59, 79, 255)
#define GREEN RGBA(61, 220, 132, 255)
#define NAVY RGBA(11, 13, 38, 255)
#define PANEL RGBA(26, 30, 72, 255)
#define MUTED RGBA(170, 167, 216, 255)

enum { SC_TITLE, SC_HELP, SC_LEVELS, SC_PLAY, SC_PAUSE, SC_END, SC_SHOP, SC_DIFF };
static int shopTab, shopSel;
static int scene = SC_TITLE;
static int sel = 0, chap = 0;
static float clockT = 0, sirenT = 0;
static bool sirenHi;
static C2D_TextBuf tbuf;

/* chapters: first level index of each, from the original game's ch field */
static const int CH_START[6] = {0, 12, 20, 28, 36, 44};
static const char *CH_NAME[5] = {"Chapter 1: Small Time", "Chapter 2: Getaway City", "Chapter 3: World Tour",
	"Chapter 4: Most Wanted", "Chapter 5: The Last Job"};

/* ------------------------------------------------------------ text */
static void text(float x, float y, float sc, u32 col, int align, const char *fmt, ...)
{
	char buf[256];
	va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
	C2D_Text t;
	C2D_TextParse(&t, tbuf, buf);
	C2D_TextOptimize(&t);
	u32 fl = C2D_WithColor | (align == 1 ? C2D_AlignCenter : align == 2 ? C2D_AlignRight : 0);
	C2D_DrawText(&t, fl, x, y, 0.5f, sc, sc, col);
}

/* outlined text, like the game's pop-ups */
static void otext(float x, float y, float sc, u32 col, int align, const char *s)
{
	static const int o[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, 1}, {-1, 1}, {1, -1}};
	for (int i = 0; i < 8; i++) text(x + o[i][0], y + o[i][1], sc, BLACK, align, "%s", s);
	text(x, y, sc, col, align, "%s", s);
}

static void rect(float x, float y, float w, float h, u32 c) { C2D_DrawRectSolid(x, y, 0.5f, w, h, c); }
static void circ(float x, float y, float r, u32 c) { if (r > 0) C2D_DrawCircleSolid(x, y, 0.5f, r, c); }
static void ell(float x, float y, float rx, float ry, u32 c) { C2D_DrawEllipseSolid(x - rx, y - ry, 0.5f, rx * 2, ry * 2, c); }
static void tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c) { C2D_DrawTriangle(x0, y0, c, x1, y1, c, x2, y2, c, 0.5f); }


/* ------------------------------------------------------------ layout */
static float OX, OY;
static void layout(const Area *a) { OX = (TOP_W - a->w * TS) / 2; OY = (SCR_H - a->h * TS) / 2; }
#define SX(x) (OX + (x) * TS)
#define SY(y) (OY + (y) * TS)

/* ------------------------------------------------------------ sprites */
/* sprite-space helpers: (u,v) in original 32px-tile units around an anchor, flipped by face */
static float ax_, ay_, af_;
static void sp_at(float x, float y, float face) { ax_ = x; ay_ = y; af_ = face; }
static float U(float u) { return ax_ + u * K * af_; }
static float V(float v) { return ay_ + v * K; }
static void srect(float u, float v, float w, float h, u32 c)
{
	float x0 = U(u), x1 = U(u + w);
	rect(fminf(x0, x1), V(v), fabsf(x1 - x0), h * K, c);
}
static void scirc(float u, float v, float r, u32 c) { circ(U(u), V(v), r * K, c); }

typedef struct { u32 shirt, stripe, pants, mask, hat, pom, skin; int x; } Skin;
#define HX(v) (0xFF000000u | (((v) & 0xFF) << 16) | ((v) & 0xFF00) | (((v) >> 16) & 0xFF))
enum { X_NONE, X_NINJA, X_PIRATE, X_DISCO, X_CHEF, X_TUX, X_SANTA, X_GOLD };
static const Skin SKINS[NUM_SKINS] = {
	{HX(0xf4f4f4), HX(0x16161e), HX(0x1d1f2e), HX(0x16161e), HX(0x16161e), HX(0xe8243c), HX(0xf2c39b), X_NONE},
	{HX(0x1b1b22), HX(0x2b2b36), HX(0x111116), HX(0x0d0d12), HX(0x0d0d12), 0, HX(0xf2c39b), X_NINJA},
	{HX(0xf4f4f4), HX(0xc8202e), HX(0x4a3420), 0, 0, 0, HX(0xf2c39b), X_PIRATE},
	{HX(0xffc83d), HX(0xff4fd8), HX(0x7a3cff), 0, 0, 0, HX(0xf2c39b), X_DISCO},
	{HX(0xffffff), HX(0xe3e3ea), HX(0x2b2b33), HX(0x16161e), 0, 0, HX(0xf2c39b), X_CHEF},
	{HX(0x1a1a22), 0, HX(0x111116), HX(0x16161e), 0, 0, HX(0xf2c39b), X_TUX},
	{HX(0xd4202e), 0, HX(0xd4202e), HX(0x16161e), 0, 0, HX(0xf2c39b), X_SANTA},
	{HX(0xf2c230), HX(0xc99a10), HX(0xc99a10), HX(0x8a6a08), HX(0xe0b020), HX(0xfff3a0), HX(0xf0cf6a), X_GOLD},
};
static float sa_ = 1;
static u32 A_(u32 c) { return (c & 0xFFFFFF) | ((u32)(((c >> 24) & 255) * sa_) << 24); }

static void draw_robber_skin(float x, float y, int face, float t, bool moving, int sack, float alpha, int sk)
{
	const Skin *K_ = &SKINS[sk >= 0 && sk < NUM_SKINS ? sk : 0];
	int X = K_->x;
	sa_ = alpha;
	float b = moving ? fabsf(sinf(t * 12)) * 2.2f : 0, leg = moving ? sinf(t * 12) * 3 : 0;
	ell(x, y + 12 * K, 10 * K, 3.8f * K, RGBA(0, 0, 0, 64 * alpha));
	sp_at(x, y - b * K, face);
	if (sack) { scirc(-9, 1, 7 + (sack < 6 ? sack : 6) * .5f, A_(HX(0xb9823f))); srect(-11, -7, 4, 3, A_(HX(0x8a5c26))); }
	srect(-5, 6 + leg * .3f, 4, 7 - leg * .5f, A_(K_->pants));
	srect(1, 6 - leg * .3f, 4, 7 + leg * .5f, A_(K_->pants));
	if (X == X_NINJA) { u32 r = A_(HX(0xe8243c)); srect(-14, -14 + sinf(t * 9) * 2, 8, 2, r); srect(-13, -10 + sinf(t * 9 + 2) * 2, 7, 2, r); }
	if (X == X_DISCO) { u32 h = A_(HX(0x3a2414)); scirc(0, -15, 9, h); scirc(-6, -12, 6.5f, h); scirc(6, -12, 6.5f, h); }
	srect(-7, -4, 14, 13, A_(K_->shirt));
	if (K_->stripe) for (int k = -3; k < 9; k += 4) srect(-7, k, 14, 2, A_(K_->stripe));
	if (X == X_TUX) { srect(-1, -4, 8, 13, A_(WHITE)); srect(3, -3.5f, 4, 2.5f, A_(HX(0xe8243c))); }
	if (X == X_SANTA) { srect(-1, -4, 3, 13, A_(WHITE)); srect(-7, 3, 14, 2.5f, A_(HX(0x16161e))); srect(1, 2.8f, 3, 3, A_(GOLD)); }
	if (X == X_CHEF) { srect(1, -2, 1.6f, 1.6f, A_(HX(0xc9ccd8))); srect(1, 2, 1.6f, 1.6f, A_(HX(0xc9ccd8))); }
	scirc(0, -10, 7.5f, A_(K_->skin));
	if (X == X_SANTA) scirc(2, -5, 6, A_(WHITE));
	if (K_->hat) { scirc(0, -12, 7.8f, A_(K_->hat)); srect(-8, -13, 16, 2.5f, A_(K_->hat)); srect(-7, -12, 14, 4, A_(K_->skin)); }
	if (K_->pom) scirc(-2, -19.5f, 2.2f, A_(K_->pom));
	if (X == X_GOLD) { u32 g = A_(HX(0xffd84a)); srect(-6, -22, 12, 4, g); srect(-6, -24, 2, 3, g); srect(-1, -26, 2, 5, g); srect(4, -24, 2, 3, g); scirc(0, -20, 1.2f, A_(HX(0xe8243c))); }
	if (X == X_NINJA) srect(-8, -14.5f, 16, 2, A_(HX(0xe8243c)));
	if (X == X_PIRATE) { u32 h = A_(HX(0x2a1c12)); srect(-11, -16, 22, 3, h); scirc(0, -18, 5, h); scirc(0, -17, 1.8f, A_(WHITE)); }
	if (X == X_CHEF) { srect(-6, -20, 12, 7, A_(WHITE)); scirc(-4, -22, 4, A_(WHITE)); scirc(0, -24, 4, A_(WHITE)); scirc(4, -22, 4, A_(WHITE)); srect(-6, -15, 12, 2, A_(HX(0xe3e3ea))); }
	if (X == X_TUX) { u32 h = A_(HX(0x16161e)); srect(-9, -15, 18, 2.5f, h); srect(-6, -26, 12, 12, h); srect(-6, -17.5f, 12, 2, A_(HX(0xe8243c))); }
	if (X == X_SANTA) { srect(-8, -19, 16, 6, A_(HX(0xd4202e))); srect(-8.5f, -16, 17, 3.5f, A_(WHITE)); scirc(-10, -20, 2.6f, A_(WHITE)); }
	if (X == X_PIRATE) { srect(-7, -12, 14, 1, A_(HX(0x111111))); scirc(4.2f, -9, 2.6f, A_(HX(0x111111))); srect(-1, -10, 2.5f, 2.5f, A_(WHITE)); }
	else if (X == X_DISCO) { u32 p = A_(HX(0xff4fd8)); srect(-3, -11, 5, 4, p); srect(2.5f, -11, 5, 4, p); }
	else { srect(-6, -11, 13, 4.5f, A_(K_->mask)); srect(-1, -10, 2.5f, 2.5f, A_(WHITE)); srect(3, -10, 2.5f, 2.5f, A_(WHITE)); }
	sa_ = 1;
}

static void draw_robber(float x, float y, int face, float t, bool moving, int sack, float alpha)
{
	draw_robber_skin(x, y, face, t, moving, sack, alpha, S.skin);
}

static void draw_stars(float x, float y, float t)
{
	for (int k = 0; k < 3; k++) {
		float an = t * 4 + k * 2.09f;
		circ(x + cosf(an) * 7, y + sinf(an) * 2.5f, 1.8f, GOLD);
	}
}

static void draw_enemy(const Enemy *e)
{
	float x = SX(e->x), y = SY(e->y);
	float t = e->anim;
	bool mv = e->stun <= 0 && !e->waiting;
	float b = mv ? fabsf(sinf(t * 10)) * 1.6f : 0;
	ell(x, y + 12 * K, 10 * K, 3.8f * K, RGBA(0, 0, 0, 64));
	if (e->type == EN_DOG) {
		sp_at(x, y + 4 * K - b * K, e->face);
		u32 fur = RGBA(138, 92, 46, 255), dark = RGBA(90, 58, 26, 255);
		srect(-9, -2, 16, 8, fur);
		float l = mv ? sinf(t * 16) * 2 : 0;
		srect(-8, 5 + l * .3f, 3, 5, dark); srect(3, 5 - l * .3f, 3, 5, dark);
		scirc(8, -4, 5.5f, fur); srect(10, -3, 5, 3.5f, fur);
		scirc(14.5f, -2, 1.4f, BLACK); srect(5, -10, 3, 5, dark);
		scirc(9, -5, 1.1f, BLACK);
		srect(-12, -3 + sinf(t * 20) * 1.5f, 4, 2, fur);
		srect(-6, -2, 8, 2, RGBA(63, 123, 255, 255)); /* police collar vest */
	} else {
		sp_at(x, y - b * K, e->face);
		bool guard = e->type == EN_GUARD;
		u32 uni = guard ? RGBA(60, 64, 76, 255) : RGBA(47, 95, 224, 255);
		u32 dark = guard ? RGBA(36, 38, 46, 255) : RGBA(29, 42, 107, 255);
		float l = mv ? sinf(t * 12) * 3 : 0;
		srect(-5, 6 + l * .3f, 4, 7 - l * .5f, dark); srect(1, 6 - l * .3f, 4, 7 + l * .5f, dark);
		srect(-7, -4, 14, 13, uni);
		scirc(3, 0, 1.6f, GOLD);
		scirc(0, -10, 7.5f, RGBA(242, 195, 155, 255));
		srect(-8, -18, 16, 6, dark); srect(-9, -13, 18, 2.5f, dark);
		scirc(0, -15, 1.5f, GOLD);
		srect(2, -10, 2, 2.5f, BLACK);
	}
	if (e->stun > 0) draw_stars(x, y - 22 * K, e->anim);
	else if (e->mode == 1) otext(x, y - 30 * K, .5f, RED, 1, "!");
	else if (e->mode == 2) otext(x, y - 30 * K, .5f, GOLD, 1, "?");
}

static void draw_vehicle(const Area *a, bool open, float t)
{
	float x = SX(a->vx + .5f), y = SY(a->vy + .5f);
	u32 glow = open ? RGBA(61, 220, 132, 90 + 60 * sinf(t * 5)) : RGBA(120, 120, 140, 60);
	circ(x, y, TS * .9f, glow);
	sp_at(x, y, 1);
	switch (a->vkind) {
	case V_HELI:
		ell(x, y, 12 * K * 1.2f, 6 * K * 1.2f, RGBA(47, 95, 224, 255));
		srect(9, -2, 16, 3, RGBA(29, 42, 107, 255));
		ell(U(-6), V(-1), 4.5f * K, 3.5f * K, RGBA(143, 211, 255, 255));
		srect(-16 - fabsf(sinf(t * 40)) * 6, -10, 32 + fabsf(sinf(t * 40)) * 12, 1.8f, BLACK);
		break;
	case V_JET:
		ell(x, y, 15 * K, 5 * K, RGBA(230, 232, 240, 255));
		tri(U(-4), V(-2), U(4), V(-2), U(-2), V(-14), RGBA(160, 170, 190, 255));
		tri(U(-4), V(2), U(4), V(2), U(-2), V(14), RGBA(160, 170, 190, 255));
		srect(-15, -6, 4, 6, RGBA(232, 36, 60, 255));
		break;
	case V_BALLOON:
		scirc(0, -8, 11, RGBA(232, 36, 60, 255)); srect(-3, -8, 6, 16, RGBA(255, 200, 61, 160));
		srect(-5, 6, 10, 7, RGBA(138, 92, 46, 255));
		break;
	case V_MOTO:
		scirc(-8, 6, 5, BLACK); scirc(8, 6, 5, BLACK); srect(-8, -2, 16, 6, RGBA(232, 36, 60, 255));
		break;
	case V_TRUCK:
		srect(-16, -10, 32, 20, RGBA(90, 100, 110, 255)); srect(10, -8, 6, 8, RGBA(143, 211, 255, 255));
		srect(-16, 2, 32, 2, GOLD);
		break;
	default:
		srect(-14, -9, 28, 18, RGBA(242, 243, 247, 255));
		srect(-14, 1, 28, 2.5f, RGBA(232, 36, 60, 255));
		srect(6, -7, 6, 6, RGBA(43, 47, 69, 255));
		scirc(-8, 9, 3, BLACK); scirc(8, 9, 3, BLACK);
		break;
	}
	if (open) otext(x, y - TS * 1.25f, .4f, GREEN, 1, "GO!");
}

/* ------------------------------------------------------------ world */
static void draw_tiles(const AreaDef *d, const Area *a, float t)
{
	const Theme *th = &THEMES[d->theme];
	for (int y = 0; y < d->h; y++)
		for (int x = 0; x < d->w; x++) {
			bool wall = a ? a->g[y][x] == 1 : (x == 0 || y == 0 || x == d->w - 1 || y == d->h - 1 || (int)strlen(d->rows[y]) <= x || d->rows[y][x] == '#');
			float sx = SX(x), sy = SY(y);
			if (wall) {
				rect(sx, sy, TS, TS, th->wall);
				rect(sx, sy, TS, TS * .3f, th->top);
			} else {
				rect(sx, sy, TS, TS, ((x + y) & 1) ? th->f2 : th->f1);
			}
		}
}

static void draw_world(float t)
{
	Area *a = &G.areas[G.ai];
	layout(a);
	float shx = 0, shy = 0;
	if (G.shake > 0) { shx = (rand() % 5 - 2) * G.shake * 6; shy = (rand() % 5 - 2) * G.shake * 6; OX += shx; OY += shy; }
	const Theme *th = &THEMES[a->theme];
	draw_tiles(a->def, a, t);
	/* portals */
	for (int i = 0; i < a->nportals; i++) {
		Portal *p = &a->portals[i];
		float x = SX(p->x), y = SY(p->y);
		rect(x + 2, y + 2, TS - 4, TS - 4, RGBA(255, 200, 61, 110 + 60 * sinf(t * 4)));
		otext(x + TS / 2, y + 1, .42f, WHITE, 1, p->dir > 0 ? ">" : "<");
	}
	/* lasers */
	for (int i = 0; i < a->nlasers; i++) {
		Laser *l = &a->lasers[i];
		float x = SX(l->x), y = SY(l->y);
		rect(x + (l->hz ? 0 : TS / 2 - 2), y + (l->hz ? TS / 2 - 2 : 0), l->hz ? 3 : 4, l->hz ? 4 : 3, RGBA(60, 60, 70, 255));
		if (l->on) {
			if (l->hz) rect(x, y + TS / 2 - 1, TS, 2, RGBA(255, 60, 60, 220));
			else rect(x + TS / 2 - 1, y, 2, TS, RGBA(255, 60, 60, 220));
		}
	}
	/* loot */
	for (int i = 0; i < a->nloot; i++) {
		Loot *l = &a->loot[i];
		if (l->got) continue;
		float x = SX(l->x + .5f), y = SY(l->y + .5f) + sinf(l->b * 3) * 1.5f;
		circ(x, y, 9, RGBA(255, 216, 74, 50));
		circ(x, y + 1, 6, RGBA(185, 130, 63, 255));
		rect(x - 2, y - 7, 4, 3, RGBA(138, 92, 38, 255));
		text(x, y - 5, .38f, RGBA(255, 224, 138, 255), 1, "$");
	}
	/* gates */
	for (int gi = 0; gi < a->ngroups; gi++) {
		Group *g = &a->groups[gi];
		for (int k = 0; k < g->n; k++) {
			float x = SX(g->tx[k]), y = SY(g->ty[k]);
			u32 post = RGBA(58, 60, 72, 255), bar = RGBA(141, 146, 168, 255);
			if (g->hz) { rect(x, y + TS / 2 - 2, 2, 4, post); rect(x + TS - 2, y + TS / 2 - 2, 2, 4, post); }
			else { rect(x + TS / 2 - 2, y, 4, 2, post); rect(x + TS / 2 - 2, y + TS - 2, 4, 2, post); }
			if (g->closed) {
				if (g->hz) { rect(x, y + TS / 2 - 3, TS, 6, bar); for (int b = 0; b < 4; b++) rect(x + 2 + b * 4, y + TS / 2 - 3, 1.5f, 6, post); }
				else { rect(x + TS / 2 - 3, y, 6, TS, bar); for (int b = 0; b < 4; b++) rect(x + TS / 2 - 3, y + 2 + b * 4, 6, 1.5f, post); }
				float frac = g->t / lock_time();
				rect(x + 2, y + TS - 3, (TS - 4) * fmaxf(0, fminf(1, frac)), 2, GOLD);
			} else {
				u32 hint = g->cd > 0 ? RGBA(255, 138, 138, 90) : RGBA(255, 200, 61, 70);
				if (G.nearGroup == gi) hint = RGBA(255, 200, 61, 150 + 80 * sinf(t * 8));
				if (g->hz) rect(x, y + TS / 2 - 1, TS, 2, hint); else rect(x + TS / 2 - 1, y, 2, TS, hint);
			}
		}
	}
	/* vehicle */
	if (a->hasV) draw_vehicle(a, G.got >= G.need, t);
	/* cameras: vision cone */
	for (int i = 0; i < a->ncams; i++) {
		Cam *c = &a->cams[i];
		float cx = SX(c->x + .5f), cy = SY(c->y + .5f), r = 5 * TS;
		if (c->off <= 0 && !(G.state == ST_END)) {
			u32 cc = c->seeT > 0 ? RGBA(255, 59, 79, 90) : RGBA(255, 240, 150, 55);
			tri(cx, cy, cx + cosf(c->ang - .42f) * r, cy + sinf(c->ang - .42f) * r, cx + cosf(c->ang + .42f) * r, cy + sinf(c->ang + .42f) * r, cc);
		}
		circ(cx, cy, 4, RGBA(40, 42, 50, 255));
		circ(cx + cosf(c->ang) * 3, cy + sinf(c->ang) * 3, 2, c->off > 0 ? MUTED : RED);
	}
	/* bushes (under player so they hide him) and trees */
	for (int y = 0; y < a->h; y++)
		for (int x = 0; x < a->w; x++) {
			if (!a->bush[y][x]) continue;
			float sw = a->rus[y][x] > 0 ? sinf(t * 40) * 1.2f : 0;
			float bx = SX(x + .5f) + sw, by = SY(y + .5f);
			circ(bx - 4, by + 2, 6, RGBA(44, 114, 48, 255)); circ(bx + 4, by + 2, 6, RGBA(44, 114, 48, 255));
			circ(bx, by - 2, 7, RGBA(58, 154, 60, 255));
			circ(bx - 3, by - 4, 4, RGBA(72, 176, 74, 255));
		}
	/* enemies */
	for (int i = 0; i < a->nen; i++) {
		Enemy *e = &a->en[i];
		if (e->type == EN_GUARD && e->stun <= 0 && G.state == ST_PLAY) {
			float x = SX(e->x), y = SY(e->y), r = 5.5f * TS;
			tri(x, y, x + cosf(e->dir - .5f) * r, y + sinf(e->dir - .5f) * r, x + cosf(e->dir + .5f) * r, y + sinf(e->dir + .5f) * r, RGBA(255, 240, 150, 45));
		}
	}
	/* player (drawn before bushes overlay when hidden) */
	bool inBush = G.hidden && !G.climbing;
	if (!G.climbing) draw_robber(SX(G.px), SY(G.py), G.face, G.pt, G.mv, G.got, inBush ? .45f : 1);
	for (int i = 0; i < a->nen; i++) draw_enemy(&a->en[i]);
	for (int i = 0; i < a->ntrees; i++) {
		Tree *tr = &a->trees[i];
		float x = SX(tr->x + .5f), y = SY(tr->y + .5f);
		rect(x - 2, y, 4, TS / 2, RGBA(110, 70, 40, 255));
		circ(x, y - 3, 10, RGBA(47, 125, 50, 255));
		circ(x - 3, y - 6, 6, RGBA(58, 154, 60, 255));
		circ(x + 4, y - 1, 5, RGBA(72, 176, 74, 255));
	}
	if (G.climbing) {
		Tree *tr = &a->trees[G.climbTree];
		draw_robber(SX(tr->x + .5f), SY(tr->y + .1f), G.face, G.time, false, 0, .8f);
		float f = G.climbT / 6.0f;
		rect(SX(tr->x) - 2, SY(tr->y) - 6, (TS + 4) * f, 3, f > .35f ? GREEN : RED);
	}
	/* drones */
	for (int i = 0; i < a->ndrones; i++) {
		Drone *d = &a->drones[i];
		float x = SX(d->x), y = SY(d->y);
		circ(x, y, 1.15f * TS, d->off > 0 ? RGBA(200, 200, 200, 30) : RGBA(255, 59, 79, 45));
		rect(x - 6, y - 1, 12, 2, RGBA(50, 52, 60, 255)); rect(x - 1, y - 6, 2, 12, RGBA(50, 52, 60, 255));
		for (int k = 0; k < 4; k++) circ(x + (k & 1 ? 6 : -6), y + (k & 2 ? 6 : -6), 3 + sinf(t * 50 + k), RGBA(160, 165, 180, 200));
		circ(x, y, 2.5f, d->off > 0 ? MUTED : RED);
	}
	/* particles */
	for (int i = 0; i < G.nparts; i++) {
		Part *p = &G.parts[i];
		u32 c = p->col;
		float al = fminf(1, p->life * 2);
		c = (c & 0xFFFFFF) | ((u32)(((c >> 24) & 255) * al) << 24);
		circ(SX(p->x), SY(p->y), p->r * K * (p->smoke ? 1.6f : 1), c);
	}
	/* helicopter spotlight */
	if (a->chop) {
		float x = SX(G.chopX), y = SY(G.chopY);
		circ(x, y, 1.8f * TS, RGBA(255, 250, 200, 60));
		sp_at(x, y - 14, 1);
		ell(x, y - 14, 12 * K, 6 * K, RGBA(47, 95, 224, 255));
		srect(9, -2, 16, 3, RGBA(29, 42, 107, 255));
		float rw = fabsf(sinf(t * 40)) * 20 + 3;
		srect(-rw, -8, rw * 2, 1.6f, BLACK);
	}
	/* night tint */
	if (th->night) rect(OX, OY, a->w * TS, a->h * TS, RGBA(10, 10, 40, 60));
	/* pops */
	for (int i = 0; i < G.npops; i++) {
		Pop *p = &G.pops[i];
		float y = SY(p->y) - p->t * 18;
		otext(SX(p->x), y - 8, p->big ? .5f : .4f, p->col, 1, p->txt);
	}
	/* alarm border + flash */
	if (G.alarm && G.state == ST_PLAY) {
		u32 c = RGBA(255, 40, 60, 90 + 80 * (sinf(t * 10) > 0));
		rect(0, 0, TOP_W, 4, c); rect(0, SCR_H - 4, TOP_W, 4, c); rect(0, 0, 4, SCR_H, c); rect(TOP_W - 4, 0, 4, SCR_H, c);
	}
	if (G.flash > 0) rect(0, 0, TOP_W, SCR_H, RGBA(255, 255, 255, (int)(fminf(1, G.flash) * 160)));
	if (G.fade > 0) rect(0, 0, TOP_W, SCR_H, RGBA(0, 0, 0, (int)(fminf(1, G.fade / .45f) * 255)));
	OX -= shx; OY -= shy;
}

/* ------------------------------------------------------------ buttons */
typedef struct { float x, y, w, h; const char *label; u32 col; } Btn;
static int focus;

static void draw_btn(const Btn *b, bool foc)
{
	rect(b->x, b->y + 3, b->w, b->h, RGBA(0, 0, 0, 120));
	rect(b->x, b->y, b->w, b->h, b->col);
	if (foc) { rect(b->x - 2, b->y - 2, b->w + 4, 2, WHITE); rect(b->x - 2, b->y + b->h, b->w + 4, 2, WHITE);
		rect(b->x - 2, b->y, 2, b->h, WHITE); rect(b->x + b->w, b->y, 2, b->h, WHITE); }
	otext(b->x + b->w / 2, b->y + b->h / 2 - 9, .55f, WHITE, 1, b->label);
}

static bool hit(const Btn *b, touchPosition tp) { return tp.px >= b->x && tp.px < b->x + b->w && tp.py >= b->y && tp.py < b->y + b->h; }

/* vertical menu: returns chosen index or -1 */
static int menu(Btn *bs, int n, u32 kd, touchPosition tp)
{
	if (focus >= n) focus = 0;
	if (kd & KEY_DOWN) { focus = (focus + 1) % n; snd_play(SFX_CLICK); }
	if (kd & KEY_UP) { focus = (focus + n - 1) % n; snd_play(SFX_CLICK); }
	if (kd & KEY_A) { snd_play(SFX_CLICK); return focus; }
	if (kd & KEY_TOUCH) for (int i = 0; i < n; i++) if (hit(&bs[i], tp)) { focus = i; snd_play(SFX_CLICK); return i; }
	return -1;
}

static void stars_txt(float x, float y, float sc, int n, int align)
{
	char s[16] = "";
	for (int i = 0; i < 3; i++) strcat(s, i < n ? "★" : "☆");
	otext(x, y, sc, GOLD, align, s);
}

static void mmss(char *b, size_t n, float t) { int s = (int)t; snprintf(b, n, "%d:%02d", s / 60, s % 60); }

/* ------------------------------------------------------------ screens */
static const char *HELP[] = {
	"Sneak in, grab the loot, get to the getaway!",
	"",
	"Circle Pad / D-Pad: move",
	"A: slam or open the nearest gate, climb a tree",
	"B: smoke bomb (stuns cops, jams cameras & lasers)",
	"Spend your cash in the SHOP on skins and gear.",
	"START: pause",
	"",
	"Slam a gate in a cop's face for BONK! +$25.",
	"Cut off a chasing cop for GATEKEPT! +$50.",
	"Hide in bushes or up trees. Dogs can sniff",
	"you out of bushes, but not out of trees.",
	"Grab 60% of the loot to unlock the getaway.",
	"All loot + beat the par time = 3 stars.",
};

static void top_title(float t)
{
	rect(0, 0, TOP_W, SCR_H, NAVY);
	for (int i = 0; i < 40; i++) {
		float x = fmodf(i * 97.3f + t * (6 + i % 5), TOP_W), y = fmodf(i * 53.7f, SCR_H);
		circ(x, y, 1 + (i % 3) * .5f, RGBA(255, 255, 255, 60 + (i % 4) * 30));
	}
	otext(TOP_W / 2, 26, 1.0f, GOLD, 1, "GATEKEEP");
	otext(TOP_W / 2, 62, 1.0f, WHITE, 1, "ROBBER MAN");
	otext(TOP_W / 2, 100, .45f, MUTED, 1, "3DS Edition");
	/* little scene: robber slams a gate on a cop */
	float ph = fmodf(t, 4.0f);
	float gx = 200, gy = 190;
	rect(gx - 50, gy + 14, 100, 3, RGBA(60, 64, 120, 255));
	draw_robber(gx - 40 + sinf(t * 2) * 4, gy - 4, 1, t, true, 3, 1);
	Enemy cop = {0};
	cop.type = EN_COP; cop.anim = t; cop.face = -1; cop.stun = ph > 2 ? 1 : 0;
	OX = 0; OY = 0;
	cop.x = (gx + 40 - (ph < 2 ? (2 - ph) * -10 : 0)) / TS; cop.y = (gy - 4) / TS;
	draw_enemy(&cop);
	if (ph > 2) { rect(gx - 3, gy - 30, 6, 42, RGBA(141, 146, 168, 255)); if (ph < 2.6f) otext(gx + 40, gy - 50, .5f, GOLD, 1, "BONK!"); }
	else rect(gx - 3, gy + 8, 6, 4, RGBA(141, 146, 168, 255));
}

static void top_help(void)
{
	rect(0, 0, TOP_W, SCR_H, NAVY);
	otext(TOP_W / 2, 8, .7f, GOLD, 1, "HOW TO PLAY");
	for (unsigned i = 0; i < sizeof HELP / sizeof *HELP; i++) text(16, 42 + i * 14.5f, .42f, WHITE, 0, "%s", HELP[i]);
}

static void top_levels(float t)
{
	rect(0, 0, TOP_W, SCR_H, NAVY);
	const Level *L = &LEVELS[sel];
	const AreaDef *d = &L->areas[0];
	bool locked = sel >= S.unl;
	/* scaled-down map preview */
	OX = (TOP_W - d->w * TS) / 2; OY = 30;
	float sc = .78f;
	C2D_ViewTranslate(TOP_W * (1 - sc) / 2, 0);
	C2D_ViewScale(sc, sc);
	draw_tiles(d, NULL, t);
	for (int y = 0; y < d->h; y++)
		for (int x = 0; x < d->w && x < (int)strlen(d->rows[y]); x++) {
			char ch = d->rows[y][x];
			float cx = SX(x + .5f), cy = SY(y + .5f);
			if (ch == '$') circ(cx, cy, 4, RGBA(185, 130, 63, 255));
			else if (ch == 'G') rect(cx - 3, cy - 3, 6, 6, RGBA(141, 146, 168, 255));
			else if (ch == 'b') circ(cx, cy, 6, RGBA(58, 154, 60, 255));
			else if (ch == 'T') circ(cx, cy, 7, RGBA(47, 125, 50, 255));
			else if (ch == 'c' || ch == 'w') circ(cx, cy, 5, RGBA(47, 95, 224, 255));
			else if (ch == 'd') circ(cx, cy, 4, RGBA(138, 92, 46, 255));
			else if (ch == 'P') circ(cx, cy, 5, WHITE);
			else if (strchr("VHJMUA", ch)) rect(cx - 6, cy - 4, 12, 8, GREEN);
		}
	if (locked) rect(OX, OY, d->w * TS, d->h * TS, RGBA(0, 0, 0, 170));
	C2D_ViewReset();
	rect(0, 0, TOP_W, 28, RGBA(0, 0, 0, 160));
	otext(10, 4, .55f, GOLD, 0, L->name);
	char b[32];
	if (locked) otext(TOP_W - 10, 5, .5f, MUTED, 2, "LOCKED");
	else stars_txt(TOP_W - 10, 4, .6f, S.stars[sel], 2);
	rect(0, SCR_H - 22, TOP_W, 22, RGBA(0, 0, 0, 160));
	mmss(b, sizeof b, L->par);
	char best[16] = "--";
	if (S.best[sel] > 0) mmss(best, sizeof best, S.best[sel]);
	text(10, SCR_H - 19, .42f, WHITE, 0, "Level %d   Par %s   Best %s%s", sel + 1, b, best, L->nareas > 1 ? "   FINALE" : "");
}

static void top_end(float t)
{
	draw_world(t);
	rect(0, 80, TOP_W, 70, RGBA(0, 0, 0, 170));
	if (G.win) { otext(TOP_W / 2, 88, 1.0f, GOLD, 1, "ESCAPED!"); stars_txt(TOP_W / 2, 124, .7f, G.stars, 1); }
	else { otext(TOP_W / 2, 88, 1.0f, RED, 1, "BUSTED!"); text(TOP_W / 2, 126, .42f, WHITE, 1, "%s", G.reason ? G.reason : ""); }
}

/* bottom screens */
static Btn TB[5] = {{80, 58, 160, 28, "PLAY", 0}, {80, 92, 160, 28, "SHOP", 0}, {80, 126, 160, 28, "DIFFICULTY", 0}, {80, 160, 160, 28, "HOW TO PLAY", 0}, {80, 194, 160, 28, "QUIT", 0}};
static Btn DB[5], STAB[2] = {{8, 6, 150, 28, "WARDROBE", 0}, {162, 6, 150, 28, "GEAR", 0}}, SACT = {170, 200, 140, 32, "", 0}, SBACK = {10, 200, 90, 32, "BACK", 0}, SCELL[8], GROW[4];
static Btn PB[3] = {{80, 60, 160, 36, "RESUME", 0}, {80, 106, 160, 36, "RESTART", 0}, {80, 152, 160, 36, "LEVELS", 0}};
static Btn EB[3] = {{14, 190, 92, 36, "NEXT", 0}, {114, 190, 92, 36, "RETRY", 0}, {214, 190, 92, 36, "LEVELS", 0}};
static Btn HB = {10, 196, 90, 34, "PAUSE", 0}, GB = {110, 150, 200, 80, "GATE (A)", 0}, SB = {10, 150, 90, 40, "SMOKE", 0};
static Btn LB[12], LPLAY = {200, 200, 110, 34, "PLAY", 0}, LBACK = {10, 200, 90, 34, "BACK", 0},
	LPREV = {4, 4, 34, 30, "<", 0}, LNEXT = {282, 4, 34, 30, ">", 0};

static void colors(void)
{
	for (int i = 0; i < 3; i++) { PB[i].col = PANEL; EB[i].col = PANEL; }
	for (int i = 0; i < 5; i++) { TB[i].col = PANEL; DB[i] = (Btn){60, 40 + i * 38, 200, 32, DIFFS[i].n, PANEL}; }
	TB[0].col = RGBA(232, 36, 60, 255); TB[1].col = RGBA(200, 150, 30, 255); TB[2].col = RGBA(63, 123, 255, 255);
	STAB[0].col = STAB[1].col = PANEL; SACT.col = RGBA(232, 36, 60, 255); SBACK.col = PANEL;
	for (int i = 0; i < 8; i++) SCELL[i] = (Btn){12 + (i % 4) * 76, 44 + (i / 4) * 76, 68, 70, "", PANEL};
	for (int i = 0; i < 4; i++) GROW[i] = (Btn){8, 42 + i * 38, 304, 34, "", PANEL}; PB[0].col = RGBA(61, 160, 100, 255); EB[0].col = RGBA(61, 160, 100, 255);
	HB.col = PANEL; GB.col = RGBA(232, 36, 60, 255); SB.col = RGBA(110, 110, 140, 255);
	LPLAY.col = RGBA(232, 36, 60, 255); LBACK.col = PANEL; LPREV.col = PANEL; LNEXT.col = PANEL;
}

static void bottom_bg(void) { rect(0, 0, BOT_W, SCR_H, RGBA(18, 20, 52, 255)); }

static void bot_title(void)
{
	bottom_bg();
	otext(BOT_W / 2, 6, .45f, MUTED, 1, "Robber Man's stash");
	text(BOT_W / 2, 26, .55f, GOLD, 1, "$%d  -  %d heists  -  %s", S.cash, S.heists, DIFFS[S.diff].n);
	for (int i = 0; i < 5; i++) draw_btn(&TB[i], focus == i);
}

static void bot_levels(void)
{
	bottom_bg();
	int first = CH_START[chap], n = CH_START[chap + 1] - first;
	otext(BOT_W / 2, 10, .45f, GOLD, 1, CH_NAME[chap]);
	draw_btn(&LPREV, false); draw_btn(&LNEXT, false);
	for (int i = 0; i < n; i++) {
		int lv = first + i;
		Btn *b = &LB[i];
		b->x = 14 + (i % 4) * 74; b->y = 42 + (i / 4) * 50; b->w = 66; b->h = 44; b->label = "";
		b->col = lv < S.unl ? (LEVELS[lv].nareas > 1 ? RGBA(150, 60, 160, 255) : PANEL) : RGBA(40, 40, 55, 255);
		draw_btn(b, lv == sel);
		if (lv < S.unl) {
			otext(b->x + b->w / 2, b->y + 3, .55f, WHITE, 1, "");
			text(b->x + b->w / 2, b->y + 2, .55f, WHITE, 1, "%d", lv + 1);
			stars_txt(b->x + b->w / 2, b->y + 24, .38f, S.stars[lv], 1);
		} else text(b->x + b->w / 2, b->y + 12, .45f, MUTED, 1, "LOCKED");
	}
	draw_btn(&LBACK, false);
	if (sel < S.unl) draw_btn(&LPLAY, true);
}

static void bot_play(void)
{
	bottom_bg();
	otext(8, 4, .5f, GOLD, 0, G.L->name);
	if (G.nareas > 1) text(312, 6, .4f, MUTED, 2, "%s", G.areas[G.ai].def->name);
	/* loot bar */
	text(8, 30, .45f, WHITE, 0, "Loot %d/%d", G.got, G.totLoot);
	rect(110, 34, 200, 12, RGBA(40, 44, 90, 255));
	if (G.totLoot) rect(110, 34, 200.0f * G.got / G.totLoot, 12, G.got >= G.need ? GREEN : GOLD);
	rect(110 + 200.0f * G.need / (G.totLoot ? G.totLoot : 1), 31, 2, 18, WHITE);
	char tb[16]; mmss(tb, sizeof tb, G.time);
	char pb[16]; mmss(pb, sizeof pb, G.L->par);
	text(8, 54, .45f, WHITE, 0, "Cash $%d", G.haul + G.bonus);
	text(312, 54, .45f, G.time <= G.L->par ? WHITE : MUTED, 2, "Time %s / par %s", tb, pb);
	text(8, 74, .45f, WHITE, 0, "Smoke bombs: %d", S.smoke);
	if (G.gk) text(312, 74, .45f, GREEN, 2, "Gatekept x%d", G.gk);
	if (G.alarm) {
		rect(8, 96, 304, 40, RGBA(120, 10, 30, 255));
		otext(BOT_W / 2, 99, .55f, RED, 1, "");
		text(BOT_W / 2, 100, .6f, WHITE, 1, "ALARM! %d", (int)ceilf(G.alarmLeft));
		text(BOT_W / 2, 120, .38f, WHITE, 1, "Escape or hide until the coast is clear");
	} else if (G.hidden) {
		rect(8, 96, 304, 40, RGBA(20, 90, 50, 255));
		text(BOT_W / 2, 106, .55f, WHITE, 1, G.climbing ? "UP A TREE (A to climb down)" : "HIDDEN IN A BUSH");
	} else {
		text(BOT_W / 2, 100, .42f, MUTED, 1, G.got >= G.need ? "Getaway unlocked! Run to it!" : "Grab loot. Avoid cops' eyes.");
	}
	GB.label = G.climbing ? "CLIMB DOWN" : (G.nearTree >= 0 && G.nearGroup < 0) ? "CLIMB (A)" : "GATE (A)";
	draw_btn(&GB, G.nearGroup >= 0 || G.nearTree >= 0 || G.climbing);
	draw_btn(&SB, false);
	draw_btn(&HB, false);
}

static void bot_pause(void)
{
	bottom_bg();
	otext(BOT_W / 2, 16, .7f, GOLD, 1, "PAUSED");
	for (int i = 0; i < 3; i++) draw_btn(&PB[i], focus == i);
}

static void bot_end(void)
{
	bottom_bg();
	if (G.win) {
		otext(BOT_W / 2, 8, .6f, GOLD, 1, "HEIST COMPLETE");
		char tb[16]; mmss(tb, sizeof tb, G.time);
		text(30, 44, .45f, WHITE, 0, "Loot");              text(290, 44, .45f, WHITE, 2, "%d/%d  $%d", G.got, G.totLoot, G.haul);
		text(30, 64, .45f, WHITE, 0, "Bonks & gatekeeps");  text(290, 64, .45f, WHITE, 2, "$%d", G.bonus);
		text(30, 84, .45f, WHITE, 0, "Stars bonus");        text(290, 84, .45f, WHITE, 2, "$%d", G.stars * 50);
		text(30, 104, .45f, WHITE, 0, "Time");              text(290, 104, .45f, WHITE, 2, "%s", tb);
		rect(30, 126, 260, 1, MUTED);
		text(30, 132, .55f, GOLD, 0, "TOTAL");              text(290, 132, .55f, GOLD, 2, "$%d", G.total);
		if (G.L->finale) text(BOT_W / 2, 162, .42f, GREEN, 1, G.level + 1 < NUM_LEVELS ? "New chapter unlocked!" : "Robber Man retires a legend... for now.");
	} else {
		otext(BOT_W / 2, 8, .6f, RED, 1, "BUSTED!");
		text(BOT_W / 2, 60, .45f, WHITE, 1, "%s", G.reason ? G.reason : "");
		text(BOT_W / 2, 100, .42f, MUTED, 1, "Tip: slam gates on chasing cops,");
		text(BOT_W / 2, 118, .42f, MUTED, 1, "or hide in a bush until the coast is clear.");
	}
	EB[0].label = G.win && G.level + 1 < NUM_LEVELS ? "NEXT" : "RETRY";
	for (int i = 0; i < 3; i++) draw_btn(&EB[i], focus == i);
}

static void pips(float x, float y, int have, int max)
{
	for (int i = 0; i < max; i++) circ(x + i * 12, y, 4.5f, i < have ? GOLD : RGBA(60, 64, 110, 255));
}

static void top_shop(float t)
{
	rect(0, 0, TOP_W, SCR_H, NAVY);
	otext(TOP_W / 2, 6, .7f, GOLD, 1, "THE HIDEOUT SHOP");
	text(TOP_W / 2, 36, .5f, WHITE, 1, "Cash: $%d", S.cash);
	if (shopTab == 0) {
		int k = shopSel;
		rect(150, 70, 100, 120, PANEL);
		draw_robber_skin(200, 140, 1, t, true, 0, 1, k);
		C2D_ViewReset();
		otext(TOP_W / 2, 196, .6f, WHITE, 1, SKIN_INFO[k].n);
		bool has = S.skins & (1u << k);
		text(TOP_W / 2, 218, .45f, has ? GREEN : GOLD, 1, S.skin == k ? "Wearing" : has ? "Owned" : "$%d", SKIN_INFO[k].price);
	} else {
		const ShopItem *it = &SHOP[shopSel];
		int lvl = shopSel == 3 ? S.smoke : S.up[shopSel];
		otext(TOP_W / 2, 90, .7f, WHITE, 1, it->name);
		text(TOP_W / 2, 126, .45f, MUTED, 1, "%s", it->desc);
		pips(TOP_W / 2 - (it->max - 1) * 6, 160, lvl, it->max);
		if (lvl >= it->max) text(TOP_W / 2, 182, .5f, GREEN, 1, "MAXED");
		else text(TOP_W / 2, 182, .5f, GOLD, 1, "Next: $%d", it->price[lvl]);
	}
}

static void bot_shop(void)
{
	bottom_bg();
	for (int i = 0; i < 2; i++) { STAB[i].col = shopTab == i ? RGBA(200, 150, 30, 255) : PANEL; draw_btn(&STAB[i], false); }
	if (shopTab == 0) {
		for (int i = 0; i < NUM_SKINS; i++) {
			draw_btn(&SCELL[i], i == shopSel);
			draw_robber_skin(SCELL[i].x + 34, SCELL[i].y + 40, 1, 0, false, 0, 1, i);
			bool has = S.skins & (1u << i);
			text(SCELL[i].x + 34, SCELL[i].y + 54, .36f, S.skin == i ? GREEN : has ? WHITE : GOLD, 1, S.skin == i ? "ON" : has ? "OWNED" : "$%d", SKIN_INFO[i].price);
		}
		bool has = S.skins & (1u << shopSel);
		static char lb[24];
		if (S.skin == shopSel) snprintf(lb, sizeof lb, "WEARING");
		else if (has) snprintf(lb, sizeof lb, "WEAR (A)");
		else snprintf(lb, sizeof lb, "BUY $%d", SKIN_INFO[shopSel].price);
		SACT.label = lb;
		SACT.col = (!has && S.cash < SKIN_INFO[shopSel].price) || S.skin == shopSel ? RGBA(70, 70, 90, 255) : RGBA(232, 36, 60, 255);
		draw_btn(&SACT, true);
	} else {
		for (int i = 0; i < 4; i++) {
			Btn *b = &GROW[i];
			draw_btn(b, i == shopSel);
			const ShopItem *it = &SHOP[i];
			int lvl = i == 3 ? S.smoke : S.up[i];
			text(b->x + 8, b->y + 8, .45f, WHITE, 0, "%s", it->name);
			pips(b->x + 160, b->y + 17, lvl, it->max);
			if (lvl >= it->max) text(b->x + b->w - 8, b->y + 8, .45f, GREEN, 2, "MAX");
			else text(b->x + b->w - 8, b->y + 8, .45f, S.cash >= it->price[lvl] ? GOLD : MUTED, 2, "$%d", it->price[lvl]);
		}
		static char lb[24];
		int lvl = shopSel == 3 ? S.smoke : S.up[shopSel];
		if (lvl >= SHOP[shopSel].max) snprintf(lb, sizeof lb, "MAXED"); else snprintf(lb, sizeof lb, "BUY $%d", SHOP[shopSel].price[lvl]);
		SACT.label = lb;
		SACT.col = lvl >= SHOP[shopSel].max || S.cash < SHOP[shopSel].price[lvl] ? RGBA(70, 70, 90, 255) : RGBA(232, 36, 60, 255);
		draw_btn(&SACT, true);
	}
	draw_btn(&SBACK, false);
}

static void shop_activate(void)
{
	if (shopTab == 0) {
		int k = shopSel;
		if (S.skins & (1u << k)) { if (S.skin != k) { S.skin = k; save_write(); snd_play(SFX_CLICK); } }
		else if (S.cash >= SKIN_INFO[k].price) { S.cash -= SKIN_INFO[k].price; S.skins |= 1u << k; S.skin = k; save_write(); snd_play(SFX_WIN); }
		else snd_play(SFX_DENY);
	} else snd_play(shop_buy(shopSel) ? SFX_LOOT : SFX_DENY);
}

static void top_diff(void)
{
	rect(0, 0, TOP_W, SCR_H, NAVY);
	otext(TOP_W / 2, 20, .7f, GOLD, 1, "DIFFICULTY");
	const Diff *d = &DIFFS[focus < 5 ? focus : 2];
	otext(TOP_W / 2, 90, .9f, d->col, 1, d->n);
	text(TOP_W / 2, 140, .45f, WHITE, 1, "%s", d->d);
	text(TOP_W / 2, 200, .4f, MUTED, 1, "Current: %s", DIFFS[S.diff].n);
}

static void bot_diff(void)
{
	bottom_bg();
	otext(BOT_W / 2, 8, .5f, GOLD, 1, "Pick your challenge");
	for (int i = 0; i < 5; i++) { DB[i].col = S.diff == i ? RGBA(200, 150, 30, 255) : PANEL; draw_btn(&DB[i], focus == i); }
}

/* ------------------------------------------------------------ flow */
static void start_level(int lv)
{
	game_load(lv);
	scene = SC_PLAY; sirenT = 0;
}

static void open_levels(void)
{
	scene = SC_LEVELS;
	if (sel >= S.unl) sel = S.unl - 1;
	for (chap = 0; chap < 4 && sel >= CH_START[chap + 1]; chap++);
}

int main(void)
{
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2);
	C2D_Prepare();
	C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	tbuf = C2D_TextBufNew(8192);
	snd_init();
	save_read();
	colors();
	sel = S.unl - 1;
	srand(osGetTime());
	u64 last = osGetTime();
	bool quit = false;

	while (aptMainLoop() && !quit) {
		u64 now = osGetTime();
		float dt = (now - last) / 1000.0f; last = now;
		if (dt > .05f) dt = .05f;
		clockT += dt;
		hidScanInput();
		u32 kd = hidKeysDown(), kh = hidKeysHeld();
		touchPosition tp; hidTouchRead(&tp);

		switch (scene) {
		case SC_TITLE: {
			int c = menu(TB, 5, kd, tp);
			if (c == 0) open_levels();
			else if (c == 1) { scene = SC_SHOP; shopTab = 0; shopSel = S.skin; }
			else if (c == 2) { scene = SC_DIFF; focus = S.diff; }
			else if (c == 3) scene = SC_HELP;
			else if (c == 4 || (kd & KEY_START)) quit = true;
			break;
		}
		case SC_SHOP: {
			int n = shopTab == 0 ? NUM_SKINS : 4, old = shopSel;
			if (shopTab == 0) {
				if (kd & KEY_RIGHT) shopSel = (shopSel + 1) % n;
				if (kd & KEY_LEFT) shopSel = (shopSel + n - 1) % n;
				if (kd & (KEY_DOWN | KEY_UP)) shopSel = (shopSel + 4) % n;
			} else {
				if (kd & KEY_DOWN) shopSel = (shopSel + 1) % n;
				if (kd & KEY_UP) shopSel = (shopSel + n - 1) % n;
			}
			if (kd & (KEY_L | KEY_R)) { shopTab ^= 1; shopSel = shopTab == 0 ? S.skin : 0; }
			if (kd & KEY_TOUCH) {
				for (int i = 0; i < 2; i++) if (hit(&STAB[i], tp) && shopTab != i) { shopTab = i; shopSel = i == 0 ? S.skin : 0; snd_play(SFX_CLICK); }
				for (int i = 0; i < n; i++) if (hit(shopTab == 0 ? &SCELL[i] : &GROW[i], tp)) shopSel = i;
				if (hit(&SACT, tp)) shop_activate();
				if (hit(&SBACK, tp)) { scene = SC_TITLE; focus = 1; snd_play(SFX_CLICK); }
			}
			if (shopSel != old) snd_play(SFX_CLICK);
			if (kd & KEY_A) shop_activate();
			if (kd & KEY_B) { scene = SC_TITLE; focus = 1; snd_play(SFX_CLICK); }
			break;
		}
		case SC_DIFF: {
			int c = menu(DB, 5, kd, tp);
			if (c >= 0) { S.diff = c; save_write(); scene = SC_TITLE; focus = 2; }
			if (kd & KEY_B) { scene = SC_TITLE; focus = 2; }
			break;
		}
		case SC_HELP:
			if (kd & (KEY_A | KEY_B | KEY_TOUCH | KEY_START)) { scene = SC_TITLE; focus = 3; snd_play(SFX_CLICK); }
			break;
		case SC_LEVELS: {
			int first = CH_START[chap], n = CH_START[chap + 1] - first;
			int old = sel;
			if (kd & KEY_RIGHT) sel++;
			if (kd & KEY_LEFT) sel--;
			if (kd & KEY_DOWN) sel += 4;
			if (kd & KEY_UP) sel -= 4;
			bool chg = false;
			if ((kd & KEY_R) || ((kd & KEY_TOUCH) && hit(&LNEXT, tp))) { if (chap < 4) { chap++; sel = CH_START[chap]; chg = true; } }
			if ((kd & KEY_L) || ((kd & KEY_TOUCH) && hit(&LPREV, tp))) { if (chap > 0) { chap--; sel = CH_START[chap]; chg = true; } }
			if (!chg) {
				if (sel < 0) sel = 0;
				if (sel >= NUM_LEVELS) sel = NUM_LEVELS - 1;
				if (sel < first || sel >= first + n) { for (chap = 0; chap < 4 && sel >= CH_START[chap + 1]; chap++); }
			}
			if (sel != old) snd_play(SFX_CLICK);
			if (kd & KEY_TOUCH) {
				for (int i = 0; i < n; i++) if (hit(&LB[i], tp)) { if (sel == first + i && sel < S.unl) start_level(sel); else { sel = first + i; snd_play(SFX_CLICK); } }
				if (hit(&LPLAY, tp) && sel < S.unl) start_level(sel);
				if (hit(&LBACK, tp)) { scene = SC_TITLE; focus = 0; }
			}
			if ((kd & KEY_A) && sel < S.unl && scene == SC_LEVELS) start_level(sel);
			if (kd & KEY_B) { scene = SC_TITLE; focus = 0; }
			break;
		}
		case SC_PLAY: {
			circlePosition cp; hidCircleRead(&cp);
			float ix = cp.dx / 150.0f, iy = -cp.dy / 150.0f;
			if (fabsf(ix) < .15f) ix = 0;
			if (fabsf(iy) < .15f) iy = 0;
			if (kh & KEY_DLEFT) ix = -1;
			if (kh & KEY_DRIGHT) ix = 1;
			if (kh & KEY_DUP) iy = -1;
			if (kh & KEY_DDOWN) iy = 1;
			bool act = kd & (KEY_A | KEY_Y), smk = kd & (KEY_B | KEY_X);
			if (kd & KEY_TOUCH) { if (hit(&GB, tp)) act = true; if (hit(&SB, tp)) smk = true; }
			if ((kd & KEY_START) || ((kd & KEY_TOUCH) && hit(&HB, tp))) { scene = SC_PAUSE; focus = 0; snd_play(SFX_CLICK); break; }
			game_update(dt, ix, iy, act, smk);
			if (G.alarm && G.state == ST_PLAY) { sirenT -= dt; if (sirenT <= 0) { sirenT = .3f; sirenHi = !sirenHi; snd_play(sirenHi ? SFX_SIREN_HI : SFX_SIREN_LO); } }
			if (G.state == ST_END && G.endT <= 0) { scene = SC_END; focus = 0; }
			break;
		}
		case SC_PAUSE: {
			int c = menu(PB, 3, kd, tp);
			if (c == 0 || (kd & (KEY_START | KEY_B))) scene = SC_PLAY;
			else if (c == 1) start_level(G.level);
			else if (c == 2) { sel = G.level; open_levels(); }
			break;
		}
		case SC_END: {
			game_update(dt, 0, 0, false, false);
			if (kd & KEY_LEFT) { focus = (focus + 2) % 3; }
			if (kd & KEY_RIGHT) { focus = (focus + 1) % 3; }
			int c = -1;
			if (kd & KEY_A) c = focus;
			if (kd & KEY_TOUCH) for (int i = 0; i < 3; i++) if (hit(&EB[i], tp)) c = i;
			if (c >= 0) snd_play(SFX_CLICK);
			if (c == 0) { if (G.win && G.level + 1 < NUM_LEVELS) { sel = G.level + 1; start_level(sel); } else start_level(G.level); }
			else if (c == 1) start_level(G.level);
			else if (c == 2) { sel = G.win && G.level + 1 < NUM_LEVELS ? G.level + 1 : G.level; open_levels(); }
			break;
		}
		}

		C2D_TextBufClear(tbuf);
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TargetClear(top, NAVY);
		C2D_SceneBegin(top);
		switch (scene) {
		case SC_TITLE: top_title(clockT); break;
		case SC_SHOP: top_shop(clockT); break;
		case SC_DIFF: top_diff(); break;
		case SC_HELP: top_help(); break;
		case SC_LEVELS: top_levels(clockT); break;
		case SC_PLAY: draw_world(G.time); break;
		case SC_PAUSE: draw_world(G.time); rect(0, 0, TOP_W, SCR_H, RGBA(0, 0, 0, 140)); otext(TOP_W / 2, 100, 1.0f, WHITE, 1, "PAUSED"); break;
		case SC_END: top_end(G.time); break;
		}
		C2D_TargetClear(bot, NAVY);
		C2D_SceneBegin(bot);
		switch (scene) {
		case SC_TITLE: case SC_HELP: bot_title(); if (scene == SC_HELP) { rect(0, 0, BOT_W, SCR_H, RGBA(0, 0, 0, 150)); otext(BOT_W / 2, 110, .5f, WHITE, 1, "Press any button to go back"); } break;
		case SC_LEVELS: bot_levels(); break;
		case SC_SHOP: bot_shop(); break;
		case SC_DIFF: bot_diff(); break;
		case SC_PLAY: bot_play(); break;
		case SC_PAUSE: bot_pause(); break;
		case SC_END: bot_end(); break;
		}
		C3D_FrameEnd(0);
	}

	C2D_TextBufDelete(tbuf);
	snd_exit();
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	return 0;
}

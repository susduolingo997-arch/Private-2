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

enum { SC_TITLE, SC_HELP, SC_LEVELS, SC_PLAY, SC_PAUSE, SC_END, SC_SHOP, SC_DIFF, SC_INF, SC_EX };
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
static void layout(const Area *a)
{
	OX = (TOP_W - a->w * TS) / 2; OY = (SCR_H - a->h * TS) / 2;
	/* big maps: the camera follows Robber Man */
	if (a->w * TS > TOP_W) OX = fminf(0, fmaxf(TOP_W - a->w * TS, TOP_W / 2 - G.px * TS));
	if (a->h * TS > SCR_H) OY = fminf(0, fmaxf(SCR_H - a->h * TS, SCR_H / 2 - G.py * TS));
}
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

/* ------------------------------------------------------------ tiles */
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

/* ------------------------------------------------------------ world */
/* Everything here mirrors draw() in the original game. Coordinates are in the
 * original's world pixels (32 per tile) and scaled by AS to the 3DS. */
#include "art.h"
#include "ui_text.h"
#define AS (TS / 32.0f)
#define T32 32.0f
static C2D_SpriteSheet sheets[NUM_SHEETS];
static C2D_SpriteSheet bgs[MAX_AREAS];
static int bgLevel = -1;
static C2D_SpriteSheet prevBg;
static int prevLevel = -1;

static void art_init(void)
{
	for (int i = 0; i < NUM_SHEETS; i++) sheets[i] = C2D_SpriteSheetLoad(SHEET_FILES[i]);
}

static C2D_SpriteSheet load_bg(int level, int area)
{
	char p[48];
	if (level >= 2000) snprintf(p, sizeof p, "romfs:/gfx/ex_%02d_0.t3x", level - 2000);
	else if (level >= 1000) snprintf(p, sizeof p, "romfs:/gfx/inf_%02d_%d.t3x", (level - 1000) / INF_VAR + 1, (level - 1000) % INF_VAR);
	else snprintf(p, sizeof p, "romfs:/gfx/bg_%02d_%d.t3x", level, area);
	return C2D_SpriteSheetLoad(p);
}

static void ensure_bgs(void)
{
	if (bgLevel == G.bgId) return;
	for (int i = 0; i < MAX_AREAS; i++) if (bgs[i]) { C2D_SpriteSheetFree(bgs[i]); bgs[i] = NULL; }
	for (int i = 0; i < G.nareas; i++) bgs[i] = load_bg(G.bgId, i);
	bgLevel = G.bgId;
}

static float artScale = 1;
static void art(int id, float x, float y, int face, float alpha)
{
	const ArtRef *r = &ART[id];
	if (!sheets[r->sheet]) return;
	C2D_Image img = C2D_SpriteSheetGetImage(sheets[r->sheet], r->idx);
	C2D_ImageTint tint;
	if (alpha < 1) C2D_AlphaImageTint(&tint, alpha);
	float k = artScale;
	if (k == 1) { x = floorf(x + .5f); y = floorf(y + .5f); }
	if (face >= 0) C2D_DrawImageAt(img, x - r->ax * k, y - r->ay * k, 0.5f, alpha < 1 ? &tint : NULL, k, k);
	else C2D_DrawImageAt(img, x + r->ax * k, y - r->ay * k, 0.5f, alpha < 1 ? &tint : NULL, -k, k);
}

/* world-pixel drawing helpers */
#define WXp(x) (OX + (x) * AS)
#define WYp(y) (OY + (y) * AS)
static void fr(float x, float y, float w, float h, u32 c) { rect(WXp(x), WYp(y), w * AS, h * AS, c); }
static void fc(float x, float y, float r, u32 c) { circ(WXp(x), WYp(y), r * AS, c); }
static void fe(float x, float y, float rx, float ry, u32 c) { ell(WXp(x), WYp(y), rx * AS, ry * AS, c); }
static void arc(float x, float y, float r, float a0, float a1, float w, u32 c)
{
	int n = (int)(fabsf(a1 - a0) / .2f) + 1;
	for (int i = 0; i < n; i++) {
		float b0 = a0 + (a1 - a0) * i / n, b1 = a0 + (a1 - a0) * (i + 1) / n;
		C2D_DrawLine(WXp(x + cosf(b0) * r), WYp(y + sinf(b0) * r), c, WXp(x + cosf(b1) * r), WYp(y + sinf(b1) * r), c, w * AS, 0.5f);
	}
}
static void quad(float cx, float cy, float ang, float x0, float y0, float w, float h, u32 c)
{
	float cs = cosf(ang), sn = sinf(ang), px[4] = {x0, x0 + w, x0 + w, x0}, py[4] = {y0, y0, y0 + h, y0 + h}, X[4], Y[4];
	for (int i = 0; i < 4; i++) { X[i] = WXp(cx + px[i] * cs - py[i] * sn); Y[i] = WYp(cy + px[i] * sn + py[i] * cs); }
	tri(X[0], Y[0], X[1], Y[1], X[2], Y[2], c); tri(X[0], Y[0], X[2], Y[2], X[3], Y[3], c);
}

static int walk_frame(float t, float rate) { float per = 6.2831853f / rate; int f = (int)(fmodf(t, per) / per * WALK_FRAMES); return f < 0 ? 0 : f % WALK_FRAMES; }

/* sight cone clipped by walls, like the original raycast */
static void cone(const Area *a, float ox, float oy, float ang, float half, float maxr, u32 col)
{
	float px[13], py[13];
	for (int k = 0; k <= 12; k++) {
		float an = ang - half + 2 * half * k / 12, r = 0;
		while (r < maxr) {
			r += .2f;
			float xx = ox + cosf(an) * r, yy = oy + sinf(an) * r;
			if (xx < 0 || yy < 0 || xx >= a->w || yy >= a->h || a->g[(int)yy][(int)xx] >= 1) break;
		}
		px[k] = WXp((ox + cosf(an) * r) * T32); py[k] = WYp((oy + sinf(an) * r) * T32);
	}
	float cx = WXp(ox * T32), cy = WYp(oy * T32);
	for (int k = 0; k < 12; k++) tri(cx, cy, px[k], py[k], px[k + 1], py[k + 1], col);
}

static void draw_robber_at(float x, float y, int face, float t, bool moving, int sack, int skin)
{
	/* x,y in screen px */
	if (sack) {
		float b = moving ? fabsf(sinf(t * 12)) * 2.2f : 0;
		art(ART_SACK1 + (sack < 6 ? sack : 6) - 1, x, y - b * AS, face, 1);
	}
	int base = ART_ROBBER_CLASSIC_IDLE + skin * (WALK_FRAMES + 1);
	art(moving ? base + 1 + walk_frame(t, 12) : base, x, y, face, 1);
}

static void draw_enemy_sprite(const Enemy *e)
{
	float x = SX(e->x), y = SY(e->y);
	bool mv = e->stun <= 0 && !e->waiting;
	int base = e->type == EN_DOG ? ART_DOG_IDLE : e->type == EN_GUARD ? ART_GUARD_IDLE : ART_COP_IDLE;
	art(mv ? base + 1 + walk_frame(e->anim, e->type == EN_DOG ? 16 : 10) : base, x, y, e->face, 1);
	float ty = e->type == EN_DOG ? y - 2 * AS : y;
	if (e->stun > 0) {
		for (int k = 0; k < 3; k++) { float a = e->anim * 5 + k * 2.1f; art(ART_STAR, x + cosf(a) * 9 * AS, ty + (-22 + sinf(a) * 3) * AS, 1, 1); }
	} else if (G.state == ST_PLAY) {
		if (e->waiting || e->mode == 2) art(ART_TAG_SEARCH, x, ty - 23 * AS, 1, 1);
		else if (e->mode == 1) art(ART_TAG_CHASE, x, ty - 23 * AS, 1, 1);
	}
}

static int veh_base(int kind)
{
	switch (kind) {
	case V_HELI: return ART_HELI_SHUT0;
	case V_JET: return ART_JET_SHUT0;
	case V_MOTO: return ART_MOTO_SHUT0;
	case V_TRUCK: return ART_TRUCK_SHUT0;
	case V_BALLOON: return ART_BALLOON_SHUT0;
	case V_TRAIN: return ART_TRAIN_SHUT0;
	case V_TREASURE: return ART_TREASURE_SHUT0;
	default: return ART_VAN_SHUT0;
	}
}

static void draw_gates(const Area *a, float t)
{
	const float T = T32;
	for (int gi = 0; gi < a->ngroups; gi++) {
		const Group *gr = &a->groups[gi];
		for (int k = 0; k < gr->n; k++) {
			float px = gr->tx[k] * T, py = gr->ty[k] * T;
			bool hz = gr->hz, first = k == 0, last = k == gr->n - 1, mid = gr->tx[k] == gr->midx && gr->ty[k] == gr->midy;
			if (gr->closed && gr->vault) {
				fr(px, py, T, T, RGBA(61, 67, 80, 255)); fr(px + 2, py + 2, T - 4, T - 4, RGBA(201, 204, 216, 255));
				for (int b = 0; b < 3; b++) fr(px + 4, py + 7 + b * 8, T - 8, 2, RGBA(141, 146, 168, 255));
				if (mid) { fc(px + T / 2, py + T / 2, 9, RGBA(61, 67, 80, 255)); fc(px + T / 2, py + T / 2, 6.5f, RGBA(201, 204, 216, 255)); fc(px + T / 2, py + T / 2, 2.2f, RGBA(255, 59, 79, 255)); }
				continue;
			}
			if (gr->closed) {
				u32 sh = RGBA(0, 0, 0, 64), bar = G.ex ? RGBA(61, 220, 132, 255) : RGBA(141, 146, 168, 255);
				if (hz) { fr(px, py + T / 2 - 5, T, 14, sh); fr(px, py + T / 2 - 8, T, 3, bar); fr(px, py + T / 2 + 5, T, 3, bar); for (int b = 0; b < 7; b++) fr(px + 2 + b * 4.4f, py + T / 2 - 8, 2.4f, 16, bar); }
				else { fr(px + T / 2 - 5, py, 14, T, sh); fr(px + T / 2 - 8, py, 3, T, bar); fr(px + T / 2 + 5, py, 3, T, bar); for (int b = 0; b < 7; b++) fr(px + T / 2 - 8, py + 2 + b * 4.4f, 16, 2.4f, bar); }
				if (mid && !G.ex) {
					fr(px + T / 2 - 4, py + T / 2 - 2, 8, 7, GOLD);
					arc(px + T / 2, py + T / 2 - 2, 2.6f, 3.14159f, 6.2832f, 1.6f, GOLD);
					float fr_ = fmaxf(0, gr->t / lock_time());
					arc(px + T / 2, py + T / 2, 14, -1.5708f, -1.5708f + 6.2832f * fr_, 2.5f, RGBA(255, 200, 61, 230));
				}
			} else {
				u32 d = RGBA(0, 0, 0, 51);
				for (int b = 0; b < 6; b++) { if (hz) fr(px + 2 + b * 5.2f, py + T / 2 - 1, 3, 2, d); else fr(px + T / 2 - 1, py + 2 + b * 5.2f, 2, 3, d); }
				if (gr->cd > 0 && mid) arc(px + T / 2, py + T / 2, 7, -1.5708f, -1.5708f + 6.2832f * (gr->cd / 2.5f), 2, RGBA(255, 59, 79, 217));
			}
			u32 post = RGBA(58, 60, 72, 255);
			if (hz) { if (first) fr(px - 3, py + T / 2 - 7, 6, 14, post); if (last) fr(px + T - 3, py + T / 2 - 7, 6, 14, post); }
			else { if (first) fr(px + T / 2 - 7, py - 3, 14, 6, post); if (last) fr(px + T / 2 - 7, py + T - 3, 14, 6, post); }
			if (G.nearGroup == gi && G.state == ST_PLAY) {
				u32 c = RGBA(255, 255, 255, (int)((.55f + .4f * sinf(t * 8)) * 255));
				fr(px + 1, py + 1, T - 2, 2, c); fr(px + 1, py + T - 3, T - 2, 2, c); fr(px + 1, py + 1, 2, T - 2, c); fr(px + T - 3, py + 1, 2, T - 2, c);
			}
		}
	}
}

static void draw_world(float t)
{
	Area *a = &G.areas[G.ai];
	const float T = T32;
	ensure_bgs();
	layout(a);
	float shx = 0, shy = 0;
	if (G.shake > 0) { shx = ((rand() % 100) / 100.0f - .5f) * G.shake * 14 * AS; shy = ((rand() % 100) / 100.0f - .5f) * G.shake * 14 * AS; OX += shx; OY += shy; }
	const Theme *th = &THEMES[a->theme];
	if (bgs[G.ai]) C2D_DrawImageAt(C2D_SpriteSheetGetImage(bgs[G.ai], 0), OX, OY, 0.5f, NULL, 1, 1);
	else draw_tiles(a->def, a, t);
	bool open = G.got >= G.need;
	if (a->hasV) art(veh_base(a->vkind) + (open ? 4 : 0) + ((int)(t * 8) & 3), SX(a->vx + .5f), SY(a->vy + .5f), 1, 1);
	for (int k = 0; k < a->nkeys; k++) if (!a->keys[k].got) art(ART_KEY, SX(a->keys[k].x), SY(a->keys[k].y) + sinf(t * 3) * 1.2f, 1, 1);
	/* loot */
	for (int i = 0; i < a->nloot; i++) {
		Loot *l = &a->loot[i];
		if (!l->got) art(ART_LOOT, SX(l->x + .5f), SY(l->y + .5f) + sinf(l->b * 3) * 1.5f * AS, 1, 1);
	}
	draw_gates(a, t);
	/* lasers */
	for (int i = 0; i < a->nlasers; i++) {
		Laser *l = &a->lasers[i];
		float px = l->x * T, py = l->y * T;
		u32 post = RGBA(42, 45, 54, 255);
		if (l->hz) { fr(px - 2, py + T / 2 - 4, 5, 8, post); fr(px + T - 3, py + T / 2 - 4, 5, 8, post); }
		else { fr(px + T / 2 - 4, py - 2, 8, 5, post); fr(px + T / 2 - 4, py + T - 3, 8, 5, post); }
		if (l->on && l->off <= 0) {
			for (int k = -1; k <= 1; k++) {
				if (l->hz) { fr(px, py + T / 2 + k * 5 - 2.5f, T, 5, RGBA(255, 59, 79, 50)); fr(px, py + T / 2 + k * 5 - .75f, T, 1.5f, RGBA(255, 59, 79, 230)); }
				else { fr(px + T / 2 + k * 5 - 2.5f, py, 5, T, RGBA(255, 59, 79, 50)); fr(px + T / 2 + k * 5 - .75f, py, 1.5f, T, RGBA(255, 59, 79, 230)); }
			}
		} else {
			u32 c = l->off > 0 ? RGBA(68, 68, 68, 255) : RGBA(90, 26, 26, 255);
			if (l->hz) { fc(px + 1, py + T / 2, 1.5f, c); fc(px + T - 1, py + T / 2, 1.5f, c); }
			else { fc(px + T / 2, py + 1, 1.5f, c); fc(px + T / 2, py + T - 1, 1.5f, c); }
		}
	}
	/* cameras */
	for (int i = 0; i < a->ncams; i++) {
		Cam *c = &a->cams[i];
		float cx = c->x * T + 16, cy = c->y * T + 16;
		if (c->off <= 0) cone(a, c->x + .5f, c->y + .5f, c->ang, .42f, 5, c->seeT > 0 ? RGBA(255, 59, 79, 82) : RGBA(255, 110, 90, 43));
		fc(cx + 1, cy + 2, 7, RGBA(0, 0, 0, 77));
		fc(cx, cy, 6, RGBA(42, 45, 54, 255));
		quad(cx, cy, c->ang, -3, -4.5f, 13, 9, c->off > 0 ? RGBA(119, 119, 119, 255) : RGBA(212, 215, 230, 255));
		fc(cx + cosf(c->ang) * 10, cy + sinf(c->ang) * 10, 2.6f, RGBA(17, 17, 17, 255));
		fc(cx - 4, cy - 4, 1.7f, c->off > 0 ? RGBA(68, 68, 68, 255) : ((int)(t * 2) & 1 ? RED : RGBA(90, 26, 26, 255)));
	}
	/* guard cones and cop vision */
	for (int i = 0; i < a->nen; i++) {
		Enemy *e = &a->en[i];
		if (e->type == EN_GUARD && e->stun <= 0) cone(a, e->x, e->y, e->dir, .5f, 5.5f * DIFFS[S.diff].vis, RGBA(255, 230, 120, 40));
	}
	if (!G.alarm && G.state == ST_PLAY)
		for (int i = 0; i < a->nen; i++) {
			Enemy *e = &a->en[i];
			if (e->stun > 0 || e->type == EN_GUARD) continue;
			circ(SX(e->x), SY(e->y), (e->type == EN_DOG ? 3.6f : 4.5f) * DIFFS[S.diff].vis * TS, G.hidden ? RGBA(150, 255, 170, 15) : RGBA(255, 230, 120, 23));
		}
	/* entities sorted by y */
	int order[MAX_EN + 1], n = 0;
	for (int i = 0; i < a->nen; i++) order[n++] = i;
	bool showP = !G.climbing && !(G.state == ST_END && G.win);
	if (showP) order[n++] = -1;
	for (int i = 1; i < n; i++)
		for (int j = i; j > 0; j--) {
			float yj = order[j] < 0 ? G.py : a->en[order[j]].y, yk = order[j - 1] < 0 ? G.py : a->en[order[j - 1]].y;
			if (yj < yk) { int tmp = order[j]; order[j] = order[j - 1]; order[j - 1] = tmp; } else break;
		}
	for (int i = 0; i < n; i++) {
		if (order[i] < 0) draw_robber_at(SX(G.px), SY(G.py), G.face, G.pt, G.mv, G.got, S.skin);
		else draw_enemy_sprite(&a->en[order[i]]);
	}
	/* bushes and trees on top */
	int ptx = (int)floorf(G.px), pty = (int)floorf(G.py);
	for (int y = 0; y < a->h; y++)
		for (int x = 0; x < a->w; x++) {
			if (!a->bush[y][x]) continue;
			int berry = (x * 7 + y * 13) & 1;
			int id = a->rus[y][x] > 0 ? ART_BUSH0_RUS0 + ((int)(t * 30) & 3) : ART_BUSH0;
			if (berry) id += ART_BUSH1 - ART_BUSH0;
			art(id, OX + x * TS, OY + y * TS, 1, 1);
			if (G.hidden && !G.climbing && x == ptx && y == pty)
				art(fmodf(t, 3) < .12f ? ART_EYES_BLINK : (G.face > 0 ? ART_EYESR : ART_EYESL), OX + x * TS, OY + y * TS, 1, 1);
		}
	for (int i = 0; i < a->ntrees; i++) {
		Tree *tr = &a->trees[i];
		art(((tr->x * 5 + tr->y * 3) & 1) ? ART_TREE1 : ART_TREE0, OX + tr->x * TS, OY + tr->y * TS, 1, 1);
		bool up = G.climbing && G.climbTree == i;
		if (up) {
			art(ART_TREE_HEAD, OX + tr->x * TS, OY + tr->y * TS, 1, 1);
			arc(tr->x * T + 16, tr->y * T + 8, 22, -1.5708f, -1.5708f + 6.2832f * G.climbT / 6.0f, 2.5f, G.climbT < 2 ? RGBA(255, 59, 79, 242) : RGBA(61, 220, 132, 242));
		} else if (G.nearTree == i && G.state == ST_PLAY)
			arc(tr->x * T + 16, tr->y * T + 8, 22, 0, 6.2832f, 2, RGBA(61, 220, 132, (int)((.55f + .4f * sinf(t * 8)) * 255)));
	}
	/* particles */
	for (int i = 0; i < G.nparts; i++) {
		Part *p = &G.parts[i];
		u32 c = p->col;
		float al = fminf(1, p->life * 2);
		c = (c & 0xFFFFFF) | ((u32)(((c >> 24) & 255) * al) << 24);
		fc(p->x * T, p->y * T, p->smoke ? p->r * (1.6f - p->life * .4f) : p->r, c);
	}
	/* drones */
	for (int i = 0; i < a->ndrones; i++) {
		Drone *d = &a->drones[i];
		float x = d->x * T, y = d->y * T;
		bool on = d->off <= 0;
		if (on) art(ART_DRONELIGHT, WXp(x), WYp(y), 1, 1);
		fe(x + 10, y + 12, 11, 4, RGBA(0, 0, 0, 64));
		float hy = y - 12 + sinf(t * 3.3f + d->x) * 1.5f;
		u32 body = on ? RGBA(42, 45, 54, 255) : RGBA(85, 85, 85, 255);
		C2D_DrawLine(WXp(x - 11), WYp(hy - 6), body, WXp(x + 11), WYp(hy + 6), body, 1.5f * AS, .5f);
		C2D_DrawLine(WXp(x + 11), WYp(hy - 6), body, WXp(x - 11), WYp(hy + 6), body, 1.5f * AS, .5f);
		fr(x - 6, hy - 4, 12, 8, body);
		float rw = on ? fabsf(sinf(t * 40)) * 5 + 1 : 4;
		static const float rp[4][2] = {{-11, -6}, {11, -6}, {-11, 6}, {11, 6}};
		for (int k = 0; k < 4; k++) fr(x + rp[k][0] - rw, hy + rp[k][1] - .6f, rw * 2, 1.2f, RGBA(30, 30, 40, 179));
		fc(x, hy, 1.8f, on ? (((int)(t * 4) & 1) ? RED : RGBA(63, 123, 255, 255)) : RGBA(68, 68, 68, 255));
	}
	/* cloud shadows outdoors */
	if (th->out)
		for (int k = 0; k < 3; k++) {
			float r = 60 + k * 22, cx = fmodf(k * 211.0f + t * (6 + k * 2.5f), a->w * T + 2 * r) - r, cy = (k * 151) % (int)(a->h * T);
			fe(cx, cy, r, r * .55f, RGBA(20, 40, 30, 20)); fe(cx + r * .5f, cy - r * .2f, r * .6f, r * .4f, RGBA(20, 40, 30, 20));
		}
	if (th->night && showP) art(ART_GLOW, SX(G.px), SY(G.py), 1, 1);
	/* police helicopter */
	if (a->chop) {
		float cx = G.chopX * T, cy = G.chopY * T;
		art(ART_SPOT, WXp(cx), WYp(cy), 1, 1);
		fe(cx + 46, cy - 34, 13, 7, RGBA(0, 0, 0, 89));
		fr(cx + 56, cy - 36, 18, 4, RGBA(0, 0, 0, 89));
		quad(cx + 46, cy - 34, t * 25, -26, -1.5f, 52, 3, RGBA(0, 0, 0, 89));
	}
	/* pops */
	for (int i = 0; i < G.npops; i++) {
		Pop *p = &G.pops[i];
		float y = SY(p->y) - p->t * 22 * AS;
		otext(SX(p->x), y - 10, p->big ? .5f : .4f, p->col, 1, p->txt);
	}
	OX -= shx; OY -= shy;
	/* siren and flash */
	if (G.alarm && G.state == ST_PLAY) {
		bool on = ((int)(G.time * 4)) & 1;
		u32 ca = on ? RGBA(255, 59, 79, 115) : RGBA(63, 123, 255, 115), cb = on ? RGBA(63, 123, 255, 115) : RGBA(255, 59, 79, 115);
		u32 za = ca & 0x00FFFFFF, zb = cb & 0x00FFFFFF;
		C2D_DrawRectangle(0, 0, .5f, 45, SCR_H, ca, za, ca, za);
		C2D_DrawRectangle(TOP_W - 45, 0, .5f, 45, SCR_H, zb, cb, zb, cb);
	}
	if (G.flash > 0) rect(0, 0, TOP_W, SCR_H, RGBA(255, 59, 79, (int)(fminf(1, G.flash) * 127)));
	if (G.fade > 0) rect(0, 0, TOP_W, SCR_H, RGBA(0, 0, 0, (int)(fminf(1, G.fade * 2.2f) * 255)));
}

/* ------------------------------------------------------------ buttons */
typedef struct { float x, y, w, h; const char *label; u32 col; } Btn;
static int focus;

/* ---- Bungee bitmap font (glyphs rendered from the game's own font) */
static int glyph_of(const char **s)
{
	unsigned char ch = (unsigned char)**s;
	if (ch < 128) { (*s)++; return ch >= 32 && ch <= 126 ? ch - 32 : -1; }
	for (int i = 0; i < 7; i++) { size_t n = strlen(FONT_EXTRA[i]); if (!strncmp(*s, FONT_EXTRA[i], n)) { *s += n; return 95 + i; } }
	(*s)++;
	while ((**s & 0xC0) == 0x80) (*s)++;
	return -1;
}
static float bwidth(const char *s, float px)
{
	float w = 0, sc = px / 32;
	while (*s) { int g = glyph_of(&s); if (g >= 0) w += FONT_ADV[g] * sc; }
	return w;
}
/* y is the vertical centre of the capitals */
static void btext(float x, float y, float px, u32 col, int align, const char *s)
{
	float sc = px / 32;
	if (align == 1) x -= bwidth(s, px) / 2;
	else if (align == 2) x -= bwidth(s, px);
	y -= 24 * sc;
	C2D_ImageTint tint; C2D_PlainImageTint(&tint, col, 1);
	for (int pass = 0; pass < 2; pass++) {
		float cx = x; const char *q = s;
		while (*q) {
			int g = glyph_of(&q);
			if (g < 0) continue;
			C2D_Image im = C2D_SpriteSheetGetImage(sheets[SHEET_FONT], g * 2 + (pass == 0));
			C2D_DrawImageAt(im, cx - 5 * sc, y, 0.5f, pass ? &tint : NULL, sc, sc);
			cx += FONT_ADV[g] * sc;
		}
	}
}
static void btextf(float x, float y, float px, u32 col, int align, const char *fmt, ...)
{
	char b[128]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
	btext(x, y, px, col, align, b);
}
static void rrect(float x, float y, float w, float h, float r, u32 c)
{
	if (r * 2 > h) r = h / 2;
	if (r * 2 > w) r = w / 2;
	rect(x + r, y, w - 2 * r, h, c);
	rect(x, y + r, r, h - 2 * r, c); rect(x + w - r, y + r, r, h - 2 * r, c);
	circ(x + r, y + r, r, c); circ(x + w - r, y + r, r, c); circ(x + r, y + h - r, r, c); circ(x + w - r, y + h - r, r, c);
}
static void ui(int id, float x, float y, float sc, float alpha)
{
	C2D_Image im = C2D_SpriteSheetGetImage(sheets[SHEET_UI], ART[id].idx);
	C2D_ImageTint t; C2D_AlphaImageTint(&t, alpha);
	C2D_DrawImageAt(im, x, y, 0.5f, alpha < 1 ? &t : NULL, sc, sc);
}

/* .btn styles from the original CSS */
#define B_GOLD RGBA(255, 200, 61, 255)
#define B_ALT RGBA(58, 65, 150, 255)
#define B_GRN RGBA(61, 220, 132, 255)
#define B_RED RGBA(255, 59, 79, 255)
static void btn_style(u32 bg, u32 *sh, u32 *ink)
{
	if (bg == B_GOLD) { *sh = RGBA(169, 126, 20, 255); *ink = RGBA(36, 26, 0, 255); }
	else if (bg == B_GRN) { *sh = RGBA(31, 138, 78, 255); *ink = RGBA(6, 48, 26, 255); }
	else if (bg == B_RED) { *sh = RGBA(160, 31, 48, 255); *ink = WHITE; }
	else { *sh = RGBA(29, 33, 96, 255); *ink = RGBA(242, 243, 255, 255); }
}
static void draw_btn(const Btn *b, bool foc)
{
	u32 sh, ink; btn_style(b->col, &sh, &ink);
	if (foc) rrect(b->x - 3, b->y - 3, b->w + 6, b->h + 10, 10, WHITE);
	rrect(b->x, b->y + 4, b->w, b->h, 8, sh);
	rrect(b->x, b->y, b->w, b->h, 8, b->col);
	float px = b->h >= 34 ? 13 : 11.5f;
	while (px > 7 && bwidth(b->label, px) > b->w - 10) px -= .5f;
	btext(b->x + b->w / 2, b->y + b->h / 2, px, ink, 1, b->label);
}

static bool hit(const Btn *b, touchPosition tp) { return tp.px >= b->x && tp.px < b->x + b->w && tp.py >= b->y && tp.py < b->y + b->h; }

/* vertical menu: returns chosen index or -1 */
static int menu(Btn *bs, int n, u32 kd, touchPosition tp)
{
	if (focus >= n) focus = 0;
	if (kd & KEY_DOWN) { focus = (focus + 1) % n; snd_play(SFX_CLICK); }
	if (kd & KEY_UP) { focus = (focus + n - 1) % n; snd_play(SFX_CLICK); }
	if (kd & KEY_A) { snd_play(SFX_SELECT); return focus; }
	if (kd & KEY_TOUCH) for (int i = 0; i < n; i++) if (hit(&bs[i], tp)) { focus = i; snd_play(SFX_SELECT); return i; }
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

static void siren_bar(float y, float h);
static int runReached, runBanked, runLost;
static int splashI;
static void hero_scene(float gx, float gy, float t, float sc)
{
	float ph = fmodf(t, 4.0f);
	artScale = sc;
	draw_robber_at(gx - 25 * sc + sinf(t * 2) * 2 * sc, gy + 2 * sc, 1, t, true, 3, S.skin);
	Enemy cop = {0};
	cop.type = EN_COP; cop.anim = t; cop.face = -1; cop.stun = ph > 2 ? 1 : 0;
	OX = 0; OY = 0;
	cop.x = (gx + 25 * sc + (ph < 2 ? (2 - ph) * 5 * sc : 0)) / TS; cop.y = (gy + 2 * sc) / TS;
	int st = G.state; G.state = ST_END;
	draw_enemy_sprite(&cop);
	G.state = st;
	artScale = 1;
	u32 gc = RGBA(141, 146, 168, 255);
	if (ph > 2) {
		rect(gx - 2, gy - 15 * sc, 4, 21 * sc, gc); rect(gx - 4, gy - 15 * sc, 8, 3, gc);
		if (ph < 2.7f) btext(gx + 22 * sc, gy - 26 * sc, 14 + (2.7f - ph) * 10, B_GOLD, 1, "BONK!");
	} else rect(gx - 2, gy + 4 * sc, 4, 3, gc);
}

static void top_title(float t)
{
	/* night sky behind the title box */
	u32 a = RGBA(11, 13, 38, 255), b = RGBA(32, 37, 90, 255);
	C2D_DrawRectangle(0, 0, 0.5f, TOP_W, SCR_H, a, a, b, b);
	for (int i = 0; i < 40; i++) {
		float x = fmodf(i * 97.3f + t * (2 + i % 5), TOP_W), y = fmodf(i * 53.7f, 150);
		circ(x, y, .8f + (i % 3) * .4f, RGBA(255, 255, 255, 50 + (i % 4) * 30));
	}
	/* title box (.box.ttl) with the logo cropped out of the real screenshot */
	u32 b0 = RGBA(32, 37, 90, 255), b1 = RGBA(22, 26, 68, 255);
	rrect(4, 8, TOP_W - 8, SCR_H - 12, 12, RGBA(52, 59, 140, 255));
	C2D_DrawRectangle(7, 11, 0.5f, TOP_W - 14, SCR_H - 18, b0, b0, b1, b1);
	siren_bar(11, 4);
	rect(0, 11, 7, 4, NAVY); rect(TOP_W - 7, 11, 7, 4, NAVY);
	{
		C2D_Image lg = C2D_SpriteSheetGetImage(sheets[SHEET_UI], ART[ART_UI_LOGO].idx);
		Tex3DS_SubTexture st = *lg.subtex;
		float W0 = lg.subtex->width, x0 = 155, x1 = 397;
		st.left = lg.subtex->left + (lg.subtex->right - lg.subtex->left) * x0 / W0;
		st.right = lg.subtex->left + (lg.subtex->right - lg.subtex->left) * x1 / W0;
		st.width = (u16)(x1 - x0);
		C2D_Image cr = {lg.tex, &st};
		float ls = 1.15f;
		C2D_DrawImageAt(cr, (TOP_W - st.width * ls) / 2, 16, 0.5f, NULL, ls, ls);
	}
	/* splash tagline, pulsing like the CSS animation */
	C2D_Image sp = C2D_SpriteSheetGetImage(sheets[SHEET_UI], ART[ART_UI_SPLASH0 + splashI].idx);
	float ss = .62f * (1 + .06f * sinf(t * 5.2f));
	ui(ART_UI_SPLASH0 + splashI, TOP_W - 8 - sp.subtex->width * ss, 44 - sp.subtex->height * ss / 2 + 10, ss, 1);
	/* WANTED poster with live stats */
	float wx = 10, wy = 66, ws = .66f;
	C2D_Image wp = C2D_SpriteSheetGetImage(sheets[SHEET_UI], ART[ART_UI_WANTED].idx);
	ui(ART_UI_WANTED, wx, wy, ws, 1);
	float pw = wp.subtex->width * ws, cx = wx + pw / 2 - 2;
	int st = 0; for (int i = 0; i < NUM_LEVELS; i++) st += S.stars[i];
	u32 ink = RGBA(74, 47, 20, 255);
	text(cx, wy + 100, .36f, ink, 1, "BOUNTY");
	btextf(cx, wy + 120, 13, RGBA(163, 36, 36, 255), 1, "$%d", S.cash);
	text(cx, wy + 132, .34f, ink, 1, "★ %d / %d", st, NUM_LEVELS * 3);
	text(cx, wy + 144, .34f, ink, 1, "%d heists", S.heists);
	/* hero scene on a little street */
	rect(110, 196, 283, 32, RGBA(38, 42, 74, 255));
	rect(110, 196, 283, 3, RGBA(70, 76, 130, 255));
	for (int i = 0; i < 6; i++) rect(120 + i * 48, 216, 26, 3, RGBA(200, 190, 120, 160));
	hero_scene(270, 176, t, 2.2f);
	text(TOP_W - 6, SCR_H - 13, .34f, MUTED, 2, "3DS Edition");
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
	if (prevLevel != sel) { if (prevBg) C2D_SpriteSheetFree(prevBg); prevBg = load_bg(sel, 0); prevLevel = sel; }
	if (prevBg) C2D_DrawImageAt(C2D_SpriteSheetGetImage(prevBg, 0), OX, OY, 0.5f, NULL, 1, 1);
	else draw_tiles(d, NULL, t);
	for (int y = 0; y < d->h; y++)
		for (int x = 0; x < d->w && x < (int)strlen(d->rows[y]); x++) {
			char ch = d->rows[y][x];
			float cx = SX(x + .5f), cy = SY(y + .5f);
			switch (ch) {
			case '$': art(ART_LOOT, cx, cy, 1, 1); break;
			case 'b': art(((x * 7 + y * 13) & 1) ? ART_BUSH1 : ART_BUSH0, SX(x), SY(y), 1, 1); break;
			case 'T': art(((x * 5 + y * 3) & 1) ? ART_TREE1 : ART_TREE0, SX(x), SY(y), 1, 1); break;
			case 'c': art(ART_COP_IDLE, cx, cy, 1, 1); break;
			case 'w': art(ART_GUARD_IDLE, cx, cy, 1, 1); break;
			case 'd': art(ART_DOG_IDLE, cx, cy, 1, 1); break;
			case 'P': draw_robber_at(cx, cy, 1, 0, false, 0, S.skin); break;
			case 'V': art(ART_VAN_SHUT0, cx, cy, 1, 1); break;
			case 'H': art(ART_HELI_SHUT0, cx, cy, 1, 1); break;
			case 'J': art(ART_JET_SHUT0, cx, cy, 1, 1); break;
			case 'M': art(ART_MOTO_SHUT0, cx, cy, 1, 1); break;
			case 'U': art(ART_TRUCK_SHUT0, cx, cy, 1, 1); break;
			case 'A': art(ART_BALLOON_SHUT0, cx, cy, 1, 1); break;
			}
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
	if (G.inf) { btext(TOP_W / 2, 104, 30, RED, 1, "RUN OVER"); text(TOP_W / 2, 126, .42f, WHITE, 1, "%s", G.reason ? G.reason : ""); }
	else if (G.win) { otext(TOP_W / 2, 88, 1.0f, GOLD, 1, "ESCAPED!"); stars_txt(TOP_W / 2, 124, .7f, G.stars, 1); }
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
	for (int i = 0; i < 3; i++) { PB[i].col = B_ALT; EB[i].col = B_ALT; }
	for (int i = 0; i < 5; i++) { TB[i].col = B_ALT; DB[i] = (Btn){60, 40 + i * 38, 200, 32, DIFFS[i].n, B_ALT}; }
	TB[0].col = B_GOLD;
	STAB[0].col = STAB[1].col = B_ALT; SACT.col = B_GOLD; SBACK.col = B_ALT;
	for (int i = 0; i < 8; i++) SCELL[i] = (Btn){12 + (i % 4) * 76, 44 + (i / 4) * 76, 68, 70, "", PANEL};
	for (int i = 0; i < 4; i++) GROW[i] = (Btn){8, 42 + i * 38, 304, 34, "", PANEL};
	PB[0].col = B_GRN; EB[0].col = B_GOLD;
	HB.col = B_ALT; GB.col = B_GOLD; SB.col = B_ALT;
	LPLAY.col = B_GOLD; LBACK.col = B_ALT; LPREV.col = B_ALT; LNEXT.col = B_ALT;
}

/* .box: #20255a -> #161a44 gradient with the striped top edge */
static void bottom_bg(void)
{
	u32 a = RGBA(32, 37, 90, 255), b = RGBA(22, 26, 68, 255);
	C2D_DrawRectangle(0, 0, 0.5f, BOT_W, SCR_H, a, a, b, b);
	rect(0, 0, BOT_W, 6, RGBA(27, 27, 31, 255));
	for (int i = -1; i < BOT_W / 20 + 2; i++) {
		float x = i * 20;
		C2D_DrawTriangle(x, 0, B_GOLD, x + 10, 0, B_GOLD, x + 4, 6, B_GOLD, 0.5f);
		C2D_DrawTriangle(x + 10, 0, B_GOLD, x + 4, 6, B_GOLD, x - 6, 6, B_GOLD, 0.5f);
	}
}
static void siren_bar(float y, float h)
{
	float off = fmodf(clockT / .8f, 1) * 160;
	for (int i = -2; i < 4; i++) rect(i * 160 + off, y, 80, h, B_RED), rect(i * 160 + 80 + off, y, 80, h, RGBA(63, 123, 255, 255));
}

static const int MODE_ART[3] = {ART_UI_MODE_STORY, ART_UI_MODE_EXPLORE, ART_UI_MODE_INFINITE};
static Btn MODE[3] = {{4, 12, 154, 59, "", 0}, {162, 12, 154, 59, "", 0}, {83, 80, 154, 59, "", 0}};
static Btn TSHOP = {8, 196, 148, 32, "SHOP", 0}, THELP = {164, 196, 148, 32, "HOW TO PLAY", 0};
#define SLX 70
#define SLW 236
static void bot_title(void)
{
	bottom_bg();
	TSHOP.col = THELP.col = B_ALT;
	for (int i = 0; i < 3; i++) {
		Btn *m = &MODE[i];
		if (focus == i) rrect(m->x - 3, m->y - 3, m->w + 6, m->h + 9, 14, WHITE);
		rrect(m->x, m->y + 4, m->w, m->h - 1, 12, RGBA(0, 0, 0, 100));
		ui(MODE_ART[i], m->x, m->y, 1, 1);
	}
	/* difficulty slider */
	float sy = 160;
	if (focus == 3) rrect(4, sy - 13, 312, 26, 8, RGBA(255, 255, 255, 40));
	btext(8, sy, 8.5f, MUTED, 0, "DIFFICULTY");
	u32 g0 = RGBA(61, 220, 132, 255), g1 = RGBA(255, 59, 79, 255);
	rrect(SLX - 2, sy - 5, SLW + 4, 10, 5, RGBA(13, 16, 48, 255));
	C2D_DrawRectangle(SLX, sy - 3, 0.5f, SLW, 6, g0, g1, g0, g1);
	for (int i = 0; i < 5; i++) circ(SLX + SLW * i / 4.0f, sy, 2, RGBA(255, 255, 255, 140));
	float kx = SLX + SLW * S.diff / 4.0f;
	circ(kx, sy + 1.5f, 8, RGBA(0, 0, 0, 120));
	circ(kx, sy, 8, WHITE); circ(kx, sy, 5, DIFFS[S.diff].col);
	btext(BOT_W / 2, sy + 15, 9, DIFFS[S.diff].col, 1, DIFFS[S.diff].n);
	draw_btn(&TSHOP, focus == 4);
	draw_btn(&THELP, focus == 5);
}
	rect(0, 214, 76, 26, B_RED);
	btext(38, 227, 9, WHITE, 1, "BREAKING");
}

/* infinite mode picker */
static Btn IB[3] = {{20, 80, 280, 36, "", 0}, {20, 130, 280, 36, "NEW SUBWAY RUN", 0}, {20, 196, 280, 32, "BACK", 0}};
static char ibl[48];
static void top_inf(float t)
{
	u32 a = RGBA(11, 13, 38, 255), b = RGBA(70, 20, 40, 255);
	C2D_DrawRectangle(0, 0, 0.5f, TOP_W, SCR_H, a, a, b, b);
	siren_bar(0, 4);
	ui(ART_UI_MODE_INFINITE, TOP_W / 2 - 154 * .75f, 14, 1.5f, 1);
	btext(TOP_W / 2, 120, 22, WHITE, 1, "INFINITE");
	text(TOP_W / 2, 136, .45f, MUTED, 1, "Endless runs. Every level is brand new,");
	text(TOP_W / 2, 152, .45f, MUTED, 1, "and your loot is banked after each one.");
	/* subway train rolling by */
	rect(0, 206, TOP_W, 34, RGBA(30, 32, 50, 255));
	rect(0, 206, TOP_W, 3, RGBA(255, 200, 61, 255));
	float tx = fmodf(t * 70, TOP_W + 120) - 60;
	artScale = 1.4f; art(ART_TRAIN_SHUT0 + ((int)(t * 8) & 3), tx, 214, 1, 1); artScale = 1;
	btextf(TOP_W / 2, 186, 11, B_GOLD, 1, "BEST: STATION %d", S.infBest);
}
static void bot_inf(void)
{
	bottom_bg();
	btext(BOT_W / 2, 24, 16, B_GOLD, 1, "SUBWAY LINE");
	text(BOT_W / 2, 40, .4f, MUTED, 1, "Ride the line. Rob every station.");
	if (S.infSt > 0) snprintf(ibl, sizeof ibl, "CONTINUE: STATION %d", S.infSt);
	else snprintf(ibl, sizeof ibl, "NO RUN TO CONTINUE");
	IB[0].label = ibl;
	IB[0].col = S.infSt > 0 ? B_GRN : B_ALT; IB[1].col = B_GOLD; IB[2].col = B_ALT;
	for (int i = 0; i < 3; i++) draw_btn(&IB[i], focus == i);
	if (S.infSt > 0) text(BOT_W / 2, 60, .4f, WHITE, 1, "Banked this run: $%d", S.infBanked);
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
	if (G.ex) { btextf(8, 12, 12, B_GOLD, 0, "EX%d  %s", G.ex, G.L->name); text(312, 6, .4f, G.key ? GOLD : MUTED, 2, G.key ? "KEY: GOT IT" : "KEY: FIND IT"); }
	else if (G.inf) { btextf(8, 12, 12, B_GOLD, 0, "STATION %d", G.inf); text(312, 6, .4f, MUTED, 2, "Banked $%d", S.infBanked); }
	else otext(8, 4, .5f, GOLD, 0, G.L->name);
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
	if (G.ex) { GB.w = 90; minimap(204, 148, 2); } else GB.w = 200;
	GB.label = G.climbing ? "CLIMB DOWN" : (G.nearTree >= 0 && G.nearGroup < 0) ? "CLIMB (A)" : G.ex ? "HACK (A)" : "GATE (A)";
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
	if (G.inf) {
		btext(BOT_W / 2, 24, 18, RED, 1, "RUN OVER");
		text(BOT_W / 2, 40, .42f, WHITE, 1, "You made it to station %d.", runReached);
		text(30, 70, .45f, WHITE, 0, "Stations cleared");      text(290, 70, .45f, WHITE, 2, "%d", runReached - 1);
		text(30, 92, .45f, WHITE, 0, "Cash banked this run");  text(290, 92, .45f, WHITE, 2, "$%d", runBanked);
		text(30, 114, .45f, WHITE, 0, "Lost at this station"); text(290, 114, .45f, WHITE, 2, "$%d", runLost);
		rect(30, 136, 260, 1, MUTED);
		text(30, 142, .55f, GOLD, 0, "Best ever");            text(290, 142, .55f, GOLD, 2, "Station %d", S.infBest);
		EB[0].label = "NEW RUN"; EB[1].label = "RETRY"; EB[2].label = "MENU";
		EB[1].label = "NEW RUN";
		Btn e0 = {14, 190, 140, 36, "NEW RUN", B_GOLD}, e2 = {166, 190, 140, 36, "MENU", B_ALT};
		draw_btn(&e0, focus != 2); draw_btn(&e2, focus == 2);
		return;
	}
	if (G.win) {
		otext(BOT_W / 2, 8, .6f, GOLD, 1, "HEIST COMPLETE");
		char tb[16]; mmss(tb, sizeof tb, G.time);
		text(30, 44, .45f, WHITE, 0, "Loot");              text(290, 44, .45f, WHITE, 2, "%d/%d  $%d", G.got, G.totLoot, G.haul);
		text(30, 64, .45f, WHITE, 0, "Bonks & gatekeeps");  text(290, 64, .45f, WHITE, 2, "$%d", G.bonus);
		text(30, 84, .45f, WHITE, 0, "Stars bonus");        text(290, 84, .45f, WHITE, 2, "$%d", G.stars * 50);
		text(30, 104, .45f, WHITE, 0, "Time");              text(290, 104, .45f, WHITE, 2, "%s", tb);
		rect(30, 126, 260, 1, MUTED);
		text(30, 132, .55f, GOLD, 0, "TOTAL");              text(290, 132, .55f, GOLD, 2, "$%d", G.total);
		if (!G.ex && G.L->finale) text(BOT_W / 2, 162, .42f, GREEN, 1, G.level + 1 < NUM_LEVELS ? "New chapter unlocked!" : "Robber Man retires a legend... for now.");
	} else {
		otext(BOT_W / 2, 8, .6f, RED, 1, "BUSTED!");
		text(BOT_W / 2, 60, .45f, WHITE, 1, "%s", G.reason ? G.reason : "");
		text(BOT_W / 2, 100, .42f, MUTED, 1, "Tip: slam gates on chasing cops,");
		text(BOT_W / 2, 118, .42f, MUTED, 1, "or hide in a bush until the coast is clear.");
	}
	EB[0].label = G.win && G.level + 1 < (G.ex ? NUM_EX : NUM_LEVELS) ? "NEXT" : "RETRY"; EB[1].label = "RETRY"; EB[2].label = G.ex ? "BACK" : "LEVELS";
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
		artScale = 3; draw_robber_at(200, 150, 1, t, true, 0, k); artScale = 1;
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
			artScale = 1.6f; draw_robber_at(SCELL[i].x + 34, SCELL[i].y + 40, 1, 0, false, 0, i); artScale = 1;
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
		if (S.skins & (1u << k)) { if (S.skin != k) { S.skin = k; save_write(); snd_play(SFX_SELECT); } }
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
	snd_play(SFX_SELECT);
	game_load(lv);
	scene = SC_PLAY; sirenT = 0;
}

static int exSel;
static Btn XB[NUM_EX], XPLAY = {200, 200, 110, 34, "PLAY", 0}, XBACK = {10, 200, 90, 34, "BACK", 0};
static C2D_SpriteSheet exPrev; static int exPrevI = -1;
static void start_ex(int i)
{
	snd_play(SFX_SELECT);
	exSel = i;
	if (exPrev) { C2D_SpriteSheetFree(exPrev); exPrev = NULL; exPrevI = -1; } /* free the big preview first */
	game_load_ex(i);
	scene = SC_PLAY; sirenT = 0;
}
static void top_ex(float t)
{
	rect(0, 0, TOP_W, SCR_H, NAVY);
	if (exPrevI != exSel) { if (exPrev) C2D_SpriteSheetFree(exPrev); exPrev = load_bg(2000 + exSel, 0); exPrevI = exSel; }
	const AreaDef *d = &EX_LEVELS[exSel].areas[0];
	float sc = fminf((TOP_W - 8.0f) / (d->w * TS), (SCR_H - 60.0f) / (d->h * TS));
	float pw = d->w * TS * sc, ph = d->h * TS * sc, px = (TOP_W - pw) / 2, py = 30;
	if (exPrev) C2D_DrawImageAt(C2D_SpriteSheetGetImage(exPrev, 0), px, py, 0.5f, NULL, sc, sc);
	rect(0, 0, TOP_W, 28, RGBA(0, 0, 0, 170));
	btextf(8, 14, 13, B_GOLD, 0, "%s", EX_LEVELS[exSel].name);
	stars_txt(TOP_W - 8, 4, .6f, S.exStars[exSel], 2);
	rect(0, SCR_H - 30, TOP_W, 30, RGBA(0, 0, 0, 170));
	btextf(8, SCR_H - 22, 9, B_GRN, 0, "%s", EX_GOAL[exSel]);
	char best[16] = "--"; if (S.exBest[exSel] > 0) mmss(best, sizeof best, S.exBest[exSel]);
	text(TOP_W - 8, SCR_H - 28, .4f, MUTED, 2, "Best %s", best);
	text(8, SCR_H - 14, .38f, WHITE, 0, "%s", EX_TAG[exSel]);
	(void)t;
}
static void bot_ex(void)
{
	bottom_bg();
	btext(BOT_W / 2, 20, 15, B_GOLD, 1, "EXPLORABLES");
	for (int i = 0; i < NUM_EX; i++) {
		Btn *b = &XB[i];
		*b = (Btn){10 + (i % 2) * 154, 38 + (i / 2) * 52, 146, 46, "", 0};
		if (exSel == i) rrect(b->x - 3, b->y - 3, b->w + 6, b->h + 9, 10, WHITE);
		rrect(b->x, b->y + 4, b->w, b->h, 8, RGBA(31, 138, 78, 255));
		rrect(b->x, b->y, b->w, b->h, 8, B_GRN);
		btextf(b->x + 8, b->y + 12, 8.5f, RGBA(6, 48, 26, 255), 0, "%d", i + 1);
		text(b->x + 22, b->y + 4, .4f, RGBA(6, 48, 26, 255), 0, "%s", EX_LEVELS[i].name);
		text(b->x + 8, b->y + 20, .34f, RGBA(6, 48, 26, 255), 0, "%s", EX_GOAL[i]);
		char s[16] = ""; for (int k = 0; k < 3; k++) strcat(s, k < S.exStars[i] ? "★" : "☆");
		text(b->x + b->w - 6, b->y + 30, .4f, RGBA(120, 80, 0, 255), 2, "%s", s);
	}
	XPLAY.col = B_GOLD; XBACK.col = B_ALT;
	draw_btn(&XPLAY, false); draw_btn(&XBACK, false);
}
/* minimap with fog of war, merged into runs of equal colour */
static void minimap(float x0, float y0, float cs)
{
	const Area *a = &G.areas[G.ai];
	rect(x0 - 2, y0 - 2, a->w * cs + 4, a->h * cs + 4, RGBA(52, 59, 140, 255));
	rect(x0, y0, a->w * cs, a->h * cs, RGBA(11, 13, 38, 255));
	for (int y = 0; y < a->h; y++) {
		int run = 0; u32 rc = 0;
		for (int x = 0; x <= a->w; x++) {
			u32 col = 0;
			if (x < a->w && a->seen[y][x]) col = a->g[y][x] == 1 ? RGBA(26, 30, 72, 255) : a->g[y][x] == 2 ? RGBA(47, 125, 50, 255) : RGBA(106, 112, 168, 255);
			if (col != rc || x == a->w) {
				if (rc && run) rect(x0 + (x - run) * cs, y0 + y * cs, run * cs, cs, rc);
				rc = col; run = 0;
			}
			run++;
		}
	}
	for (int g = 0; g < a->ngroups; g++) {
		const Group *gr = &a->groups[g];
		if (!gr->closed) continue;
		for (int k = 0; k < gr->n; k++) if (a->seen[gr->ty[k]][gr->tx[k]]) rect(x0 + gr->tx[k] * cs, y0 + gr->ty[k] * cs, cs, cs, gr->vault ? RGBA(201, 204, 216, 255) : GREEN);
	}
	for (int k = 0; k < a->nkeys; k++) if (!a->keys[k].got) circ(x0 + (a->keys[k].x + .5f) * cs, y0 + (a->keys[k].y + .5f) * cs, cs * 1.2f, GOLD);
	if (a->hasV) circ(x0 + (a->vx + .5f) * cs, y0 + (a->vy + .5f) * cs, cs * 1.4f, GOLD);
	for (int i = 0; i < a->nen; i++) {
		const Enemy *e = &a->en[i];
		if (a->seen[(int)e->y][(int)e->x]) circ(x0 + e->x * cs, y0 + e->y * cs, cs * .9f, RED);
	}
	circ(x0 + G.px * cs, y0 + G.py * cs, cs * 1.3f, WHITE);
}

static void start_inf(int st)
{
	snd_play(SFX_SELECT);
	game_load_inf(st, S.infSeed);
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
	romfsInit();
	art_init();
	C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	tbuf = C2D_TextBufNew(8192);
	snd_init();
	save_read();
	colors();
	sel = S.unl - 1;
	srand(osGetTime());
	splashI = rand() % NUM_SPLASH;
	focus = 0;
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
			static const int8_t NAV[6][4] = { /* up, down, left, right */
				{0, 2, 0, 1}, {1, 2, 0, 1}, {0, 3, 2, 2}, {2, 4, -1, -1}, {3, 4, 4, 5}, {3, 5, 4, 5}};
			if (focus > 5) focus = 0;
			int of = focus, od = S.diff, pick = -1;
			if (kd & KEY_UP) focus = NAV[focus][0];
			if (kd & KEY_DOWN) focus = NAV[focus][1];
			if (kd & KEY_LEFT) { if (focus == 3) { if (S.diff > 0) S.diff--; } else focus = NAV[focus][2]; }
			if (kd & KEY_RIGHT) { if (focus == 3) { if (S.diff < 4) S.diff++; } else focus = NAV[focus][3]; }
			if (kd & KEY_A) pick = focus;
			if (kd & KEY_TOUCH) {
				for (int i = 0; i < 3; i++) if (hit(&MODE[i], tp)) { focus = pick = i; }
				if (hit(&TSHOP, tp)) focus = pick = 4;
				if (hit(&THELP, tp)) focus = pick = 5;
			}
			if ((kh & KEY_TOUCH) && tp.py >= 146 && tp.py < 176 && tp.px >= SLX - 14 && tp.px < SLX + SLW + 14) {
				int d = (int)roundf((tp.px - SLX) * 4.0f / SLW); S.diff = d < 0 ? 0 : d > 4 ? 4 : d; focus = 3;
			}
			if (S.diff != od) { snd_play(SFX_CLICK); save_write(); }
			else if (focus != of) snd_play(SFX_CLICK);
			if (pick == 0) { snd_play(SFX_SELECT); open_levels(); }
			else if (pick == 1) { snd_play(SFX_SELECT); scene = SC_EX; }
			else if (pick == 2) { snd_play(SFX_SELECT); scene = SC_INF; focus = S.infSt > 0 ? 0 : 1; }
			else if (pick == 4) { snd_play(SFX_SELECT); scene = SC_SHOP; shopTab = 0; shopSel = S.skin; }
			else if (pick == 5) { snd_play(SFX_SELECT); scene = SC_HELP; }
			else if (kd & KEY_START) quit = true;
			break;
		}
		case SC_EX: {
			int old = exSel;
			if (kd & KEY_RIGHT) exSel = (exSel + 1) % NUM_EX;
			if (kd & KEY_LEFT) exSel = (exSel + NUM_EX - 1) % NUM_EX;
			if (kd & KEY_DOWN) exSel = (exSel + 2) % NUM_EX;
			if (kd & KEY_UP) exSel = (exSel + NUM_EX - 2) % NUM_EX;
			if (kd & KEY_TOUCH) {
				for (int i = 0; i < NUM_EX; i++) if (hit(&XB[i], tp)) { if (exSel == i) start_ex(i); else exSel = i; }
				if (hit(&XPLAY, tp)) start_ex(exSel);
				if (hit(&XBACK, tp)) { scene = SC_TITLE; focus = 1; snd_play(SFX_SELECT); }
			}
			if (exSel != old) snd_play(SFX_CLICK);
			if ((kd & KEY_A) && scene == SC_EX) start_ex(exSel);
			if ((kd & KEY_B) && scene == SC_EX) { scene = SC_TITLE; focus = 1; }
			break;
		}
		case SC_INF: {
			int c = menu(IB, 3, kd, tp);
			if (c == 0 && S.infSt > 0) start_inf(S.infSt);
			else if (c == 1) { S.infSeed = rand() % 1000000; S.infSt = 1; S.infBanked = 0; save_write(); start_inf(1); }
			else if (c == 2 || (kd & KEY_B)) { scene = SC_TITLE; focus = 2; }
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
				if (hit(&SBACK, tp)) { scene = SC_TITLE; focus = 4; snd_play(SFX_SELECT); }
			}
			if (shopSel != old) snd_play(SFX_CLICK);
			if (kd & KEY_A) shop_activate();
			if (kd & KEY_B) { scene = SC_TITLE; focus = 4; snd_play(SFX_CLICK); }
			break;
		}
		case SC_DIFF: {
			int c = menu(DB, 5, kd, tp);
			if (c >= 0) { S.diff = c; save_write(); scene = SC_TITLE; focus = 2; }
			if (kd & KEY_B) { scene = SC_TITLE; focus = 2; }
			break;
		}
		case SC_HELP:
			if (kd & (KEY_A | KEY_B | KEY_TOUCH | KEY_START)) { scene = SC_TITLE; focus = 5; snd_play(SFX_SELECT); }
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
				if (hit(&LBACK, tp)) { scene = SC_TITLE; focus = 0; snd_play(SFX_SELECT); }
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
			if ((kd & KEY_START) || ((kd & KEY_TOUCH) && hit(&HB, tp))) { scene = SC_PAUSE; focus = 0; snd_play(SFX_SELECT); break; }
			game_update(dt, ix, iy, act, smk);
			if (G.alarm && G.state == ST_PLAY) { sirenT -= dt; if (sirenT <= 0) { sirenT = .3f; sirenHi = !sirenHi; snd_play(sirenHi ? SFX_SIREN_HI : SFX_SIREN_LO); } }
			if (G.state == ST_END && G.endT <= 0) {
				if (G.inf && G.win) game_load_inf(G.inf + 1, S.infSeed);
				else {
					if (G.inf) { runReached = G.inf; runBanked = S.infBanked; runLost = G.haul + G.bonus; inf_run_over(); }
					scene = SC_END; focus = 0;
				}
			}
			break;
		}
		case SC_PAUSE: {
			int c = menu(PB, 3, kd, tp);
			if (c == 0 || (kd & (KEY_START | KEY_B))) scene = SC_PLAY;
			else if (c == 1) { if (G.ex) start_ex(G.level); else if (G.inf) start_inf(G.inf); else start_level(G.level); }
			else if (c == 2 && G.ex) { scene = SC_EX; }
			else if (c == 2) { if (G.inf) { scene = SC_INF; focus = 0; } else { sel = G.level; open_levels(); } }
			break;
		}
		case SC_END: {
			game_update(dt, 0, 0, false, false);
			if (kd & KEY_LEFT) { focus = (focus + 2) % 3; }
			if (kd & KEY_RIGHT) { focus = (focus + 1) % 3; }
			int c = -1;
			if (kd & KEY_A) c = focus;
			if (kd & KEY_TOUCH) for (int i = 0; i < 3; i++) if (hit(&EB[i], tp)) c = i;
			if (G.inf && c >= 0) {
				if (c == 2) { snd_play(SFX_SELECT); scene = SC_INF; focus = 1; }
				else { S.infSeed = rand() % 1000000; S.infSt = 1; S.infBanked = 0; save_write(); start_inf(1); }
				break;
			}
			if (G.ex && c >= 0) {
				if (c == 0 && G.win && G.level + 1 < NUM_EX) start_ex(G.level + 1);
				else if (c <= 1) start_ex(G.level);
				else { snd_play(SFX_SELECT); scene = SC_EX; }
				break;
			}
			if (c == 0) { if (G.win && G.level + 1 < NUM_LEVELS) { sel = G.level + 1; start_level(sel); } else start_level(G.level); }
			else if (c == 1) start_level(G.level);
			else if (c == 2) { snd_play(SFX_SELECT); sel = G.win && G.level + 1 < NUM_LEVELS ? G.level + 1 : G.level; open_levels(); }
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
		case SC_INF: top_inf(clockT); break;
		case SC_EX: top_ex(clockT); break;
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
		case SC_INF: bot_inf(); break;
		case SC_EX: bot_ex(); break;
		}
		C3D_FrameEnd(0);
	}

	C2D_TextBufDelete(tbuf);
	snd_exit();
	C2D_Fini();
	romfsExit();
	C3D_Fini();
	gfxExit();
	return 0;
}

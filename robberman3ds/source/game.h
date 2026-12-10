#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "levels.h"

#define MAX_GROUPS 48
#define MAX_GTILES 24
#define MAX_LOOT 64
#define MAX_EN 16
#define MAX_TREES 32
#define MAX_PORTALS 4
#define MAX_CAMS 8
#define MAX_LASERS 8
#define MAX_DRONES 4
#define MAX_PARTS 240
#define MAX_POPS 16

enum { EN_COP, EN_DOG, EN_GUARD };
enum { V_VAN, V_HELI, V_JET, V_MOTO, V_TRUCK, V_BALLOON, V_TRAIN, V_TREASURE };
enum { ST_PLAY, ST_END };

typedef struct {
	bool closed, vault;
	float t, cd;
	int n;
	int8_t tx[MAX_GTILES], ty[MAX_GTILES];
	int midx, midy;
	bool hz;
} Group;

typedef struct { int x, y; bool got; float b; } Loot;

typedef struct {
	int type;
	float x, y;
	int tx, ty;
	float stun;
	bool waiting;
	bool hasGoal;
	int gx, gy;
	int face;
	int mode; /* 0 patrol, 1 chase, 2 search */
	float anim, gkcd, dir;
	int doneId;
} Enemy;

typedef struct { int x, y; float s; } Tree;
typedef struct { int x, y, dir; } Portal;
typedef struct { int x, y; float ph, off, ang, base, seeT; } Cam;
typedef struct { int x, y; bool hz, on; float ph, off; } Laser;
typedef struct { float x, y; bool vert; int dir; float off; } Drone;

typedef struct {
	const AreaDef *def;
	int w, h, theme;
	uint8_t g[MAP_H][MAP_W];      /* 0 floor, 1 wall, 2 tree */
	int8_t gate[MAP_H][MAP_W];    /* group index or -1 */
	bool bush[MAP_H][MAP_W];
	float rus[MAP_H][MAP_W];
	int ngroups; Group groups[MAX_GROUPS];
	int nloot; Loot loot[MAX_LOOT];
	int nen, maxEn; Enemy en[MAX_EN];
	int ntrees; Tree trees[MAX_TREES];
	int nportals; Portal portals[MAX_PORTALS];
	int ncams; Cam cams[MAX_CAMS];
	int nlasers; Laser lasers[MAX_LASERS];
	int ndrones; Drone drones[MAX_DRONES];
	int nfloors; int8_t fx[MAP_W * MAP_H], fy[MAP_W * MAP_H];
	bool hasV; int vx, vy, vkind;
	bool hasStart; int sx, sy;
	bool chop;
	int nkeys; struct { int x, y; bool got; } keys[2];
	uint8_t seen[MAP_H][MAP_W];
} Area;

typedef struct { float x, y, vx, vy, life, r; uint32_t col; bool smoke; } Part;
typedef struct { char txt[40]; float x, y, t; uint32_t col; bool big; } Pop;

typedef struct {
	int level;
	int ex;         /* explorables: 1 + index, 0 = not exploring */
	bool key;
	int inf;        /* infinite station number, 0 = story */
	int bgId;       /* which background set to load */
	int banked;     /* infinite: cash banked at this station */
	const Level *L;
	int nareas, ai;
	Area areas[MAX_AREAS];
	float px, py; int face; bool mv; float pt;
	int totLoot, need, got, haul, bonus, gk;
	float time;
	bool alarm; float alarmLeft;
	int state; bool win; const char *reason; float endT; bool shown;
	int nparts; Part parts[MAX_PARTS];
	int npops; Pop pops[MAX_POPS];
	float shake, flash, fade;
	int nearGroup; int nearTree;
	bool climbing; int climbTree; float climbFx, climbFy, climbT, climbCd;
	bool hidden; float hideT;
	bool lastSeen; int lsx, lsy, lsId;
	bool hasSeenTile; int stx, sty;
	float woofT;
	float chopX, chopY, chopT, chopSpawn;
	bool portalLock;
	float lastPop;
	int stars;
	int total;
} Game;

typedef struct {
	uint32_t magic;
	int unl;
	uint8_t stars[NUM_LEVELS];
	float best[NUM_LEVELS];
	int cash;
	int heists;
	/* v2 (stage 2) */
	uint32_t skins;   /* owned skin bitmask, bit 0 = classic */
	int skin;
	int up[3];        /* sneak, lock, sack */
	int smoke;
	int diff;         /* 0..4, 2 = ROBBER */
	/* v3: infinite subway */
	int infSt;        /* next station of the saved run, 0 = no run */
	int infSeed;
	int infBanked;
	int infBest;
	/* v4: explorables */
	uint8_t exStars[8];
	float exBest[8];
} Save;

typedef struct { const char *n, *d; float spd, vis, alarm, lock; uint32_t col; } Diff;
extern const Diff DIFFS[5];
#define NUM_SKINS 8
typedef struct { const char *n; int price; } SkinInfo;
extern const SkinInfo SKIN_INFO[NUM_SKINS];
typedef struct { const char *name, *desc; int max; int price[5]; } ShopItem;
extern const ShopItem SHOP[4];
bool shop_buy(int k);
float lock_time(void);

extern Game G;
extern Save S;

void game_load(int level);
void game_load_inf(int station, int seed);
void inf_run_over(void);
void game_load_ex(int i);
void game_update(float dt, float ix, float iy, bool action, bool smoke);
void save_write(void);
void save_read(void);

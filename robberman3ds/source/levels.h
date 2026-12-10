#pragma once
#include <stdint.h>

#define NUM_LEVELS 44
#define MAP_W 20
#define MAP_H 13
#define MAX_AREAS 4

typedef struct { uint32_t wall, top, f1, f2; uint8_t night, out; } Theme;
typedef struct {
	const char *name;
	uint8_t theme, chop, drones, w, h;
	const char *rows[MAP_H];
} AreaDef;
typedef struct {
	const char *name;
	uint16_t alarm, par;
	uint8_t finale, chapter, nareas;
	AreaDef areas[MAX_AREAS];
} Level;

extern const Theme THEMES[];
extern const Level LEVELS[NUM_LEVELS];

extern const Level INF_LEVELS[];

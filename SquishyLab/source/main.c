// Squishy Lab - satisfying squishy toys for New Nintendo 2DS XL / 3DS
// citro2d + libctru
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define TOP_W 400
#define TOP_H 240
#define BOT_W 320
#define BOT_H 240
#define NPTS 56
#define MAXDENT 10
#define MAXPART 64
#ifndef M_PI
#define M_PI 3.14159265358979f
#endif

typedef enum { FEAT_CAT, FEAT_PEACH, FEAT_TOAST, FEAT_JELLY, FEAT_MESH, FEAT_FROG,
    FEAT_BEAR, FEAT_BUNNY, FEAT_DUCK, FEAT_PENGUIN, FEAT_BERRY, FEAT_DONUT, FEAT_CLOUD,
    FEAT_AVO, FEAT_STAR, FEAT_DUMPLING, FEAT_PIG, FEAT_PANDA, FEAT_SLIME, FEAT_EGG } Feature;

typedef struct {
    const char *name;
    const char *desc;
    u8 r, g, b;        // base color
    float wx, wy;      // shape aspect
    float stiffness;   // spring back strength
    float damping;     // velocity damping
    float softness;    // how fast it squishes
    float spread;      // how far it spreads
    float dentKeep;    // how long dents stay (slow rise)
    Feature feat;
} SquishyType;

static const SquishyType TYPES[] = {
    {"Mochi Cat",   "Super soft mochi. Slow and stretchy.", 250,240,235, 1.10f,0.95f, 0.030f,0.86f, 0.050f,0.30f, 0.985f, FEAT_CAT},
    {"Squish Peach","Slow-rise peach. Watch the dents fill.",255,170,150,1.00f,1.00f, 0.008f,0.70f, 0.035f,0.24f, 0.996f, FEAT_PEACH},
    {"Toast Bun",   "Fluffy bread. Push it flat!",           235,190,120,1.20f,0.90f, 0.012f,0.72f, 0.040f,0.26f, 0.994f, FEAT_TOAST},
    {"Jelly Drop",  "Bouncy jelly. Wobbles like crazy.",     120,200,255,1.00f,1.05f, 0.140f,0.94f, 0.090f,0.34f, 0.900f, FEAT_JELLY},
    {"Mesh Ball",   "Squeeze it and the bubbles pop out.",   200,120,255,1.00f,1.00f, 0.090f,0.88f, 0.070f,0.22f, 0.930f, FEAT_MESH},
    {"Frog Blob",   "Squishy froggy. Very squeezable.",      130,220,120,1.15f,0.90f, 0.060f,0.88f, 0.060f,0.30f, 0.960f, FEAT_FROG},
    {"Teddy Bun",   "Slow-rise teddy bear. Soooo soft.",     200,150,110,1.05f,0.95f, 0.010f,0.72f, 0.040f,0.26f, 0.995f, FEAT_BEAR},
    {"Bunny Mochi", "Floppy bunny mochi with long ears.",    255,250,250,1.00f,0.95f, 0.035f,0.86f, 0.055f,0.30f, 0.980f, FEAT_BUNNY},
    {"Ducky Squish","Squeaky little duck. Squeeze it!",      255,225, 80,1.10f,0.95f, 0.080f,0.88f, 0.070f,0.28f, 0.950f, FEAT_DUCK},
    {"Penguin Pal", "Chubby penguin. Super bouncy belly.",    70, 80,110,0.95f,1.05f, 0.070f,0.90f, 0.065f,0.28f, 0.950f, FEAT_PENGUIN},
    {"Strawberry",  "Slow-rise berry. Smells like jam.",     255, 90,110,0.95f,1.05f, 0.009f,0.70f, 0.038f,0.25f, 0.996f, FEAT_BERRY},
    {"Donut Squish","Sprinkle donut. Push the frosting.",    240,170,110,1.05f,1.00f, 0.015f,0.75f, 0.045f,0.22f, 0.993f, FEAT_DONUT},
    {"Cloud Puff",  "Fluffy cloud. Lightest squish ever.",   235,245,255,1.25f,0.85f, 0.020f,0.80f, 0.060f,0.32f, 0.990f, FEAT_CLOUD},
    {"Avocado",     "Smooshy avocado. Don't squish the pit!",160,210, 90,0.95f,1.10f, 0.025f,0.80f, 0.045f,0.26f, 0.985f, FEAT_AVO},
    {"Star Jelly",  "Wobbly star made of jelly.",            255,215, 90,1.00f,1.00f, 0.150f,0.94f, 0.090f,0.30f, 0.900f, FEAT_STAR},
    {"Dumpling",    "Steamy bao dumpling. So pillowy.",      250,245,230,1.15f,0.90f, 0.012f,0.74f, 0.040f,0.28f, 0.994f, FEAT_DUMPLING},
    {"Piggy Ball",  "Pink piggy stress ball. Oink!",         255,170,190,1.05f,1.00f, 0.060f,0.88f, 0.060f,0.28f, 0.960f, FEAT_PIG},
    {"Panda Pop",   "Slow-rise panda. Pat its head.",        250,250,250,1.05f,0.95f, 0.011f,0.73f, 0.040f,0.26f, 0.995f, FEAT_PANDA},
    {"Galaxy Slime","Gooey glitter slime. Super stretchy.",  110, 70,200,1.10f,0.90f, 0.020f,0.95f, 0.080f,0.40f, 0.970f, FEAT_SLIME},
    {"Egg Yolk",    "Squishy fried egg. Poke the yolk!",     255,255,245,1.20f,0.95f, 0.050f,0.90f, 0.060f,0.24f, 0.960f, FEAT_EGG},
};
#define NTYPES (int)(sizeof(TYPES)/sizeof(TYPES[0]))

typedef struct { float x, y, depth, size; } Dent;
typedef struct { float x, y, vx, vy, life; u32 col; float sz; } Particle;

// ---------- squishy state ----------
static float rr[NPTS], rv[NPTS];
static float press = 0.0f;        // 0..1
static float squeeze = 0.0f, squeezeV = 0.0f;
static Dent dents[MAXDENT];
static Particle parts[MAXPART];
static float touchAng = 0.0f, touchOff = 0.0f;
static int squishCount = 0;
static float satisfaction = 0.0f;
static float tsec = 0.0f;
static float cx = BOT_W/2.0f, cy = BOT_H/2.0f + 6;
static const float BASE_R = 72.0f;

// ---------- sound ----------
static bool soundOk = false;
static s16 *sndSquish = NULL, *sndPop = NULL;
static int nSquish = 0, nPop = 0;
static ndspWaveBuf wbSquish, wbPop;

static float frand(void) { return (float)rand() / (float)RAND_MAX; }

static void soundInit(void) {
    if (R_FAILED(ndspInit())) return; // needs dspfirm.cdc (DSP1 dump)
    soundOk = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (int ch = 0; ch < 2; ch++) {
        ndspChnReset(ch);
        ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
        ndspChnSetRate(ch, 22050);
        ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
        float mix[12] = {0};
        mix[0] = mix[1] = 0.9f;
        ndspChnSetMix(ch, mix);
    }
    // squelch: low-passed noise with wobble
    nSquish = 22050 * 30 / 100;
    sndSquish = (s16*)linearAlloc(nSquish * sizeof(s16));
    float lp = 0, lp2 = 0;
    for (int i = 0; i < nSquish; i++) {
        float t = (float)i / nSquish;
        float env = sinf(t * M_PI) * (1.0f - t);
        float n = frand() * 2 - 1;
        float cut = 0.05f + 0.10f * (1 - t);
        lp += (n - lp) * cut;
        lp2 += (lp - lp2) * cut;
        float wob = sinf(i * 0.018f * (1.5f - t)) * 0.4f;
        float s = (lp2 * 6.0f + wob * lp2 * 8.0f) * env;
        if (s > 1) s = 1; if (s < -1) s = -1;
        sndSquish[i] = (s16)(s * 26000);
    }
    // pop: quick sine sweep
    nPop = 22050 * 9 / 100;
    sndPop = (s16*)linearAlloc(nPop * sizeof(s16));
    float ph = 0;
    for (int i = 0; i < nPop; i++) {
        float t = (float)i / nPop;
        float f = 900.0f - 650.0f * t;
        ph += 2 * M_PI * f / 22050.0f;
        float env = (1 - t) * (1 - t);
        sndPop[i] = (s16)(sinf(ph) * env * 20000);
    }
    DSP_FlushDataCache(sndSquish, nSquish * sizeof(s16));
    DSP_FlushDataCache(sndPop, nPop * sizeof(s16));
    memset(&wbSquish, 0, sizeof(wbSquish));
    memset(&wbPop, 0, sizeof(wbPop));
    wbSquish.data_vaddr = sndSquish; wbSquish.nsamples = nSquish;
    wbPop.data_vaddr = sndPop;       wbPop.nsamples = nPop;
}

static void playSnd(int ch, ndspWaveBuf *wb, float rate) {
    if (!soundOk) return;
    ndspChnWaveBufClear(ch);
    ndspChnSetRate(ch, rate);
    wb->status = NDSP_WBUF_FREE;
    ndspChnWaveBufAdd(ch, wb);
}

static void soundExit(void) {
    if (!soundOk) return;
    ndspExit();
    if (sndSquish) linearFree(sndSquish);
    if (sndPop) linearFree(sndPop);
}

// ---------- helpers ----------
static u32 col(int r, int g, int b, int a) {
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    return C2D_Color32(r, g, b, a);
}

static void resetSquishy(void) {
    for (int i = 0; i < NPTS; i++) { rr[i] = 1.0f; rv[i] = 0; }
    press = 0; squeeze = 0; squeezeV = 0;
    memset(dents, 0, sizeof(dents));
}

static void spawnParticles(float x, float y, int n, const SquishyType *t) {
    for (int k = 0; k < n; k++) {
        for (int i = 0; i < MAXPART; i++) {
            if (parts[i].life <= 0) {
                float a = frand() * 2 * M_PI, s = 1.0f + frand() * 2.5f;
                parts[i].x = x; parts[i].y = y;
                parts[i].vx = cosf(a) * s; parts[i].vy = sinf(a) * s - 1.0f;
                parts[i].life = 1.0f;
                parts[i].sz = 2 + frand() * 3;
                int pick = rand() % 3;
                if (pick == 0) parts[i].col = col(255, 255, 255, 255);
                else if (pick == 1) parts[i].col = col(255, 140, 200, 255);
                else parts[i].col = col(t->r, t->g, t->b, 255);
                break;
            }
        }
    }
}

static void updateParticles(void) {
    for (int i = 0; i < MAXPART; i++) {
        if (parts[i].life <= 0) continue;
        parts[i].x += parts[i].vx; parts[i].y += parts[i].vy;
        parts[i].vy += 0.06f;
        parts[i].life -= 0.025f;
    }
}

static void drawParticles(void) {
    for (int i = 0; i < MAXPART; i++) {
        if (parts[i].life <= 0) continue;
        u32 c = parts[i].col;
        u8 a = (u8)(parts[i].life * 255);
        c = (c & 0x00FFFFFF) | ((u32)a << 24);
        C2D_DrawCircleSolid(parts[i].x, parts[i].y, 0.9f, parts[i].sz * parts[i].life, c);
    }
}

// ---------- physics ----------
static void updateSquishy(const SquishyType *t, bool touching, float tx, float ty, bool lr) {
    float dx = tx - cx, dy = ty - cy;
    float dist = sqrtf(dx * dx + dy * dy);
    bool inside = touching && dist < BASE_R * 1.45f;

    if (inside) {
        float before = press;
        press += (1.0f - press) * t->softness;
        touchAng = atan2f(dy, dx);
        touchOff = dist / BASE_R; if (touchOff > 1) touchOff = 1;
        // leave/drag a dent
        int best = -1; float bd = 1e9f;
        for (int i = 0; i < MAXDENT; i++) {
            float ddx = dents[i].x - tx, ddy = dents[i].y - ty;
            float d2 = ddx * ddx + ddy * ddy;
            if (dents[i].depth > 0.02f && d2 < bd) { bd = d2; best = i; }
        }
        if (best < 0 || bd > 18 * 18) {
            int slot = 0; float minD = 9;
            for (int i = 0; i < MAXDENT; i++) if (dents[i].depth < minD) { minD = dents[i].depth; slot = i; }
            best = slot; dents[best].x = tx; dents[best].y = ty; dents[best].depth = 0; dents[best].size = 10;
        }
        dents[best].x += (tx - dents[best].x) * 0.5f;
        dents[best].y += (ty - dents[best].y) * 0.5f;
        dents[best].depth += (1.0f - dents[best].depth) * t->softness * 1.5f;
        dents[best].size += (26.0f - dents[best].size) * 0.06f;
        satisfaction += 0.004f;
        if (before < 0.08f && press >= 0.08f) {
            playSnd(0, &wbSquish, 22050.0f * (0.85f + frand() * 0.3f));
            squishCount++;
        }
    } else {
        if (press > 0.45f) {
            playSnd(1, &wbPop, 22050.0f * (0.9f + frand() * 0.25f));
            spawnParticles(cx, cy - BASE_R * 0.4f, 10 + (int)(press * 14), t);
            // kick each point for a wobble
            for (int i = 0; i < NPTS; i++) rv[i] += (frand() - 0.5f) * 0.02f + press * 0.04f * (t->stiffness * 6);
            satisfaction += 0.05f;
        }
        press *= (1.0f - t->stiffness * 0.9f);
        if (press < 0.001f) press = 0;
    }
    if (satisfaction > 1) satisfaction = 1;
    satisfaction *= 0.9995f;

    // radial targets
    for (int i = 0; i < NPTS; i++) {
        float a = (float)i / NPTS * 2 * M_PI;
        float bias = cosf(a - touchAng) * touchOff;
        float target = 1.0f + press * t->spread * (0.75f - 0.55f * bias);
        // small "breathing" idle motion
        target += sinf(tsec * 2.0f + a * 3.0f) * 0.004f;
        float f = (target - rr[i]) * t->stiffness;
        // neighbor smoothing (surface tension)
        int p = (i + NPTS - 1) % NPTS, n = (i + 1) % NPTS;
        f += ((rr[p] + rr[n]) * 0.5f - rr[i]) * 0.25f;
        rv[i] = (rv[i] + f) * t->damping;
    }
    for (int i = 0; i < NPTS; i++) rr[i] += rv[i];

    // L/R squeeze
    float sqTarget = lr ? 1.0f : 0.0f;
    squeezeV = (squeezeV + (sqTarget - squeeze) * t->stiffness * 0.8f) * t->damping;
    squeeze += squeezeV;

    for (int i = 0; i < MAXDENT; i++) {
        if (!(inside && dents[i].depth > 0.9f)) dents[i].depth *= t->dentKeep;
    }
}

// Draws blob shape. scale = size multiplier, mini = no dents/face motion
static void drawBlob(const SquishyType *t, float x, float y, float scale, float pr,
                     const float *radii, float sq, bool full) {
    float R = BASE_R * scale;
    float sx = t->wx * (1.0f + sq * 0.30f), sy = t->wy * (1.0f - sq * 0.28f);
    float px[NPTS], py[NPTS];
    for (int i = 0; i < NPTS; i++) {
        float a = (float)i / NPTS * 2 * M_PI;
        float r = radii ? radii[i] : 1.0f;
        float shape = 1.0f;
        if (t->feat == FEAT_PEACH) shape = 1.0f - 0.06f * powf(fmaxf(0, -sinf(a)), 8) ; // top notch
        if (t->feat == FEAT_TOAST) shape = (sinf(a) < 0) ? 1.0f : 0.92f;
        if (t->feat == FEAT_JELLY) shape = 1.0f + 0.08f * fmaxf(0, sinf(a)); // drop bottom
        if (t->feat == FEAT_CLOUD) shape = 1.0f + 0.08f * fabsf(sinf(a * 4));
        if (t->feat == FEAT_STAR) shape = 0.85f + 0.22f * powf(0.5f + 0.5f * cosf(a * 5 + M_PI / 2), 2);
        if (t->feat == FEAT_BERRY || t->feat == FEAT_AVO) shape = 1.0f + 0.12f * fmaxf(0, sinf(a));
        if (t->feat == FEAT_EGG) shape = 1.0f + 0.07f * sinf(a * 3) * cosf(a * 2);
        px[i] = x + cosf(a) * R * r * sx * shape;
        py[i] = y + sinf(a) * R * r * sy * shape * (1.0f - pr * 0.12f);
    }
    // shadow
    C2D_DrawEllipseSolid(x - R * sx * 1.05f, y + R * sy * 0.55f, 0.1f, R * sx * 2.1f, R * sy * 0.8f, col(0, 0, 0, 40));

    // ears / extras behind
    u32 base = col(t->r, t->g, t->b, 255);
    u32 dark = col(t->r - 50, t->g - 50, t->b - 50, 255);
    u32 light = col(t->r + 40, t->g + 40, t->b + 40, 255);
    if (t->feat == FEAT_CAT) {
        for (int s = -1; s <= 1; s += 2) {
            float ex = x + s * R * 0.55f * sx, ey = y - R * 0.70f * sy;
            C2D_DrawTriangle(ex - 18 * scale, ey + 10 * scale, dark, ex + s * 6 * scale, ey - 30 * scale, base,
                             ex + 18 * scale, ey + 10 * scale, dark, 0.2f);
        }
    }
    if (t->feat == FEAT_FROG) {
        for (int s = -1; s <= 1; s += 2) {
            float ex = x + s * R * 0.45f * sx, ey = y - R * 0.78f * sy;
            C2D_DrawCircleSolid(ex, ey, 0.2f, 20 * scale, dark);
            C2D_DrawCircleSolid(ex, ey - 1, 0.21f, 18 * scale, base);
            C2D_DrawCircleSolid(ex, ey, 0.22f, 12 * scale, col(255, 255, 255, 255));
            C2D_DrawCircleSolid(ex, ey + 2 * pr, 0.23f, (6 - 3 * pr) * scale, col(30, 30, 30, 255));
        }
    }
    if (t->feat == FEAT_BEAR || t->feat == FEAT_PANDA || t->feat == FEAT_PIG) {
        for (int s = -1; s <= 1; s += 2) {
            float ex = x + s * R * 0.62f * sx, ey = y - R * 0.68f * sy;
            u32 ec = t->feat == FEAT_PANDA ? col(40,40,45,255) : dark;
            if (t->feat == FEAT_PIG) C2D_DrawTriangle(ex - 14*scale, ey + 8*scale, dark, ex + s*4*scale, ey - 20*scale, base, ex + 14*scale, ey + 8*scale, dark, 0.2f);
            else { C2D_DrawCircleSolid(ex, ey, 0.2f, 17 * scale, ec); C2D_DrawCircleSolid(ex, ey, 0.21f, 9 * scale, t->feat == FEAT_PANDA ? col(70,70,75,255) : col(255,190,180,255)); }
        }
    }
    if (t->feat == FEAT_BUNNY) {
        for (int s = -1; s <= 1; s += 2) {
            float ex = x + s * R * 0.32f * sx, ey = y - R * 0.95f * sy;
            C2D_DrawEllipseSolid(ex - 11*scale + s*pr*6*scale, ey - 42*scale + pr*14*scale, 0.2f, 22*scale, 54*scale, dark);
            C2D_DrawEllipseSolid(ex - 6*scale + s*pr*6*scale, ey - 34*scale + pr*14*scale, 0.21f, 12*scale, 40*scale, col(255,190,200,255));
        }
    }
    if (t->feat == FEAT_BERRY) {
        for (int k = -2; k <= 2; k++) C2D_DrawTriangle(x, y - R*sy*0.8f, col(60,150,60,255), x + k*14*scale - 8*scale, y - R*sy*1.05f, col(90,190,80,255), x + k*14*scale + 8*scale, y - R*sy*1.05f, col(90,190,80,255), 0.2f);
    }
    if (t->feat == FEAT_PEACH) {
        float lx = x + 6 * scale, ly = y - R * sy * 0.95f;
        C2D_DrawEllipseSolid(lx, ly - 10 * scale, 0.2f, 28 * scale, 14 * scale, col(90, 180, 90, 255));
    }

    // body (triangle fan with gradient)
    u32 center = col(t->r + 25, t->g + 25, t->b + 25, 255);
    for (int i = 0; i < NPTS; i++) {
        int n = (i + 1) % NPTS;
        C2D_DrawTriangle(x, y - R * 0.15f, center, px[i], py[i], dark, px[n], py[n], dark, 0.3f);
    }
    // inner soft layer
    for (int i = 0; i < NPTS; i++) {
        int n = (i + 1) % NPTS;
        float ix0 = x + (px[i] - x) * 0.82f, iy0 = y + (py[i] - y) * 0.82f;
        float ix1 = x + (px[n] - x) * 0.82f, iy1 = y + (py[n] - y) * 0.82f;
        C2D_DrawTriangle(x, y - R * 0.15f, center, ix0, iy0, base, ix1, iy1, base, 0.31f);
    }

    if (t->feat == FEAT_TOAST) { // crust ring
        for (int i = 0; i < NPTS; i++) {
            int n = (i + 1) % NPTS;
            C2D_DrawLine(px[i], py[i], col(170, 110, 50, 255), px[n], py[n], col(170, 110, 50, 255), 5 * scale, 0.32f);
        }
    }
    if (t->feat == FEAT_MESH) { // mesh lines + bubbles poking out
        for (int i = 0; i < NPTS; i += 4) {
            int o = (i + NPTS / 3) % NPTS;
            C2D_DrawLine(px[i], py[i], col(255, 255, 255, 90), px[o], py[o], col(255, 255, 255, 90), 1.5f, 0.33f);
        }
        float bub = pr * 1.0f;
        for (int i = 0; i < NPTS; i += 3) {
            float bx = x + (px[i] - x) * (0.55f + 0.05f * (i % 2));
            float by = y + (py[i] - y) * (0.55f + 0.05f * (i % 2));
            float bs = (3 + bub * 9 + (i % 5)) * scale;
            C2D_DrawCircleSolid(bx, by, 0.34f, bs, col(t->r + 50, t->g + 30, t->b, 230));
            C2D_DrawCircleSolid(bx - bs * 0.3f, by - bs * 0.3f, 0.35f, bs * 0.3f, col(255, 255, 255, 160));
        }
    }
    if (t->feat == FEAT_PEACH) { // seam
        C2D_DrawLine(x, y - R * sy * 0.9f, col(t->r - 40, t->g - 60, t->b - 50, 160),
                     x + 8 * scale, y + R * sy * 0.2f, col(t->r - 40, t->g - 60, t->b - 50, 0), 2.5f * scale, 0.33f);
    }

    if (t->feat == FEAT_PENGUIN) C2D_DrawEllipseSolid(x - R*sx*0.6f, y - R*sy*0.35f, 0.33f, R*sx*1.2f, R*sy*1.25f, col(255,255,250,255));
    if (t->feat == FEAT_PANDA) for (int s = -1; s <= 1; s += 2) C2D_DrawEllipseSolid(x + s*R*sx*0.32f - 13*scale, y - 4*scale + pr*4*scale, 0.33f, 26*scale, 22*scale, col(40,40,45,255));
    if (t->feat == FEAT_BERRY) for (int k = 0; k < 18; k++) { float a = k * 2.4f, d = 0.25f + 0.6f * ((k * 37) % 10) / 10.0f; C2D_DrawEllipseSolid(x + cosf(a)*R*sx*d - 1.5f*scale, y + sinf(a)*R*sy*d*0.9f, 0.33f, 3*scale, 4.5f*scale, col(255,235,140,255)); }
    if (t->feat == FEAT_DONUT) {
        for (int i = 0; i < NPTS; i++) { int n = (i + 1) % NPTS;
            C2D_DrawTriangle(x, y, col(255,150,200,255), x + (px[i]-x)*0.8f, y + (py[i]-y)*0.8f, col(255,120,190,255), x + (px[n]-x)*0.8f, y + (py[n]-y)*0.8f, col(255,120,190,255), 0.33f); }
        static const u32 spr[4] = {0xFFFFD040u, 0xFF40C0FFu, 0xFFFFFFFFu, 0xFF60E060u};
        for (int k = 0; k < 22; k++) { float a = k * 2.1f, d = 0.35f + 0.4f * ((k * 53) % 10) / 10.0f; float qx = x + cosf(a)*R*sx*d, qy = y + sinf(a)*R*sy*d;
            C2D_DrawLine(qx, qy, spr[k%4], qx + 5*scale*cosf(k*1.7f), qy + 5*scale*sinf(k*1.7f), spr[k%4], 2*scale, 0.34f); }
        C2D_DrawEllipseSolid(x - R*sx*0.2f, y - R*sy*0.2f, 0.35f, R*sx*0.4f*(1+pr*0.2f), R*sy*0.4f*(1+pr*0.2f), col(255,214,232,255));
    }
    if (t->feat == FEAT_AVO) {
        for (int i = 0; i < NPTS; i++) { int n = (i + 1) % NPTS;
            C2D_DrawTriangle(x, y, col(240,245,170,255), x + (px[i]-x)*0.85f, y + (py[i]-y)*0.85f, col(200,225,120,255), x + (px[n]-x)*0.85f, y + (py[n]-y)*0.85f, col(200,225,120,255), 0.33f); }
        C2D_DrawCircleSolid(x, y + R*sy*0.35f, 0.34f, R*0.28f*(1-pr*0.1f), col(150,95,55,255));
        C2D_DrawCircleSolid(x - R*0.08f, y + R*sy*0.28f, 0.345f, R*0.07f, col(200,150,110,255));
    }
    if (t->feat == FEAT_DUMPLING) for (int k = -3; k <= 3; k++) C2D_DrawLine(x, y - R*sy*0.8f, col(220,205,180,200), x + k*10*scale, y - R*sy*0.45f, col(220,205,180,0), 2*scale, 0.33f);
    if (t->feat == FEAT_SLIME) for (int k = 0; k < 26; k++) { float a = k * 2.3f + tsec*0.3f, d = 0.15f + 0.7f * ((k * 31) % 10) / 10.0f; C2D_DrawCircleSolid(x + cosf(a)*R*sx*d, y + sinf(a)*R*sy*d, 0.33f, (1 + (k%3)) * scale * (0.6f + 0.4f*sinf(tsec*5+k)), col(255,255,255,200)); }
    if (t->feat == FEAT_EGG) {
        float ys = 1.0f + pr * 0.35f;
        C2D_DrawEllipseSolid(x - R*0.42f*ys, y - R*0.38f/ys - R*0.1f, 0.33f, R*0.84f*ys, R*0.76f/ys, col(255,180,30,255));
        C2D_DrawEllipseSolid(x - R*0.25f, y - R*0.35f, 0.335f, R*0.22f, R*0.12f, col(255,230,150,255));
    }
    // dents
    if (full) {
        for (int i = 0; i < MAXDENT; i++) {
            if (dents[i].depth < 0.02f) continue;
            float d = dents[i].depth, s = dents[i].size;
            C2D_DrawEllipseSolid(dents[i].x - s, dents[i].y - s * 0.8f, 0.36f, s * 2, s * 1.6f, col(t->r - 60, t->g - 60, t->b - 60, (int)(70 * d)));
            C2D_DrawEllipseSolid(dents[i].x - s * 0.6f, dents[i].y - s * 0.45f, 0.37f, s * 1.2f, s * 0.9f, col(t->r - 80, t->g - 80, t->b - 80, (int)(60 * d)));
            C2D_DrawEllipseSolid(dents[i].x - s * 0.5f, dents[i].y + s * 0.25f, 0.375f, s * 1.0f, s * 0.35f, col(255, 255, 255, (int)(50 * d)));
        }
    }

    // highlight
    C2D_DrawEllipseSolid(x - R * sx * 0.55f, y - R * sy * 0.62f, 0.4f, R * 0.45f, R * 0.22f, col(255, 255, 255, 110 - (int)(pr * 50)));
    C2D_DrawCircleSolid(x - R * sx * 0.48f, y - R * sy * 0.30f, 0.41f, R * 0.06f, col(255, 255, 255, 150));

    // face
    float fy = y + R * sy * 0.05f + pr * 4 * scale;
    float ex = R * sx * 0.32f;
    u32 ink = col(40, 30, 35, 255);
    if (t->feat != FEAT_FROG) {
        if (pr > 0.3f) { // squint > <
            for (int s = -1; s <= 1; s += 2) {
                float e = x + s * ex;
                C2D_DrawLine(e - 6 * scale * s, fy - 5 * scale, ink, e + 4 * scale * s, fy, ink, 2.5f * scale, 0.5f);
                C2D_DrawLine(e + 4 * scale * s, fy, ink, e - 6 * scale * s, fy + 5 * scale, ink, 2.5f * scale, 0.5f);
            }
        } else {
            float blink = (fmodf(tsec, 3.7f) < 0.12f) ? 0.2f : 1.0f;
            for (int s = -1; s <= 1; s += 2) {
                C2D_DrawEllipseSolid(x + s * ex - 5 * scale, fy - 7 * scale * blink, 0.5f, 10 * scale, 14 * scale * blink, ink);
                C2D_DrawCircleSolid(x + s * ex - 1.5f * scale, fy - 3 * scale * blink, 0.51f, 2.5f * scale, col(255, 255, 255, 255));
            }
        }
    }
    // blush
    for (int s = -1; s <= 1; s += 2)
        C2D_DrawEllipseSolid(x + s * ex * 1.35f - 9 * scale, fy + 8 * scale, 0.5f, 18 * scale, 8 * scale, col(255, 110, 140, 90 + (int)(pr * 120)));
    // mouth
    if (pr > 0.3f) C2D_DrawEllipseSolid(x - 5 * scale, fy + 8 * scale, 0.5f, 10 * scale, (4 + 6 * pr) * scale, col(150, 40, 60, 255));
    else {
        C2D_DrawLine(x - 6 * scale, fy + 9 * scale, ink, x, fy + 12 * scale, ink, 2 * scale, 0.5f);
        C2D_DrawLine(x, fy + 12 * scale, ink, x + 6 * scale, fy + 9 * scale, ink, 2 * scale, 0.5f);
    }
    if (t->feat == FEAT_DUCK) C2D_DrawEllipseSolid(x - 12*scale, fy + 6*scale, 0.52f, 24*scale, (9 + 4*pr)*scale, col(255,140,40,255));
    if (t->feat == FEAT_PENGUIN) C2D_DrawTriangle(x - 7*scale, fy + 6*scale, col(255,160,40,255), x + 7*scale, fy + 6*scale, col(255,160,40,255), x, fy + 14*scale, col(230,120,20,255), 0.52f);
    if (t->feat == FEAT_PIG) { C2D_DrawEllipseSolid(x - 12*scale, fy + 4*scale, 0.52f, 24*scale, 16*scale, col(255,140,165,255));
        for (int s = -1; s <= 1; s += 2) C2D_DrawEllipseSolid(x + s*5*scale - 2*scale, fy + 9*scale, 0.53f, 4*scale, 6*scale, col(160,60,90,255)); }
    if (t->feat == FEAT_CAT) { // whiskers
        for (int s = -1; s <= 1; s += 2)
            for (int k = 0; k < 2; k++)
                C2D_DrawLine(x + s * ex * 1.7f, fy + (6 + k * 6) * scale, col(120, 100, 100, 160),
                             x + s * ex * 2.5f, fy + (3 + k * 10) * scale, col(120, 100, 100, 0), 1.2f, 0.5f);
    }
    (void)light;
}

// ---------- text ----------
static C2D_TextBuf gTextBuf;
static void drawText(const char *s, float x, float y, float size, u32 c, bool centered) {
    C2D_Text t;
    C2D_TextParse(&t, gTextBuf, s);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | (centered ? C2D_AlignCenter : 0), x, y, 0.9f, size, size, c);
}

static void drawBackground(float w, float h, u32 c1, u32 c2) {
    C2D_DrawRectangle(0, 0, 0.0f, w, h, c1, c1, c2, c2);
    for (int i = 0; i < 12; i++) {
        float bx = fmodf(i * 73.0f + tsec * (6 + i % 4), w + 40) - 20;
        float by = fmodf(i * 41.0f + sinf(tsec + i) * 10, h);
        C2D_DrawCircleSolid(bx, by, 0.05f, 4 + (i % 3) * 3, col(255, 255, 255, 40));
    }
}

static void drawBar(float x, float y, float w, float h, float v, u32 c) {
    C2D_DrawRectSolid(x, y, 0.8f, w, h, col(255, 255, 255, 120));
    C2D_DrawRectSolid(x + 2, y + 2, 0.81f, (w - 4) * v, h - 4, c);
}

int main(int argc, char **argv) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(4096);
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    gTextBuf = C2D_TextBufNew(4096);
    soundInit();
    srand(osGetTime());

    int mode = 0;       // 0 = menu, 1 = play
    int sel = 0;
    const int PER = 6, PAGES = (NTYPES + 5) / 6;
    float menuPop[NTYPES] = {0};
    resetSquishy();

    while (aptMainLoop()) {
        hidScanInput();
        u32 kd = hidKeysDown(), kh = hidKeysHeld();
        touchPosition tp; hidTouchRead(&tp);
        bool touching = (kh & KEY_TOUCH) != 0;
        if (kd & KEY_START) break;
        tsec += 1.0f / 60.0f;

        if (mode == 0) {
            if (kd & KEY_DRIGHT) sel = (sel + 1) % NTYPES;
            if (kd & KEY_DLEFT) sel = (sel + NTYPES - 1) % NTYPES;
            if (kd & KEY_DDOWN) sel = (sel + 3) % NTYPES;
            if (kd & KEY_DUP) sel = (sel + NTYPES - 3) % NTYPES;
            if (kd & (KEY_R | KEY_ZR)) sel = ((sel / PER + 1) % PAGES) * PER;
            if (kd & (KEY_L | KEY_ZL)) sel = ((sel / PER + PAGES - 1) % PAGES) * PER;
            if ((kd & KEY_TOUCH) && tp.py < 28) {
                if (tp.px < 60) sel = ((sel / PER + PAGES - 1) % PAGES) * PER;
                else if (tp.px > BOT_W - 60) sel = ((sel / PER + 1) % PAGES) * PER;
                playSnd(1, &wbPop, 30000.0f);
            }
            if (kd & KEY_A) { mode = 1; resetSquishy(); }
            if (kd & KEY_TOUCH) {
                int col_ = tp.px / (BOT_W / 3), row = (tp.py - 30) / 100;
                if (tp.py >= 30 && row >= 0 && row < 2 && col_ >= 0 && col_ < 3) {
                    int idx = (sel / PER) * PER + row * 3 + col_;
                    if (idx < NTYPES) {
                        if (idx == sel) { mode = 1; resetSquishy(); }
                        else sel = idx;
                        menuPop[idx] = 1.0f;
                        playSnd(1, &wbPop, 26000.0f);
                    }
                }
            }
            for (int i = 0; i < NTYPES; i++) menuPop[i] *= 0.88f;
        } else {
            const SquishyType *t = &TYPES[sel];
            if (kd & KEY_B) mode = 0;
            if (kd & KEY_DRIGHT) { sel = (sel + 1) % NTYPES; resetSquishy(); }
            if (kd & KEY_DLEFT) { sel = (sel + NTYPES - 1) % NTYPES; resetSquishy(); }
            if (kd & KEY_Y) resetSquishy();
            bool lr = (kh & (KEY_L | KEY_R | KEY_ZL | KEY_ZR)) != 0;
            if ((kd & (KEY_L | KEY_R | KEY_ZL | KEY_ZR))) { playSnd(0, &wbSquish, 18000.0f); squishCount++; }
            updateSquishy(t, touching, tp.px, tp.py, lr);
            if (kd & KEY_A) { // poke from the center
                for (int i = 0; i < NPTS; i++) rv[i] += 0.05f;
                playSnd(1, &wbPop, 24000.0f);
                spawnParticles(cx, cy, 8, t);
            }
        }
        updateParticles();

        C2D_TextBufClear(gTextBuf);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

        // ---------- TOP SCREEN ----------
        C2D_TargetClear(top, col(255, 220, 235, 255));
        C2D_SceneBegin(top);
        drawBackground(TOP_W, TOP_H, col(255, 205, 225, 255), col(200, 220, 255, 255));
        if (mode == 0) {
            float bounce = sinf(tsec * 3) * 4;
            drawText("SQUISHY LAB", TOP_W / 2 + 2, 22 + bounce + 2, 1.3f, col(160, 80, 120, 120), true);
            drawText("SQUISHY LAB", TOP_W / 2, 22 + bounce, 1.3f, col(255, 255, 255, 255), true);
            const SquishyType *t = &TYPES[sel];
            float wob[NPTS];
            for (int i = 0; i < NPTS; i++) wob[i] = 1.0f + 0.03f * sinf(tsec * 4 + i * 0.5f);
            drawBlob(t, TOP_W / 2, 140, 0.95f, 0.0f, wob, 0.0f, false);
            drawText(t->name, TOP_W / 2, 200, 0.8f, col(110, 60, 100, 255), true);
            drawText("Tap / A: play   L/R: page   START: exit", TOP_W / 2, 222, 0.5f, col(110, 60, 100, 200), true);
        } else {
            const SquishyType *t = &TYPES[sel];
            drawText(t->name, TOP_W / 2, 14, 1.1f, col(255, 255, 255, 255), true);
            drawText(t->desc, TOP_W / 2, 48, 0.55f, col(110, 60, 100, 255), true);
            // mirror view on top screen
            drawBlob(t, TOP_W / 2, 132, 0.55f, press, rr, squeeze, false);
            char buf[64];
            snprintf(buf, sizeof(buf), "Squishes: %d", squishCount);
            drawText(buf, 20, 180, 0.6f, col(110, 60, 100, 255), false);
            drawText("Satisfaction", 220, 180, 0.6f, col(110, 60, 100, 255), false);
            drawBar(220, 198, 160, 14, satisfaction, col(255, 120, 170, 255));
            drawBar(20, 198, 160, 14, press, col(120, 200, 255, 255));
            drawText("Stylus: squish  L/R: squeeze  A: poke", TOP_W / 2, 218, 0.45f, col(110, 60, 100, 200), true);
            drawText("Y: reset  </>: switch  B: menu", TOP_W / 2, 230, 0.4f, col(110, 60, 100, 180), true);
        }

        // ---------- BOTTOM SCREEN ----------
        C2D_TargetClear(bot, col(255, 240, 245, 255));
        C2D_SceneBegin(bot);
        drawBackground(BOT_W, BOT_H, col(255, 235, 245, 255), col(235, 225, 255, 255));
        if (mode == 0) {
            char pg[48]; snprintf(pg, sizeof(pg), "Pick a squishy!  %d/%d", sel / PER + 1, PAGES);
            drawText(pg, BOT_W / 2, 6, 0.6f, col(160, 80, 130, 255), true);
            drawText("<", 18, 2, 0.9f, col(160, 80, 130, 255), true);
            drawText(">", BOT_W - 18, 2, 0.9f, col(160, 80, 130, 255), true);
            for (int i = (sel / PER) * PER; i < NTYPES && i < (sel / PER + 1) * PER; i++) {
                int c = (i % PER) % 3, r = (i % PER) / 3;
                float x = c * (BOT_W / 3.0f) + BOT_W / 6.0f, y = 30 + r * 100 + 44;
                if (i == sel) {
                    C2D_DrawRectSolid(x - 50, y - 44, 0.05f, 100, 96, col(255, 255, 255, 170));
                }
                float wob[NPTS];
                for (int k = 0; k < NPTS; k++) wob[k] = 1.0f + menuPop[i] * 0.15f * sinf(k * 1.3f + tsec * 20);
                drawBlob(&TYPES[i], x, y - 4, 0.42f, menuPop[i], wob, 0, false);
                drawText(TYPES[i].name, x, y + 32, 0.42f, col(110, 60, 100, 255), true);
            }
        } else {
            drawBlob(&TYPES[sel], cx, cy, 1.0f, press, rr, squeeze, true);
            if (touching) C2D_DrawCircleSolid(tp.px, tp.py, 0.95f, 4, col(255, 255, 255, 120));
        }
        drawParticles();

        C3D_FrameEnd(0);
    }

    soundExit();
    C2D_TextBufDelete(gTextBuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}

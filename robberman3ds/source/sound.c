/* The original game's Web Audio beeps, pre-rendered into PCM buffers for NDSP.
 * If the DSP firmware is missing (no dspfirm.cdc), the game simply stays silent. */
#include <3ds.h>
#include <math.h>
#include <string.h>
#include "sound.h"

#define RATE 22050
#define CHANNELS 6
enum { SQ, SAW, TRI, SINE };
typedef struct { float f, d; int type; float v, slide, delay; } Beep;
typedef struct { const Beep *b; int n; } Sfx;

#define B(...) (const Beep[]){__VA_ARGS__}
#define S(arr, n) {arr, n}
static const Sfx DEF[SFX_COUNT] = {
	[SFX_LOOT] = S(B({880, .07f, SQ, .06f, 0, 0}, {1320, .1f, SQ, .06f, 0, .06f}), 2),
	[SFX_SLAM] = S(B({140, .2f, SAW, .12f, 50, 0}, {90, .15f, SQ, .08f, 40, .02f}), 2),
	[SFX_OPEN] = S(B({320, .08f, TRI, .08f, 500, 0}), 1),
	[SFX_DENY] = S(B({150, .12f, SQ, .05f, 0, 0}), 1),
	[SFX_ALARM] = S(B({500, .35f, SAW, .07f, 1000, 0}), 1),
	[SFX_BUST] = S(B({420, .6f, SQ, .09f, 70, 0}), 1),
	[SFX_WIN] = S(B({523, .16f, SQ, .07f, 0, 0}, {659, .16f, SQ, .07f, 0, .11f}, {784, .16f, SQ, .07f, 0, .22f}, {1046, .16f, SQ, .07f, 0, .33f}), 4),
	[SFX_GK] = S(B({990, .09f, SQ, .07f, 0, 0}, {1480, .14f, SQ, .07f, 0, .08f}), 2),
	[SFX_SMOKE] = S(B({260, .45f, SAW, .06f, 40, 0}), 1),
	[SFX_BONK] = S(B({700, .06f, SQ, .08f, 200, 0}), 1),
	[SFX_CLIMB] = S(B({300, .07f, TRI, .07f, 0, 0}, {400, .07f, TRI, .07f, 0, .06f}, {520, .07f, TRI, .07f, 0, .12f}, {680, .07f, TRI, .07f, 0, .18f}), 4),
	[SFX_HIDE] = S(B({520, .1f, SINE, .06f, 300, 0}), 1),
	[SFX_CLEAR] = S(B({660, .14f, TRI, .07f, 0, 0}, {880, .14f, TRI, .07f, 0, .12f}), 2),
	[SFX_WOOF] = S(B({300, .09f, SQ, .06f, 160, 0}, {280, .09f, SQ, .06f, 150, .14f}), 2),
	[SFX_PORTAL] = S(B({220, .12f, TRI, .08f, 330, 0}, {330, .12f, TRI, .06f, 440, .1f}), 2),
	[SFX_SIREN_HI] = S(B({900, .25f, TRI, .03f, 0, 0}), 1),
	[SFX_SIREN_LO] = S(B({680, .25f, TRI, .03f, 0, 0}), 1),
	[SFX_CLICK] = S(B({880, .035f, SQ, .05f, 0, 0}), 1),
	[SFX_SELECT] = S(B({660, .06f, SQ, .07f, 0, 0}, {990, .1f, SQ, .07f, 0, .06f}), 2),
};

static bool ok;
static int16_t *pcm[SFX_COUNT];
static int len[SFX_COUNT];
static ndspWaveBuf wb[CHANNELS];
static int next;

static float wave(int type, float ph)
{
	ph -= floorf(ph);
	switch (type) {
	case SQ: return ph < .5f ? 1 : -1;
	case SAW: return 2 * ph - 1;
	case TRI: return ph < .5f ? 4 * ph - 1 : 3 - 4 * ph;
	default: return sinf(ph * 6.2831853f);
	}
}

static void render(int id)
{
	const Sfx *s = &DEF[id];
	float total = 0;
	for (int i = 0; i < s->n; i++) total = fmaxf(total, s->b[i].delay + s->b[i].d + .02f);
	int n = (int)(total * RATE);
	pcm[id] = linearAlloc(n * sizeof(int16_t));
	len[id] = n;
	if (!pcm[id]) return;
	memset(pcm[id], 0, n * sizeof(int16_t));
	for (int i = 0; i < s->n; i++) {
		const Beep *b = &s->b[i];
		int start = (int)(b->delay * RATE), m = (int)(b->d * RATE);
		float ph = 0;
		for (int k = 0; k < m && start + k < n; k++) {
			float t = (float)k / RATE, u = t / b->d;
			float f = b->slide ? b->f * powf(b->slide / b->f, u) : b->f;
			ph += f / RATE;
			float g = b->v * powf(.001f / b->v, u);
			if (t < .004f) g *= t / .004f;
			int v = pcm[id][start + k] + (int)(wave(b->type, ph) * g * 3.0f * 32767);
			pcm[id][start + k] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
		}
	}
	DSP_FlushDataCache(pcm[id], n * sizeof(int16_t));
}

void snd_init(void)
{
	ok = R_SUCCEEDED(ndspInit());
	if (!ok) return;
	ndspSetOutputMode(NDSP_OUTPUT_MONO);
	for (int c = 0; c < CHANNELS; c++) {
		ndspChnReset(c);
		ndspChnSetInterp(c, NDSP_INTERP_LINEAR);
		ndspChnSetRate(c, RATE);
		ndspChnSetFormat(c, NDSP_FORMAT_MONO_PCM16);
		float mix[12] = {1, 1};
		ndspChnSetMix(c, mix);
	}
	for (int i = 0; i < SFX_COUNT; i++) render(i);
}

void snd_play(int id)
{
	if (!ok || id < 0 || id >= SFX_COUNT || !pcm[id]) return;
	int c = next; next = (next + 1) % CHANNELS;
	ndspChnWaveBufClear(c);
	memset(&wb[c], 0, sizeof wb[c]);
	wb[c].data_vaddr = pcm[id];
	wb[c].nsamples = len[id];
	ndspChnWaveBufAdd(c, &wb[c]);
}

void snd_exit(void)
{
	if (!ok) return;
	ndspExit();
	for (int i = 0; i < SFX_COUNT; i++) if (pcm[i]) linearFree(pcm[i]);
}

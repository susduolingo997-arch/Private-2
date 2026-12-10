#pragma once
enum {
	SFX_LOOT, SFX_SLAM, SFX_OPEN, SFX_DENY, SFX_ALARM, SFX_BUST, SFX_WIN, SFX_GK, SFX_SMOKE,
	SFX_BONK, SFX_CLIMB, SFX_HIDE, SFX_CLEAR, SFX_WOOF, SFX_PORTAL, SFX_SIREN_HI, SFX_SIREN_LO, SFX_CLICK,
	SFX_COUNT
};
void snd_init(void);
void snd_exit(void);
void snd_play(int id);

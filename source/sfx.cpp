#include "sfx.hpp"

#include <nds.h>
#include <maxmod9.h>
#include <string.h>

#include "soundbank.h"
#include "soundbank_bin.h"

static bool g_mmReady = false;
static u32 g_sfxFrame = 0;
static u32 g_lastClickFrame = 0;

static void play_effect(mm_word id) {
    mm_sfxhand h = mmEffect(id);
    if (h) {
        mmEffectRelease(h);
    }
}

void sfx_init() {
    mmInitDefaultMem((mm_addr)soundbank_bin);
    mmLoadEffect(SFX_SFX_CLICK);
    mmLoadEffect(SFX_SFX_CATCH);
    mmLoadEffect(SFX_SFX_COIN);
    mmLoadEffect(SFX_SFX_CRATE);
    mmLoadEffect(SFX_SFX_DM);
    mmLoadEffect(SFX_SFX_ERR);
    mmLoadEffect(SFX_SFX_RARE);
    g_mmReady = true;
}

void sfx_play(const char* cue) {
    if (!g_mmReady || !cue || !cue[0]) return;

    if (strcmp(cue, "CLICK") == 0) {
        if (g_sfxFrame - g_lastClickFrame < 2) return;
        g_lastClickFrame = g_sfxFrame;
        play_effect(SFX_SFX_CLICK);
    } else if (strcmp(cue, "DM") == 0) {
        play_effect(SFX_SFX_DM);
    } else if (strcmp(cue, "CATCH") == 0) {
        play_effect(SFX_SFX_CATCH);
    } else if (strcmp(cue, "COIN") == 0) {
        play_effect(SFX_SFX_COIN);
    } else if (strcmp(cue, "CRATE") == 0) {
        play_effect(SFX_SFX_CRATE);
    } else if (strcmp(cue, "RARE") == 0 || strcmp(cue, "HATCH") == 0 || strcmp(cue, "LEVELUP") == 0) {
        play_effect(SFX_SFX_RARE);
    } else if (strcmp(cue, "ERR") == 0) {
        play_effect(SFX_SFX_ERR);
    }
}

void sfx_set_bgm(const char* trackId) {
    // Background music removed; user will author custom music later.
    (void)trackId;
}

void sfx_tick() {
    g_sfxFrame++;
}

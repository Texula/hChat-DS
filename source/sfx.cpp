#include "sfx.hpp"

#include <nds.h>
#include <string.h>

static int g_activeCh = -1;
static int g_framesLeft = 0;

static u16 g_nextFreq = 0;
static u8 g_nextVol = 0;
static int g_nextFrames = 0;

static void stop_active_channel() {
    if (g_activeCh >= 0) {
        soundKill(g_activeCh);
        g_activeCh = -1;
    }
}

static void start_tone(u16 freq, u8 vol, int frames) {
    stop_active_channel();
    g_activeCh = soundPlayPSG(DutyCycle_50, freq, vol, 64);
    g_framesLeft = (g_activeCh >= 0) ? frames : 0;
}

void sfx_init() {
    soundEnable();
    g_activeCh = -1;
    g_framesLeft = 0;
    g_nextFreq = 0;
    g_nextVol = 0;
    g_nextFrames = 0;
}

void sfx_play(const char* cue) {
    if (!cue || !cue[0]) return;

    g_nextFreq = 0;
    g_nextVol = 0;
    g_nextFrames = 0;

    if (strcmp(cue, "CLICK") == 0) {
        start_tone(880, 65, 3);
    } else if (strcmp(cue, "DM") == 0) {
        start_tone(660, 90, 7);
    } else if (strcmp(cue, "CATCH") == 0) {
        start_tone(1046, 95, 9);
    } else if (strcmp(cue, "CRATE") == 0) {
        g_nextFreq = 1175;
        g_nextVol = 100;
        g_nextFrames = 8;
        start_tone(784, 95, 5);
    } else if (strcmp(cue, "RARE") == 0 || strcmp(cue, "LEVELUP") == 0) {
        g_nextFreq = 1318;
        g_nextVol = 105;
        g_nextFrames = 10;
        start_tone(988, 100, 6);
    } else if (strcmp(cue, "ERR") == 0) {
        start_tone(220, 90, 10);
    }
}

void sfx_tick() {
    if (g_framesLeft <= 0) return;

    g_framesLeft--;
    if (g_framesLeft == 0) {
        stop_active_channel();
        if (g_nextFrames > 0) {
            u16 freq = g_nextFreq;
            u8 vol = g_nextVol;
            int frames = g_nextFrames;
            g_nextFreq = 0;
            g_nextVol = 0;
            g_nextFrames = 0;
            start_tone(freq, vol, frames);
        }
    }
}

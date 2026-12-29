#include "sprites.hpp"

#include <nds.h>
#include <string.h>

#include "spr_egg_common.h"
#include "spr_egg_uncommon.h"
#include "spr_egg_rare.h"
#include "spr_egg_super_rare.h"
#include "spr_egg_epic.h"
#include "spr_egg_mythic.h"
#include "spr_egg_legendary.h"
#include "spr_egg_ultra_legendary.h"
#include "spr_egg_prismatic.h"
#include "spr_sunken_crate.h"
#include "spr_bobber.h"
#include "spr_splash.h"
#include "spr_sparkle.h"
#include "spr_star.h"
#include "spr_coin.h"
#include "spr_trophy.h"
#include "spr_rod.h"
#include "spr_bait.h"
#include "spr_pet.h"
#include "spr_fish.h"

static const int USER_SLOTS = 16;
static const int DYN_CACHE_SIZE = 16;

struct RomSprite {
    const char* id;
    const void* tiles;
    const void* pal;
    bool is32x32;
};

static const RomSprite ROM_SPRITES[] = {
    { "egg_common",          spr_egg_commonTiles,          spr_egg_commonPal,          true  },
    { "egg_uncommon",        spr_egg_uncommonTiles,        spr_egg_uncommonPal,        true  },
    { "egg_rare",            spr_egg_rareTiles,            spr_egg_rarePal,            true  },
    { "egg_super_rare",      spr_egg_super_rareTiles,      spr_egg_super_rarePal,      true  },
    { "egg_epic",            spr_egg_epicTiles,            spr_egg_epicPal,            true  },
    { "egg_mythic",          spr_egg_mythicTiles,          spr_egg_mythicPal,          true  },
    { "egg_legendary",       spr_egg_legendaryTiles,       spr_egg_legendaryPal,       true  },
    { "egg_ultra_legendary", spr_egg_ultra_legendaryTiles, spr_egg_ultra_legendaryPal, true  },
    { "egg_prismatic",       spr_egg_prismaticTiles,       spr_egg_prismaticPal,       true  },
    { "sunken_crate",        spr_sunken_crateTiles,        spr_sunken_cratePal,        true  },
    { "bobber",              spr_bobberTiles,              spr_bobberPal,              false },
    { "splash",              spr_splashTiles,              spr_splashPal,              false },
    { "sparkle",             spr_sparkleTiles,             spr_sparklePal,             false },
    { "star",                spr_starTiles,                spr_starPal,                false },
    { "coin",                spr_coinTiles,                spr_coinPal,                false },
    { "trophy",              spr_trophyTiles,              spr_trophyPal,              false },
    { "rod",                 spr_rodTiles,                 spr_rodPal,                 false },
    { "bait",                spr_baitTiles,                spr_baitPal,                false },
    { "pet",                 spr_petTiles,                 spr_petPal,                 false },
    { "fish",                spr_fishTiles,                spr_fishPal,                false },
};

struct DynSprite {
    bool valid;
    char id[24];
    bool is32x32;
    u16 pal[16];
    u8 tiles[512];
    u32 lastUsed;
};

struct UserSlotState {
    u16* gfx;
    bool active;
    int x, y;
    bool is32x32;
};

static UserSlotState g_topSlots[USER_SLOTS];
static UserSlotState g_subSlots[USER_SLOTS];
static DynSprite g_dynCache[DYN_CACHE_SIZE];
static u32 g_useClock = 1;

// Ambient Top-Screen slots (16..20 using palettes 14 & 15)
static u16* g_ambBobberGfx = NULL;
static u16* g_ambSplashGfx = NULL;
static u16* g_ambSparkleGfx = NULL;
static int g_animFrame = 0;
static int g_splashTimer = 0;
static int g_burstTimer = 0;
static bool g_incSceneActive = false;

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool decode_sprite_data(const char* spriteId, const void*& tilesOut, const void*& palOut, bool& is32Out) {
    if (!spriteId || !spriteId[0]) return false;

    const int nRom = (int)(sizeof(ROM_SPRITES) / sizeof(ROM_SPRITES[0]));
    for (int i = 0; i < nRom; i++) {
        if (strcmp(ROM_SPRITES[i].id, spriteId) == 0) {
            tilesOut = ROM_SPRITES[i].tiles;
            palOut = ROM_SPRITES[i].pal;
            is32Out = ROM_SPRITES[i].is32x32;
            return true;
        }
    }

    for (int i = 0; i < DYN_CACHE_SIZE; i++) {
        if (g_dynCache[i].valid && strcmp(g_dynCache[i].id, spriteId) == 0) {
            g_dynCache[i].lastUsed = ++g_useClock;
            tilesOut = g_dynCache[i].tiles;
            palOut = g_dynCache[i].pal;
            is32Out = g_dynCache[i].is32x32;
            return true;
        }
    }

    return false;
}

void sprites_init() {
    vramSetBankB(VRAM_B_MAIN_SPRITE);
    vramSetBankD(VRAM_D_SUB_SPRITE);

    dmaFillWords(0, SPRITE_GFX, 128 * 1024);
    dmaFillWords(0, SPRITE_GFX_SUB, 128 * 1024);
    dmaFillHalfWords(0, SPRITE_PALETTE, 512);
    dmaFillHalfWords(0, SPRITE_PALETTE_SUB, 512);

    oamInit(&oamMain, SpriteMapping_1D_32, false);
    oamInit(&oamSub, SpriteMapping_1D_32, false);

    for (int i = 0; i < USER_SLOTS; i++) {
        g_topSlots[i].gfx = oamAllocateGfx(&oamMain, SpriteSize_32x32, SpriteColorFormat_16Color);
        g_topSlots[i].active = false;
        g_subSlots[i].gfx = oamAllocateGfx(&oamSub, SpriteSize_32x32, SpriteColorFormat_16Color);
        g_subSlots[i].active = false;
    }

    g_ambBobberGfx = oamAllocateGfx(&oamMain, SpriteSize_16x16, SpriteColorFormat_16Color);
    g_ambSplashGfx = oamAllocateGfx(&oamMain, SpriteSize_16x16, SpriteColorFormat_16Color);
    g_ambSparkleGfx = oamAllocateGfx(&oamMain, SpriteSize_16x16, SpriteColorFormat_16Color);

    dmaCopy(spr_bobberTiles, g_ambBobberGfx, 128);
    dmaCopy(spr_splashTiles, g_ambSplashGfx, 128);
    dmaCopy(spr_sparkleTiles, g_ambSparkleGfx, 128);

    // Reserve palette 14 for bobber/splash, palette 15 for sparkles
    dmaCopy(spr_bobberPal, &SPRITE_PALETTE[14 * 16], 32);
    dmaCopy(spr_sparklePal, &SPRITE_PALETTE[15 * 16], 32);

    memset(g_dynCache, 0, sizeof(g_dynCache));
}

void sprites_clear_screen(bool topScreen) {
    OamState* oam = topScreen ? &oamMain : &oamSub;
    UserSlotState* slots = topScreen ? g_topSlots : g_subSlots;
    for (int i = 0; i < USER_SLOTS; i++) {
        slots[i].active = false;
        oamClearSprite(oam, i);
    }
}

void sprites_set(bool topScreen, int slot, int x, int y, const char* spriteId) {
    if (slot < 0 || slot >= USER_SLOTS) return;
    OamState* oam = topScreen ? &oamMain : &oamSub;
    UserSlotState* st = &(topScreen ? g_topSlots : g_subSlots)[slot];

    if (!spriteId || !spriteId[0] || strcmp(spriteId, "NONE") == 0) {
        st->active = false;
        oamClearSprite(oam, slot);
        return;
    }

    const void* tiles = NULL;
    const void* pal = NULL;
    bool is32 = false;
    if (!decode_sprite_data(spriteId, tiles, pal, is32)) {
        return;
    }

    // Reserve sprite palettes 14..15 on Top Screen for ambient bobber/sparkles
    int palBank = (topScreen && slot >= 14) ? 13 : slot;
    u16* dstPal = topScreen ? &SPRITE_PALETTE[palBank * 16] : &SPRITE_PALETTE_SUB[palBank * 16];

    dmaCopy(pal, dstPal, 32);
    dmaCopy(tiles, st->gfx, is32 ? 512 : 128);

    st->active = true;
    st->x = x;
    st->y = y;
    st->is32x32 = is32;

    oamSet(
        oam,
        slot,
        x,
        y,
        topScreen ? 1 : 0, // priority above BG2 scenes (and above BG1 icons on sub)
        palBank,
        is32 ? SpriteSize_32x32 : SpriteSize_16x16,
        SpriteColorFormat_16Color,
        st->gfx,
        -1,
        false,
        false,
        false,
        false,
        false
    );
}

void sprites_store_dynamic(const char* spriteId, const char* palHex, const char* tilesHex) {
    if (!spriteId || !spriteId[0] || !palHex || !tilesHex) return;
    size_t palLen = strlen(palHex);
    size_t tileLen = strlen(tilesHex);
    if (palLen != 64) return;
    if (tileLen != 256 && tileLen != 1024) return;

    // Replace existing slot or evict LRU
    int target = -1;
    u32 oldest = 0xFFFFFFFF;
    for (int i = 0; i < DYN_CACHE_SIZE; i++) {
        if (g_dynCache[i].valid && strcmp(g_dynCache[i].id, spriteId) == 0) {
            target = i;
            break;
        }
        if (!g_dynCache[i].valid) {
            target = i;
            break;
        }
        if (g_dynCache[i].lastUsed < oldest) {
            oldest = g_dynCache[i].lastUsed;
            target = i;
        }
    }
    if (target < 0) target = 0;

    DynSprite& ds = g_dynCache[target];
    u16 tmpPal[16];
    for (int i = 0; i < 16; i++) {
        int h0 = hex_val(palHex[i * 4 + 0]);
        int h1 = hex_val(palHex[i * 4 + 1]);
        int h2 = hex_val(palHex[i * 4 + 2]);
        int h3 = hex_val(palHex[i * 4 + 3]);
        if (h0 < 0 || h1 < 0 || h2 < 0 || h3 < 0) return;
        tmpPal[i] = (u16)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
    }

    size_t byteCount = tileLen / 2;
    u8 tmpTiles[512];
    for (size_t i = 0; i < byteCount; i++) {
        int hi = hex_val(tilesHex[i * 2 + 0]);
        int lo = hex_val(tilesHex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return;
        tmpTiles[i] = (u8)((hi << 4) | lo);
    }

    ds.valid = true;
    strncpy(ds.id, spriteId, sizeof(ds.id) - 1);
    ds.id[sizeof(ds.id) - 1] = '\0';
    ds.is32x32 = (byteCount == 512);
    memcpy(ds.pal, tmpPal, 32);
    memcpy(ds.tiles, tmpTiles, byteCount);
    ds.lastUsed = ++g_useClock;
}

void sprites_on_sfx(const char* cue) {
    if (!cue || !cue[0]) return;
    if (strcmp(cue, "CATCH") == 0 || strcmp(cue, "CRATE") == 0) {
        g_splashTimer = 24;
    } else if (strcmp(cue, "RARE") == 0 || strcmp(cue, "HATCH") == 0 || strcmp(cue, "LEVELUP") == 0) {
        g_splashTimer = 28;
        g_burstTimer = 36;
    }
}

void sprites_tick(const char* activeSceneId, bool isFishingScene) {
    g_animFrame++;
    bool isInc = activeSceneId && strncmp(activeSceneId, "INCUBATOR_", 10) == 0;
    bool isIncReady = activeSceneId && strcmp(activeSceneId, "INCUBATOR_READY") == 0;
    g_incSceneActive = isInc;

    // Gentle bobbing/wobbling for user slot 0 on incubator scene
    if (isInc && g_topSlots[0].active) {
        int dx = isIncReady ? (((g_animFrame / 4) & 1) ? -2 : 2) : 0;
        int dy = isIncReady ? (((g_animFrame / 6) & 1) ? -1 : 1) : (((g_animFrame / 24) & 1) ? -1 : 0);
        oamSetXY(&oamMain, 0, g_topSlots[0].x + dx, g_topSlots[0].y + dy);
    }

    // Slot 16: Fishing bobber / splash
    if (isFishingScene) {
        int bob = ((g_animFrame / 20) & 1) ? 1 : 0;
        if (g_splashTimer > 0) {
            g_splashTimer--;
            dmaCopy(spr_splashPal, &SPRITE_PALETTE[14 * 16], 32);
            oamSet(&oamMain, 16, 206, 134, 1, 14, SpriteSize_16x16, SpriteColorFormat_16Color,
                   g_ambSplashGfx, -1, false, false, false, false, false);
        } else {
            dmaCopy(spr_bobberPal, &SPRITE_PALETTE[14 * 16], 32);
            oamSet(&oamMain, 16, 206, 135 + bob, 1, 14, SpriteSize_16x16, SpriteColorFormat_16Color,
                   g_ambBobberGfx, -1, false, false, false, false, false);
        }
    } else {
        oamClearSprite(&oamMain, 16);
    }

    // Slots 17..20: Sparkle burst on Hatch/Rare or gentle twinkle on Incubator Ready
    if (g_burstTimer > 0 && (isFishingScene || g_incSceneActive)) {
        g_burstTimer--;
        int spread = (36 - g_burstTimer);
        int cx = g_incSceneActive ? 120 : 210;
        int cy = g_incSceneActive ? 76 : 64;
        const int ox[4] = { -1, 1, -1, 1 };
        const int oy[4] = { -1, -1, 1, 1 };
        for (int i = 0; i < 4; i++) {
            oamSet(&oamMain, 17 + i, cx + ox[i] * spread, cy + oy[i] * (spread / 2), 0, 15,
                   SpriteSize_16x16, SpriteColorFormat_16Color, g_ambSparkleGfx,
                   -1, false, false, false, false, false);
        }
    } else if (isIncReady) {
        int step = (g_animFrame / 16) % 4;
        const int sx[4] = { 96, 148, 102, 142 };
        const int sy[4] = { 58, 62, 98, 94 };
        for (int i = 0; i < 4; i++) {
            if (i == step || i == ((step + 2) % 4)) {
                oamSet(&oamMain, 17 + i, sx[i], sy[i], 0, 15,
                       SpriteSize_16x16, SpriteColorFormat_16Color, g_ambSparkleGfx,
                       -1, false, false, false, false, false);
            } else {
                oamClearSprite(&oamMain, 17 + i);
            }
        }
    } else {
        for (int i = 17; i <= 20; i++) {
            oamClearSprite(&oamMain, i);
        }
    }
}

void sprites_flush_oam() {
    oamUpdate(&oamMain);
    oamUpdate(&oamSub);
}

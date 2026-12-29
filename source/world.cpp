#include "world.hpp"
#include "avatar_data.hpp"
#include "plaza_data.hpp"
#include "net.hpp"
#include "sdui.hpp"
#include "sfx.hpp"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const float M2U = 1.35f; // hreniuc.net meters -> DS 3D units
static const int NUM_NPCS = 5;
static const int MAX_REMOTES = 12;
static const int MAX_CHARS = 1 + NUM_NPCS + MAX_REMOTES; // 0=self, 1..5=NPCs, 6..17=remotes

// Miniature 3D avatar scale (total height ~1.62 3D units on DS)
static const float AV_SCALE = 0.74f;
static const float AV_HEAD_CHIBI = 1.18f;

// Platinum-inspired telephoto perspective camera (~56 deg pitch)
static const float CAM_EYE_Y = 27.5f;
static const float CAM_EYE_DZ = 18.6f;
static const float CAM_TGT_Y = 0.45f;
static const float CAM_FOVY_DEG = 16.2f;
static const float CAM_ASPECT = 256.0f / 192.0f;

struct PlazaNpcDef {
    const char* name;
    float x, z;
    u8 color;
    const char* dialogue;
    s16 defaultYaw;
    AvatarConfig avatar;
};

static const PlazaNpcDef PLAZA_NPCS[NUM_NPCS] = {
    {
        "Barnaby",  9.5f, -5.8f, 3, "Barnaby: Tap Bag->Shop!", -3200,
        { 0xf3d5b5, 0x4a3222, 0x2563eb, 0xfacc15,
          AV_HAIR_MALE_POMPADOUR, AV_EYE_HAPPY, AV_MOUTH_GRIN, AV_BROW_SOFT, AV_CHEEK_BLUSH,
          AV_HAT_TOPHAT, AV_GLASS_NONE, AV_BEARD_MUSTACHE, AV_EAR_NONE, 102, 108 }
    },
    {
        "Lyra",    -9.5f,  5.8f, 5, "Lyra: Check Qst dailies!", 5200,
        { 0xffe0bd, 0x7e22ce, 0xa855f7, 0xc084fc,
          AV_HAIR_LONG_FLOW, AV_EYE_SPARKLE, AV_MOUTH_SMILE, AV_BROW_ARCHED, AV_CHEEK_BLUSH,
          AV_HAT_CROWN, AV_GLASS_STAR_SHADES, AV_BEARD_NONE, AV_EAR_STAR_DROPS, 100, 94 }
    },
    {
        "Orin",     9.5f,  5.8f, 6, "Orin: Tap Fish to sell!", -5200,
        { 0xe6be98, 0x2b2420, 0x0f766e, 0x2dd4bf,
          AV_HAIR_MALE_CURTAINS, AV_EYE_CLASSIC, AV_MOUTH_SMIRK, AV_BROW_THICK, AV_CHEEK_NONE,
          AV_HAT_NONE, AV_GLASS_ROUND_GLASSES, AV_BEARD_GOATEE, AV_EAR_GOLD_HOOPS, 105, 102 }
    },
    {
        "Pip",      3.8f,  3.4f, 4, "Pip: D-pad/B run/SELECT", -2200,
        { 0xf7e1c8, 0xd97706, 0x0284c7, 0x38bdf8,
          AV_HAIR_MALE_FLUFFY, AV_EYE_ANIME, AV_MOUTH_CAT, AV_BROW_SOFT, AV_CHEEK_FRECKLES,
          AV_HAT_CAP, AV_GLASS_NONE, AV_BEARD_NONE, AV_EAR_NONE, 92, 94 }
    },
    {
        "Garrick", -9.4f,  2.8f, 3, "Garrick: Forge ready soon", 8192,
        { 0xe2b894, 0x2b2420, 0x451a03, 0xfb923c,
          AV_HAIR_BUZZ_CUT, AV_EYE_DETERMINED, AV_MOUTH_SMIRK, AV_BROW_THICK, AV_CHEEK_NONE,
          AV_HAT_NONE, AV_GLASS_NONE, AV_BEARD_FULL_BEARD, AV_EAR_NONE, 106, 114 }
    },
};

struct PropInstance {
    u8 propId;
    float xm, zm; // hreniuc.net meters
    float y;      // 3D height offset
    float scale;  // multiplier on model scaleF32
};

static const PropInstance PLAZA_PROPS[] = {
    // Central Jubilife Fountain
    { PROP_FOUNTAIN,    0.0f,   0.0f,  0.0f, 0.90f },
    // 4 Sinnoh 3D Buildings
    { PROP_MART,        9.5f,  -7.4f,  0.0f, 1.00f }, // Barnaby's SHOP
    { PROP_PC,        -11.5f,   1.1f,  0.0f, 0.88f }, // Garrick's Workshop
    { PROP_HOUSE_GREEN,-11.6f,  4.9f,  0.0f, 0.88f }, // Lyra's Cottage
    { PROP_HOUSE_BLUE, 11.5f,   4.8f,  0.0f, 0.80f }, // Orin's Cottage
    // 6 Jubilife Streetlights
    { PROP_LAMP,       -2.8f,  -4.6f,  0.0f, 1.65f },
    { PROP_LAMP,        2.8f,  -4.6f,  0.0f, 1.65f },
    { PROP_LAMP,       -2.8f,   4.6f,  0.0f, 1.65f },
    { PROP_LAMP,        2.8f,   4.6f,  0.0f, 1.65f },
    { PROP_LAMP,        6.2f,  -3.6f,  0.0f, 1.65f },
    { PROP_LAMP,       -6.2f,   3.6f,  0.0f, 1.65f },
    // 4 Lake Boulders
    { PROP_ROCK,      -13.2f,  -3.4f,  0.0f, 0.72f },
    { PROP_ROCK,       -7.2f,  -8.1f,  0.0f, 0.65f },
    { PROP_ROCK,       12.8f,  -0.8f,  0.0f, 0.72f },
    { PROP_ROCK,        8.1f,   2.9f,  0.0f, 0.58f },
    // North forest border (gap at x = 0 for Home Portal)
    { PROP_TREE, -14.2f, -9.8f, 0.0f, 1.0f }, { PROP_TREE, -11.4f, -9.8f, 0.0f, 1.0f },
    { PROP_TREE,  -8.6f, -9.8f, 0.0f, 1.0f }, { PROP_TREE,  -5.8f, -9.8f, 0.0f, 1.0f },
    { PROP_TREE,  -3.0f, -9.8f, 0.0f, 1.0f }, { PROP_TREE,   3.0f, -9.8f, 0.0f, 1.0f },
    { PROP_TREE,   5.8f, -9.8f, 0.0f, 1.0f }, { PROP_TREE,   8.6f, -9.8f, 0.0f, 1.0f },
    { PROP_TREE,  11.4f, -9.8f, 0.0f, 1.0f }, { PROP_TREE,  14.2f, -9.8f, 0.0f, 1.0f },
    // North back row
    { PROP_TREE, -12.8f,-11.8f, 0.0f, 1.0f }, { PROP_TREE, -10.0f,-11.8f, 0.0f, 1.0f },
    { PROP_TREE,  -7.2f,-11.8f, 0.0f, 1.0f }, { PROP_TREE,  -4.4f,-11.8f, 0.0f, 1.0f },
    { PROP_TREE,   4.4f,-11.8f, 0.0f, 1.0f }, { PROP_TREE,   7.2f,-11.8f, 0.0f, 1.0f },
    { PROP_TREE,  10.0f,-11.8f, 0.0f, 1.0f }, { PROP_TREE,  12.8f,-11.8f, 0.0f, 1.0f },
    // South forest border
    { PROP_TREE, -14.2f, 10.0f, 0.0f, 1.0f }, { PROP_TREE, -11.4f, 10.0f, 0.0f, 1.0f },
    { PROP_TREE,  -8.6f, 10.0f, 0.0f, 1.0f }, { PROP_TREE,  -5.8f, 10.0f, 0.0f, 1.0f },
    { PROP_TREE,  -3.0f, 10.0f, 0.0f, 1.0f }, { PROP_TREE,   0.0f, 10.0f, 0.0f, 1.0f },
    { PROP_TREE,   3.0f, 10.0f, 0.0f, 1.0f }, { PROP_TREE,   5.8f, 10.0f, 0.0f, 1.0f },
    { PROP_TREE,   8.6f, 10.0f, 0.0f, 1.0f }, { PROP_TREE,  11.4f, 10.0f, 0.0f, 1.0f },
    { PROP_TREE,  14.2f, 10.0f, 0.0f, 1.0f },
    // West forest border
    { PROP_TREE, -14.6f, -6.8f, 0.0f, 1.0f }, { PROP_TREE, -14.6f, -3.6f, 0.0f, 1.0f },
    { PROP_TREE, -14.6f, -0.4f, 0.0f, 1.0f }, { PROP_TREE, -14.6f,  2.8f, 0.0f, 1.0f },
    { PROP_TREE, -14.6f,  6.0f, 0.0f, 1.0f },
    // East forest border
    { PROP_TREE,  14.6f, -6.8f, 0.0f, 1.0f }, { PROP_TREE,  14.6f, -3.6f, 0.0f, 1.0f },
    { PROP_TREE,  14.6f, -0.4f, 0.0f, 1.0f }, { PROP_TREE,  14.6f,  2.8f, 0.0f, 1.0f },
    { PROP_TREE,  14.6f,  6.0f, 0.0f, 1.0f },
};

static const int NUM_PROPS = (int)(sizeof(PLAZA_PROPS) / sizeof(PLAZA_PROPS[0]));

struct RemotePlayer {
    bool active;
    char user[24];
    float x, z;
    float tx, tz;
    s16 yaw;
    s16 targetYaw;
    u16 walkPhase;
    bool moving;
    AvatarConfig avatar;
    bool hasCustomAvatar;
};

static bool g_inited = false;
static bool g_active = false;

// Preloaded GL texture IDs (all uploaded once to VRAM_D / VRAM_E)
static int g_propTexIds[16];
static int g_terTexIds[TEX_TERRAIN_COUNT];
static int g_charFaceTexIds[MAX_CHARS];

static float g_selfX = 0.0f;
static float g_selfZ = 5.2f;
static s16 g_selfYaw = 0;
static s16 g_selfTargetYaw = 0;
static u16 g_selfWalkPhase = 0;
static bool g_selfMoving = false;
static bool g_wasMoving = false;
static int g_selfIdleFrames = 99;
static bool g_selfSpawnedOnce = false;
static int g_moveSendTimer = 0;
static int g_waterTick = 0;
static u16 g_idlePhase = 0;

static AvatarConfig g_selfAvatar = {
    0xf7f7fa, 0x2b2420, 0x15151d, 0xbb86fc,
    AV_HAIR_MALE_FLUFFY, AV_EYE_CLASSIC, AV_MOUTH_SMILE, AV_BROW_SOFT, AV_CHEEK_NONE,
    AV_HAT_NONE, AV_GLASS_NONE, AV_BEARD_NONE, AV_EAR_NONE, 100, 100
};

static s16 g_npcYaw[NUM_NPCS];

static float g_camX = 0.0f;
static float g_camZ = 5.2f * M2U;

static RemotePlayer g_remotes[MAX_REMOTES];

// Precomputed integer/fixed-point ground grid & prop transform caches (zero per-tile floats)
static const int GRID_GX_MIN = -12;
static const int GRID_GX_MAX = 12;
static const int GRID_NX = GRID_GX_MAX - GRID_GX_MIN + 1; // 25
static const int GRID_GZ_MIN = -9;
static const int GRID_GZ_MAX = 9;
static const int GRID_NZ = GRID_GZ_MAX - GRID_GZ_MIN + 1; // 19

static u8  g_groundSurf[GRID_NZ][GRID_NX];
static v16 g_gridVx[GRID_NX + 1]; // world X / 8 in v16 (1.3.12)
static v16 g_gridVz[GRID_NZ + 1]; // world Z / 8 in v16 (1.3.12)
static s32 g_gridCxF32[GRID_NX];  // cell center X in f32 (20.12)
static s32 g_gridCzF32[GRID_NZ];  // cell center Z in f32 (20.12)

struct CachedProp {
    u8 propId;
    s32 x3f, y3f, yShadow3f, z3f, sf;
};
static CachedProp g_cachedProps[NUM_PROPS];

static s32 g_pierXF32 = 0;
static s32 g_pierZF32 = 0;
static s32 g_pierFrontZF32 = 0;

// Camera basis cache for floating nametag projection
static float g_camFwdY = 0.0f, g_camFwdZ = -1.0f;
static float g_camUpY = 1.0f, g_camUpZ = 0.0f;
static float g_tanHalfFovY = 0.14232f;

// -----------------------------------------------------------------------------
// Color & Utility Helpers
// -----------------------------------------------------------------------------

static inline u16 rgb24_to_rgb15(u32 rgb) {
    u32 r = (rgb >> 16) & 0xFFu;
    u32 g = (rgb >> 8) & 0xFFu;
    u32 b = rgb & 0xFFu;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static inline u16 rgb_blend_rgb15(u32 cA, u32 cB, int pctB) {
    int pA = 100 - pctB;
    int r = (int)(((cA >> 16) & 0xFFu) * pA + ((cB >> 16) & 0xFFu) * pctB) / 100;
    int g = (int)(((cA >> 8) & 0xFFu) * pA + ((cB >> 8) & 0xFFu) * pctB) / 100;
    int b = (int)((cA & 0xFFu) * pA + (cB & 0xFFu) * pctB) / 100;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static inline u16 rgb_scale_rgb15(u32 rgb, int pct) {
    int r = (int)(((rgb >> 16) & 0xFFu) * pct) / 100;
    int g = (int)(((rgb >> 8) & 0xFFu) * pct) / 100;
    int b = (int)((rgb & 0xFFu) * pct) / 100;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static inline u16 hair_band_rgb15(u32 hairRgb) {
    int r = (int)((hairRgb >> 16) & 0xFFu) + 55;
    int g = (int)((hairRgb >> 8) & 0xFFu) + 45;
    int b = (int)(hairRgb & 0xFFu) + 65;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

static u32 hash_username(const char* s) {
    u32 h = 2166136261u;
    if (!s) return h;
    for (const char* p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

static AvatarConfig make_fallback_avatar(const char* user, u32 accentRgb) {
    static const u32 SKINS[5] = { 0xf7e1c8, 0xffe0bd, 0xe6be98, 0xf3d5b5, 0xc68642 };
    static const u32 HAIRS[6] = { 0x2b2420, 0x4a3222, 0xd97706, 0x7e22ce, 0x1e3a8a, 0xb91c1c };
    static const u8 HSTYLES[8] = {
        AV_HAIR_MALE_CURTAINS, AV_HAIR_MALE_FLUFFY, AV_HAIR_MALE_SPIKY, AV_HAIR_BOB_CUT,
        AV_HAIR_LONG_FLOW, AV_HAIR_FEMALE_PONYTAIL, AV_HAIR_MALE_POMPADOUR, AV_HAIR_FEMALE_BUNS
    };
    u32 h = hash_username(user);
    AvatarConfig c;
    c.skinRgb = SKINS[h % 5];
    c.hairRgb = HAIRS[(h >> 3) % 6];
    c.eyeRgb = 0x15151d;
    c.accentRgb = accentRgb ? (accentRgb & 0xFFFFFFu) : 0xbb86fcu;
    c.hairStyle = HSTYLES[(h >> 6) & 7];
    c.eyeStyle = (u8)(((h >> 9) % 4) == 0 ? AV_EYE_ANIME : ((h >> 9) % 4 == 1 ? AV_EYE_SPARKLE : AV_EYE_CLASSIC));
    c.mouthStyle = (u8)((h >> 11) % 3);
    c.browStyle = AV_BROW_SOFT;
    c.cheekStyle = (u8)(((h >> 13) & 1) ? AV_CHEEK_BLUSH : AV_CHEEK_NONE);
    c.hatStyle = AV_HAT_NONE;
    c.glassesStyle = AV_GLASS_NONE;
    c.beardStyle = AV_BEARD_NONE;
    c.earringStyle = AV_EAR_NONE;
    c.bodyHeight100 = 100;
    c.bodyWidth100 = 100;
    return c;
}

// -----------------------------------------------------------------------------
// Dynamic 32x32 4bpp 3D Face Texture Painter (all 13 eyes, 8 mouths, 6 brows, 4 cheeks)
// -----------------------------------------------------------------------------

static inline void fpx(u8 pix[32][32], int x, int y, u8 col) {
    if (x >= 4 && x <= 27 && y >= 4 && y <= 27) pix[y][x] = col;
}

static void frect(u8 pix[32][32], int x0, int y0, int x1, int y1, u8 col) {
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            fpx(pix, x, y, col);
        }
    }
}

static void rebuild_face_texture(int slot, const AvatarConfig& cfg) {
    if (!g_inited || slot < 0 || slot >= MAX_CHARS) return;

    u16 pal[16];
    pal[0]  = rgb24_to_rgb15(cfg.skinRgb);
    pal[1]  = pal[0];                                    // Skin (also sampled at UV 1.5,1.5 for body/hands/back of head)
    pal[2]  = rgb_scale_rgb15(cfg.skinRgb, 62);          // Freckles / deep skin shadow
    pal[3]  = rgb24_to_rgb15(cfg.eyeRgb);                // Iris / eye color
    pal[4]  = rgb24_to_rgb15(0x15151du);                 // Ink
    pal[5]  = rgb24_to_rgb15(0xffffffu);                 // White highlight / teeth / sclera
    pal[6]  = rgb24_to_rgb15(0xff7a9cu);                 // Pink tongue / inner mouth
    pal[7]  = rgb_scale_rgb15(cfg.hairRgb, 75);          // Brows
    pal[8]  = rgb_blend_rgb15(cfg.skinRgb, 0xff6f91u, 45); // Blush
    pal[9]  = rgb24_to_rgb15(0xff4d94u);                 // Heart eyes / face paint A
    pal[10] = rgb24_to_rgb15(0x03dac6u);                 // Face paint B
    pal[11] = rgb_blend_rgb15(cfg.eyeRgb, 0xffffffu, 35); // Brightened iris highlight
    pal[12] = rgb24_to_rgb15(0x2a0f18u);                 // Open mouth dark cavity
    pal[13] = rgb24_to_rgb15(0x2a2a38u);                 // Dark glasses frame / shades
    pal[14] = rgb_blend_rgb15(cfg.skinRgb, 0xcfe8ffu, 28); // Glasses lens tint
    pal[15] = pal[0];

    u8 pix[32][32];
    memset(pix, 1, sizeof(pix)); // Keep outer border strictly pal[1] skin

    // 1. Cheeks
    if (cfg.cheekStyle == AV_CHEEK_BLUSH) {
        frect(pix, 6, 18, 9, 19, 8);
        frect(pix, 22, 18, 25, 19, 8);
    } else if (cfg.cheekStyle == AV_CHEEK_FRECKLES) {
        fpx(pix, 7, 18, 2); fpx(pix, 9, 19, 2); fpx(pix, 8, 20, 2);
        fpx(pix, 24, 18, 2); fpx(pix, 22, 19, 2); fpx(pix, 23, 20, 2);
    } else if (cfg.cheekStyle == AV_CHEEK_FACE_PAINT) {
        frect(pix, 6, 18, 9, 18, 9);
        frect(pix, 6, 19, 9, 19, 10);
        frect(pix, 22, 18, 25, 18, 9);
        frect(pix, 22, 19, 25, 19, 10);
    }

    // 2. Eyebrows
    if (cfg.browStyle == AV_BROW_SOFT) {
        frect(pix, 8, 10, 12, 10, 7);
        frect(pix, 19, 10, 23, 10, 7);
    } else if (cfg.browStyle == AV_BROW_THICK) {
        frect(pix, 8, 9, 12, 10, 7);
        frect(pix, 19, 9, 23, 10, 7);
    } else if (cfg.browStyle == AV_BROW_ARCHED) {
        fpx(pix, 8, 11, 7); frect(pix, 9, 10, 11, 10, 7); fpx(pix, 12, 11, 7);
        fpx(pix, 19, 11, 7); frect(pix, 20, 10, 22, 10, 7); fpx(pix, 23, 11, 7);
    } else if (cfg.browStyle == AV_BROW_ANGRY) {
        fpx(pix, 8, 9, 7); fpx(pix, 9, 9, 7); fpx(pix, 10, 10, 7); fpx(pix, 11, 10, 7); fpx(pix, 12, 11, 7);
        fpx(pix, 19, 11, 7); fpx(pix, 20, 10, 7); fpx(pix, 21, 10, 7); fpx(pix, 22, 9, 7); fpx(pix, 23, 9, 7);
    } else if (cfg.browStyle == AV_BROW_WORRIED) {
        fpx(pix, 8, 11, 7); fpx(pix, 9, 11, 7); fpx(pix, 10, 10, 7); fpx(pix, 11, 10, 7); fpx(pix, 12, 9, 7);
        fpx(pix, 19, 9, 7); fpx(pix, 20, 10, 7); fpx(pix, 21, 10, 7); fpx(pix, 22, 11, 7); fpx(pix, 23, 11, 7);
    }

    // 3. Eyes (centers at x=10 and x=21, y=14..15)
    auto drawHappyArc = [&](int cx) {
        fpx(pix, cx - 2, 15, 4); fpx(pix, cx - 1, 14, 4); fpx(pix, cx, 13, 4);
        fpx(pix, cx + 1, 14, 4); fpx(pix, cx + 2, 15, 4);
        fpx(pix, cx - 1, 13, 4); fpx(pix, cx + 1, 13, 4);
    };
    auto drawClassicEye = [&](int cx) {
        frect(pix, cx - 1, 13, cx + 1, 16, 3);
        fpx(pix, cx, 14, 4);
        fpx(pix, cx - 1, 13, 5);
    };

    switch (cfg.eyeStyle) {
        case AV_EYE_CLASSIC:
            drawClassicEye(10);
            drawClassicEye(21);
            break;
        case AV_EYE_SPARKLE:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 1, 12, cx + 1, 16, 3);
                frect(pix, cx - 2, 13, cx + 2, 15, 3);
                frect(pix, cx - 1, 14, cx + 1, 15, 4);
                fpx(pix, cx - 1, 13, 5); fpx(pix, cx, 13, 5);
                fpx(pix, cx + 1, 15, 5);
            }
            break;
        case AV_EYE_HAPPY:
            drawHappyArc(10);
            drawHappyArc(21);
            break;
        case AV_EYE_SLEEPY:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 2, 14, cx + 2, 14, 4);
                frect(pix, cx - 1, 15, cx + 1, 16, 3);
            }
            break;
        case AV_EYE_WINK:
            drawClassicEye(10);
            drawHappyArc(21);
            break;
        case AV_EYE_COOL:
            frect(pix, 7, 13, 13, 16, 13);
            frect(pix, 18, 13, 24, 16, 13);
            frect(pix, 14, 13, 17, 14, 4);
            fpx(pix, 8, 14, 5); fpx(pix, 9, 13, 5);
            fpx(pix, 19, 14, 5); fpx(pix, 20, 13, 5);
            break;
        case AV_EYE_ROUND:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 2, 12, cx + 2, 16, 5);
                frect(pix, cx - 1, 13, cx + 1, 16, 3);
                fpx(pix, cx, 14, 4);
                fpx(pix, cx - 1, 13, 5);
            }
            break;
        case AV_EYE_ANIME:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 2, 12, cx + 2, 12, 4);
                frect(pix, cx - 2, 13, cx + 2, 16, 3);
                frect(pix, cx - 1, 14, cx + 1, 15, 4);
                frect(pix, cx - 1, 16, cx + 1, 16, 11);
                fpx(pix, cx - 1, 13, 5); fpx(pix, cx + 1, 16, 5);
            }
            fpx(pix, 7, 11, 4);
            fpx(pix, 24, 11, 4);
            break;
        case AV_EYE_LASHES:
            drawClassicEye(10);
            drawClassicEye(21);
            fpx(pix, 7, 12, 4); fpx(pix, 8, 12, 4); fpx(pix, 7, 13, 4);
            fpx(pix, 23, 12, 4); fpx(pix, 24, 12, 4); fpx(pix, 24, 13, 4);
            break;
        case AV_EYE_HEARTS: {
            u8 hcol = (cfg.eyeRgb == 0x15151du) ? 9 : 3;
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                fpx(pix, cx - 1, 13, hcol); fpx(pix, cx + 1, 13, hcol);
                frect(pix, cx - 2, 14, cx + 2, 14, hcol);
                frect(pix, cx - 1, 15, cx + 1, 15, hcol);
                fpx(pix, cx, 16, hcol);
                fpx(pix, cx - 1, 13, 5);
            }
            break;
        }
        case AV_EYE_DETERMINED:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 1, 14, cx + 1, 16, 3);
                fpx(pix, cx, 15, 4);
                fpx(pix, cx - 1, 14, 5);
            }
            frect(pix, 8, 12, 10, 12, 4); frect(pix, 10, 13, 12, 13, 4);
            frect(pix, 19, 13, 21, 13, 4); frect(pix, 21, 12, 23, 12, 4);
            break;
        case AV_EYE_GLASSES:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                frect(pix, cx - 3, 12, cx + 3, 12, 13);
                frect(pix, cx - 3, 17, cx + 3, 17, 13);
                frect(pix, cx - 3, 13, cx - 3, 16, 13);
                frect(pix, cx + 3, 13, cx + 3, 16, 13);
                frect(pix, cx - 2, 13, cx + 2, 16, 14);
                frect(pix, cx - 1, 14, cx + 1, 15, 3);
            }
            frect(pix, 14, 14, 17, 14, 13);
            break;
        case AV_EYE_KO:
            for (int c = 0; c < 2; c++) {
                int cx = c ? 21 : 10;
                fpx(pix, cx - 2, 12, 4); fpx(pix, cx - 1, 13, 4); fpx(pix, cx, 14, 4);
                fpx(pix, cx + 1, 15, 4); fpx(pix, cx + 2, 16, 4);
                fpx(pix, cx + 2, 12, 4); fpx(pix, cx + 1, 13, 4);
                fpx(pix, cx - 1, 15, 4); fpx(pix, cx - 2, 16, 4);
            }
            break;
    }

    // 4. Mouth (centered around x=15..16, y=20..22)
    switch (cfg.mouthStyle) {
        case AV_MOUTH_SMILE:
            fpx(pix, 13, 20, 4); fpx(pix, 18, 20, 4);
            frect(pix, 14, 21, 17, 21, 4);
            break;
        case AV_MOUTH_GRIN:
            frect(pix, 12, 19, 19, 20, 5);
            frect(pix, 13, 21, 18, 22, 12);
            frect(pix, 14, 22, 17, 22, 6);
            break;
        case AV_MOUTH_SMIRK:
            frect(pix, 14, 21, 17, 21, 4);
            fpx(pix, 18, 20, 4); fpx(pix, 19, 19, 4);
            break;
        case AV_MOUTH_CAT:
            fpx(pix, 12, 20, 4); fpx(pix, 13, 21, 4); fpx(pix, 14, 21, 4);
            fpx(pix, 15, 20, 4); fpx(pix, 16, 20, 4);
            fpx(pix, 17, 21, 4); fpx(pix, 18, 21, 4); fpx(pix, 19, 20, 4);
            break;
        case AV_MOUTH_TONGUE:
            fpx(pix, 13, 20, 4); fpx(pix, 18, 20, 4);
            frect(pix, 14, 21, 17, 21, 4);
            frect(pix, 15, 22, 17, 23, 6);
            break;
        case AV_MOUTH_FANGS:
            fpx(pix, 13, 20, 4); fpx(pix, 18, 20, 4);
            frect(pix, 14, 21, 17, 21, 4);
            fpx(pix, 14, 22, 5); fpx(pix, 17, 22, 5);
            break;
        case AV_MOUTH_FLAT:
            frect(pix, 13, 21, 18, 21, 4);
            break;
        case AV_MOUTH_TINY_O:
            frect(pix, 15, 20, 16, 22, 4);
            frect(pix, 15, 21, 16, 21, 12);
            break;
    }

    u8 raw[512];
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x += 2) {
            raw[y * 16 + (x >> 1)] = (u8)((pix[y][x] & 0xF) | ((pix[y][x + 1] & 0xF) << 4));
        }
    }

    glBindTexture(0, g_charFaceTexIds[slot]);
    glTexImage2D(0, 0, GL_RGB16, TEXTURE_SIZE_32, TEXTURE_SIZE_32, 0, TEXGEN_OFF, raw);
    glColorTableEXT(0, 0, 16, 0, 0, pal);
}

// -----------------------------------------------------------------------------
// Terrain & Collision Helpers
// -----------------------------------------------------------------------------

static GL_TEXTURE_TYPE_ENUM nitro_fmt_to_gl(u8 fmt) {
    switch (fmt) {
        case 1:  return GL_RGB32_A3;
        case 2:  return GL_RGB4;
        case 3:  return GL_RGB16;
        case 4:  return GL_RGB256;
        case 6:  return GL_RGB8_A5;
        case 7:  return GL_RGBA;
        default: return GL_RGB16;
    }
}

static int size_to_gl_enum(u16 px) {
    switch (px) {
        case 8:   return TEXTURE_SIZE_8;
        case 16:  return TEXTURE_SIZE_16;
        case 32:  return TEXTURE_SIZE_32;
        case 64:  return TEXTURE_SIZE_64;
        case 128: return TEXTURE_SIZE_128;
        case 256: return TEXTURE_SIZE_256;
        default:  return TEXTURE_SIZE_32;
    }
}

static int wrap_bits_to_gl(u8 wb) {
    int p = 0;
    if (wb & 1) p |= GL_TEXTURE_WRAP_S;
    if (wb & 2) p |= GL_TEXTURE_WRAP_T;
    if (wb & 4) p |= GL_TEXTURE_FLIP_S;
    if (wb & 8) p |= GL_TEXTURE_FLIP_T;
    return p;
}

static bool is_on_pier(float x, float z) {
    return x >= -10.4f && x <= -6.7f && z >= -5.8f && z <= -4.2f;
}

static float ground_y_at(float x, float z) {
    return is_on_pier(x, z) ? 0.19f : 0.01f;
}

static bool can_stand_at(float x, float z) {
    if (x < -12.4f || x > 12.4f || z < -8.2f || z > 8.4f) return false;
    if (hypotf(x, z) < 2.15f) return false;
    if (!is_on_pier(x, z)) {
        float dlx = (x - (-10.4f)) / 2.85f;
        float dlz = (z - (-6.0f)) / 2.28f;
        if (dlx * dlx + dlz * dlz < 1.0f) return false;
    }
    float dcx = (x - 10.6f) / 2.15f;
    float dcz = (z - 1.5f) / 2.00f;
    if (dcx * dcx + dcz * dcz < 1.0f) return false;
    if (x > 7.7f && x < 11.4f && z > -8.5f && z < -6.3f) return false;   // Barnaby's Shop
    if (x > -13.2f && x < -9.8f && z > -0.1f && z < 2.3f) return false;  // Garrick's Workshop
    if (x > -13.0f && x < -10.2f && z > 3.9f && z < 5.9f) return false;  // Lyra's Cottage
    if (x > 9.9f && x < 13.1f && z > 3.6f && z < 6.0f) return false;     // Orin's Cottage
    return true;
}

static s16 yaw_from_vec(float dx, float dz) {
    return (s16)(atan2f(dx, dz) * (16384.0f / 3.14159265f));
}

static inline s16 step_angle_15(s16 cur, s16 target, int shift) {
    int d = (target - cur) & 0x7FFF;
    if (d >= 16384) d -= 32768;
    int step = d >> shift;
    if (step == 0 && d != 0) step = (d > 0) ? 1 : -1;
    return (s16)((cur + step) & 0x7FFF);
}

static void send_self_move(bool isFinal) {
    int x100 = (int)lroundf(g_selfX * 100.0f);
    int z100 = (int)lroundf(g_selfZ * 100.0f);
    net_send_line("WMOVE|%d|%d|%d", x100, z100, isFinal ? 1 : 0);
}

static void update_camera_basis() {
    float fy = CAM_TGT_Y - CAM_EYE_Y;
    float fz = -CAM_EYE_DZ;
    float fl = hypotf(fy, fz);
    g_camFwdY = fy / fl;
    g_camFwdZ = fz / fl;
    g_camUpY = -g_camFwdZ;
    g_camUpZ = g_camFwdY;
    g_tanHalfFovY = tanf(CAM_FOVY_DEG * 0.5f * 3.14159265f / 180.0f);
}

static bool project_to_screen(float x3d, float y3d, float z3d, int& sx, int& sy) {
    float dx = x3d - g_camX;
    float dy = y3d - CAM_EYE_Y;
    float dz = z3d - (g_camZ + CAM_EYE_DZ);
    float depth = dy * g_camFwdY + dz * g_camFwdZ;
    if (depth < 2.0f || depth > 95.0f) return false;
    float vy = dy * g_camUpY + dz * g_camUpZ;
    float ndcX = dx / (depth * g_tanHalfFovY * CAM_ASPECT);
    float ndcY = vy / (depth * g_tanHalfFovY);
    sx = (int)((ndcX * 0.5f + 0.5f) * 256.0f);
    sy = (int)((0.5f - ndcY * 0.5f) * 192.0f);
    return sx >= -16 && sx <= 272 && sy >= 0 && sy <= 192;
}

static void con_put_tag_char(PrintConsole* con, int x, int y, char c, u8 pal) {
    if (!con || !con->fontBgMap || x < 0 || x >= 32 || y < 1 || y > 20) return;
    unsigned char uc = (unsigned char)c;
    if (uc < 32 || uc > 126) uc = ' ';
    u16 tile = (u16)(uc + con->fontCharOffset - con->font.asciiOffset);
    volatile u16* map = con->fontBgMap;
    map[y * 32 + x] = (u16)(((pal & 0xF) << 12) | (tile & 0x3FF));
}

static void clear_top_playfield_text(PrintConsole* con) {
    if (!con || !con->fontBgMap) return;
    u16 blank = (u16)((15 << 12) | ((' ' + con->fontCharOffset - con->font.asciiOffset) & 0x3FF));
    volatile u16* map = con->fontBgMap;
    for (int y = 1; y <= 20; y++) {
        for (int x = 0; x < 32; x++) {
            map[y * 32 + x] = blank;
        }
    }
}

static void draw_nametag(PrintConsole* con, int sx, int sy, const char* text, u8 ansiColor) {
    if (!con || !text || !text[0]) return;
    int row = (sy - 6) / 8;
    if (row < 1 || row > 20) return;
    int len = (int)strlen(text);
    if (len > 12) len = 12;
    int startX = (sx / 8) - (len / 2);
    if (startX < 0) startX = 0;
    if (startX + len > 32) startX = 32 - len;
    u8 pal = (ansiColor == 7) ? 15 : ansiColor;
    for (int i = 0; i < len; i++) {
        con_put_tag_char(con, startX + i, row, text[i], pal);
    }
}

static void upload_all_3d_textures() {
    // 1. Unique prop textures (mapped to their matching palette from PLAZA_DRAWS)
    int numPropTex = (int)(sizeof(PLAZA_PROP_TEXS) / sizeof(PLAZA_PROP_TEXS[0]));
    int numDraws = (int)(sizeof(PLAZA_DRAWS) / sizeof(PLAZA_DRAWS[0]));
    int texToPal[16];
    u8 texToWrap[16];
    for (int i = 0; i < numPropTex; i++) { texToPal[i] = 0; texToWrap[i] = 3; }
    for (int i = 0; i < numDraws; i++) {
        u16 tid = PLAZA_DRAWS[i].texId;
        if (tid < 16) {
            texToPal[tid] = PLAZA_DRAWS[i].palId;
            texToWrap[tid] = PLAZA_DRAWS[i].wrapBits;
        }
    }
    glGenTextures(numPropTex, g_propTexIds);
    for (int i = 0; i < numPropTex; i++) {
        const PlazaTexDef& td = PLAZA_PROP_TEXS[i];
        const PlazaPalDef& pd = PLAZA_PROP_PALS[texToPal[i]];
        int param = TEXGEN_OFF | wrap_bits_to_gl(texToWrap[i]);
        if (td.c0) param |= GL_TEXTURE_COLOR0_TRANSPARENT;
        glBindTexture(0, g_propTexIds[i]);
        glTexImage2D(0, 0, nitro_fmt_to_gl(td.fmt), size_to_gl_enum(td.w), size_to_gl_enum(td.h), 0, param,
                     PLAZA_PROP_TEX_BLOB + td.offset);
        glColorTableEXT(0, 0, pd.count, 0, 0, PLAZA_PROP_PAL_BLOB + pd.offset);
    }

    // 2. Terrain textures
    glGenTextures(TEX_TERRAIN_COUNT, g_terTexIds);
    for (int i = 0; i < TEX_TERRAIN_COUNT; i++) {
        const PlazaTerrainDef& t = PLAZA_TERRAINS[i];
        int param = TEXGEN_OFF | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T;
        if (t.c0) param |= GL_TEXTURE_COLOR0_TRANSPARENT;
        glBindTexture(0, g_terTexIds[i]);
        glTexImage2D(0, 0, nitro_fmt_to_gl(t.fmt), size_to_gl_enum(t.w), size_to_gl_enum(t.h), 0, param,
                     PLAZA_TER_TEX_BLOB + t.texOffset);
        glColorTableEXT(0, 0, t.palCount, 0, 0, PLAZA_TER_PAL_BLOB + t.palOffset);
    }

    // 3. Allocate 18 dynamic 32x32 4bpp face textures (9,216 B in VRAM_D)
    glGenTextures(MAX_CHARS, g_charFaceTexIds);
}

static int classify_ground_cell(int gx, int gz, float xm, float zm) {
    float dlx = (xm + 10.4f) / 2.95f;
    float dlz = (zm + 6.0f) / 2.35f;
    if (dlx * dlx + dlz * dlz < 1.0f) return TEX_WATER;
    float dcx = (xm - 10.6f) / 2.25f;
    float dcz = (zm - 1.5f) / 2.10f;
    if (dcx * dcx + dcz * dcz < 1.0f) return TEX_WATER;

    if (fabsf(xm) <= 3.1f && fabsf(zm) <= 2.8f) return TEX_FLAGSTONE;
    if (fabsf(xm) <= 3.8f && fabsf(zm) <= 3.5f) return TEX_CURB;

    if (fabsf(xm) <= 1.25f && fabsf(zm) <= 8.8f) return TEX_BRICK;
    if (fabsf(zm - 2.2f) <= 1.05f && xm >= -10.0f && xm <= 8.5f) return TEX_BRICK;
    if (xm >= 2.4f && xm <= 10.4f && fabsf(zm - (-0.60f * xm + 0.2f)) <= 1.2f) return TEX_BRICK;
    if (xm <= -2.4f && xm >= -8.8f && fabsf(zm - (0.55f * xm - 0.3f)) <= 1.15f) return TEX_BRICK;
    if (fabsf(zm - 5.8f) <= 1.05f && fabsf(xm) >= 1.2f && fabsf(xm) <= 10.2f) return TEX_BRICK;

    if ((((gx * 7 + gz * 13) & 15) == 3) && fabsf(xm) < 11.5f && fabsf(zm) < 7.8f) return TEX_FLOWER;
    return TEX_GRASS;
}

static void init_scene_caches() {
    for (int ix = 0; ix <= GRID_NX; ix++) {
        float x = (GRID_GX_MIN + ix - 0.5f) * 1.8f;
        g_gridVx[ix] = floattov16(x / 8.0f);
    }
    for (int iz = 0; iz <= GRID_NZ; iz++) {
        float z = (GRID_GZ_MIN + iz - 0.5f) * 1.8f;
        g_gridVz[iz] = floattov16(z / 8.0f);
    }
    for (int iz = 0; iz < GRID_NZ; iz++) {
        int gz = GRID_GZ_MIN + iz;
        float cz = gz * 1.8f;
        g_gridCzF32[iz] = floattof32(cz);
        float zm = cz / M2U;
        for (int ix = 0; ix < GRID_NX; ix++) {
            int gx = GRID_GX_MIN + ix;
            float cx = gx * 1.8f;
            if (iz == 0) g_gridCxF32[ix] = floattof32(cx);
            g_groundSurf[iz][ix] = (u8)classify_ground_cell(gx, gz, cx / M2U, zm);
        }
    }
    for (int i = 0; i < NUM_PROPS; i++) {
        const PropInstance& inst = PLAZA_PROPS[i];
        CachedProp& cp = g_cachedProps[i];
        cp.propId = inst.propId;
        cp.x3f = floattof32(inst.xm * M2U);
        cp.y3f = floattof32(inst.y);
        cp.yShadow3f = floattof32(inst.y + 0.06f);
        cp.z3f = floattof32(inst.zm * M2U);
        cp.sf = (s32)((s64)PLAZA_MODELS[inst.propId].scaleF32 * floattof32(inst.scale) >> 12);
    }
    g_pierXF32 = floattof32(-8.55f * M2U);
    g_pierZF32 = floattof32(-5.0f * M2U);
    g_pierFrontZF32 = floattof32(-5.0f * M2U + 1.15f);
}

void world_init() {
    if (g_inited) return;
    vramSetBankD(VRAM_D_TEXTURE); // VRAM_D_TEXTURE_SLOT3 (matches libnds glTexImage2D 0x06860000 -> Slot 3)
    vramSetBankE(VRAM_E_TEX_PALETTE);

    glInit();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ANTIALIAS);
    glEnable(GL_BLEND);

    glClearColor(10, 19, 9, 31);
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);

    glLight(0, RGB15(30, 30, 28), floattov10(-0.35f), floattov10(-0.82f), floattov10(-0.45f));
    glLight(1, RGB15(15, 16, 19), floattov10(0.30f),  floattov10(-0.60f), floattov10(0.74f));
    glLight(2, RGB15(29, 26, 18), floattov10(0.0f),   floattov10(-0.50f), floattov10(-0.86f));
    glLight(3, RGB15(29, 26, 18), floattov10(0.0f),   floattov10(-0.50f), floattov10(-0.86f));

    upload_all_3d_textures();
    update_camera_basis();
    init_scene_caches();

    memset(g_remotes, 0, sizeof(g_remotes));
    g_camX = g_selfX * M2U;
    g_camZ = g_selfZ * M2U;
    g_inited = true;

    // Upload initial face textures for self + all 5 Plaza NPCs + blank fallback remotes
    rebuild_face_texture(0, g_selfAvatar);
    for (int i = 0; i < NUM_NPCS; i++) {
        g_npcYaw[i] = PLAZA_NPCS[i].defaultYaw;
        rebuild_face_texture(1 + i, PLAZA_NPCS[i].avatar);
    }
    AvatarConfig blank = g_selfAvatar;
    for (int i = 0; i < MAX_REMOTES; i++) {
        rebuild_face_texture(1 + NUM_NPCS + i, blank);
    }

    REG_DISPCNT &= ~DISPLAY_BG0_ACTIVE;
}

void world_enter(int bg2Id) {
    (void)bg2Id;
    if (!g_inited) world_init();
    g_active = true;
    REG_BG0CNT = (REG_BG0CNT & ~3) | BG_PRIORITY_2;
    REG_DISPCNT |= DISPLAY_BG0_ACTIVE;
}

void world_exit() {
    if (!g_active) return;
    g_active = false;
    REG_DISPCNT &= ~DISPLAY_BG0_ACTIVE;
}

bool world_is_active() {
    return g_active;
}

void world_clear_players() {
    for (int i = 0; i < MAX_REMOTES; i++) {
        g_remotes[i].active = false;
        g_remotes[i].user[0] = '\0';
        g_remotes[i].hasCustomAvatar = false;
    }
}

void world_set_self(int x100, int z100) {
    if (g_selfSpawnedOnce && g_selfIdleFrames < 20) return;
    float nx = x100 / 100.0f;
    float nz = z100 / 100.0f;
    if (can_stand_at(nx, nz)) {
        g_selfX = nx;
        g_selfZ = nz;
        if (!g_selfSpawnedOnce) {
            g_camX = g_selfX * M2U;
            g_camZ = g_selfZ * M2U;
        }
        g_selfSpawnedOnce = true;
    }
}

static int find_remote(const char* user) {
    if (!user || !user[0]) return -1;
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (g_remotes[i].active && strcasecmp(g_remotes[i].user, user) == 0) {
            return i;
        }
    }
    return -1;
}

void world_upsert_player(const char* user, int x100, int z100, u32 rgb24) {
    if (!user || !user[0]) return;
    int idx = find_remote(user);
    if (idx < 0) {
        for (int i = 0; i < MAX_REMOTES; i++) {
            if (!g_remotes[i].active) { idx = i; break; }
        }
        if (idx < 0) return;
        RemotePlayer& rp = g_remotes[idx];
        memset(&rp, 0, sizeof(RemotePlayer));
        rp.active = true;
        strncpy(rp.user, user, sizeof(rp.user) - 1);
        rp.x = rp.tx = x100 / 100.0f;
        rp.z = rp.tz = z100 / 100.0f;
        rp.yaw = rp.targetYaw = 0;
        rp.avatar = make_fallback_avatar(user, rgb24);
        rp.hasCustomAvatar = false;
        rebuild_face_texture(1 + NUM_NPCS + idx, rp.avatar);
    } else {
        RemotePlayer& rp = g_remotes[idx];
        rp.tx = x100 / 100.0f;
        rp.tz = z100 / 100.0f;
        if (rgb24) rp.avatar.accentRgb = rgb24 & 0xFFFFFFu;
    }
}

void world_move_player(const char* user, int x100, int z100) {
    int idx = find_remote(user);
    if (idx < 0) {
        world_upsert_player(user, x100, z100, 0xbb86fc);
        return;
    }
    g_remotes[idx].tx = x100 / 100.0f;
    g_remotes[idx].tz = z100 / 100.0f;
}

void world_remove_player(const char* user) {
    int idx = find_remote(user);
    if (idx >= 0) {
        g_remotes[idx].active = false;
        g_remotes[idx].user[0] = '\0';
        g_remotes[idx].hasCustomAvatar = false;
    }
}

void world_set_avatar(const char* targetUser, const AvatarConfig& cfg) {
    if (!targetUser || !targetUser[0]) return;
    if (strcmp(targetUser, "*self*") == 0) {
        g_selfAvatar = cfg;
        rebuild_face_texture(0, g_selfAvatar);
        return;
    }
    int idx = find_remote(targetUser);
    if (idx >= 0) {
        g_remotes[idx].avatar = cfg;
        g_remotes[idx].hasCustomAvatar = true;
        rebuild_face_texture(1 + NUM_NPCS + idx, g_remotes[idx].avatar);
    }
}

static void interact_nearest() {
    float bestDist = 2.8f;
    const char* msg = NULL;
    u8 col = 6;

    for (int i = 0; i < NUM_NPCS; i++) {
        float dist = hypotf(g_selfX - PLAZA_NPCS[i].x, g_selfZ - PLAZA_NPCS[i].z);
        if (dist < bestDist) {
            bestDist = dist;
            msg = PLAZA_NPCS[i].dialogue;
            col = PLAZA_NPCS[i].color;
        }
    }
    if (!msg) {
        if (hypotf(g_selfX, g_selfZ + 8.1f) < 2.6f) { msg = "North Gate: Room Portal"; col = 5; }
        else if (is_on_pier(g_selfX, g_selfZ)) { msg = "NW Pier: Tap Fish to cast"; col = 6; }
        else if (hypotf(g_selfX, g_selfZ) < 3.0f) { msg = "Hreniuc Plaza Fountain"; col = 4; }
    }
    if (msg) {
        sfx_play("CLICK");
        sdui_set_status_line(msg, col);
    }
}

void world_update(u32 keysDownMask, u32 keysHeldMask, int bg2Id, PrintConsole* topCon) {
    (void)bg2Id;
    if (!g_active) return;

    float speed = (keysHeldMask & KEY_B) ? 0.125f : 0.075f;
    float dx = 0.0f, dz = 0.0f;
    if (keysHeldMask & KEY_LEFT)  dx -= speed;
    if (keysHeldMask & KEY_RIGHT) dx += speed;
    if (keysHeldMask & KEY_UP)    dz -= speed;
    if (keysHeldMask & KEY_DOWN)  dz += speed;

    if (dx != 0.0f && dz != 0.0f) {
        dx *= 0.7071f;
        dz *= 0.7071f;
    }

    g_selfMoving = (dx != 0.0f || dz != 0.0f);
    if (g_selfMoving) {
        g_selfIdleFrames = 0;
        g_selfTargetYaw = yaw_from_vec(dx, dz);
        if (can_stand_at(g_selfX + dx, g_selfZ)) g_selfX += dx;
        if (can_stand_at(g_selfX, g_selfZ + dz)) g_selfZ += dz;

        g_selfWalkPhase = (u16)(g_selfWalkPhase + ((keysHeldMask & KEY_B) ? 1450 : 1050));
        if (++g_moveSendTimer >= 7) {
            g_moveSendTimer = 0;
            send_self_move(false);
        }
    } else {
        if (g_selfIdleFrames < 1000) g_selfIdleFrames++;
        g_selfWalkPhase = (u16)(g_selfWalkPhase - (s16)g_selfWalkPhase / 4);
        if (g_wasMoving) {
            send_self_move(true);
            g_moveSendTimer = 0;
        }
    }
    g_selfYaw = step_angle_15(g_selfYaw, g_selfTargetYaw, 2);
    g_wasMoving = g_selfMoving;

    if (keysDownMask & KEY_A) {
        interact_nearest();
    }

    // Smooth NPC gaze toward player when close
    for (int i = 0; i < NUM_NPCS; i++) {
        float ndx = g_selfX - PLAZA_NPCS[i].x;
        float ndz = g_selfZ - PLAZA_NPCS[i].z;
        s16 target = (hypotf(ndx, ndz) < 3.4f) ? yaw_from_vec(ndx, ndz) : PLAZA_NPCS[i].defaultYaw;
        g_npcYaw[i] = step_angle_15(g_npcYaw[i], target, 3);
    }

    // Smooth remote player interpolation + yaw
    for (int i = 0; i < MAX_REMOTES; i++) {
        RemotePlayer& rp = g_remotes[i];
        if (!rp.active) continue;
        float rdx = rp.tx - rp.x;
        float rdz = rp.tz - rp.z;
        float dist = hypotf(rdx, rdz);
        if (dist > 0.04f) {
            rp.moving = true;
            float step = (dist > 3.5f) ? dist : (dist * 0.22f);
            if (step < 0.04f) step = 0.04f;
            if (step > dist) step = dist;
            rp.x += (rdx / dist) * step;
            rp.z += (rdz / dist) * step;
            rp.targetYaw = yaw_from_vec(rdx, rdz);
            rp.walkPhase = (u16)(rp.walkPhase + 1050);
        } else {
            rp.moving = false;
            rp.x = rp.tx;
            rp.z = rp.tz;
            rp.walkPhase = (u16)(rp.walkPhase - (s16)rp.walkPhase / 4);
        }
        rp.yaw = step_angle_15(rp.yaw, rp.targetYaw, 2);
    }

    // Smooth camera follow (clamped inside forest border)
    float targetCamX = g_selfX * M2U;
    float targetCamZ = g_selfZ * M2U;
    if (targetCamX < -10.5f) targetCamX = -10.5f;
    if (targetCamX >  10.5f) targetCamX =  10.5f;
    if (targetCamZ < -6.5f)  targetCamZ = -6.5f;
    if (targetCamZ >  7.0f)  targetCamZ =  7.0f;
    g_camX += (targetCamX - g_camX) * 0.22f;
    g_camZ += (targetCamZ - g_camZ) * 0.22f;

    g_waterTick++;
    g_idlePhase = (u16)(g_idlePhase + 280);

    // Project & render floating nametags on BG3 (rows 1..20)
    clear_top_playfield_text(topCon);
    for (int i = 0; i < NUM_NPCS; i++) {
        int sx = 0, sy = 0;
        float bodyH = PLAZA_NPCS[i].avatar.bodyHeight100 / 100.0f;
        float x3 = PLAZA_NPCS[i].x * M2U;
        float z3 = PLAZA_NPCS[i].z * M2U;
        float y3 = ground_y_at(PLAZA_NPCS[i].x, PLAZA_NPCS[i].z) + (1.15f * bodyH + 1.08f) * AV_SCALE;
        if (project_to_screen(x3, y3, z3 - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, PLAZA_NPCS[i].name, PLAZA_NPCS[i].color);
        }
    }
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        int sx = 0, sy = 0;
        float bodyH = g_remotes[i].avatar.bodyHeight100 / 100.0f;
        float x3 = g_remotes[i].x * M2U;
        float z3 = g_remotes[i].z * M2U;
        float y3 = ground_y_at(g_remotes[i].x, g_remotes[i].z) + (1.15f * bodyH + 1.08f) * AV_SCALE;
        if (project_to_screen(x3, y3, z3 - 0.35f, sx, sy)) {
            draw_nametag(topCon, sx, sy, g_remotes[i].user, 6);
        }
    }
}

// -----------------------------------------------------------------------------
// Hardware 3D Rendering
// -----------------------------------------------------------------------------

static inline void emit_avatar_dl(const AvatarPartDraw& pd) {
    const u32* words = AVATAR_DL_BLOB + pd.dlOffset;
    for (u16 w = 0; w < pd.dlWords; w++) {
        GFX_FIFO = words[w];
    }
}

static inline u16 resolve_part_rgb15(const AvatarPartDraw& pd, const AvatarConfig& cfg) {
    switch (pd.colorSrc) {
        case AVCOL_SKIN:      return rgb24_to_rgb15(cfg.skinRgb);
        case AVCOL_HAIR:      return rgb24_to_rgb15(cfg.hairRgb);
        case AVCOL_HAIR_BAND: return hair_band_rgb15(cfg.hairRgb);
        case AVCOL_ACCENT:    return rgb24_to_rgb15(cfg.accentRgb);
        default:              return pd.rgb15;
    }
}

static inline void set_avatar_lit_color(u16 rgb15) {
    u32 r = rgb15 & 31u;
    u32 g = (rgb15 >> 5) & 31u;
    u32 b = (rgb15 >> 10) & 31u;
    u32 diff = ((r * 22u) >> 5) | (((g * 22u) >> 5) << 5) | (((b * 22u) >> 5) << 10);
    u32 amb  = ((r * 15u) >> 5) | (((g * 15u) >> 5) << 5) | (((b * 15u) >> 5) << 10);
    u32 emi  = ((r * 4u)  >> 5) | (((g * 4u)  >> 5) << 5) | (((b * 4u)  >> 5) << 10);
    GFX_DIFFUSE_AMBIENT = diff | 0x8000u | (amb << 16);
    GFX_SPECULAR_EMISSION = (emi << 16);
}

static void emit_avatar_group(const AvatarGroupDef& grp, const AvatarConfig& cfg) {
    for (u16 i = 0; i < grp.drawCount; i++) {
        const AvatarPartDraw& pd = AVATAR_PART_DRAWS[grp.firstDraw + i];
        u32 cull = pd.cullBack ? POLY_CULL_BACK : POLY_CULL_NONE;
        glPolyFmt(POLY_ALPHA(31) | cull | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_ID(0));
        set_avatar_lit_color(resolve_part_rgb15(pd, cfg));
        emit_avatar_dl(pd);
    }
}

static bool is_full_dome_hat(u8 hat) {
    return hat == AV_HAT_CAP || hat == AV_HAT_BEANIE || hat == AV_HAT_WIZARD_HAT || hat == AV_HAT_VIKING_HELM;
}

static u8 effective_hair_under_hat(u8 hair, u8 hat) {
    if (!is_full_dome_hat(hat)) return hair;
    if (hair == AV_HAIR_AFRO || hair == AV_HAIR_MOHAWK || hair == AV_HAIR_LIBERTY_SPIKES) {
        return AV_HAIR_BUZZ_CUT;
    }
    return hair;
}

static void draw_one_avatar_opaque(int slot, float xm, float zm, s16 yaw, u16 walkPhase, bool moving, const AvatarConfig& cfg) {
    const s32 x3f = floattof32(xm * M2U);
    const s32 z3f = floattof32(zm * M2U);
    const s32 camXf = floattof32(g_camX);
    const s32 camZf = floattof32(g_camZ);
    if (abs(x3f - camXf) > floattof32(15.0f) || abs(z3f - camZf) > floattof32(13.0f)) return;

    const s32 baseYf = floattof32(ground_y_at(xm, zm));
    const s32 avScaleF = floattof32(AV_SCALE);
    const s32 hMulF = (inttof32(cfg.bodyHeight100) / 100);
    const s32 wMulF = (inttof32(cfg.bodyWidth100) / 100);

    // Fixed-point walk/idle animation matching world.js
    s32 waddle = moving ? sinLerp(walkPhase) : 0; // -4096..+4096
    s32 hop = (waddle < 0) ? -waddle : waddle;
    s32 rigYf = moving ? (s32)(((s64)hop * floattof32(0.18f)) >> 12) : 0;
    s16 bodyTilt = moving ? (s16)((waddle * 750) >> 12) : 0;
    s32 stretchF = inttof32(1) + (moving ? (((hop - 1400) * 450) >> 12) : 0);
    s32 squashF = inttof32(1) - (moving ? (((hop - 1400) * 220) >> 12) : 0);

    s32 idleSin = sinLerp((u16)(g_idlePhase + slot * 4100));
    s32 idleBobF = (s32)(((s64)idleSin * floattof32(0.035f)) >> 12);

    s32 headBaseYF = (s32)(((s64)floattof32(1.15f) * hMulF) >> 12) + floattof32(0.56f);
    s32 headBobF = moving ? (s32)(((s64)sinLerp((u16)(walkPhase * 2)) * floattof32(0.05f)) >> 12) : idleBobF;
    s32 headYF = headBaseYF + headBobF;

    s32 handBaseXF = floattof32(0.74f) + (s32)(((s64)(wMulF - inttof32(1)) * floattof32(0.42f)) >> 12);
    s32 handBaseYF = (s32)(((s64)floattof32(0.66f) * hMulF) >> 12) + idleBobF;
    s32 handZSwing = moving ? (s32)(((s64)waddle * floattof32(0.26f)) >> 12) : 0;
    s32 lHandLift = (moving && waddle > 0) ? (s32)(((s64)waddle * floattof32(0.10f)) >> 12) : 0;
    s32 rHandLift = (moving && waddle < 0) ? (s32)(((s64)(-waddle) * floattof32(0.10f)) >> 12) : 0;

    s32 shadowScaleF = inttof32(1) + (s32)(((s64)(wMulF - inttof32(1)) * floattof32(0.60f)) >> 12);
    if (moving) shadowScaleF -= (s32)(((s64)hop * floattof32(0.18f)) >> 12);

    // 1. Floor accent ring (untextured, unlit via emission since NORMAL overwrites glColor)
    glBindTexture(0, 0);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    GFX_DIFFUSE_AMBIENT = 0;
    GFX_SPECULAR_EMISSION = ((u32)rgb24_to_rgb15(cfg.accentRgb) << 16);
    glPushMatrix();
    glTranslatef32(x3f, baseYf + floattof32(0.016f), z3f);
    s32 ringSc = (s32)(((s64)avScaleF * shadowScaleF) >> 12);
    glScalef32(ringSc, avScaleF, ringSc);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_RING]);
    glPopMatrix(1);

    // 2. Articulated character rig (body + hands + chibi head + hair + accessories)
    glPushMatrix();
    glTranslatef32(x3f, baseYf + (s32)(((s64)rigYf * avScaleF) >> 12), z3f);
    glRotateYi(yaw);
    if (bodyTilt) glRotateZi(bodyTilt);
    glScalef32(avScaleF, avScaleF, avScaleF);

    // Bind dynamic 32x32 4bpp face texture once for body, hands, and head
    glBindTexture(0, g_charFaceTexIds[slot]);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FORMAT_LIGHT0 | POLY_FORMAT_LIGHT1 | POLY_ID(0));
    set_avatar_lit_color(RGB15(31, 31, 31));

    // 2a. Pawn teardrop body
    glPushMatrix();
    s32 bSx = (s32)(((s64)wMulF * squashF) >> 12);
    s32 bSy = (s32)(((s64)hMulF * stretchF) >> 12);
    glScalef32(bSx, bSy, bSx);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_BODY]);
    glPopMatrix(1);

    // 2b. Floating left hand
    glPushMatrix();
    glTranslatef32(-handBaseXF, handBaseYF + lHandLift, floattof32(0.06f) + handZSwing);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_HAND]);
    glPopMatrix(1);

    // 2c. Floating right hand
    glPushMatrix();
    glTranslatef32(handBaseXF, handBaseYF + rHandLift, floattof32(0.06f) - handZSwing);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_HAND]);
    glPopMatrix(1);

    // 2d. Floating chibi head group
    glPushMatrix();
    glTranslatef32(0, headYF, 0);
    if (bodyTilt) glRotateZi((s16)(-bodyTilt / 2));
    const s32 headSc = floattof32(AV_HEAD_CHIBI);
    glScalef32(headSc, headSc, headSc);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_HEAD]);

    // 3. Untextured 3D Hair, Hats, Glasses, Beards, Earrings (inside headGroup transform!)
    glBindTexture(0, 0);
    u8 hairId = effective_hair_under_hat(cfg.hairStyle, cfg.hatStyle);
    if (hairId < AV_HAIR_COUNT) {
        if (is_full_dome_hat(cfg.hatStyle) &&
            (hairId == AV_HAIR_MALE_POMPADOUR || hairId == AV_HAIR_MALE_TOPKNOT || hairId == AV_HAIR_MESSY_BUN)) {
            glPushMatrix();
            glScalef32(inttof32(1), floattof32(0.72f), inttof32(1));
            emit_avatar_group(AV_HAIR_GROUPS[hairId], cfg);
            glPopMatrix(1);
        } else {
            emit_avatar_group(AV_HAIR_GROUPS[hairId], cfg);
        }
    }
    if (cfg.hatStyle < AV_HAT_COUNT)       emit_avatar_group(AV_HAT_GROUPS[cfg.hatStyle], cfg);
    if (cfg.glassesStyle < AV_GLASS_COUNT) emit_avatar_group(AV_GLASS_GROUPS[cfg.glassesStyle], cfg);
    if (cfg.beardStyle < AV_BEARD_COUNT)   emit_avatar_group(AV_BEARD_GROUPS[cfg.beardStyle], cfg);
    if (cfg.earringStyle < AV_EAR_COUNT)   emit_avatar_group(AV_EAR_GROUPS[cfg.earringStyle], cfg);

    glPopMatrix(1); // headGroup
    glPopMatrix(1); // rig
}

static void draw_one_avatar_shadow(float xm, float zm, u16 walkPhase, bool moving, const AvatarConfig& cfg) {
    const s32 x3f = floattof32(xm * M2U);
    const s32 z3f = floattof32(zm * M2U);
    if (abs(x3f - floattof32(g_camX)) > floattof32(15.0f) || abs(z3f - floattof32(g_camZ)) > floattof32(13.0f)) return;

    const s32 baseYf = floattof32(ground_y_at(xm, zm));
    const s32 avScaleF = floattof32(AV_SCALE);
    const s32 wMulF = (inttof32(cfg.bodyWidth100) / 100);
    s32 shadowScaleF = inttof32(1) + (s32)(((s64)(wMulF - inttof32(1)) * floattof32(0.60f)) >> 12);
    if (moving) {
        s32 waddle = sinLerp(walkPhase);
        s32 hop = (waddle < 0) ? -waddle : waddle;
        shadowScaleF -= (s32)(((s64)hop * floattof32(0.18f)) >> 12);
    }
    s32 sc = (s32)(((s64)avScaleF * shadowScaleF) >> 12);

    glPushMatrix();
    glTranslatef32(x3f, baseYf + floattof32(0.012f), z3f);
    glScalef32(sc, avScaleF, sc);
    emit_avatar_dl(AV_BASE_PARTS[AV_BASE_SHADOW]);
    glPopMatrix(1);
}

static void draw_terrain() {
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    glColor3b(255, 255, 255);

    const s32 camXf = floattof32(g_camX);
    const s32 camZf = floattof32(g_camZ);
    const s32 CULL_X = floattof32(13.5f);
    const s32 CULL_Z = floattof32(11.8f);

    int izMin = GRID_NZ, izMax = -1;
    for (int iz = 0; iz < GRID_NZ; iz++) {
        if (abs(g_gridCzF32[iz] - camZf) <= CULL_Z) {
            if (iz < izMin) izMin = iz;
            if (iz > izMax) izMax = iz;
        }
    }
    int ixMin = GRID_NX, ixMax = -1;
    for (int ix = 0; ix < GRID_NX; ix++) {
        if (abs(g_gridCxF32[ix] - camXf) <= CULL_X) {
            if (ix < ixMin) ixMin = ix;
            if (ix > ixMax) ixMax = ix;
        }
    }

    static const int SURF_ORDER[6] = {
        TEX_GRASS, TEX_FLOWER, TEX_BRICK, TEX_CURB, TEX_FLAGSTONE, TEX_WATER
    };
    const int wScroll = (g_waterTick >> 2) & 15;
    const v16 VY_GROUND = 0;
    const v16 VY_WATER = floattov16(-0.18f / 8.0f);

    if (izMin <= izMax && ixMin <= ixMax) {
        glPushMatrix();
        glScalef32(inttof32(8), inttof32(8), inttof32(8));

        for (int s = 0; s < 6; s++) {
            int surf = SURF_ORDER[s];
            glBindTexture(0, g_terTexIds[surf]);
            v16 vy = (surf == TEX_WATER) ? VY_WATER : VY_GROUND;

            glBegin(GL_QUADS);
            for (int iz = izMin; iz <= izMax; iz++) {
                v16 vz0 = g_gridVz[iz];
                v16 vz1 = g_gridVz[iz + 1];
                int gz = GRID_GZ_MIN + iz;

                for (int ix = ixMin; ix <= ixMax; ix++) {
                    if (g_groundSurf[iz][ix] != surf) continue;
                    v16 vx0 = g_gridVx[ix];
                    v16 vx1 = g_gridVx[ix + 1];

                    t16 u0 = 0, v0 = 0, u1 = inttot16(16), v1 = inttot16(16);
                    if (surf == TEX_WATER) {
                        u0 = inttot16(wScroll); v0 = inttot16(wScroll);
                        u1 = inttot16(wScroll + 16); v1 = inttot16(wScroll + 16);
                    } else if (surf == TEX_FLAGSTONE) {
                        int gx = GRID_GX_MIN + ix;
                        int su = (gx & 1) * 32;
                        int sv = (gz & 1) * 32;
                        u0 = inttot16(su); v0 = inttot16(sv);
                        u1 = inttot16(su + 32); v1 = inttot16(sv + 32);
                    } else if (surf == TEX_CURB || surf == TEX_BRICK) {
                        u1 = inttot16(32); v1 = inttot16(32);
                    }

                    glTexCoord2t16(u0, v0); glVertex3v16(vx0, vy, vz0);
                    glTexCoord2t16(u0, v1); glVertex3v16(vx0, vy, vz1);
                    glTexCoord2t16(u1, v1); glVertex3v16(vx1, vy, vz1);
                    glTexCoord2t16(u1, v0); glVertex3v16(vx1, vy, vz0);
                }
            }
            glEnd();
        }
        glPopMatrix(1);
    }

    const v16 PIER_HW = floattov16(2.55f);
    const v16 PIER_HD = floattov16(1.15f);
    const v16 PIER_TOP = floattov16(0.18f);
    const v16 PIER_BOT = floattov16(-0.18f);
    glBindTexture(0, g_terTexIds[TEX_BRIDGE]);
    glPushMatrix();
    glTranslatef32(g_pierXF32, PIER_TOP, g_pierZF32);
    glBegin(GL_QUADS);
        glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(-PIER_HW, 0, -PIER_HD);
        glTexCoord2t16(inttot16(0),  inttot16(64)); glVertex3v16(-PIER_HW, 0,  PIER_HD);
        glTexCoord2t16(inttot16(32), inttot16(64)); glVertex3v16( PIER_HW, 0,  PIER_HD);
        glTexCoord2t16(inttot16(32), inttot16(0));  glVertex3v16( PIER_HW, 0, -PIER_HD);
    glEnd();
    glPopMatrix(1);

    glColor3b(150, 120, 95);
    glPushMatrix();
    glTranslatef32(g_pierXF32, 0, g_pierFrontZF32);
    glBegin(GL_QUADS);
        glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(-PIER_HW, PIER_TOP, 0);
        glTexCoord2t16(inttot16(0),  inttot16(16)); glVertex3v16(-PIER_HW, PIER_BOT, 0);
        glTexCoord2t16(inttot16(32), inttot16(16)); glVertex3v16( PIER_HW, PIER_BOT, 0);
        glTexCoord2t16(inttot16(32), inttot16(0));  glVertex3v16( PIER_HW, PIER_TOP, 0);
    glEnd();
    glPopMatrix(1);
    glColor3b(255, 255, 255);
}

static void draw_prop_pass(bool wantTranslucent) {
    const s32 camXf = floattof32(g_camX);
    const s32 camZf = floattof32(g_camZ);
    const s32 CULL_X = floattof32(15.5f);
    const s32 CULL_Z = floattof32(13.5f);

    for (int i = 0; i < NUM_PROPS; i++) {
        const CachedProp& cp = g_cachedProps[i];
        if (abs(cp.x3f - camXf) > CULL_X || abs(cp.z3f - camZf) > CULL_Z) continue;

        const PlazaModelDef& mdl = PLAZA_MODELS[cp.propId];
        for (int d = 0; d < mdl.drawCount; d++) {
            const PlazaDrawCmd& dc = PLAZA_DRAWS[mdl.firstDraw + d];
            if ((dc.translucent != 0) != wantTranslucent) continue;

            s32 y3f = (wantTranslucent && dc.texId == 1) ? cp.yShadow3f : cp.y3f;
            glPushMatrix();
            glTranslatef32(cp.x3f, y3f, cp.z3f);
            glScalef32(cp.sf, cp.sf, cp.sf);

            glBindTexture(0, g_propTexIds[dc.texId]);
            u32 polyId = wantTranslucent ? (32 + (d & 7)) : 0;
            glPolyFmt(dc.polyAttr | POLY_ID(polyId));
            GFX_DIFFUSE_AMBIENT = dc.diffAmb;
            GFX_SPECULAR_EMISSION = dc.specEmi;

            const PlazaDlDef& dl = PLAZA_DLS[dc.dlId];
            const u32* words = PLAZA_DL_BLOB + dl.offset;
            for (u32 w = 0; w < dl.wordCount; w++) {
                GFX_FIFO = words[w];
            }
            glPopMatrix(1);
        }
    }
}

static void draw_avatars_opaque() {
    draw_one_avatar_opaque(0, g_selfX, g_selfZ, g_selfYaw, g_selfWalkPhase, g_selfMoving, g_selfAvatar);
    for (int i = 0; i < NUM_NPCS; i++) {
        draw_one_avatar_opaque(1 + i, PLAZA_NPCS[i].x, PLAZA_NPCS[i].z, g_npcYaw[i], 0, false, PLAZA_NPCS[i].avatar);
    }
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        draw_one_avatar_opaque(1 + NUM_NPCS + i, g_remotes[i].x, g_remotes[i].z,
                               g_remotes[i].yaw, g_remotes[i].walkPhase, g_remotes[i].moving, g_remotes[i].avatar);
    }
}

static void draw_avatars_shadows() {
    glBindTexture(0, 0);
    glPolyFmt(POLY_ALPHA(10) | POLY_CULL_NONE | POLY_ID(48));
    GFX_DIFFUSE_AMBIENT = 0;
    GFX_SPECULAR_EMISSION = 0;

    draw_one_avatar_shadow(g_selfX, g_selfZ, g_selfWalkPhase, g_selfMoving, g_selfAvatar);
    for (int i = 0; i < NUM_NPCS; i++) {
        draw_one_avatar_shadow(PLAZA_NPCS[i].x, PLAZA_NPCS[i].z, 0, false, PLAZA_NPCS[i].avatar);
    }
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        draw_one_avatar_shadow(g_remotes[i].x, g_remotes[i].z,
                               g_remotes[i].walkPhase, g_remotes[i].moving, g_remotes[i].avatar);
    }
}

void world_render_3d() {
    if (!g_active) return;

    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(CAM_FOVY_DEG, CAM_ASPECT, 14.0f, 58.0f);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    gluLookAt(
        g_camX, CAM_EYE_Y, g_camZ + CAM_EYE_DZ,
        g_camX, CAM_TGT_Y, g_camZ,
        0.0f, 1.0f, 0.0f
    );

    // Pass 1: Opaque terrain + opaque 3D Platinum models
    draw_terrain();
    draw_prop_pass(false);

    // Pass 2: Articulated miniature 3D hreniuc.net avatars
    draw_avatars_opaque();

    // Pass 3: Translucent prop shadows + fountain spray + avatar drop shadows
    draw_prop_pass(true);
    draw_avatars_shadows();

    glFlush(0);
}

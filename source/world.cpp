#include "world.hpp"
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
static const int MAX_CHARS = 1 + NUM_NPCS + MAX_REMOTES;

// Platinum-inspired telephoto perspective camera (~56 deg pitch)
static const float CAM_EYE_Y = 27.5f;
static const float CAM_EYE_DZ = 18.6f;
static const float CAM_TGT_Y = 0.45f;
static const float CAM_FOVY_DEG = 16.2f;
static const float CAM_ASPECT = 256.0f / 192.0f;

enum FacingDir : u8 {
    DIR_UP = 0,
    DIR_DOWN = 1,
    DIR_LEFT = 2,
    DIR_RIGHT = 3,
};

struct PlazaNpcDef {
    const char* name;
    float x, z;
    u8 color;
    const char* dialogue;
};

static const PlazaNpcDef PLAZA_NPCS[NUM_NPCS] = {
    { "Barnaby",  9.5f, -5.8f, 3, "Barnaby: Tap Bag->Shop!" },
    { "Lyra",    -9.5f,  5.8f, 5, "Lyra: Check Qst dailies!" },
    { "Orin",     9.5f,  5.8f, 6, "Orin: Tap Fish to sell!" },
    { "Pip",      3.8f,  3.4f, 4, "Pip: D-pad/B run/SELECT" },
    { "Garrick", -9.4f,  2.8f, 3, "Garrick: Forge ready soon" },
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
    u8 dir;
    u8 animStep;
    u8 animTimer;
    bool useFemale;
    u32 rgb24;
};

struct BillboardDraw {
    float x3d, z3d, baseY;
    int texId;
};

static bool g_inited = false;
static bool g_active = false;

// Preloaded GL texture IDs (all uploaded once to VRAM_D / VRAM_E)
static int g_propTexIds[16];
static int g_terTexIds[TEX_TERRAIN_COUNT];
static int g_playerMTexIds[12];
static int g_playerFTexIds[12];
static int g_npcTexIds[NUM_NPCS];

static float g_selfX = 0.0f;
static float g_selfZ = 5.2f;
static u8 g_selfDir = DIR_DOWN;
static u8 g_selfAnimStep = 0;
static u8 g_selfAnimTimer = 0;
static bool g_selfMoving = false;
static bool g_wasMoving = false;
static int g_selfIdleFrames = 99;
static bool g_selfSpawnedOnce = false;
static int g_moveSendTimer = 0;
static int g_waterTick = 0;

static float g_camX = 0.0f;
static float g_camZ = 5.2f * M2U;

static RemotePlayer g_remotes[MAX_REMOTES];

// Camera basis cache for floating nametag projection
static float g_camFwdY = 0.0f, g_camFwdZ = -1.0f;
static float g_camUpY = 1.0f, g_camUpZ = 0.0f;
static float g_tanHalfFovY = 0.14232f;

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

static int pose_index_for_step(u8 dir, u8 animStep) {
    static const u8 CYCLE[4] = { 0, 1, 0, 2 };
    return (int)dir * 3 + CYCLE[animStep & 3];
}

static bool is_on_pier(float x, float z) {
    return x >= -10.4f && x <= -6.7f && z >= -5.8f && z <= -4.2f;
}

static float ground_y_at(float x, float z) {
    return is_on_pier(x, z) ? 0.20f : 0.03f;
}

static bool can_stand_at(float x, float z) {
    // Outer forest border
    if (x < -12.4f || x > 12.4f || z < -8.2f || z > 8.4f) return false;
    // Central fountain
    if (hypotf(x, z) < 2.15f) return false;
    // NW Lagoon (walkable wooden pier overrides water)
    if (!is_on_pier(x, z)) {
        float dlx = (x - (-10.4f)) / 2.85f;
        float dlz = (z - (-6.0f)) / 2.28f;
        if (dlx * dlx + dlz * dlz < 1.0f) return false;
    }
    // East Crystal Cove
    float dcx = (x - 10.6f) / 2.15f;
    float dcz = (z - 1.5f) / 2.00f;
    if (dcx * dcx + dcz * dcz < 1.0f) return false;
    // 4 Building footprints (keeping NPC fronts clear!)
    if (x > 7.7f && x < 11.4f && z > -8.5f && z < -6.3f) return false;   // Barnaby's Shop
    if (x > -13.2f && x < -9.8f && z > -0.1f && z < 2.3f) return false;  // Garrick's Workshop
    if (x > -13.0f && x < -10.2f && z > 3.9f && z < 5.9f) return false;  // Lyra's Cottage
    if (x > 9.9f && x < 13.1f && z > 3.6f && z < 6.0f) return false;     // Orin's Cottage
    return true;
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
    // Camera up = right(1,0,0) x fwd(0, fy, fz) = (0, -fz, fy)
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

    // 3. Linear 32x32 4bpp player & NPC billboard textures
    glGenTextures(12, g_playerMTexIds);
    for (int i = 0; i < 12; i++) {
        glBindTexture(0, g_playerMTexIds[i]);
        glTexImage2D(0, 0, GL_RGB16, TEXTURE_SIZE_32, TEXTURE_SIZE_32, 0,
                     TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT, SPR_PLAYER_M_FRAMES[i]);
        glColorTableEXT(0, 0, 16, 0, 0, SPR_PLAYER_M_PAL);
    }
    glGenTextures(12, g_playerFTexIds);
    for (int i = 0; i < 12; i++) {
        glBindTexture(0, g_playerFTexIds[i]);
        glTexImage2D(0, 0, GL_RGB16, TEXTURE_SIZE_32, TEXTURE_SIZE_32, 0,
                     TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT, SPR_PLAYER_F_FRAMES[i]);
        glColorTableEXT(0, 0, 16, 0, 0, SPR_PLAYER_F_PAL);
    }
    glGenTextures(NUM_NPCS, g_npcTexIds);
    for (int i = 0; i < NUM_NPCS; i++) {
        glBindTexture(0, g_npcTexIds[i]);
        glTexImage2D(0, 0, GL_RGB16, TEXTURE_SIZE_32, TEXTURE_SIZE_32, 0,
                     TEXGEN_OFF | GL_TEXTURE_COLOR0_TRANSPARENT, SPR_NPC_FRAMES[i]);
        glColorTableEXT(0, 0, 16, 0, 0, SPR_NPC_PALS[i]);
    }
}

void world_init() {
    if (g_inited) return;
    vramSetBankD(VRAM_D_TEXTURE_SLOT0);
    vramSetBankE(VRAM_E_TEX_PALETTE);

    glInit();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_ANTIALIAS);
    glEnable(GL_BLEND);

    glClearColor(10, 19, 9, 31);
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);

    // 4 directional lights matching Platinum's .nsbmd material lighting masks
    glLight(0, RGB15(30, 30, 28), floattov10(-0.35f), floattov10(-0.82f), floattov10(-0.45f));
    glLight(1, RGB15(15, 16, 19), floattov10(0.30f),  floattov10(-0.60f), floattov10(0.74f));
    glLight(2, RGB15(29, 26, 18), floattov10(0.0f),   floattov10(-0.50f), floattov10(-0.86f));
    glLight(3, RGB15(29, 26, 18), floattov10(0.0f),   floattov10(-0.50f), floattov10(-0.86f));

    upload_all_3d_textures();
    update_camera_basis();

    memset(g_remotes, 0, sizeof(g_remotes));
    g_camX = g_selfX * M2U;
    g_camZ = g_selfZ * M2U;

    // Keep BG0 hidden until world_enter() activates it
    REG_DISPCNT &= ~DISPLAY_BG0_ACTIVE;
    g_inited = true;
}

void world_enter(int bg2Id) {
    (void)bg2Id;
    if (!g_inited) world_init();
    g_active = true;
    // BG0 is the 3D layer; put at priority 2 (behind BG1 UI strips and BG3 console text)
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
    }
}

void world_set_self(int x100, int z100) {
    // Only snap/mirror from server when DS D-pad has been idle (or on first spawn)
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
        rp.dir = DIR_DOWN;
        rp.useFemale = ((idx & 1) != 0);
        rp.rgb24 = rgb24;
    } else {
        RemotePlayer& rp = g_remotes[idx];
        rp.tx = x100 / 100.0f;
        rp.tz = z100 / 100.0f;
        rp.rgb24 = rgb24;
    }
}

void world_move_player(const char* user, int x100, int z100) {
    int idx = find_remote(user);
    if (idx < 0) {
        world_upsert_player(user, x100, z100, 0xBB86FC);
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

    // 1. Local player movement (meters/frame matching hreniuc.net browser speed)
    float speed = (keysHeldMask & KEY_B) ? 0.125f : 0.075f;
    float dx = 0.0f, dz = 0.0f;
    if (keysHeldMask & KEY_LEFT)  { dx -= speed; g_selfDir = DIR_LEFT; }
    if (keysHeldMask & KEY_RIGHT) { dx += speed; g_selfDir = DIR_RIGHT; }
    if (keysHeldMask & KEY_UP)    { dz -= speed; g_selfDir = DIR_UP; }
    if (keysHeldMask & KEY_DOWN)  { dz += speed; g_selfDir = DIR_DOWN; }

    g_selfMoving = (dx != 0.0f || dz != 0.0f);
    if (g_selfMoving) {
        g_selfIdleFrames = 0;
        if (can_stand_at(g_selfX + dx, g_selfZ)) g_selfX += dx;
        if (can_stand_at(g_selfX, g_selfZ + dz)) g_selfZ += dz;

        u8 stepRate = (keysHeldMask & KEY_B) ? 5 : 8;
        if (++g_selfAnimTimer >= stepRate) {
            g_selfAnimTimer = 0;
            g_selfAnimStep = (u8)((g_selfAnimStep + 1) & 3);
        }
        if (++g_moveSendTimer >= 7) { // ~116ms (above server.js 80ms rate limit)
            g_moveSendTimer = 0;
            send_self_move(false);
        }
    } else {
        if (g_selfIdleFrames < 1000) g_selfIdleFrames++;
        g_selfAnimStep = 0;
        g_selfAnimTimer = 0;
        if (g_wasMoving) {
            send_self_move(true);
            g_moveSendTimer = 0;
        }
    }
    g_wasMoving = g_selfMoving;

    if (keysDownMask & KEY_A) {
        interact_nearest();
    }

    // 2. Smooth remote player interpolation
    for (int i = 0; i < MAX_REMOTES; i++) {
        RemotePlayer& rp = g_remotes[i];
        if (!rp.active) continue;
        float rdx = rp.tx - rp.x;
        float rdz = rp.tz - rp.z;
        float dist = hypotf(rdx, rdz);
        if (dist > 0.04f) {
            float step = (dist > 3.5f) ? dist : (dist * 0.22f);
            if (step < 0.04f) step = 0.04f;
            if (step > dist) step = dist;
            rp.x += (rdx / dist) * step;
            rp.z += (rdz / dist) * step;
            if (fabsf(rdx) > fabsf(rdz)) rp.dir = (rdx < 0) ? DIR_LEFT : DIR_RIGHT;
            else rp.dir = (rdz < 0) ? DIR_UP : DIR_DOWN;
            if (++rp.animTimer >= 8) {
                rp.animTimer = 0;
                rp.animStep = (u8)((rp.animStep + 1) & 3);
            }
        } else {
            rp.x = rp.tx;
            rp.z = rp.tz;
            rp.animStep = 0;
            rp.animTimer = 0;
        }
    }

    // 3. Smooth camera follow (clamped inside forest border)
    float targetCamX = g_selfX * M2U;
    float targetCamZ = g_selfZ * M2U;
    if (targetCamX < -10.5f) targetCamX = -10.5f;
    if (targetCamX >  10.5f) targetCamX =  10.5f;
    if (targetCamZ < -6.5f)  targetCamZ = -6.5f;
    if (targetCamZ >  7.0f)  targetCamZ =  7.0f;
    g_camX += (targetCamX - g_camX) * 0.22f;
    g_camZ += (targetCamZ - g_camZ) * 0.22f;

    g_waterTick++;

    // 4. Project & render floating nametags on BG3 (rows 1..20)
    clear_top_playfield_text(topCon);
    for (int i = 0; i < NUM_NPCS; i++) {
        int sx = 0, sy = 0;
        float x3 = PLAZA_NPCS[i].x * M2U;
        float z3 = PLAZA_NPCS[i].z * M2U;
        if (project_to_screen(x3, 2.0f, z3, sx, sy)) {
            draw_nametag(topCon, sx, sy, PLAZA_NPCS[i].name, PLAZA_NPCS[i].color);
        }
    }
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        int sx = 0, sy = 0;
        float x3 = g_remotes[i].x * M2U;
        float z3 = g_remotes[i].z * M2U;
        if (project_to_screen(x3, 2.0f, z3, sx, sy)) {
            draw_nametag(topCon, sx, sy, g_remotes[i].user, 6);
        }
    }
}

// -----------------------------------------------------------------------------
// Hardware 3D Rendering Helpers
// -----------------------------------------------------------------------------

static void draw_ground_quad(float cx, float y, float cz, float hw, float hd, int u0, int v0, int u1, int v1) {
    glPushMatrix();
    glTranslatef32(floattof32(cx), floattof32(y), floattof32(cz));
    v16 vx = floattov16(hw);
    v16 vz = floattov16(hd);
    glBegin(GL_QUADS);
        glTexCoord2t16(inttot16(u0), inttot16(v0)); glVertex3v16(-vx, 0, -vz);
        glTexCoord2t16(inttot16(u0), inttot16(v1)); glVertex3v16(-vx, 0,  vz);
        glTexCoord2t16(inttot16(u1), inttot16(v1)); glVertex3v16( vx, 0,  vz);
        glTexCoord2t16(inttot16(u1), inttot16(v0)); glVertex3v16( vx, 0, -vz);
    glEnd();
    glPopMatrix(1);
}

static int classify_ground_cell(int gx, int gz, float xm, float zm) {
    // 1. Water (NW Lagoon & East Crystal Cove)
    float dlx = (xm + 10.4f) / 2.95f;
    float dlz = (zm + 6.0f) / 2.35f;
    if (dlx * dlx + dlz * dlz < 1.0f) return TEX_WATER;
    float dcx = (xm - 10.6f) / 2.25f;
    float dcz = (zm - 1.5f) / 2.10f;
    if (dcx * dcx + dcz * dcz < 1.0f) return TEX_WATER;

    // 2. Central Flagstone
    if (fabsf(xm) <= 3.1f && fabsf(zm) <= 2.8f) return TEX_FLAGSTONE;

    // 3. Stone Curb Ring
    if (fabsf(xm) <= 3.8f && fabsf(zm) <= 3.5f) return TEX_CURB;

    // 4. Cobblestone Roads
    if (fabsf(xm) <= 1.25f && fabsf(zm) <= 8.8f) return TEX_BRICK;
    if (fabsf(zm - 2.2f) <= 1.05f && xm >= -10.0f && xm <= 8.5f) return TEX_BRICK;
    if (xm >= 2.4f && xm <= 10.4f && fabsf(zm - (-0.60f * xm + 0.2f)) <= 1.2f) return TEX_BRICK;
    if (xm <= -2.4f && xm >= -8.8f && fabsf(zm - (0.55f * xm - 0.3f)) <= 1.15f) return TEX_BRICK;
    if (fabsf(zm - 5.8f) <= 1.05f && fabsf(xm) >= 1.2f && fabsf(xm) <= 10.2f) return TEX_BRICK;

    // 5. Wildflower Grass (opaque grass-backed flower tile)
    if ((((gx * 7 + gz * 13) & 15) == 3) && fabsf(xm) < 11.5f && fabsf(zm) < 7.8f) return TEX_FLOWER;

    // 6. Meadow Grass
    return TEX_GRASS;
}

static void draw_terrain() {
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    glColor3b(255, 255, 255);

    const float CELL = 1.8f;
    const float HALF = 0.9f;
    const int wScroll = (g_waterTick / 4) & 15;

    static const int SURF_ORDER[6] = {
        TEX_GRASS, TEX_FLOWER, TEX_BRICK, TEX_CURB, TEX_FLAGSTONE, TEX_WATER
    };

    // Disjoint non-overlapping ground tile grid (zero coplanar overlap)
    for (int s = 0; s < 6; s++) {
        int surf = SURF_ORDER[s];
        glBindTexture(0, g_terTexIds[surf]);
        float y = (surf == TEX_WATER) ? -0.18f : 0.0f;

        for (int gz = -9; gz <= 9; gz++) {
            float cz = gz * CELL;
            if (fabsf(cz - g_camZ) > 11.8f) continue;
            float zm = cz / M2U;

            for (int gx = -12; gx <= 12; gx++) {
                float cx = gx * CELL;
                if (fabsf(cx - g_camX) > 13.5f) continue;
                float xm = cx / M2U;

                if (classify_ground_cell(gx, gz, xm, zm) != surf) continue;

                int u0 = 0, v0 = 0, u1 = 16, v1 = 16;
                if (surf == TEX_WATER) {
                    u0 = wScroll; v0 = wScroll; u1 = wScroll + 16; v1 = wScroll + 16;
                } else if (surf == TEX_FLAGSTONE) {
                    u0 = (gx & 1) * 32; v0 = (gz & 1) * 32; u1 = u0 + 32; v1 = v0 + 32;
                } else if (surf == TEX_CURB || surf == TEX_BRICK) {
                    u0 = 0; v0 = 0; u1 = 32; v1 = 32;
                }
                draw_ground_quad(cx, y, cz, HALF, HALF, u0, v0, u1, v1);
            }
        }
    }

    // Raised 3D wooden pier over NW Lagoon (0.36 above recessed -0.18 water)
    glBindTexture(0, g_terTexIds[TEX_BRIDGE]);
    float px = -8.55f * M2U;
    float pz = -5.0f * M2U;
    draw_ground_quad(px, 0.18f, pz, 2.55f, 1.15f, 0, 0, 32, 64);
    // Subtle dark wooden side skirt along front edge of pier
    glColor3b(150, 120, 95);
    glPushMatrix();
    glTranslatef32(floattof32(px), floattof32(0.0f), floattof32(pz + 1.15f));
    glBegin(GL_QUADS);
        glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(floattov16(-2.55f), floattov16( 0.18f), 0);
        glTexCoord2t16(inttot16(0),  inttot16(16)); glVertex3v16(floattov16(-2.55f), floattov16(-0.18f), 0);
        glTexCoord2t16(inttot16(32), inttot16(16)); glVertex3v16(floattov16( 2.55f), floattov16(-0.18f), 0);
        glTexCoord2t16(inttot16(32), inttot16(0));  glVertex3v16(floattov16( 2.55f), floattov16( 0.18f), 0);
    glEnd();
    glPopMatrix(1);
    glColor3b(255, 255, 255);
}

static void draw_prop_pass(bool wantTranslucent) {
    for (int i = 0; i < NUM_PROPS; i++) {
        const PropInstance& inst = PLAZA_PROPS[i];
        float x3 = inst.xm * M2U;
        float z3 = inst.zm * M2U;
        if (fabsf(x3 - g_camX) > 15.5f || fabsf(z3 - g_camZ) > 13.5f) continue;

        const PlazaModelDef& mdl = PLAZA_MODELS[inst.propId];
        s32 sf = (s32)((s64)mdl.scaleF32 * floattof32(inst.scale) >> 12);

        for (int d = 0; d < mdl.drawCount; d++) {
            const PlazaDrawCmd& dc = PLAZA_DRAWS[mdl.firstDraw + d];
            if ((dc.translucent != 0) != wantTranslucent) continue;

            float yOff = (wantTranslucent && dc.texId == 1) ? 0.06f : 0.0f;
            glPushMatrix();
            glTranslatef32(floattof32(x3), floattof32(inst.y + yOff), floattof32(z3));
            glScalef32(sf, sf, sf);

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

static void draw_billboards() {
    BillboardDraw list[MAX_CHARS];
    int n = 0;

    // Local player
    list[n++] = {
        g_selfX * M2U,
        g_selfZ * M2U,
        ground_y_at(g_selfX, g_selfZ),
        g_playerMTexIds[pose_index_for_step(g_selfDir, g_selfAnimStep)]
    };

    // 5 NPCs
    for (int i = 0; i < NUM_NPCS; i++) {
        list[n++] = {
            PLAZA_NPCS[i].x * M2U,
            PLAZA_NPCS[i].z * M2U,
            ground_y_at(PLAZA_NPCS[i].x, PLAZA_NPCS[i].z),
            g_npcTexIds[i]
        };
    }

    // Remote players
    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        int frame = pose_index_for_step(g_remotes[i].dir, g_remotes[i].animStep);
        list[n++] = {
            g_remotes[i].x * M2U,
            g_remotes[i].z * M2U,
            ground_y_at(g_remotes[i].x, g_remotes[i].z),
            g_remotes[i].useFemale ? g_playerFTexIds[frame] : g_playerMTexIds[frame]
        };
    }

    // Sort back-to-front by Z ascending
    for (int i = 0; i < n - 1; i++) {
        for (int j = i + 1; j < n; j++) {
            if (list[j].z3d < list[i].z3d) {
                BillboardDraw tmp = list[i];
                list[i] = list[j];
                list[j] = tmp;
            }
        }
    }

    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
    glColor3b(255, 255, 255);

    v16 hw = floattov16(1.0f);
    v16 topY = floattov16(1.72f);
    v16 topZ = floattov16(-1.03f);

    for (int i = 0; i < n; i++) {
        glBindTexture(0, list[i].texId);
        glPushMatrix();
        glTranslatef32(floattof32(list[i].x3d), floattof32(list[i].baseY), floattof32(list[i].z3d));
        glBegin(GL_QUADS);
            glTexCoord2t16(inttot16(0),  inttot16(0));  glVertex3v16(-hw, topY, topZ);
            glTexCoord2t16(inttot16(0),  inttot16(32)); glVertex3v16(-hw, 0,    0);
            glTexCoord2t16(inttot16(32), inttot16(32)); glVertex3v16( hw, 0,    0);
            glTexCoord2t16(inttot16(32), inttot16(0));  glVertex3v16( hw, topY, topZ);
        glEnd();
        glPopMatrix(1);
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

    // Pass 2: Z-buffered 3D character & NPC billboards
    draw_billboards();

    // Pass 3: Translucent 3D soft shadows (h_kage) & fountain spray (c1_fun2)
    draw_prop_pass(true);

    glFlush(0);
}

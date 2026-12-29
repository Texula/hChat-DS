#include "world.hpp"
#include "plaza_data.hpp"
#include "net.hpp"
#include "sdui.hpp"
#include "sfx.hpp"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const float PX_PER_UNIT = 18.0f;
static const float ORIGIN_X = 256.0f;
static const float ORIGIN_Y = 192.0f;

static const int NUM_NPCS = 5;
static const int MAX_REMOTES = 12;
static const int MAX_ENTITIES = 1 + NUM_NPCS + MAX_REMOTES;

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

struct RemotePlayer {
    bool active;
    char user[24];
    float x, y;       // rendered pixel coords
    float tx, ty;     // target pixel coords
    u8 dir;
    u8 animStep;
    u8 animTimer;
    u8 lastFrameLoaded;
    u8 palBank;
    bool useFemale;
    u32 rgb24;
};

struct DrawEntity {
    int sortY;
    int screenX;
    int screenY;
    u16* gfx;
    u8 palBank;
    const char* tag;
    u8 tagColor;
};

static bool g_inited = false;
static bool g_active = false;

static u16* g_selfGfx = NULL;
static u16* g_npcGfx[NUM_NPCS];
static u16* g_remoteGfx[MAX_REMOTES];

static float g_selfX = ORIGIN_X;
static float g_selfY = ORIGIN_Y + 6.8f * PX_PER_UNIT;
static u8 g_selfDir = DIR_DOWN;
static u8 g_selfAnimStep = 0;
static u8 g_selfAnimTimer = 0;
static u8 g_selfLastFrame = 0xFF;
static bool g_selfMoving = false;
static bool g_wasMoving = false;
static int g_moveSendTimer = 0;
static int g_waterAnimTick = 0;
static u16 g_waterShimmerBase[4];

static RemotePlayer g_remotes[MAX_REMOTES];

static inline float world_to_px_x(float x) { return ORIGIN_X + x * PX_PER_UNIT; }
static inline float world_to_px_y(float z) { return ORIGIN_Y + z * PX_PER_UNIT; }
static inline float px_to_world_x(float px) { return (px - ORIGIN_X) / PX_PER_UNIT; }
static inline float px_to_world_z(float py) { return (py - ORIGIN_Y) / PX_PER_UNIT; }

static void copy_pal_volatile(volatile u16* dst, const u16* src, int count) {
    for (int i = 0; i < count; i++) {
        dst[i] = src[i];
    }
}

static bool is_solid_px(float px, float py) {
    int tx = (int)(px / 8.0f);
    int ty = (int)(py / 8.0f);
    if (tx < 0 || tx >= PLAZA_TILE_W || ty < 0 || ty >= PLAZA_TILE_H) return true;
    return PLAZA_COLLISION[ty * PLAZA_TILE_W + tx] != 0;
}

static bool can_stand_at(float px, float py) {
    if (is_solid_px(px - 5.0f, py - 4.0f)) return false;
    if (is_solid_px(px + 5.0f, py - 4.0f)) return false;
    if (is_solid_px(px - 5.0f, py + 2.0f)) return false;
    if (is_solid_px(px + 5.0f, py + 2.0f)) return false;
    return true;
}

static int pose_index_for_step(u8 dir, u8 animStep) {
    // 3 frames per direction: [idle, stepL, stepR]
    static const u8 CYCLE[4] = { 0, 1, 0, 2 };
    return (int)dir * 3 + CYCLE[animStep & 3];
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

static void draw_nametag(PrintConsole* con, int screenCenterX, int screenFootY, const char* text, u8 ansiColor) {
    if (!con || !text || !text[0]) return;
    int row = (screenFootY - 36) / 8;
    if (row < 1 || row > 20) return;

    int len = (int)strlen(text);
    if (len > 12) len = 12;
    int startX = (screenCenterX / 8) - (len / 2);
    if (startX < 0) startX = 0;
    if (startX + len > 32) startX = 32 - len;

    u8 pal = (ansiColor == 7) ? 15 : ansiColor;
    for (int i = 0; i < len; i++) {
        con_put_tag_char(con, startX + i, row, text[i], pal);
    }
}

static void send_self_move(bool isFinal) {
    int x10 = (int)lroundf(px_to_world_x(g_selfX) * 10.0f);
    int z10 = (int)lroundf(px_to_world_z(g_selfY) * 10.0f);
    net_send_line("WMOVE|%d|%d|%d", x10, z10, isFinal ? 1 : 0);
}

static void load_sprite_palettes() {
    volatile u16* sp = SPRITE_PALETTE;
    // Bank 0: Local player
    copy_pal_volatile(&sp[0 * 16], SPR_PLAYER_M_PAL, 16);
    // Banks 1..5: 5 Plaza NPCs
    for (int i = 0; i < NUM_NPCS; i++) {
        copy_pal_volatile(&sp[(1 + i) * 16], SPR_NPC_PALS[i], 16);
    }
    // Banks 6..13: Remote players (even M, odd F)
    for (int i = 0; i < 8; i++) {
        copy_pal_volatile(&sp[(6 + i) * 16], (i & 1) ? SPR_PLAYER_F_PAL : SPR_PLAYER_M_PAL, 16);
    }
}

void world_init() {
    if (g_inited) return;
    g_selfGfx = oamAllocateGfx(&oamMain, SpriteSize_32x32, SpriteColorFormat_16Color);
    for (int i = 0; i < NUM_NPCS; i++) {
        g_npcGfx[i] = oamAllocateGfx(&oamMain, SpriteSize_32x32, SpriteColorFormat_16Color);
        dmaCopyHalfWords(3, SPR_NPC_FRAMES[i], g_npcGfx[i], 512);
    }
    for (int i = 0; i < MAX_REMOTES; i++) {
        g_remoteGfx[i] = oamAllocateGfx(&oamMain, SpriteSize_32x32, SpriteColorFormat_16Color);
        memset(&g_remotes[i], 0, sizeof(RemotePlayer));
        g_remotes[i].lastFrameLoaded = 0xFF;
    }

    dmaCopyHalfWords(3, SPR_PLAYER_M_FRAMES[pose_index_for_step(DIR_DOWN, 0)], g_selfGfx, 512);
    g_selfLastFrame = (u8)pose_index_for_step(DIR_DOWN, 0);
    g_inited = true;
}

void world_enter(int bg2Id) {
    (void)bg2Id;
    if (!g_inited) world_init();
    g_active = true;

    // Clear any leftover sprite slots from Fishing/Eggs/Shop
    for (int i = 0; i < 24; i++) {
        oamClearSprite(&oamMain, i);
    }

    // Reconfigure BG2 as 512x512 Text4bpp at mapBase 24 (blocks 24..27), tileBase 4
    int id = bgInit(2, BgType_Text4bpp, BgSize_T_512x512, 24, 4);
    bgSetPriority(id, 2);

    dmaCopyHalfWords(3, PLAZA_TILES, bgGetGfxPtr(id), PLAZA_TILES_LEN);
    dmaCopyHalfWords(3, PLAZA_MAP, bgGetMapPtr(id), sizeof(PLAZA_MAP));

    volatile u16* bgPal = BG_PALETTE;
    for (int b = 0; b < 4; b++) {
        copy_pal_volatile(&bgPal[(10 + b) * 16], PLAZA_PALS[b], 16);
    }
    for (int i = 0; i < 4; i++) {
        g_waterShimmerBase[i] = PLAZA_PALS[2][12 + i];
    }

    load_sprite_palettes();

    // Ensure self gfx frame matches current pose
    int frameIdx = pose_index_for_step(g_selfDir, 0);
    dmaCopyHalfWords(3, SPR_PLAYER_M_FRAMES[frameIdx], g_selfGfx, 512);
    g_selfLastFrame = (u8)frameIdx;

    bgShow(id);
    bgUpdate();
}

void world_exit() {
    if (!g_active) return;
    g_active = false;
    for (int i = 0; i < 24; i++) {
        oamClearSprite(&oamMain, i);
    }
}

bool world_is_active() {
    return g_active;
}

void world_clear_players() {
    for (int i = 0; i < MAX_REMOTES; i++) {
        g_remotes[i].active = false;
        g_remotes[i].user[0] = '\0';
        g_remotes[i].lastFrameLoaded = 0xFF;
    }
}

void world_set_self(int x10, int z10) {
    float px = world_to_px_x(x10 / 10.0f);
    float py = world_to_px_y(z10 / 10.0f);
    if (px < 36.0f) px = 36.0f;
    if (px > PLAZA_MAP_W - 36.0f) px = PLAZA_MAP_W - 36.0f;
    if (py < 36.0f) py = 36.0f;
    if (py > PLAZA_MAP_H - 36.0f) py = PLAZA_MAP_H - 36.0f;
    if (can_stand_at(px, py)) {
        g_selfX = px;
        g_selfY = py;
    } else {
        g_selfX = ORIGIN_X;
        g_selfY = ORIGIN_Y + 6.8f * PX_PER_UNIT;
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

void world_upsert_player(const char* user, int x10, int z10, u32 rgb24) {
    if (!user || !user[0]) return;
    int idx = find_remote(user);
    if (idx < 0) {
        for (int i = 0; i < MAX_REMOTES; i++) {
            if (!g_remotes[i].active) {
                idx = i;
                break;
            }
        }
        if (idx < 0) return;
        RemotePlayer& rp = g_remotes[idx];
        memset(&rp, 0, sizeof(RemotePlayer));
        rp.active = true;
        strncpy(rp.user, user, sizeof(rp.user) - 1);
        rp.x = rp.tx = world_to_px_x(x10 / 10.0f);
        rp.y = rp.ty = world_to_px_y(z10 / 10.0f);
        rp.dir = DIR_DOWN;
        rp.lastFrameLoaded = 0xFF;
        rp.palBank = (u8)(6 + (idx & 7));
        rp.useFemale = ((idx & 1) != 0);
        rp.rgb24 = rgb24;
    } else {
        RemotePlayer& rp = g_remotes[idx];
        rp.tx = world_to_px_x(x10 / 10.0f);
        rp.ty = world_to_px_y(z10 / 10.0f);
        rp.rgb24 = rgb24;
    }
}

void world_move_player(const char* user, int x10, int z10) {
    int idx = find_remote(user);
    if (idx < 0) {
        world_upsert_player(user, x10, z10, 0xBB86FC);
        return;
    }
    g_remotes[idx].tx = world_to_px_x(x10 / 10.0f);
    g_remotes[idx].ty = world_to_px_y(z10 / 10.0f);
}

void world_remove_player(const char* user) {
    int idx = find_remote(user);
    if (idx >= 0) {
        g_remotes[idx].active = false;
        g_remotes[idx].user[0] = '\0';
        g_remotes[idx].lastFrameLoaded = 0xFF;
    }
}

static void interact_nearest() {
    float bestDist = 48.0f;
    const char* msg = NULL;
    u8 col = 6;

    for (int i = 0; i < NUM_NPCS; i++) {
        float nx = world_to_px_x(PLAZA_NPCS[i].x);
        float ny = world_to_px_y(PLAZA_NPCS[i].z);
        float dist = hypotf(g_selfX - nx, g_selfY - ny);
        if (dist < bestDist) {
            bestDist = dist;
            msg = PLAZA_NPCS[i].dialogue;
            col = PLAZA_NPCS[i].color;
        }
    }

    if (!msg) {
        float dGate = hypotf(g_selfX - world_to_px_x(0.0f), g_selfY - world_to_px_y(-8.2f));
        float dPier = hypotf(g_selfX - world_to_px_x(-8.7f), g_selfY - world_to_px_y(-5.0f));
        float dFnt  = hypotf(g_selfX - ORIGIN_X, g_selfY - ORIGIN_Y);
        if (dGate < 44.0f) { msg = "North Gate: Room Portal"; col = 5; }
        else if (dPier < 52.0f) { msg = "NW Pier: Tap Fish to cast"; col = 6; }
        else if (dFnt < 50.0f) { msg = "Hreniuc Plaza Fountain"; col = 4; }
    }

    if (msg) {
        sfx_play("CLICK");
        sdui_set_status_line(msg, col);
    }
}

void world_update(u32 keysDownMask, u32 keysHeldMask, int bg2Id, PrintConsole* topCon) {
    if (!g_active) return;

    // 1. Local player movement (D-pad walk, hold B sprint, wall-sliding collision)
    float speed = (keysHeldMask & KEY_B) ? 2.6f : 1.6f;
    float dx = 0.0f, dy = 0.0f;
    if (keysHeldMask & KEY_LEFT)  { dx -= speed; g_selfDir = DIR_LEFT; }
    if (keysHeldMask & KEY_RIGHT) { dx += speed; g_selfDir = DIR_RIGHT; }
    if (keysHeldMask & KEY_UP)    { dy -= speed; g_selfDir = DIR_UP; }
    if (keysHeldMask & KEY_DOWN)  { dy += speed; g_selfDir = DIR_DOWN; }

    g_selfMoving = (dx != 0.0f || dy != 0.0f);
    if (g_selfMoving) {
        float tryX = g_selfX + dx;
        if (can_stand_at(tryX, g_selfY)) g_selfX = tryX;
        float tryY = g_selfY + dy;
        if (can_stand_at(g_selfX, tryY)) g_selfY = tryY;

        u8 stepRate = (keysHeldMask & KEY_B) ? 5 : 8;
        if (++g_selfAnimTimer >= stepRate) {
            g_selfAnimTimer = 0;
            g_selfAnimStep = (u8)((g_selfAnimStep + 1) & 3);
        }

        if (++g_moveSendTimer >= 6) {
            g_moveSendTimer = 0;
            send_self_move(false);
        }
    } else {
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

    int selfFrame = pose_index_for_step(g_selfDir, g_selfAnimStep);
    if (selfFrame != g_selfLastFrame) {
        dmaCopyHalfWords(3, SPR_PLAYER_M_FRAMES[selfFrame], g_selfGfx, 512);
        g_selfLastFrame = (u8)selfFrame;
    }

    // 2. Smooth interpolation + walk animation for remote players
    for (int i = 0; i < MAX_REMOTES; i++) {
        RemotePlayer& rp = g_remotes[i];
        if (!rp.active) continue;
        float rdx = rp.tx - rp.x;
        float rdy = rp.ty - rp.y;
        float dist = hypotf(rdx, rdy);
        if (dist > 1.2f) {
            float step = (dist > 48.0f) ? dist : (dist * 0.25f);
            if (step < 0.8f) step = 0.8f;
            if (step > dist) step = dist;
            rp.x += (rdx / dist) * step;
            rp.y += (rdy / dist) * step;
            if (fabsf(rdx) > fabsf(rdy)) rp.dir = (rdx < 0) ? DIR_LEFT : DIR_RIGHT;
            else rp.dir = (rdy < 0) ? DIR_UP : DIR_DOWN;
            if (++rp.animTimer >= 8) {
                rp.animTimer = 0;
                rp.animStep = (u8)((rp.animStep + 1) & 3);
            }
        } else {
            rp.x = rp.tx;
            rp.y = rp.ty;
            rp.animStep = 0;
            rp.animTimer = 0;
        }
        int rFrame = pose_index_for_step(rp.dir, rp.animStep);
        if (rFrame != rp.lastFrameLoaded) {
            const u8* src = rp.useFemale ? SPR_PLAYER_F_FRAMES[rFrame] : SPR_PLAYER_M_FRAMES[rFrame];
            dmaCopyHalfWords(3, src, g_remoteGfx[i], 512);
            rp.lastFrameLoaded = (u8)rFrame;
        }
    }

    // 3. Hardware BG2 camera scroll centered on player
    int camX = (int)(g_selfX - 128.0f);
    int camY = (int)(g_selfY - 96.0f);
    if (camX < 0) camX = 0;
    if (camX > PLAZA_MAP_W - 256) camX = PLAZA_MAP_W - 256;
    if (camY < 0) camY = 0;
    if (camY > PLAZA_MAP_H - 192) camY = PLAZA_MAP_H - 192;
    bgSetScroll(bg2Id, camX, camY);
    bgUpdate();

    // 4. Gentle water shimmer palette cycling on BG2 bank 12 slots 12..15
    g_waterAnimTick++;
    if ((g_waterAnimTick % 20) == 0) {
        volatile u16* bgPal = BG_PALETTE;
        int shift = (g_waterAnimTick / 20) & 3;
        for (int i = 0; i < 4; i++) {
            bgPal[12 * 16 + 12 + i] = g_waterShimmerBase[(i + shift) & 3];
        }
    }

    // 5. Gather visible entities, Y-sort (lower Y behind higher Y -> draw ascending or OAM priority)
    // On DS OAM, lower OAM index draws ON TOP of higher OAM index.
    // So sort descending by sortY: frontmost (largest sortY) gets OAM slot 0!
    DrawEntity list[MAX_ENTITIES];
    int nEnt = 0;

    list[nEnt++] = { (int)g_selfY, (int)g_selfX - camX, (int)g_selfY - camY, g_selfGfx, 0, NULL, 7 };

    for (int i = 0; i < NUM_NPCS; i++) {
        int sx = (int)world_to_px_x(PLAZA_NPCS[i].x) - camX;
        int sy = (int)world_to_px_y(PLAZA_NPCS[i].z) - camY;
        if (sx < -24 || sx > 280 || sy < -8 || sy > 224) continue;
        list[nEnt++] = { (int)world_to_px_y(PLAZA_NPCS[i].z), sx, sy, g_npcGfx[i], (u8)(1 + i), PLAZA_NPCS[i].name, PLAZA_NPCS[i].color };
    }

    for (int i = 0; i < MAX_REMOTES; i++) {
        if (!g_remotes[i].active) continue;
        int sx = (int)g_remotes[i].x - camX;
        int sy = (int)g_remotes[i].y - camY;
        if (sx < -24 || sx > 280 || sy < -8 || sy > 224) continue;
        list[nEnt++] = { (int)g_remotes[i].y, sx, sy, g_remoteGfx[i], g_remotes[i].palBank, g_remotes[i].user, 6 };
    }

    for (int i = 0; i < nEnt - 1; i++) {
        for (int j = i + 1; j < nEnt; j++) {
            if (list[j].sortY > list[i].sortY) {
                DrawEntity tmp = list[i];
                list[i] = list[j];
                list[j] = tmp;
            }
        }
    }

    for (int i = 0; i < nEnt; i++) {
        int ox = list[i].screenX - 16;
        int oy = list[i].screenY - 28;
        oamSet(
            &oamMain,
            i,
            ox,
            oy,
            1,                  // priority 1: behind BG0 text (0), in front of BG2 world (2)
            list[i].palBank,
            SpriteSize_32x32,
            SpriteColorFormat_16Color,
            list[i].gfx,
            -1,
            false,
            false,
            false,
            false,
            false
        );
    }
    for (int i = nEnt; i < MAX_ENTITIES; i++) {
        oamClearSprite(&oamMain, i);
    }

    // 6. Floating nametags on BG0 (rows 1..20)
    clear_top_playfield_text(topCon);
    for (int i = 0; i < nEnt; i++) {
        if (list[i].tag && list[i].tag[0]) {
            draw_nametag(topCon, list[i].screenX, list[i].screenY, list[i].tag, list[i].tagColor);
        }
    }
}

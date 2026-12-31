#include "sdui.hpp"
#include "kbd.hpp"
#include "net.hpp"
#include "sfx.hpp"
#include "sprites.hpp"
#include "storage.hpp"
#include "world.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui_tiles.h"
#include "studio_font.h"
#include "scene_plaza_day.h"
#include "scene_plaza_night.h"
#include "scene_maplewood.h"
#include "scene_aurora.h"
#include "scene_cave.h"
#include "scene_incubator_idle.h"
#include "scene_incubator_ready.h"
#include "scene_shop.h"

static const int MAX_TABS = 6;
static const int MAX_BTNS = 20;
static const int MAX_BARS = 6;
static const int MAX_LBLS = 8;
static const int CHAT_CAP = 64;
static const int CHAT_ROWS = 20; // screen rows 2..21
static const int LINE_LEN = 36;
static const int INPUT_CAP = 120;

static const u8 TAB_X[MAX_TABS] = { 0, 6, 11, 16, 21, 26 };
static const u8 TAB_W[MAX_TABS] = { 6, 5,  5,  5,  5,  6 };

struct SduiTab {
    char id[20];
    char label[10];
    bool active;
    bool badge;
};

struct SduiBtn {
    char id[24];
    u8 x, y, w, h;
    u8 color;
    bool enabled;
    char label[32];
};

struct SduiBar {
    u8 x, y, w, color, pct;
    char label[32];
};

struct SduiLbl {
    u8 x, y, w, color;
    bool center;
    char text[36];
};

static PrintConsole g_topCon;
static PrintConsole g_subCon;
static int g_topBg1 = -1;
static int g_topBg2 = -1;
static int g_subBg1 = -1;

static SduiTab g_tabs[MAX_TABS];
static SduiBtn g_btns[MAX_BTNS];
static int g_btnCount = 0;
static SduiBar g_bars[MAX_BARS];
static int g_barCount = 0;
static SduiLbl g_lbls[MAX_LBLS];
static int g_lblCount = 0;

static char g_subHintText[LINE_LEN] = "Up/Dn:List L/R:Bar A:Use B:Back";
static u8 g_subHintColor = 6;
static u16 g_upRepeatFrames = 0;
static u16 g_downRepeatFrames = 0;

static char g_hdrText[LINE_LEN];
static u8 g_hdrColor = 7;

static char g_chatLines[CHAT_CAP][LINE_LEN];
static u8 g_chatColors[CHAT_CAP];
static int g_chatHead = 0;
static int g_chatCount = 0;
static int g_chatScroll = 0;

static char g_viewLines[CHAT_ROWS][LINE_LEN];
static u8 g_viewColors[CHAT_ROWS];

static bool g_topIsView = false;
static bool g_worldEnabled = true;
static bool g_worldShowMap = true;
static bool g_kbdVisible = true;
static bool g_authenticated = false;

static inline bool is_world_view_live() {
    return g_authenticated && !g_topIsView && g_worldEnabled && g_worldShowMap;
}
static bool g_logoutRequested = false;
static char g_savedToken[96];
static char g_lastError[96];

static char g_toastText[LINE_LEN];
static u8 g_toastColor = 6;
static int g_toastFrames = 0;

static char g_inputBuf[INPUT_CAP + 1];
static int g_inputLen = 0;

// Sprint 3 polish state
static char g_activeScene[24] = "NONE";
static bool g_isFishingScene = false;
static u16 g_sceneCycleBase[4];
static int g_animTick = 0;
static int g_fadeFrames = 0;
static int g_pressedBtnIdx = -1;
static int g_pressedFrames = 0;

// -----------------------------------------------------------------------------
// Low-level tile & palette helpers
// -----------------------------------------------------------------------------

static void sanitize_scroll_regs() {
    REG_BG0HOFS_SUB = 0; REG_BG0VOFS_SUB = 0;
    REG_BG1HOFS_SUB = 0; REG_BG1VOFS_SUB = 0;
    REG_BG2HOFS_SUB = 0; REG_BG2VOFS_SUB = 0;
    REG_BG3HOFS_SUB = 0; REG_BG3VOFS_SUB = 0;

    REG_BG0HOFS = 0; REG_BG0VOFS = 0;
    REG_BG1HOFS = 0; REG_BG1VOFS = 0;
    REG_BG2HOFS = 0; REG_BG2VOFS = 0;
    REG_BG3HOFS = 0; REG_BG3VOFS = 0;
}

static void init_ui_palettes(volatile u16* palPtr) {
    // Palette indices 1..7 are used by ui_tiles.png:
    //   1 = fill, 2 = sheen, 3 = lower/pressed, 4 = border rim,
    //   5 = track/frosted fill, 6 = bar fill, 7 = bar gleam
    // Palette indices 14..15 are used by studio_font.png:
    //   14 = drop shadow, 15 = text glyph color
    // On sub screen, banks 0, 9, 10 belong to the custom keyboard (never touch them here!).
    // Parameter MUST be volatile so GCC -O2 never lowers writes into memcpy (strb is ignored by DS Palette RAM).
    const u16 fills[9][7] = {
        { 0, 0, 0, 0, 0, 0, 0 }, // 0 unused
        // 1 danger (#cf6679)
        { RGB15(10,4,6),  RGB15(18,8,11),  RGB15(7,3,4),  RGB15(26,12,15), RGB15(4,2,3), RGB15(25,11,14), RGB15(29,17,19) },
        // 2 positive emerald-teal
        { RGB15(2,10,9),  RGB15(5,18,16),  RGB15(1,7,6),  RGB15(2,26,23),  RGB15(1,4,4), RGB15(3,24,20),  RGB15(12,29,26) },
        // 3 gold (#ffb74d)
        { RGB15(11,8,3),  RGB15(20,14,5),  RGB15(7,5,2),  RGB15(30,21,8),  RGB15(4,3,1), RGB15(29,20,7),  RGB15(31,26,14) },
        // 4 primary accent (#bb86fc violet)
        { RGB15(8,5,14),  RGB15(15,10,23), RGB15(5,3,10), RGB15(23,16,31), RGB15(3,2,6), RGB15(21,14,30), RGB15(26,21,31) },
        // 5 mythic radiant violet
        { RGB15(11,5,16), RGB15(19,10,26), RGB15(7,3,11), RGB15(26,15,31), RGB15(4,2,7), RGB15(24,13,30), RGB15(28,19,31) },
        // 6 secondary accent (#03dac6 teal)
        { RGB15(2,9,10),  RGB15(4,17,18),  RGB15(1,6,7),  RGB15(1,27,25),  RGB15(1,4,5), RGB15(1,25,23),  RGB15(11,30,29) },
        // 7 elevated neutral (#1e1e26, bumped slightly for DSi LCD visibility)
        { RGB15(5,5,7),   RGB15(8,8,11),   RGB15(3,3,5),  RGB15(11,11,15), RGB15(2,2,3), RGB15(17,17,22), RGB15(23,23,28) },
        // 8 recessed dark glass (#14141a, bumped slightly for DSi LCD visibility)
        { RGB15(3,3,4),   RGB15(5,5,7),    RGB15(2,2,3),  RGB15(7,7,10),   RGB15(2,2,3), RGB15(11,11,15), RGB15(15,15,20) },
    };

    for (int p = 1; p <= 8; p++) {
        for (int k = 0; k < 7; k++) {
            palPtr[p * 16 + 1 + k] = fills[p][k];
        }
        palPtr[p * 16 + 14] = RGB15(1, 1, 2); // crisp dark drop shadow
    }

    // Crisp hreniuc.net text glyph colors (slot 15)
    palPtr[1 * 16 + 15]  = RGB15(29, 15, 18); // danger rose
    palPtr[2 * 16 + 15]  = RGB15(10, 29, 25); // emerald-teal
    palPtr[3 * 16 + 15]  = RGB15(31, 24, 11); // warm gold
    palPtr[4 * 16 + 15]  = RGB15(24, 18, 31); // brand violet
    palPtr[5 * 16 + 15]  = RGB15(27, 17, 31); // mythic violet
    palPtr[6 * 16 + 15]  = RGB15(10, 29, 28); // brand teal
    palPtr[7 * 16 + 15]  = RGB15(30, 30, 31); // primary white (#f4f4f6)
    palPtr[8 * 16 + 15]  = RGB15(18, 18, 21); // secondary muted gray (#9494a3)
    palPtr[15 * 16 + 14] = RGB15(1, 1, 2);
    palPtr[15 * 16 + 15] = RGB15(30, 30, 31); // primary white (#f4f4f6)
}

static inline u8 box_pal_for_color(u8 color) {
    if (color == 0) return 8;
    if (color <= 7) return color;
    return 7;
}

static inline u8 text_pal_for_color(u8 color) {
    if (color == 0) return 8;
    if (color == 7) return 15;
    if (color <= 7) return color;
    if (color <= 15) return color;
    return 15;
}

static inline void set_bg_tile(int bgId, int x, int y, u16 tile, u8 pal) {
    if (bgId < 0 || x < 0 || x >= 32 || y < 0 || y >= 32) return;
    u16* map = bgGetMapPtr(bgId);
    map[y * 32 + x] = (u16)(((pal & 0xF) << 12) | (tile & 0x3FF));
}

static void clear_bg_rows(int bgId, int yStart, int yEnd) {
    if (bgId < 0) return;
    volatile u16* map = bgGetMapPtr(bgId);
    for (int y = yStart; y <= yEnd; y++) {
        if (y < 0 || y >= 24) continue;
        for (int x = 0; x < 32; x++) {
            map[y * 32 + x] = 0;
        }
    }
}

static void draw_9slice_box(int bgId, int x, int y, int w, int h, u8 color, u16 baseTile) {
    if (bgId < 0 || w <= 0 || h <= 0) return;
    u8 pal = box_pal_for_color(color);

    if (h == 1) {
        for (int dx = 0; dx < w; dx++) {
            u16 tile = (dx == 0) ? 10 : ((dx == w - 1) ? 12 : 11);
            set_bg_tile(bgId, x + dx, y, tile, pal);
        }
        return;
    }

    for (int dy = 0; dy < h; dy++) {
        int ry = y + dy;
        if (ry < 0 || ry >= 24) continue;
        int rowOffset = (dy == 0) ? 0 : ((dy == h - 1) ? 6 : 3);
        for (int dx = 0; dx < w; dx++) {
            int rx = x + dx;
            if (rx < 0 || rx >= 32) continue;
            int colOffset = (dx == 0) ? 0 : ((dx == w - 1) ? 2 : 1);
            set_bg_tile(bgId, rx, ry, (u16)(baseTile + rowOffset + colOffset), pal);
        }
    }
}

static void fill_strip(int bgId, int y, u8 color, u16 tile) {
    if (bgId < 0 || y < 0 || y >= 24) return;
    u8 pal = box_pal_for_color(color);
    for (int x = 0; x < 32; x++) {
        set_bg_tile(bgId, x, y, tile, pal);
    }
}

static inline void con_put_char(PrintConsole* con, int x, int y, char c, u8 pal) {
    if (!con || !con->fontBgMap || x < 0 || x >= 32 || y < 0 || y >= 24) return;
    unsigned char uc = (unsigned char)c;
    if (uc < 32 || uc > 126) uc = ' ';
    u16 tile = (u16)(uc + con->fontCharOffset - con->font.asciiOffset);
    con->fontBgMap[y * 32 + x] = (u16)(((pal & 0xF) << 12) | (tile & 0x3FF));
}

static void con_clear_row(PrintConsole* con, int y) {
    if (!con || !con->fontBgMap || y < 0 || y >= 24) return;
    u16 blank = (u16)((15 << 12) | ((' ' + con->fontCharOffset - con->font.asciiOffset) & 0x3FF));
    for (int x = 0; x < 32; x++) {
        con->fontBgMap[y * 32 + x] = blank;
    }
}

static void con_write_row(PrintConsole* con, int x, int y, int width, u8 ansiColor, const char* text) {
    if (!con || y < 0 || y >= 24 || width <= 0) return;
    u8 pal = text_pal_for_color(ansiColor);
    int len = text ? (int)strlen(text) : 0;
    for (int i = 0; i < width; i++) {
        if (x + i < 0 || x + i >= 32) continue;
        char c = (i < len) ? text[i] : ' ';
        con_put_char(con, x + i, y, c, pal);
    }
}

static void con_write_centered(PrintConsole* con, int x, int y, int width, u8 ansiColor, const char* text) {
    if (!con || y < 0 || y >= 24 || width <= 0) return;
    u8 pal = text_pal_for_color(ansiColor);
    int len = text ? (int)strlen(text) : 0;
    if (len > width) len = width;
    int pad = (width - len) / 2;
    for (int i = 0; i < width; i++) {
        if (x + i < 0 || x + i >= 32) continue;
        char c = ' ';
        if (i >= pad && i < pad + len) c = text[i - pad];
        con_put_char(con, x + i, y, c, pal);
    }
}

static void copy_str(char* dst, size_t dstSize, const char* src) {
    if (!dst || dstSize == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

static char* next_token(char*& cursor) {
    if (!cursor) return NULL;
    char* start = cursor;
    char* sep = strchr(cursor, '|');
    if (sep) {
        *sep = '\0';
        cursor = sep + 1;
    } else {
        cursor = NULL;
    }
    return start;
}

// -----------------------------------------------------------------------------
// Scene backdrop management + subtle hardware blend & fade
// -----------------------------------------------------------------------------

static void update_top_blend() {
    if (strcmp(g_activeScene, "NONE") != 0) {
        REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG1 | BLEND_DST_BG2 | BLEND_DST_BACKDROP;
        REG_BLDALPHA = 11 | (5 << 8);
    } else {
        REG_BLDCNT = BLEND_NONE;
    }
}

static void refresh_top_scene_card() {
    if (strcmp(g_activeScene, "NONE") != 0) {
        // Frosted dark panel on rows 2..20 behind readable VLINE text
        draw_9slice_box(g_topBg1, 0, 2, 32, 19, 8, 41);
        clear_bg_rows(g_topBg1, 21, 21);
    } else {
        clear_bg_rows(g_topBg1, 2, 21);
    }
    update_top_blend();
}

static void apply_scene(const char* sceneId);
static void draw_header();
static void draw_chat_rows();
static void draw_view_rows();
static void draw_toast_row();
static void draw_input_row();

static void draw_chat_ticker() {
    if (!g_authenticated || !is_world_view_live()) return;
    int rowsToDraw = (g_toastFrames > 0 && g_toastText[0]) ? 1 : 2;
    for (int i = 0; i < rowsToDraw; i++) {
        int screenRow = 21 + i;
        int offsetFromEnd = (rowsToDraw == 2) ? (1 - i) : 0;
        fill_strip(g_topBg1, screenRow, 8, 40);
        if (offsetFromEnd < g_chatCount) {
            int idx = (g_chatHead - 1 - offsetFromEnd + CHAT_CAP) % CHAT_CAP;
            con_write_row(&g_topCon, 0, screenRow, 32, g_chatColors[idx], g_chatLines[idx]);
        } else {
            con_clear_row(&g_topCon, screenRow);
        }
    }
}

static void sync_top_world_mode() {
    bool want = is_world_view_live();
    if (want && !world_is_active()) {
        clear_bg_rows(g_topBg1, 1, 20);
        for (int r = 1; r <= 20; r++) con_clear_row(&g_topCon, r);
        bgHide(g_topBg2);
        bgUpdate();
        world_enter(g_topBg2);
        g_fadeFrames = 0;
        REG_BLDY = 0;
        REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG1 | BLEND_DST_BG0 | BLEND_DST_BACKDROP;
        REG_BLDALPHA = 11 | (5 << 8);
        draw_header();
        draw_chat_ticker();
        draw_toast_row();
        draw_input_row();
    } else if (!want && world_is_active()) {
        world_exit();
        g_topBg2 = bgInit(2, BgType_Text4bpp, BgSize_T_256x256, 28, 4);
        bgSetPriority(g_topBg2, 2);
        bgSetScroll(g_topBg2, 0, 0);
        bgHide(g_topBg2);
        bgUpdate();
        if (g_authenticated) {
            refresh_top_scene_card();
            draw_header();
            if (g_topIsView) {
                char prevScene[sizeof(g_activeScene)];
                memcpy(prevScene, g_activeScene, sizeof(prevScene));
                prevScene[sizeof(prevScene) - 1] = '\0';
                copy_str(g_activeScene, sizeof(g_activeScene), "__RELOAD__");
                apply_scene(prevScene);
                draw_view_rows();
            } else {
                draw_chat_rows();
            }
            draw_toast_row();
            draw_input_row();
        }
    }
}

static void apply_scene(const char* sceneId) {
    const char* target = (sceneId && sceneId[0]) ? sceneId : "NONE";
    if (strcmp(g_activeScene, target) == 0) return;

    if (is_world_view_live()) {
        copy_str(g_activeScene, sizeof(g_activeScene), target);
        g_isFishingScene = false;
        return;
    }

    const void* tiles = NULL;
    const void* map = NULL;
    u32 mapLen = 0;
    const void* pal = NULL;
    bool fishing = false;

    if (strcmp(target, "PLAZA_DAY") == 0) {
        tiles = scene_plaza_dayTiles; map = scene_plaza_dayMap; mapLen = scene_plaza_dayMapLen; pal = scene_plaza_dayPal; fishing = true;
    } else if (strcmp(target, "PLAZA_NIGHT") == 0) {
        tiles = scene_plaza_nightTiles; map = scene_plaza_nightMap; mapLen = scene_plaza_nightMapLen; pal = scene_plaza_nightPal; fishing = true;
    } else if (strcmp(target, "MAPLEWOOD") == 0) {
        tiles = scene_maplewoodTiles; map = scene_maplewoodMap; mapLen = scene_maplewoodMapLen; pal = scene_maplewoodPal; fishing = true;
    } else if (strcmp(target, "AURORA") == 0) {
        tiles = scene_auroraTiles; map = scene_auroraMap; mapLen = scene_auroraMapLen; pal = scene_auroraPal; fishing = true;
    } else if (strcmp(target, "CAVE") == 0) {
        tiles = scene_caveTiles; map = scene_caveMap; mapLen = scene_caveMapLen; pal = scene_cavePal; fishing = true;
    } else if (strcmp(target, "INCUBATOR_IDLE") == 0) {
        tiles = scene_incubator_idleTiles; map = scene_incubator_idleMap; mapLen = scene_incubator_idleMapLen; pal = scene_incubator_idlePal;
    } else if (strcmp(target, "INCUBATOR_READY") == 0) {
        tiles = scene_incubator_readyTiles; map = scene_incubator_readyMap; mapLen = scene_incubator_readyMapLen; pal = scene_incubator_readyPal;
    } else if (strcmp(target, "SHOP") == 0) {
        tiles = scene_shopTiles; map = scene_shopMap; mapLen = scene_shopMapLen; pal = scene_shopPal;
    }

    copy_str(g_activeScene, sizeof(g_activeScene), tiles ? target : "NONE");
    g_isFishingScene = fishing;

    if (tiles) {
        decompress(tiles, bgGetGfxPtr(g_topBg2), LZ77Vram);
        dmaCopy(map, bgGetMapPtr(g_topBg2), mapLen);
        dmaCopy(pal, &BG_PALETTE[10 * 16], 32);
        memcpy(g_sceneCycleBase, &BG_PALETTE[10 * 16 + 12], sizeof(g_sceneCycleBase));
        bgShow(g_topBg2);
        g_fadeFrames = 8;
    } else {
        bgHide(g_topBg2);
    }
    bgUpdate();
    if (g_authenticated) refresh_top_scene_card();
}

// -----------------------------------------------------------------------------
// Rendering
// -----------------------------------------------------------------------------

static void draw_header() {
    fill_strip(g_topBg1, 0, 4, 39);
    con_write_row(&g_topCon, 0, 0, 32, g_hdrColor, g_hdrText);

    if (is_world_view_live()) return;
    con_clear_row(&g_topCon, 1);
    if (!g_topIsView && g_chatScroll > 0) {
        char ind[48];
        snprintf(ind, sizeof(ind), "--- scrolled +%d (DOWN:new) ---", g_chatScroll);
        con_write_row(&g_topCon, 0, 1, 32, 3, ind);
    }
}

static void draw_chat_rows() {
    int visible = CHAT_ROWS;
    int maxScroll = g_chatCount > visible ? (g_chatCount - visible) : 0;
    if (g_chatScroll > maxScroll) g_chatScroll = maxScroll;
    if (g_chatScroll < 0) g_chatScroll = 0;

    int startIdx = g_chatCount - visible - g_chatScroll;
    if (startIdx < 0) startIdx = 0;

    for (int row = 0; row < visible; row++) {
        int lineOffset = startIdx + row;
        int screenRow = 2 + row;
        if (lineOffset < g_chatCount) {
            int oldest = (g_chatHead - g_chatCount + CHAT_CAP) % CHAT_CAP;
            int idx = (oldest + lineOffset) % CHAT_CAP;
            con_write_row(&g_topCon, 0, screenRow, 32, g_chatColors[idx], g_chatLines[idx]);
        } else {
            con_clear_row(&g_topCon, screenRow);
        }
    }
}

static void draw_view_row(int row) {
    if (row < 0 || row >= CHAT_ROWS) return;
    con_write_row(&g_topCon, 0, 2 + row, 32, g_viewColors[row], g_viewLines[row]);
}

static void draw_view_rows() {
    for (int row = 0; row < CHAT_ROWS; row++) {
        draw_view_row(row);
    }
}

static void draw_toast_row() {
    if (g_toastFrames > 0 && g_toastText[0]) {
        fill_strip(g_topBg1, 22, g_toastColor, 39);
        con_write_row(&g_topCon, 0, 22, 32, 7, g_toastText);
    } else if (is_world_view_live()) {
        draw_chat_ticker();
    } else {
        clear_bg_rows(g_topBg1, 22, 22);
        con_clear_row(&g_topCon, 22);
    }
}

static void draw_input_row() {
    fill_strip(g_topBg1, 23, 8, 40);
    if (!g_authenticated) {
        con_clear_row(&g_topCon, 23);
        return;
    }
    if (!net_is_connected()) {
        con_write_row(&g_topCon, 0, 23, 32, 1, "Disconnected - Press A Reconnect");
        return;
    }
    if (g_kbdVisible) {
        char line[33];
        const char* show = g_inputBuf;
        if (g_inputLen > 30) show = g_inputBuf + (g_inputLen - 30);
        snprintf(line, sizeof(line), "> %.30s", show);
        if (is_world_view_live() && g_inputLen == 0) {
            con_write_row(&g_topCon, 0, 23, 32, 6, "> D-Pad:Walk L/R:Bar X:Use Y:Inv");
        } else {
            con_write_row(&g_topCon, 0, 23, 32, 7, line);
        }

        int subRow = KBD_INPUT_ROW;
        fill_strip(g_subBg1, subRow, 8, 40);
        con_write_row(&g_subCon, 0, subRow, 32, 7, line);
    } else {
        con_write_row(&g_topCon, 0, 23, 32, g_subHintColor, g_subHintText);
    }
}

static void draw_tab_bar() {
    clear_bg_rows(g_subBg1, 0, 2);
    for (int r = 0; r <= 2; r++) con_clear_row(&g_subCon, r);

    for (int i = 0; i < MAX_TABS; i++) {
        if (!g_tabs[i].id[0]) continue;
        u8 x = TAB_X[i];
        u8 w = TAB_W[i];
        u8 bgColor = g_tabs[i].active ? 4 : 8;
        u8 fgColor = g_tabs[i].active ? 7 : 0;
        u8 pal = box_pal_for_color(bgColor);

        for (int dx = 0; dx < w; dx++) {
            u16 topT = (dx == 0) ? 22 : ((dx == w - 1) ? 24 : 23);
            u16 midT = (dx == 0) ? 50 : ((dx == w - 1) ? 52 : 51);
            u16 botT = (dx == 0) ? 53 : ((dx == w - 1) ? 55 : 54);
            set_bg_tile(g_subBg1, x + dx, 0, topT, pal);
            set_bg_tile(g_subBg1, x + dx, 1, midT, pal);
            set_bg_tile(g_subBg1, x + dx, 2, botT, pal);
        }
        con_write_centered(&g_subCon, x, 1, w, fgColor, g_tabs[i].label);
        if (g_tabs[i].badge) {
            con_put_char(&g_subCon, x + w - 1, 0, '*', text_pal_for_color(3));
        }
    }
}

static void draw_button_state(const SduiBtn& b, bool pressed) {
    int limitRow = g_kbdVisible ? KBD_INPUT_ROW : 24;
    if (b.y >= limitRow) return;
    int maxH = b.h;
    if (b.y + maxH > limitRow) maxH = limitRow - b.y;
    if (maxH <= 0) return;

    u8 bgColor = b.enabled ? b.color : 8;
    u8 fgColor = pressed ? 7 : (b.enabled ? 7 : 0);
    u16 baseTile = pressed ? 13 : 1;
    draw_9slice_box(g_subBg1, b.x, b.y, b.w, maxH, bgColor, baseTile);

    for (int dy = 0; dy < maxH; dy++) {
        con_write_row(&g_subCon, b.x, b.y + dy, b.w, fgColor, "");
    }
    if (strncmp(b.id, "hb_slot_", 8) == 0 && maxH >= 4) {
        // Hotbar slots show ONLY the counter in the bottom-right corner OVER the 32x32 sprite
        if (b.label[0]) {
            int len = (int)strlen(b.label);
            if (len > b.w - 1) len = b.w - 1;
            int startX = b.x + b.w - 1 - len;
            if (startX < b.x) startX = b.x;
            con_write_row(&g_subCon, startX, b.y + maxH - 2, len, 7, b.label);
        }
    } else {
        int labelRow = b.y + (maxH - 1) / 2;
        con_write_centered(&g_subCon, b.x, labelRow, b.w, fgColor, b.label);
    }
}

static void draw_lbl(const SduiLbl& l) {
    int limitRow = g_kbdVisible ? KBD_INPUT_ROW : 24;
    if (l.y >= limitRow || l.w == 0) return;
    if (l.center) con_write_centered(&g_subCon, l.x, l.y, l.w, l.color, l.text);
    else con_write_row(&g_subCon, l.x, l.y, l.w, l.color, l.text);
}

static void draw_bar(const SduiBar& bar) {
    int limitRow = g_kbdVisible ? KBD_INPUT_ROW : 24;
    if (bar.y >= limitRow || bar.w < 3) return;

    u8 pal = box_pal_for_color(bar.color);
    int innerTiles = (int)bar.w - 2;
    int totalPx = innerTiles * 8;
    int pct = bar.pct > 100 ? 100 : bar.pct;
    int filledPx = (totalPx * pct + 50) / 100;

    clear_bg_rows(g_subBg1, bar.y, bar.y);
    con_clear_row(&g_subCon, bar.y);

    set_bg_tile(g_subBg1, bar.x, bar.y, 28, pal);
    for (int i = 0; i < innerTiles; i++) {
        int segPx = filledPx - i * 8;
        if (segPx < 0) segPx = 0;
        if (segPx > 8) segPx = 8;
        set_bg_tile(g_subBg1, bar.x + 1 + i, bar.y, (u16)(29 + segPx), pal);
    }
    set_bg_tile(g_subBg1, bar.x + bar.w - 1, bar.y, 38, pal);

    int afterX = bar.x + bar.w;
    int rem = 32 - afterX;
    if (bar.label[0] && rem > 1) {
        char lbl[33];
        snprintf(lbl, sizeof(lbl), " %s", bar.label);
        con_write_row(&g_subCon, afterX, bar.y, rem, 7, lbl);
    }
}

static void clear_sub_body() {
    int startRow = g_tabs[0].id[0] ? 3 : 0;
    int endRow = g_kbdVisible ? (KBD_INPUT_ROW - 1) : 23;
    clear_bg_rows(g_subBg1, startRow, endRow);
    for (int r = startRow; r <= endRow; r++) con_clear_row(&g_subCon, r);
}

static void redraw_sub_body() {
    clear_sub_body();
    for (int i = 0; i < g_btnCount; i++) {
        draw_button_state(g_btns[i], i == g_pressedBtnIdx && g_pressedFrames > 0);
    }
    for (int i = 0; i < g_barCount; i++) {
        draw_bar(g_bars[i]);
    }
    for (int i = 0; i < g_lblCount; i++) {
        draw_lbl(g_lbls[i]);
    }
}

// -----------------------------------------------------------------------------
// Public lifecycle
// -----------------------------------------------------------------------------

void sdui_init() {
    sanitize_scroll_regs();

    videoSetMode(MODE_0_3D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);

    // Wipe leftover VRAM / palettes from TWiLight Menu++ / nds-bootstrap
    dmaFillWords(0, BG_GFX, 128 * 1024);
    dmaFillWords(0, BG_GFX_SUB, 128 * 1024);
    dmaFillHalfWords(0, BG_PALETTE, 512);
    dmaFillHalfWords(0, BG_PALETTE_SUB, 512);

    ConsoleFont studioFont;
    studioFont.gfx = (u16*)studio_fontTiles;
    studioFont.pal = NULL;
    studioFont.numColors = 0;
    studioFont.bpp = 4;
    studioFont.asciiOffset = 0;
    studioFont.numChars = 128;
    studioFont.convertSingleColor = false;

    // Top Screen: BG0 3D hardware world, BG1 9-slice UI (map 29, tile 1), BG2 2D scene (map 28, tile 4), BG3 text (map 30, tile 0)
    consoleInit(&g_topCon, 3, BgType_Text4bpp, BgSize_T_256x256, 30, 0, true, false);
    consoleSetFont(&g_topCon, &studioFont);
    bgSetPriority(g_topCon.bgId, 0);

    g_topBg1 = bgInit(1, BgType_Text4bpp, BgSize_T_256x256, 29, 1);
    bgSetPriority(g_topBg1, 1);
    dmaCopy(ui_tilesTiles, bgGetGfxPtr(g_topBg1), ui_tilesTilesLen);
    clear_bg_rows(g_topBg1, 0, 23);

    g_topBg2 = bgInit(2, BgType_Text4bpp, BgSize_T_256x256, 28, 4);
    bgSetPriority(g_topBg2, 2);
    bgHide(g_topBg2);
    bgHide(0);

    init_ui_palettes(BG_PALETTE);
    BG_PALETTE[0] = RGB15(1, 1, 2); // #09090c
    BG_PALETTE[14] = RGB15(1, 1, 2);
    BG_PALETTE[15] = RGB15(30, 30, 31);

    // Bottom Screen: BG0 text (prio 0, topmost over 32x32 sprites), BG1 9-slice UI (prio 2), BG3 Custom Keyboard (prio 3)
    consoleInit(&g_subCon, 0, BgType_Text4bpp, BgSize_T_256x256, 29, 4, false, false);
    consoleSetFont(&g_subCon, &studioFont);
    bgSetPriority(g_subCon.bgId, 0);

    g_subBg1 = bgInitSub(1, BgType_Text4bpp, BgSize_T_256x256, 28, 5);
    bgSetPriority(g_subBg1, 2);
    dmaCopy(ui_tilesTiles, bgGetGfxPtr(g_subBg1), ui_tilesTilesLen);
    clear_bg_rows(g_subBg1, 0, 23);

    init_ui_palettes(BG_PALETTE_SUB);
    kbd_init();

    g_kbdVisible = true;
    bgUpdate();

    consoleSelect(&g_topCon);

    memset(g_tabs, 0, sizeof(g_tabs));
    memset(g_btns, 0, sizeof(g_btns));
    memset(g_bars, 0, sizeof(g_bars));
    memset(g_lbls, 0, sizeof(g_lbls));
    g_lblCount = 0;
    memset(g_chatLines, 0, sizeof(g_chatLines));
    memset(g_viewLines, 0, sizeof(g_viewLines));
    g_hdrText[0] = '\0';
    g_savedToken[0] = '\0';
    g_lastError[0] = '\0';
    g_toastText[0] = '\0';
    g_inputBuf[0] = '\0';
    g_logoutRequested = false;
}

void sdui_select_top_console() {
    consoleSelect(&g_topCon);
}

void sdui_show_boot_screen() {
    world_exit();
    g_worldEnabled = true;
    g_worldShowMap = true;
    g_authenticated = false;
    g_btnCount = 0;
    g_barCount = 0;
    g_lblCount = 0;
    g_pressedBtnIdx = -1;
    g_pressedFrames = 0;
    apply_scene("NONE");
    sprites_clear_screen(true);
    sprites_clear_screen(false);
    clear_bg_rows(g_topBg1, 0, 23);
    clear_bg_rows(g_subBg1, 0, 23);
    for (int r = 0; r < 24; r++) con_clear_row(&g_subCon, r);
    consoleSelect(&g_topCon);
    consoleClear();
    sdui_set_kbd(true);
}

void sdui_prepare_session_screen() {
    clear_bg_rows(g_topBg1, 0, 23);
    for (int r = 0; r < 24; r++) con_clear_row(&g_topCon, r);
    sync_top_world_mode();
    if (!is_world_view_live()) {
        refresh_top_scene_card();
        draw_header();
        if (g_topIsView) draw_view_rows();
        else draw_chat_rows();
        draw_toast_row();
        draw_input_row();
        g_fadeFrames = 8;
    }
    if (g_tabs[0].id[0]) {
        draw_tab_bar();
    }
    redraw_sub_body();
}

void sdui_reset_auth() {
    g_authenticated = false;
    g_lastError[0] = '\0';
}

bool sdui_is_authenticated() {
    return g_authenticated;
}

const char* sdui_get_saved_token() {
    return g_savedToken;
}

void sdui_set_saved_token(const char* tok) {
    copy_str(g_savedToken, sizeof(g_savedToken), tok ? tok : "");
}

const char* sdui_get_last_error() {
    return g_lastError;
}

void sdui_clear_last_error() {
    g_lastError[0] = '\0';
}

bool sdui_consume_logout_request() {
    if (!g_logoutRequested) return false;
    g_logoutRequested = false;
    return true;
}

void sdui_set_kbd(bool show) {
    g_kbdVisible = show;
    if (show) {
        clear_bg_rows(g_subBg1, KBD_FIRST_ROW, 23);
        for (int r = KBD_FIRST_ROW; r < 24; r++) con_clear_row(&g_subCon, r);
        kbd_show();
    } else {
        kbd_hide();
    }
    if (g_authenticated) {
        redraw_sub_body();
        draw_input_row();
    }
}

void sdui_draw_login_prompt(const char* prompt, const char* value, bool mask) {
    int inputRow = KBD_INPUT_ROW;
    int promptRow = inputRow - 1;
    if (promptRow < 0) return;

    clear_bg_rows(g_subBg1, promptRow, inputRow);
    con_clear_row(&g_subCon, promptRow);
    con_clear_row(&g_subCon, inputRow);

    if (prompt && prompt[0]) {
        con_write_row(&g_subCon, 0, promptRow, 32, 6, prompt);
    }

    char display[33];
    int len = value ? (int)strlen(value) : 0;
    if (len > 30) len = 30;
    display[0] = '>';
    display[1] = ' ';
    for (int i = 0; i < len; i++) {
        display[2 + i] = mask ? '*' : value[i];
    }
    display[2 + len] = '\0';

    fill_strip(g_subBg1, inputRow, 8, 40);
    con_write_row(&g_subCon, 0, inputRow, 32, 7, display);
}

void sdui_set_status_line(const char* text, u8 color) {
    copy_str(g_toastText, sizeof(g_toastText), text ? text : "");
    g_toastColor = color;
    g_toastFrames = 180;
    if (g_authenticated) {
        draw_toast_row();
        draw_input_row();
    }
}

// -----------------------------------------------------------------------------
// Opcode parser (preserves literal '|' in trailing free-form text/label field)
// -----------------------------------------------------------------------------

static void push_chat_line(u8 color, const char* text) {
    int idx = g_chatHead;
    copy_str(g_chatLines[idx], LINE_LEN, text ? text : "");
    g_chatColors[idx] = color;
    g_chatHead = (g_chatHead + 1) % CHAT_CAP;
    if (g_chatCount < CHAT_CAP) {
        g_chatCount++;
    } else if (g_chatScroll > 0 && g_chatScroll < CHAT_CAP - CHAT_ROWS) {
        g_chatScroll++;
    }
    if (g_authenticated && !g_topIsView) {
        if (is_world_view_live()) {
            draw_chat_ticker();
        } else {
            draw_chat_rows();
            if (g_chatScroll > 0) draw_header();
        }
    }
}

void sdui_handle_line(const char* rawLine) {
    if (!rawLine || !rawLine[0]) return;

    char buf[2048];
    copy_str(buf, sizeof(buf), rawLine);
    char* cur = buf;
    char* op = next_token(cur);
    if (!op) return;

    if (strcmp(op, "PONG") == 0) {
        return;
    }

    if (strcmp(op, "OK") == 0) {
        char* what = next_token(cur);
        if (what && strcmp(what, "LOGIN") == 0) {
            if (cur && cur[0]) {
                copy_str(g_savedToken, sizeof(g_savedToken), cur);
                storage_save_token(g_savedToken);
            }
            bool wasAuth = g_authenticated;
            g_authenticated = true;
            g_lastError[0] = '\0';
            if (!wasAuth) {
                sdui_prepare_session_screen();
            }
        }
        return;
    }

    if (strcmp(op, "LOGOUT") == 0) {
        g_logoutRequested = true;
        return;
    }

    if (strcmp(op, "ERR") == 0) {
        const char* msg = cur ? cur : "Error";
        copy_str(g_lastError, sizeof(g_lastError), msg);
        sfx_play("ERR");
        if (g_authenticated) {
            copy_str(g_toastText, sizeof(g_toastText), msg);
            g_toastColor = 1;
            g_toastFrames = 240;
            draw_toast_row();
        }
        return;
    }

    if (strcmp(op, "HDR") == 0) {
        char* colStr = next_token(cur);
        g_hdrColor = colStr ? (u8)atoi(colStr) : 7;
        copy_str(g_hdrText, sizeof(g_hdrText), cur ? cur : "");
        if (g_authenticated) draw_header();
        return;
    }

    if (strcmp(op, "MODE") == 0) {
        const char* mode = cur ? cur : "CHAT";
        g_topIsView = (strcmp(mode, "VIEW") == 0);
        if (g_authenticated) {
            sync_top_world_mode();
            if (!is_world_view_live()) {
                draw_header();
                if (g_topIsView) draw_view_rows();
                else draw_chat_rows();
            }
        }
        return;
    }

    if (strcmp(op, "WMODE") == 0) {
        g_worldEnabled = (cur && atoi(cur) != 0);
        if (g_authenticated) sync_top_world_mode();
        return;
    }

    if (strcmp(op, "WFISH") == 0) {
        char* actStr = next_token(cur);
        bool active = actStr && (atoi(actStr) != 0);
        int yaw1000 = (cur && cur[0]) ? atoi(cur) : 0;
        world_set_fishing(active, yaw1000);
        return;
    }

    if (strcmp(op, "HINT") == 0) {
        char* colStr = next_token(cur);
        g_subHintColor = colStr ? (u8)atoi(colStr) : 6;
        copy_str(g_subHintText, sizeof(g_subHintText), cur ? cur : "");
        if (g_authenticated && !g_kbdVisible) draw_input_row();
        return;
    }

    if (strcmp(op, "WZONE") == 0) {
        if (cur && cur[0]) world_set_zone(atoi(cur));
        return;
    }

    if (strcmp(op, "WVEINS") == 0) {
        if (cur && cur[0]) world_set_veins_mask((u8)atoi(cur));
        return;
    }

    if (strcmp(op, "WCLR") == 0) {
        world_clear_players();
        return;
    }

    if (strcmp(op, "WSELF") == 0) {
        char* xStr = next_token(cur);
        char* zStr = next_token(cur);
        bool force = (cur && cur[0] && atoi(cur) != 0);
        if (xStr && zStr) world_set_self(atoi(xStr), atoi(zStr), force);
        return;
    }

    if (strcmp(op, "WPLY") == 0) {
        char* uStr = next_token(cur);
        char* xStr = next_token(cur);
        char* zStr = next_token(cur);
        if (!uStr || !xStr || !zStr) return;
        u32 rgb = (cur && cur[0]) ? (u32)strtoul(cur, NULL, 16) : 0xBB86FC;
        world_upsert_player(uStr, atoi(xStr), atoi(zStr), rgb);
        return;
    }

    if (strcmp(op, "WPOS") == 0) {
        char* uStr = next_token(cur);
        char* xStr = next_token(cur);
        if (!uStr || !xStr || !cur) return;
        world_move_player(uStr, atoi(xStr), atoi(cur));
        return;
    }

    if (strcmp(op, "WREM") == 0) {
        if (cur && cur[0]) world_remove_player(cur);
        return;
    }

    if (strcmp(op, "WAVT") == 0) {
        // WAVT|<target>|<skinHex>|<hairIdx>,<hairHex>|<eyeIdx>,<eyeHex>,<mouthIdx>,<browIdx>,<cheekIdx>|<hatIdx>,<glassIdx>,<beardIdx>,<earIdx>|<h100>,<w100>|<accentHex>
        char* target = next_token(cur);
        char* skinStr = next_token(cur);
        char* hairStr = next_token(cur);
        char* faceStr = next_token(cur);
        char* accStr  = next_token(cur);
        char* sizeStr = next_token(cur);
        char* colStr  = cur;
        if (!target || !target[0] || !skinStr || !hairStr || !faceStr || !accStr || !sizeStr) return;

        AvatarConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.skinRgb = (u32)strtoul(skinStr, NULL, 16) & 0xFFFFFFu;
        cfg.hairRgb = 0x2b2420u;
        cfg.eyeRgb = 0x15151du;
        cfg.accentRgb = (colStr && colStr[0]) ? ((u32)strtoul(colStr, NULL, 16) & 0xFFFFFFu) : 0xbb86fcu;
        cfg.bodyHeight100 = 100;
        cfg.bodyWidth100 = 100;

        char* comma = strchr(hairStr, ',');
        int hIdx = atoi(hairStr);
        if (hIdx >= 0 && hIdx < AV_HAIR_COUNT) cfg.hairStyle = (u8)hIdx;
        if (comma && comma[1]) cfg.hairRgb = (u32)strtoul(comma + 1, NULL, 16) & 0xFFFFFFu;

        int eyeI = 0, mouthI = 0, browI = 0, cheekI = 0;
        unsigned long eyeHex = 0x15151dul;
        if (sscanf(faceStr, "%d,%lx,%d,%d,%d", &eyeI, &eyeHex, &mouthI, &browI, &cheekI) >= 1) {
            if (eyeI >= 0 && eyeI < AV_EYE_COUNT) cfg.eyeStyle = (u8)eyeI;
            cfg.eyeRgb = (u32)(eyeHex & 0xFFFFFFul);
            if (mouthI >= 0 && mouthI < AV_MOUTH_COUNT) cfg.mouthStyle = (u8)mouthI;
            if (browI >= 0 && browI < AV_BROW_COUNT) cfg.browStyle = (u8)browI;
            if (cheekI >= 0 && cheekI < AV_CHEEK_COUNT) cfg.cheekStyle = (u8)cheekI;
        }

        int hatI = 0, glassI = 0, beardI = 0, earI = 0;
        if (sscanf(accStr, "%d,%d,%d,%d", &hatI, &glassI, &beardI, &earI) >= 1) {
            if (hatI >= 0 && hatI < AV_HAT_COUNT) cfg.hatStyle = (u8)hatI;
            if (glassI >= 0 && glassI < AV_GLASS_COUNT) cfg.glassesStyle = (u8)glassI;
            if (beardI >= 0 && beardI < AV_BEARD_COUNT) cfg.beardStyle = (u8)beardI;
            if (earI >= 0 && earI < AV_EAR_COUNT) cfg.earringStyle = (u8)earI;
        }

        int h100 = 100, w100 = 100;
        if (sscanf(sizeStr, "%d,%d", &h100, &w100) >= 1) {
            if (h100 < 75) h100 = 75;
            if (h100 > 135) h100 = 135;
            if (w100 < 70) w100 = 70;
            if (w100 > 145) w100 = 145;
            cfg.bodyHeight100 = (u8)h100;
            cfg.bodyWidth100 = (u8)w100;
        }

        world_set_avatar(target, cfg);
        return;
    }

    if (strcmp(op, "SCENE") == 0) {
        apply_scene(cur ? cur : "NONE");
        return;
    }

    if (strcmp(op, "BGM") == 0) {
        sfx_set_bgm(cur ? cur : "OFF");
        return;
    }

    if (strcmp(op, "SPR_CLR") == 0) {
        bool top = !(cur && cur[0] == 'B');
        if (top && world_is_active()) return;
        sprites_clear_screen(top);
        return;
    }

    if (strcmp(op, "SPR") == 0) {
        char* scrStr = next_token(cur);
        char* slotStr = next_token(cur);
        char* xStr = next_token(cur);
        char* yStr = next_token(cur);
        if (!scrStr || !slotStr || !xStr || !yStr) return;
        bool top = (scrStr[0] != 'B');
        if (top && world_is_active()) return;
        sprites_set(top, atoi(slotStr), atoi(xStr), atoi(yStr), cur ? cur : "NONE");
        return;
    }

    if (strcmp(op, "SPR_DATA") == 0) {
        char* idStr = next_token(cur);
        char* palStr = next_token(cur);
        if (!idStr || !palStr || !cur) return;
        sprites_store_dynamic(idStr, palStr, cur);
        return;
    }

    if (strcmp(op, "CCLR") == 0) {
        memset(g_chatLines, 0, sizeof(g_chatLines));
        g_chatHead = 0;
        g_chatCount = 0;
        g_chatScroll = 0;
        if (g_authenticated && !g_topIsView) {
            if (is_world_view_live()) {
                draw_chat_ticker();
            } else {
                draw_header();
                draw_chat_rows();
            }
        }
        return;
    }

    if (strcmp(op, "CHAT") == 0) {
        char* colStr = next_token(cur);
        u8 col = colStr ? (u8)atoi(colStr) : 7;
        push_chat_line(col, cur ? cur : "");
        return;
    }

    if (strcmp(op, "VCLR") == 0) {
        memset(g_viewLines, 0, sizeof(g_viewLines));
        memset(g_viewColors, 0, sizeof(g_viewColors));
        if (g_authenticated && g_topIsView) draw_view_rows();
        return;
    }

    if (strcmp(op, "VLINE") == 0) {
        char* rowStr = next_token(cur);
        char* colStr = next_token(cur);
        int row = rowStr ? atoi(rowStr) : -1;
        u8 col = colStr ? (u8)atoi(colStr) : 7;
        if (row >= 0 && row < CHAT_ROWS) {
            g_viewColors[row] = col;
            copy_str(g_viewLines[row], LINE_LEN, cur ? cur : "");
            if (g_authenticated && g_topIsView) draw_view_row(row);
        }
        return;
    }

    if (strcmp(op, "KBD") == 0) {
        bool show = (cur && atoi(cur) != 0);
        sdui_set_kbd(show);
        return;
    }

    if (strcmp(op, "CLR") == 0) {
        g_btnCount = 0;
        g_barCount = 0;
        g_lblCount = 0;
        g_pressedBtnIdx = -1;
        g_pressedFrames = 0;
        if (g_authenticated) {
            clear_sub_body();
            if (g_kbdVisible) draw_input_row();
        }
        return;
    }

    if (strcmp(op, "LBL") == 0) {
        // LBL|<x>|<y>|<w>|<color>|<center 0/1>|<text>
        char* xStr = next_token(cur);
        char* yStr = next_token(cur);
        char* wStr = next_token(cur);
        char* colStr = next_token(cur);
        char* ctrStr = next_token(cur);
        if (!xStr || !yStr || !wStr || !colStr || !ctrStr) return;

        u8 lx = (u8)atoi(xStr);
        u8 ly = (u8)atoi(yStr);
        int found = -1;
        for (int i = 0; i < g_lblCount; i++) {
            if (g_lbls[i].x == lx && g_lbls[i].y == ly) {
                found = i;
                break;
            }
        }
        if (found < 0) {
            if (g_lblCount >= MAX_LBLS) return;
            found = g_lblCount++;
        }
        SduiLbl& l = g_lbls[found];
        l.x = lx;
        l.y = ly;
        l.w = (u8)atoi(wStr);
        l.color = (u8)atoi(colStr);
        l.center = (atoi(ctrStr) != 0);
        copy_str(l.text, sizeof(l.text), cur ? cur : "");
        if (g_authenticated) draw_lbl(l);
        return;
    }

    if (strcmp(op, "TAB") == 0) {
        char* idxStr = next_token(cur);
        char* actStr = next_token(cur);
        char* badStr = next_token(cur);
        char* idStr = next_token(cur);
        int idx = idxStr ? atoi(idxStr) : -1;
        if (idx >= 0 && idx < MAX_TABS) {
            g_tabs[idx].active = actStr ? (atoi(actStr) != 0) : false;
            g_tabs[idx].badge = badStr ? (atoi(badStr) != 0) : false;
            copy_str(g_tabs[idx].id, sizeof(g_tabs[idx].id), idStr ? idStr : "");
            copy_str(g_tabs[idx].label, sizeof(g_tabs[idx].label), cur ? cur : "");
            if (g_authenticated) draw_tab_bar();
        }
        return;
    }

    if (strcmp(op, "BTN") == 0) {
        char* idStr = next_token(cur);
        char* xStr = next_token(cur);
        char* yStr = next_token(cur);
        char* wStr = next_token(cur);
        char* hStr = next_token(cur);
        char* colStr = next_token(cur);
        char* enStr = next_token(cur);
        if (!idStr || !xStr || !yStr || !wStr || !hStr || !colStr || !enStr) return;

        int found = -1;
        for (int i = 0; i < g_btnCount; i++) {
            if (strcmp(g_btns[i].id, idStr) == 0) {
                found = i;
                break;
            }
        }
        if (found < 0) {
            if (g_btnCount >= MAX_BTNS) return;
            found = g_btnCount++;
        }
        SduiBtn& b = g_btns[found];
        copy_str(b.id, sizeof(b.id), idStr);
        b.x = (u8)atoi(xStr);
        b.y = (u8)atoi(yStr);
        b.w = (u8)atoi(wStr);
        b.h = (u8)atoi(hStr);
        b.color = (u8)atoi(colStr);
        b.enabled = (atoi(enStr) != 0);
        copy_str(b.label, sizeof(b.label), cur ? cur : "");
        if (g_authenticated) {
            draw_button_state(b, found == g_pressedBtnIdx && g_pressedFrames > 0);
        }
        return;
    }

    if (strcmp(op, "BAR") == 0) {
        char* xStr = next_token(cur);
        char* yStr = next_token(cur);
        char* wStr = next_token(cur);
        char* colStr = next_token(cur);
        char* pctStr = next_token(cur);
        if (!xStr || !yStr || !wStr || !colStr || !pctStr) return;

        u8 bx = (u8)atoi(xStr);
        u8 by = (u8)atoi(yStr);
        int found = -1;
        for (int i = 0; i < g_barCount; i++) {
            if (g_bars[i].x == bx && g_bars[i].y == by) {
                found = i;
                break;
            }
        }
        if (found < 0) {
            if (g_barCount >= MAX_BARS) return;
            found = g_barCount++;
        }
        SduiBar& bar = g_bars[found];
        bar.x = bx;
        bar.y = by;
        bar.w = (u8)atoi(wStr);
        bar.color = (u8)atoi(colStr);
        int p = atoi(pctStr);
        if (p < 0) p = 0;
        if (p > 100) p = 100;
        bar.pct = (u8)p;
        copy_str(bar.label, sizeof(bar.label), cur ? cur : "");
        if (g_authenticated) draw_bar(bar);
        return;
    }

    if (strcmp(op, "TOAST") == 0) {
        char* colStr = next_token(cur);
        g_toastColor = colStr ? (u8)atoi(colStr) : 6;
        copy_str(g_toastText, sizeof(g_toastText), cur ? cur : "");
        g_toastFrames = 180;
        if (g_authenticated) draw_toast_row();
        return;
    }

    if (strcmp(op, "SFX") == 0) {
        const char* cue = cur ? cur : "";
        sfx_play(cue);
        sprites_on_sfx(cue);
        return;
    }

    if (g_authenticated) {
        push_chat_line(7, rawLine);
    }
}

void sdui_tick() {
    g_animTick++;

    if (g_toastFrames > 0) {
        g_toastFrames--;
        if (g_toastFrames == 0) {
            g_toastText[0] = '\0';
            if (g_authenticated) draw_toast_row();
        }
    }

    // Release tactile pressed button state after brief visual press
    if (g_pressedFrames > 0) {
        g_pressedFrames--;
        if (g_pressedFrames == 0 && g_pressedBtnIdx >= 0 && g_pressedBtnIdx < g_btnCount) {
            draw_button_state(g_btns[g_pressedBtnIdx], false);
            g_pressedBtnIdx = -1;
        }
    }

    // Smooth 8-frame hardware fade on scene transitions (skipped while live world is active)
    if (g_fadeFrames > 0) {
        if (world_is_active()) {
            g_fadeFrames = 0;
            REG_BLDY = 0;
        } else {
            g_fadeFrames--;
            if (g_fadeFrames == 0) {
                update_top_blend();
                REG_BLDY = 0;
            } else {
                REG_BLDCNT = BLEND_FADE_BLACK | BLEND_SRC_BG0 | BLEND_SRC_BG1 | BLEND_SRC_BG2 | BLEND_SRC_BG3 | BLEND_SRC_SPRITE | BLEND_SRC_BACKDROP;
                REG_BLDY = g_fadeFrames * 2;
            }
        }
    }

    if (!world_is_active()) {
        // Gentle 60 FPS palette cycling on scene shimmer colors (slots 12..15)
        if (strcmp(g_activeScene, "NONE") != 0 && (g_animTick % 16) == 0) {
            int shift = (g_animTick / 16) & 3;
            for (int i = 0; i < 4; i++) {
                BG_PALETTE[10 * 16 + 12 + i] = g_sceneCycleBase[(i + shift) & 3];
            }
        }
        sprites_tick(g_activeScene, g_isFishingScene);
    }
}

// -----------------------------------------------------------------------------
// Input (edge-triggered stylus + shoulder buttons + D-pad + keyboard)
// -----------------------------------------------------------------------------

void sdui_update_input(u32 keysDownMask) {
    if (!g_authenticated) return;

    if (keysDownMask & KEY_TOUCH) {
        touchPosition tp;
        touchRead(&tp);
        int tx = tp.px / 8;
        int ty = tp.py / 8;
        int limitRow = g_kbdVisible ? KBD_INPUT_ROW : 24;
        bool handled = false;

        if (ty < limitRow) {
            for (int i = 0; i < g_btnCount; i++) {
                const SduiBtn& b = g_btns[i];
                if (b.enabled && tx >= b.x && tx < b.x + b.w && ty >= b.y && ty < b.y + b.h) {
                    g_pressedBtnIdx = i;
                    g_pressedFrames = 6;
                    draw_button_state(b, true);
                    sfx_play("CLICK");
                    net_send_line("TAP|%s", b.id);
                    handled = true;
                    break;
                }
            }
        }

        if (!handled && ty <= 2 && g_tabs[0].id[0]) {
            for (int i = 0; i < MAX_TABS; i++) {
                if (g_tabs[i].id[0] && tx >= TAB_X[i] && tx < TAB_X[i] + TAB_W[i]) {
                    sfx_play("CLICK");
                    net_send_line("TAP|%s", g_tabs[i].id);
                    break;
                }
            }
        }
    }

    if (keysDownMask & KEY_L) {
        sfx_play("CLICK");
        net_send_line("KEY|L");
    }
    if (keysDownMask & KEY_R) {
        sfx_play("CLICK");
        net_send_line("KEY|R");
    }

    if ((keysDownMask & KEY_SELECT) && !g_topIsView && g_worldEnabled) {
        sfx_play("CLICK");
        g_worldShowMap = !g_worldShowMap;
        sync_top_world_mode();
        sdui_set_status_line(g_worldShowMap ? "Plaza World (SELECT: Chat Log)" : "Chat Log (SELECT: Plaza World)", 6);
    }

    if (is_world_view_live()) {
        g_upRepeatFrames = 0;
        g_downRepeatFrames = 0;
        if (keysDownMask & KEY_X) {
            sfx_play("CLICK");
            net_send_line("KEY|X");
        }
        if (keysDownMask & KEY_Y) {
            sfx_play("CLICK");
            net_send_line("KEY|Y");
        }
        world_update(keysDownMask, keysHeld(), g_topBg2, &g_topCon);
    } else {
        u32 held = keysHeld();
        if (g_topIsView) {
            bool fireUp = (keysDownMask & KEY_UP) != 0;
            bool fireDown = (keysDownMask & KEY_DOWN) != 0;
            if (held & KEY_UP) {
                if (++g_upRepeatFrames >= 18 && ((g_upRepeatFrames - 18) % 5 == 0)) fireUp = true;
            } else {
                g_upRepeatFrames = 0;
            }
            if (held & KEY_DOWN) {
                if (++g_downRepeatFrames >= 18 && ((g_downRepeatFrames - 18) % 5 == 0)) fireDown = true;
            } else {
                g_downRepeatFrames = 0;
            }

            if (fireUp) {
                sfx_play("CLICK");
                net_send_line("KEY|UP");
            }
            if (fireDown) {
                sfx_play("CLICK");
                net_send_line("KEY|DOWN");
            }
            if (keysDownMask & KEY_LEFT) net_send_line("KEY|LEFT");
            if (keysDownMask & KEY_RIGHT) net_send_line("KEY|RIGHT");
            if (keysDownMask & KEY_A) {
                sfx_play("CLICK");
                net_send_line("KEY|A");
            }
            if (keysDownMask & KEY_Y) {
                sfx_play("CLICK");
                net_send_line("KEY|Y");
            }
            if (keysDownMask & KEY_B) {
                sfx_play("CLICK");
                net_send_line("KEY|B");
            }
            if (keysDownMask & KEY_X) {
                sfx_play("CLICK");
                net_send_line("KEY|X");
            }
        } else {
            g_upRepeatFrames = 0;
            g_downRepeatFrames = 0;
            if (keysDownMask & KEY_UP) {
                int maxScroll = g_chatCount > CHAT_ROWS ? (g_chatCount - CHAT_ROWS) : 0;
                if (g_chatScroll < maxScroll) {
                    g_chatScroll++;
                    draw_header();
                    draw_chat_rows();
                }
            }
            if (keysDownMask & KEY_DOWN) {
                if (g_chatScroll > 0) {
                    g_chatScroll--;
                    draw_header();
                    draw_chat_rows();
                }
            }
        }
    }

    if (g_kbdVisible) {
        int key = kbd_update(keysDownMask, keysHeld());
        if (key == '\n') {
            if (g_inputLen > 0) {
                if (net_is_connected()) {
                    net_send_line("MSG|%s", g_inputBuf);
                    g_inputBuf[0] = '\0';
                    g_inputLen = 0;
                } else {
                    sdui_set_status_line("Offline - Press A to Reconnect", 1);
                }
                draw_input_row();
            }
        } else if (key == '\b') {
            if (g_inputLen > 0) {
                g_inputBuf[--g_inputLen] = '\0';
                draw_input_row();
            }
        } else if (key >= 32 && key <= 126 && g_inputLen < INPUT_CAP) {
            g_inputBuf[g_inputLen++] = (char)key;
            g_inputBuf[g_inputLen] = '\0';
            draw_input_row();
        }
    }
}

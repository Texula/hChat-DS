#include "sdui.hpp"
#include "net.hpp"
#include "sfx.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int MAX_TABS = 6;
static const int MAX_BTNS = 20;
static const int MAX_BARS = 6;
static const int CHAT_CAP = 64;
static const int CHAT_ROWS = 20; // screen rows 2..21
static const int LINE_LEN = 36;
static const int INPUT_CAP = 120;

static const u8 TAB_X[MAX_TABS] = { 0, 5, 10, 15, 20, 26 };
static const u8 TAB_W[MAX_TABS] = { 5, 5,  5,  5,  6,  6 };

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

static PrintConsole g_topCon;
static PrintConsole g_subCon;
static int g_topBg1 = -1;
static int g_subBg1 = -1;
static Keyboard* g_kb = NULL;

static inline int kbd_first_row() {
    if (g_kb && g_kb->offset_y < 0) {
        return (-g_kb->offset_y) / 8;
    }
    return 14; // defaultKeyboard occupies y=112..191 (rows 14..23)
}

static inline int kbd_input_row() {
    return kbd_first_row() - 1; // row 13, directly above the keyboard
}

static SduiTab g_tabs[MAX_TABS];
static SduiBtn g_btns[MAX_BTNS];
static int g_btnCount = 0;
static SduiBar g_bars[MAX_BARS];
static int g_barCount = 0;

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
static bool g_kbdVisible = true;
static bool g_authenticated = false;
static char g_savedToken[96];
static char g_lastError[96];

static char g_toastText[LINE_LEN];
static u8 g_toastColor = 6;
static int g_toastFrames = 0;

static char g_inputBuf[INPUT_CAP + 1];
static int g_inputLen = 0;

// -----------------------------------------------------------------------------
// Low-level tile & console helpers (collision-free with Keyboard on Palette 0)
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

static void init_box_tiles_and_palettes(u16* tilePtr, u16* palPtr) {
    // 4 simple 8x8 4bpp tiles (32 bytes each):
    // Tile 0: transparent (all 0)
    // Tile 1: solid fill (pixel index 1)
    // Tile 2: top bevel (row 0 = index 2, rows 1..7 = index 1)
    // Tile 3: bottom bevel (rows 0..6 = index 1, row 7 = index 3)
    u32* t = (u32*)tilePtr;
    for (int i = 0; i < 8; i++) t[i] = 0x00000000;          // tile 0
    for (int i = 0; i < 8; i++) t[8 + i] = 0x11111111;      // tile 1
    t[16] = 0x22222222;                                      // tile 2 row 0
    for (int i = 1; i < 8; i++) t[16 + i] = 0x11111111;     // tile 2 rows 1..7
    for (int i = 0; i < 7; i++) t[24 + i] = 0x11111111;     // tile 3 rows 0..6
    t[31] = 0x33333333;                                      // tile 3 row 7

    // Fill palette indices 1..3 for palettes 1..8 (leaving index 15 text glyphs
    // and palette 0 Keyboard untouched!)
    const u16 fills[9][3] = {
        { RGB15(0,0,0),   RGB15(0,0,0),   RGB15(0,0,0)  }, // 0 unused (keyboard)
        { RGB15(17,4,5),  RGB15(26,9,10), RGB15(9,2,2)  }, // 1 red
        { RGB15(4,14,7),  RGB15(9,22,12), RGB15(2,7,3)  }, // 2 green
        { RGB15(18,13,3), RGB15(26,21,8), RGB15(9,6,1)  }, // 3 yellow/amber
        { RGB15(4,9,20),  RGB15(9,16,28), RGB15(2,4,10) }, // 4 blue
        { RGB15(13,5,19), RGB15(21,11,27),RGB15(6,2,9)  }, // 5 purple/magenta
        { RGB15(3,13,17), RGB15(8,21,25), RGB15(1,6,9)  }, // 6 cyan/teal
        { RGB15(9,10,12), RGB15(15,17,20),RGB15(5,5,6)  }, // 7 slate/white-muted
        { RGB15(4,5,7),   RGB15(8,9,12),  RGB15(2,2,3)  }, // 8 dark slate (color 0)
    };

    for (int p = 1; p <= 8; p++) {
        palPtr[p * 16 + 1] = fills[p][0];
        palPtr[p * 16 + 2] = fills[p][1];
        palPtr[p * 16 + 3] = fills[p][2];
    }

    // Also give ANSI palette 8 a readable dim-gray text glyph color
    palPtr[8 * 16 + 15] = RGB15(16, 17, 19);
}

static inline u8 box_pal_for_color(u8 color) {
    if (color == 0) return 8;
    if (color <= 7) return color;
    return 7;
}

static inline u8 text_pal_for_color(u8 color, bool subScreen) {
    if (color == 0) return 8;
    if (color == 7) return 15; // crisp pure white
    if (color <= 7) return color;
    if (color <= 15) return color;
    return subScreen ? 15 : 15;
}

static inline void set_bg_tile(int bgId, int x, int y, u16 tile, u8 pal) {
    if (bgId < 0 || x < 0 || x >= 32 || y < 0 || y >= 32) return;
    u16* map = bgGetMapPtr(bgId);
    map[y * 32 + x] = (u16)(((pal & 0xF) << 12) | (tile & 0x3FF));
}

static void fill_bg_rect(int bgId, int x, int y, int w, int h, u8 color, bool bevel) {
    if (bgId < 0) return;
    u8 pal = box_pal_for_color(color);
    for (int dy = 0; dy < h; dy++) {
        int ry = y + dy;
        if (ry < 0 || ry >= 24) continue;
        u16 tile = 1;
        if (bevel && h >= 2) {
            if (dy == 0) tile = 2;
            else if (dy == h - 1) tile = 3;
        }
        for (int dx = 0; dx < w; dx++) {
            int rx = x + dx;
            if (rx < 0 || rx >= 32) continue;
            set_bg_tile(bgId, rx, ry, tile, pal);
        }
    }
}

static void clear_bg_rows(int bgId, int yStart, int yEnd) {
    if (bgId < 0) return;
    u16* map = bgGetMapPtr(bgId);
    for (int y = yStart; y <= yEnd; y++) {
        if (y < 0 || y >= 24) continue;
        for (int x = 0; x < 32; x++) {
            map[y * 32 + x] = 0;
        }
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

static void con_write_row(PrintConsole* con, int x, int y, int width, u8 ansiColor, const char* text, bool subScreen) {
    if (!con || y < 0 || y >= 24 || width <= 0) return;
    u8 pal = text_pal_for_color(ansiColor, subScreen);
    int len = text ? (int)strlen(text) : 0;
    for (int i = 0; i < width; i++) {
        if (x + i < 0 || x + i >= 32) continue;
        char c = (i < len) ? text[i] : ' ';
        con_put_char(con, x + i, y, c, pal);
    }
}

static void con_write_centered(PrintConsole* con, int x, int y, int width, u8 ansiColor, const char* text, bool subScreen) {
    if (!con || y < 0 || y >= 24 || width <= 0) return;
    u8 pal = text_pal_for_color(ansiColor, subScreen);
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
// Rendering
// -----------------------------------------------------------------------------

static void draw_header() {
    fill_bg_rect(g_topBg1, 0, 0, 32, 1, 4, false);
    con_write_row(&g_topCon, 0, 0, 32, g_hdrColor, g_hdrText, false);

    // Row 1 separator (or chat scroll indicator)
    con_clear_row(&g_topCon, 1);
    if (!g_topIsView && g_chatScroll > 0) {
        char ind[48];
        snprintf(ind, sizeof(ind), "--- scrolled +%d (DOWN:new) ---", g_chatScroll);
        con_write_row(&g_topCon, 0, 1, 32, 3, ind, false);
    } else {
        char sep[33];
        memset(sep, '-', 32);
        sep[32] = '\0';
        con_write_row(&g_topCon, 0, 1, 32, 0, sep, false);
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
            con_write_row(&g_topCon, 0, screenRow, 32, g_chatColors[idx], g_chatLines[idx], false);
        } else {
            con_clear_row(&g_topCon, screenRow);
        }
    }
}

static void draw_view_row(int row) {
    if (row < 0 || row >= CHAT_ROWS) return;
    con_write_row(&g_topCon, 0, 2 + row, 32, g_viewColors[row], g_viewLines[row], false);
}

static void draw_view_rows() {
    for (int row = 0; row < CHAT_ROWS; row++) {
        draw_view_row(row);
    }
}

static void draw_toast_row() {
    if (g_toastFrames > 0 && g_toastText[0]) {
        fill_bg_rect(g_topBg1, 0, 22, 32, 1, g_toastColor, false);
        con_write_row(&g_topCon, 0, 22, 32, 7, g_toastText, false);
    } else {
        clear_bg_rows(g_topBg1, 22, 22);
        con_clear_row(&g_topCon, 22);
    }
}

static void draw_input_row() {
    fill_bg_rect(g_topBg1, 0, 23, 32, 1, 8, false);
    if (!g_authenticated) {
        con_clear_row(&g_topCon, 23);
        return;
    }
    if (!net_is_connected()) {
        con_write_row(&g_topCon, 0, 23, 32, 1, "Disconnected - Press A Reconnect", false);
        return;
    }
    if (g_kbdVisible) {
        char line[33];
        const char* show = g_inputBuf;
        if (g_inputLen > 30) {
            show = g_inputBuf + (g_inputLen - 30);
        }
        snprintf(line, sizeof(line), "> %.30s", show);
        con_write_row(&g_topCon, 0, 23, 32, 7, line, false);

        int subRow = kbd_input_row();
        fill_bg_rect(g_subBg1, 0, subRow, 32, 1, 8, false);
        con_write_row(&g_subCon, 0, subRow, 32, 7, line, true);
    } else {
        con_write_row(&g_topCon, 0, 23, 32, 6, "L/R:Tabs  Stylus:Tap", false);
    }
}

static void draw_tab_bar() {
    clear_bg_rows(g_subBg1, 0, 2);
    for (int r = 0; r <= 2; r++) {
        con_clear_row(&g_subCon, r);
    }
    for (int i = 0; i < MAX_TABS; i++) {
        if (!g_tabs[i].id[0]) continue;
        u8 bgColor = g_tabs[i].active ? 4 : 8;
        u8 fgColor = g_tabs[i].active ? 7 : 6;
        fill_bg_rect(g_subBg1, TAB_X[i], 0, TAB_W[i], 3, bgColor, true);
        con_write_centered(&g_subCon, TAB_X[i], 1, TAB_W[i], fgColor, g_tabs[i].label, true);
        if (g_tabs[i].badge) {
            con_put_char(&g_subCon, TAB_X[i] + TAB_W[i] - 1, 0, '*', text_pal_for_color(3, true));
        }
    }
}

static void draw_button(const SduiBtn& b) {
    int limitRow = g_kbdVisible ? kbd_input_row() : 24;
    if (b.y >= limitRow) return;
    int maxH = b.h;
    if (b.y + maxH > limitRow) {
        maxH = limitRow - b.y;
    }
    if (maxH <= 0) return;

    u8 bgColor = b.enabled ? b.color : 8;
    u8 fgColor = b.enabled ? 7 : 0;
    fill_bg_rect(g_subBg1, b.x, b.y, b.w, maxH, bgColor, true);

    for (int dy = 0; dy < maxH; dy++) {
        con_write_row(&g_subCon, b.x, b.y + dy, b.w, fgColor, "", true);
    }
    int labelRow = b.y + (maxH / 2);
    if (maxH == 2) labelRow = b.y;
    con_write_centered(&g_subCon, b.x, labelRow, b.w, fgColor, b.label, true);
}

static void draw_bar(const SduiBar& bar) {
    int limitRow = g_kbdVisible ? kbd_input_row() : 24;
    if (bar.y >= limitRow) return;
    int inner = (int)bar.w - 2;
    if (inner < 2) inner = 2;
    int pct = bar.pct > 100 ? 100 : bar.pct;
    int filled = (inner * pct + 50) / 100;

    char line[33];
    int pos = 0;
    line[pos++] = '[';
    for (int i = 0; i < inner && pos < 31; i++) {
        line[pos++] = (i < filled) ? '#' : '.';
    }
    if (pos < 32) line[pos++] = ']';
    line[pos] = '\0';

    fill_bg_rect(g_subBg1, bar.x, bar.y, bar.w, 1, 8, false);
    con_write_row(&g_subCon, bar.x, bar.y, bar.w, bar.color, line, true);

    int afterX = bar.x + bar.w;
    int rem = 32 - afterX;
    if (bar.label[0] && rem > 1) {
        fill_bg_rect(g_subBg1, afterX, bar.y, rem, 1, 0, false);
        clear_bg_rows(g_subBg1, bar.y, bar.y);
        fill_bg_rect(g_subBg1, bar.x, bar.y, bar.w, 1, 8, false);
        char lbl[33];
        snprintf(lbl, sizeof(lbl), " %s", bar.label);
        con_write_row(&g_subCon, afterX, bar.y, rem, 7, lbl, true);
    }
}

static void clear_sub_body() {
    clear_bg_rows(g_subBg1, 3, 23);
    for (int r = 3; r <= 23; r++) {
        con_clear_row(&g_subCon, r);
    }
}

static void redraw_sub_body() {
    clear_sub_body();
    for (int i = 0; i < g_btnCount; i++) {
        draw_button(g_btns[i]);
    }
    for (int i = 0; i < g_barCount; i++) {
        draw_bar(g_bars[i]);
    }
}

// -----------------------------------------------------------------------------
// Public lifecycle
// -----------------------------------------------------------------------------

void sdui_init() {
    sanitize_scroll_regs();

    videoSetMode(MODE_0_2D);
    videoSetModeSub(MODE_0_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);

    // Wipe leftover VRAM / palettes from TWiLight Menu++ / nds-bootstrap
    dmaFillWords(0, BG_GFX, 128 * 1024);
    dmaFillWords(0, BG_GFX_SUB, 128 * 1024);
    dmaFillHalfWords(0, BG_PALETTE, 512);
    dmaFillHalfWords(0, BG_PALETTE_SUB, 512);

    // Top Screen: BG0 text console (mapBase 30, tileBase 0), BG1 bars (mapBase 29, tileBase 1)
    consoleInit(&g_topCon, 0, BgType_Text4bpp, BgSize_T_256x256, 30, 0, true, true);
    bgSetPriority(g_topCon.bgId, 0);
    g_topBg1 = bgInit(1, BgType_Text4bpp, BgSize_T_256x256, 29, 1);
    bgSetPriority(g_topBg1, 1);
    init_box_tiles_and_palettes(bgGetGfxPtr(g_topBg1), BG_PALETTE);
    clear_bg_rows(g_topBg1, 0, 23);

    // Bottom Screen init order preserves Keyboard on Palette 0:
    // 1. BG0 subCon (mapBase 29, tileBase 4 -> 64..72 KiB)
    consoleInit(&g_subCon, 0, BgType_Text4bpp, BgSize_T_256x256, 29, 4, false, true);
    bgSetPriority(g_subCon.bgId, 0);

    // 2. BG1 subBg1 (mapBase 28, tileBase 5 -> 80+ KiB)
    g_subBg1 = bgInitSub(1, BgType_Text4bpp, BgSize_T_256x256, 28, 5);
    bgSetPriority(g_subBg1, 1);
    clear_bg_rows(g_subBg1, 0, 23);

    // 3. BG3 Keyboard (mapBase 20..21 -> 40..44 KiB, tileBase 0 -> 0..27 KiB)
    g_kb = keyboardGetDefault();
    keyboardInit(g_kb, 3, BgType_Text4bpp, BgSize_T_256x512, 20, 0, false, true);
    g_kb->scrollSpeed = 0; // Must be set AFTER keyboardInit's internal memcpy
    bgSetPriority(g_kb->background, 2);

    // Clear unused rows (10..63) of the keyboard's 256x512 map so wrap-around rows stay blank
    u16* kbMap = bgGetMapPtr(g_kb->background);
    for (int i = 32 * 10; i < 32 * 64; i++) {
        kbMap[i] = 0;
    }

    // Apply box tiles & palettes 1..8 AFTER keyboardInit so Palette 0 stays intact
    init_box_tiles_and_palettes(bgGetGfxPtr(g_subBg1), BG_PALETTE_SUB);

    g_kbdVisible = true;
    keyboardShow();
    bgShow(g_kb->background);
    bgSetScroll(g_kb->background, g_kb->offset_x, g_kb->offset_y);
    bgUpdate();

    consoleSelect(&g_topCon);

    memset(g_tabs, 0, sizeof(g_tabs));
    memset(g_btns, 0, sizeof(g_btns));
    memset(g_bars, 0, sizeof(g_bars));
    memset(g_chatLines, 0, sizeof(g_chatLines));
    memset(g_viewLines, 0, sizeof(g_viewLines));
    g_hdrText[0] = '\0';
    g_savedToken[0] = '\0';
    g_lastError[0] = '\0';
    g_toastText[0] = '\0';
    g_inputBuf[0] = '\0';
}

void sdui_select_top_console() {
    consoleSelect(&g_topCon);
}

void sdui_show_boot_screen() {
    g_authenticated = false;
    g_btnCount = 0;
    g_barCount = 0;
    clear_bg_rows(g_topBg1, 0, 23);
    clear_bg_rows(g_subBg1, 0, 23);
    for (int r = 0; r < 24; r++) {
        con_clear_row(&g_subCon, r);
    }
    consoleSelect(&g_topCon);
    consoleClear();
    sdui_set_kbd(true);
}

void sdui_prepare_session_screen() {
    clear_bg_rows(g_topBg1, 0, 23);
    for (int r = 0; r < 24; r++) {
        con_clear_row(&g_topCon, r);
    }
    draw_header();
    if (g_topIsView) draw_view_rows();
    else draw_chat_rows();
    draw_toast_row();
    draw_input_row();
    draw_tab_bar();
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

const char* sdui_get_last_error() {
    return g_lastError;
}

void sdui_clear_last_error() {
    g_lastError[0] = '\0';
}

void sdui_set_kbd(bool show) {
    g_kbdVisible = show;
    if (g_kb) {
        if (show) {
            int firstRow = kbd_first_row();
            clear_bg_rows(g_subBg1, firstRow, 23);
            for (int r = firstRow; r < 24; r++) {
                con_clear_row(&g_subCon, r);
            }
            keyboardShow();
            bgShow(g_kb->background);
            bgSetScroll(g_kb->background, g_kb->offset_x, g_kb->offset_y);
        } else {
            keyboardHide();
            bgHide(g_kb->background);
        }
        bgUpdate();
    }
    if (g_authenticated) {
        redraw_sub_body();
        draw_input_row();
    }
}

void sdui_draw_login_prompt(const char* prompt, const char* value, bool mask) {
    int inputRow = kbd_input_row();
    int promptRow = inputRow - 1;
    if (promptRow < 0) return;

    clear_bg_rows(g_subBg1, promptRow, inputRow);
    con_clear_row(&g_subCon, promptRow);
    con_clear_row(&g_subCon, inputRow);

    if (prompt && prompt[0]) {
        con_write_row(&g_subCon, 0, promptRow, 32, 6, prompt, true);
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

    fill_bg_rect(g_subBg1, 0, inputRow, 32, 1, 8, false);
    con_write_row(&g_subCon, 0, inputRow, 32, 7, display, true);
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
        // Keep viewport anchored when user is scrolled up
        g_chatScroll++;
    }
    if (g_authenticated && !g_topIsView) {
        draw_chat_rows();
        if (g_chatScroll > 0) draw_header();
    }
}

void sdui_handle_line(const char* rawLine) {
    if (!rawLine || !rawLine[0]) return;

    char buf[512];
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
            draw_header();
            if (g_topIsView) draw_view_rows();
            else draw_chat_rows();
        }
        return;
    }

    if (strcmp(op, "CCLR") == 0) {
        memset(g_chatLines, 0, sizeof(g_chatLines));
        g_chatHead = 0;
        g_chatCount = 0;
        g_chatScroll = 0;
        if (g_authenticated && !g_topIsView) {
            draw_header();
            draw_chat_rows();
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
        if (g_authenticated && g_topIsView) {
            draw_view_rows();
        }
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
            if (g_authenticated && g_topIsView) {
                draw_view_row(row);
            }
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
        if (g_authenticated) {
            clear_sub_body();
        }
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
        if (g_authenticated) draw_button(b);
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
        g_toastFrames = 180; // ~3s at 60 FPS
        if (g_authenticated) draw_toast_row();
        return;
    }

    if (strcmp(op, "SFX") == 0) {
        sfx_play(cur ? cur : "");
        return;
    }

    // Legacy plain-text fallback
    if (g_authenticated) {
        push_chat_line(7, rawLine);
    }
}

void sdui_tick() {
    if (g_toastFrames > 0) {
        g_toastFrames--;
        if (g_toastFrames == 0) {
            g_toastText[0] = '\0';
            if (g_authenticated) {
                draw_toast_row();
            }
        }
    }
}

// -----------------------------------------------------------------------------
// Input (edge-triggered stylus + shoulder buttons + keyboard)
// -----------------------------------------------------------------------------

void sdui_update_input(u32 keysDownMask) {
    if (!g_authenticated) return;

    // 1. Edge-triggered stylus touch
    if (keysDownMask & KEY_TOUCH) {
        touchPosition tp;
        touchRead(&tp);
        int tx = tp.px / 8;
        int ty = tp.py / 8;

        if (ty <= 2) {
            for (int i = 0; i < MAX_TABS; i++) {
                if (g_tabs[i].id[0] && tx >= TAB_X[i] && tx < TAB_X[i] + TAB_W[i]) {
                    sfx_play("CLICK");
                    net_send_line("TAP|%s", g_tabs[i].id);
                    break;
                }
            }
        } else if (!g_kbdVisible || ty < kbd_input_row()) {
            for (int i = 0; i < g_btnCount; i++) {
                const SduiBtn& b = g_btns[i];
                if (b.enabled && tx >= b.x && tx < b.x + b.w && ty >= b.y && ty < b.y + b.h) {
                    sfx_play("CLICK");
                    net_send_line("TAP|%s", b.id);
                    break;
                }
            }
        }
    }

    // 2. Hardware shoulder buttons for instant tab cycling
    if (keysDownMask & KEY_L) {
        sfx_play("CLICK");
        net_send_line("KEY|L");
    }
    if (keysDownMask & KEY_R) {
        sfx_play("CLICK");
        net_send_line("KEY|R");
    }

    // 3. D-pad up/down scrolls chat history or forwards to server in VIEW mode
    if (keysDownMask & KEY_UP) {
        if (!g_topIsView) {
            int maxScroll = g_chatCount > CHAT_ROWS ? (g_chatCount - CHAT_ROWS) : 0;
            if (g_chatScroll < maxScroll) {
                g_chatScroll++;
                draw_header();
                draw_chat_rows();
            }
        } else {
            net_send_line("KEY|UP");
        }
    }
    if (keysDownMask & KEY_DOWN) {
        if (!g_topIsView) {
            if (g_chatScroll > 0) {
                g_chatScroll--;
                draw_header();
                draw_chat_rows();
            }
        } else {
            net_send_line("KEY|DOWN");
        }
    }

    // 4. On-screen keyboard (only when visible)
    if (g_kbdVisible) {
        int key = keyboardUpdate();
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

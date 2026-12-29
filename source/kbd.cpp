#include "kbd.hpp"
#include "sfx.hpp"
#include "kbd_pages.h"

#include <string.h>

enum KbdKeyKind : u8 {
    KK_CHAR  = 0,
    KK_CAPS  = 1,
    KK_SHIFT = 2,
    KK_SYM   = 3,
    KK_BKSP  = 4,
    KK_ENTER = 5,
};

struct KbdKey {
    u8 row;   // 0..4 within keyboard (tile row = KBD_FIRST_ROW + row * 2)
    u8 tx;    // start tile X (0..31)
    u8 tw;    // width in tiles
    u8 kind;  // KbdKeyKind
    char ch;  // emitted character when kind == KK_CHAR
};

// Page 0: lowercase abc
static const KbdKey KBD_PAGE_LOWER[] = {
    // Row 0: 1..0
    {0, 0,4,KK_CHAR,'1'}, {0, 4,3,KK_CHAR,'2'}, {0, 7,3,KK_CHAR,'3'}, {0,10,3,KK_CHAR,'4'}, {0,13,3,KK_CHAR,'5'},
    {0,16,3,KK_CHAR,'6'}, {0,19,3,KK_CHAR,'7'}, {0,22,3,KK_CHAR,'8'}, {0,25,3,KK_CHAR,'9'}, {0,28,4,KK_CHAR,'0'},
    // Row 1: q..p
    {1, 0,4,KK_CHAR,'q'}, {1, 4,3,KK_CHAR,'w'}, {1, 7,3,KK_CHAR,'e'}, {1,10,3,KK_CHAR,'r'}, {1,13,3,KK_CHAR,'t'},
    {1,16,3,KK_CHAR,'y'}, {1,19,3,KK_CHAR,'u'}, {1,22,3,KK_CHAR,'i'}, {1,25,3,KK_CHAR,'o'}, {1,28,4,KK_CHAR,'p'},
    // Row 2: Caps, a..l
    {2, 0,5,KK_CAPS,0},
    {2, 5,3,KK_CHAR,'a'}, {2, 8,3,KK_CHAR,'s'}, {2,11,3,KK_CHAR,'d'}, {2,14,3,KK_CHAR,'f'}, {2,17,3,KK_CHAR,'g'},
    {2,20,3,KK_CHAR,'h'}, {2,23,3,KK_CHAR,'j'}, {2,26,3,KK_CHAR,'k'}, {2,29,3,KK_CHAR,'l'},
    // Row 3: Shift, z..m, Bksp
    {3, 0,5,KK_SHIFT,0},
    {3, 5,3,KK_CHAR,'z'}, {3, 8,3,KK_CHAR,'x'}, {3,11,3,KK_CHAR,'c'}, {3,14,3,KK_CHAR,'v'},
    {3,17,3,KK_CHAR,'b'}, {3,20,3,KK_CHAR,'n'}, {3,23,3,KK_CHAR,'m'},
    {3,26,6,KK_BKSP,0},
    // Row 4: !?#, ',', space, '.', '?', Enter
    {4, 0,5,KK_SYM,0}, {4, 5,3,KK_CHAR,','}, {4, 8,12,KK_CHAR,' '},
    {4,20,3,KK_CHAR,'.'}, {4,23,3,KK_CHAR,'?'}, {4,26,6,KK_ENTER,0},
};

// Page 1: uppercase ABC (Shift / Caps)
static const KbdKey KBD_PAGE_UPPER[] = {
    // Row 0: !..)
    {0, 0,4,KK_CHAR,'!'}, {0, 4,3,KK_CHAR,'@'}, {0, 7,3,KK_CHAR,'#'}, {0,10,3,KK_CHAR,'$'}, {0,13,3,KK_CHAR,'%'},
    {0,16,3,KK_CHAR,'^'}, {0,19,3,KK_CHAR,'&'}, {0,22,3,KK_CHAR,'*'}, {0,25,3,KK_CHAR,'('}, {0,28,4,KK_CHAR,')'},
    // Row 1: Q..P
    {1, 0,4,KK_CHAR,'Q'}, {1, 4,3,KK_CHAR,'W'}, {1, 7,3,KK_CHAR,'E'}, {1,10,3,KK_CHAR,'R'}, {1,13,3,KK_CHAR,'T'},
    {1,16,3,KK_CHAR,'Y'}, {1,19,3,KK_CHAR,'U'}, {1,22,3,KK_CHAR,'I'}, {1,25,3,KK_CHAR,'O'}, {1,28,4,KK_CHAR,'P'},
    // Row 2: Caps, A..L
    {2, 0,5,KK_CAPS,0},
    {2, 5,3,KK_CHAR,'A'}, {2, 8,3,KK_CHAR,'S'}, {2,11,3,KK_CHAR,'D'}, {2,14,3,KK_CHAR,'F'}, {2,17,3,KK_CHAR,'G'},
    {2,20,3,KK_CHAR,'H'}, {2,23,3,KK_CHAR,'J'}, {2,26,3,KK_CHAR,'K'}, {2,29,3,KK_CHAR,'L'},
    // Row 3: Shift, Z..M, Bksp
    {3, 0,5,KK_SHIFT,0},
    {3, 5,3,KK_CHAR,'Z'}, {3, 8,3,KK_CHAR,'X'}, {3,11,3,KK_CHAR,'C'}, {3,14,3,KK_CHAR,'V'},
    {3,17,3,KK_CHAR,'B'}, {3,20,3,KK_CHAR,'N'}, {3,23,3,KK_CHAR,'M'},
    {3,26,6,KK_BKSP,0},
    // Row 4: !?#, ',', space, '.', '!', Enter
    {4, 0,5,KK_SYM,0}, {4, 5,3,KK_CHAR,','}, {4, 8,12,KK_CHAR,' '},
    {4,20,3,KK_CHAR,'.'}, {4,23,3,KK_CHAR,'!'}, {4,26,6,KK_ENTER,0},
};

// Page 2: all 32 ASCII punctuation symbols
static const KbdKey KBD_PAGE_SYM[] = {
    // Row 0: !..)
    {0, 0,4,KK_CHAR,'!'}, {0, 4,3,KK_CHAR,'@'}, {0, 7,3,KK_CHAR,'#'}, {0,10,3,KK_CHAR,'$'}, {0,13,3,KK_CHAR,'%'},
    {0,16,3,KK_CHAR,'^'}, {0,19,3,KK_CHAR,'&'}, {0,22,3,KK_CHAR,'*'}, {0,25,3,KK_CHAR,'('}, {0,28,4,KK_CHAR,')'},
    // Row 1: - _ + = / \ | ~
    {1, 0,4,KK_CHAR,'-'}, {1, 4,4,KK_CHAR,'_'}, {1, 8,4,KK_CHAR,'+'}, {1,12,4,KK_CHAR,'='},
    {1,16,4,KK_CHAR,'/'}, {1,20,4,KK_CHAR,'\\'}, {1,24,4,KK_CHAR,'|'}, {1,28,4,KK_CHAR,'~'},
    // Row 2: Caps, : ; ' " < >
    {2, 0,5,KK_CAPS,0},
    {2, 5,4,KK_CHAR,':'}, {2, 9,5,KK_CHAR,';'}, {2,14,4,KK_CHAR,'\''},
    {2,18,5,KK_CHAR,'"'}, {2,23,4,KK_CHAR,'<'}, {2,27,5,KK_CHAR,'>'},
    // Row 3: Shift, [ ] { } `, Bksp
    {3, 0,5,KK_SHIFT,0},
    {3, 5,4,KK_CHAR,'['}, {3, 9,4,KK_CHAR,']'}, {3,13,4,KK_CHAR,'{'},
    {3,17,4,KK_CHAR,'}'}, {3,21,5,KK_CHAR,'`'}, {3,26,6,KK_BKSP,0},
    // Row 4: ABC, ',', space, '.', '?', Enter
    {4, 0,5,KK_SYM,0}, {4, 5,3,KK_CHAR,','}, {4, 8,12,KK_CHAR,' '},
    {4,20,3,KK_CHAR,'.'}, {4,23,3,KK_CHAR,'?'}, {4,26,6,KK_ENTER,0},
};

static int g_kbdBg = -1;
static bool g_visible = false;
static bool g_caps = false;
static bool g_shift = false;
static bool g_sym = false;

static int g_heldKeyIdx = -1;
static int g_heldPage = -1;
static u32 g_holdFrames = 0;

static int active_page() {
    if (g_sym) return 2;
    if (g_shift || g_caps) return 1;
    return 0;
}

static const KbdKey* page_keys(int page, int& outCount) {
    if (page == 2) {
        outCount = (int)(sizeof(KBD_PAGE_SYM) / sizeof(KBD_PAGE_SYM[0]));
        return KBD_PAGE_SYM;
    }
    if (page == 1) {
        outCount = (int)(sizeof(KBD_PAGE_UPPER) / sizeof(KBD_PAGE_UPPER[0]));
        return KBD_PAGE_UPPER;
    }
    outCount = (int)(sizeof(KBD_PAGE_LOWER) / sizeof(KBD_PAGE_LOWER[0]));
    return KBD_PAGE_LOWER;
}

static void recolor_rect(u16* map, int tx, int ty, int tw, int th, u8 pal) {
    u16 palBits = (u16)((pal & 0xF) << 12);
    for (int dy = 0; dy < th; dy++) {
        int ry = ty + dy;
        if (ry < 0 || ry >= 32) continue;
        for (int dx = 0; dx < tw; dx++) {
            int rx = tx + dx;
            if (rx < 0 || rx >= 32) continue;
            map[ry * 32 + rx] = (u16)((map[ry * 32 + rx] & 0x0FFF) | palBits);
        }
    }
}

static void kbd_redraw() {
    if (g_kbdBg < 0) return;
    u16* map = bgGetMapPtr(g_kbdBg);
    int page = active_page();
    const u16* src = &kbd_pagesMap[(1 + page * 10) * 32];
    u16* dst = &map[KBD_FIRST_ROW * 32];

    for (int i = 0; i < 32 * 10; i++) {
        dst[i] = (u16)(src[i] & 0x0FFF); // palette 0
    }

    // Enter key: hreniuc.net teal accent (palette 10)
    recolor_rect(map, 26, KBD_FIRST_ROW + 8, 6, 2, 10);

    // Active toggle glow (palette 9: #bb86fc violet)
    if (g_sym) {
        recolor_rect(map, 0, KBD_FIRST_ROW + 8, 5, 2, 9);
    } else {
        if (g_caps) recolor_rect(map, 0, KBD_FIRST_ROW + 4, 5, 2, 9);
        if (g_shift) recolor_rect(map, 0, KBD_FIRST_ROW + 6, 5, 2, 9);
    }

    // Held/pressed key tactile highlight (palette 9: #bb86fc violet)
    if (g_heldKeyIdx >= 0 && g_heldPage == page) {
        int count = 0;
        const KbdKey* keys = page_keys(page, count);
        if (g_heldKeyIdx < count) {
            const KbdKey& k = keys[g_heldKeyIdx];
            recolor_rect(map, k.tx, KBD_FIRST_ROW + k.row * 2, k.tw, 2, 9);
        }
    }
}

static void init_kbd_palettes() {
    // Bank 0: normal smoky glass keycap (#20202e body, #424258 border, #f4f4f6 text)
    BG_PALETTE_SUB[0]  = RGB15(1, 1, 2);     // #09090c backdrop
    BG_PALETTE_SUB[1]  = RGB15(8, 8, 11);    // border
    BG_PALETTE_SUB[2]  = RGB15(7, 7, 10);    // inner top highlight
    BG_PALETTE_SUB[3]  = RGB15(4, 4, 6);     // body fill
    BG_PALETTE_SUB[4]  = RGB15(2, 2, 4);     // inner bottom bevel
    BG_PALETTE_SUB[6]  = RGB15(20, 19, 24);  // modifier label
    BG_PALETTE_SUB[14] = RGB15(1, 1, 2);     // drop shadow
    BG_PALETTE_SUB[15] = RGB15(30, 30, 31);  // primary key label

    // Bank 9: pressed / active toggle glow (#bb86fc signature violet)
    BG_PALETTE_SUB[9 * 16 + 0]  = RGB15(1, 1, 2);
    BG_PALETTE_SUB[9 * 16 + 1]  = RGB15(24, 17, 31);
    BG_PALETTE_SUB[9 * 16 + 2]  = RGB15(16, 11, 24);
    BG_PALETTE_SUB[9 * 16 + 3]  = RGB15(10, 7, 17);
    BG_PALETTE_SUB[9 * 16 + 4]  = RGB15(6, 4, 11);
    BG_PALETTE_SUB[9 * 16 + 6]  = RGB15(30, 28, 31);
    BG_PALETTE_SUB[9 * 16 + 14] = RGB15(2, 1, 4);
    BG_PALETTE_SUB[9 * 16 + 15] = RGB15(31, 31, 31);

    // Bank 10: Enter key (#03dac6 signature teal)
    BG_PALETTE_SUB[10 * 16 + 0]  = RGB15(1, 1, 2);
    BG_PALETTE_SUB[10 * 16 + 1]  = RGB15(2, 27, 25);
    BG_PALETTE_SUB[10 * 16 + 2]  = RGB15(3, 18, 17);
    BG_PALETTE_SUB[10 * 16 + 3]  = RGB15(2, 11, 11);
    BG_PALETTE_SUB[10 * 16 + 4]  = RGB15(1, 7, 7);
    BG_PALETTE_SUB[10 * 16 + 6]  = RGB15(28, 31, 31);
    BG_PALETTE_SUB[10 * 16 + 14] = RGB15(1, 3, 3);
    BG_PALETTE_SUB[10 * 16 + 15] = RGB15(31, 31, 31);
}

static int find_key_at(int page, int px, int py) {
    if (py < KBD_FIRST_ROW * 8 || py >= 192 || px < 0 || px >= 256) return -1;
    int row = (py - KBD_FIRST_ROW * 8) / 16;
    int tx = px / 8;
    int count = 0;
    const KbdKey* keys = page_keys(page, count);
    for (int i = 0; i < count; i++) {
        if (keys[i].row == row && tx >= keys[i].tx && tx < keys[i].tx + keys[i].tw) {
            return i;
        }
    }
    return -1;
}

void kbd_init() {
    g_kbdBg = bgInitSub(3, BgType_Text4bpp, BgSize_T_256x256, 20, 0);
    bgSetPriority(g_kbdBg, 2);
    REG_BG3HOFS_SUB = 0;
    REG_BG3VOFS_SUB = 0;

    dmaCopy(kbd_pagesTiles, bgGetGfxPtr(g_kbdBg), kbd_pagesTilesLen);
    u16* map = bgGetMapPtr(g_kbdBg);
    for (int i = 0; i < 32 * 32; i++) {
        map[i] = 0;
    }

    init_kbd_palettes();

    g_visible = true;
    g_caps = false;
    g_shift = false;
    g_sym = false;
    g_heldKeyIdx = -1;
    g_heldPage = -1;
    g_holdFrames = 0;

    kbd_redraw();
    bgShow(g_kbdBg);
    bgUpdate();
}

void kbd_show() {
    g_visible = true;
    g_heldKeyIdx = -1;
    g_heldPage = -1;
    g_holdFrames = 0;
    if (g_kbdBg >= 0) {
        kbd_redraw();
        bgShow(g_kbdBg);
        bgUpdate();
    }
}

void kbd_hide() {
    g_visible = false;
    g_heldKeyIdx = -1;
    g_heldPage = -1;
    g_holdFrames = 0;
    if (g_kbdBg >= 0) {
        bgHide(g_kbdBg);
        bgUpdate();
    }
}

bool kbd_is_visible() {
    return g_visible;
}

int kbd_update(u32 keysDownMask, u32 keysHeldMask) {
    if (!g_visible || g_kbdBg < 0) return -1;

    if (keysDownMask & KEY_TOUCH) {
        touchPosition tp;
        touchRead(&tp);
        int page = active_page();
        int idx = find_key_at(page, tp.px, tp.py);
        if (idx < 0) return -1;

        int count = 0;
        const KbdKey* keys = page_keys(page, count);
        const KbdKey& k = keys[idx];

        sfx_play("CLICK");
        g_heldKeyIdx = idx;
        g_heldPage = page;
        g_holdFrames = 0;

        int ret = -1;
        switch (k.kind) {
            case KK_CAPS:
                g_caps = !g_caps;
                g_shift = false;
                g_sym = false;
                break;
            case KK_SHIFT:
                g_shift = !g_shift;
                g_sym = false;
                break;
            case KK_SYM:
                g_sym = !g_sym;
                g_shift = false;
                break;
            case KK_BKSP:
                ret = '\b';
                break;
            case KK_ENTER:
                ret = '\n';
                break;
            case KK_CHAR:
            default:
                ret = (int)(unsigned char)k.ch;
                if (g_shift) g_shift = false;
                break;
        }
        kbd_redraw();
        return ret;
    }

    if (keysHeldMask & KEY_TOUCH) {
        if (g_heldKeyIdx >= 0) {
            touchPosition tp;
            touchRead(&tp);
            int hit = find_key_at(g_heldPage, tp.px, tp.py);
            if (hit != g_heldKeyIdx) {
                g_heldKeyIdx = -1;
                g_heldPage = -1;
                g_holdFrames = 0;
                kbd_redraw();
                return -1;
            }
            g_holdFrames++;
            int count = 0;
            const KbdKey* keys = page_keys(g_heldPage, count);
            if (g_heldKeyIdx < count && keys[g_heldKeyIdx].kind == KK_BKSP) {
                if (g_holdFrames >= 22 && ((g_holdFrames - 22) % 4 == 0)) {
                    return '\b';
                }
            }
        }
        return -1;
    }

    if (g_heldKeyIdx >= 0) {
        g_heldKeyIdx = -1;
        g_heldPage = -1;
        g_holdFrames = 0;
        kbd_redraw();
    }
    return -1;
}

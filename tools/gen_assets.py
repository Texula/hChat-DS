#!/usr/bin/env python3
"""Generate Sprint 3 studio graphics, shadowed font, scenes, OAM sprites, and Maxmod audio."""

import math
import os
import random
import struct
import subprocess
import wave
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GFX_DIR = os.path.join(ROOT, "graphics")
AUDIO_DIR = os.path.join(ROOT, "audio")
WEB_ASSETS = "/Users/matei/hreniuc.net/public/assets"
WEB_SOUNDS = "/Users/matei/hreniuc.net/public/chat/sounds"

os.makedirs(GFX_DIR, exist_ok=True)
os.makedirs(AUDIO_DIR, exist_ok=True)


def write_grit(name, text):
    with open(os.path.join(GFX_DIR, name), "w") as f:
        f.write(text.strip() + "\n")


def make_pal(colors_rgb):
    """Pad list of (r,g,b) tuples to 16 colors -> flat 48-int PIL palette."""
    out = []
    for i in range(16):
        r, g, b = colors_rgb[i] if i < len(colors_rgb) else (0, 0, 0)
        out.extend([r, g, b])
    return out


# -----------------------------------------------------------------------------
# 1. UI 9-Slice Tile Atlas (50 tiles -> 400x8 indexed 4bpp)
#    Palette indices:
#      0 = transparent
#      1 = fill
#      2 = top highlight
#      3 = bottom bevel shadow
#      4 = dark border
#      5 = dark track / inner recessed fill
# -----------------------------------------------------------------------------
def gen_ui_tiles():
    n_tiles = 56
    img = Image.new("P", (n_tiles * 8, 8), 0)
    img.putpalette(make_pal([
        (255, 0, 255),   # 0 transparent
        (72, 118, 198),  # 1 fill
        (134, 178, 240), # 2 highlight
        (40, 68, 128),   # 3 shadow
        (18, 20, 34),    # 4 border
        (28, 32, 48),    # 5 dark track
        (187, 134, 252), # 6 vibrant bar fill
        (228, 202, 255), # 7 vibrant bar top gleam
    ]))
    px = img.load()

    def put(ti, x, y, c):
        px[ti * 8 + x, y] = c

    def fill_tile(ti, c):
        for y in range(8):
            for x in range(8):
                put(ti, x, y, c)

    # Tile 0: transparent

    # Tiles 1..9: 9-slice rounded raised button (1px top/bottom/right outer gutter)
    for ti in range(1, 10):
        fill_tile(ti, 1)
    # Top row (1,2,3): y=0 transparent, y=1 border, y=2 sheen
    for ti in (1, 2, 3):
        for x in range(8):
            put(ti, x, 0, 0)
            put(ti, x, 1, 4)
            put(ti, x, 2, 2)
    # Bottom row (7,8,9): y=7 transparent, y=6 border, y=5 shadow
    for ti in (7, 8, 9):
        for x in range(8):
            put(ti, x, 7, 0)
            put(ti, x, 6, 4)
            put(ti, x, 5, 3)
    # Left col (1,4,7): 1px border at x=0 (no double-thick left sheen behind glyphs)
    for ti in (1, 4, 7):
        y0 = 1 if ti == 1 else 0
        y1 = 7 if ti == 7 else 8
        for y in range(y0, y1):
            put(ti, 0, y, 4)
    # Right col (3,6,9): x=7 transparent gutter, x=6 border, x=5 shadow
    for ti in (3, 6, 9):
        for y in range(8):
            put(ti, 7, y, 0)
        y0 = 1 if ti == 3 else 0
        y1 = 7 if ti == 9 else 8
        for y in range(y0, y1):
            put(ti, 6, y, 4)
        sy0 = 2 if ti == 3 else 0
        sy1 = 6 if ti == 9 else 8
        for y in range(sy0, sy1):
            put(ti, 5, y, 3)
    # Crisp 1px rounded corners
    for (ti, x, y, c) in [
        (1, 0, 1, 0), (1, 1, 1, 4), (1, 0, 2, 4), (1, 1, 2, 2),
        (3, 6, 1, 0), (3, 5, 1, 4), (3, 6, 2, 4), (3, 5, 2, 2),
        (7, 0, 6, 0), (7, 1, 6, 4), (7, 0, 5, 4), (7, 1, 5, 3),
        (9, 6, 6, 0), (9, 5, 6, 4), (9, 6, 5, 4), (9, 5, 5, 3),
    ]:
        put(ti, x, y, c)

    # Tiles 10..12: 1-row rounded pill (1px right gutter on tile 12)
    for ti in (10, 11, 12):
        fill_tile(ti, 1)
        for x in range(8):
            put(ti, x, 0, 4)
            put(ti, x, 1, 2)
            put(ti, x, 6, 3)
            put(ti, x, 7, 4)
    for y in range(8):
        put(10, 0, y, 4)
        put(12, 7, y, 0)
        put(12, 6, y, 4)
    for (ti, x, y, c) in [
        (10, 0, 0, 0), (10, 0, 7, 0), (12, 6, 0, 0), (12, 6, 7, 0)
    ]:
        put(ti, x, y, c)

    # Tiles 13..21: 9-slice PRESSED button state (1px right/bottom gutter, shifted down 1px)
    for ti in range(13, 22):
        fill_tile(ti, 3)
    for ti in (13, 14, 15):
        for x in range(8):
            put(ti, x, 0, 0)
            put(ti, x, 1, 0)
            put(ti, x, 2, 4)
            put(ti, x, 3, 5)
    for ti in (19, 20, 21):
        for x in range(8):
            put(ti, x, 7, 0)
            put(ti, x, 6, 4)
            put(ti, x, 5, 1)
    for ti in (13, 16, 19):
        y0 = 2 if ti == 13 else 0
        y1 = 7 if ti == 19 else 8
        for y in range(y0, y1):
            put(ti, 0, y, 4)
    for ti in (15, 18, 21):
        for y in range(8):
            put(ti, 7, y, 0)
        y0 = 2 if ti == 15 else 0
        y1 = 7 if ti == 21 else 8
        for y in range(y0, y1):
            put(ti, 6, y, 4)
    for (ti, x, y, c) in [
        (13, 0, 2, 0), (13, 1, 2, 4), (13, 0, 3, 4),
        (15, 6, 2, 0), (15, 5, 2, 4), (15, 6, 3, 4),
        (19, 0, 6, 0), (19, 1, 6, 4), (19, 0, 5, 4),
        (21, 6, 6, 0), (21, 5, 6, 4), (21, 6, 5, 4),
    ]:
        put(ti, x, y, c)

    # Tiles 22..24: Unified floating tab pill TOP (row 0: y=0..1 transparent, y=2 border, y=3 sheen)
    for ti in (22, 23, 24):
        fill_tile(ti, 1)
        for x in range(8):
            put(ti, x, 0, 0)
            put(ti, x, 1, 0)
            put(ti, x, 2, 4)
            put(ti, x, 3, 2)
    for y in range(3, 8):
        put(22, 0, y, 4)
        put(24, 6, y, 4)
    for y in range(4, 8):
        put(24, 5, y, 3)
    for y in range(8):
        put(24, 7, y, 0)
    put(22, 0, 2, 0); put(22, 1, 2, 4); put(22, 0, 3, 4)
    put(24, 6, 2, 0); put(24, 5, 2, 4); put(24, 6, 3, 4)

    # Tiles 25..27: legacy unused slots preserved so indices 28..49 remain stable
    for ti in (25, 26, 27):
        fill_tile(ti, 5)
        for x in range(8):
            put(ti, x, 0, 0)
            put(ti, x, 1, 4)
            put(ti, x, 2, 3)
    for y in range(1, 8):
        put(25, 0, y, 4)
        put(27, 7, y, 4)
    put(25, 0, 1, 0); put(27, 7, 1, 0)

    # Tiles 28..38: Smooth pixel-granular progress bar
    # 28: left cap (rounded dark frame + track inside)
    fill_tile(28, 5)
    for x in range(8):
        put(28, x, 0, 0)
        put(28, x, 1, 4)
        put(28, x, 6, 4)
        put(28, x, 7, 0)
    put(28, 0, 1, 0); put(28, 0, 2, 4); put(28, 0, 3, 4); put(28, 0, 4, 4); put(28, 0, 5, 4); put(28, 0, 6, 0)
    put(28, 1, 2, 4); put(28, 1, 5, 4)
    # 29..37: 0..8 px fill inside track (rows 2..5)
    for fill_w in range(9):
        ti = 29 + fill_w
        fill_tile(ti, 5)
        for x in range(8):
            put(ti, x, 0, 0)
            put(ti, x, 1, 4)
            put(ti, x, 6, 4)
            put(ti, x, 7, 0)
        for x in range(fill_w):
            put(ti, x, 2, 7)
            put(ti, x, 3, 6)
            put(ti, x, 4, 6)
            put(ti, x, 5, 2)
    # 38: right cap
    fill_tile(38, 5)
    for x in range(8):
        put(38, x, 0, 0)
        put(38, x, 1, 4)
        put(38, x, 6, 4)
        put(38, x, 7, 0)
    put(38, 7, 1, 0); put(38, 7, 2, 4); put(38, 7, 3, 4); put(38, 7, 4, 4); put(38, 7, 5, 4); put(38, 7, 6, 0)
    put(38, 6, 2, 4); put(38, 6, 5, 4)

    # Tile 39: glossy top header strip
    fill_tile(39, 1)
    for x in range(8):
        put(39, x, 0, 2)
        put(39, x, 7, 4)

    # Tile 40: recessed typing bar strip
    fill_tile(40, 5)
    for x in range(8):
        put(40, x, 0, 4)
        put(40, x, 7, 4)

    # Tiles 41..49: frosted dark card frame (clean 1px outer border, solid fill 5)
    for ti in range(41, 50):
        fill_tile(ti, 5)
    for ti in (41, 42, 43):
        for x in range(8): put(ti, x, 0, 4)
    for ti in (47, 48, 49):
        for x in range(8): put(ti, x, 7, 4)
    for ti in (41, 44, 47):
        for y in range(8): put(ti, 0, y, 4)
    for ti in (43, 46, 49):
        for y in range(8): put(ti, 7, y, 4)
    for (ti, x, y) in [(41, 0, 0), (43, 7, 0), (47, 0, 7), (49, 7, 7)]:
        put(ti, x, y, 0)

    # Tiles 50..52: Unified floating tab pill MID (row 1)
    for ti in (50, 51, 52):
        fill_tile(ti, 1)
    for y in range(8):
        put(50, 0, y, 4)
        put(52, 5, y, 3)
        put(52, 6, y, 4)
        put(52, 7, y, 0)

    # Tiles 53..55: Unified floating tab pill BOTTOM (row 2: y=3 shadow, y=4 border, y=5..7 transparent)
    for ti in (53, 54, 55):
        fill_tile(ti, 1)
        for x in range(8):
            put(ti, x, 3, 3)
            put(ti, x, 4, 4)
            put(ti, x, 5, 0)
            put(ti, x, 6, 0)
            put(ti, x, 7, 0)
    for y in range(4):
        put(53, 0, y, 4)
        put(55, 5, y, 3)
        put(55, 6, y, 4)
    for y in range(8):
        put(55, 7, y, 0)
    put(53, 0, 4, 0); put(53, 1, 4, 4); put(53, 0, 3, 4)
    put(55, 6, 4, 0); put(55, 5, 4, 4); put(55, 6, 3, 4)

    img.save(os.path.join(GFX_DIR, "ui_tiles.png"))
    write_grit("ui_tiles.grit", "-gt -gB4 -m! -p! -fts")


# -----------------------------------------------------------------------------
# 2. Shadowed Studio 8x8 Pixel Font (16x8 glyphs = 128x64 indexed 4bpp)
#    Glyph foreground = index 15, 1px drop shadow = index 14, bg = index 0
# -----------------------------------------------------------------------------
FONT_5X7 = {
    ' ': [0, 0, 0, 0, 0, 0, 0],
    '!': [4, 4, 4, 4, 4, 0, 4],
    '"': [10, 10, 10, 0, 0, 0, 0],
    '#': [10, 10, 31, 10, 31, 10, 10],
    '$': [4, 15, 20, 14, 5, 30, 4],
    '%': [24, 25, 2, 4, 8, 19, 3],
    '&': [12, 18, 20, 8, 21, 18, 13],
    "'": [4, 4, 8, 0, 0, 0, 0],
    '(': [2, 4, 8, 8, 8, 4, 2],
    ')': [8, 4, 2, 2, 2, 4, 8],
    '*': [0, 4, 21, 14, 21, 4, 0],
    '+': [0, 4, 4, 31, 4, 4, 0],
    ',': [0, 0, 0, 0, 4, 4, 8],
    '-': [0, 0, 0, 31, 0, 0, 0],
    '.': [0, 0, 0, 0, 0, 12, 12],
    '/': [0, 1, 2, 4, 8, 16, 0],
    '0': [14, 17, 19, 21, 25, 17, 14],
    '1': [4, 12, 4, 4, 4, 4, 14],
    '2': [14, 17, 1, 6, 8, 16, 31],
    '3': [31, 2, 4, 2, 1, 17, 14],
    '4': [2, 6, 10, 18, 31, 2, 2],
    '5': [31, 16, 30, 1, 1, 17, 14],
    '6': [6, 8, 16, 30, 17, 17, 14],
    '7': [31, 1, 2, 4, 8, 8, 8],
    '8': [14, 17, 17, 14, 17, 17, 14],
    '9': [14, 17, 17, 15, 1, 2, 12],
    ':': [0, 12, 12, 0, 12, 12, 0],
    ';': [0, 12, 12, 0, 12, 4, 8],
    '<': [2, 4, 8, 16, 8, 4, 2],
    '=': [0, 0, 31, 0, 31, 0, 0],
    '>': [8, 4, 2, 1, 2, 4, 8],
    '?': [14, 17, 1, 2, 4, 0, 4],
    '@': [14, 17, 23, 21, 23, 16, 14],
    'A': [14, 17, 17, 31, 17, 17, 17],
    'B': [30, 17, 17, 30, 17, 17, 30],
    'C': [14, 17, 16, 16, 16, 17, 14],
    'D': [30, 17, 17, 17, 17, 17, 30],
    'E': [31, 16, 16, 30, 16, 16, 31],
    'F': [31, 16, 16, 30, 16, 16, 16],
    'G': [14, 17, 16, 23, 17, 17, 15],
    'H': [17, 17, 17, 31, 17, 17, 17],
    'I': [14, 4, 4, 4, 4, 4, 14],
    'J': [7, 2, 2, 2, 2, 18, 12],
    'K': [17, 18, 20, 24, 20, 18, 17],
    'L': [16, 16, 16, 16, 16, 16, 31],
    'M': [17, 27, 21, 21, 17, 17, 17],
    'N': [17, 25, 21, 19, 17, 17, 17],
    'O': [14, 17, 17, 17, 17, 17, 14],
    'P': [30, 17, 17, 30, 16, 16, 16],
    'Q': [14, 17, 17, 17, 21, 18, 13],
    'R': [30, 17, 17, 30, 20, 18, 17],
    'S': [14, 17, 16, 14, 1, 17, 14],
    'T': [31, 4, 4, 4, 4, 4, 4],
    'U': [17, 17, 17, 17, 17, 17, 14],
    'V': [17, 17, 17, 17, 17, 10, 4],
    'W': [17, 17, 17, 21, 21, 27, 17],
    'X': [17, 17, 10, 4, 10, 17, 17],
    'Y': [17, 17, 10, 4, 4, 4, 4],
    'Z': [31, 1, 2, 4, 8, 16, 31],
    '[': [14, 8, 8, 8, 8, 8, 14],
    '\\': [0, 16, 8, 4, 2, 1, 0],
    ']': [14, 2, 2, 2, 2, 2, 14],
    '^': [4, 10, 17, 0, 0, 0, 0],
    '_': [0, 0, 0, 0, 0, 0, 31],
    '`': [8, 4, 2, 0, 0, 0, 0],
    'a': [0, 0, 14, 1, 15, 17, 15],
    'b': [16, 16, 30, 17, 17, 17, 30],
    'c': [0, 0, 14, 17, 16, 17, 14],
    'd': [1, 1, 15, 17, 17, 17, 15],
    'e': [0, 0, 14, 17, 31, 16, 14],
    'f': [6, 9, 8, 28, 8, 8, 8],
    'g': [0, 0, 15, 17, 15, 1, 14],
    'h': [16, 16, 22, 25, 17, 17, 17],
    'i': [4, 0, 12, 4, 4, 4, 14],
    'j': [2, 0, 6, 2, 2, 18, 12],
    'k': [16, 16, 18, 20, 24, 20, 18],
    'l': [12, 4, 4, 4, 4, 4, 14],
    'm': [0, 0, 26, 21, 21, 17, 17],
    'n': [0, 0, 22, 25, 17, 17, 17],
    'o': [0, 0, 14, 17, 17, 17, 14],
    'p': [0, 0, 30, 17, 30, 16, 16],
    'q': [0, 0, 15, 17, 15, 1, 1],
    'r': [0, 0, 22, 25, 16, 16, 16],
    's': [0, 0, 15, 16, 14, 1, 30],
    't': [8, 8, 28, 8, 8, 9, 6],
    'u': [0, 0, 17, 17, 17, 19, 13],
    'v': [0, 0, 17, 17, 17, 10, 4],
    'w': [0, 0, 17, 17, 21, 21, 10],
    'x': [0, 0, 17, 10, 4, 10, 17],
    'y': [0, 0, 17, 17, 15, 1, 14],
    'z': [0, 0, 31, 2, 4, 8, 31],
    '{': [2, 4, 4, 8, 4, 4, 2],
    '|': [4, 4, 4, 4, 4, 4, 4],
    '}': [8, 4, 4, 2, 4, 4, 8],
    '~': [0, 0, 8, 21, 2, 0, 0],
}


def gen_studio_font():
    img = Image.new("P", (16 * 8, 8 * 8), 0)
    pal = [(0, 0, 0)] * 16
    pal[14] = (20, 20, 36)
    pal[15] = (255, 255, 255)
    img.putpalette(make_pal(pal))
    px = img.load()

    for code in range(128):
        ch = chr(code)
        rows = FONT_5X7.get(ch)
        if not rows:
            continue
        gx = (code % 16) * 8
        gy = (code // 16) * 8
        # Drop shadow pass (index 14)
        for y in range(7):
            bits = rows[y]
            for x in range(5):
                if bits & (1 << (4 - x)):
                    sx, sy = gx + x + 2, gy + y + 1
                    if sx < gx + 8 and sy < gy + 8:
                        px[sx, sy] = 14
        # Foreground pass (index 15)
        for y in range(7):
            bits = rows[y]
            for x in range(5):
                if bits & (1 << (4 - x)):
                    px[gx + x + 1, gy + y] = 15

    img.save(os.path.join(GFX_DIR, "studio_font.png"))
    write_grit("studio_font.grit", "-gt -gB4 -m! -p! -fts")


def gen_kbd_pages():
    """Generate 3 essential-only dark-glass keyboard pages (256x248, 4bpp indexed).

    Tile row 0 (y=0..7) is 100% transparent so deduplicated tile 0 is guaranteed blank.
    Page 0 (y=8..87,   tile rows  1..10): lowercase abc
    Page 1 (y=88..167, tile rows 11..20): uppercase ABC (Shift / Caps)
    Page 2 (y=168..247, tile rows 21..30): all 32 ASCII punctuation symbols
    """
    img = Image.new("P", (256, 248), 0)
    pal = [(9, 9, 12)] * 16
    pal[1] = (66, 66, 88)     # border
    pal[2] = (54, 54, 74)     # inner top highlight
    pal[3] = (32, 32, 46)     # body fill
    pal[4] = (20, 20, 30)     # inner bottom bevel
    pal[6] = (162, 154, 194)  # modifier label
    pal[14] = (10, 10, 16)    # drop shadow
    pal[15] = (244, 244, 246) # keycap label
    img.putpalette(make_pal(pal))
    px = img.load()

    mod_labels = {"Caps", "Shift", "!?#", "ABC", "Bksp", "space"}

    pages = [
        # Page 0: lowercase abc
        [
            [(4, "1"), (3, "2"), (3, "3"), (3, "4"), (3, "5"), (3, "6"), (3, "7"), (3, "8"), (3, "9"), (4, "0")],
            [(4, "q"), (3, "w"), (3, "e"), (3, "r"), (3, "t"), (3, "y"), (3, "u"), (3, "i"), (3, "o"), (4, "p")],
            [(5, "Caps"), (3, "a"), (3, "s"), (3, "d"), (3, "f"), (3, "g"), (3, "h"), (3, "j"), (3, "k"), (3, "l")],
            [(5, "Shift"), (3, "z"), (3, "x"), (3, "c"), (3, "v"), (3, "b"), (3, "n"), (3, "m"), (6, "Bksp")],
            [(5, "!?#"), (3, ","), (12, "space"), (3, "."), (3, "?"), (6, "Enter")],
        ],
        # Page 1: uppercase ABC
        [
            [(4, "!"), (3, "@"), (3, "#"), (3, "$"), (3, "%"), (3, "^"), (3, "&"), (3, "*"), (3, "("), (4, ")")],
            [(4, "Q"), (3, "W"), (3, "E"), (3, "R"), (3, "T"), (3, "Y"), (3, "U"), (3, "I"), (3, "O"), (4, "P")],
            [(5, "Caps"), (3, "A"), (3, "S"), (3, "D"), (3, "F"), (3, "G"), (3, "H"), (3, "J"), (3, "K"), (3, "L")],
            [(5, "Shift"), (3, "Z"), (3, "X"), (3, "C"), (3, "V"), (3, "B"), (3, "N"), (3, "M"), (6, "Bksp")],
            [(5, "!?#"), (3, ","), (12, "space"), (3, "."), (3, "!"), (6, "Enter")],
        ],
        # Page 2: all 32 ASCII punctuation symbols
        [
            [(4, "!"), (3, "@"), (3, "#"), (3, "$"), (3, "%"), (3, "^"), (3, "&"), (3, "*"), (3, "("), (4, ")")],
            [(4, "-"), (4, "_"), (4, "+"), (4, "="), (4, "/"), (4, "\\"), (4, "|"), (4, "~")],
            [(5, "Caps"), (4, ":"), (5, ";"), (4, "'"), (5, '"'), (4, "<"), (5, ">")],
            [(5, "Shift"), (4, "["), (4, "]"), (4, "{"), (4, "}"), (5, "`"), (6, "Bksp")],
            [(5, "ABC"), (3, ","), (12, "space"), (3, "."), (3, "?"), (6, "Enter")],
        ],
    ]

    for p_idx, rows in enumerate(pages):
        page_y = 8 + p_idx * 80
        for r_idx, keys in enumerate(rows):
            tx = 0
            y0 = page_y + r_idx * 16
            for tw, label in keys:
                x0 = tx * 8
                pw = tw * 8
                # Keycap inside 1px margin: x0+1..x0+pw-2, y0+1..y0+14
                xl, xr = x0 + 1, x0 + pw - 2
                yt, yb = y0 + 1, y0 + 14
                # Fill body
                for y in range(yt + 2, yb - 1):
                    for x in range(xl + 1, xr):
                        px[x, y] = 3
                # Border
                for x in range(xl + 1, xr):
                    px[x, yt] = 1
                    px[x, yb] = 1
                for y in range(yt + 1, yb):
                    px[xl, y] = 1
                    px[xr, y] = 1
                # Inner top highlight & bottom bevel
                for x in range(xl + 1, xr):
                    px[x, yt + 1] = 2
                    px[x, yb - 1] = 4

                # Pixel-centered label
                text_w = len(label) * 6 - 1
                lx = x0 + (pw - text_w) // 2
                ly = y0 + 4
                fg = 6 if label in mod_labels else 15

                # Drop shadow pass
                for ci, ch in enumerate(label):
                    grows = FONT_5X7.get(ch)
                    if not grows:
                        continue
                    gx = lx + ci * 6
                    for gy in range(7):
                        bits = grows[gy]
                        for bx in range(5):
                            if bits & (1 << (4 - bx)):
                                sx, sy = gx + bx + 1, ly + gy + 1
                                if xl < sx < xr and yt < sy < yb:
                                    px[sx, sy] = 14
                # Foreground pass
                for ci, ch in enumerate(label):
                    grows = FONT_5X7.get(ch)
                    if not grows:
                        continue
                    gx = lx + ci * 6
                    for gy in range(7):
                        bits = grows[gy]
                        for bx in range(5):
                            if bits & (1 << (4 - bx)):
                                fx, fy = gx + bx, ly + gy
                                if xl < fx < xr and yt < fy < yb:
                                    px[fx, fy] = fg

                tx += tw
            assert tx == 32, f"page {p_idx} row {r_idx} width {tx} != 32"

    img.save(os.path.join(GFX_DIR, "kbd_pages.png"))
    write_grit("kbd_pages.grit", "-gt -gB4 -m -mRtf -mLs -p! -fts")


# -----------------------------------------------------------------------------
# 3. Eight 256x192 4bpp Pixel-Art Scenes (palette bank 10, slots 12..15 cycle)
# -----------------------------------------------------------------------------
def save_scene(name, pal_rgb, draw_fn):
    img = Image.new("P", (256, 192), 0)
    img.putpalette(make_pal(pal_rgb))
    d = ImageDraw.Draw(img)
    draw_fn(img, d)
    img.save(os.path.join(GFX_DIR, f"{name}.png"))
    write_grit(f"{name}.grit", "-gt -gB4 -m -mRtf -mLs -mp10 -p -pe16 -gzl -fts")


def dither_band(img, y0, y1, c_top, c_bot):
    px = img.load()
    h = max(1, y1 - y0)
    for y in range(y0, y1):
        t = (y - y0) / h
        for x in range(256):
            bayer = ((x & 1) * 2 + (y & 1) * 3) % 4 / 4.0
            px[x, y] = c_bot if t > bayer else c_top


def gen_scenes():
    rng = random.Random(42)

    # 1. Plaza Day
    def draw_plaza_day(img, d):
        dither_band(img, 0, 32, 0, 1)
        dither_band(img, 32, 72, 1, 2)
        dither_band(img, 72, 110, 2, 3)
        # Sun & fluffy clouds
        d.ellipse((202, 18, 232, 48), fill=11)
        d.ellipse((206, 22, 228, 44), fill=10)
        for (cx, cy, rw) in [(36, 28, 24), (112, 20, 30), (168, 44, 20)]:
            d.ellipse((cx - rw, cy - 8, cx + rw, cy + 8), fill=10)
            d.ellipse((cx - rw // 2, cy - 14, cx + rw // 2, cy + 4), fill=10)
        # Distant hills & grassy shore
        d.polygon([(0, 112), (48, 86), (110, 102), (175, 82), (256, 108), (256, 128), (0, 128)], fill=4)
        d.rectangle((0, 108, 256, 124), fill=5)
        # Lagoon water
        d.rectangle((0, 122, 256, 192), fill=6)
        dither_band(img, 122, 146, 6, 7)
        # Wooden pier on right
        d.rectangle((184, 116, 256, 126), fill=8)
        d.rectangle((184, 126, 256, 130), fill=9)
        for px_ in (192, 218, 244):
            d.rectangle((px_, 126, px_ + 4, 148), fill=9)
        # Animated shimmer ripples (indices 12..15)
        for i in range(28):
            ry = rng.randint(128, 186)
            rx = rng.randint(8, 240)
            d.line((rx, ry, rx + rng.randint(8, 20), ry), fill=12 + (i % 4))

    save_scene("scene_plaza_day", [
        (56, 118, 206), (88, 152, 232), (132, 188, 246), (178, 218, 252),
        (68, 138, 78), (94, 174, 88), (32, 98, 178), (44, 126, 204),
        (154, 108, 66), (98, 62, 36), (252, 250, 238), (255, 224, 118),
        (92, 178, 238), (130, 206, 250), (190, 236, 255), (120, 198, 244),
    ], draw_plaza_day)

    # 2. Plaza Night
    def draw_plaza_night(img, d):
        dither_band(img, 0, 36, 0, 1)
        dither_band(img, 36, 78, 1, 2)
        dither_band(img, 78, 112, 2, 3)
        # Moon & stars
        d.ellipse((202, 18, 230, 46), fill=10)
        d.ellipse((210, 16, 234, 40), fill=1)
        for i in range(42):
            sx, sy = rng.randint(4, 252), rng.randint(4, 88)
            d.point((sx, sy), fill=12 + (i % 4) if i % 3 == 0 else 10)
        d.polygon([(0, 112), (48, 86), (110, 102), (175, 82), (256, 108), (256, 128), (0, 128)], fill=4)
        d.rectangle((0, 108, 256, 124), fill=5)
        d.rectangle((0, 122, 256, 192), fill=6)
        dither_band(img, 122, 150, 6, 7)
        # Pier
        d.rectangle((184, 116, 256, 126), fill=8)
        d.rectangle((184, 126, 256, 130), fill=9)
        for px_ in (192, 218, 244):
            d.rectangle((px_, 126, px_ + 4, 148), fill=9)
        # Warm pier lantern glow + moon ripples
        d.rectangle((188, 106, 193, 116), fill=9)
        d.rectangle((187, 102, 194, 107), fill=11)
        for i in range(26):
            ry = rng.randint(128, 186)
            rx = rng.randint(8, 240)
            d.line((rx, ry, rx + rng.randint(8, 20), ry), fill=12 + (i % 4))

    save_scene("scene_plaza_night", [
        (10, 14, 34), (16, 22, 54), (24, 32, 74), (34, 46, 94),
        (18, 42, 40), (26, 58, 48), (14, 34, 72), (18, 46, 94),
        (82, 56, 38), (52, 34, 22), (234, 238, 252), (255, 204, 102),
        (56, 104, 168), (88, 144, 212), (142, 190, 242), (72, 122, 188),
    ], draw_plaza_night)

    # 3. Maplewood Forest
    def draw_maplewood(img, d):
        dither_band(img, 0, 44, 0, 1)
        dither_band(img, 44, 102, 1, 2)
        # Autumn trunks + foliage canopies
        for tx in (18, 56, 104, 152, 204, 238):
            d.rectangle((tx - 4, 48, tx + 4, 118), fill=9)
            d.ellipse((tx - 24, 18, tx + 24, 62), fill=3 if tx % 8 == 0 else 4)
            d.ellipse((tx - 16, 12, tx + 16, 46), fill=5 if tx % 16 == 0 else 4)
        # Bank & mirror lake
        d.rectangle((0, 108, 256, 124), fill=6)
        d.rectangle((0, 122, 256, 192), fill=7)
        dither_band(img, 122, 148, 7, 8)
        # Wooden pier
        d.rectangle((184, 116, 256, 126), fill=10)
        d.rectangle((184, 126, 256, 130), fill=9)
        for i in range(28):
            ry = rng.randint(128, 186)
            rx = rng.randint(10, 238)
            d.line((rx, ry, rx + rng.randint(8, 18), ry), fill=12 + (i % 4))
        # Floating autumn leaves
        for i in range(18):
            lx, ly = rng.randint(6, 248), rng.randint(66, 118)
            d.rectangle((lx, ly, lx + 2, ly + 1), fill=11 if i % 2 == 0 else 5)

    save_scene("scene_maplewood", [
        (56, 44, 72), (98, 66, 68), (156, 102, 74), (168, 68, 42),
        (206, 98, 44), (232, 152, 52), (92, 104, 52), (32, 72, 92),
        (46, 96, 116), (72, 42, 26), (138, 86, 48), (248, 194, 88),
        (82, 142, 162), (118, 178, 194), (188, 212, 198), (96, 156, 174),
    ], draw_maplewood)

    # 4. Aurora Lake (shimmering northern lights curtains!)
    def draw_aurora(img, d):
        dither_band(img, 0, 38, 0, 1)
        dither_band(img, 38, 82, 1, 2)
        dither_band(img, 82, 116, 2, 3)
        # Stars
        for _ in range(38):
            d.point((rng.randint(2, 254), rng.randint(2, 72)), fill=10)
        # Vertical aurora ribbons using animated palette slots 12..15
        for x in range(256):
            wave = int(20 + math.sin(x * 0.045) * 14 + math.cos(x * 0.02) * 8)
            height = int(34 + math.sin(x * 0.07 + 1.2) * 12)
            col = 12 + ((x // 8) % 4)
            for y in range(wave, wave + height):
                if (x + y) % 2 == 0 or y < wave + height // 2:
                    img.putpixel((x, max(0, min(110, y))), col)
        # Snowy mountains
        d.polygon([(0, 114), (42, 74), (88, 106), (144, 68), (206, 106), (256, 84), (256, 124), (0, 124)], fill=4)
        d.polygon([(144, 68), (126, 86), (140, 82), (150, 90), (164, 84)], fill=10)
        d.polygon([(42, 74), (28, 90), (42, 86), (56, 92)], fill=10)
        # Aurora lake
        d.rectangle((0, 118, 256, 192), fill=6)
        dither_band(img, 118, 148, 6, 7)
        d.rectangle((184, 116, 256, 126), fill=8)
        d.rectangle((184, 126, 256, 130), fill=9)
        for i in range(30):
            ry = rng.randint(128, 186)
            rx = rng.randint(6, 240)
            d.line((rx, ry, rx + rng.randint(8, 22), ry), fill=12 + (i % 4))

    save_scene("scene_aurora", [
        (8, 10, 32), (14, 18, 52), (20, 30, 74), (28, 44, 92),
        (26, 34, 66), (44, 58, 98), (12, 26, 62), (16, 40, 82),
        (98, 78, 62), (62, 46, 36), (222, 238, 252), (164, 244, 224),
        (46, 228, 168), (64, 214, 236), (146, 108, 248), (74, 246, 206),
    ], draw_aurora)

    # 5. Crystal Cave
    def draw_cave(img, d):
        dither_band(img, 0, 56, 0, 1)
        dither_band(img, 56, 122, 1, 2)
        # Stalactites
        for x in range(0, 256, 22):
            h = 18 + (x * 7) % 34
            d.polygon([(x, 0), (x + 18, 0), (x + 9, h)], fill=3)
            d.polygon([(x + 4, 0), (x + 10, 0), (x + 9, h - 4)], fill=4)
        # Crystal clusters along walls (shimmer slots 12..15)
        for (cx, cy, ch, cw, col) in [
            (24, 118, 38, 10, 12), (42, 118, 24, 8, 13), (62, 118, 18, 7, 14),
            (172, 118, 28, 9, 13), (226, 118, 44, 12, 14), (242, 118, 26, 8, 15),
        ]:
            d.polygon([(cx - cw, cy), (cx + cw, cy), (cx, cy - ch)], fill=col)
            d.polygon([(cx - cw // 2, cy), (cx, cy), (cx, cy - ch + 2)], fill=10)
        # Cavern floor & subterranean lake
        d.rectangle((0, 112, 256, 124), fill=4)
        d.rectangle((0, 122, 256, 192), fill=6)
        dither_band(img, 122, 152, 6, 7)
        d.rectangle((184, 116, 256, 126), fill=8)
        d.rectangle((184, 126, 256, 130), fill=9)
        for i in range(28):
            ry = rng.randint(128, 186)
            rx = rng.randint(8, 240)
            d.line((rx, ry, rx + rng.randint(8, 20), ry), fill=12 + (i % 4))

    save_scene("scene_cave", [
        (14, 10, 28), (24, 18, 46), (36, 26, 66), (48, 38, 84),
        (58, 48, 98), (74, 62, 116), (14, 42, 66), (18, 60, 88),
        (86, 68, 92), (54, 40, 60), (224, 244, 255), (142, 224, 250),
        (68, 212, 232), (178, 112, 248), (244, 116, 198), (112, 244, 218),
    ], draw_cave)

    # 6 & 7. Cozy Room Egg Incubator (Idle & Ready)
    for ready in (False, True):
        def draw_incubator(img, d, is_ready=ready):
            # Cozy twilight room wall + wood paneling
            dither_band(img, 0, 112, 0, 1)
            for wx in range(0, 256, 32):
                d.line((wx, 0, wx, 112), fill=2)
            # Warm wooden floor
            d.rectangle((0, 112, 256, 192), fill=3)
            for fy in range(118, 192, 12):
                d.line((0, fy, 256, fy), fill=4)
            # Rug under incubator
            d.ellipse((68, 122, 188, 166), fill=5)
            d.ellipse((76, 126, 180, 162), fill=6)
            # Window on left with night sky
            d.rectangle((18, 22, 64, 72), fill=4)
            d.rectangle((22, 26, 60, 68), fill=7)
            d.rectangle((40, 26, 42, 68), fill=4)
            d.rectangle((22, 46, 60, 48), fill=4)
            d.ellipse((46, 30, 56, 40), fill=10)
            # Incubator pedestal (centered around x=128, y=84)
            d.rectangle((96, 118, 160, 142), fill=8)
            d.rectangle((100, 114, 156, 122), fill=9)
            d.rectangle((92, 138, 164, 146), fill=4)
            # Glass dome chamber
            d.ellipse((94, 48, 162, 124), fill=11 if is_ready else 7)
            d.ellipse((98, 52, 158, 120), fill=12 if is_ready else 1)
            # Dome specular highlight
            d.arc((102, 56, 154, 114), 200, 260, fill=10, width=2)
            # Base ring glow (animated slots 12..15)
            d.rectangle((100, 114, 156, 118), fill=14 if is_ready else 13)
            # Sparkles
            for i in range(18 if is_ready else 8):
                sx = rng.randint(86, 170)
                sy = rng.randint(36, 122)
                d.rectangle((sx, sy, sx + 1, sy + 1), fill=12 + (i % 4))

        if ready:
            pal = [
                (44, 34, 62), (58, 44, 78), (36, 26, 52), (108, 72, 48),
                (68, 44, 28), (112, 52, 92), (146, 72, 118), (22, 34, 62),
                (148, 126, 178), (192, 172, 224), (255, 250, 224), (242, 228, 112),
                (252, 212, 92), (128, 246, 168), (255, 244, 164), (164, 248, 224),
            ]
            save_scene("scene_incubator_ready", pal, draw_incubator)
        else:
            pal = [
                (34, 28, 52), (46, 38, 68), (26, 20, 40), (96, 66, 44),
                (58, 38, 24), (82, 48, 86), (114, 66, 116), (18, 26, 52),
                (126, 118, 158), (168, 160, 204), (236, 242, 255), (108, 204, 232),
                (52, 86, 118), (78, 196, 224), (128, 228, 248), (146, 128, 238),
            ]
            save_scene("scene_incubator_idle", pal, draw_incubator)

    # 8. Barnaby Quick Shop
    def draw_shop(img, d):
        dither_band(img, 0, 116, 0, 1)
        # Striped awning across top
        for x in range(0, 256, 16):
            d.rectangle((x, 0, x + 15, 26), fill=5 if (x // 16) % 2 == 0 else 10)
            d.ellipse((x, 20, x + 15, 32), fill=5 if (x // 16) % 2 == 0 else 10)
        # Wood shelves
        for sy in (54, 86):
            d.rectangle((14, sy, 242, sy + 6), fill=3)
            for ix in range(28, 228, 30):
                d.rectangle((ix, sy - 10, ix + 10, sy - 1), fill=12 + ((ix // 30) % 4))
        # Counter
        d.rectangle((0, 116, 256, 130), fill=8)
        d.rectangle((0, 130, 256, 192), fill=3)
        for cx in range(0, 256, 32):
            d.line((cx, 130, cx, 192), fill=4)

    save_scene("scene_shop", [
        (54, 38, 34), (72, 48, 42), (42, 28, 24), (122, 78, 48),
        (76, 46, 28), (192, 62, 72), (108, 182, 112), (24, 24, 36),
        (178, 124, 78), (218, 168, 112), (252, 244, 226), (255, 212, 92),
        (112, 212, 242), (248, 192, 92), (198, 128, 248), (112, 232, 168),
    ], draw_shop)


# -----------------------------------------------------------------------------
# 4. Core Hardware OAM Sprites (real eggs/crate from web + 16x16 studio icons)
# -----------------------------------------------------------------------------
def quantize_rgba_to_16(im, target_size):
    im = im.convert("RGBA")
    if im.size != (target_size, target_size):
        im = im.resize((target_size, target_size), Image.NEAREST)
    # Build RGB palette of up to 15 colors from opaque pixels
    opaque_rgb = []
    px = im.load()
    for y in range(target_size):
        for x in range(target_size):
            r, g, b, a = px[x, y]
            if a >= 128:
                opaque_rgb.append((r, g, b))
    if not opaque_rgb:
        out = Image.new("P", (target_size, target_size), 0)
        out.putpalette(make_pal([(255, 0, 255)]))
        return out
    tmp = Image.new("RGB", (len(opaque_rgb), 1))
    tmp.putdata(opaque_rgb)
    q = tmp.quantize(colors=15, method=Image.MEDIANCUT)
    qpal = q.getpalette()[:45]
    colors = [(255, 0, 255)]
    for i in range(0, len(qpal), 3):
        colors.append((qpal[i], qpal[i + 1], qpal[i + 2]))
    while len(colors) < 16:
        colors.append((0, 0, 0))

    def nearest(r, g, b):
        best_i, best_d = 1, 1e9
        for idx in range(1, len(colors)):
            cr, cg, cb = colors[idx]
            d = (r - cr) ** 2 + (g - cg) ** 2 + (b - cb) ** 2
            if d < best_d:
                best_d = d
                best_i = idx
        return best_i

    out = Image.new("P", (target_size, target_size), 0)
    out.putpalette(make_pal(colors))
    opx = out.load()
    for y in range(target_size):
        for x in range(target_size):
            r, g, b, a = px[x, y]
            if a >= 128:
                opx[x, y] = nearest(r, g, b)
    return out


def save_icon(name, size, colors, rows):
    img = Image.new("P", (size, size), 0)
    img.putpalette(make_pal(colors))
    px = img.load()
    keymap = {'.': 0, '1': 1, '2': 2, '3': 3, '4': 4, '5': 5, '6': 6, '7': 7}
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            px[x, y] = keymap.get(ch, 0)
    img.save(os.path.join(GFX_DIR, f"{name}.png"))
    write_grit(f"{name}.grit", "-gt -gB4 -m! -p -pe16 -fts")


def gen_sprites():
    # Real items from hreniuc.net (32x32 4bpp)
    item_names = [
        "egg_common", "egg_uncommon", "egg_rare", "egg_super_rare",
        "egg_epic", "egg_mythic", "egg_legendary", "egg_ultra_legendary",
        "egg_prismatic", "sunken_crate",
    ]
    for nm in item_names:
        src = os.path.join(WEB_ASSETS, "items", f"{nm}.png")
        im = Image.open(src)
        out = quantize_rgba_to_16(im, 32)
        out.save(os.path.join(GFX_DIR, f"spr_{nm}.png"))
        write_grit(f"spr_{nm}.grit", "-gt -gB4 -m! -p -pe16 -fts")

    # 16x16 Studio Icons
    save_icon("spr_bobber", 16,
        [(255,0,255), (20,20,30), (236,52,64), (255,148,148), (248,248,255), (190,198,214)],
        [
            ".......11.......",
            ".......11.......",
            ".......11.......",
            "......1221......",
            ".....123221.....",
            "....12322221....",
            "....12222221....",
            "....14444441....",
            "....14444451....",
            "....15444551....",
            ".....155551.....",
            "......1111......",
            "................",
            "................",
            "................",
            "................",
        ])
    save_icon("spr_splash", 16,
        [(255,0,255), (120,214,252), (238,250,255), (62,158,224)],
        [
            "................",
            "..1..........1..",
            ".121...22...121.",
            "..1...1221...1..",
            "......1..1......",
            "...2..1..1..2...",
            "..121.3..3.121..",
            "3..1..3333..1..3",
            "3313312222133133",
            ".31222222222213.",
            "..311111111113..",
            "...3333333333...",
            "................",
            "................",
            "................",
            "................",
        ])
    save_icon("spr_sparkle", 16,
        [(255,0,255), (255,232,110), (255,255,230), (232,162,48)],
        [
            ".......11.......",
            ".......11.......",
            ".......22.......",
            "......1221......",
            "......1221......",
            ".....322223.....",
            "...1122222211...",
            ".11222222222211.",
            ".11222222222211.",
            "...1122222211...",
            ".....322223.....",
            "......1221......",
            "......1221......",
            ".......22.......",
            ".......11.......",
            ".......11.......",
        ])
    save_icon("spr_star", 16,
        [(255,0,255), (32,20,10), (255,212,68), (255,248,176), (218,142,24)],
        [
            ".......11.......",
            "......1221......",
            "......1321......",
            ".....132221.....",
            ".11111322211111.",
            "1232222222222441",
            ".12222222222441.",
            "..122222222441..",
            "...1222222441...",
            "...1222222441...",
            "..122241142241..",
            "..12441..14441..",
            ".1241......1441.",
            ".111........111.",
            "................",
            "................",
        ])
    save_icon("spr_coin", 16,
        [(255,0,255), (38,24,8), (252,198,42), (255,242,148), (196,128,18)],
        [
            ".....111111.....",
            "...1122222211...",
            "..123332222441..",
            ".12322222224441.",
            ".12322111124441.",
            "1232212221224441",
            "1232212321224441",
            "1232212321224441",
            "1232212321224441",
            "1232212221224441",
            "1232211111224441",
            ".12222222224441.",
            ".12442222244441.",
            "..144444444441..",
            "...1144444411...",
            ".....111111.....",
        ])
    save_icon("spr_trophy", 16,
        [(255,0,255), (32,20,8), (248,196,52), (255,242,158), (188,120,18)],
        [
            "...1111111111...",
            ".11132222224111.",
            "1211322222241141",
            "1211322222241141",
            ".11122222244111.",
            "...1222222441...",
            "....12222441....",
            ".....122441.....",
            "......1241......",
            "......1241......",
            ".....122441.....",
            "....11111111....",
            "...1222222441...",
            "...1444444441...",
            "...1111111111...",
            "................",
        ])
    save_icon("spr_rod", 16,
        [(255,0,255), (28,18,10), (168,116,66), (222,174,116), (218,236,252)],
        [
            ".............11.",
            "............1321",
            "...........13214",
            "..........1321.4",
            ".........1321..4",
            "........1321...4",
            ".......1321....4",
            "......1321.....4",
            ".....1321......4",
            "....1321.......4",
            "...1321........4",
            "..1321.........4",
            ".1321..........4",
            "1221............",
            ".11.............",
            "................",
        ])
    save_icon("spr_bait", 16,
        [(255,0,255), (30,14,18), (228,84,118), (255,168,184), (162,42,72)],
        [
            "................",
            "......1111......",
            "....11232211....",
            "...1233222241...",
            "..123222222441..",
            "..122222224441..",
            "...1122224411...",
            ".....112411.....",
            "......1241......",
            ".....122241.....",
            ".....124441.....",
            "......1111......",
            "................",
            "................",
            "................",
            "................",
        ])
    save_icon("spr_pet", 16,
        [(255,0,255), (20,30,24), (86,214,126), (176,248,194), (42,148,78)],
        [
            "................",
            "................",
            ".....111111.....",
            "...1122222211...",
            "..123332222221..",
            ".12322222222441.",
            ".12221222212441.",
            "1222212222122441",
            "1222222222222441",
            "1222222332222441",
            "1222222222222441",
            ".12444444444441.",
            "..114444444411..",
            "....11111111....",
            "................",
            "................",
        ])
    save_icon("spr_fish", 16,
        [(255,0,255), (14,24,42), (76,178,242), (178,232,255), (38,112,178)],
        [
            "................",
            "................",
            "......11111.....",
            "....112332211...",
            "...12332222221..",
            "11.12222122241..",
            "12112222222441..",
            "12212222224441..",
            "12112222222441..",
            "11.12222224441..",
            "...1244444441...",
            "....11444411....",
            "......11111.....",
            "................",
            "................",
            "................",
        ])


# -----------------------------------------------------------------------------
# 5. Sampled Maxmod SFX (16-bit mono 11025 Hz WAV) + 3 ProTracker .mod BGM loops
# -----------------------------------------------------------------------------
def convert_sfx(src_name, dst_name, max_sec):
    src = os.path.join(WEB_SOUNDS, src_name)
    dst = os.path.join(AUDIO_DIR, dst_name)
    tmp = dst + ".tmp.wav"
    subprocess.run(
        ["/usr/bin/afconvert", "-f", "WAVE", "-d", "LEI16@11025", "-c", "1", src, tmp],
        check=True,
    )
    with wave.open(tmp, "rb") as wf:
        sr = wf.getframerate()
        max_frames = int(sr * max_sec)
        data = wf.readframes(max_frames)
    # Trim leading quiet frames + gentle 4ms fade out
    samples = list(struct.unpack(f"<{len(data) // 2}h", data))
    start = 0
    for i, s in enumerate(samples):
        if abs(s) > 400:
            start = max(0, i - 40)
            break
    samples = samples[start:]
    fade = min(64, len(samples))
    for i in range(fade):
        samples[-1 - i] = int(samples[-1 - i] * (i / fade))
    # Normalize softly so SFX blend cleanly
    peak = max((abs(s) for s in samples), default=1)
    if peak > 0:
        gain = min(1.8, 22000.0 / peak)
        samples = [max(-32767, min(32767, int(s * gain))) for s in samples]
    with wave.open(dst, "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(11025)
        out.writeframes(struct.pack(f"<{len(samples)}h", *samples))
    os.remove(tmp)


def gen_sfx():
    for fname in os.listdir(AUDIO_DIR):
        if fname.endswith(".mod"):
            os.remove(os.path.join(AUDIO_DIR, fname))
    convert_sfx("ui_click.mp3", "sfx_click.wav", 0.14)
    convert_sfx("double_bubble.mp3", "sfx_catch.wav", 0.50)
    convert_sfx("coin.mp3", "sfx_coin.wav", 0.40)
    convert_sfx("Notification Sound 017.mp3", "sfx_dm.wav", 0.45)
    convert_sfx("legendary_pull.wav", "sfx_rare.wav", 0.85)
    convert_sfx("crate_open.mp3", "sfx_crate.wav", 0.55)
    convert_sfx("ui_error.mp3", "sfx_err.wav", 0.35)


if __name__ == "__main__":
    gen_ui_tiles()
    gen_studio_font()
    gen_kbd_pages()
    gen_scenes()
    gen_sprites()
    gen_sfx()
    print("Generated assets cleanly (website SFX only, custom keyboard pages).")
    print("graphics:", len(os.listdir(GFX_DIR)), "files")
    print("audio:", sorted(os.listdir(AUDIO_DIR)))
    total_audio = sum(os.path.getsize(os.path.join(AUDIO_DIR, f)) for f in os.listdir(AUDIO_DIR))
    print(f"total audio size: {total_audio} bytes")

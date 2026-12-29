#!/usr/bin/env python3
"""Generate Hreniuc Plaza 512x384 DS tilemap + Platinum character/NPC sprites.

Reads test assets exclusively from /tmp/pokeplatinum (outside our git repos)
and emits compact C++ const arrays to source/plaza_data.{hpp,cpp}.
"""

import math
import os
import struct
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLAT = "/tmp/pokeplatinum"
OUT_HPP = os.path.join(ROOT, "source", "plaza_data.hpp")
OUT_CPP = os.path.join(ROOT, "source", "plaza_data.cpp")
PREVIEW = "/tmp/plaza_map_preview.png"

MAP_W, MAP_H = 512, 384
TW, TH = MAP_W // 8, MAP_H // 8  # 64 x 48 tiles
PX_PER_UNIT = 18.0
ORIGIN_X, ORIGIN_Y = 256.0, 192.0


def wx(x):
    return ORIGIN_X + x * PX_PER_UNIT


def wz(z):
    return ORIGIN_Y + z * PX_PER_UNIT


def rgb_to_rgb15(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


def extract_nsbtx(path, pal_overrides=None):
    pal_overrides = pal_overrides or {}
    data = open(path, "rb").read()
    assert data[0:4] == b"BTX0", f"Not BTX0: {path}"
    tex0_off = struct.unpack_from("<I", data, 16)[0]
    tex_dict_off = tex0_off + struct.unpack_from("<H", data, tex0_off + 14)[0]
    tex_data_off = tex0_off + struct.unpack_from("<I", data, tex0_off + 20)[0]
    pal_dict_off = tex0_off + struct.unpack_from("<H", data, tex0_off + 52)[0]
    pal_data_off = tex0_off + struct.unpack_from("<I", data, tex0_off + 56)[0]

    def read_dict(doff):
        rev, count, block_sz, ptree_ofs, ptree_sz = struct.unpack_from("<BBHHH", data, doff)
        data_sec = doff + ptree_sz
        unit_size, num_bytes = struct.unpack_from("<HH", data, data_sec)
        vals_off = data_sec + 4
        names_off = vals_off + count * unit_size
        return [
            (
                data[names_off + i * 16 : names_off + (i + 1) * 16].split(b"\x00")[0].decode("ascii", "replace"),
                data[vals_off + i * unit_size : vals_off + (i + 1) * unit_size],
            )
            for i in range(count)
        ]

    pals = {n: pal_data_off + (struct.unpack_from("<H", v, 0)[0] << 3) for n, v in read_dict(pal_dict_off)}

    def decode_pal(poff, n):
        return [
            (((c & 31) * 255) // 31, (((c >> 5) & 31) * 255) // 31, (((c >> 10) & 31) * 255) // 31)
            for c in struct.unpack_from(f"<{n}H", data, poff)
        ]

    out = {}
    for name, val in read_dict(tex_dict_off):
        param, = struct.unpack_from("<I", val, 0)
        off = tex_data_off + ((param & 0xFFFF) << 3)
        w = 8 << ((param >> 20) & 7)
        h = 8 << ((param >> 23) & 7)
        fmt = (param >> 26) & 7
        c0 = (param >> 29) & 1
        pname = pal_overrides.get(name, name)
        if pname not in pals:
            for cnd in [pname + "_pl", pname.rstrip("0123456789")]:
                if cnd in pals:
                    pname = cnd
                    break
        if pname not in pals:
            continue
        if fmt not in (2, 3):
            continue
        pl = decode_pal(pals[pname], 16 if fmt == 3 else 4)
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        px = im.load()
        if fmt == 3:
            for y in range(h):
                for x in range(w):
                    b = data[off + (y * w + x) // 2]
                    idx = (b & 0xF) if (x % 2 == 0) else (b >> 4)
                    if not (c0 and idx == 0):
                        px[x, y] = (*pl[idx], 255)
        else:
            for y in range(h):
                for x in range(w):
                    b = data[off + (y * w + x) // 4]
                    idx = (b >> ((x % 4) * 2)) & 3
                    if not (c0 and idx == 0):
                        px[x, y] = (*pl[idx], 255)
        out[name] = im
    return out


def tile_paste(dst, src, x0, y0, x1, y1):
    sw, sh = src.size
    for y in range(y0, y1, sh):
        for x in range(x0, x1, sw):
            crop_w = min(sw, x1 - x)
            crop_h = min(sh, y1 - y)
            if crop_w <= 0 or crop_h <= 0:
                continue
            patch = src.crop((0, 0, crop_w, crop_h))
            dst.paste(patch, (x, y), patch)


def draw_building(img, bank_grid, x, y, w, h, roof_patch, wall_patch, sign_patch=None, door_col=(48, 34, 28), bank=3):
    """Draw a crisp top-down Sinnoh-style building with authentic Platinum texture patches."""
    d = ImageDraw.Draw(img)
    roof_h = int(h * 0.58)
    # Soft drop shadow underneath
    d.rectangle((x + 2, y + h - 2, x + w + 2, y + h + 3), fill=(26, 48, 34, 255))
    # Roof
    rp = roof_patch.resize((w, roof_h), Image.NEAREST)
    img.paste(rp, (x, y))
    # Dark roof eaves & outline
    d.rectangle((x, y, x + w - 1, y + roof_h - 1), outline=(28, 30, 42, 255))
    d.line((x + 1, y + 1, x + w - 2, y + 1), fill=(230, 236, 248, 255))
    d.line((x + 1, y + roof_h - 2, x + w - 2, y + roof_h - 2), fill=(28, 30, 42, 255))
    # Wall
    wp = wall_patch.resize((w, h - roof_h), Image.NEAREST)
    img.paste(wp, (x, y + roof_h))
    d.rectangle((x, y + roof_h, x + w - 1, y + h - 1), outline=(36, 32, 42, 255))
    # Centered door
    dw, dh = 10, min(11, h - roof_h - 2)
    dx = x + (w - dw) // 2
    dy = y + h - dh
    d.rectangle((dx, dy, dx + dw - 1, dy + dh - 1), fill=door_col, outline=(22, 18, 24, 255))
    d.point((dx + dw - 3, dy + dh // 2), fill=(244, 210, 96, 255))
    # Two warm windows
    if w >= 38 and h - roof_h >= 12:
        for wx_ in (x + 5, x + w - 12):
            wy_ = y + roof_h + 3
            d.rectangle((wx_, wy_, wx_ + 6, wy_ + 6), fill=(154, 218, 244, 255), outline=(32, 34, 48, 255))
            d.line((wx_ + 1, wy_ + 1, wx_ + 5, wy_ + 1), fill=(224, 246, 255, 255))
    # Optional authentic Platinum roof sign (e.g. SHOP / P.C)
    if sign_patch is not None:
        sw, sh = sign_patch.size
        sx = x + (w - sw) // 2
        sy = y + max(2, (roof_h - sh) // 2)
        img.paste(sign_patch, (sx, sy))
    # Assign tile bank
    for ty in range(max(0, y // 8), min(TH, (y + h + 7) // 8)):
        for tx in range(max(0, x // 8), min(TW, (x + w + 7) // 8)):
            bank_grid[ty][tx] = bank


def build_map_and_collision():
    m0 = extract_nsbtx(
        os.path.join(PLAT, "res/field/mapmodels/texture_sets/map_texture_set_000.nsbtx"),
        {"ngrass": "grass", "nsand": "sandset", "nsandp": "sandset"},
    )
    p0 = extract_nsbtx(
        os.path.join(PLAT, "res/field/props/texture_sets/prop_texture_set_000.nsbtx"),
    )

    canvas = Image.new("RGBA", (MAP_W, MAP_H), (72, 136, 84, 255))
    d = ImageDraw.Draw(canvas)
    bank_grid = [[0 for _ in range(TW)] for _ in range(TH)]
    collision = [[0 for _ in range(TW)] for _ in range(TH)]

    def mark_bank(x, y, w, h, bank):
        for ty in range(max(0, y // 8), min(TH, (y + h + 7) // 8)):
            for tx in range(max(0, x // 8), min(TW, (x + w + 7) // 8)):
                bank_grid[ty][tx] = bank

    def mark_circle_bank(cx, cy, rx, ry, bank):
        for ty in range(TH):
            for tx in range(TW):
                px_ = tx * 8 + 4
                py_ = ty * 8 + 4
                if ((px_ - cx) / rx) ** 2 + ((py_ - cy) / ry) ** 2 <= 1.0:
                    bank_grid[ty][tx] = bank

    def mark_rect_col(x, y, w, h, val=1):
        for ty in range(max(0, y // 8), min(TH, (y + h + 7) // 8)):
            for tx in range(max(0, x // 8), min(TW, (x + w + 7) // 8)):
                collision[ty][tx] = val

    # 1. Lush Sinnoh meadow grass harmonized with Platinum tree01
    # Remap cyan-tinted raw ngrass/flower palettes to authentic meadow greens
    def to_meadow_green(im_rgba, strip_bg=False):
        out = im_rgba.copy()
        opx = out.load()
        sw, sh = out.size
        bg_c = opx[0, 0] if strip_bg else None
        for yy in range(sh):
            for xx in range(sw):
                r, g, b, a = opx[xx, yy]
                if a == 0:
                    continue
                if strip_bg and abs(r - bg_c[0]) < 18 and abs(g - bg_c[1]) < 18 and abs(b - bg_c[2]) < 18:
                    opx[xx, yy] = (0, 0, 0, 0)
                    continue
                if b > r + 40 and g > r + 40:
                    # Remap teal/cyan slot to lush Platinum meadow green
                    lum = (r * 0.2 + g * 0.5 + b * 0.3) / 255.0
                    nr = int(42 + lum * 72)
                    ng = int(96 + lum * 88)
                    nb = int(46 + lum * 42)
                    opx[xx, yy] = (min(255, nr), min(255, ng), min(255, nb), 255)
        return out

    meadow = Image.new("RGBA", (16, 16), (92, 158, 76, 255))
    mpx = meadow.load()
    # Gentle Sinnoh grass speckle texture derived from lgreen
    raw_g = m0["lgreen"]
    gpx = raw_g.load()
    for y in range(16):
        for x in range(16):
            r, g, b, a = gpx[x, y]
            lum = (r + g + b) / (3.0 * 255.0)
            if lum > 0.78:
                mpx[x, y] = (108, 174, 86, 255)
            elif lum > 0.62:
                mpx[x, y] = (92, 158, 76, 255)
            else:
                mpx[x, y] = (78, 142, 66, 255)
    tile_paste(canvas, meadow, 0, 0, MAP_W, MAP_H)

    # Scatter subtle Platinum wildflowers (nhana / shana) with transparent background
    nhana = to_meadow_green(m0["nhana"].convert("RGBA"), strip_bg=True)
    shana = to_meadow_green(m0["shana"].convert("RGBA"), strip_bg=True)
    for (fx, fy, fl) in [
        (112, 168, nhana), (128, 176, shana), (184, 240, nhana), (168, 256, shana),
        (320, 128, shana), (336, 136, nhana), (352, 240, nhana), (336, 256, shana),
        (144, 320, nhana), (160, 328, shana), (304, 312, shana), (320, 328, nhana),
        (208, 96, shana), (296, 96, nhana), (64, 152, shana), (440, 296, nhana),
    ]:
        canvas.paste(fl, (fx, fy), fl)

    # 2. Roads & Central Flagstone Plaza (Bank 1 — tile-aligned 8px edges for low unique count)
    cobble_src = m0["koto_brik2"].crop((0, 0, 16, 16))
    flag_src = m0["flagstone"].crop((0, 0, 32, 32))

    def draw_path(x1, z1, x2, z2, half_tiles=1):
        steps = max(12, int(math.hypot(wx(x2) - wx(x1), wz(z2) - wz(z1)) // 8))
        for i in range(steps + 1):
            t = i / steps
            tx = int((wx(x1) + (wx(x2) - wx(x1)) * t) // 8)
            ty = int((wz(z1) + (wz(z2) - wz(z1)) * t) // 8)
            for dy in range(-half_tiles, half_tiles + 1):
                for dx in range(-half_tiles, half_tiles + 1):
                    rx, ry = tx + dx, ty + dy
                    if 0 <= rx < TW and 0 <= ry < TH:
                        patch = cobble_src.crop(((rx % 2) * 8, (ry % 2) * 8, (rx % 2) * 8 + 8, (ry % 2) * 8 + 8))
                        canvas.paste(patch, (rx * 8, ry * 8))
                        bank_grid[ry][rx] = 1

    draw_path(0, 0, 0, -8.5, 1)      # North Home Portal
    draw_path(0, 0, -7.2, -4.1, 1)   # NW Pier Shore
    draw_path(0, 0, -9.4, 2.8, 1)    # Garrick Forge
    draw_path(0, 0, -9.5, 5.8, 1)    # Lyra Quests
    draw_path(0, 0, 9.5, -5.8, 1)    # Barnaby Shop
    draw_path(0, 0, 7.8, 1.5, 1)     # East Crystal Cove
    draw_path(0, 0, 9.5, 5.8, 1)     # Orin Trade
    draw_path(0, 0, 0, 8.2, 1)       # South Promenade

    # Central octagonal/circular flagstone plaza (0, 0)
    cx0, cy0 = int(wx(0)), int(wz(0))
    for ty in range(TH):
        for tx in range(TW):
            px_, py_ = tx * 8 + 4, ty * 8 + 4
            dist = math.hypot((px_ - cx0) / 88.0, (py_ - cy0) / 76.0)
            if dist <= 1.0:
                if dist >= 0.90:
                    d.rectangle((tx * 8, ty * 8, tx * 8 + 7, ty * 8 + 7), fill=(86, 88, 106, 255))
                else:
                    patch = flag_src.crop(((tx % 4) * 8, (ty % 4) * 8, (tx % 4) * 8 + 8, (ty % 4) * 8 + 8))
                    canvas.paste(patch, (tx * 8, ty * 8))
                bank_grid[ty][tx] = 1

    # 3. Water Basins & Walkable NW Wooden Pier (Bank 2 — reserved shimmer slots 12..15)
    water_col = (44, 108, 184, 255)
    water_hi = (78, 152, 224, 255)
    water_deep = (30, 82, 148, 255)
    water_rim = (128, 118, 96, 255)

    def paint_water_ellipse(cx_w, cz_w, rx_w, rz_w, collide=True):
        cx_, cy_ = wx(cx_w), wz(cz_w)
        rx_, ry_ = rx_w * PX_PER_UNIT, rz_w * PX_PER_UNIT
        # Crisp tile-aligned rim + water
        for ty in range(TH):
            for tx in range(TW):
                px_, py_ = tx * 8 + 4, ty * 8 + 4
                nd = ((px_ - cx_) / rx_) ** 2 + ((py_ - cy_) / ry_) ** 2
                if nd <= 1.24:
                    bank_grid[ty][tx] = 2
                    if nd > 0.96:
                        d.rectangle((tx * 8, ty * 8, tx * 8 + 7, ty * 8 + 7), fill=water_rim)
                    else:
                        col = water_deep if nd < 0.38 else water_col
                        d.rectangle((tx * 8, ty * 8, tx * 8 + 7, ty * 8 + 7), fill=col)
                        # Shimmer line accents
                        if (tx + ty * 3) % 5 == 0:
                            d.line((tx * 8 + 1, ty * 8 + 3, tx * 8 + 5, ty * 8 + 3), fill=water_hi)
                        if collide:
                            collision[ty][tx] = 1

    # NW Sky-Lagoon
    paint_water_ellipse(-10.4, -6.0, 2.85, 2.28, collide=True)
    # East Crystal Cove
    paint_water_ellipse(10.6, 1.5, 2.15, 2.00, collide=True)

    # Walkable NW Wooden Pier using authentic Platinum `bridge` planks
    pier_x0, pier_y0 = int(wx(-10.3)), int(wz(-5.7))
    pier_x1, pier_y1 = int(wx(-6.9)), int(wz(-4.3))
    pier_x0, pier_y0 = (pier_x0 // 8) * 8, (pier_y0 // 8) * 8
    pier_x1, pier_y1 = ((pier_x1 + 7) // 8) * 8, ((pier_y1 + 7) // 8) * 8
    plank = m0["bridge"].crop((32, 0, 64, 32)).resize((16, 16), Image.NEAREST)
    tile_paste(canvas, plank, pier_x0, pier_y0, pier_x1, pier_y1)
    d.rectangle((pier_x0, pier_y0, pier_x1 - 1, pier_y1 - 1), outline=(72, 48, 32, 255))
    mark_bank(pier_x0, pier_y0, pier_x1 - pier_x0, pier_y1 - pier_y0, 2)
    mark_rect_col(pier_x0, pier_y0, pier_x1 - pier_x0, pier_y1 - pier_y0, 0)  # WALKABLE!

    # Central Fountain at (0, 0)
    f_r = 32
    d.ellipse((cx0 - f_r, cy0 - f_r, cx0 + f_r, cy0 + f_r), fill=(164, 168, 184, 255), outline=(56, 58, 72, 255))
    d.ellipse((cx0 - 25, cy0 - 25, cx0 + 25, cy0 + 25), fill=water_col, outline=(88, 92, 110, 255))
    d.ellipse((cx0 - 10, cy0 - 10, cx0 + 10, cy0 + 10), fill=(196, 200, 214, 255), outline=(64, 66, 82, 255))
    d.ellipse((cx0 - 5, cy0 - 5, cx0 + 5, cy0 + 5), fill=(138, 224, 255, 255))
    d.line((cx0 - 18, cy0 - 12, cx0 - 10, cy0 - 12), fill=water_hi)
    d.line((cx0 + 10, cy0 + 10, cx0 + 18, cy0 + 10), fill=water_hi)
    mark_circle_bank(cx0, cy0, f_r + 4, f_r + 4, 2)
    for ty in range(TH):
        for tx in range(TW):
            if math.hypot(tx * 8 + 4 - cx0, ty * 8 + 4 - cy0) < 34:
                collision[ty][tx] = 1

    # 4. Authentic Platinum Landmarks / Buildings (Bank 3)
    fsloof = p0["fsloof"]
    pcloof = p0["pcloof"]
    t1_h01 = p0["t1_h01"]
    t2_h01 = p0["t2_h01"]
    gate_1 = p0["gate_1"]

    def solid_patch(rgb, w=16, h=16, stripe_rgb=None):
        p = Image.new("RGBA", (w, h), (*rgb, 255))
        if stripe_rgb:
            pd = ImageDraw.Draw(p)
            for yy in range(0, h, 4):
                pd.line((0, yy, w - 1, yy), fill=(*stripe_rgb, 255))
        return p

    # Barnaby's Shop (NE, behind NPC at (9.5, -5.8)) — clean Poké Mart blue roof + authentic SHOP sign
    shop_roof = solid_patch((48, 114, 212), 16, 16, (72, 142, 236))
    shop_wall = solid_patch((212, 206, 196), 16, 16, (192, 186, 176))
    shop_sign = fsloof.crop((22, 0, 58, 14))
    draw_building(canvas, bank_grid, 392, 32, 56, 48, shop_roof, shop_wall, shop_sign, (42, 68, 128), bank=3)
    mark_rect_col(392, 32, 56, 48, 1)

    # Garrick's Forge (West, behind NPC at (-9.4, 2.8)) — clean warm red-orange roof + brick wall + P.C/sign
    forge_roof = solid_patch((214, 96, 42), 16, 16, (238, 132, 68))
    forge_wall = m0["koto_brick"].crop((0, 0, 32, 32))
    draw_building(canvas, bank_grid, 40, 192, 48, 48, forge_roof, forge_wall, None, (88, 42, 28), bank=3)
    mark_rect_col(40, 192, 48, 48, 1)

    # Lyra's Cottage (SW, behind NPC at (-9.5, 5.8)) — clean Sinnoh teal roof
    lyra_roof = solid_patch((42, 132, 114), 16, 16, (62, 158, 138))
    lyra_wall = solid_patch((222, 212, 196), 16, 16, (202, 192, 176))
    draw_building(canvas, bank_grid, 40, 288, 48, 40, lyra_roof, lyra_wall, None, (84, 52, 118), bank=3)
    mark_rect_col(40, 288, 48, 40, 1)

    # Orin's Trade Post (SE, behind NPC at (9.5, 5.8)) — clean Sinnoh cobalt roof
    orin_roof = solid_patch((58, 108, 198), 16, 16, (82, 134, 224))
    orin_wall = solid_patch((222, 212, 196), 16, 16, (202, 192, 176))
    draw_building(canvas, bank_grid, 424, 288, 48, 40, orin_roof, orin_wall, None, (36, 98, 92), bank=3)
    mark_rect_col(424, 288, 48, 40, 1)

    # North Home Portal Arch (0, -9.0)
    gx, gy = 232, 8
    gate_patch = gate_1.crop((0, 0, 32, 32)).resize((48, 24), Image.NEAREST)
    canvas.paste(gate_patch, (gx, gy))
    d.rectangle((gx, gy, gx + 47, gy + 23), outline=(42, 38, 54, 255))
    d.ellipse((gx + 14, gy + 6, gx + 34, gy + 23), fill=(116, 86, 206, 255), outline=(228, 210, 255, 255))
    d.ellipse((gx + 18, gy + 10, gx + 30, gy + 22), fill=(176, 152, 255, 255))
    mark_bank(gx, gy, 48, 24, 3)

    # 5. Outer Platinum `tree01` border ring (Bank 0)
    tree_canopy = m0["tree01"].crop((0, 0, 32, 32))
    # Place 32x32 canopy trees cleanly around the perimeter
    for x in range(0, MAP_W, 32):
        if abs(x + 16 - wx(0)) > 26:  # leave North Portal arch open
            canvas.paste(tree_canopy, (x, 0), tree_canopy)
            mark_bank(x, 0, 32, 32, 0)
        canvas.paste(tree_canopy, (x, MAP_H - 32), tree_canopy)
        mark_bank(x, MAP_H - 32, 32, 32, 0)
    for y in range(32, MAP_H - 32, 32):
        canvas.paste(tree_canopy, (0, y), tree_canopy)
        mark_bank(0, y, 32, 32, 0)
        canvas.paste(tree_canopy, (MAP_W - 32, y), tree_canopy)
        mark_bank(MAP_W - 32, y, 32, 32, 0)

    # Solid outer bounds matching server.js PUBLIC_WORLD_AREAS.general
    for ty in range(TH):
        for tx in range(TW):
            xw = (tx * 8 + 4 - ORIGIN_X) / PX_PER_UNIT
            zw = (ty * 8 + 4 - ORIGIN_Y) / PX_PER_UNIT
            if xw < -12.8 or xw > 12.8 or zw < -8.6 or zw > 8.6:
                collision[ty][tx] = 1

    # Ensure spawn (0, 6.8) and spaces right next to every NPC are walkable
    for (sx, sz) in [(0, 6.8), (9.5, -5.0), (-9.0, 2.8), (-9.0, 5.8), (9.0, 5.8), (3.8, 3.4), (-8.5, -5.0)]:
        tx = int(wx(sx) // 8)
        ty = int(wz(sz) // 8)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if 1 <= ty + dy < TH - 1 and 1 <= tx + dx < TW - 1:
                    if not (math.hypot(sx, sz) < 2.2):
                        collision[ty + dy][tx + dx] = 0

    canvas.convert("RGB").save(PREVIEW)
    print(f"Saved visual preview: {PREVIEW}")
    return canvas.convert("RGB"), bank_grid, collision


def quantize_bank(img, bank_grid, bank_idx, reserve_shimmer=False):
    pixels = []
    px = img.load()
    for ty in range(TH):
        for tx in range(TW):
            if bank_grid[ty][tx] != bank_idx:
                continue
            for y in range(ty * 8, ty * 8 + 8):
                for x in range(tx * 8, tx * 8 + 8):
                    pixels.append(px[x, y])
    if not pixels:
        return [(0, 0, 0)] * 16

    n_colors = 11 if reserve_shimmer else 15
    strip = Image.new("RGB", (len(pixels), 1))
    strip.putdata(pixels)
    q = strip.quantize(colors=n_colors, method=Image.MEDIANCUT)
    raw = q.getpalette()[: n_colors * 3]
    pal = [(0, 0, 0)]  # index 0
    for i in range(0, len(raw), 3):
        pal.append((raw[i], raw[i + 1], raw[i + 2]))
    while len(pal) < (12 if reserve_shimmer else 16):
        pal.append((0, 0, 0))
    if reserve_shimmer:
        # Slots 12..15: gentle water shimmer colors cycled on DS hardware
        pal.extend([
            (72, 148, 224),
            (108, 184, 244),
            (156, 218, 255),
            (88, 164, 232),
        ])
    return pal[:16]


def pack_tile_4bpp(tile_indices):
    out = bytearray(32)
    for y in range(8):
        for x in range(0, 8, 2):
            c0 = tile_indices[y * 8 + x] & 0xF
            c1 = tile_indices[y * 8 + x + 1] & 0xF
            out[y * 4 + x // 2] = c0 | (c1 << 4)
    return bytes(out)


def encode_map(img, bank_grid):
    pals_rgb = [
        quantize_bank(img, bank_grid, 0, False),
        quantize_bank(img, bank_grid, 1, False),
        quantize_bank(img, bank_grid, 2, True),
        quantize_bank(img, bank_grid, 3, False),
    ]
    px = img.load()
    # Precompute nearest color lookup cache per bank
    caches = [{} for _ in range(4)]

    def nearest_idx(bank, rgb):
        c = caches[bank]
        if rgb in c:
            return c[rgb]
        pal = pals_rgb[bank]
        r, g, b = rgb
        max_i = 12 if bank == 2 else 16
        best_i, best_d = 1, 1e12
        for idx in range(1, max_i):
            pr, pg, pb = pal[idx]
            d = (r - pr) ** 2 + (g - pg) ** 2 + (b - pb) ** 2
            if d < best_d:
                best_d = d
                best_i = idx
        c[rgb] = best_i
        return best_i

    unique_tiles = []
    tile_to_id = {}
    grid_entries = [[0 for _ in range(TW)] for _ in range(TH)]

    for ty in range(TH):
        for tx in range(TW):
            bank = bank_grid[ty][tx]
            idxs = []
            for y in range(ty * 8, ty * 8 + 8):
                for x in range(tx * 8, tx * 8 + 8):
                    idxs.append(nearest_idx(bank, px[x, y]))
            packed = pack_tile_4bpp(idxs)
            tid = tile_to_id.get(packed)
            if tid is None:
                tid = len(unique_tiles)
                tile_to_id[packed] = tid
                unique_tiles.append(packed)
            ds_pal = 10 + bank
            grid_entries[ty][tx] = ((ds_pal & 0xF) << 12) | (tid & 0x3FF)

    print(f"Unique 8x8 tiles: {len(unique_tiles)} (limit 1024, target <= 960)")
    assert len(unique_tiles) <= 960, f"Too many unique tiles: {len(unique_tiles)}"

    # Pack into DS BgSize_T_512x512 4-screen-block layout (4096 u16 entries)
    # Block 0: TL (0..31, 0..31), Block 1: TR (32..63, 0..31)
    # Block 2: BL (0..31, 32..63), Block 3: BR (32..63, 32..63)
    ds_map = [0] * 4096
    for y in range(64):
        src_y = y if y < TH else (TH - 1)
        for x in range(64):
            blk = (1 if x >= 32 else 0) + (2 if y >= 32 else 0)
            lx = x & 31
            ly = y & 31
            ds_map[blk * 1024 + ly * 32 + lx] = grid_entries[src_y][x]

    pals_rgb15 = [[rgb_to_rgb15(r, g, b) for (r, g, b) in pal] for pal in pals_rgb]
    return unique_tiles, ds_map, pals_rgb15


def encode_sprite_frame(im_p, frame_idx):
    """Extract a 32x32 frame from a vertical Platinum spritesheet into DS 4bpp OAM tile order."""
    crop = im_p.crop((0, frame_idx * 32, 32, frame_idx * 32 + 32))
    px = crop.load()
    out = bytearray(512)
    t_off = 0
    for ty in range(4):
        for tx in range(4):
            for y in range(8):
                for x in range(0, 8, 2):
                    c0 = px[tx * 8 + x, ty * 8 + y] & 0xF
                    c1 = px[tx * 8 + x + 1, ty * 8 + y] & 0xF
                    out[t_off + y * 4 + x // 2] = c0 | (c1 << 4)
            t_off += 32
    return bytes(out)


def sprite_pal_rgb15(im_p):
    raw = im_p.getpalette() or [0] * 48
    out = []
    for i in range(16):
        r, g, b = raw[i * 3 : i * 3 + 3]
        out.append(rgb_to_rgb15(r, g, b))
    out[0] = 0
    return out


def extract_sprites():
    walk_indices = [0, 1, 3, 4, 5, 7, 8, 9, 11, 12, 13, 15]  # U(3), D(3), L(3), R(3)
    pm = Image.open(os.path.join(PLAT, "res/graphics/field_sprites/player/player_m.png"))
    pf = Image.open(os.path.join(PLAT, "res/graphics/field_sprites/player/player_f.png"))
    pm_frames = [encode_sprite_frame(pm, i) for i in walk_indices]
    pf_frames = [encode_sprite_frame(pf, i) for i in walk_indices]
    pm_pal = sprite_pal_rgb15(pm)
    pf_pal = sprite_pal_rgb15(pf)

    npc_files = ["cashier_m.png", "beauty.png", "collector.png", "camper.png", "artist.png"]
    npc_frames = []
    npc_pals = []
    for fn in npc_files:
        im = Image.open(os.path.join(PLAT, "res/graphics/field_sprites/npc", fn))
        npc_frames.append(encode_sprite_frame(im, 4))  # front-facing idle
        npc_pals.append(sprite_pal_rgb15(im))
    return pm_frames, pm_pal, pf_frames, pf_pal, npc_frames, npc_pals


def fmt_hex_bytes(b, indent="    ", per_line=16):
    lines = []
    for i in range(0, len(b), per_line):
        chunk = b[i : i + per_line]
        lines.append(indent + ", ".join(f"0x{x:02x}" for x in chunk) + ",")
    return "\n".join(lines)


def fmt_hex_u16(vals, indent="    ", per_line=16):
    lines = []
    for i in range(0, len(vals), per_line):
        chunk = vals[i : i + per_line]
        lines.append(indent + ", ".join(f"0x{x:04x}" for x in chunk) + ",")
    return "\n".join(lines)


def write_cpp(unique_tiles, ds_map, pals_rgb15, collision, pm_frames, pm_pal, pf_frames, pf_pal, npc_frames, npc_pals):
    tiles_blob = b"".join(unique_tiles)
    col_flat = [collision[ty][tx] for ty in range(TH) for tx in range(TW)]

    hpp = f"""#ifndef HCHAT_PLAZA_DATA_HPP
#define HCHAT_PLAZA_DATA_HPP

#include <nds.h>

static const int PLAZA_TILE_W = {TW};
static const int PLAZA_TILE_H = {TH};
static const int PLAZA_MAP_W  = {MAP_W};
static const int PLAZA_MAP_H  = {MAP_H};
static const u32 PLAZA_TILES_LEN = {len(tiles_blob)};

extern const u8  PLAZA_TILES[{len(tiles_blob)}];
extern const u16 PLAZA_MAP[4096];
extern const u16 PLAZA_PALS[4][16];
extern const u8  PLAZA_COLLISION[{len(col_flat)}];

extern const u8  SPR_PLAYER_M_FRAMES[12][512];
extern const u16 SPR_PLAYER_M_PAL[16];
extern const u8  SPR_PLAYER_F_FRAMES[12][512];
extern const u16 SPR_PLAYER_F_PAL[16];

extern const u8  SPR_NPC_FRAMES[5][512];
extern const u16 SPR_NPC_PALS[5][16];

#endif
"""

    cpp_parts = [
        '#include "plaza_data.hpp"\n',
        f"const u8 PLAZA_TILES[{len(tiles_blob)}] = {{\n{fmt_hex_bytes(tiles_blob)}\n}};\n",
        f"const u16 PLAZA_MAP[4096] = {{\n{fmt_hex_u16(ds_map)}\n}};\n",
        "const u16 PLAZA_PALS[4][16] = {\n" + "\n".join(
            "    { " + ", ".join(f"0x{c:04x}" for c in pal) + " }," for pal in pals_rgb15
        ) + "\n};\n",
        f"const u8 PLAZA_COLLISION[{len(col_flat)}] = {{\n" + "\n".join(
            "    " + ", ".join(str(x) for x in col_flat[i : i + 64]) + "," for i in range(0, len(col_flat), 64)
        ) + "\n};\n",
        "const u8 SPR_PLAYER_M_FRAMES[12][512] = {\n" + "\n".join(
            "    {\n" + fmt_hex_bytes(fr, "        ", 16) + "\n    }," for fr in pm_frames
        ) + "\n};\n",
        "const u16 SPR_PLAYER_M_PAL[16] = {\n    " + ", ".join(f"0x{c:04x}" for c in pm_pal) + "\n};\n",
        "const u8 SPR_PLAYER_F_FRAMES[12][512] = {\n" + "\n".join(
            "    {\n" + fmt_hex_bytes(fr, "        ", 16) + "\n    }," for fr in pf_frames
        ) + "\n};\n",
        "const u16 SPR_PLAYER_F_PAL[16] = {\n    " + ", ".join(f"0x{c:04x}" for c in pf_pal) + "\n};\n",
        "const u8 SPR_NPC_FRAMES[5][512] = {\n" + "\n".join(
            "    {\n" + fmt_hex_bytes(fr, "        ", 16) + "\n    }," for fr in npc_frames
        ) + "\n};\n",
        "const u16 SPR_NPC_PALS[5][16] = {\n" + "\n".join(
            "    { " + ", ".join(f"0x{c:04x}" for c in pal) + " }," for pal in npc_pals
        ) + "\n};\n",
    ]

    with open(OUT_HPP, "w") as f:
        f.write(hpp)
    with open(OUT_CPP, "w") as f:
        f.write("\n".join(cpp_parts))
    print(f"Wrote {OUT_HPP} and {OUT_CPP} (tiles={len(tiles_blob)} bytes)")


if __name__ == "__main__":
    img, bank_grid, collision = build_map_and_collision()
    unique_tiles, ds_map, pals_rgb15 = encode_map(img, bank_grid)
    pm_f, pm_p, pf_f, pf_p, npc_f, npc_p = extract_sprites()
    write_cpp(unique_tiles, ds_map, pals_rgb15, collision, pm_f, pm_p, pf_f, pf_p, npc_f, npc_p)

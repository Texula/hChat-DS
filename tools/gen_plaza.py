#!/usr/bin/env python3
"""Extract authentic Pokémon Platinum 3D .nsbmd models, terrain textures, and
linear 32x32 4bpp character/NPC billboard textures from /tmp/pokeplatinum.

Generates compact C++ const arrays in source/plaza_data.{hpp,cpp}.
Zero cloned pokeplatinum files enter the hChat-DS or hreniuc.net git repos.
"""

import os
import struct
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLAT = "/tmp/pokeplatinum"
OUT_HPP = os.path.join(ROOT, "source", "plaza_data.hpp")
OUT_CPP = os.path.join(ROOT, "source", "plaza_data.cpp")

PROPS_SPEC = [
    ("PROP_TREE",        "prop_model_001.nsbmd"),  # tree01 (3D pine tree)
    ("PROP_FOUNTAIN",    "prop_model_003.nsbmd"),  # funsui (Jubilife fountain)
    ("PROP_PC",          "prop_model_004.nsbmd"),  # pc (Garrick's workshop)
    ("PROP_MART",        "prop_model_005.nsbmd"),  # fs (Barnaby's SHOP mart)
    ("PROP_ROCK",        "prop_model_007.nsbmd"),  # f_iwa_00 (3D boulder)
    ("PROP_LAMP",        "prop_model_015.nsbmd"),  # c1_o01 (streetlight)
    ("PROP_HOUSE_GREEN", "prop_model_022.nsbmd"),  # t1_h01 (Lyra's cottage)
    ("PROP_HOUSE_BLUE",  "prop_model_025.nsbmd"),  # t2_s02 (Orin's cottage)
]

# Nitro texture format -> bytes per pixel (numerator / denominator)
FMT_BITS = {1: 8, 2: 2, 3: 4, 4: 8, 6: 8, 7: 16}


def rgb_to_rgb15(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


def read_res_dict(data, doff):
    rev, count, block_sz, dummy, ofs_entry = struct.unpack_from("<BBHHH", data, doff)
    data_sec = doff + ofs_entry
    unit_size, num_bytes = struct.unpack_from("<HH", data, data_sec)
    vals_off = data_sec + 4
    names_off = vals_off + count * unit_size
    out = []
    for i in range(count):
        val = data[vals_off + i * unit_size : vals_off + (i + 1) * unit_size]
        name = data[names_off + i * 16 : names_off + (i + 1) * 16].split(b"\x00")[0].decode("ascii", "replace")
        out.append((name, val))
    return out


def size_code(px):
    return {8: 0, 16: 1, 32: 2, 64: 3, 128: 4, 256: 5, 512: 6, 1024: 7}[px]


def parse_tex0(data, tex0_off):
    assert data[tex0_off : tex0_off + 4] == b"TEX0"
    td_off = tex0_off + struct.unpack_from("<H", data, tex0_off + 14)[0]
    t_data_off = tex0_off + struct.unpack_from("<I", data, tex0_off + 20)[0]
    pd_off = tex0_off + struct.unpack_from("<H", data, tex0_off + 52)[0]
    p_data_off = tex0_off + struct.unpack_from("<I", data, tex0_off + 56)[0]

    texs = {}
    for name, val in read_res_dict(data, td_off):
        param, = struct.unpack_from("<I", val, 0)
        off = t_data_off + ((param & 0xFFFF) << 3)
        w = 8 << ((param >> 20) & 7)
        h = 8 << ((param >> 23) & 7)
        fmt = (param >> 26) & 7
        c0 = (param >> 29) & 1
        if fmt not in FMT_BITS:
            continue
        sz = (w * h * FMT_BITS[fmt]) // 8
        raw = bytes(data[off : off + sz])
        texs[name] = {
            "name": name,
            "w": w,
            "h": h,
            "fmt": fmt,
            "c0": c0,
            "raw": raw,
        }

    pals = {}
    p_entries = read_res_dict(data, pd_off)
    for idx, (name, val) in enumerate(p_entries):
        poff_rel = struct.unpack_from("<H", val, 0)[0] << 3
        pals[name] = (p_data_off + poff_rel, idx)
    # Compute byte lengths safely by sorting palette offsets
    max_end = len(data)
    sorted_offs = sorted(set(v[0] for v in pals.values()))
    off_to_len = {}
    for i, o in enumerate(sorted_offs):
        nxt = sorted_offs[i + 1] if i + 1 < len(sorted_offs) else max_end
        off_to_len[o] = min(512, max(8, nxt - o))

    pal_bytes = {}
    for name, (poff, _) in pals.items():
        plen = off_to_len[poff]
        # Round to even halfwords
        plen &= ~1
        u16s = list(struct.unpack_from(f"<{plen // 2}H", data, poff))
        pal_bytes[name] = u16s

    return texs, pal_bytes


def extract_models():
    textures = []     # list of dicts
    tex_dedup = {}    # (w, h, fmt, c0, raw) -> tex_id
    palettes = []     # list of u16 lists
    pal_dedup = {}    # tuple(u16s) -> pal_id

    def intern_tex(tdict, c0_override=None):
        c0 = tdict["c0"] if c0_override is None else (tdict["c0"] | c0_override)
        key = (tdict["w"], tdict["h"], tdict["fmt"], c0, tdict["raw"])
        if key in tex_dedup:
            return tex_dedup[key]
        tid = len(textures)
        tex_dedup[key] = tid
        textures.append({
            "name": tdict["name"],
            "w": tdict["w"],
            "h": tdict["h"],
            "fmt": tdict["fmt"],
            "c0": c0,
            "raw": tdict["raw"],
        })
        return tid

    def intern_pal(u16s, fmt):
        need = 4 if fmt == 2 else (8 if fmt == 6 else (32 if fmt == 1 else (16 if fmt == 3 else 256)))
        padded = list(u16s[:need])
        while len(padded) < need:
            padded.append(0)
        key = tuple(padded)
        if key in pal_dedup:
            return pal_dedup[key]
        pid = len(palettes)
        pal_dedup[key] = pid
        palettes.append(padded)
        return pid

    all_dls = []      # list of u32 word lists
    all_draws = []    # list of dicts
    models = []       # list of dicts

    for tag, fn in PROPS_SPEC:
        path = os.path.join(PLAT, "res/field/props/models", fn)
        data = open(path, "rb").read()
        mdl0_off, tex0_off = struct.unpack_from("<II", data, 16)
        texs, pals = parse_tex0(data, tex0_off)

        _, mval = read_res_dict(data, mdl0_off + 8)[0]
        m = mdl0_off + struct.unpack_from("<I", mval, 0)[0]
        _, ofs_sbc, ofs_mat, ofs_shp, _ = struct.unpack_from("<IIIII", data, m)
        pos_scale = struct.unpack_from("<i", data, m + 28)[0] / 4096.0

        mat_base = m + ofs_mat
        ofs_t2m, ofs_p2m = struct.unpack_from("<HH", data, mat_base)
        mats = read_res_dict(data, mat_base + 4)
        t2m = read_res_dict(data, mat_base + ofs_t2m)
        p2m = read_res_dict(data, mat_base + ofs_p2m)

        mat_to_tex = {}
        for tn, tv in t2m:
            rel, nm, _ = struct.unpack_from("<HBB", tv, 0)
            for mid in data[mat_base + rel : mat_base + rel + nm]:
                mat_to_tex[mid] = tn

        mat_to_pal = {}
        for pn, pv in p2m:
            rel, nm, _ = struct.unpack_from("<HBB", pv, 0)
            for mid in data[mat_base + rel : mat_base + rel + nm]:
                mat_to_pal[mid] = pn

        shps = read_res_dict(data, m + ofs_shp)

        # Parse SBC draw order
        sbc = data[m + ofs_sbc : m + ofs_mat]
        pairs = []
        cur_mat = 0
        i = 0
        while i < len(sbc):
            cmd = sbc[i]
            op = cmd & 0x1F
            flg = (cmd >> 5) & 0x7
            if op == 1:
                break
            elif op == 0 or op == 11:
                i += 1
            elif op == 2:
                i += 3
            elif op == 3 or op == 4:
                if op == 4:
                    cur_mat = sbc[i + 1]
                i += 2
            elif op == 5:
                pairs.append((cur_mat, sbc[i + 1]))
                i += 2
            elif op == 6:
                i += 4 + (1 if (flg & 1) else 0) + (1 if (flg & 2) else 0)
            else:
                raise RuntimeError(f"Unhandled SBC opcode {op} in {fn}")

        start_draw = len(all_draws)
        for mid, sid in pairs:
            _, mdata_val = mats[mid]
            md = mat_base + struct.unpack_from("<I", mdata_val, 0)[0]
            _, _, diff_amb, spec_emi, poly_attr, _, m_tex_param, _, _, _, _, _ = struct.unpack_from("<HHIIIIIIHHHH", data, md)

            tn = mat_to_tex[mid]
            pn = mat_to_pal[mid]
            tdict = texs[tn]
            tid = intern_tex(tdict, (m_tex_param >> 29) & 1)
            pid = intern_pal(pals[pn], tdict["fmt"])

            # Extract repeat/flip bits (bits 16..19) from material texParam
            wrap_bits = (m_tex_param >> 16) & 0xF
            alpha = (poly_attr >> 16) & 0x1F
            translucent = 1 if (alpha < 31 or tdict["fmt"] == 1) else 0

            # Preserve light enable mask (bits 0..3), culling bits (bits 6..7), and alpha (bits 16..20)
            # Clear polygon ID (bits 24..29); runtime assigns IDs cleanly.
            clean_poly_attr = (poly_attr & 0x001F80CF)
            if alpha == 0:
                clean_poly_attr |= (31 << 16)

            sh = m + ofs_shp + struct.unpack_from("<I", shps[sid][1], 0)[0]
            _, _, _, ofs_dl, sz_dl = struct.unpack_from("<HHIII", data, sh)
            dl_bytes = data[sh + ofs_dl : sh + ofs_dl + sz_dl]
            words = list(struct.unpack_from(f"<{len(dl_bytes) // 4}I", dl_bytes, 0))
            dl_idx = len(all_dls)
            all_dls.append(words)

            all_draws.append({
                "tex_id": tid,
                "pal_id": pid,
                "wrap_bits": wrap_bits,
                "diff_amb": diff_amb,
                "spec_emi": spec_emi,
                "poly_attr": clean_poly_attr,
                "dl_idx": dl_idx,
                "translucent": translucent,
            })

        scale_f32 = int(round((pos_scale / 16.0) * 4096.0))
        models.append({
            "tag": tag,
            "scale_f32": scale_f32,
            "first_draw": start_draw,
            "draw_count": len(all_draws) - start_draw,
        })

    return textures, palettes, all_dls, all_draws, models


def decode_rgba(tdict, pal_u16):
    w, h, fmt, c0, raw = tdict["w"], tdict["h"], tdict["fmt"], tdict["c0"], tdict["raw"]
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    px = im.load()

    def pal_rgb(idx):
        c = pal_u16[idx] if idx < len(pal_u16) else 0
        return (((c & 31) * 255) // 31, (((c >> 5) & 31) * 255) // 31, (((c >> 10) & 31) * 255) // 31)

    if fmt == 3:
        for y in range(h):
            for x in range(w):
                b = raw[(y * w + x) // 2]
                idx = (b & 0xF) if (x % 2 == 0) else (b >> 4)
                if not (c0 and idx == 0):
                    px[x, y] = (*pal_rgb(idx), 255)
    elif fmt == 2:
        for y in range(h):
            for x in range(w):
                b = raw[(y * w + x) // 4]
                idx = (b >> ((x % 4) * 2)) & 3
                if not (c0 and idx == 0):
                    px[x, y] = (*pal_rgb(idx), 255)
    return im


def pack_rgba_4bpp_linear(im, force_c0_transparent=False):
    im = im.convert("RGBA")
    w, h = im.size
    px = im.load()
    opaque = []
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if not force_c0_transparent or a >= 128:
                opaque.append((r, g, b))
    max_cols = 15 if force_c0_transparent else 16
    if opaque:
        strip = Image.new("RGB", (len(opaque), 1))
        strip.putdata(opaque)
        q = strip.quantize(colors=max_cols, method=Image.MEDIANCUT)
        raw_p = q.getpalette()[: max_cols * 3]
        cols = [(raw_p[i], raw_p[i + 1], raw_p[i + 2]) for i in range(0, len(raw_p), 3)]
    else:
        cols = [(0, 0, 0)]
    if force_c0_transparent:
        cols = [(0, 0, 0)] + cols
    while len(cols) < 16:
        cols.append((0, 0, 0))

    def nearest(r, g, b):
        start = 1 if force_c0_transparent else 0
        best_i, best_d = start, 1e12
        for i in range(start, 16):
            pr, pg, pb = cols[i]
            d = (r - pr) ** 2 + (g - pg) ** 2 + (b - pb) ** 2
            if d < best_d:
                best_d = d
                best_i = i
        return best_i

    raw = bytearray((w * h) // 2)
    for y in range(h):
        for x in range(0, w, 2):
            r0, g0, b0, a0 = px[x, y]
            r1, g1, b1, a1 = px[x + 1, y]
            i0 = 0 if (force_c0_transparent and a0 < 128) else nearest(r0, g0, b0)
            i1 = 0 if (force_c0_transparent and a1 < 128) else nearest(r1, g1, b1)
            raw[(y * w + x) // 2] = (i0 & 0xF) | ((i1 & 0xF) << 4)
    pal15 = [rgb_to_rgb15(r, g, b) for (r, g, b) in cols]
    if force_c0_transparent:
        pal15[0] = 0
    return bytes(raw), pal15


def extract_terrain():
    m0_path = os.path.join(PLAT, "res/field/mapmodels/texture_sets/map_texture_set_000.nsbtx")
    m0_data = open(m0_path, "rb").read()
    tex0_off = struct.unpack_from("<I", m0_data, 16)[0]
    texs, pals = parse_tex0(m0_data, tex0_off)

    # Harmonize lush Sinnoh meadow grass palette derived from lgreen
    lg_rgba = decode_rgba(texs["lgreen"], pals["lgreen"])
    grass_img = Image.new("RGBA", (16, 16), (86, 152, 72, 255))
    gpx = lg_rgba.load()
    opx = grass_img.load()
    for y in range(16):
        for x in range(16):
            r, g, b, _ = gpx[x, y]
            lum = (r + g + b) / (3.0 * 255.0)
            if lum > 0.78:
                opx[x, y] = (104, 170, 84, 255)
            elif lum > 0.62:
                opx[x, y] = (86, 152, 72, 255)
            else:
                opx[x, y] = (72, 134, 62, 255)
    grass_raw, grass_pal = pack_rgba_4bpp_linear(grass_img, False)

    # Wildflower patch (nhana) composited over grass_img for an opaque ground tile
    nh_rgba = decode_rgba(texs["nhana"], pals["nhana"])
    npx = nh_rgba.load()
    flower_img = grass_img.copy()
    fpx = flower_img.load()
    bg = npx[0, 0]
    for y in range(16):
        for x in range(16):
            r, g, b, a = npx[x, y]
            if abs(r - bg[0]) >= 18 or abs(g - bg[1]) >= 18 or abs(b - bg[2]) >= 18:
                if b > r + 40 and g > r + 40:
                    continue
                fpx[x, y] = (r, g, b, 255)
    flower_raw, flower_pal = pack_rgba_4bpp_linear(flower_img, False)

    terrain = [
        ("TEX_GRASS",     16, 16, 3, 0, grass_raw,                       grass_pal),
        ("TEX_FLOWER",    16, 16, 3, 0, flower_raw,                      flower_pal),
        ("TEX_FLAGSTONE", 64, 64, 3, 0, texs["flagstone"]["raw"],        pals["flagstone"][:16]),
        ("TEX_BRICK",     32, 32, 3, 0, texs["koto_brik2"]["raw"],       pals["koto_brik2"][:16]),
        ("TEX_CURB",      32, 32, 3, 0, texs["hodou"]["raw"],            pals["hodou"][:16]),
        ("TEX_WATER",     16, 16, 2, 0, texs["sea"]["raw"],              pals["sea"][:4]),
        ("TEX_BRIDGE",    64, 64, 3, 0, texs["bridge"]["raw"],           pals["bridge"][:16]),
    ]
    return terrain


def encode_sprite_linear_4bpp(im_p, frame_idx):
    """Extract a 32x32 frame in LINEAR scanline 4bpp order (for DS 3D GL_RGB16 textures)."""
    crop = im_p.crop((0, frame_idx * 32, 32, frame_idx * 32 + 32))
    px = crop.load()
    out = bytearray(512)
    for y in range(32):
        for x in range(0, 32, 2):
            c0 = px[x, y] & 0xF
            c1 = px[x + 1, y] & 0xF
            out[y * 16 + x // 2] = c0 | (c1 << 4)
    return bytes(out)


def sprite_pal_rgb15(im_p):
    raw = im_p.getpalette() or [0] * 48
    out = [rgb_to_rgb15(raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]) for i in range(16)]
    out[0] = 0
    return out


def extract_sprites():
    walk_indices = [0, 1, 3, 4, 5, 7, 8, 9, 11, 12, 13, 15]  # U(3), D(3), L(3), R(3)
    pm = Image.open(os.path.join(PLAT, "res/graphics/field_sprites/player/player_m.png"))
    pf = Image.open(os.path.join(PLAT, "res/graphics/field_sprites/player/player_f.png"))
    pm_frames = [encode_sprite_linear_4bpp(pm, i) for i in walk_indices]
    pf_frames = [encode_sprite_linear_4bpp(pf, i) for i in walk_indices]
    pm_pal = sprite_pal_rgb15(pm)
    pf_pal = sprite_pal_rgb15(pf)

    npc_files = ["cashier_m.png", "beauty.png", "collector.png", "camper.png", "artist.png"]
    npc_frames = []
    npc_pals = []
    for fn in npc_files:
        im = Image.open(os.path.join(PLAT, "res/graphics/field_sprites/npc", fn))
        npc_frames.append(encode_sprite_linear_4bpp(im, 4))
        npc_pals.append(sprite_pal_rgb15(im))
    return pm_frames, pm_pal, pf_frames, pf_pal, npc_frames, npc_pals


def fmt_bytes(b, indent="    ", per_line=16):
    return "\n".join(
        indent + ", ".join(f"0x{x:02x}" for x in b[i : i + per_line]) + ","
        for i in range(0, len(b), per_line)
    )


def fmt_u16(vals, indent="    ", per_line=16):
    return "\n".join(
        indent + ", ".join(f"0x{x:04x}" for x in vals[i : i + per_line]) + ","
        for i in range(0, len(vals), per_line)
    )


def fmt_u32(vals, indent="    ", per_line=8):
    return "\n".join(
        indent + ", ".join(f"0x{x:08x}u" for x in vals[i : i + per_line]) + ","
        for i in range(0, len(vals), per_line)
    )


def write_outputs(textures, palettes, all_dls, all_draws, models, terrain, pm_f, pm_p, pf_f, pf_p, npc_f, npc_p):
    # Flatten prop textures & palettes
    tex_blob = bytearray()
    tex_meta = []
    for t in textures:
        off = len(tex_blob)
        tex_blob.extend(t["raw"])
        tex_meta.append((off, len(t["raw"]), t["w"], t["h"], t["fmt"], t["c0"]))

    pal_blob = []
    pal_meta = []
    for p in palettes:
        off = len(pal_blob)
        pal_blob.extend(p)
        pal_meta.append((off, len(p)))

    # Flatten display lists
    dl_blob = []
    dl_meta = []
    for words in all_dls:
        off = len(dl_blob)
        dl_blob.extend(words)
        dl_meta.append((off, len(words)))

    # Flatten terrain textures & palettes
    ter_tex_blob = bytearray()
    ter_pal_blob = []
    ter_meta = []
    for tag, w, h, fmt, c0, raw, pal in terrain:
        toff = len(ter_tex_blob)
        ter_tex_blob.extend(raw)
        poff = len(ter_pal_blob)
        ter_pal_blob.extend(pal)
        ter_meta.append((tag, toff, len(raw), poff, len(pal), w, h, fmt, c0))

    hpp = f"""#ifndef HCHAT_PLAZA_DATA_HPP
#define HCHAT_PLAZA_DATA_HPP

#include <nds.h>

enum PlazaPropId {{
    PROP_TREE = 0,
    PROP_FOUNTAIN = 1,
    PROP_PC = 2,
    PROP_MART = 3,
    PROP_ROCK = 4,
    PROP_LAMP = 5,
    PROP_HOUSE_GREEN = 6,
    PROP_HOUSE_BLUE = 7,
    PROP_COUNT = 8
}};

enum PlazaTerrainTexId {{
    TEX_GRASS = 0,
    TEX_FLOWER = 1,
    TEX_FLAGSTONE = 2,
    TEX_BRICK = 3,
    TEX_CURB = 4,
    TEX_WATER = 5,
    TEX_BRIDGE = 6,
    TEX_TERRAIN_COUNT = 7
}};

struct PlazaTexDef {{
    u32 offset;
    u32 size;
    u16 w, h;
    u8 fmt;
    u8 c0;
}};

struct PlazaPalDef {{
    u32 offset;
    u16 count;
}};

struct PlazaDlDef {{
    u32 offset;
    u32 wordCount;
}};

struct PlazaDrawCmd {{
    u16 texId;
    u16 palId;
    u8 wrapBits;
    u8 translucent;
    u32 diffAmb;
    u32 specEmi;
    u32 polyAttr;
    u16 dlId;
}};

struct PlazaModelDef {{
    s32 scaleF32;
    u16 firstDraw;
    u16 drawCount;
}};

struct PlazaTerrainDef {{
    u32 texOffset;
    u32 texSize;
    u32 palOffset;
    u16 palCount;
    u16 w, h;
    u8 fmt;
    u8 c0;
}};

extern const u8              PLAZA_PROP_TEX_BLOB[{len(tex_blob)}];
extern const PlazaTexDef     PLAZA_PROP_TEXS[{len(tex_meta)}];
extern const u16             PLAZA_PROP_PAL_BLOB[{len(pal_blob)}];
extern const PlazaPalDef     PLAZA_PROP_PALS[{len(pal_meta)}];
extern const u32             PLAZA_DL_BLOB[{len(dl_blob)}];
extern const PlazaDlDef      PLAZA_DLS[{len(dl_meta)}];
extern const PlazaDrawCmd    PLAZA_DRAWS[{len(all_draws)}];
extern const PlazaModelDef   PLAZA_MODELS[PROP_COUNT];

extern const u8              PLAZA_TER_TEX_BLOB[{len(ter_tex_blob)}];
extern const u16             PLAZA_TER_PAL_BLOB[{len(ter_pal_blob)}];
extern const PlazaTerrainDef PLAZA_TERRAINS[TEX_TERRAIN_COUNT];

extern const u8  SPR_PLAYER_M_FRAMES[12][512];
extern const u16 SPR_PLAYER_M_PAL[16];
extern const u8  SPR_PLAYER_F_FRAMES[12][512];
extern const u16 SPR_PLAYER_F_PAL[16];
extern const u8  SPR_NPC_FRAMES[5][512];
extern const u16 SPR_NPC_PALS[5][16];

#endif
"""

    cpp = [
        '#include "plaza_data.hpp"\n',
        f"const u8 PLAZA_PROP_TEX_BLOB[{len(tex_blob)}] = {{\n{fmt_bytes(tex_blob)}\n}};\n",
        "const PlazaTexDef PLAZA_PROP_TEXS[] = {\n" + "\n".join(
            f"    {{ {off}u, {sz}u, {w}, {h}, {fmt}, {c0} }}," for (off, sz, w, h, fmt, c0) in tex_meta
        ) + "\n};\n",
        f"const u16 PLAZA_PROP_PAL_BLOB[{len(pal_blob)}] = {{\n{fmt_u16(pal_blob)}\n}};\n",
        "const PlazaPalDef PLAZA_PROP_PALS[] = {\n" + "\n".join(
            f"    {{ {off}u, {cnt} }}," for (off, cnt) in pal_meta
        ) + "\n};\n",
        f"const u32 PLAZA_DL_BLOB[{len(dl_blob)}] = {{\n{fmt_u32(dl_blob)}\n}};\n",
        "const PlazaDlDef PLAZA_DLS[] = {\n" + "\n".join(
            f"    {{ {off}u, {wc}u }}," for (off, wc) in dl_meta
        ) + "\n};\n",
        "const PlazaDrawCmd PLAZA_DRAWS[] = {\n" + "\n".join(
            f"    {{ {d['tex_id']}, {d['pal_id']}, {d['wrap_bits']}, {d['translucent']}, "
            f"0x{d['diff_amb']:08x}u, 0x{d['spec_emi']:08x}u, 0x{d['poly_attr']:08x}u, {d['dl_idx']} }},"
            for d in all_draws
        ) + "\n};\n",
        "const PlazaModelDef PLAZA_MODELS[PROP_COUNT] = {\n" + "\n".join(
            f"    {{ {m['scale_f32']}, {m['first_draw']}, {m['draw_count']} }}, // {m['tag']}"
            for m in models
        ) + "\n};\n",
        f"const u8 PLAZA_TER_TEX_BLOB[{len(ter_tex_blob)}] = {{\n{fmt_bytes(ter_tex_blob)}\n}};\n",
        f"const u16 PLAZA_TER_PAL_BLOB[{len(ter_pal_blob)}] = {{\n{fmt_u16(ter_pal_blob)}\n}};\n",
        "const PlazaTerrainDef PLAZA_TERRAINS[TEX_TERRAIN_COUNT] = {\n" + "\n".join(
            f"    {{ {toff}u, {tsz}u, {poff}u, {pcnt}, {w}, {h}, {fmt}, {c0} }}, // {tag}"
            for (tag, toff, tsz, poff, pcnt, w, h, fmt, c0) in ter_meta
        ) + "\n};\n",
        "const u8 SPR_PLAYER_M_FRAMES[12][512] = {\n" + "\n".join(
            "    {\n" + fmt_bytes(fr, "        ", 16) + "\n    }," for fr in pm_f
        ) + "\n};\n",
        "const u16 SPR_PLAYER_M_PAL[16] = {\n    " + ", ".join(f"0x{c:04x}" for c in pm_p) + "\n};\n",
        "const u8 SPR_PLAYER_F_FRAMES[12][512] = {\n" + "\n".join(
            "    {\n" + fmt_bytes(fr, "        ", 16) + "\n    }," for fr in pf_f
        ) + "\n};\n",
        "const u16 SPR_PLAYER_F_PAL[16] = {\n    " + ", ".join(f"0x{c:04x}" for c in pf_p) + "\n};\n",
        "const u8 SPR_NPC_FRAMES[5][512] = {\n" + "\n".join(
            "    {\n" + fmt_bytes(fr, "        ", 16) + "\n    }," for fr in npc_f
        ) + "\n};\n",
        "const u16 SPR_NPC_PALS[5][16] = {\n" + "\n".join(
            "    { " + ", ".join(f"0x{c:04x}" for c in pal) + " }," for pal in npc_p
        ) + "\n};\n",
    ]

    with open(OUT_HPP, "w") as f:
        f.write(hpp)
    with open(OUT_CPP, "w") as f:
        f.write("\n".join(cpp))

    spr_bytes = (12 + 12 + 5) * 512
    total_vram_tex = len(tex_blob) + len(ter_tex_blob) + spr_bytes
    total_vram_pal = (len(pal_blob) + len(ter_pal_blob) + 7 * 16) * 2
    print(f"Models: {len(models)}, Draws: {len(all_draws)}, Unique prop tex: {len(textures)} ({len(tex_blob)} B), Unique prop pals: {len(palettes)}")
    print(f"Terrain tex: {len(ter_tex_blob)} B, Sprite linear tex: {spr_bytes} B, DL words: {len(dl_blob)} ({len(dl_blob)*4} B)")
    print(f"Total 3D VRAM tex: {total_vram_tex} B / 131072 B, pal: {total_vram_pal} B / 65536 B")
    assert total_vram_tex < 65536, f"Unexpectedly large 3D tex total: {total_vram_tex}"
    assert total_vram_pal < 32768, f"Unexpectedly large 3D pal total: {total_vram_pal}"


if __name__ == "__main__":
    textures, palettes, all_dls, all_draws, models = extract_models()
    terrain = extract_terrain()
    pm_f, pm_p, pf_f, pf_p, npc_f, npc_p = extract_sprites()
    write_outputs(textures, palettes, all_dls, all_draws, models, terrain, pm_f, pm_p, pf_f, pf_p, npc_f, npc_p)

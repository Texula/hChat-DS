#!/usr/bin/env python3
"""Generate authentic hreniuc.net Hreniuc Plaza 3D assets for Nintendo DS:
  1. 256x256 8bpp (GL_RGB256, c0=1) Plaza Ground Texture matching getLobbyPlazaTexture()
     verbatim (twilight emerald grass, radial cobblestone paths, circular stone plaza
     with lilac ring, stone pads, mossy shore halos, and smooth round organic lake cutouts).
  2. Animated 32x32 4bpp Lagoon Water, Crystal Cove Water, and Oak Pier Plank textures.
  3. Precompiled DS GFX_FIFO lit display lists for authentic Hreniuc Plaza 3D landmarks:
     - Central Twilight Fountain (0, 0) + Park Benches
     - Quantum Engine (4.8, -6.2): base pedestal + 4 energy pylons + 3 animated spinning
       quantum rings + levitating prismatic core
     - North Home Portal Arch (0, -8.8) + spinning vortex ring
     - Garrick's Blacksmith Forge (-11.0, 2.8) with glowing ember hearth, anvil & barrel
     - Barnaby's Red-and-Cream Striped Market Stall (10.8, -7.2)
     - Lyra's Quest Notice Board (-10.8, 6.8) + spinning beacon
     - Orin's Gold-Trimmed Trade Post (10.8, 6.8)
     - East Crystal Waterfall Cliff (12.55, 1.5)
     - Twilight Fog Gate Pillars (West Aurora, East Rift, South Blossom)
     - Twilight Pine & Pink Blossom Trees, Wrought-Iron Lampposts, Cliff Underside & Crystals
     - Smooth 24-segment organic lake recessed basins, walls, shoreline stones & lily pads.

Generates source/plaza_data.{hpp,cpp}. Zero external/third-party repo dependencies.
"""

import math
import os
import struct
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_HPP = os.path.join(ROOT, "source", "plaza_data.hpp")
OUT_CPP = os.path.join(ROOT, "source", "plaza_data.cpp")

M2U = 1.35  # hreniuc.net meters -> DS 3D units (matches world.cpp)

# Exact web lake definitions from public/chat/world.js LOBBY_LAKE_DEFS
def lagoon_mod(a):
    return 1.0 + 0.11 * math.sin(a * 2.0 + 0.4) + 0.06 * math.cos(a * 3.0 - 0.8)

def cove_mod(a):
    return 1.0 + 0.10 * math.cos(a * 2.0 + 0.3) + 0.06 * math.sin(a * 3.0)

def aurora_mod(a):
    return 1.0 + 0.08 * math.sin(a * 2.0 + 0.5) + 0.05 * math.cos(a * 3.0)

def crystal_lake_mod(a):
    return 1.0 + 0.06 * math.sin(a * 2.0 + 0.4) + 0.04 * math.cos(a * 3.0 - 0.5)

LAKES = [
    {"id": "lagoon",       "cx": -10.4, "cz": -6.0, "rx": 2.85, "rz": 2.28, "mod": lagoon_mod},
    {"id": "crystal_cove", "cx":  10.6, "cz":  1.5, "rx": 2.15, "rz": 2.00, "mod": cove_mod},
    {"id": "aurora_lake",  "cx":  -1.8, "cz":  0.0, "rx": 5.15, "rz": 4.15, "mod": aurora_mod},
    {"id": "crystal_lake", "cx":  19.0, "cz": 10.0, "rx": 5.40, "rz": 5.60, "mod": crystal_lake_mod},
]

# Exact 29-node Crystal Cave S-path spine from public/chat/crystal_cave.js
CAVE_S_PATH = [
    ( 35.4, -20.0, 3.4), ( 30.8, -20.0, 4.2), ( 22.5, -20.0, 3.6),
    ( 11.5, -20.0, 5.2), (  3.5, -20.0, 6.4), ( -4.5, -20.0, 6.2), (-13.0, -20.0, 4.5),
    (-21.8, -19.2, 4.9), (-28.6, -15.2, 6.1), (-31.2, -10.0, 6.6), (-28.6,  -4.8, 6.1), (-21.8,  -0.8, 4.9),
    (-12.5,   0.0, 4.8), ( -3.5,   0.0, 6.4), (  4.5,   0.0, 6.2), ( 11.5,   0.2, 4.2),
    ( 18.2,   0.9, 4.5), ( 25.0,   2.6, 5.5), ( 30.2,   7.2, 6.4), ( 30.2,  12.8, 6.4),
    ( 25.0,  17.4, 5.5), ( 18.2,  19.1, 4.5), ( 11.5,  19.8, 4.0),
    (  5.0,  20.0, 6.0), ( -2.0,  20.0, 6.4), ( -9.5,  20.0, 5.6), (-19.5,  20.0, 3.9),
    (-28.8,  20.0, 4.9), (-33.2,  20.0, 3.0),
]


def rgb_to_rgb15(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


def hex_to_rgb15(h):
    return rgb_to_rgb15((h >> 16) & 0xFF, (h >> 8) & 0xFF, h & 0xFF)


# -----------------------------------------------------------------------------
# DS GFX_FIFO Display List Builder (reuses exact proven packing from gen_avatars.py)
# -----------------------------------------------------------------------------
CMD_BEGIN  = 0x40
CMD_END    = 0x41
CMD_NORMAL = 0x21
CMD_VTX16  = 0x23

def pack_cmds(c0, c1=0, c2=0, c3=0):
    return (c0 & 0xFF) | ((c1 & 0xFF) << 8) | ((c2 & 0xFF) << 16) | ((c3 & 0xFF) << 24)

def to_v16(v):
    iv = int(round(v * 4096.0))
    iv = max(-32768, min(32767, iv))
    return iv & 0xFFFF

def to_v10(v):
    iv = int(round(v * 512.0))
    iv = max(-512, min(511, iv))
    return iv & 0x3FF

def pack_normal(nx, ny, nz):
    l = math.sqrt(nx * nx + ny * ny + nz * nz)
    if l < 1e-6:
        nx, ny, nz = 0.0, 1.0, 0.0
    else:
        nx, ny, nz = nx / l, ny / l, nz / l
    return to_v10(nx) | (to_v10(ny) << 10) | (to_v10(nz) << 20)

def pack_vtx16(x, y, z):
    w0 = to_v16(x) | (to_v16(y) << 16)
    w1 = to_v16(z)
    return w0, w1


class DlStream:
    """Packs GL_TRIANGLES and GL_QUADS into DS hardware GFX_FIFO words."""
    def __init__(self, inv_scale=1.0):
        self.inv_scale = inv_scale
        self.tris = []   # list of ((v0,v1,v2), (n0,n1,n2))
        self.quads = []  # list of ((v0,v1,v2,v3), (n0,n1,n2,n3))

    def _norm(self, a, b, c):
        ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
        vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
        return (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)

    def add_tri(self, v0, v1, v2, n=None):
        if n is None:
            n = self._norm(v0, v1, v2)
        self.tris.append(((v0, v1, v2), (n, n, n)))

    def add_quad(self, v0, v1, v2, v3, n=None):
        if n is None:
            n = self._norm(v0, v1, v2)
        self.quads.append(((v0, v1, v2, v3), (n, n, n, n)))

    def add_box(self, cx, cy, cz, sx, sy, sz, rot_y=0.0, rot_x=0.0, rot_z=0.0):
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        corners = [
            (-hx, -hy, -hz), ( hx, -hy, -hz), ( hx,  hy, -hz), (-hx,  hy, -hz),
            (-hx, -hy,  hz), ( hx, -hy,  hz), ( hx,  hy,  hz), (-hx,  hy,  hz),
        ]
        crx, srx = math.cos(rot_x), math.sin(rot_x)
        cry, sry = math.cos(rot_y), math.sin(rot_y)
        crz, srz = math.cos(rot_z), math.sin(rot_z)

        pts = []
        for x, y, z in corners:
            # Z -> X -> Y (standard local rotation)
            x1, y1 = x * crz - y * srz, x * srz + y * crz
            y2, z2 = y1 * crx - z * srx, y1 * srx + z * crx
            x3, z3 = x1 * cry + z2 * sry, -x1 * sry + z2 * cry
            pts.append((cx + x3, cy + y2, cz + z3))

        faces = [
            (4, 5, 6, 7), # +Z
            (1, 0, 3, 2), # -Z
            (5, 1, 2, 6), # +X
            (0, 4, 7, 3), # -X
            (7, 6, 2, 3), # +Y
            (0, 1, 5, 4), # -Y
        ]
        for a, b, c, d in faces:
            self.add_quad(pts[a], pts[b], pts[c], pts[d])

    def add_cyl(self, cx, cy, cz, r_top, r_bot, h, segs=10, cap_top=True, cap_bot=False, rot_y=0.0):
        y0, y1 = cy - h * 0.5, cy + h * 0.5
        top_pts = []
        bot_pts = []
        for i in range(segs):
            a = rot_y + (i / segs) * math.tau
            ca, sa = math.cos(a), math.sin(a)
            top_pts.append((cx + ca * r_top, y1, cz + sa * r_top))
            bot_pts.append((cx + ca * r_bot, y0, cz + sa * r_bot))
        for i in range(segs):
            j = (i + 1) % segs
            self.add_quad(bot_pts[i], bot_pts[j], top_pts[j], top_pts[i])
        if cap_top and r_top > 1e-4:
            tc = (cx, y1, cz)
            for i in range(segs):
                j = (i + 1) % segs
                self.add_tri(tc, top_pts[j], top_pts[i], (0.0, 1.0, 0.0))
        if cap_bot and r_bot > 1e-4:
            bc = (cx, y0, cz)
            for i in range(segs):
                j = (i + 1) % segs
                self.add_tri(bc, bot_pts[i], bot_pts[j], (0.0, -1.0, 0.0))

    def add_annular_rim(self, cx, y_bot, y_top, cz, r_in, r_out_bot, r_out_top, segs=12):
        """Build a hollow cylindrical/tapered rim with zero solid cap across r < r_in (no Z-fighting!)."""
        out_b, out_t, in_b, in_t = [], [], [], []
        for i in range(segs):
            a = (i / segs) * math.tau
            ca, sa = math.cos(a), math.sin(a)
            out_b.append((cx + ca * r_out_bot, y_bot, cz + sa * r_out_bot))
            out_t.append((cx + ca * r_out_top, y_top, cz + sa * r_out_top))
            in_b.append((cx + ca * r_in, y_bot, cz + sa * r_in))
            in_t.append((cx + ca * r_in, y_top, cz + sa * r_in))
        for i in range(segs):
            j = (i + 1) % segs
            # Outer wall
            self.add_quad(out_b[i], out_b[j], out_t[j], out_t[i])
            # Inner wall (facing inward toward basin center)
            self.add_quad(in_b[j], in_b[i], in_t[i], in_t[j])
            # Flat top annular rim (ONLY between r_in and r_out_top)
            self.add_quad(in_t[i], out_t[i], out_t[j], in_t[j], (0.0, 1.0, 0.0))

    def add_cone(self, cx, cy, cz, r_bot, h, segs=8, flip=False):
        y0 = cy - h * 0.5
        y1 = cy + h * 0.5
        tip = (cx, y0 if flip else y1, cz)
        ring_y = y1 if flip else y0
        ring = []
        for i in range(segs):
            a = (i / segs) * math.tau
            ring.append((cx + math.cos(a) * r_bot, ring_y, cz + math.sin(a) * r_bot))
        for i in range(segs):
            j = (i + 1) % segs
            if flip:
                self.add_tri(ring[i], ring[j], tip)
            else:
                self.add_tri(ring[j], ring[i], tip)

    def add_octa(self, cx, cy, cz, rx, ry, rz):
        top = (cx, cy + ry, cz)
        bot = (cx, cy - ry, cz)
        eq = [
            (cx + rx, cy, cz),
            (cx, cy, cz + rz),
            (cx - rx, cy, cz),
            (cx, cy, cz - rz),
        ]
        for i in range(4):
            j = (i + 1) % 4
            self.add_tri(eq[j], eq[i], top)
            self.add_tri(eq[i], eq[j], bot)

    def add_torus(self, cx, cy, cz, R, r, maj_segs=16, min_segs=6, plane="xz", rot_x=0.0, rot_y=0.0, rot_z=0.0):
        """Low-poly torus ring in XY or XZ plane with optional tilt."""
        crx, srx = math.cos(rot_x), math.sin(rot_x)
        cry, sry = math.cos(rot_y), math.sin(rot_y)
        crz, srz = math.cos(rot_z), math.sin(rot_z)

        def xform(x, y, z):
            x1, y1 = x * crz - y * srz, x * srz + y * crz
            y2, z2 = y1 * crx - z * srx, y1 * srx + z * crx
            x3, z3 = x1 * cry + z2 * sry, -x1 * sry + z2 * cry
            return (cx + x3, cy + y2, cz + z3)

        rings = []
        for i in range(maj_segs):
            u = (i / maj_segs) * math.tau
            cu, su = math.cos(u), math.sin(u)
            ring = []
            for j in range(min_segs):
                v = (j / min_segs) * math.tau
                cv, sv = math.cos(v), math.sin(v)
                rad = R + r * cv
                if plane == "xz":
                    lx, ly, lz = rad * cu, r * sv, rad * su
                else:
                    lx, ly, lz = rad * cu, rad * su, r * sv
                ring.append(xform(lx, ly, lz))
            rings.append(ring)

        for i in range(maj_segs):
            ni = (i + 1) % maj_segs
            for j in range(min_segs):
                nj = (j + 1) % min_segs
                self.add_quad(rings[i][j], rings[ni][j], rings[ni][nj], rings[i][nj])

    def compile(self):
        words = []
        s = self.inv_scale

        def emit_verts(prim_type, items):
            if not items:
                return
            words.append(pack_cmds(CMD_BEGIN))
            words.append(prim_type)
            for verts, norms in items:
                for v, n in zip(verts, norms):
                    words.append(pack_cmds(CMD_NORMAL, CMD_VTX16))
                    words.append(pack_normal(*n))
                    w0, w1 = pack_vtx16(v[0] * s, v[1] * s, v[2] * s)
                    words.append(w0)
                    words.append(w1)
            words.append(pack_cmds(CMD_END))

        emit_verts(0, self.tris)   # GL_TRIANGLES
        emit_verts(1, self.quads)  # GL_QUADS
        return words


# -----------------------------------------------------------------------------
# 1. Exact Web Hreniuc Plaza 256x256 8bpp Ground Texture (c0 = 1 transparent)
# -----------------------------------------------------------------------------
def gen_plaza_ground_texture():
    """Replicate public/chat/world.js getLobbyPlazaTexture() at 2x supersampling,
    carving exact rounded platform corners and smooth organic round lake holes (idx 0)."""
    W, H = 512, 512
    img = Image.new("RGBA", (W, H), (19, 41, 36, 255))
    px = img.load()

    # 1. Lush twilight meadow grass radial gradient (#24473a -> #1b382f -> #132924)
    c0_rgb = (0x24, 0x47, 0x3A)
    c1_rgb = (0x1B, 0x38, 0x2F)
    c2_rgb = (0x13, 0x29, 0x24)
    cx_p, cy_p = W * 0.5, H * 0.5
    max_r = W * 0.62
    for y in range(H):
        dy = y - cy_p
        for x in range(W):
            dx = x - cx_p
            d = math.hypot(dx, dy)
            t = max(0.0, min(1.0, (d - 20.0) / (max_r - 20.0)))
            if t < 0.6:
                u = t / 0.6
                r = int(c0_rgb[0] + (c1_rgb[0] - c0_rgb[0]) * u)
                g = int(c0_rgb[1] + (c1_rgb[1] - c0_rgb[1]) * u)
                b = int(c0_rgb[2] + (c1_rgb[2] - c0_rgb[2]) * u)
            else:
                u = (t - 0.6) / 0.4
                r = int(c1_rgb[0] + (c2_rgb[0] - c1_rgb[0]) * u)
                g = int(c1_rgb[1] + (c2_rgb[1] - c1_rgb[1]) * u)
                b = int(c1_rgb[2] + (c2_rgb[2] - c1_rgb[2]) * u)
            px[x, y] = (r, g, b, 255)

    # Organic grass dappling & blades (same deterministic pattern as world.js)
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    for i in range(650):
        x = ((i * 173 + (i % 13) * 37) % 1024) * (W / 1024.0)
        y = ((i * 229 + (i % 11) * 41) % 768) * (H / 768.0)
        rx = (10 + (i % 24)) * (W / 1024.0)
        ry = (10 + (i % 24)) * (H / 768.0)
        col = (62, 126, 88, 42) if (i % 2 == 0) else (14, 32, 28, 46)
        od.ellipse((x - rx, y - ry, x + rx, y + ry), fill=col)

    # Subtle twilight wildflower specks
    flower_cols = [(249, 168, 212, 120), (253, 230, 138, 120), (196, 181, 253, 120), (125, 211, 252, 120)]
    for i in range(140):
        fx = ((i * 317) % 1024) * (W / 1024.0)
        fy = ((i * 191) % 768) * (H / 768.0)
        fr = 2.0
        od.ellipse((fx - fr, fy - fr, fx + fr, fy + fr), fill=flower_cols[i % 4])
    img = Image.alpha_composite(img, ov)

    # Coordinate mapping: world x in [-14.2, 14.2], z in [-10.2, 10.2] -> canvas (0..W, 0..H)
    def wx(x):
        return ((x + 14.2) / 28.4) * W

    def wz(z):
        return ((z + 10.2) / 20.4) * H

    # 2. Procedural Cobblestone Roads connecting (0,0) to every landmark & lake shore
    road_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    rd = ImageDraw.Draw(road_ov)

    def draw_path(x1, z1, x2, z2, width_1024):
        sx = W / 1024.0
        sy = H / 768.0
        w_border = (width_1024 + 14) * 0.5
        w_inner = width_1024 * 0.5
        steps = max(18, int(math.hypot(x2 - x1, z2 - z1) * 8))
        # Dark road border halo
        for i in range(steps + 1):
            t = i / steps
            px_ = wx(x1 + (x2 - x1) * t)
            pz_ = wz(z1 + (z2 - z1) * t)
            rd.ellipse((px_ - w_border * sx, pz_ - w_border * sy, px_ + w_border * sx, pz_ + w_border * sy),
                       fill=(30, 26, 46, 150))
        # Slate road body (#48435d)
        for i in range(steps + 1):
            t = i / steps
            px_ = wx(x1 + (x2 - x1) * t)
            pz_ = wz(z1 + (z2 - z1) * t)
            rd.ellipse((px_ - w_inner * sx, pz_ - w_inner * sy, px_ + w_inner * sx, pz_ + w_inner * sy),
                       fill=(0x48, 0x43, 0x5D, 255))
        # Stepping cobblestones
        c_steps = max(6, int(round(math.hypot(x2 - x1, z2 - z1) * 2.2)))
        for i in range(c_steps + 1):
            t = i / c_steps
            px_ = wx(x1 + (x2 - x1) * t)
            pz_ = wz(z1 + (z2 - z1) * t)
            off = (-1 if (i % 2 == 0) else 1) * (width_1024 * 0.18)
            cx_ = px_ + off * 0.5 * sx
            cz_ = pz_ + off * 0.3 * sy
            col = (0x66, 0x60, 0x80, 255) if (i % 3 == 0) else ((0x5A, 0x54, 0x73, 255) if (i % 3 == 1) else (0x70, 0x6A, 0x8A, 255))
            rd.ellipse((cx_ - 15 * sx, cz_ - 11 * sy, cx_ + 15 * sx, cz_ + 11 * sy), fill=col)

    draw_path(0, 0, 0, -8.8, 54)        # North Home Portal
    draw_path(0, 0, -7.2, -4.1, 42)     # NW Sky-Lagoon Pier Shore
    draw_path(0, 0, -13.8, -2.85, 38)   # West Fog Trail -> Aurora Lake
    draw_path(0, 0, -8.8, 2.8, 40)      # West Blacksmith Workshop Patio
    draw_path(0, 0, 7.8, 1.5, 36)       # East Crystal Waterfall Cove
    draw_path(0, 0, 9.5, -5.8, 46)      # NE Shopkeeper Barnaby
    draw_path(0, 0, 4.8, -6.2, 36)      # Quantum Engine spur
    draw_path(0, 0, -9.5, 5.8, 46)      # SW Quest Master Lyra
    draw_path(0, 0, 9.5, 5.8, 46)       # SE Trade Post Orin
    draw_path(0, 0, 13.0, -2.2, 36)     # East Distortion Rift Gate
    draw_path(0, 0, 0, 8.2, 42)         # South Blossom Trail

    img = Image.alpha_composite(img, road_ov)

    # 3. Natural lush mossy/sandy shoreline halos framing each recessed round Plaza lake basin
    halo_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    hpx = halo_ov.load()
    for lk in LAKES[:2]:
        cx_w, cz_w, rx_w, rz_w, mod = lk["cx"], lk["cz"], lk["rx"], lk["rz"], lk["mod"]
        x0 = max(0, int(wx(cx_w - rx_w * 1.65)))
        x1 = min(W - 1, int(wx(cx_w + rx_w * 1.65)))
        y0 = max(0, int(wz(cz_w - rz_w * 1.65)))
        y1 = min(H - 1, int(wz(cz_w + rz_w * 1.65)))
        for py in range(y0, y1 + 1):
            zm = (py / H) * 20.4 - 10.2
            for px_ in range(x0, x1 + 1):
                xm = (px_ / W) * 28.4 - 14.2
                dx, dz = xm - cx_w, zm - cz_w
                ang = math.atan2(dz, dx)
                m = mod(ang)
                u = math.hypot(dx / (rx_w * m + 1.05), dz / (rz_w * m + 1.05))
                if u < 1.0:
                    if u < 0.72:
                        col = (34, 86, 62, int(210 * (1.0 - 0.15 * u)))
                    elif u < 0.90:
                        t = (u - 0.72) / 0.18
                        col = (int(44 + 78 * t), int(98 + 14 * t), int(68 + 24 * t), int(165 * (1.0 - 0.45 * t)))
                    else:
                        t = (u - 0.90) / 0.10
                        col = (122, 112, 92, int(90 * (1.0 - t)))
                    hpx[px_, py] = col
    img = Image.alpha_composite(img, halo_ov)

    # 4. Circular Central Stone Plaza Ring + Corner & Workshop Stone Pads
    plaza_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    pd = ImageDraw.Draw(plaza_ov)
    sx, sy = W / 1024.0, H / 768.0
    cx0, cy0 = wx(0), wz(0)

    # Outer stone rim (#3a354d) & inner stone disc (#524c6b)
    pd.ellipse((cx0 - 188 * sx, cy0 - 174 * sy, cx0 + 188 * sx, cy0 + 174 * sy), fill=(0x3A, 0x35, 0x4D, 255))
    pd.ellipse((cx0 - 174 * sx, cy0 - 160 * sy, cx0 + 174 * sx, cy0 + 160 * sy), fill=(0x52, 0x4C, 0x6B, 255))

    # Concentric flagstone grooves & 24 radial stone spokes
    for rx in (174, 146, 114, 84):
        ry = rx * (160.0 / 174.0)
        pd.ellipse((cx0 - rx * sx, cy0 - ry * sy, cx0 + rx * sx, cy0 + ry * sy),
                   outline=(24, 20, 38, 150), width=2)
    for i in range(24):
        a = (i / 24.0) * math.tau
        pd.line(
            (cx0 + math.cos(a) * 84 * sx, cy0 + math.sin(a) * 77 * sy,
             cx0 + math.cos(a) * 174 * sx, cy0 + math.sin(a) * 160 * sy),
            fill=(24, 20, 38, 145), width=2
        )
    # Glowing lilac decorative ring (#d8b4fe)
    pd.ellipse((cx0 - 146 * sx, cy0 - 134 * sy, cx0 + 146 * sx, cy0 + 134 * sy),
               outline=(0xD8, 0xB4, 0xFE, 125), width=3)

    # Corner, workshop & Quantum Engine stone pads
    pads = [
        (0.0, -8.2, 72, 48),
        (-10.8, 1.3, 88, 72),
        (9.5, -5.8, 76, 62),
        (-9.5, 5.8, 76, 62),
        (9.5, 5.8, 76, 62),
        (4.8, -6.2, 58, 52),  # Quantum Engine dark arcane pad
    ]
    for px_w, pz_w, rx, ry in pads:
        ex, ey = wx(px_w), wz(pz_w)
        pd.ellipse((ex - rx * sx, ey - ry * sy, ex + rx * sx, ey + ry * sy),
                   fill=(0x4D, 0x47, 0x66, 255), outline=(24, 20, 38, 140), width=2)
    # Subtle cyan arcane halo ring around Quantum Engine pad
    qx, qy = wx(4.8), wz(-6.2)
    pd.ellipse((qx - 48 * sx, qy - 42 * sy, qx + 48 * sx, qy + 42 * sy),
               outline=(0x22, 0xD3, 0xEE, 130), width=2)

    img = Image.alpha_composite(img, plaza_ov)

    # Downsample cleanly to 256x256 with Lanczos for crisp anti-aliased cobblestones & rings
    img256 = img.resize((256, 256), Image.LANCZOS)

    # Build exact cutout mask at final 256x256 resolution for:
    #   - rounded outer corners (hw=14.2, hd=10.2, cr=0.85)
    #   - smooth organic round lake basins (exact LOBBY_LAKE_DEFS!)
    mask_opaque = [[True] * 256 for _ in range(256)]
    hw, hd, cr = 14.2, 10.2, 0.85
    for py in range(256):
        zm = ((py + 0.5) / 256.0) * 20.4 - 10.2
        for px_ in range(256):
            xm = ((px_ + 0.5) / 256.0) * 28.4 - 14.2
            # Rounded corner cutout
            ax = abs(xm) - (hw - cr)
            az = abs(zm) - (hd - cr)
            if ax > 0.0 and az > 0.0 and (ax * ax + az * az > cr * cr):
                mask_opaque[py][px_] = False
                continue
            # Organic round Plaza lake cutouts (slightly inset by -0.02 so the 3D rim wall seals any seam)
            for lk in LAKES[:2]:
                dx, dz = xm - lk["cx"], zm - lk["cz"]
                ang = math.atan2(dz, dx)
                m = lk["mod"](ang)
                if math.hypot(dx / (lk["rx"] * m), dz / (lk["rz"] * m)) < 0.99:
                    mask_opaque[py][px_] = False
                    break

    # Quantize all opaque pixels to 255 colors (palette index 0 reserved for transparent cutout)
    src_px = img256.load()
    opaque_pixels = []
    for y in range(256):
        for x in range(256):
            if mask_opaque[y][x]:
                r, g, b, _ = src_px[x, y]
                opaque_pixels.append((r, g, b))

    strip = Image.new("RGB", (len(opaque_pixels), 1))
    strip.putdata(opaque_pixels)
    q = strip.quantize(colors=255, method=Image.MEDIANCUT)
    raw_pal = q.getpalette()[: 255 * 3]
    pal_rgb = [(0, 0, 0)] + [(raw_pal[i], raw_pal[i + 1], raw_pal[i + 2]) for i in range(0, len(raw_pal), 3)]
    while len(pal_rgb) < 256:
        pal_rgb.append((0, 0, 0))

    # Map every opaque pixel using PIL's fast palette mapping (exact match to quantized palette)
    pal_img = Image.new("P", (1, 1))
    flat_pal = []
    for r, g, b in pal_rgb[1:]:
        flat_pal.extend([r, g, b])
    flat_pal.extend([0, 0, 0])  # pad to 256 entries
    pal_img.putpalette(flat_pal)
    mapped = img256.convert("RGB").quantize(palette=pal_img, dither=Image.Dither.NONE)
    mpx = mapped.load()

    tex_bytes = bytearray(256 * 256)
    for y in range(256):
        row_off = y * 256
        for x in range(256):
            if mask_opaque[y][x]:
                # mapped indices are 0..254 corresponding to pal_rgb[1..255]
                idx = mpx[x, y] + 1
                if idx > 255:
                    idx = 255
                tex_bytes[row_off + x] = idx
            else:
                tex_bytes[row_off + x] = 0

    pal15 = [0] + [rgb_to_rgb15(r, g, b) for (r, g, b) in pal_rgb[1:]]
    return bytes(tex_bytes), pal15


def gen_cave_ground_texture():
    """Replicate public/chat/crystal_cave.js getCavernFloorTexture() at 2x supersampling
    spanning 80x60 (x in [-40,40], z in [-30,30]), with real alpha cutout (idx 0) for Crystal Lake."""
    W, H = 512, 512
    img = Image.new("RGBA", (W, H), (9, 7, 20, 255))
    px = img.load()

    # 1. Pitch-dark volcanic basalt base gradient (#100c1e -> #090714 -> #05040b)
    c0_rgb = (0x10, 0x0C, 0x1E)
    c1_rgb = (0x09, 0x07, 0x14)
    c2_rgb = (0x05, 0x04, 0x0B)
    cx_p, cy_p = W * 0.5, H * 0.5
    max_r = W * 0.65
    for y in range(H):
        dy = y - cy_p
        for x in range(W):
            d = math.hypot(x - cx_p, dy)
            t = max(0.0, min(1.0, (d - 20.0) / (max_r - 20.0)))
            if t < 0.6:
                u = t / 0.6
                r = int(c0_rgb[0] + (c1_rgb[0] - c0_rgb[0]) * u)
                g = int(c0_rgb[1] + (c1_rgb[1] - c0_rgb[1]) * u)
                b = int(c0_rgb[2] + (c1_rgb[2] - c0_rgb[2]) * u)
            else:
                u = (t - 0.6) / 0.4
                r = int(c1_rgb[0] + (c2_rgb[0] - c1_rgb[0]) * u)
                g = int(c1_rgb[1] + (c2_rgb[1] - c1_rgb[1]) * u)
                b = int(c1_rgb[2] + (c2_rgb[2] - c1_rgb[2]) * u)
            px[x, y] = (r, g, b, 255)

    def wx(x):
        return ((x + 40.0) / 80.0) * W

    def wz(z):
        return ((z + 30.0) / 60.0) * H

    px_x = W / 80.0
    px_z = H / 60.0

    # Subtle rocky mottling across cavern floor
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    for i in range(480):
        rx = ((i * 193 + (i % 17) * 29) % W)
        ry = ((i * 257 + (i % 13) * 37) % H)
        rad = 4 + (i % 14)
        col = (42, 32, 72, 42) if (i % 2 == 0) else (4, 3, 10, 64)
        od.ellipse((rx - rad, ry - rad, rx + rad, ry + rad), fill=col)
    img = Image.alpha_composite(img, ov)

    # 2. Exact layered capsule-union S-Path roadbed matching crystal_cave.js
    def paint_s_path(extra_r, col_rgba):
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        for i in range(len(CAVE_S_PATH) - 1):
            ax, az, ar = CAVE_S_PATH[i]
            bx, bz, br = CAVE_S_PATH[i + 1]
            seg_len = math.hypot(bx - ax, bz - az)
            steps = max(4, int(math.ceil(seg_len * 1.4)))
            for s in range(steps + 1):
                t = s / float(steps)
                x = ax + (bx - ax) * t
                z = az + (bz - az) * t
                r = max(0.5, ar + (br - ar) * t + extra_r)
                ex, ez = wx(x), wz(z)
                erx, erz = r * px_x, r * px_z
                ld.ellipse((ex - erx, ez - erz, ex + erx, ez + erz), fill=col_rgba)
        return Image.alpha_composite(img, layer)

    img = paint_s_path(1.05, (139, 92, 246, 56))   # Outer glowing violet mineral rim
    img = paint_s_path(0.45, (0x18, 0x14, 0x2B, 255))  # Carved obsidian slate border
    img = paint_s_path(0.00, (0x25, 0x1F, 0x3D, 255))  # Walkable cavern stone floor
    img = paint_s_path(-1.35, (0x31, 0x28, 0x52, 255)) # Inner worn trail center

    # 3. Zone-specific ambient floor glows (3 arenas, Pink Sanctuary, Cozy Chill Terrace, Boss Sanctum)
    glow_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gpx = glow_ov.load()
    glows = [
        (  3.5, -20.0, 10.6,  5.5, (239,  68,  68), 36),  # Zone 1 Ruby
        ( -3.5,   0.0, 10.6,  5.5, ( 16, 185, 129), 36),  # Zone 2 Emerald
        ( -2.0,  20.0, 10.6,  5.5, ( 56, 189, 248), 42),  # Zone 3 Diamond
        (-30.2, -10.0,  8.5, 10.8, (244, 114, 182), 92),  # NW Legendary Butterfly Sanctuary
        ( 30.0,  10.0,  8.5, 10.8, ( 45, 212, 191), 82),  # SE Cozy Chill Terrace
        (-29.2,  20.0,  4.0,  4.0, (192, 132, 252), 70),  # Boss Sanctum threshold
    ]
    lk = LAKES[3]
    for py in range(H):
        zm = (py / float(H)) * 60.0 - 30.0
        for px_ in range(W):
            xm = (px_ / float(W)) * 80.0 - 40.0
            ar, ag, ab, aa = 0.0, 0.0, 0.0, 0.0
            for gx, gz, grx, grz, (cr, cg, cb), max_a in glows:
                u = math.hypot((xm - gx) / grx, (zm - gz) / grz)
                if u < 1.0:
                    w = (1.0 - u) * max_a
                    ar += cr * w; ag += cg * w; ab += cb * w; aa += w
            # Glowing aqua shoreline halo around Crystal Lake
            dx, dz = xm - lk["cx"], zm - lk["cz"]
            ang = math.atan2(dz, dx)
            m = lk["mod"](ang)
            lu = math.hypot(dx / (lk["rx"] * m + 2.3), dz / (lk["rz"] * m + 2.3))
            if lu < 1.0:
                w = (1.0 - lu) * 140.0
                ar += 24 * w; ag += 196 * w; ab += 208 * w; aa += w
            if aa > 1.0:
                inv_a = 1.0 / aa
                gpx[px_, py] = (
                    min(255, int(ar * inv_a)),
                    min(255, int(ag * inv_a)),
                    min(255, int(ab * inv_a)),
                    min(200, int(aa)),
                )
    img = Image.alpha_composite(img, glow_ov)

    # 4. Flagstones & glowing mineral specks along S-path
    det_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dd = ImageDraw.Draw(det_ov)
    vein_cols = [(192, 132, 252, 155), (56, 189, 248, 155), (94, 234, 212, 155), (244, 114, 182, 155), (253, 230, 138, 155)]
    for i in range(len(CAVE_S_PATH) - 1):
        ax, az, ar = CAVE_S_PATH[i]
        bx, bz, br = CAVE_S_PATH[i + 1]
        for s in range(3):
            t = (s + 0.5) / 3.0
            sx = ax + (bx - ax) * t + (((i * 7 + s * 13) % 11) - 5) * 0.25
            sz = az + (bz - az) * t + (((i * 11 + s * 5) % 11) - 5) * 0.25
            ex, ez = wx(sx), wz(sz)
            dd.ellipse((ex - 4, ez - 3, ex + 4, ez + 3), fill=(74, 62, 112, 115))
            # Crystal rim specks on left/right edges
            for side in (-1, 1):
                ang = math.atan2(bz - az, bx - ax) + side * math.pi * 0.5
                r_edge = (ar + (br - ar) * t) + 0.3
                mx = wx(ax + (bx - ax) * t + math.cos(ang) * r_edge)
                mz = wz(az + (bz - az) * t + math.sin(ang) * r_edge)
                dd.ellipse((mx - 2, mz - 2, mx + 2, mz + 2), fill=vein_cols[(i + s) % len(vein_cols)])
    img = Image.alpha_composite(img, det_ov)

    img256 = img.resize((256, 256), Image.LANCZOS)

    # Cutout mask: solid 80x60 cavern floor with exact organic Crystal Lake hole (idx 0)
    mask_opaque = [[True] * 256 for _ in range(256)]
    for py in range(256):
        zm = ((py + 0.5) / 256.0) * 60.0 - 30.0
        for px_ in range(256):
            xm = ((px_ + 0.5) / 256.0) * 80.0 - 40.0
            dx, dz = xm - lk["cx"], zm - lk["cz"]
            ang = math.atan2(dz, dx)
            m = lk["mod"](ang)
            if math.hypot(dx / (lk["rx"] * m), dz / (lk["rz"] * m)) < 0.99:
                mask_opaque[py][px_] = False

    src_px = img256.load()
    opaque_pixels = [src_px[x, y][:3] for y in range(256) for x in range(256) if mask_opaque[y][x]]
    strip = Image.new("RGB", (len(opaque_pixels), 1))
    strip.putdata(opaque_pixels)
    q = strip.quantize(colors=255, method=Image.MEDIANCUT)
    raw_pal = q.getpalette()[: 255 * 3]
    pal_rgb = [(0, 0, 0)] + [(raw_pal[i], raw_pal[i + 1], raw_pal[i + 2]) for i in range(0, len(raw_pal), 3)]
    while len(pal_rgb) < 256:
        pal_rgb.append((0, 0, 0))

    pal_img = Image.new("P", (1, 1))
    flat_pal = []
    for r, g, b in pal_rgb[1:]:
        flat_pal.extend([r, g, b])
    flat_pal.extend([0, 0, 0])
    pal_img.putpalette(flat_pal)
    mapped = img256.convert("RGB").quantize(palette=pal_img, dither=Image.Dither.NONE)
    mpx = mapped.load()

    tex_bytes = bytearray(256 * 256)
    for y in range(256):
        row_off = y * 256
        for x in range(256):
            if mask_opaque[y][x]:
                idx = mpx[x, y] + 1
                tex_bytes[row_off + x] = 255 if idx > 255 else idx
            else:
                tex_bytes[row_off + x] = 0
    pal15 = [0] + [rgb_to_rgb15(r, g, b) for (r, g, b) in pal_rgb[1:]]
    return bytes(tex_bytes), pal15


def gen_aurora_ground_texture():
    """Replicate public/chat/world.js getAuroraGroundTexture() at 2x supersampling,
    carving exact rounded 24x18 island corners and the massive organic Aurora Lake hole (idx 0)."""
    W, H = 512, 512
    img = Image.new("RGBA", (W, H), (15, 30, 48, 255))
    px = img.load()

    # 1. Cool arctic-twilight moss & frost slate radial gradient (#173c46 -> #132c3d -> #0f1e30)
    c0_rgb = (0x17, 0x3C, 0x46)
    c1_rgb = (0x13, 0x2C, 0x3D)
    c2_rgb = (0x0F, 0x1E, 0x30)
    cx_p, cy_p = W * 0.42, H * 0.50
    max_r = W * 0.65
    for y in range(H):
        dy = y - cy_p
        for x in range(W):
            dx = x - cx_p
            d = math.hypot(dx, dy)
            t = max(0.0, min(1.0, (d - 24.0) / (max_r - 24.0)))
            if t < 0.55:
                u = t / 0.55
                r = int(c0_rgb[0] + (c1_rgb[0] - c0_rgb[0]) * u)
                g = int(c0_rgb[1] + (c1_rgb[1] - c0_rgb[1]) * u)
                b = int(c0_rgb[2] + (c1_rgb[2] - c0_rgb[2]) * u)
            else:
                u = (t - 0.55) / 0.45
                r = int(c1_rgb[0] + (c2_rgb[0] - c1_rgb[0]) * u)
                g = int(c1_rgb[1] + (c2_rgb[1] - c1_rgb[1]) * u)
                b = int(c1_rgb[2] + (c2_rgb[2] - c1_rgb[2]) * u)
            px[x, y] = (r, g, b, 255)

    # Soft frost & bioluminescent moss patches (matching world.js lines 5410..5416)
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    for i in range(420):
        x = ((i * 157 + (i % 13) * 31) % 768) * (W / 768.0)
        y = ((i * 211 + (i % 11) * 37) % 576) * (H / 576.0)
        rx = (8 + (i % 20)) * (W / 768.0)
        ry = (8 + (i % 20)) * (H / 576.0)
        col = (45, 212, 191, 26) if (i % 3 == 0) else ((186, 230, 253, 22) if (i % 2 == 0) else (15, 23, 42, 46))
        od.ellipse((x - rx, y - ry, x + rx, y + ry), fill=col)
    img = Image.alpha_composite(img, ov)

    def wx(x):
        return ((x + 12.0) / 24.0) * W

    def wz(z):
        return ((z + 9.0) / 18.0) * H

    # Frosted-stone stepping trails (East Return Fog -> Aurora Dock, West Shore -> Crystal Cave, Mochi Stall pad)
    road_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    rd = ImageDraw.Draw(road_ov)
    sx, sy = W / 768.0, H / 576.0

    # East trail (11.8, 0) -> (4.8, 0)
    for i in range(36):
        t = i / 35.0
        px_ = wx(11.8 - t * 7.0)
        pz_ = wz(0.0)
        rd.ellipse((px_ - 17 * sx, pz_ - 17 * sy, px_ + 17 * sx, pz_ + 17 * sy), fill=(148, 163, 184, 88))
    for i in range(14):
        px_ = wx(11.4 - i * 0.48)
        pz_ = wz(((-1 if i % 2 == 0 else 1) * 0.22))
        col = (0x47, 0x55, 0x69, 255) if (i % 2 == 0) else (0x64, 0x74, 0x8B, 255)
        rd.ellipse((px_ - 12 * sx, pz_ - 9 * sy, px_ + 12 * sx, pz_ + 9 * sy), fill=col)

    # West trail (-7.0, 0) -> (-11.1, 0)
    for i in range(24):
        t = i / 23.0
        px_ = wx(-7.0 - t * 4.1)
        pz_ = wz(0.0)
        rd.ellipse((px_ - 15 * sx, pz_ - 15 * sy, px_ + 15 * sx, pz_ + 15 * sy), fill=(148, 163, 184, 102))
    for i in range(9):
        px_ = wx(-7.25 - i * 0.43)
        pz_ = wz(((-1 if i % 2 == 0 else 1) * 0.16))
        col = (0x64, 0x74, 0x8B, 255) if (i % 2 == 0) else (0x7C, 0x6F, 0x9D, 255)
        rd.ellipse((px_ - 11 * sx, pz_ - 8 * sy, px_ + 11 * sx, pz_ + 8 * sy), fill=col)

    # Subtle stone pad beneath Mochi's lakeside stall (6.8, -5.6)
    mx, my = wx(7.0), wz(-5.8)
    rd.ellipse((mx - 58 * sx, my - 46 * sy, mx + 58 * sx, my + 46 * sy),
               fill=(0x24, 0x3D, 0x4E, 220), outline=(0x5E, 0xEA, 0xD4, 90), width=2)
    img = Image.alpha_composite(img, road_ov)

    # Luminous bioluminescent teal shoreline halo around Aurora Lake
    lk = LAKES[2]
    halo_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    hpx = halo_ov.load()
    for py in range(H):
        zm = (py / H) * 18.0 - 9.0
        for px_ in range(W):
            xm = (px_ / W) * 24.0 - 12.0
            dx, dz = xm - lk["cx"], zm - lk["cz"]
            ang = math.atan2(dz, dx)
            m = lk["mod"](ang)
            u = math.hypot(dx / (lk["rx"] * m + 1.35), dz / (lk["rz"] * m + 1.35))
            if u < 1.0:
                if u < 0.78:
                    hpx[px_, py] = (20, 118, 112, 185)
                else:
                    t = (u - 0.78) / 0.22
                    hpx[px_, py] = (45, 212, 191, int(135 * (1.0 - t)))
    img = Image.alpha_composite(img, halo_ov)

    img256 = img.resize((256, 256), Image.LANCZOS)

    # Cutout mask: rounded 24x18 island corners (hw=12.0, hd=9.0, cr=1.1) + organic Aurora Lake hole
    mask_opaque = [[True] * 256 for _ in range(256)]
    hw, hd, cr = 12.0, 9.0, 1.1
    for py in range(256):
        zm = ((py + 0.5) / 256.0) * 18.0 - 9.0
        for px_ in range(256):
            xm = ((px_ + 0.5) / 256.0) * 24.0 - 12.0
            ax = abs(xm) - (hw - cr)
            az = abs(zm) - (hd - cr)
            if ax > 0.0 and az > 0.0 and (ax * ax + az * az > cr * cr):
                mask_opaque[py][px_] = False
                continue
            dx, dz = xm - lk["cx"], zm - lk["cz"]
            ang = math.atan2(dz, dx)
            m = lk["mod"](ang)
            if math.hypot(dx / (lk["rx"] * m), dz / (lk["rz"] * m)) < 0.99:
                mask_opaque[py][px_] = False

    src_px = img256.load()
    opaque_pixels = [src_px[x, y][:3] for y in range(256) for x in range(256) if mask_opaque[y][x]]
    strip = Image.new("RGB", (len(opaque_pixels), 1))
    strip.putdata(opaque_pixels)
    q = strip.quantize(colors=255, method=Image.MEDIANCUT)
    raw_pal = q.getpalette()[: 255 * 3]
    pal_rgb = [(0, 0, 0)] + [(raw_pal[i], raw_pal[i + 1], raw_pal[i + 2]) for i in range(0, len(raw_pal), 3)]
    while len(pal_rgb) < 256:
        pal_rgb.append((0, 0, 0))

    pal_img = Image.new("P", (1, 1))
    flat_pal = []
    for r, g, b in pal_rgb[1:]:
        flat_pal.extend([r, g, b])
    flat_pal.extend([0, 0, 0])
    pal_img.putpalette(flat_pal)
    mapped = img256.convert("RGB").quantize(palette=pal_img, dither=Image.Dither.NONE)
    mpx = mapped.load()

    tex_bytes = bytearray(256 * 256)
    for y in range(256):
        row_off = y * 256
        for x in range(256):
            if mask_opaque[y][x]:
                idx = mpx[x, y] + 1
                tex_bytes[row_off + x] = 255 if idx > 255 else idx
            else:
                tex_bytes[row_off + x] = 0
    pal15 = [0] + [rgb_to_rgb15(r, g, b) for (r, g, b) in pal_rgb[1:]]
    return bytes(tex_bytes), pal15


def gen_cave_ground_texture():
    """Replicate public/chat/crystal_cave.js getCavernFloorTexture() at 2x supersampling
    spanning 80x60 (x in [-40,40], z in [-30,30]), with real alpha cutout (idx 0) for Crystal Lake."""
    W, H = 512, 512
    img = Image.new("RGBA", (W, H), (9, 7, 20, 255))
    px = img.load()

    # 1. Pitch-dark volcanic basalt base gradient (#100c1e -> #090714 -> #05040b)
    c0_rgb = (0x10, 0x0C, 0x1E)
    c1_rgb = (0x09, 0x07, 0x14)
    c2_rgb = (0x05, 0x04, 0x0B)
    cx_p, cy_p = W * 0.5, H * 0.5
    max_r = W * 0.65
    for y in range(H):
        dy = y - cy_p
        for x in range(W):
            d = math.hypot(x - cx_p, dy)
            t = max(0.0, min(1.0, (d - 20.0) / (max_r - 20.0)))
            if t < 0.6:
                u = t / 0.6
                r = int(c0_rgb[0] + (c1_rgb[0] - c0_rgb[0]) * u)
                g = int(c0_rgb[1] + (c1_rgb[1] - c0_rgb[1]) * u)
                b = int(c0_rgb[2] + (c1_rgb[2] - c0_rgb[2]) * u)
            else:
                u = (t - 0.6) / 0.4
                r = int(c1_rgb[0] + (c2_rgb[0] - c1_rgb[0]) * u)
                g = int(c1_rgb[1] + (c2_rgb[1] - c1_rgb[1]) * u)
                b = int(c1_rgb[2] + (c2_rgb[2] - c1_rgb[2]) * u)
            px[x, y] = (r, g, b, 255)

    def wx(x):
        return ((x + 40.0) / 80.0) * W

    def wz(z):
        return ((z + 30.0) / 60.0) * H

    px_x = W / 80.0
    px_z = H / 60.0

    # Subtle rocky mottling across cavern floor
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    for i in range(480):
        rx = ((i * 193 + (i % 17) * 29) % W)
        ry = ((i * 257 + (i % 13) * 37) % H)
        rad = 4 + (i % 14)
        col = (42, 32, 72, 42) if (i % 2 == 0) else (4, 3, 10, 64)
        od.ellipse((rx - rad, ry - rad, rx + rad, ry + rad), fill=col)
    img = Image.alpha_composite(img, ov)

    # 2. Exact layered capsule-union S-Path roadbed matching crystal_cave.js
    def paint_s_path(extra_r, col_rgba):
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        for i in range(len(CAVE_S_PATH) - 1):
            ax, az, ar = CAVE_S_PATH[i]
            bx, bz, br = CAVE_S_PATH[i + 1]
            seg_len = math.hypot(bx - ax, bz - az)
            steps = max(4, int(math.ceil(seg_len * 1.4)))
            for s in range(steps + 1):
                t = s / float(steps)
                x = ax + (bx - ax) * t
                z = az + (bz - az) * t
                r = max(0.5, ar + (br - ar) * t + extra_r)
                ex, ez = wx(x), wz(z)
                erx, erz = r * px_x, r * px_z
                ld.ellipse((ex - erx, ez - erz, ex + erx, ez + erz), fill=col_rgba)
        return Image.alpha_composite(img, layer)

    img = paint_s_path(1.05, (139, 92, 246, 56))   # Outer glowing violet mineral rim
    img = paint_s_path(0.45, (0x18, 0x14, 0x2B, 255))  # Carved obsidian slate border
    img = paint_s_path(0.00, (0x25, 0x1F, 0x3D, 255))  # Walkable cavern stone floor
    img = paint_s_path(-1.35, (0x31, 0x28, 0x52, 255)) # Inner worn trail center

    # 3. Zone-specific ambient floor glows (3 arenas, Pink Sanctuary, Cozy Chill Terrace, Boss Sanctum)
    glow_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    gpx = glow_ov.load()
    glows = [
        (  3.5, -20.0, 10.6,  5.5, (239,  68,  68), 36),  # Zone 1 Ruby
        ( -3.5,   0.0, 10.6,  5.5, ( 16, 185, 129), 36),  # Zone 2 Emerald
        ( -2.0,  20.0, 10.6,  5.5, ( 56, 189, 248), 42),  # Zone 3 Diamond
        (-30.2, -10.0,  8.5, 10.8, (244, 114, 182), 92),  # NW Legendary Butterfly Sanctuary
        ( 30.0,  10.0,  8.5, 10.8, ( 45, 212, 191), 82),  # SE Cozy Chill Terrace
        (-29.2,  20.0,  4.0,  4.0, (192, 132, 252), 70),  # Boss Sanctum threshold
    ]
    lk = LAKES[3]
    for py in range(H):
        zm = (py / float(H)) * 60.0 - 30.0
        for px_ in range(W):
            xm = (px_ / float(W)) * 80.0 - 40.0
            ar, ag, ab, aa = 0.0, 0.0, 0.0, 0.0
            for gx, gz, grx, grz, (cr, cg, cb), max_a in glows:
                u = math.hypot((xm - gx) / grx, (zm - gz) / grz)
                if u < 1.0:
                    w = (1.0 - u) * max_a
                    ar += cr * w; ag += cg * w; ab += cb * w; aa += w
            # Glowing aqua shoreline halo around Crystal Lake
            dx, dz = xm - lk["cx"], zm - lk["cz"]
            ang = math.atan2(dz, dx)
            m = lk["mod"](ang)
            lu = math.hypot(dx / (lk["rx"] * m + 2.3), dz / (lk["rz"] * m + 2.3))
            if lu < 1.0:
                w = (1.0 - lu) * 140.0
                ar += 24 * w; ag += 196 * w; ab += 208 * w; aa += w
            if aa > 1.0:
                inv_a = 1.0 / aa
                gpx[px_, py] = (
                    min(255, int(ar * inv_a)),
                    min(255, int(ag * inv_a)),
                    min(255, int(ab * inv_a)),
                    min(200, int(aa)),
                )
    img = Image.alpha_composite(img, glow_ov)

    # 4. Flagstones & glowing mineral specks along S-path
    det_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dd = ImageDraw.Draw(det_ov)
    vein_cols = [(192, 132, 252, 155), (56, 189, 248, 155), (94, 234, 212, 155), (244, 114, 182, 155), (253, 230, 138, 155)]
    for i in range(len(CAVE_S_PATH) - 1):
        ax, az, ar = CAVE_S_PATH[i]
        bx, bz, br = CAVE_S_PATH[i + 1]
        for s in range(3):
            t = (s + 0.5) / 3.0
            sx = ax + (bx - ax) * t + (((i * 7 + s * 13) % 11) - 5) * 0.25
            sz = az + (bz - az) * t + (((i * 11 + s * 5) % 11) - 5) * 0.25
            ex, ez = wx(sx), wz(sz)
            dd.ellipse((ex - 4, ez - 3, ex + 4, ez + 3), fill=(74, 62, 112, 115))
            # Crystal rim specks on left/right edges
            for side in (-1, 1):
                ang = math.atan2(bz - az, bx - ax) + side * math.pi * 0.5
                r_edge = (ar + (br - ar) * t) + 0.3
                mx = wx(ax + (bx - ax) * t + math.cos(ang) * r_edge)
                mz = wz(az + (bz - az) * t + math.sin(ang) * r_edge)
                dd.ellipse((mx - 2, mz - 2, mx + 2, mz + 2), fill=vein_cols[(i + s) % len(vein_cols)])
    img = Image.alpha_composite(img, det_ov)

    img256 = img.resize((256, 256), Image.LANCZOS)

    # Cutout mask: solid 80x60 cavern floor with exact organic Crystal Lake hole (idx 0)
    mask_opaque = [[True] * 256 for _ in range(256)]
    for py in range(256):
        zm = ((py + 0.5) / 256.0) * 60.0 - 30.0
        for px_ in range(256):
            xm = ((px_ + 0.5) / 256.0) * 80.0 - 40.0
            dx, dz = xm - lk["cx"], zm - lk["cz"]
            ang = math.atan2(dz, dx)
            m = lk["mod"](ang)
            if math.hypot(dx / (lk["rx"] * m), dz / (lk["rz"] * m)) < 0.99:
                mask_opaque[py][px_] = False

    src_px = img256.load()
    opaque_pixels = [src_px[x, y][:3] for y in range(256) for x in range(256) if mask_opaque[y][x]]
    strip = Image.new("RGB", (len(opaque_pixels), 1))
    strip.putdata(opaque_pixels)
    q = strip.quantize(colors=255, method=Image.MEDIANCUT)
    raw_pal = q.getpalette()[: 255 * 3]
    pal_rgb = [(0, 0, 0)] + [(raw_pal[i], raw_pal[i + 1], raw_pal[i + 2]) for i in range(0, len(raw_pal), 3)]
    while len(pal_rgb) < 256:
        pal_rgb.append((0, 0, 0))

    pal_img = Image.new("P", (1, 1))
    flat_pal = []
    for r, g, b in pal_rgb[1:]:
        flat_pal.extend([r, g, b])
    flat_pal.extend([0, 0, 0])
    pal_img.putpalette(flat_pal)
    mapped = img256.convert("RGB").quantize(palette=pal_img, dither=Image.Dither.NONE)
    mpx = mapped.load()

    tex_bytes = bytearray(256 * 256)
    for y in range(256):
        row_off = y * 256
        for x in range(256):
            if mask_opaque[y][x]:
                idx = mpx[x, y] + 1
                tex_bytes[row_off + x] = 255 if idx > 255 else idx
            else:
                tex_bytes[row_off + x] = 0
    pal15 = [0] + [rgb_to_rgb15(r, g, b) for (r, g, b) in pal_rgb[1:]]
    return bytes(tex_bytes), pal15


def gen_meadow_ground_texture():
    """Replicate public/chat/world.js getMeadowGroundTexture() at 2x supersampling,
    carving rounded 24x18 island corners (hw=12.0, hd=9.0, cr=1.1), no lake cutouts."""
    W, H = 512, 512
    img = Image.new("RGBA", (W, H), (45, 111, 56, 255))
    px = img.load()

    # 1. Sunlit wildflower meadow radial gradient (#4ea855 -> #3b8e46 -> #2d6f38)
    c0_rgb = (0x4E, 0xA8, 0x55)
    c1_rgb = (0x3B, 0x8E, 0x46)
    c2_rgb = (0x2D, 0x6F, 0x38)
    cx_p, cy_p = W * 0.5, H * 0.5
    max_r = W * 0.65
    for y in range(H):
        dy = y - cy_p
        for x in range(W):
            d = math.hypot(x - cx_p, dy)
            t = max(0.0, min(1.0, (d - 26.0) / (max_r - 26.0)))
            if t < 0.6:
                u = t / 0.6
                r = int(c0_rgb[0] + (c1_rgb[0] - c0_rgb[0]) * u)
                g = int(c0_rgb[1] + (c1_rgb[1] - c0_rgb[1]) * u)
                b = int(c0_rgb[2] + (c1_rgb[2] - c0_rgb[2]) * u)
            else:
                u = (t - 0.6) / 0.4
                r = int(c1_rgb[0] + (c2_rgb[0] - c1_rgb[0]) * u)
                g = int(c1_rgb[1] + (c2_rgb[1] - c1_rgb[1]) * u)
                b = int(c1_rgb[2] + (c2_rgb[2] - c1_rgb[2]) * u)
            px[x, y] = (r, g, b, 255)

    # 420 sunlit & deep-green grass dappling circles (matching world.js lines 5847-5853)
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    for i in range(420):
        x = ((i * 163 + (i % 11) * 31) % 768) * (W / 768.0)
        y = ((i * 223 + (i % 13) * 29) % 576) * (H / 576.0)
        rx = (10 + (i % 24)) * (W / 768.0)
        ry = (10 + (i % 24)) * (H / 576.0)
        col = (134, 239, 172, 36) if (i % 2 == 0) else (22, 101, 52, 41)
        od.ellipse((x - rx, y - ry, x + rx, y + ry), fill=col)
    img = Image.alpha_composite(img, ov)

    def wx(x):
        return ((x + 12.0) / 24.0) * W

    def wz(z):
        return ((z + 9.0) / 18.0) * H

    # Winding warm garden stone footpaths matching world.js drawGardenPath()
    sx, sy = W / 768.0, H / 576.0
    road_ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    rd = ImageDraw.Draw(road_ov)

    def draw_garden_path(x1, z1, x2, z2):
        # Beige border stroke (34px at 768w) with rounded caps
        seg_steps = 28
        brx = 17.0 * sx
        bry = 17.0 * sy
        for i in range(seg_steps + 1):
            t = i / float(seg_steps)
            px_ = wx(x1 + (x2 - x1) * t)
            pz_ = wz(z1 + (z2 - z1) * t)
            rd.ellipse((px_ - brx, pz_ - bry, px_ + brx, pz_ + bry), fill=(217, 198, 165, 140))
        # Alternating oval stepping stones (#e7dcc8 / #d6c7ad)
        steps = 10
        for i in range(steps + 1):
            t = i / float(steps)
            px_ = wx(x1 + (x2 - x1) * t)
            pz_ = wz(z1 + (z2 - z1) * t)
            col = (0xE7, 0xDC, 0xC8, 255) if (i % 2 == 0) else (0xD6, 0xC7, 0xAD, 255)
            rd.ellipse((px_ - 11.0 * sx, pz_ - 8.0 * sy, px_ + 11.0 * sx, pz_ + 8.0 * sy), fill=col)

    draw_garden_path(0.0, -8.4,  0.0,  1.5)
    draw_garden_path(0.0, -2.5,  5.4, -4.4)
    draw_garden_path(0.0,  0.0, -4.8, -2.8)
    draw_garden_path(0.0,  0.0,  4.6,  3.2)
    img = Image.alpha_composite(img, road_ov)

    img256 = img.resize((256, 256), Image.LANCZOS)

    # Cutout mask: rounded 24x18 island corners (hw=12.0, hd=9.0, cr=1.1), no lake cutouts
    mask_opaque = [[True] * 256 for _ in range(256)]
    hw, hd, cr = 12.0, 9.0, 1.1
    for py in range(256):
        zm = ((py + 0.5) / 256.0) * 18.0 - 9.0
        for px_ in range(256):
            xm = ((px_ + 0.5) / 256.0) * 24.0 - 12.0
            ax = abs(xm) - (hw - cr)
            az = abs(zm) - (hd - cr)
            if ax > 0.0 and az > 0.0 and (ax * ax + az * az > cr * cr):
                mask_opaque[py][px_] = False

    src_px = img256.load()
    opaque_pixels = [src_px[x, y][:3] for y in range(256) for x in range(256) if mask_opaque[y][x]]
    strip = Image.new("RGB", (len(opaque_pixels), 1))
    strip.putdata(opaque_pixels)
    q = strip.quantize(colors=255, method=Image.MEDIANCUT)
    raw_pal = q.getpalette()[: 255 * 3]
    pal_rgb = [(0, 0, 0)] + [(raw_pal[i], raw_pal[i + 1], raw_pal[i + 2]) for i in range(0, len(raw_pal), 3)]
    while len(pal_rgb) < 256:
        pal_rgb.append((0, 0, 0))

    pal_img = Image.new("P", (1, 1))
    flat_pal = []
    for r, g, b in pal_rgb[1:]:
        flat_pal.extend([r, g, b])
    flat_pal.extend([0, 0, 0])
    pal_img.putpalette(flat_pal)
    mapped = img256.convert("RGB").quantize(palette=pal_img, dither=Image.Dither.NONE)
    mpx = mapped.load()

    tex_bytes = bytearray(256 * 256)
    for y in range(256):
        row_off = y * 256
        for x in range(256):
            if mask_opaque[y][x]:
                idx = mpx[x, y] + 1
                tex_bytes[row_off + x] = 255 if idx > 255 else idx
            else:
                tex_bytes[row_off + x] = 0
    pal15 = [0] + [rgb_to_rgb15(r, g, b) for (r, g, b) in pal_rgb[1:]]
    return bytes(tex_bytes), pal15


# -----------------------------------------------------------------------------
# 2. Animated 32x32 4bpp Water & Pier Plank Textures
# -----------------------------------------------------------------------------
def pack_4bpp_32(grid):
    raw = bytearray(32 * 32 // 2)
    for y in range(32):
        for x in range(0, 32, 2):
            raw[(y * 32 + x) // 2] = (grid[y][x] & 0xF) | ((grid[y][x + 1] & 0xF) << 4)
    return bytes(raw)


def gen_water_texture(palette_hex):
    """Seamless 32x32 4bpp Voronoi-style stylized caustic water texture."""
    pts = [(4, 6), (18, 4), (27, 13), (10, 19), (23, 25), (3, 28)]
    grid = [[0] * 32 for _ in range(32)]
    for y in range(32):
        for x in range(32):
            dists = []
            for px_, py_ in pts:
                dx = min(abs(x - px_), 32 - abs(x - px_))
                dy = min(abs(y - py_), 32 - abs(y - py_))
                dists.append(math.hypot(dx, dy))
            dists.sort()
            edge = dists[1] - dists[0]  # small near Voronoi cell ridges -> caustic web!
            wave = math.sin((x / 32.0) * math.tau * 2 + (y / 32.0) * math.tau) * 0.5 + 0.5
            if edge < 1.15:
                idx = 7  # bright caustic foam ridge
            elif edge < 2.2:
                idx = 6
            elif edge < 3.4:
                idx = 5 if wave > 0.45 else 4
            elif dists[0] < 3.5:
                idx = 1 if wave < 0.5 else 2
            else:
                idx = 3 if wave > 0.55 else 2
            grid[y][x] = idx
    pal15 = [hex_to_rgb15(c) for c in palette_hex]
    while len(pal15) < 16:
        pal15.append(0)
    return pack_4bpp_32(grid), pal15


def gen_pier_wood_texture():
    """Seamless 32x32 4bpp warm oak & dark timber planks matching LOBBY_PIER_CFG."""
    grid = [[0] * 32 for _ in range(32)]
    for y in range(32):
        plank = y // 8
        in_y = y % 8
        for x in range(32):
            if in_y == 0:
                idx = 0  # dark plank seam
            elif in_y == 7:
                idx = 1  # bevel shadow
            else:
                grain = int(math.sin(x * 0.45 + plank * 2.1 + in_y * 0.7) * 1.4 + 1.5)
                base = 2 if (plank % 2 == 0) else 5
                idx = base + max(0, min(2, grain))
            # Nail dots near left/right stringers
            if in_y in (3, 4) and x in (4, 5, 26, 27):
                idx = 8
            grid[y][x] = idx
    pal_hex = [
        0x2B1B11, 0x3D2719,             # 0..1 seam & bevel
        0x6B472D, 0x7C5335, 0x946644,   # 2..4 oak plank ramp
        0x4A3120, 0x5A3D28, 0x6E4C34,   # 5..7 dark wood plank ramp
        0x22222E,                       # 8 iron nails
    ]
    pal15 = [hex_to_rgb15(c) for c in pal_hex]
    while len(pal15) < 16:
        pal15.append(0)
    return pack_4bpp_32(grid), pal15


# -----------------------------------------------------------------------------
# 3. Precompiled 3D Landmark Display Lists (exact web colors & coordinates!)
# -----------------------------------------------------------------------------
def build_landmarks():
    """Return (parts_list, groups_list, dl_blob) for every Plaza 3D landmark."""
    dl_blob = []
    parts = []
    groups = []

    def add_group(tag, subparts):
        """subparts: list of (color_hex, unlit_bool, cull_back_bool, alpha_0_31, dl_stream)"""
        first = len(parts)
        for col_hex, unlit, cull_back, alpha, st in subparts:
            words = st.compile()
            if not words:
                continue
            off = len(dl_blob)
            dl_blob.extend(words)
            parts.append({
                "dl_offset": off,
                "dl_words": len(words),
                "rgb15": hex_to_rgb15(col_hex),
                "unlit": 1 if unlit else 0,
                "cull_back": 1 if cull_back else 0,
                "alpha": alpha,
            })
        groups.append({"tag": tag, "first": first, "count": len(parts) - first})

    # Scale helper: local geometry in meters, compiled with inv_scale = 1/4 so +/-32m fits in v16!
    INV = 1.0 / 4.0

    # --- LM_FOUNTAIN: Central Twilight Stone Fountain at (0, 0) (hollow basins -> ZERO Z-fighting!) ---
    st_stone = DlStream(INV)
    st_dark  = DlStream(INV)
    st_water = DlStream(INV)
    # Lower basin: hollow stone rim (r_in=1.94 .. r_out=2.32..2.48, y=0.0..0.58)
    st_stone.add_annular_rim(0, 0.0, 0.58, 0, 1.94, 2.48, 2.32, segs=12)
    # Deep recessed inner stone floor far below water (y = 0.16 vs water at y = 0.52)
    st_dark.add_cyl(0, 0.08, 0, 1.94, 1.94, 0.16, segs=12, cap_top=True)
    # Lower water surface: clean single flat 14-tri disc at y = 0.52 (0.36m above floor, zero overlap!)
    w_bot_c = (0.0, 0.52, 0.0)
    w_bot_ring = [(math.cos(i / 14.0 * math.tau) * 1.95, 0.52, math.sin(i / 14.0 * math.tau) * 1.95) for i in range(14)]
    for i in range(14):
        st_water.add_tri(w_bot_c, w_bot_ring[(i + 1) % 14], w_bot_ring[i], (0.0, 1.0, 0.0))
    # Central spire column rising from deep basin floor
    st_stone.add_cyl(0, 0.80, 0, 0.44, 0.62, 1.28, segs=8, cap_top=False)
    # Upper bowl: hollow tapered rim (y=1.42..1.72, r_in=0.78 .. r_out=0.44..0.96) + clean water disc at y=1.67
    st_stone.add_annular_rim(0, 1.42, 1.72, 0, 0.78, 0.44, 0.96, segs=10)
    w_top_c = (0.0, 1.67, 0.0)
    w_top_ring = [(math.cos(i / 10.0 * math.tau) * 0.80, 1.67, math.sin(i / 10.0 * math.tau) * 0.80) for i in range(10)]
    for i in range(10):
        st_water.add_tri(w_top_c, w_top_ring[(i + 1) % 10], w_top_ring[i], (0.0, 1.0, 0.0))
    add_group("LM_FOUNTAIN", [
        (0x7B7594, False, True, 31, st_stone),
        (0x4B4662, False, True, 31, st_dark),
        (0x22D3EE, True,  False, 31, st_water),
    ])

    # --- LM_FOUNTAIN_FINIAL: Spinning sky-crystal atop the fountain ---
    st_fin = DlStream(INV)
    st_fin.add_octa(0, 0, 0, 0.32, 0.44, 0.32)
    add_group("LM_FOUNTAIN_FINIAL", [(0x7DD3FC, True, False, 31, st_fin)])

    # --- LM_BENCH: Sculpted Plaza Park Bench ---
    st_oak = DlStream(INV)
    st_dwd = DlStream(INV)
    st_stn = DlStream(INV)
    st_irn = DlStream(INV)
    st_oak.add_box(0, 0.43, -0.14, 1.78, 0.08, 0.14)
    st_dwd.add_box(0, 0.43,  0.02, 1.78, 0.08, 0.14)
    st_oak.add_box(0, 0.43,  0.18, 1.78, 0.08, 0.14)
    st_oak.add_box(0, 0.66, -0.24, 1.76, 0.14, 0.07, rot_x=-0.10)
    st_dwd.add_box(0, 0.84, -0.26, 1.76, 0.14, 0.07, rot_x=-0.10)
    for sx in (-0.72, 0.72):
        st_stn.add_box(sx, 0.21, 0.0, 0.16, 0.42, 0.52)
        st_irn.add_box(sx, 0.66, -0.24, 0.10, 0.52, 0.09, rot_x=-0.10)
        st_irn.add_box(sx, 0.60, -0.02, 0.11, 0.06, 0.50)
    add_group("LM_BENCH", [
        (0x7C5335, False, True, 31, st_oak),
        (0x4E3422, False, True, 31, st_dwd),
        (0x7B7594, False, True, 31, st_stn),
        (0x262634, False, True, 31, st_irn),
    ])

    # --- LM_QUANTUM_BASE: Quantum Engine pedestal + 4 angled pylons + crystal tips at (4.8, -6.2) ---
    st_qb = DlStream(INV)
    st_qc = DlStream(INV)
    st_qv = DlStream(INV)
    st_qb.add_cyl(0, 0.12, 0, 1.32, 1.48, 0.24, segs=8, cap_top=True)
    st_qb.add_cyl(0, 0.38, 0, 0.95, 1.12, 0.28, segs=8, cap_top=True)
    st_qc.add_torus(0, 0.51, 0, 1.06, 0.055, maj_segs=14, min_segs=5, plane="xz")
    for i in range(4):
        a = (i / 4.0) * math.tau + math.pi / 4.0
        ca, sa = math.cos(a), math.sin(a)
        # Angled pylon leaning gently inward toward the core
        st_qb.add_box(ca * 0.92, 0.80, sa * 0.92, 0.20, 1.12, 0.20, rot_y=-a)
        target_st = st_qc if (i % 2 == 0) else st_qv
        target_st.add_octa(ca * 0.84, 1.46, sa * 0.84, 0.14, 0.20, 0.14)
    add_group("LM_QUANTUM_BASE", [
        (0x2A2540, False, True, 31, st_qb),
        (0x22D3EE, True,  False, 31, st_qc),
        (0xC084FC, True,  False, 31, st_qv),
    ])

    # --- LM_QUANTUM_RING1/2/3 & CORE (animated in world.cpp!) ---
    st_r1 = DlStream(INV)
    st_r1.add_torus(0, 0, 0, 0.72, 0.055, maj_segs=14, min_segs=5, plane="xy", rot_x=0.45, rot_y=0.2)
    add_group("LM_QUANTUM_RING1", [(0x22D3EE, True, False, 31, st_r1)])

    st_r2 = DlStream(INV)
    st_r2.add_torus(0, 0, 0, 0.55, 0.048, maj_segs=12, min_segs=5, plane="xy", rot_x=-0.6, rot_y=0.5, rot_z=0.4)
    add_group("LM_QUANTUM_RING2", [(0xC084FC, True, False, 31, st_r2)])

    st_r3 = DlStream(INV)
    st_r3.add_torus(0, 0, 0, 0.38, 0.042, maj_segs=10, min_segs=5, plane="xy", rot_x=0.8, rot_y=-0.4, rot_z=0.7)
    add_group("LM_QUANTUM_RING3", [(0xFACC15, True, False, 31, st_r3)])

    st_qcore = DlStream(INV)
    st_qcore.add_octa(0, 0, 0, 0.27, 0.34, 0.27)
    add_group("LM_QUANTUM_CORE", [(0xF0ABFC, True, False, 31, st_qcore)])

    # --- LM_HOME_PORTAL: North Home Room Portal Arch at (0, -8.8) ---
    st_ps = DlStream(INV)
    st_pd = DlStream(INV)
    st_pv = DlStream(INV)
    st_ps.add_box(-1.55, 1.65, 0.0, 0.55, 3.30, 0.65)
    st_ps.add_box( 1.55, 1.65, 0.0, 0.55, 3.30, 0.65)
    # Stone arch segments
    for i in range(8):
        a0 = (i / 8.0) * math.pi
        a1 = ((i + 1) / 8.0) * math.pi
        am = (a0 + a1) * 0.5
        ax = math.cos(am) * 1.55
        ay = 3.10 + math.sin(am) * 1.45
        st_ps.add_box(ax, ay, 0.0, 0.68, 0.52, 0.62, rot_z=am - math.pi * 0.5)
    st_pd.add_box(0.0, 0.09, 0.15, 4.10, 0.18, 1.35)
    # Translucent violet vortex disc
    vc = (0.0, 1.85, 0.0)
    vring = [(math.cos(i / 12.0 * math.tau) * 1.32, 1.85 + math.sin(i / 12.0 * math.tau) * 1.32, 0.0) for i in range(12)]
    for i in range(12):
        st_pv.add_tri(vc, vring[i], vring[(i + 1) % 12], (0.0, 0.0, 1.0))
    add_group("LM_HOME_PORTAL", [
        (0x7B7594, False, True, 31, st_ps),
        (0x4B4662, False, True, 31, st_pd),
        (0xBB86FC, True,  False, 16, st_pv),
    ])

    st_pring = DlStream(INV)
    st_pring.add_torus(0, 0, 0, 1.20, 0.065, maj_segs=16, min_segs=5, plane="xy")
    add_group("LM_PORTAL_RING", [(0x03DAC6, True, False, 31, st_pring)])

    # --- LM_SMITHY: Garrick's Blacksmith Workshop & Forge at (-11.0, 2.8) ---
    st_sm_st  = DlStream(INV)
    st_sm_dk  = DlStream(INV)
    st_sm_wd  = DlStream(INV)
    st_sm_oak = DlStream(INV)
    st_sm_rf  = DlStream(INV)
    st_sm_irn = DlStream(INV)
    st_sm_emb = DlStream(INV)
    st_sm_wat = DlStream(INV)
    # Foundation + posts + eaves + slate roof
    st_sm_dk.add_box(-0.22, 0.05, 0.0, 2.65, 0.10, 3.25)
    for px_, pz_ in ((-1.32, -1.42), (0.88, -1.42), (-1.32, 1.42), (0.88, 1.42)):
        st_sm_st.add_box(px_, 0.18, pz_, 0.26, 0.22, 0.26)
        st_sm_wd.add_box(px_, 1.32, pz_, 0.18, 2.22, 0.18)
    for side in (-1, 1):
        st_sm_rf.add_box(-0.18, 2.74, side * 0.82, 2.86, 0.14, 1.88, rot_x=side * 0.38)
        st_sm_wd.add_box(-0.18, 2.42, side * 1.68, 2.92, 0.15, 0.10)
    st_sm_wd.add_box(-0.18, 3.08, 0.0, 2.92, 0.16, 0.20)
    # Stone hearth & chimney on West side
    st_sm_st.add_box(-1.05, 0.54, 0.0, 1.18, 0.92, 1.76)
    st_sm_dk.add_box(-1.38, 1.38, 0.0, 0.46, 1.56, 1.68)
    st_sm_dk.add_box(-0.98, 1.28, -0.64, 0.86, 0.72, 0.34)
    st_sm_dk.add_box(-0.98, 1.28,  0.64, 0.86, 0.72, 0.34)
    st_sm_dk.add_cyl(-1.04, 1.92, 0.0, 0.48, 0.88, 0.68, segs=4, rot_y=math.pi / 4.0)
    st_sm_st.add_box(-1.12, 2.95, 0.0, 0.68, 1.65, 0.76)
    st_sm_irn.add_box(-1.12, 3.80, 0.0, 0.84, 0.12, 0.92)
    # Glowing orange ember bed
    st_sm_emb.add_box(-0.94, 1.05, 0.0, 0.62, 0.16, 0.88)
    # Anvil on oak stump at local (1.0, 0, 0.75)
    st_sm_oak.add_cyl(1.0, 0.26, 0.75, 0.36, 0.42, 0.52, segs=8, cap_top=True)
    st_sm_irn.add_box(1.0, 0.62, 0.75, 0.46, 0.20, 0.28)
    st_sm_irn.add_box(1.06, 0.84, 0.75, 0.72, 0.16, 0.26)
    # Quench barrel at local (0.7, 0, -0.95)
    st_sm_oak.add_cyl(0.7, 0.36, -0.95, 0.32, 0.28, 0.72, segs=8, cap_top=False)
    st_sm_wat.add_cyl(0.7, 0.71, -0.95, 0.27, 0.27, 0.04, segs=8, cap_top=True)
    add_group("LM_SMITHY", [
        (0x7B7594, False, True, 31, st_sm_st),
        (0x4B4662, False, True, 31, st_sm_dk),
        (0x4E3422, False, True, 31, st_sm_wd),
        (0x7C5335, False, True, 31, st_sm_oak),
        (0x36324A, False, True, 31, st_sm_rf),
        (0x334155, False, True, 31, st_sm_irn),
        (0xFB923C, True,  False, 31, st_sm_emb),
        (0x38BDF8, True,  False, 31, st_sm_wat),
    ])

    # --- LM_SHOP_STALL: Barnaby's Red-and-Cream Striped Market Stall at (10.8, -7.2) ---
    st_sh_oak = DlStream(INV)
    st_sh_dwd = DlStream(INV)
    st_sh_red = DlStream(INV)
    st_sh_crm = DlStream(INV)
    st_sh_oak.add_box(0.0, 0.48, 0.0, 2.80, 0.96, 0.85)
    st_sh_dwd.add_box(0.0, 0.98, 0.0, 3.00, 0.10, 1.00)
    st_sh_dwd.add_box(-1.30, 1.25, -0.32, 0.12, 2.50, 0.12)
    st_sh_dwd.add_box( 1.30, 1.25, -0.32, 0.12, 2.50, 0.12)
    for i in range(6):
        target = st_sh_red if (i % 2 == 0) else st_sh_crm
        target.add_box(-1.30 + i * 0.52, 2.48, 0.08, 0.52, 0.12, 1.45, rot_x=0.24)
    st_sh_oak.add_box(1.85, 0.28, 0.15, 0.55, 0.55, 0.55)
    add_group("LM_SHOP_STALL", [
        (0x7C5335, False, True, 31, st_sh_oak),
        (0x4E3422, False, True, 31, st_sh_dwd),
        (0xDC2626, False, True, 31, st_sh_red),
        (0xFEF3C7, False, True, 31, st_sh_crm),
    ])

    # --- LM_QUEST_BOARD: Lyra's Quest Notice Board at (-10.8, 6.8) ---
    st_qb_dwd = DlStream(INV)
    st_qb_oak = DlStream(INV)
    st_qb_pap = DlStream(INV)
    st_qb_gld = DlStream(INV)
    st_qb_dwd.add_box(-1.05, 1.10, 0.0, 0.16, 2.20, 0.16)
    st_qb_dwd.add_box( 1.05, 1.10, 0.0, 0.16, 2.20, 0.16)
    st_qb_oak.add_box(0.0, 1.48, 0.0, 2.10, 1.25, 0.12)
    st_qb_dwd.add_box(0.0, 2.22, 0.0, 2.45, 0.14, 0.55)
    for px_, py_ in ((-0.58, 1.62), (0.0, 1.56), (0.56, 1.60), (-0.25, 1.18)):
        st_qb_pap.add_box(px_, py_, 0.08, 0.42, 0.46, 0.04)
    st_qb_gld.add_octa(0.0, 2.66, 0.0, 0.22, 0.28, 0.22)
    add_group("LM_QUEST_BOARD", [
        (0x4E3422, False, True, 31, st_qb_dwd),
        (0x7C5335, False, True, 31, st_qb_oak),
        (0xFEF9C3, False, True, 31, st_qb_pap),
        (0xFACC15, True,  False, 31, st_qb_gld),
    ])

    # --- LM_TRADE_POST: Orin's Gold-Trimmed Trade Post at (10.8, 6.8) ---
    st_tp_dwd = DlStream(INV)
    st_tp_oak = DlStream(INV)
    st_tp_gld = DlStream(INV)
    st_tp_dwd.add_box(0.0, 0.47, 0.0, 2.40, 0.94, 0.82)
    st_tp_gld.add_box(0.0, 0.96, 0.0, 2.48, 0.08, 0.88)
    st_tp_oak.add_box(-1.55, 0.26, 0.15, 0.76, 0.52, 0.52)
    st_tp_gld.add_box(-1.55, 0.34, 0.15, 0.78, 0.09, 0.54)
    add_group("LM_TRADE_POST", [
        (0x4E3422, False, True, 31, st_tp_dwd),
        (0x7C5335, False, True, 31, st_tp_oak),
        (0xF5C842, False, True, 31, st_tp_gld),
    ])

    # --- LM_WATERFALL_CLIFF: East Crystal Waterfall Cliff at (12.55, 1.5) ---
    st_wf_rk = DlStream(INV)
    st_wf_cr = DlStream(INV)
    st_wf_st = DlStream(INV)
    for bx, by, bz, sx, sy, sz in (
        ( 0.25, 0.65, -0.95, 1.10, 1.45, 1.10),
        ( 0.35, 0.85,  0.00, 1.15, 1.85, 1.20),
        ( 0.25, 0.62,  0.95, 1.05, 1.40, 1.10),
        (-0.20, 0.28, -0.68, 0.78, 0.72, 0.78),
        (-0.20, 0.26,  0.68, 0.76, 0.68, 0.78),
    ):
        st_wf_rk.add_octa(bx, by, bz, sx * 0.55, sy * 0.55, sz * 0.55)
    for cx_, cy_, cz_ in ((-0.12, 1.35, -0.78), (-0.08, 1.40, 0.78), (0.18, 1.82, -0.45)):
        st_wf_cr.add_octa(cx_, cy_, cz_, 0.20, 0.55, 0.20)
    st_wf_st.add_box(-0.22, 0.68, 0.0, 0.20, 1.72, 0.82, rot_z=0.22)
    add_group("LM_WATERFALL_CLIFF", [
        (0x55506D, False, True, 31, st_wf_rk),
        (0x38BDF8, True,  False, 31, st_wf_cr),
        (0x7DD3FC, True,  False, 22, st_wf_st),
    ])

    # --- LM_FOG_GATE_RIFT / AURORA / BLOSSOM (Twin rune pillars + mist curtain) ---
    def make_fog_gate(tag, pil_hex, cap_hex, mist_hex):
        sp = DlStream(INV)
        sc = DlStream(INV)
        sm = DlStream(INV)
        for px_ in (-1.35, 1.35):
            sp.add_box(px_, 0.78, 0.0, 0.46, 1.56, 0.46)
            sc.add_octa(px_, 1.82, 0.0, 0.22, 0.28, 0.22)
        sm.add_box(0.0, 1.22, 0.0, 2.75, 2.35, 0.14)
        add_group(tag, [
            (pil_hex, False, True, 31, sp),
            (cap_hex, True,  False, 31, sc),
            (mist_hex, True, False, 14, sm),
        ])

    make_fog_gate("LM_GATE_RIFT",    0x261E3A, 0xC084FC, 0xA855F7)
    make_fog_gate("LM_GATE_AURORA",  0x4B4662, 0x5EEAD4, 0x2DD4BF)
    make_fog_gate("LM_GATE_BLOSSOM", 0x7B7594, 0xF9A8D4, 0xF9A8D4)

    # --- LM_TREE_PINE & LM_TREE_BLOSSOM (exact web twilight pine & blossom trees) ---
    st_pt = DlStream(INV)
    st_pf = DlStream(INV)
    st_pt.add_cyl(0, 0.70, 0, 0.16, 0.26, 1.40, segs=6, cap_top=False)
    st_pf.add_cone(0, 1.85, 0, 1.08, 1.75, segs=7)
    st_pf.add_cone(0, 2.75, 0, 0.78, 1.45, segs=7)
    add_group("LM_TREE_PINE", [
        (0x4E3528, False, True, 31, st_pt),
        (0x1B4D3E, False, True, 31, st_pf),
    ])

    st_bt = DlStream(INV)
    st_bf = DlStream(INV)
    st_bt.add_cyl(0, 0.70, 0, 0.16, 0.26, 1.40, segs=6, cap_top=False)
    st_bf.add_octa(0.0, 2.08, 0.0, 1.05, 0.95, 1.05)
    st_bf.add_octa(0.52, 1.84, 0.28, 0.72, 0.68, 0.72)
    add_group("LM_TREE_BLOSSOM", [
        (0x4E3528, False, True, 31, st_bt),
        (0xD980B9, False, True, 31, st_bf),
    ])

    # --- LM_LAMP: Warm Wrought-Iron Lamppost ---
    st_lp_p = DlStream(INV)
    st_lp_b = DlStream(INV)
    st_lp_p.add_cyl(0, 1.18, 0, 0.06, 0.09, 2.35, segs=5, cap_top=False)
    st_lp_p.add_cone(0, 2.52, 0, 0.24, 0.20, segs=6)
    st_lp_b.add_octa(0, 2.32, 0, 0.19, 0.19, 0.19)
    add_group("LM_LAMP", [
        (0x262634, False, True, 31, st_lp_p),
        (0xFFDF8E, True,  False, 31, st_lp_b),
    ])

    # --- LM_LILY_PAD & LM_SHORE_ROCK & LM_SHORE_MOSS ---
    st_lily = DlStream(INV)
    st_lot  = DlStream(INV)
    st_lily.add_cyl(0, 0.01, 0, 0.30, 0.30, 0.03, segs=8, cap_top=True)
    st_lot.add_octa(0, 0.08, 0, 0.11, 0.08, 0.11)
    add_group("LM_LILY_LOTUS", [
        (0x22C55E, False, False, 31, st_lily),
        (0xF472B6, True,  False, 31, st_lot),
    ])

    st_rk = DlStream(INV)
    st_rk.add_octa(0, 0.06, 0, 0.34, 0.18, 0.28)
    add_group("LM_SHORE_ROCK", [(0x55506D, False, True, 31, st_rk)])

    # --- LM_PIER_LAMP: Warm lantern post + pilings for the angled NW Pier ---
    st_pl_w = DlStream(INV)
    st_pl_g = DlStream(INV)
    # 6 pilings in pier-local coordinates
    for px_, pz_ in ((-1.48, -0.82), (-1.48, 0.82), (-0.15, -0.82), (-0.15, 0.82), (1.18, -0.82), (1.18, 0.82)):
        st_pl_w.add_cyl(px_, -0.14, pz_, 0.10, 0.11, 0.82, segs=5, cap_top=False)
    st_pl_w.add_cyl(-1.48, 1.05, -0.82, 0.06, 0.07, 1.95, segs=5, cap_top=False)
    st_pl_w.add_box(-1.36, 1.98, -0.82, 0.32, 0.06, 0.06)
    st_pl_g.add_octa(-1.24, 1.84, -0.82, 0.16, 0.16, 0.16)
    add_group("LM_PIER_DETAILS", [
        (0x4E3422, False, True, 31, st_pl_w),
        (0xFFDF8E, True,  False, 31, st_pl_g),
    ])

    # --- AURORA LAKE LANDMARKS ---
    # LM_ARCTIC_PINE: Frosted pine with snow cap
    st_ap_tr = DlStream(INV)
    st_ap_fl = DlStream(INV)
    st_ap_sn = DlStream(INV)
    st_ap_tr.add_cyl(0, 0.68, 0, 0.15, 0.24, 1.35, segs=6, cap_top=False)
    st_ap_fl.add_cone(0, 1.85, 0, 1.05, 1.75, segs=7)
    st_ap_fl.add_cone(0, 2.75, 0, 0.76, 1.45, segs=7)
    st_ap_sn.add_cone(0, 3.24, 0, 0.44, 0.70, segs=7)
    add_group("LM_ARCTIC_PINE", [
        (0x3B2D26, False, True, 31, st_ap_tr),
        (0x134E4A, False, True, 31, st_ap_fl),
        (0xDBEAFE, False, True, 31, st_ap_sn),
    ])

    # LM_AURORA_CRYSTAL_TEAL & VIOLET: Glowing shoreline crystal spires
    st_ct = DlStream(INV)
    st_ct.add_octa(0, 0.85, 0, 0.34, 1.05, 0.34)
    add_group("LM_AURORA_CRYSTAL_TEAL", [(0x2DD4BF, True, False, 31, st_ct)])

    st_cv = DlStream(INV)
    st_cv.add_octa(0, 0.85, 0, 0.34, 1.05, 0.34)
    add_group("LM_AURORA_CRYSTAL_VIOLET", [(0xC084FC, True, False, 31, st_cv)])

    # LM_MOCHI_STALL: Mochi's Lakeside Timber Table + Ice Crate + Warm Lantern
    st_ms_oak = DlStream(INV)
    st_ms_dwd = DlStream(INV)
    st_ms_ice = DlStream(INV)
    st_ms_lnt = DlStream(INV)
    st_ms_oak.add_box(0.0, 0.76, 0.0, 2.05, 0.10, 0.92)
    st_ms_dwd.add_box(0.0, 0.60, 0.0, 1.88, 0.24, 0.78)
    for lx, lz in ((-0.86, -0.34), (0.86, -0.34), (-0.86, 0.34), (0.86, 0.34)):
        st_ms_dwd.add_box(lx, 0.37, lz, 0.11, 0.74, 0.11)
    st_ms_oak.add_box(-0.56, 0.96, 0.04, 0.56, 0.32, 0.44)
    st_ms_ice.add_box(-0.56, 1.14, 0.04, 0.48, 0.05, 0.36)
    st_ms_lnt.add_octa(0.68, 0.94, 0.10, 0.14, 0.14, 0.14)
    add_group("LM_MOCHI_STALL", [
        (0x6F4E37, False, True, 31, st_ms_oak),
        (0x3E2A1E, False, True, 31, st_ms_dwd),
        (0xBAE6FD, True,  False, 31, st_ms_ice),
        (0xFDE68A, True,  False, 31, st_ms_lnt),
    ])

    # LM_AURORA_DOCK_DETAILS: 6 pilings + glowing teal aurora lantern at dock tip (relative to dock center 3.55, 0)
    st_ad_w = DlStream(INV)
    st_ad_g = DlStream(INV)
    for px_, pz_ in ((-1.83, -0.92), (-1.83, 0.92), (0.0, -0.92), (0.0, 0.92), (1.80, -0.92), (1.80, 0.92)):
        st_ad_w.add_cyl(px_, -0.14, pz_, 0.10, 0.11, 0.82, segs=5, cap_top=False)
    st_ad_w.add_cyl(-1.83, 1.05, -0.92, 0.06, 0.07, 1.95, segs=5, cap_top=False)
    st_ad_g.add_octa(-1.83, 2.08, -0.92, 0.18, 0.18, 0.18)
    add_group("LM_AURORA_DOCK_DETAILS", [
        (0x3E2A1E, False, True, 31, st_ad_w),
        (0x99F6E4, True,  False, 31, st_ad_g),
    ])

    # LM_GATE_RETURN_PLAZA: East Return Fog Gate at Aurora Lake (11.35, 0)
    make_fog_gate("LM_GATE_RETURN_PLAZA", 0x475569, 0xFDE68A, 0x5EEAD4)

    # --- CRYSTAL CAVE LANDMARKS ---
    # Multi-shard glowing crystal clusters (basalt plinth + central hero spire + 3 angled satellite shards)
    def make_cave_crystal_cluster(tag, base_hex, glow_hex):
        sr = DlStream(INV)
        sc = DlStream(INV)
        sg = DlStream(INV)
        sr.add_octa(0.0, 0.22, 0.0, 0.92, 0.42, 0.86)
        sc.add_cone(0.0, 1.32, 0.0, 0.42, 2.55, segs=6)
        sg.add_octa(0.0, 2.38, 0.0, 0.24, 0.50, 0.24)
        for i in range(3):
            a = (i / 3.0) * math.tau + 0.35
            ox, oz = math.cos(a) * 0.48, math.sin(a) * 0.48
            sc.add_cone(ox, 0.78, oz, 0.26, 1.55, segs=6)
        add_group(tag, [
            (0x1C1730, False, True, 31, sr),
            (base_hex, True,  False, 31, sc),
            (glow_hex, True,  False, 31, sg),
        ])

    make_cave_crystal_cluster("LM_CAVE_CRYSTAL_AMETHYST", 0x9333EA, 0xC084FC)
    make_cave_crystal_cluster("LM_CAVE_CRYSTAL_CYAN",     0x06B6D4, 0x67E8F9)
    make_cave_crystal_cluster("LM_CAVE_CRYSTAL_SAPPHIRE", 0x2563EB, 0x93C5FD)
    make_cave_crystal_cluster("LM_CAVE_CRYSTAL_MAGENTA",  0xDB2777, 0xF9A8D4)
    make_cave_crystal_cluster("LM_CAVE_CRYSTAL_AMBER",    0xF59E0B, 0xFDE68A)

    # LM_CAVE_BOULDER: Jagged dark obsidian cavern cliff boulder
    st_cb1 = DlStream(INV)
    st_cb2 = DlStream(INV)
    st_cb1.add_octa(0.0, 1.10, 0.0, 1.55, 1.85, 1.45)
    st_cb2.add_octa(0.65, 0.65, 0.35, 1.05, 1.15, 0.95)
    add_group("LM_CAVE_BOULDER", [
        (0x1C1730, False, True, 31, st_cb1),
        (0x120E22, False, True, 31, st_cb2),
    ])

    # LM_IRON_VEIN_READY & LM_IRON_VEIN_DEPLETED (matching crystal_cave.js createIronOreVeinMesh!)
    def build_vein_base():
        sb = DlStream(INV)
        sd = DlStream(INV)
        so = DlStream(INV)
        sb.add_octa( 0.00, 0.78, -0.26, 1.25, 1.12, 0.84)  # Rear craggy ridge
        sb.add_octa( 0.06, 0.42,  0.22, 1.06, 0.62, 0.82)  # Broad front shoulder
        sd.add_octa(-0.84, 0.42, -0.05, 0.60, 0.55, 0.58)  # Left crag
        sd.add_octa( 0.86, 0.38,  0.04, 0.60, 0.48, 0.52)  # Right crag
        so.add_box(-0.34, 0.74,  0.14, 0.64, 0.20, 0.38, rot_z=-0.26)
        so.add_box( 0.40, 0.68,  0.18, 0.56, 0.18, 0.36, rot_z=0.28)
        return sb, sd, so

    sb_r, sd_r, so_r = build_vein_base()
    st_iron = DlStream(INV)
    st_irhi = DlStream(INV)
    st_spark = DlStream(INV)
    # Jagged diagonal iron ore vein slabs across front rock face
    st_iron.add_box(-0.30, 0.64, 0.64, 0.84, 0.16, 0.22, rot_z=0.52)
    st_iron.add_box( 0.32, 0.56, 0.60, 0.76, 0.15, 0.22, rot_z=-0.46)
    st_irhi.add_box( 0.02, 0.98, 0.34, 0.88, 0.16, 0.24, rot_z=0.22)
    # Protruding faceted metallic iron nuggets
    for nx, ny, nz, r, hi in (
        ( 0.04, 1.34, 0.12, 0.28, True),
        (-0.36, 1.18, 0.18, 0.22, False),
        ( 0.42, 1.15, 0.08, 0.23, True),
        (-0.52, 0.72, 0.46, 0.24, False),
        ( 0.06, 0.76, 0.66, 0.26, True),
        ( 0.56, 0.64, 0.44, 0.21, False),
    ):
        (st_irhi if hi else st_iron).add_octa(nx, ny, nz, r * 1.15, r * 0.92, r * 0.88)
    # Bright hovering golden sparkle star above ready vein
    st_spark.add_octa(0.06, 1.88, 0.22, 0.22, 0.28, 0.22)
    add_group("LM_IRON_VEIN_READY", [
        (0x2B2742, False, True, 31, sb_r),
        (0x1B182C, False, True, 31, sd_r),
        (0x6B4432, False, True, 31, so_r),
        (0xCBD5E1, True,  False, 31, st_iron),
        (0xF8FAFC, True,  False, 31, st_irhi),
        (0xFEF08A, True,  False, 31, st_spark),
    ])

    sb_d, sd_d, so_d = build_vein_base()
    st_scar = DlStream(INV)
    st_scar.add_box(-0.28, 0.62, 0.60, 0.64, 0.10, 0.14, rot_z=0.52)
    st_scar.add_box( 0.30, 0.54, 0.56, 0.58, 0.09, 0.14, rot_z=-0.46)
    st_scar.add_box( 0.02, 0.96, 0.30, 0.70, 0.09, 0.15, rot_z=0.22)
    add_group("LM_IRON_VEIN_DEPLETED", [
        (0x26233A, False, True, 31, sb_d),
        (0x191728, False, True, 31, sd_d),
        (0x523629, False, True, 31, so_d),
        (0x3B4454, False, True, 31, st_scar),
    ])

    # LM_CAVE_WEST_GATE: West Cave Entrance mounted on Aurora Lake's left shore (-10.15, 0)
    st_wg_rk = DlStream(INV)
    st_wg_cr = DlStream(INV)
    st_wg_rg = DlStream(INV)
    st_wg_ms = DlStream(INV)
    for fz in (-1.45, 1.45):
        st_wg_rk.add_octa(0.30, 0.95, fz, 0.58, 1.35, 0.58)
        st_wg_cr.add_cone(0.32, 2.25, fz, 0.24, 1.05, segs=6)
    st_wg_rk.add_box(0.30, 2.55, 0.0, 0.46, 0.42, 3.35)
    st_wg_rg.add_torus(0.22, 1.38, 0.0, 1.32, 0.11, maj_segs=14, min_segs=5, plane="xy", rot_y=math.pi * 0.5)
    st_wg_ms.add_box(0.12, 1.28, 0.0, 0.16, 2.40, 2.75)
    add_group("LM_CAVE_WEST_GATE", [
        (0x1B162E, False, True, 31, st_wg_rk),
        (0xA855F7, True,  False, 31, st_wg_cr),
        (0xC084FC, True,  False, 31, st_wg_rg),
        (0x7E22CE, True,  False, 14, st_wg_ms),
    ])

    # LM_CAVE_RETURN_GATE: East Return Fog Portal at Crystal Cave (35.4, -20.0)
    st_rg_rk = DlStream(INV)
    st_rg_cr = DlStream(INV)
    st_rg_ms = DlStream(INV)
    for fz in (-2.0, 2.0):
        st_rg_rk.add_octa(0.20, 1.45, fz, 0.80, 2.10, 0.80)
        st_rg_cr.add_octa(0.10, 3.35, fz, 0.26, 0.55, 0.26)
    st_rg_ms.add_box(0.08, 1.45, 0.0, 0.16, 2.90, 3.80)
    add_group("LM_CAVE_RETURN_GATE", [
        (0x1C1730, False, True, 31, st_rg_rk),
        (0x2DD4BF, True,  False, 31, st_rg_cr),
        (0x5EEAD4, True,  False, 15, st_rg_ms),
    ])

    # LM_CAVE_BOSS_ARCH: Far West Obsidian Boss Sanctum Arch at (-35.5, 20.0, rotY=+PI/2)
    st_ba_ob = DlStream(INV)
    st_ba_vd = DlStream(INV)
    st_ba_rn = DlStream(INV)
    st_ba_ob.add_box(-2.45, 2.70, 0.0, 1.15, 5.40, 1.50)
    st_ba_ob.add_box( 2.45, 2.70, 0.0, 1.15, 5.40, 1.50)
    st_ba_ob.add_box( 0.00, 5.40, 0.0, 6.00, 1.10, 1.55)
    st_ba_ob.add_box( 0.00, 0.12, 0.55, 5.60, 0.24, 1.90)
    st_ba_vd.add_box( 0.00, 2.65, -0.35, 3.85, 4.95, 0.20)
    st_ba_rn.add_box(-2.45, 2.50, 0.78, 0.16, 3.60, 0.08)
    st_ba_rn.add_box( 2.45, 2.50, 0.78, 0.16, 3.60, 0.08)
    st_ba_rn.add_octa(0.00, 5.65, 0.65, 0.34, 0.62, 0.34)
    add_group("LM_CAVE_BOSS_ARCH", [
        (0x120E22, False, True, 31, st_ba_ob),
        (0x020105, True,  False, 31, st_ba_vd),
        (0xE879F9, True,  False, 31, st_ba_rn),
    ])

    # LM_CAVE_DOCK_DETAILS: Pilings + warm crystal lantern at Crystal Lake Dock (center 24.0, 10.0)
    st_cd_w = DlStream(INV)
    st_cd_g = DlStream(INV)
    for px_, pz_ in ((-2.02, -0.94), (-2.02, 0.94), (0.0, -0.94), (0.0, 0.94), (2.00, -0.94), (2.00, 0.94)):
        st_cd_w.add_cyl(px_, -0.18, pz_, 0.10, 0.11, 0.88, segs=5, cap_top=False)
    st_cd_w.add_cyl(-2.02, 1.05, -0.94, 0.06, 0.07, 2.00, segs=5, cap_top=False)
    st_cd_g.add_octa(-2.02, 2.15, -0.94, 0.20, 0.22, 0.20)
    add_group("LM_CAVE_DOCK_DETAILS", [
        (0x3B2A22, False, True, 31, st_cd_w),
        (0xFDE68A, True,  False, 31, st_cd_g),
    ])

    # LM_VAEL_STALL: Vael's stone & dark-wood lakeside apothecary stall at (28.05, 7.15)
    st_vs_st = DlStream(INV)
    st_vs_wd = DlStream(INV)
    st_vs_pt = DlStream(INV)
    st_vs_st.add_box(0.0, 0.39, 0.0, 1.75, 0.78, 0.80)
    st_vs_wd.add_box(0.0, 0.82, 0.0, 1.92, 0.09, 0.92)
    for vx in (-0.48, -0.18, 0.12):
        st_vs_pt.add_octa(vx, 0.98, 0.05, 0.11, 0.14, 0.11)
    st_vs_pt.add_octa(0.54, 1.06, 0.04, 0.15, 0.22, 0.15)
    add_group("LM_VAEL_STALL", [
        (0x3B3654, False, True, 31, st_vs_st),
        (0x3E2A1E, False, True, 31, st_vs_wd),
        (0xF43F5E, True,  False, 31, st_vs_pt),
    ])

    # --- BLOSSOM MEADOW LANDMARKS ---
    # LM_FLORA_STALL: Oak counter + dark-wood top + 3 glowing bait jars at (6.2, -5.0, rotY=-0.68)
    st_fs_oak = DlStream(INV)
    st_fs_dwd = DlStream(INV)
    st_fs_j1  = DlStream(INV)
    st_fs_j2  = DlStream(INV)
    st_fs_j3  = DlStream(INV)
    st_fs_oak.add_box(0.0, 0.44, 0.0, 2.30, 0.88, 0.84)
    st_fs_dwd.add_box(0.0, 0.90, 0.0, 2.45, 0.09, 0.96)
    st_fs_j1.add_cyl(-0.65, 1.07, 0.05, 0.12, 0.13, 0.24, segs=8, cap_top=True)
    st_fs_j2.add_cyl( 0.00, 1.07, 0.05, 0.12, 0.13, 0.24, segs=8, cap_top=True)
    st_fs_j3.add_cyl( 0.65, 1.07, 0.05, 0.12, 0.13, 0.24, segs=8, cap_top=True)
    add_group("LM_FLORA_STALL", [
        (0x8B5E3C, False, True, 31, st_fs_oak),
        (0x523622, False, True, 31, st_fs_dwd),
        (0x38BDF8, True,  False, 31, st_fs_j1),
        (0xF59E0B, True,  False, 31, st_fs_j2),
        (0xFACC15, True,  False, 31, st_fs_j3),
    ])

    # LM_MEADOW_FLOWER_A / B: 5-stem colorful wildflower clusters (radius 0.48m)
    def make_meadow_flower_cluster(tag, colors_3, phase):
        st_stem = DlStream(INV)
        st_cols = [DlStream(INV), DlStream(INV), DlStream(INV)]
        for k in range(5):
            ox = math.cos(k * 1.3 + phase) * 0.48
            oz = math.sin(k * 1.3 + phase) * 0.48
            st_stem.add_cyl(ox, 0.21, oz, 0.028, 0.032, 0.42, segs=5, cap_top=False)
            st_cols[k % 3].add_octa(ox, 0.44, oz, 0.16, 0.09, 0.16)
        add_group(tag, [
            (0x15803D, False, True, 31, st_stem),
            (colors_3[0], False, True, 31, st_cols[0]),
            (colors_3[1], False, True, 31, st_cols[1]),
            (colors_3[2], False, True, 31, st_cols[2]),
        ])

    make_meadow_flower_cluster("LM_MEADOW_FLOWER_A", (0xFF6B9D, 0xFACC15, 0xC084FC), 0.0)
    make_meadow_flower_cluster("LM_MEADOW_FLOWER_B", (0x38BDF8, 0xFB923C, 0xF43F5E), 0.7)

    # LM_GATE_RETURN_MEADOW (North Return Fog Gate at 0, -8.35) & LM_GATE_MAPLEWOOD_SOUTH (South Gate at 0, 8.35)
    make_fog_gate("LM_GATE_RETURN_MEADOW",   0xD6CFC2, 0xFDE68A, 0xFBCFE8)
    make_fog_gate("LM_GATE_MAPLEWOOD_SOUTH", 0x5C3D2E, 0xFB923C, 0xF59E0B)

    return parts, groups, dl_blob


# -----------------------------------------------------------------------------
# 4. Precomputed 24-segment Organic Round Lake Contours (exact LOBBY_LAKE_DEFS!)
# -----------------------------------------------------------------------------
def build_lake_contours(segs=24):
    contours = []
    for lk in LAKES:
        pts = []
        for i in range(segs):
            a = (i / segs) * math.tau
            m = lk["mod"](a)
            x = lk["cx"] + math.cos(a) * (lk["rx"] * m)
            z = lk["cz"] + math.sin(a) * (lk["rz"] * m)
            pts.append((x, z))
        contours.append((lk["cx"], lk["cz"], pts))
    return contours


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


def main():
    ground_tex, ground_pal = gen_plaza_ground_texture()
    aurora_tex, aurora_pal = gen_aurora_ground_texture()
    cave_tex, cave_pal = gen_cave_ground_texture()
    meadow_tex, meadow_pal = gen_meadow_ground_texture()
    lagoon_tex, lagoon_pal = gen_water_texture([
        0x035482, 0x0369A1, 0x0284C7, 0x0EA5E9,
        0x38BDF8, 0x7DD3FC, 0xBAE6FD, 0xE0F7FF,
    ])
    cove_tex, cove_pal = gen_water_texture([
        0x172554, 0x1E3A8A, 0x1D4ED8, 0x2563EB,
        0x3B82F6, 0x38BDF8, 0x7DD3FC, 0xBAE6FD,
    ])
    aurora_water_tex, aurora_water_pal = gen_water_texture([
        0x0B4F4A, 0x0F766E, 0x0D9488, 0x14B8A6,
        0x2DD4BF, 0x5EEAD4, 0x99F6E4, 0xCCFBF1,
    ])
    pier_tex, pier_pal = gen_pier_wood_texture()

    # Note: All 4 ground textures share the single 64 KB VRAM_D ground slot (swapped on zone transition),
    # keeping total live VRAM_D at 76,800 B / 131,072 B!
    terrain = [
        ("TEX_PLAZA_GROUND",  256, 256, 4, 1, ground_tex,       ground_pal),       # GL_RGB256, c0=1
        ("TEX_AURORA_GROUND", 256, 256, 4, 1, aurora_tex,       aurora_pal),       # GL_RGB256, c0=1
        ("TEX_CAVE_GROUND",   256, 256, 4, 1, cave_tex,         cave_pal),         # GL_RGB256, c0=1
        ("TEX_MEADOW_GROUND", 256, 256, 4, 1, meadow_tex,       meadow_pal),       # GL_RGB256, c0=1
        ("TEX_WATER_LAGOON",   32,  32, 3, 0, lagoon_tex,       lagoon_pal),       # GL_RGB16
        ("TEX_WATER_COVE",     32,  32, 3, 0, cove_tex,         cove_pal),         # GL_RGB16
        ("TEX_WATER_AURORA",   32,  32, 3, 0, aurora_water_tex, aurora_water_pal), # GL_RGB16
        ("TEX_PIER_WOOD",      32,  32, 3, 0, pier_tex,         pier_pal),         # GL_RGB16
    ]

    ter_tex_blob = bytearray()
    ter_pal_blob = []
    ter_meta = []
    for tag, w, h, fmt, c0, raw, pal in terrain:
        toff = len(ter_tex_blob)
        ter_tex_blob.extend(raw)
        poff = len(ter_pal_blob)
        ter_pal_blob.extend(pal)
        ter_meta.append((tag, toff, len(raw), poff, len(pal), w, h, fmt, c0))

    parts, groups, dl_blob = build_landmarks()
    contours = build_lake_contours(24)

    enum_lines = "\n".join(f"    {g['tag']} = {i}," for i, g in enumerate(groups))

    hpp = f"""#ifndef HCHAT_PLAZA_DATA_HPP
#define HCHAT_PLAZA_DATA_HPP

#include <nds.h>

enum PlazaTerrainTexId {{
    TEX_PLAZA_GROUND  = 0,
    TEX_AURORA_GROUND = 1,
    TEX_CAVE_GROUND   = 2,
    TEX_MEADOW_GROUND = 3,
    TEX_WATER_LAGOON  = 4,
    TEX_WATER_COVE    = 5,
    TEX_WATER_AURORA  = 6,
    TEX_PIER_WOOD     = 7,
    TEX_TERRAIN_COUNT = 8
}};

enum PlazaLandmarkId {{
{enum_lines}
    LM_COUNT = {len(groups)}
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

struct PlazaPartDraw {{
    u32 dlOffset;
    u16 dlWords;
    u16 rgb15;
    u8  unlit;
    u8  cullBack;
    u8  alpha;
    u8  pad;
}};

struct PlazaLandmarkDef {{
    u16 firstPart;
    u16 partCount;
}};

static const int PLAZA_LAKE_SEGS = 24;

struct PlazaLakeContour {{
    float cx, cz;
    float px[PLAZA_LAKE_SEGS];
    float pz[PLAZA_LAKE_SEGS];
}};

extern const u8               PLAZA_TER_TEX_BLOB[{len(ter_tex_blob)}];
extern const u16              PLAZA_TER_PAL_BLOB[{len(ter_pal_blob)}];
extern const PlazaTerrainDef  PLAZA_TERRAINS[TEX_TERRAIN_COUNT];

extern const u32              PLAZA_LM_DL_BLOB[{len(dl_blob)}];
extern const PlazaPartDraw    PLAZA_LM_PARTS[{len(parts)}];
extern const PlazaLandmarkDef PLAZA_LANDMARKS[LM_COUNT];

extern const PlazaLakeContour PLAZA_LAKE_CONTOURS[4];

#endif
"""

    lake_entries = []
    for cx, cz, pts in contours:
        xs = ", ".join(f"{p[0]:.3f}f" for p in pts)
        zs = ", ".join(f"{p[1]:.3f}f" for p in pts)
        lake_entries.append(f"    {{ {cx:.3f}f, {cz:.3f}f, {{ {xs} }}, {{ {zs} }} }},")

    cpp = [
        '#include "plaza_data.hpp"\n',
        f"const u8 PLAZA_TER_TEX_BLOB[{len(ter_tex_blob)}] = {{\n{fmt_bytes(ter_tex_blob)}\n}};\n",
        f"const u16 PLAZA_TER_PAL_BLOB[{len(ter_pal_blob)}] = {{\n{fmt_u16(ter_pal_blob)}\n}};\n",
        "const PlazaTerrainDef PLAZA_TERRAINS[TEX_TERRAIN_COUNT] = {\n" + "\n".join(
            f"    {{ {toff}u, {tsz}u, {poff}u, {pcnt}, {w}, {h}, {fmt}, {c0} }}, // {tag}"
            for (tag, toff, tsz, poff, pcnt, w, h, fmt, c0) in ter_meta
        ) + "\n};\n",
        f"const u32 PLAZA_LM_DL_BLOB[{len(dl_blob)}] = {{\n{fmt_u32(dl_blob)}\n}};\n",
        "const PlazaPartDraw PLAZA_LM_PARTS[] = {\n" + "\n".join(
            f"    {{ {p['dl_offset']}u, {p['dl_words']}u, 0x{p['rgb15']:04x}u, {p['unlit']}, {p['cull_back']}, {p['alpha']}, 0 }},"
            for p in parts
        ) + "\n};\n",
        "const PlazaLandmarkDef PLAZA_LANDMARKS[LM_COUNT] = {\n" + "\n".join(
            f"    {{ {g['first']}, {g['count']} }}, // {g['tag']}"
            for g in groups
        ) + "\n};\n",
        "const PlazaLakeContour PLAZA_LAKE_CONTOURS[4] = {\n" + "\n".join(lake_entries) + "\n};\n",
    ]

    with open(OUT_HPP, "w") as f:
        f.write(hpp)
    with open(OUT_CPP, "w") as f:
        f.write("\n".join(cpp))

    # Save Blossom Meadow ground texture preview
    preview_path = "/Users/matei/.gemini/antigravity/brain/07385dd0-8598-45c3-89cf-9dc6e13765d0/scratch/meadow_ground_preview.png"
    os.makedirs(os.path.dirname(preview_path), exist_ok=True)
    prev = Image.new("RGBA", (256, 256), (155, 214, 240, 255))
    ppx = prev.load()
    for y in range(256):
        for x in range(256):
            idx = meadow_tex[y * 256 + x]
            if idx != 0:
                c = meadow_pal[idx]
                ppx[x, y] = (((c & 31) * 255) // 31, (((c >> 5) & 31) * 255) // 31, (((c >> 10) & 31) * 255) // 31, 255)
    prev.save(preview_path)

    live_vram = 65536 + 512 * 4 + 9216  # 1 active ground + 4 small 32x32 textures + 18 avatar faces
    print(f"Generated Plaza + Aurora Lake + Crystal Cave + Blossom Meadow data:")
    print(f"  ROM terrain blob: {len(ter_tex_blob)} B, Live VRAM_D usage: {live_vram} B / 131072 B")
    print(f"  Landmarks: {len(groups)}, parts: {len(parts)}, DL words: {len(dl_blob)} ({len(dl_blob)*4} B)")
    print(f"  Blossom Meadow preview saved: {preview_path}")
    assert live_vram < 120000, "Live VRAM_D budget exceeded!"


if __name__ == "__main__":
    main()

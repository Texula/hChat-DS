#!/usr/bin/env python3
"""Generate miniature 3D hreniuc.net avatar meshes as Nintendo DS GFX_FIFO
display lists in source/avatar_data.{hpp,cpp}.

Includes:
- Base pawn teardrop body, chibi head (with front face UV map), floating hand,
  floor accent ring, and translucent drop shadow.
- All 16 sculpted haircuts from public/chat/world.js
- All 11 hats, 7 glasses, 3 beards, and 5 earrings
"""

import math
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_HPP = os.path.join(ROOT, "source", "avatar_data.hpp")
OUT_CPP = os.path.join(ROOT, "source", "avatar_data.cpp")


def rgb24_to_rgb15(rgb):
    r = (rgb >> 16) & 0xFF
    g = (rgb >> 8) & 0xFF
    b = rgb & 0xFF
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


# -----------------------------------------------------------------------------
# Vector helpers
# -----------------------------------------------------------------------------
def vadd(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def vsub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def vscale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def vdot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def vcross(a, b):
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def vlen(a):
    return math.sqrt(vdot(a, a))


def vnorm(a):
    l = vlen(a)
    if l < 1e-8:
        return (0.0, 1.0, 0.0)
    return (a[0] / l, a[1] / l, a[2] / l)


def rot_x(p, ang):
    c, s = math.cos(ang), math.sin(ang)
    return (p[0], p[1] * c - p[2] * s, p[1] * s + p[2] * c)


def rot_y(p, ang):
    c, s = math.cos(ang), math.sin(ang)
    return (p[0] * c + p[2] * s, p[1], -p[0] * s + p[2] * c)


def rot_z(p, ang):
    c, s = math.cos(ang), math.sin(ang)
    return (p[0] * c - p[1] * s, p[0] * s + p[1] * c, p[2])


def xform(p, pos=(0, 0, 0), rx=0.0, ry=0.0, rz=0.0, sc=(1, 1, 1)):
    q = (p[0] * sc[0], p[1] * sc[1], p[2] * sc[2])
    if rz:
        q = rot_z(q, rz)
    if rx:
        q = rot_x(q, rx)
    if ry:
        q = rot_y(q, ry)
    return vadd(q, pos)


# -----------------------------------------------------------------------------
# DS GFX_FIFO display list packer
# -----------------------------------------------------------------------------
def pack_v16_pair(v):
    x = int(round(v[0] * 4096.0))
    y = int(round(v[1] * 4096.0))
    z = int(round(v[2] * 4096.0))
    assert -32768 <= x <= 32767 and -32768 <= y <= 32767 and -32768 <= z <= 32767, (
        f"v16 overflow for vertex {v} -> ({x}, {y}, {z})"
    )
    return ((x & 0xFFFF) | ((y & 0xFFFF) << 16), z & 0xFFFF)


def pack_nrm(n):
    nn = vnorm(n)
    nx = max(-500, min(500, int(round(nn[0] * 500.0))))
    ny = max(-500, min(500, int(round(nn[1] * 500.0))))
    nz = max(-500, min(500, int(round(nn[2] * 500.0))))
    return (nx & 0x3FF) | ((ny & 0x3FF) << 10) | ((nz & 0x3FF) << 20)


def pack_uv(uv):
    s = int(round(uv[0] * 16.0))
    t = int(round(uv[1] * 16.0))
    return (s & 0xFFFF) | ((t & 0xFFFF) << 16)


class FifoBuilder:
    def __init__(self, textured=False):
        self.textured = textured
        self.tris = []   # list of [(p, n, uv), ...] len 3
        self.quads = []  # list of [(p, n, uv), ...] len 4

    def _orient(self, verts):
        p0, p1, p2 = verts[0][0], verts[1][0], verts[2][0]
        fn = vcross(vsub(p1, p0), vsub(p2, p0))
        if vlen(fn) < 1e-8 and len(verts) == 4:
            fn = vcross(vsub(verts[2][0], p0), vsub(verts[3][0], p0))
        avg_n = (0.0, 0.0, 0.0)
        for _, n, _ in verts:
            avg_n = vadd(avg_n, n)
        if vdot(fn, avg_n) < 0.0:
            return [verts[0]] + list(reversed(verts[1:]))
        return verts

    def tri(self, p0, n0, p1, n1, p2, n2, uv0=(1.5, 1.5), uv1=(1.5, 1.5), uv2=(1.5, 1.5)):
        # Skip degenerate triangles
        if vlen(vcross(vsub(p1, p0), vsub(p2, p0))) < 1e-7:
            return
        self.tris.append(self._orient([(p0, vnorm(n0), uv0), (p1, vnorm(n1), uv1), (p2, vnorm(n2), uv2)]))

    def quad(self, p0, n0, p1, n1, p2, n2, p3, n3,
             uv0=(1.5, 1.5), uv1=(1.5, 1.5), uv2=(1.5, 1.5), uv3=(1.5, 1.5)):
        c1 = vlen(vcross(vsub(p1, p0), vsub(p2, p0)))
        c2 = vlen(vcross(vsub(p2, p0), vsub(p3, p0)))
        if c1 < 1e-7 and c2 < 1e-7:
            return
        self.quads.append(self._orient([
            (p0, vnorm(n0), uv0),
            (p1, vnorm(n1), uv1),
            (p2, vnorm(n2), uv2),
            (p3, vnorm(n3), uv3),
        ]))

    def poly_count(self):
        return len(self.tris) + len(self.quads)

    def compile_words(self):
        cmds = []  # list of (opcode, [param_u32, ...])

        def emit_verts(prim_type, polys):
            if not polys:
                return
            cmds.append((0x40, [prim_type]))
            for poly in polys:
                for p, n, uv in poly:
                    cmds.append((0x21, [pack_nrm(n)]))
                    if self.textured:
                        cmds.append((0x22, [pack_uv(uv)]))
                    vx, vz = pack_v16_pair(p)
                    cmds.append((0x23, [vx, vz]))
            cmds.append((0x41, []))

        emit_verts(1, self.quads)  # GL_QUADS
        emit_verts(0, self.tris)   # GL_TRIANGLES

        words = []
        i = 0
        while i < len(cmds):
            chunk = cmds[i : i + 4]
            pack = 0
            params = []
            for j, (op, ps) in enumerate(chunk):
                pack |= (op & 0xFF) << (j * 8)
                params.extend(ps)
            words.append(pack)
            words.extend(params)
            i += 4
        return words


# -----------------------------------------------------------------------------
# Low-poly 3D mesh primitives (matching hreniuc.net head rx=0.4134 ry=0.3744 rz=0.39)
# -----------------------------------------------------------------------------
def add_ellipsoid(fb, center, radii, slices=6, rings=3, rx=0.0, ry=0.0, rz=0.0):
    cx, cy, cz = center
    ax, ay, az = radii
    grid_p = []
    grid_n = []
    for r in range(rings + 1):
        phi = math.pi * r / rings
        sp, cp = math.sin(phi), math.cos(phi)
        row_p = []
        row_n = []
        for s in range(slices):
            th = 2.0 * math.pi * s / slices
            st, ct = math.sin(th), math.cos(th)
            lp = (ax * sp * st, ay * cp, az * sp * ct)
            ln = (sp * st / ax, cp / ay, sp * ct / az)
            wp = xform(lp, (cx, cy, cz), rx, ry, rz)
            wn = xform(ln, (0, 0, 0), rx, ry, rz)
            row_p.append(wp)
            row_n.append(vnorm(wn))
        grid_p.append(row_p)
        grid_n.append(row_n)

    for r in range(rings):
        for s in range(slices):
            s2 = (s + 1) % slices
            p0, n0 = grid_p[r][s], grid_n[r][s]
            p1, n1 = grid_p[r + 1][s], grid_n[r + 1][s]
            p2, n2 = grid_p[r + 1][s2], grid_n[r + 1][s2]
            p3, n3 = grid_p[r][s2], grid_n[r][s2]
            if r == 0:
                fb.tri(p0, n0, p1, n1, p2, n2)
            elif r == rings - 1:
                fb.tri(p0, n0, p1, n1, p3, n3)
            else:
                fb.quad(p0, n0, p1, n1, p2, n2, p3, n3)


def add_box(fb, center, size, rx=0.0, ry=0.0, rz=0.0):
    hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
    corners = [
        (-hx, -hy,  hz), ( hx, -hy,  hz), ( hx,  hy,  hz), (-hx,  hy,  hz),
        (-hx, -hy, -hz), ( hx, -hy, -hz), ( hx,  hy, -hz), (-hx,  hy, -hz),
    ]
    faces = [
        ((0, 1, 2, 3), ( 0,  0,  1)),  # front
        ((5, 4, 7, 6), ( 0,  0, -1)),  # back
        ((4, 0, 3, 7), (-1,  0,  0)),  # left
        ((1, 5, 6, 2), ( 1,  0,  0)),  # right
        ((3, 2, 6, 7), ( 0,  1,  0)),  # top
        ((4, 5, 1, 0), ( 0, -1,  0)),  # bottom
    ]
    wc = [xform(c, center, rx, ry, rz) for c in corners]
    for idxs, n in faces:
        wn = vnorm(xform(n, (0, 0, 0), rx, ry, rz))
        fb.quad(wc[idxs[0]], wn, wc[idxs[1]], wn, wc[idxs[2]], wn, wc[idxs[3]], wn)


def add_cylinder(fb, center, r_top, r_bot, height, segs=6, rx=0.0, ry=0.0, rz=0.0,
                 cap_top=True, cap_bot=True, open_angle=None, ang_start=0.0):
    hh = height * 0.5
    full = open_angle is None
    span = 2.0 * math.pi if full else open_angle
    steps = segs if full else segs + 1
    top_p, bot_p, rim_n = [], [], []
    for i in range(steps):
        a = ang_start + span * (i / segs)
        sa, ca = math.sin(a), math.cos(a)
        top_p.append(xform((r_top * sa,  hh, r_top * ca), center, rx, ry, rz))
        bot_p.append(xform((r_bot * sa, -hh, r_bot * ca), center, rx, ry, rz))
        rim_n.append(vnorm(xform((sa, (r_bot - r_top) / max(height, 1e-4), ca), (0, 0, 0), rx, ry, rz)))

    for i in range(segs):
        i2 = (i + 1) % segs if full else i + 1
        fb.quad(top_p[i], rim_n[i], bot_p[i], rim_n[i], bot_p[i2], rim_n[i2], top_p[i2], rim_n[i2])

    if full and cap_top and r_top > 1e-4:
        ct = xform((0, hh, 0), center, rx, ry, rz)
        nt = vnorm(xform((0, 1, 0), (0, 0, 0), rx, ry, rz))
        for i in range(segs):
            i2 = (i + 1) % segs
            fb.tri(ct, nt, top_p[i], nt, top_p[i2], nt)
    if full and cap_bot and r_bot > 1e-4:
        cb = xform((0, -hh, 0), center, rx, ry, rz)
        nb = vnorm(xform((0, -1, 0), (0, 0, 0), rx, ry, rz))
        for i in range(segs):
            i2 = (i + 1) % segs
            fb.tri(cb, nb, bot_p[i2], nb, bot_p[i], nb)


def add_spike(fb, base, tip, r_base, sides=4):
    axis = vsub(tip, base)
    ln = vlen(axis)
    if ln < 1e-5:
        return
    t = vscale(axis, 1.0 / ln)
    ref = (0, 0, 1) if abs(t[2]) < 0.85 else (1, 0, 0)
    u = vnorm(vcross(t, ref))
    v = vnorm(vcross(t, u))
    ring = []
    norms = []
    for i in range(sides):
        a = 2.0 * math.pi * i / sides + math.pi * 0.25
        d = vadd(vscale(u, math.cos(a)), vscale(v, math.sin(a)))
        ring.append(vadd(base, vscale(d, r_base)))
        norms.append(vnorm(vadd(d, vscale(t, 0.35))))
    for i in range(sides):
        i2 = (i + 1) % sides
        fn = vnorm(vadd(norms[i], norms[i2]))
        fb.tri(ring[i], norms[i], ring[i2], norms[i2], tip, fn)


def add_tube(fb, pts, radii, sides=4, close_end=True):
    """Low-poly curved tapered lock/strand/horn along polyline pts."""
    n = len(pts)
    if n < 2:
        return
    rings_p = []
    rings_n = []
    prev_t = None
    u = None
    for j in range(n):
        if j == 0:
            t = vnorm(vsub(pts[1], pts[0]))
        elif j == n - 1:
            t = vnorm(vsub(pts[-1], pts[-2]))
        else:
            t = vnorm(vsub(pts[j + 1], pts[j - 1]))
        if prev_t is None:
            ref = (0, 1, 0) if abs(t[1]) < 0.85 else (1, 0, 0)
            u = vnorm(vcross(t, ref))
        else:
            u = vsub(u, vscale(t, vdot(u, t)))
            if vlen(u) < 1e-4:
                ref = (0, 1, 0) if abs(t[1]) < 0.85 else (1, 0, 0)
                u = vnorm(vcross(t, ref))
            else:
                u = vnorm(u)
        v = vnorm(vcross(t, u))
        prev_t = t

        rj = radii[j]
        if isinstance(rj, (int, float)):
            ru, rv = rj, rj
        else:
            ru, rv = rj
        rp = []
        rn = []
        for i in range(sides):
            a = 2.0 * math.pi * i / sides + (math.pi / sides if sides == 4 else 0.0)
            ca, sa = math.cos(a), math.sin(a)
            d = vadd(vscale(u, ca * ru), vscale(v, sa * rv))
            dn = vnorm(vadd(vscale(u, ca), vscale(v, sa)))
            rp.append(vadd(pts[j], d))
            rn.append(dn)
        rings_p.append(rp)
        rings_n.append(rn)

    for j in range(n - 1):
        for i in range(sides):
            i2 = (i + 1) % sides
            fb.quad(
                rings_p[j][i], rings_n[j][i],
                rings_p[j + 1][i], rings_n[j + 1][i],
                rings_p[j + 1][i2], rings_n[j + 1][i2],
                rings_p[j][i2], rings_n[j][i2],
            )
    if close_end:
        tip = pts[-1]
        ntip = vnorm(vsub(pts[-1], pts[-2]))
        for i in range(sides):
            i2 = (i + 1) % sides
            fb.tri(rings_p[-1][i], rings_n[-1][i], rings_p[-1][i2], rings_n[-1][i2], tip, ntip)


def add_torus_band(fb, center, R, r_tube, segs=8, rx=0.0, ry=0.0, rz=0.0, arc=None, sc=(1, 1, 1)):
    """Flat low-poly hoop/halo/headband built from a thin ribbon cylinder ring."""
    full = arc is None
    span = 2.0 * math.pi if full else arc
    steps = segs if full else segs + 1
    pts = []
    for i in range(steps):
        a = span * (i / segs)
        lp = (R * math.cos(a) * sc[0], R * math.sin(a) * sc[1], 0.0)
        pts.append(xform(lp, center, rx, ry, rz))
    if full:
        pts.append(pts[0])
    # Emit compact ribbon ring (2 faces: outer/top + inner/bottom)
    add_tube(fb, pts, [r_tube] * len(pts), sides=3, close_end=False)


def add_hair_cap(fb, theta_front=0.33 * math.pi, theta_side=0.49 * math.pi,
                 theta_back=0.68 * math.pi, thick=0.036, top_lift=0.024, seg_u=8, seg_v=2,
                 y_off=0.015, flare=0.0):
    seg_v = max(seg_v, 3)
    rx = 0.4134 + thick
    ry = 0.3744 + thick + top_lift
    rz = 0.3900 + thick
    dth_min = min(theta_front, theta_side, theta_back) / seg_v
    k_pole = 1.0 / math.cos(dth_min * 0.5) + 0.01
    pole_p = (0.0, ry * k_pole + y_off, 0.0)
    pole_n = (0.0, 1.0, 0.0)
    rings_p = []
    rings_n = []
    for j in range(1, seg_v + 1):
        v = j / seg_v
        rp = []
        rn = []
        for i in range(seg_u):
            az = 2.0 * math.pi * i / seg_u
            c = math.cos(az)
            blend = c * c
            t_max = (theta_side + (theta_front - theta_side) * blend) if c >= 0 else (theta_side + (theta_back - theta_side) * blend)
            dth = t_max / seg_v
            k = 1.0 / (math.cos(math.pi / seg_u) * math.cos(dth * 0.5)) + 0.01
            th = v * t_max
            st, ct = math.sin(th), math.cos(th)
            fl = 1.0 + flare * v * v
            p = (rx * fl * k * st * math.sin(az), ry * k * ct + y_off, rz * fl * k * st * math.cos(az))
            n = vnorm((st * math.sin(az) / rx, ct / ry, st * math.cos(az) / rz))
            rp.append(p)
            rn.append(n)
        rings_p.append(rp)
        rings_n.append(rn)

    # Top cap fan
    for i in range(seg_u):
        i2 = (i + 1) % seg_u
        fb.tri(pole_p, pole_n, rings_p[0][i], rings_n[0][i], rings_p[0][i2], rings_n[0][i2])
    # Side rings
    for j in range(seg_v - 1):
        for i in range(seg_u):
            i2 = (i + 1) % seg_u
            fb.quad(
                rings_p[j][i], rings_n[j][i],
                rings_p[j + 1][i], rings_n[j + 1][i],
                rings_p[j + 1][i2], rings_n[j + 1][i2],
                rings_p[j][i2], rings_n[j][i2],
            )


# -----------------------------------------------------------------------------
# Base Rig Meshes (exact world.js proportions)
# -----------------------------------------------------------------------------
def build_base_body():
    fb = FifoBuilder(textured=True)
    # Exact world.js pawn teardrop profile
    profile = [
        (0.00, 0.00),
        (0.28, 0.02),
        (0.50, 0.12),
        (0.58, 0.32),
        (0.52, 0.60),
        (0.38, 0.88),
        (0.20, 1.08),
        (0.00, 1.15),
    ]
    slices = 8
    rings = []
    ring_n = []
    for k in range(1, len(profile) - 1):
        r, y = profile[k]
        r_prev, y_prev = profile[k - 1]
        r_next, y_next = profile[k + 1]
        dr = r_next - r_prev
        dy = y_next - y_prev
        # Outward normal in (r, y) plane is (dy, -dr)
        nr, ny = dy, -dr
        nl = math.hypot(nr, ny) or 1.0
        nr, ny = nr / nl, ny / nl
        rp, rn = [], []
        for s in range(slices):
            a = 2.0 * math.pi * s / slices
            sa, ca = math.sin(a), math.cos(a)
            rp.append((r * sa, y, r * ca))
            rn.append(vnorm((nr * sa, ny, nr * ca)))
        rings.append(rp)
        ring_n.append(rn)

    bot_c = (0.0, 0.0, 0.0)
    bot_n = (0.0, -1.0, 0.0)
    top_c = (0.0, 1.15, 0.0)
    top_n = (0.0, 1.0, 0.0)
    for s in range(slices):
        s2 = (s + 1) % slices
        fb.tri(bot_c, bot_n, rings[0][s2], ring_n[0][s2], rings[0][s], ring_n[0][s])
        fb.tri(top_c, top_n, rings[-1][s], ring_n[-1][s], rings[-1][s2], ring_n[-1][s2])
    for k in range(len(rings) - 1):
        for s in range(slices):
            s2 = (s + 1) % slices
            fb.quad(
                rings[k][s], ring_n[k][s],
                rings[k][s2], ring_n[k][s2],
                rings[k + 1][s2], ring_n[k + 1][s2],
                rings[k + 1][s], ring_n[k + 1][s],
            )
    return fb


def build_base_head():
    """10x6 ellipsoid head with front face hemisphere mapped cleanly to 32x32 UV."""
    fb = FifoBuilder(textured=True)
    ax, ay, az = 0.4134, 0.3744, 0.3900
    slices = 10
    rings = 6
    grid_p, grid_n = [], []
    for r in range(rings + 1):
        phi = math.pi * r / rings
        sp, cp = math.sin(phi), math.cos(phi)
        rp, rn = [], []
        for s in range(slices):
            # Offset azimuth by half-step so front quad columns sit symmetrically around +Z
            th = 2.0 * math.pi * (s + 0.5) / slices
            st, ct = math.sin(th), math.cos(th)
            rp.append((ax * sp * st, ay * cp, az * sp * ct))
            rn.append(vnorm((sp * st / ax, cp / ay, sp * ct / az)))
        grid_p.append(rp)
        grid_n.append(rn)

    def face_uv(p):
        u = 16.0 + (p[0] / 0.33) * 12.0
        v = 15.0 - (p[1] / 0.29) * 11.0
        u = max(4.0, min(28.0, u))
        v = max(4.0, min(26.0, v))
        return (u, v)

    for r in range(rings):
        for s in range(slices):
            s2 = (s + 1) % slices
            p0, n0 = grid_p[r][s], grid_n[r][s]
            p1, n1 = grid_p[r + 1][s], grid_n[r + 1][s]
            p2, n2 = grid_p[r + 1][s2], grid_n[r + 1][s2]
            p3, n3 = grid_p[r][s2], grid_n[r][s2]
            if r == 0:
                fb.tri(p0, n0, p1, n1, p2, n2)
            elif r == rings - 1:
                fb.tri(p0, n0, p1, n1, p3, n3)
            else:
                pts = (p0, p1, p2, p3)
                is_front = all(p[2] > 0.08 and abs(p[0]) <= 0.36 and abs(p[1]) <= 0.31 for p in pts)
                if is_front:
                    fb.quad(p0, n0, p1, n1, p2, n2, p3, n3,
                            face_uv(p0), face_uv(p1), face_uv(p2), face_uv(p3))
                else:
                    fb.quad(p0, n0, p1, n1, p2, n2, p3, n3)
    return fb


def build_base_hand():
    fb = FifoBuilder(textured=True)
    add_ellipsoid(fb, (0, 0, 0), (0.196, 0.161, 0.175), slices=6, rings=3)
    return fb


def build_base_ring():
    fb = FifoBuilder(textured=False)
    r_in, r_out, segs = 0.57, 0.70, 8
    n = (0.0, 1.0, 0.0)
    for i in range(segs):
        a0 = 2.0 * math.pi * i / segs
        a1 = 2.0 * math.pi * (i + 1) / segs
        s0, c0 = math.sin(a0), math.cos(a0)
        s1, c1 = math.sin(a1), math.cos(a1)
        fb.quad(
            (r_in * s0, 0, r_in * c0), n,
            (r_out * s0, 0, r_out * c0), n,
            (r_out * s1, 0, r_out * c1), n,
            (r_in * s1, 0, r_in * c1), n,
        )
    return fb


def build_base_shadow():
    fb = FifoBuilder(textured=False)
    r, segs = 0.55, 6
    n = (0.0, 1.0, 0.0)
    c = (0.0, 0.0, 0.0)
    for i in range(segs):
        a0 = 2.0 * math.pi * i / segs
        a1 = 2.0 * math.pi * (i + 1) / segs
        fb.tri(c, n, (r * math.sin(a0), 0, r * math.cos(a0)), n, (r * math.sin(a1), 0, r * math.cos(a1)), n)
    return fb


# -----------------------------------------------------------------------------
# Color source constants
# -----------------------------------------------------------------------------
AVCOL_FIXED = 0
AVCOL_SKIN = 1
AVCOL_HAIR = 2
AVCOL_HAIR_BAND = 3
AVCOL_ACCENT = 4


def part(fb, color_src=AVCOL_FIXED, rgb24=0xFFFFFF, cull_back=1):
    return (fb, color_src, rgb24_to_rgb15(rgb24), cull_back)


# -----------------------------------------------------------------------------
# All 16 Haircuts (matching exact index order in avatar_data.hpp & state.js)
# -----------------------------------------------------------------------------
def build_hair_groups():
    groups = []

    # 0: NONE
    groups.append(("NONE", []))

    # 1: MALE_CURTAINS
    h = FifoBuilder()
    add_hair_cap(h, 0.32 * math.pi, 0.50 * math.pi, 0.69 * math.pi, 0.036, 0.032, seg_u=8, seg_v=2)
    for d in (-1, 1):
        add_tube(h, [(d * 0.04, 0.36, 0.14), (d * 0.22, 0.29, 0.33), (d * 0.40, 0.05, 0.18)],
                 [(0.075, 0.055), (0.09, 0.055), (0.025, 0.02)], sides=4)
        add_tube(h, [(d * 0.12, 0.36, -0.06), (d * 0.34, 0.16, -0.22), (d * 0.30, -0.14, -0.24)],
                 [(0.08, 0.055), (0.085, 0.055), (0.025, 0.02)], sides=4)
    add_tube(h, [(0, 0.38, -0.14), (0, 0.14, -0.42), (0, -0.18, -0.37)],
             [(0.09, 0.055), (0.10, 0.06), (0.03, 0.02)], sides=4)
    groups.append(("MALE_CURTAINS", [part(h, AVCOL_HAIR)]))

    # 2: MALE_POMPADOUR
    h = FifoBuilder()
    add_hair_cap(h, 0.31 * math.pi, 0.44 * math.pi, 0.65 * math.pi, 0.024, 0.015, seg_u=8, seg_v=2)
    add_tube(h, [(0, 0.24, 0.32), (0, 0.48, 0.38), (0, 0.54, 0.08), (0, 0.38, -0.28), (0, 0.04, -0.41)],
             [(0.11, 0.09), (0.18, 0.14), (0.17, 0.13), (0.13, 0.09), (0.07, 0.05)], sides=4)
    groups.append(("MALE_POMPADOUR", [part(h, AVCOL_HAIR)]))

    # 3: MALE_FLUFFY
    h = FifoBuilder()
    add_hair_cap(h, 0.34 * math.pi, 0.48 * math.pi, 0.68 * math.pi, 0.040, 0.042, seg_u=8, seg_v=2)
    puffs = [
        ((-0.16, 0.30, 0.32), (0.13, 0.10, 0.10)),
        ((0.02, 0.32, 0.36), (0.13, 0.10, 0.10)),
        ((0.20, 0.30, 0.30), (0.13, 0.10, 0.10)),
        ((-0.34, 0.18, 0.08), (0.12, 0.14, 0.13)),
        ((0.34, 0.18, 0.08), (0.12, 0.14, 0.13)),
        ((0.0, 0.44, 0.02), (0.20, 0.12, 0.18)),
        ((0.0, 0.10, -0.40), (0.18, 0.15, 0.10)),
    ]
    for pos, rad in puffs:
        add_ellipsoid(h, pos, rad, slices=4, rings=2)
    groups.append(("MALE_FLUFFY", [part(h, AVCOL_HAIR)]))

    # 4: MALE_TOPKNOT
    h = FifoBuilder()
    b = FifoBuilder()
    add_hair_cap(h, 0.30 * math.pi, 0.43 * math.pi, 0.64 * math.pi, 0.024, 0.018, seg_u=8, seg_v=2)
    add_ellipsoid(h, (0, 0.49, -0.20), (0.15, 0.13, 0.17), slices=6, rings=3)
    add_cylinder(b, (0, 0.40, -0.15), 0.105, 0.105, 0.055, segs=6, rx=-0.35)
    groups.append(("MALE_TOPKNOT", [part(h, AVCOL_HAIR), part(b, AVCOL_HAIR_BAND)]))

    # 5: MALE_SPIKY
    h = FifoBuilder()
    add_hair_cap(h, 0.33 * math.pi, 0.48 * math.pi, 0.68 * math.pi, 0.030, 0.018, seg_u=8, seg_v=2)
    spks = [
        ((0, 0.31, 0.22), (0.04, 0.56, 0.48), 0.095),
        ((-0.18, 0.28, 0.20), (-0.30, 0.50, 0.42), 0.085),
        ((0.18, 0.28, 0.20), (0.30, 0.50, 0.42), 0.085),
        ((0, 0.35, 0.00), (0, 0.70, 0.08), 0.105),
        ((-0.20, 0.30, 0.00), (-0.42, 0.58, 0.04), 0.090),
        ((0.20, 0.30, 0.00), (0.42, 0.58, 0.04), 0.090),
        ((0, 0.30, -0.18), (0, 0.60, -0.40), 0.095),
        ((0, 0.14, -0.32), (0, 0.28, -0.62), 0.092),
    ]
    for base, tip, r in spks:
        add_spike(h, base, tip, r, sides=4)
    groups.append(("MALE_SPIKY", [part(h, AVCOL_HAIR)]))

    # 6: LIBERTY_SPIKES
    h = FifoBuilder()
    add_hair_cap(h, 0.32 * math.pi, 0.47 * math.pi, 0.67 * math.pi, 0.022, 0.012, seg_u=8, seg_v=2)
    lib = [
        ((0, 0.33, 0.05), (0, 0.80, 0.11), 0.10),
        ((-0.18, 0.28, 0.05), (-0.48, 0.68, 0.10), 0.092),
        ((0.18, 0.28, 0.05), (0.48, 0.68, 0.10), 0.092),
        ((-0.30, 0.16, 0.03), (-0.70, 0.38, 0.06), 0.085),
        ((0.30, 0.16, 0.03), (0.70, 0.38, 0.06), 0.085),
        ((0, 0.26, 0.22), (0, 0.54, 0.58), 0.088),
        ((0, 0.14, -0.30), (0, 0.26, -0.72), 0.090),
        ((-0.18, 0.26, -0.18), (-0.42, 0.62, -0.40), 0.086),
        ((0.18, 0.26, -0.18), (0.42, 0.62, -0.40), 0.086),
    ]
    for base, tip, r in lib:
        add_spike(h, base, tip, r, sides=4)
    groups.append(("LIBERTY_SPIKES", [part(h, AVCOL_HAIR)]))

    # 7: FEMALE_PONYTAIL
    h = FifoBuilder()
    b = FifoBuilder()
    add_hair_cap(h, 0.30 * math.pi, 0.48 * math.pi, 0.68 * math.pi, 0.032, 0.022, seg_u=8, seg_v=2)
    add_cylinder(b, (0, 0.22, -0.41), 0.105, 0.105, 0.06, segs=6, rx=0.55)
    add_tube(h, [(0, 0.22, -0.40), (0, 0.24, -0.57), (0, -0.06, -0.64), (0, -0.46, -0.57)],
             [0.095, 0.135, 0.115, 0.03], sides=4)
    groups.append(("FEMALE_PONYTAIL", [part(h, AVCOL_HAIR), part(b, AVCOL_HAIR_BAND)]))

    # 8: FEMALE_BUNS
    h = FifoBuilder()
    b = FifoBuilder()
    add_hair_cap(h, 0.31 * math.pi, 0.49 * math.pi, 0.67 * math.pi, 0.032, 0.020, seg_u=8, seg_v=2)
    for d in (-1, 1):
        add_ellipsoid(h, (d * 0.34, 0.36, -0.04), (0.175, 0.16, 0.165), slices=6, rings=3)
        add_cylinder(b, (d * 0.27, 0.29, -0.03), 0.11, 0.11, 0.05, segs=6, rz=d * 0.78)
    groups.append(("FEMALE_BUNS", [part(h, AVCOL_HAIR), part(b, AVCOL_HAIR_BAND)]))

    # 9: FEMALE_PIGTAILS
    h = FifoBuilder()
    b = FifoBuilder()
    add_hair_cap(h, 0.32 * math.pi, 0.50 * math.pi, 0.69 * math.pi, 0.034, 0.024, seg_u=8, seg_v=2)
    for d in (-1, 1):
        add_cylinder(b, (d * 0.43, 0.08, -0.08), 0.095, 0.095, 0.055, segs=6, rz=math.pi * 0.5)
        add_tube(h, [(d * 0.42, 0.08, -0.08), (d * 0.56, 0.02, -0.09), (d * 0.60, -0.22, -0.07), (d * 0.52, -0.50, -0.04)],
                 [0.08, 0.12, 0.105, 0.03], sides=4)
    groups.append(("FEMALE_PIGTAILS", [part(h, AVCOL_HAIR), part(b, AVCOL_HAIR_BAND)]))

    # 10: BUZZ_CUT
    h = FifoBuilder()
    add_hair_cap(h, 0.30 * math.pi, 0.47 * math.pi, 0.62 * math.pi, 0.016, 0.008, seg_u=8, seg_v=2)
    groups.append(("BUZZ_CUT", [part(h, AVCOL_HAIR)]))

    # 11: BOB_CUT
    h = FifoBuilder()
    add_hair_cap(h, 0.31 * math.pi, 0.52 * math.pi, 0.72 * math.pi, 0.036, 0.024, seg_u=8, seg_v=2)
    for d in (-1, 1):
        add_tube(h, [(d * 0.36, 0.16, 0.04), (d * 0.44, -0.02, 0.04), (d * 0.43, -0.22, 0.02)],
                 [(0.11, 0.18), (0.10, 0.22), (0.08, 0.18)], sides=4)
    add_tube(h, [(0, 0.16, -0.36), (0, -0.04, -0.44), (0, -0.22, -0.39)],
             [(0.28, 0.08), (0.30, 0.09), (0.24, 0.07)], sides=4)
    groups.append(("BOB_CUT", [part(h, AVCOL_HAIR)]))

    # 12: LONG_FLOW
    h = FifoBuilder()
    add_hair_cap(h, 0.31 * math.pi, 0.52 * math.pi, 0.74 * math.pi, 0.034, 0.022, seg_u=8, seg_v=2)
    add_tube(h, [(0, 0.14, -0.38), (0, -0.18, -0.48), (0, -0.58, -0.48)],
             [(0.32, 0.09), (0.35, 0.10), (0.26, 0.07)], sides=4)
    for d in (-1, 1):
        add_tube(h, [(d * 0.34, 0.22, 0.16), (d * 0.44, -0.08, 0.14), (d * 0.44, -0.52, 0.06)],
                 [(0.09, 0.10), (0.095, 0.10), (0.04, 0.05)], sides=4)
    groups.append(("LONG_FLOW", [part(h, AVCOL_HAIR)]))

    # 13: AFRO
    h = FifoBuilder()
    add_ellipsoid(h, (0, 0.34, -0.08), (0.58, 0.44, 0.52), slices=8, rings=4)
    groups.append(("AFRO", [part(h, AVCOL_HAIR)]))

    # 14: MOHAWK
    h = FifoBuilder()
    add_hair_cap(h, 0.27 * math.pi, 0.41 * math.pi, 0.58 * math.pi, 0.012, 0.005, seg_u=8, seg_v=2)
    for i in range(6):
        f = i / 5.0
        phi = 0.26 * math.pi - f * 0.86 * math.pi
        ny, nz = math.cos(phi), math.sin(phi)
        ln = 0.30 + 0.28 * math.sin(math.pi * f)
        by, bz = 0.374 * ny + 0.01, 0.39 * nz
        add_spike(h, (0, by, bz), (0, by + ny * ln, bz + nz * ln), 0.095, sides=4)
    groups.append(("MOHAWK", [part(h, AVCOL_HAIR)]))

    # 15: SIDE_BRAID
    h = FifoBuilder()
    b = FifoBuilder()
    add_hair_cap(h, 0.31 * math.pi, 0.50 * math.pi, 0.69 * math.pi, 0.032, 0.022, seg_u=8, seg_v=2)
    add_tube(h, [(-0.40, 0.06, -0.04), (-0.54, -0.18, 0.08), (-0.52, -0.48, 0.12)],
             [0.095, 0.085, 0.055], sides=4)
    add_cylinder(b, (-0.52, -0.50, 0.12), 0.065, 0.065, 0.05, segs=6)
    add_ellipsoid(h, (-0.52, -0.58, 0.12), (0.055, 0.08, 0.055), slices=4, rings=2)
    groups.append(("SIDE_BRAID", [part(h, AVCOL_HAIR), part(b, AVCOL_HAIR_BAND)]))

    # 16: MESSY_BUN
    h = FifoBuilder()
    b = FifoBuilder()
    add_hair_cap(h, 0.31 * math.pi, 0.50 * math.pi, 0.68 * math.pi, 0.032, 0.020, seg_u=8, seg_v=2)
    add_ellipsoid(h, (0.02, 0.55, -0.12), (0.22, 0.18, 0.20), slices=6, rings=3)
    add_cylinder(b, (0.02, 0.40, -0.12), 0.14, 0.14, 0.05, segs=6)
    groups.append(("MESSY_BUN", [part(h, AVCOL_HAIR), part(b, AVCOL_HAIR_BAND)]))

    return groups


# -----------------------------------------------------------------------------
# All 11 Hats
# -----------------------------------------------------------------------------
def build_hat_groups():
    groups = [("NONE", [])]

    # 1: CAP (blue baseball cap)
    dome = FifoBuilder()
    brim = FifoBuilder()
    add_hair_cap(dome, 0.47 * math.pi, 0.48 * math.pi, 0.48 * math.pi, 0.032, 0.045, seg_u=8, seg_v=2, y_off=0.05)
    add_box(brim, (0, 0.11, 0.44), (0.52, 0.045, 0.28), rx=0.12)
    add_ellipsoid(brim, (0, 0.46, -0.01), (0.04, 0.025, 0.04), slices=4, rings=2)
    groups.append(("CAP", [part(dome, AVCOL_FIXED, 0x2563eb), part(brim, AVCOL_FIXED, 0x1d4ed8)]))

    # 2: BEANIE (knit rose + cuff + cream pom)
    dome = FifoBuilder()
    cuff = FifoBuilder()
    pom = FifoBuilder()
    add_hair_cap(dome, 0.49 * math.pi, 0.50 * math.pi, 0.50 * math.pi, 0.036, 0.055, seg_u=8, seg_v=2, y_off=0.05)
    add_cylinder(cuff, (0, 0.11, -0.01), 0.45, 0.46, 0.11, segs=8)
    add_ellipsoid(pom, (0, 0.49, -0.04), (0.085, 0.085, 0.085), slices=5, rings=2)
    groups.append(("BEANIE", [part(dome, AVCOL_FIXED, 0xd94664), part(cuff, AVCOL_FIXED, 0xbe3455), part(pom, AVCOL_FIXED, 0xfef3c7)]))

    # 3: TOPHAT (Barnaby!)
    hat = FifoBuilder()
    band = FifoBuilder()
    buck = FifoBuilder()
    add_cylinder(hat, (0, 0.25, 0), 0.49, 0.50, 0.04, segs=8)
    add_cylinder(hat, (0, 0.44, 0), 0.37, 0.34, 0.36, segs=8)
    add_cylinder(band, (0, 0.30, 0), 0.355, 0.348, 0.075, segs=8)
    add_box(buck, (0, 0.30, 0.355), (0.09, 0.075, 0.03))
    groups.append(("TOPHAT", [part(hat, AVCOL_FIXED, 0x181822), part(band, AVCOL_FIXED, 0xb91c1c), part(buck, AVCOL_FIXED, 0xf5c842)]))

    # 4: CROWN (Lyra!)
    gold = FifoBuilder()
    gem = FifoBuilder()
    add_cylinder(gold, (0, 0.32, 0), 0.37, 0.34, 0.12, segs=8, cap_top=False, cap_bot=False)
    for i in range(6):
        a = 2.0 * math.pi * i / 6.0
        px, pz = 0.355 * math.sin(a), 0.355 * math.cos(a)
        add_spike(gold, (px, 0.37, pz), (px * 1.07, 0.52 if (i % 2 == 0) else 0.47, pz * 1.07), 0.075, sides=4)
    add_box(gem, (0, 0.32, 0.365), (0.07, 0.07, 0.04), rz=0.785)
    groups.append(("CROWN", [part(gold, AVCOL_FIXED, 0xf5c842, cull_back=0), part(gem, AVCOL_FIXED, 0xef4444)]))

    # 5: DEVIL_HORNS
    horn = FifoBuilder()
    for d in (-1, 1):
        add_tube(horn, [(d * 0.18, 0.27, 0.13), (d * 0.29, 0.46, 0.14), (d * 0.20, 0.68, 0.04)],
                 [0.08, 0.055, 0.01], sides=4)
    groups.append(("DEVIL_HORNS", [part(horn, AVCOL_FIXED, 0xdc2626)]))

    # 6: ANGEL_HALO
    halo = FifoBuilder()
    add_torus_band(halo, (0, 0.52, 0), 0.26, 0.028, segs=8, rx=math.pi * 0.5 - 0.08)
    groups.append(("ANGEL_HALO", [part(halo, AVCOL_FIXED, 0xfacc15, cull_back=0)]))

    # 7: HEADPHONES
    band = FifoBuilder()
    led = FifoBuilder()
    add_torus_band(band, (0, 0.04, 0), 0.45, 0.036, segs=6, arc=math.pi)
    for d in (-1, 1):
        add_cylinder(band, (d * 0.44, 0.0, 0.0), 0.14, 0.14, 0.10, segs=6, rz=math.pi * 0.5)
        add_cylinder(led, (d * 0.495, 0.0, 0.0), 0.085, 0.085, 0.025, segs=6, rz=math.pi * 0.5)
    groups.append(("HEADPHONES", [part(band, AVCOL_FIXED, 0x1e202e), part(led, AVCOL_FIXED, 0x03dac6)]))

    # 8: WIZARD_HAT
    wiz = FifoBuilder()
    star = FifoBuilder()
    add_cylinder(wiz, (0, 0.24, -0.01), 0.58, 0.62, 0.04, segs=8, rx=-0.06)
    add_cylinder(star, (0, 0.29, -0.01), 0.36, 0.38, 0.08, segs=8, rx=-0.06)
    add_spike(wiz, (0, 0.31, -0.01), (0, 1.00, -0.14), 0.36, sides=6)
    add_box(star, (0, 0.33, 0.37), (0.09, 0.09, 0.04), rz=0.785)
    groups.append(("WIZARD_HAT", [part(wiz, AVCOL_FIXED, 0x312e81), part(star, AVCOL_FIXED, 0xfde047)]))

    # 9: CAT_EARS
    ear = FifoBuilder()
    inner = FifoBuilder()
    for d in (-1, 1):
        add_spike(ear, (d * 0.24, 0.28, 0.02), (d * 0.34, 0.58, 0.06), 0.125, sides=4)
        add_spike(inner, (d * 0.24, 0.30, 0.07), (d * 0.31, 0.51, 0.08), 0.065, sides=3)
    groups.append(("CAT_EARS", [part(ear, AVCOL_HAIR), part(inner, AVCOL_FIXED, 0xf9a8d4)]))

    # 10: VIKING_HELM
    steel = FifoBuilder()
    bronze = FifoBuilder()
    ivory = FifoBuilder()
    add_hair_cap(steel, 0.46 * math.pi, 0.47 * math.pi, 0.47 * math.pi, 0.036, 0.048, seg_u=8, seg_v=2, y_off=0.05)
    add_cylinder(bronze, (0, 0.10, -0.01), 0.455, 0.465, 0.065, segs=8)
    for d in (-1, 1):
        add_tube(ivory, [(d * 0.42, 0.18, 0.01), (d * 0.62, 0.28, 0.06), (d * 0.58, 0.62, 0.06)],
                 [0.082, 0.055, 0.01], sides=4)
    groups.append(("VIKING_HELM", [
        part(steel, AVCOL_FIXED, 0x526071),
        part(bronze, AVCOL_FIXED, 0xd4a23a),
        part(ivory, AVCOL_FIXED, 0xfaf3e0),
    ]))

    # 11: CELESTIAL_TIARA
    gold = FifoBuilder()
    gem = FifoBuilder()
    add_torus_band(gold, (0, 0.44, 0), 0.32, 0.024, segs=8, rx=math.pi * 0.5)
    for i in range(4):
        a = 2.0 * math.pi * i / 4.0
        add_spike(gem, (0.32 * math.sin(a), 0.43, 0.32 * math.cos(a)),
                  (0.32 * math.sin(a), 0.59 if i == 0 else 0.54, 0.32 * math.cos(a)), 0.055, sides=4)
    groups.append(("CELESTIAL_TIARA", [part(gold, AVCOL_FIXED, 0xfef08a, cull_back=0), part(gem, AVCOL_FIXED, 0xe879f9)]))

    return groups


# -----------------------------------------------------------------------------
# All 7 Glasses
# -----------------------------------------------------------------------------
def build_glass_groups():
    groups = [("NONE", [])]

    # 1: SUNGLASSES
    lens = FifoBuilder()
    gold = FifoBuilder()
    for d in (-1, 1):
        add_box(lens, (d * 0.158, -0.018, 0.420), (0.22, 0.14, 0.03))
    add_box(gold, (0, 0.048, 0.424), (0.54, 0.028, 0.032))
    groups.append(("SUNGLASSES", [part(lens, AVCOL_FIXED, 0x101218), part(gold, AVCOL_FIXED, 0xf5c842)]))

    # 2: ROUND_GLASSES (Orin!)
    gold = FifoBuilder()
    for d in (-1, 1):
        add_torus_band(gold, (d * 0.158, -0.018, 0.422), 0.112, 0.020, segs=8)
    add_box(gold, (0, -0.005, 0.422), (0.095, 0.022, 0.024))
    groups.append(("ROUND_GLASSES", [part(gold, AVCOL_FIXED, 0xf5c842, cull_back=0)]))

    # 3: RECT_GLASSES
    fr = FifoBuilder()
    for d in (-1, 1):
        lx = d * 0.158
        add_box(fr, (lx,  0.048, 0.422), (0.22, 0.028, 0.028))
        add_box(fr, (lx, -0.080, 0.422), (0.22, 0.028, 0.028))
        add_box(fr, (lx - 0.10, -0.016, 0.422), (0.026, 0.14, 0.028))
        add_box(fr, (lx + 0.10, -0.016, 0.422), (0.026, 0.14, 0.028))
    add_box(fr, (0, 0.006, 0.422), (0.09, 0.026, 0.028))
    groups.append(("RECT_GLASSES", [part(fr, AVCOL_FIXED, 0x1e1e2c)]))

    # 4: STAR_SHADES (Lyra!)
    pink = FifoBuilder()
    gold = FifoBuilder()
    for d in (-1, 1):
        add_box(pink, (d * 0.160, -0.018, 0.424), (0.19, 0.19, 0.032))
        add_box(pink, (d * 0.160, -0.018, 0.424), (0.19, 0.19, 0.032), rz=math.pi * 0.25)
    add_box(gold, (0, -0.005, 0.424), (0.10, 0.024, 0.026))
    groups.append(("STAR_SHADES", [part(pink, AVCOL_FIXED, 0xf43f8e), part(gold, AVCOL_FIXED, 0xf5c842)]))

    # 5: VISOR
    vis = FifoBuilder()
    add_cylinder(vis, (0, -0.014, 0.0), 0.445, 0.445, 0.16, segs=6,
                 cap_top=False, cap_bot=False, open_angle=1.64, ang_start=-0.82)
    groups.append(("VISOR", [part(vis, AVCOL_FIXED, 0x22d3ee, cull_back=0)]))

    # 6: MONOCLE
    gold = FifoBuilder()
    add_torus_band(gold, (0.158, -0.018, 0.422), 0.118, 0.022, segs=8)
    add_tube(gold, [(0.275, -0.04, 0.42), (0.31, -0.22, 0.36)], [0.016, 0.012], sides=3)
    groups.append(("MONOCLE", [part(gold, AVCOL_FIXED, 0xf5c842, cull_back=0)]))

    # 7: AURORA_GOGGLES
    strap = FifoBuilder()
    teal = FifoBuilder()
    purp = FifoBuilder()
    add_cylinder(strap, (0, -0.012, 0.0), 0.435, 0.435, 0.09, segs=8, cap_top=False, cap_bot=False)
    add_cylinder(teal, (-0.156, -0.014, 0.422), 0.118, 0.118, 0.06, segs=6, rx=math.pi * 0.5)
    add_cylinder(purp, ( 0.156, -0.014, 0.422), 0.118, 0.118, 0.06, segs=6, rx=math.pi * 0.5)
    groups.append(("AURORA_GOGGLES", [
        part(strap, AVCOL_FIXED, 0x1e1b2e, cull_back=0),
        part(teal, AVCOL_FIXED, 0x2dd4bf),
        part(purp, AVCOL_FIXED, 0xc084fc),
    ]))

    return groups


# -----------------------------------------------------------------------------
# All 3 Beards
# -----------------------------------------------------------------------------
def build_beard_groups():
    groups = [("NONE", [])]

    def add_mustache(fb):
        for d in (-1, 1):
            add_ellipsoid(fb, (d * 0.085, -0.06, 0.382), (0.105, 0.045, 0.05), slices=5, rings=2, rz=-d * 0.20)

    # 1: MUSTACHE (Barnaby!)
    m = FifoBuilder()
    add_mustache(m)
    groups.append(("MUSTACHE", [part(m, AVCOL_HAIR)]))

    # 2: GOATEE (Orin!)
    gt = FifoBuilder()
    add_mustache(gt)
    add_ellipsoid(gt, (0, -0.23, 0.32), (0.115, 0.115, 0.07), slices=5, rings=2)
    groups.append(("GOATEE", [part(gt, AVCOL_HAIR)]))

    # 3: FULL_BEARD (Garrick!)
    bd = FifoBuilder()
    add_mustache(bd)
    add_ellipsoid(bd, (0, -0.20, 0.22), (0.31, 0.24, 0.22), slices=6, rings=3)
    for d in (-1, 1):
        add_ellipsoid(bd, (d * 0.27, -0.14, 0.16), (0.13, 0.18, 0.14), slices=4, rings=2)
    groups.append(("FULL_BEARD", [part(bd, AVCOL_HAIR)]))

    return groups


# -----------------------------------------------------------------------------
# All 5 Earrings
# -----------------------------------------------------------------------------
def build_ear_groups():
    groups = [("NONE", [])]

    # 1: GOLD_HOOPS (Orin!)
    g = FifoBuilder()
    for d in (-1, 1):
        add_torus_band(g, (d * 0.435, -0.095, 0.02), 0.072, 0.018, segs=6, ry=math.pi * 0.5)
    groups.append(("GOLD_HOOPS", [part(g, AVCOL_FIXED, 0xf5c842, cull_back=0)]))

    # 2: PEARL_STUDS
    p = FifoBuilder()
    for d in (-1, 1):
        add_ellipsoid(p, (d * 0.432, -0.055, 0.02), (0.048, 0.048, 0.048), slices=4, rings=2)
    groups.append(("PEARL_STUDS", [part(p, AVCOL_FIXED, 0xfff8f0)]))

    # 3: STAR_DROPS (Lyra!)
    s = FifoBuilder()
    for d in (-1, 1):
        add_box(s, (d * 0.435, -0.14, 0.02), (0.075, 0.075, 0.075), rx=0.785, rz=0.785)
    groups.append(("STAR_DROPS", [part(s, AVCOL_FIXED, 0xf5c842)]))

    # 4: CROSS_DROPS
    c = FifoBuilder()
    for d in (-1, 1):
        add_box(c, (d * 0.435, -0.125, 0.02), (0.028, 0.14, 0.028))
        add_box(c, (d * 0.435, -0.105, 0.02), (0.028, 0.028, 0.09))
    groups.append(("CROSS_DROPS", [part(c, AVCOL_FIXED, 0xd8dee9)]))

    # 5: CRYSTAL_SHARDS
    l = FifoBuilder()
    r = FifoBuilder()
    add_box(l, (-0.435, -0.145, 0.02), (0.06, 0.15, 0.06), ry=0.785)
    add_box(r, ( 0.435, -0.145, 0.02), (0.06, 0.15, 0.06), ry=0.785)
    groups.append(("CRYSTAL_SHARDS", [part(l, AVCOL_FIXED, 0x38bdf8), part(r, AVCOL_FIXED, 0xf472b6)]))

    return groups


def fmt_u32(vals, indent="    ", per_line=8):
    return "\n".join(
        indent + ", ".join(f"0x{x:08x}u" for x in vals[i : i + per_line]) + ","
        for i in range(0, len(vals), per_line)
    )


def main():
    dl_blob = []
    part_draws = []

    def add_part(fb, color_src, rgb15, cull_back):
        words = fb.compile_words()
        off = len(dl_blob)
        dl_blob.extend(words)
        part_draws.append((off, len(words), color_src, cull_back, rgb15))

    def pack_groups(label, groups):
        out = []
        print(f"\n=== {label} ===")
        for name, parts in groups:
            first = len(part_draws)
            polys = 0
            for fb, csrc, rgb15, cb in parts:
                add_part(fb, csrc, rgb15, cb)
                polys += fb.poly_count()
            out.append((name, first, len(parts), polys))
            print(f"  {name:18s}: {len(parts)} draw(s), {polys:3d} polys")
        return out

    base_defs = [
        ("AV_BASE_BODY",   build_base_body(),   AVCOL_SKIN,   0x7FFF, 1),
        ("AV_BASE_HEAD",   build_base_head(),   AVCOL_SKIN,   0x7FFF, 1),
        ("AV_BASE_HAND",   build_base_hand(),   AVCOL_SKIN,   0x7FFF, 1),
        ("AV_BASE_RING",   build_base_ring(),   AVCOL_ACCENT, 0x7FFF, 0),
        ("AV_BASE_SHADOW", build_base_shadow(), AVCOL_FIXED,  0x0000, 0),
    ]
    print("=== BASE ===")
    base_first = len(part_draws)
    for name, fb, csrc, rgb15, cb in base_defs:
        add_part(fb, csrc, rgb15, cb)
        print(f"  {name:18s}: {fb.poly_count():3d} polys")

    hair_meta = pack_groups("HAIR", build_hair_groups())
    hat_meta = pack_groups("HATS", build_hat_groups())
    glass_meta = pack_groups("GLASSES", build_glass_groups())
    beard_meta = pack_groups("BEARDS", build_beard_groups())
    ear_meta = pack_groups("EARRINGS", build_ear_groups())

    print(f"\nTotal DL words: {len(dl_blob)} ({len(dl_blob) * 4} B), Total part draws: {len(part_draws)}")

    def emit_group_array(sym, meta):
        lines = [f"const AvatarGroupDef {sym}[{len(meta)}] = {{"]
        for name, first, cnt, polys in meta:
            lines.append(f"    {{ {first}, {cnt} }}, // {name} ({polys} polys)")
        lines.append("};\n")
        return "\n".join(lines)

    hpp = f"""#ifndef HCHAT_AVATAR_DATA_HPP
#define HCHAT_AVATAR_DATA_HPP

#include <nds.h>

enum AvBasePartId {{
    AV_BASE_BODY = 0,
    AV_BASE_HEAD = 1,
    AV_BASE_HAND = 2,
    AV_BASE_RING = 3,
    AV_BASE_SHADOW = 4,
    AV_BASE_COUNT = 5
}};

enum AvHairStyle {{
    AV_HAIR_NONE = 0,
    AV_HAIR_MALE_CURTAINS = 1,
    AV_HAIR_MALE_POMPADOUR = 2,
    AV_HAIR_MALE_FLUFFY = 3,
    AV_HAIR_MALE_TOPKNOT = 4,
    AV_HAIR_MALE_SPIKY = 5,
    AV_HAIR_LIBERTY_SPIKES = 6,
    AV_HAIR_FEMALE_PONYTAIL = 7,
    AV_HAIR_FEMALE_BUNS = 8,
    AV_HAIR_FEMALE_PIGTAILS = 9,
    AV_HAIR_BUZZ_CUT = 10,
    AV_HAIR_BOB_CUT = 11,
    AV_HAIR_LONG_FLOW = 12,
    AV_HAIR_AFRO = 13,
    AV_HAIR_MOHAWK = 14,
    AV_HAIR_SIDE_BRAID = 15,
    AV_HAIR_MESSY_BUN = 16,
    AV_HAIR_COUNT = 17
}};

enum AvEyeStyle {{
    AV_EYE_CLASSIC = 0,
    AV_EYE_SPARKLE = 1,
    AV_EYE_HAPPY = 2,
    AV_EYE_SLEEPY = 3,
    AV_EYE_WINK = 4,
    AV_EYE_COOL = 5,
    AV_EYE_ROUND = 6,
    AV_EYE_ANIME = 7,
    AV_EYE_LASHES = 8,
    AV_EYE_HEARTS = 9,
    AV_EYE_DETERMINED = 10,
    AV_EYE_GLASSES = 11,
    AV_EYE_KO = 12,
    AV_EYE_COUNT = 13
}};

enum AvMouthStyle {{
    AV_MOUTH_SMILE = 0,
    AV_MOUTH_GRIN = 1,
    AV_MOUTH_SMIRK = 2,
    AV_MOUTH_CAT = 3,
    AV_MOUTH_TONGUE = 4,
    AV_MOUTH_FANGS = 5,
    AV_MOUTH_FLAT = 6,
    AV_MOUTH_TINY_O = 7,
    AV_MOUTH_COUNT = 8
}};

enum AvBrowStyle {{
    AV_BROW_NONE = 0,
    AV_BROW_SOFT = 1,
    AV_BROW_THICK = 2,
    AV_BROW_ARCHED = 3,
    AV_BROW_ANGRY = 4,
    AV_BROW_WORRIED = 5,
    AV_BROW_COUNT = 6
}};

enum AvCheekStyle {{
    AV_CHEEK_NONE = 0,
    AV_CHEEK_BLUSH = 1,
    AV_CHEEK_FRECKLES = 2,
    AV_CHEEK_FACE_PAINT = 3,
    AV_CHEEK_COUNT = 4
}};

enum AvHatStyle {{
    AV_HAT_NONE = 0,
    AV_HAT_CAP = 1,
    AV_HAT_BEANIE = 2,
    AV_HAT_TOPHAT = 3,
    AV_HAT_CROWN = 4,
    AV_HAT_DEVIL_HORNS = 5,
    AV_HAT_ANGEL_HALO = 6,
    AV_HAT_HEADPHONES = 7,
    AV_HAT_WIZARD_HAT = 8,
    AV_HAT_CAT_EARS = 9,
    AV_HAT_VIKING_HELM = 10,
    AV_HAT_CELESTIAL_TIARA = 11,
    AV_HAT_COUNT = 12
}};

enum AvGlassesStyle {{
    AV_GLASS_NONE = 0,
    AV_GLASS_SUNGLASSES = 1,
    AV_GLASS_ROUND_GLASSES = 2,
    AV_GLASS_RECT_GLASSES = 3,
    AV_GLASS_STAR_SHADES = 4,
    AV_GLASS_VISOR = 5,
    AV_GLASS_MONOCLE = 6,
    AV_GLASS_AURORA_GOGGLES = 7,
    AV_GLASS_COUNT = 8
}};

enum AvBeardStyle {{
    AV_BEARD_NONE = 0,
    AV_BEARD_MUSTACHE = 1,
    AV_BEARD_GOATEE = 2,
    AV_BEARD_FULL_BEARD = 3,
    AV_BEARD_COUNT = 4
}};

enum AvEarringStyle {{
    AV_EAR_NONE = 0,
    AV_EAR_GOLD_HOOPS = 1,
    AV_EAR_PEARL_STUDS = 2,
    AV_EAR_STAR_DROPS = 3,
    AV_EAR_CROSS_DROPS = 4,
    AV_EAR_CRYSTAL_SHARDS = 5,
    AV_EAR_COUNT = 6
}};

enum AvatarColorSrc {{
    AVCOL_FIXED_RGB15 = 0,
    AVCOL_SKIN = 1,
    AVCOL_HAIR = 2,
    AVCOL_HAIR_BAND = 3,
    AVCOL_ACCENT = 4
}};

struct AvatarConfig {{
    u32 skinRgb;
    u32 hairRgb;
    u32 eyeRgb;
    u32 accentRgb;
    u8  hairStyle;
    u8  eyeStyle;
    u8  mouthStyle;
    u8  browStyle;
    u8  cheekStyle;
    u8  hatStyle;
    u8  glassesStyle;
    u8  beardStyle;
    u8  earringStyle;
    u8  bodyHeight100;
    u8  bodyWidth100;
}};

struct AvatarPartDraw {{
    u32 dlOffset;
    u16 dlWords;
    u8  colorSrc;
    u8  cullBack;
    u16 rgb15;
}};

struct AvatarGroupDef {{
    u16 firstDraw;
    u16 drawCount;
}};

extern const u32            AVATAR_DL_BLOB[{len(dl_blob)}];
extern const AvatarPartDraw AVATAR_PART_DRAWS[{len(part_draws)}];
extern const AvatarPartDraw AV_BASE_PARTS[AV_BASE_COUNT];
extern const AvatarGroupDef AV_HAIR_GROUPS[AV_HAIR_COUNT];
extern const AvatarGroupDef AV_HAT_GROUPS[AV_HAT_COUNT];
extern const AvatarGroupDef AV_GLASS_GROUPS[AV_GLASS_COUNT];
extern const AvatarGroupDef AV_BEARD_GROUPS[AV_BEARD_COUNT];
extern const AvatarGroupDef AV_EAR_GROUPS[AV_EAR_COUNT];

#endif
"""

    cpp = [
        '#include "avatar_data.hpp"\n',
        f"const u32 AVATAR_DL_BLOB[{len(dl_blob)}] = {{\n{fmt_u32(dl_blob)}\n}};\n",
        f"const AvatarPartDraw AVATAR_PART_DRAWS[{len(part_draws)}] = {{\n" + "\n".join(
            f"    {{ {off}u, {wc}, {csrc}, {cb}, 0x{rgb15:04x} }},"
            for (off, wc, csrc, cb, rgb15) in part_draws
        ) + "\n};\n",
        "const AvatarPartDraw AV_BASE_PARTS[AV_BASE_COUNT] = {\n" + "\n".join(
            f"    {{ {part_draws[base_first + i][0]}u, {part_draws[base_first + i][1]}, {part_draws[base_first + i][2]}, {part_draws[base_first + i][3]}, 0x{part_draws[base_first + i][4]:04x} }},"
            for i in range(len(base_defs))
        ) + "\n};\n",
        emit_group_array("AV_HAIR_GROUPS", hair_meta),
        emit_group_array("AV_HAT_GROUPS", hat_meta),
        emit_group_array("AV_GLASS_GROUPS", glass_meta),
        emit_group_array("AV_BEARD_GROUPS", beard_meta),
        emit_group_array("AV_EAR_GROUPS", ear_meta),
    ]

    with open(OUT_HPP, "w") as f:
        f.write(hpp)
    with open(OUT_CPP, "w") as f:
        f.write("\n".join(cpp))


if __name__ == "__main__":
    main()

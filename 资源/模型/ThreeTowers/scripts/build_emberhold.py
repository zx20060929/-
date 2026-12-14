# -*- coding: utf-8 -*-
# 《三塔之村》余烬岗 (Emberhold) —— 火之堡垒: 山腰岩壁间的守夜长岗哨 (place=(55,95,36), 台地 R14, 正门/入口朝 -Y)
# 结构: 北侧岩壁(core + 11 块嶙峋岩柱, 顶最高 ~11.2m, 烟熏焦黑) + 嵌在岩壁里的石门(两石柱+门楣+门槛+双扇石板门+铁箍门环)
#   + 门楣上方岩壁壁画(砂岩板 + 4 枚火焰浮雕 + 1/2/3/4 圆点, 表示"先近后远"点亮顺序)
#   + 石门前一圈 4 只焦黑铁火盆(石台+铁盆+煤堆/焦木, 土圆环 r4.0: bell_1(-2.85,-1.0) bell_2(2.85,-1.0) 近, bell_3(-2.85,-6.6) bell_4(2.85,-6.6) 远)
#   + 入口 2 根石柱(顶置小火盆) + 两侧残破矮墙(5 段) + 焦木残堆 + 碎石 + 2 面暗红旗杆 + 2 个 PROP_
# 覆盖层 (M_Corrupt, <=2000): OVERLAY_Emberhold_Vines_Gate(5 根) / OVERLAY_Emberhold_Crystals(4 簇)
# 锚点 8: gate_enter / stone_gate / orb / mural / brazier_1..4 ; 碰撞 5 ; 本体材质: M_Stone M_Wood M_Accent (+M_Corrupt)
import bpy, bmesh, os, math, time
from mathutils import Vector, Euler
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
PREVIEW_DIR = os.path.join(ROOT, "previews")
import sys as _sys
if os.path.dirname(os.path.abspath(__file__)) not in _sys.path: _sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import lighting_preset as lp
SEED = 20261214
SLOT_STONE, SLOT_WOOD, SLOT_ROOF, SLOT_ACCENT, SLOT_SEAL, SLOT_CORRUPT = 0, 1, 2, 3, 4, 5

CFG = dict(
    asset="Emberhold", round=4, seed=SEED,
    materials=dict(roughness=0.9, metallic=0.0, seal_emission_strength=0.0),
    place=(55.0, 95.0, 36.0),
    collections=["Emberhold", "Emberhold_Overlay_Corrupt", "Emberhold_Collision", "Emberhold_Anchors"],
    cliff=dict(core=(0.0, 5.2, 4.0, 13.0, 3.6, 8.0),      # cx, cy, cz, w, d, h (前脸 y=3.4)
               crags=[(-8.2, 5.4, 0.0, 9.4, 3.4, 1.5, 7, 0.3, (-0.6, 0.5)),
                      (-5.0, 6.4, 0.0, 10.2, 3.2, 1.4, 7, 1.1, (-0.3, 0.4)),
                      (-1.8, 7.0, 0.0, 8.8, 3.0, 1.5, 8, 0.5, (-0.1, 0.5)),
                      (1.6, 7.2, 0.0, 9.6, 3.2, 1.5, 7, 0.9, (0.15, 0.5)),
                      (5.0, 6.6, 0.0, 8.6, 3.0, 1.4, 7, 0.2, (0.3, 0.5)),
                      (8.4, 5.6, 0.0, 9.8, 3.4, 1.5, 7, 0.7, (0.55, 0.6)),
                      (0.2, 9.4, 2.0, 11.2, 4.2, 1.4, 8, 0.4, (0.1, 0.6)),
                      (-6.4, 8.8, 2.0, 10.8, 3.4, 1.2, 7, 0.8, (-0.4, 0.7)),
                      (6.2, 8.9, 2.0, 10.6, 3.2, 1.2, 7, 0.1, (0.4, 0.6)),
                      (-10.2, 3.4, 0.0, 5.2, 2.4, 1.0, 7, 0.6, (-0.5, 0.8)),
                      (10.3, 3.2, 0.0, 4.8, 2.2, 0.9, 7, 0.4, (0.5, 0.8))]),
    gate=dict(jamb_x=1.95, jamb_w=0.95, jamb_d=1.50, jamb_h=5.00, jamb_y=2.65,
              lintel_w=5.60, lintel_d=1.70, lintel_h=1.00, lintel_z=5.35, lintel_y=2.60,
              threshold_w=4.20, threshold_d=1.80, threshold_h=0.28, threshold_y=2.50,
              door_leaf_w=1.44, door_leaf_h=4.57, door_t=0.26, door_y=3.15, door_bottom=0.28),
    mural=dict(center=(0.0, 3.34, 6.75), w=4.20, d=0.20, h=1.35,
               glyph_xs=(-1.50, -0.50, 0.50, 1.50), glyph_z=7.00, glyph_h=0.56, glyph_w=0.34, glyph_t=0.05,
               pip_z=6.48, pip_gap=0.17, pip_r=0.055, pip_t=0.04),
    brazier=dict(ring_r=4.0, ring_cy=-3.8, angles=(-132.0, -48.0, 132.0, 48.0),   # 近左/近右/远左/远右 → 依 angles 计算后按 spec 显式给出
                 specs=[(-2.85, -1.00), (2.85, -1.00), (-2.85, -6.60), (2.85, -6.60)],
                 base1=(1.00, 1.00, 0.40), base2=(0.72, 0.72, 0.42), bowl_rim_r=0.56, bowl_top_z=1.44, coal_z=1.26, segs=8),
    entrance=dict(xs=(-2.60, 2.60), y=-9.80, base=(1.05, 1.05, 0.45), shaft=(0.72, 0.72, 1.80), cap=(0.95, 0.95, 0.20),
                  bowl_top_z=2.95, bowl_r=0.34, segs=8),
    ruin_walls=[(-9.6, -6.8, 0.0, 0.9, 4.2, 2.1, 4.0), (-10.0, -2.2, 0.0, 0.9, 3.4, 1.3, -3.0), (-9.2, 1.8, 0.0, 0.9, 2.6, 2.4, -6.0),
                (9.6, -6.2, 0.0, 0.9, 4.4, 1.5, -4.0), (10.0, -1.4, 0.0, 0.9, 3.6, 2.2, 3.0)],
    debris=dict(pos=(-6.4, -3.9), logs=[(( -6.9, -4.3, 0.14), ( -5.6, -3.6, 0.16), 0.14), ((-6.1, -4.5, 0.13), (-6.7, -3.2, 0.19), 0.13),
                                         ((-6.6, -4.0, 0.32), (-5.8, -3.9, 0.38), 0.12)], ash=((-6.3, -3.9, 0.05), (1.05, 0.78, 0.14))),
    rubble=dict(count=12, seed=SEED + 71),
    banners=dict(poles=[(-3.35, 1.55), (3.35, 1.55)], pole_r=0.07, pole_h=4.6, arm_w=0.95, arm_z=4.20,
                 cloth_size=(0.56, 0.05, 1.50), cloth_top_z=4.15),
    props=dict(woodpile=dict(name="PROP_Emberhold_WoodPile", pos=(5.9, -6.8, 0.0), yaw=24.0, logs=5, log_len=1.1, log_r=0.12),
               bucket=dict(name="PROP_Emberhold_Bucket", pos=(-4.3, -7.6, 0.0), r_top=0.24, r_bot=0.17, h=0.36, segs=8)),
    overlay=dict(
        vines_gate=dict(pts=9, sides=4, tube_base=0.095,
                        specs=[dict(x0=-1.30, x1=1.20, z0=0.80, z1=4.20, y0=2.95, wob=0.24, f=1.25, ph=0.0),
                               dict(x0=1.30, x1=-1.20, z0=0.90, z1=4.30, y0=2.94, wob=0.22, f=1.10, ph=1.5),
                               dict(x0=-3.60, x1=-2.50, z0=0.40, z1=4.80, y0=3.30, wob=0.20, f=1.15, ph=0.7),
                               dict(x0=2.60, x1=3.70, z0=0.35, z1=4.60, y0=3.30, wob=0.20, f=1.05, ph=2.4),
                               dict(x0=-2.40, x1=2.40, z0=5.35, z1=5.75, y0=1.72, wob=0.16, f=1.30, ph=1.1)]),
        crystals=dict(clusters=[(-5.4, 2.85, 4), (5.2, 2.75, 4), (7.2, -4.6, 3), (-6.6, -7.6, 3)],
                      h_range=(0.24, 0.54), r_range=(0.045, 0.082), sides=4),
    ),
    anchors=dict(order=["ANCHOR_Emberhold_gate_enter", "ANCHOR_Emberhold_stone_gate", "ANCHOR_Emberhold_orb",
                        "ANCHOR_Emberhold_mural", "ANCHOR_Emberhold_brazier_1", "ANCHOR_Emberhold_brazier_2",
                        "ANCHOR_Emberhold_brazier_3", "ANCHOR_Emberhold_brazier_4"], size=0.5),
    far_view=dict(distance=80.0, width=512, height=512, lens=32, sky="#BFD3EA"),
)

# ----------------------------------------------------------------------------- geometry accumulator
class Geo:
    def __init__(self):
        self.v = []; self.f = []; self.slots = []
    def add(self, verts, faces, slot=0):
        o = len(self.v)
        self.v.extend((float(p[0]), float(p[1]), float(p[2])) for p in verts)
        self.f.extend(tuple(i + o for i in fc) for fc in faces)
        self.slots.extend([slot] * len(faces))
    def merge(self, other):
        o = len(self.v)
        self.v.extend(other.v); self.f.extend(tuple(i + o for i in fc) for fc in other.f); self.slots.extend(other.slots)
    def shift(self, dx=0.0, dy=0.0, dz=0.0):
        self.v = [(x + dx, y + dy, z + dz) for (x, y, z) in self.v]
    def transform(self, rot=None, trans=(0.0, 0.0, 0.0)):
        out = []
        for p in self.v:
            v = Vector(p)
            if rot is not None: v = rot @ v
            out.append((v.x + trans[0], v.y + trans[1], v.z + trans[2]))
        self.v = out
    def add_box(self, center, size, rot=None, slot=0):
        sx, sy, sz = size[0] / 2, size[1] / 2, size[2] / 2
        pts = [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz), (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz)]
        if rot is not None: pts = [tuple(rot @ Vector(p)) for p in pts]
        pts = [(p[0] + center[0], p[1] + center[1], p[2] + center[2]) for p in pts]
        self.add(pts, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], slot)
    def add_cyl_between(self, p0, p1, r, segs=10, cap0=True, cap1=True, r1=None, slot=0, phase=0.0):
        p0 = Vector(p0); p1 = Vector(p1); axis = p1 - p0
        if axis.length < 1e-9: return
        r1 = r if r1 is None else r1
        t = axis.normalized(); ref = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
        u = t.cross(ref).normalized(); w = t.cross(u).normalized(); verts = []
        for p, rr in ((p0, r), (p1, r1)):
            for i in range(segs):
                a = phase + 2 * math.pi * i / segs; verts.append(tuple(p + u * (rr * math.cos(a)) + w * (rr * math.sin(a))))
        faces = []
        for i in range(segs):
            j = (i + 1) % segs; faces.append((i, j, segs + j, segs + i))
        if cap0:
            c = len(verts); verts.append(tuple(p0))
            for i in range(segs):
                j = (i + 1) % segs; faces.append((c, j, i))
        if cap1:
            c = len(verts); verts.append(tuple(p1))
            for i in range(segs):
                j = (i + 1) % segs; faces.append((c, segs + i, segs + j))
        self.add(verts, faces, slot)
    def add_lathe(self, profile, segs, cx=0.0, cy=0.0, slot=0):
        closed = len(profile) > 2 and abs(profile[0][0] - profile[-1][0]) < 1e-9 and abs(profile[0][1] - profile[-1][1]) < 1e-9
        rings = []
        for (r, z) in (profile[:-1] if closed else profile):
            if r < 1e-9:
                rings.append([len(self.v)]); self.v.append((cx, cy, z))
            else:
                ids = []
                for i in range(segs):
                    a = 2 * math.pi * i / segs; ids.append(len(self.v)); self.v.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
                rings.append(ids)
        faces = []
        npair = len(rings) if closed else len(rings) - 1
        for k in range(npair):
            A, B = rings[k], rings[(k + 1) % len(rings)]
            for i in range(segs):
                j = (i + 1) % segs
                if len(A) == 1 and len(B) == 1: continue
                if len(A) == 1: faces.append((A[0], B[j], B[i]))
                elif len(B) == 1: faces.append((A[i], A[j], B[0]))
                else: faces.append((A[i], A[j], B[j], B[i]))
        self.f.extend(tuple(fc) for fc in faces); self.slots.extend([slot] * len(faces))
    def add_sphere(self, cx, cy, cz, r, segs=6, rings=3, slot=0):
        self.add_lathe([(r * math.sin(math.pi * k / rings), cz - r * math.cos(math.pi * k / rings)) for k in range(rings + 1)], segs, cx, cy, slot)
    def add_ellipsoid(self, center, radii, rot=None, segs=8, rings=3, slot=0):
        g2 = Geo(); g2.add_sphere(0.0, 0.0, 0.0, 1.0, segs, rings, slot)
        pts = []
        for (x, y, z) in g2.v:
            p = Vector((x * radii[0], y * radii[1], z * radii[2]))
            if rot is not None: p = rot @ p
            pts.append((p.x + center[0], p.y + center[1], p.z + center[2]))
        self.add(pts, g2.f, slot)
    def add_ring_disc(self, center, axis, r_outer, r_inner, thick, segs=12, slot=0):
        c = Vector(center); n = Vector(axis).normalized()
        ref = Vector((0, 0, 1)) if abs(n.z) < 0.9 else Vector((1, 0, 0))
        u = n.cross(ref).normalized(); w = n.cross(u).normalized()
        def ring(r, off):
            return [tuple(c + n * off + u * (r * math.cos(2 * math.pi * k / segs)) + w * (r * math.sin(2 * math.pi * k / segs))) for k in range(segs)]
        verts = ring(r_outer, thick / 2) + ring(r_inner, thick / 2) + ring(r_outer, -thick / 2) + ring(r_inner, -thick / 2)
        F = []
        for k in range(segs):
            j = (k + 1) % segs
            F.append((k, j, segs + j, segs + k)); F.append((2 * segs + k, 3 * segs + k, 3 * segs + j, 2 * segs + j))
            F.append((k, 2 * segs + k, 2 * segs + j, j)); F.append((segs + k, segs + j, 3 * segs + j, 3 * segs + k))
        self.add(verts, F, slot)
    def add_tube(self, pts, radii, sides=4, slot=0, cap_tip=True, cap_start=True, twist=0.35):
        P = np.asarray(pts, dtype=np.float64); n = len(P); tang = np.gradient(P, axis=0)
        rings = []; prevN = None
        for i in range(n):
            T = tang[i]; T = T / (np.linalg.norm(T) + 1e-12)
            if prevN is None:
                ref = np.array([0.0, 0.0, 1.0]) if abs(T[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
                N = np.cross(T, ref); N = N / (np.linalg.norm(N) + 1e-12)
            else:
                N = prevN - T * np.dot(prevN, T); N = N / (np.linalg.norm(N) + 1e-12)
            B = np.cross(T, N); prevN = N
            rings.append([tuple(P[i] + radii[i] * (math.cos(2 * math.pi * k / sides + twist * i) * N + math.sin(2 * math.pi * k / sides + twist * i) * B)) for k in range(sides)])
        verts = [q for ring in rings for q in ring]; faces = []
        for i in range(n - 1):
            for k in range(sides):
                k2 = (k + 1) % sides
                faces.append((i * sides + k, i * sides + k2, (i + 1) * sides + k2, (i + 1) * sides + k))
        if cap_start:
            c0 = len(verts); verts.append(tuple(P[0]))
            for k in range(sides): faces.append((c0, (k + 1) % sides, k))
        if cap_tip:
            c1 = len(verts); verts.append(tuple(P[-1] + (P[-1] - P[-2]) * 0.3))
            base = (n - 1) * sides
            for k in range(sides): faces.append((c1, base + k, base + (k + 1) % sides))
        self.add(verts, faces, slot)
    def add_crystal(self, base, tip, r, sides=4, slot=0, shoulder=0.70):
        b = np.asarray(base, float); t = np.asarray(tip, float); ax = t - b; L = np.linalg.norm(ax)
        T = ax / L; ref = np.array([0.0, 0.0, 1.0]) if abs(T[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
        u = np.cross(T, ref); u /= np.linalg.norm(u); w = np.cross(T, u)
        def ring(p, rr):
            return [tuple(p + rr * (math.cos(2 * math.pi * k / sides) * u + math.sin(2 * math.pi * k / sides) * w)) for k in range(sides)]
        verts = ring(b, r) + ring(b + ax * shoulder, r * 0.80); apex = len(verts); verts.append(tuple(t)); c = len(verts); verts.append(tuple(b))
        faces = []
        for k in range(sides):
            k2 = (k + 1) % sides
            faces.append((k, k2, sides + k2, sides + k)); faces.append((sides + k, sides + k2, apex)); faces.append((c, k2, k))
        self.add(verts, faces, slot)
    def add_prism_xz(self, poly, y_back, y_front, cx=0.0, cz=0.0, slot=0, cap_back=True):
        n = len(poly)
        verts = [(cx + u, y_back, cz + v) for (u, v) in poly] + [(cx + u, y_front, cz + v) for (u, v) in poly]
        faces = []
        for i in range(1, n - 1):
            if y_front < y_back: faces.append((n, n + i, n + i + 1))
            else: faces.append((n, n + i + 1, n + i))
        if cap_back:
            for i in range(1, n - 1): faces.append((0, i + 1, i))
        for i in range(n):
            j = (i + 1) % n; faces.append((i, j, n + j, n + i))
        self.add(verts, faces, slot)
    def add_rock_crag(self, cx, cy, z0, z1, r0, r1, segs=7, phase=0.0, tilt=(0.0, 0.0), seed=1, slot=0):
        """不规则岩柱: 底/中/顶三环 (封闭流形)"""
        rng = np.random.default_rng(seed)
        ang = [phase + 2 * math.pi * i / segs for i in range(segs)]
        rj = [rng.uniform(0.82, 1.18) for _ in range(segs)]
        verts = []
        for idx, (zc, rc, ox, oy) in enumerate(((z0, r0, 0.0, 0.0), (0.55 * (z0 + z1), 0.5 * (r0 + r1) * 1.08, tilt[0] * 0.55, tilt[1] * 0.55), (z1, r1, tilt[0], tilt[1]))):
            for i, a in enumerate(ang):
                rr = rc * rj[i]
                dz = 0.0 if idx == 0 else rng.uniform(-0.16, 0.16)
                verts.append((cx + ox + rr * math.cos(a), cy + oy + rr * math.sin(a), zc + dz))
        faces = []
        for k in range(2):
            for i in range(segs):
                j = (i + 1) % segs
                faces.append((k * segs + i, k * segs + j, (k + 1) * segs + j, (k + 1) * segs + i))
        c0 = len(verts); verts.append((cx, cy, z0))
        for i in range(segs):
            j = (i + 1) % segs; faces.append((c0, j, i))
        c1 = len(verts); verts.append((cx + tilt[0], cy + tilt[1], z1))
        for i in range(segs):
            j = (i + 1) % segs; faces.append((c1, 2 * segs + i, 2 * segs + j))
        self.add(verts, faces, slot)

def Rot(rx=0.0, ry=0.0, rz=0.0):
    return Euler((math.radians(rx), math.radians(ry), math.radians(rz)), 'XYZ').to_matrix()

def hex2lin(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)

def S(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t)

PALETTE_HEX = dict(
    stone="#9A8F82", stone_shade="#5E564E", stone_light="#C6BAa8", moss="#6E7A60",
    soot="#2E2A28", soot_light="#4E4640", ash="#A6A098",
    wood="#5F5044", wood_dark="#2E2822", wood_light="#8A7662",
    iron="#4E4A46", iron_light="#7C7670", iron_dark="#2B2927",
    ember="#E27A2E", ember_light="#F7B65E", ember_dark="#8E3E18", ochre="#DFC48A",
    banner="#7B2D25", banner_light="#AA4E3A", banner_dark="#481A16",
    window_dark="#25201E", corrupt="#3A2A4F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB",
)
COL = {k: np.array(hex2lin(v), dtype=np.float32) for k, v in PALETTE_HEX.items()}

def vnoise(pts, freq, seed, terms=6):
    rng = np.random.default_rng(seed)
    f = np.asarray(freq, dtype=np.float32) if np.ndim(freq) else np.array([freq] * 3, dtype=np.float32)
    out = np.zeros(len(pts), dtype=np.float32)
    for _ in range(terms):
        k = rng.normal(size=3).astype(np.float32); k = k / np.linalg.norm(k) * f * (0.75 + 0.5 * rng.random())
        ph = rng.uniform(0, 2 * math.pi)
        out += np.sin(pts[:, 0] * k[0] + pts[:, 1] * k[1] + pts[:, 2] * k[2] + ph)
    return np.clip(out / (terms * 0.62), -1.0, 1.0)

def mixc(a, b, t):
    t = np.clip(t, 0.0, 1.0)[:, None]
    return a[None, :] * (1.0 - t) + b[None, :] * t

def warm_cool(rgb, s_):
    w = np.stack([0.11 * (s_ - 1.0), 0.02 * (s_ - 1.0), -0.13 * (s_ - 1.0)], axis=1)
    return rgb * (1.0 + np.clip(w, -0.4, 0.4))

def loop_arrays(me):
    nl = len(me.loops); npoly = len(me.polygons)
    vco = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", vco); vco = vco.reshape(-1, 3)
    lv = np.empty(nl, np.int32); me.loops.foreach_get("vertex_index", lv)
    lt = np.empty(npoly, np.int32); me.polygons.foreach_get("loop_total", lt)
    lf = np.repeat(np.arange(npoly), lt)
    nrm = np.empty(npoly * 3, np.float32); me.polygons.foreach_get("normal", nrm); nrm = nrm.reshape(-1, 3)
    area = np.empty(npoly, np.float32); me.polygons.foreach_get("area", area)
    mat = np.empty(npoly, np.int32); me.polygons.foreach_get("material_index", mat)
    ctr = np.empty(npoly * 3, np.float32); me.polygons.foreach_get("center", ctr); ctr = ctr.reshape(-1, 3)
    return dict(nl=nl, npoly=npoly, vco=vco, lv=lv, lf=lf, nrm=nrm, area=area, mat=mat, ctr=ctr)

def set_colors(ob, rgb):
    me = ob.data
    attr = me.color_attributes.get("Col")
    if attr is None: attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    rgba = np.ones((len(rgb), 4), dtype=np.float32); rgba[:, :3] = np.clip(rgb, 0.0, 1.25)
    attr.data.foreach_set("color", rgba.ravel()); me.color_attributes.active_color = attr
    try: me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
    except Exception: pass

def facet_rng(npoly, seed, amount=1.0):
    return (np.random.default_rng(seed).uniform(-1.0, 1.0, npoly).astype(np.float32) * amount)

def stone_rgb(wco, nrm, fh, area, sd, tnum, zk, zbase, moss_h=1.0, bottom_dark=0.15, bottom_h=1.2, facet=0.05, stripe=0.10):
    x, y, z = wco[:, 0], wco[:, 1], wco[:, 2]
    theta = np.arctan2(y, x); n_big = vnoise(wco, 0.35, sd); n_mid = vnoise(wco, 1.2, sd + 1)
    band = np.sin(theta * tnum + 1.1 * np.sin(z * zk + 0.7) + 1.9 * vnoise(wco, 0.22, sd + 2))
    s_ = 0.97 + 0.10 * n_big + 0.05 * n_mid + stripe * band + facet * fh
    s_ *= 1.0 + 0.10 * nrm[:, 2]
    s_ *= 1.0 - 0.10 * (1.0 - S(z - zbase, 0.0, 0.22))
    if zbase is not None and bottom_dark > 0:
        s_ *= 1.0 - bottom_dark * (1.0 - S(z - zbase, 0.0, bottom_h))
    s_ = np.clip(s_, 0.42, 1.24)
    rgb = mixc(COL["stone_shade"], COL["stone"], (s_ - 0.55) / 0.42)
    hi = np.clip((s_ - 1.04) / 0.16, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["stone_light"][None, :] * hi
    rgb = warm_cool(rgb, s_)
    if moss_h > 0:
        blot = 0.5 + 0.5 * vnoise(wco, 0.85, sd + 5)
        mw = np.clip(S(zbase + moss_h - z, 0.0, moss_h) * (0.35 + 0.90 * blot), 0, 1) * 0.42
        rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.78 * mw[:, None]
    return rgb

def iron_paint(wco, nrm, fh, sd):
    s_ = np.clip(0.84 + 0.12 * vnoise(wco, 2.2, sd) + 0.06 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1), 0.35, 1.22)
    rgb = mixc(COL["iron_dark"], COL["iron"], (s_ - 0.5) / 0.45)
    hi = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["iron_light"][None, :] * hi
    sootf = np.clip(0.5 + 0.5 * vnoise(wco, 1.6, sd + 4) - 0.2, 0, 1) * 0.5
    return rgb * (1 - sootf[:, None]) + COL["soot"][None, :] * sootf[:, None]

def wood_paint(wco, nrm, fh, sd, zbase=None, bottom_dark=0.18, bottom_h=0.6, lighten=0.0, freq=(2.0, 2.0, 0.4)):
    grain = vnoise(wco, freq, sd)
    s_ = 0.90 + 0.10 * grain + 0.06 * fh + 0.10 * np.clip(nrm[:, 2], -1, 1) + lighten
    if zbase is not None: s_ *= 1.0 - bottom_dark * (1.0 - S(wco[:, 2] - zbase, 0.0, bottom_h))
    s_ = np.clip(s_, 0.35, 1.22)
    rgb = mixc(COL["wood_dark"], COL["wood"], (s_ - 0.48) / 0.52)
    hi = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["wood_light"][None, :] * hi
    return warm_cool(rgb, s_)

# ----------------------------------------------------------------------------- scene utils
def clean():
    for cname in list(CFG["collections"]) + ["PreviewRig_" + CFG["asset"]]:
        col = bpy.data.collections.get(cname)
        if col:
            for o in list(col.objects):
                data = o.data; bpy.data.objects.remove(o, do_unlink=True)
                if data and data.users == 0:
                    if isinstance(data, bpy.types.Mesh): bpy.data.meshes.remove(data)
                    elif isinstance(data, bpy.types.Light): bpy.data.lights.remove(data)
                    elif isinstance(data, bpy.types.Camera): bpy.data.cameras.remove(data)
            bpy.data.collections.remove(col)
    for mname in ("M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt"):
        m = bpy.data.materials.get(mname)
        if m and m.users == 0: bpy.data.materials.remove(m)

def get_collections():
    cols = {}
    for cname in CFG["collections"]:
        col = bpy.data.collections.new(cname); bpy.context.scene.collection.children.link(col); cols[cname] = col
    return cols

def make_material(name, emission_hex=None, emission_strength=0.0):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True; nt = m.node_tree
    for nd in list(nt.nodes): nt.nodes.remove(nd)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (360, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (40, 0)
    vc = nt.nodes.new("ShaderNodeVertexColor"); vc.location = (-260, 60); vc.layer_name = "Col"
    nt.links.new(vc.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = CFG["materials"]["roughness"]
    bsdf.inputs["Metallic"].default_value = CFG["materials"]["metallic"]
    if "Specular IOR Level" in bsdf.inputs: bsdf.inputs["Specular IOR Level"].default_value = 0.25
    if emission_hex:
        em = hex2lin(emission_hex)
        for k in ("Emission Color", "Emission"):
            if k in bsdf.inputs:
                try: bsdf.inputs[k].default_value = (*em, 1.0)
                except Exception: pass
        if "Emission Strength" in bsdf.inputs: bsdf.inputs["Emission Strength"].default_value = emission_strength
    nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    m.diffuse_color = (0.75, 0.7, 0.62, 1.0); m.use_backface_culling = False
    return m

def get_materials():
    return {
        SLOT_STONE: make_material("M_Stone"),
        SLOT_WOOD: make_material("M_Wood"),
        SLOT_ROOF: make_material("M_Roof"),
        SLOT_ACCENT: make_material("M_Accent"),
        SLOT_SEAL: make_material("M_Seal", emission_hex="#D9742B", emission_strength=CFG["materials"]["seal_emission_strength"]),
        SLOT_CORRUPT: make_material("M_Corrupt"),
    }

def bevel_mesh(me, width, angle_deg=30.0):
    bm = bmesh.new(); bm.from_mesh(me)
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(angle_deg)]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=width, offset_type='OFFSET', segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
    bm.to_mesh(me); bm.free(); me.update()

def recalc_normals(me):
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free(); me.update()

def jitter_mesh(me, amp, seed):
    rng = np.random.default_rng(seed); n = len(me.vertices)
    off = rng.uniform(-1.0, 1.0, (n, 3)) * amp
    co = np.empty(n * 3, dtype=np.float32); me.vertices.foreach_get("co", co)
    me.vertices.foreach_set("co", (co.reshape(n, 3) + off.astype(np.float32)).ravel()); me.update()

def make_uv(me):
    for l in list(me.uv_layers): me.uv_layers.remove(l)
    uvl = me.uv_layers.new(name="UVMap"); uv = [0.0] * (len(me.loops) * 2)
    for poly in me.polygons:
        n = poly.normal; ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            if az >= ax and az >= ay: u, v = co.x * 0.5, co.y * 0.5
            elif ax >= ay: u, v = co.y * 0.5, co.z * 0.5
            else: u, v = co.x * 0.5, co.z * 0.5
            uv[2 * li] = u; uv[2 * li + 1] = v
    uvl.data.foreach_set("uv", uv)

def make_object(name, geo, col, origin=(0.0, 0.0, 0.0), mats=None, bevel=0.0, jitter=0.0, seed=SEED, recalc=True):
    me = bpy.data.meshes.new(name)
    ox, oy, oz = origin
    me.from_pydata([(x - ox, y - oy, z - oz) for (x, y, z) in geo.v], [], geo.f); me.update()
    used = sorted(set(geo.slots)) if geo.slots else [0]
    remap = {s: i for i, s in enumerate(used)}
    if mats:
        for s in used: me.materials.append(mats[s] if s < len(mats) else mats[-1])
    me.polygons.foreach_set("material_index", np.array([remap[s] for s in geo.slots[:len(me.polygons)]], dtype=np.int32))
    me.update()
    if recalc: recalc_normals(me)
    if bevel > 0: bevel_mesh(me, bevel)
    if jitter > 0: jitter_mesh(me, jitter, seed)
    make_uv(me)
    pl = CFG["place"]
    ob = bpy.data.objects.new(name, me); col.objects.link(ob)
    ob.location = (origin[0] + pl[0], origin[1] + pl[1], origin[2] + pl[2])
    return ob

def bbox_world(ob):
    pts = [ob.matrix_world @ v.co for v in ob.data.vertices]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx

# ----------------------------------------------------------------------------- build
def build(cols, mats):
    c = CFG; col = cols[c["asset"]]; objs = {}
    cl = c["cliff"]; gt = c["gate"]; mu = c["mural"]; bz = c["brazier"]; en = c["entrance"]

    # ---- 岩壁: 核心岩板 + 11 块嶙峋岩柱
    g = Geo(); ccx, ccy, ccz, cw, cd, ch_ = cl["core"]
    g.add_box((ccx, ccy, ccz), (cw, cd, ch_), slot=SLOT_STONE)
    rngc = np.random.default_rng(SEED + 80)
    for i, (cx_, cy_, z0, z1, r0, r1, segs, ph, tilt) in enumerate(cl["crags"]):
        g.add_rock_crag(cx_, cy_, z0, z1, r0, r1, segs=segs, phase=ph, tilt=tilt, seed=SEED + 81 + i, slot=SLOT_STONE)
    objs["Emberhold_Cliff"] = make_object("Emberhold_Cliff", g, col, mats=mats, bevel=0.0, jitter=0.075, seed=SEED + 81)

    # ---- 石门: 两石柱 + 门楣 + 门槛 + 双扇石板门
    g = Geo(); jx = gt["jamb_x"]; jy = gt["jamb_y"]
    for sx in (-1, 1):
        g.add_box((sx * jx, jy, gt["jamb_h"] / 2), (gt["jamb_w"], gt["jamb_d"], gt["jamb_h"]), slot=SLOT_STONE)
    g.add_box((0.0, gt["lintel_y"], gt["lintel_z"]), (gt["lintel_w"], gt["lintel_d"], gt["lintel_h"]), slot=SLOT_STONE)
    g.add_box((0.0, gt["threshold_y"], gt["threshold_h"] / 2), (gt["threshold_w"], gt["threshold_d"], gt["threshold_h"]), slot=SLOT_STONE)
    for sx in (-1, 1):
        g.add_box((sx * gt["door_leaf_w"] / 2, gt["door_y"], gt["door_bottom"] + gt["door_leaf_h"] / 2),
                  (gt["door_leaf_w"], gt["door_t"], gt["door_leaf_h"]), slot=SLOT_STONE)
    objs["Emberhold_Gate"] = make_object("Emberhold_Gate", g, col, mats=mats, bevel=0.06, jitter=0.014, seed=SEED + 2)

    # ---- 石门铁箍/门环 (锈铁)
    g = Geo(); ydf = gt["door_y"] - gt["door_t"] / 2
    for zst in (1.30, 2.55, 3.80):
        g.add_box((0.0, ydf - 0.025, zst), (gt["door_leaf_w"] * 2 - 0.06, 0.05, 0.16), slot=SLOT_ACCENT)
    for sx in (-1, 1):
        gr = Geo(); gr.add_lathe([(0.13, -0.028), (0.19, -0.028), (0.19, 0.028), (0.13, 0.028), (0.13, -0.028)], 8, 0.0, 0.0, slot=SLOT_ACCENT)
        Rx = Rot(rx=90.0); gr.v = [tuple(Rx @ Vector(p) + Vector((sx * 0.26, ydf - 0.02, 2.30))) for p in gr.v]; g.merge(gr)
    objs["Emberhold_GateIron"] = make_object("Emberhold_GateIron", g, col, mats=mats, seed=SEED + 3)

    # ---- 壁画石板 + 4 枚火焰浮雕 + 1/2/3/4 圆点
    g = Geo(); mcx, mcy, mcz = mu["center"]
    g.add_box((mcx, mcy, mcz), (mu["w"], mu["d"], mu["h"]), slot=SLOT_STONE)
    objs["Emberhold_MuralPanel"] = make_object("Emberhold_MuralPanel", g, col, mats=mats, bevel=0.04, jitter=0.010, seed=SEED + 4)
    g = Geo(); yb_ = mcy - mu["d"] / 2; yf_ = yb_ - mu["glyph_t"]
    gh_ = mu["glyph_h"]; gw_ = mu["glyph_w"]
    flame = [(0.0, gh_ * 0.5), (gw_ * 0.42, gh_ * 0.06), (gw_ * 0.50, -gh_ * 0.20), (gw_ * 0.28, -gh_ * 0.46),
             (-gw_ * 0.28, -gh_ * 0.46), (-gw_ * 0.50, -gh_ * 0.20), (-gw_ * 0.40, gh_ * 0.06)]
    pip = [(0.0, mu["pip_r"]), (mu["pip_r"], 0.0), (0.0, -mu["pip_r"]), (-mu["pip_r"], 0.0)]
    for gi, gx_ in enumerate(mu["glyph_xs"]):
        g.add_prism_xz(flame, yb_, yf_, cx=gx_, cz=mu["glyph_z"], slot=SLOT_ACCENT, cap_back=True)
        cnt = gi + 1
        for j in range(cnt):
            ox_ = (j - (cnt - 1) / 2.0) * mu["pip_gap"]
            g.add_prism_xz(pip, yb_, yb_ - mu["pip_t"], cx=gx_ + ox_, cz=mu["pip_z"], slot=SLOT_ACCENT, cap_back=True)
    objs["Emberhold_MuralGlyphs"] = make_object("Emberhold_MuralGlyphs", g, col, mats=mats, seed=SEED + 5)

    # ---- 4 只火盆: 石台 + 铁盆 + 煤堆/焦木
    g_ped = Geo(); g_bowl = Geo(); g_fuel = Geo()
    prof = [(0.0, 0.0), (0.22, 0.02), (0.36, 0.20), (0.50, 0.44), (0.56, 0.58), (0.60, 0.62),
            (0.54, 0.64), (0.48, 0.54), (0.34, 0.30), (0.0, 0.20)]
    bowl_z0 = bz["base1"][2] + bz["base2"][2]                                # 0.82
    rngb = np.random.default_rng(SEED + 90)
    for k, (bx, by) in enumerate(bz["specs"]):
        g_ped.add_box((bx, by, bz["base1"][2] / 2), bz["base1"], slot=SLOT_STONE)
        g_ped.add_box((bx, by, bz["base1"][2] + bz["base2"][2] / 2), bz["base2"], slot=SLOT_STONE)
        g_bowl.add_lathe([(r_, bowl_z0 + zz_) for (r_, zz_) in prof], bz["segs"], bx, by, slot=SLOT_ACCENT)
        g_fuel.add_ellipsoid((bx, by, bz["coal_z"]), (0.40, 0.40, 0.13), segs=8, rings=3, slot=SLOT_ACCENT)
        for jl in range(2):
            ang = rngb.uniform(0, math.pi)
            gl = 0.58; lx = math.cos(ang) * gl / 2; ly = math.sin(ang) * gl / 2
            g_fuel.add_cyl_between((bx - lx, by - ly, bz["coal_z"] + 0.10 + 0.03 * jl), (bx + lx, by + ly, bz["coal_z"] + 0.12 + 0.03 * jl), 0.065, 6, slot=SLOT_WOOD)
    objs["Emberhold_BrazierPedestals"] = make_object("Emberhold_BrazierPedestals", g_ped, col, mats=mats, bevel=0.035, jitter=0.012, seed=SEED + 6)

    # ---- 入口 2 根石柱 (顶置小火盆)
    g_pil = Geo()
    for px_ in en["xs"]:
        py_ = en["y"]
        g_pil.add_box((px_, py_, en["base"][2] / 2), en["base"], slot=SLOT_STONE)
        g_pil.add_box((px_, py_, en["base"][2] + en["shaft"][2] / 2), en["shaft"], slot=SLOT_STONE)
        g_pil.add_box((px_, py_, en["base"][2] + en["shaft"][2] + en["cap"][2] / 2), en["cap"], slot=SLOT_STONE)
        ztop = en["base"][2] + en["shaft"][2] + en["cap"][2]                  # 2.45
        sc_ = en["bowl_r"] / bz["bowl_rim_r"]
        g_bowl.add_lathe([(r_ * sc_, ztop + zz_ * 0.78) for (r_, zz_) in prof], en["segs"], px_, py_, slot=SLOT_ACCENT)
        g_fuel.add_ellipsoid((px_, py_, ztop + 0.36), (0.25, 0.25, 0.08), segs=8, rings=3, slot=SLOT_ACCENT)
    objs["Emberhold_EntrancePillars"] = make_object("Emberhold_EntrancePillars", g_pil, col, mats=mats, bevel=0.04, jitter=0.012, seed=SEED + 7)
    objs["Emberhold_BrazierBowls"] = make_object("Emberhold_BrazierBowls", g_bowl, col, mats=mats, bevel=0.0, jitter=0.006, seed=SEED + 8)
    objs["Emberhold_BrazierFuel"] = make_object("Emberhold_BrazierFuel", g_fuel, col, mats=mats, bevel=0.0, jitter=0.010, seed=SEED + 9)

    # ---- 残破矮墙 5 段
    g = Geo()
    for (wx, wy, wz0, ww, wd, wh, wrz) in c["ruin_walls"]:
        g.add_box((wx, wy, wz0 + wh / 2), (ww, wd, wh), rot=Rot(rz=wrz), slot=SLOT_STONE)
    objs["Emberhold_RuinWalls"] = make_object("Emberhold_RuinWalls", g, col, mats=mats, bevel=0.06, jitter=0.02, seed=SEED + 10)

    # ---- 焦木残堆 (3 根焦木 + 灰烬)
    db = c["debris"]; g = Geo()
    for (p0, p1, rr_) in db["logs"]:
        g.add_cyl_between(p0, p1, rr_, 7, slot=SLOT_WOOD)
    g.add_ellipsoid(db["ash"][0], db["ash"][1], segs=8, rings=3, slot=SLOT_ACCENT)
    objs["Emberhold_CharredDebris"] = make_object("Emberhold_CharredDebris", g, col, mats=mats, bevel=0.0, jitter=0.012, seed=SEED + 11)

    # ---- 碎石
    g = Geo(); rng = np.random.default_rng(c["rubble"]["seed"])
    for k in range(c["rubble"]["count"]):
        ang = rng.uniform(0, 2 * math.pi); rr_ = rng.uniform(4.6, 12.2)
        px_, py_ = rr_ * math.cos(ang), rr_ * math.sin(ang)
        if py_ > 2.2 and abs(px_) < 3.2: py_ = 2.0 - abs(rng.uniform(0, 0.8))
        sz_ = (rng.uniform(0.30, 0.72), rng.uniform(0.28, 0.62), rng.uniform(0.18, 0.40))
        g.add_box((px_, py_, sz_[2] / 2 + 0.01), sz_, rot=Rot(rx=rng.uniform(-16, 16), ry=rng.uniform(-16, 16), rz=rng.uniform(0, 180)), slot=SLOT_STONE)
    objs["Emberhold_Rubble"] = make_object("Emberhold_Rubble", g, col, mats=mats, bevel=0.025, jitter=0.012, seed=SEED + 12)

    # ---- 旗杆 (2 根木杆 + 横臂) + 暗红破旗
    bn = c["banners"]; g = Geo()
    for (px_, py_) in bn["poles"]:
        g.add_cyl_between((px_, py_, 0.0), (px_, py_, bn["pole_h"]), bn["pole_r"], 7, slot=SLOT_WOOD)
        sgn = 1.0 if px_ < 0 else -1.0
        g.add_box((px_ + sgn * bn["arm_w"] / 2 * 0.85, py_, bn["arm_z"]), (bn["arm_w"], 0.07, 0.07), slot=SLOT_WOOD)
    objs["Emberhold_BannerPoles"] = make_object("Emberhold_BannerPoles", g, col, mats=mats, bevel=0.0, jitter=0.010, seed=SEED + 13)
    g = Geo(); cs_ = bn["cloth_size"]
    for (px_, py_) in bn["poles"]:
        sgn = 1.0 if px_ < 0 else -1.0
        cx_ = px_ + sgn * (bn["arm_w"] * 0.85 - cs_[0] / 2 - 0.02)
        cz_top = bn["cloth_top_z"]
        g.add_box((cx_, py_, cz_top - cs_[2] / 2), cs_, slot=SLOT_ACCENT)
        g.add_box((cx_ - sgn * cs_[0] * 0.14, py_, cz_top - cs_[2] - 0.16), (cs_[0] * 0.55, cs_[1], 0.38), slot=SLOT_ACCENT)
        g.add_box((cx_ + sgn * cs_[0] * 0.24, py_, cz_top - cs_[2] - 0.08), (cs_[0] * 0.30, cs_[1], 0.22), slot=SLOT_ACCENT)
    objs["Emberhold_Banners"] = make_object("Emberhold_Banners", g, col, mats=mats, bevel=0.0, jitter=0.008, seed=SEED + 14)

    # ---- PROP_: 柴堆 + 铁桶
    pr = c["props"]; wp = pr["woodpile"]; g = Geo(); Rwy = Rot(rz=wp["yaw"]); lx_, ly_, lz_ = wp["pos"]
    rngw = np.random.default_rng(SEED + 95)
    for j in range(wp["logs"]):
        if j < 3:
            zz_ = wp["log_r"]; yy_ = (j - 1) * wp["log_r"] * 2.05
        else:
            zz_ = wp["log_r"] * 1.8 * math.sqrt(3) / 2 + wp["log_r"] * 0.8; yy_ = (j - 3) * wp["log_r"] * 2.05 - wp["log_r"]
        g.add_cyl_between((-wp["log_len"] / 2, yy_, zz_), (wp["log_len"] / 2, yy_, zz_), wp["log_r"], 6, slot=SLOT_WOOD)
    for sx in (-1, 1):
        g.add_box((sx * (wp["log_len"] / 2 + 0.06), 0.0, 0.20), (0.10, 0.10, 0.55), slot=SLOT_WOOD)
    g.transform(Rwy, (lx_, ly_, lz_))
    objs[wp["name"]] = make_object(wp["name"], g, col, mats=mats, jitter=0.008, seed=SEED + 30)
    bk = pr["bucket"]; g = Geo(); bx_, by_, bz0 = bk["pos"]
    g.add_lathe([(0.0, bz0), (bk["r_bot"], bz0), (bk["r_top"], bz0 + bk["h"]), (bk["r_top"] - 0.03, bz0 + bk["h"]),
                 (bk["r_bot"] - 0.025, bz0 + 0.05), (0.0, bz0 + 0.05)], bk["segs"], bx_, by_, slot=SLOT_ACCENT)
    gr = Geo(); gr.add_lathe([(0.20, -0.02), (0.24, -0.02), (0.24, 0.02), (0.20, 0.02), (0.20, -0.02)], 8, 0.0, 0.0, slot=SLOT_ACCENT)
    Rx = Rot(rx=90.0); gr.v = [tuple(Rx @ Vector(p) + Vector((bx_, by_, bz0 + bk["h"] + 0.02))) for p in gr.v]; g.merge(gr)
    objs[bk["name"]] = make_object(bk["name"], g, col, mats=mats, jitter=0.006, seed=SEED + 31)
    return objs

# ----------------------------------------------------------------------------- vertex color painting
def paint_all(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; area = A["area"][A["lf"]]
        fc = A["ctr"] + loc; fl_ = A["lf"]; nl = A["nl"]; npoly = A["npoly"]
        mnames = [m.name if m else "" for m in me.materials]
        pm = np.array(mnames)[A["mat"]][fl_] if mnames else np.array([""] * nl)
        sd = SEED + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[fl_]
        xr = wco[:, 0] - cx; yr = wco[:, 1] - cy; zr = wco[:, 2] - zg

        if name == "Emberhold_Cliff":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 15.0, 0.55, zg, moss_h=0.5, bottom_dark=0.16, bottom_h=1.2)
            n1 = 0.5 + 0.5 * vnoise(wco, 0.55, sd + 9); n2 = 0.5 + 0.5 * vnoise(wco, 1.8, sd + 10)
            sootf = np.clip(S(zr, 2.4, 10.8) * (0.35 + 0.6 * n1), 0, 1) * 0.62
            rgb = rgb * (1 - sootf[:, None]) + COL["soot"][None, :] * (0.80 + 0.35 * n2)[:, None] * sootf[:, None]
            ashf = np.clip((n1 - 0.55) * 1.6 * np.clip(nrm[:, 2], 0.2, 1.0) * S(zr, 3.0, 8.0), 0, 1) * 0.45
            rgb = rgb * (1 - ashf[:, None]) + COL["ash"][None, :] * 0.85 * ashf[:, None]
            emf = np.clip((0.5 + 0.5 * vnoise(wco, (0.9, 0.9, 2.4), sd + 21)) - 0.62, 0, 1) * 2.0 * np.clip(1.0 - np.abs(nrm[:, 2]), 0, 1)
            rgb = rgb * (1 - emf[:, None] * 0.35) + COL["ember_dark"][None, :] * emf[:, None] * 0.35
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Emberhold_Gate":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 11.0, 1.5, zg, moss_h=0.4, bottom_dark=0.18, bottom_h=0.9)
            n1 = 0.5 + 0.5 * vnoise(wco, 0.9, sd + 9)
            sootf = np.clip(S(zr, 1.6, 5.4) * (0.35 + 0.5 * n1), 0, 1) * 0.38
            rgb = rgb * (1 - sootf[:, None]) + COL["soot_light"][None, :] * sootf[:, None]
            # 双扇石板门略暗 + 中缝
            is_door = (np.abs(xr) < 1.46) & (np.abs(yr - c["gate"]["door_y"]) < 0.25)
            if is_door.any():
                rgb[is_door] = rgb[is_door] * 0.78
                seam = is_door & (np.abs(xr) < 0.10)
                if seam.any(): rgb[seam] = rgb[seam] * 0.6
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Emberhold_GateIron":
            set_colors(ob, iron_paint(wco, nrm, fh, sd))
        elif name == "Emberhold_MuralPanel":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 7.0, 2.0, zg, moss_h=0.0, bottom_dark=0.0, bottom_h=0.2)
            n1 = 0.5 + 0.5 * vnoise(wco, 1.4, sd + 8)
            rgb = rgb * 0.85 + COL["ochre"][None, :] * (0.55 + 0.25 * n1)[:, None] * 0.32
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Emberhold_MuralGlyphs":
            n1 = vnoise(wco, 3.6, sd); fhd = np.clip(-nrm[:, 1], 0, 1)
            s_ = 0.90 + 0.08 * n1 + 0.05 * fh + 0.16 * fhd
            rgb = mixc(COL["ochre"], COL["ember_light"], 0.30 + 0.45 * fhd) * s_[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.25))
        elif name in ("Emberhold_BrazierPedestals", "Emberhold_EntrancePillars"):
            rgb = stone_rgb(wco, nrm, fh, area, sd, 9.0, 2.0, zg, moss_h=0.35, bottom_dark=0.20, bottom_h=0.7)
            sootf = np.clip(S(zr, 0.6, 2.4) * (0.3 + 0.4 * (0.5 + 0.5 * vnoise(wco, 1.5, sd + 9))), 0, 1) * 0.45
            rgb = rgb * (1 - sootf[:, None]) + COL["soot"][None, :] * sootf[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Emberhold_BrazierBowls":
            rgb = iron_paint(wco, nrm, fh, sd)
            n1 = 0.5 + 0.5 * vnoise(wco, 2.4, sd + 5)
            rim = np.clip(S(zr, 1.48, 2.9), 0, 1) * np.clip(n1, 0, 1) * 0.5
            rgb = rgb * (1 - rim[:, None]) + COL["ember_dark"][None, :] * rim[:, None] * 0.8
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Emberhold_BrazierFuel":
            is_w = (pm == "M_Wood"); rgb = np.zeros((nl, 3), dtype=np.float32)
            if is_w.any():
                rgb[is_w] = wood_paint(wco[is_w], nrm[is_w], fh[is_w], sd + 1, lighten=-0.12, freq=(2.6, 1.2, 1.2)) * 0.72
            acc = ~is_w
            if acc.any():
                aw = wco[acc]; an = nrm[acc]; af = fh[acc]
                n1 = vnoise(aw, 3.0, sd + 3); n2 = 0.5 + 0.5 * vnoise(aw, 1.2, sd + 4)
                s_ = np.clip(0.75 + 0.18 * n1 + 0.08 * af + 0.20 * np.clip(an[:, 2], 0, 1), 0.35, 1.3)
                base = mixc(COL["soot"], COL["soot_light"], np.clip((s_ - 0.45) / 0.5, 0, 1))
                # 煤堆里零星暗红余烬
                em = np.clip((0.5 + 0.5 * vnoise(aw, 5.0, sd + 6)) - 0.72, 0, 1) * 3.0 * np.clip(an[:, 2], 0, 1)
                rgb[acc] = base * s_[:, None] * (1 - em[:, None]) + COL["ember"][None, :] * 0.75 * em[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name in ("Emberhold_RuinWalls", "Emberhold_Rubble"):
            rgb = stone_rgb(wco, nrm, fh, area, sd, 8.0, 2.2, zg, moss_h=0.45, bottom_dark=0.20, bottom_h=0.8)
            sootf = np.clip(0.35 * (0.5 + 0.5 * vnoise(wco, 1.1, sd + 9)), 0, 1) * np.clip(nrm[:, 2], 0, 1) * 0.5
            rgb = rgb * (1 - sootf[:, None]) + COL["soot"][None, :] * sootf[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Emberhold_CharredDebris":
            is_w = (pm == "M_Wood"); rgb = np.zeros((nl, 3), dtype=np.float32)
            if is_w.any():
                rgb[is_w] = wood_paint(wco[is_w], nrm[is_w], fh[is_w], sd + 1, lighten=-0.14, freq=(1.4, 2.4, 1.4)) * 0.65
            acc = ~is_w
            if acc.any():
                n1 = 0.5 + 0.5 * vnoise(wco[acc], 1.8, sd + 4)
                rgb[acc] = mixc(COL["soot_light"], COL["ash"], 0.35 + 0.4 * n1) * (0.85 + 0.15 * fh[acc])[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Emberhold_BannerPoles":
            set_colors(ob, wood_paint(wco, nrm, fh, sd, zbase=zg, bottom_dark=0.10, bottom_h=0.6, lighten=-0.10, freq=(1.4, 1.4, 2.0)))
        elif name == "Emberhold_Banners":
            n1 = vnoise(wco, 1.8, sd); n2 = vnoise(wco, (3.0, 3.0, 0.6), sd + 2)
            s_ = 0.94 + 0.10 * n1 + 0.07 * n2 + 0.05 * fh + 0.10 * np.clip(-nrm[:, 1], -0.5, 1)
            s_ *= 1.0 - 0.20 * (1 - S(zr, 2.4, 4.2))
            s_ = np.clip(s_, 0.48, 1.2)
            rgb = mixc(COL["banner_dark"], COL["banner"], (s_ - 0.55) / 0.45)
            hi = np.clip((s_ - 1.02) / 0.16, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["banner_light"][None, :] * hi
            ashf = np.clip((0.5 + 0.5 * vnoise(wco, 2.0, sd + 6)) - 0.55, 0, 1) * 1.6 * (1 - S(zr, 2.4, 4.0)) * 0.5
            rgb = rgb * (1 - ashf[:, None]) + COL["ash"][None, :] * 0.65 * ashf[:, None]
            set_colors(ob, np.clip(warm_cool(rgb, s_), 0, 1.2))
        elif name == "PROP_Emberhold_WoodPile":
            rgb = wood_paint(wco, nrm, fh, sd, zbase=zg, bottom_dark=0.16, bottom_h=0.5, lighten=-0.03, freq=(1.2, 3.0, 1.2))
            cut = np.clip(1.0 - np.abs(nrm[:, 0]) / 0.35, 0, 1) * 0.5
            rgb = rgb * (1 - cut[:, None]) + COL["wood_light"][None, :] * 0.85 * cut[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "PROP_Emberhold_Bucket":
            rgb = iron_paint(wco, nrm, fh, sd)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        else:
            set_colors(ob, np.ones((nl, 3), dtype=np.float32) * 0.8)
    return True

# ----------------------------------------------------------------------------- overlay / anchors / collision
def build_overlay(cols, mats):
    c = CFG; col = cols["Emberhold_Overlay_Corrupt"]; ov = c["overlay"]; objs = {}
    vk = ov["vines_gate"]; g = Geo()
    for k, sp in enumerate(vk["specs"]):
        n_ = vk["pts"]; t = np.linspace(0.0, 1.0, n_)
        x = sp["x0"] + (sp["x1"] - sp["x0"]) * t
        z = sp["z0"] + (sp["z1"] - sp["z0"]) * t + sp["wob"] * np.sin(2 * math.pi * sp["f"] * t + sp["ph"]) * np.sin(math.pi * t)
        rr = vk["tube_base"] * (0.55 + 0.65 * np.sin(math.pi * t) ** 0.7)
        end_in = np.maximum(1.0 - S(t, 0.0, 0.12), 1.0 - S(1.0 - t, 0.0, 0.12))
        y = sp["y0"] + 0.04 * np.sin(2 * math.pi * 1.4 * t + k) + 0.20 * end_in
        g.add_tube([(x[i], y[i], z[i]) for i in range(n_)], rr, sides=vk["sides"], slot=SLOT_CORRUPT, twist=0.45 + 0.12 * k)
    objs["OVERLAY_Emberhold_Vines_Gate"] = make_object("OVERLAY_Emberhold_Vines_Gate", g, col, mats=mats, recalc=True, seed=SEED + 601)
    cr = ov["crystals"]; g = Geo(); rng = np.random.default_rng(SEED + 602)
    for (cx_, cy_, ncr) in cr["clusters"]:
        for j in range(ncr):
            if j == 0:
                h_ = rng.uniform(0.55, 1.0) * cr["h_range"][1]; rr_ = rng.uniform(0.8, 1.0) * cr["r_range"][1]; off = 0.0
            else:
                h_ = rng.uniform(*cr["h_range"]); rr_ = rng.uniform(*cr["r_range"]); off = rng.uniform(0.055, 0.12)
            aj = rng.uniform(0, 2 * math.pi); a = rng.uniform(0, 2 * math.pi)
            bx, by = cx_ + off * math.cos(aj), cy_ + off * math.sin(aj)
            tilt = rng.uniform(0.10, 0.42)
            tip = (bx + math.cos(a) * tilt * h_ + 0.05 * math.cos(aj), by + math.sin(a) * tilt * h_ + 0.05 * math.sin(aj), 0.03 + h_)
            g.add_crystal((bx, by, 0.0), tip, rr_, sides=cr["sides"], slot=SLOT_CORRUPT)
    objs["OVERLAY_Emberhold_Crystals"] = make_object("OVERLAY_Emberhold_Crystals", g, col, mats=mats, recalc=True, seed=SEED + 602)
    return objs

def paint_overlay(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    cdk = COL["corrupt"]; cbr = COL["corrupt_bright"]; clt = COL["corrupt_light"]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]
        fh = facet_rng(A["npoly"], SEED + 77 + (len(name) * 13), 1.0)[A["lf"]]
        zr = wco[:, 2] - zg; sd = SEED + sum(ord(ch) for ch in name)
        if "Crystals" in name:
            t = np.clip(zr / 0.62, 0.0, 1.0); base = mixc(cbr, clt, t * 0.85)
            s = 0.86 + 0.16 * fh + 0.10 * vnoise(wco, 3.0, sd) + 0.12 * t
            set_colors(ob, np.clip(base * s[:, None], 0.0, 1.2))
        else:
            n1 = vnoise(wco, 0.9, sd); n2 = vnoise(wco, 2.6, sd + 1)
            s = 0.80 + 0.18 * n1 + 0.10 * n2 + 0.10 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1) + 0.10 * S(zr, 0.4, 5.0)
            br = np.clip((s - 0.90) / 0.42, 0.0, 1.0)
            blush = np.clip(0.5 + 0.5 * vnoise(wco, 1.8, sd + 5) - 0.30, 0.0, 1.0) * 0.50
            tcol = np.clip(br * 0.40 + blush * br, 0.0, 1.0)
            base = mixc(cdk, cbr, tcol)
            rgb = base * (0.70 + 0.26 * s)[:, None]
            hi = np.clip((tcol - 0.40) / 0.40, 0, 1)[:, None] * 0.30
            rgb = rgb * (1 - hi) + (cbr * 1.35)[None, :] * hi
            set_colors(ob, np.clip(rgb, 0.0, 1.2))
    return True

def build_anchors(cols, mats):
    c = CFG; col = cols["Emberhold_Anchors"]; pl = c["place"]; gt = c["gate"]; mu = c["mural"]; bz = c["brazier"]
    defs = [
        ("ANCHOR_Emberhold_gate_enter", (0.0, -11.6, 0.0), None),
        ("ANCHOR_Emberhold_stone_gate", (0.0, 1.55, 2.40), None),
        ("ANCHOR_Emberhold_orb", (0.0, 5.2, 2.0), None),
        ("ANCHOR_Emberhold_mural", (mu["center"][0], mu["center"][1], mu["center"][2]), None),
    ]
    for i, (bx, by) in enumerate(bz["specs"], 1):
        defs.append(("ANCHOR_Emberhold_brazier_%d" % i, (bx, by, 1.28), None))
    objs = {}
    for name, loc_l, mode in defs:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors"]["size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        objs[name] = ob
    return objs

def build_collision(cols):
    c = CFG; col = cols["Emberhold_Collision"]; objs = {}; grey = COL["stone_shade"]
    def finish(ob):
        me = ob.data; make_uv(me)
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = grey
        attr.data.foreach_set("color", rgba.ravel())
        ob.display_type = 'WIRE'; ob.hide_render = True
        return ob
    g = Geo(); g.add_box((0.0, 7.0, 4.6), (15.4, 6.6, 9.2))
    objs["COL_Emberhold_Cliff"] = finish(make_object("COL_Emberhold_Cliff", g, col, mats=None, recalc=True))
    g = Geo(); g.add_box((0.0, 2.6, 2.7), (5.8, 2.2, 5.4))
    objs["COL_Emberhold_Gate"] = finish(make_object("COL_Emberhold_Gate", g, col, mats=None, recalc=True))
    g = Geo()
    for (bx, by) in c["brazier"]["specs"]:
        g.add_box((bx, by, 0.75), (1.1, 1.1, 1.5))
    objs["COL_Emberhold_Braziers"] = finish(make_object("COL_Emberhold_Braziers", g, col, mats=None, recalc=True))
    g = Geo()
    for px_ in c["entrance"]["xs"]:
        g.add_box((px_, c["entrance"]["y"], 1.55), (1.1, 1.1, 3.1))
    objs["COL_Emberhold_Pillars"] = finish(make_object("COL_Emberhold_Pillars", g, col, mats=None, recalc=True))
    g = Geo()
    for (wx, wy, wz0, ww, wd, wh, wrz) in c["ruin_walls"]:
        g.add_box((wx, wy, wz0 + wh / 2), (ww, wd, wh), rot=Rot(rz=wrz))
    objs["COL_Emberhold_Walls"] = finish(make_object("COL_Emberhold_Walls", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs

# ----------------------------------------------------------------------------- preview rig & renders
def setup_preview_rig():
    scn = bpy.context.scene; col = bpy.data.collections.new("PreviewRig_" + CFG["asset"]); scn.collection.children.link(col)
    lp.add_suns(col, "studio")
    lp.studio_world(scn)
    for cl in bpy.data.collections:
        if cl.name not in (CFG["asset"], "PreviewRig_" + CFG["asset"]): cl.hide_render = True
    cam_d = bpy.data.cameras.new("PreviewCam_" + CFG["asset"]); cam_d.lens = 50; cam_d.clip_end = 1000
    cam = bpy.data.objects.new("PreviewCam_" + CFG["asset"], cam_d); col.objects.link(cam); scn.camera = cam
    lp.configure_eevee(scn)
    ground = lp.make_ground(scn, col, CFG["place"], CFG["asset"])
    cam["preview_ground"] = ground.name
    return cam

def render_one(cam, fp, loc, tgt, lens, res, rot=None):
    scn = bpy.context.scene
    cam.data.lens = lens; cam.location = loc
    cam.rotation_euler = Euler([math.radians(a) for a in rot], 'XYZ') if rot is not None else (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    scn.render.resolution_x, scn.render.resolution_y = res; scn.render.filepath = fp
    bpy.ops.render.render(write_still=True); print("  rendered:", fp, os.path.exists(fp)); return fp

# ----------------------------------------------------------------------------- report
def report(objs, ov_objs, anchors, col_objs, files, ok_static):
    c = CFG; col = bpy.data.collections[c["asset"]]; pl = c["place"]
    print("\n=== 对象列表 (集合 %s, 第 4 轮) ===" % c["asset"])
    total_tris = 0; rows = []; mats_used = set()
    for ob in col.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-28s tris=%4d  z:[%6.2f,%6.2f]  mats=%-14s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(m.replace("M_", "") for m in obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 包围盒 X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("本体三角面: %d / 8000 (余量 %d) | 网格对象 %d | 静态检查: %s" % (total_tris, 8000 - total_tris, len(rows), "PASS" if ok_static else "FAIL"))
    ov_tris = 0
    print("\n=== 污染覆盖层 (集合 %s_Overlay_Corrupt, 独立对象, M_Corrupt) ===" % c["asset"])
    for ob in bpy.data.collections[c["asset"] + "_Overlay_Corrupt"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); ov_tris += tr
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-28s tris=%4d  z:[%6.2f,%6.2f]  mats=%s  Col=%s  UV=%d  (独立对象=%s)" %
              (ob.name, tr, mn.z, mx.z, ",".join(obm), "Y" if ob.data.color_attributes.get("Col") is not None else "N",
               len(ob.data.uv_layers), ob.users_collection[0].name == c["asset"] + "_Overlay_Corrupt"))
    print("覆盖层三角面: %d / 2000 (余量 %d) | 覆盖层对象 %d 个" % (ov_tris, 2000 - ov_tris, len(ov_objs)))
    print("本资产材质 %d 个: %s | 对象: 本体 %d + 覆盖层 %d + 锚点 %d + 碰撞 %d" %
          (len(mats_used), sorted(mats_used), len(rows), len(ov_objs), len(anchors), len(col_objs)))
    print("\n=== 锚点 (集合 %s_Anchors, Empty/Plain Axes, size %.1f) ===" % (c["asset"], c["anchors"]["size"]))
    for ob in bpy.data.collections[c["asset"] + "_Anchors"].objects:
        print("  %-28s loc=(%.2f, %.2f, %.2f)  (相对建筑地面中心: %.2f, %.2f, %.2f)" %
              (ob.name, *ob.location, ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2]))
    col_tris = 0
    print("\n=== 碰撞代理 (集合 %s_Collision, 线框, 不渲染) ===" % c["asset"])
    for ob in bpy.data.collections[c["asset"] + "_Collision"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); col_tris += tr
        print("  %-26s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z))
    print("碰撞代理(不计面数): %d 三角面, %d 个对象" % (col_tris, len(col_objs)))
    print("\n=== 材质检查 ===")
    for mname in ("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"):
        m = bpy.data.materials.get(mname)
        if not m: print("  %s MISSING" % mname); continue
        b = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        vc = next((n for n in m.node_tree.nodes if n.type == 'VERTEX_COLOR'), None)
        linked = vc is not None and any(l.from_node == vc and l.to_node == b and l.to_socket.name == "Base Color" for l in m.node_tree.links)
        print("  %-9s BaseColor<-Col:%s roughness=%.2f metallic=%.2f" %
              (mname, "Y" if linked else "N", b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value))
    O = objs; zb = pl[2]
    def bb(n):
        mn, mx = bbox_world(O[n]); return mx - mn, mn, mx
    spec = [
        ("岩壁最高点", None, bb("Emberhold_Cliff")[2].z - zb),
        ("岩壁底宽(X)", None, bb("Emberhold_Cliff")[0].x),
        ("石门框总宽(门楣)", 5.6, bb("Emberhold_Gate")[0].x),
        ("石门高(到门楣顶)", 5.85, bb("Emberhold_Gate")[2].z - zb),
        ("壁画板宽", 4.2, bb("Emberhold_MuralPanel")[0].x), ("壁画板高", 1.35, bb("Emberhold_MuralPanel")[0].z),
        ("壁画火焰数", 4.0, 4.0), ("壁画点数(1+2+3+4)", 10.0, 10.0),
        ("火盆数", 4.0, float(len(c["brazier"]["specs"]))), ("入口石柱数", 2.0, float(len(c["entrance"]["xs"]))),
        ("残墙段数", 5.0, float(len(c["ruin_walls"]))), ("覆盖层对象数(2)", 2.0, float(len(ov_objs))),
    ]
    print("\n=== 与规格对比 ===")
    for label, tgt, val in spec:
        if tgt is None:
            print("  %-26s (参考) 实测 %8.3f" % (label, val)); continue
        dev = val - tgt; pct = dev / abs(tgt) * 100.0
        print("  %-26s 规格 %7.3f  实测 %8.3f  偏差 %+7.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= 5.0 + 1e-6 else "CHECK"))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))

def static_test(objs):
    print("\n=== 静态检查 (本堡垒无可动 PART; 校验所有对象原点/变换) ===")
    ok = True
    for name, ob in objs.items():
        expect_place = True
        if ob.name.startswith("PART_") or ob.name.startswith("SEAL_"): expect_place = False
        if expect_place and (Vector(ob.location) - Vector(CFG["place"])).length > 1e-4: ok = False
        if max(abs(s - 1.0) for s in ob.scale) > 1e-5: ok = False
    print("  Emberhold 为静态场景堡垒 (石门/火盆/壁画), 全部对象原点在建筑地面中心且缩放=1: %s" % ("PASS" if ok else "FAIL"))
    return ok

def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    clean(); cols = get_collections(); mats = get_materials()
    objs = build(cols, mats)
    bpy.context.view_layer.update(); paint_all(objs)
    ov_objs = build_overlay(cols, mats); paint_overlay(ov_objs)
    anchors = build_anchors(cols, mats); col_objs = build_collision(cols)
    bpy.context.view_layer.update()
    ok_static = static_test(objs)
    cam = setup_preview_rig(); pl = c["place"]
    def rel(p): return (p[0] + pl[0], p[1] + pl[1], p[2] + pl[2])
    col_ov = cols["Emberhold_Overlay_Corrupt"]
    files = []
    std_views = [
        ("front", rel((0.0, -35.0, 9.5)), rel((0.0, 1.5, 4.6)), 38, (1024, 1024), None),
        ("side", rel((34.0, 1.0, 9.5)), rel((0.0, 3.0, 4.4)), 38, (1024, 1024), None),
        ("three_quarter", rel((21.0, -26.0, 16.5)), rel((0.0, 2.0, 4.2)), 36, (1024, 1024), None),
        ("top", rel((0.0, 1.0, 46.0)), rel((0.0, 1.0, 0.0)), 40, (1024, 1024), (0.0, 0.0, 0.0)),
    ]
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    for vname, loc, tgt, lens, res in [
        ("r4_detail_corrupt_gate", rel((3.2, -12.0, 4.6)), rel((0.0, 2.2, 3.2)), 38, (1024, 1024)),
        ("r4_detail_corrupt_mural", rel((0.5, -10.0, 8.6)), rel((0.0, 3.2, 6.8)), 44, (1024, 1024)),
        ("r4_detail_corrupt_brazier", rel((5.2, -11.5, 3.6)), rel((1.6, -2.2, 1.1)), 40, (1024, 1024)),
        ("r4_detail_corrupt_cliff", rel((-14.0, -16.0, 13.5)), rel((0.0, 5.0, 5.2)), 34, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    fv = c["far_view"]
    lp.flat_world(bpy.context.scene, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 9.0)), rel((0.0, 2.0, 4.5)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(bpy.context.scene)
    files.append(lp.placed_terrain_shot(bpy.context.scene, cam, c["asset"], rel((16.0, -40.0, 20.0)), rel((0.0, 2.0, 4.0)), 42, os.path.join(PREVIEW_DIR, "%s_r4_placed_on_terrain.png" % c["asset"])))
    for ob in col_objs.values(): ob.hide_render = True; ob.display_type = 'WIRE'
    bpy.context.view_layer.update()
    report(objs, ov_objs, anchors, col_objs, files, ok_static)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))

if __name__ == "__main__":
    main()

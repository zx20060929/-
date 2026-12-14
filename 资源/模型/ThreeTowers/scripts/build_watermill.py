# -*- coding: utf-8 -*-
# 《三塔之村》水车磨坊 (Watermill) —— 第 1–4 轮合写: 主体/水轮/水槽/水池 + 顶点色材质 + 污染覆盖层 + 锚点/碰撞 + 预览
# 规格 3.3: 屋身 10(X)×7(Y), 一层石砌 2.6 + 二层半木 2.6 (檐高 5.2), 人字屋顶脊高 8 / 檐口外挑 0.6 / 沿X屋脊 / 瓦片条带,
#   烟囱在 -X 山墙外高出屋脊 1.2; 水轮 PART_Wheel 直径 6 宽 2 (16 桨板/8 辐条/两侧木框环) 轴心高 3.4, 屋身 +X 墙外 0.6, 轴沿 X;
#   水槽宽 1 深 0.6 从 X+12m 高 6.5 倾斜 3° 到轮顶, 4 组 A 字支架 + 渠首石进水口; PART_Sluice 木闸板 1.2×1.5 + 2 立柱 + 提拉把手;
#   回水池 6×3 池底 -0.8 池壁 +0.2; 正门 -Y 木拱门 1.6×2.3 + 铁条 + 两级石阶; 二层 -Y 带小阳台木门 + 2 窗; SEAL_Water (#3B7FC4);
#   PROP_ 7 个 (麻袋3 木桶2 倒扣小木船1 木梯1, 每个≤150面); Overlay (≤2500, M_Corrupt) 5 个独立对象; 锚点 6; 碰撞 3; 放置 (32,-14,10.5)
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
    asset="Watermill", round=4, seed=SEED,
    materials=dict(roughness=0.9, metallic=0.0, seal_emission_strength=0.0),
    place=(32.0, -14.0, 10.5),                 # 地形 watermill 平台, 正门朝 -Y, 河在 +X 侧
    collections=["Watermill", "Watermill_Overlay_Corrupt", "Watermill_Collision", "Watermill_Anchors"],
    house=dict(w=10.0, d=7.0, z1=2.6, z2=5.2, ridge_z=8.0, eave_over=0.6, roof_over_x=0.0, tile_rows=7,
               stone_bevel=0.06),
    chimney=dict(cx=-5.38, cy=0.70, w=0.72, top_z=9.2),
    door=dict(width=1.6, height=2.3, bottom_z=0.30, thickness=0.12, segs=14),
    door_frame=dict(ring_outer=1.02, ring_inner=0.80, depth=0.24, protrude=0.12, voussoirs=5, bevel=0.03, jitter=0.012),
    door_iron=dict(straps_z=[0.95, 1.62], strap_h=0.12, strap_t=0.035, strap_w=1.64, vstrap_z=(0.42, 2.28), vstrap_w=0.11,
                   ring_r=0.10, ring_tr=0.022, ring_cz=1.42, ring_segs=8),
    steps=dict(upper=(2.20, 0.45, 0.15, 0.30), lower=(2.60, 0.50, 0.15, 0.15)),   # (宽, 深, 高, 顶高) 上/下两级
    balcony=dict(platform_z=3.05, width=1.70, depth=0.80, thick=0.10, rail_h=0.88, rail_w=0.07, post=0.07),
    balcony_door=dict(width=0.90, height=1.85, bottom_z=3.05, thickness=0.10, segs=12, hinges_z=[3.45, 4.15]),
    windows=dict(w=0.80, h=0.90, zc=4.00, xs=[-3.10, 3.10], frame=0.08, depth=0.10),
    wheel=dict(center=(6.6, 0.0, 3.4), radius=3.0, width=2.0, paddles=16, paddle_len=0.8, paddle_t=0.12,
               hub_r=0.34, hub_len=0.90, axle_r=0.16, axle_x=(-1.8, 1.30), spokes=8,
               ring_r_out=2.84, ring_r_in=2.66, ring_x=0.93, ring_thick=0.14, segs=16),
    flume=dict(x_high=12.0, x_low=7.9, z_high=6.5, slope_deg=3.0, inner_w=1.0, depth=0.6, board_t=0.10, wall_t=0.10),
    intake=dict(x0=12.0, x1=12.7),
    supports=dict(xs=[8.4, 9.6, 10.8, 12.0],
                  ground_table=[(7.9, 0.0), (8.5, 0.0), (8.8, -0.72), (9.0, -1.27), (9.3, -2.10), (9.5, -2.65),
                                (9.8, -3.48), (10.0, -3.81), (10.5, -4.23), (11.0, -4.65), (11.5, -4.88),
                                (12.0, -4.86), (13.0, -4.83)]),
    pool=dict(x0=5.2, x1=8.2, y0=-3.0, y1=3.0, bottom_z=-0.80, top_z=0.20, wall_t=0.25),
    sluice=dict(x=11.1, width=1.2, height=1.5, thickness=0.10, posts_y=0.72, post_w=0.16, post_h=2.0, handle_w=0.72),
    seal=dict(center=(3.0, -3.5, 1.55), radius=0.6, disc_t=0.020, relief_t=0.030, segs=14,
              rings=[(0.56, 0.47), (0.39, 0.31)],
              drop=[(0.0, -0.215), (0.055, -0.10), (0.10, 0.01), (0.085, 0.10), (0.0, 0.15), (-0.085, 0.10), (-0.10, 0.01), (-0.055, -0.10)]),
    props=dict(
        sacks=[("PROP_Watermill_Sack_01", (2.05, -4.18, 0.00), 18.0, (0.54, 0.38, 0.40)),
               ("PROP_Watermill_Sack_02", (2.64, -3.96, 0.00), -32.0, (0.52, 0.38, 0.38)),
               ("PROP_Watermill_Sack_03", (2.30, -4.08, 0.34), 8.0, (0.48, 0.34, 0.34))],
        barrel=dict(h=0.85, r_end=0.26, r_mid=0.32, segs=8,
                    places=[("PROP_Watermill_Barrel_01", (-2.50, -4.05, 0.0), 0.0), ("PROP_Watermill_Barrel_02", (-3.15, -3.35, 0.0), 35.0)]),
        boat=dict(pos=(-3.80, 4.70, 0.0), yaw=12.0, length=2.20, beam=0.82, height=0.46),
        ladder=dict(base=(-1.75, -4.68, 0.03), top=(-1.75, -3.57, 3.10), half_w=0.26, rungs=5, rail_w=0.065, rail_t=0.07),
    ),
    # ---------------- 污染覆盖层 (M_Corrupt)
    overlay=dict(
        sludge_flume=dict(n=9, x0=8.35, x1=12.20, radii=(0.36, 0.42, 0.24)),
        sludge_pool=dict(n=7, radii=(0.55, 0.55, 0.16)),
        sludge_wheel=dict(
            blobs=[(-0.55, -48.0, 2.80, (0.50, 0.55, 0.42)), (0.50, -24.0, 2.78, (0.52, 0.55, 0.44)),
                   (-0.15, 0.0, 2.76, (0.55, 0.55, 0.46)), (0.55, 26.0, 2.80, (0.50, 0.55, 0.42)),
                   (-0.50, 50.0, 2.82, (0.46, 0.52, 0.40))],
            tails=[((7.25, 1.55, 0.55), (0.50, 0.85, 0.22)), ((7.45, 2.60, 0.50), (0.38, 0.70, 0.18))]),
        roots_door=dict(pts=6, sides=4, y_front=-3.70, embed=0.26, tube_base=0.086, end_frac=0.14,
                        specs=[dict(x0=-0.90, x1=0.90, z0=0.62, z1=2.36, wob=0.15, f=1.10, ph=0.0, rk=1.00),
                               dict(x0=0.92, x1=-0.80, z0=0.76, z1=2.26, wob=0.14, f=1.00, ph=1.3, rk=0.92),
                               dict(x0=-0.78, x1=0.86, z0=2.08, z1=2.28, wob=0.20, f=0.90, ph=2.2, rk=0.84),
                               dict(x0=-0.55, x1=0.55, z0=0.56, z1=1.56, wob=0.12, f=1.30, ph=0.7, rk=0.78)]),
        dark_water=dict(pool_z=0.085, flume_above=0.42, bubbles=[(6.20, -2.00, 0.135, 0.070), (7.10, 2.20, 0.135, 0.080),
                                                                 (6.90, -0.80, 0.140, 0.060), (6.00, 1.20, 0.135, 0.070),
                                                                 (7.30, -2.30, 0.125, 0.050), (6.50, 2.60, 0.125, 0.060)]),
    ),
    anchors=dict(order=["ANCHOR_Watermill_seal", "ANCHOR_wheel_axis", "ANCHOR_water_in", "ANCHOR_water_flume_end",
                        "ANCHOR_water_pool", "ANCHOR_Watermill_door_enter"], size=0.5),
    collision=dict(house=(-5.2, -3.7, 0.0, 10.4, 7.4, 8.0)),   # (x0,y0,z0,w,d,h)
    preview=dict(clay="#D9D2BE"),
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
    def add_box(self, center, size, rot=None, slot=0):
        sx, sy, sz = size[0] / 2, size[1] / 2, size[2] / 2
        pts = [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz), (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz)]
        if rot is not None: pts = [tuple(rot @ Vector(p)) for p in pts]
        pts = [(p[0] + center[0], p[1] + center[1], p[2] + center[2]) for p in pts]
        self.add(pts, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], slot)
    def add_beam(self, p0, p1, w, h, slot=0):
        p0 = Vector(p0); p1 = Vector(p1); d = p1 - p0; L = d.length
        R = d.to_track_quat('X', 'Z').to_matrix()
        self.add_box(tuple((p0 + p1) / 2), (L, w, h), rot=R, slot=slot)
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
        """旋转体绕 Z; 首尾点相同 => 封闭环 (共用首尾环, 流形)"""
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
    def add_sphere(self, cx, cy, cz, r, segs=8, rings=3, slot=0):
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
            F.append((k, j, segs + j, segs + k))
            F.append((2 * segs + k, 3 * segs + k, 3 * segs + j, 2 * segs + j))
            F.append((k, 2 * segs + k, 2 * segs + j, j))
            F.append((segs + k, segs + j, 3 * segs + j, 3 * segs + k))
        self.add(verts, F, slot)
    def add_tube(self, pts, radii, sides=4, slot=0, cap_tip=True, cap_start=True, twist=0.35):
        P = np.asarray(pts, dtype=np.float64); n = len(P)
        tang = np.gradient(P, axis=0)
        rings = []; prevN = None
        for i in range(n):
            T = tang[i]; T = T / (np.linalg.norm(T) + 1e-12)
            if prevN is None:
                ref = np.array([0.0, 0.0, 1.0]) if abs(T[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
                N = np.cross(T, ref); N = N / (np.linalg.norm(N) + 1e-12)
            else:
                N = prevN - T * np.dot(prevN, T); N = N / (np.linalg.norm(N) + 1e-12)
            B = np.cross(T, N); prevN = N
            ring = []
            for k in range(sides):
                a = 2 * math.pi * k / sides + twist * i
                ring.append(tuple(P[i] + radii[i] * (math.cos(a) * N + math.sin(a) * B)))
            rings.append(ring)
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
    def add_prism_xz(self, poly, y_back, y_front, cx=0.0, cz=0.0, slot=0, cap_back=True):
        """XZ 平面凸多边形沿 Y 挤出 (y_back -> y_front), 封闭实体"""
        n = len(poly)
        verts = [(cx + u, y_back, cz + v) for (u, v) in poly] + [(cx + u, y_front, cz + v) for (u, v) in poly]
        faces = []
        for i in range(1, n - 1):
            if y_front < y_back: faces.append((n, n + i, n + i + 1))
            else: faces.append((n, n + i + 1, n + i))
        if cap_back:
            for i in range(1, n - 1): faces.append((0, i + 1, i))
        for i in range(n):
            j = (i + 1) % n
            faces.append((i, j, n + j, n + i))
        self.add(verts, faces, slot)
    def add_prism_yz(self, poly, x0, x1, slot=0):
        """YZ 平面凸多边形沿 X 挤出 (x0 -> x1), 封闭实体"""
        n = len(poly)
        verts = [(x0, u, v) for (u, v) in poly] + [(x1, u, v) for (u, v) in poly]
        faces = []
        for i in range(1, n - 1):
            faces.append((0, i, i + 1)); faces.append((n, n + i + 1, n + i))
        for i in range(n):
            j = (i + 1) % n
            faces.append((i, j, n + j, n + i))
        self.add(verts, faces, slot)

def Rot(rx=0.0, ry=0.0, rz=0.0):
    return Euler((math.radians(rx), math.radians(ry), math.radians(rz)), 'XYZ').to_matrix()

def hex2lin(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)

def S(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t)

PALETTE_HEX = dict(
    stone="#D9D2BE", stone_shade="#A9A290", stone_light="#EFE9D6", whitewash="#F0E8D4", whitewash_shade="#D6CCB4", whitewash_dirt="#BFB59C",
    moss="#6FA36F", roof="#B8683C", roof_dark="#8E4C2A", roof_light="#D3814E", wood="#8C6A47", wood_dark="#5E4630", wood_light="#A9845C",
    wood_cut="#C9A06B", metal="#6B6F73", metal_light="#959A9E", metal_dark="#44474B", soot="#3B3739", sack="#E4D8BC", sack_shade="#BFAE8C",
    window_dark="#2F2C3A", window_glass="#46586A", seal_water="#3B7FC4", seal_water_light="#7FB8E8", seal_water_dark="#1D4C86",
    wet_green="#47573C", wet_dark="#2B3327",
    corrupt="#3A2A4F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB",
    sludge_dark="#2C2819", sludge="#4E4A2C", sludge_light="#7A7444", water_dark="#0C1317", water_light="#27404A",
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

def stone_rgb(wco, nrm, fh, area, sd, tnum, zk, zbase, moss_h=1.0, bottom_dark=0.15, bottom_h=1.2, facet=0.05, stripe=0.12):
    x, y, z = wco[:, 0], wco[:, 1], wco[:, 2]
    theta = np.arctan2(y, x)
    n_big = vnoise(wco, 0.33, sd); n_mid = vnoise(wco, 1.15, sd + 1)
    band = np.sin(theta * tnum + 1.1 * np.sin(z * zk + 0.7) + 1.9 * vnoise(wco, 0.22, sd + 2))
    s_ = 0.98 + 0.10 * n_big + 0.05 * n_mid + stripe * band + facet * fh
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
        mw = np.clip(S(zbase + moss_h - z, 0.0, moss_h) * (0.35 + 0.90 * blot), 0, 1) * 0.62
        moss_col = COL["moss"][None, :] * (0.78 + 0.16 * (0.5 + 0.5 * n_mid))[:, None]
        rgb = rgb * (1 - mw[:, None]) + moss_col * mw[:, None]
    return rgb

def metal_paint(wco, nrm, fh, sd, zbase=None, bottom_dark=0.0, bottom_h=0.6):
    s_ = 0.88 + 0.10 * vnoise(wco, 2.2, sd) + 0.14 * np.clip(nrm[:, 2], -1, 1) + 0.05 * fh
    if zbase is not None and bottom_dark > 0: s_ *= 1.0 - bottom_dark * (1.0 - S(wco[:, 2] - zbase, 0.0, bottom_h))
    s_ = np.clip(s_, 0.5, 1.25)
    rgb = mixc(COL["metal_dark"], COL["metal"], (s_ - 0.55) / 0.38)
    hi = np.clip((s_ - 1.0) / 0.2, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["metal_light"][None, :] * hi
    return warm_cool(rgb, s_)

def wood_paint(wco, nrm, fh, sd, zbase=None, moss_h=0.0, bottom_dark=0.18, bottom_h=0.6, lighten=0.0, freq=(2.0, 2.0, 0.4)):
    grain = vnoise(wco, freq, sd)
    s_ = 0.92 + 0.10 * grain + 0.06 * fh + 0.10 * np.clip(nrm[:, 2], -1, 1) + lighten
    if zbase is not None: s_ *= 1.0 - bottom_dark * (1.0 - S(wco[:, 2] - zbase, 0.0, bottom_h))
    s_ = np.clip(s_, 0.4, 1.25)
    rgb = mixc(COL["wood_dark"], COL["wood"], (s_ - 0.48) / 0.52)
    hi = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["wood_light"][None, :] * hi
    rgb = warm_cool(rgb, s_)
    if moss_h > 0 and zbase is not None:
        blot = 0.5 + 0.5 * vnoise(wco, 1.3, sd + 5)
        mw = np.clip(S(zbase + moss_h - wco[:, 2], 0.0, moss_h) * (0.35 + 0.8 * blot), 0, 1) * 0.5
        rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.8 * mw[:, None]
    return rgb

def planks_paint(wco, nrm, fh, along, half_w, n_plank, tones, zbase, sd, moss_h=0.7, grain_freq=(3.0, 1.0, 0.22)):
    pw = 2 * half_w / n_plank; px = (along + half_w) / pw
    k = np.floor(np.clip(px, 0, n_plank - 1e-3)); fr = px - k
    tone = np.array(tones, dtype=np.float32)[np.clip(k.astype(int), 0, n_plank - 1)]
    groove = 1.0 - 0.32 * (S(fr, 0.0, 0.07) * (1 - S(fr, 0.07, 0.14)) + S(fr, 0.86, 0.93) * (1 - S(fr, 0.93, 1.0)))
    grain = vnoise(wco, grain_freq, sd)
    s_ = tone * groove * (0.92 + 0.10 * grain + 0.04 * fh)
    s_ *= 1.0 - 0.22 * (1 - S(wco[:, 2] - zbase, 0.0, 0.75)) + 0.05 * S(wco[:, 2] - zbase, 0.5, 2.2)
    s_ = np.clip(s_, 0.4, 1.2)
    rgb = mixc(COL["wood_dark"], COL["wood"], (s_ - 0.45) / 0.55); rgb = warm_cool(rgb, s_)
    if moss_h > 0:
        blot = 0.5 + 0.5 * vnoise(wco, 1.6, sd + 5)
        mw = np.clip(S(zbase + moss_h - wco[:, 2], 0.0, moss_h) * (0.35 + 0.55 * blot), 0, 1) * 0.42
        rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.8 * mw[:, None]
    return rgb

def bake_bevel_geo(geo, width, angle_deg=30.0, slot=0):
    me = bpy.data.meshes.new("_tmpbev"); me.from_pydata(geo.v, [], geo.f); me.update()
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(angle_deg)]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=width, offset_type='OFFSET', segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
    out = Geo(); bm.verts.index_update()
    for v in bm.verts: out.v.append((v.co.x, v.co.y, v.co.z))
    for f in bm.faces:
        out.f.append(tuple(v.index for v in f.verts)); out.slots.append(slot)
    bm.free(); bpy.data.meshes.remove(me)
    return out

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
        SLOT_SEAL: make_material("M_Seal", emission_hex="#3B7FC4", emission_strength=CFG["materials"]["seal_emission_strength"]),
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
    hs = c["house"]; W, D, z1, z2, rz_ = hs["w"], hs["d"], hs["z1"], hs["z2"], hs["ridge_z"]
    hw, hd = W / 2, D / 2
    fl = c["flume"]; slope = fl["slope_deg"]
    def zf(x): return fl["z_high"] - (fl["x_high"] - x) * math.tan(math.radians(slope))

    # ---- 一层石墙 / 二层白灰墙 / 山墙三角
    g = Geo(); g.add_box((0, 0, z1 / 2), (W, D, z1), slot=SLOT_STONE)
    objs["Watermill_StoneWall"] = make_object("Watermill_StoneWall", g, col, mats=mats, bevel=hs["stone_bevel"], jitter=0.022, seed=SEED + 1)
    g = Geo(); g.add_box((0, 0, z1 + (z2 - z1) / 2), (W, D, z2 - z1), slot=SLOT_STONE)
    objs["Watermill_UpperWall"] = make_object("Watermill_UpperWall", g, col, mats=mats, bevel=hs["stone_bevel"], jitter=0.016, seed=SEED + 2)
    g = Geo(); g.add_prism_yz([(-hd, z2 - 0.03), (hd, z2 - 0.03), (0.0, rz_)], -hw + 0.02, hw - 0.02, slot=SLOT_STONE)
    objs["Watermill_Gables"] = make_object("Watermill_Gables", g, col, mats=mats, bevel=0.04, jitter=0.012, seed=SEED + 3)

    # ---- 二层半木框 (深色木梁: 角柱/横档/竖柱/斜撑/山墙系梁/中柱/斜梁)
    g = Geo(); yb = hd + 0.03; xb = hw + 0.03
    def wall_xz(x0, z0, x1, z1, y, w=0.14, d=0.10):
        dx, dz = x1 - x0, z1 - z0; L = math.hypot(dx, dz); ang = math.degrees(math.atan2(-dz, dx))
        g.add_box(((x0 + x1) / 2, y, (z0 + z1) / 2), (L, d, w), rot=Rot(ry=ang), slot=SLOT_WOOD)
    def wall_yz(y0, z0, y1, z1, x, w=0.14, d=0.10):
        dy, dz = y1 - y0, z1 - z0; L = math.hypot(dy, dz); ang = math.degrees(math.atan2(dz, dy))
        g.add_box((x, (y0 + y1) / 2, (z0 + z1) / 2), (d, L, w), rot=Rot(rx=ang), slot=SLOT_WOOD)
    for sy in (-1, 1):
        y = sy * yb
        g.add_box((0, y, z1 + 0.08), (W - 0.10, 0.10, 0.14), slot=SLOT_WOOD)      # 地梁
        g.add_box((0, y, z2 - 0.08), (W - 0.10, 0.10, 0.14), slot=SLOT_WOOD)      # 顶梁
        for xp in (-hw + 0.07, -1.90, 1.90, hw - 0.07):
            g.add_box((xp, y, (z1 + z2) / 2), (0.14, 0.10, z2 - z1), slot=SLOT_WOOD)
        if sy == -1:
            for sx in (-1, 1):
                g.add_box((sx * 0.60, y, (z1 + z2) / 2), (0.12, 0.10, z2 - z1), slot=SLOT_WOOD)
                wall_xz(sx * 1.85, 2.86, sx * 0.74, 4.80, y, w=0.12)
        else:
            wall_xz(-1.85, 2.86, 1.85, 4.95, y, w=0.12); wall_xz(1.85, 2.86, -1.85, 4.95, y, w=0.12)
            wall_xz(-4.80, 2.86, -3.55, 4.98, y, w=0.12); wall_xz(4.80, 2.86, 3.55, 4.98, y, w=0.12)
    for sx in (-1, 1):
        x = sx * xb
        g.add_box((x, 0, z1 + 0.08), (0.10, D - 0.10, 0.14), slot=SLOT_WOOD)
        g.add_box((x, 0, z2 - 0.08), (0.10, D - 0.10, 0.14), slot=SLOT_WOOD)
        for yp in (-(hd - 0.07), hd - 0.07):
            g.add_box((x, yp, (z1 + z2) / 2), (0.10, 0.14, z2 - z1), slot=SLOT_WOOD)
        for yp in (-1.35, 1.35):
            g.add_box((x, yp, (z1 + z2) / 2), (0.10, 0.14, z2 - z1), slot=SLOT_WOOD)
        wall_yz(-3.30, 2.86, -1.50, 4.98, x, w=0.12); wall_yz(3.30, 2.86, 1.50, 4.98, x, w=0.12)
        # 山墙木构: 系梁 + 中柱 + 两根斜梁 (贴在屋面三角面外侧)
        g.add_box((x, 0, z2 + 0.09), (0.10, D - 0.06, 0.14), slot=SLOT_WOOD)
        g.add_box((x, 0, (z2 + rz_) / 2 - 0.02), (0.10, 0.14, rz_ - z2 - 0.10), slot=SLOT_WOOD)
        wall_yz(-hd + 0.12, z2 + 0.12, -0.05, rz_ - 0.06, x, w=0.14)
        wall_yz(hd - 0.12, z2 + 0.12, 0.05, rz_ - 0.06, x, w=0.14)
    objs["Watermill_TimberFrame"] = make_object("Watermill_TimberFrame", g, col, mats=mats, bevel=0.0, jitter=0.008, seed=SEED + 4)

    # ---- 人字屋顶 (沿 X 屋脊, 檐口外挑 0.6, 7 道瓦片条带/坡, 博风板, 脊瓦)
    eave_y = hd + hs["eave_over"]
    eave_z = rz_ - (rz_ - z2) / hd * eave_y
    sv = rz_ - eave_z; slen = math.hypot(eave_y, sv)
    uy = eave_y / slen; uz = -sv / slen; ny = -uz; nz = uy
    phi = math.degrees(math.atan2(uz, uy))
    nrow = hs["tile_rows"]; row_len = slen / nrow; half_rx = hw + hs["roof_over_x"]
    gs = Geo()
    for k in range(nrow):
        sk = (k + 0.5) * row_len
        offn = 0.055 + 0.020 * (nrow - 1 - k) / max(1, nrow - 1)
        cen = (0.0, uy * sk + ny * offn, rz_ + uz * sk + nz * offn)
        gs.add_box(cen, (2 * half_rx, row_len + 0.07, 0.12), rot=Rot(rx=phi), slot=SLOT_ROOF)
    for bx in (-half_rx + 0.04, half_rx - 0.04):                                   # 博风板 (顺坡)
        sk = 0.5 * slen
        cen = (bx, uy * sk + ny * 0.0, rz_ + uz * sk + nz * 0.0)
        gs.add_box(cen, (0.08, slen + 0.06, 0.20), rot=Rot(rx=phi), slot=SLOT_WOOD)
    gm = Geo(); gm.v = [(x, -y, z) for (x, y, z) in gs.v]
    gm.f = [tuple(reversed(fc)) for fc in gs.f]; gm.slots = list(gs.slots)
    g_roof = Geo(); g_roof.merge(gs); g_roof.merge(gm)
    g_roof.add_box((0, 0, rz_ + 0.11), (2 * half_rx + 0.02, 0.30, 0.14), slot=SLOT_ROOF)
    objs["Watermill_Roof"] = make_object("Watermill_Roof", g_roof, col, mats=mats, bevel=0.0, jitter=0.012, seed=SEED + 5)

    # ---- 烟囱 (-X 山墙外, 顶 9.2 高出屋脊 1.2)
    ch = c["chimney"]; g = Geo(); cxc, cyc = ch["cx"], ch["cy"]
    g.add_box((cxc, cyc, 8.65 / 2), (0.72, 0.72, 8.65), slot=SLOT_STONE)
    g.add_box((cxc, cyc, 8.77), (0.94, 0.94, 0.24), slot=SLOT_STONE)
    g.add_box((cxc, cyc, 9.045), (0.56, 0.56, 0.31), slot=SLOT_STONE)
    objs["Watermill_Chimney"] = make_object("Watermill_Chimney", g, col, mats=mats, bevel=0.035, jitter=0.010, seed=SEED + 6)

    # ---- 正门 (-Y 木拱门 1.6×2.3) + 石拱框 + 铁条门环
    dcf = c["door"]; z0d = dcf["bottom_z"]; dw = dcf["width"]; dh = dcf["height"]
    rad = dw / 2; zs = z0d + dh - rad; ydf = -(hd + 0.06); ydc = -hd
    g = Geo(); g.add_box((0, ydc, (z0d + zs) / 2), (dw, dcf["thickness"], zs - z0d), slot=SLOT_WOOD)
    g.add_cyl_between((0, ydf, zs), (0, ydf + dcf["thickness"], zs), rad, dcf["segs"], slot=SLOT_WOOD)
    objs["Watermill_Door"] = make_object("Watermill_Door", g, col, mats=mats, bevel=0.02, jitter=0.010, seed=SEED + 7)
    df = c["door_frame"]; R_mid = (df["ring_outer"] + df["ring_inner"]) / 2; y_frame = -(hd + df["protrude"]) + df["depth"] / 2
    nv = df["voussoirs"]; vspan = 180.0 / nv; g = Geo()
    for k in range(nv):
        ph_ = vspan * (k + 0.5); px_ = R_mid * math.cos(math.radians(ph_)); pz_ = zs + R_mid * math.sin(math.radians(ph_))
        sx_ = 2 * R_mid * math.sin(math.radians(vspan / 2)) + 0.03
        g.add_box((px_, y_frame, pz_), (sx_, df["depth"], df["ring_outer"] - df["ring_inner"]), rot=Rot(ry=90.0 - ph_), slot=SLOT_STONE)
    jc = (df["ring_outer"] + df["ring_inner"]) / 2 + 0.005; jw = df["ring_outer"] - df["ring_inner"] + 0.01
    for sgn in (-1, 1):
        g.add_box((sgn * jc, y_frame, (z0d + zs + 0.10) / 2), (jw, df["depth"], zs + 0.10 - z0d), slot=SLOT_STONE)
    objs["Watermill_DoorFrame"] = make_object("Watermill_DoorFrame", g, col, mats=mats, bevel=df["bevel"], jitter=df["jitter"], seed=SEED + 8)
    g = Geo(); di = c["door_iron"]
    for zst in di["straps_z"]:
        g.add_box((0.0, ydf - di["strap_t"] / 2 + 0.004, zst), (di["strap_w"], di["strap_t"], di["strap_h"]), slot=SLOT_ACCENT)
    vz = di["vstrap_z"]
    g.add_box((0.0, ydf - di["strap_t"] / 2 + 0.004, (vz[0] + vz[1]) / 2), (di["vstrap_w"], di["strap_t"], vz[1] - vz[0]), slot=SLOT_ACCENT)
    gr = Geo(); rr_ = di["ring_r"]; tr_ = di["ring_tr"]
    gr.add_lathe([(rr_ - tr_, -tr_), (rr_ + tr_, -tr_), (rr_ + tr_, tr_), (rr_ - tr_, tr_), (rr_ - tr_, -tr_)], di["ring_segs"], 0.0, 0.0, slot=SLOT_ACCENT)
    Rx = Rot(rx=90.0)
    gr.v = [tuple(Rx @ Vector(p) + Vector((0.0, ydf - 0.04, di["ring_cz"]))) for p in gr.v]
    g.merge(gr)
    objs["Watermill_DoorIron"] = make_object("Watermill_DoorIron", g, col, mats=mats, seed=SEED + 9)

    # ---- 两级石阶 (门底 0.30)
    st = c["steps"]; g = Geo()
    uw, ud, uh, ut = st["upper"]
    g.add_box((0.0, -hd - ud / 2, ut - uh / 2), (uw, ud, uh), slot=SLOT_STONE)
    lw, ld, lh, lt = st["lower"]
    g.add_box((0.0, -hd - ud - ld / 2, lt - lh / 2), (lw, ld, lh), slot=SLOT_STONE)
    objs["Watermill_Steps"] = make_object("Watermill_Steps", g, col, mats=mats, bevel=0.03, jitter=0.010, seed=SEED + 10)

    # ---- 二层 -Y 小阳台 + 木门 + 2 窗
    bl = c["balcony"]; pgz = bl["platform_z"]; g = Geo()
    py0, py1 = -hd - bl["depth"], -hd; pyc = (py0 + py1) / 2
    g.add_box((0.0, pyc, pgz - bl["thick"] / 2), (bl["width"], bl["depth"], bl["thick"]), slot=SLOT_WOOD)
    rail_z = pgz + bl["rail_h"]; rw_ = bl["rail_w"]
    g.add_box((0.0, py0 + 0.04, rail_z), (bl["width"], rw_, rw_), slot=SLOT_WOOD)                     # 前扶手
    for sx in (-1, 1):
        xr_ = sx * (bl["width"] / 2 - 0.04)
        g.add_box((xr_, pyc, rail_z), (rw_, bl["depth"] - 0.06, rw_), slot=SLOT_WOOD)                 # 侧扶手
        for yp in (py0 + 0.04, py1 - 0.08):
            g.add_box((xr_, yp, pgz + 0.46), (bl["post"], bl["post"], 0.92), slot=SLOT_WOOD)          # 角柱
        # 斜撑 (平台下方)
        dy_, dz_ = -(bl["depth"] - 0.35), 0.45; Lb = math.hypot(dy_, dz_); angb = math.degrees(math.atan2(dz_, dy_))
        g.add_box((sx * 0.62, -hd - (bl["depth"] - 0.35) / 2, pgz - 0.05 - 0.225), (0.09, Lb, 0.09), rot=Rot(rx=angb), slot=SLOT_WOOD)
    for xb_ in (-0.38, 0.0, 0.38):
        g.add_box((xb_, py0 + 0.05, pgz + 0.44), (0.045, 0.045, 0.84), slot=SLOT_WOOD)                # 栏杆小柱
    objs["Watermill_Balcony"] = make_object("Watermill_Balcony", g, col, mats=mats, bevel=0.02, jitter=0.006, seed=SEED + 11)
    bd = c["balcony_door"]; g = Geo(); bw = bd["width"]; bra = bw / 2; bz0 = bd["bottom_z"]
    bzs = bz0 + bd["height"] - bra
    g.add_box((0.0, -hd, (bz0 + bzs) / 2), (bw, bd["thickness"], bzs - bz0), slot=SLOT_WOOD)
    g.add_cyl_between((0.0, -hd - bd["thickness"] / 2, bzs), (0.0, -hd + bd["thickness"] / 2, bzs), bra, bd["segs"], slot=SLOT_WOOD)
    for zsh in bd["hinges_z"]:
        g.add_box((0.0, -hd - bd["thickness"] / 2 - 0.012, zsh), (0.76, 0.03, 0.08), slot=SLOT_ACCENT)
    objs["Watermill_BalconyDoor"] = make_object("Watermill_BalconyDoor", g, col, mats=mats, bevel=0.02, jitter=0.008, seed=SEED + 12)
    wn = c["windows"]; g = Geo(); ww = wn["w"]; wh = wn["h"]; zcw = wn["zc"]; fw = wn["frame"]; wd = wn["depth"]
    ywf = -hd - 0.04
    for sx in wn["xs"]:
        g.add_box((sx, -hd - 0.015, zcw), (ww, 0.04, wh), slot=SLOT_ACCENT)                            # 深色窗芯
        for sgn in (-1, 1):
            g.add_box((sx + sgn * (ww / 2 + fw / 2), ywf, zcw), (fw, wd, wh + 2 * fw), slot=SLOT_WOOD)
            g.add_box((sx, ywf, zcw + sgn * (wh / 2 + fw / 2)), (ww + 2 * fw, wd, fw), slot=SLOT_WOOD)
        g.add_box((sx, ywf - 0.025, zcw), (0.05, 0.06, wh), slot=SLOT_WOOD)                            # 竖棂
        g.add_box((sx, ywf - 0.025, zcw), (ww, 0.06, 0.05), slot=SLOT_WOOD)                            # 横棂
        g.add_box((sx, ywf - 0.02, zcw - wh / 2 - fw - 0.03), (ww + 0.24, 0.16, 0.08), slot=SLOT_WOOD) # 窗台
    objs["Watermill_Windows"] = make_object("Watermill_Windows", g, col, mats=mats, bevel=0.015, jitter=0.006, seed=SEED + 13)

    # ---- SEAL_Water: 水滴 + 两圈波纹 r0.6 厚 0.05 (#3B7FC4, 朝 -Y)
    se = c["seal"]; sx_, sy_, sz_ = se["center"]; dt_, rt_ = se["disc_t"], se["relief_t"]
    g = Geo()
    g.add_cyl_between((sx_, sy_, sz_), (sx_, sy_ - dt_, sz_), se["radius"], 16, slot=SLOT_SEAL)
    ymid = sy_ - dt_ - rt_ / 2
    for (ro, ri) in se["rings"]:
        g.add_ring_disc((sx_, ymid, sz_), (0.0, 1.0, 0.0), ro, ri, rt_, se["segs"], slot=SLOT_SEAL)
    g.add_prism_xz(se["drop"], sy_ - dt_, sy_ - dt_ - rt_, cx=sx_, cz=sz_, slot=SLOT_SEAL, cap_back=True)
    objs["SEAL_Water"] = make_object("SEAL_Water", g, col, origin=(sx_, sy_, sz_), mats=mats, recalc=True, seed=SEED + 14)

    # ---- 水轮 PART_Wheel (原点=轮轴中心, 轴沿 X, 轮面 YZ)
    wh = c["wheel"]; Wc = wh["center"]; g = Geo()
    g.add_cyl_between((wh["axle_x"][0], 0, 0), (wh["axle_x"][1], 0, 0), wh["axle_r"], 10, slot=SLOT_WOOD)
    g.add_cyl_between((-wh["hub_len"] / 2, 0, 0), (wh["hub_len"] / 2, 0, 0), wh["hub_r"], 12, slot=SLOT_WOOD)
    for k in range(wh["paddles"]):
        ang = 2 * math.pi * k / wh["paddles"]; diry, dirz = -math.sin(ang), math.cos(ang)
        rr_p = wh["radius"] - wh["paddle_len"] / 2
        g.add_box((0.0, diry * rr_p, dirz * rr_p), (wh["width"], wh["paddle_t"], wh["paddle_len"]), rot=Rot(rx=math.degrees(ang)), slot=SLOT_WOOD)
    for k in range(wh["spokes"]):
        ang = 2 * math.pi * k / wh["spokes"]; dv = Vector((0.0, -math.sin(ang), math.cos(ang)))
        g.add_beam(tuple(dv * 0.30), tuple(dv * (wh["radius"] - wh["paddle_len"] + 0.10)), 0.15, 0.14, slot=SLOT_WOOD)
    for sxn in (-1, 1):
        g.add_ring_disc((sxn * wh["ring_x"], 0.0, 0.0), (1.0, 0.0, 0.0), wh["ring_r_out"], wh["ring_r_in"], wh["ring_thick"], wh["segs"], slot=SLOT_WOOD)
    g.shift(Wc[0], Wc[1], Wc[2])                      # 转到建筑局部坐标 (make_object 再减去 origin 得网格本地坐标)
    objs["PART_Wheel"] = make_object("PART_Wheel", g, col, origin=Wc, mats=mats, bevel=0.0, jitter=0.008, seed=SEED + 20)

    # ---- 水槽 (宽1 深0.6, 从 X+12m 高 6.5 倾斜 3° 到轮侧上方) + 渠首石进水口 + 4 组 A 字支架
    xh, xl = fl["x_high"], fl["x_low"]; Lf = (xh - xl) / math.cos(math.radians(slope))
    xm = (xh + xl) / 2; zfm = zf(xm); iw = fl["inner_w"]; dp = fl["depth"]; bt = fl["board_t"]; wt_ = fl["wall_t"]
    g = Geo()
    g.add_box((0, 0, -bt / 2), (Lf, iw + 2 * wt_, bt), slot=SLOT_WOOD)
    for sy in (-1, 1):
        g.add_box((0, sy * (iw / 2 + wt_ / 2), dp / 2), (Lf, wt_, dp), slot=SLOT_WOOD)
    Rf = Rot(ry=-slope)
    g.v = [tuple(Rf @ Vector(p) + Vector((xm, 0.0, zfm))) for p in g.v]
    objs["Watermill_Flume"] = make_object("Watermill_Flume", g, col, mats=mats, bevel=0.025, jitter=0.010, seed=SEED + 21)
    ik = c["intake"]; ix0, ix1 = ik["x0"], ik["x1"]; ixc = (ix0 + ix1) / 2; g = Geo()
    g.add_box((ixc, 0, 6.5 - 0.12), (ix1 - ix0, 1.90, 0.24), slot=SLOT_STONE)
    for sy in (-1, 1):
        g.add_box((ixc, sy * 0.76, 6.82), (ix1 - ix0, 0.32, 1.12), slot=SLOT_STONE)
    g.add_box((ixc, 0, 7.47), (ix1 - ix0, 1.92, 0.18), slot=SLOT_STONE)
    objs["Watermill_FlumeIntake"] = make_object("Watermill_FlumeIntake", g, col, mats=mats, bevel=0.04, jitter=0.012, seed=SEED + 22)
    sp = c["supports"]; g = Geo(); table = sp["ground_table"]
    def ground_rel(x):
        if x <= table[0][0]: return table[0][1]
        for i in range(len(table) - 1):
            xa, za = table[i]; xb2, zb2 = table[i + 1]
            if xa <= x <= xb2:
                t = (x - xa) / (xb2 - xa); return za + (zb2 - za) * t
        return table[-1][1]
    for xi in sp["xs"]:
        zg_ = ground_rel(xi); zt_ = zf(xi) + 0.50; zbot_ = zf(xi) - bt - 0.08
        for sy in (-1, 1):
            g.add_beam((xi, sy * 0.95, zg_ - 0.06), (xi, sy * 0.66, zt_), 0.14, 0.14, slot=SLOT_WOOD)
        zm_ = (zg_ + zt_) / 2; ym_ = 0.95 + (0.66 - 0.95) * (zm_ - zg_) / (zt_ - zg_)
        g.add_beam((xi, -ym_, zm_), (xi, ym_, zm_), 0.12, 0.12, slot=SLOT_WOOD)
        g.add_beam((xi, -0.72, zbot_), (xi, 0.72, zbot_), 0.16, 0.14, slot=SLOT_WOOD)
    objs["Watermill_FlumeSupports"] = make_object("Watermill_FlumeSupports", g, col, mats=mats, bevel=0.02, jitter=0.010, seed=SEED + 23)

    # ---- 回水池 6×3 (池底 -0.8, 池壁 +0.2, 水面不建模)
    po = c["pool"]; px0, px1, py_0, py_1 = po["x0"], po["x1"], po["y0"], po["y1"]
    pb_, pt_ = po["bottom_z"], po["top_z"]; pw_ = po["wall_t"]; pcx = (px0 + px1) / 2; pcy = (py_0 + py_1) / 2
    Wp, Dp, Hp = px1 - px0, py_1 - py_0, pt_ - pb_; g = Geo()
    g.add_box((pcx, pcy, pb_ - 0.075), (Wp, Dp, 0.15), slot=SLOT_STONE)
    g.add_box((px0 + pw_ / 2, pcy, (pb_ + pt_) / 2), (pw_, Dp, Hp), slot=SLOT_STONE)
    g.add_box((px1 - pw_ / 2, pcy, (pb_ + pt_) / 2), (pw_, Dp, Hp), slot=SLOT_STONE)
    g.add_box((pcx, py_0 + pw_ / 2, (pb_ + pt_) / 2), (Wp - 2 * pw_, pw_, Hp), slot=SLOT_STONE)
    g.add_box((pcx, py_1 - pw_ / 2, (pb_ + pt_) / 2), (Wp - 2 * pw_, pw_, Hp), slot=SLOT_STONE)
    objs["Watermill_Pool"] = make_object("Watermill_Pool", g, col, mats=mats, bevel=0.04, jitter=0.006, seed=SEED + 24)

    # ---- PART_Sluice (原点=闸板底部中心, +Z 提起)
    sl = c["sluice"]; slx = sl["x"]; slz = zf(slx); org_sl = (slx, 0.0, slz)
    g = Geo()
    g.add_box((0, 0, sl["height"] / 2), (sl["thickness"], sl["width"], sl["height"]), slot=SLOT_WOOD)
    for sy in (-1, 1):
        g.add_box((0, sy * sl["posts_y"], 0.85), (sl["post_w"], sl["post_w"], sl["post_h"]), slot=SLOT_WOOD)
        g.add_box((0, sy * 0.26, sl["height"] + 0.09), (0.08, 0.08, 0.22), slot=SLOT_WOOD)
    g.add_box((0, 0, sl["height"] + 0.20), (0.10, sl["handle_w"], 0.10), slot=SLOT_WOOD)
    for sxn in (-1, 1):
        g.add_box((sxn * (sl["thickness"] / 2 + 0.006), 0, 1.05), (0.02, 1.10, 0.10), slot=SLOT_ACCENT)
    g.shift(org_sl[0], org_sl[1], org_sl[2])          # 转到建筑局部坐标 (make_object 再减去 origin)
    objs["PART_Sluice"] = make_object("PART_Sluice", g, col, origin=org_sl, mats=mats, bevel=0.02, jitter=0.008, seed=SEED + 25)

    # ---- PROP_: 麻袋3 + 木桶2 + 倒扣小木船1 + 木梯1 (每个 <=150 面)
    pr = c["props"]
    for i, (nm, pos, yaw, size) in enumerate(pr["sacks"]):
        gs = Geo(); gs.add_box((pos[0], pos[1], pos[2] + size[2] / 2), size, rot=Rot(rz=yaw), slot=SLOT_ACCENT)
        gf = Geo(); gf.merge(bake_bevel_geo(gs, 0.10, 30.0, SLOT_ACCENT))
        gf.add_cyl_between((pos[0] + 0.05 * math.sin(math.radians(yaw)), pos[1] + 0.05 * math.cos(math.radians(yaw)), pos[2] + size[2] - 0.03),
                           (pos[0] + 0.05 * math.sin(math.radians(yaw)), pos[1] + 0.05 * math.cos(math.radians(yaw)), pos[2] + size[2] + 0.09),
                           0.075, 6, r1=0.045, slot=SLOT_ACCENT)
        objs[nm] = make_object(nm, gf, col, mats=mats, jitter=0.010, seed=SEED + 30 + i)
    br = pr["barrel"]
    for i, (nm, pos, yaw) in enumerate(br["places"]):
        gb = Geo(); hh = br["h"]; re_, rm_ = br["r_end"], br["r_mid"]
        gb.add_lathe([(0.0, pos[2]), (re_, pos[2]), (rm_, pos[2] + hh * 0.32), (rm_, pos[2] + hh * 0.68), (re_, pos[2] + hh), (0.0, pos[2] + hh)],
                     br["segs"], pos[0], pos[1], slot=SLOT_WOOD)
        for zc in (hh * 0.22, hh * 0.78):
            rr2 = re_ + (rm_ - re_) * (1.0 - abs(zc / hh - 0.5) * 2.0 * 0.9)
            gb.add_cyl_between((pos[0], pos[1], pos[2] + zc - 0.035), (pos[0], pos[1], pos[2] + zc + 0.035), rr2 + 0.02, br["segs"], slot=SLOT_ACCENT)
        objs[nm] = make_object(nm, gb, col, mats=mats, jitter=0.008, seed=SEED + 40 + i)
    # 倒扣小木船: 7 边形截面放样封闭实体 (龙骨朝上), 长 2.2 宽 0.82 高 0.46
    bo = pr["boat"]; g = Geo(); Lb_ = bo["length"]; Wb = bo["beam"]; Hb = bo["height"]
    xs_ = [-Lb_ / 2, -Lb_ * 0.32, -Lb_ * 0.08, Lb_ * 0.18, Lb_ * 0.40, Lb_ / 2]
    ws_ = [0.22, 0.72, 1.00, 0.95, 0.62, 0.20]; hs_ = [0.55, 0.86, 1.00, 0.98, 0.78, 0.48]
    secs = []; nsec = 7
    for x_, wsc, hsc in zip(xs_, ws_, hs_):
        w_ = Wb * wsc / 2; h_ = Hb * hsc
        prof = [(-w_, 0.0), (-w_, h_ * 0.52), (-w_ * 0.62, h_ * 0.86), (0.0, h_), (w_ * 0.62, h_ * 0.86), (w_, h_ * 0.52), (w_, 0.0)]
        secs.append([(x_, yy_, zz_) for (yy_, zz_) in prof])
    vb_ = [p for sec in secs for p in sec]; fb_ = []
    for i_ in range(len(secs) - 1):
        a_ = i_ * nsec; b_ = (i_ + 1) * nsec
        for k_ in range(nsec):
            k2_ = (k_ + 1) % nsec
            fb_.append((a_ + k_, a_ + k2_, b_ + k2_, b_ + k_))
    for end_, xcap in ((0, xs_[0] - 0.02), (len(secs) - 1, xs_[-1] + 0.02)):
        ci = len(vb_); vb_.append((xcap, 0.0, Hb * 0.28)); base = end_ * nsec
        for k_ in range(nsec):
            k2_ = (k_ + 1) % nsec
            fb_.append((ci, base + k2_, base + k_) if end_ == 0 else (ci, base + k_, base + k2_))
    g.add(vb_, fb_, SLOT_WOOD)
    Rbz = Rot(rz=bo["yaw"]); bp = bo["pos"]
    g.v = [tuple(Rbz @ Vector(p) + Vector(bp)) for p in g.v]
    objs["PROP_Boat"] = make_object("PROP_Boat", g, col, mats=mats, jitter=0.010, seed=SEED + 50)
    # 木梯 (靠在 -Y 二层墙面)
    ld = pr["ladder"]; g = Geo(); p0 = Vector(ld["base"]); p1 = Vector(ld["top"]); ax = (p1 - p0)
    for sxn in (-1, 1):
        offx = Vector((sxn * ld["half_w"], 0.0, 0.0))
        g.add_beam(tuple(p0 + offx), tuple(p1 + offx), ld["rail_w"], ld["rail_t"], slot=SLOT_WOOD)
    for k in range(ld["rungs"]):
        t = 0.16 + 0.68 * k / max(1, ld["rungs"] - 1)
        pc = p0 + ax * t
        g.add_box((pc.x, pc.y + 0.03, pc.z), (2 * ld["half_w"] + 0.04, 0.055, 0.06), slot=SLOT_WOOD)
    objs["PROP_Ladder"] = make_object("PROP_Ladder", g, col, mats=mats, jitter=0.008, seed=SEED + 51)
    return objs

# ----------------------------------------------------------------------------- vertex color painting
def paint_all(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    hs = c["house"]; hd = hs["d"] / 2; fl = c["flume"]; slope = fl["slope_deg"]
    def zf_rel(xr): return fl["z_high"] - (fl["x_high"] - xr) * math.tan(math.radians(slope))
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; area = A["area"][A["lf"]]
        fc = A["ctr"] + loc; fl_ = A["lf"]; nl = A["nl"]; npoly = A["npoly"]
        mnames = [m.name if m else "" for m in me.materials]
        pm = np.array(mnames)[A["mat"]][fl_] if mnames else np.array([""] * nl)
        sd = SEED + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[fl_]
        xr = wco[:, 0] - cx; yr = wco[:, 1] - cy; zr = wco[:, 2] - zg
        rad = np.hypot(xr, yr); theta = np.arctan2(yr, xr)

        if name == "Watermill_StoneWall":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 24.0, 0.75, zg, moss_h=1.3, bottom_dark=0.22, bottom_h=1.4)
            blot = 0.5 + 0.5 * vnoise(wco, 0.55, sd + 9)
            mw = np.clip((blot - 0.30) * 0.8 * S(zr, 0.0, 1.8) * (1 - S(zr, 1.6, 2.6)) * (0.5 + 0.5 * np.abs(nrm[:, 1])), 0, 1) * 0.35
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.78 * mw[:, None]
            set_colors(ob, rgb)
        elif name == "Watermill_DoorFrame":
            set_colors(ob, stone_rgb(wco, nrm, fh, area, sd, 9.0, 2.4, zg + 0.30, moss_h=0.6, bottom_dark=0.16, bottom_h=0.9))
        elif name == "Watermill_Steps":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 8.0, 2.0, zg, moss_h=0.45, bottom_dark=0.20, bottom_h=0.45)
            set_colors(ob, rgb)
        elif name == "Watermill_Chimney":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 12.0, 1.6, zg, moss_h=0.0, bottom_dark=0.16, bottom_h=1.6)
            n1 = 0.5 + 0.5 * vnoise(wco, 1.4, sd + 3)
            sw = np.clip(S(zr, 7.2, 9.2) * (0.45 + 0.55 * n1), 0, 1)
            rgb = rgb * (1 - sw[:, None]) + COL["soot"][None, :] * 1.05 * sw[:, None]
            set_colors(ob, rgb)
        elif name == "Watermill_FlumeIntake":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 8.0, 2.2, zg + 6.2, moss_h=0.0, bottom_dark=0.15, bottom_h=0.8)
            wet = np.clip(S(nrm[:, 2], -0.2, 0.8) * 0.5 + 0.35, 0, 1) * np.clip(0.5 + 0.5 * vnoise(wco, 1.6, sd + 4), 0, 1)
            wc_ = 0.26 * wet
            rgb = rgb * (1 - wc_[:, None]) + COL["wet_green"][None, :] * 0.9 * wc_[:, None]
            set_colors(ob, rgb)
        elif name == "Watermill_Pool":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 8.0, 2.0, zg, moss_h=0.0, bottom_dark=0.10, bottom_h=0.4)
            wetf = np.clip(S(0.28 - zr, 0.0, 0.9) * 0.85 + 0.12, 0, 1)
            nw = 0.5 + 0.5 * vnoise(wco, 1.2, sd + 5)
            wetf = np.clip(wetf * (0.65 + 0.5 * nw), 0, 1)
            rgb = rgb * (1 - wetf[:, None] * 0.65) + COL["wet_dark"][None, :] * (0.95 + 0.25 * nw)[:, None] * wetf[:, None] * 0.65
            set_colors(ob, rgb)
        elif name in ("Watermill_UpperWall", "Watermill_Gables"):
            n_big = vnoise(wco, 0.35, sd + 11); n_mid = vnoise(wco, 1.1, sd + 12)
            trowel = np.sin((xr * 3.1 + yr * 2.3) + 0.8 * np.sin(zr * 1.6) + 1.5 * vnoise(wco, 0.3, sd + 13))
            s_ = 1.00 + 0.07 * n_big + 0.04 * n_mid + 0.055 * trowel + 0.04 * fh + 0.09 * np.clip(nrm[:, 2], -1, 1)
            s_ *= 1.0 - 0.20 * S(zr, hs["z2"] - 0.55, hs["z2"]) * (0.6 + 0.5 * vnoise(wco, 1.2, sd + 14))   # 檐下脏旧
            if name == "Watermill_UpperWall":
                s_ *= 1.0 - 0.22 * (1.0 - S(zr - hs["z1"], 0.0, 0.55))                                        # 墙脚略脏
            s_ = np.clip(s_, 0.55, 1.22)
            rgb = mixc(COL["whitewash_shade"], COL["whitewash"], (s_ - 0.68) / 0.38)
            hi = np.clip((s_ - 1.06) / 0.16, 0, 1)[:, None]
            rgb = rgb * (1 - hi) + (COL["whitewash"] * 1.04)[None, :] * hi
            rgb = warm_cool(rgb, s_)
            blot = 0.5 + 0.5 * vnoise(wco, 0.75, sd + 15)
            mw = np.clip((blot - 0.42) * 1.1 * (0.4 + 0.6 * np.abs(nrm[:, 1])) * (1.0 - S(zr, hs["z2"], hs["ridge_z"]) * 0.5), 0, 1) * 0.28
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.78 * mw[:, None]
            set_colors(ob, rgb)
        elif name == "Watermill_TimberFrame":
            rgb = wood_paint(wco, nrm, fh, sd, zbase=zg, bottom_dark=0.10, bottom_h=0.7, lighten=-0.07, freq=(2.4, 2.4, 1.1))
            set_colors(ob, np.clip(rgb * 0.86, 0, 1.2))
        elif name == "Watermill_Roof":
            is_roof = (pm == "M_Roof"); is_wood = (pm == "M_Wood"); rgb = np.zeros((nl, 3), dtype=np.float32)
            if is_roof.any():
                rw = wco[is_roof]; rn = nrm[is_roof]; rf = fh[is_roof]; ry = yr[is_roof]; rz__ = zr[is_roof]
                n1 = vnoise(rw, 0.6, sd); grain = vnoise(rw, (0.4, 3.0, 3.0), sd + 2)
                s_along = 0.7807 * np.abs(ry) + 0.6246 * (hs["ridge_z"] - rz__)
                row = np.floor(np.maximum(s_along, 0.0) / 0.75)
                tone = 0.5 + 0.5 * np.sin(row * 1.9 + 0.7)
                s_ = 0.92 + 0.08 * n1 + 0.07 * grain + 0.05 * rf + 0.12 * np.clip(rn[:, 2], -1, 1) + 0.07 * tone
                s_ = np.clip(s_, 0.5, 1.22)
                c2 = mixc(COL["roof_dark"], COL["roof"], (s_ - 0.55) / 0.45)
                hi = np.clip((s_ - 1.02) / 0.16, 0, 1)[:, None]; c2 = c2 * (1 - hi) + COL["roof_light"][None, :] * hi
                c2 = warm_cool(c2, s_)
                blot = 0.5 + 0.5 * vnoise(rw, 0.8, sd + 5)
                mw = np.clip(S(np.abs(ry), 3.1, 4.1) * (blot - 0.25) * 0.8, 0, 1) * 0.35
                rgb[is_roof] = c2 * (1 - mw[:, None]) + COL["moss"][None, :] * 0.75 * mw[:, None]
            if is_wood.any():
                rgb[is_wood] = wood_paint(wco[is_wood], nrm[is_wood], fh[is_wood], sd + 1, lighten=-0.04, freq=(2.2, 0.8, 2.2))
            set_colors(ob, rgb)
        elif name == "Watermill_Door":
            rgb = planks_paint(wco, nrm, fh, xr, c["door"]["width"] / 2, 4, [0.98, 0.86, 1.06, 0.92], zg + c["door"]["bottom_z"], sd, moss_h=0.45)
            set_colors(ob, rgb)
        elif name == "Watermill_BalconyDoor":
            is_metal = (pm == "M_Accent")
            rgb = planks_paint(wco, nrm, fh, xr, c["balcony_door"]["width"] / 2, 2, [0.98, 0.88], zg + c["balcony_door"]["bottom_z"], sd, moss_h=0.15, grain_freq=(3.0, 1.0, 3.0))
            if is_metal.any(): rgb[is_metal] = metal_paint(wco[is_metal], nrm[is_metal], fh[is_metal], sd + 3)
            set_colors(ob, rgb)
        elif name == "Watermill_DoorIron":
            set_colors(ob, metal_paint(wco, nrm, fh, sd))
        elif name == "Watermill_Windows":
            is_pane = (pm == "M_Accent")
            rgb = np.zeros((nl, 3), dtype=np.float32)
            if is_pane.any():
                pw_ = wco[is_pane]; pf_ = fh[is_pane]; pn_ = nrm[is_pane]
                ng = 0.5 + 0.5 * vnoise(pw_, 2.1, sd + 4)
                refl = np.clip(-pn_[:, 1], 0, 1) * (0.35 + 0.4 * pn_[:, 2])
                cg_ = mixc(COL["window_dark"], COL["window_glass"], (0.30 + 0.65 * ng) * np.clip(0.5 + refl + 0.35 * pf_, 0, 1))
                rgb[is_pane] = cg_ * (0.82 + 0.22 * pf_ + 0.12 * ng)[:, None]
            if (~is_pane).any():
                rgb[~is_pane] = wood_paint(wco[~is_pane], nrm[~is_pane], fh[~is_pane], sd + 1, zbase=zg, bottom_dark=0.06, lighten=-0.02, freq=(2.4, 2.4, 1.4))
            set_colors(ob, rgb)
        elif name == "Watermill_Balcony":
            set_colors(ob, wood_paint(wco, nrm, fh, sd, zbase=zg, bottom_dark=0.10, bottom_h=0.8, lighten=-0.02, freq=(2.2, 2.2, 1.2)))
        elif name == "Watermill_Flume":
            rgb = wood_paint(wco, nrm, fh, sd, zbase=None, lighten=-0.03, freq=(2.6, 1.6, 2.0))
            depth_ab = zr - np.array([zf_rel(xx) for xx in xr]) + 0.0
            wet = np.clip(1.0 - S(depth_ab, 0.05, 0.50), 0, 1) * (0.60 + 0.25 * np.clip(0.5 + 0.5 * vnoise(wco, 1.3, sd + 5), 0, 1))
            rgb = rgb * (1.0 - 0.42 * np.clip(1 - S(depth_ab, 0.0, 0.55), 0, 1))[:, None]
            rgb = rgb * (1 - wet[:, None]) + COL["wet_green"][None, :] * 0.85 * wet[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Watermill_FlumeSupports":
            rgb = wood_paint(wco, nrm, fh, sd, zbase=zg, moss_h=1.2, bottom_dark=0.30, bottom_h=1.6, lighten=-0.05, freq=(2.0, 2.0, 0.8))
            wet = np.clip(S(zr, 2.2, 0.2) * (0.4 + 0.4 * np.clip(0.5 + 0.5 * vnoise(wco, 1.1, sd + 6), 0, 1)), 0, 1) * 0.30
            rgb = rgb * (1 - wet[:, None]) + COL["wet_green"][None, :] * 0.8 * wet[:, None]
            set_colors(ob, rgb)
        elif name == "SEAL_Water":
            se_c = c["seal"]; scx, _, scz = se_c["center"]
            rho = np.hypot(xr - scx, zr - scz) / se_c["radius"]
            n1 = vnoise(wco, 3.0, sd); fhd = np.clip(-nrm[:, 1], 0, 1)          # 朝前(-Y)
            t = np.clip(1.0 - rho, 0, 1)
            cc = mixc(COL["seal_water_dark"], COL["seal_water"], 0.25 + 0.72 * t)
            hi = np.clip((t - 0.45) * 1.5 + 0.25 * n1, 0, 1)[:, None] * 0.55
            cc = cc * (1 - hi) + COL["seal_water_light"][None, :] * hi
            rel_f = np.clip((se_c["center"][1] - se_c["disc_t"] - 0.004 - yr) / 0.012, 0, 1)[:, None] * fhd[:, None]
            cc = cc * (1 - rel_f * 0.55) + COL["seal_water_light"][None, :] * 1.02 * (rel_f * 0.55)   # 浮雕(水滴/波纹)前表面提亮
            s_ = (0.86 + 0.12 * fhd + 0.06 * fh + 0.06 * n1)
            set_colors(ob, np.clip(cc * s_[:, None], 0, 1.25))
        elif name == "PART_Wheel":
            rgb = wood_paint(wco, nrm, fh, sd, zbase=None, lighten=-0.03, freq=(2.0, 1.6, 2.0))
            wcz = c["wheel"]["center"][2]
            low = S(zr, wcz - 0.6, 0.5)                                         # 靠下 1/3 更湿更暗更绿
            low = np.clip(low, 0, 1)
            nwet = 0.5 + 0.5 * vnoise(wco, 1.2, sd + 5)
            rgb = rgb * (1.0 - 0.34 * low)[:, None]
            mw_ = low * (0.35 + 0.45 * nwet)
            rgb = rgb * (1 - mw_[:, None]) + COL["wet_green"][None, :] * 0.92 * mw_[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "PART_Sluice":
            is_w = (pm == "M_Wood"); rgb = np.zeros((nl, 3), dtype=np.float32)
            if is_w.any():
                rgb[is_w] = wood_paint(wco[is_w], nrm[is_w], fh[is_w], sd + 1, lighten=-0.02, freq=(2.2, 0.8, 2.2))
            acc = ~is_w
            if acc.any(): rgb[acc] = metal_paint(wco[acc], nrm[acc], fh[acc], sd + 4)
            set_colors(ob, rgb)
        elif name.startswith("PROP_Sack"):
            s_ = 0.94 + 0.10 * vnoise(wco, 2.0, sd) + 0.06 * fh + 0.10 * np.clip(nrm[:, 2], -1, 1)
            s_ *= 1.0 - 0.20 * (1.0 - S(zr, 0.0, 0.28)); s_ = np.clip(s_, 0.55, 1.2)
            rgb = mixc(COL["sack_shade"], COL["sack"], (s_ - 0.62) / 0.36); rgb = warm_cool(rgb, s_)
            weave = 0.04 * np.sin((xr + yr) * 26.0) * np.sin(zr * 22.0)
            set_colors(ob, np.clip(rgb * (1.0 + weave[:, None]), 0, 1.2))
        elif name.startswith("PROP_Barrel"):
            is_w = (pm == "M_Wood"); rgb = np.zeros((nl, 3), dtype=np.float32)
            if is_w.any():
                bth = theta[is_w]; stv = np.floor((bth + math.pi) / (2 * math.pi) * 8.0)
                rngb = np.random.default_rng(sd + 3); stab = rngb.uniform(-1, 1, 10).astype(np.float32)
                tone = stab[np.mod(stv.astype(int), 8)]
                grain = vnoise(wco[is_w], (3.0, 3.0, 0.5), sd + 1)
                s_ = 0.94 + 0.09 * tone + 0.08 * grain + 0.05 * fh[is_w] + 0.10 * np.clip(nrm[is_w, 2], -1, 1)
                s_ *= 1.0 - 0.20 * (1.0 - S(zr[is_w], 0.0, 0.22)); s_ = np.clip(s_, 0.45, 1.22)
                cw = mixc(COL["wood_dark"], COL["wood"], (s_ - 0.48) / 0.52)
                hi = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]; cw = cw * (1 - hi) + COL["wood_light"][None, :] * hi
                rgb[is_w] = warm_cool(cw, s_)
            acc = ~is_w
            if acc.any(): rgb[acc] = metal_paint(wco[acc], nrm[acc], fh[acc], sd + 4)
            set_colors(ob, rgb)
        elif name in ("PROP_Boat", "PROP_Ladder"):
            rgb = wood_paint(wco, nrm, fh, sd, zbase=zg, bottom_dark=0.14, bottom_h=0.5, lighten=-0.02, freq=(2.4, 1.4, 2.2))
            set_colors(ob, rgb)
        else:
            set_colors(ob, np.ones((nl, 3), dtype=np.float32) * 0.8)
    return True

# ----------------------------------------------------------------------------- overlay / anchors / collision (round 4)
def mirrored_y(geo):
    out = Geo(); out.v = [(x, -y, z) for (x, y, z) in geo.v]
    out.f = [tuple(reversed(fc)) for fc in geo.f]; out.slots = list(geo.slots); return out

def build_overlay(cols, mats):
    """污染覆盖层对象 (集合 Watermill_Overlay_Corrupt, 独立对象, M_Corrupt)"""
    c = CFG; col = cols["Watermill_Overlay_Corrupt"]; ov = c["overlay"]; fl = c["flume"]; slope = fl["slope_deg"]
    po = c["pool"]; wh = c["wheel"]; Wc = wh["center"]; objs = {}
    def zf(x): return fl["z_high"] - (fl["x_high"] - x) * math.tan(math.radians(slope))

    # ---- OVERLAY_Sludge_Flume: 渠内淤泥团 (沿水槽底的椭球泥团)
    sf = ov["sludge_flume"]; g = Geo(); rng = np.random.default_rng(SEED + 301)
    for k in range(sf["n"]):
        t = (k + 0.5) / sf["n"]; x = sf["x0"] + (sf["x1"] - sf["x0"]) * t
        y = 0.14 * math.sin(k * 1.9 + 0.4); z = zf(x) + 0.33 + 0.04 * math.sin(k * 2.3)
        rx_, ry_, rz2 = sf["radii"]
        rad_ = (rx_ * rng.uniform(0.85, 1.1), ry_ * rng.uniform(0.85, 1.05), rz2 * rng.uniform(0.85, 1.1))
        g.add_ellipsoid((x + rng.uniform(-0.08, 0.08), y, z), rad_, rot=Rot(rx=rng.uniform(-8, 8), ry=slope + rng.uniform(-4, 4), rz=rng.uniform(-12, 12)), segs=8, rings=3, slot=SLOT_CORRUPT)
    objs["OVERLAY_Sludge_Flume"] = make_object("OVERLAY_Sludge_Flume", g, col, mats=mats, recalc=True, seed=SEED + 301)

    # ---- OVERLAY_Sludge_Pool: 水池满泥到池口 (泥板 + 表面泥团)
    sp_ = ov["sludge_pool"]; g = Geo(); wt = po["wall_t"]; pcx = (po["x0"] + po["x1"]) / 2; pcy = (po["y0"] + po["y1"]) / 2
    Wp = (po["x1"] - po["x0"]) - 2 * wt - 0.04; Dp = (po["y1"] - po["y0"]) - 2 * wt - 0.04
    g.add_box((pcx, pcy, -0.38), (Wp, Dp, 0.82), slot=SLOT_CORRUPT)          # 顶面 z=0.03, 底面 -0.79
    rng = np.random.default_rng(SEED + 302)
    for k in range(sp_["n"]):
        px_ = po["x0"] + wt + 0.35 + (Wp - 0.7) * ((k + 0.5) / sp_["n"]) + rng.uniform(-0.12, 0.12)
        py_ = pcy + 1.9 * math.sin(k * 1.7 + 0.5) * 0.95
        rr2 = sp_["radii"]; rad_ = (rr2[0] * rng.uniform(0.8, 1.1), rr2[1] * rng.uniform(0.8, 1.1), rr2[2] * rng.uniform(0.85, 1.1))
        g.add_ellipsoid((px_, py_, 0.045), rad_, rot=Rot(rz=rng.uniform(0, 180)), segs=8, rings=3, slot=SLOT_CORRUPT)
    objs["OVERLAY_Sludge_Pool"] = make_object("OVERLAY_Sludge_Pool", g, col, mats=mats, recalc=True, seed=SEED + 302)

    # ---- OVERLAY_Sludge_Wheel: 水轮下部 1/3 陷泥 + 拖尾
    sw = ov["sludge_wheel"]; g = Geo()
    for (dxb, ang_deg, rad_i, radii_) in sw["blobs"]:
        a = math.radians(ang_deg); ang_from_bottom = math.radians(ang_deg)
        by = rad_i * math.sin(a); bz = Wc[2] - rad_i * math.cos(a)
        g.add_ellipsoid((Wc[0] + dxb, by, bz), radii_, rot=Rot(rx=-ang_deg * 0.6, rz=dxb * 25.0), segs=8, rings=3, slot=SLOT_CORRUPT)
    for (cen, radii_) in sw["tails"]:
        g.add_ellipsoid(cen, radii_, rot=Rot(rz=18.0), segs=8, rings=3, slot=SLOT_CORRUPT)
    objs["OVERLAY_Sludge_Wheel"] = make_object("OVERLAY_Sludge_Wheel", g, col, mats=mats, recalc=True, seed=SEED + 303)

    # ---- OVERLAY_Roots_Door: 根须封住正门
    vd = ov["roots_door"]; g = Geo()
    for k, sp2 in enumerate(vd["specs"]):
        n_ = vd["pts"]; t = np.linspace(0.0, 1.0, n_)
        x = sp2["x0"] + (sp2["x1"] - sp2["x0"]) * t
        z = sp2["z0"] + (sp2["z1"] - sp2["z0"]) * t + sp2["wob"] * np.sin(2 * math.pi * sp2["f"] * t + sp2["ph"]) * np.sin(math.pi * t)
        rr = vd["tube_base"] * sp2["rk"] * (0.55 + 0.65 * np.sin(math.pi * t) ** 0.7)
        end_in = np.maximum(1.0 - S(t, 0.0, vd["end_frac"]), 1.0 - S(1.0 - t, 0.0, vd["end_frac"]))
        y = vd["y_front"] + 0.04 * np.sin(2 * math.pi * 1.4 * t + k) + vd["embed"] * end_in
        pts = [(x[i], y[i], z[i]) for i in range(n_)]
        g.add_tube(pts, rr, sides=vd["sides"], slot=SLOT_CORRUPT, twist=0.5 + 0.12 * k)
    objs["OVERLAY_Watermill_Roots_Door"] = make_object("OVERLAY_Watermill_Roots_Door", g, col, mats=mats, recalc=True, seed=SEED + 304)

    # ---- OVERLAY_DarkWater_Plane: 略低于渠/池口的黑水面 + 气泡小球
    dw = ov["dark_water"]; g = Geo()
    g.add_box((pcx, pcy, dw["pool_z"]), (Wp + 0.02, Dp + 0.02, 0.02), slot=SLOT_CORRUPT)        # 池内黑水面
    Lw = (fl["x_high"] - fl["x_low"]) / math.cos(math.radians(slope)) - 0.08
    xm = 0.5 * (fl["x_high"] + fl["x_low"]); zfmm = zf(xm) + dw["flume_above"]
    g.add_box((xm, 0.0, zfmm), (Lw, fl["inner_w"] - 0.10, 0.02), rot=Rot(ry=-slope), slot=SLOT_CORRUPT)  # 渠内黑水面
    for (bx, by, bz, br_) in dw["bubbles"]:
        g.add_sphere(bx, by, bz, br_, segs=6, rings=2, slot=SLOT_CORRUPT)
    for (bx, bzoff, br_) in ((9.15, 0.445, 0.060), (10.55, 0.445, 0.055)):                       # 渠内 2 个小气泡
        g.add_sphere(bx, 0.12 if bx < 10 else -0.10, zf(bx) + bzoff, br_, segs=6, rings=2, slot=SLOT_CORRUPT)
    objs["OVERLAY_DarkWater_Plane"] = make_object("OVERLAY_DarkWater_Plane", g, col, mats=mats, recalc=True, seed=SEED + 305)
    return objs

def paint_overlay(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    cdk = COL["corrupt"]; cbr = COL["corrupt_bright"]; clt = COL["corrupt_light"]
    sdk = COL["sludge_dark"]; smd = COL["sludge"]; slt = COL["sludge_light"]
    wdk = COL["water_dark"]; wlt = COL["water_light"]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]
        fh = facet_rng(A["npoly"], SEED + 77 + (len(name) * 13), 1.0)[A["lf"]]
        z = wco[:, 2]; zr = z - zg; sd = SEED + sum(ord(ch) for ch in name)
        if "Roots" in name:
            n1 = vnoise(wco, 0.9, sd); n2 = vnoise(wco, 2.6, sd + 1)
            s = 0.80 + 0.18 * n1 + 0.10 * n2 + 0.10 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1)
            s += 0.10 * S(zr, 0.4, 3.0)
            br = np.clip((s - 0.90) / 0.42, 0.0, 1.0)
            blush = np.clip(0.5 + 0.5 * vnoise(wco, 1.8, sd + 5) - 0.30, 0.0, 1.0) * 0.50
            tcol = np.clip(br * 0.40 + blush * br, 0.0, 1.0)
            base = mixc(cdk, cbr, tcol)
            rgb = base * (0.70 + 0.26 * s)[:, None]
            hi = np.clip((tcol - 0.40) / 0.40, 0, 1)[:, None] * 0.30
            rgb = rgb * (1 - hi) + (cbr * 1.35)[None, :] * hi
            set_colors(ob, np.clip(rgb, 0.0, 1.2))
        elif "DarkWater" in name:
            n1 = 0.5 + 0.5 * vnoise(wco, 2.4, sd); n2 = 0.5 + 0.5 * vnoise(wco, 0.9, sd + 1)
            # 小气泡 (球面顶点法线向外, z 略高于平面) 画亮一点: 以面朝上且面积小? 用噪声+法线
            upf = np.clip(nrm[:, 2], 0, 1)
            base = mixc(wdk, wlt, 0.10 + 0.35 * n1 * upf + 0.12 * n2)
            s = 0.86 + 0.16 * fh + 0.10 * n2 + 0.10 * upf
            rgb = base * s[:, None]
            set_colors(ob, np.clip(rgb, 0.0, 1.2))
        else:  # Sludge
            n1 = vnoise(wco, 1.1, sd); n2 = vnoise(wco, 3.0, sd + 1)
            s = 0.84 + 0.16 * n1 + 0.08 * n2 + 0.09 * fh + 0.24 * np.clip(nrm[:, 2], -1, 1)
            base = mixc(sdk, smd, np.clip((s - 0.55) / 0.55, 0, 1))
            hi = np.clip((s - 0.96) / 0.30, 0, 1)[:, None] * 0.55
            rgb = base * (0.82 + 0.26 * s)[:, None]
            rgb = rgb * (1 - hi) + slt[None, :] * 1.05 * hi
            set_colors(ob, np.clip(rgb, 0.0, 1.2))
    return True

def build_anchors(cols, mats):
    c = CFG; col = cols["Watermill_Anchors"]; pl = c["place"]; fl = c["flume"]; slope = fl["slope_deg"]
    def zf(x): return fl["z_high"] - (fl["x_high"] - x) * math.tan(math.radians(slope))
    po = c["pool"]
    defs = [
        ("ANCHOR_Watermill_seal", c["seal"]["center"], None),                                         # 朝 -Y
        ("ANCHOR_wheel_axis", c["wheel"]["center"], None),
        ("ANCHOR_water_in", (0.5 * (c["intake"]["x0"] + c["intake"]["x1"]), 0.0, 6.90), None),
        ("ANCHOR_water_flume_end", (fl["x_low"], 0.0, zf(fl["x_low"]) + 0.20), None),
        ("ANCHOR_water_pool", (0.5 * (po["x0"] + po["x1"]), 0.5 * (po["y0"] + po["y1"]), 0.10), None),
        ("ANCHOR_Watermill_door_enter", (0.0, -3.56 - 1.50, 0.0), None),                             # 门面前 1.5m 地面
    ]
    objs = {}
    for name, loc_l, mode in defs:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors"]["size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        objs[name] = ob
    return objs

def build_collision(cols):
    """碰撞代理: COL_Watermill_House (整栋盒) / COL_Pool (4 薄壁盒) / COL_Wheel (扁盒), 线框不渲染"""
    c = CFG; col = cols["Watermill_Collision"]; objs = {}; grey = COL["stone_shade"]
    def finish(ob):
        me = ob.data; make_uv(me)
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = grey
        attr.data.foreach_set("color", rgba.ravel())
        ob.display_type = 'WIRE'; ob.hide_render = True
        return ob
    hx0, hy0, hz0, hw_, hd_, hh = c["collision"]["house"]; g = Geo()
    g.add_box((hx0 + hw_ / 2, hy0 + hd_ / 2, hz0 + hh / 2), (hw_, hd_, hh))
    objs["COL_Watermill_House"] = finish(make_object("COL_Watermill_House", g, col, mats=None, recalc=True))
    po = c["pool"]; pb_, pt_ = po["bottom_z"], po["top_z"]; pw_ = po["wall_t"]; Hp = pt_ - pb_; zc_ = (pb_ + pt_) / 2
    g = Geo()
    g.add_box((po["x0"] + pw_ / 2, 0.5 * (po["y0"] + po["y1"]), zc_), (pw_, po["y1"] - po["y0"], Hp))
    g.add_box((po["x1"] - pw_ / 2, 0.5 * (po["y0"] + po["y1"]), zc_), (pw_, po["y1"] - po["y0"], Hp))
    g.add_box((0.5 * (po["x0"] + po["x1"]), po["y0"] + pw_ / 2, zc_), (po["x1"] - po["x0"] - 2 * pw_, pw_, Hp))
    g.add_box((0.5 * (po["x0"] + po["x1"]), po["y1"] - pw_ / 2, zc_), (po["x1"] - po["x0"] - 2 * pw_, pw_, Hp))
    objs["COL_Pool"] = finish(make_object("COL_Pool", g, col, mats=None, recalc=True))
    wh = c["wheel"]; g = Geo()
    g.add_box(wh["center"], (wh["width"] + 0.16, wh["radius"] * 2 + 0.08, wh["radius"] * 2 + 0.08))
    objs["COL_Wheel"] = finish(make_object("COL_Wheel", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs

# ----------------------------------------------------------------------------- PART tests
def part_test(objs):
    print("\n=== PART 测试 (PART_Wheel 绕 X 轴转 30°; PART_Sluice 沿 +Z 提起 0.8m) ===")
    ok_all = True
    ob = objs["PART_Wheel"]; bpy.context.view_layer.update()
    P0 = [ob.matrix_world @ v.co for v in ob.data.vertices]; o0 = ob.location.copy()
    ob.rotation_euler = (math.radians(30.0), 0.0, 0.0)
    bpy.context.view_layer.update()
    P30 = [ob.matrix_world @ v.co for v in ob.data.vertices]
    moved = max((a - b).length for a, b in zip(P0, P30))
    t = ob.matrix_world.translation; drift_axis = max(abs(t.y - o0.y), abs(t.z - o0.z))
    ob.rotation_euler = (0.0, 0.0, 0.0); bpy.context.view_layer.update()
    P2 = [ob.matrix_world @ v.co for v in ob.data.vertices]
    drift = max((a - b).length for a, b in zip(P0, P2))
    ok = moved > 0.1 and drift_axis < 1e-5 and drift < 1e-5; ok_all &= ok
    print("  %-12s 轴=X 原点=(%.2f,%.2f,%.2f)  30°时最大顶点位移=%.3f m  轴心漂移=%.2e m  转回后漂移=%.2e m  %s" %
          ("PART_Wheel", o0.x, o0.y, o0.z, moved, drift_axis, drift, "PASS" if ok else "FAIL"))
    ob = objs["PART_Sluice"]; bpy.context.view_layer.update()
    P0 = [ob.matrix_world @ v.co for v in ob.data.vertices]; o0 = ob.location.copy()
    ob.location.z += 0.8; bpy.context.view_layer.update()
    P1 = [ob.matrix_world @ v.co for v in ob.data.vertices]
    movedz = max(abs((a - b).z) for a, b in zip(P0, P1)); drift_xy = max(max(abs((a - b).x), abs((a - b).y)) for a, b in zip(P0, P1))
    ob.location = o0; bpy.context.view_layer.update()
    P2 = [ob.matrix_world @ v.co for v in ob.data.vertices]
    drift = max((a - b).length for a, b in zip(P0, P2))
    ok = movedz > 0.79 and drift_xy < 1e-5 and drift < 1e-5; ok_all &= ok
    print("  %-12s 轴=+Z 原点=(%.2f,%.2f,%.2f)  提起 0.8m 位移=%.3f m  横向漂移=%.2e m  复位漂移=%.2e m  %s" %
          ("PART_Sluice", o0.x, o0.y, o0.z, movedz, drift_xy, drift, "PASS" if ok else "FAIL"))
    return ok_all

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
def report(objs, ov_objs, anchors, col_objs, files, part_ok):
    c = CFG; col = bpy.data.collections[c["asset"]]; pl = c["place"]
    print("\n=== 对象列表 (集合 %s, 第 4 轮) ===" % c["asset"])
    total_tris = 0; rows = []; mats_used = set()
    for ob in col.objects:
        mn, mx = bbox_world(ob); sz = mx - mn
        tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        rows.append((ob.name, mn, mx, sz, tr))
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-24s tris=%4d  z:[%6.2f,%6.2f]  mats=%-14s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(m.replace("M_", "") for m in obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    props = [r for r in rows if r[0].startswith("PROP_")]
    body_static = [r for r in rows if not r[0].startswith("PROP_")]
    bmn = Vector((min(r[1].x for r in body_static), min(r[1].y for r in body_static), min(r[1].z for r in body_static)))
    bmx = Vector((max(r[2].x for r in body_static), max(r[2].y for r in body_static), max(r[2].z for r in body_static)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 建筑(不含道具)包围盒 X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], bmn.x, bmx.x, bmn.y, bmx.y, bmn.z, bmx.z, bmx.x - bmn.x, bmx.y - bmn.y, bmx.z - bmn.z))
    print("本体+道具三角面: %d / 8000 (余量 %d) | 网格对象 %d (含 PROP_ %d, 最大 PROP %d / 150) | PART 测试: %s" %
          (total_tris, 8000 - total_tris, len(rows), len(props), max(r[4] for r in props), "PASS" if part_ok else "FAIL"))
    ov_tris = 0
    print("\n=== 污染覆盖层 (集合 %s_Overlay_Corrupt, 独立对象, M_Corrupt) ===" % c["asset"])
    for ob in bpy.data.collections[c["asset"] + "_Overlay_Corrupt"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); ov_tris += tr
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-24s tris=%4d  z:[%6.2f,%6.2f]  mats=%s  Col=%s  UV=%d  (独立对象=%s)" %
              (ob.name, tr, mn.z, mx.z, ",".join(obm), "Y" if ob.data.color_attributes.get("Col") is not None else "N",
               len(ob.data.uv_layers), ob.users_collection[0].name == c["asset"] + "_Overlay_Corrupt"))
    print("覆盖层三角面: %d / 2500 (余量 %d) | 覆盖层对象 %d 个 (预算 5 个独立对象)" % (ov_tris, 2500 - ov_tris, len(ov_objs)))
    print("本资产材质 %d 个: %s | 对象: 本体 %d + 覆盖层 %d + 锚点 %d + 碰撞 %d" %
          (len(mats_used), sorted(mats_used), len(rows), len(ov_objs), len(anchors), len(col_objs)))
    print("\n=== 锚点 (集合 %s_Anchors, Empty/Plain Axes, size %.1f) ===" % (c["asset"], c["anchors"]["size"]))
    for ob in bpy.data.collections[c["asset"] + "_Anchors"].objects:
        rot = [round(math.degrees(a), 1) for a in ob.rotation_euler]
        print("  %-28s type=%s display=%s size=%.1f loc=(%.2f, %.2f, %.2f) rot_deg=%s  (相对建筑地面中心: %.2f, %.2f, %.2f)" %
              (ob.name, ob.type, ob.empty_display_type, ob.empty_display_size, *ob.location, rot,
               ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2]))
    col_tris = 0
    print("\n=== 碰撞代理 (集合 %s_Collision, 线框, 不渲染) ===" % c["asset"])
    for ob in bpy.data.collections[c["asset"] + "_Collision"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); col_tris += tr
        print("  %-20s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]  mats=%d Col=%s" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z,
               len(ob.data.materials), "Y" if ob.data.color_attributes.get("Col") is not None else "N"))
    print("碰撞代理(不计面数): %d 三角面, %d 个对象" % (col_tris, len(col_objs)))
    print("\n=== 材质检查 ===")
    for mname in ("M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt"):
        m = bpy.data.materials.get(mname)
        if not m: print("  %s MISSING" % mname); continue
        b = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        vc = next((n for n in m.node_tree.nodes if n.type == 'VERTEX_COLOR'), None)
        linked = vc is not None and any(l.from_node == vc and l.to_node == b and l.to_socket.name == "Base Color" for l in m.node_tree.links)
        em = b.inputs["Emission Strength"].default_value if "Emission Strength" in b.inputs else None
        emc = tuple(round(v, 3) for v in b.inputs["Emission Color"].default_value[:3]) if "Emission Color" in b.inputs else None
        print("  %-9s BaseColor<-Col:%s roughness=%.2f metallic=%.2f emission_strength=%s emission_color=%s" %
              (mname, "Y" if linked else "N", b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value, em, emc))
    print("\n=== 顶点色 (Col) 概览 ===")
    for ob in list(col.objects) + list(bpy.data.collections[c["asset"] + "_Overlay_Corrupt"].objects):
        a = ob.data.color_attributes.get("Col")
        if not a: continue
        arr = np.empty(len(a.data) * 4, np.float32); a.data.foreach_get("color", arr); arr = arr.reshape(-1, 4)[:, :3]
        print("  %-24s mean=(%.2f,%.2f,%.2f)  min=%.2f max=%.2f" % (ob.name, *arr.mean(axis=0), arr.min(), arr.max()))
    # 规格对比
    O = objs; zb = pl[2]
    def bb(n):
        mn, mx = bbox_world(O[n]); return mx - mn, mn, mx
    wh = c["wheel"]; fl = c["flume"]; po = c["pool"]; hs = c["house"]; sl = c["sluice"]
    def zf(x): return fl["z_high"] - (fl["x_high"] - x) * math.tan(math.radians(fl["slope_deg"]))
    wco = np.empty(len(O["PART_Wheel"].data.vertices) * 3, np.float32); O["PART_Wheel"].data.vertices.foreach_get("co", wco); wco = wco.reshape(-1, 3)
    rho_w = np.hypot(wco[:, 1], wco[:, 2]); wheel_d = 2 * float(rho_w.max())
    wheel_w = float(wco[rho_w > 1.5, 0].max() - wco[rho_w > 1.5, 0].min())      # 轮体宽 (不含轴)
    fl_mn, fl_mx = bbox_world(O["Watermill_Flume"]); fl_len = float(np.hypot(fl_mx.x - fl_mn.x, 0.0))
    # 水槽坡度: 用 Flume 顶面(侧墙顶)两端高差 / 水平长
    spec = [
        ("屋身长(X)", 10.0, bb("Watermill_StoneWall")[0].x), ("屋身宽(Y)", 7.0, bb("Watermill_StoneWall")[0].y),
        ("一层石墙高", 2.6, bb("Watermill_StoneWall")[0].z), ("二层半木高", 2.6, bb("Watermill_UpperWall")[0].z),
        ("檐高(二层顶)", 5.2, bb("Watermill_UpperWall")[2].z - zb),
        ("屋脊高", 8.0, bb("Watermill_Gables")[2].z - zb), ("屋顶最高点(含脊瓦/烟囱顶)", None, bb("Watermill_Chimney")[2].z - zb),
        ("烟囱高出屋脊", 1.2, bb("Watermill_Chimney")[2].z - bb("Watermill_Gables")[2].z),
        ("烟囱顶高", 9.2, bb("Watermill_Chimney")[2].z - zb),
        ("正门宽", 1.6, bb("Watermill_Door")[0].x), ("正门高", 2.3, bb("Watermill_Door")[0].z),
        ("小阳台宽", 1.7, bb("Watermill_Balcony")[0].x),
        ("封印直径", 1.2, bb("SEAL_Water")[0].x), ("封印厚", 0.05, bb("SEAL_Water")[0].y),
        ("水轮直径", 6.0, wheel_d), ("水轮宽", 2.0, wheel_w),
        ("水轮轴心高", 3.4, bb("PART_Wheel")[2].z - zb - wheel_d / 2),
        ("水轮中心距屋身+X墙外", 0.6 + 1.0, wh["center"][0] - hs["w"] / 2),
        ("水槽宽(内)", 1.0, fl["inner_w"]), ("水槽深(内)", 0.6, fl["depth"]),
        ("水槽进口高(渠首相对地面)", 6.5, zf(fl["x_high"])),
        ("水槽坡度(°)", 3.0, fl["slope_deg"]),
        ("回水池长(Y)", 6.0, bb("Watermill_Pool")[0].y), ("回水池宽(X)", 3.0, bb("Watermill_Pool")[0].x),
        ("回水池深(池底)", -0.8, bb("Watermill_Pool")[1].z - zb - 0.0 + 0.15),   # 底板上表面 = bbox 底 +0.15
        ("池壁顶(池壁高)", 0.2, bb("Watermill_Pool")[2].z - zb),
        ("闸板宽", 1.2, sl["width"]), ("闸板高", 1.5, sl["height"]),
    ]
    print("\n=== 与规格对比 ===")
    for label, tgt, val in spec:
        if tgt is None:
            print("  %-26s (参考) 实测 %8.3f" % (label, val)); continue
        dev = val - tgt; pct = dev / abs(tgt) * 100.0 if abs(tgt) > 1e-9 else 0.0
        print("  %-26s 规格 %7.3f  实测 %8.3f  偏差 %+7.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= 5.0 + 1e-6 else "CHECK"))
    print("\nPART 原点: PART_Wheel=(%.2f,%.2f,%.2f) 相对=(%.2f,%.2f,%.2f) 轴=X | PART_Sluice=(%.2f,%.2f,%.2f) 相对=(%.2f,%.2f,%.2f) 轴=+Z 提起" %
          (*O["PART_Wheel"].location, O["PART_Wheel"].location.x - pl[0], O["PART_Wheel"].location.y - pl[1], O["PART_Wheel"].location.z - pl[2],
           *O["PART_Sluice"].location, O["PART_Sluice"].location.x - pl[0], O["PART_Sluice"].location.y - pl[1], O["PART_Sluice"].location.z - pl[2]))
    print("SEAL_Water 原点: (%.2f, %.2f, %.2f) 相对=(%.2f, %.2f, %.2f)" % (*O["SEAL_Water"].location, O["SEAL_Water"].location.x - pl[0], O["SEAL_Water"].location.y - pl[1], O["SEAL_Water"].location.z - pl[2]))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))

def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    clean(); cols = get_collections(); mats = get_materials()
    objs = build(cols, mats)
    bpy.context.view_layer.update()
    paint_all(objs)
    ov_objs = build_overlay(cols, mats); paint_overlay(ov_objs)
    anchors = build_anchors(cols, mats)
    col_objs = build_collision(cols)
    bpy.context.view_layer.update()
    part_ok = part_test(objs)
    cam = setup_preview_rig(); pl = c["place"]
    def rel(p): return (p[0] + pl[0], p[1] + pl[1], p[2] + pl[2])
    col_ov = cols["Watermill_Overlay_Corrupt"]
    files = []
    std_views = [
        ("front", rel((2.4, -34.0, 8.6)), rel((2.6, 0.0, 4.6)), 40, (1024, 1024), None),
        ("side", rel((33.0, 0.4, 8.6)), rel((2.2, 0.2, 4.4)), 40, (1024, 1024), None),
        ("three_quarter", rel((21.0, -25.0, 13.6)), rel((3.0, 0.0, 4.2)), 38, (1024, 1024), None),
        ("top", rel((3.0, 0.0, 40.0)), rel((3.0, 0.0, 0.0)), 42, (1024, 1024), (0.0, 0.0, 0.0)),
    ]
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    for vname, loc, tgt, lens, res in [
        ("r4_detail_corrupt_door", rel((2.2, -11.0, 2.9)), rel((0.4, -3.5, 1.7)), 42, (1024, 1024)),
        ("r4_detail_corrupt_wheel", rel((15.0, -9.5, 5.6)), rel((6.2, -0.2, 2.7)), 40, (1024, 1024)),
        ("r4_detail_corrupt_flume", rel((12.0, -11.5, 11.0)), rel((9.0, 0.0, 6.4)), 38, (1024, 1024)),
        ("r4_detail_corrupt_pool", rel((15.0, -8.5, 4.8)), rel((6.8, 0.0, 0.6)), 36, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    # 远景剪影 (污染状态)
    fv = c["far_view"]
    lp.flat_world(bpy.context.scene, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 8.0)), rel((3.0, 0.0, 4.5)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(bpy.context.scene)
    # 放置验证图 (显示地形, 污染状态)
    files.append(lp.placed_terrain_shot(bpy.context.scene, cam, c["asset"], rel((8.0, -40.0, 17.0)), rel((3.0, -1.0, 4.0)), 45, os.path.join(PREVIEW_DIR, "%s_r4_placed_on_terrain.png" % c["asset"])))
    for ob in col_objs.values(): ob.hide_render = True; ob.display_type = 'WIRE'
    bpy.context.view_layer.update()
    report(objs, ov_objs, anchors, col_objs, files, part_ok)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))

if __name__ == "__main__":
    main()

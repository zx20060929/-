# -*- coding: utf-8 -*-
# 《三塔之村》烽火塔 (BeaconTower) —— 第 3 轮: 材质、顶点色与封印
# 第 2 轮几何 + 正式材质 (M_Stone/M_Wood/M_Roof/M_Accent/M_Seal, 基础色取自顶点色 Col, 粗糙度 0.9, 金属度 0)
# + 手绘风化顶点色 (竖向深浅条带/倒角边略亮/缝隙底部偏暗/近地青苔/屋顶条带/冷暖偏移)
# + SEAL_Fire 火焰几何纹章 (圆盘+火焰轮廓, 总厚 0.05) + 远景剪影图 (80m, 512px 宽)
# 放置: CFG["place"] = (20, 115, 60) (terrain_meta.json -> beacon 平台), 正门朝 -Y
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

def hex2lin(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)

PALETTE_HEX = dict(
    stone="#D9D2BE", stone_shade="#A9A290", stone_light="#EFE9D6", moss="#6FA36F", roof="#B8683C", roof_dark="#8E4C2A",
    roof_light="#D3814E", wood="#8C6A47", wood_dark="#5E4630", wood_cut="#C9A06B", metal="#6B6F73", metal_light="#959A9E",
    metal_dark="#44474B", soot="#3B3739", seal_fire="#D9742B", seal_core="#F0A83C", seal_dark="#A9531F", flag="#B8683C",
    flag_light="#D98450", flag_dark="#8F4B2B", charcoal="#3E3634", charcoal_hi="#5A504C", slit_dark="#38333F",
    canvas="#EFE6D0", corrupt="#3A2A4F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB", seal_wind="#2E9C8B", seal_water="#3B7FC4",
)
COL = {k: np.array(hex2lin(v), dtype=np.float32) for k, v in PALETTE_HEX.items()}

# ----------------------------------------------------------------------------- CONFIG
CFG = dict(
    asset="BeaconTower", round=4, seed=SEED,
    place=(20.0, 115.0, 60.0),                 # 场景放置位置 (地形 beacon 平台), 正门朝 -Y
    collections=["BeaconTower", "BeaconTower_Overlay_Corrupt", "BeaconTower_Collision", "BeaconTower_Anchors"],
    materials=dict(roughness=0.9, metallic=0.0, seal_emission_strength=0.0),
    base=dict(radius=8.0, height=0.8, segs=24, bevel=0.05, jitter=0.014),
    steps=dict(count=2, width_upper=2.2, width_lower=2.8, tread=0.8, top_upper=0.55, top_lower=0.30, embed=1.2, bevel=0.04, jitter=0.015),
    low_wall=dict(radius=7.55, thickness=0.35, height=1.0, gap_angles_deg=[262.0, 20.0, 140.0], gap_half_deg=15.0,
                  blocks_per_arc=5, block_gap_deg=2.4, block_h_range=(0.55, 1.0), end_block_drop=0.22, bevel=0.045, jitter=0.025),
    body=dict(r_bottom=3.0, r_top=2.2, z0=0.8, height=16.0, segs=16, bevel=0.05, jitter=0.045),
    band=dict(z_frac=1.0 / 3.0, height=0.4, protrude=0.25, segs=16, bevel=0.045, jitter=0.006),
    platform=dict(radius=3.4, thickness=0.8, segs=16, bevel=0.05, jitter=0.012),
    corbels=dict(count=10, width_tang=0.55, depth_rad=0.85, height=0.5, r_inner=2.15, bevel=0.04, jitter=0.014),
    merlons=dict(count=12, width_tang=0.8, thickness_rad=0.35, height=1.1, bevel=0.04, jitter=0.016),
    door=dict(width=1.4, height=2.2, thickness=0.20, arch_segs=14, recess=0.04, bevel=0.03, jitter=0.01),
    door_frame=dict(ring_outer=0.99, ring_inner=0.70, depth=0.23, protrude=0.13, voussoirs=5, jamb_bottom=0.80, bevel=0.035, jitter=0.012),
    door_iron=dict(straps_z=[1.38, 2.06], strap_h=0.13, strap_t=0.035, strap_w=1.42, vstrap_z=(0.98, 2.22), vstrap_w=0.11, bevel=0.0),
    slits=dict(width=0.25, height=1.2, depth=0.16, cut_out=0.14, placements=[(40.0, 4.8), (138.0, 8.3), (222.0, 11.3), (320.0, 13.7)]),
    shed=dict(size_x=3.0, size_y=2.5, height=2.2, x_inner=2.80, eave_drop=0.45, post=0.16, wall_t=0.10, wall_h=1.62,
              plank_t=0.085, planks=5, plank_gap=0.025, beam=0.12, log_r=0.12, log_len=1.35, bevel=0.03, jitter=0.010),
    flagpole=dict(height=2.5, radius=0.06, segs=8, knob_r=0.10, knob_h=0.16, jitter=0.004),
    flag=dict(width=1.6, height=1.0, segments=3, yaw_deg=[-12.0, 16.0, -18.0], z_top_clear=0.10, wave_amp=0.06),
    # 封印: 圆盘 r=0.6 + 火焰轮廓浮雕; 总厚 = disc_t + relief_t = 0.05
    # 总厚 0.050 = disc_t 0.020 + 最大浮雕 0.030 (主焰 0.026 / 侧舌 0.023 / 焰芯 0.030, 错层避免共面)
    seal=dict(radius=0.6, disc_t=0.020, relief_main=0.026, relief_tongue=0.023, relief_core=0.030, z_center=4.0, segs=20,
              flame_main=[(-0.245, -0.35), (0.245, -0.35), (0.305, -0.08), (0.0, 0.48), (-0.305, -0.08)],
              flame_left=[(-0.30, -0.36), (-0.53, 0.02), (-0.15, -0.03)],
              flame_right=[(0.30, -0.36), (0.15, -0.04), (0.53, 0.06)],
              flame_core=[(-0.105, -0.27), (0.105, -0.27), (0.125, -0.09), (0.0, 0.19), (-0.125, -0.09)]),
    brazier=dict(diameter=1.6, height=1.4, legs=3, leg_r_top=0.075, leg_r_bottom=0.055, leg_h=0.64, leg_ring_r=0.40, segs=14,
                 profile=[(0.0, 0.60), (0.34, 0.60), (0.52, 0.70), (0.72, 1.02), (0.80, 1.28), (0.80, 1.40),
                          (0.72, 1.40), (0.66, 1.30), (0.56, 1.05), (0.34, 0.88), (0.0, 0.86)]),
    fuel=dict(log_r=0.085, log_len=0.85, lump=0.22, jitter=0.012),
    far_view=dict(distance=80.0, width=512, height=512, lens=35, sky="#BFD3EA"),
    # 石砌分层 (第 4 轮材质加强): 塔身 8 层(每层 2m), 基座/平台 侧壁 2 层 + 顶面同心石块
    masonry=dict(
        tower=dict(course_h=2.0, courses=8),
        base=dict(r=8.0, side_z=[0.0, 0.4, 0.8], side_mid_z=[0.2, 0.6], top_rb=[6.6, 5.2, 3.8], top_rm=[7.3, 5.9, 4.5], segs=24),
        platform=dict(r=3.4, side_z=[16.8, 17.2, 17.6], side_mid_z=[17.0, 17.4], top_rb=[2.55, 1.70, 0.90], top_rm=[2.975, 2.125, 1.30], segs=16),
    ),
    # ---------------- 第 4 轮: 污染覆盖层 (M_Corrupt), 锚点, 碰撞代理
    overlay=dict(
        vines_tower=dict(count=6, pts=13, sides=5, tube_base=0.145, off_base=0.035, sides_embed=0.38,
                         specs=[  # (起始角度°, 绕塔圈数(+逆时针), 顶端高度, 粗细系数)
                             dict(th0=236.0, turns=0.26, z1=15.4, rk=1.00),     # 在封印上方(z≈6.5)越过门中线
                             dict(th0=304.0, turns=-0.24, z1=14.6, rk=0.95),
                             dict(th0=56.0, turns=0.36, z1=12.6, rk=0.90),
                             dict(th0=132.0, turns=-0.28, z1=13.9, rk=0.85),
                             dict(th0=192.0, turns=0.30, z1=10.8, rk=0.82),
                             dict(th0=348.0, turns=-0.14, z1=8.3, rk=0.72),
                         ]),
        vines_door=dict(count=4, pts=9, sides=5, y_front=-3.14, embed=0.20, tube_base=0.085,
                        specs=[dict(x0=-1.00, x1=0.92, z0=0.92, z1=2.72, wob=0.18, f=1.15, ph=0.0, rk=1.00),
                               dict(x0=0.95, x1=-0.72, z0=1.00, z1=2.58, wob=0.16, f=1.05, ph=1.2, rk=0.92),
                               dict(x0=-0.86, x1=0.88, z0=2.42, z1=2.62, wob=0.24, f=0.9, ph=2.1, rk=0.84),
                               dict(x0=-0.62, x1=0.55, z0=0.88, z1=1.72, wob=0.14, f=1.3, ph=0.6, rk=0.78)]),
        crystals=dict(sides=5, count=6, z_base=0.50, height_range=(0.30, 0.58), radius_range=(0.060, 0.105),
                      specs=[(0.10, 0.06, 0.66, 0.090, 6.0), (-0.20, 0.12, 0.55, 0.080, -15.0), (-0.05, -0.22, 0.46, 0.072, 14.0),
                             (0.27, -0.16, 0.40, 0.066, -21.0), (-0.30, -0.12, 0.38, 0.062, 23.0), (0.04, 0.28, 0.58, 0.082, -5.0)]),
        thorns=dict(ring_r=5.5, z_ground=0.8, cluster_angles=[34, 56, 78, 100, 122, 144, 166, 188, 210, 232, 254, 276, 298, 322],
                    h_range=(0.62, 1.0), spikes_per=3, spike_r=0.075, roots=3, root_pts=6, root_sides=4),
    ),
    anchors=dict(order=["ANCHOR_seal", "ANCHOR_flame", "ANCHOR_door_enter", "ANCHOR_top_cam"], size=0.5),
    collision=dict(tower_segs=8, base_segs=12),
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
    def shift(self, dx=0.0, dy=0.0, dz=0.0):
        self.v = [(x + dx, y + dy, z + dz) for (x, y, z) in self.v]
    def add_box(self, center, size, rot=None, slot=0):
        sx, sy, sz = size[0] / 2, size[1] / 2, size[2] / 2
        pts = [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz), (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz)]
        if rot is not None: pts = [tuple(rot @ Vector(p)) for p in pts]
        pts = [(p[0] + center[0], p[1] + center[1], p[2] + center[2]) for p in pts]
        faces = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        self.add(pts, faces, slot)
    def add_frustum(self, cx, cy, z0, z1, r0, r1, segs, cap0=True, cap1=True, phase=0.0, slot=0):
        ang = [phase + 2 * math.pi * i / segs for i in range(segs)]
        verts = [(cx + r0 * math.cos(a), cy + r0 * math.sin(a), z0) for a in ang] + \
                [(cx + r1 * math.cos(a), cy + r1 * math.sin(a), z1) for a in ang]
        faces = []
        for i in range(segs):
            j = (i + 1) % segs; faces.append((i, j, segs + j, segs + i))
        if cap0:
            c0 = len(verts); verts.append((cx, cy, z0))
            for i in range(segs):
                j = (i + 1) % segs; faces.append((c0, j, i))
        if cap1:
            c1 = len(verts); verts.append((cx, cy, z1))
            for i in range(segs):
                j = (i + 1) % segs; faces.append((c1, segs + i, segs + j))
        self.add(verts, faces, slot)
    def add_cyl_between(self, p0, p1, r, segs=8, cap0=True, cap1=True, r1=None, slot=0):
        p0 = Vector(p0); p1 = Vector(p1); axis = p1 - p0
        if axis.length < 1e-9: return
        r1 = r if r1 is None else r1
        t = axis.normalized(); ref = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
        u = t.cross(ref).normalized(); w = t.cross(u).normalized(); verts = []
        for p, rr in ((p0, r), (p1, r1)):
            for i in range(segs):
                a = 2 * math.pi * i / segs; verts.append(tuple(p + u * (rr * math.cos(a)) + w * (rr * math.sin(a))))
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
    def add_wedge_block(self, cx, cy, r_mid, thick, z0, z1, a0, a1, slot=0):
        ri, ro = r_mid - thick / 2, r_mid + thick / 2
        c0, s0 = math.cos(a0), math.sin(a0); c1, s1 = math.cos(a1), math.sin(a1)
        verts = [(cx + ri * c0, cy + ri * s0, z0), (cx + ro * c0, cy + ro * s0, z0), (cx + ro * c0, cy + ro * s0, z1), (cx + ri * c0, cy + ri * s0, z1),
                 (cx + ri * c1, cy + ri * s1, z0), (cx + ro * c1, cy + ro * s1, z0), (cx + ro * c1, cy + ro * s1, z1), (cx + ri * c1, cy + ri * s1, z1)]
        faces = [(1, 5, 6, 2), (0, 3, 7, 4), (3, 2, 6, 7), (0, 4, 5, 1), (0, 1, 2, 3), (4, 7, 6, 5)]
        self.add(verts, faces, slot)
    def add_lathe(self, profile, segs, cx=0.0, cy=0.0, slot=0):
        rings = []
        for (r, z) in profile:
            if r < 1e-9:
                rings.append([len(self.v)]); self.v.append((cx, cy, z))
            else:
                ids = []
                for i in range(segs):
                    a = 2 * math.pi * i / segs; ids.append(len(self.v)); self.v.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
                rings.append(ids)
        faces = []
        for k in range(len(rings) - 1):
            A, B = rings[k], rings[k + 1]
            for i in range(segs):
                j = (i + 1) % segs
                if len(A) == 1 and len(B) == 1: continue
                if len(A) == 1: faces.append((A[0], B[j], B[i]))
                elif len(B) == 1: faces.append((A[i], A[j], B[0]))
                else: faces.append((A[i], A[j], B[j], B[i]))
        self.f.extend(tuple(fc) for fc in faces); self.slots.extend([slot] * len(faces))
    def add_tube(self, pts, radii, sides=5, slot=0, cap_tip=True, cap_start=True, twist=0.35):
        """沿折线 pts 生成带粗细变化的扭曲圆管 (平行输运标架)"""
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
    def add_spike(self, base, tip, r, sides=4, slot=0, cap_base=False):
        """尖锥/荆棘刺: 底面中心 base, 尖端 tip"""
        b = np.asarray(base, float); t = np.asarray(tip, float); ax = t - b
        if np.linalg.norm(ax) < 1e-9: return
        T = ax / np.linalg.norm(ax)
        ref = np.array([0.0, 0.0, 1.0]) if abs(T[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
        u = np.cross(T, ref); u /= np.linalg.norm(u); w = np.cross(T, u)
        verts = [tuple(b + r * (math.cos(2 * math.pi * k / sides) * u + math.sin(2 * math.pi * k / sides) * w)) for k in range(sides)]
        verts.append(tuple(t)); faces = []
        for k in range(sides): faces.append((k, (k + 1) % sides, sides))
        if cap_base:
            c = len(verts); verts.append(tuple(b))
            for k in range(sides): faces.append((c, (k + 1) % sides, k))
        self.add(verts, faces, slot)
    def add_crystal(self, base, tip, r, sides=5, slot=0, shoulder=0.70):
        """晶簇单晶: 柱身(略带收分) + 尖锥顶 + 底盖"""
        b = np.asarray(base, float); t = np.asarray(tip, float); ax = t - b; L = np.linalg.norm(ax)
        T = ax / L; ref = np.array([0.0, 0.0, 1.0]) if abs(T[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
        u = np.cross(T, ref); u /= np.linalg.norm(u); w = np.cross(T, u)
        def ring(p, rr):
            return [tuple(p + rr * (math.cos(2 * math.pi * k / sides) * u + math.sin(2 * math.pi * k / sides) * w)) for k in range(sides)]
        verts = ring(b, r) + ring(b + ax * shoulder, r * 0.80)
        apex = len(verts); verts.append(tuple(t)); c = len(verts); verts.append(tuple(b))
        faces = []
        for k in range(sides):
            k2 = (k + 1) % sides
            faces.append((k, k2, sides + k2, sides + k))
            faces.append((sides + k, sides + k2, apex))
            faces.append((c, k2, k))
        self.add(verts, faces, slot)
    def add_masonry_cylinder(self, side_b, side_m, top_rb_inner, top_rm, segs, bottom=True, phase=0.0, slot=0):
        """砌块圆柱体 (封闭流形): side_b=[(z,r)] 层边界环, side_m=[(z,r)] 每层中间环, top_rb_inner/top_rm 顶面同心环;
        顶点共享、颜色按 loop (corner) 逐面着色 => 石块逐块色调清晰且网格无重复顶点"""
        ang = [phase + 2 * math.pi * i / segs for i in range(segs)]
        verts = []; faces = []
        def ring_xy(r_, z_=None, pts=None):
            st = len(verts)
            for (px_, py_) in pts: verts.append((px_, py_, z_))
            return list(range(st, st + len(pts)))
        def add_ring(r_, z_):
            st = len(verts)
            for a in ang: verts.append((r_ * math.cos(a), r_ * math.sin(a), z_))
            return [st + i for i in range(segs)]
        Bs = [add_ring(r_, z_) for (z_, r_) in side_b]
        Ms = [add_ring(r_, z_) for (z_, r_) in side_m]
        for cidx in range(len(side_m)):
            B0 = Bs[cidx]; M = Ms[cidx]; B1 = Bs[cidx + 1]
            for fi in range(segs):
                fj = (fi + 1) % segs
                faces.append((B0[fi], B0[fj], M[fj], M[fi]))
                faces.append((M[fi], M[fj], B1[fj], B1[fi]))
        if bottom:
            c0 = len(verts); verts.append((0.0, 0.0, side_b[0][0]))
            for fi in range(segs):
                fj = (fi + 1) % segs; faces.append((c0, Bs[0][fj], Bs[0][fi]))
        zt, rt = side_b[-1]; Bo = Bs[-1]
        if top_rb_inner:
            Bi_list = [add_ring(r_, zt) for r_ in top_rb_inner]
            Mt = [add_ring(r_, zt) for r_ in top_rm]
            for cidx in range(len(top_rm)):
                Bo_c = Bo if cidx == 0 else Bi_list[cidx - 1]; M = Mt[cidx]; Bi_c = Bi_list[cidx]
                for fi in range(segs):
                    fj = (fi + 1) % segs
                    faces.append((Bo_c[fi], M[fi], M[fj], Bo_c[fj]))
                    faces.append((M[fi], Bi_c[fi], Bi_c[fj], M[fj]))
            Bc = Bi_list[-1]; cc = len(verts); verts.append((0.0, 0.0, zt))
            for fi in range(segs):
                fj = (fi + 1) % segs; faces.append((Bc[fi], cc, Bc[fj]))
        else:
            cc = len(verts); verts.append((0.0, 0.0, zt))
            for fi in range(segs):
                fj = (fi + 1) % segs; faces.append((Bo[fi], cc, Bo[fj]))
        self.add(verts, faces, slot)
    def add_sphere(self, cx, cy, cz, r, segs=8, rings=4, slot=0):
        self.add_lathe([(r * math.sin(math.pi * k / rings), cz - r * math.cos(math.pi * k / rings)) for k in range(rings + 1)], segs, cx, cy, slot)
    def add_prism_xz(self, poly, y_back, y_front, cx=0.0, cz=0.0, slot=0, cap_back=False):
        """把 XZ 平面内的凸多边形沿 Y 挤出 (y_back -> y_front); poly=[(x,z),...]"""
        n = len(poly)
        verts = [(cx + u, y_back, cz + v) for (u, v) in poly] + [(cx + u, y_front, cz + v) for (u, v) in poly]
        faces = []
        for i in range(1, n - 1):
            if y_front < y_back: faces.append((n, n + i, n + i + 1))          # 前盖 (朝 -Y)
            else: faces.append((n, n + i + 1, n + i))
        if cap_back:
            for i in range(1, n - 1): faces.append((0, i + 1, i))
        for i in range(n):
            j = (i + 1) % n
            faces.append((i, j, n + j, n + i))
        self.add(verts, faces, slot)

def Rot(rx=0.0, ry=0.0, rz=0.0):
    return Euler((math.radians(rx), math.radians(ry), math.radians(rz)), 'XYZ').to_matrix()

def S(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)

# ----------------------------------------------------------------------------- noise / color helpers
def vnoise(p, freq, seed, terms=6):
    """平滑伪随机噪声 [-1,1]; freq 可为标量或 (fx,fy,fz)"""
    rng = np.random.default_rng(seed)
    f = np.asarray(freq, dtype=np.float32) if np.ndim(freq) else np.array([freq] * 3, dtype=np.float32)
    out = np.zeros(len(p), dtype=np.float32)
    for _ in range(terms):
        k = rng.normal(size=3).astype(np.float32); k = k / np.linalg.norm(k) * f * (0.75 + 0.5 * rng.random())
        ph = rng.uniform(0, 2 * math.pi)
        out += np.sin(p[:, 0] * k[0] + p[:, 1] * k[1] + p[:, 2] * k[2] + ph)
    return np.clip(out / (terms * 0.62), -1.0, 1.0)

def mixc(a, b, t):
    t = np.clip(t, 0.0, 1.0)[:, None]
    return a[None, :] * (1.0 - t) + b[None, :] * t

def warm_cool(rgb, s):
    """亮部偏暖、暗部偏冷 (蓝紫)"""
    w = np.stack([0.11 * (s - 1.0), 0.02 * (s - 1.0), -0.13 * (s - 1.0)], axis=1)
    return rgb * (1.0 + np.clip(w, -0.4, 0.4))

# ----------------------------------------------------------------------------- scene utils
def clean():
    for cname in list(CFG["collections"]) + ["PreviewRig_" + CFG["asset"]]:
        col = bpy.data.collections.get(cname)
        if col:
            for o in list(col.objects):
                data = o.data
                bpy.data.objects.remove(o, do_unlink=True)
                if data and data.users == 0:
                    if isinstance(data, bpy.types.Mesh): bpy.data.meshes.remove(data)
                    elif isinstance(data, bpy.types.Light): bpy.data.lights.remove(data)
                    elif isinstance(data, bpy.types.Camera): bpy.data.cameras.remove(data)
            bpy.data.collections.remove(col)
    for mname in ("M_Preview_Blockout",):
        m = bpy.data.materials.get(mname)
        if m and m.users == 0: bpy.data.materials.remove(m)
    # 清理本资产旧的 5 个材质, 重新创建
    for mname in ("M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt"):
        m = bpy.data.materials.get(mname)
        if m and m.users == 0: bpy.data.materials.remove(m)

def get_collections():
    cols = {}
    for cname in CFG["collections"]:
        col = bpy.data.collections.new(cname); bpy.context.scene.collection.children.link(col); cols[cname] = col
    return cols

def make_material(name, emission_hex=None, emission_strength=0.0):
    """基础色来自顶点色属性 Col; 粗糙度 0.9; 金属度 0"""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True; nt = m.node_tree
    for nd in list(nt.nodes): nt.nodes.remove(nd)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (360, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (40, 0)
    vc = nt.nodes.new("ShaderNodeVertexColor"); vc.location = (-260, 60); vc.layer_name = "Col"
    nt.links.new(vc.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(vc.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = CFG["materials"]["roughness"]
    bsdf.inputs["Metallic"].default_value = CFG["materials"]["metallic"]
    for key, val in (("Specular IOR Level", 0.25),):
        if key in bsdf.inputs: bsdf.inputs[key].default_value = val
    if emission_hex:
        em = hex2lin(emission_hex)
        for k in ("Emission Color", "Emission"):
            if k in bsdf.inputs:
                try: bsdf.inputs[k].default_value = (*em, 1.0)
                except Exception: pass
        if "Emission Strength" in bsdf.inputs: bsdf.inputs["Emission Strength"].default_value = emission_strength
    nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    m.diffuse_color = (0.75, 0.7, 0.62, 1.0)
    m.use_backface_culling = False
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

def bevel_mesh(me, width, angle_deg=30.0, segments=1):
    bm = bmesh.new(); bm.from_mesh(me)
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(angle_deg)]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=width, offset_type='OFFSET', segments=segments, profile=0.5, affect='EDGES', clamp_overlap=True)
    bm.to_mesh(me); bm.free(); me.update()

def recalc_normals(me):
    bm = bmesh.new(); bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me); bm.free(); me.update()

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
            if az >= ax and az >= ay: u, v = co.x, co.y
            elif ax >= ay: u, v = co.y, co.z
            else: u, v = co.x, co.z
            uv[2 * li] = u * 0.5; uv[2 * li + 1] = v * 0.5
    uvl.data.foreach_set("uv", uv)

def make_object(name, geo, col, origin=(0.0, 0.0, 0.0), mats=None, bevel=0.0, jitter=0.0, seed=SEED, recalc=True):
    me = bpy.data.meshes.new(name)
    ox, oy, oz = origin
    me.from_pydata([(x - ox, y - oy, z - oz) for (x, y, z) in geo.v], [], geo.f); me.update()
    used = sorted(set(geo.slots)) if geo.slots else [0]
    remap = {s: i for i, s in enumerate(used)}
    if mats: 
        for s in used: me.materials.append(mats[s])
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

def boolean_cut(ob, cutter_geo):
    cme = bpy.data.meshes.new("_cutter"); cme.from_pydata(cutter_geo.v, [], cutter_geo.f); cme.update(); recalc_normals(cme)
    cob = bpy.data.objects.new("_cutter", cme); bpy.context.scene.collection.objects.link(cob); cob.location = ob.location
    mod = ob.modifiers.new("cut", 'BOOLEAN'); mod.operation = 'DIFFERENCE'; mod.object = cob; mod.solver = 'EXACT'
    try:
        with bpy.context.temp_override(object=ob, active_object=ob, selected_objects=[ob]):
            bpy.ops.object.modifier_apply(modifier=mod.name)
    except Exception as e:
        print("BOOLEAN FAIL:", repr(e)); ob.modifiers.remove(mod)
    bpy.data.objects.remove(cob, do_unlink=True)
    if cme.users == 0: bpy.data.meshes.remove(cme)
    me = ob.data
    while len(me.materials) > 1: me.materials.pop(index=len(me.materials) - 1)
    me.polygons.foreach_set("material_index", np.zeros(len(me.polygons), dtype=np.int32))
    bm = bmesh.new(); bm.from_mesh(me)
    ng = [f for f in bm.faces if len(f.verts) > 4]
    if ng: bmesh.ops.triangulate(bm, faces=ng)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free(); me.update()

def bbox_world(ob):
    pts = [ob.matrix_world @ v.co for v in ob.data.vertices]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx

# ----------------------------------------------------------------------------- vertex color painting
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
    if attr is None:
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    rgba = np.ones((len(rgb), 4), dtype=np.float32); rgba[:, :3] = np.clip(rgb, 0.0, 1.0)
    attr.data.foreach_set("color", rgba.ravel())
    me.color_attributes.active_color = attr
    try: me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
    except Exception: pass

def facet_rng(npoly, seed, amount):
    r = np.random.default_rng(seed).uniform(-1.0, 1.0, npoly).astype(np.float32) * amount
    return r

def h01(a, b, k):
    x = np.sin(np.asarray(a, dtype=np.float64) * 12.9898 + np.asarray(b, dtype=np.float64) * 78.233 + float(k) * 37.719) * 43758.5453
    return (x - np.floor(x)).astype(np.float32)

def poly_islands(me):
    """每个多边形所属连通壳编号 (按共享边做并查集)"""
    n = len(me.polygons); parent = list(range(n))
    def find(a):
        while parent[a] != a: parent[a] = parent[parent[a]]; a = parent[a]
        return a
    emap = {}
    for p in me.polygons:
        vs = [me.loops[li].vertex_index for li in p.loop_indices]
        for i in range(len(vs)):
            key = (min(vs[i], vs[(i + 1) % len(vs)]), max(vs[i], vs[(i + 1) % len(vs)]))
            if key in emap:
                ra, rb = find(emap[key]), find(p.index)
                if ra != rb: parent[rb] = ra
            else: emap[key] = p.index
    roots = {}; ids = np.empty(n, dtype=np.int32)
    for i in range(n):
        r_ = find(i)
        if r_ not in roots: roots[r_] = len(roots)
        ids[i] = roots[r_]
    return ids

def paint_all(objs):
    c = CFG; pl = c["place"]; cx, cy = pl[0], pl[1]; zg = pl[2]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc                      # 世界坐标/loop
        nrm = A["nrm"][A["lf"]]; area = A["area"][A["lf"]]
        fh = facet_rng(A["npoly"], SEED + (sum(ord(ch) for ch in name) % 1000), 1.0)[A["lf"]]
        mnames = [m.name if m else "" for m in me.materials]
        fn = A["nrm"]                                              # 每面法线
        pm = np.array(mnames)[A["mat"]][A["lf"]] if mnames else np.array([""] * A["nl"])   # 每 loop 的材质名
        x, y, z = wco[:, 0], wco[:, 1], wco[:, 2]
        dx, dy = x - cx, y - cy; rad = np.hypot(dx, dy); theta = np.arctan2(dy, dx)
        fc = A["ctr"] + loc; fl = A["lf"]
        fdx, fdy, fdz = fc[:, 0] - cx, fc[:, 1] - cy, fc[:, 2]
        frad = np.hypot(fdx, fdy); ftheta = np.arctan2(fdy, fdx)
        sd = SEED + sum(ord(ch) for ch in name)

        if name in ("BeaconTower_Base", "BeaconTower_Steps", "BeaconTower_LowWall", "BeaconTower_Body", "BeaconTower_Band",
                    "BeaconTower_TopPlatform", "BeaconTower_Corbels", "BeaconTower_Merlons", "BeaconTower_DoorFrame"):
            small = np.clip(1.0 - (area - 0.0015) / 0.012, 0.0, 1.0)
            cham = small * np.clip(1.0 - np.abs(nrm[:, 2]) / 0.95, 0.0, 1.0)
            n_big = vnoise(wco, 0.33, sd); n_mid = vnoise(wco, 1.15, sd + 1)
            hue = np.zeros(A["nl"], dtype=np.float32)
            if name in ("BeaconTower_Body", "BeaconTower_Base", "BeaconTower_TopPlatform"):
                # ---------- 逐块石砌: 边界环=灰缝(深冷), 中间环=石块色(暖/冷/深/浅逐块不同)
                zrel = z - zg; fzrel = fdz - zg
                if name == "BeaconTower_Body":
                    mM = c["masonry"]["tower"]; segs = c["body"]["segs"]; nb_ = mM["courses"]; ch_ = mM["course_h"]; z0b = 0.8
                    is_ring = np.zeros(A["nl"], dtype=bool)
                    for k in range(nb_ + 1): is_ring |= np.abs(zrel - (z0b + k * ch_)) < 0.16
                    course_f = np.clip(np.floor((fzrel - z0b) / ch_), 0, nb_ - 1).astype(int)
                else:
                    mz = c["masonry"]["base"] if name == "BeaconTower_Base" else c["masonry"]["platform"]
                    segs = mz["segs"]; r_out = mz["r"]; rb = mz["top_rb"]; zbase_m = mz["side_z"][0]
                    top_l = (nrm[:, 2] > 0.55) & (rad < r_out + 0.06)
                    bot_l = (nrm[:, 2] < -0.55)
                    is_ring = bot_l.copy()
                    for zz in mz["side_z"]: is_ring |= np.abs(z - (zg + zz)) < 0.085
                    for r_ in [r_out] + rb: is_ring |= top_l & (np.abs(rad - r_) < 0.085)
                    is_ring |= top_l & (rad < rb[-1] - 0.05)
                    side_c = np.where(fzrel > mz["side_z"][1], 1, 0)
                    top_c = np.zeros(A["npoly"], dtype=int)
                    for k_, r_ in enumerate(rb[:-1]): top_c = np.where(frad < r_, k_ + 1, top_c)
                    top_c = np.where(frad > r_out + 0.05, 0, top_c)
                    course_f = np.where(fn[:, 2] > 0.55, top_c + 10, side_c).astype(int)
                facet_f = np.floor(np.mod(ftheta + math.pi, 2 * math.pi) / (2 * math.pi / segs)).astype(int) % segs
                hv_f = h01(course_f, facet_f, sd * 0.017)
                hu_f = h01(course_f + 7.0, facet_f + 3.0, sd * 0.023) * 2.0 - 1.0
                hv = np.where(is_ring, 0.0, hv_f[fl]); hue = np.where(is_ring, 0.0, hu_f[fl])
                s = np.where(is_ring, 0.60, 0.84 + 0.30 * hv)
                if name == "BeaconTower_Body":
                    streak = 0.5 + 0.5 * np.sin(theta * 29.0 + 1.7 * np.sin(zrel * 0.35 + 1.0) + 1.3 * vnoise(wco, 0.18, sd + 2))
                    s = s * (1.0 - 0.16 * S(streak, 0.68, 0.98) * (0.30 + 0.70 * S(zrel, 2.6, 14.8)))
                    s = s * (1.0 - 0.14 * S(5.95 - zrel, 0.0, 0.55) * S(zrel, 4.6, 5.4))
                    s = s * (1.0 - 0.12 * S(zrel, 15.6, 16.8))
                    s = s * (1.0 - 0.20 * (1.0 - S(zrel, 0.8, 4.6)))
                else:
                    s = s + 0.05 * S(nrm[:, 2], 0.4, 0.95)
                    s = s * (1.0 - 0.16 * (1.0 - S(zrel - zbase_m, 0.0, 1.2)))
                    s = s + 0.03 * np.sin(rad * 5.0 + 1.3 * np.sin(theta * 3.0))
                s = s * (1.0 + 0.10 * np.clip(nrm[:, 2], -1, 1)) + 0.16 * cham
                s = np.clip(s, 0.25, 1.28)
                rgb = mixc(COL["stone_shade"], COL["stone"], (s - 0.62) / 0.42)
                hi = np.clip((s - 1.08) / 0.17, 0, 1)[:, None]
                rgb = rgb * (1 - hi) + COL["stone_light"][None, :] * hi
                rgb = rgb * (1.0 + hue[:, None] * np.array([0.065, 0.004, -0.085], dtype=np.float32))
                rgb = warm_cool(rgb, s)
            else:
                # ---------- 逐块石件: 矮墙石块/托石/垛口/门框拱石/石带/台阶 (按连通壳分块色调 + 冷暖偏移)
                isl = poly_islands(me); sid = isl[fl].astype(np.float32)
                sv = h01(sid, 3.0, sd * 0.011) * 2.0 - 1.0; su = h01(sid + 5.0, 9.0, sd * 0.013) * 2.0 - 1.0
                hue = su
                band = np.sin(theta * 13.0 + 1.1 * np.sin(z * 2.2 + 0.7) + 1.9 * vnoise(wco, 0.22, sd + 2))
                s = 0.94 + 0.08 * n_big + 0.05 * n_mid + 0.05 * fh + 0.13 * sv + (0.07 * band if name == "BeaconTower_Band" else 0.02 * band)
                s = s * (1.0 + 0.10 * nrm[:, 2]) + 0.12 * small * (1.0 - np.clip(nrm[:, 2] * 0.9, 0, 1) * 0.5)
                if name == "BeaconTower_LowWall": s = s * (1.0 - 0.20 * (1.0 - S(z - (zg + 0.8), 0.0, 0.55)))
                elif name == "BeaconTower_DoorFrame": s = s * (1.0 - 0.18 * (1.0 - S(z - zg, 0.0, 1.2)))
                elif name == "BeaconTower_Band": s = s * (1.0 - 0.14 * (1.0 - S(nrm[:, 2], -1.0, 0.2)))
                elif name == "BeaconTower_Corbels": s = s * (1.0 - 0.26 * (1.0 - S(nrm[:, 2], -1.0, 0.0)))
                elif name == "BeaconTower_Merlons": s = s * (1.0 - 0.14 * (1.0 - S(z - (zg + 17.6), 0.0, 0.45))) + 0.05 * np.clip(nrm[:, 2], 0, 1)
                elif name == "BeaconTower_Steps": s = s * (1.0 - 0.14 * (1.0 - S(z - zg, 0.0, 0.5))) + 0.05 * np.clip(nrm[:, 2], 0, 1)
                s = np.clip(s, 0.34, 1.28)
                rgb = mixc(COL["stone_shade"], COL["stone"], (s - 0.62) / 0.42)
                hi = np.clip((s - 1.08) / 0.17, 0, 1)[:, None]
                rgb = rgb * (1 - hi) + COL["stone_light"][None, :] * hi
                rgb = rgb * (1.0 + hue[:, None] * np.array([0.065, 0.004, -0.085], dtype=np.float32))
                rgb = warm_cool(rgb, s)
            # ---- 青苔
            moss_h = dict(BeaconTower_Base=0.9, BeaconTower_Steps=0.55, BeaconTower_LowWall=0.7, BeaconTower_Body=1.3,
                          BeaconTower_Band=0.0, BeaconTower_TopPlatform=0.0, BeaconTower_Corbels=0.0, BeaconTower_Merlons=0.0,
                          BeaconTower_DoorFrame=0.55)[name]
            mw = np.zeros(A["nl"], dtype=np.float32)
            if moss_h > 0:
                base_z = zg + (0.8 if name == "BeaconTower_LowWall" else 0.0)
                blot = 0.5 + 0.5 * vnoise(wco, 0.85, sd + 5)
                mw += np.clip(S(base_z + moss_h - z, 0.0, moss_h) * (0.35 + 0.90 * blot), 0, 1) * 0.62
            if name in ("BeaconTower_Base", "BeaconTower_TopPlatform"):
                blot = np.clip(0.5 + 0.5 * vnoise(wco, 0.6, sd + 9), 0, 1)
                mw += np.clip(S(nrm[:, 2], 0.5, 0.95) * (blot - 0.30) * 1.1, 0, 1) * (0.75 if name == "BeaconTower_Base" else 0.55)
            if name == "BeaconTower_Band":
                blot = np.clip(0.5 + 0.5 * vnoise(wco, 1.1, sd + 9), 0, 1)
                mw += np.clip(S(nrm[:, 2], 0.4, 0.9) * (blot - 0.35) * 1.2, 0, 1) * 0.55
            if name == "BeaconTower_LowWall":
                blot = np.clip(0.5 + 0.5 * vnoise(wco, 1.0, sd + 7), 0, 1)
                mw += np.clip(S(nrm[:, 2], 0.4, 0.9) * (blot - 0.30) * 1.2, 0, 1) * 0.5
            moss_col = COL["moss"][None, :] * (0.78 + 0.16 * (0.5 + 0.5 * n_mid))[:, None]
            rgb = rgb * (1 - mw[:, None]) + moss_col * mw[:, None]
            if name == "BeaconTower_Body":
                tr_c = 3.0 + (2.2 - 3.0) * (fdz - (zg + 0.8)) / 16.0
                ndot = (fdx * fn[:, 0] + fdy * fn[:, 1]) / np.maximum(frad, 1e-6)
                rec_face = np.zeros(A["npoly"], dtype=bool)
                for ang_deg, zc in c["slits"]["placements"]:
                    a = math.radians(ang_deg); dth = (ftheta - a + math.pi) % (2 * math.pi) - math.pi; arc = dth * frad
                    inwin = (np.abs(fdz - (zg + zc)) < c["slits"]["height"] / 2 + 0.06) & (np.abs(arc) < c["slits"]["width"] / 2 + 0.07) & (frad < tr_c + 0.08)
                    rec_face |= inwin & ((frad < 0.975 * tr_c - 0.03) | (np.abs(ndot) < 0.8))
                rl = rec_face[fl]
                rgb[rl] = COL["slit_dark"][None, :] * (0.85 + 0.30 * (0.5 + 0.5 * fh[rl]))[:, None]
            set_colors(ob, rgb)

        elif name == "BeaconTower_Door":
            # ---------- 木门: 竖向木板条 + 木纹 + 底部暗/青苔
            n_plank = 6; pw = 1.4 / n_plank
            px = (x - cx + 0.7) / pw; k = np.floor(np.clip(px, 0, n_plank - 0.001)); fr = px - k
            tone = np.array([1.04, 0.83, 1.11, 0.89, 1.05, 0.85], dtype=np.float32)[np.clip(k.astype(int), 0, n_plank - 1)]
            groove = 1.0 - 0.42 * (S(fr, 0.0, 0.07) * (1.0 - S(fr, 0.07, 0.14)) + S(fr, 0.86, 0.93) * (1.0 - S(fr, 0.93, 1.0)))
            grain = vnoise(wco * np.array([3.2, 1.0, 0.22], dtype=np.float32), 1.0, sd)
            s = tone * groove * (0.92 + 0.10 * grain + 0.04 * fh)
            s *= 1.0 - 0.22 * (1.0 - S(z - (zg + 0.8), 0.0, 0.7)) + 0.06 * S(z - (zg + 1.6), 0.0, 0.8)
            s = np.clip(s, 0.4, 1.2)
            rgb = mixc(COL["wood_dark"], COL["wood"], (s - 0.45) / 0.55)
            rgb = warm_cool(rgb, s)
            mw = np.clip(S(zg + 1.15 - z, 0.0, 0.35) * (0.4 + 0.5 * (0.5 + 0.5 * vnoise(wco, 1.4, sd + 5))), 0, 1) * 0.45
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.8 * mw[:, None]
            set_colors(ob, rgb)

        elif name == "BeaconTower_Door_Iron":
            # ---------- 铁条与门环
            s = 0.88 + 0.10 * vnoise(wco, 2.2, sd) + 0.14 * np.clip(nrm[:, 2], -1, 1) + 0.05 * fh
            s = np.clip(s, 0.5, 1.2)
            rgb = mixc(COL["metal_dark"], COL["metal"], (s - 0.55) / 0.38)
            hi = np.clip((s - 1.0) / 0.2, 0, 1)[:, None]
            rgb = rgb * (1 - hi) + COL["metal_light"][None, :] * hi
            rgb = warm_cool(rgb, s)
            set_colors(ob, rgb)

        elif name == "BeaconTower_Shed":
            is_roof = (pm == "M_Roof")
            rgb = np.zeros((A["nl"], 3), dtype=np.float32)
            # --- 木构 (立柱/侧墙/横梁)
            wmask = ~is_roof
            if wmask.any():
                ww = wco[wmask]; wn = nrm[wmask]; wz = z[wmask]; wfh = fh[wmask]; wx, wy = x[wmask], y[wmask]
                # 每块木板/立柱一个色调: 按位置分块
                isl_ = poly_islands(me); sid_ = isl_[fl].astype(np.float32)
                tone = 0.86 + 0.24 * h01(sid_, 2.0, sd * 0.01)[wmask] + 0.06 * vnoise(ww, 1.6, sd + 4)
                grain = vnoise(ww * np.array([2.0, 2.0, 0.28], dtype=np.float32), 1.0, sd + 1)
                s = tone * (0.92 + 0.10 * grain + 0.05 * wfh) * (1.0 + 0.10 * wn[:, 2])
                s *= 1.0 - 0.20 * (1.0 - S(wz - (zg + 0.8), 0.0, 0.8))
                s = np.clip(s, 0.4, 1.22)
                c1 = mixc(COL["wood_dark"], COL["wood"], (s - 0.45) / 0.55)
                c1 = warm_cool(c1, s)
                mw = np.clip(S(zg + 1.25 - wz, 0.0, 0.45) * (0.4 + 0.5 * (0.5 + 0.5 * vnoise(ww, 1.3, sd + 5))), 0, 1) * 0.5
                c1 = c1 * (1 - mw[:, None]) + COL["moss"][None, :] * 0.8 * mw[:, None]
                rgb[wmask] = c1
            # --- 屋顶木板条 (M_Roof): 每条一个深浅 + 沿坡纹理 + 缝隙压暗 + 上表面略亮
            rmask = is_roof
            if rmask.any():
                rw = wco[rmask]; rn = nrm[rmask]; rf = fh[rmask]; rx, ry = x[rmask], y[rmask]
                pwv = (2.5 - 4 * 0.025) / 5; pitch = pwv + 0.025
                py = (ry - (cy - 1.25)) / pitch; k = np.floor(np.clip(py, 0, 4.999)); fr = ((ry - (cy - 1.25)) - k * pitch) / pwv
                tones = np.array([0.88, 1.10, 0.82, 1.04, 0.90], dtype=np.float32)[np.clip(k.astype(int), 0, 4)]
                gap = 1.0 - 0.38 * ((fr < 0.06) | (fr > 0.94))
                streak = vnoise(rw * np.array([1.3, 5.5, 3.0], dtype=np.float32), 1.0, sd + 6)
                s = tones * gap * (0.94 + 0.10 * streak + 0.05 * rf)
                s *= 1.0 + 0.14 * np.clip(rn[:, 2], -1, 1)
                s = np.clip(s, 0.45, 1.2)
                c2 = mixc(COL["roof_dark"], COL["roof"], np.clip((s - 0.5) / 0.5, 0, 1))
                hi = np.clip((s - 1.0) / 0.18, 0, 1)[:, None]
                c2 = c2 * (1 - hi) + COL["roof_light"][None, :] * hi
                c2 = warm_cool(c2, s)
                rgb[rmask] = c2
            set_colors(ob, rgb)

        elif name == "BeaconTower_Woodpile":
            ends = np.abs(nrm[:, 1]) > 0.7
            grain = vnoise(wco * np.array([3.5, 0.5, 3.5], dtype=np.float32), 1.0, sd)
            s = 0.86 + 0.12 * grain + 0.05 * fh
            rgb = mixc(COL["wood_dark"], COL["wood"], (s - 0.55) / 0.4)
            rgb = warm_cool(rgb, s)
            ec = COL["wood_cut"][None, :] * (0.82 + 0.18 * grain)[:, None]
            rgb[ends] = ec[ends]
            set_colors(ob, rgb)

        elif name == "BeaconTower_Flagpole":
            is_metal = (pm == "M_Accent")
            rgb = np.zeros((A["nl"], 3), dtype=np.float32)
            s = 0.88 + 0.10 * vnoise(wco, 2.5, sd) + 0.05 * fh
            cw = mixc(COL["wood_dark"], COL["wood"], np.clip((s - 0.5) / 0.45, 0, 1)); cw = warm_cool(cw, s)
            rgb[:] = cw
            if is_metal.any():
                sm = np.clip(0.92 + 0.16 * np.clip(nrm[is_metal, 2], -1, 1) + 0.05 * fh[is_metal], 0.5, 1.2)
                rgb[is_metal] = mixc(COL["metal_dark"], COL["metal_light"], (sm - 0.6) / 0.5)
            set_colors(ob, rgb)

        elif name == "BeaconTower_Flag":
            # 三折旗面: 每段不同明暗 + 上亮下暗 + 靠旗杆略暗 + 手绘微差
            seg = np.clip(np.floor((x - (cx + 0.06)) / (1.6 / 3.0)), 0, 2).astype(int)
            seg_tone = np.array([0.92, 1.07, 0.95], dtype=np.float32)[seg]
            s_ = seg_tone * (0.93 + 0.09 * vnoise(wco, 1.8, sd) + 0.06 * fh)
            s_ *= 0.86 + 0.22 * S(z - (zg + 20.1), 0.0, 1.0)
            s_ *= 0.92 + 0.12 * S(np.abs(dx), 0.0, 0.5)
            s_ = np.clip(s_, 0.5, 1.25)
            rgb = mixc(COL["flag_dark"], COL["flag"], np.clip((s_ - 0.55) / 0.45, 0, 1))
            hi = np.clip((s_ - 1.0) / 0.2, 0, 1)[:, None]
            rgb = rgb * (1 - hi) + COL["flag_light"][None, :] * hi
            rgb = warm_cool(rgb, s_)
            set_colors(ob, rgb)

        elif name == "SEAL_Fire":
            # 圆盘底 + 火焰浮雕 (按面分类): 焰芯最亮 (#F0A83C), 主焰/侧舌亮橙 (#D9742B), 盘底深橙, 浮雕侧壁略暗
            se_ = c["seal"]
            lz_f = fdz - (zg + se_["z_center"]); rr_f = np.hypot(fdx, lz_f)
            cy_seal = loc[1]
            y_disc_front = cy_seal - se_["disc_t"] / 2
            on_relief_f = fc[:, 1] < (y_disc_front - 0.003)
            front_f = fn[:, 1] < -0.45
            depth_f = y_disc_front - fc[:, 1]
            core_front = on_relief_f & front_f & (depth_f > se_["relief_core"] - 0.002)
            s_f = np.clip(0.93 + 0.08 * vnoise(fc, 2.6, sd) + 0.04 * fh[np.arange(A["npoly"])], 0.78, 1.10)
            rgb_f = np.zeros((A["npoly"], 3), dtype=np.float32)
            disc_f = ~on_relief_f
            if disc_f.any():
                dd = np.clip((rr_f[disc_f] - 0.10) / 0.5, 0, 1) * 0.40 + 0.08
                base_disc = mixc(COL["seal_dark"], COL["seal_fire"], dd)
                rimx = np.clip(1.0 - np.abs(rr_f[disc_f] - 0.545) / 0.055, 0, 1) * 0.16
                bs = 0.84 + 0.14 * S(rr_f[disc_f], 0.15, 0.58) + 0.10 * np.clip(-fn[disc_f, 1], -1, 1) + rimx
                rgb_f[disc_f] = base_disc * (bs * s_f[disc_f])[:, None]
            if on_relief_f.any():
                rel = on_relief_f; front_rel = front_f[rel]; hgrad = S(lz_f[rel], -0.34, 0.46)
                c_rel = COL["seal_fire"][None, :] * (0.84 + 0.28 * hgrad)[:, None]
                cf = core_front[rel]
                c_rel[cf] = COL["seal_core"][None, :] * (0.95 + 0.12 * hgrad[cf])[:, None]
                c_rel[~front_rel] *= 0.68
                rgb_f[rel] = c_rel * s_f[rel][:, None]
            rgb = rgb_f[fl]
            set_colors(ob, np.clip(rgb, 0, 1.3))

        elif name == "PART_Brazier":
            lz_f = fdz - (zg + 17.6)
            inner_f = (lz_f > 0.80) & (frad < 0.70) & (fn[:, 2] > 0.15)
            rim_f = (lz_f > 1.34) & (frad > 0.69)
            s = 0.88 + 0.09 * vnoise(wco, 2.4, sd) + 0.05 * fh
            s += 0.12 * np.clip(nrm[:, 2], -1, 1)
            lz = z - (zg + 17.6)
            s *= 0.82 + 0.18 * S(lz, 0.0, 0.9)
            s = np.clip(s, 0.5, 1.25)
            rgb = mixc(COL["metal_dark"], COL["metal"], np.clip((s - 0.5) / 0.42, 0, 1))
            hi = np.clip((s - 1.02) / 0.2, 0, 1)[:, None]
            rgb = rgb * (1 - hi) + COL["metal_light"][None, :] * hi
            rgb = warm_cool(rgb, s)
            rim_l = rim_f[fl]
            rgb[rim_l] = rgb[rim_l] * 1.06 + COL["metal_light"][None, :] * 0.08
            inner_l = inner_f[fl]
            if inner_l.any():
                lzi = lz[inner_l]
                soot = COL["soot"][None, :] * (0.85 + 0.35 * np.clip(1.0 - (lzi - 0.88) / 0.5, 0, 1))[:, None]
                warm = (np.clip(1.0 - (lzi - 0.86) / 0.24, 0, 1) * 0.42)[:, None]
                soot = soot * (1 - warm) + np.array([0.32, 0.14, 0.06], dtype=np.float32)[None, :] * warm
                soot = soot * (0.9 + 0.2 * fh[inner_l])[:, None]
                rgb[inner_l] = soot
            set_colors(ob, rgb)

        elif name == "PART_Fuel":
            is_char = (pm == "M_Accent")
            rgb = np.zeros((A["nl"], 3), dtype=np.float32)
            grain = vnoise(wco * np.array([4.0, 4.0, 0.6], dtype=np.float32), 1.0, sd)
            s = np.clip(0.88 + 0.10 * grain + 0.05 * fh + 0.08 * nrm[:, 2], 0.5, 1.2)
            cw = mixc(COL["wood_dark"], COL["wood"], np.clip((s - 0.55) / 0.42, 0, 1)); cw = warm_cool(cw, s)
            ends = np.abs(nrm[:, 1]) > 0.7
            cw[ends] = COL["wood_cut"][None, :] * 0.9
            rgb[:] = cw
            if is_char.any():
                sc = np.clip(0.8 + 0.22 * np.clip(nrm[is_char, 2], -1, 1) + 0.12 * fh[is_char], 0.5, 1.2)
                cc = mixc(COL["charcoal"], COL["charcoal_hi"], (sc - 0.6) / 0.5)
                rgb[is_char] = cc
            set_colors(ob, rgb)
        else:
            set_colors(ob, np.ones((A["nl"], 3), dtype=np.float32) * 0.8)
        # 记录颜色属性存在
    return True

# ----------------------------------------------------------------------------- build parts (same geometry as round 2 + new SEAL)
def build(cols, mats):
    c = CFG; col = cols[c["asset"]]; objs = {}
    b = c["base"]; bd = c["body"]; pf = c["platform"]; mk = c["merlons"]; pl = c["place"]
    cx, cy, zg = pl

    def tower_r(z_rel):
        return bd["r_bottom"] + (bd["r_top"] - bd["r_bottom"]) * (z_rel - bd["z0"]) / bd["height"]

    # ---- 基座 (砌块分层: 侧壁 2 层 + 顶面 2 圈石块)
    g = Geo(); mb = c["masonry"]["base"]
    g.add_masonry_cylinder([(mb["side_z"][0], mb["r"]), (mb["side_z"][1], mb["r"]), (mb["side_z"][2], mb["r"])],
                           [(mb["side_mid_z"][0], mb["r"]), (mb["side_mid_z"][1], mb["r"])],
                           mb["top_rb"], mb["top_rm"], mb["segs"], bottom=True, slot=SLOT_STONE)
    objs["BeaconTower_Base"] = make_object("BeaconTower_Base", g, col, mats=mats, bevel=b["bevel"], jitter=b["jitter"], seed=SEED + 1)

    # ---- 两级台阶
    g = Geo(); st = c["steps"]
    y_lower_front = -(b["radius"] + 2 * st["tread"]); y_upper_front = -(b["radius"] + st["tread"])
    for y_front, top, w in ((y_lower_front, st["top_lower"], st["width_lower"]), (y_upper_front, st["top_upper"], st["width_upper"])):
        depth = st["tread"] + st["embed"]
        g.add_box((0.0, y_front + depth / 2, top / 2), (w, depth, top), slot=SLOT_STONE)
    objs["BeaconTower_Steps"] = make_object("BeaconTower_Steps", g, col, mats=mats, bevel=st["bevel"], jitter=st["jitter"], seed=SEED + 2)

    # ---- 残破矮墙
    g = Geo(); lw = c["low_wall"]
    gaps = sorted(lw["gap_angles_deg"]); gh = lw["gap_half_deg"]; nB = lw["blocks_per_arc"]
    rng = np.random.default_rng(SEED + 3)
    for i in range(len(gaps)):
        a0 = gaps[i] + gh; a1 = gaps[(i + 1) % len(gaps)] + (360.0 if i == len(gaps) - 1 else 0.0) - gh
        span = a1 - a0; wblk = (span - lw["block_gap_deg"] * (nB - 1)) / nB
        for k in range(nB):
            as_ = a0 + k * (wblk + lw["block_gap_deg"]); ae_ = as_ + wblk
            h = rng.uniform(*lw["block_h_range"])
            if k == nB // 2: h = lw["height"]                      # 每段弧中间一块为标准高 1.0m
            if k in (0, nB - 1): h -= lw["end_block_drop"] * rng.uniform(0.6, 1.2)
            h = max(0.28, h); dr = rng.uniform(-0.03, 0.03)
            g.add_wedge_block(0, 0, lw["radius"] + dr, lw["thickness"], b["height"], b["height"] + h, math.radians(as_), math.radians(ae_), slot=SLOT_STONE)
    objs["BeaconTower_LowWall"] = make_object("BeaconTower_LowWall", g, col, mats=mats, bevel=lw["bevel"], jitter=lw["jitter"], seed=SEED + 3)

    # ---- 塔身 + 布尔箭窗凹槽
    g = Geo(); mt = c["masonry"]["tower"]; nb = mt["courses"]; ch = mt["course_h"]
    z0t = bd["z0"]
    side_b = [(z0t + k * ch, tower_r(z0t + k * ch)) for k in range(nb + 1)]
    side_m = [(z0t + (k + 0.5) * ch, tower_r(z0t + (k + 0.5) * ch)) for k in range(nb)]
    g.add_masonry_cylinder(side_b, side_m, None, [], bd["segs"], bottom=True, slot=SLOT_STONE)
    body = make_object("BeaconTower_Body", g, col, mats=mats, bevel=bd["bevel"], jitter=bd["jitter"], seed=SEED + 4)
    sl = c["slits"]; gc = Geo()
    for ang_deg, zc in sl["placements"]:
        a = math.radians(ang_deg); rad = tower_r(zc) - sl["cut_out"] + (sl["depth"] + sl["cut_out"]) / 2
        gc.add_box((rad * math.cos(a), rad * math.sin(a), zc), (sl["depth"] + sl["cut_out"], sl["width"], sl["height"]), rot=Rot(rz=ang_deg), slot=SLOT_STONE)
    boolean_cut(body, gc); make_uv(body.data); objs["BeaconTower_Body"] = body

    # ---- 石带
    g = Geo(); bn = c["band"]; zb = bd["z0"] + bd["height"] * bn["z_frac"]; z0b, z1b = zb - bn["height"] / 2, zb + bn["height"] / 2
    g.add_frustum(0, 0, z0b, z1b, tower_r(z0b) + bn["protrude"], tower_r(z1b) + bn["protrude"], bn["segs"], slot=SLOT_STONE)
    objs["BeaconTower_Band"] = make_object("BeaconTower_Band", g, col, mats=mats, bevel=bn["bevel"], jitter=bn["jitter"], seed=SEED + 5)

    # ---- 顶部平台
    z_plat = bd["z0"] + bd["height"]; z_top = z_plat + pf["thickness"]
    g = Geo(); mp = c["masonry"]["platform"]
    g.add_masonry_cylinder([(mp["side_z"][0], mp["r"]), (mp["side_z"][1], mp["r"]), (mp["side_z"][2], mp["r"])],
                           [(mp["side_mid_z"][0], mp["r"]), (mp["side_mid_z"][1], mp["r"])],
                           mp["top_rb"], mp["top_rm"], mp["segs"], bottom=True, slot=SLOT_STONE)
    objs["BeaconTower_TopPlatform"] = make_object("BeaconTower_TopPlatform", g, col, mats=mats, bevel=pf["bevel"], jitter=pf["jitter"], seed=SEED + 6)

    # ---- 托石
    g = Geo(); cb = c["corbels"]; r_mid = cb["r_inner"] + cb["depth_rad"] / 2
    for i in range(cb["count"]):
        a = 2 * math.pi * (i + 0.5) / cb["count"]
        g.add_box((r_mid * math.cos(a), r_mid * math.sin(a), z_plat - cb["height"] / 2), (cb["depth_rad"], cb["width_tang"], cb["height"]), rot=Rot(rz=math.degrees(a)), slot=SLOT_STONE)
    objs["BeaconTower_Corbels"] = make_object("BeaconTower_Corbels", g, col, mats=mats, bevel=cb["bevel"], jitter=cb["jitter"], seed=SEED + 7)

    # ---- 垛口
    g = Geo(); r_m = pf["radius"] - mk["thickness_rad"] / 2
    for i in range(mk["count"]):
        a = 2 * math.pi * i / mk["count"]
        g.add_box((r_m * math.cos(a), r_m * math.sin(a), z_top + mk["height"] / 2), (mk["thickness_rad"], mk["width_tang"], mk["height"]), rot=Rot(rz=math.degrees(a)), slot=SLOT_STONE)
    objs["BeaconTower_Merlons"] = make_object("BeaconTower_Merlons", g, col, mats=mats, bevel=mk["bevel"], jitter=mk["jitter"], seed=SEED + 8)

    # ---- 正门石框
    d = c["door"]; df = c["door_frame"]; g = Geo()
    w, h, t = d["width"], d["height"], d["thickness"]
    arch_r_out = df["ring_outer"]; R_mid = (df["ring_outer"] + df["ring_inner"]) / 2
    z_base = bd["z0"]; z_spring = z_base + h - w / 2
    y_frame = -(bd["r_bottom"] + df["protrude"]) + df["depth"] / 2
    nv = df["voussoirs"]; vspan = 180.0 / nv
    for k in range(nv):
        phi = vspan * (k + 0.5)
        px = R_mid * math.cos(math.radians(phi)); pz = z_spring + R_mid * math.sin(math.radians(phi))
        sx = 2 * R_mid * math.sin(math.radians(vspan / 2)) + 0.03
        g.add_box((px, y_frame, pz), (sx, df["depth"], arch_r_out - df["ring_inner"]), rot=Rot(ry=90.0 - phi), slot=SLOT_STONE)
    jc = (arch_r_out + df["ring_inner"]) / 2 + 0.005; jw = arch_r_out - df["ring_inner"] + 0.01
    for sgn in (-1, 1):
        g.add_box((sgn * jc, y_frame, (z_base + z_spring + 0.10) / 2), (jw, df["depth"], z_spring + 0.10 - z_base), slot=SLOT_STONE)
    objs["BeaconTower_DoorFrame"] = make_object("BeaconTower_DoorFrame", g, col, mats=mats, bevel=df["bevel"], jitter=df["jitter"], seed=SEED + 9)

    # ---- 木门
    g = Geo(); y_door_front = -(bd["r_bottom"] - d["recess"]); yc = y_door_front + t / 2
    g.add_box((0.0, yc, (z_base + z_spring) / 2), (w, t, z_spring - z_base), slot=SLOT_WOOD)
    g.add_cyl_between((0, yc - t / 2, z_spring), (0, yc + t / 2, z_spring), w / 2, d["arch_segs"], slot=SLOT_WOOD)
    objs["BeaconTower_Door"] = make_object("BeaconTower_Door", g, col, mats=mats, bevel=d["bevel"], jitter=d["jitter"], seed=SEED + 10)

    # ---- 门上铁条与门环
    g = Geo(); di = c["door_iron"]
    for zs in di["straps_z"]:
        g.add_box((0.0, y_door_front - di["strap_t"] / 2 + 0.005, zs), (di["strap_w"], di["strap_t"], di["strap_h"]), slot=SLOT_ACCENT)
    vz = di["vstrap_z"]
    g.add_box((0.0, y_door_front - di["strap_t"] / 2 + 0.005, (vz[0] + vz[1]) / 2), (di["vstrap_w"], di["strap_t"], vz[1] - vz[0]), slot=SLOT_ACCENT)
    ring_r = 0.11; ring_cx, ring_cz = 0.0, 1.72; nring = 8
    for k in range(nring):
        a0 = 2 * math.pi * k / nring; a1 = 2 * math.pi * (k + 1) / nring
        p0 = (ring_cx + ring_r * math.cos(a0), y_door_front - 0.05, ring_cz + ring_r * math.sin(a0))
        p1 = (ring_cx + ring_r * math.cos(a1), y_door_front - 0.05, ring_cz + ring_r * math.sin(a1))
        g.add_cyl_between(p0, p1, 0.024, 6, cap0=True, cap1=True, slot=SLOT_ACCENT)
    objs["BeaconTower_Door_Iron"] = make_object("BeaconTower_Door_Iron", g, col, mats=mats, bevel=0.0, seed=SEED + 18)

    # ---- 柴棚
    sh = c["shed"]; x0, x1 = sh["x_inner"], sh["x_inner"] + sh["size_x"]; hw_y = sh["size_y"] / 2; g = Geo()
    z_hi = z_base + sh["height"]; z_lo = z_hi - sh["eave_drop"]
    ang = math.atan2(sh["eave_drop"], x1 - x0); cang, sang = math.cos(ang), math.sin(ang)
    def roof_under(xq): return z_hi - (xq - x0) * math.tan(ang) - (sh["plank_t"] / 2) / cang - 0.005
    for sx in (x0 + sh["post"] / 2 + 0.02, x1 - sh["post"] / 2 - 0.02):
        zt = roof_under(sx); hh = zt - z_base
        for sy in (-hw_y + sh["post"] / 2 + 0.02, hw_y - sh["post"] / 2 - 0.02):
            g.add_box((sx, sy, z_base + hh / 2), (sh["post"], sh["post"], hh), slot=SLOT_WOOD)
    for sy in (-1, 1):
        g.add_box(((x0 + x1) / 2, sy * (hw_y - sh["wall_t"] / 2), z_base + sh["wall_h"] / 2), (x1 - x0, sh["wall_t"], sh["wall_h"]), slot=SLOT_WOOD)
    z_beam = z_lo - 0.10 - sh["beam"] / 2
    for sy in (-1, 1):
        g.add_box(((x0 + x1) / 2, sy * (hw_y - 0.085), z_beam), (x1 - x0 + 0.12, sh["beam"], sh["beam"]), slot=SLOT_WOOD)
    npk = sh["planks"]; pw = (sh["size_y"] - (npk - 1) * sh["plank_gap"]) / npk
    rl = (x1 - x0) / cang
    for k in range(npk):
        yk = -hw_y + pw / 2 + k * (pw + sh["plank_gap"])
        cz = z_hi - (rl / 2) * sang - (sh["plank_t"] / 2) * cang + 0.012 * ((k % 2) * 2 - 1)
        g.add_box(((x0 + x1) / 2, yk, cz), (rl, pw, sh["plank_t"]), rot=Rot(ry=math.degrees(ang)), slot=SLOT_ROOF)
    objs["BeaconTower_Shed"] = make_object("BeaconTower_Shed", g, col, mats=mats, bevel=sh["bevel"], jitter=sh["jitter"], seed=SEED + 11)

    # ---- 柴堆
    g = Geo(); lr = sh["log_r"]; ll = sh["log_len"]
    xs = [x0 + 0.98 + i * (lr * 2.06) for i in range(3)]
    for x_ in xs:
        g.add_cyl_between((x_, -ll / 2, z_base + lr), (x_, ll / 2, z_base + lr), lr, 8, slot=SLOT_WOOD)
    for x_ in (xs[0] + lr, xs[1] + lr):
        g.add_cyl_between((x_, -ll / 2 * 0.92, z_base + lr * 2.75), (x_, ll / 2 * 0.92, z_base + lr * 2.75), lr, 8, slot=SLOT_WOOD)
    g.add_cyl_between((xs[1], -ll / 2 * 0.84, z_base + lr * 4.5), (xs[1], ll / 2 * 0.84, z_base + lr * 4.5), lr * 0.92, 8, slot=SLOT_WOOD)
    objs["BeaconTower_Woodpile"] = make_object("BeaconTower_Woodpile", g, col, mats=mats, jitter=0.008, seed=SEED + 12)

    # ---- 旗杆 + 三折旗帜
    fp = c["flagpole"]; fg = c["flag"]; px, py = 0.0, r_m; z_pole0 = z_top + mk["height"]
    g = Geo()
    g.add_cyl_between((px, py, z_pole0), (px, py, z_pole0 + fp["height"] - fp["knob_h"] * 0.6), fp["radius"], fp["segs"], slot=SLOT_WOOD)
    g.add_sphere(px, py, z_pole0 + fp["height"] - fp["knob_h"] * 0.45, fp["knob_r"], segs=8, rings=4, slot=SLOT_ACCENT)
    objs["BeaconTower_Flagpole"] = make_object("BeaconTower_Flagpole", g, col, mats=mats, jitter=fp["jitter"], seed=SEED + 13)

    g = Geo(); zt = z_pole0 + fp["height"] - fg["z_top_clear"]; zb = zt - fg["height"]; zm = (zt + zb) / 2
    seg_w = fg["width"] / fg["segments"]; pts = [(px + fp["radius"], py)]
    for yaw in fg["yaw_deg"]:
        a = math.radians(yaw); pts.append((pts[-1][0] + seg_w * math.cos(a), pts[-1][1] + seg_w * math.sin(a)))
    TH = 0.013                                                    # 旗面厚度 (封闭实体, 无非流形边)
    F = []; B = []
    for k, (x_, y_) in enumerate(pts):
        wave = fg["wave_amp"] * math.sin(math.pi * k / (len(pts) - 1))
        col_f = [(x_, y_ - wave * 0.6 - TH, zt), (x_, y_ - wave - TH, zm), (x_, y_ - wave * 0.4 - TH, zb)]
        col_b = [(x_, y_ - wave * 0.6 + TH, zt), (x_, y_ - wave + TH, zm), (x_, y_ - wave * 0.4 + TH, zb)]
        F.append(col_f); B.append(col_b)
    fv = []; fb = []
    for k in range(len(pts)):
        for r_ in range(3):
            fv.append(F[k][r_]); fb.append(B[k][r_])
    nP = len(pts)
    verts = fv + fb
    def fi(k, r_): return k * 3 + r_
    def bi(k, r_): return nP * 3 + k * 3 + r_
    faces = []
    for k in range(fg["segments"]):
        for r_ in range(2):
            faces.append((fi(k, r_), fi(k + 1, r_), fi(k + 1, r_ + 1), fi(k, r_ + 1)))          # 正面
            faces.append((bi(k, r_), bi(k, r_ + 1), bi(k + 1, r_ + 1), bi(k + 1, r_)))          # 背面
        faces.append((fi(k, 0), bi(k, 0), bi(k + 1, 0), fi(k + 1, 0)))                          # 上缘
        faces.append((fi(k, 2), fi(k + 1, 2), bi(k + 1, 2), bi(k, 2)))                          # 下缘
    for r_ in range(2):
        faces.append((fi(0, r_), fi(0, r_ + 1), bi(0, r_ + 1), bi(0, r_)))                      # 左端 (靠旗杆)
        faces.append((fi(nP - 1, r_), bi(nP - 1, r_), bi(nP - 1, r_ + 1), fi(nP - 1, r_ + 1)))  # 右端
    g.add(verts, faces, slot=SLOT_ACCENT)
    objs["BeaconTower_Flag"] = make_object("BeaconTower_Flag", g, col, mats=mats, recalc=True, seed=SEED + 14)

    # ---- SEAL_Fire: 圆形纹章 (盘 r=0.6) + 火焰轮廓浮雕 (凸多边形挤出), 总厚 0.05
    se = c["seal"]; org_s = (0.0, -(tower_r(se["z_center"]) + 0.03), se["z_center"])
    g = Geo()
    # 圆盘: 轴沿 Y, 中心在封印中心; 厚度 disc_t (y ∈ [-disc_t/2, +disc_t/2])
    g.add_cyl_between((0, se["disc_t"] / 2, 0), (0, -se["disc_t"] / 2, 0), se["radius"], se["segs"], cap0=True, cap1=True, slot=SLOT_SEAL)
    y_rel_back = -se["disc_t"] / 2 + 0.002
    for poly, depth in ((se["flame_main"], se["relief_main"]), (se["flame_left"], se["relief_tongue"]),
                        (se["flame_right"], se["relief_tongue"]), (se["flame_core"], se["relief_core"])):
        g.add_prism_xz(poly, y_rel_back, -se["disc_t"] / 2 - depth, slot=SLOT_SEAL, cap_back=True)
    g.shift(0.0, org_s[1], org_s[2])          # 局部坐标 -> 建筑空间 (原点=封印中心)
    objs["SEAL_Fire"] = make_object("SEAL_Fire", g, col, origin=org_s, mats=mats, recalc=True, seed=SEED + 15)

    # ---- PART_Brazier
    br = c["brazier"]; org_b = (0.0, 0.0, z_top); g = Geo()
    for i in range(br["legs"]):
        a = math.radians(90.0 + i * 360.0 / br["legs"])
        g.add_cyl_between((br["leg_ring_r"] * math.cos(a), br["leg_ring_r"] * math.sin(a), 0.0),
                          (br["leg_ring_r"] * math.cos(a), br["leg_ring_r"] * math.sin(a), br["leg_h"]), br["leg_r_bottom"], 8, r1=br["leg_r_top"], slot=SLOT_ACCENT)
    g.add_lathe(br["profile"], br["segs"], slot=SLOT_ACCENT); g.shift(0.0, 0.0, z_top)
    objs["PART_Brazier"] = make_object("PART_Brazier", g, col, origin=org_b, mats=mats, recalc=True, seed=SEED + 16)

    # ---- PART_Fuel
    fu = c["fuel"]; g = Geo(); z0f = 1.0; L = fu["log_len"]; r_ = fu["log_r"]
    g.add_cyl_between((-0.17, -L / 2, z0f + r_), (-0.17, L / 2, z0f + r_), r_, 8, slot=SLOT_WOOD)
    g.add_cyl_between((0.17, -L / 2, z0f + r_), (0.17, L / 2, z0f + r_), r_, 8, slot=SLOT_WOOD)
    g.add_cyl_between((-L * 0.42, 0.0, z0f + r_ * 2.72), (L * 0.42, 0.0, z0f + r_ * 2.72), r_, 8, slot=SLOT_WOOD)
    g.add_cyl_between((0.0, -L * 0.36, z0f + r_ * 4.3), (0.0, L * 0.36, z0f + r_ * 4.3), r_ * 0.88, 8, slot=SLOT_WOOD)
    lm = fu["lump"]
    g.add_box((-0.33, -0.14, z0f + 0.03), (lm, lm * 0.9, lm * 0.8), rot=Rot(0, 0, 25), slot=SLOT_ACCENT)
    g.add_box((0.31, 0.18, z0f + r_ * 2.3), (lm * 0.85, lm * 0.85, lm * 0.8), rot=Rot(18, 0, -22), slot=SLOT_ACCENT)
    g.add_box((0.05, -0.24, z0f + r_ * 3.8), (lm * 0.75, lm * 0.8, lm * 0.7), rot=Rot(0, 20, 40), slot=SLOT_ACCENT)
    g.shift(0.0, 0.0, z_top)
    objs["PART_Fuel"] = make_object("PART_Fuel", g, col, origin=org_b, mats=mats, recalc=True, seed=SEED + 17)
    jitter_mesh(objs["PART_Fuel"].data, fu["jitter"], SEED + 17)
    return objs

# ----------------------------------------------------------------------------- PART rotation test
def rotation_test(objs):
    print("\n=== PART 旋转测试 (绕原点 Z 轴转 30°, 再转回) ===")
    ok_all = True
    for name in ("PART_Brazier", "PART_Fuel"):
        ob = objs[name]; bpy.context.view_layer.update()
        P0 = [ob.matrix_world @ v.co for v in ob.data.vertices]; o0 = ob.location.copy()
        ob.rotation_euler = (0.0, 0.0, math.radians(30.0)); bpy.context.view_layer.update()
        P30 = [ob.matrix_world @ v.co for v in ob.data.vertices]
        moved = max((a - b).length for a, b in zip(P0, P30))
        t = ob.matrix_world.translation; origin_drift = math.hypot(t.x - o0.x, t.y - o0.y)
        ob.rotation_euler = (0.0, 0.0, 0.0); bpy.context.view_layer.update()
        P2 = [ob.matrix_world @ v.co for v in ob.data.vertices]
        drift = max((a - b).length for a, b in zip(P0, P2))
        ok = moved > 0.1 and origin_drift < 1e-5 and drift < 1e-6; ok_all &= ok
        print("  %-14s 原点=(%.2f,%.2f,%.2f)  30°时最大顶点位移=%.3f m  轴心漂移=%.2e m  转回后漂移=%.2e m  %s" %
              (name, o0.x, o0.y, o0.z, moved, origin_drift, drift, "PASS" if ok else "FAIL"))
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
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = fp; bpy.ops.render.render(write_still=True)
    print("  rendered:", fp, os.path.exists(fp)); return fp

# ----------------------------------------------------------------------------- overlay / anchors / collision (round 4)
def build_overlay(cols, mats):
    """污染覆盖层对象 (集合 BeaconTower_Overlay_Corrupt, 全部独立对象, 材质 M_Corrupt)"""
    c = CFG; col = cols["BeaconTower_Overlay_Corrupt"]; ov = c["overlay"]; bd = c["body"]; objs = {}
    pl = c["place"]
    def tower_r(z_rel):
        return bd["r_bottom"] + (bd["r_top"] - bd["r_bottom"]) * (z_rel - bd["z0"]) / bd["height"]
    zb_band = bd["z0"] + bd["height"] * c["band"]["z_frac"]

    # ---- OVERLAY_Vines_Tower: 5~6 条带粗细变化的扭曲藤蔓从基座缠上塔身
    vt = ov["vines_tower"]; g = Geo()
    nz_rng = np.random.default_rng(SEED + 101)
    for k, sp in enumerate(vt["specs"]):
        t = np.linspace(0.0, 1.0, vt["pts"])
        th0 = math.radians(sp["th0"])
        theta = th0 + sp["turns"] * 2 * math.pi * t + 0.16 * np.sin(2 * math.pi * 1.25 * t + k * 1.7)
        z = bd["z0"] + (sp["z1"] - bd["z0"]) * np.power(t, 0.92)
        rt = vt["tube_base"] * sp["rk"] * (0.50 + 0.72 * np.sin(math.pi * t) ** 0.8) * (1.0 - 0.42 * t) + 0.012 * np.sin(9.0 * t + k)
        off = vt["sides_embed"] * rt + vt["off_base"] + 0.020 * np.sin(11.0 * t + 2 * k) + 0.24 * np.exp(-((z - zb_band) / 0.5) ** 2)
        rad = tower_r(np.clip(z, bd["z0"], bd["z0"] + bd["height"])) + off
        pts = [(rad[i] * math.cos(theta[i]), rad[i] * math.sin(theta[i]), z[i]) for i in range(len(t))]
        # 根部: 从基座台面爬起 (2 个地面点)
        root_r0 = tower_r(bd["z0"]) + 0.95 + 0.25 * (k % 3); root_th = th0 - sp["turns"] * 0.25
        p_a = (root_r0 * math.cos(root_th), root_r0 * math.sin(root_th), 0.83)
        p_b = ((tower_r(bd["z0"]) + 0.45) * math.cos(th0 - 0.05 * np.sign(sp["turns"])), (tower_r(bd["z0"]) + 0.45) * math.sin(th0 - 0.05 * np.sign(sp["turns"])), 0.86)
        pts = [p_a, p_b] + pts
        radii = [rt[0] * 1.15, rt[0] * 0.95] + list(rt)
        g.add_tube(pts, radii, sides=vt["sides"], slot=SLOT_CORRUPT, twist=0.42 + 0.1 * k)
    objs["OVERLAY_Vines_Tower"] = make_object("OVERLAY_Vines_Tower", g, col, mats=mats, recalc=True, seed=SEED + 101)

    # ---- OVERLAY_Vines_Door: 根须封住正门, 盖住一部分门板
    vd = ov["vines_door"]; g = Geo()
    for k, sp in enumerate(vd["specs"]):
        t = np.linspace(0.0, 1.0, vd["pts"])
        x = sp["x0"] + (sp["x1"] - sp["x0"]) * t
        z = sp["z0"] + (sp["z1"] - sp["z0"]) * t + sp["wob"] * np.sin(2 * math.pi * sp["f"] * t + sp["ph"]) * np.sin(math.pi * t)
        rr = vd["tube_base"] * sp["rk"] * (0.55 + 0.65 * np.sin(math.pi * t) ** 0.7)
        # 两端嵌入石门/门框, 中段悬在门板前
        end_in = np.maximum(1.0 - S(t, 0.0, 0.14), 1.0 - S(1.0 - t, 0.0, 0.14))
        y = vd["y_front"] + 0.04 * np.sin(2 * math.pi * 1.4 * t + k) + vd["embed"] * end_in
        pts = [(x[i], y[i], z[i]) for i in range(len(t))]
        g.add_tube(pts, rr, sides=vd["sides"], slot=SLOT_CORRUPT, twist=0.5 + 0.12 * k)
    objs["OVERLAY_Vines_Door"] = make_object("OVERLAY_Vines_Door", g, col, mats=mats, recalc=True, seed=SEED + 102)

    # ---- OVERLAY_Crystals_Brazier: 火盆内黑紫色晶簇 (替代燃料堆位置)
    cr = ov["crystals"]; g = Geo(); z_br = c["brazier"]  # 火盆原点 z = 17.6 (局部)
    z_top = bd["z0"] + bd["height"] + c["platform"]["thickness"]; z_inner_bottom = z_top + 0.86
    for (bx, by, h, rr, tilt_deg) in cr["specs"]:
        tilt = math.radians(tilt_deg); rad_dir = math.atan2(by, bx) + 0.5
        base = (bx, by, z_inner_bottom + 0.03)
        tip = (bx + math.sin(tilt) * h * math.cos(rad_dir + 1.2), by + math.sin(tilt) * h * math.sin(rad_dir + 1.2), z_inner_bottom + 0.03 + math.cos(tilt) * h)
        g.add_crystal(base, tip, rr, sides=cr["sides"], slot=SLOT_CORRUPT)
    objs["OVERLAY_Crystals_Brazier"] = make_object("OVERLAY_Crystals_Brazier", g, col, mats=mats, recalc=True, seed=SEED + 103)

    # ---- OVERLAY_Thorns_Base: 基座上一层荆棘 (高 0.6~1.0) + 地面蔓延根须
    th = ov["thorns"]; g = Geo(); rng = np.random.default_rng(SEED + 104)
    for ang_deg in th["cluster_angles"]:
        a = math.radians(ang_deg)
        base_r = th["ring_r"] + rng.uniform(-0.22, 0.22)
        bx, by = base_r * math.cos(a), base_r * math.sin(a)
        nsp = th["spikes_per"]
        for j in range(nsp):
            if j == 0:
                h = rng.uniform(*th["h_range"]); lean = rng.uniform(0.18, 0.32); side = rng.uniform(-0.25, 0.25)
            else:
                h = rng.uniform(0.45, 0.75) * (th["h_range"][1]); lean = rng.uniform(0.28, 0.46); side = (0.42 if j % 2 else -0.42) * rng.uniform(0.7, 1.2)
            tx = bx + (lean * math.cos(a) - side * math.sin(a)) * h
            ty = by + (lean * math.sin(a) + side * math.cos(a)) * h
            tz = th["z_ground"] + h * rng.uniform(0.92, 1.0)
            g.add_spike((bx + rng.uniform(-0.12, 0.12), by + rng.uniform(-0.12, 0.12), th["z_ground"] - 0.02), (tx, ty, tz),
                        th["spike_r"] * (1.0 if j == 0 else 0.72), sides=4, slot=SLOT_CORRUPT, cap_base=True)
    # 地面蔓延根须 (沿基座台面, 避开柴棚方向 -26°..26°)
    arcs = [(36.0, 150.0), (154.0, 252.0), (262.0, 326.0)]
    for i, (a0, a1) in enumerate(arcs[:th["roots"]]):
        tt = np.linspace(0.0, 1.0, th["root_pts"])
        ang = np.radians(a0 + (a1 - a0) * tt)
        rr_ = th["ring_r"] + 0.18 * np.sin(2 * math.pi * 1.6 * tt + i)
        rad_t = 0.055 + 0.035 * np.sin(math.pi * tt)
        pts = [(rr_[j] * math.cos(ang[j]), rr_[j] * math.sin(ang[j]), th["z_ground"] + 0.03 + 0.05 * np.sin(math.pi * tt[j]) * (1 if j % 2 else 0.6)) for j in range(len(tt))]
        g.add_tube(pts, rad_t, sides=th["root_sides"], slot=SLOT_CORRUPT, twist=0.5)
    objs["OVERLAY_Thorns_Base"] = make_object("OVERLAY_Thorns_Base", g, col, mats=mats, recalc=True, seed=SEED + 104)
    return objs

def paint_overlay(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    cdk = COL["corrupt"]; cbr = COL["corrupt_bright"]; clt = COL["corrupt_light"]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; fh = facet_rng(A["npoly"], SEED + 77 + (len(name) * 13), 1.0)[A["lf"]]
        x, y, z = wco[:, 0], wco[:, 1], wco[:, 2]; dx, dy = x - cx, y - cy
        theta = np.arctan2(dy, dx); sd = SEED + sum(ord(ch) for ch in name)
        if name == "OVERLAY_Crystals_Brazier":
            zr = (z - (zg + 17.6 + 0.86)) / 0.72          # 0=盆内底部, ~1=晶尖
            t = np.clip(zr, 0.0, 1.0)
            base = mixc(cbr, clt, t * 0.85)
            s = 0.86 + 0.16 * fh + 0.10 * vnoise(wco, 3.0, sd) + 0.12 * t
            rgb = base * s[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif "Vines" in name or "Thorns" in name:
            # 藤蔓/荆棘: 深紫黑为主, 局部亮紫点缀 (靠上/靠外受光面与噪声斑块)
            n1 = vnoise(wco, 0.9, sd); n2 = vnoise(wco, 2.6, sd + 1)
            s = 0.80 + 0.18 * n1 + 0.10 * n2 + 0.10 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1)
            if name == "OVERLAY_Thorns_Base":
                s += 0.16 * S(z - (zg + 0.8), 0.0, 0.9)     # 刺尖略亮
            else:
                s += 0.10 * S(z - zg, 2.0, 14.0)
            br = np.clip((s - 0.90) / 0.42, 0.0, 1.0)       # 高光/斑点处过渡到亮紫 (#6A4C93 局部点缀)
            blush = np.clip(0.5 + 0.5 * vnoise(wco, 1.8, sd + 5) - 0.30, 0.0, 1.0) * 0.50
            tcol = np.clip(br * 0.40 + blush * br, 0.0, 1.0)
            base = mixc(cdk, cbr, tcol)
            rgb = base * (0.70 + 0.26 * s)[:, None]
            hi = np.clip((tcol - 0.40) / 0.40, 0, 1)[:, None] * 0.30
            rgb = rgb * (1 - hi) + (cbr * 1.35)[None, :] * hi
            set_colors(ob, np.clip(rgb, 0, 1.2))
        else:
            set_colors(ob, np.ones((A["nl"], 3), np.float32) * cdk)
    return True

def build_anchors(cols, mats):
    """锚点: Plain Axes 空物体, 大小 0.5; 位置相对建筑地面中心 (20,115,60)"""
    c = CFG; col = cols["BeaconTower_Anchors"]; pl = c["place"]; bd = c["body"]
    def tower_r(z_rel):
        return bd["r_bottom"] + (bd["r_top"] - bd["r_bottom"]) * (z_rel - bd["z0"]) / bd["height"]
    z_top = bd["z0"] + bd["height"] + c["platform"]["thickness"]          # 17.6
    y_door_front = -(bd["r_bottom"] - c["door"]["recess"])                 # -2.96
    y_seal = -(tower_r(c["seal"]["z_center"]) + 0.03)                      # -2.87
    defs = [
        ("ANCHOR_seal", (0.0, y_seal, c["seal"]["z_center"]), None),                  # 朝向 -Y (局部 -Y = 世界 -Y, 旋转 0)
        ("ANCHOR_flame", (0.0, 0.0, z_top + c["brazier"]["height"] / 2 + 0.5), None), # 火盆中心上方 0.5m
        ("ANCHOR_door_enter", (0.0, y_door_front - 1.5, 0.0), None),                  # 门前 1.5m, 地面高度
        ("ANCHOR_top_cam", (-4.6, -4.6, z_top + 1.6), "look_tower"),                  # 塔顶外侧, 朝向塔顶中心
    ]
    objs = {}
    for name, loc_l, mode in defs:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors"]["size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        if mode == "look_tower":
            target = Vector((pl[0], pl[1], pl[2] + 13.5))
            ob.rotation_euler = (target - Vector(ob.location)).to_track_quat('-Z', 'Y').to_euler()
        objs[name] = ob
    return objs

def build_collision(cols):
    """碰撞代理: 简单盒体/圆柱, 命名 COL_, 线框显示, 不渲染; 无材质(仅 UV+Col)"""
    c = CFG; col = cols["BeaconTower_Collision"]; bd = c["body"]; objs = {}
    grey = COL["stone_shade"]
    def finish(ob):
        me = ob.data; make_uv(me)
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = grey
        attr.data.foreach_set("color", rgba.ravel())
        ob.display_type = 'WIRE'; ob.hide_render = True
        return ob
    g = Geo(); g.add_frustum(0, 0, bd["z0"], bd["z0"] + bd["height"], bd["r_bottom"], bd["r_top"], c["collision"]["tower_segs"])
    objs["COL_Tower"] = finish(make_object("COL_Tower", g, col, mats=None, recalc=True))
    g = Geo(); b = c["base"]; g.add_frustum(0, 0, 0.0, b["height"], b["radius"], b["radius"], c["collision"]["base_segs"])
    objs["COL_Base"] = finish(make_object("COL_Base", g, col, mats=None, recalc=True))
    sh = c["shed"]; g = Geo()
    x0, x1 = sh["x_inner"], sh["x_inner"] + sh["size_x"]; z0, z1 = b["height"], b["height"] + sh["height"]
    g.add_box(((x0 + x1) / 2, 0.0, (z0 + z1) / 2), (x1 - x0, sh["size_y"], z1 - z0))
    objs["COL_Shed"] = finish(make_object("COL_Shed", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs

# ----------------------------------------------------------------------------- report
def report(objs, ov_objs, anchors, col_objs, files, rot_ok):
    c = CFG; pl = c["place"]
    def bbox_ob(ob):
        mn, mx = bbox_world(ob); return mn, mx
    print("\n=== 对象列表 (集合 BeaconTower, 第 4 轮) ===")
    total_tris = 0; rows = []; mats_used = set()
    for ob in bpy.data.collections["BeaconTower"].objects:
        mn, mx = bbox_ob(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-24s tris=%4d  z:[%6.2f,%6.2f]  mats=%s  Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(m.replace("M_", "") for m in obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    ov_tris = 0
    print("\n=== 污染覆盖层 (集合 BeaconTower_Overlay_Corrupt) ===")
    for ob in bpy.data.collections["BeaconTower_Overlay_Corrupt"].objects:
        mn, mx = bbox_ob(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); ov_tris += tr
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-24s tris=%4d  z:[%6.2f,%6.2f]  mats=%s  Col=%s  UV=%d  (独立对象=%s)" %
              (ob.name, tr, mn.z, mx.z, ",".join(obm), "Y" if ob.data.color_attributes.get("Col") is not None else "N",
               len(ob.data.uv_layers), ob.users_collection[0].name == "BeaconTower_Overlay_Corrupt"))
    print("\n=== 锚点 (集合 BeaconTower_Anchors, Empty/Plain Axes, size %.1f) ===" % c["anchors"]["size"])
    for ob in bpy.data.collections["BeaconTower_Anchors"].objects:
        rot = [round(math.degrees(a), 1) for a in ob.rotation_euler]
        print("  %-20s type=%s display=%s size=%.1f loc=(%.2f, %.2f, %.2f) rot_deg=%s  (相对建筑地面中心: %.2f, %.2f, %.2f)" %
              (ob.name, ob.type, ob.empty_display_type, ob.empty_display_size, *ob.location, rot,
               ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2]))
    print("\n=== 碰撞代理 (集合 BeaconTower_Collision, 线框, 不渲染) ===")
    col_tris = 0
    for ob in bpy.data.collections["BeaconTower_Collision"].objects:
        mn, mx = bbox_ob(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); col_tris += tr
        print("  %-12s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]  mats=%d Col=%s" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z,
               len(ob.data.materials), "Y" if ob.data.color_attributes.get("Col") is not None else "N"))
    print("\n放置: CFG['place']=(%.1f,%.1f,%.1f) | 建筑包围盒(本体) X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("本体三角面: %d / 6000 (余量 %d) | 覆盖层三角面: %d / 2000 (余量 %d) | 碰撞代理(不计): %d" %
          (total_tris, 6000 - total_tris, ov_tris, 2000 - ov_tris, col_tris))
    print("本资产材质 %d 个: %s | 对象: 本体 %d + 覆盖层 %d + 锚点 %d + 碰撞 %d | PART 旋转测试: %s" %
          (len(mats_used), sorted(mats_used), len(rows), len(ov_objs), len(anchors), len(col_objs), "PASS" if rot_ok else "FAIL"))
    print("\n=== 材质检查 ===")
    for mname in ("M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt"):
        m = bpy.data.materials.get(mname)
        if not m: print("  %s MISSING" % mname); continue
        b = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        vc = next((n for n in m.node_tree.nodes if n.type == 'VERTEX_COLOR'), None)
        linked = vc is not None and any(l.to_node == b and l.to_socket.name == "Base Color" for l in m.node_tree.links)
        em = b.inputs["Emission Strength"].default_value if "Emission Strength" in b.inputs else None
        print("  %-9s BaseColor<-Col:%s roughness=%.2f metallic=%.2f emission_strength=%s" %
              (mname, "Y" if linked else "N", b.inputs["Roughness"].default_value, b.inputs["Metallic"].default_value, em))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))

def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    clean(); cols = get_collections(); mats = get_materials()
    objs = build(cols, mats)
    bpy.context.view_layer.update(); paint_all(objs)
    ov_objs = build_overlay(cols, mats); paint_overlay(ov_objs)
    anchors = build_anchors(cols, mats)
    col_objs = build_collision(cols)
    bpy.context.view_layer.update()
    rot_ok = rotation_test(objs)
    cam = setup_preview_rig()
    pl = c["place"]
    def rel(p): return (p[0] + pl[0], p[1] + pl[1], p[2] + pl[2])
    col_ov = cols["BeaconTower_Overlay_Corrupt"]
    files = []
    std_views = [
        ("front", rel((0.0, -54.0, 12.6)), rel((0.0, 0.0, 10.6)), 50, (1024, 1024), None),
        ("side", rel((54.0, 0.0, 12.6)), rel((0.0, 0.0, 10.6)), 50, (1024, 1024), None),
        ("three_quarter", rel((32.0, -38.0, 20.0)), rel((0.0, 0.0, 10.0)), 46, (1024, 1024), None),
        ("top", rel((0.0, 0.0, 42.0)), rel((0.0, 0.0, 0.0)), 50, (1024, 1024), (0.0, 0.0, 0.0)),
    ]
    # ---- 干净状态 (隐藏覆盖层)
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    # ---- 被污染状态 (显示覆盖层)
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    # ---- 污染细节特写
    for vname, loc, tgt, lens, res in [
        ("r4_detail_corrupt_door", rel((2.6, -11.0, 3.6)), rel((0.0, -3.0, 2.5)), 42, (1024, 1024)),
        ("r4_detail_corrupt_brazier", rel((4.0, -6.5, 26.5)), rel((0.0, 0.0, 18.3)), 45, (1024, 1024)),
        ("r4_detail_corrupt_base", rel((-8.8, -11.5, 5.6)), rel((-0.3, -0.8, 3.4)), 35, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    # ---- 放置验证图 (显示地形, 污染状态)
    files.append(lp.placed_terrain_shot(bpy.context.scene, cam, c["asset"], rel((22.0, -78.0, 20.0)), rel((0.0, 0.0, 9.0)), 55, os.path.join(PREVIEW_DIR, "%s_r4_placed_on_terrain.png" % c["asset"])))
    for ob in col_objs.values(): ob.hide_render = True; ob.display_type = 'WIRE'
    bpy.context.view_layer.update()
    report(objs, ov_objs, anchors, col_objs, files, rot_ok)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))

if __name__ == "__main__":
    main()

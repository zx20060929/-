# -*- coding: utf-8 -*-
# 《三塔之村》风车磨坊 (Windmill) —— 第 2 轮: 细节与可动部件
# 第 3 轮: 顶点色材质加强 (M_Stone/M_Wood/M_Roof/M_Accent/M_Seal, 基础色取自 Col, 粗糙度 0.9, 金属度 0)
# 第 4 轮: 污染覆盖层 (M_Corrupt: OVERLAY_Roots_Blades/Roots_Tower/Roots_Door/Crystals_Base, <=2000 面)
# + 锚点 ANCHOR_ (Empty) + 碰撞代理 COL_ (线框, 不渲染) + 干净/污染预览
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
    asset="Windmill", round=4, seed=SEED,
    materials=dict(roughness=0.9, metallic=0.0, seal_emission_strength=0.0),
    place=(-45.0, 25.0, 12.0),                 # 地形 windmill 平台, 正门朝 -Y
    collections=["Windmill", "Windmill_Overlay_Corrupt", "Windmill_Collision", "Windmill_Anchors"],
    # ---------------- 尺寸 (米)
    base=dict(radius_bottom=4.0, radius_top=3.80, height=1.2, segs=20, bevel=0.05, jitter=0.012),
    tower=dict(r_bottom=3.5, r_top=2.30, z0=1.2, height=9.8, segs=16, bevel=0.05, jitter=0.03),
    band=dict(z_frac=0.5, height=0.35, protrude=0.14, segs=16, bevel=0.045, jitter=0.006),
    cap=dict(radius=2.6, height=3.0, top_r=0.05, segs=16, eave_r=2.72, eave_h=0.20, eave_z0=-0.06,
             battens=12, batten_w=0.11, batten_h=0.05, batten_z0=0.20, batten_z1=2.55,
             finial_post_h=0.42, finial_ball_r=0.15, bevel=0.03, jitter=0.008),
    tailpole=dict(length=5.0, attach_z=0.6, attach_y=2.05, descend_deg=38.0, sect=(0.24, 0.26), brackets=2),
    ladder=dict(t0=1.45, t1=4.85, rail_x=0.27, rail_t=0.07, rail_h=0.09, rung_step=0.42, rung_w=0.56, rung_t=0.065, offset=0.26),
    # 帆面平面局部 y=-2.40 (距塔轴 3.90m): 全高度(下帆最低点 z≈3.2, 塔身此处半径≈3.35m)与塔身/风帽/门框都留 >0.2m 间隙
    blades=dict(count=4, length=9.0, width=2.0, stock_from=0.30, stock_w=0.26, stock_d=0.24, stock_y=-2.39,
                sail_u0=1.20, sail_u1=9.00, sail_tip_w=1.50, sail_frame_y=-2.455, cross_bars=12, long_ribs=3,
                rail_w=0.090, rail_d=0.075, cross_w=0.060, cross_d=0.062, rib_w=0.055, rib_d=0.048, rib_fr=[0.25, 0.50, 0.75],
                # 帆布绷在木格栅【后面】(+Y 方向): 4 片都有可见的木框+格栅, 带帆布的两片从格栅后透出布面, 另两片镂空+根部帆布卷
                canvas_on=[0, 1], canvas_u0=1.26, canvas_u1=8.95, canvas_v_inset=0.05, canvas_y=-2.402, canvas_t=0.024,
                canvas_bulge=0.072, canvas_wave=0.034, canvas_nu=7, canvas_nv=3, lashings=4, lash_r=0.030,
                roll_u=1.16, roll_v=(0.24, 1.70), roll_r=0.115, roll_y=-2.39, roll_bands=2,
                hub_r=0.55, hub_len=0.90, hub_segs=12, nose_r=0.30, nose_len=0.24, nose_segs=10,
                axle_r=0.15, axle_y0=-0.42, axle_y1=-2.25, collar_r=0.37, collar_y0=-2.22, collar_y1=-2.54,
                strap_u=0.98, bevel=0.03, jitter=0.008, rest_angle_deg=45.0),   # 静止姿态转 45° (X 形), 下方两臂错开门与封印
    hub=dict(y=-1.5, z=12.5),
    door=dict(width=1.6, height=2.4, thickness=0.28, recess=0.04, segs=14, bevel=0.03, jitter=0.01),
    door_frame=dict(ring_outer=1.10, ring_inner=0.80, depth=0.26, protrude=0.16, voussoirs=5, bevel=0.035, jitter=0.012),
    door_iron=dict(straps_z=[1.95, 2.60], strap_h=0.13, strap_t=0.035, strap_w=1.62, vstrap_z=(1.35, 2.72), vstrap_w=0.11),
    stairdoor=dict(width=0.9, height=1.8, thickness=0.26, segs=10, bevel=0.03, jitter=0.008, hinges_z=[5.92, 6.72]),
    stairs=dict(count=12, landing_z=5.5, landing=(2.75, 4.25), landing_w=1.30, landing_t=0.14, tread=0.30, width=1.2,
                rail_y=0.64, rail_top=0.85, rail_w=0.08, rail_h=0.11, post=0.075, bevel=0.03, jitter=0.01),
    windows=dict(w=0.70, h=0.90, recess=0.15, cut_out=0.12, placements=[(200.0, 4.4), (320.0, 7.2), (80.0, 8.3)]),
    # 风之封印: 圆形纹章 r=0.6, 总厚 0.05 = 底盘 0.020 + 三道向内旋涡弧线浮雕 0.030; 中心小圆点
    seal=dict(radius=0.6, disc_t=0.020, ribbon_t=0.030, z_center=4.9, segs=14, arcs=3, arc_segs=5, sweep_deg=205.0,
              r_outer=0.490, r_inner=0.150, w_outer=0.105, w_inner=0.060, dot_r=0.115, dot_h=0.030, dot_segs=6, rot_deg=90.0),
    props=dict(
        sacks=[("PROP_Sack_01", (-1.72, -4.30, 0.00), 20.0, (0.56, 0.40, 0.42), 0.0, 0.0),
               ("PROP_Sack_02", (-2.38, -4.02, 0.00), -35.0, (0.54, 0.40, 0.40), 0.0, 0.0),
               ("PROP_Sack_03", (-1.98, -4.16, 0.36), 8.0, (0.50, 0.36, 0.36), 4.0, -6.0),
               ("PROP_Sack_04", (1.62, -4.42, 0.00), 62.0, (0.56, 0.40, 0.42), 0.0, 0.0)],
        barrel=dict(h=0.85, r_end=0.26, r_mid=0.32, segs=8, places=[("PROP_Barrel_01", (2.55, -3.55, 0.0), 0.0), ("PROP_Barrel_02", (-3.42, -2.62, 0.0), 35.0)]),
        millstone=dict(r_outer=0.55, r_hole=0.09, thick=0.16, segs=14, pos=(-1.55, -4.36, 0.57), yaw=-24.0),
        cart=dict(bed=(1.10, 0.62, 0.07), bed_z=0.42, wheel_r=0.28, wheel_t=0.07, wheel_segs=8, wheel_y=0.38, shaft_len=0.80, pos=(6.15, -2.75, 0.0), yaw=-32.0),
    ),
    # ---------------- 第 4 轮: 污染覆盖层 (M_Corrupt), 锚点, 碰撞代理
    overlay=dict(
        roots_blades=dict(arms=4, sides=4, tube_r=0.105, long_r=0.072,
                          # 每条叶臂外侧 1/3 缠成根团 + 中段一道捆缚; 每道横根 (u 位置, 摆动幅, 相位)
                          trans=[(3.05, 0.30, 0.0), (6.35, 0.46, 0.7), (7.25, 0.50, 2.6), (8.15, 0.40, 4.1)],
                          trans_pts=5, long_pts=7, long_u=(0.95, 8.70),
                          long_v_frac=(0.70, 0.20, 1.85), y_front=-0.065, end_wrap=0.155, end_in=0.13),
        roots_tower=dict(count=6, pts=9, sides=4, tube_base=0.135, off_base=0.055, sides_embed=0.36,
                         specs=[  # (起始角度°, 绕塔圈数, 顶端高度, 粗细系数)
                             dict(th0=318.0, turns=0.22, z1=8.6, rk=1.00),
                             dict(th0=128.0, turns=-0.24, z1=9.4, rk=0.93),
                             dict(th0=62.0, turns=0.20, z1=7.0, rk=0.84),
                             dict(th0=172.0, turns=-0.26, z1=9.9, rk=0.96),
                             dict(th0=214.0, turns=0.24, z1=6.2, rk=0.80),
                             dict(th0=6.0, turns=-0.16, z1=5.0, rk=0.74),
                         ]),
        roots_door=dict(pts=6, sides=4, y_front=-3.74, embed=0.26, tube_base=0.090, end_frac=0.14,
                        specs=[dict(x0=-0.95, x1=0.90, z0=1.36, z1=3.34, wob=0.16, f=1.15, ph=0.0, rk=1.00),
                               dict(x0=0.92, x1=-0.78, z0=1.46, z1=3.20, wob=0.15, f=1.05, ph=1.2, rk=0.92),
                               dict(x0=-0.82, x1=0.86, z0=2.74, z1=2.96, wob=0.22, f=0.9, ph=2.1, rk=0.84),
                               dict(x0=-0.60, x1=0.56, z0=1.32, z1=2.18, wob=0.13, f=1.3, ph=0.6, rk=0.78)]),
        crystals=dict(sides=4, clusters=[(38.0, 5), (142.0, 5), (218.0, 5), (322.0, 5)],
                      ring_r=3.655, z_base=1.175, h_range=(0.26, 0.60), r_range=(0.045, 0.085)),
    ),
    # 锚点/碰撞命名: 同工程中已存在烽火塔的 ANCHOR_seal / ANCHOR_door_enter / COL_Tower, 为避免 .001 重复后缀, 风车用资产名区分
    anchors=dict(order=["ANCHOR_Windmill_seal", "ANCHOR_blade_hub", "ANCHOR_Windmill_door_enter", "ANCHOR_fx_flour"], size=0.5),
    collision=dict(tower_segs=10,
                   stairs=dict(x0=2.75, x1=7.85, y0=-0.66, y1=0.66, z0=0.0, z1=5.5),
                   props=[("COL_Props_West", (-2.38, -3.47, 0.0), (2.76, 2.38, 1.12)),
                          ("COL_Props_East", (2.10, -3.99, 0.0), (1.58, 1.55, 0.85)),
                          ("COL_Props_Cart", (6.49, -2.96, 0.0), (2.09, 1.77, 0.71))]),
    preview=dict(clay="#D9D2BE"),
    far_view=dict(distance=80.0, width=512, height=512, lens=30, sky="#BFD3EA"),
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
    def add_lathe(self, profile, segs, cx=0.0, cy=0.0, slot=0, y_axis=False):
        """旋转体: profile=[(r,z)]; y_axis=False 绕 Z 轴 (cx,cy 为轴心); 所有 r=0 端自动成单点;
        首尾点相同 => 视为封闭环 (如圆环), 首尾环共用顶点 (流形, 无重复接缝)"""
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
    def add_sphere(self, cx, cy, cz, r, segs=8, rings=4, slot=0):
        self.add_lathe([(r * math.sin(math.pi * k / rings), cz - r * math.cos(math.pi * k / rings)) for k in range(rings + 1)], segs, cx, cy, slot)
    def add_ring_disc(self, center, axis, r_outer, r_inner, thick, segs=12, slot=0):
        """带中心孔的圆盘 (石磨盘): axis 法线方向; 用两圈顶点+前后盖+内外壁"""
        c = Vector(center); n = Vector(axis).normalized()
        ref = Vector((0, 0, 1)) if abs(n.z) < 0.9 else Vector((1, 0, 0))
        u = n.cross(ref).normalized(); w = n.cross(u).normalized()
        def ring(r, off):
            return [tuple(c + n * off + u * (r * math.cos(2 * math.pi * k / segs)) + w * (r * math.sin(2 * math.pi * k / segs))) for k in range(segs)]
        verts = ring(r_outer, thick / 2) + ring(r_inner, thick / 2) + ring(r_outer, -thick / 2) + ring(r_inner, -thick / 2)
        F = []
        for k in range(segs):
            j = (k + 1) % segs
            F.append((k, j, segs + j, segs + k))                          # 前环面
            F.append((2 * segs + k, 3 * segs + k, 3 * segs + j, 2 * segs + j))  # 后环面
            F.append((k, 2 * segs + k, 2 * segs + j, j))                  # 外壁
            F.append((segs + k, segs + j, 3 * segs + j, 3 * segs + k))    # 内孔壁
        self.add(verts, F, slot)
    def add_tube(self, pts, radii, sides=4, slot=0, cap_tip=True, cap_start=True, twist=0.35):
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
    def add_crystal(self, base, tip, r, sides=4, slot=0, shoulder=0.70):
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
    def add_bar3d(self, p0, p1, w, h, slot=0):
        """在任意方向上放矩形截面杆: w 沿 in-plane 横向, h 沿 y (深度)"""
        self.add_box(tuple((Vector(p0) + Vector(p1)) / 2), (abs((Vector(p1) - Vector(p0)).length), w, h), rot=(Vector(p1) - Vector(p0)).to_track_quat('X', 'Z').to_matrix(), slot=slot) if False else None
    def add_bar_xz(self, R, T, org, y, u0, v0, u1, v1, w_in, depth, slot=0):
        """风车帆平面 (XZ, 法线 Y) 内的杆件: 由 (u,v) 到 (u,v), w_in=面内宽度, depth=Y 向厚度"""
        du, dv = u1 - u0, v1 - v0; L = math.hypot(du, dv)
        if L < 1e-9: return
        D = R * (du / L) + T * (dv / L); E = R * (-dv / L) + T * (du / L)
        mid = Vector(org) + R * ((u0 + u1) / 2) + T * ((v0 + v1) / 2) + Vector((0, y, 0))
        Y = Vector((0, 1, 0))
        verts = []
        for sy in (-depth / 2, depth / 2):
            for se, sd in ((-w_in / 2, -L / 2), (w_in / 2, -L / 2), (w_in / 2, L / 2), (-w_in / 2, L / 2)):
                p = mid + E * se + D * sd + Y * sy; verts.append(tuple(p))
        faces = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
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
    wood_cut="#C9A06B", metal="#6B6F73", metal_light="#959A9E", metal_dark="#44474B", soot="#3B3739", canvas="#EFE6D0", canvas_shade="#CFC3A6",
    canvas_dark="#A6987A", sack="#E4D8BC", sack_shade="#BFAE8C", millstone="#B9B2A2", millstone_dark="#8E8779", window_dark="#2F2C3A",
    seal_wind="#2E9C8B", seal_wind_light="#7ADBC8", seal_wind_dark="#1B665C", seal_wind_core="#C8F2E8",
    corrupt="#3A2A4F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB",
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
    small = np.clip(1.0 - (area - 0.0015) / 0.012, 0.0, 1.0)
    s_ += 0.10 * small * (1.0 - np.clip(nrm[:, 2] * 0.9, 0, 1) * 0.5)
    s_ *= 1.0 - bottom_dark * (1.0 - S(z - zbase, 0.0, bottom_h))
    s_ = np.clip(s_, 0.40, 1.25)
    rgb = mixc(COL["stone_shade"], COL["stone"], (s_ - 0.64) / 0.40)
    hi = np.clip((s_ - 1.08) / 0.17, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["stone_light"][None, :] * hi
    rgb = warm_cool(rgb, s_)
    if moss_h > 0:
        blot = 0.5 + 0.5 * vnoise(wco, 0.85, sd + 5)
        mw = np.clip(S(zbase + moss_h - z, 0.0, moss_h) * (0.35 + 0.90 * blot), 0, 1) * 0.62
        moss_col = COL["moss"][None, :] * (0.78 + 0.16 * (0.5 + 0.5 * n_mid))[:, None]
        rgb = rgb * (1 - mw[:, None]) + moss_col * mw[:, None]
    return rgb

def bake_bevel_geo(geo, width, angle_deg=30.0, slot=0):
    """对一小块 Geo 做倒角并返回新的 Geo (用于同一对象中只倒角部分几何)"""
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
    for mname in ("M_Preview_Blockout", "M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt"):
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
        SLOT_SEAL: make_material("M_Seal", emission_hex="#2E9C8B", emission_strength=CFG["materials"]["seal_emission_strength"]),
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

# ----------------------------------------------------------------------------- build
def build(cols, mats):
    c = CFG; col = cols[c["asset"]]
    objs = {}
    b = c["base"]; tw = c["tower"]
    def tower_r(z): return tw["r_bottom"] + (tw["r_top"] - tw["r_bottom"]) * (z - tw["z0"]) / tw["height"]
    z_top = tw["z0"] + tw["height"]

    # ---- 石基
    g = Geo(); g.add_frustum(0, 0, 0.0, b["height"], b["radius_bottom"], b["radius_top"], b["segs"], slot=SLOT_STONE)
    objs["Windmill_Base"] = make_object("Windmill_Base", g, col, mats=mats, bevel=b["bevel"], jitter=b["jitter"], seed=SEED + 1)

    # ---- 塔身 + 3 个布尔窗槽 (凹进 0.15)
    g = Geo(); g.add_frustum(0, 0, tw["z0"], z_top, tw["r_bottom"], tw["r_top"], tw["segs"], slot=SLOT_STONE)
    tower = make_object("Windmill_Tower", g, col, mats=mats, bevel=tw["bevel"], jitter=tw["jitter"], seed=SEED + 2)
    wn = c["windows"]; gc = Geo()
    for ang_deg, zc in wn["placements"]:
        a = math.radians(ang_deg); rad = tower_r(zc) - wn["recess"] + (wn["recess"] + wn["cut_out"]) / 2
        gc.add_box((rad * math.cos(a), rad * math.sin(a), zc), (wn["recess"] + wn["cut_out"], wn["w"], wn["h"]), rot=Rot(rz=ang_deg), slot=SLOT_STONE)
    boolean_cut(tower, gc); make_uv(tower.data); objs["Windmill_Tower"] = tower

    # ---- 中间石带
    g = Geo(); bn = c["band"]; zb = tw["z0"] + tw["height"] * bn["z_frac"]; z0b, z1b = zb - bn["height"] / 2, zb + bn["height"] / 2
    g.add_frustum(0, 0, z0b, z1b, tower_r(z0b) + bn["protrude"], tower_r(z1b) + bn["protrude"], bn["segs"], slot=SLOT_STONE)
    objs["Windmill_StoneBand"] = make_object("Windmill_StoneBand", g, col, mats=mats, bevel=bn["bevel"], jitter=bn["jitter"], seed=SEED + 3)

    # ---- 正门石拱框 (5 块拱石 + 2 门柱)
    df = c["door_frame"]; d = c["door"]; g = Geo()
    w, h, t = d["width"], d["height"], d["thickness"]
    R_mid = (df["ring_outer"] + df["ring_inner"]) / 2; z_base = tw["z0"]; z_spring = z_base + h - w / 2
    y_frame = -(tw["r_bottom"] + df["protrude"]) + df["depth"] / 2
    nv = df["voussoirs"]; vspan = 180.0 / nv
    for k in range(nv):
        phi = vspan * (k + 0.5); px = R_mid * math.cos(math.radians(phi)); pz = z_spring + R_mid * math.sin(math.radians(phi))
        sx = 2 * R_mid * math.sin(math.radians(vspan / 2)) + 0.03
        g.add_box((px, y_frame, pz), (sx, df["depth"], df["ring_outer"] - df["ring_inner"]), rot=Rot(ry=90.0 - phi), slot=SLOT_STONE)
    jc = (df["ring_outer"] + df["ring_inner"]) / 2 + 0.005; jw = df["ring_outer"] - df["ring_inner"] + 0.01
    for sgn in (-1, 1):
        g.add_box((sgn * jc, y_frame, (z_base + z_spring + 0.10) / 2), (jw, df["depth"], z_spring + 0.10 - z_base), slot=SLOT_STONE)
    objs["Windmill_DoorFrame"] = make_object("Windmill_DoorFrame", g, col, mats=mats, bevel=df["bevel"], jitter=df["jitter"], seed=SEED + 4)

    # ---- 木门 (略后退进石框) + 铁条门环
    g = Geo(); arch_r = w / 2
    y_door_front = -(tw["r_bottom"] - d["recess"]); yc = y_door_front + t / 2
    g.add_box((0.0, yc, (z_base + z_spring) / 2), (w, t, z_spring - z_base), slot=SLOT_WOOD)
    g.add_cyl_between((0, yc - t / 2, z_spring), (0, yc + t / 2, z_spring), arch_r, d["segs"], slot=SLOT_WOOD)
    objs["Windmill_Door"] = make_object("Windmill_Door", g, col, mats=mats, bevel=d["bevel"], jitter=d["jitter"], seed=SEED + 5)

    g = Geo(); di = c["door_iron"]
    for zs in di["straps_z"]:
        g.add_box((0.0, y_door_front - di["strap_t"] / 2 + 0.004, zs), (di["strap_w"], di["strap_t"], di["strap_h"]), slot=SLOT_ACCENT)
    vz = di["vstrap_z"]
    g.add_box((0.0, y_door_front - di["strap_t"] / 2 + 0.004, (vz[0] + vz[1]) / 2), (di["vstrap_w"], di["strap_t"], vz[1] - vz[0]), slot=SLOT_ACCENT)
    # 门环: 车削圆环 (8 段, 矩形截面, 封闭流形) 绕 Z 生成后转到 XZ 面
    ring_r = 0.11; ring_tr = 0.024; ring_cz = 2.28
    gr = Geo()
    gr.add_lathe([(ring_r - ring_tr, -ring_tr), (ring_r + ring_tr, -ring_tr), (ring_r + ring_tr, ring_tr), (ring_r - ring_tr, ring_tr), (ring_r - ring_tr, -ring_tr)], 8, 0.0, 0.0, slot=SLOT_ACCENT)
    Rx = Rot(rx=90.0)
    gr.v = [tuple(Rx @ Vector(p) + Vector((0.0, y_door_front - 0.035, ring_cz))) for p in gr.v]
    g.merge(gr)
    objs["Windmill_DoorIron"] = make_object("Windmill_DoorIron", g, col, mats=mats, seed=SEED + 6)

    # ---- 半高处小木门 (+X, 0.9 x 1.8, z 5.5..7.3) + 2 个铰链铁条
    sd = c["stairdoor"]; st = c["stairs"]; z_l = st["landing_z"]; g = Geo()
    arch_r2 = sd["width"] / 2; z_spring2 = z_l + sd["height"] - arch_r2
    x_face = tower_r(z_l) + 0.02; xc = x_face - sd["thickness"] / 2
    g.add_box((xc, 0.0, (z_l + z_spring2) / 2), (sd["thickness"], sd["width"], z_spring2 - z_l), slot=SLOT_WOOD)
    g.add_cyl_between((xc - sd["thickness"] / 2, 0, z_spring2), (xc + sd["thickness"] / 2, 0, z_spring2), arch_r2, sd["segs"], slot=SLOT_WOOD)
    for zs in sd["hinges_z"]:
        g.add_box((x_face + 0.012, 0.0, zs), (0.03, 0.80, 0.09), slot=SLOT_ACCENT)
    objs["Windmill_StairDoor"] = make_object("Windmill_StairDoor", g, col, mats=mats, bevel=sd["bevel"], jitter=sd["jitter"], seed=SEED + 7)

    # ---- 外置木楼梯: 12 级实心踏步 + 平台 + 两侧扶手(斜梁/立柱) + 平台栏杆
    g = Geo(); step_h = z_l / (st["count"] + 1); lx0, lx1 = st["landing"]; ry = st["rail_y"]; rt = st["rail_top"]
    g.add_box(((lx0 + lx1) / 2, 0.0, z_l - st["landing_t"] / 2), (lx1 - lx0, st["landing_w"], st["landing_t"]), slot=SLOT_WOOD)
    step_tops = []
    for i in range(st["count"]):
        top = (i + 1) * step_h; x_min = lx1 + (st["count"] - 1 - i) * st["tread"]; x_max = x_min + st["tread"]
        g.add_box(((x_min + x_max) / 2, 0.0, top / 2), (st["tread"], st["width"], top), slot=SLOT_WOOD)
        step_tops.append((x_min, x_max, top))
    x_first = lx1 + st["count"] * st["tread"]
    def rail_z_at(x):                      # 扶手中心线高度 (与第 1 轮一致: 底端 x_first 处 step_h+0.9*rt, 顶端 lx1 处 z_l+rt)
        zb_ = step_h + rt * 0.9; zt_ = z_l + rt
        return zb_ + (zt_ - zb_) * (x_first - x) / (x_first - lx1)
    def step_top_at(x):
        if x <= lx1 + 0.05: return z_l
        for (xa, xb, zt) in step_tops:
            if xa - 0.02 <= x <= xb + 0.02: return zt
        return step_h
    for sy in (-ry, ry):
        g.add_beam((x_first, sy, rail_z_at(x_first)), (lx1, sy, rail_z_at(lx1)), st["rail_w"], st["rail_h"], slot=SLOT_WOOD)       # 斜扶手
        g.add_beam((lx0, sy, z_l + rt + st["rail_h"] * 0.5 - 0.02), (lx1 + 0.05, sy, z_l + rt + st["rail_h"] * 0.5 - 0.02), st["rail_w"], st["rail_h"], slot=SLOT_WOOD)  # 平台水平栏杆
        for xp in (lx1 + 0.06, (lx1 + x_first) * 0.5, x_first - 0.10):
            top_z = (z_l + rt + st["rail_h"] * 0.5) if xp <= lx1 + 0.05 else rail_z_at(xp)
            bot_z = step_top_at(xp)
            g.add_box((xp, sy, (bot_z + top_z) / 2), (st["post"], st["post"], top_z - bot_z), slot=SLOT_WOOD)
    # 平台靠塔一侧不需要栏杆; 楼梯外侧底部两根落地支撑
    for sy in (-ry, ry):
        g.add_box((lx1 - 0.12, sy, (0.0 + z_l - st["landing_t"]) / 2), (0.10, 0.10, z_l - st["landing_t"]), slot=SLOT_WOOD)
    objs["Windmill_Stairs"] = make_object("Windmill_Stairs", g, col, mats=mats, bevel=st["bevel"], jitter=st["jitter"], seed=SEED + 8)

    # ---- 风帽石/木基座环? (按规格: 风帽为木屋顶; 归入 PART_Cap) ----
    # ---- PART_Cap (原点 = 塔顶中心 (0,0,11), 旋转轴 Z): 圆锥木板条屋顶 + 檐口 + 杆头 + 尾梁 + 铁箍 + 爬梯
    cp = c["cap"]; tp = c["tailpole"]; ld = c["ladder"]; org_cap = (0.0, 0.0, z_top)
    g_roof_bev = Geo(); g_roof_plain = Geo(); g_wood_bev = Geo(); g_wood_plain = Geo(); g_acc = Geo()
    # 屋顶锥体 (倒角基缘)
    gc1 = Geo(); gc1.add_frustum(0, 0, z_top, z_top + cp["height"], cp["radius"], cp["top_r"], cp["segs"], slot=SLOT_ROOF)
    g_roof_bev.merge(bake_bevel_geo(gc1, cp["bevel"], 30.0, SLOT_ROOF))
    # 檐口环
    g_roof_plain.add_frustum(0, 0, z_top + cp["eave_z0"], z_top + cp["eave_z0"] + cp["eave_h"], cp["eave_r"], cp["radius"] + 0.05, cp["segs"], slot=SLOT_ROOF)
    # 板条 (12 条沿坡向凸起木条)
    for k in range(cp["battens"]):
        a = math.radians(360.0 * k / cp["battens"] + 15.0)
        def pr(zb_): return cp["radius"] * (1.0 - zb_ / cp["height"]) + 0.035
        zlo, zhi = cp["batten_z0"], cp["batten_z1"]
        p0 = (pr(zlo) * math.cos(a), pr(zlo) * math.sin(a), z_top + zlo); p1 = (pr(zhi) * math.cos(a), pr(zhi) * math.sin(a), z_top + zhi)
        g_roof_plain.add_beam(p0, p1, cp["batten_w"], cp["batten_h"], slot=SLOT_ROOF)
    # 杆头: 木柱 + 金属球
    g_wood_plain.add_cyl_between((0, 0, z_top + cp["height"] - 0.10), (0, 0, z_top + cp["height"] + cp["finial_post_h"]), 0.07, 8, slot=SLOT_WOOD)
    g_acc.add_sphere(0, 0, z_top + cp["height"] + cp["finial_post_h"] + cp["finial_ball_r"] * 0.55, cp["finial_ball_r"], segs=8, rings=4, slot=SLOT_ACCENT)
    # 尾梁
    desc = math.radians(tp["descend_deg"]); P0 = Vector((0.0, tp["attach_y"], z_top + tp["attach_z"]))
    D = Vector((0.0, math.cos(desc), -math.sin(desc))); P1 = P0 + D * tp["length"]; N = Vector((0.0, math.sin(desc), math.cos(desc)))
    tpl = Geo(); tpl.add_beam(tuple(P0), tuple(P1), tp["sect"][0], tp["sect"][1], slot=SLOT_WOOD)
    g_wood_bev.merge(bake_bevel_geo(tpl, 0.03, 30.0, SLOT_WOOD))
    # 铁箍 (2 道, 围住尾梁)
    for kb in range(tp["brackets"]):
        tk = 0.35 + kb * 0.55
        C = P0 + D * tk + N * 0.0
        Rb = D.to_track_quat('X', 'Z').to_matrix()
        g_acc.add_box(tuple(C), (0.09, tp["sect"][0] + 0.035, tp["sect"][1] + 0.035), rot=Rb, slot=SLOT_ACCENT)
    # 爬梯: 斜轨(倒角) + 横档(素面) + 顶端挂钩
    offn = tp["sect"][1] / 2 + ld["rail_h"] * 0.35
    Q0 = P0 + D * ld["t0"] + N * offn; Q1 = P0 + D * ld["t1"] + N * offn
    for sx in (-ld["rail_x"], ld["rail_x"]):
        o2 = Vector((sx, 0.0, 0.0)); g_wood_bev.add_beam(tuple(Q0 + o2), tuple(Q1 + o2), ld["rail_t"], ld["rail_h"], slot=SLOT_WOOD)
    nr = int((ld["t1"] - ld["t0"]) / ld["rung_step"]) + 1
    for k in range(nr):
        tk = ld["t0"] + 0.12 + k * ld["rung_step"]
        if tk > ld["t1"] - 0.08: break
        C = P0 + D * tk + N * (offn + ld["rail_h"] * 0.15)
        g_wood_plain.add_box(tuple(C), (ld["rung_w"], ld["rung_t"], ld["rung_t"]), rot=D.to_track_quat('X', 'Z').to_matrix(), slot=SLOT_WOOD)
    for sx in (-ld["rail_x"], ld["rail_x"]):
        g_acc.add_box(tuple(Q1 + Vector((sx, 0, 0)) + N * 0.02), (0.09, 0.09, 0.07), rot=D.to_track_quat('X', 'Z').to_matrix(), slot=SLOT_ACCENT)
    g_cap = Geo()
    for gg in (g_roof_bev, g_roof_plain, g_wood_bev, g_wood_plain, g_acc): g_cap.merge(gg)
    objs["PART_Cap"] = make_object("PART_Cap", g_cap, col, origin=org_cap, mats=mats, bevel=0.0, jitter=cp["jitter"], seed=SEED + 9)

    # ---- PART_Blades (原点 = 轮毂中心 (0,-1.5,12.5), 旋转轴 Y): 轮毂/前伸轴/法兰 + 主梁 + 木框格栅 + 帆布/帆布卷
    hb = c["hub"]; bl = c["blades"]; org_b = (0.0, hb["y"], hb["z"]); oy = org_b[1]; oz = org_b[2]
    g_hub = Geo(); g_wood = Geo(); g_acc = Geo(); g_plain = Geo()
    hl = bl["hub_len"]
    hb1 = Geo(); hb1.add_cyl_between((0, oy + hl / 2, oz), (0, oy + hl / 2 - 0.55 + 0.0, oz), bl["hub_r"], bl["hub_segs"], slot=SLOT_WOOD)   # 轮毂后段(靠风帽)
    g_hub.merge(bake_bevel_geo(hb1, 0.035, 30.0, SLOT_WOOD))
    hb2 = Geo(); hb2.add_cyl_between((0, oy + hl / 2 - 0.55, oz), (0, oy - hl / 2, oz), bl["hub_r"] * 0.94, bl["hub_segs"], slot=SLOT_WOOD)   # 轮毂前段
    g_hub.merge(hb2)
    g_acc.add_cyl_between((0, oy - hl / 2, oz), (0, oy - hl / 2 - bl["nose_len"], oz), bl["nose_r"], bl["nose_segs"], r1=bl["nose_r"] * 0.62, slot=SLOT_ACCENT)  # 鼻锥(铁)
    g_plain.add_cyl_between((0, oy + bl["axle_y0"], oz), (0, oy + bl["axle_y1"], oz), bl["axle_r"], 10, slot=SLOT_WOOD)                      # 前伸轴
    col1 = Geo(); col1.add_cyl_between((0, oy + bl["collar_y0"], oz), (0, oy + bl["collar_y1"], oz), bl["collar_r"], 12, slot=SLOT_WOOD)
    g_hub.merge(bake_bevel_geo(col1, 0.03, 30.0, SLOT_WOOD))                                                                                   # 帆面法兰盘
    v0 = bl["stock_w"] / 2; v1_root = bl["width"] - v0; v1_tip = bl["sail_tip_w"]
    def v1_at(u): return v1_root + (v1_tip - v1_root) * (u - bl["sail_u0"]) / (bl["sail_u1"] - bl["sail_u0"])
    for k in range(bl["count"]):
        a = math.radians(90.0 * k); R = Vector((math.sin(a), 0.0, math.cos(a))); T = Vector((math.cos(a), 0.0, -math.sin(a)))
        # 主梁 (倒角)
        stk = Geo(); u_mid = bl["stock_from"] + bl["length"] / 2
        stk.add_box((R.x * u_mid, oy + bl["stock_y"], oz + R.z * u_mid), (bl["stock_w"], bl["stock_d"], bl["length"]), rot=Rot(ry=90.0 * k), slot=SLOT_WOOD)
        g_wood.merge(bake_bevel_geo(stk, bl["bevel"], 30.0, SLOT_WOOD))
        # 主梁根部铁箍
        g_acc.add_box((R.x * bl["strap_u"], oy + bl["stock_y"], oz + R.z * bl["strap_u"]), (bl["stock_w"] + 0.035, bl["stock_d"] + 0.035, 0.10), rot=Rot(ry=90.0 * k), slot=SLOT_ACCENT)
        # 帆框 + 格栅 (素面细杆; 框杆/横档/纵条厚度错层 => 无共面闪面)
        yF = bl["sail_frame_y"]; yC = bl["canvas_y"]
        u0, u1 = bl["sail_u0"], bl["sail_u1"]
        wf, df = bl["rail_w"], bl["rail_d"]
        g_plain.add_bar_xz(R, T, org_b, yF, u0, v0, u0, v1_root, wf, df, SLOT_WOOD)               # 根 rail
        g_plain.add_bar_xz(R, T, org_b, yF, u1, v0, u1, v1_tip, wf, df, SLOT_WOOD)                # 梢 rail
        g_plain.add_bar_xz(R, T, org_b, yF, u0, v1_root, u1, v1_tip, wf, df, SLOT_WOOD)           # 外缘 rail
        for fr in bl["rib_fr"]:                                                                    # 3 根纵向格栅 (较薄, 略凹)
            g_plain.add_bar_xz(R, T, org_b, yF, u0, v0 + fr * (v1_root - v0), u1, v0 + fr * (v1_tip - v0), bl["rib_w"], bl["rib_d"], SLOT_WOOD)
        ncb = bl["cross_bars"]
        for kb in range(ncb):                                                                      # 12 根横向格栅
            uk = u0 + (kb + 0.5) * (u1 - u0) / ncb
            g_plain.add_bar_xz(R, T, org_b, yF, uk, v0, uk, v1_at(uk), bl["cross_w"], bl["cross_d"], SLOT_WOOD)
        if k in bl["canvas_on"]:
            # 帆布: 双面薄片网格, 中段略鼓 + 沿帆长方向波浪褶皱 (M_Accent)
            nu, nv = bl["canvas_nu"], bl["canvas_nv"]; cu0, cu1 = bl["canvas_u0"], bl["canvas_u1"]
            vf = []; vb = []
            for i in range(nu):
                tu = i / (nu - 1); u = cu0 + (cu1 - cu0) * tu
                vl = v0 + bl["canvas_v_inset"]; vr = v1_at(u) - bl["canvas_v_inset"]
                for j in range(nv):
                    tv = j / (nv - 1); v = vl + (vr - vl) * tv
                    bulge = bl["canvas_bulge"] * math.sin(math.pi * tv) + bl["canvas_wave"] * math.sin(2 * math.pi * 1.55 * tu) * math.sin(math.pi * tv)
                    p = Vector(org_b) + R * u + T * v; y = oy + yC + bulge          # 向 +Y (格栅后方) 鼓起
                    vf.append((p.x, y, p.z)); vb.append((p.x, y + bl["canvas_t"], p.z))
            def idx(i, j, back=False): return i * nv + j + (nu * nv if back else 0)
            cf = []
            for i in range(nu - 1):
                for j in range(nv - 1):
                    cf.append((idx(i, j), idx(i + 1, j), idx(i + 1, j + 1), idx(i, j + 1)))
                    cf.append((idx(i, j, True), idx(i, j + 1, True), idx(i + 1, j + 1, True), idx(i + 1, j, True)))
            for i in range(nu - 1):                                  # 上下缘
                cf.append((idx(i, 0), idx(i, 0, True), idx(i + 1, 0, True), idx(i + 1, 0)))
                cf.append((idx(i, nv - 1), idx(i + 1, nv - 1), idx(i + 1, nv - 1, True), idx(i, nv - 1, True)))
            for j in range(nv - 1):                                  # 左右缘
                cf.append((idx(0, j), idx(0, j + 1), idx(0, j + 1, True), idx(0, j, True)))
                cf.append((idx(nu - 1, j), idx(nu - 1, j, True), idx(nu - 1, j + 1, True), idx(nu - 1, j + 1)))
            g_plain.add(vf + vb, cf, SLOT_ACCENT)
            # 系带/绑绳: 沿外缘 rail 与 根/梢 rail 把布边绑在木框上 (短绳段, 木色)
            nl_ = bl["lashings"]
            for jl in range(nl_):                                         # 外缘
                ul = cu0 + (cu1 - cu0) * (jl + 0.5) / nl_
                g_plain.add_bar_xz(R, T, org_b, yF - 0.02, ul, v1_at(ul) - 0.14, ul, v1_at(ul) + 0.05, bl["lash_r"] * 2.2, 0.115, SLOT_WOOD)
            for ul in (cu0 + 0.25, cu1 - 0.25):                          # 根部 & 梢部各 1 道
                g_plain.add_bar_xz(R, T, org_b, yF - 0.02, ul, v0 + 0.02, ul, v1_at(ul) + 0.04, bl["lash_r"] * 2.2, 0.115, SLOT_WOOD)
        else:
            # 卷起的帆布 + 2 道捆带
            rv0, rv1 = bl["roll_v"]; ru = bl["roll_u"]
            p0 = Vector(org_b) + R * ru + T * rv0 + Vector((0, bl["roll_y"], 0)); p1 = Vector(org_b) + R * ru + T * rv1 + Vector((0, bl["roll_y"], 0))
            g_plain.add_cyl_between(tuple(p0), tuple(p1), bl["roll_r"], 8, slot=SLOT_ACCENT)
            for kb in range(bl["roll_bands"]):
                tc = rv0 + (rv1 - rv0) * (0.28 + 0.44 * kb); pa = Vector(org_b) + R * ru + T * tc + Vector((0, bl["roll_y"], 0))
                g_plain.add_cyl_between(tuple(pa - T * 0.03), tuple(pa + T * 0.03), bl["roll_r"] + 0.014, 8, slot=SLOT_WOOD)
    # 静止姿态绕 Y 轴旋转 rest_angle (叶片组本身旋转, 原点/旋转轴不变)
    if abs(bl.get("rest_angle_deg", 0.0)) > 1e-6:
        RR = Rot(ry=bl["rest_angle_deg"]); ob_v = Vector(org_b)
        for gg in (g_hub, g_wood, g_acc, g_plain):
            gg.v = [tuple(RR @ (Vector(p) - ob_v) + ob_v) for p in gg.v]
    g_bl = Geo()
    for gg in (g_hub, g_wood, g_acc, g_plain): g_bl.merge(gg)
    objs["PART_Blades"] = make_object("PART_Blades", g_bl, col, origin=org_b, mats=mats, bevel=0.0, jitter=bl["jitter"], seed=SEED + 10)

    # ---- SEAL_Wind: 圆形纹章 r=0.6 + 三道向内旋涡弧线浮雕 (总厚 0.05 = 盘 0.020 + 浮雕 0.030) + 中心圆点; 朝 -Y
    se = c["seal"]; g = Geo(); yseal = -(tower_r(se["z_center"]) + 0.03); org_s = (0.0, yseal, se["z_center"])
    dt, rt = se["disc_t"], se["ribbon_t"]
    g.add_cyl_between((0, dt / 2, 0.0), (0, -dt / 2, 0.0), se["radius"], se["segs"], slot=SLOT_SEAL)
    yb = -dt / 2 - 0.002; yf = -dt / 2 - rt                      # 局部 y (对象原点=封印中心)
    ns = se["arc_segs"]
    for ka in range(se["arcs"]):
        a0 = math.radians(se["rot_deg"] + 360.0 * ka / se["arcs"])
        nodes = []
        for i in range(ns + 1):
            t = i / ns
            R = se["r_outer"] + (se["r_inner"] - se["r_outer"]) * (t ** 0.92)
            w = se["w_outer"] + (se["w_inner"] - se["w_outer"]) * t
            th = a0 + math.radians(se["sweep_deg"]) * t           # 向内收的顺时针旋涡弧
            er = Vector((math.cos(th), 0.0, math.sin(th)))
            cc = er * R
            nodes.append((cc - er * (w / 2), cc + er * (w / 2)))
        verts = []; faces = []
        for (pa, pb) in nodes:
            verts += [(pa.x, yb, pa.z), (pb.x, yb, pb.z), (pb.x, yf, pb.z), (pa.x, yf, pa.z)]
        for i in range(ns):
            b0 = i * 4; b1 = (i + 1) * 4
            faces.append((b0 + 0, b1 + 0, b1 + 1, b0 + 1))       # 后面
            faces.append((b0 + 3, b0 + 2, b1 + 2, b1 + 3))       # 前面 (朝 -Y)
            faces.append((b0 + 1, b1 + 1, b1 + 2, b0 + 2))       # 外缘 (pb)
            faces.append((b0 + 0, b0 + 3, b1 + 3, b1 + 0))       # 内缘 (pa)
        faces.append((3, 2, 1, 0)); e = ns * 4
        faces.append((e + 0, e + 1, e + 2, e + 3))
        g.add(verts, faces, slot=SLOT_SEAL)
    g.add_cyl_between((0, -dt / 2, 0.0), (0, -dt / 2 - se["dot_h"], 0.0), se["dot_r"], se["dot_segs"], slot=SLOT_SEAL)
    g.shift(0.0, yseal, se["z_center"])
    objs["SEAL_Wind"] = make_object("SEAL_Wind", g, col, origin=org_s, mats=mats, recalc=True, seed=SEED + 11)

    # ---- PROP_ 小道具 (每个 <=150 三角面)
    pr = c["props"]
    # 4 个面粉袋: 圆角袋体(倒角盒) + 袋口结
    for i, (nm, pos, yaw, size, rx, ry_) in enumerate(pr["sacks"]):
        gs = Geo()
        gs.add_box((pos[0], pos[1], pos[2] + size[2] / 2), size, rot=Rot(rx=rx, ry=ry_, rz=yaw), slot=SLOT_ACCENT)
        gf = Geo()
        gf.merge(bake_bevel_geo(gs, 0.11, 30.0, SLOT_ACCENT))        # 大倒角 => 枕形面粉袋
        # 袋口结 (小圆锥, 位于顶部)
        top = (Vector((pos[0], pos[1], pos[2] + size[2])) + (Rot(rz=yaw) @ Vector((0.0, 0.0, 0.0))))
        gf.add_frustum(pos[0] + 0.06 * math.sin(math.radians(yaw)), pos[1] + 0.06 * math.cos(math.radians(yaw)), pos[2] + size[2] - 0.03, pos[2] + size[2] + 0.10, 0.085, 0.05, 6, slot=SLOT_ACCENT)
        objs[nm] = make_object(nm, gf, col, mats=mats, jitter=0.012, seed=SEED + 20 + i)
    # 2 个木桶: 鼓形旋转体 + 2 道铁箍
    br = pr["barrel"]
    for i, (nm, pos, yaw) in enumerate(br["places"]):
        gb = Geo(); h = br["h"]; re, rm = br["r_end"], br["r_mid"]
        gb.add_lathe([(0.0, 0.0), (re, 0.0), (rm, h * 0.32), (rm, h * 0.68), (re, h), (0.0, h)], br["segs"], pos[0], pos[1], slot=SLOT_WOOD)
        for zc in (h * 0.22, h * 0.78):
            rr = re + (rm - re) * (1.0 - abs(zc / h - 0.5) * 2.0 * 0.9)
            # 铁箍: 封闭薄鼓环 (带上下盖 => 无非流形边; 盖面藏在桶身内, 外圈露出 0.02m 箍边)
            gb.add_frustum(pos[0], pos[1], pos[2] + zc - 0.035, pos[2] + zc + 0.035, rr + 0.02, rr + 0.02, br["segs"], cap0=True, cap1=True, slot=SLOT_ACCENT)
        gb.shift(0.0, 0.0, pos[2])
        objs[nm] = make_object(nm, gb, col, mats=mats, jitter=0.010, seed=SEED + 30 + i)
    # 石磨盘 (立在门边): 带中心孔圆盘, 轴朝外并略后仰靠在基座旁
    ms = pr["millstone"]; gm = Geo()
    yaw_r = math.radians(ms["yaw"]); nrm = Vector((math.sin(yaw_r), -math.cos(yaw_r), 0.0)).normalized()   # 面向外(略偏)
    gm.add_ring_disc(ms["pos"], nrm, ms["r_outer"], ms["r_hole"], ms["thick"], ms["segs"], slot=SLOT_STONE)
    objs["PROP_Millstone"] = make_object("PROP_Millstone", gm, col, mats=mats, jitter=0.012, seed=SEED + 40)
    # 小木手推车 (素面盒体 + 2 轮 + 轴 + 2 把手 + 1 支腿)
    ct = pr["cart"]; gc2 = Geo(); cx0, cy0, cz0 = ct["pos"]; yw = math.radians(ct["yaw"])
    bx, by, bz = ct["bed"]; wr = ct["wheel_r"]; wy = ct["wheel_y"]
    gc2.add_box((0.0, 0.0, ct["bed_z"] + bz / 2), (bx, by, bz), slot=SLOT_WOOD)
    for sy in (-1, 1):
        gc2.add_box((0.0, sy * (by / 2 - 0.025), ct["bed_z"] + bz + 0.11), (bx * 0.95, 0.05, 0.22), slot=SLOT_WOOD)   # 侧板
    gc2.add_box((0.0, 0.0, wr), (0.09, 2 * wy + 0.12, 0.09), slot=SLOT_WOOD)                                             # 轮轴
    for sy in (-1, 1):
        # 车轮: 实心圆盘 (两圈 + 端面) 用短圆柱
        gc2.add_cyl_between((0.0, sy * (wy + 0.035), wr), (0.0, sy * (wy - 0.035), wr), wr, ct["wheel_segs"], slot=SLOT_WOOD)
        gc2.add_beam((bx / 2 - 0.05, sy * 0.21, ct["bed_z"] + 0.04), (bx / 2 + ct["shaft_len"], sy * 0.21, ct["bed_z"] + 0.16), 0.06, 0.06, slot=SLOT_WOOD)  # 把手
    gc2.add_box((-bx / 2 + 0.12, 0.0, (0.0 + ct["bed_z"]) / 2), (0.07, 0.07, ct["bed_z"]), slot=SLOT_WOOD)              # 支腿
    gc2.shift(cx0, cy0, cz0)
    # 旋转到 yaw 并平移到位置 (先绕原点旋转, 再平移)
    Rc = Rot(rz=ct["yaw"])
    gc2.v = [tuple(Rc @ Vector(p) + Vector((cx0, cy0, cz0))) for p in gc2.v]
    # 注: shift 已加了位置, 这里改为先还原: 上面 shift 后又在旋转里加了位置 -> 重建简单方式:
    gc2 = Geo(); 
    def cadd_box(cn, sz, rot=None): gc2.add_box(cn, sz, rot=rot, slot=SLOT_WOOD)
    tmp = Geo(); SW = SLOT_WOOD
    tmp.add_box((0.0, 0.0, ct["bed_z"] + bz / 2), (bx, by, bz), slot=SW)
    for sy in (-1, 1):
        tmp.add_box((0.0, sy * (by / 2 - 0.025), ct["bed_z"] + bz + 0.11), (bx * 0.95, 0.05, 0.22), slot=SW)
    tmp.add_box((0.0, 0.0, wr), (0.09, 2 * wy + 0.12, 0.09), slot=SW)
    for sy in (-1, 1):
        tmp.add_cyl_between((0.0, sy * (wy + 0.035), wr), (0.0, sy * (wy - 0.035), wr), wr, ct["wheel_segs"], slot=SW)
        tmp.add_beam((bx / 2 - 0.05, sy * 0.21, ct["bed_z"] + 0.04), (bx / 2 + ct["shaft_len"], sy * 0.21, ct["bed_z"] + 0.16), 0.06, 0.06, slot=SW)
    tmp.add_box((-bx / 2 + 0.12, 0.0, (0.0 + ct["bed_z"]) / 2), (0.07, 0.07, ct["bed_z"]), slot=SW)
    tmp.v = [tuple(Rc @ Vector(p) + Vector((cx0, cy0, cz0))) for p in tmp.v]
    gc2.merge(tmp)
    objs["PROP_Cart"] = make_object("PROP_Cart", gc2, col, mats=mats, seed=SEED + 41)
    return objs

# ----------------------------------------------------------------------------- vertex color painting (round 3)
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

def paint_all(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    tw = c["tower"]; tw_h = tw["z0"] + tw["height"]; z_split = tw["z0"] + tw["height"] * 0.5
    def tower_r(zr): return tw["r_bottom"] + (tw["r_top"] - tw["r_bottom"]) * (zr - tw["z0"]) / tw["height"]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; area = A["area"][A["lf"]]; fn = A["nrm"]
        fc = A["ctr"] + loc; fl = A["lf"]; nl = A["nl"]; npoly = A["npoly"]
        mnames = [m.name if m else "" for m in me.materials]
        pm = np.array(mnames)[A["mat"]][fl] if mnames else np.array([""] * nl)
        sd = SEED + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[fl]
        xr = wco[:, 0] - cx; yr = wco[:, 1] - cy; zr = wco[:, 2] - zg
        rad = np.hypot(xr, yr); theta = np.arctan2(yr, xr)
        fdx = fc[:, 0] - cx; fdy = fc[:, 1] - cy; fdz = fc[:, 2] - zg
        frad = np.hypot(fdx, fdy); ftheta = np.arctan2(fdy, fdx); fh_f = facet_rng(npoly, sd % 5000 + 911)

        # ---------------- 石材: 基座 / 石带 / 门框 / 磨盘
        if name == "Windmill_Base":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 20.0, 1.3, zg, moss_h=1.0, bottom_dark=0.16, bottom_h=1.0)
            blot = 0.5 + 0.5 * vnoise(wco, 0.6, sd + 9)
            mw = np.clip(S(nrm[:, 2], 0.5, 0.95) * (blot - 0.22) * 0.85 * S(zr - 0.85, 0.0, 0.35), 0, 1)
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.82 * mw[:, None]
            set_colors(ob, rgb)
        elif name == "Windmill_StoneBand":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 16.0, 2.6, zg + z_split - 0.2, moss_h=0.0, bottom_dark=0.14, bottom_h=0.3)
            blot = np.clip(0.5 + 0.5 * vnoise(wco, 1.1, sd + 9), 0, 1)
            mw = np.clip(S(nrm[:, 2], 0.4, 0.9) * (blot - 0.30) * 1.2, 0, 1) * 0.55
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.88 * mw[:, None]
            set_colors(ob, rgb)
        elif name == "Windmill_DoorFrame":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 9.0, 2.4, zg + 1.2, moss_h=0.75, bottom_dark=0.15, bottom_h=0.9)
            set_colors(ob, rgb)
        elif name == "PROP_Millstone":
            s_ = 0.86 + 0.12 * vnoise(wco, 2.4, sd) + 0.07 * fh + 0.10 * np.clip(nrm[:, 2], -1, 1) + 0.08 * nrm[:, 1]
            s_ = np.clip(s_, 0.5, 1.2)
            rgb = mixc(COL["millstone_dark"], COL["millstone"], (s_ - 0.55) / 0.45); rgb = warm_cool(rgb, s_)
            set_colors(ob, rgb)

        # ---------------- 塔身: 下半石砌 + 上半白灰墙 + 窗槽深色
        elif name == "Windmill_Tower":
            rgb_low = stone_rgb(wco, nrm, fh, area, sd, 14.0, 0.55, zg + tw["z0"], moss_h=1.5, bottom_dark=0.22, bottom_h=3.2)
            n_big = vnoise(wco, 0.30, sd + 11); n_mid = vnoise(wco, 1.0, sd + 12)
            trowel = np.sin(theta * 17.0 + 0.8 * np.sin(zr * 1.4) + 1.6 * vnoise(wco, 0.25, sd + 13))
            s_ = 1.00 + 0.08 * n_big + 0.04 * n_mid + 0.07 * trowel + 0.04 * fh + 0.09 * np.clip(nrm[:, 2], -1, 1)
            small = np.clip(1.0 - (area - 0.0015) / 0.012, 0.0, 1.0)
            s_ += 0.08 * small
            s_ *= 1.0 - 0.22 * S(zr, tw_h - 0.75, tw_h) * (0.6 + 0.5 * vnoise(wco, 1.2, sd + 14))       # 檐下脏旧
            s_ *= 1.0 - 0.14 * (1.0 - S(zr - z_split, 0.0, 0.7))                                         # 石带上方略脏
            s_ *= 1.0 - 0.10 * S(zr, tw["z0"], tw["z0"] + 0.5)                                           # 底部压暗
            s_ = np.clip(s_, 0.55, 1.22)
            rgb_up = mixc(COL["whitewash_shade"], COL["whitewash"], (s_ - 0.68) / 0.38)
            hi = np.clip((s_ - 1.06) / 0.16, 0, 1)[:, None]
            rgb_up = rgb_up * (1 - hi) + (COL["whitewash"] * 1.04)[None, :] * hi
            rgb_up = warm_cool(rgb_up, s_)
            blot = 0.5 + 0.5 * vnoise(wco, 0.7, sd + 15)
            mw = np.clip(S(zr, tw["z0"], tw["z0"] + 1.6) * (1 - S(zr - tw["z0"], 1.0, 2.4)) * (blot - 0.35) * 1.2, 0, 1) * 0.45
            rgb_up = rgb_up * (1 - mw[:, None]) + COL["moss"][None, :] * 0.82 * mw[:, None]
            rgb = np.where((zr < z_split)[:, None], rgb_low, rgb_up)
            # 窗槽 (面级判定, 同灯塔箭窗方法)
            ndot = (fdx * fn[:, 0] + fdy * fn[:, 1]) / np.maximum(frad, 1e-6)
            rec_f = np.zeros(npoly, dtype=bool); wn = c["windows"]
            for ang_deg, zc in wn["placements"]:
                a = math.radians(ang_deg); dth = (ftheta - a + math.pi) % (2 * math.pi) - math.pi; arc = dth * frad
                trc = tower_r(zc)
                inwin = (np.abs(fdz - zc) < wn["h"] / 2 + 0.07) & (np.abs(arc) < wn["w"] / 2 + 0.08) & (frad < trc + 0.10)
                rec_f |= inwin & ((frad < trc - 0.05) | (np.abs(ndot) < 0.8))
            rl = rec_f[fl]
            rgb[rl] = COL["window_dark"][None, :] * (0.85 + 0.35 * (0.5 + 0.5 * fh[rl]))[:, None]
            set_colors(ob, rgb)

        # ---------------- 木门 / 楼梯小门 (竖板 + 木纹)
        elif name == "Windmill_Door":
            rgb = planks_paint(wco, nrm, fh, xr, c["door"]["width"] / 2, 5, [0.98, 0.86, 1.06, 0.92, 1.02], zg + 1.2, sd, moss_h=0.75)
            set_colors(ob, rgb)
        elif name == "Windmill_StairDoor":
            is_metal = (pm == "M_Accent")
            rgb = planks_paint(wco, nrm, fh, yr, c["stairdoor"]["width"] / 2, 3, [0.96, 0.86, 1.02], zg + c["stairs"]["landing_z"], sd, moss_h=0.3, grain_freq=(1.0, 3.0, 0.22))
            if is_metal.any(): rgb[is_metal] = metal_paint(wco[is_metal], nrm[is_metal], fh[is_metal], sd + 3)
            set_colors(ob, rgb)
        elif name == "Windmill_DoorIron":
            set_colors(ob, metal_paint(wco, nrm, fh, sd))

        # ---------------- 外置楼梯 (木: 踏步磨损/立面暗/扶手立柱)
        elif name == "Windmill_Stairs":
            grain = vnoise(wco, (1.4, 1.4, 0.35), sd)
            step_hash = np.sin(zr * 6.8 + 1.1 * np.sin(xr * 2.1 + 0.5) + 0.9)
            s_ = 0.93 + 0.10 * grain + 0.08 * step_hash + 0.06 * fh
            s_ += 0.10 * np.clip(nrm[:, 2], 0, 1)                          # 踏面受光/踩磨更亮
            s_ -= 0.06 * np.clip(np.abs(nrm[:, 0]), 0, 1)                  # 立面(朝 ±X)略暗
            s_ *= 1.0 - 0.22 * (1.0 - S(zr, 0.0, 1.1))                     # 底部压暗
            s_ = np.clip(s_, 0.42, 1.24)
            rgb = mixc(COL["wood_dark"], COL["wood"], (s_ - 0.48) / 0.52)
            hi = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["wood_light"][None, :] * hi
            rgb = warm_cool(rgb, s_)
            blot = 0.5 + 0.5 * vnoise(wco, 1.3, sd + 5)
            mw = np.clip(S(zg + 0.95 - wco[:, 2], 0.0, 0.95) * (0.35 + 0.7 * blot), 0, 1) * 0.5
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.8 * mw[:, None]
            set_colors(ob, rgb)

        # ---------------- 风帽: 赤陶木板条屋顶 + 木尾梁/爬梯 + 金属球/铁箍
        elif name == "PART_Cap":
            rgb = np.zeros((nl, 3), dtype=np.float32)
            is_roof = (pm == "M_Roof"); is_wood = (pm == "M_Wood"); is_acc = (pm == "M_Accent")
            if is_wood.any():
                ww = wco[is_wood]; # 尾梁/梯/杆头木: 沿尾梁方向取木纹
                rgb[is_wood] = wood_paint(ww, nrm[is_wood], fh[is_wood], sd + 1, lighten=0.0, freq=(0.9, 3.4, 3.4))
            if is_acc.any():
                rgb[is_acc] = metal_paint(wco[is_acc], nrm[is_acc], fh[is_acc], sd + 2)
            if is_roof.any():
                rw = wco[is_roof]; rn = nrm[is_roof]; rf = fh[is_roof]; rz = zr[is_roof]; rr_ = rad[is_roof]; th_ = theta[is_roof]
                zt = zr[is_roof] - (zg + tw_h - zg)            # 相对塔顶 (z_top) 高度: 需用绝对差
                zrel_cap = wco[is_roof][:, 2] - (zg + tw_h)
                nb = 16
                panel = np.floor((th_ + math.pi) / (2 * math.pi) * nb)
                rngp = np.random.default_rng(sd + 7); ptab = rngp.uniform(-1, 1, nb + 2).astype(np.float32)
                ptone = ptab[np.mod(panel.astype(int), nb)]
                streak = vnoise(rw, (3.6, 3.6, 0.5), sd + 8)
                s_ = 0.94 + 0.07 * ptone + 0.08 * streak + 0.06 * rf + 0.10 * np.clip(rn[:, 2], -1, 1)
                is_eave = (zrel_cap < 0.22) & (rr_ > c["cap"]["radius"] - 0.15)
                s_ = np.where(is_eave, s_ * 0.84, s_)          # 檐口略暗
                is_batten = (zrel_cap >= 0.18) & (rr_ < c["cap"]["radius"] * (1 - np.clip(zrel_cap, 0, 3) / 3.0) + 0.09)
                s_ += np.where(is_batten, 0.09 + 0.06 * np.clip(rn[:, 2], 0, 1), 0.0)
                s_ += 0.07 * S(zrel_cap, 2.2, 3.0)             # 顶部略亮
                s_ = np.clip(s_, 0.45, 1.24)
                c2 = mixc(COL["roof_dark"], COL["roof"], (s_ - 0.5) / 0.5)
                hi = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]; c2 = c2 * (1 - hi) + COL["roof_light"][None, :] * hi
                rgb[is_roof] = warm_cool(c2, s_)
            set_colors(ob, rgb)

        # ---------------- 风车帆: 木主梁/框/格栅 (深木主梁 + 较亮细木格栅) + 帆布/帆布卷 + 铁件
        elif name == "PART_Blades":
            rgb = np.zeros((nl, 3), dtype=np.float32)
            y_rel = wco[:, 1] - cy
            yhub = c["hub"]["y"]; ybar = yhub + c["blades"]["sail_frame_y"]
            rho_hub = np.hypot(xr, zr - c["hub"]["z"])
            is_wood = (pm == "M_Wood"); is_acc = (pm == "M_Accent")
            if is_wood.any():
                ww = wco[is_wood]; wn = nrm[is_wood]; wf = fh[is_wood]; wa = area[is_wood]
                wy = y_rel[is_wood]; wrho = rho_hub[is_wood]
                thin = (wa < 0.42) & (np.abs(wy - ybar) < 0.055)
                dark = wood_paint(ww, wn, wf, sd + 1, lighten=0.0, freq=(1.8, 1.8, 1.8))
                # 框/格栅: 更亮的细木色, 与深色主梁/轮毂形成对比
                s2 = np.clip(0.98 + 0.08 * vnoise(ww, 2.4, sd + 2) + 0.06 * wf + 0.10 * np.clip(wn[:, 2], -1, 1), 0.6, 1.22)
                lite = mixc(COL["wood"], COL["wood_light"], (s2 - 0.62) / 0.40); lite = warm_cool(lite, s2)
                rgb[is_wood] = np.where(thin[:, None], lite, dark)
            if is_acc.any():
                aw = wco[is_acc]; an = nrm[is_acc]; af = fh[is_acc]; ay = y_rel[is_acc]; arho = rho_hub[is_acc]
                metal = (ay > -2.35) | (arho < 1.10)
                out = np.zeros((len(aw), 3), dtype=np.float32)
                if metal.any(): out[metal] = metal_paint(aw[metal], an[metal], af[metal], sd + 3)
                cm = ~metal
                if cm.any():
                    L = np.array([-0.35, -0.75, 0.55], dtype=np.float32); L /= np.linalg.norm(L)
                    lam = an[cm] @ L
                    fold = vnoise(aw[cm], 1.5, sd + 4)
                    sh = 0.88 + 0.22 * lam + 0.08 * fold + 0.05 * af[cm]
                    cs = mixc(COL["canvas_shade"], COL["canvas"], (sh - 0.70) / 0.32)
                    hi = np.clip((sh - 1.0) / 0.14, 0, 1)[:, None]; cs = cs * (1 - hi) + (COL["canvas"] * 1.04)[None, :] * hi
                    out[cm] = warm_cool(cs, sh)
                rgb[is_acc] = out
            set_colors(ob, rgb)

        # ---------------- 风之封印 (三道向内旋涡弧线): 亮青绿风元素色, 中心最亮, 盘底深青
        elif name == "SEAL_Wind":
            se = c["seal"]; cy_seal = loc[1]; y_disc_front = cy_seal - se["disc_t"] / 2
            lx = fdx; lz = fdz - se["z_center"]; rr_ = np.hypot(lx, lz)
            on_relief = fc[:, 1] < (y_disc_front - 0.003)
            front = fn[:, 1] < -0.45
            dot_f = on_relief & (rr_ < se["dot_r"] + 0.02)
            ribbon_f = on_relief & ~dot_f
            s_f = np.clip(0.93 + 0.07 * vnoise(fc, 2.8, sd) + 0.04 * fh_f, 0.8, 1.1)
            rgb_f = np.zeros((npoly, 3), dtype=np.float32)
            disc_f = ~on_relief
            if disc_f.any():
                dd = np.clip((rr_[disc_f] - 0.10) / 0.5, 0, 1) * 0.42 + 0.10
                base = mixc(COL["seal_wind_dark"], COL["seal_wind"], dd)
                rimx = np.clip(1.0 - np.abs(rr_[disc_f] - 0.545) / 0.055, 0, 1) * 0.18
                bs = 0.84 + 0.14 * S(rr_[disc_f], 0.15, 0.58) + 0.10 * np.clip(-fn[disc_f, 1], -1, 1) + rimx
                rgb_f[disc_f] = base * (bs * s_f[disc_f])[:, None]
            if ribbon_f.any():
                rel_ = ribbon_f; fr = front[rel_]
                tgrad = S(se["r_outer"] - rr_[rel_], 0.0, se["r_outer"] - se["r_inner"])      # 越靠内越亮
                cc = mixc(COL["seal_wind"], COL["seal_wind_light"], 0.18 + 0.62 * tgrad)
                cc[~fr] *= 0.70
                rgb_f[rel_] = cc * s_f[rel_][:, None]
            if dot_f.any():
                dt_ = dot_f
                cc = COL["seal_wind_light"][None, :] * 0.5 + COL["seal_wind_core"][None, :] * 0.5
                cc = np.where(front[dt_][:, None], cc, cc * 0.72)
                rgb_f[dt_] = cc * s_f[dt_][:, None]
            set_colors(ob, np.clip(rgb_f[fl], 0, 1.25))

        # ---------------- 小道具
        elif name.startswith("PROP_Sack"):
            s_ = 0.94 + 0.10 * vnoise(wco, 2.0, sd) + 0.06 * fh + 0.10 * np.clip(nrm[:, 2], -1, 1)
            s_ *= 1.0 - 0.20 * (1.0 - S(zr, 0.0, 0.28))
            s_ = np.clip(s_, 0.55, 1.2)
            rgb = mixc(COL["sack_shade"], COL["sack"], (s_ - 0.62) / 0.36); rgb = warm_cool(rgb, s_)
            weave = 0.04 * np.sin((xr + yr) * 26.0) * np.sin(zr * 22.0)
            rgb = np.clip(rgb * (1.0 + weave[:, None]), 0, 1.2)
            set_colors(ob, rgb)
        elif name.startswith("PROP_Barrel"):
            is_w = (pm == "M_Wood"); rgb = np.zeros((nl, 3), dtype=np.float32)
            if is_w.any():
                bth = theta[is_w]; stv = np.floor((bth + math.pi) / (2 * math.pi) * 8.0)
                rngb = np.random.default_rng(sd + 3); stab = rngb.uniform(-1, 1, 10).astype(np.float32)
                tone = stab[np.mod(stv.astype(int), 8)]
                grain = vnoise(wco[is_w], (3.0, 3.0, 0.5), sd + 1)
                s_ = 0.94 + 0.09 * tone + 0.08 * grain + 0.05 * fh[is_w] + 0.10 * np.clip(nrm[is_w, 2], -1, 1)
                s_ *= 1.0 - 0.20 * (1.0 - S(zr[is_w], 0.0, 0.22))
                s_ = np.clip(s_, 0.45, 1.22)
                cw = mixc(COL["wood_dark"], COL["wood"], (s_ - 0.48) / 0.52)
                hi = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]; cw = cw * (1 - hi) + COL["wood_light"][None, :] * hi
                rgb[is_w] = warm_cool(cw, s_)
            acc = ~is_w
            if acc.any(): rgb[acc] = metal_paint(wco[acc], nrm[acc], fh[acc], sd + 4)
            set_colors(ob, rgb)
        elif name == "PROP_Cart":
            grain = vnoise(wco, (1.6, 3.0, 1.6), sd)
            s_ = 0.90 + 0.10 * grain + 0.07 * fh + 0.10 * np.clip(nrm[:, 2], -1, 1)
            # 车轮等按位置略分深浅
            wk = 0.06 * np.sin(zr * 9.0 + yr * 3.0)
            s_ = np.clip(s_ + wk, 0.42, 1.22)
            rgb = mixc(COL["wood_dark"], COL["wood"], (s_ - 0.48) / 0.52)
            hi = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["wood_light"][None, :] * hi
            set_colors(ob, warm_cool(rgb, s_))
        else:
            set_colors(ob, np.ones((nl, 3), dtype=np.float32) * 0.8)
    return True

# ----------------------------------------------------------------------------- overlay / anchors / collision (round 4)
def build_overlay(cols, mats):
    """污染覆盖层对象 (集合 Windmill_Overlay_Corrupt, 独立对象, 材质 M_Corrupt)"""
    c = CFG; col = cols["Windmill_Overlay_Corrupt"]; ov = c["overlay"]; tw = c["tower"]; bl = c["blades"]; hb = c["hub"]
    objs = {}
    def tower_r(zr):
        return tw["r_bottom"] + (tw["r_top"] - tw["r_bottom"]) * (zr - tw["z0"]) / tw["height"]
    z_band = tw["z0"] + tw["height"] * c["band"]["z_frac"]
    def surf_r(z):
        if z < tw["z0"]:
            return c["base"]["radius_bottom"] + (c["base"]["radius_top"] - c["base"]["radius_bottom"]) * (z / c["base"]["height"])
        return tower_r(min(z, tw["z0"] + tw["height"])) + 0.14 * math.exp(-((z - z_band) / 0.30) ** 2)

    # ---- OVERLAY_Roots_Blades: 根须缠死叶片 (每条叶臂: 外侧 1/3 根团 3 道 + 中段 1 道 + 1 条纵根)
    rb = ov["roots_blades"]; g = Geo(); org_b = (0.0, hb["y"], hb["z"]); oy, oz = org_b[1], org_b[2]
    v0 = bl["stock_w"] / 2; v1_root = bl["width"] - v0; v1_tip = bl["sail_tip_w"]
    def v1_at(u): return v1_root + (v1_tip - v1_root) * (u - bl["sail_u0"]) / (bl["sail_u1"] - bl["sail_u0"])
    y_root = oy + bl["sail_frame_y"] + rb["y_front"]
    for k in range(rb["arms"]):
        a = math.radians(90.0 * k); R = Vector((math.sin(a), 0.0, math.cos(a))); T = Vector((math.cos(a), 0.0, -math.sin(a)))
        nb = rb["trans_pts"]
        for (uw, wob, ph) in rb["trans"]:
            t = np.linspace(0.0, 1.0, nb)
            u = uw + wob * np.sin(2 * math.pi * 1.1 * t + ph)
            vb = np.array([v1_at(ui) + 0.20 for ui in u])
            v = -0.20 + (vb + 0.20) * t
            end_in = np.maximum(1.0 - S(t, 0.0, rb["end_in"]), 1.0 - S(1.0 - t, 0.0, rb["end_in"]))
            y = y_root + 0.045 * np.sin(2 * math.pi * 1.35 * t + ph + k) + rb["end_wrap"] * end_in
            pts = [tuple(Vector(org_b) + R * u[i] + T * v[i] + Vector((0.0, y[i] - oy, 0.0))) for i in range(nb)]
            rt = rb["tube_r"] * (0.60 + 0.52 * np.sin(math.pi * t) ** 0.7)
            g.add_tube(pts, rt, sides=rb["sides"], slot=SLOT_CORRUPT, twist=0.45 + 0.10 * k)
        nl_ = rb["long_pts"]; t = np.linspace(0.0, 1.0, nl_)
        u = rb["long_u"][0] + (rb["long_u"][1] - rb["long_u"][0]) * t
        vf = rb["long_v_frac"][0] + rb["long_v_frac"][1] * np.sin(2 * math.pi * rb["long_v_frac"][2] * t + k * 1.15)
        v = vf * np.array([v1_at(ui) for ui in u])
        v = 0.14 + (v - 0.14) * S(t, 0.0, 0.16)
        y = y_root + 0.05 * np.sin(2 * math.pi * 1.5 * t + k * 1.7)
        pts = [tuple(Vector(org_b) + R * u[i] + T * v[i] + Vector((0.0, y[i] - oy, 0.0))) for i in range(nl_)]
        rt = rb["long_r"] * (0.55 + 0.52 * np.sin(math.pi * t) ** 0.6)
        g.add_tube(pts, rt, sides=rb["sides"], slot=SLOT_CORRUPT, twist=0.5 + 0.1 * k)
    RR = Rot(ry=bl["rest_angle_deg"]); ov_ = Vector(org_b)
    g.v = [tuple(RR @ (Vector(p) - ov_) + ov_) for p in g.v]
    objs["OVERLAY_Roots_Blades"] = make_object("OVERLAY_Roots_Blades", g, col, mats=mats, recalc=True, seed=SEED + 201)

    # ---- OVERLAY_Roots_Tower: 6 条根须从基座脚下地面爬上塔身
    rt = ov["roots_tower"]; g = Geo(); n_ = rt["pts"]
    for k, sp in enumerate(rt["specs"]):
        t = np.linspace(0.0, 1.0, n_); th0 = math.radians(sp["th0"])
        theta = th0 + sp["turns"] * 2 * math.pi * t + 0.20 * np.sin(2 * math.pi * 1.2 * t + k * 1.35)
        z = 0.05 + (sp["z1"] - 0.05) * np.power(t, 1.10)
        rr_t = rt["tube_base"] * sp["rk"] * (0.46 + 0.72 * np.sin(math.pi * t) ** 0.8) * (1.0 - 0.38 * t) + 0.010 * np.sin(9.0 * t + k)
        off = rt["sides_embed"] * rr_t + rt["off_base"] + 0.018 * np.sin(11.0 * t + 2 * k)
        rad = np.array([surf_r(zi) for zi in z]) + off
        pts = [(rad[i] * math.cos(theta[i]), rad[i] * math.sin(theta[i]), float(z[i])) for i in range(n_)]
        foot_th = th0 - 0.05 * (1.0 if sp["turns"] >= 0 else -1.0)
        foot_r = c["base"]["radius_bottom"] + 0.52 + 0.10 * (k % 3)
        pts[0] = (foot_r * math.cos(foot_th), foot_r * math.sin(foot_th), 0.025)
        radii = list(rr_t); radii[0] = rr_t[0] * 1.15
        g.add_tube(pts, radii, sides=rt["sides"], slot=SLOT_CORRUPT, twist=0.40 + 0.10 * k)
    objs["OVERLAY_Roots_Tower"] = make_object("OVERLAY_Roots_Tower", g, col, mats=mats, recalc=True, seed=SEED + 202)

    # ---- OVERLAY_Roots_Door: 根须封住正门
    vd = ov["roots_door"]; g = Geo()
    for k, sp in enumerate(vd["specs"]):
        n_ = vd["pts"]; t = np.linspace(0.0, 1.0, n_)
        x = sp["x0"] + (sp["x1"] - sp["x0"]) * t
        z = sp["z0"] + (sp["z1"] - sp["z0"]) * t + sp["wob"] * np.sin(2 * math.pi * sp["f"] * t + sp["ph"]) * np.sin(math.pi * t)
        rr = vd["tube_base"] * sp["rk"] * (0.55 + 0.65 * np.sin(math.pi * t) ** 0.7)
        end_in = np.maximum(1.0 - S(t, 0.0, vd["end_frac"]), 1.0 - S(1.0 - t, 0.0, vd["end_frac"]))
        y = vd["y_front"] + 0.04 * np.sin(2 * math.pi * 1.4 * t + k) + vd["embed"] * end_in
        pts = [(x[i], y[i], z[i]) for i in range(n_)]
        g.add_tube(pts, rr, sides=vd["sides"], slot=SLOT_CORRUPT, twist=0.5 + 0.12 * k)
    objs["OVERLAY_Roots_Door"] = make_object("OVERLAY_Roots_Door", g, col, mats=mats, recalc=True, seed=SEED + 203)

    # ---- OVERLAY_Crystals_Base: 石基顶面 4 簇黑紫晶簇 (每簇 5 根 <=6)
    cr = ov["crystals"]; g = Geo(); rng = np.random.default_rng(SEED + 204); zgb = cr["z_base"]
    for ci, (ang_deg, ncr) in enumerate(cr["clusters"]):
        a = math.radians(ang_deg); cx, cy = cr["ring_r"] * math.cos(a), cr["ring_r"] * math.sin(a)
        for j in range(ncr):
            if j == 0:
                h = rng.uniform(0.55, 1.0) * cr["h_range"][1]; rr = rng.uniform(0.80, 1.0) * cr["r_range"][1]; off = 0.0
            else:
                h = rng.uniform(*cr["h_range"]); rr = rng.uniform(*cr["r_range"]); off = rng.uniform(0.055, 0.120)
            aj = rng.uniform(0.0, 2 * math.pi)
            bx, by = cx + off * math.cos(aj), cy + off * math.sin(aj)
            tilt = rng.uniform(0.10, 0.42)
            tip = (bx + math.cos(a) * tilt * h + 0.05 * math.cos(aj), by + math.sin(a) * tilt * h + 0.05 * math.sin(aj), zgb + 0.03 + h)
            g.add_crystal((bx, by, zgb), tip, rr, sides=cr["sides"], slot=SLOT_CORRUPT)
    objs["OVERLAY_Crystals_Base"] = make_object("OVERLAY_Crystals_Base", g, col, mats=mats, recalc=True, seed=SEED + 204)
    return objs

def paint_overlay(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    cdk = COL["corrupt"]; cbr = COL["corrupt_bright"]; clt = COL["corrupt_light"]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; fh = facet_rng(A["npoly"], SEED + 77 + (len(name) * 13), 1.0)[A["lf"]]
        z = wco[:, 2]; sd = SEED + sum(ord(ch) for ch in name)
        if name == "OVERLAY_Crystals_Base":
            t = np.clip((z - (zg + 1.17)) / 0.62, 0.0, 1.0)
            base = mixc(cbr, clt, t * 0.85)
            s = 0.86 + 0.16 * fh + 0.10 * vnoise(wco, 3.0, sd) + 0.12 * t
            rgb = base * s[:, None]
            set_colors(ob, np.clip(rgb, 0.0, 1.2))
        else:
            n1 = vnoise(wco, 0.9, sd); n2 = vnoise(wco, 2.6, sd + 1)
            s = 0.80 + 0.18 * n1 + 0.10 * n2 + 0.10 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1)
            s += 0.10 * S(z - zg, 2.0, 16.0)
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
    """锚点: Plain Axes 空物体, 大小 0.5; 位置相对建筑地面中心 (-45,25,12)"""
    c = CFG; col = cols["Windmill_Anchors"]; pl = c["place"]; tw = c["tower"]; se = c["seal"]
    def tower_r(zr): return tw["r_bottom"] + (tw["r_top"] - tw["r_bottom"]) * (zr - tw["z0"]) / tw["height"]
    y_seal = -(tower_r(se["z_center"]) + 0.03)
    y_door_front = -(tw["r_bottom"] - c["door"]["recess"])
    defs = [
        ("ANCHOR_Windmill_seal", (0.0, y_seal, se["z_center"]), None),            # 朝 -Y (旋转 0)
        ("ANCHOR_blade_hub", (0.0, c["hub"]["y"], c["hub"]["z"]), None),          # 轮毂中心 相对 (0,-1.5,12.5)
        ("ANCHOR_Windmill_door_enter", (0.0, y_door_front - 1.5, 0.0), None),     # 门前 1.5m 地面
        ("ANCHOR_fx_flour", (2.0, 0.0, 1.0), None),                              # +X 2m, 高 1m
    ]
    objs = {}
    for name, loc_l, mode in defs:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors"]["size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        objs[name] = ob
    return objs

def build_collision(cols):
    """碰撞代理: 圆台/盒体, 命名 COL_, 线框显示, 不渲染; 无材质(仅 UV+Col)"""
    c = CFG; col = cols["Windmill_Collision"]; tw = c["tower"]; b = c["base"]; objs = {}
    grey = COL["stone_shade"]
    def finish(ob):
        me = ob.data; make_uv(me)
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = grey
        attr.data.foreach_set("color", rgba.ravel())
        ob.display_type = 'WIRE'; ob.hide_render = True
        return ob
    g = Geo(); g.add_frustum(0, 0, 0.0, tw["z0"] + tw["height"], b["radius_bottom"], tw["r_top"], c["collision"]["tower_segs"])
    objs["COL_Windmill_Tower"] = finish(make_object("COL_Windmill_Tower", g, col, mats=None, recalc=True))
    sb = c["collision"]["stairs"]; g = Geo()
    g.add_box(((sb["x0"] + sb["x1"]) / 2, (sb["y0"] + sb["y1"]) / 2, (sb["z0"] + sb["z1"]) / 2),
              (sb["x1"] - sb["x0"], sb["y1"] - sb["y0"], sb["z1"] - sb["z0"]))
    objs["COL_Stairs"] = finish(make_object("COL_Stairs", g, col, mats=None, recalc=True))
    for nm, org, size in c["collision"]["props"]:
        g = Geo(); g.add_box((org[0], org[1], org[2] + size[2] / 2), size)
        objs[nm] = finish(make_object(nm, g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs

# ----------------------------------------------------------------------------- rotation tests
def rotation_test(objs):
    print("\n=== PART 旋转测试 (绕各自旋转轴转 30°, 再转回) ===")
    ok_all = True
    for name, axis in (("PART_Blades", 'Y'), ("PART_Cap", 'Z')):
        ob = objs[name]; bpy.context.view_layer.update()
        P0 = [ob.matrix_world @ v.co for v in ob.data.vertices]; o0 = ob.location.copy()
        ob.rotation_euler = (0.0, math.radians(30.0) if axis == 'Y' else 0.0, math.radians(30.0) if axis == 'Z' else 0.0)
        bpy.context.view_layer.update()
        P30 = [ob.matrix_world @ v.co for v in ob.data.vertices]
        moved = max((a - b).length for a, b in zip(P0, P30))
        t = ob.matrix_world.translation
        if axis == 'Y': drift_axis = max(abs(t.x - o0.x), abs(t.z - o0.z))
        else: drift_axis = math.hypot(t.x - o0.x, t.y - o0.y)
        ob.rotation_euler = (0.0, 0.0, 0.0); bpy.context.view_layer.update()
        P2 = [ob.matrix_world @ v.co for v in ob.data.vertices]
        drift = max((a - b).length for a, b in zip(P0, P2))
        ok = moved > 0.1 and drift_axis < 1e-5 and drift < 1e-5; ok_all &= ok
        print("  %-12s 轴=%s 原点=(%.2f,%.2f,%.2f)  30°时最大顶点位移=%.3f m  轴心漂移=%.2e m  转回后漂移=%.2e m  %s" %
              (name, axis, o0.x, o0.y, o0.z, moved, drift_axis, drift, "PASS" if ok else "FAIL"))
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
def report(objs, ov_objs, anchors, col_objs, files, rot_ok):
    c = CFG; col = bpy.data.collections[c["asset"]]; pl = c["place"]
    print("\n=== 对象列表 (集合 %s, 第 4 轮) ===" % c["asset"])
    total_tris = 0; rows = []; mats_used = set()
    for ob in col.objects:
        mn, mx = bbox_world(ob); sz = mx - mn
        tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        rows.append((ob.name, mn, mx, sz, tr))
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-22s tris=%4d  z:[%6.2f,%6.2f]  mats=%-12s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(m.replace("M_", "") for m in obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    props = [r for r in rows if r[0].startswith("PROP_")]
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 建筑(不含道具)包围盒 X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("本体+道具三角面: %d / 6000 (余量 %d) | 网格对象 %d (含 PROP_ %d, 最大 PROP %d / 150) | PART 旋转测试: %s" %
          (total_tris, 6000 - total_tris, len(rows), len(props), max(r[4] for r in props), "PASS" if rot_ok else "FAIL"))
    ov_tris = 0
    print("\n=== 污染覆盖层 (集合 Windmill_Overlay_Corrupt, 独立对象, M_Corrupt) ===")
    for ob in bpy.data.collections["Windmill_Overlay_Corrupt"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); ov_tris += tr
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-24s tris=%4d  z:[%6.2f,%6.2f]  mats=%s  Col=%s  UV=%d  (独立对象=%s)" %
              (ob.name, tr, mn.z, mx.z, ",".join(obm), "Y" if ob.data.color_attributes.get("Col") is not None else "N",
               len(ob.data.uv_layers), ob.users_collection[0].name == "Windmill_Overlay_Corrupt"))
    print("覆盖层三角面: %d / 2000 (余量 %d) | 覆盖层对象 %d 个 (预算 4 个独立对象)" % (ov_tris, 2000 - ov_tris, len(ov_objs)))
    print("本资产材质 %d 个: %s | 对象: 本体 %d + 覆盖层 %d + 锚点 %d + 碰撞 %d" %
          (len(mats_used), sorted(mats_used), len(rows), len(ov_objs), len(anchors), len(col_objs)))
    print("\n=== 锚点 (集合 Windmill_Anchors, Empty/Plain Axes, size %.1f) ===" % c["anchors"]["size"])
    for ob in bpy.data.collections["Windmill_Anchors"].objects:
        rot = [round(math.degrees(a), 1) for a in ob.rotation_euler]
        print("  %-20s type=%s display=%s size=%.1f loc=(%.2f, %.2f, %.2f) rot_deg=%s  (相对建筑地面中心: %.2f, %.2f, %.2f)" %
              (ob.name, ob.type, ob.empty_display_type, ob.empty_display_size, *ob.location, rot,
               ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2]))
    col_tris = 0
    print("\n=== 碰撞代理 (集合 Windmill_Collision, 线框, 不渲染) ===")
    for ob in bpy.data.collections["Windmill_Collision"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); col_tris += tr
        print("  %-12s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]  mats=%d Col=%s" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z,
               len(ob.data.materials), "Y" if ob.data.color_attributes.get("Col") is not None else "N"))
    print("碰撞代理(不计面数): %d 三角面, %d 个对象 (COL_Windmill_Tower 圆台 + COL_Stairs 楼梯盒 + COL_Props 3 盒)" % (col_tris, len(col_objs)))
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
    for ob in list(col.objects) + list(bpy.data.collections["Windmill_Overlay_Corrupt"].objects):
        a = ob.data.color_attributes.get("Col")
        if not a: continue
        arr = np.empty(len(a.data) * 4, np.float32); a.data.foreach_get("color", arr); arr = arr.reshape(-1, 4)[:, :3]
        print("  %-22s mean=(%.2f,%.2f,%.2f)  min=%.2f max=%.2f" % (ob.name, *arr.mean(axis=0), arr.min(), arr.max()))
    # 规格对比
    tw = c["tower"]; zb = pl[2]; z_top = tw["z0"] + tw["height"]
    def tower_r(z): return tw["r_bottom"] + (tw["r_top"] - tw["r_bottom"]) * (z - tw["z0"]) / tw["height"]
    def bb(n):
        mn, mx = bbox_world(objs[n]); return mx - mn, mn, mx
    co = np.empty(len(objs["PART_Blades"].data.vertices) * 3, np.float32); objs["PART_Blades"].data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3) + np.array(objs["PART_Blades"].location, np.float32)
    hub = objs["PART_Blades"].location
    rr = np.hypot(co[:, 0] - hub.x, co[:, 2] - hub.z)
    blade_len = float(rr.max() - c["blades"]["stock_from"]); blade_span = 2 * float(rr.max())
    st = c["stairs"]
    # 全旋转范围间隙 (叶片绕 Y 轴任意转动时): 顶点距轮毂轴心半径 rho 可转到竖直向下 (x=0, z=12.5-rho), 取该姿态与塔身/风帽表面比较
    clearance = 99.0; worst = None; cap_r_b, cap_h_b = c["cap"]["radius"], c["cap"]["height"]
    z_hub = c["hub"]["z"]
    for (px_, py_, pz_) in co:
        xr = px_ - pl[0]; yr = py_ - pl[1]; zr = pz_ - zb
        rho_v = math.hypot(xr, zr - z_hub)
        if rho_v < 0.9: continue
        for zc_ in (z_hub - rho_v, z_hub + rho_v):
            if tw["z0"] - 0.3 <= zc_ <= z_top: surf = tower_r(min(max(zc_, tw["z0"]), z_top))
            elif z_top < zc_ <= z_top + cap_h_b: surf = cap_r_b * (1.0 - (zc_ - z_top) / cap_h_b)
            else: continue
            cl = math.hypot(0.0, yr) - surf
            if cl < clearance: clearance = cl; worst = (round(float(yr), 2), round(float(zc_), 2), round(surf, 2), round(float(rho_v), 2))
    # 与正门石框前表面的前向间隙: 绕 Y 轴旋转不改变 y, 全部叶片顶点均在门框前方 => 取最靠后的叶片顶点 y
    df_front = -(tw["r_bottom"] + c["door_frame"]["protrude"])
    blade_pts = [(px_ - pl[0], py_ - pl[1], pz_ - zb) for (px_, py_, pz_) in co if math.hypot(px_ - pl[0], pz_ - zb - z_hub) > 0.9]
    door_gap = (df_front - max(y for (_, y, _) in blade_pts)) if blade_pts else 99.0
    spec = [
        ("石基外径", 8.0, bb("Windmill_Base")[0].x), ("石基高", 1.2, bb("Windmill_Base")[0].z),
        ("塔身总高(到塔顶)", 11.0, bb("Windmill_Tower")[2].z - zb),
        ("中间石带高", c["band"]["height"], bb("Windmill_StoneBand")[0].z),
        ("风帽底径", 5.2, c["cap"]["radius"] * 2), ("风帽高", 3.0, c["cap"]["height"]),
        ("塔顶最高点(含杆头球)", None, bb("PART_Cap")[2].z - zb), ("尾梁长", 5.0, c["tailpole"]["length"]),
        ("正门宽", 1.6, bb("Windmill_Door")[0].x), ("正门高", 2.4, bb("Windmill_Door")[0].z),
        ("小木门宽(Y向)", 0.9, bb("Windmill_StairDoor")[0].y), ("小木门高", 1.8, bb("Windmill_StairDoor")[0].z),
        ("楼梯级数", 12.0, float(st["count"])), ("楼梯平台高度(设计值)", 5.5, float(st["landing_z"])),
        ("叶片数", 4.0, float(c["blades"]["count"])), ("单片叶片长(主梁)", 9.0, blade_len), ("叶片宽(主梁+帆面)", 2.0, c["blades"]["width"]),
        ("风车帆回转直径(2×半径)", None, blade_span), ("帆面最前层距塔心", None, -(bb("PART_Blades")[1].y - pl[1])),
        ("叶片全旋转范围到塔身/风帽最小间隙(应>0)", None, clearance), ("叶片到正门石框前向间隙(应>0)", None, door_gap),
        ("小窗数量", 3.0, float(len(c["windows"]["placements"]))), ("小窗凹深", 0.15, float(c["windows"]["recess"])),
        ("封印直径", 1.2, bb("SEAL_Wind")[0].x), ("封印厚", 0.05, bb("SEAL_Wind")[0].y),
    ]
    print("\n=== 与规格对比 ===")
    for label, tgt, val in spec:
        if tgt is None:
            extra = ("  最紧点(|y|,z,该处半径,rho)=%s" % (worst,)) if "最小间隙" in label else ""
            print("  %-26s (参考) 实测 %8.3f%s" % (label, val, extra)); continue
        dev = val - tgt; pct = dev / tgt * 100.0
        print("  %-26s 规格 %7.3f  实测 %8.3f  偏差 %+7.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= 5.0 + 1e-6 else "CHECK"))
    print("\nPART 原点: PART_Blades=(%.2f,%.2f,%.2f) 相对=(%.2f,%.2f,%.2f) 轴=Y | PART_Cap=(%.2f,%.2f,%.2f) 相对=(%.2f,%.2f,%.2f) 轴=Z" %
          (*objs["PART_Blades"].location, objs["PART_Blades"].location.x - pl[0], objs["PART_Blades"].location.y - pl[1], objs["PART_Blades"].location.z - pl[2],
           *objs["PART_Cap"].location, objs["PART_Cap"].location.x - pl[0], objs["PART_Cap"].location.y - pl[1], objs["PART_Cap"].location.z - pl[2]))
    print("SEAL_Wind 原点: (%.2f, %.2f, %.2f) 相对=(%.2f, %.2f, %.2f)" % (*objs["SEAL_Wind"].location, objs["SEAL_Wind"].location.x - pl[0], objs["SEAL_Wind"].location.y - pl[1], objs["SEAL_Wind"].location.z - pl[2]))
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
    rot_ok = rotation_test(objs)
    cam = setup_preview_rig(); pl = c["place"]
    def rel(p): return (p[0] + pl[0], p[1] + pl[1], p[2] + pl[2])
    col_ov = cols["Windmill_Overlay_Corrupt"]
    files = []
    std_views = [
        ("front", rel((0.0, -46.0, 12.2)), rel((0.0, 0.0, 10.6)), 42, (1024, 1024), None),
        ("side", rel((46.0, 0.5, 12.2)), rel((0.0, 0.5, 10.6)), 42, (1024, 1024), None),
        ("three_quarter", rel((30.0, -34.0, 20.5)), rel((0.0, 0.3, 10.0)), 40, (1024, 1024), None),
        ("top", rel((0.0, 0.5, 46.0)), rel((0.0, 0.5, 0.0)), 42, (1024, 1024), (0.0, 0.0, 0.0)),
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
        ("r4_detail_corrupt_door", rel((2.2, -10.5, 3.6)), rel((0.0, -3.4, 2.5)), 42, (1024, 1024)),
        ("r4_detail_corrupt_blades", rel((10.5, -15.5, 13.5)), rel((0.5, -3.6, 12.6)), 40, (1024, 1024)),
        ("r4_detail_corrupt_base", rel((-8.6, -10.8, 4.8)), rel((-1.4, -1.2, 1.9)), 38, (1024, 1024)),
        ("r4_detail_corrupt_tower", rel((11.0, -12.0, 9.0)), rel((0.6, -1.2, 6.2)), 42, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    # ---- 放置验证图 (显示地形, 污染状态)
    files.append(lp.placed_terrain_shot(bpy.context.scene, cam, c["asset"], rel((18.0, -74.0, 24.0)), rel((0.0, 0.0, 10.0)), 50, os.path.join(PREVIEW_DIR, "%s_r4_placed_on_terrain.png" % c["asset"])))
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

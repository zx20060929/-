# -*- coding: utf-8 -*-
# 《三塔之村》风语哨垒 (Windwatch) —— 风之堡垒: 高地上的骑士团信使站 (place=(-110,80,32), 台地 R18, 正门朝 -Y)
# 结构: 残破圆形石墙环(r14.6, 南门缺口 + 东侧坍塌缺口) + 南门楼(双塔+外木门铁条+旗帜) + 内院(3 只青铜风铃/石台/木架,
#   其中 3 号铃被石柱遮挡) + 石柱 5 根 + 主堡(9x5.4x6.4, 城齿, 石板坡顶, 内门风铃之门: 拱门+铁条+门楣 1/2/3 羽毛浮雕)
#   + 东北瞭望塔(3.6x3.6x11, 木桅杆, PART_Vane 青铜风向标可绕 Z 旋转) + 碎石堆
# 覆盖层 (M_Corrupt, <=2000): OVERLAY_Windwatch_Vines_Keep / Vines_Wall / Crystals
# 锚点 6: gate_enter / inner_gate / orb / bell_1..3 ; 碰撞 6 对象 ; 材质 4: M_Stone M_Wood M_Roof M_Accent (+ M_Corrupt 覆盖层)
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
    asset="Windwatch", round=4, seed=SEED,
    materials=dict(roughness=0.9, metallic=0.0, seal_emission_strength=0.0),
    place=(-110.0, 80.0, 32.0),
    collections=["Windwatch", "Windwatch_Overlay_Corrupt", "Windwatch_Collision", "Windwatch_Anchors"],
    wall=dict(r_mid=14.6, thickness=1.3, height=3.5, wedges=26, skip=[19, 6],
              broken={3: 1.5, 4: 1.9, 5: 2.4, 10: 2.0, 11: 2.7, 16: 1.7, 17: 2.2, 22: 2.4, 23: 1.8},
              merlon_w=0.62, merlon_t=0.42, merlon_h=0.55, bevel=0.045, jitter=0.02),
    gatehouse=dict(tower_x=2.35, tower_y=-14.10, tower_w=2.40, tower_d=2.60, tower_h=6.20,
                   gate_w=2.20, gate_h=3.30, gate_depth=0.34, segs=12),
    keep=dict(cx=0.0, cy=7.0, w=9.0, d=5.4, h=6.4, gate_w=2.4, gate_h=3.6, front_y=4.3,
              lintel_z=4.16, lintel_w=4.2, lintel_h=0.62, lintel_d=0.40),
    tower=dict(cx=4.0, cy=9.2, w=3.6, d=3.6, h=11.0, mast_h=2.5, vane_z=12.15),
    feathers=dict(groups=[(-1.25, 1), (0.0, 2), (1.25, 3)], fw=0.11, fh=0.42, gap=0.17, thick=0.05),
    windows=[  # (cx, cy, cz, sx, sy, sz)
        (-3.0, 4.28, 3.20, 0.34, 0.08, 1.05), (3.0, 4.28, 3.20, 0.34, 0.08, 1.05),
        (4.0, 7.38, 8.20, 0.28, 0.08, 0.95), (4.0, 7.38, 4.20, 0.28, 0.08, 0.95), (2.19, 9.2, 7.50, 0.08, 0.28, 0.95),
        (-2.35, -15.42, 4.15, 0.22, 0.08, 0.95), (2.35, -15.42, 4.15, 0.22, 0.08, 0.95),
        (-2.35, -15.42, 1.90, 0.22, 0.08, 0.80), (2.35, -15.42, 1.90, 0.22, 0.08, 0.80)],
    bell=dict(specs=[dict(name="bell_1", pos=(-6.2, 0.0), yaw=0.0), dict(name="bell_2", pos=(6.2, 0.0), yaw=180.0),
                     dict(name="bell_3", pos=(-3.2, 3.7), yaw=-90.0)],
              base1=(1.30, 1.30, 0.45), base2=(0.95, 0.95, 0.45), post_h=2.0, post=0.16,
              arm_len=0.95, arm_z=2.72, bell_x=0.80, bell_top=2.55, bell_segs=8, clapper_r=0.06),
    pillars=[(-3.2, 1.8, 3.5, 0.50), (-8.8, -5.2, 2.6, 0.48), (8.8, -5.2, 1.7, 0.48),
             (8.4, 2.6, 3.0, 0.48), (-9.0, 5.0, 1.3, 0.48)],
    rubble=dict(count=14, seed=SEED + 61),
    banners=[dict(center=(-2.35, -15.43, 5.45), size=(0.85, 0.05, 1.45)),
             dict(center=(2.35, -15.43, 5.45), size=(0.85, 0.05, 1.45))],
    overlay=dict(
        vines_keep=dict(pts=9, sides=4, tube_base=0.10,
                        specs=[dict(x0=-4.4, z0=0.2, z1=4.9, y0=4.18, wob=0.22, f=1.3, ph=0.0),
                               dict(x0=-3.5, z0=0.3, z1=5.4, y0=4.16, wob=0.18, f=1.1, ph=1.4),
                               dict(x0=-1.6, z0=3.7, z1=2.9, y0=4.00, wob=0.16, f=1.4, ph=2.1),
                               dict(x0=2.9, z0=0.2, z1=4.6, y0=4.17, wob=0.24, f=1.2, ph=0.8),
                               dict(x0=4.3, z0=0.4, z1=5.2, y0=4.19, wob=0.20, f=1.0, ph=2.6)]),
        vines_wall=dict(pts=8, sides=4, tube_base=0.09,
                        specs=[dict(th0=20.0, turns=0.16, z1=3.1, rk=1.0), dict(th0=152.0, turns=-0.15, z1=3.3, rk=0.95),
                               dict(th0=218.0, turns=0.14, z1=2.8, rk=0.85), dict(th0=320.0, turns=-0.13, z1=3.0, rk=0.9)]),
        crystals=dict(clusters=[(28.0, 5), (150.0, 5), (205.0, 4), (322.0, 4)], ring_r=13.72, z_base=0.02,
                      h_range=(0.25, 0.56), r_range=(0.045, 0.085), sides=4),
    ),
    anchors=dict(order=["ANCHOR_Windwatch_gate_enter", "ANCHOR_Windwatch_inner_gate", "ANCHOR_Windwatch_orb",
                        "ANCHOR_Windwatch_bell_1", "ANCHOR_Windwatch_bell_2", "ANCHOR_Windwatch_bell_3"], size=0.5),
    collision=dict(ring_segs=10, ring_skip_deg=[270.0], ring_box=(7.2, 1.3, 3.5)),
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
    def add_wedge_block(self, cx, cy, r_mid, thick, z0, z1, a0, a1, slot=0):
        ri, ro = r_mid - thick / 2, r_mid + thick / 2
        c0, s0 = math.cos(a0), math.sin(a0); c1, s1 = math.cos(a1), math.sin(a1)
        verts = [(cx + ri * c0, cy + ri * s0, z0), (cx + ro * c0, cy + ro * s0, z0), (cx + ro * c0, cy + ro * s0, z1), (cx + ri * c0, cy + ri * s0, z1),
                 (cx + ri * c1, cy + ri * s1, z0), (cx + ro * c1, cy + ro * s1, z0), (cx + ro * c1, cy + ro * s1, z1), (cx + ri * c1, cy + ri * s1, z1)]
        faces = [(1, 5, 6, 2), (0, 3, 7, 4), (3, 2, 6, 7), (0, 4, 5, 1), (0, 1, 2, 3), (4, 7, 6, 5)]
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

def Rot(rx=0.0, ry=0.0, rz=0.0):
    return Euler((math.radians(rx), math.radians(ry), math.radians(rz)), 'XYZ').to_matrix()

def hex2lin(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)

def S(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t)

PALETTE_HEX = dict(
    stone="#CBD0D4", stone_shade="#989FA8", stone_light="#E9ECEE", moss="#6E9C74",
    wood="#7E7466", wood_dark="#4F483F", wood_light="#A89E8E", wood_cut="#C9A06B",
    roof="#6E7B8A", roof_dark="#4B5664", roof_light="#95A4B4",
    metal="#6B6F73", metal_light="#959A9E", metal_dark="#40444A",
    bronze="#C08A3E", bronze_light="#EDC26E", bronze_dark="#7C5522", patina="#5E9486",
    banner="#3F8F8C", banner_light="#7FC4BE", banner_dark="#275E5E",
    feather="#E9DDB4", feather_shade="#B8A97E",
    window_dark="#2A2A36", corrupt="#3A2A4F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB",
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
    theta = np.arctan2(y, x)
    n_big = vnoise(wco, 0.35, sd); n_mid = vnoise(wco, 1.2, sd + 1)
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
        mw = np.clip(S(zbase + moss_h - z, 0.0, moss_h) * (0.35 + 0.90 * blot), 0, 1) * 0.55
        moss_col = COL["moss"][None, :] * (0.78 + 0.16 * (0.5 + 0.5 * n_mid))[:, None]
        rgb = rgb * (1 - mw[:, None]) + moss_col * mw[:, None]
    return rgb

def metal_paint(wco, nrm, fh, sd, base_dark="metal_dark", base="metal", base_light="metal_light"):
    s_ = 0.88 + 0.10 * vnoise(wco, 2.2, sd) + 0.14 * np.clip(nrm[:, 2], -1, 1) + 0.05 * fh
    s_ = np.clip(s_, 0.5, 1.25)
    rgb = mixc(COL[base_dark], COL[base], (s_ - 0.55) / 0.38)
    hi = np.clip((s_ - 1.0) / 0.2, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL[base_light][None, :] * hi
    return warm_cool(rgb, s_)

def bronze_paint(wco, nrm, fh, sd):
    rgb = metal_paint(wco, nrm, fh, sd, "bronze_dark", "bronze", "bronze_light")
    pat = np.clip(0.5 + 0.5 * vnoise(wco, 1.8, sd + 5) - 0.25, 0, 1) * (0.35 + 0.4 * np.clip(-nrm[:, 2], 0, 1))
    return rgb * (1 - pat[:, None] * 0.5) + COL["patina"][None, :] * pat[:, None] * 0.5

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

def planks_paint(wco, nrm, fh, along, half_w, n_plank, tones, zbase, sd, moss_h=0.5, grain_freq=(3.0, 1.0, 0.22)):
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
        mw = np.clip(S(zbase + moss_h - wco[:, 2], 0.0, moss_h) * (0.35 + 0.55 * blot), 0, 1) * 0.35
        rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.8 * mw[:, None]
    return rgb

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

def bbox_world(ob):
    pts = [ob.matrix_world @ v.co for v in ob.data.vertices]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return mn, mx

def bell_center_local(sp, bl):
    a = math.radians(sp["yaw"])
    return (sp["pos"][0] + bl["bell_x"] * math.cos(a), sp["pos"][1] + bl["bell_x"] * math.sin(a), bl["bell_top"] - 0.34)

# ----------------------------------------------------------------------------- build
def build(cols, mats):
    c = CFG; col = cols[c["asset"]]; objs = {}
    wl = c["wall"]; gh = c["gatehouse"]; kp = c["keep"]; tw = c["tower"]; bl = c["bell"]; fw = c["feathers"]

    # ---- 残破圆形石墙环 (南门缺口跳过楔块 19, 东侧坍塌缺口跳过 6; 若干楔块降低为残墙)
    g = Geo(); nw = wl["wedges"]; step = 2 * math.pi / nw
    for i in range(nw):
        if i in wl["skip"]: continue
        a0 = i * step; a1 = (i + 1) * step
        h_ = wl["broken"].get(i, wl["height"] + 0.28 * math.sin(i * 1.7 + 0.4))
        g.add_wedge_block(0.0, 0.0, wl["r_mid"], wl["thickness"], 0.0, h_, a0 - 0.006, a1 + 0.006, slot=SLOT_STONE)
        if h_ > 2.9 and (i % 2 == 0):   # 城齿 (完整墙段隔块一个)
            ac = (a0 + a1) / 2; rr_ = wl["r_mid"]
            rotz = Rot(rz=math.degrees(ac) + 90.0)
            g.add_box((rr_ * math.cos(ac), rr_ * math.sin(ac), h_ + wl["merlon_h"] / 2 - 0.02),
                      (wl["merlon_w"], wl["merlon_t"], wl["merlon_h"]), rot=rotz, slot=SLOT_STONE)
    objs["Windwatch_WallRing"] = make_object("Windwatch_WallRing", g, col, mats=mats, bevel=wl["bevel"], jitter=wl["jitter"], seed=SEED + 1)

    # ---- 南门楼 (双塔 + 门洞上过梁墙 + 塔顶城齿)
    g = Geo(); tx = gh["tower_x"]; ty = gh["tower_y"]; twd = gh["tower_w"]; th_ = gh["tower_h"]
    g.add_box((0.0, ty, (3.6 + th_) / 2), (2.34, gh["tower_d"], th_ - 3.6), slot=SLOT_STONE)     # 门洞上方过梁墙 z 3.6..6.2
    for sx in (-1, 1):
        g.add_box((sx * tx, ty, th_ / 2), (twd, gh["tower_d"], th_), slot=SLOT_STONE)
        for yy in (ty - gh["tower_d"] / 2 + 0.22, ty + gh["tower_d"] / 2 - 0.22):
            for dxm in (-0.80, 0.0, 0.80):
                g.add_box((sx * tx + dxm, yy, th_ + 0.26), (0.55, 0.42, 0.55), slot=SLOT_STONE)
    for yy in (ty - gh["tower_d"] / 2 + 0.22, ty + gh["tower_d"] / 2 - 0.22):
        for dxm in (-0.62, 0.62):
            g.add_box((dxm, yy, th_ + 0.26), (0.52, 0.42, 0.55), slot=SLOT_STONE)
    # 外门石拱框 (5 拱石 + 2 门柱)
    rad = gh["gate_w"] / 2; zs = gh["gate_h"] - rad; ro_, ri_ = 1.42, rad + 0.02; Rm = (ro_ + ri_) / 2
    y_fr = ty - gh["tower_d"] / 2 + gh["gate_depth"] / 2      # 前脸与塔前齐平 (前端略凸)
    nv = 5; vspan = 180.0 / nv
    for k in range(nv):
        ph_ = vspan * (k + 0.5); px_ = Rm * math.cos(math.radians(ph_)); pz_ = zs + Rm * math.sin(math.radians(ph_))
        sx_ = 2 * Rm * math.sin(math.radians(vspan / 2)) + 0.03
        g.add_box((px_, y_fr, pz_), (sx_, gh["gate_depth"], ro_ - ri_), rot=Rot(ry=90.0 - ph_), slot=SLOT_STONE)
    jc = (ro_ + ri_) / 2 + 0.005; jw = ro_ - ri_ + 0.01
    for sgn in (-1, 1):
        g.add_box((sgn * jc, y_fr, (zs + 0.10) / 2), (jw, gh["gate_depth"], zs + 0.10), slot=SLOT_STONE)
    objs["Windwatch_Gatehouse"] = make_object("Windwatch_Gatehouse", g, col, mats=mats, bevel=0.06, jitter=0.016, seed=SEED + 2)

    # ---- 外木门 (拱门 2.2 x 3.3) + 铁条门环
    g = Geo(); y_door = ty - 0.95; t_ = 0.18
    g.add_box((0.0, y_door, zs / 2), (gh["gate_w"], t_, zs), slot=SLOT_WOOD)
    g.add_cyl_between((0.0, y_door - t_ / 2, zs), (0.0, y_door + t_ / 2, zs), rad, gh["segs"], slot=SLOT_WOOD)
    objs["Windwatch_OuterGate"] = make_object("Windwatch_OuterGate", g, col, mats=mats, bevel=0.02, jitter=0.010, seed=SEED + 3)
    g = Geo(); yg_ = y_door - t_ / 2
    for zst in (1.05, 2.05):
        g.add_box((0.0, yg_ - 0.02, zst), (2.20, 0.04, 0.13), slot=SLOT_ACCENT)
    g.add_box((0.0, yg_ - 0.02, 1.55), (0.12, 0.04, 1.9), slot=SLOT_ACCENT)
    gr = Geo(); gr.add_lathe([(0.10, -0.022), (0.144, -0.022), (0.144, 0.022), (0.10, 0.022), (0.10, -0.022)], 8, 0.0, 0.0, slot=SLOT_ACCENT)
    Rx = Rot(rx=90.0); gr.v = [tuple(Rx @ Vector(p) + Vector((0.0, yg_ - 0.055, 1.55))) for p in gr.v]; g.merge(gr)
    objs["Windwatch_OuterGateIron"] = make_object("Windwatch_OuterGateIron", g, col, mats=mats, seed=SEED + 4)

    # ---- 主堡 (9x5.4x6.4, 城齿, 石板坡顶, 内门石拱框 + 门楣石板)
    g = Geo(); kcx, kcy = kp["cx"], kp["cy"]; kw_, kd_, kh_ = kp["w"], kp["d"], kp["h"]
    g.add_box((kcx, kcy, kh_ / 2), (kw_, kd_, kh_), slot=SLOT_STONE)
    ky_front = kcy - kd_ / 2; ky_back = kcy + kd_ / 2
    for dxm in (-3.75, -2.25, -0.75, 0.75, 2.25, 3.75):
        g.add_box((kcx + dxm, ky_front + 0.25, kh_ + 0.26), (0.75, 0.42, 0.55), slot=SLOT_STONE)
        g.add_box((kcx + dxm, ky_back - 0.25, kh_ + 0.26), (0.75, 0.42, 0.55), slot=SLOT_STONE)
    for dym in (-1.35, 0.0, 1.35):
        g.add_box((kcx - kw_ / 2 + 0.25, kcy + dym, kh_ + 0.26), (0.42, 0.75, 0.55), slot=SLOT_STONE)
    for dym in (-1.35, 0.0):
        g.add_box((kcx + kw_ / 2 - 0.25, kcy + dym, kh_ + 0.26), (0.42, 0.75, 0.55), slot=SLOT_STONE)
    # 内门拱框 (2.4 x 3.6)
    kgw = kp["gate_w"]; krad = kgw / 2; kzs = kp["gate_h"] - krad       # 2.4
    kro, kri = 1.46, krad + 0.02; kRm = (kro + kri) / 2
    kfr_y = ky_front - 0.10
    for k in range(nv):
        ph_ = vspan * (k + 0.5); px_ = kRm * math.cos(math.radians(ph_)); pz_ = kzs + kRm * math.sin(math.radians(ph_))
        sx_ = 2 * kRm * math.sin(math.radians(vspan / 2)) + 0.03
        g.add_box((px_, kfr_y, pz_), (sx_, 0.30, kro - kri), rot=Rot(ry=90.0 - ph_), slot=SLOT_STONE)
    kjc = (kro + kri) / 2 + 0.005; kjw = kro - kri + 0.01
    for sgn in (-1, 1):
        g.add_box((sgn * kjc, kfr_y, (kzs + 0.10) / 2), (kjw, 0.30, kzs + 0.10), slot=SLOT_STONE)
    # 门楣石板
    g.add_box((kcx, ky_front - 0.16, kp["lintel_z"]), (kp["lintel_w"], kp["lintel_d"], kp["lintel_h"]), slot=SLOT_STONE)
    objs["Windwatch_Keep"] = make_object("Windwatch_Keep", g, col, mats=mats, bevel=0.05, jitter=0.018, seed=SEED + 5)
    # 主堡坡顶 (石板, 四坡)
    g = Geo(); g.add_frustum(kcx, kcy, kh_ + 0.01, kh_ + 0.93, 4.30, 0.75, 4, phase=math.pi / 4, slot=SLOT_ROOF)
    objs["Windwatch_KeepRoof"] = make_object("Windwatch_KeepRoof", g, col, mats=mats, bevel=0.0, jitter=0.012, seed=SEED + 6)

    # ---- 风铃之门: 内木门 + 铁条 + 门楣 1/2/3 羽毛浮雕
    g = Geo(); kyd = ky_front - 0.16; kt_ = 0.16
    g.add_box((kcx, kyd, kzs / 2), (kgw, kt_, kzs), slot=SLOT_WOOD)
    g.add_cyl_between((kcx, kyd - kt_ / 2, kzs), (kcx, kyd + kt_ / 2, kzs), krad, 14, slot=SLOT_WOOD)
    objs["Windwatch_InnerGate"] = make_object("Windwatch_InnerGate", g, col, mats=mats, bevel=0.02, jitter=0.010, seed=SEED + 7)
    g = Geo(); kyg_ = kyd - kt_ / 2
    for zst in (1.15, 2.10, 3.05):
        g.add_box((kcx, kyg_ - 0.02, zst), (2.40, 0.04, 0.13), slot=SLOT_ACCENT)
    g.add_box((kcx, kyg_ - 0.02, kp["gate_h"] / 2), (0.12, 0.04, kp["gate_h"] - 0.7), slot=SLOT_ACCENT)
    gr = Geo(); gr.add_lathe([(0.115, -0.024), (0.163, -0.024), (0.163, 0.024), (0.115, 0.024), (0.115, -0.024)], 8, 0.0, 0.0, slot=SLOT_ACCENT)
    gr.v = [tuple(Rx @ Vector(p) + Vector((kcx, kyg_ - 0.06, 1.75))) for p in gr.v]; g.merge(gr)
    objs["Windwatch_InnerGateIron"] = make_object("Windwatch_InnerGateIron", g, col, mats=mats, seed=SEED + 8)
    # 羽毛浮雕 (1,2,3 组; 米白骨质色)
    g = Geo(); fy_back = ky_front - 0.16 - kp["lintel_d"] / 2; fy_front = fy_back - fw["thick"]
    fhh = fw["fh"]; fww = fw["fw"]
    poly_base = [(0.0, -fhh / 2), (fww / 2, -fhh * 0.12), (fww * 0.28, fhh * 0.42), (0.0, fhh / 2), (-fww * 0.28, fhh * 0.42), (-fww / 2, -fhh * 0.12)]
    for (gx_, cnt) in fw["groups"]:
        for j in range(cnt):
            ox_ = (j - (cnt - 1) / 2.0) * fw["gap"]
            g.add_prism_xz(poly_base, fy_back, fy_front, cx=kcx + gx_ + ox_, cz=kp["lintel_z"], slot=SLOT_ACCENT, cap_back=True)
    objs["Windwatch_FeatherMarks"] = make_object("Windwatch_FeatherMarks", g, col, mats=mats, seed=SEED + 9)

    # ---- 暗窗/箭孔
    g = Geo()
    for (wx, wy, wz, sx_, sy_, sz_) in c["windows"]:
        g.add_box((wx, wy, wz), (sx_, sy_, sz_), slot=SLOT_ACCENT)
    objs["Windwatch_Windows"] = make_object("Windwatch_Windows", g, col, mats=mats, seed=SEED + 10)

    # ---- 东北瞭望塔 (3.6x3.6x11 + 城齿 + 木桅杆)
    g = Geo(); tcx, tcy = tw["cx"], tw["cy"]; tw_, td_, th2 = tw["w"], tw["d"], tw["h"]
    g.add_box((tcx, tcy, th2 / 2), (tw_, td_, th2), slot=SLOT_STONE)
    for dxm in (-1.2, 0.0, 1.2):
        for yy in (tcy - td_ / 2 + 0.22, tcy + td_ / 2 - 0.22):
            g.add_box((tcx + dxm, yy, th2 + 0.24), (0.55, 0.42, 0.50), slot=SLOT_STONE)
    for dym in (-1.2, 1.2):
        for xx in (tcx - tw_ / 2 + 0.22, tcx + tw_ / 2 - 0.22):
            g.add_box((xx, tcy + dym, th2 + 0.24), (0.42, 0.55, 0.50), slot=SLOT_STONE)
    g.add_cyl_between((tcx, tcy, th2), (tcx, tcy, th2 + tw["mast_h"]), 0.10, 8, slot=SLOT_WOOD)
    g.add_box((tcx, tcy, th2 + tw["mast_h"] - 0.05), (0.34, 0.34, 0.16), slot=SLOT_WOOD)
    objs["Windwatch_WatchTower"] = make_object("Windwatch_WatchTower", g, col, mats=mats, bevel=0.06, jitter=0.016, seed=SEED + 11)

    # ---- PART_Vane: 青铜风向标 (原点=桅杆顶风标轴心 (4.0,9.2,12.15), 绕 Z 旋转)
    org_v = (tw["cx"], tw["cy"], tw["vane_z"]); g = Geo()
    g.add_ring_disc((0.0, 0.0, 0.0), (0.0, 0.0, 1.0), 0.30, 0.22, 0.05, 10, slot=SLOT_ACCENT)         # 套在桅杆上的环
    zsh = 0.75                                                                                          # 风标高度 (局部)
    g.add_box((0.0, 0.0, zsh), (1.70, 0.07, 0.09), slot=SLOT_ACCENT)                                    # 箭杆 (沿 X)
    g.add_prism_xz([(0.0, 0.16), (0.30, 0.0), (0.0, -0.16)], -0.025, 0.025, cx=0.85, cz=zsh - 0.0, slot=SLOT_ACCENT, cap_back=True)  # 箭头 (XZ 内三角, 指向 +X)
    g.add_box((-0.78, 0.0, zsh + 0.14), (0.36, 0.04, 0.30), rot=Rot(ry=28.0), slot=SLOT_ACCENT)          # 尾翼 x2 (在 XZ 竖面内张开)
    g.add_box((-0.78, 0.0, zsh - 0.14), (0.36, 0.04, 0.30), rot=Rot(ry=-28.0), slot=SLOT_ACCENT)
    g.shift(org_v[0], org_v[1], org_v[2])
    objs["PART_Vane"] = make_object("PART_Vane", g, col, origin=org_v, mats=mats, bevel=0.0, jitter=0.004, seed=SEED + 12)

    # ---- 三只风铃: 石台 + 木架 + 青铜铃 (3 号铃被 (-3.2,1.8) 石柱挡住)
    g_ped = Geo(); g_fr = Geo(); g_bell = Geo()
    prof = [(0.0, 0.0), (0.10, -0.03), (0.16, -0.10), (0.20, -0.24), (0.25, -0.44), (0.31, -0.60), (0.35, -0.66),
            (0.29, -0.64), (0.20, -0.46), (0.13, -0.26), (0.0, -0.16)]
    for sp in bl["specs"]:
        bx0, by0 = sp["pos"]; yaw = sp["yaw"]; a = math.radians(yaw)
        # pedestal (static local)
        b1 = bl["base1"]; b2 = bl["base2"]
        g_ped.add_box((bx0, by0, b1[2] / 2), b1, slot=SLOT_STONE)
        g_ped.add_box((bx0, by0, b1[2] + b2[2] / 2), b2, slot=SLOT_STONE)
        # frames + bells in pedestal-local frame (arm along +X), then rotate yaw around pedestal
        gf = Geo()
        gf.add_box((0.0, 0.0, b1[2] + b2[2] + bl["post_h"] / 2), (bl["post"], bl["post"], bl["post_h"]), slot=SLOT_WOOD)
        arm_z = bl["arm_z"]; ax0, ax1 = 0.08, bl["arm_len"]
        gf.add_box(((ax0 + ax1) / 2, 0.0, arm_z), (ax1 - ax0, 0.14, 0.12), slot=SLOT_WOOD)
        # brace (XZ in local plane)
        p0x, p0z = 0.06, 2.24; p1x, p1z = 0.52, arm_z - 0.05
        dxb, dzb = p1x - p0x, p1z - p0z; Lb = math.hypot(dxb, dzb); angb = math.degrees(math.atan2(-dzb, dxb))
        gf.add_box(((p0x + p1x) / 2, 0.0, (p0z + p1z) / 2), (Lb, 0.09, 0.09), rot=Rot(ry=angb), slot=SLOT_WOOD)
        gf.transform(Rot(rz=yaw), (bx0, by0, 0.0))
        g_fr.merge(gf)
        gb = Geo()
        # hanger bronze
        gb.add_cyl_between((bl["bell_x"], 0.0, arm_z - 0.06), (bl["bell_x"], 0.0, bl["bell_top"]), 0.035, 6, slot=SLOT_ACCENT)
        gb.add_lathe([(r_, bl["bell_top"] + zz_) for (r_, zz_) in prof], bl["bell_segs"], bl["bell_x"], 0.0, slot=SLOT_ACCENT)
        # clapper
        gb.add_cyl_between((bl["bell_x"], 0.0, bl["bell_top"] - 0.18), (bl["bell_x"], 0.0, bl["bell_top"] - 0.55), 0.018, 5, slot=SLOT_ACCENT)
        gb.add_sphere(bl["bell_x"], 0.0, bl["bell_top"] - 0.57, bl["clapper_r"], segs=6, rings=3, slot=SLOT_ACCENT)
        gb.transform(Rot(rz=yaw), (bx0, by0, 0.0))
        g_bell.merge(gb)
    objs["Windwatch_BellPedestals"] = make_object("Windwatch_BellPedestals", g_ped, col, mats=mats, bevel=0.035, jitter=0.012, seed=SEED + 13)
    objs["Windwatch_BellFrames"] = make_object("Windwatch_BellFrames", g_fr, col, mats=mats, bevel=0.02, jitter=0.008, seed=SEED + 14)
    objs["Windwatch_Bells"] = make_object("Windwatch_Bells", g_bell, col, mats=mats, bevel=0.0, jitter=0.004, seed=SEED + 15)

    # ---- 石柱 5 根 (含遮挡 3 号铃的石柱 (-3.2, 1.8))
    g = Geo()
    for (px_, py_, ph_, pr_) in c["pillars"]:
        g.add_box((px_, py_, 0.175), (1.30, 1.30, 0.35), slot=SLOT_STONE)
        g.add_cyl_between((px_, py_, 0.35), (px_, py_, ph_), pr_, 8, slot=SLOT_STONE)
        if ph_ > 2.4:
            g.add_box((px_, py_, ph_ + 0.11), (1.15, 1.15, 0.22), slot=SLOT_STONE)
    objs["Windwatch_Pillars"] = make_object("Windwatch_Pillars", g, col, mats=mats, bevel=0.0, jitter=0.015, seed=SEED + 16)

    # ---- 碎石堆 (东侧坍塌缺口附近为主)
    g = Geo(); rng = np.random.default_rng(c["rubble"]["seed"])
    for k in range(c["rubble"]["count"]):
        if k < 8:
            ang = rng.uniform(-0.28, 0.28); rr_ = rng.uniform(12.4, 15.2)
        else:
            ang = rng.uniform(0, 2 * math.pi); rr_ = rng.uniform(6.5, 12.5)
        if abs(((ang - math.pi / 2 + math.pi) % (2 * math.pi)) - math.pi) < 0.34:   # 避开南门道
            ang += 0.5
        px_, py_ = rr_ * math.cos(ang), rr_ * math.sin(ang)
        sz_ = (rng.uniform(0.35, 0.85), rng.uniform(0.30, 0.70), rng.uniform(0.22, 0.48))
        g.add_box((px_, py_, sz_[2] / 2 + 0.01), sz_, rot=Rot(rx=rng.uniform(-18, 18), ry=rng.uniform(-18, 18), rz=rng.uniform(0, 180)), slot=SLOT_STONE)
    objs["Windwatch_Rubble"] = make_object("Windwatch_Rubble", g, col, mats=mats, bevel=0.03, jitter=0.012, seed=SEED + 17)

    # ---- 旗帜 (门楼双塔前, 青绿破布)
    g = Geo()
    for bn in c["banners"]:
        g.add_box(bn["center"], bn["size"], slot=SLOT_ACCENT)
        cx_, cy_, cz_ = bn["center"]; sx_, sy_, sz_ = bn["size"]
        sgn = 1.0 if cx_ > 0 else -1.0
        g.add_box((cx_ - sgn * 0.16, cy_, cz_ - sz_ / 2 - 0.18), (sx_ * 0.52, sy_, 0.40), slot=SLOT_ACCENT)
        g.add_box((cx_ + sgn * 0.25, cy_, cz_ - sz_ / 2 - 0.10), (sx_ * 0.30, sy_, 0.24), slot=SLOT_ACCENT)
    objs["Windwatch_Banners"] = make_object("Windwatch_Banners", g, col, mats=mats, bevel=0.0, jitter=0.006, seed=SEED + 18)
    return objs

# ----------------------------------------------------------------------------- vertex color painting
def paint_all(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    wl = c["wall"]; kp = c["keep"]; tw = c["tower"]; gh = c["gatehouse"]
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

        if name == "Windwatch_WallRing":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 23.0, 0.9, zg, moss_h=1.1, bottom_dark=0.20, bottom_h=1.0)
            blot = 0.5 + 0.5 * vnoise(wco, 0.7, sd + 9)
            mw = np.clip(S(nrm[:, 2], 0.35, 0.95) * (blot - 0.28) * 0.8, 0, 1) * 0.30
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.80 * mw[:, None]
            set_colors(ob, rgb)
        elif name in ("Windwatch_Gatehouse", "Windwatch_Keep", "Windwatch_WatchTower"):
            rgb = stone_rgb(wco, nrm, fh, area, sd, 18.0, 0.8, zg, moss_h=0.55, bottom_dark=0.18, bottom_h=0.9)
            # 风化雨痕 (竖向深色条纹)
            streak = vnoise(wco, (1.6, 1.6, 0.18), sd + 7)
            s_ = 1.0 - 0.10 * np.clip(streak, 0, 1) * (1 - S(zr, 0.0, 1.0))
            rgb = rgb * s_[:, None]
            blot = 0.5 + 0.5 * vnoise(wco, 0.9, sd + 9)
            mw = np.clip(S(zg + 1.2 - wco[:, 2], 0, 1.2) * (blot - 0.25) * 0.7, 0, 1) * 0.35
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.78 * mw[:, None]
            if name == "Windwatch_WatchTower":
                is_wood = (pm == "M_Wood")
                if is_wood.any():
                    rgb[is_wood] = wood_paint(wco[is_wood], nrm[is_wood], fh[is_wood], sd + 2, lighten=-0.02, freq=(2.0, 2.0, 0.8))
            set_colors(ob, rgb)
        elif name in ("Windwatch_BellPedestals", "Windwatch_Pillars"):
            set_colors(ob, stone_rgb(wco, nrm, fh, area, sd, 9.0, 2.0, zg, moss_h=0.55, bottom_dark=0.20, bottom_h=0.7))
        elif name == "Windwatch_Rubble":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 7.0, 2.4, zg, moss_h=0.30, bottom_dark=0.15, bottom_h=0.3)
            blot = 0.5 + 0.5 * vnoise(wco, 1.1, sd + 9)
            mw = np.clip((blot - 0.40) * 1.0 * S(nrm[:, 2], 0.3, 0.9), 0, 1) * 0.40
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.78 * mw[:, None]
            set_colors(ob, rgb)
        elif name == "Windwatch_KeepRoof":
            n1 = vnoise(wco, 0.9, sd); n2 = vnoise(wco, (0.5, 2.6, 2.6), sd + 2)
            s_ = 0.92 + 0.10 * n1 + 0.08 * n2 + 0.06 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1)
            s_ = np.clip(s_, 0.5, 1.22)
            rgb = mixc(COL["roof_dark"], COL["roof"], (s_ - 0.55) / 0.45)
            hi = np.clip((s_ - 1.02) / 0.16, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["roof_light"][None, :] * hi
            rgb = warm_cool(rgb, s_)
            blot = 0.5 + 0.5 * vnoise(wco, 0.9, sd + 5)
            mw = np.clip((blot - 0.35) * 1.1 * np.clip(nrm[:, 2], 0, 1), 0, 1) * 0.30
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.75 * mw[:, None]
            set_colors(ob, rgb)
        elif name == "Windwatch_OuterGate":
            set_colors(ob, planks_paint(wco, nrm, fh, xr, gh["gate_w"] / 2, 4, [0.98, 0.86, 1.05, 0.92], zg, sd, moss_h=0.55))
        elif name == "Windwatch_InnerGate":
            set_colors(ob, planks_paint(wco, nrm, fh, xr, kp["gate_w"] / 2, 5, [0.96, 0.87, 1.04, 0.90, 1.0], zg, sd, moss_h=0.35))
        elif name in ("Windwatch_OuterGateIron", "Windwatch_InnerGateIron"):
            set_colors(ob, metal_paint(wco, nrm, fh, sd))
        elif name == "Windwatch_FeatherMarks":
            n1 = vnoise(wco, 4.0, sd)
            s_ = 0.94 + 0.07 * n1 + 0.05 * fh + 0.14 * np.clip(-nrm[:, 1], 0, 1)
            rgb = mixc(COL["feather_shade"], COL["feather"], (s_ - 0.55) / 0.45) * s_[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Windwatch_Windows":
            n1 = 0.5 + 0.5 * vnoise(wco, 2.4, sd)
            set_colors(ob, COL["window_dark"][None, :] * (0.82 + 0.35 * n1 + 0.10 * fh)[:, None])
        elif name == "Windwatch_BellFrames":
            set_colors(ob, wood_paint(wco, nrm, fh, sd, zbase=zg, moss_h=0.4, bottom_dark=0.18, bottom_h=0.8, lighten=-0.02, freq=(2.2, 2.2, 1.0)))
        elif name == "Windwatch_Bells":
            set_colors(ob, bronze_paint(wco, nrm, fh, sd))
        elif name == "PART_Vane":
            set_colors(ob, bronze_paint(wco, nrm, fh, sd))
        elif name == "Windwatch_Banners":
            n1 = vnoise(wco, 1.6, sd); n2 = vnoise(wco, (3.0, 3.0, 0.6), sd + 2)
            s_ = 0.94 + 0.10 * n1 + 0.07 * n2 + 0.05 * fh + 0.10 * np.clip(nrm[:, 1] * -1, -0.5, 1)
            s_ *= 1.0 - 0.18 * (1 - S(zr, 3.8, 5.2))
            s_ = np.clip(s_, 0.5, 1.2)
            rgb = mixc(COL["banner_dark"], COL["banner"], (s_ - 0.55) / 0.45)
            hi = np.clip((s_ - 1.02) / 0.16, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["banner_light"][None, :] * hi
            set_colors(ob, warm_cool(rgb, s_))
        else:
            set_colors(ob, np.ones((nl, 3), dtype=np.float32) * 0.8)
    return True

# ----------------------------------------------------------------------------- overlay / anchors / collision
def build_overlay(cols, mats):
    c = CFG; col = cols["Windwatch_Overlay_Corrupt"]; ov = c["overlay"]; wl = c["wall"]; kp = c["keep"]; objs = {}
    # ---- OVERLAY_Windwatch_Vines_Keep: 主堡正面的紫黑根须
    vk = ov["vines_keep"]; g = Geo()
    for k, sp in enumerate(vk["specs"]):
        n_ = vk["pts"]; t = np.linspace(0.0, 1.0, n_)
        x = sp["x0"] + 0.30 * np.sin(2 * math.pi * 0.9 * t + k * 1.3) * t
        z = sp["z0"] + (sp["z1"] - sp["z0"]) * t
        y = sp["y0"] - 0.03 + sp["wob"] * np.sin(2 * math.pi * sp["f"] * t + sp["ph"]) * np.sin(math.pi * t)
        end_in = np.maximum(1.0 - S(t, 0.0, 0.10), 1.0 - S(1.0 - t, 0.0, 0.10))
        y = y + 0.16 * end_in                                    # 两端向 +Y 嵌入墙面/门板
        rr = vk["tube_base"] * (0.55 + 0.65 * np.sin(math.pi * t) ** 0.7)
        g.add_tube([(x[i], y[i], z[i]) for i in range(n_)], rr, sides=vk["sides"], slot=SLOT_CORRUPT, twist=0.45 + 0.1 * k)
    objs["OVERLAY_Windwatch_Vines_Keep"] = make_object("OVERLAY_Windwatch_Vines_Keep", g, col, mats=mats, recalc=True, seed=SEED + 401)
    # ---- OVERLAY_Windwatch_Vines_Wall: 外墙根的根须 (沿墙外/内表面攀爬)
    vw = ov["vines_wall"]; g = Geo()
    for k, sp in enumerate(vw["specs"]):
        n_ = vw["pts"]; t = np.linspace(0.0, 1.0, n_); th0 = math.radians(sp["th0"])
        theta = th0 + sp["turns"] * 2 * math.pi * t + 0.16 * np.sin(2 * math.pi * 1.2 * t + k)
        z = 0.05 + (sp["z1"] - 0.05) * np.power(t, 1.05)
        rr_t = vw["tube_base"] * sp["rk"] * (0.5 + 0.62 * np.sin(math.pi * t) ** 0.8) * (1 - 0.25 * t)
        rad_ = wl["r_mid"] + wl["thickness"] / 2 + 0.06 + 0.03 * np.sin(7 * t + k)
        pts = [(rad_[i] * math.cos(theta[i]), rad_[i] * math.sin(theta[i]), float(z[i])) for i in range(n_)]
        g.add_tube(pts, rr_t, sides=vw["sides"], slot=SLOT_CORRUPT, twist=0.4 + 0.1 * k)
    objs["OVERLAY_Windwatch_Vines_Wall"] = make_object("OVERLAY_Windwatch_Vines_Wall", g, col, mats=mats, recalc=True, seed=SEED + 402)
    # ---- OVERLAY_Windwatch_Crystals: 墙基处黑紫晶簇 4 簇
    cr = ov["crystals"]; g = Geo(); rng = np.random.default_rng(SEED + 403)
    for (ang_deg, ncr) in cr["clusters"]:
        a = math.radians(ang_deg); cx_, cy_ = cr["ring_r"] * math.cos(a), cr["ring_r"] * math.sin(a)
        for j in range(ncr):
            if j == 0:
                h_ = rng.uniform(0.55, 1.0) * cr["h_range"][1]; rr_ = rng.uniform(0.8, 1.0) * cr["r_range"][1]; off = 0.0
            else:
                h_ = rng.uniform(*cr["h_range"]); rr_ = rng.uniform(*cr["r_range"]); off = rng.uniform(0.055, 0.12)
            aj = rng.uniform(0, 2 * math.pi)
            bx, by = cx_ + off * math.cos(aj), cy_ + off * math.sin(aj)
            tilt = rng.uniform(0.10, 0.42)
            tip = (bx + math.cos(a) * tilt * h_ + 0.05 * math.cos(aj), by + math.sin(a) * tilt * h_ + 0.05 * math.sin(aj), cr["z_base"] + 0.03 + h_)
            g.add_crystal((bx, by, cr["z_base"]), tip, rr_, sides=cr["sides"], slot=SLOT_CORRUPT)
    objs["OVERLAY_Windwatch_Crystals"] = make_object("OVERLAY_Windwatch_Crystals", g, col, mats=mats, recalc=True, seed=SEED + 403)
    return objs

def paint_overlay(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    cdk = COL["corrupt"]; cbr = COL["corrupt_bright"]; clt = COL["corrupt_light"]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]
        fh = facet_rng(A["npoly"], SEED + 77 + (len(name) * 13), 1.0)[A["lf"]]
        z = wco[:, 2]; zr = z - zg; sd = SEED + sum(ord(ch) for ch in name)
        if name == "OVERLAY_Windwatch_Crystals":
            t = np.clip(zr / 0.62, 0.0, 1.0)
            base = mixc(cbr, clt, t * 0.85)
            s = 0.86 + 0.16 * fh + 0.10 * vnoise(wco, 3.0, sd) + 0.12 * t
            set_colors(ob, np.clip(base * s[:, None], 0.0, 1.2))
        else:
            n1 = vnoise(wco, 0.9, sd); n2 = vnoise(wco, 2.6, sd + 1)
            s = 0.80 + 0.18 * n1 + 0.10 * n2 + 0.10 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1)
            s += 0.10 * S(zr, 0.4, 5.0)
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
    c = CFG; col = cols["Windwatch_Anchors"]; pl = c["place"]; kp = c["keep"]; gh = c["gatehouse"]; bl = c["bell"]
    gate_front_y = gh["tower_y"] - gh["tower_d"] / 2
    defs = [
        ("ANCHOR_Windwatch_gate_enter", (0.0, gate_front_y - 1.5, 0.0), None),
        ("ANCHOR_Windwatch_inner_gate", (0.0, kp["front_y"] - 1.7, kp["gate_h"] * 0.5), None),
        ("ANCHOR_Windwatch_orb", (kp["cx"], kp["cy"], 1.6), None),
    ]
    for i, sp in enumerate(bl["specs"], 1):
        defs.append(("ANCHOR_Windwatch_bell_%d" % i, bell_center_local(sp, bl), None))
    objs = {}
    for name, loc_l, mode in defs:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors"]["size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        objs[name] = ob
    return objs

def build_collision(cols):
    c = CFG; col = cols["Windwatch_Collision"]; objs = {}; grey = COL["stone_shade"]
    def finish(ob):
        me = ob.data; make_uv(me)
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = grey
        attr.data.foreach_set("color", rgba.ravel())
        ob.display_type = 'WIRE'; ob.hide_render = True
        return ob
    # 墙环: 10 段盒 (角度 30° 步进, 跳过南门周围)
    wl = c["wall"]; g = Geo(); bw, bt_, bh = c["collision"]["ring_box"]; R_ = wl["r_mid"]
    for k in range(12):
        ang = math.radians(30.0 * k + 15.0)
        if abs(((math.degrees(ang) - 270.0 + 180.0) % 360.0) - 180.0) < 25.0: continue
        g.add_box((R_ * math.cos(ang), R_ * math.sin(ang), bh / 2), (bw, bt_, bh), rot=Rot(rz=math.degrees(ang) + 90.0))
    objs["COL_Windwatch_WallRing"] = finish(make_object("COL_Windwatch_WallRing", g, col, mats=None, recalc=True))
    gh = c["gatehouse"]; g = Geo()
    g.add_box((0.0, gh["tower_y"], gh["tower_h"] / 2), (2 * gh["tower_x"] + gh["tower_w"], gh["tower_d"], gh["tower_h"]))
    objs["COL_Windwatch_Gatehouse"] = finish(make_object("COL_Windwatch_Gatehouse", g, col, mats=None, recalc=True))
    kp = c["keep"]; g = Geo(); g.add_box((kp["cx"], kp["cy"], kp["h"] / 2), (kp["w"], kp["d"], kp["h"]))
    objs["COL_Windwatch_Keep"] = finish(make_object("COL_Windwatch_Keep", g, col, mats=None, recalc=True))
    tw = c["tower"]; g = Geo(); g.add_box((tw["cx"], tw["cy"], tw["h"] / 2), (tw["w"], tw["d"], tw["h"]))
    objs["COL_Windwatch_Tower"] = finish(make_object("COL_Windwatch_Tower", g, col, mats=None, recalc=True))
    g = Geo()
    for sp in c["bell"]["specs"]:
        g.add_box((sp["pos"][0], sp["pos"][1], 1.55), (1.5, 1.5, 3.1))
    objs["COL_Windwatch_Bells"] = finish(make_object("COL_Windwatch_Bells", g, col, mats=None, recalc=True))
    g = Geo()
    for (px_, py_, ph_, pr_) in c["pillars"]:
        g.add_box((px_, py_, ph_ / 2), (2 * pr_ + 0.1, 2 * pr_ + 0.1, ph_))
    objs["COL_Windwatch_Pillars"] = finish(make_object("COL_Windwatch_Pillars", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs

# ----------------------------------------------------------------------------- PART test
def part_test(objs):
    print("\n=== PART 测试 (PART_Vane 绕 Z 轴转 30°) ===")
    ok_all = True
    ob = objs["PART_Vane"]; bpy.context.view_layer.update()
    P0 = [ob.matrix_world @ v.co for v in ob.data.vertices]; o0 = ob.location.copy()
    ob.rotation_euler = (0.0, 0.0, math.radians(30.0)); bpy.context.view_layer.update()
    P30 = [ob.matrix_world @ v.co for v in ob.data.vertices]
    moved = max((a - b).length for a, b in zip(P0, P30))
    t = ob.matrix_world.translation; drift_axis = math.hypot(t.x - o0.x, t.y - o0.y)
    ob.rotation_euler = (0.0, 0.0, 0.0); bpy.context.view_layer.update()
    P2 = [ob.matrix_world @ v.co for v in ob.data.vertices]
    drift = max((a - b).length for a, b in zip(P0, P2))
    ok = moved > 0.1 and drift_axis < 1e-5 and drift < 1e-5; ok_all &= ok
    print("  %-12s 轴=Z 原点=(%.2f,%.2f,%.2f)  30°时最大顶点位移=%.3f m  轴心漂移=%.2e m  转回后漂移=%.2e m  %s" %
          ("PART_Vane", o0.x, o0.y, o0.z, moved, drift_axis, drift, "PASS" if ok else "FAIL"))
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
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-24s tris=%4d  z:[%6.2f,%6.2f]  mats=%-14s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(m.replace("M_", "") for m in obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 包围盒 X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("本体三角面: %d / 8000 (余量 %d) | 网格对象 %d | PART 测试: %s" %
          (total_tris, 8000 - total_tris, len(rows), "PASS" if part_ok else "FAIL"))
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
        rot = [round(math.degrees(a), 1) for a in ob.rotation_euler]
        print("  %-28s type=%s display=%s size=%.1f loc=(%.2f, %.2f, %.2f) rot_deg=%s  (相对建筑地面中心: %.2f, %.2f, %.2f)" %
              (ob.name, ob.type, ob.empty_display_type, ob.empty_display_size, *ob.location, rot,
               ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2]))
    col_tris = 0
    print("\n=== 碰撞代理 (集合 %s_Collision, 线框, 不渲染) ===" % c["asset"])
    for ob in bpy.data.collections[c["asset"] + "_Collision"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); col_tris += tr
        print("  %-24s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z))
    print("碰撞代理(不计面数): %d 三角面, %d 个对象" % (col_tris, len(col_objs)))
    print("\n=== 材质检查 ===")
    for mname in ("M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Corrupt"):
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
        ("墙环外径", 30.5, bb("Windwatch_WallRing")[0].x), ("墙环内径(约)", None, bb("Windwatch_WallRing")[0].x - 1.3),
        ("门楼墙高(不含城齿)", 6.2, bb("Windwatch_Gatehouse")[2].z - zb - 0.55),
        ("主堡长(X)", 9.0, bb("Windwatch_Keep")[0].x), ("主堡宽(Y, 含门楣挑出)", None, bb("Windwatch_Keep")[0].y),
        ("主堡墙高(不含城齿)", 6.4, bb("Windwatch_Keep")[2].z - zb - 0.55),
        ("瞭望塔最高点(含桅杆)", None, bb("Windwatch_WatchTower")[2].z - zb),
        ("风向标顶高", None, bb("PART_Vane")[2].z - zb - 0.0),
        ("风铃数", 3.0, float(len(c["bell"]["specs"]))), ("羽毛浮雕数(1+2+3)", 6.0, float(sum(n for _, n in c["feathers"]["groups"]))),
        ("石柱数", 5.0, float(len(c["pillars"]))),
    ]
    print("\n=== 与规格对比 ===")
    for label, tgt, val in spec:
        if tgt is None:
            print("  %-26s (参考) 实测 %8.3f" % (label, val)); continue
        dev = val - tgt; pct = dev / tgt * 100.0
        print("  %-26s 规格 %7.3f  实测 %8.3f  偏差 %+7.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= 5.0 + 1e-6 else "CHECK"))
    print("\nPART 原点: PART_Vane=(%.2f,%.2f,%.2f) 相对=(%.2f,%.2f,%.2f) 轴=Z" %
          (*O["PART_Vane"].location, O["PART_Vane"].location.x - pl[0], O["PART_Vane"].location.y - pl[1], O["PART_Vane"].location.z - pl[2]))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))

def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    clean(); cols = get_collections(); mats = get_materials()
    objs = build(cols, mats)
    bpy.context.view_layer.update(); paint_all(objs)
    ov_objs = build_overlay(cols, mats); paint_overlay(ov_objs)
    anchors = build_anchors(cols, mats); col_objs = build_collision(cols)
    bpy.context.view_layer.update()
    part_ok = part_test(objs)
    cam = setup_preview_rig(); pl = c["place"]
    def rel(p): return (p[0] + pl[0], p[1] + pl[1], p[2] + pl[2])
    col_ov = cols["Windwatch_Overlay_Corrupt"]
    files = []
    std_views = [
        ("front", rel((0.0, -42.0, 10.5)), rel((0.0, -1.0, 5.2)), 38, (1024, 1024), None),
        ("side", rel((41.0, 0.0, 10.5)), rel((0.0, 1.0, 5.0)), 38, (1024, 1024), None),
        ("three_quarter", rel((27.0, -31.0, 19.5)), rel((0.0, 1.0, 4.6)), 36, (1024, 1024), None),
        ("top", rel((0.0, 0.0, 52.0)), rel((0.0, 0.0, 0.0)), 40, (1024, 1024), (0.0, 0.0, 0.0)),
    ]
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    for vname, loc, tgt, lens, res in [
        ("r4_detail_corrupt_gate", rel((2.6, -23.5, 4.6)), rel((0.0, -14.0, 3.0)), 40, (1024, 1024)),
        ("r4_detail_corrupt_bells", rel((11.0, -8.5, 5.5)), rel((0.0, -1.0, 1.6)), 36, (1024, 1024)),
        ("r4_detail_corrupt_keepgate", rel((3.0, -12.0, 4.6)), rel((0.0, 4.3, 2.8)), 40, (1024, 1024)),
        ("r4_detail_corrupt_tower", rel((15.0, -8.0, 14.5)), rel((3.5, 8.5, 9.5)), 40, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    fv = c["far_view"]
    lp.flat_world(bpy.context.scene, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 10.0)), rel((0.0, 0.0, 6.5)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(bpy.context.scene)
    files.append(lp.placed_terrain_shot(bpy.context.scene, cam, c["asset"], rel((22.0, -58.0, 26.0)), rel((0.0, 0.0, 5.0)), 42, os.path.join(PREVIEW_DIR, "%s_r4_placed_on_terrain.png" % c["asset"])))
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

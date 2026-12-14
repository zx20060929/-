# -*- coding: utf-8 -*-
# 《三塔之村》潮闸堡 (Tidegate) —— 水之堡垒: 河湾的骑士团治水官邸 (place=(78,-98,6), 台地 R14, 正门朝 -Y)
# 结构: 外围石墙(20x20 院落, 南门楼双塔+四坡石板顶+拱门铁条木门+大门青铜阀轮徽记) + 庭院两条石砌渠道(黑死水)
#   + 中段深沟水池(16.4x4.4, 池底-1.6 壁顶+0.5, 水面+0.30 留浮桥缺口) + PART_Bridge 下沉木浮桥(原点 (0,0.4,0), +Z 浮起)
#   + 东西两座闸门框/锈铁闸板/青铜阀轮 (注水阀 x=-8.45, 排水阀 x=+8.45) + 东侧断裂高架石水槽(2 墩 + 断落槽段)
#   + 北侧治水官邸(10.8x4.4x4.8, 人字石板顶脊高 6.9, 拱门+铁条+水滴浮雕徽记+2窗) + 3 个 PROP_
# 覆盖层 (M_Corrupt, <=2000): OVERLAY_Tidegate_Vines_Hall / OVERLAY_Tidegate_Vines_Gate / OVERLAY_Tidegate_Crystals
# 锚点 6: gate_enter / inner_gate / orb / valve_in / valve_out / bridge ; 碰撞 6 ; 材质 4 本体: M_Stone M_Wood M_Roof M_Accent (+M_Corrupt)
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
    asset="Tidegate", round=4, seed=SEED,
    materials=dict(roughness=0.9, metallic=0.0, seal_emission_strength=0.0),
    place=(78.0, -98.0, 6.0),
    collections=["Tidegate", "Tidegate_Overlay_Corrupt", "Tidegate_Collision", "Tidegate_Anchors"],
    walls=dict(hx=10.0, y_front=-10.6, y_back=9.4, thick=0.8, h_front=2.4, h_side=2.6, h_back=2.8,
               merlon_w=0.60, merlon_t=0.36, merlon_h=0.45, bevel=0.045, jitter=0.016),
    gatehouse=dict(tx=3.2, ty=-10.6, tw=2.8, td=2.8, th=5.4, cap_h=1.05, cap_r=2.05,
                   gate_w=2.4, gate_h=3.6, frame_depth=0.34),
    outer_gate=dict(door_y=-11.70, thick=0.16, segs=14),
    crest=dict(center=(0.0, -12.06, 4.63), r_out=0.50, r_in=0.40, thick=0.09, hub_r=0.13, segs=12),
    trench=dict(x0=-8.2, x1=8.2, y0=-1.8, y1=2.6, bottom_z=-1.60, top_z=0.50, wall_t=0.45, water_z=0.30),
    channels=dict(cxs=(-5.2, 5.2), y0=-10.15, y1=-1.80, inner_w=0.90, curb_w=0.25, curb_h=0.35, water_z=0.15),
    bridge=dict(origin=(0.0, 0.40, 0.0), width=1.90, length=4.80, deck_t=0.14, deck_top=0.20, log_r=0.16,
                log_x=0.92, post=0.10, post_h=0.85, rail_h=0.95),
    sluice=dict(xs=(-8.45, 8.45), y=0.40, post_dy=1.05, post_w=0.50, post_h=2.60, z_bottom=-0.30,
                lintel_h=0.35, lintel_len=2.90, plate_w=2.00, plate_h=2.00, plate_t=0.12,
                stem_r=0.075, wheel_r_out=0.44, wheel_r_in=0.34, wheel_t=0.08, wheel_z=3.00, segs=10),
    hall=dict(cx=0.0, cy=7.0, w=10.8, d=4.4, h=4.8, ridge_z=6.90, eave_over=0.40,
              gate_w=2.2, gate_h=3.4, bottom_z=0.15, lintel_z=4.06, lintel_w=3.8, lintel_h=0.56, lintel_d=0.36,
              crest_r_out=0.26, crest_r_in=0.18),
    windows=[(-3.2, -12.02, 3.15, 0.24, 0.08, 0.95), (3.2, -12.02, 3.15, 0.24, 0.08, 0.95),
             (-3.2, -12.02, 1.35, 0.24, 0.08, 0.85), (3.2, -12.02, 1.35, 0.24, 0.08, 0.85),
             (-3.4, 4.82, 2.55, 0.52, 0.08, 1.05), (3.4, 4.82, 2.55, 0.52, 0.08, 1.05)],
    aqueduct=dict(x=8.7, y0=-8.4, y1=-2.6, w=1.2, floor_z=1.90, wall_h=0.50, piers=(-7.6, -3.4), pier=0.75),
    props=dict(barrel=dict(h=0.85, r_end=0.26, r_mid=0.32, segs=8,
                           places=[("PROP_Tidegate_Barrel_01", (-4.6, 5.9, 0.0)), ("PROP_Tidegate_Barrel_02", (-3.85, 5.7, 0.0))]),
               crate=dict(name="PROP_Tidegate_Crate_01", pos=(4.6, 5.6, 0.0), yaw=14.0, size=(0.9, 0.8, 0.75))),
    overlay=dict(
        vines_hall=dict(pts=9, sides=4, tube_base=0.10,
                        specs=[dict(x0=-5.1, z0=0.2, z1=4.3, y0=4.68, wob=0.22, f=1.3, ph=0.0),
                               dict(x0=-4.2, z0=0.3, z1=4.6, y0=4.66, wob=0.18, f=1.1, ph=1.4),
                               dict(x0=2.1, z0=0.2, z1=4.2, y0=4.67, wob=0.22, f=1.2, ph=0.7),
                               dict(x0=4.7, z0=0.3, z1=4.5, y0=4.68, wob=0.20, f=1.0, ph=2.3)]),
        vines_gate=dict(pts=8, sides=4, tube_base=0.09,
                        specs=[dict(x0=-4.3, z0=0.3, z1=4.9, y0=-12.02, wob=0.18, f=1.2, ph=0.2),
                               dict(x0=4.0, z0=0.3, z1=4.6, y0=-12.02, wob=0.20, f=1.1, ph=1.7),
                               dict(x0=1.0, z0=0.4, z1=3.2, y0=-11.92, wob=0.16, f=1.3, ph=2.8)]),
        crystals=dict(clusters=[(-6.9, 2.55, 4), (6.9, -1.75, 4), (-4.9, -9.9, 3), (5.1, 4.55, 4)],
                      h_range=(0.24, 0.54), r_range=(0.045, 0.082), sides=4),
    ),
    anchors=dict(order=["ANCHOR_Tidegate_gate_enter", "ANCHOR_Tidegate_inner_gate", "ANCHOR_Tidegate_orb",
                        "ANCHOR_Tidegate_valve_in", "ANCHOR_Tidegate_valve_out", "ANCHOR_Tidegate_bridge"], size=0.5),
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
    def add_prism_yz(self, poly, x0, x1, slot=0):
        n = len(poly)
        verts = [(x0, u, v) for (u, v) in poly] + [(x1, u, v) for (u, v) in poly]
        faces = []
        for i in range(1, n - 1):
            faces.append((0, i, i + 1)); faces.append((n, n + i + 1, n + i))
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
    stone="#B9C4C8", stone_shade="#86939A", stone_light="#DCE4E6", moss="#5E9478", wet_green="#3A574C", wet_dark="#232D2E",
    wood="#7B6E5D", wood_dark="#4A4237", wood_light="#A59A89",
    roof="#5C6B7C", roof_dark="#3F4B5A", roof_light="#8496A8",
    rust="#8E4E2E", rust_light="#BC7644", rust_dark="#57301F", iron="#50565B", iron_light="#7C848A", iron_dark="#2F3438",
    bronze="#5E9A8C", bronze_light="#A5D0C1", bronze_dark="#365F56",
    water_dark="#0C1518", water_light="#233E48",
    window_dark="#252A33", corrupt="#3A2A4F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB",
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
        mw = np.clip(S(zbase + moss_h - z, 0.0, moss_h) * (0.35 + 0.90 * blot), 0, 1) * 0.58
        moss_col = COL["moss"][None, :] * (0.78 + 0.16 * (0.5 + 0.5 * n_mid))[:, None]
        rgb = rgb * (1 - mw[:, None]) + moss_col * mw[:, None]
    return rgb

def iron_paint(wco, nrm, fh, sd, rust_bias=1.0):
    n1 = vnoise(wco, 2.0, sd); n2 = 0.5 + 0.5 * vnoise(wco, 3.2, sd + 3)
    s_ = np.clip(0.86 + 0.12 * n1 + 0.06 * fh + 0.10 * np.clip(nrm[:, 2], -1, 1), 0.35, 1.25)
    base = mixc(COL["rust_dark"], COL["rust"], np.clip((s_ - 0.50) / 0.45, 0, 1))
    hi = np.clip((s_ - 1.02) / 0.16, 0, 1)[:, None] * 0.55
    base = base * (1 - hi) + COL["rust_light"][None, :] * hi
    # 未锈的暗铁斑块
    dark = np.clip((0.42 - n2 * rust_bias) * 2.2, 0, 1)[:, None] * 0.55
    base = base * (1 - dark) + (mixc(COL["iron_dark"], COL["iron"], s_)) * dark
    return warm_cool(base, s_)

def bronze_paint(wco, nrm, fh, sd):
    s_ = np.clip(0.88 + 0.10 * vnoise(wco, 2.2, sd) + 0.14 * np.clip(nrm[:, 2], -1, 1) + 0.05 * fh, 0.5, 1.25)
    rgb = mixc(COL["bronze_dark"], COL["bronze"], (s_ - 0.55) / 0.38)
    hi = np.clip((s_ - 1.0) / 0.2, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["bronze_light"][None, :] * hi
    pat = np.clip(0.5 + 0.5 * vnoise(wco, 1.7, sd + 5) - 0.28, 0, 1) * 0.5
    return rgb * (1 - pat[:, None]) + COL["bronze_light"][None, :] * 0.82 * pat[:, None]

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
    wl = c["walls"]; gh = c["gatehouse"]; tr = c["trench"]; hc = c["channels"]; br = c["bridge"]; sl = c["sluice"]; hl = c["hall"]

    # ---- 外围石墙 (前墙左右两段 + 左右侧墙 + 后墙 + 前墙城齿)
    g = Geo(); hx = wl["hx"]; yf = wl["y_front"]; yb = wl["y_back"]; tw_ = wl["thick"]
    t_out = gh["tx"] + gh["tw"] / 2                                         # 门楼塔外缘 x=4.6
    seg_w = (hx + tw_ / 2) - t_out
    for sx in (-1, 1):
        xc_ = sx * (t_out + seg_w / 2)
        g.add_box((xc_, yf, wl["h_front"] / 2), (seg_w, tw_, wl["h_front"]), slot=SLOT_STONE)
        for dxm in (-2.2, -0.75, 0.75, 2.2):
            g.add_box((xc_ + dxm, yf, wl["h_front"] + wl["merlon_h"] / 2 - 0.01), (wl["merlon_w"], wl["merlon_t"], wl["merlon_h"]), slot=SLOT_STONE)
        g.add_box((sx * hx, (yf + yb) / 2, wl["h_side"] / 2), (tw_, yb - yf, wl["h_side"]), slot=SLOT_STONE)
    g.add_box((0.0, yb, wl["h_back"] / 2), (2 * hx, tw_, wl["h_back"]), slot=SLOT_STONE)
    objs["Tidegate_OuterWalls"] = make_object("Tidegate_OuterWalls", g, col, mats=mats, bevel=wl["bevel"], jitter=wl["jitter"], seed=SEED + 1)

    # ---- 南门楼: 双塔 + 四坡石板顶 + 过梁墙/填角 + 门拱石框 + 城齿
    g = Geo(); tx_ = gh["tx"]; ty_ = gh["ty"]; twd = gh["tw"]; th_ = gh["th"]
    for sx in (-1, 1):
        g.add_box((sx * tx_, ty_, th_ / 2), (twd, gh["td"], th_), slot=SLOT_STONE)
        g.add_frustum(sx * tx_, ty_, th_, th_ + gh["cap_h"], gh["cap_r"], 0.14, 4, phase=math.pi / 4, slot=SLOT_ROOF)
        # 拱肩填角 (框外到塔内侧)
        g.add_box((sx * 1.60, ty_, 3.13), (0.45, gh["td"], 1.50), slot=SLOT_STONE)
    g.add_box((0.0, ty_, (3.86 + th_) / 2), (3.6, gh["td"], th_ - 3.86), slot=SLOT_STONE)     # 门洞上方过梁墙
    for dxm in (-0.9, 0.0, 0.9):
        g.add_box((dxm, ty_ - gh["td"] / 2 + 0.24, th_ + 0.22), (0.58, 0.34, 0.45), slot=SLOT_STONE)
    rad = gh["gate_w"] / 2; zs = gh["gate_h"] - rad; ro_, ri_ = 1.46, rad + 0.02; Rm = (ro_ + ri_) / 2
    y_fr = ty_ - gh["td"] / 2 + gh["frame_depth"] / 2
    nv = 5; vspan = 180.0 / nv
    for k in range(nv):
        ph_ = vspan * (k + 0.5); px_ = Rm * math.cos(math.radians(ph_)); pz_ = zs + Rm * math.sin(math.radians(ph_))
        sx_ = 2 * Rm * math.sin(math.radians(vspan / 2)) + 0.03
        g.add_box((px_, y_fr, pz_), (sx_, gh["frame_depth"], ro_ - ri_), rot=Rot(ry=90.0 - ph_), slot=SLOT_STONE)
    jc = (ro_ + ri_) / 2 + 0.005; jw = ro_ - ri_ + 0.01
    for sgn in (-1, 1):
        g.add_box((sgn * jc, y_fr, (zs + 0.10) / 2), (jw, gh["frame_depth"], zs + 0.10), slot=SLOT_STONE)
    objs["Tidegate_Gatehouse"] = make_object("Tidegate_Gatehouse", g, col, mats=mats, bevel=0.05, jitter=0.016, seed=SEED + 2)

    # ---- 外木门 (2.4 x 3.6 拱) + 锈铁条门环
    og = c["outer_gate"]; g = Geo(); yd = og["door_y"]; t_ = og["thick"]
    g.add_box((0.0, yd, zs / 2), (gh["gate_w"], t_, zs), slot=SLOT_WOOD)
    g.add_cyl_between((0.0, yd - t_ / 2, zs), (0.0, yd + t_ / 2, zs), rad, og["segs"], slot=SLOT_WOOD)
    objs["Tidegate_OuterGate"] = make_object("Tidegate_OuterGate", g, col, mats=mats, bevel=0.02, jitter=0.010, seed=SEED + 3)
    g = Geo(); yg_ = yd - t_ / 2
    for zst in (1.10, 2.20, 3.00):
        g.add_box((0.0, yg_ - 0.02, zst), (2.40, 0.045, 0.14), slot=SLOT_ACCENT)
    g.add_box((0.0, yg_ - 0.02, 1.70), (0.13, 0.045, 2.2), slot=SLOT_ACCENT)
    gr = Geo(); gr.add_lathe([(0.11, -0.024), (0.158, -0.024), (0.158, 0.024), (0.11, 0.024), (0.11, -0.024)], 8, 0.0, 0.0, slot=SLOT_ACCENT)
    Rx = Rot(rx=90.0); gr.v = [tuple(Rx @ Vector(p) + Vector((0.0, yg_ - 0.06, 1.62))) for p in gr.v]; g.merge(gr)
    objs["Tidegate_OuterGateIron"] = make_object("Tidegate_OuterGateIron", g, col, mats=mats, seed=SEED + 4)

    # ---- 大门青铜阀轮徽记 (门楼过梁墙正面)
    cr = c["crest"]; ccx, ccy, ccz = cr["center"]; g = Geo()
    g.add_ring_disc((ccx, ccy, ccz), (0.0, 1.0, 0.0), cr["r_out"], cr["r_in"], cr["thick"], cr["segs"], slot=SLOT_ACCENT)
    g.add_box((ccx, ccy, ccz), (2 * cr["r_in"] - 0.04, 0.09, 0.09), slot=SLOT_ACCENT)
    g.add_box((ccx, ccy, ccz), (0.09, 0.09, 2 * cr["r_in"] - 0.04), slot=SLOT_ACCENT)
    g.add_cyl_between((ccx, ccy + 0.05, ccz), (ccx, ccy - 0.05, ccz), cr["hub_r"], 10, slot=SLOT_ACCENT)
    objs["Tidegate_CrestWheel"] = make_object("Tidegate_CrestWheel", g, col, mats=mats, seed=SEED + 5)

    # ---- 深沟水池 (16.4 x 4.4, 池底 -1.6, 壁顶 +0.5) + 庭院两条石砌渠道
    g = Geo(); x0, x1, y0, y1 = tr["x0"], tr["x1"], tr["y0"], tr["y1"]
    pb_, pt_, wt = tr["bottom_z"], tr["top_z"], tr["wall_t"]; cx_t = (x0 + x1) / 2; cy_t = (y0 + y1) / 2
    Wp = x1 - x0; Dp = y1 - y0; Hp = pt_ - pb_; zc_ = (pb_ + pt_) / 2
    g.add_box((cx_t, cy_t, pb_ - 0.075), (Wp, Dp, 0.15), slot=SLOT_STONE)
    g.add_box((x0 + wt / 2, cy_t, zc_), (wt, Dp, Hp), slot=SLOT_STONE)
    g.add_box((x1 - wt / 2, cy_t, zc_), (wt, Dp, Hp), slot=SLOT_STONE)
    g.add_box((cx_t, y0 + wt / 2, zc_), (Wp - 2 * wt, wt, Hp), slot=SLOT_STONE)
    g.add_box((cx_t, y1 - wt / 2, zc_), (Wp - 2 * wt, wt, Hp), slot=SLOT_STONE)
    objs["Tidegate_Trench"] = make_object("Tidegate_Trench", g, col, mats=mats, bevel=0.04, jitter=0.008, seed=SEED + 6)

    g = Geo()
    for sgn in (-1, 1):
        xc_ = sgn * hc["cxs"][0]
        for sy in (-1, 1):
            g.add_box((xc_ + sy * (hc["inner_w"] / 2 + hc["curb_w"] / 2), (hc["y0"] + hc["y1"]) / 2, hc["curb_h"] / 2),
                      (hc["curb_w"], hc["y1"] - hc["y0"], hc["curb_h"]), slot=SLOT_STONE)
    objs["Tidegate_Channels"] = make_object("Tidegate_Channels", g, col, mats=mats, bevel=0.03, jitter=0.010, seed=SEED + 7)

    # ---- 静止黑死水面 (水池左右两片, 中间留浮桥缺口; 渠道内两条)
    g = Geo(); in_x = (x1 - wt) - 0.03; in_y0 = y0 + wt + 0.02; in_y1 = y1 - wt - 0.02
    gap_half = br["width"] / 2 + 0.03
    sw_ = in_x - gap_half; sx_center = gap_half + sw_ / 2
    for sgn in (-1, 1):
        g.add_box((sgn * sx_center, (in_y0 + in_y1) / 2, tr["water_z"] - 0.015), (sw_, in_y1 - in_y0, 0.03), slot=SLOT_ACCENT)
        xc_ = sgn * hc["cxs"][0]
        g.add_box((xc_, (hc["y0"] + hc["y1"]) / 2, hc["water_z"] - 0.02), (hc["inner_w"] - 0.02, hc["y1"] - hc["y0"], 0.04), slot=SLOT_ACCENT)
    objs["Tidegate_Water"] = make_object("Tidegate_Water", g, col, mats=mats, seed=SEED + 8)

    # ---- PART_Bridge: 下沉木浮桥 (原点=(0,0.4,0), +Z 浮起)
    org_b = br["origin"]; g = Geo()
    g.add_box((0.0, 0.0, br["deck_top"] - br["deck_t"] / 2), (br["width"], br["length"], br["deck_t"]), slot=SLOT_WOOD)
    for sx in (-1, 1):
        g.add_cyl_between((sx * br["log_x"], -br["length"] / 2 + 0.15, br["deck_top"] - br["deck_t"] - 0.06),
                          (sx * br["log_x"], br["length"] / 2 - 0.15, br["deck_top"] - br["deck_t"] - 0.06), br["log_r"], 8, slot=SLOT_WOOD)
        for sy in (-1, 1):
            g.add_box((sx * (br["width"] / 2 - 0.06), sy * (br["length"] / 2 - 0.08), br["deck_top"] + br["post_h"] / 2),
                      (br["post"], br["post"], br["post_h"]), slot=SLOT_WOOD)
        g.add_box((sx * (br["width"] / 2 - 0.06), 0.0, br["rail_h"]), (0.07, br["length"] - 0.20, 0.07), slot=SLOT_WOOD)
    g.shift(org_b[0], org_b[1], org_b[2])
    objs["PART_Bridge"] = make_object("PART_Bridge", g, col, origin=org_b, mats=mats, bevel=0.02, jitter=0.008, seed=SEED + 9)

    # ---- 东西闸门: 石框 + 锈铁闸板/肋条/丝杆 + 青铜阀轮
    g_fr = Geo(); g_gt = Geo(); g_wh = Geo(); xs_ = sl["xs"]; yc = sl["y"]
    for xv in xs_:
        for sy in (-1, 1):
            g_fr.add_box((xv, yc + sy * sl["post_dy"], sl["z_bottom"] + sl["post_h"] / 2), (sl["post_w"], sl["post_w"], sl["post_h"]), slot=SLOT_STONE)
        g_fr.add_box((xv, yc, sl["z_bottom"] + sl["post_h"] + sl["lintel_h"] / 2), (sl["post_w"] + 0.05, sl["lintel_len"], sl["lintel_h"]), slot=SLOT_STONE)
        z_lintel_top = sl["z_bottom"] + sl["post_h"] + sl["lintel_h"]
        # 闸板 (YZ 面)
        g_gt.add_box((xv, yc, 0.0), (sl["plate_t"], sl["plate_w"], sl["plate_h"]), slot=SLOT_ACCENT)
        out_x = xv + (0.09 if xv > 0 else -0.09)
        for zr_ in (0.55, -0.35):
            g_gt.add_box((out_x, yc, zr_), (0.06, sl["plate_w"] - 0.1, 0.12), slot=SLOT_ACCENT)
        # 丝杆 (竖直)
        g_gt.add_cyl_between((xv, yc, z_lintel_top), (xv, yc, sl["wheel_z"]), sl["stem_r"], 8, slot=SLOT_ACCENT)
        # 青铜阀轮 (水平, 轴 Z)
        g_wh.add_ring_disc((xv, yc, sl["wheel_z"]), (0.0, 0.0, 1.0), sl["wheel_r_out"], sl["wheel_r_in"], sl["wheel_t"], sl["segs"], slot=SLOT_ACCENT)
        g_wh.add_box((xv, yc, sl["wheel_z"]), (2 * sl["wheel_r_out"] - 0.04, 0.07, 0.07), slot=SLOT_ACCENT)
        g_wh.add_box((xv, yc, sl["wheel_z"]), (0.07, 2 * sl["wheel_r_out"] - 0.04, 0.07), slot=SLOT_ACCENT)
        g_wh.add_cyl_between((xv, yc, sl["wheel_z"] - 0.10), (xv, yc, sl["wheel_z"] + 0.10), 0.11, 8, slot=SLOT_ACCENT)
    objs["Tidegate_SluiceFrames"] = make_object("Tidegate_SluiceFrames", g_fr, col, mats=mats, bevel=0.035, jitter=0.012, seed=SEED + 10)
    objs["Tidegate_SluiceGates"] = make_object("Tidegate_SluiceGates", g_gt, col, mats=mats, bevel=0.0, jitter=0.006, seed=SEED + 11)
    objs["Tidegate_ValveWheels"] = make_object("Tidegate_ValveWheels", g_wh, col, mats=mats, bevel=0.0, jitter=0.004, seed=SEED + 12)

    # ---- 治水官邸 (10.8 x 4.4 x 4.8, 山墙 + 内门拱框 + 门楣石板)
    g = Geo(); hcx, hcy = hl["cx"], hl["cy"]; hw_, hd_, hh_ = hl["w"], hl["d"], hl["h"]
    g.add_box((hcx, hcy, hh_ / 2), (hw_, hd_, hh_), slot=SLOT_STONE)
    hy_front = hcy - hd_ / 2
    g.add_prism_yz([(hy_front - 0.03, hh_ - 0.03), (hy_front + hd_ + 0.03, hh_ - 0.03), (hcy, hl["ridge_z"])], -hw_ / 2 + 0.02, hw_ / 2 - 0.02, slot=SLOT_STONE)
    hgw = hl["gate_w"]; hrad = hgw / 2; hz0 = hl["bottom_z"]; hzs = hz0 + hl["gate_h"] - hrad     # 0.15 + 3.4 - 1.1 = 2.45
    hro, hri = 1.36, hrad + 0.02; hRm = (hro + hri) / 2; hfr_y = hy_front - 0.10
    for k in range(nv):
        ph_ = vspan * (k + 0.5); px_ = hRm * math.cos(math.radians(ph_)); pz_ = hzs + hRm * math.sin(math.radians(ph_))
        sx_ = 2 * hRm * math.sin(math.radians(vspan / 2)) + 0.03
        g.add_box((px_, hfr_y, pz_), (sx_, 0.30, hro - hri), rot=Rot(ry=90.0 - ph_), slot=SLOT_STONE)
    hjc = (hro + hri) / 2 + 0.005; hjw = hro - hri + 0.01
    for sgn in (-1, 1):
        g.add_box((sgn * hjc, hfr_y, (hz0 + hzs + 0.10) / 2), (hjw, 0.30, hzs + 0.10 - hz0), slot=SLOT_STONE)
    g.add_box((hcx, hy_front - 0.13, hl["lintel_z"]), (hl["lintel_w"], hl["lintel_d"], hl["lintel_h"]), slot=SLOT_STONE)
    g.add_box((hcx, hy_front - 0.40, 0.075), (2.9, 0.80, 0.15), slot=SLOT_STONE)                    # 门前石阶
    objs["Tidegate_Hall"] = make_object("Tidegate_Hall", g, col, mats=mats, bevel=0.05, jitter=0.016, seed=SEED + 13)

    # ---- 治水官邸石板屋顶 (人字坡, 脊高 6.9, 檐口外挑 0.4)
    rdg = hl["ridge_z"]; eave_y = hd_ / 2 + hl["eave_over"]; eave_z = rdg - (rdg - (hh_ - 0.03)) / (hd_ / 2) * eave_y
    sv = (hh_ - 0.03) - eave_z; slen = math.hypot(eave_y, sv); uy = eave_y / slen; uz = -sv / slen; ny = -uz; nz = uy
    phi = math.degrees(math.atan2(uz, uy)); roof_hw = hw_ / 2 + 0.42
    gs = Geo()
    for k in range(5):
        sk = (k + 0.5) * (slen / 5); offn = 0.065 + 0.015 * (4 - k) / 4.0
        gs.add_box((hl["cx"], hcy + uy * sk + ny * offn, rdg + uz * sk + nz * offn), (2 * roof_hw, slen / 5 + 0.08, 0.13), rot=Rot(rx=phi), slot=SLOT_ROOF)
    gm = Geo(); gm.v = [(x, 2 * hcy - y, z) for (x, y, z) in gs.v]; gm.f = [tuple(reversed(fc)) for fc in gs.f]; gm.slots = list(gs.slots)
    g_roof = Geo(); g_roof.merge(gs); g_roof.merge(gm)
    g_roof.add_box((hl["cx"], hcy, rdg + 0.13), (2 * roof_hw + 0.02, 0.32, 0.14), slot=SLOT_ROOF)
    objs["Tidegate_Roof"] = make_object("Tidegate_Roof", g_roof, col, mats=mats, bevel=0.0, jitter=0.010, seed=SEED + 14)

    # ---- 治水官邸木门 + 铁条 + 门楣铜徽 (圆环 + 水滴)
    g = Geo(); hyd = hy_front - 0.02; ht_ = 0.16
    g.add_box((hcx, hyd, (hz0 + hzs) / 2), (hgw, ht_, hzs - hz0), slot=SLOT_WOOD)
    g.add_cyl_between((hcx, hyd - ht_ / 2, hzs), (hcx, hyd + ht_ / 2, hzs), hrad, 14, slot=SLOT_WOOD)
    objs["Tidegate_InnerGate"] = make_object("Tidegate_InnerGate", g, col, mats=mats, bevel=0.02, jitter=0.010, seed=SEED + 15)
    g = Geo(); hyg_ = hyd - ht_ / 2
    for zst in (1.10, 1.95, 2.85):
        g.add_box((hcx, hyg_ - 0.02, zst), (2.20, 0.045, 0.13), slot=SLOT_ACCENT)
    g.add_box((hcx, hyg_ - 0.02, 2.10), (0.12, 0.045, hl["gate_h"] - 0.7), slot=SLOT_ACCENT)
    gr = Geo(); gr.add_lathe([(0.105, -0.022), (0.152, -0.022), (0.152, 0.022), (0.105, 0.022), (0.105, -0.022)], 8, 0.0, 0.0, slot=SLOT_ACCENT)
    gr.v = [tuple(Rx @ Vector(p) + Vector((hcx, hyg_ - 0.055, 1.60))) for p in gr.v]; g.merge(gr)
    objs["Tidegate_InnerGateIron"] = make_object("Tidegate_InnerGateIron", g, col, mats=mats, seed=SEED + 16)
    g = Geo(); yl_front = hy_front - 0.13 - hl["lintel_d"] / 2          # 门楣前面
    g.add_ring_disc((hcx, yl_front - 0.02, hl["lintel_z"]), (0.0, 1.0, 0.0), hl["crest_r_out"], hl["crest_r_in"], 0.06, 10, slot=SLOT_ACCENT)
    drop = [(0.0, -0.16), (0.055, -0.05), (0.095, 0.04), (0.07, 0.12), (0.0, 0.17), (-0.07, 0.12), (-0.095, 0.04), (-0.055, -0.05)]
    g.add_prism_xz(drop, yl_front + 0.02, yl_front - 0.07, cx=hcx, cz=hl["lintel_z"], slot=SLOT_ACCENT, cap_back=True)
    objs["Tidegate_HallCrest"] = make_object("Tidegate_HallCrest", g, col, mats=mats, seed=SEED + 17)

    # ---- 暗窗/箭孔
    g = Geo()
    for (wx, wy, wz, sx_, sy_, sz_) in c["windows"]:
        g.add_box((wx, wy, wz), (sx_, sy_, sz_), slot=SLOT_ACCENT)
    objs["Tidegate_Windows"] = make_object("Tidegate_Windows", g, col, mats=mats, seed=SEED + 18)

    # ---- 东侧断裂高架石水槽 (2 墩 + 槽身 + 断落槽段)
    aq = c["aqueduct"]; g = Geo(); ax_ = aq["x"]; ay0, ay1 = aq["y0"], aq["y1"]; aym = (ay0 + ay1) / 2; aL = ay1 - ay0
    g.add_box((ax_, aym, aq["floor_z"] - 0.08), (aq["w"], aL, 0.16), slot=SLOT_STONE)
    for sy in (-1, 1):
        g.add_box((ax_ + sy * (aq["w"] / 2 - 0.06), aym, aq["floor_z"] + aq["wall_h"] / 2 - 0.04), (0.16, aL, aq["wall_h"]), slot=SLOT_STONE)
    for py in aq["piers"]:
        g.add_box((ax_, py, (aq["floor_z"] - 0.16) / 2), (aq["pier"], aq["pier"], aq["floor_z"] - 0.16), slot=SLOT_STONE)
    # 断落槽段 (斜倒在地)
    ch = Geo()
    ch.add_box((0.0, 0.0, 0.0), (1.05, 2.3, 0.15), slot=SLOT_STONE)
    for sx in (-1, 1):
        ch.add_box((sx * 0.46, 0.0, 0.24), (0.15, 2.3, 0.46), slot=SLOT_STONE)
    ch.transform(Rot(rx=14.0, ry=9.0, rz=32.0), (6.1, -3.7, 0.30))
    g.merge(ch)
    objs["Tidegate_Aqueduct"] = make_object("Tidegate_Aqueduct", g, col, mats=mats, bevel=0.04, jitter=0.014, seed=SEED + 19)

    # ---- PROP_: 木桶 2 + 木箱 1
    pr = c["props"]; brl = pr["barrel"]
    for i, (nm, pos) in enumerate(brl["places"]):
        gb = Geo(); hh = brl["h"]; re_, rm_ = brl["r_end"], brl["r_mid"]
        gb.add_lathe([(0.0, pos[2]), (re_, pos[2]), (rm_, pos[2] + hh * 0.32), (rm_, pos[2] + hh * 0.68), (re_, pos[2] + hh), (0.0, pos[2] + hh)],
                     brl["segs"], pos[0], pos[1], slot=SLOT_WOOD)
        for zc in (hh * 0.22, hh * 0.78):
            rr2 = re_ + (rm_ - re_) * (1.0 - abs(zc / hh - 0.5) * 2.0 * 0.9)
            gb.add_cyl_between((pos[0], pos[1], pos[2] + zc - 0.035), (pos[0], pos[1], pos[2] + zc + 0.035), rr2 + 0.02, brl["segs"], slot=SLOT_ACCENT)
        objs[nm] = make_object(nm, gb, col, mats=mats, jitter=0.008, seed=SEED + 30 + i)
    crp = pr["crate"]; g = Geo(); cpos = crp["pos"]; csz = crp["size"]; Rc = Rot(rz=crp["yaw"])
    gc0 = Geo(); gc0.add_box((0.0, 0.0, csz[2] / 2), csz, slot=SLOT_WOOD)
    for zband in (0.14, csz[2] - 0.14):
        gc0.add_box((0.0, 0.0, zband), (csz[0] + 0.04, csz[1] + 0.04, 0.09), slot=SLOT_WOOD)
    gc0.transform(Rc, (cpos[0], cpos[1], cpos[2]))
    g.merge(gc0)
    objs[crp["name"]] = make_object(crp["name"], g, col, mats=mats, jitter=0.008, seed=SEED + 33)
    return objs

# ----------------------------------------------------------------------------- vertex color painting
def paint_all(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    tr = c["trench"]; hc = c["channels"]; sl = c["sluice"]; hl = c["hall"]; gh = c["gatehouse"]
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

        if name in ("Tidegate_OuterWalls", "Tidegate_Gatehouse"):
            rgb = stone_rgb(wco, nrm, fh, area, sd, 20.0, 0.8, zg, moss_h=1.0, bottom_dark=0.22, bottom_h=1.0)
            streak = vnoise(wco, (1.6, 1.6, 0.18), sd + 7)
            rgb = rgb * (1.0 - 0.10 * np.clip(streak, 0, 1) * (1 - S(zr, 0.0, 1.0)))[:, None]
            if name == "Tidegate_Gatehouse":
                is_roof = (pm == "M_Roof")
                if is_roof.any():
                    rw = wco[is_roof]; rn = nrm[is_roof]; rf = fh[is_roof]
                    n1 = vnoise(rw, 1.0, sd + 3); n2 = vnoise(rw, (0.6, 2.6, 2.6), sd + 2)
                    s_ = np.clip(0.92 + 0.10 * n1 + 0.08 * n2 + 0.06 * rf + 0.12 * np.clip(rn[:, 2], -1, 1), 0.5, 1.22)
                    cc = mixc(COL["roof_dark"], COL["roof"], (s_ - 0.55) / 0.45)
                    hi = np.clip((s_ - 1.02) / 0.16, 0, 1)[:, None]; cc = cc * (1 - hi) + COL["roof_light"][None, :] * hi
                    rgb[is_roof] = warm_cool(cc, s_)
            set_colors(ob, rgb)
        elif name in ("Tidegate_Hall",):
            rgb = stone_rgb(wco, nrm, fh, area, sd, 16.0, 0.8, zg, moss_h=0.9, bottom_dark=0.20, bottom_h=0.9)
            streak = vnoise(wco, (1.6, 1.6, 0.18), sd + 7)
            rgb = rgb * (1.0 - 0.10 * np.clip(streak, 0, 1) * (1 - S(zr, 0.0, 1.0)))[:, None]
            set_colors(ob, rgb)
        elif name == "Tidegate_Trench":
            rgb = stone_rgb(wco, nrm, fh, area, sd, 10.0, 2.0, zg, moss_h=0.0, bottom_dark=0.10, bottom_h=0.4)
            wetf = np.clip(1.0 - S(zr, 0.10, tr["top_z"] + 0.25), 0, 1) * 0.80 + 0.10
            nw = 0.5 + 0.5 * vnoise(wco, 1.2, sd + 5)
            wetf = np.clip(wetf * (0.65 + 0.5 * nw), 0, 1) * 0.72
            rgb = rgb * (1 - wetf[:, None]) + COL["wet_green"][None, :] * (0.80 + 0.25 * nw)[:, None] * wetf[:, None]
            lowf = np.clip(S(zr, 0.2, -0.9), 0, 1) * 0.45
            rgb = rgb * (1 - lowf[:, None]) + COL["wet_dark"][None, :] * 1.05 * lowf[:, None]
            set_colors(ob, rgb)
        elif name in ("Tidegate_Channels", "Tidegate_SluiceFrames", "Tidegate_Aqueduct"):
            rgb = stone_rgb(wco, nrm, fh, area, sd, 8.0, 2.2, zg, moss_h=0.75, bottom_dark=0.22, bottom_h=0.8)
            wetf = np.clip(0.45 + 0.30 * vnoise(wco, 1.4, sd + 4), 0, 1) * (0.5 + 0.5 * np.clip(nrm[:, 2], -1, 1) * 0.5)
            wetf = np.clip(wetf, 0, 1) * 0.35
            rgb = rgb * (1 - wetf[:, None]) + COL["wet_green"][None, :] * 0.90 * wetf[:, None]
            set_colors(ob, rgb)
        elif name == "Tidegate_Water":
            n1 = 0.5 + 0.5 * vnoise(wco, 2.2, sd); n2 = 0.5 + 0.5 * vnoise(wco, (0.8, 0.8, 0.8), sd + 1)
            s_ = 0.95 + 0.16 * n1 + 0.08 * fh + 0.10 * np.clip(nrm[:, 2], 0, 1)
            rgb = mixc(COL["water_dark"], COL["water_light"], 0.22 + 0.55 * n1 * n2) * s_[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Tidegate_Roof":
            n1 = vnoise(wco, 0.8, sd); n2 = vnoise(wco, (0.5, 2.8, 2.8), sd + 2)
            s_ = np.clip(0.93 + 0.10 * n1 + 0.08 * n2 + 0.06 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1), 0.5, 1.22)
            rgb = mixc(COL["roof_dark"], COL["roof"], (s_ - 0.55) / 0.45)
            hi = np.clip((s_ - 1.02) / 0.16, 0, 1)[:, None]; rgb = rgb * (1 - hi) + COL["roof_light"][None, :] * hi
            rgb = warm_cool(rgb, s_)
            blot = 0.5 + 0.5 * vnoise(wco, 0.9, sd + 5)
            mw = np.clip((blot - 0.32) * 1.1 * np.clip(nrm[:, 2], 0, 1), 0, 1) * 0.34
            rgb = rgb * (1 - mw[:, None]) + COL["moss"][None, :] * 0.78 * mw[:, None]
            set_colors(ob, rgb)
        elif name == "Tidegate_OuterGate":
            set_colors(ob, planks_paint(wco, nrm, fh, xr, gh["gate_w"] / 2, 5, [0.96, 0.86, 1.04, 0.90, 1.0], zg, sd, moss_h=0.55))
        elif name == "Tidegate_InnerGate":
            set_colors(ob, planks_paint(wco, nrm, fh, xr, hl["gate_w"] / 2, 4, [0.97, 0.87, 1.04, 0.92], zg + hl["bottom_z"], sd, moss_h=0.35))
        elif name in ("Tidegate_OuterGateIron", "Tidegate_InnerGateIron", "Tidegate_SluiceGates"):
            set_colors(ob, iron_paint(wco, nrm, fh, sd))
        elif name in ("Tidegate_CrestWheel", "Tidegate_ValveWheels", "Tidegate_HallCrest"):
            set_colors(ob, bronze_paint(wco, nrm, fh, sd))
        elif name == "Tidegate_Windows":
            n1 = 0.5 + 0.5 * vnoise(wco, 2.4, sd)
            set_colors(ob, COL["window_dark"][None, :] * (0.82 + 0.35 * n1 + 0.10 * fh)[:, None])
        elif name == "PART_Bridge":
            rgb = planks_paint(wco, nrm, fh, xr, c["bridge"]["width"] / 2, 6, [0.96, 0.86, 1.04, 0.92, 1.0, 0.88], zg - 0.1, sd, moss_h=0.45, grain_freq=(1.2, 3.0, 0.4))
            low = np.clip(1.0 - S(zr, 0.05, 0.42), 0, 1)
            nw = 0.5 + 0.5 * vnoise(wco, 1.3, sd + 6)
            rgb = rgb * (1.0 - 0.35 * low)[:, None]
            mw = low * (0.35 + 0.4 * nw)
            rgb = rgb * (1 - mw[:, None]) + COL["wet_green"][None, :] * 0.9 * mw[:, None]
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name.startswith("PROP_Tidegate_Barrel"):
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
            if acc.any(): rgb[acc] = iron_paint(wco[acc], nrm[acc], fh[acc], sd + 4)
            set_colors(ob, rgb)
        elif name == "PROP_Tidegate_Crate_01":
            rgb = planks_paint(wco, nrm, fh, xr + 0.25 * yr, 0.5, 3, [0.97, 0.88, 1.02], zg, sd, moss_h=0.3, grain_freq=(2.4, 2.4, 0.6))
            set_colors(ob, rgb)
        else:
            set_colors(ob, np.ones((nl, 3), dtype=np.float32) * 0.8)
    return True

# ----------------------------------------------------------------------------- overlay / anchors / collision
def build_overlay(cols, mats):
    c = CFG; col = cols["Tidegate_Overlay_Corrupt"]; ov = c["overlay"]; objs = {}
    for key, obj_name, sd_off in (("vines_hall", "OVERLAY_Tidegate_Vines_Hall", 501), ("vines_gate", "OVERLAY_Tidegate_Vines_Gate", 502)):
        vk = ov[key]; g = Geo()
        for k, sp in enumerate(vk["specs"]):
            n_ = vk["pts"]; t = np.linspace(0.0, 1.0, n_)
            x = sp["x0"] + 0.28 * np.sin(2 * math.pi * 0.9 * t + k * 1.3) * t
            z = sp["z0"] + (sp["z1"] - sp["z0"]) * t
            y = sp["y0"] - 0.03 + sp["wob"] * np.sin(2 * math.pi * sp["f"] * t + sp["ph"]) * np.sin(math.pi * t)
            end_in = np.maximum(1.0 - S(t, 0.0, 0.10), 1.0 - S(1.0 - t, 0.0, 0.10))
            y = y + 0.18 * end_in
            rr = vk["tube_base"] * (0.55 + 0.65 * np.sin(math.pi * t) ** 0.7)
            g.add_tube([(x[i], y[i], z[i]) for i in range(n_)], rr, sides=vk["sides"], slot=SLOT_CORRUPT, twist=0.45 + 0.1 * k)
        objs[obj_name] = make_object(obj_name, g, col, mats=mats, recalc=True, seed=SEED + sd_off)
    cr = ov["crystals"]; g = Geo(); rng = np.random.default_rng(SEED + 503)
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
    objs["OVERLAY_Tidegate_Crystals"] = make_object("OVERLAY_Tidegate_Crystals", g, col, mats=mats, recalc=True, seed=SEED + 503)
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
    c = CFG; col = cols["Tidegate_Anchors"]; pl = c["place"]; gh = c["gatehouse"]; hl = c["hall"]; sl = c["sluice"]; br = c["bridge"]
    gate_front_y = gh["ty"] - gh["td"] / 2
    defs = [
        ("ANCHOR_Tidegate_gate_enter", (0.0, gate_front_y - 1.5, 0.0), None),
        ("ANCHOR_Tidegate_inner_gate", (0.0, hl["cy"] - hl["d"] / 2 - 1.7, hl["bottom_z"] + hl["gate_h"] * 0.45), None),
        ("ANCHOR_Tidegate_orb", (hl["cx"], hl["cy"], 1.8), None),
        ("ANCHOR_Tidegate_valve_in", (sl["xs"][0], sl["y"], sl["wheel_z"]), None),
        ("ANCHOR_Tidegate_valve_out", (sl["xs"][1], sl["y"], sl["wheel_z"]), None),
        ("ANCHOR_Tidegate_bridge", (br["origin"][0], br["origin"][1], br["deck_top"]), None),
    ]
    objs = {}
    for name, loc_l, mode in defs:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors"]["size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        objs[name] = ob
    return objs

def build_collision(cols):
    c = CFG; col = cols["Tidegate_Collision"]; objs = {}; grey = COL["stone_shade"]
    def finish(ob):
        me = ob.data; make_uv(me)
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = grey
        attr.data.foreach_set("color", rgba.ravel())
        ob.display_type = 'WIRE'; ob.hide_render = True
        return ob
    wl = c["walls"]; gh = c["gatehouse"]; hx = wl["hx"]; yf = wl["y_front"]; yb = wl["y_back"]; tw_ = wl["thick"]; t_out = gh["tx"] + gh["tw"] / 2
    seg_w = (hx + tw_ / 2) - t_out; g = Geo()
    for sx in (-1, 1):
        g.add_box((sx * (t_out + seg_w / 2), yf, wl["h_front"] / 2), (seg_w, tw_, wl["h_front"]))
        g.add_box((sx * hx, (yf + yb) / 2, wl["h_side"] / 2), (tw_, yb - yf, wl["h_side"]))
    g.add_box((0.0, yb, wl["h_back"] / 2), (2 * hx, tw_, wl["h_back"]))
    objs["COL_Tidegate_OuterWalls"] = finish(make_object("COL_Tidegate_OuterWalls", g, col, mats=None, recalc=True))
    g = Geo(); g.add_box((0.0, gh["ty"], gh["th"] / 2), (2 * (gh["tx"] + gh["tw"] / 2), gh["td"], gh["th"]))
    objs["COL_Tidegate_Gatehouse"] = finish(make_object("COL_Tidegate_Gatehouse", g, col, mats=None, recalc=True))
    hl = c["hall"]; g = Geo(); g.add_box((hl["cx"], hl["cy"], hl["h"] / 2), (hl["w"], hl["d"], hl["h"]))
    objs["COL_Tidegate_Hall"] = finish(make_object("COL_Tidegate_Hall", g, col, mats=None, recalc=True))
    tr = c["trench"]; pb_, pt_ = tr["bottom_z"], tr["top_z"]; wt = tr["wall_t"]; Hp = pt_ - pb_; zc_ = (pb_ + pt_) / 2
    g = Geo(); x0, x1, y0, y1 = tr["x0"], tr["x1"], tr["y0"], tr["y1"]; Wp = x1 - x0; Dp = y1 - y0
    g.add_box((x0 + wt / 2, (y0 + y1) / 2, zc_), (wt, Dp, Hp)); g.add_box((x1 - wt / 2, (y0 + y1) / 2, zc_), (wt, Dp, Hp))
    g.add_box(((x0 + x1) / 2, y0 + wt / 2, zc_), (Wp - 2 * wt, wt, Hp)); g.add_box(((x0 + x1) / 2, y1 - wt / 2, zc_), (Wp - 2 * wt, wt, Hp))
    objs["COL_Tidegate_Trench"] = finish(make_object("COL_Tidegate_Trench", g, col, mats=None, recalc=True))
    br = c["bridge"]; g = Geo(); g.add_box((br["origin"][0], br["origin"][1], br["deck_top"] - br["deck_t"] / 2), (br["width"], br["length"], 0.30))
    objs["COL_Tidegate_Bridge"] = finish(make_object("COL_Tidegate_Bridge", g, col, mats=None, recalc=True))
    sl = c["sluice"]; g = Geo()
    for xv in sl["xs"]:
        g.add_box((xv, sl["y"], (sl["z_bottom"] + sl["z_bottom"] + sl["post_h"] + sl["lintel_h"]) / 2),
                  (sl["post_w"] + 0.05, sl["lintel_len"], sl["post_h"] + sl["lintel_h"] + 0.3))
    objs["COL_Tidegate_Valves"] = finish(make_object("COL_Tidegate_Valves", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs

# ----------------------------------------------------------------------------- PART test
def part_test(objs):
    print("\n=== PART 测试 (PART_Bridge 沿 +Z 浮起 0.5m) ===")
    ok_all = True
    ob = objs["PART_Bridge"]; bpy.context.view_layer.update()
    P0 = [ob.matrix_world @ v.co for v in ob.data.vertices]; o0 = ob.location.copy()
    ob.location.z += 0.5; bpy.context.view_layer.update()
    P1 = [ob.matrix_world @ v.co for v in ob.data.vertices]
    movedz = max(abs((a - b).z) for a, b in zip(P0, P1)); drift_xy = max(max(abs((a - b).x), abs((a - b).y)) for a, b in zip(P0, P1))
    ob.location = o0; bpy.context.view_layer.update()
    P2 = [ob.matrix_world @ v.co for v in ob.data.vertices]
    drift = max((a - b).length for a, b in zip(P0, P2))
    ok = movedz > 0.49 and drift_xy < 1e-5 and drift < 1e-5; ok_all &= ok
    print("  %-12s 轴=+Z 原点=(%.2f,%.2f,%.2f)  浮起 0.5m 位移=%.3f m  横向漂移=%.2e m  复位漂移=%.2e m  %s" %
          ("PART_Bridge", o0.x, o0.y, o0.z, movedz, drift_xy, drift, "PASS" if ok else "FAIL"))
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
        print("  %-26s tris=%4d  z:[%6.2f,%6.2f]  mats=%-14s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(m.replace("M_", "") for m in obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 包围盒 X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("本体三角面: %d / 8000 (余量 %d) | 网格对象 %d | PART 测试: %s" % (total_tris, 8000 - total_tris, len(rows), "PASS" if part_ok else "FAIL"))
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
        print("  %-28s loc=(%.2f, %.2f, %.2f) rot_deg=%s  (相对建筑地面中心: %.2f, %.2f, %.2f)" %
              (ob.name, *ob.location, rot, ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2]))
    col_tris = 0
    print("\n=== 碰撞代理 (集合 %s_Collision, 线框, 不渲染) ===" % c["asset"])
    for ob in bpy.data.collections[c["asset"] + "_Collision"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); col_tris += tr
        print("  %-26s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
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
    tr = c["trench"]; br = c["bridge"]; sl = c["sluice"]; hl = c["hall"]
    spec = [
        ("院落墙外宽(X)", 20.8, bb("Tidegate_OuterWalls")[0].x), ("院落总深(Y, 含门楼)", None, bb("Tidegate_OuterWalls")[0].y + bb("Tidegate_Gatehouse")[0].y),
        ("外墙最高(含前墙城齿)", 2.84, bb("Tidegate_OuterWalls")[0].z), ("门楼高(到塔顶)", 6.45, bb("Tidegate_Gatehouse")[2].z - zb),
        ("深沟长(X)", 16.4, bb("Tidegate_Trench")[0].x), ("深沟宽(Y)", 4.4, bb("Tidegate_Trench")[0].y),
        ("深沟底深(池底)", -1.6, bb("Tidegate_Trench")[1].z - zb + 0.15), ("沟壁顶高", 0.5, bb("Tidegate_Trench")[2].z - zb),
        ("浮桥总宽(含侧浮筒)", 2.16, bb("PART_Bridge")[0].x), ("浮桥长", 4.8, bb("PART_Bridge")[0].y),
        ("官邸长(X)", 10.8, bb("Tidegate_Hall")[0].x), ("官邸高(墙身)", 4.8, bb("Tidegate_Hall")[2].z - zb - 2.1),
        ("官邸屋脊高", 6.9, bb("Tidegate_Roof")[2].z - zb - 0.13),
        ("阀轮高(阀轮中心)", 3.0, sl["wheel_z"]),
    ]
    print("\n=== 与规格对比 ===")
    for label, tgt, val in spec:
        if tgt is None:
            print("  %-26s (参考) 实测 %8.3f" % (label, val)); continue
        dev = val - tgt; pct = dev / abs(tgt) * 100.0
        print("  %-26s 规格 %7.3f  实测 %8.3f  偏差 %+7.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= 5.0 + 1e-6 else "CHECK"))
    print("\nPART 原点: PART_Bridge=(%.2f,%.2f,%.2f) 相对=(%.2f,%.2f,%.2f) 轴=+Z 浮起" %
          (*O["PART_Bridge"].location, O["PART_Bridge"].location.x - pl[0], O["PART_Bridge"].location.y - pl[1], O["PART_Bridge"].location.z - pl[2]))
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
    col_ov = cols["Tidegate_Overlay_Corrupt"]
    files = []
    std_views = [
        ("front", rel((0.0, -44.0, 11.0)), rel((0.0, -2.5, 3.6)), 38, (1024, 1024), None),
        ("side", rel((42.0, -1.0, 11.0)), rel((0.0, -1.0, 3.4)), 38, (1024, 1024), None),
        ("three_quarter", rel((26.0, -33.0, 20.0)), rel((0.0, -1.0, 3.2)), 36, (1024, 1024), None),
        ("top", rel((0.0, -1.0, 50.0)), rel((0.0, -1.0, 0.0)), 40, (1024, 1024), (0.0, 0.0, 0.0)),
    ]
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res, rot in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res, rot))
    for vname, loc, tgt, lens, res in [
        ("r4_detail_corrupt_gate", rel((3.0, -23.0, 5.0)), rel((0.0, -11.5, 3.2)), 40, (1024, 1024)),
        ("r4_detail_corrupt_bridge", rel((9.5, -11.0, 6.5)), rel((0.0, 0.4, 0.3)), 34, (1024, 1024)),
        ("r4_detail_corrupt_valves", rel((13.0, -8.5, 5.5)), rel((7.6, 0.4, 1.5)), 38, (1024, 1024)),
        ("r4_detail_corrupt_hall", rel((3.5, -8.0, 4.6)), rel((0.0, 4.8, 3.2)), 38, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    fv = c["far_view"]
    lp.flat_world(bpy.context.scene, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r4_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 9.0)), rel((0.0, -1.0, 4.5)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(bpy.context.scene)
    files.append(lp.placed_terrain_shot(bpy.context.scene, cam, c["asset"], rel((18.0, -46.0, 20.0)), rel((0.0, -1.0, 3.2)), 42, os.path.join(PREVIEW_DIR, "%s_r4_placed_on_terrain.png" % c["asset"])))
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

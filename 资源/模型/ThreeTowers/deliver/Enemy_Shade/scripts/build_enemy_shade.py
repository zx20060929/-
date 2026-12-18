# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A（静态网格）· 蚀影 Shade（杂兵 · 无面孔的半透明紫黑影子）
# 依据: 敌人与Boss建模需求.md §2.1 / 敌人建模交接说明.md / OPENGL_AI接入规范.md §0-§3
# 造型: 无面孔、半透明、轮廓飘忽; 三座堡垒各一变体 (同一 glb 内 3 个可互换主体, 引擎按场景显示其一):
#   Shade_Body        —— 风 (风语哨垒): 像被风撕碎的旗子 (兜帽撕影 + 旗尾向后甩)
#   Shade_Body_Tide   —— 水 (潮闸堡): 拖水草的黑色泥团, 从水里冒出 (泥团 + 垂落泥裙 + 6 缕水草)
#   Shade_Body_Cinder —— 火 (余烬岗): 没有火焰的黑烟, 在火盆间飘 (S 形上升烟团 + 飘散烟尾)
# 材质: 仅 M_Corrupt (顶点色紫黑 #2A1B3A -> #120A1E 渐变, 顶点 alpha≈0.5 半透明, 边缘更透; doubleSided)
# 碰撞: COL_Shade (八边棱柱近似盒 r=0.45 x h1.80, 无材质不渲染); 锚点: ANCHOR_contact (接触伤害中心, 离地 1.0m)
# 原点=地面中心, 正面朝 -Y (无面孔暗腔朝 -Y), 缩放 1; 悬浮不触地 (底缘 z≈0.06..0.20)
# 集合: Enemy_Shade / Enemy_Shade_Collision / Enemy_Shade_Anchors; 无骨骼/动画 (阶段 B 由 shader 顶点摆动, 不做 clip)
import bpy, bmesh, os, math, time, sys as _sys
from mathutils import Vector, Euler
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
PREVIEW_DIR = os.path.join(ROOT, "previews")
if os.path.dirname(os.path.abspath(__file__)) not in _sys.path:
    _sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import lighting_preset as lp

SEED = 20261222
SLOT_IRON, SLOT_CORRUPT = 0, 1

ENEMY_ID = "Shade"
C_BODY = "Enemy_Shade"; C_COL = "Enemy_Shade_Collision"; C_ANC = "Enemy_Shade_Anchors"

CFG = dict(
    enemy_id=ENEMY_ID, asset=ENEMY_ID, tag="蚀影 (紫黑半透明影子 · 风/水/火三变体)", round=1, seed=SEED,
    place=(-3.6, -16.0, 10.0),                      # 主工程 Scene 内预览摆放 (麦溪村台地, Knight 左侧); 三变体左右排开
    collections=[C_BODY, C_COL, C_ANC],
    rig_name="PreviewRig_" + ENEMY_ID,
    budget_min=800, budget_max=1500,
    materials=dict(roughness=0.9, metallic=0.0),
    anchors_size=0.5,
    far_view=dict(distance=11.0, width=512, height=512, lens=62, sky="#BFD3EA"),
    theme="#2A1B3A",                               # 紫黑
)

# 三个变体的主工程预览横向偏移 (各自原点=自身地面中心; 导出 glb 时全部归零)
BODY_OFFSETS = {"Shade_Body": (-1.35, 0.0), "Shade_Body_Tide": (0.0, 0.0), "Shade_Body_Cinder": (1.35, 0.0)}
BODY_ORDER = ["Shade_Body", "Shade_Body_Tide", "Shade_Body_Cinder"]
BODY_VARIANTS = {"Shade_Body": "wind", "Shade_Body_Tide": "tide", "Shade_Body_Cinder": "cinder"}

# 锚点 (相对地面中心; 接触伤害中心约离地 1.0m)
ANCHOR_DEFS = [("ANCHOR_contact", (0.0, 0.0, 1.000))]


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

    def transform(self, rot=None, trans=(0.0, 0.0, 0.0)):
        out = []
        for p in self.v:
            v = Vector(p)
            if rot is not None: v = rot @ v
            out.append((v.x + trans[0], v.y + trans[1], v.z + trans[2]))
        self.v = out

    def add_box(self, center, size, rot=None, slot=0):
        sx, sy, sz = size[0] / 2, size[1] / 2, size[2] / 2
        pts = [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
               (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz)]
        if rot is not None: pts = [tuple(rot @ Vector(p)) for p in pts]
        pts = [(p[0] + center[0], p[1] + center[1], p[2] + center[2]) for p in pts]
        self.add(pts, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], slot)

    def add_cyl_between(self, p0, p1, r, segs=8, cap0=True, cap1=True, r1=None, slot=0, phase=0.0):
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

    def add_loft_ell(self, rings, segs=12, cx=0.0, cy=0.0, slot=0, cap_bottom=True, cap_top=True, phase=0.0):
        verts = []; ring_ids = []
        for (z, rx, ry, yoff) in rings:
            ids = []
            for i in range(segs):
                a = phase + 2 * math.pi * i / segs
                ids.append(len(verts)); verts.append((cx + rx * math.cos(a), cy + yoff + ry * math.sin(a), z))
            ring_ids.append(ids)
        faces = []
        for k in range(len(rings) - 1):
            A, B = ring_ids[k], ring_ids[k + 1]
            for i in range(segs):
                j = (i + 1) % segs
                faces.append((A[i], A[j], B[j], B[i]))
        if cap_bottom:
            c = len(verts); z, rx, ry, yoff = rings[0]; verts.append((cx, cy + yoff, z))
            for i in range(segs):
                j = (i + 1) % segs; faces.append((c, ring_ids[0][j], ring_ids[0][i]))
        if cap_top:
            c = len(verts); z, rx, ry, yoff = rings[-1]; verts.append((cx, cy + yoff, z))
            for i in range(segs):
                j = (i + 1) % segs; faces.append((c, ring_ids[-1][i], ring_ids[-1][j]))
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

    def add_tube(self, pts, radii, sides=5, slot=0, cap_tip=True, cap_start=True, twist=0.0):
        P = np.asarray(pts, dtype=np.float64); n = len(P); tang = np.gradient(P, axis=0)
        if np.ndim(radii) == 0: radii = [float(radii)] * n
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
            c1 = len(verts); verts.append(tuple(P[-1] + (P[-1] - P[-2]) * 0.25))
            base = (n - 1) * sides
            for k in range(sides): faces.append((c1, base + k, base + (k + 1) % sides))
        self.add(verts, faces, slot)

    def add_spike(self, base, tip, r, sides=4, slot=0, shoulder=0.55):
        b = np.asarray(base, float); t = np.asarray(tip, float); ax = t - b; L = np.linalg.norm(ax)
        T = ax / (L + 1e-12); ref = np.array([0.0, 0.0, 1.0]) if abs(T[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
        u = np.cross(T, ref); u /= (np.linalg.norm(u) + 1e-12); w = np.cross(T, u)
        def ring(p, rr):
            return [tuple(p + rr * (math.cos(2 * math.pi * k / sides) * u + math.sin(2 * math.pi * k / sides) * w)) for k in range(sides)]
        verts = ring(b, r) + ring(b + ax * shoulder, r * 0.62)
        apex = len(verts); verts.append(tuple(t)); c = len(verts); verts.append(tuple(b))
        faces = []
        for k in range(sides):
            k2 = (k + 1) % sides
            faces.append((k, k2, sides + k2, sides + k)); faces.append((sides + k, sides + k2, apex)); faces.append((c, k2, k))
        self.add(verts, faces, slot)


def Rot(rx=0.0, ry=0.0, rz=0.0):
    return Euler((math.radians(rx), math.radians(ry), math.radians(rz)), 'XYZ').to_matrix()


def hex2lin(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)


def S(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t)


PALETTE_HEX = dict(
    shade_void="#0B0714", shade_deep="#120A1E", shade_low="#1B1129", shade_mid="#2A1B3A", shade_hi="#3A2752",
    shade_teal="#17252C", shade_ash="#3C3844", steel_shadow="#343840",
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
    w = np.stack([0.09 * (s_ - 1.0), 0.015 * (s_ - 1.0), -0.11 * (s_ - 1.0)], axis=1)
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


# ----------------------------------------------------------------------------- scene utils
def clean():
    for cname in list(CFG["collections"]) + [CFG["rig_name"]]:
        col = bpy.data.collections.get(cname)
        if col:
            for o in list(col.objects):
                data = o.data; bpy.data.objects.remove(o, do_unlink=True)
                if data and data.users == 0:
                    if isinstance(data, bpy.types.Mesh): bpy.data.meshes.remove(data)
                    elif isinstance(data, bpy.types.Light): bpy.data.lights.remove(data)
                    elif isinstance(data, bpy.types.Camera): bpy.data.cameras.remove(data)
            bpy.data.collections.remove(col)
    for nm in ("PreviewGround_" + ENEMY_ID, "PreviewCam_" + ENEMY_ID):
        o = bpy.data.objects.get(nm)
        if o:
            d = o.data; bpy.data.objects.remove(o, do_unlink=True)
            if d and d.users == 0 and isinstance(d, bpy.types.Mesh): bpy.data.meshes.remove(d)


def get_scene():
    scn = bpy.data.scenes.get("Scene") or bpy.context.scene
    try: bpy.context.window.scene = scn
    except Exception as e: print("window.scene:", e)
    return scn


def get_collections(scn):
    cols = {}
    for cname in CFG["collections"]:
        col = bpy.data.collections.get(cname)
        if col is None:
            col = bpy.data.collections.new(cname); scn.collection.children.link(col)
        cols[cname] = col
    return cols


def make_material(name):
    m = bpy.data.materials.get(name)
    if m is not None: return m
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree
    for nd in list(nt.nodes): nt.nodes.remove(nd)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (360, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (40, 0)
    vc = nt.nodes.new("ShaderNodeVertexColor"); vc.location = (-260, 60); vc.layer_name = "Col"
    nt.links.new(vc.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = CFG["materials"]["roughness"]
    bsdf.inputs["Metallic"].default_value = CFG["materials"]["metallic"]
    if "Specular IOR Level" in bsdf.inputs: bsdf.inputs["Specular IOR Level"].default_value = 0.25
    nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    m.diffuse_color = (0.75, 0.7, 0.62, 1.0); m.use_backface_culling = False
    return m


def get_materials():
    return {SLOT_IRON: make_material("M_Accent"), SLOT_CORRUPT: make_material("M_Corrupt")}


def recalc_normals(me):
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free(); me.update()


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


def make_object(name, geo, col, origin=(0.0, 0.0, 0.0), mats=None, recalc=True):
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


# ----------------------------------------------------------------------------- build: 三个变体主体
def build_wind_body():
    """风 · 撕碎旗影: 兜帽撕影 + 后垂尖 + 5 条向后甩出的破旗尾 + 2 条底部残须"""
    g = Geo()
    hood = [(1.12, 0.255, 0.215, 0.00), (1.26, 0.285, 0.235, 0.00), (1.44, 0.278, 0.232, 0.00),
            (1.60, 0.244, 0.208, 0.00), (1.73, 0.182, 0.166, 0.00), (1.82, 0.092, 0.098, 0.01)]
    g.add_loft_ell(hood, segs=9, slot=SLOT_CORRUPT)
    peak = [(0.0, 0.02, 1.80), (0.0, 0.115, 1.885), (0.0, 0.225, 1.915), (0.0, 0.345, 1.885), (0.0, 0.44, 1.80)]
    g.add_tube(peak, [0.088, 0.074, 0.058, 0.040, 0.008], sides=5, slot=SLOT_CORRUPT, twist=0.25)
    g.add_ellipsoid((0.0, -0.175, 1.545), (0.132, 0.080, 0.168), segs=8, rings=3, slot=SLOT_CORRUPT)
    torso = [(0.78, 0.265, 0.220, 0.00), (0.94, 0.300, 0.246, 0.00), (1.12, 0.285, 0.235, 0.00)]
    g.add_loft_ell(torso, segs=9, slot=SLOT_CORRUPT)
    strips = [
        ([(0.06, 0.16, 0.86), (0.12, 0.34, 0.80), (0.22, 0.54, 0.76), (0.34, 0.74, 0.80), (0.46, 0.92, 0.72)], [0.085, 0.110, 0.092, 0.060, 0.008]),
        ([(-0.06, 0.17, 0.78), (-0.02, 0.36, 0.66), (0.06, 0.56, 0.56), (0.14, 0.76, 0.52), (0.22, 0.94, 0.44)], [0.080, 0.100, 0.082, 0.052, 0.008]),
        ([(0.15, 0.13, 0.70), (0.28, 0.28, 0.62), (0.42, 0.46, 0.60), (0.56, 0.64, 0.64), (0.68, 0.82, 0.58)], [0.070, 0.088, 0.072, 0.046, 0.007]),
        ([(-0.18, 0.12, 0.70), (-0.30, 0.26, 0.62), (-0.42, 0.42, 0.60), (-0.52, 0.56, 0.62)], [0.065, 0.075, 0.052, 0.007]),
        ([(0.0, -0.02, 0.70), (0.04, 0.10, 0.48), (0.02, 0.20, 0.30), (0.06, 0.28, 0.22)], [0.075, 0.070, 0.045, 0.006]),
    ]
    for (pts, rr) in strips:
        g.add_tube(pts, rr, sides=4, slot=SLOT_CORRUPT, twist=0.35)
    g.add_tube([(0.10, 0.02, 0.70), (0.16, 0.06, 0.48), (0.12, 0.14, 0.28), (0.04, 0.20, 0.18)], [0.060, 0.052, 0.034, 0.006], sides=4, slot=SLOT_CORRUPT, twist=0.3)
    g.add_tube([(-0.12, 0.03, 0.68), (-0.18, 0.08, 0.46), (-0.22, 0.16, 0.28), (-0.30, 0.22, 0.20)], [0.056, 0.048, 0.030, 0.006], sides=4, slot=SLOT_CORRUPT, twist=0.3)
    return g


def build_tide_body():
    """水 · 水草泥团: 泥团主体 + 顶团 + 3 条垂落泥裙 + 6 缕水草"""
    g = Geo()
    g.add_ellipsoid((0.0, 0.02, 0.58), (0.40, 0.34, 0.52), segs=10, rings=4, slot=SLOT_CORRUPT)
    g.add_ellipsoid((0.0, -0.08, 1.20), (0.27, 0.25, 0.33), rot=Rot(rx=8.0), segs=10, rings=4, slot=SLOT_CORRUPT)
    g.add_ellipsoid((0.0, -0.275, 1.185), (0.145, 0.085, 0.185), segs=8, rings=3, slot=SLOT_CORRUPT)
    lobes = [
        ([(-0.24, -0.16, 0.62), (-0.34, -0.20, 0.46), (-0.36, -0.18, 0.28), (-0.32, -0.14, 0.16)], [0.105, 0.115, 0.085, 0.012]),
        ([(0.24, -0.16, 0.62), (0.34, -0.20, 0.46), (0.37, -0.18, 0.28), (0.33, -0.13, 0.16)], [0.105, 0.115, 0.085, 0.012]),
        ([(0.0, 0.20, 0.60), (0.04, 0.34, 0.44), (0.02, 0.40, 0.26), (-0.02, 0.38, 0.14)], [0.115, 0.120, 0.085, 0.012]),
    ]
    for (pts, rr) in lobes:
        g.add_tube(pts, rr, sides=4, slot=SLOT_CORRUPT, twist=0.3)
    weeds = [
        ([(0.06, -0.02, 1.44), (0.12, 0.04, 1.62), (0.06, 0.16, 1.74), (-0.04, 0.26, 1.78)], [0.032, 0.028, 0.020, 0.005]),
        ([(-0.07, -0.02, 1.43), (-0.15, 0.05, 1.58), (-0.13, 0.17, 1.66), (-0.22, 0.27, 1.70)], [0.030, 0.026, 0.018, 0.005]),
        ([(0.22, -0.02, 1.28), (0.34, 0.02, 1.18), (0.42, 0.10, 1.02), (0.46, 0.18, 0.86)], [0.030, 0.034, 0.026, 0.006]),
        ([(-0.22, -0.02, 1.28), (-0.34, 0.02, 1.16), (-0.42, 0.10, 1.00), (-0.48, 0.18, 0.82)], [0.030, 0.034, 0.026, 0.006]),
        ([(0.10, -0.22, 1.05), (0.16, -0.30, 0.88), (0.12, -0.33, 0.68), (0.18, -0.30, 0.50)], [0.028, 0.032, 0.024, 0.006]),
        ([(-0.10, -0.22, 1.05), (-0.18, -0.30, 0.86), (-0.14, -0.32, 0.66), (-0.22, -0.28, 0.46)], [0.028, 0.032, 0.024, 0.006]),
    ]
    for (pts, rr) in weeds:
        g.add_tube(pts, rr, sides=4, slot=SLOT_CORRUPT, twist=0.45)
    return g


def build_cinder_body():
    """火 · 黑烟: 6 团 S 形上升烟球 + 4 条飘散烟尾 (无火焰, 无余烬色)"""
    g = Geo()
    puffs = [
        ((0.00, 0.02, 0.36), (0.30, 0.27, 0.24), 0.0),
        ((-0.06, 0.04, 0.66), (0.35, 0.31, 0.28), 14.0),
        ((0.05, 0.02, 0.98), (0.32, 0.29, 0.27), -12.0),
        ((0.01, -0.03, 1.30), (0.28, 0.26, 0.27), 6.0),
        ((-0.04, 0.00, 1.60), (0.22, 0.20, 0.22), -8.0),
        ((0.02, 0.05, 1.84), (0.13, 0.12, 0.14), 0.0),
    ]
    for (c_, r_, ry_) in puffs:
        g.add_ellipsoid(c_, r_, rot=Rot(ry=ry_), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_ellipsoid((0.0, -0.235, 1.33), (0.125, 0.080, 0.155), segs=8, rings=3, slot=SLOT_CORRUPT)
    tails = [
        ([(-0.14, 0.06, 1.72), (-0.30, 0.14, 1.86), (-0.44, 0.22, 1.90), (-0.56, 0.30, 1.82)], [0.070, 0.056, 0.036, 0.007]),
        ([(0.16, 0.04, 1.58), (0.34, 0.10, 1.66), (0.48, 0.16, 1.60), (0.60, 0.24, 1.48)], [0.075, 0.060, 0.038, 0.007]),
        ([(0.0, 0.18, 0.80), (0.04, 0.34, 0.64), (0.0, 0.46, 0.46), (0.06, 0.56, 0.34)], [0.095, 0.080, 0.050, 0.008]),
        ([(-0.20, 0.10, 0.52), (-0.34, 0.20, 0.42), (-0.40, 0.30, 0.28)], [0.075, 0.050, 0.007]),
    ]
    for (pts, rr) in tails:
        g.add_tube(pts, rr, sides=4, slot=SLOT_CORRUPT, twist=0.4)
    return g


def build_anchors(cols, mats):
    c = CFG; col = cols[C_ANC]; pl = c["place"]; objs = {}
    roles = {"ANCHOR_contact": "接触伤害中心 (contact)"}
    for name, loc_l in ANCHOR_DEFS:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors_size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        ob["anchor_role"] = roles.get(name, "")
        objs[name] = ob
    return objs


def build_collision(cols):
    c = CFG; col = cols[C_COL]; objs = {}; grey = COL["steel_shadow"]
    def finish(ob):
        me = ob.data; make_uv(me)
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = grey
        attr.data.foreach_set("color", rgba.ravel())
        ob.display_type = 'WIRE'; ob.hide_render = True
        return ob
    g = Geo(); R, H, segs = 0.45 / math.cos(math.pi / 8.0), 1.80, 8
    verts = []
    for z in (0.0, H):
        for i in range(segs):
            a = 2 * math.pi * i / segs + math.pi / 8.0
            verts.append((R * math.cos(a), R * math.sin(a), z))
    faces = []
    for i in range(segs):
        j = (i + 1) % segs; faces.append((i, j, segs + j, segs + i))
    c0 = len(verts); verts.append((0.0, 0.0, 0.0))
    for i in range(segs):
        j = (i + 1) % segs; faces.append((c0, j, i))
    c1 = len(verts); verts.append((0.0, 0.0, H))
    for i in range(segs):
        j = (i + 1) % segs; faces.append((c1, segs + i, segs + j))
    g.add(verts, faces, 0)
    objs["COL_Shade"] = finish(make_object("COL_Shade", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs


# ----------------------------------------------------------------------------- materials: 半透明 M_Corrupt
def enable_corrupt_alpha():
    """让 M_Corrupt 使用顶点色 alpha 混合 (Col.Alpha -> Principled.Alpha, 混合模式); 其它资产顶点 alpha=1 不受影响"""
    m = bpy.data.materials.get("M_Corrupt")
    if m is None or not m.use_nodes: return
    nt = m.node_tree
    bsdf = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None)
    vc = next((n for n in nt.nodes if n.type == 'VERTEX_COLOR'), None)
    if bsdf is None or vc is None: return
    if "Alpha" in bsdf.inputs and not bsdf.inputs["Alpha"].is_linked:
        nt.links.new(vc.outputs["Alpha"], bsdf.inputs["Alpha"])
    try:
        if hasattr(m, "surface_render_method"): m.surface_render_method = 'BLENDED'
        if hasattr(m, "blend_method"):
            try: m.blend_method = 'BLEND'
            except Exception: pass
    except Exception as e: print("blend mode:", e)
    m.use_backface_culling = False
    print("M_Corrupt alpha blend enabled")


# ----------------------------------------------------------------------------- vertex color painting (紫黑半透明)
def set_colors_rgba(ob, rgb, alpha):
    me = ob.data
    attr = me.color_attributes.get("Col")
    if attr is None: attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    rgba = np.ones((len(rgb), 4), dtype=np.float32); rgba[:, :3] = np.clip(rgb, 0.0, 1.25); rgba[:, 3] = np.clip(alpha, 0.0, 1.0)
    attr.data.foreach_set("color", rgba.ravel()); me.color_attributes.active_color = attr
    try: me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
    except Exception: pass


def ellip_mask(pts, center, radii):
    d = (pts - np.array(center, np.float32)) / np.array(radii, np.float32)
    return (d * d).sum(axis=1) < 1.0


FACE_CENTER = {"wind": (0.0, -0.175, 1.545), "tide": (0.0, -0.275, 1.185), "cinder": (0.0, -0.235, 1.33)}
FACE_RADII = {"wind": (0.150, 0.105, 0.185), "tide": (0.165, 0.115, 0.200), "cinder": (0.145, 0.105, 0.175)}


def paint_shade(ob, variant):
    me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
    wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; nl = A["nl"]
    rel = wco - loc                                  # 相对本变体自身地面中心 (mesh local)
    xr, yr, zr = rel[:, 0], rel[:, 1], rel[:, 2]
    sd = SEED + sum(ord(ch) for ch in ob.name)
    fh = facet_rng(A["npoly"], sd % 5000 + 911)[A["lf"]]
    n1 = vnoise(wco, 1.7, sd); n2 = vnoise(wco, 4.2, sd + 1); n3 = vnoise(wco, 0.9, sd + 2)
    rxy = np.sqrt(xr * xr + yr * yr)
    # 颜色: 紫黑 #120A1E -> #2A1B3A 渐变, 高处/受光略亮 (#3A2752)
    t = np.clip(0.50 + 0.22 * n1 + 0.14 * n2 + 0.12 * n3 + 0.12 * fh + 0.20 * S(zr, 0.25, 1.75) + 0.08 * np.clip(nrm[:, 2], -1, 1), 0.0, 1.0)
    rgb = mixc(COL["shade_deep"], COL["shade_mid"], np.clip(t * 1.55, 0, 1))
    hi = np.clip((t - 0.52) / 0.48, 0, 1)
    rgb = rgb * (1 - 0.85 * hi[:, None]) + COL["shade_hi"][None, :] * (0.85 * hi[:, None])
    if variant == "tide":
        wt = np.clip((rxy - 0.30) / 0.18, 0, 1) * 0.45 * np.clip(0.5 + 0.5 * n2, 0, 1)
        rgb = rgb * (1 - wt[:, None]) + COL["shade_teal"][None, :] * wt[:, None]
    elif variant == "cinder":
        wt = np.clip((zr - 1.30) / 0.50, 0, 1) * np.clip(0.5 + 0.5 * n1, 0, 1) * 0.45
        rgb = rgb * (1 - wt[:, None]) + COL["shade_ash"][None, :] * wt[:, None]
    # 无面孔暗腔: 更深更实 (#0B0714, alpha 0.66)
    fc = FACE_CENTER[variant]; fr = FACE_RADII[variant]
    fmask = ellip_mask(rel, fc, fr) & (yr < -0.10)
    rgb[fmask] = COL["shade_void"][None, :] * (0.85 + 0.15 * np.clip(0.5 + 0.5 * n2[fmask], 0, 1))[:, None]
    # 透明度: 主体 ~0.50, 边缘/尾尖更透 (0.16..0.60)
    edge = (np.clip((rxy - 0.24) / 0.28, 0, 1) * 0.55 + np.clip((yr - 0.16) / 0.34, 0, 1) * 0.45
            + np.clip((0.55 - zr) / 0.40, 0, 1) * 0.30)
    edge = np.clip(edge + 0.18 * np.clip(0.5 + 0.5 * n3, 0, 1), 0, 1)
    alpha = np.clip(0.58 + 0.06 * n1 + 0.05 * fh - 0.34 * edge, 0.16, 0.64)
    alpha[fmask] = 0.68
    set_colors_rgba(ob, np.clip(rgb, 0, 1.15), alpha)


# ----------------------------------------------------------------------------- preview rig & renders
def setup_preview_rig(scn):
    col = bpy.data.collections.new(CFG["rig_name"]); scn.collection.children.link(col)
    lp.add_suns(col, "studio")
    bd = bpy.data.lights.new("PreviewBackFill", 'SUN'); bd.energy = 2.6; bd.color = (0.78, 0.74, 0.96); bd.angle = math.radians(20.0)
    bo = bpy.data.objects.new("PreviewBackFill", bd); col.objects.link(bo)
    bo.rotation_euler = Euler((math.radians(-58.0), 0.0, math.radians(-14.0)), 'XYZ')
    lp.studio_world(scn)
    cam_d = bpy.data.cameras.new("PreviewCam_" + ENEMY_ID); cam_d.lens = 55; cam_d.clip_end = 1000
    cam = bpy.data.objects.new("PreviewCam_" + ENEMY_ID, cam_d); col.objects.link(cam); scn.camera = cam
    lp.configure_eevee(scn)
    pl = CFG["place"]
    ground = lp.make_ground(scn, col, (pl[0], pl[1], pl[2]), ENEMY_ID)
    cam["preview_ground"] = ground.name
    return cam, col


def render_one(cam, fp, loc, tgt, lens, res, rot=None):
    scn = bpy.context.scene
    cam.data.lens = lens; cam.location = loc
    cam.rotation_euler = Euler([math.radians(a) for a in rot], 'XYZ') if rot is not None else (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    scn.render.resolution_x, scn.render.resolution_y = res; scn.render.filepath = fp
    bpy.ops.render.render(write_still=True); print("  rendered:", fp, os.path.exists(fp)); return fp


# ----------------------------------------------------------------------------- report
def report(objs, anchors, col_objs, files, ok_basic):
    c = CFG; col = bpy.data.collections[C_BODY]; pl = c["place"]; zg = pl[2]
    print("\n=== 对象列表 (集合 Enemy_Shade, 三个可互换变体主体, 仅 M_Corrupt 半透明) ===")
    total_tris = 0; rows = []; mats_used = set()
    for ob in col.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-20s tris=%4d  世界包围盒 z:[%6.2f,%6.2f]  高=%.3f  mats=%s  Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, mx.z - mn.z, ",".join(obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 变体横排偏移: %s (导出 glb 时各自归零到原点)" % (pl[0], pl[1], pl[2], BODY_OFFSETS))
    print("主体三角面合计: %d (预算 %d-%d, 余量 %d) | 材质 %d: %s | 网格主体 %d | 基础检查: %s" %
          (total_tris, c["budget_min"], c["budget_max"], c["budget_max"] - total_tris, len(mats_used), sorted(mats_used), len(rows), "PASS" if ok_basic else "FAIL"))
    print("\n=== 锚点 (集合 Enemy_Shade_Anchors, Empty/Plain Axes) ===")
    for ob in bpy.data.collections[C_ANC].objects:
        print("  %-24s loc=(%.2f, %.2f, %.2f)  (相对地面中心: %.3f, %.3f, %.3f)  role=%s" %
              (ob.name, *ob.location, ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2], ob.get("anchor_role", "")))
    print("\n=== 碰撞代理 (集合 Enemy_Shade_Collision, 线框, 不渲染) ===")
    for ob in bpy.data.collections[C_COL].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("  %-12s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z))
    col_mn, col_mx = bbox_world(col_objs["COL_Shade"])
    body_problems = []
    for ob in col.objects:
        mn, mx = bbox_world(ob); h = mx.z - mn.z; zb = mn.z - zg
        colr = [0.0] * 4
        me = ob.data; attr = me.color_attributes.get("Col")
        co = np.empty(len(me.loops) * 4, np.float32); attr.data.foreach_get("color", co); co = co.reshape(-1, 4)
        am = float(co[:, 3].mean()); amin = float(co[:, 3].min()); amax = float(co[:, 3].max())
        print("  %-20s 高=%.3f (目标 1.50~2.00)  底缘 z=%+.3f  顶点 alpha: 均值 %.2f [%.2f..%.2f]" % (ob.name, h, zb, am, amin, amax))
        if not (1.50 <= h <= 2.00): body_problems.append("%s 高 %.2f" % (ob.name, h))
        if not (0.02 <= zb <= 0.25): body_problems.append("%s 底缘 %.2f" % (ob.name, zb))
        if not (0.38 <= am <= 0.60): body_problems.append("%s alpha均值 %.2f" % (ob.name, am))
    print("\n=== 规格对照 ===")
    for label, tgt, val, tol in [
        ("主体三角面合计", 1150, total_tris, 0.40),
        ("碰撞高", 1.80, col_mx.z - col_mn.z, 0.03),
        ("碰撞直径 X", 0.90, col_mx.x - col_mn.x, 0.05),
        ("碰撞直径 Y", 0.90, col_mx.y - col_mn.y, 0.05),
    ]:
        dev = val - tgt; pct = dev / abs(tgt) * 100.0
        print("  %-18s 规格 %7.3f  实测 %8.3f  偏差 %+6.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= tol * 100 + 1e-6 else "CHECK"))
    if body_problems: print("  CHECK:", body_problems)
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))


def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    scn = get_scene(); print("active scene:", scn.name)
    clean(); cols = get_collections(scn); mats = get_materials()
    # 统一把所有槽位指向 M_Corrupt (只允许 1 个材质, 避免额外材质)
    mats = {SLOT_CORRUPT: bpy.data.materials["M_Corrupt"], SLOT_IRON: bpy.data.materials["M_Corrupt"]}
    enable_corrupt_alpha()
    col = cols[C_BODY]; objs = {}
    for name, builder in (("Shade_Body", build_wind_body), ("Shade_Body_Tide", build_tide_body), ("Shade_Body_Cinder", build_cinder_body)):
        g = builder()
        ob = make_object(name, g, col, mats=None)
        ob.data.materials.append(mats[SLOT_CORRUPT])
        ob.data.polygons.foreach_set("material_index", np.zeros(len(ob.data.polygons), np.int32))
        dx, dy = BODY_OFFSETS[name]
        ob.location = (c["place"][0] + dx, c["place"][1] + dy, c["place"][2])
        objs[name] = ob
    bpy.context.view_layer.update()
    for name in BODY_ORDER:
        paint_shade(objs[name], BODY_VARIANTS[name])
    anchors = build_anchors(cols, mats); col_objs = build_collision(cols)
    # 基础检查: 三角面/材质/顶点色 alpha
    ok_basic = True
    for name in BODY_ORDER:
        ob = objs[name]
        if len(ob.data.materials) != 1 or ob.data.materials[0].name != "M_Corrupt": ok_basic = False
        if ob.data.color_attributes.get("Col") is None: ok_basic = False
    cam, rig_col = setup_preview_rig(scn); pl = c["place"]
    def rel(p): return (p[0] + pl[0], p[1] + pl[1], p[2] + pl[2])
    prev_hr = {cl.name: cl.hide_render for cl in bpy.data.collections}
    prev_hv = {cl.name: cl.hide_viewport for cl in bpy.data.collections}
    prev_loc = {o.name: o.location.copy() for o in objs.values()}
    for cl in bpy.data.collections:
        if cl.name not in (C_BODY, rig_col.name):
            cl.hide_render = True; cl.hide_viewport = True
        elif cl.name == rig_col.name:
            cl.hide_render = False; cl.hide_viewport = False
    col_objs["COL_Shade"].hide_render = True
    print("[diag] M_Corrupt node summary:", [(n.type, [i.name for i in n.inputs if i.is_linked]) for n in bpy.data.materials["M_Corrupt"].node_tree.nodes if n.type in ('BSDF_PRINCIPLED', 'VERTEX_COLOR')])
    print("[diag] surface_render_method:", getattr(bpy.data.materials["M_Corrupt"], "surface_render_method", "n/a"))
    files = []
    # 变体各自居中渲染 (临时把目标变体移到 pl, 其余隐藏)
    variant_views = {}
    for name in BODY_ORDER:
        short = {"Shade_Body": "wind", "Shade_Body_Tide": "tide", "Shade_Body_Cinder": "cinder"}[name]
        variant_views[short] = {}
        for vname, loc, tgt, lens, res in [
            ("front", rel((0.0, -4.2, 1.15)), rel((0.0, 0.0, 0.98)), 54, (1024, 1024)),
            ("side", rel((-4.2, -0.15, 1.15)), rel((0.0, 0.0, 0.98)), 54, (1024, 1024)),
            ("three_quarter", rel((2.85, -3.05, 1.60)), rel((0.0, 0.0, 0.98)), 54, (1024, 1024)),
            ("back", rel((-2.45, 3.50, 1.55)), rel((0.0, 0.0, 0.98)), 54, (1024, 1024)),
        ]:
            variant_views[short][vname] = (loc, tgt, lens, res)
    for name in BODY_ORDER:
        short = {"Shade_Body": "wind", "Shade_Body_Tide": "tide", "Shade_Body_Cinder": "cinder"}[name]
        for o in objs.values(): o.hide_render = (o.name != name)
        objs[name].location = (pl[0], pl[1], pl[2])
        bpy.context.view_layer.update()
        for vname in ("front", "side", "three_quarter", "back"):
            loc, tgt, lens, res = variant_views[short][vname]
            files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_%s_%s.png" % (c["asset"], short, vname)), loc, tgt, lens, res))
        if short == "wind":
            files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_wind_detail_face.png" % c["asset"]), rel((0.75, -1.65, 1.55)), rel((0.0, -0.10, 1.45)), 84, (1024, 1024)))
        if short == "tide":
            files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_tide_detail_weeds.png" % c["asset"]), rel((0.95, -1.75, 1.45)), rel((0.0, -0.12, 1.25)), 80, (1024, 1024)))
        if short == "cinder":
            files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_cinder_detail_face.png" % c["asset"]), rel((0.75, -1.75, 1.50)), rel((0.0, -0.10, 1.38)), 84, (1024, 1024)))
        objs[name].location = prev_loc[name]
    # 三变体合影 (主工程排布: 左风 中水 右火)
    for o in objs.values(): o.hide_render = False
    bpy.context.view_layer.update()
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_lineup_three_variants.png" % c["asset"]), rel((0.4, -6.2, 1.75)), rel((0.0, 0.0, 0.98)), 46, (1280, 720)))
    fv = c["far_view"]
    lp.flat_world(scn, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 1.10)), rel((0.0, 0.0, 0.98)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(scn)
    for cl in bpy.data.collections:
        cl.hide_render = prev_hr.get(cl.name, False); cl.hide_viewport = prev_hv.get(cl.name, False)
    files.append(lp.placed_terrain_shot(scn, cam, c["asset"], rel((4.9, -6.6, 3.0)), rel((0.0, 0.0, 1.0)), 43,
                                        os.path.join(PREVIEW_DIR, "%s_r1_placed_on_terrain.png" % c["asset"])))
    for cl in bpy.data.collections:
        if cl.name in prev_hr: cl.hide_render = prev_hr[cl.name]
        if cl.name in prev_hv: cl.hide_viewport = prev_hv[cl.name]
    rig = bpy.data.collections.get(c["rig_name"])
    if rig: rig.hide_render = True; rig.hide_viewport = True
    col_objs["COL_Shade"].hide_render = True; col_objs["COL_Shade"].display_type = 'WIRE'
    try: lp.scene_ready(scn)
    except Exception as e: print("scene_ready:", e)
    cc = bpy.data.collections.get(C_BODY)
    if cc: cc.hide_render = False; cc.hide_viewport = False
    bpy.context.view_layer.update()
    report(objs, anchors, col_objs, files, ok_basic)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

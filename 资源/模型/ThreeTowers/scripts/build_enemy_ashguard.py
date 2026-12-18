# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A（静态网格）· 灰烬守卫 AshGuard（建筑 Boss · 火 · 烽火塔塔顶守护者）
# 依据: 敌人与Boss建模需求.md §4.3 / 敌人建模交接说明.md / OPENGL_AI接入规范.md §0-§3
# 造型: 灯灵异化成的灰烬守卫 —— 焦黑身躯 (M_Corrupt 炭黑/灰烬) + 暗红余烬裂隙 (M_Accent 余烬红 #D9742B -> #FFB45C);
#       半悬浮: 无腿, 躯干下接翻转灰烟尾; 胸口感官灯芯余烬核心 (ANCHOR_weak); 与塔顶 4 座灯座关联 (怕黑);
#       覆盖层 OVERLAY_AshShield = 黑暗庇护层 (黑烟暗幕, 点亮四灯后隐藏); 解放后缩成一盏暖黄的灯
# 静态: AshGuard_Body (M_Corrupt + M_Accent)
# 可动: PART_Ember_01..04 (余烬火星点, M_Accent, 各自原点=火星中心; 可漂浮/自转)
# 覆盖层: OVERLAY_AshShield (M_Corrupt 黑烟暗幕, 独立对象, 破盾后隐藏)
# 碰撞: COL_AshGuard (八边棱柱 r=0.80 内切圆 → 1.60x1.60 x h2.40, 无材质不渲染)
# 锚点: ANCHOR_weak_AshGuard (核心/余烬灯芯, 导出 glb 时改名规范名 ANCHOR_weak, 避让 Knight 同名), ANCHOR_fx_smoke (挥黑雾出手点)
# 原点=地面中心, 正面朝 -Y, 缩放 1; 悬浮不触地 (底缘 z≈0.10)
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

SEED = 20261225
SLOT_CHAR, SLOT_EMBER = 0, 1
SLOT_IRON, SLOT_CORRUPT = SLOT_CHAR, SLOT_EMBER

ENEMY_ID = "AshGuard"
C_BODY = "Enemy_AshGuard"; C_OV = "Enemy_AshGuard_Overlay_Corrupt"
C_COL = "Enemy_AshGuard_Collision"; C_ANC = "Enemy_AshGuard_Anchors"

CFG = dict(
    enemy_id=ENEMY_ID, asset=ENEMY_ID, tag="灰烬守卫 (火 · 烽火塔守护者)", round=1, seed=SEED,
    place=(-14.4, -16.0, 10.0),                     # 主工程 Scene 内预览摆放 (麦溪村台地, 泥沼怪左侧)
    collections=[C_BODY, C_OV, C_COL, C_ANC],
    rig_name="PreviewRig_" + ENEMY_ID,
    budget_min=3000, budget_max=5000, overlay_budget=900,
    materials=dict(roughness=0.9, metallic=0.0),
    anchors_size=0.5,
    far_view=dict(distance=14.0, width=512, height=512, lens=62, sky="#BFD3EA"),
    theme="#D9742B",                               # 火 · 余烬红
)

# 余烬火星点 (PART_Ember_01..04): 相对地面中心的位置与大小 (w, h)
EMBER_DEFS = [
    ("PART_Ember_01", (-0.66, -0.52, 1.60), 0.060, 0.105),
    ("PART_Ember_02", (0.68, -0.44, 1.52), 0.055, 0.095),
    ("PART_Ember_03", (-0.20, -0.32, 2.06), 0.050, 0.085),
    ("PART_Ember_04", (0.28, 0.14, 0.86), 0.058, 0.100),
]

# 核心 (余烬灯芯) 与出手点
CORE_POS = (0.0, -0.400, 1.420)
SMOKE_POS = (-0.80, -0.84, 1.16)

# 主工程锚点名 (ANCHOR_weak 与 Knight 重名 → 主工程用 ANCHOR_weak_AshGuard; 导出 glb 临时改回规范名)
ANCHOR_WEAK_BLEND = "ANCHOR_weak_AshGuard"
ANCHOR_FX_SMOKE = "ANCHOR_fx_smoke"
CANON_MAP = {ANCHOR_WEAK_BLEND: "ANCHOR_weak"}
ANCHOR_DEFS = [
    (ANCHOR_WEAK_BLEND, CORE_POS),                 # 核心 (胸中余烬灯芯)
    (ANCHOR_FX_SMOKE, SMOKE_POS),                  # 挥黑雾出手点 (右爪前方)
]
ANCHOR_ROLES = {"ANCHOR_weak": "核心 (胸中余烬灯芯, weak point)", "ANCHOR_fx_smoke": "挥黑雾出手点 (smoke swipe fx)"}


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
    charcoal_void="#0A0910", charcoal_dark="#141216", charcoal="#232026", charcoal_light="#3A363E", ash_grey="#6A6670", ash_light="#8E8A92",
    ember_deep="#5A2410", ember_dark="#8E3C16", ember="#D9742B", ember_light="#FFB45C", ember_hi="#FFD98A",
    smoke_void="#08070C", smoke_dark="#16141C", smoke_mid="#262332", smoke_edge="#3E3A50",
    corrupt_dark="#241733", corrupt="#46305F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB",
    steel_shadow="#343840",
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


# ----------------------------------------------------------------------------- build
def add_octa(g, center, size, slot):
    cx, cy, cz = center; w, d, h = size
    verts = [(cx + w, cy, cz), (cx - w, cy, cz), (cx, cy + d, cz), (cx, cy - d, cz), (cx, cy, cz + h), (cx, cy, cz - h)]
    faces = [(0, 2, 4), (2, 1, 4), (1, 3, 4), (3, 0, 4), (2, 0, 5), (1, 2, 5), (3, 1, 5), (0, 3, 5)]
    g.add(verts, faces, slot)


def _ell_ring_pt(rx, ry, deg, f=1.0, cx=0.0, cy=0.0, z=0.0):
    a = math.radians(deg)
    return (cx + rx * f * math.sin(a), cy - ry * f * math.cos(a), z)


def _build_arm(g, S, E, W, H, claw_tilt=1.0):
    S, E, W, H = Vector(S), Vector(E), Vector(W), Vector(H)
    # 肩球
    g.add_ellipsoid(tuple(S), (0.150, 0.150, 0.150), segs=8, rings=3, slot=SLOT_CHAR)
    # 上臂 / 前臂 炭管
    mid1 = S.lerp(E, 0.5) + Vector((0.0, -0.02, 0.0))
    g.add_tube([tuple(S), tuple(mid1), tuple(E)], [0.105, 0.092, 0.080], sides=6, slot=SLOT_CHAR, twist=0.25)
    g.add_ellipsoid(tuple(E), (0.086, 0.086, 0.086), segs=8, rings=2, slot=SLOT_CHAR)
    mid2 = E.lerp(W, 0.5) + Vector((0.0, -0.02, 0.0))
    g.add_tube([tuple(E), tuple(mid2), tuple(W)], [0.082, 0.072, 0.064], sides=6, slot=SLOT_CHAR, twist=0.25)
    # 腕 (炭球)
    g.add_ellipsoid(tuple(W), (0.078, 0.072, 0.078), segs=8, rings=2, slot=SLOT_CHAR)
    # 掌 (楔形炭块)
    g.add_box(tuple(H), (0.17, 0.20, 0.10), rot=Rot(rx=14.0), slot=SLOT_CHAR)
    g.add_box(tuple(H + Vector((0.0, -0.02, 0.05))), (0.13, 0.12, 0.06), rot=Rot(rx=18.0), slot=SLOT_CHAR)
    # 3 爪 (弯钩炭管) + 爪尖余烬
    for k in (-1, 0, 1):
        bx = H.x + k * 0.056 * 1.0
        p0 = (bx, H.y - 0.075, H.z + 0.012)
        p1 = (bx + k * 0.018, H.y - 0.075 - 0.115 * claw_tilt, H.z - 0.030)
        p2 = (bx + k * 0.040, H.y - 0.075 - 0.200 * claw_tilt, H.z - 0.115)
        g.add_tube([p0, p1, p2], [0.040, 0.028, 0.007], sides=5, slot=SLOT_CHAR, twist=0.3)
        add_octa(g, p2, (0.024, 0.024, 0.034), SLOT_EMBER)
    # 臂部余烬裂隙 (M_Accent)
    c0 = S.lerp(E, 0.12) + Vector((0.0, -0.085, 0.0)); c1 = S.lerp(E, 0.55) + Vector((0.0, -0.078, 0.0))
    c2 = E.lerp(W, 0.25) + Vector((0.0, -0.066, 0.0)); c3 = E.lerp(W, 0.80) + Vector((0.0, -0.060, 0.0))
    g.add_tube([tuple(c0), tuple(c1), tuple(c2), tuple(c3)], [0.012, 0.020, 0.016, 0.007], sides=4, slot=SLOT_EMBER, twist=0.3)
    g.add_tube([tuple(E + Vector((0.05, -0.04, 0.05))), tuple(E + Vector((0.085, -0.05, -0.02))), tuple(E + Vector((0.07, -0.04, -0.09)))],
               [0.010, 0.016, 0.007], sides=4, slot=SLOT_EMBER, twist=0.3)


def build_body(col, mats):
    g = Geo()
    # ---- 躯干 (焦黑灯形炭躯: 上窄中宽下收; 8 环 12 边)
    torso = [(0.98, 0.24, 0.21, 0.0), (1.08, 0.42, 0.35, 0.0), (1.22, 0.50, 0.40, 0.0), (1.40, 0.50, 0.40, 0.0),
             (1.56, 0.44, 0.35, 0.0), (1.70, 0.34, 0.28, 0.0), (1.80, 0.22, 0.19, 0.0), (1.86, 0.17, 0.15, 0.0)]
    g.add_loft_ell(torso, segs=12, slot=SLOT_CHAR)
    # 躯干炭肋 6 条
    for deg in (-135, -75, -25, 25, 75, 135):
        pts = [_ell_ring_pt(0.50, 0.40, deg, 0.64, z=1.02), _ell_ring_pt(0.50, 0.40, deg, 1.00, z=1.24),
               _ell_ring_pt(0.50, 0.40, deg, 0.98, z=1.48), _ell_ring_pt(0.50, 0.40, deg, 0.62, z=1.72)]
        g.add_tube(pts, [0.045, 0.062, 0.056, 0.040], sides=4, slot=SLOT_CHAR, twist=0.2)
    # 躯干附加炭甲片 6 块 (肋间) + 腰带煤块 10 块
    for deg in (-160, -105, -50, 50, 105, 160):
        px, py, _ = _ell_ring_pt(0.50, 0.40, deg, 1.04, z=1.30)
        g.add_box((px, py, 1.30), (0.19, 0.055, 0.27), rot=Rot(rz=deg), slot=SLOT_CHAR)
    for k in range(10):
        a = math.radians(k * 36 + 18)
        g.add_ellipsoid((0.30 * math.cos(a), 0.26 * math.sin(a), 0.99), (0.085, 0.075, 0.065), segs=8, rings=2, slot=SLOT_CHAR)
    # 胸口灯窗: 炭黑凹腔 + 8 炭砾框 + 4 灯栅条 + 余烬灯芯宝石
    g.add_ellipsoid((0.0, -0.335, 1.42), (0.185, 0.075, 0.215), segs=10, rings=4, slot=SLOT_CHAR)
    for k in range(8):
        a = 2 * math.pi * k / 8 + 0.39
        g.add_ellipsoid((0.205 * math.cos(a), -0.365, 1.42 + 0.238 * math.sin(a)), (0.046, 0.042, 0.050), segs=6, rings=2, slot=SLOT_CHAR)
    for bx in (-0.115, -0.040, 0.040, 0.115):
        g.add_box((bx, -0.405, 1.42), (0.028, 0.030, 0.34), slot=SLOT_CHAR)
    add_octa(g, CORE_POS, (0.092, 0.068, 0.135), SLOT_EMBER)
    add_octa(g, (CORE_POS[0], CORE_POS[1] - 0.045, CORE_POS[2]), (0.052, 0.040, 0.082), SLOT_EMBER)
    # 核心余烬裂隙 5 条 (M_Accent)
    cracks = [
        ([(0.02, -0.40, 1.44), (0.10, -0.38, 1.56), (0.20, -0.30, 1.66), (0.26, -0.20, 1.72)], [0.014, 0.020, 0.016, 0.008]),
        ([(-0.03, -0.40, 1.40), (-0.14, -0.37, 1.28), (-0.26, -0.28, 1.16), (-0.32, -0.18, 1.06)], [0.014, 0.020, 0.016, 0.008]),
        ([(0.04, -0.40, 1.38), (0.16, -0.36, 1.26), (0.28, -0.26, 1.14), (0.34, -0.16, 1.04)], [0.014, 0.020, 0.016, 0.008]),
        ([(-0.18, -0.33, 1.12), (-0.06, -0.385, 1.06), (0.08, -0.385, 1.10), (0.20, -0.34, 1.02)], [0.010, 0.016, 0.014, 0.007]),
        ([(0.30, -0.10, 1.50), (0.40, -0.02, 1.44), (0.44, 0.08, 1.34), (0.40, 0.16, 1.24)], [0.010, 0.016, 0.012, 0.006]),
    ]
    for (pts, rr) in cracks:
        g.add_tube(pts, rr, sides=4, slot=SLOT_EMBER, twist=0.3)
    # ---- 头 (炭盔/灯罩头 6 环 10 边) + 眼口余烬缝 + 颊裂 + 顶炭冠
    head = [(1.86, 0.135, 0.130, 0.0), (1.92, 0.225, 0.205, -0.01), (2.00, 0.240, 0.215, -0.01),
            (2.08, 0.195, 0.180, 0.0), (2.14, 0.105, 0.100, 0.0), (2.17, 0.030, 0.030, 0.0)]
    g.add_loft_ell(head, segs=10, slot=SLOT_CHAR)
    g.add_box((0.092, -0.196, 2.02), (0.086, 0.030, 0.030), rot=Rot(rz=-18.0), slot=SLOT_EMBER)
    g.add_box((-0.092, -0.196, 2.02), (0.086, 0.030, 0.030), rot=Rot(rz=18.0), slot=SLOT_EMBER)
    g.add_box((0.0, -0.196, 1.945), (0.028, 0.026, 0.088), rot=Rot(rx=6.0), slot=SLOT_EMBER)
    g.add_tube([(0.112, -0.19, 2.045), (0.17, -0.15, 2.085), (0.215, -0.10, 2.065)], [0.010, 0.016, 0.006], sides=4, slot=SLOT_EMBER, twist=0.3)
    g.add_tube([(-0.112, -0.19, 2.045), (-0.17, -0.15, 2.085), (-0.215, -0.10, 2.065)], [0.010, 0.016, 0.006], sides=4, slot=SLOT_EMBER, twist=0.3)
    g.add_tube([(0.06, -0.19, 1.96), (0.12, -0.17, 1.90), (0.17, -0.12, 1.86)], [0.010, 0.015, 0.006], sides=4, slot=SLOT_EMBER, twist=0.3)
    crown = [((0.0, 0.00, 2.14), (0.0, 0.03, 2.32), 0.052),
             ((-0.12, 0.00, 2.10), (-0.17, 0.03, 2.25), 0.044), ((0.12, 0.00, 2.10), (0.17, 0.03, 2.25), 0.044),
             ((-0.20, 0.02, 2.03), (-0.30, 0.08, 2.14), 0.038), ((0.20, 0.02, 2.03), (0.30, 0.08, 2.14), 0.038),
             ((-0.06, 0.12, 2.09), (-0.10, 0.20, 2.20), 0.034), ((0.06, 0.12, 2.09), (0.10, 0.20, 2.20), 0.034),
             ((0.0, -0.10, 2.09), (0.0, -0.16, 2.19), 0.034)]
    for (b_, t_, r_) in crown:
        g.add_spike(b_, t_, r_, sides=4, slot=SLOT_CHAR)
    # ---- 肩甲 (2 层炭板 + 3 炭刺 + 2 钉 + 余烬肩裂) ×2
    for s in (-1, 1):
        g.add_box((s * 0.55, 0.00, 1.66), (0.36, 0.46, 0.22), rot=Rot(ry=s * 18.0, rz=s * -6.0), slot=SLOT_CHAR)
        g.add_box((s * 0.66, 0.00, 1.56), (0.30, 0.40, 0.12), rot=Rot(ry=s * 34.0), slot=SLOT_CHAR)
        g.add_box((s * 0.60, 0.02, 1.74), (0.22, 0.30, 0.10), rot=Rot(ry=s * 24.0), slot=SLOT_CHAR)
        g.add_spike((s * 0.50, 0.02, 1.76), (s * 0.56, 0.05, 1.98), 0.055, sides=4, slot=SLOT_CHAR)
        g.add_spike((s * 0.62, -0.02, 1.70), (s * 0.78, 0.00, 1.88), 0.048, sides=4, slot=SLOT_CHAR)
        g.add_spike((s * 0.66, 0.06, 1.60), (s * 0.84, 0.10, 1.70), 0.040, sides=4, slot=SLOT_CHAR)
        for (py, pz) in ((-0.12, 1.72), (0.12, 1.74), (-0.10, 1.60), (0.10, 1.60)):
            g.add_ellipsoid((s * 0.72, py, pz), (0.030, 0.028, 0.030), segs=6, rings=2, slot=SLOT_CHAR)
        g.add_tube([(s * 0.44, -0.14, 1.76), (s * 0.56, -0.11, 1.70), (s * 0.68, -0.10, 1.62), (s * 0.78, -0.06, 1.56)],
                   [0.012, 0.020, 0.016, 0.007], sides=4, slot=SLOT_EMBER, twist=0.3)
    # ---- 双臂 (右臂前探作挥雾起手, 左臂略垂)
    _build_arm(g, (-0.56, 0.00, 1.62), (-0.76, -0.08, 1.40), (-0.80, -0.30, 1.22), (-0.80, -0.40, 1.12), claw_tilt=1.05)
    _build_arm(g, (0.56, 0.00, 1.62), (0.76, -0.02, 1.38), (0.80, -0.14, 1.10), (0.80, -0.22, 1.00), claw_tilt=0.92)
    # ---- 腰部炭裙片 5 块 + 翻卷灰烟尾 8 条 (无腿悬浮)
    for deg in (-110, -55, 0, 55, 110):
        a = math.radians(deg)
        g.add_box((0.26 * math.sin(a), -0.23 * math.cos(a), 0.94), (0.16, 0.06, 0.26), rot=Rot(rz=deg, rx=-10.0), slot=SLOT_CHAR)
    tails = [
        ([(0.06, 0.10, 1.02), (0.12, 0.20, 0.80), (0.20, 0.32, 0.56), (0.26, 0.44, 0.36), (0.30, 0.56, 0.24)], [0.16, 0.14, 0.11, 0.07, 0.012]),
        ([(-0.10, 0.08, 1.02), (-0.22, 0.16, 0.78), (-0.32, 0.28, 0.52), (-0.36, 0.40, 0.30), (-0.32, 0.52, 0.16)], [0.16, 0.14, 0.10, 0.065, 0.012]),
        ([(0.0, 0.20, 0.98), (0.02, 0.34, 0.76), (-0.02, 0.46, 0.52), (0.02, 0.56, 0.30), (0.08, 0.64, 0.14)], [0.17, 0.15, 0.11, 0.07, 0.012]),
        ([(-0.04, -0.16, 0.98), (-0.10, -0.24, 0.80), (-0.06, -0.34, 0.58), (0.0, -0.40, 0.36), (0.06, -0.42, 0.20)], [0.15, 0.13, 0.095, 0.06, 0.012]),
        ([(-0.04, -0.16, 0.98), (-0.10, -0.24, 0.80), (-0.06, -0.34, 0.58), (0.0, -0.40, 0.36), (0.06, -0.42, 0.20)], [0.15, 0.13, 0.095, 0.06, 0.012]),
        ([(0.16, -0.10, 0.98), (0.26, -0.14, 0.80), (0.34, -0.10, 0.58), (0.42, -0.02, 0.38), (0.48, 0.06, 0.24)], [0.14, 0.12, 0.09, 0.055, 0.012]),
        ([(-0.18, -0.08, 0.98), (-0.30, -0.10, 0.80), (-0.40, -0.04, 0.60), (-0.46, 0.06, 0.42), (-0.48, 0.16, 0.28)], [0.13, 0.11, 0.082, 0.05, 0.012]),
        ([(0.24, 0.12, 0.94), (0.36, 0.20, 0.76), (0.42, 0.32, 0.54), (0.40, 0.44, 0.34), (0.34, 0.54, 0.22)], [0.12, 0.10, 0.075, 0.045, 0.010]),
    ]
    for (pts, rr) in [tails[0], tails[1], tails[2], tails[3], tails[5], tails[6], tails[7],
                      ([(-0.22, 0.14, 0.92), (-0.36, 0.24, 0.72), (-0.44, 0.36, 0.50), (-0.42, 0.46, 0.30)], [0.11, 0.09, 0.06, 0.010])]:
        g.add_tube(pts, rr if len(rr) == len(pts) else rr[:len(pts)], sides=6, slot=SLOT_CHAR, twist=0.25)
    # ---- 背后残破炭披条 6 条
    strips = [
        ([(-0.18, 0.24, 1.72), (-0.24, 0.38, 1.50), (-0.22, 0.50, 1.26), (-0.16, 0.58, 1.02)], [0.085, 0.100, 0.070, 0.012]),
        ([(0.18, 0.24, 1.72), (0.24, 0.38, 1.50), (0.22, 0.50, 1.26), (0.16, 0.58, 1.02)], [0.085, 0.100, 0.070, 0.012]),
        ([(-0.08, 0.26, 1.78), (-0.10, 0.42, 1.54), (-0.06, 0.54, 1.30), (0.0, 0.62, 1.10)], [0.075, 0.090, 0.062, 0.010]),
        ([(0.08, 0.26, 1.78), (0.10, 0.42, 1.54), (0.06, 0.54, 1.30), (0.0, 0.62, 1.10)], [0.075, 0.090, 0.062, 0.010]),
        ([(-0.28, 0.20, 1.62), (-0.38, 0.30, 1.40), (-0.42, 0.40, 1.18), (-0.38, 0.48, 0.98)], [0.070, 0.082, 0.056, 0.010]),
        ([(0.28, 0.20, 1.62), (0.38, 0.30, 1.40), (0.42, 0.40, 1.18), (0.38, 0.48, 0.98)], [0.070, 0.082, 0.056, 0.010]),
    ]
    for (pts, rr) in strips:
        g.add_tube(pts, rr, sides=4, slot=SLOT_CHAR, twist=0.25)
    return {"AshGuard_Body": make_object("AshGuard_Body", g, col, mats=mats)}


def build_embers(col, mats):
    objs = {}
    for name, pos, w, h in EMBER_DEFS:
        g = Geo()
        add_octa(g, pos, (w, w * 0.85, h), SLOT_EMBER)
        add_octa(g, (pos[0], pos[1] - 0.01, pos[2]), (w * 0.55, w * 0.45, h * 0.66), SLOT_EMBER)
        objs[name] = make_object(name, g, col, origin=pos, mats=mats)
    return objs


def build_shield(col, mats):
    """OVERLAY_AshShield: 黑暗庇护层 (翻卷黑烟暗幕, 独立对象, 破盾后隐藏); 留出脸部与胸口灯窗"""
    g = Geo()
    lobes = [
        ((0.0, 0.22, 2.04), (0.36, 0.38, 0.28), 0.0, 0.0),            # 兜帽黑烟 (额后上方, 不遮眼)
        ((0.0, 0.38, 1.48), (0.56, 0.42, 0.62), 0.0, 0.0),            # 背幕
        ((-0.58, 0.12, 1.38), (0.38, 0.42, 0.50), 0.0, 14.0),         # 左胁暗幕
        ((0.58, 0.12, 1.36), (0.38, 0.42, 0.48), 0.0, -14.0),         # 右胁暗幕
        ((0.02, -0.28, 0.86), (0.48, 0.34, 0.28), 0.0, 0.0),          # 腰前低垂烟幕
        ((-0.70, -0.06, 0.84), (0.30, 0.32, 0.28), 0.0, 10.0),        # 左低烟团
        ((0.72, -0.04, 0.82), (0.30, 0.32, 0.28), 0.0, -10.0),        # 右低烟团
    ]
    for (c_, r_, rx_, rz_) in lobes:
        g.add_ellipsoid(c_, r_, rot=Rot(rx=rx_, rz=rz_), segs=10, rings=4, slot=SLOT_CHAR)
    # 暗幕垂须 5 条
    for pts in ([(-0.62, 0.26, 1.02), (-0.68, 0.36, 0.86), (-0.64, 0.44, 0.68), (-0.58, 0.50, 0.52)],
                [(0.62, 0.24, 1.02), (0.68, 0.34, 0.86), (0.64, 0.42, 0.68), (0.58, 0.48, 0.52)],
                [(0.0, 0.64, 1.06), (0.02, 0.76, 0.90), (-0.02, 0.84, 0.72), (0.02, 0.90, 0.56)],
                [(-0.16, 0.10, 2.28), (-0.22, 0.22, 2.18), (-0.26, 0.34, 2.06)],
                [(0.16, 0.10, 2.28), (0.22, 0.22, 2.18), (0.26, 0.34, 2.06)]):
        g.add_tube(pts, [0.085, 0.075, 0.055, 0.014] if len(pts) == 4 else [0.070, 0.055, 0.012], sides=5, slot=SLOT_CHAR, twist=0.3)
    # 绕身烟带 2 道
    g.add_tube([(-0.66, 0.26, 1.70), (-0.40, 0.52, 1.62), (0.0, 0.66, 1.66), (0.44, 0.50, 1.62), (0.70, 0.24, 1.58)],
               [0.060, 0.085, 0.090, 0.080, 0.040], sides=6, slot=SLOT_CHAR, twist=0.25)
    g.add_tube([(-0.64, -0.16, 1.06), (-0.40, 0.16, 1.04), (0.0, 0.34, 1.06), (0.42, 0.14, 1.04), (0.66, -0.16, 1.00)],
               [0.050, 0.075, 0.080, 0.070, 0.035], sides=6, slot=SLOT_CHAR, twist=0.25)
    return {"OVERLAY_AshShield": make_object("OVERLAY_AshShield", g, col, mats=mats)}


def build_anchors(cols, mats):
    c = CFG; col = cols[C_ANC]; pl = c["place"]; objs = {}
    for name, loc_l in ANCHOR_DEFS:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors_size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        ob["anchor_role"] = ANCHOR_ROLES.get(CANON_MAP.get(name, name), "")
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
    g = Geo(); R, H, segs = 0.80 / math.cos(math.pi / 8.0), 2.40, 8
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
    objs["COL_AshGuard"] = finish(make_object("COL_AshGuard", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs


def build(cols, mats):
    col = cols[C_BODY]; objs = {}
    objs.update(build_body(col, mats))
    objs.update(build_embers(col, mats))
    return objs


# ----------------------------------------------------------------------------- vertex color painting (灰烬守卫: 焦黑炭躯/余烬裂隙/黑烟暗幕)
def charcoal_paint(wco, nrm, fh, sd, zr):
    n1 = vnoise(wco, 2.4, sd); n2 = vnoise(wco, (5.0, 5.0, 4.0), sd + 1)
    s_ = np.clip(0.82 + 0.16 * n1 + 0.10 * n2 + 0.08 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1), 0.30, 1.30)
    rgb = mixc(COL["charcoal_dark"], COL["charcoal"], (s_ - 0.42) / 0.55)
    hi = np.clip((s_ - 0.94) / 0.24, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["charcoal_light"][None, :] * hi
    ashm = np.clip((0.5 + 0.5 * vnoise(wco, (3.2, 3.2, 3.0), sd + 5)) - 0.58, 0, 1) * 2.2
    ashm = ashm * np.clip(0.50 + 0.60 * np.clip(nrm[:, 2] + 0.2, 0, 1) + 0.10 * fh, 0, 1)
    ashm = np.clip(ashm * 0.62, 0, 0.70)
    ac = mixc(COL["ash_grey"], COL["ash_light"], np.clip(0.5 + 0.5 * n2, 0, 1))
    rgb = rgb * (1 - ashm[:, None]) + ac * ashm[:, None]
    return rgb


def ember_paint(wco, fh, sd, zr=None, lo=0.0, hi=1.0, light=0.0):
    n1 = vnoise(wco, 4.0, sd); n2 = vnoise(wco, 1.5, sd + 1)
    s_ = np.clip(0.82 + 0.16 * n1 + 0.10 * n2 + 0.06 * fh + light, 0.35, 1.30)
    rgb = mixc(COL["ember_dark"], COL["ember"], (s_ - 0.45) / 0.50)
    if zr is not None:
        t = S(zr, lo, hi)
        br = mixc(COL["ember"], COL["ember_light"], np.clip(0.35 + 0.45 * (0.5 + 0.5 * n1), 0, 1))
        rgb = rgb * (1 - t[:, None]) + br * t[:, None]
    hi_ = np.clip((s_ - 1.0) / 0.18, 0, 1)[:, None]
    rgb = rgb * (1 - hi_) + COL["ember_light"][None, :] * hi_
    return rgb


def smoke_paint(wco, nrm, fh, sd, zr):
    n1 = vnoise(wco, 2.0, sd); n2 = vnoise(wco, (4.2, 4.2, 3.5), sd + 1)
    s_ = np.clip(0.80 + 0.18 * n1 + 0.12 * n2 + 0.10 * fh + 0.16 * np.clip(nrm[:, 2], -1, 1), 0.28, 1.30)
    rgb = mixc(COL["smoke_dark"], COL["smoke_mid"], (s_ - 0.42) / 0.55)
    hi = np.clip((s_ - 0.96) / 0.22, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["smoke_edge"][None, :] * hi
    ed = np.clip((0.5 + 0.5 * vnoise(wco, (3.5, 3.5, 3.0), sd + 4)) - 0.60, 0, 1) * 2.2
    ed = np.clip(ed * np.clip(0.50 + 0.50 * np.clip(nrm[:, 2], -1, 1), 0, 1) * 0.45, 0, 0.50)
    rgb = rgb * (1 - ed[:, None]) + COL["smoke_edge"][None, :] * (0.85 * ed[:, None])
    return rgb


def ellip_mask(pts, center, radii):
    d = (pts - np.array(center, np.float32)) / np.array(radii, np.float32)
    return (d * d).sum(axis=1) < 1.0


def paint_all(objs):
    c = CFG; pl = c["place"]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; nl = A["nl"]; npoly = A["npoly"]
        mnames = [m.name if m else "" for m in me.materials]
        pm = np.array(mnames)[A["mat"]][A["lf"]] if mnames else np.array([""] * nl)
        sd = SEED + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[A["lf"]]
        rel = wco - loc
        xr, yr, zr = rel[:, 0], rel[:, 1], rel[:, 2]
        is_char = (pm == "M_Corrupt"); is_emb = (pm == "M_Accent")
        if name == "AshGuard_Body":
            rgb = charcoal_paint(wco, nrm, fh, sd, zr)
            if is_emb.any():
                er = ember_paint(wco[is_emb], fh[is_emb], sd + 2, zr[is_emb], 0.95, 2.15)
                rgb[is_emb] = er
                core = ellip_mask(rel, CORE_POS, (0.135, 0.115, 0.185)) & is_emb
                if core.any():
                    nc = np.clip(0.5 + 0.5 * vnoise(wco[core], 4.0, sd + 3), 0, 1)
                    rgb[core] = mixc(COL["ember_light"], COL["ember_hi"], nc) * 1.05
            set_colors(ob, np.clip(rgb, 0, 1.3))
        elif name.startswith("PART_Ember"):
            r_ = np.sqrt(xr * xr + yr * yr + zr * zr)
            t = np.clip(1.0 - r_ / 0.135, 0, 1) + 0.08 * fh
            n1 = vnoise(wco, 5.0, sd)
            rgb = mixc(COL["ember"], COL["ember_light"], np.clip(t * 1.7 + 0.15 * n1, 0, 1))
            hi = np.clip((t - 0.35) / 0.35, 0, 1)[:, None]
            rgb = rgb * (1 - hi) + COL["ember_hi"][None, :] * hi
            set_colors(ob, np.clip(rgb, 0, 1.35))
        else:
            set_colors(ob, np.full((nl, 3), 0.5, dtype=np.float32))
    return True


def paint_overlay(ov_objs):
    for name, ob in ov_objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; npoly = A["npoly"]
        sd = SEED + 41 + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[A["lf"]]
        zr = (wco - loc)[:, 2]
        rgb = smoke_paint(wco, nrm, fh, sd, zr)
        set_colors(ob, np.clip(rgb, 0, 1.25))
    return True


# ----------------------------------------------------------------------------- checks
EXPECT_BODY = ["AshGuard_Body", "PART_Ember_01", "PART_Ember_02", "PART_Ember_03", "PART_Ember_04"]
EXPECT_OV = ["OVERLAY_AshShield"]


def static_test(objs, ov_objs):
    print("=== 静态检查: 对象/材质/Col/UV/变换 ==="); ok = True
    if sorted(objs.keys()) != sorted(EXPECT_BODY): print("  body names mismatch:", sorted(objs.keys())); ok = False
    if sorted(ov_objs.keys()) != sorted(EXPECT_OV): print("  overlay names mismatch:", sorted(ov_objs.keys())); ok = False
    for name, ob in list(objs.items()) + list(ov_objs.items()):
        me = ob.data; mats = [m.name for m in me.materials if m]; tr = sum(len(p.vertices) - 2 for p in me.polygons)
        ng = sum(1 for p in me.polygons if len(p.vertices) > 4)
        col_ok = me.color_attributes.get("Col") is not None; uv_ok = len(me.uv_layers) > 0
        sc = ob.scale; rt = ob.rotation_euler
        tf_ok = max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)) < 1e-6 and max(abs(rt.x), abs(rt.y), abs(rt.z)) < 1e-6
        if name == "AshGuard_Body": exp_m = {"M_Corrupt", "M_Accent"}
        elif name.startswith("PART_Ember"): exp_m = {"M_Accent"}
        else: exp_m = {"M_Corrupt"}
        good = col_ok and uv_ok and tf_ok and ng == 0 and set(mats) == exp_m
        print("  %-20s tris=%4d ngons=%d mats=%-28s Col=%s UV=%s xform=%s -> %s" % (name, tr, ng, ",".join(mats), "Y" if col_ok else "N", "Y" if uv_ok else "N", "OK" if tf_ok else "BAD", "PASS" if good else "FAIL"))
        if not good: ok = False
    print("  静态检查:", "PASS" if ok else "FAIL"); return ok


def part_test(objs):
    print("=== PART 余烬火星点原位自转测试 ==="); ok = True
    for name, pos, w, h in EMBER_DEFS:
        ob = objs[name]; b0 = bbox_world(ob); r0 = ob.rotation_euler.copy()
        ob.rotation_euler = Euler((0.0, 0.0, math.radians(45.0)), 'XYZ'); bpy.context.view_layer.update()
        b1 = bbox_world(ob); delta = max(abs(b1[0][i] - b0[0][i]) for i in range(3)) + max(abs(b1[1][i] - b0[1][i]) for i in range(3))
        ob.rotation_euler = r0; bpy.context.view_layer.update()
        print("  %-14s 绕 Z 旋转 45° 后包围盒变化 %.3fm -> %s" % (name, delta, "PASS" if delta > 0.015 else "FAIL"))
        if delta <= 0.015: ok = False
    print("  PART 测试:", "PASS" if ok else "FAIL"); return ok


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
    ground = lp.make_ground(scn, col, CFG["place"], ENEMY_ID)
    cam["preview_ground"] = ground.name
    return cam, col


def render_one(cam, fp, loc, tgt, lens, res, rot=None):
    scn = bpy.context.scene
    cam.data.lens = lens; cam.location = loc
    cam.rotation_euler = Euler([math.radians(a) for a in rot], 'XYZ') if rot is not None else (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    scn.render.resolution_x, scn.render.resolution_y = res; scn.render.filepath = fp
    bpy.ops.render.render(write_still=True); print("  rendered:", fp, os.path.exists(fp)); return fp


# ----------------------------------------------------------------------------- report
def report(objs, ov_objs, anchors, col_objs, files, ok_static, ok_part):
    c = CFG; col = bpy.data.collections[C_BODY]; ovcol = bpy.data.collections[C_OV]; pl = c["place"]
    print("\n=== 对象列表 (集合 Enemy_AshGuard, 阶段 A 静态网格) ===")
    total_tris = 0; part_tris = 0; rows = []; mats_used = set()
    for ob in col.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        if ob.name.startswith("PART_"): part_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-20s tris=%4d  z:[%6.2f,%6.2f]  X:[%6.2f,%6.2f]  mats=%-24s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, mn.x, mx.x, ",".join(obm), "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    ov_tris = 0
    print("\n=== 黑暗庇护层覆盖层 (集合 Enemy_AshGuard_Overlay_Corrupt, 独立对象, 仅 M_Corrupt) ===")
    for ob in ovcol.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); ov_tris += tr
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-20s tris=%4d  z:[%6.2f,%6.2f]  X:[%6.2f,%6.2f]  mats=%s" % (ob.name, tr, mn.z, mx.z, mn.x, mx.x, ",".join(obm)))
    all_rows = rows + [(o.name, bbox_world(o)[0], bbox_world(o)[1], 0) for o in ovcol.objects]
    allmn = Vector((min(r[1].x for r in all_rows), min(r[1].y for r in all_rows), min(r[1].z for r in all_rows)))
    allmx = Vector((max(r[2].x for r in all_rows), max(r[2].y for r in all_rows), max(r[2].z for r in all_rows)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 整体包围盒(含盾) X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("主体+PART 三角面: %d (静态 %d + PART %d, 预算 %d-%d, 余量 %d) + 覆盖层 %d / %d | 网格对象 %d | 静态检查: %s | PART 测试: %s" %
          (total_tris, total_tris - part_tris, part_tris, c["budget_min"], c["budget_max"], c["budget_max"] - total_tris, ov_tris, c["overlay_budget"],
           len(rows), "PASS" if ok_static else "FAIL", "PASS" if ok_part else "FAIL"))
    print("本资产材质 %d 个: %s | 对象: 主体/PART %d + 覆盖层 %d + 锚点 %d + 碰撞 %d" %
          (len(mats_used), sorted(mats_used), len(rows), len(ov_objs), len(anchors), len(col_objs)))
    print("\n=== 锚点 (集合 Enemy_AshGuard_Anchors, Empty/Plain Axes, size %.1f) ===" % c["anchors_size"])
    for ob in bpy.data.collections[C_ANC].objects:
        print("  %-22s loc=(%.2f, %.2f, %.2f)  (相对地面中心: %.3f, %.3f, %.3f)  role=%s" %
              (ob.name, *ob.location, ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2], ob.get("anchor_role", "")))
    print("\n=== 碰撞代理 (集合 Enemy_AshGuard_Collision, 线框, 不渲染) ===")
    for ob in bpy.data.collections[C_COL].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("  %-14s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z))
    print("\n=== 规格对照 ===")
    def bbb(n):
        mn, mx = bbox_world(objs[n]); return mx - mn, mn, mx
    zb = pl[2]
    szb = bbb("AshGuard_Body")
    col_mn, col_mx = bbox_world(col_objs["COL_AshGuard"])
    overall_h = allmx.z - zb; overall_w = allmx.x - allmn.x
    body_zmin = min(r[1].z for r in rows) - zb
    spec = [
        ("整体高度 (炭冠/烟幕顶)", 2.30, overall_h, 0.05),
        ("主体宽 X (含双臂爪)", 1.80, szb[0].x, 0.08),
        ("含烟幕宽 X", 1.95, overall_w, 0.10),
        ("碰撞高", 2.40, col_mx.z - col_mn.z, 0.03),
        ("碰撞直径 X", 1.60, col_mx.x - col_mn.x, 0.05),
    ]
    for label, tgt, val, tol in spec:
        dev = val - tgt; pct = dev / abs(tgt) * 100.0
        print("  %-24s 规格 %7.3f  实测 %8.3f  偏差 %+6.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= tol * 100 + 1e-6 else "CHECK"))
    print("  %-24s 悬浮底缘 z=%+.3f m (灰烟尾, 目标 0.05~0.25)" % ("悬浮底缘", body_zmin))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))


def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    scn = get_scene(); print("active scene:", scn.name)
    clean(); cols = get_collections(scn)
    mats = {SLOT_CHAR: bpy.data.materials.get("M_Corrupt") or make_material("M_Corrupt"),
            SLOT_EMBER: bpy.data.materials.get("M_Accent") or make_material("M_Accent")}
    print("materials:", {k: v.name for k, v in mats.items()})
    objs = build(cols, mats)
    bpy.context.view_layer.update(); paint_all(objs)
    ov_objs = build_shield(cols[C_OV], mats); paint_overlay(ov_objs)
    anchors = build_anchors(cols, mats); col_objs = build_collision(cols)
    bpy.context.view_layer.update()
    ok_static = static_test(objs, ov_objs); ok_part = part_test(objs)
    cam, rig_col = setup_preview_rig(scn); pl = c["place"]
    def rel(p): return (p[0] + pl[0], p[1] + pl[1], p[2] + pl[2])
    prev_hr = {cl.name: cl.hide_render for cl in bpy.data.collections}
    for cl in bpy.data.collections:
        if cl.name not in (C_BODY, C_OV, rig_col.name): cl.hide_render = True
    for cl in bpy.data.collections:
        if cl.name == rig_col.name: cl.hide_render = False
    for o in col_objs.values(): o.hide_render = True
    col_ov = cols[C_OV]
    mc = bpy.data.materials.get("M_Corrupt"); orig_srm = getattr(mc, "surface_render_method", None)
    if orig_srm is not None:
        try: mc.surface_render_method = 'DITHERED'
        except Exception as e: print('srm:', e)
    files = []
    std_views = [
        ("front", rel((0.0, -6.0, 1.42)), rel((0.0, 0.0, 1.16)), 50, (1024, 1024)),
        ("side", rel((-6.0, -0.12, 1.42)), rel((0.0, 0.0, 1.16)), 50, (1024, 1024)),
        ("three_quarter", rel((3.95, -4.4, 2.25)), rel((0.0, 0.0, 1.12)), 50, (1024, 1024)),
        ("back", rel((-3.25, 4.8, 2.15)), rel((0.0, 0.0, 1.12)), 50, (1024, 1024)),
    ]
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    for vname, loc, tgt, lens, res in [
        ("detail_core", rel((1.0, -2.2, 1.72)), rel((0.0, -0.36, 1.42)), 70, (1024, 1024)),
        ("detail_head", rel((0.95, -2.1, 2.48)), rel((0.0, -0.08, 2.04)), 72, (1024, 1024)),
        ("detail_hand", rel((-2.25, -2.75, 1.55)), rel((-0.80, -0.48, 1.20)), 66, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    fv = c["far_view"]
    lp.flat_world(scn, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 1.30)), rel((0.0, 0.0, 1.12)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(scn)
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_detail_shield.png" % c["asset"]), rel((-2.45, 3.05, 2.25)), rel((0.0, 0.28, 1.58)), 58, (1024, 1024)))
    for cl in bpy.data.collections:
        cl.hide_render = prev_hr.get(cl.name, False)
    files.append(lp.placed_terrain_shot(scn, cam, c["asset"], rel((6.2, -8.0, 4.0)), rel((0.0, 0.0, 1.28)), 43,
                                        os.path.join(PREVIEW_DIR, "%s_r1_placed_on_terrain.png" % c["asset"])))
    for cl in bpy.data.collections:
        if cl.name in prev_hr: cl.hide_render = prev_hr[cl.name]
    if mc is not None and orig_srm is not None:
        try: mc.surface_render_method = orig_srm
        except Exception as e: print('srm restore:', e)
    rig = bpy.data.collections.get(c["rig_name"])
    if rig: rig.hide_render = True; rig.hide_viewport = True
    for o in col_objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    try: lp.scene_ready(scn)
    except Exception as e: print("scene_ready:", e)
    for cn in (C_BODY, C_OV):
        cc = bpy.data.collections.get(cn)
        if cc: cc.hide_render = False; cc.hide_viewport = False
    bpy.context.view_layer.update()
    report(objs, ov_objs, anchors, col_objs, files, ok_static, ok_part)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

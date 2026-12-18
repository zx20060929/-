# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A（静态网格）· 泥沼怪 Sludge（建筑 Boss · 水 · 水车磨坊核心层守护者）
# 依据: 敌人与Boss建模需求.md §4.2 / 敌人建模交接说明.md / OPENGL_AI接入规范.md §0-§3
# 造型: 水灵异化成的翻涌泥沼怪 (高约 2.2m, 底部较宽泥团); 厚厚的淤泥壳包住 (OVERLAY_SludgeShell, 破盾后隐藏);
#       身上 3 个水蓝发光点 (Sludge_Core_Glow, 顶点水蓝 #3B7FC4, 材质 M_Seal 由引擎驱动发光) 为破盾点; 解放后缩成一团温和水光
# 静态: Sludge_Body (M_Corrupt 深棕黑淤泥), Sludge_Core_Glow (M_Seal 3 个发光点: 上左胸/上右肋/下腹前)
# 覆盖层: OVERLAY_SludgeShell (M_Corrupt 厚淤泥壳, 独立对象, 破盾后隐藏)
# 碰撞: COL_Sludge (八边棱柱 r=0.90 内切圆 → 1.80x1.80 x h2.20, 无材质不渲染)
# 锚点: ANCHOR_glow_01/02/03 (三个发光点中心), ANCHOR_fx_pool (脚下淤泥池中心)
# 原点=地面中心, 正面朝 -Y, 缩放 1; 无 PART 可动件; 阶段 B 动画待做 (淤泥甩击/跳跃砸击/二阶段/解放)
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

SEED = 20261224
SLOT_MUD, SLOT_SEAL = 0, 1

ENEMY_ID = "Sludge"
C_BODY = "Enemy_Sludge"; C_OV = "Enemy_Sludge_Overlay_Corrupt"
C_COL = "Enemy_Sludge_Collision"; C_ANC = "Enemy_Sludge_Anchors"

CFG = dict(
    enemy_id=ENEMY_ID, asset=ENEMY_ID, tag="泥沼怪 (水 · 淤泥守护者)", round=1, seed=SEED,
    place=(-11.0, -16.0, 10.0),                     # 主工程 Scene 内预览摆放 (麦溪村台地, 老磨盘左侧)
    collections=[C_BODY, C_OV, C_COL, C_ANC],
    rig_name="PreviewRig_" + ENEMY_ID,
    budget_min=3000, budget_max=5000, overlay_budget=900,
    materials=dict(roughness=0.9, metallic=0.0),
    anchors_size=0.5,
    far_view=dict(distance=14.0, width=512, height=512, lens=62, sky="#BFD3EA"),
    theme="#3B7FC4",                               # 水 · 水蓝发光点
)

# 三个发光点中心 (相对地面中心; 正面 -Y)
GLOW_POS = [(-0.38, -0.47, 1.64), (0.40, -0.45, 1.52), (0.03, -0.71, 0.92)]
GLOW_R = 0.160

ANCHOR_DEFS = [
    ("ANCHOR_glow_01", GLOW_POS[0]),               # 发光点 1 (上左胸)
    ("ANCHOR_glow_02", GLOW_POS[1]),               # 发光点 2 (上右肋)
    ("ANCHOR_glow_03", GLOW_POS[2]),               # 发光点 3 (下腹前)
    ("ANCHOR_fx_pool", (0.00, -0.10, 0.02)),       # 脚下淤泥池中心
]
ANCHOR_ROLES = {"ANCHOR_glow_01": "发光点 1 (glow spot, 上左胸)", "ANCHOR_glow_02": "发光点 2 (glow spot, 上右肋)",
                "ANCHOR_glow_03": "发光点 3 (glow spot, 下腹前)", "ANCHOR_fx_pool": "脚下淤泥池中心 (mud pool center)"}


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
    mud_deep="#150E09", mud_dark="#261A10", mud="#352518", mud_mid="#4C3621", mud_light="#6C4F2F", mud_wet="#876842",
    mud_slime="#1B2C28", mud_green="#3B4A2C",
    crust_dark="#2C2014", crust="#49351F", crust_light="#6B4F2E", crust_dry="#8A6B42", crust_crack="#120C07",
    glow_deep="#173E78", glow_mid="#3B7FC4", glow_light="#7FBBF5", glow_hi="#C8E6FF",
    wood_light="#C9A06A", wood="#9C7246", wood_dark="#6E4D2C", wood_shadow="#4A321D", wood_end="#D8BC8C", wood_red="#8A5A34", bark="#5C4A36",
    stone_light="#B9B5AA", stone="#928D82", stone_dark="#615D55", stone_shadow="#47443E", moss="#6F7C42", moss_dark="#4C5830",
    iron_light="#8E8A82", iron="#56524C", iron_dark="#33302C", rope="#C2A878", rope_dark="#8E7648",
    flour="#F1E8D2", flour_dark="#D2C5A4", grain="#D9B36C", grain_dark="#B58B4A",
    corrupt_dark="#241733", corrupt="#46305F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB",
    void_dark="#130F18", void_mid="#261D30", steel_shadow="#343840",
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


# ----------------------------------------------------------------------------- build: 静态主体 / 发光点 / 淤泥壳
def build_body(col, mats):
    g = Geo()
    # 底部宽泥团 3 块 (翻涌基底, 最低 z≈0.00)
    g.add_ellipsoid((-0.32, 0.10, 0.42), (0.60, 0.56, 0.42), rot=Rot(rz=12), segs=12, rings=4, slot=SLOT_MUD)
    g.add_ellipsoid((0.34, -0.06, 0.42), (0.58, 0.54, 0.40), rot=Rot(rz=-18), segs=12, rings=4, slot=SLOT_MUD)
    g.add_ellipsoid((0.0, 0.28, 0.44), (0.56, 0.50, 0.42), segs=12, rings=4, slot=SLOT_MUD)
    # 中段翻涌泥柱 (9 环 loft, 12 边)
    rings = [(0.30, 0.72, 0.64, 0.0), (0.55, 0.80, 0.70, 0.0), (0.80, 0.74, 0.66, 0.0), (1.02, 0.66, 0.60, 0.0),
             (1.22, 0.60, 0.54, 0.0), (1.40, 0.56, 0.50, -0.02), (1.56, 0.54, 0.47, -0.04), (1.74, 0.46, 0.41, -0.04), (1.90, 0.34, 0.32, -0.03)]
    g.add_loft_ell(rings, segs=12, slot=SLOT_MUD)
    # 头团 + 顶泥峰 + 2 条顶泥须
    g.add_ellipsoid((0.0, -0.10, 1.66), (0.42, 0.38, 0.42), segs=12, rings=4, slot=SLOT_MUD)
    g.add_ellipsoid((0.06, -0.02, 1.94), (0.26, 0.24, 0.22), rot=Rot(rx=10), segs=10, rings=3, slot=SLOT_MUD)
    g.add_tube([(0.16, 0.02, 2.06), (0.24, 0.08, 2.14), (0.34, 0.14, 2.10), (0.42, 0.20, 1.98)], [0.075, 0.060, 0.045, 0.012], sides=5, slot=SLOT_MUD, twist=0.3)
    g.add_tube([(-0.18, 0.04, 2.04), (-0.28, 0.12, 2.09), (-0.40, 0.18, 2.02), (-0.50, 0.24, 1.90)], [0.070, 0.056, 0.042, 0.012], sides=5, slot=SLOT_MUD, twist=0.3)
    # 肩/侧大泥瘤 + 翻涌凸包
    g.add_ellipsoid((-0.58, 0.06, 1.42), (0.34, 0.36, 0.38), rot=Rot(ry=14), segs=10, rings=3, slot=SLOT_MUD)
    g.add_ellipsoid((0.60, 0.04, 1.34), (0.34, 0.36, 0.36), rot=Rot(ry=-14), segs=10, rings=3, slot=SLOT_MUD)
    bumps = [(-0.52, -0.34, 0.92, 0.20), (0.50, -0.38, 0.80, 0.22), (-0.30, -0.50, 1.22, 0.16), (0.26, -0.44, 1.86, 0.17),
             (0.58, -0.10, 0.66, 0.20), (-0.60, 0.16, 0.74, 0.22), (0.10, 0.52, 1.10, 0.24), (-0.12, 0.44, 1.70, 0.20),
             (-0.46, 0.34, 1.20, 0.22), (0.42, 0.38, 1.50, 0.20), (0.18, -0.40, 0.50, 0.24), (-0.10, -0.44, 0.68, 0.20),
             (0.56, -0.24, 1.62, 0.18), (-0.64, -0.22, 1.10, 0.19), (0.30, 0.44, 0.60, 0.22), (-0.34, 0.40, 0.62, 0.20),
             (0.52, -0.42, 0.62, 0.19), (-0.54, -0.40, 0.74, 0.18)]
    for (bx, by, bz, br) in bumps:
        g.add_ellipsoid((bx, by, bz), (br, br * 0.92, br * 0.88), segs=8, rings=3, slot=SLOT_MUD)
    # 翻涌泥脊 8 条
    ridges = [
        ([(-0.66, -0.18, 0.36), (-0.54, -0.44, 0.58), (-0.28, -0.58, 0.72), (-0.06, -0.60, 0.60)], [0.10, 0.13, 0.11, 0.06]),
        ([(0.62, -0.22, 0.42), (0.56, -0.44, 0.70), (0.32, -0.58, 0.92), (0.10, -0.62, 0.84)], [0.10, 0.13, 0.11, 0.06]),
        ([(-0.50, 0.30, 0.50), (-0.30, 0.50, 0.72), (-0.04, 0.58, 0.86), (0.20, 0.54, 0.78)], [0.11, 0.14, 0.12, 0.06]),
        ([(0.56, 0.22, 0.56), (0.44, 0.42, 0.82), (0.22, 0.50, 1.02), (0.0, 0.52, 1.08)], [0.10, 0.13, 0.11, 0.06]),
        ([(-0.48, -0.36, 1.42), (-0.34, -0.46, 1.22), (-0.12, -0.52, 1.10), (0.06, -0.54, 1.00)], [0.09, 0.12, 0.10, 0.05]),
        ([(0.48, -0.30, 1.72), (0.34, -0.36, 1.82), (0.16, -0.40, 1.90), (0.0, -0.38, 1.94)], [0.08, 0.10, 0.08, 0.045]),
        ([(-0.34, -0.50, 0.98), (-0.22, -0.62, 0.86), (-0.10, -0.64, 0.74), (0.02, -0.62, 0.66)], [0.075, 0.10, 0.085, 0.045]),
        ([(0.44, -0.44, 1.30), (0.50, -0.40, 1.14), (0.52, -0.36, 0.98), (0.48, -0.40, 0.84)], [0.075, 0.095, 0.08, 0.045]),
    ]
    for (pts, rr) in ridges:
        g.add_tube(pts, rr, sides=6, slot=SLOT_MUD, twist=0.25)
    # 两侧垂落泥臂 (甩击/跳跃用, 无骨骼仅静态)
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.76, -0.16, 1.22), (0.30, 0.32, 0.34), segs=10, rings=3, slot=SLOT_MUD)
        g.add_tube([(s * 0.80, -0.24, 1.14), (s * 0.86, -0.32, 0.92), (s * 0.84, -0.36, 0.72), (s * 0.78, -0.34, 0.56)], [0.19, 0.21, 0.17, 0.065], sides=6, slot=SLOT_MUD, twist=0.25)
    # 垂滴 18 滴 (3 节递减管)
    drips = [
        ((-0.66, -0.30, 0.44), (-0.72, -0.34, 0.28), (-0.70, -0.32, 0.12)),
        ((0.66, -0.26, 0.46), (0.72, -0.30, 0.30), (0.68, -0.28, 0.14)),
        ((-0.20, 0.66, 0.48), (-0.24, 0.70, 0.32), (-0.20, 0.66, 0.16)),
        ((0.26, 0.62, 0.50), (0.30, 0.66, 0.34), (0.26, 0.62, 0.18)),
        ((-0.82, -0.10, 0.60), (-0.88, -0.12, 0.44), (-0.84, -0.10, 0.28)),
        ((0.84, -0.06, 0.60), (0.90, -0.08, 0.44), (0.86, -0.06, 0.28)),
        ((-0.48, -0.54, 1.02), (-0.50, -0.62, 0.86), (-0.46, -0.64, 0.70)),
        ((0.36, -0.58, 1.10), (0.40, -0.66, 0.94), (0.36, -0.68, 0.78)),
        ((-0.58, -0.42, 1.56), (-0.66, -0.46, 1.42), (-0.64, -0.46, 1.28)),
        ((0.56, -0.40, 1.50), (0.64, -0.44, 1.36), (0.62, -0.44, 1.22)),
        ((0.06, 0.40, 1.90), (0.10, 0.46, 1.80), (0.06, 0.44, 1.70)),
        ((-0.14, -0.42, 1.86), (-0.18, -0.50, 1.74), (-0.14, -0.50, 1.62)),
        ((-0.70, 0.04, 0.86), (-0.76, 0.06, 0.70), (-0.72, 0.06, 0.54)),
        ((0.72, 0.08, 0.82), (0.78, 0.10, 0.66), (0.74, 0.10, 0.50)),
        ((0.42, 0.44, 1.24), (0.46, 0.50, 1.08), (0.42, 0.48, 0.94)),
        ((-0.40, 0.46, 1.16), (-0.44, 0.52, 1.00), (-0.40, 0.50, 0.86)),
        ((0.24, -0.54, 1.82), (0.28, -0.62, 1.68), (0.24, -0.62, 1.56)),
        ((-0.14, -0.64, 0.56), (-0.16, -0.70, 0.42), (-0.12, -0.68, 0.30)),
        ((0.56, 0.34, 1.82), (0.60, 0.40, 1.68), (0.56, 0.38, 1.56)),
        ((-0.52, 0.36, 0.94), (-0.58, 0.42, 0.80), (-0.54, 0.40, 0.66)),
        ((0.74, 0.22, 1.10), (0.80, 0.26, 0.96), (0.76, 0.24, 0.82)),
        ((-0.80, 0.18, 0.96), (-0.86, 0.22, 0.82), (-0.82, 0.20, 0.68)),
        ((0.22, -0.58, 0.32), (0.26, -0.62, 0.20), (0.22, -0.60, 0.10)),
        ((-0.30, -0.56, 0.30), (-0.34, -0.60, 0.18), (-0.30, -0.58, 0.08)),
    ]
    for pts in drips:
        g.add_tube(pts, [0.085, 0.062, 0.014], sides=5, slot=SLOT_MUD, twist=0.3)
    # 泥浪裙边 10 块 (底部外翻泥片, 椭球小团)
    for k in range(10):
        a = 2 * math.pi * k / 10 + 0.15
        px, py = 0.92 * math.cos(a) * 0.92, 0.92 * math.sin(a) * 0.84 + 0.08
        g.add_ellipsoid((px, py, 0.20), (0.17, 0.15, 0.10), rot=Rot(rz=math.degrees(a)), segs=6, rings=2, slot=SLOT_MUD)
    # 3 个发光点周围的泥火山口沿 (6 小泥砾 ×3)
    for (gx, gy, gz) in GLOW_POS:
        for k in range(6):
            a = 2 * math.pi * k / 6 + 0.4
            px = gx + 0.185 * math.cos(a); pz = gz + 0.185 * math.sin(a); py = gy + 0.035 + 0.03 * math.sin(a * 2)
            g.add_ellipsoid((px, py, pz), (0.062, 0.055, 0.058), segs=6, rings=2, slot=SLOT_MUD)
    return {"Sludge_Body": make_object("Sludge_Body", g, col, mats=mats)}


def build_glow(col, mats):
    """Sludge_Core_Glow: 3 个水蓝发光点 (M_Seal, 发光由引擎驱动): 外珠 + 朝前亮芯"""
    g = Geo()
    for (gx, gy, gz) in GLOW_POS:
        g.add_ellipsoid((gx, gy + 0.02, gz), (GLOW_R, GLOW_R * 0.90, GLOW_R), segs=10, rings=4, slot=SLOT_SEAL)
        g.add_ellipsoid((gx, gy - GLOW_R * 0.66, gz), (0.088, 0.072, 0.088), segs=8, rings=3, slot=SLOT_SEAL)
    return {"Sludge_Core_Glow": make_object("Sludge_Core_Glow", g, col, mats=mats)}


def build_shell(col, mats):
    """OVERLAY_SludgeShell: 厚淤泥壳 (独立覆盖层, 破盾后隐藏); 留出 3 个发光点窗口"""
    g = Geo()
    plates = [
        ((0.0, 0.28, 1.48), (0.64, 0.52, 0.60), 0.0, 0.0),          # 背兜壳
        ((-0.62, 0.04, 1.04), (0.46, 0.58, 0.50), 0.0, 12.0),      # 左胁壳
        ((0.64, 0.02, 1.02), (0.46, 0.56, 0.48), 0.0, -12.0),      # 右胁壳
        ((-0.50, -0.44, 0.42), (0.54, 0.44, 0.40), 0.0, 8.0),      # 前左裙壳
        ((0.52, -0.40, 0.40), (0.52, 0.42, 0.38), 0.0, -8.0),      # 前右裙壳
        ((0.02, 0.06, 1.92), (0.46, 0.42, 0.28), 0.0, 0.0),        # 顶盖
    ]
    for (c_, r_, rx_, rz_) in plates:
        g.add_ellipsoid(c_, r_, rot=Rot(rx=rx_, rz=rz_), segs=10, rings=4, slot=SLOT_MUD)
    # 中前桥泥块 (发光点之间的干泥结块)
    g.add_ellipsoid((-0.02, -0.56, 1.16), (0.20, 0.16, 0.30), rot=Rot(rz=4), segs=8, rings=3, slot=SLOT_MUD)
    # 干泥团 3 块
    for (c_, r_) in (((-0.74, -0.28, 0.78), (0.24, 0.22, 0.26)), ((0.76, -0.24, 0.74), (0.24, 0.22, 0.24)), ((0.10, 0.62, 0.66), (0.28, 0.24, 0.26))):
        g.add_ellipsoid(c_, r_, segs=8, rings=3, slot=SLOT_MUD)
    # 壳缘垂滴 4 条
    for pts in ([(-0.72, -0.36, 0.34), (-0.78, -0.40, 0.20), (-0.74, -0.38, 0.08)],
                [(0.72, -0.34, 0.36), (0.78, -0.38, 0.22), (0.74, -0.36, 0.10)],
                [(-0.26, 0.70, 0.56), (-0.30, 0.76, 0.42), (-0.26, 0.72, 0.28)],
                [(0.34, 0.64, 0.58), (0.38, 0.70, 0.44), (0.34, 0.66, 0.30)]):
        g.add_tube(pts, [0.085, 0.062, 0.014], sides=5, slot=SLOT_MUD, twist=0.3)
    # 背后壳脊 1 条
    g.add_tube([(-0.50, 0.46, 1.34), (-0.30, 0.64, 1.46), (-0.04, 0.72, 1.52), (0.22, 0.68, 1.46), (0.44, 0.54, 1.34)],
               [0.09, 0.13, 0.12, 0.10, 0.06], sides=6, slot=SLOT_MUD, twist=0.25)
    return {"OVERLAY_SludgeShell": make_object("OVERLAY_SludgeShell", g, col, mats=mats)}


def build_anchors(cols, mats):
    c = CFG; col = cols[C_ANC]; pl = c["place"]; objs = {}
    for name, loc_l in ANCHOR_DEFS:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors_size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        ob["anchor_role"] = ANCHOR_ROLES.get(name, "")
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
    g = Geo(); R, H, segs = 0.90 / math.cos(math.pi / 8.0), 2.20, 8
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
    objs["COL_Sludge"] = finish(make_object("COL_Sludge", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs


def build(cols, mats):
    col = cols[C_BODY]; objs = {}
    objs.update(build_body(col, mats))
    objs.update(build_glow(col, mats))
    return objs


# ----------------------------------------------------------------------------- vertex color painting (泥沼怪: 湿泥/干壳/水蓝发光点)
def mud_paint(wco, nrm, fh, sd, zr):
    n1 = vnoise(wco, 2.0, sd); n2 = vnoise(wco, (4.5, 4.5, 3.0), sd + 1)
    s_ = np.clip(0.80 + 0.18 * n1 + 0.10 * n2 + 0.08 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1), 0.30, 1.30)
    rgb = mixc(COL["mud_dark"], COL["mud_mid"], (s_ - 0.38) / 0.52)
    hi = np.clip((s_ - 0.88) / 0.28, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["mud_light"][None, :] * hi
    # 湿亮面 (朝上/朝外凸处反光)
    wet0 = np.clip((0.5 + 0.5 * vnoise(wco, (3.0, 3.0, 3.0), sd + 5)) - 0.60, 0, 1) * 2.4
    wet = np.clip(wet0 * np.clip(0.45 + 0.55 * np.clip(-nrm[:, 2] + 0.5, 0, 1), 0, 1), 0, 0.7)
    rgb = rgb * (1 - 0.58 * wet[:, None]) + COL["mud_wet"][None, :] * (0.58 * wet[:, None])
    # 深缝暗青水苔
    alg0 = np.clip((0.5 + 0.5 * vnoise(wco, (2.2, 2.2, 2.2), sd + 7)) - 0.60, 0, 1) * 2.0
    alg = np.clip(alg0 * np.clip(1.25 - zr * 0.42, 0, 1) * 0.55, 0, 0.55)
    rgb = rgb * (1 - alg[:, None]) + COL["mud_slime"][None, :] * alg[:, None]
    return rgb


def crust_paint(wco, nrm, fh, sd, zr):
    n1 = vnoise(wco, 2.2, sd); n2 = vnoise(wco, (4.0, 4.0, 3.2), sd + 1)
    s_ = np.clip(0.82 + 0.17 * n1 + 0.10 * n2 + 0.08 * fh + 0.14 * np.clip(nrm[:, 2], -1, 1), 0.32, 1.30)
    rgb = mixc(COL["crust"], COL["crust_light"], (s_ - 0.45) / 0.55)
    hi = np.clip((s_ - 0.95) / 0.22, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["crust_dry"][None, :] * hi
    # 干裂纹 (噪声等高线)
    cr = np.abs(vnoise(wco, (3.4, 3.4, 2.6), sd + 21))
    crack = np.clip(1.0 - cr / 0.075, 0, 1) * (0.40 + 0.60 * (0.5 + 0.5 * vnoise(wco, 1.1, sd + 22)))
    crack = np.clip(crack * 1.4 * 0.8, 0, 1)
    rgb = rgb * (1 - crack[:, None]) + COL["crust_crack"][None, :] * crack[:, None]
    # 底部湿泥/水渍
    wetb = np.clip((0.65 - zr) / 0.45, 0, 1) * np.clip(0.5 + 0.5 * n2, 0, 1) * 0.75
    rgb = rgb * (1 - wetb[:, None]) + COL["mud_mid"][None, :] * wetb[:, None]
    return rgb


def paint_all(objs):
    c = CFG; pl = c["place"]
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; nl = A["nl"]; npoly = A["npoly"]
        sd = SEED + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[A["lf"]]
        rel = wco - loc
        xr, yr, zr = rel[:, 0], rel[:, 1], rel[:, 2]
        if name == "Sludge_Body":
            rgb = mud_paint(wco, nrm, fh, sd, zr)
            # 发光点周围: 湿泥口沿 + 水蓝反光
            refl = np.zeros(nl, dtype=np.float32)
            for (gx, gy, gz) in GLOW_POS:
                d = np.sqrt((xr - gx) ** 2 + (yr - gy) ** 2 + (zr - gz) ** 2)
                k = np.clip(1.0 - d / 0.32, 0, 1)
                refl = np.maximum(refl, k)
            refl = np.clip(refl * 1.35, 0, 0.75)
            dark = np.clip(refl * 1.5, 0, 1) * 0.40
            rgb = rgb * (1 - dark[:, None]) + COL["mud_deep"][None, :] * dark[:, None]
            rgb = rgb * (1 - 0.30 * refl[:, None]) + COL["glow_mid"][None, :] * (0.30 * refl[:, None])
            set_colors(ob, np.clip(rgb, 0, 1.25))
        elif name == "Sludge_Core_Glow":
            rgb = np.zeros((nl, 3), dtype=np.float32)
            n1 = vnoise(wco, 4.5, sd); n2 = vnoise(wco, 1.8, sd + 1)
            best_t = np.zeros(nl, dtype=np.float32)
            for (gx, gy, gz) in GLOW_POS:
                d = np.sqrt((xr - gx) ** 2 + (yr - (gy - 0.02)) ** 2 + (zr - gz) ** 2)
                t = np.clip(1.0 - d / (GLOW_R * 1.25), 0, 1)
                best_t = np.maximum(best_t, t)
            t = np.clip(best_t + 0.10 * n1 + 0.06 * n2 + 0.05 * fh, 0, 1)
            rgb = mixc(COL["glow_deep"], COL["glow_mid"], np.clip(t * 1.9, 0, 1))
            hi = np.clip((t - 0.48) / 0.30, 0, 1)[:, None]
            rgb = rgb * (1 - hi) + COL["glow_light"][None, :] * hi
            hi2 = np.clip((t - 0.78) / 0.16, 0, 1)[:, None]
            rgb = rgb * (1 - hi2) + COL["glow_hi"][None, :] * hi2
            set_colors(ob, np.clip(rgb, 0, 1.3))
        else:
            set_colors(ob, np.full((nl, 3), 0.8, dtype=np.float32))
    return True


def paint_overlay(ov_objs):
    for name, ob in ov_objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; npoly = A["npoly"]
        sd = SEED + 77 + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[A["lf"]]
        rel = wco - loc; zr = rel[:, 2]
        rgb = crust_paint(wco, nrm, fh, sd, zr)
        set_colors(ob, np.clip(rgb, 0, 1.25))
    return True


# ----------------------------------------------------------------------------- checks
EXPECT_BODY = ["Sludge_Body", "Sludge_Core_Glow"]
EXPECT_OV = ["OVERLAY_SludgeShell"]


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
        if name == "Sludge_Body": exp_m = ["M_Corrupt"]
        elif name == "Sludge_Core_Glow": exp_m = ["M_Seal"]
        else: exp_m = ["M_Corrupt"]
        good = col_ok and uv_ok and tf_ok and ng == 0 and mats == exp_m
        print("  %-22s tris=%4d ngons=%d mats=%-14s Col=%s UV=%s xform=%s -> %s" % (name, tr, ng, ",".join(mats), "Y" if col_ok else "N", "Y" if uv_ok else "N", "OK" if tf_ok else "BAD", "PASS" if good else "FAIL"))
        if not good: ok = False
    print("  静态检查:", "PASS" if ok else "FAIL"); return ok


def glow_spot_test(glow_ob):
    """验证 Sludge_Core_Glow 的 3 个发光点珠分别落在 3 个 ANCHOR_glow 处"""
    pl = CFG["place"]; me = glow_ob.data
    co = np.array([v.co[:] for v in me.vertices], np.float32) + np.array(glow_ob.location, np.float32) - np.array(pl, np.float32)
    ok = True; infos = []
    for k, (gp) in enumerate(GLOW_POS):
        d = np.linalg.norm(co - np.array(gp, np.float32), axis=1)
        n = int((d < 0.24).sum()); near = float(d.min())
        infos.append("glow_%02d 珠附近顶点 %d (最近 %.3fm)" % (k + 1, n, near))
        if n < 12: ok = False
    print("=== 发光点校验 ==="); print("  " + "; ".join(infos) + " -> " + ("PASS" if ok else "FAIL")); return ok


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
def report(objs, ov_objs, anchors, col_objs, files, ok_static, ok_glow):
    c = CFG; col = bpy.data.collections[C_BODY]; ovcol = bpy.data.collections[C_OV]; pl = c["place"]
    print("\n=== 对象列表 (集合 Enemy_Sludge, 阶段 A 静态网格) ===")
    total_tris = 0; rows = []; mats_used = set()
    for ob in col.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-22s tris=%4d  z:[%6.2f,%6.2f]  X:[%6.2f,%6.2f]  mats=%-16s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, mn.x, mx.x, ",".join(obm), "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    ov_tris = 0
    print("\n=== 厚淤泥壳覆盖层 (集合 Enemy_Sludge_Overlay_Corrupt, 独立对象, 仅 M_Corrupt) ===")
    for ob in ovcol.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); ov_tris += tr
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-22s tris=%4d  z:[%6.2f,%6.2f]  X:[%6.2f,%6.2f]  mats=%s" % (ob.name, tr, mn.z, mx.z, mn.x, mx.x, ",".join(obm)))
    all_rows = rows + [(o.name, bbox_world(o)[0], bbox_world(o)[1], 0) for o in ovcol.objects]
    allmn = Vector((min(r[1].x for r in all_rows), min(r[1].y for r in all_rows), min(r[1].z for r in all_rows)))
    allmx = Vector((max(r[2].x for r in all_rows), max(r[2].y for r in all_rows), max(r[2].z for r in all_rows)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 整体包围盒(含壳) X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("主体+发光点 三角面: %d (预算 %d-%d, 余量 %d) + 覆盖层 %d / %d | 网格对象 %d | 静态检查: %s | 发光点校验: %s" %
          (total_tris, c["budget_min"], c["budget_max"], c["budget_max"] - total_tris, ov_tris, c["overlay_budget"],
           len(rows), "PASS" if ok_static else "FAIL", "PASS" if ok_glow else "FAIL"))
    print("本资产材质 %d 个: %s | 对象: 主体 2 + 覆盖层 %d + 锚点 %d + 碰撞 %d" %
          (len(mats_used), sorted(mats_used), len(ov_objs), len(anchors), len(col_objs)))
    print("\n=== 锚点 (集合 Enemy_Sludge_Anchors, Empty/Plain Axes, size %.1f) ===" % c["anchors_size"])
    for ob in bpy.data.collections[C_ANC].objects:
        print("  %-20s loc=(%.2f, %.2f, %.2f)  (相对地面中心: %.3f, %.3f, %.3f)  role=%s" %
              (ob.name, *ob.location, ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2], ob.get("anchor_role", "")))
    print("\n=== 碰撞代理 (集合 Enemy_Sludge_Collision, 线框, 不渲染) ===")
    for ob in bpy.data.collections[C_COL].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("  %-14s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z))
    print("\n=== 规格对照 ===")
    def bbb(n):
        mn, mx = bbox_world(objs[n]); return mx - mn, mn, mx
    zb = pl[2]
    szb = bbb("Sludge_Body"); szg = bbb("Sludge_Core_Glow")
    col_mn, col_mx = bbox_world(col_objs["COL_Sludge"])
    overall_h = allmx.z - zb; overall_w = allmx.x - allmn.x
    spec = [
        ("整体高度 (含壳)", 2.20, overall_h, 0.05),
        ("整体宽 X (含壳/主体)", 2.15, overall_w, 0.10),
        ("发光点珠群宽 X", 1.06, szg[0].x, 0.15),
        ("碰撞高", 2.20, col_mx.z - col_mn.z, 0.03),
        ("碰撞直径 X", 1.80, col_mx.x - col_mn.x, 0.05),
    ]
    for label, tgt, val, tol in spec:
        dev = val - tgt; pct = dev / abs(tgt) * 100.0
        print("  %-24s 规格 %7.3f  实测 %8.3f  偏差 %+6.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= tol * 100 + 1e-6 else "CHECK"))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))


def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    scn = get_scene(); print("active scene:", scn.name)
    clean(); cols = get_collections(scn)
    mats = {SLOT_MUD: bpy.data.materials.get("M_Corrupt") or make_material("M_Corrupt"),
            SLOT_SEAL: bpy.data.materials.get("M_Seal") or make_material("M_Seal")}
    print("materials:", {k: v.name for k, v in mats.items()})
    objs = build(cols, mats)
    bpy.context.view_layer.update(); paint_all(objs)
    ov_objs = build_shell(cols[C_OV], mats); paint_overlay(ov_objs)
    anchors = build_anchors(cols, mats); col_objs = build_collision(cols)
    bpy.context.view_layer.update()
    ok_static = static_test(objs, ov_objs); ok_glow = glow_spot_test(objs["Sludge_Core_Glow"])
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
        ("front", rel((0.0, -6.1, 1.35)), rel((0.0, 0.0, 1.10)), 50, (1024, 1024)),
        ("side", rel((-6.1, -0.15, 1.35)), rel((0.0, 0.0, 1.10)), 50, (1024, 1024)),
        ("three_quarter", rel((4.0, -4.5, 2.15)), rel((0.0, 0.0, 1.06)), 50, (1024, 1024)),
        ("back", rel((-3.3, 4.9, 2.05)), rel((0.0, 0.0, 1.06)), 50, (1024, 1024)),
    ]
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    for vname, loc, tgt, lens, res in [
        ("detail_glow", rel((1.75, -2.55, 1.82)), rel((-0.10, -0.45, 1.42)), 62, (1024, 1024)),
        ("detail_base", rel((1.95, -2.75, 1.05)), rel((0.0, -0.40, 0.72)), 60, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    fv = c["far_view"]
    lp.flat_world(scn, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 1.25)), rel((0.0, 0.0, 1.08)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(scn)
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_detail_shell.png" % c["asset"]), rel((-2.45, 3.05, 1.95)), rel((0.0, 0.20, 1.20)), 60, (1024, 1024)))
    for cl in bpy.data.collections:
        cl.hide_render = prev_hr.get(cl.name, False)
    files.append(lp.placed_terrain_shot(scn, cam, c["asset"], rel((6.2, -8.0, 4.0)), rel((0.0, 0.0, 1.24)), 43,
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
    report(objs, ov_objs, anchors, col_objs, files, ok_static, ok_glow)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

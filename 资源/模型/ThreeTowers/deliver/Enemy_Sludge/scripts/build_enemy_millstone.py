# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A（静态网格）· 老磨盘 Millstone（建筑 Boss · 风 · 风车磨坊核心层守护者）
# 依据: 敌人与Boss建模需求.md §4.1 / 敌人建模交接说明.md / OPENGL_AI接入规范.md §0-§3
# 造型: 会磨面的木傀儡 (高约 2.6m, 宽约 2.0m, 厚重圆肩可让孩童攀坐); 腰间嵌一组石磨盘 (固定下磨盘 Millstone_Mill + 绕 Z 自转的上磨盘 PART_Mill);
#       头为木料斗 (斗口余粮); 身体缠三团黑紫根须 (OVERLAY_Roots_01/02/03, 污染护盾, 破盾后隐藏)
# 原点=地面中心, 正面朝 -Y, 缩放 1; 角色左臂 (+X) = PART_Arm_L, 右臂 (-X) = PART_Arm_R (拍地/冲撞, 原点=肩关节)
# 静态: Millstone_Body (M_Wood 木傀儡), Millstone_Mill (M_Stone 下磨盘+石槽+石托)
# 可动: PART_Mill (上磨盘, 绕 Z 转, 原点=盘心轴底), PART_Arm_L, PART_Arm_R (大木槌臂, 原点=肩关节)
# 覆盖层: OVERLAY_Roots_01/02/03 (M_Corrupt 黑紫根须团, 独立对象, 破盾后隐藏)
# 碰撞: COL_Millstone (八边棱柱 r=0.80 内切圆 → 1.60x1.60 x h2.60, 无材质不渲染)
# 锚点: ANCHOR_root_01/02/03 (三团根须中心), ANCHOR_fx_impact (拍地冲击波中心, 身前地面)
# 材质: M_Wood / M_Stone / M_Accent / M_Corrupt (均现有); 集合: Enemy_Millstone / _Overlay_Corrupt / _Collision / _Anchors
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

SEED = 20261223
SLOT_WOOD, SLOT_STONE, SLOT_ACCENT, SLOT_CORRUPT = 0, 1, 2, 3
SLOT_IRON = SLOT_ACCENT

ENEMY_ID = "Millstone"
C_BODY = "Enemy_Millstone"; C_OV = "Enemy_Millstone_Overlay_Corrupt"
C_COL = "Enemy_Millstone_Collision"; C_ANC = "Enemy_Millstone_Anchors"

CFG = dict(
    enemy_id=ENEMY_ID, asset=ENEMY_ID, tag="老磨盘 (风 · 木傀儡守护者)", round=1, seed=SEED,
    place=(-7.6, -16.0, 10.0),                      # 主工程 Scene 内预览摆放 (麦溪村台地, 蚀影左侧)
    collections=[C_BODY, C_OV, C_COL, C_ANC],
    rig_name="PreviewRig_" + ENEMY_ID,
    budget_min=4000, budget_max=6000, overlay_budget=900,
    materials=dict(roughness=0.9, metallic=0.0),
    anchors_size=0.5,
    far_view=dict(distance=16.0, width=512, height=512, lens=62, sky="#BFD3EA"),
    theme="#8A5A34",                               # 木褐 · 风之守护者
)

# 轴心 (相对地面中心)
PIVOT_MILL = Vector((0.0, 0.0, 1.04))               # 上磨盘绕 Z 自转 (盘心轴底)
PIVOT_ARM_L = Vector((0.82, 0.0, 1.92))             # 左肩 (+X)
PIVOT_ARM_R = Vector((-0.82, 0.0, 1.92))            # 右肩 (-X)

# 锚点 (相对地面中心)
ANCHOR_DEFS = [
    ("ANCHOR_root_01", (-0.52, -0.30, 1.90)),       # 左肩/左胸根须团中心
    ("ANCHOR_root_02", (0.54, -0.30, 1.86)),        # 右肩/右胸根须团中心
    ("ANCHOR_root_03", (0.00, -0.86, 1.22)),        # 腰前磨盘根须团中心
    ("ANCHOR_fx_impact", (0.00, -0.50, 0.10)),      # 拍地冲击波中心 (身前地面)
]

# 绳索采样点 (肩背护栏绳, 绘制为麻绳色)
ROPE_PTS = [(-0.62, -0.28, 2.345), (-0.63, -0.02, 2.325), (-0.62, 0.26, 2.345),
            (0.62, -0.28, 2.345), (0.63, -0.02, 2.325), (0.62, 0.26, 2.345),
            (-0.62, 0.26, 2.345), (0.0, 0.27, 2.325), (0.62, 0.26, 2.345)]

FACE_CENTER_WOOD = dict(sack=(0.0, 0.60, 1.62), sack_r=(0.34, 0.20, 0.42),
                        grain=(0.0, 0.0, 2.47), grain_r=(0.27, 0.24, 0.12),
                        spout=(0.42, -0.92, 0.92), spout_r=(0.26, 0.30, 0.16))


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
    wood_light="#C9A06A", wood="#9C7246", wood_dark="#6E4D2C", wood_shadow="#4A321D", wood_end="#D8BC8C",
    wood_red="#8A5A34", bark="#5C4A36",
    stone_light="#B9B5AA", stone="#928D82", stone_dark="#615D55", stone_shadow="#47443E", moss="#6F7C42", moss_dark="#4C5830",
    iron_light="#8E8A82", iron="#56524C", iron_dark="#33302C",
    rope="#C2A878", rope_dark="#8E7648",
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


# ----------------------------------------------------------------------------- build: 静态主体
def _ell_pt(rx, ry, deg):
    a = math.radians(deg)
    return rx * math.sin(a), -ry * math.cos(a)      # deg=0 -> 正前 (-Y)


def build_body(col, mats):
    g = Geo()
    # ---- 双腿 (粗木桩腿 + 宽木掌 + 铁箍/铁包 + 膝甲)
    for s in (-1, 1):
        x = 0.42 * s
        g.add_loft_ell([(0.44, 0.235, 0.245, 0.0), (0.56, 0.250, 0.260, 0.0), (0.74, 0.262, 0.268, 0.0), (0.90, 0.240, 0.250, 0.0), (0.98, 0.200, 0.210, 0.0)], segs=10, cx=x, cy=0.02, slot=SLOT_WOOD)
        g.add_loft_ell([(0.16, 0.200, 0.215, 0.0), (0.22, 0.230, 0.245, 0.0), (0.36, 0.245, 0.258, 0.0), (0.50, 0.228, 0.238, 0.0)], segs=10, cx=x, cy=0.01, slot=SLOT_WOOD)
        g.add_box((x, -0.06, 0.085), (0.46, 0.60, 0.17), slot=SLOT_WOOD)
        g.add_box((x, -0.36, 0.075), (0.42, 0.20, 0.11), rot=Rot(rx=8.0), slot=SLOT_WOOD)
        g.add_box((x, -0.455, 0.072), (0.44, 0.045, 0.13), slot=SLOT_ACCENT)
        # 小腿/膝/大腿铁箍
        g.add_loft_ell([(0.185, 0.236, 0.250, 0.01), (0.235, 0.236, 0.250, 0.01)], segs=10, cx=x, slot=SLOT_ACCENT)
        g.add_loft_ell([(0.475, 0.238, 0.248, 0.01), (0.525, 0.226, 0.236, 0.01)], segs=10, cx=x, slot=SLOT_ACCENT)
        g.add_loft_ell([(0.70, 0.266, 0.272, 0.02), (0.75, 0.266, 0.272, 0.02)], segs=10, cx=x, slot=SLOT_ACCENT)
        # 膝甲木块 + 2 铁钉
        g.add_box((x, -0.235, 0.50), (0.28, 0.13, 0.20), rot=Rot(rx=10.0), slot=SLOT_WOOD)
        for bx in (-0.07, 0.07):
            g.add_ellipsoid((x + bx, -0.305, 0.50), (0.030, 0.028, 0.030), segs=6, rings=2, slot=SLOT_ACCENT)
        for sy in (-1, 1):
            g.add_ellipsoid((x, 0.02 + sy * 0.272, 0.725), (0.030, 0.028, 0.030), segs=6, rings=2, slot=SLOT_ACCENT)
        # 小腿前护板 (2 条竖板 + 钉)
        for bx in (-0.085, 0.085):
            g.add_box((x + bx, -0.245, 0.35), (0.14, 0.05, 0.30), rot=Rot(rx=4.0), slot=SLOT_WOOD)
            g.add_ellipsoid((x + bx, -0.275, 0.44), (0.026, 0.024, 0.026), segs=6, rings=2, slot=SLOT_ACCENT)
    # ---- 骨盆横梁 + 斜撑
    g.add_box((0.0, 0.0, 0.94), (1.04, 0.60, 0.22), slot=SLOT_WOOD)
    for s in (-1, 1):
        g.add_box((s * 0.32, -0.28, 0.86), (0.14, 0.16, 0.42), rot=Rot(ry=s * 14.0), slot=SLOT_WOOD)
    # ---- 躯干 (宽木桶身, 坐在上磨盘之上)
    tors = [(1.28, 0.56, 0.44, 0.0), (1.40, 0.66, 0.50, 0.0), (1.58, 0.74, 0.53, 0.0), (1.78, 0.76, 0.52, 0.0),
            (1.94, 0.70, 0.47, 0.0), (2.06, 0.60, 0.40, 0.0), (2.14, 0.50, 0.34, 0.0)]
    g.add_loft_ell(tors, segs=12, slot=SLOT_WOOD)
    # 胸背/两侧凸起竖木板条
    for x0 in (-0.48, -0.24, 0.0, 0.24, 0.48):
        yf = -0.53 * math.sqrt(max(0.0, 1.0 - (x0 / 0.76) ** 2))
        deg = math.degrees(math.atan2(x0 / 0.5776, -yf / 0.2704))
        g.add_box((x0, yf - 0.012, 1.66), (0.17, 0.06, 0.68), rot=Rot(rz=deg), slot=SLOT_WOOD)
        g.add_ellipsoid((x0, yf - 0.048, 1.90), (0.026, 0.024, 0.026), segs=6, rings=2, slot=SLOT_ACCENT)
    for x0 in (-0.42, -0.14, 0.14, 0.42):
        yb = 0.53 * math.sqrt(max(0.0, 1.0 - (x0 / 0.76) ** 2))
        deg = -math.degrees(math.atan2(x0 / 0.5776, yb / 0.2704))
        g.add_box((x0, yb + 0.012, 1.66), (0.17, 0.06, 0.68), rot=Rot(rz=deg), slot=SLOT_WOOD)
    for s in (-1, 1):
        for y0 in (-0.16, 0.16):
            g.add_box((s * 0.728, y0, 1.66), (0.06, 0.17, 0.68), rot=Rot(rz=s * -4.0), slot=SLOT_WOOD)
    # 躯干铁箍 3 道 (闭合薄鼓环) + 铁钉
    bands = [(1.42, 1.475, 0.705, 0.522, (-90, -45, -135, 0, 180)),
             (1.72, 1.775, 0.780, 0.555, (-90, -45, -135, 0, 180, 90)),
             (1.975, 2.03, 0.690, 0.478, (-90, -45, -135, 0, 180))]
    for (z0, z1, rxb, ryb, angs) in bands:
        g.add_loft_ell([(z0, rxb, ryb, 0.0), (z1, rxb, ryb, 0.0)], segs=12, slot=SLOT_ACCENT)
        zc = (z0 + z1) / 2
        for a in angs:
            px, py = _ell_pt(rxb, ryb, a)
            g.add_ellipsoid((px, py, zc), (0.034, 0.034, 0.034), segs=6, rings=2, slot=SLOT_ACCENT)
    # 腰-磨盘木斜撑 4 根
    for deg in (40, 140, -40, -140):
        bx, by = 0.82 * math.sin(math.radians(deg)), -0.82 * math.cos(math.radians(deg))
        tx, ty = 0.52 * math.sin(math.radians(deg)), -0.52 * math.cos(math.radians(deg))
        g.add_cyl_between((bx, by, 0.98), (tx, ty, 1.36), 0.055, 6, slot=SLOT_WOOD)
    # 背后粮袋 + 扎绳
    g.add_ellipsoid((0.0, 0.60, 1.62), (0.28, 0.16, 0.36), segs=10, rings=4, slot=SLOT_WOOD)
    g.add_ellipsoid((0.0, 0.58, 1.95), (0.10, 0.09, 0.10), segs=8, rings=2, slot=SLOT_WOOD)
    g.add_cyl_between((0.0, 0.58, 1.895), (0.0, 0.58, 1.925), 0.115, 8, slot=SLOT_WOOD)
    # ---- 肩部: 两侧肩木块 (叠 2 层) + 外铁包边 + 钉
    for s in (-1, 1):
        g.add_box((s * 0.66, 0.02, 2.04), (0.46, 0.62, 0.20), rot=Rot(ry=s * -8.0), slot=SLOT_WOOD)
        g.add_box((s * 0.74, 0.02, 2.00), (0.12, 0.66, 0.24), rot=Rot(ry=s * -8.0), slot=SLOT_ACCENT)
        g.add_box((s * 0.66, 0.02, 2.16), (0.40, 0.56, 0.07), rot=Rot(ry=s * -8.0), slot=SLOT_WOOD)
        for by in (-0.20, 0.20):
            g.add_ellipsoid((s * 0.76, 0.02 + by, 2.16), (0.028, 0.028, 0.028), segs=6, rings=2, slot=SLOT_ACCENT)
    # 肩背平台 (宽板, 孩童曾攀坐处): 5 块横板 + 前后挡条 + 前缘 4 大钉
    for k in range(5):
        yy = -0.26 + k * 0.13
        g.add_box((0.0, yy, 2.185), (1.36, 0.115, 0.075), slot=SLOT_WOOD)
    g.add_box((0.0, 0.30, 2.25), (1.30, 0.07, 0.10), slot=SLOT_WOOD)
    g.add_box((0.0, -0.32, 2.24), (1.30, 0.07, 0.09), slot=SLOT_WOOD)
    for px in (-0.50, -0.17, 0.17, 0.50):
        g.add_ellipsoid((px, -0.355, 2.24), (0.028, 0.026, 0.028), segs=6, rings=2, slot=SLOT_ACCENT)
    # 4 角短柱 + 柱顶铁帽 + 侧/后麻绳护栏
    for (px, py) in ((-0.62, -0.28), (0.62, -0.28), (-0.62, 0.26), (0.62, 0.26)):
        g.add_cyl_between((px, py, 2.22), (px, py, 2.40), 0.040, 6, slot=SLOT_WOOD)
        g.add_ellipsoid((px, py, 2.405), (0.052, 0.052, 0.022), segs=6, rings=2, slot=SLOT_ACCENT)
    for s in (-1, 1):
        g.add_tube([(s * 0.62, -0.28, 2.345), (s * 0.63, -0.02, 2.325), (s * 0.62, 0.26, 2.345)], [0.022, 0.024, 0.022], sides=4, slot=SLOT_WOOD, twist=0.2)
    g.add_tube([(-0.62, 0.26, 2.345), (0.0, 0.27, 2.325), (0.62, 0.26, 2.345)], [0.022, 0.024, 0.022], sides=4, slot=SLOT_WOOD, twist=0.2)
    # 颈部木环 + 颈座环木板 (8 块)
    g.add_loft_ell([(2.12, 0.36, 0.30, 0.0), (2.20, 0.34, 0.28, 0.0), (2.30, 0.26, 0.23, 0.0)], segs=10, slot=SLOT_WOOD)
    for k in range(8):
        a = math.radians(k * 45 + 22.5)
        g.add_box((0.36 * math.cos(a), 0.30 * math.sin(a), 2.165), (0.11, 0.045, 0.085), rot=Rot(rz=math.degrees(a) + 90.0), slot=SLOT_ACCENT)
    # 头部 = 木料斗 (厚壁桶形: 外壁 → 斗口 → 内壁 → 内底; 闭合实体)
    profile = [(0.0, 2.24), (0.22, 2.24), (0.30, 2.34), (0.35, 2.48), (0.365, 2.58),
               (0.330, 2.58), (0.315, 2.48), (0.260, 2.34), (0.185, 2.30), (0.0, 2.30)]
    g.add_lathe(profile, segs=12, slot=SLOT_WOOD)
    # 斗口铁包片 8 块 + 2 对角钉
    for k in range(8):
        a = math.radians(k * 45 + 22.5)
        g.add_box((0.372 * math.cos(a), 0.332 * math.sin(a), 2.595), (0.14, 0.05, 0.07), rot=Rot(rz=math.degrees(a) + 90.0), slot=SLOT_ACCENT)
    # 斗内余粮堆
    g.add_ellipsoid((0.0, 0.0, 2.47), (0.24, 0.21, 0.095), segs=10, rings=3, slot=SLOT_WOOD)
    return {"Millstone_Body": make_object("Millstone_Body", g, col, mats=mats)}


def build_mill(col, mats):
    """Millstone_Mill 静态下磨盘 (床石) + 石槽 + 石托; 整体相对地面中心"""
    g = Geo()
    g.add_lathe([(0.0, 0.86), (0.87, 0.86), (0.90, 0.90), (0.90, 1.00), (0.84, 1.04), (0.0, 1.04)], segs=14, slot=SLOT_STONE)
    # 出粉石槽 (右前下方斜槽 + 2 侧板)
    g.add_box((0.42, -0.92, 0.92), (0.22, 0.36, 0.08), rot=Rot(rx=18.0, rz=-10.0), slot=SLOT_STONE)
    for s in (-1, 1):
        g.add_box((0.42 + s * 0.115 * math.cos(math.radians(10)), -0.92 + s * 0.115 * math.sin(math.radians(10)), 0.965), (0.035, 0.36, 0.11), rot=Rot(rx=18.0, rz=-10.0), slot=SLOT_STONE)
    # 石托 2 块 (底部左右)
    for s in (-1, 1):
        g.add_box((s * 0.54, 0.30, 0.80), (0.30, 0.36, 0.14), slot=SLOT_STONE)
    # 磨盘边缘石齿 4 块 (下盘外缘缺口填块, 视觉厚重)
    for deg in (45, 135, 225, 315):
        px, py = _ell_pt(0.88, 0.88, deg)
        g.add_box((px, py, 0.95), (0.16, 0.16, 0.15), rot=Rot(rz=deg + 45.0), slot=SLOT_STONE)
    return {"Millstone_Mill": make_object("Millstone_Mill", g, col, mats=mats)}


def build_mill_runner(col, mats):
    """PART_Mill 上磨盘 (绕 Z 自转) 局部坐标: 盘心轴底=原点, 盘底 z=0"""
    g = Geo()
    # 圆石盘 (车制剖面, 14 边)
    g.add_lathe([(0.0, 0.0), (0.82, 0.0), (0.84, 0.03), (0.84, 0.21), (0.78, 0.26), (0.30, 0.26), (0.0, 0.26)], segs=14, slot=SLOT_STONE)
    # 盘缘铁箍 1 道
    g.add_cyl_between((0.0, 0.0, 0.10), (0.0, 0.0, 0.18), 0.858, 14, slot=SLOT_ACCENT)
    # 盘面 4 根推杆木桩 (半径 0.74, 顶 z 0.44) + 铁帽
    for k in range(4):
        a = math.radians(k * 90 + 45)
        px, py = 0.68 * math.cos(a), 0.68 * math.sin(a)
        g.add_cyl_between((px, py, 0.25), (px, py, 0.42), 0.050, 6, slot=SLOT_WOOD)
        g.add_ellipsoid((px, py, 0.425), (0.060, 0.060, 0.026), segs=6, rings=2, slot=SLOT_ACCENT)
    # 盘心凸环 (木) + 8 颗盘面铁钉 (半径 0.55)
    g.add_cyl_between((0.0, 0.0, 0.26), (0.0, 0.0, 0.31), 0.34, 12, slot=SLOT_WOOD)
    for k in range(8):
        a = math.radians(k * 45 + 22.5)
        px, py = 0.50 * math.cos(a), 0.50 * math.sin(a)
        g.add_ellipsoid((px, py, 0.262), (0.032, 0.032, 0.024), segs=6, rings=2, slot=SLOT_ACCENT)
    return {"PART_Mill": make_object("PART_Mill", g, col, origin=tuple(PIVOT_MILL), mats=mats)}


def build_arm(side):
    """大木槌臂 局部坐标 (原点=肩关节 S, 世界 = S + local); side=+1 左臂 (+X), -1 右臂 (-X)"""
    S = Vector((0.82 * side, 0.0, 1.92))
    E = Vector((0.865 * side, -0.07, 1.36))
    W = Vector((0.85 * side, -0.23, 0.90))
    F = Vector((0.85 * side, -0.25, 0.68))
    g = Geo()
    def along(a, b, t): return a + (b - a) * t
    # 肩关节木球 + 外侧铁轴帽 + 轴心钉
    g.add_ellipsoid((0.0, 0.0, 0.0), (0.24, 0.24, 0.24), segs=10, rings=3, slot=SLOT_WOOD)
    g.add_cyl_between((side * 0.14, 0.0, 0.0), (side * 0.22, 0.0, 0.0), 0.100, 8, slot=SLOT_ACCENT)
    g.add_ellipsoid((side * 0.215, 0.0, 0.0), (0.024, 0.030, 0.024), segs=6, rings=2, slot=SLOT_ACCENT)
    # 上臂木杠 + 2 道铁箍
    g.add_cyl_between(tuple(Vector((0, 0, 0))), tuple(E - S), 0.165, 8, r1=0.185, slot=SLOT_WOOD)
    for t, rr in ((0.30, 0.186), (0.72, 0.200)):
        g.add_cyl_between(tuple(along(S, E, t - 0.04) - S), tuple(along(S, E, t + 0.04) - S), rr, 8, slot=SLOT_ACCENT)
    # 肘木块 + 铁销 + 2 钉
    Eb = E - S
    g.add_box(tuple(Eb), (0.32, 0.34, 0.30), rot=Rot(rx=-6.0, ry=side * -3.0), slot=SLOT_WOOD)
    g.add_cyl_between(tuple(Eb + Vector((-side * 0.19, 0.0, 0.02))), tuple(Eb + Vector((side * 0.19, 0.0, 0.02))), 0.060, 6, slot=SLOT_ACCENT)
    for dz in (-0.07, 0.07):
        g.add_ellipsoid(tuple(Eb + Vector((0.0, -0.19, dz))), (0.030, 0.028, 0.030), segs=6, rings=2, slot=SLOT_ACCENT)
    # 前臂粗木杠 + 2 道铁箍 + 腕铁箍
    g.add_cyl_between(tuple(E - S), tuple(W - S), 0.185, 10, r1=0.205, slot=SLOT_WOOD)
    for t, rr in ((0.28, 0.206), (0.72, 0.222)):
        g.add_cyl_between(tuple(along(E, W, t - 0.035) - S), tuple(along(E, W, t + 0.035) - S), rr, 10, slot=SLOT_ACCENT)
    g.add_cyl_between(tuple(along(E, W, 0.94) - S), tuple(along(E, W, 1.0) - S), 0.228, 10, slot=SLOT_ACCENT)
    # 拳 (大木槌头): 主块 + 前锤面 + 4 角铁钉 + 2 指节块
    Fb = F - S
    g.add_box(tuple(Fb), (0.36, 0.42, 0.32), rot=Rot(rx=-8.0), slot=SLOT_WOOD)
    g.add_box(tuple(Fb + Vector((0.0, -0.225, -0.015))), (0.38, 0.06, 0.30), rot=Rot(rx=-8.0), slot=SLOT_WOOD)
    for dx in (-0.13, 0.13):
        for dz in (-0.09, 0.09):
            g.add_ellipsoid(tuple(Fb + Vector((dx, -0.262, dz - 0.015))), (0.034, 0.028, 0.034), segs=6, rings=2, slot=SLOT_ACCENT)
    for dx in (-0.10, 0.10):
        g.add_box(tuple(Fb + Vector((dx, -0.24, 0.13))), (0.14, 0.10, 0.10), slot=SLOT_WOOD)
    g.transform(None, (S.x, S.y, S.z))          # 局部 -> 相对地面中心 (make_object 再减去 PIVOT)
    return g


def build_arms(col, mats):
    objs = {}
    gL = build_arm(+1); objs["PART_Arm_L"] = make_object("PART_Arm_L", gL, col, origin=tuple(PIVOT_ARM_L), mats=mats)
    gR = build_arm(-1); objs["PART_Arm_R"] = make_object("PART_Arm_R", gR, col, origin=tuple(PIVOT_ARM_R), mats=mats)
    return objs


def build(cols, mats):
    col = cols[C_BODY]; objs = {}
    objs.update(build_body(col, mats))
    objs.update(build_mill(col, mats))
    objs.update(build_mill_runner(col, mats))
    objs.update(build_arms(col, mats))
    return objs


def build_overlay(cols, mats):
    """黯蚀根须护盾三团 (独立对象, 仅 M_Corrupt; 破盾后隐藏)"""
    col = cols[C_OV]; objs = {}
    def mk(name, tubes, spikes):
        g = Geo()
        for (pts, rr) in tubes:
            g.add_tube(pts, rr, sides=4, slot=SLOT_CORRUPT, twist=0.35)
        for (b_, t_, r_) in spikes:
            g.add_spike(b_, t_, r_, sides=4, slot=SLOT_CORRUPT)
        return make_object(name, g, col, mats=mats)
    # 01 左肩/左胸根须团
    objs["OVERLAY_Roots_01"] = mk("OVERLAY_Roots_01", [
        ([(-0.70, -0.12, 2.10), (-0.60, -0.42, 2.06), (-0.40, -0.52, 1.92), (-0.28, -0.56, 1.70), (-0.30, -0.64, 1.50), (-0.22, -0.72, 1.32)],
         [0.040, 0.075, 0.085, 0.070, 0.050, 0.014]),
        ([(-0.76, 0.10, 2.08), (-0.66, -0.20, 2.00), (-0.52, -0.42, 1.86), (-0.44, -0.52, 1.66)], [0.040, 0.070, 0.060, 0.014]),
        ([(-0.62, 0.22, 2.02), (-0.48, 0.44, 1.84), (-0.30, 0.54, 1.62), (-0.20, 0.55, 1.42)], [0.045, 0.070, 0.055, 0.012]),
    ], [((-0.60, -0.36, 2.02), (-0.72, -0.56, 2.22), 0.045), ((-0.34, -0.58, 1.76), (-0.42, -0.80, 1.86), 0.038)])
    # 02 右肩/右胸根须团
    objs["OVERLAY_Roots_02"] = mk("OVERLAY_Roots_02", [
        ([(0.68, -0.14, 2.10), (0.58, -0.44, 2.02), (0.44, -0.54, 1.82), (0.36, -0.60, 1.58), (0.40, -0.66, 1.40), (0.30, -0.74, 1.26)],
         [0.040, 0.075, 0.085, 0.065, 0.045, 0.012]),
        ([(0.74, 0.12, 2.04), (0.66, -0.18, 1.96), (0.56, -0.40, 1.80), (0.52, -0.50, 1.60)], [0.040, 0.070, 0.058, 0.014]),
        ([(0.62, 0.24, 1.98), (0.52, 0.44, 1.80), (0.36, 0.52, 1.58), (0.24, 0.54, 1.38)], [0.045, 0.070, 0.055, 0.012]),
    ], [((0.58, -0.40, 1.98), (0.72, -0.60, 2.18), 0.045), ((0.44, -0.56, 1.72), (0.58, -0.78, 1.80), 0.036)])
    # 03 腰前磨盘根须团 (缠上磨盘与胸下)
    objs["OVERLAY_Roots_03"] = mk("OVERLAY_Roots_03", [
        ([(-0.44, -0.72, 1.36), (-0.30, -0.86, 1.30), (-0.08, -0.98, 1.26), (0.14, -0.98, 1.22), (0.34, -0.90, 1.18), (0.50, -0.76, 1.12)],
         [0.030, 0.065, 0.075, 0.070, 0.055, 0.016]),
        ([(-0.10, -0.96, 1.28), (-0.06, -0.86, 1.12), (-0.10, -0.74, 0.96), (-0.04, -0.66, 0.82)], [0.030, 0.060, 0.050, 0.012]),
        ([(0.20, -0.94, 1.24), (0.30, -0.84, 1.08), (0.26, -0.72, 0.94), (0.32, -0.62, 0.82)], [0.030, 0.058, 0.048, 0.012]),
        ([(0.52, -0.70, 1.14), (0.68, -0.40, 1.10), (0.76, -0.10, 1.12)], [0.030, 0.050, 0.012]),
        ([(-0.52, -0.66, 1.16), (-0.66, -0.42, 1.10), (-0.74, -0.14, 1.10)], [0.028, 0.046, 0.012]),
    ], [((0.02, -0.96, 1.28), (0.06, -1.16, 1.40), 0.040), ((-0.20, -0.88, 1.28), (-0.32, -1.06, 1.36), 0.034)])
    return objs


# ----------------------------------------------------------------------------- anchors / collision
def build_anchors(cols, mats):
    c = CFG; col = cols[C_ANC]; pl = c["place"]; objs = {}
    roles = {"ANCHOR_root_01": "根须团 1 中心 (left chest root)", "ANCHOR_root_02": "根须团 2 中心 (right chest root)",
             "ANCHOR_root_03": "根须团 3 中心 (waist mill root)", "ANCHOR_fx_impact": "拍地冲击波中心 (slam impact, 身前地面)"}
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
    g = Geo(); R, H, segs = 0.80 / math.cos(math.pi / 8.0), 2.60, 8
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
    objs["COL_Millstone"] = finish(make_object("COL_Millstone", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs


# ----------------------------------------------------------------------------- vertex color painting (老磨盘: 木/石/铁/面粉/麻绳/黑紫根须)
def wood_paint(wco, nrm, fh, sd, zr, base_shift=0.0):
    n1 = vnoise(wco, (4.0, 4.0, 0.9), sd); n2 = vnoise(wco, 1.6, sd + 1)
    s_ = np.clip(0.82 + 0.16 * n1 + 0.08 * n2 + 0.07 * fh + 0.10 * np.clip(nrm[:, 2], -1, 1) + base_shift, 0.32, 1.28)
    rgb = mixc(COL["wood_dark"], COL["wood"], (s_ - 0.42) / 0.55)
    hi = np.clip((s_ - 0.92) / 0.24, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["wood_light"][None, :] * hi
    knot = np.clip((0.5 + 0.5 * vnoise(wco, (2.2, 2.2, 2.0), sd + 5)) - 0.66, 0, 1) * 2.8
    knot = np.clip(knot, 0, 1)
    rgb = rgb * (1 - 0.50 * knot[:, None]) + COL["wood_shadow"][None, :] * (0.50 * knot[:, None])
    return rgb


def add_flour(rgb, mask, wco, sd, amt=0.55, sd2=9):
    if mask is None or not mask.any(): return rgb
    n = np.clip(0.5 + 0.5 * vnoise(wco[mask], (3.0, 3.0, 2.2), sd + sd2), 0, 1)
    fc = mixc(COL["flour_dark"], COL["flour"], n)
    w = (amt * (0.55 + 0.45 * n))[:, None]
    rgb[mask] = rgb[mask] * (1 - w) + fc * w
    return rgb


def rope_paint(wco, fh, sd):
    n1 = vnoise(wco, 5.0, sd); s_ = np.clip(0.88 + 0.15 * n1 + 0.08 * fh, 0.4, 1.25)
    return mixc(COL["rope_dark"], COL["rope"], (s_ - 0.45) / 0.45)


def sack_paint(wco, nrm, fh, sd, zr):
    n1 = vnoise(wco, 2.4, sd); n2 = vnoise(wco, 6.0, sd + 1)
    s_ = np.clip(0.84 + 0.14 * n1 + 0.08 * n2 + 0.08 * fh + 0.08 * np.clip(nrm[:, 2], -1, 1), 0.35, 1.25)
    rgb = mixc(COL["rope_dark"], COL["rope"], (s_ - 0.42) / 0.5)
    hi = np.clip((s_ - 0.98) / 0.22, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["flour"][None, :] * hi
    return rgb


def iron_paint(wco, nrm, fh, sd, light=0.0):
    n1 = vnoise(wco, 3.0, sd)
    s_ = np.clip(0.85 + 0.18 * n1 + 0.10 * fh + 0.08 * np.clip(nrm[:, 2], -1, 1) + light, 0.30, 1.30)
    rgb = mixc(COL["iron_dark"], COL["iron"], (s_ - 0.45) / 0.50)
    hi = np.clip((s_ - 0.95) / 0.25, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["iron_light"][None, :] * hi
    return rgb


def grain_paint(wco, nrm, fh, sd):
    n1 = vnoise(wco, 5.0, sd); n2 = vnoise(wco, 1.5, sd + 1)
    rgb = mixc(COL["grain_dark"], COL["grain"], np.clip(0.45 + 0.35 * n1 + 0.15 * fh, 0, 1))
    hi = np.clip((0.5 + 0.5 * n2) - 0.62, 0, 1) * 2.2
    rgb = rgb * (1 - 0.6 * hi[:, None]) + COL["flour"][None, :] * (0.6 * hi[:, None])
    return rgb


def stone_paint(wco, nrm, fh, sd, zr, lx=None, ly=None, runner=False, base_shift=0.0, moss_amt=1.0):
    n1 = vnoise(wco, 2.6, sd); n2 = vnoise(wco, (5.5, 5.5, 5.5), sd + 1)
    s_ = np.clip(0.82 + 0.15 * n1 + 0.10 * n2 + 0.08 * fh + 0.08 * np.clip(nrm[:, 2], -1, 1) + base_shift, 0.34, 1.26)
    rgb = mixc(COL["stone_dark"], COL["stone"], (s_ - 0.42) / 0.52)
    hi = np.clip((s_ - 0.95) / 0.22, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["stone_light"][None, :] * hi
    if moss_amt > 0:
        m0 = np.clip((0.5 + 0.5 * vnoise(wco, (3.2, 3.2, 2.4), sd + 4)) - 0.60, 0, 1) * 2.2
        hf = np.clip(0.55 + 0.45 * np.clip(-nrm[:, 2] * 0.6 + 0.4, 0, 1) + 0.35 * (1.35 - zr), 0, 1)
        msk = np.clip(m0 * hf * moss_amt, 0, 0.7)
        mc = mixc(COL["moss_dark"], COL["moss"], np.clip(0.5 + 0.5 * n2, 0, 1))
        rgb = rgb * (1 - msk[:, None]) + mc * msk[:, None]
    if runner and lx is not None:
        r_ = np.sqrt(lx * lx + ly * ly)
        th = np.arctan2(ly, lx)
        gline = np.abs(np.sin(7.0 * th + 0.35 * np.sin(4.0 * r_)))
        line = np.clip(1.0 - gline / 0.22, 0, 1) * S(r_, 0.33, 0.43)
        ring = np.clip(1.0 - np.abs(r_ - 0.57) / 0.022, 0, 1) + np.clip(1.0 - np.abs(r_ - 0.73) / 0.018, 0, 1)
        dk = np.clip(0.48 * line + 0.36 * ring, 0, 0.72)
        rgb = rgb * (1 - 0.45 * dk)[:, None]
    return rgb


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
        lpts = rel
        is_wood = (pm == "M_Wood"); is_stone = (pm == "M_Stone"); is_acc = (pm == "M_Accent")

        if name == "Millstone_Body":
            rgb = wood_paint(wco, nrm, fh, sd, zr)
            sackm = ellip_mask(lpts, (0.0, 0.60, 1.62), (0.34, 0.20, 0.42)) & is_wood
            if sackm.any(): rgb[sackm] = sack_paint(wco[sackm], nrm[sackm], fh[sackm], sd + 2, zr[sackm])
            kn = ellip_mask(lpts, (0.0, 0.58, 1.90), (0.14, 0.13, 0.10)) & is_wood
            if kn.any(): rgb[kn] = rope_paint(wco[kn], fh[kn], sd + 3)
            rm = near_any(lpts, ROPE_PTS, 0.045) & is_wood
            if rm.any(): rgb[rm] = rope_paint(wco[rm], fh[rm], sd + 4)
            gr = ellip_mask(lpts, (0.0, 0.0, 2.47), (0.265, 0.235, 0.12)) & (zr > 2.40) & is_wood
            if gr.any(): rgb[gr] = grain_paint(wco[gr], nrm[gr], fh[gr], sd + 5)
            inner = is_wood & (zr > 2.28) & (zr < 2.57) & ((xr * xr + yr * yr) < (0.30 ** 2)) & (~gr)
            if inner.any(): rgb[inner] = rgb[inner] * 0.55 + COL["wood_shadow"][None, :] * 0.45
            dustf = np.clip(nrm[:, 2], 0, 1).astype(np.float32) * (0.30 + 0.70 * S(zr, 1.85, 2.45)) * np.clip(0.5 + 0.5 * vnoise(wco, (2.8, 2.8, 2.8), sd + 9), 0, 1)
            dust = is_wood & (dustf > 0.16)
            rgb = add_flour(rgb, dust, wco, sd, amt=1.0, sd2=11)
            rgb[is_acc] = iron_paint(wco[is_acc], nrm[is_acc], fh[is_acc], sd + 6)
            set_colors(ob, np.clip(rgb, 0, 1.25))
        elif name == "Millstone_Mill":
            rgb = stone_paint(wco, nrm, fh, sd, zr, base_shift=0.0, moss_amt=1.0)
            sp = ellip_mask(lpts, (0.42, -0.92, 0.965), (0.24, 0.26, 0.14)) & (nrm[:, 2] > -0.2)
            rgb = add_flour(rgb, sp, wco, sd, amt=0.85, sd2=3)
            dustf = np.clip(nrm[:, 2], 0, 1).astype(np.float32) * (0.25 + 0.75 * S(zr, 0.96, 1.04)) * np.clip(0.5 + 0.5 * vnoise(wco, (3.2, 3.2, 3.2), sd + 5), 0, 1)
            dust = dustf > 0.14
            rgb = add_flour(rgb, dust, wco, sd, amt=1.0, sd2=6)
            set_colors(ob, np.clip(rgb, 0, 1.25))
        elif name == "PART_Mill":
            lx, ly, lz = rel[:, 0], rel[:, 1], rel[:, 2]
            rgb = np.full((nl, 3), 0.5, dtype=np.float32)
            if is_stone.any():
                rgb[is_stone] = stone_paint(wco[is_stone], nrm[is_stone], fh[is_stone], sd, zr[is_stone], lx=lx[is_stone], ly=ly[is_stone], runner=True, moss_amt=0.45)
            if is_wood.any():
                rgb[is_wood] = wood_paint(wco[is_wood], nrm[is_wood], fh[is_wood], sd + 2, zr[is_wood], base_shift=0.06)
            if is_acc.any():
                rgb[is_acc] = iron_paint(wco[is_acc], nrm[is_acc], fh[is_acc], sd + 3)
            r_ = np.sqrt(lx * lx + ly * ly)
            dustf = np.clip(nrm[:, 2], 0, 1).astype(np.float32) * np.clip(0.5 + 0.5 * vnoise(wco, (3.5, 3.5, 3.5), sd + 6), 0, 1) * (0.30 + 0.55 * S(r_, 0.34, 0.80))
            dust = is_stone & (dustf > 0.14)
            rgb = add_flour(rgb, dust, wco, sd, amt=0.72, sd2=7)
            set_colors(ob, np.clip(rgb, 0, 1.25))
        elif name in ("PART_Arm_L", "PART_Arm_R"):
            rgb = wood_paint(wco, nrm, fh, sd, zr, base_shift=-0.04)
            dustf = np.clip(nrm[:, 2], 0, 1).astype(np.float32) * np.clip(0.5 + 0.5 * vnoise(wco, (3.0, 3.0, 3.0), sd + 7), 0, 1)
            dust = dustf > 0.13
            rgb = add_flour(rgb, dust, wco, sd, amt=1.0, sd2=8)
            rgb[is_acc] = iron_paint(wco[is_acc], nrm[is_acc], fh[is_acc], sd + 4)
            set_colors(ob, np.clip(rgb, 0, 1.25))
        else:
            set_colors(ob, np.full((nl, 3), 0.8, dtype=np.float32))
    return True


def paint_overlay(ov_objs):
    for name, ob in ov_objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]
        sd = SEED + sum(ord(ch) for ch in name)
        fh = facet_rng(A["npoly"], sd % 5000 + 911)[A["lf"]]
        n1 = vnoise(wco, 1.1, sd); n2 = vnoise(wco, 3.2, sd + 1)
        s_ = 0.90 + 0.16 * n1 + 0.10 * n2 + 0.10 * fh + 0.12 * np.clip(nrm[:, 2], -1, 1)
        br = np.clip((s_ - 0.80) / 0.42, 0, 1)
        blush = np.clip((0.5 + 0.5 * vnoise(wco, 2.0, sd + 5)) - 0.32, 0, 1) * 0.50
        tcol = np.clip(br * 0.40 + blush * br, 0, 1)
        base = mixc(COL["corrupt_dark"], COL["corrupt"], tcol)
        rgb = base * (0.86 + 0.30 * np.clip(s_, 0.4, 1.2))[:, None]
        hi = np.clip((tcol - 0.35) / 0.40, 0, 1)[:, None] * 0.42
        rgb = rgb * (1 - hi) + (COL["corrupt_bright"] * 1.45)[None, :] * hi
        tipm = np.clip((0.5 + 0.5 * vnoise(wco, 6.0, sd + 7)) - 0.62, 0, 1) * 2.0
        rgb = rgb * (1 - 0.60 * tipm[:, None]) + COL["corrupt_light"][None, :] * (0.60 * tipm[:, None])
        set_colors(ob, np.clip(rgb, 0, 1.2))
    return True


def near_any(pts, centers, radius):
    m = np.zeros(len(pts), dtype=bool)
    for c in centers:
        d = pts - np.array(c, np.float32); m |= (d * d).sum(axis=1) < radius * radius
    return m


def ellip_mask(pts, center, radii):
    d = (pts - np.array(center, np.float32)) / np.array(radii, np.float32)
    return (d * d).sum(axis=1) < 1.0


# ----------------------------------------------------------------------------- checks
EXPECT_BODY = ["Millstone_Body", "Millstone_Mill", "PART_Mill", "PART_Arm_L", "PART_Arm_R"]
EXPECT_OV = ["OVERLAY_Roots_01", "OVERLAY_Roots_02", "OVERLAY_Roots_03"]


def static_test(objs, ov_objs):
    print("=== 静态检查: 对象/材质/Col/UV/变换 ==="); ok = True
    allowed = {"M_Wood", "M_Stone", "M_Accent", "M_Corrupt"}
    if sorted(objs.keys()) != sorted(EXPECT_BODY): print("  body names mismatch:", sorted(objs.keys())); ok = False
    if sorted(ov_objs.keys()) != sorted(EXPECT_OV): print("  overlay names mismatch:", sorted(ov_objs.keys())); ok = False
    for name, ob in list(objs.items()) + list(ov_objs.items()):
        me = ob.data; mats = [m.name for m in me.materials if m]; tr = sum(len(p.vertices) - 2 for p in me.polygons)
        ng = sum(1 for p in me.polygons if len(p.vertices) > 4)
        col_ok = me.color_attributes.get("Col") is not None; uv_ok = len(me.uv_layers) > 0
        sc = ob.scale; rt = ob.rotation_euler
        tf_ok = max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)) < 1e-6 and max(abs(rt.x), abs(rt.y), abs(rt.z)) < 1e-6
        good = col_ok and uv_ok and tf_ok and ng == 0 and set(mats) <= allowed and (name.startswith("OVERLAY_") is (mats == ["M_Corrupt"]))
        print("  %-26s tris=%4d ngons=%d mats=%-28s Col=%s UV=%s xform=%s -> %s" % (name, tr, ng, ",".join(mats), "Y" if col_ok else "N", "Y" if uv_ok else "N", "OK" if tf_ok else "BAD", "PASS" if good else "FAIL"))
        if not good: ok = False
    print("  静态检查:", "PASS" if ok else "FAIL"); return ok


def part_test(objs):
    print("=== PART 可动件绕轴旋转测试 ==="); ok = True; scn = bpy.context.scene
    tests = [("PART_Mill", 'Z', 35.0), ("PART_Arm_L", 'X', -25.0), ("PART_Arm_R", 'X', -25.0)]
    for name, axis, deg in tests:
        ob = objs[name]; b0 = bbox_world(ob)
        r0 = ob.rotation_euler.copy()
        if axis == 'Z': ob.rotation_euler = Euler((0.0, 0.0, math.radians(deg)), 'XYZ')
        else: ob.rotation_euler = Euler((math.radians(deg), 0.0, 0.0), 'XYZ')
        bpy.context.view_layer.update()
        b1 = bbox_world(ob); delta = max(abs(b1[0][i] - b0[0][i]) for i in range(3)) + max(abs(b1[1][i] - b0[1][i]) for i in range(3))
        ob.rotation_euler = r0; bpy.context.view_layer.update()
        print("  %-12s 绕 %s 旋转 %+.0f° 后包围盒变化 %.3fm -> %s" % (name, axis, deg, delta, "PASS" if delta > 0.03 else "FAIL"))
        if delta <= 0.03: ok = False
    print("  PART 测试:", "PASS" if ok else "FAIL"); return ok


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
    c = CFG; col = bpy.data.collections[C_BODY]; ovcol = bpy.data.collections[C_OV]; pl = c["place"]; zg = pl[2]
    print("\n=== 对象列表 (集合 Enemy_Millstone, 阶段 A 静态网格) ===")
    total_tris = 0; part_tris = 0; rows = []; mats_used = set()
    for ob in col.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        if ob.name.startswith("PART_"): part_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-22s tris=%4d  z:[%6.2f,%6.2f]  X:[%6.2f,%6.2f]  mats=%-32s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, mn.x, mx.x, ",".join(obm), "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    ov_tris = 0
    print("\n=== 黯蚀根须护盾覆盖层 (集合 Enemy_Millstone_Overlay_Corrupt, 独立对象, 仅 M_Corrupt) ===")
    for ob in ovcol.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); ov_tris += tr
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-22s tris=%4d  z:[%6.2f,%6.2f]  mats=%s" % (ob.name, tr, mn.z, mx.z, ",".join(obm)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 整体包围盒 X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("主体+PART 三角面: %d (静态 %d + PART %d, 预算 %d-%d, 余量 %d) + 覆盖层 %d / %d | 网格对象 %d | 静态检查: %s | PART 测试: %s" %
          (total_tris, total_tris - part_tris, part_tris, c["budget_min"], c["budget_max"], c["budget_max"] - total_tris, ov_tris, c["overlay_budget"],
           len(rows), "PASS" if ok_static else "FAIL", "PASS" if ok_part else "FAIL"))
    print("本资产材质 %d 个: %s | 对象: 主体/PART %d + 覆盖层 %d + 锚点 %d + 碰撞 %d" %
          (len(mats_used), sorted(mats_used), len(rows), len(ov_objs), len(anchors), len(col_objs)))
    print("\n=== 锚点 (集合 Enemy_Millstone_Anchors, Empty/Plain Axes, size %.1f) ===" % c["anchors_size"])
    for ob in bpy.data.collections[C_ANC].objects:
        print("  %-24s loc=(%.2f, %.2f, %.2f)  (相对地面中心: %.3f, %.3f, %.3f)  role=%s" %
              (ob.name, *ob.location, ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2], ob.get("anchor_role", "")))
    print("\n=== 碰撞代理 (集合 Enemy_Millstone_Collision, 线框, 不渲染) ===")
    for ob in bpy.data.collections[C_COL].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("  %-18s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z))
    print("\n=== 规格对照 ===")
    def bbb(n):
        mn, mx = bbox_world(objs[n]); return mx - mn, mn, mx
    zb = pl[2]
    sz_body = bbb("Millstone_Body"); sz_mill = bbb("Millstone_Mill"); sz_run = bbb("PART_Mill")
    col_mn, col_mx = bbox_world(col_objs["COL_Millstone"])
    overall_h = max(r[2].z for r in rows) - zb
    overall_w = allmx.x - allmn.x
    spec = [
        ("整体高度 (料斗口)", 2.60, overall_h, 0.05),
        ("主体宽 (肩 X, Body)", 1.80, sz_body[0].x, 0.08),
        ("整体宽 (含双臂 X)", 2.00, overall_w, 0.08),
        ("上磨盘直径 (PART_Mill X)", 1.72, sz_run[0].x, 0.05),
        ("下磨盘直径 (Mill X)", 1.80, sz_mill[0].x, 0.05),
        ("碰撞高", 2.60, col_mx.z - col_mn.z, 0.03),
        ("碰撞直径 X", 1.60, col_mx.x - col_mn.x, 0.05),
    ]
    for label, tgt, val, tol in spec:
        dev = val - tgt; pct = dev / abs(tgt) * 100.0
        print("  %-26s 规格 %7.3f  实测 %8.3f  偏差 %+6.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= tol * 100 + 1e-6 else "CHECK"))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))


def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    scn = get_scene(); print("active scene:", scn.name)
    clean(); cols = get_collections(scn)
    mats = {SLOT_WOOD: bpy.data.materials.get("M_Wood") or make_material("M_Wood"),
            SLOT_STONE: bpy.data.materials.get("M_Stone") or make_material("M_Stone"),
            SLOT_ACCENT: bpy.data.materials.get("M_Accent") or make_material("M_Accent"),
            SLOT_CORRUPT: bpy.data.materials.get("M_Corrupt") or make_material("M_Corrupt")}
    print("materials:", {k: v.name for k, v in mats.items()})
    objs = build(cols, mats)
    bpy.context.view_layer.update(); paint_all(objs)
    ov_objs = build_overlay(cols, mats); paint_overlay(ov_objs)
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
    files = []
    std_views = [
        ("front", rel((0.0, -7.0, 1.45)), rel((0.0, 0.0, 1.30)), 50, (1024, 1024)),
        ("side", rel((-7.0, -0.20, 1.45)), rel((0.0, 0.0, 1.30)), 50, (1024, 1024)),
        ("three_quarter", rel((4.5, -5.1, 2.35)), rel((0.0, 0.0, 1.28)), 50, (1024, 1024)),
        ("back", rel((-3.8, 5.7, 2.25)), rel((0.0, 0.0, 1.28)), 50, (1024, 1024)),
    ]
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    for vname, loc, tgt, lens, res in [
        ("detail_head", rel((1.15, -2.75, 3.05)), rel((0.0, -0.02, 2.36)), 72, (1024, 1024)),
        ("detail_mill", rel((2.15, -2.95, 1.95)), rel((0.0, -0.30, 1.16)), 62, (1024, 1024)),
        ("detail_hoppersack", rel((-2.3, 2.9, 2.35)), rel((0.0, 0.30, 1.75)), 62, (1024, 1024)),
        ("detail_arm", rel((-2.65, -3.25, 1.55)), rel((-0.92, -0.15, 1.10)), 62, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    fv = c["far_view"]
    lp.flat_world(scn, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 1.35)), rel((0.0, 0.0, 1.28)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(scn)
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_detail_roots.png" % c["asset"]), rel((2.1, -3.2, 2.05)), rel((-0.05, -0.35, 1.55)), 58, (1024, 1024)))
    for cl in bpy.data.collections:
        cl.hide_render = prev_hr.get(cl.name, False)
    files.append(lp.placed_terrain_shot(scn, cam, c["asset"], rel((6.4, -8.4, 4.2)), rel((0.0, 0.0, 1.42)), 43,
                                        os.path.join(PREVIEW_DIR, "%s_r1_placed_on_terrain.png" % c["asset"])))
    for cl in bpy.data.collections:
        if cl.name in prev_hr: cl.hide_render = prev_hr[cl.name]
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

# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A（静态网格）· 空甲治水官 CaptainWarden（水 · 堡垒 Boss）
# 依据: 敌人与Boss建模需求.md §3 / 敌人建模交接说明.md / OPENGL_AI接入规范.md §0-§3
# 造型: 与空甲信使长共用 2.1m 队长铠甲底座; 水 · 主题色 #3B7FC4; 铠甲缝隙灌满黑水/水锈/水渍; 头顶后掠波峰 + 盔侧单支水鳍 + 圆形潮汐徽记
# 原点=地面中心, 正面朝 -Y, 缩放 1; 角色右手 (-X) 拄治水权杖, 左手 (+X) 自然下垂
# 静态主体 5: CaptainWarden_Helmet / _Cuirass / _Pauldrons / _Gauntlets / _Greaves
# 可动件 2: PART_Weapon (治水权杖, 原点=右握点) / PART_Cape (短水纹披肩/后摆, 原点=肩背挂点)
# 覆盖层 2 (M_Corrupt, Boss 前显示/击败后隐藏): OVERLAY_Corruption_Armor / OVERLAY_Corruption_Cape
# 碰撞 1: COL_CaptainWarden (八边棱柱近似胶囊 r=0.55 x h2.10, 无材质不渲染)
# 锚点 3: ANCHOR_weak (背部) / ANCHOR_fx_skill (水波地面扩散中心) / ANCHOR_drop_orb (击败后宝珠落点)
# 材质: M_Accent + M_Corrupt (不新增); 集合: Enemy_CaptainWarden / _Overlay_Corrupt / _Collision / _Anchors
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

SEED = 20261220
SLOT_IRON, SLOT_CORRUPT = 0, 1

ENEMY_ID = "CaptainWarden"
C_BODY = "Enemy_CaptainWarden"; C_OV = "Enemy_CaptainWarden_Overlay_Corrupt"
C_COL = "Enemy_CaptainWarden_Collision"; C_ANC = "Enemy_CaptainWarden_Anchors"

CFG = dict(
    enemy_id=ENEMY_ID, asset=ENEMY_ID, tag="空甲治水官 (水 · 堡垒 Boss)", round=1, seed=SEED,
    place=(6.4, -16.0, 10.0),                       # 主工程 Scene 内预览摆放 (麦溪村台地, Knight / 信使长 旁)
    collections=[C_BODY, C_OV, C_COL, C_ANC],
    rig_name="PreviewRig_" + ENEMY_ID,
    budget_min=4000, budget_max=6000, overlay_budget=900,
    materials=dict(roughness=0.9, metallic=0.0),
    anchors_size=0.5,
    far_view=dict(distance=14.0, width=512, height=512, lens=62, sky="#BFD3EA"),
    theme="#3B7FC4",                               # 水 · 水蓝徽记
)

# ----------------------------------------------------------------------------- 姿态 / 轴心 / 锚点常量 (相对地面中心, 正面 -Y)
PIVOT_WEAPON = Vector((-0.478, -0.240, 1.050))     # 右手握点 (PART_Weapon 原点, 权杖竖握)
R_WEAPON = Euler((math.radians(-3.0), math.radians(2.5), 0.0), 'XYZ').to_matrix()
PIVOT_CAPE = Vector((0.0, 0.185, 1.660))           # 肩背挂点 (PART_Cape 原点)

ARM_R = dict(S=Vector((-0.335, 0.000, 1.585)), E=Vector((-0.432, -0.040, 1.300)),
             W=Vector((-0.478, -0.200, 1.085)), H=Vector((-0.478, -0.240, 1.050)))
ARM_L = dict(S=Vector((0.335, 0.000, 1.585)), E=Vector((0.430, -0.050, 1.300)),
             W=Vector((0.470, -0.130, 1.055)), H=Vector((0.475, -0.155, 1.010)))
LEG_L = dict(H=Vector((0.155, 0.010, 1.050)), K=Vector((0.182, -0.022, 0.635)), A=Vector((0.198, -0.045, 0.118)))
LEG_R = dict(H=Vector((-0.155, 0.015, 1.050)), K=Vector((-0.188, 0.034, 0.635)), A=Vector((-0.202, 0.056, 0.118)))

HELMET_RIVETS = [(0.136, -0.022, 1.865), (-0.136, -0.022, 1.865), (0.131, 0.040, 1.912), (-0.131, 0.040, 1.912)]
HELMET_SOCKETS = [(0.128, -0.005, 1.935), (-0.128, -0.005, 1.935)]
PAULDRON_RIVETS = [(0.300, -0.150, 1.628), (-0.300, -0.150, 1.628),
                   (0.378, -0.128, 1.545), (-0.378, -0.128, 1.545),
                   (0.402, -0.108, 1.468), (-0.402, -0.108, 1.468)]

# 主工程对象名全局唯一: 可动件/覆盖层/锚点带 _CaptainWarden 后缀 (避免与信使长重名); 导出 glb 时临时改回规范名
P_WEAPON = "PART_Weapon_CaptainWarden"
P_CAPE = "PART_Cape_CaptainWarden"
OV_ARMOR = "OVERLAY_Corruption_Armor_CaptainWarden"
OV_CAPE = "OVERLAY_Corruption_Cape_CaptainWarden"
CANON_MAP = {
    P_WEAPON: "PART_Weapon", P_CAPE: "PART_Cape",
    OV_ARMOR: "OVERLAY_Corruption_Armor", OV_CAPE: "OVERLAY_Corruption_Cape",
    "ANCHOR_weak_CaptainWarden": "ANCHOR_weak",
    "ANCHOR_fx_skill_CaptainWarden": "ANCHOR_fx_skill",
    "ANCHOR_drop_orb_CaptainWarden": "ANCHOR_drop_orb",
}
ANCHOR_CANON = {
    "ANCHOR_weak_CaptainWarden": "ANCHOR_weak",
    "ANCHOR_fx_skill_CaptainWarden": "ANCHOR_fx_skill",
    "ANCHOR_drop_orb_CaptainWarden": "ANCHOR_drop_orb",
}
ANCHOR_DEFS = [
    ("ANCHOR_weak_CaptainWarden", (0.0, 0.280, 1.420)),               # 背部弱点
    ("ANCHOR_fx_skill_CaptainWarden", (-0.15, -0.55, 0.120)),         # 水波: 地面扩散水圈中心 (脚前)
    ("ANCHOR_drop_orb_CaptainWarden", (0.0, -0.50, 0.350)),           # 击败后宝珠落点 (脚前)
]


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
    steel_light="#B6BEC9", steel="#808794", steel_dark="#51565F", steel_shadow="#343840",
    bronze="#B08A4A", bronze_light="#E8C982", bronze_dark="#6E5527",
    rust="#7E4B2C", rust_dark="#472B1E", rust_light="#A1683A",
    leather="#3A2F26", leather_dark="#231C17",
    water="#3B7FC4", water_light="#86BCEF", water_dark="#1C4573",
    verdigris="#4E8B86", verdigris_dark="#2C524F",
    blackwater_dark="#0D161B", blackwater="#1B2C33", blackwater_hi="#39566A",
    cloth="#34526B", cloth_dark="#1E3244", cloth_light="#5F84A1", cloth_fray="#8FA9BC", cloth_stain="#161F26",
    corrupt_dark="#241733", corrupt="#46305F", corrupt_bright="#6A4C93", corrupt_light="#9C7DCB",
    void_dark="#130F18", void_mid="#261D30",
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


def _build_arm(g, arm, side):
    Sx, E, W, H = arm["S"], arm["E"], arm["W"], arm["H"]
    g.add_ellipsoid((Sx.x * 1.015, Sx.y, Sx.z), (0.068, 0.078, 0.068), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_cyl_between(Sx, E, 0.068, 8, r1=0.057, slot=SLOT_IRON)
    g.add_ellipsoid(E, (0.082, 0.093, 0.086), segs=8, rings=3, slot=SLOT_IRON)
    g.add_ellipsoid((E.x + side * 0.068, E.y, E.z), (0.023, 0.057, 0.063), segs=8, rings=3, slot=SLOT_IRON)
    d = (W - E).normalized()
    g.add_cyl_between(E, W, 0.064, 8, r1=0.056, slot=SLOT_IRON)
    g.add_cyl_between(W - d * 0.050, W + d * 0.017, 0.068, 8, r1=0.060, slot=SLOT_IRON)
    g.add_ellipsoid(H, (0.057, 0.071, 0.078), rot=Rot(rx=-10.0), segs=8, rings=3, slot=SLOT_IRON)
    g.add_box((H.x, H.y - 0.046, H.z + 0.009), (0.089, 0.057, 0.025), rot=Rot(rx=-30.0), slot=SLOT_IRON)
    # 腕口黑水滴 (M_Corrupt 灌缝黑水)
    g.add_ellipsoid((W.x, W.y - 0.020, W.z - 0.085), (0.013, 0.013, 0.032), segs=8, rings=3, slot=SLOT_CORRUPT)


def build_gauntlets(col, mats):
    g = Geo()
    _build_arm(g, ARM_R, -1)
    _build_arm(g, ARM_L, 1)
    return {"CaptainWarden_Gauntlets": make_object("CaptainWarden_Gauntlets", g, col, mats=mats)}


def _build_leg(g, leg, side):
    H, K, A = leg["H"], leg["K"], leg["A"]
    knee_dir = (H - K).normalized()
    g.add_cyl_between(H, K + knee_dir * 0.095, 0.100, 10, r1=0.079, slot=SLOT_IRON)
    g.add_ellipsoid(K, (0.059, 0.064, 0.059), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_ellipsoid((K.x, K.y - 0.011, K.z - 0.005), (0.085, 0.100, 0.093), segs=10, rings=3, slot=SLOT_IRON)
    g.add_ellipsoid((K.x + side * 0.068, K.y, K.z), (0.020, 0.052, 0.057), segs=8, rings=3, slot=SLOT_IRON)
    shin_dir = (A - K).normalized()
    p_top = K + shin_dir * 0.068
    p_mid = K + (A - K) * 0.52
    g.add_cyl_between(p_top, p_mid, 0.075, 10, r1=0.089, slot=SLOT_IRON)
    g.add_cyl_between(p_mid, A + Vector((0, 0, 0.110)), 0.089, 10, r1=0.059, slot=SLOT_IRON)
    g.add_cyl_between(A + Vector((0, 0, 0.095)), A + Vector((0, 0, 0.165)), 0.072, 10, r1=0.070, slot=SLOT_IRON)
    g.add_ellipsoid((A.x, A.y, 0.127), (0.067, 0.078, 0.067), segs=8, rings=3, slot=SLOT_IRON)
    g2 = Geo()
    g2.add_box((0.0, -0.040, 0.058), (0.128, 0.240, 0.113), slot=SLOT_IRON)
    g2.add_box((0.0, -0.178, 0.050), (0.110, 0.128, 0.083), slot=SLOT_IRON)
    g2.add_box((0.0, 0.070, 0.067), (0.121, 0.090, 0.118), slot=SLOT_IRON)
    g2.add_box((0.0, -0.095, 0.118), (0.131, 0.029, 0.020), slot=SLOT_IRON)
    g2.add_box((0.0, -0.140, 0.102), (0.118, 0.027, 0.018), slot=SLOT_IRON)
    g2.transform(Rot(rz=side * 8.0), (A.x, A.y, 0.0))
    g.merge(g2)
    # 膝下黑水滴 (M_Corrupt 灌缝黑水)
    g.add_ellipsoid((K.x, K.y - 0.062, K.z - 0.095), (0.014, 0.014, 0.034), segs=8, rings=3, slot=SLOT_CORRUPT)


def build_greaves(col, mats):
    g = Geo()
    _build_leg(g, LEG_L, 1)
    _build_leg(g, LEG_R, -1)
    return {"CaptainWarden_Greaves": make_object("CaptainWarden_Greaves", g, col, mats=mats)}


# ----------------------------------------------------------------------------- build: 静态主体
HELMET_FINS = [  # (center, radii, rx, rz_sweep) 每侧单支后掠水鳍
    ((0.152, 0.015, 1.985), (0.022, 0.115, 0.055), 28.0, 22.0),
]


def build_helmet(col, mats):
    g = Geo()
    dome = [(1.795, 0.133, 0.149, 0.000), (1.840, 0.140, 0.158, 0.000), (1.895, 0.139, 0.157, 0.000),
            (1.950, 0.130, 0.148, 0.000), (1.998, 0.109, 0.127, 0.000), (2.040, 0.070, 0.083, 0.000),
            (2.060, 0.024, 0.030, 0.000)]
    g.add_loft_ell(dome, segs=14, cx=0.0, cy=-0.004, slot=SLOT_IRON)
    brim = [(1.766, 0.136, 0.152, 0.000), (1.780, 0.154, 0.172, 0.007), (1.796, 0.158, 0.176, 0.009), (1.810, 0.140, 0.156, 0.000)]
    g.add_loft_ell(brim, segs=14, cx=0.0, cy=-0.004, slot=SLOT_IRON)
    g.add_ellipsoid((0.0, -0.079, 1.903), (0.120, 0.072, 0.109), segs=10, rings=4, slot=SLOT_IRON)
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.100, -0.045, 1.846), (0.051, 0.085, 0.082), segs=8, rings=3, slot=SLOT_IRON)
    for (rx_, ry_, rz_) in HELMET_RIVETS:
        g.add_ellipsoid((rx_, ry_, rz_), (0.011, 0.011, 0.011), segs=6, rings=2, slot=SLOT_IRON)
    # 鼻梁护条
    g.add_box((0.0, -0.158, 1.905), (0.032, 0.034, 0.198), rot=Rot(rx=-4.0), slot=SLOT_IRON)
    # 眼/口暗缝 (黑水下方另有颊甲滴水)
    g.add_box((0.057, -0.149, 1.944), (0.079, 0.025, 0.027), rot=Rot(rz=24.0), slot=SLOT_CORRUPT)
    g.add_box((-0.057, -0.149, 1.944), (0.079, 0.025, 0.027), rot=Rot(rz=-24.0), slot=SLOT_CORRUPT)
    g.add_box((0.0, -0.147, 1.854), (0.111, 0.025, 0.023), rot=Rot(rx=8.0), slot=SLOT_CORRUPT)
    # 盔顶青铜脊冠 + 后掠波峰尖
    crest = [(0.0, -0.133, 1.923), (0.0, -0.118, 1.976), (0.0, -0.079, 2.026), (0.0, -0.022, 2.058),
             (0.0, 0.040, 2.062), (0.0, 0.090, 2.035), (0.0, 0.126, 1.985), (0.0, 0.147, 1.925)]
    g.add_tube(crest, [0.016, 0.020, 0.022, 0.023, 0.023, 0.021, 0.019, 0.016], sides=5, slot=SLOT_IRON)
    g.add_spike((0.0, 0.085, 2.020), (0.0, 0.175, 2.088), 0.024, sides=4, slot=SLOT_IRON, shoulder=0.5)
    # 额心圆形潮汐徽记 (铜座 + 水蓝宝石)
    g.add_ellipsoid((0.0, -0.147, 1.994), (0.040, 0.016, 0.040), segs=10, rings=3, slot=SLOT_IRON)
    g.add_ellipsoid((0.0, -0.157, 1.994), (0.026, 0.014, 0.026), segs=8, rings=3, slot=SLOT_IRON)
    # 盔侧单支后掠水鳍 + 鳍座
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.128, -0.005, 1.935), (0.032, 0.046, 0.042), segs=8, rings=3, slot=SLOT_IRON)
        for (c0, r0, rx_, rz_) in HELMET_FINS:
            g.add_ellipsoid((s * c0[0], c0[1], c0[2]), r0, rot=Rot(rx=rx_, rz=-s * rz_), segs=8, rings=3, slot=SLOT_IRON)
    # 颊甲下缘黑水滴 (M_Corrupt 黑水)
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.085, -0.055, 1.792), (0.014, 0.020, 0.030), segs=8, rings=3, slot=SLOT_CORRUPT)
    return {"CaptainWarden_Helmet": make_object("CaptainWarden_Helmet", g, col, mats=mats)}


def build_cuirass(col, mats):
    g = Geo()
    main = [(1.110, 0.194, 0.145, 0.000), (1.185, 0.210, 0.165, -0.009), (1.280, 0.233, 0.181, -0.016),
            (1.385, 0.258, 0.195, -0.023), (1.485, 0.269, 0.202, -0.025), (1.575, 0.256, 0.184, -0.014),
            (1.640, 0.213, 0.154, 0.000), (1.695, 0.150, 0.122, 0.000)]
    g.add_loft_ell(main, segs=16, slot=SLOT_IRON)
    keel = [(0.0, -0.170, 1.168), (0.0, -0.198, 1.280), (0.0, -0.218, 1.385), (0.0, -0.218, 1.465), (0.0, -0.200, 1.575), (0.0, -0.155, 1.640)]
    g.add_tube(keel, [0.011, 0.014, 0.016, 0.012, 0.014, 0.010], sides=5, slot=SLOT_IRON)
    # 胸口圆形潮汐徽记: 铜圆盘 + 水蓝宝石 + 中心凸钉 + 4 铜钉
    g.add_cyl_between((0.0, -0.228, 1.495), (0.0, -0.260, 1.495), 0.090, 14, slot=SLOT_IRON)
    g.add_ellipsoid((0.0, -0.268, 1.495), (0.058, 0.022, 0.058), segs=12, rings=3, slot=SLOT_IRON)
    g.add_ellipsoid((0.0, -0.284, 1.495), (0.022, 0.012, 0.022), segs=8, rings=3, slot=SLOT_IRON)
    for (dx, dz) in ((0.078, 0.0), (-0.078, 0.0), (0.0, 0.078), (0.0, -0.078)):
        g.add_ellipsoid((dx, -0.262, 1.495 + dz), (0.012, 0.012, 0.012), segs=6, rings=2, slot=SLOT_IRON)
    # 腰带 + 圆形带扣
    belt = [(1.035, 0.208, 0.160, 0.0), (1.050, 0.222, 0.172, 0.0), (1.125, 0.222, 0.172, 0.0), (1.140, 0.206, 0.158, 0.0)]
    g.add_loft_ell(belt, segs=16, slot=SLOT_IRON)
    g.add_cyl_between((0.0, -0.170, 1.088), (0.0, -0.202, 1.088), 0.046, 12, slot=SLOT_IRON)
    g.add_ellipsoid((0.0, -0.208, 1.088), (0.028, 0.014, 0.028), segs=8, rings=3, slot=SLOT_IRON)
    # 裙甲 4 层
    lames = [
        [(0.985, 0.232, 0.187, 0.0), (0.995, 0.239, 0.192, 0.0), (1.055, 0.224, 0.177, 0.0), (1.070, 0.214, 0.168, 0.0)],
        [(0.915, 0.252, 0.204, 0.0), (0.925, 0.259, 0.210, 0.0), (0.990, 0.243, 0.196, 0.0), (1.000, 0.232, 0.186, 0.0)],
        [(0.848, 0.268, 0.218, 0.0), (0.858, 0.275, 0.224, 0.0), (0.922, 0.260, 0.211, 0.0), (0.930, 0.250, 0.202, 0.0)],
        [(0.780, 0.283, 0.232, 0.0), (0.790, 0.290, 0.238, 0.0), (0.855, 0.275, 0.224, 0.0), (0.862, 0.266, 0.216, 0.0)],
    ]
    for lm in lames:
        g.add_loft_ell(lm, segs=14, slot=SLOT_IRON)
    # 护颈 + 颈部黑水 (M_Corrupt 填满)
    gorget = [(1.615, 0.190, 0.158, 0.0), (1.655, 0.164, 0.136, 0.0), (1.700, 0.140, 0.116, 0.0), (1.755, 0.132, 0.110, 0.0)]
    g.add_loft_ell(gorget, segs=14, slot=SLOT_IRON)
    g.add_ellipsoid((0.0, 0.0, 1.745), (0.096, 0.083, 0.048), segs=10, rings=3, slot=SLOT_CORRUPT)
    g.add_cyl_between((0.0, 0.0, 1.750), (0.0, 0.0, 1.845), 0.068, 8, slot=SLOT_CORRUPT)
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.118, -0.086, 1.688), (0.011, 0.011, 0.011), segs=6, rings=2, slot=SLOT_IRON)
    # 铠甲缝隙灌满黑水: 裙甲下缘 4 滴 + 腰带下缘 2 条渗水缝 (M_Corrupt)
    g.add_ellipsoid((0.075, -0.205, 0.760), (0.014, 0.014, 0.036), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_ellipsoid((-0.095, -0.195, 0.754), (0.012, 0.012, 0.030), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_ellipsoid((0.195, -0.100, 0.768), (0.013, 0.013, 0.032), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_ellipsoid((-0.205, -0.060, 0.766), (0.012, 0.012, 0.028), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_ellipsoid((0.065, -0.182, 1.036), (0.050, 0.011, 0.013), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_ellipsoid((-0.085, -0.178, 1.036), (0.044, 0.011, 0.013), segs=8, rings=3, slot=SLOT_CORRUPT)
    return {"CaptainWarden_Cuirass": make_object("CaptainWarden_Cuirass", g, col, mats=mats)}


def build_pauldrons(col, mats):
    g = Geo()
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.325, 0.0, 1.635), (0.138, 0.192, 0.122), rot=Rot(ry=s * 14.0), segs=12, rings=4, slot=SLOT_IRON)
        g.add_ellipsoid((s * 0.372, 0.0, 1.548), (0.098, 0.180, 0.094), rot=Rot(ry=s * 30.0), segs=10, rings=3, slot=SLOT_IRON)
        g.add_ellipsoid((s * 0.392, 0.0, 1.472), (0.076, 0.162, 0.076), rot=Rot(ry=s * 42.0), segs=10, rings=3, slot=SLOT_IRON)
    for (rx_, ry_, rz_) in PAULDRON_RIVETS:
        g.add_ellipsoid((rx_, ry_, rz_), (0.010, 0.010, 0.010), segs=6, rings=2, slot=SLOT_IRON)
    return {"CaptainWarden_Pauldrons": make_object("CaptainWarden_Pauldrons", g, col, mats=mats)}


# ----------------------------------------------------------------------------- build: 可动件
def build_weapon(col, mats):
    """治水权杖 局部坐标系: 握点=原点, 杖身沿 +Z (竖直向上), 正面环面在 XZ; 世界 = PIVOT_WEAPON + R_WEAPON @ local"""
    g = Geo()
    # 杖尾铜尖 + 下铜箍
    g.add_cyl_between((0.0, 0.0, -0.985), (0.0, 0.0, -0.900), 0.016, 8, r1=0.032, slot=SLOT_IRON)
    g.add_cyl_between((0.0, 0.0, -0.900), (0.0, 0.0, -0.855), 0.032, 8, slot=SLOT_IRON)
    g.add_cyl_between((0.0, 0.0, -0.860), (0.0, 0.0, -0.790), 0.030, 8, r1=0.042, slot=SLOT_IRON)
    # 杖身
    g.add_cyl_between((0.0, 0.0, -0.800), (0.0, 0.0, 0.620), 0.027, 10, r1=0.025, slot=SLOT_IRON)
    # 握把皮缠
    g.add_cyl_between((0.0, 0.0, -0.095), (0.0, 0.0, 0.130), 0.031, 8, slot=SLOT_IRON)
    # 铜环 4 道
    for (z0, z1, rr) in ((-0.122, -0.090, 0.035), (0.128, 0.163, 0.035), (0.398, 0.438, 0.033), (0.572, 0.612, 0.033)):
        g.add_cyl_between((0.0, 0.0, z0), (0.0, 0.0, z1), rr, 10, slot=SLOT_IRON)
    # 杖首托座
    g.add_cyl_between((0.0, 0.0, 0.620), (0.0, 0.0, 0.700), 0.032, 10, r1=0.048, slot=SLOT_IRON)
    g.add_cyl_between((0.0, 0.0, 0.700), (0.0, 0.0, 0.735), 0.050, 10, r1=0.040, slot=SLOT_IRON)
    # 潮汐圆环 (XZ 平面, 中心 (0,0,0.855), R 0.115, 管半径 0.022)
    ring_pts = []
    for k in range(17):
        a = 2.0 * math.pi * k / 16.0
        ring_pts.append((0.115 * math.sin(a), 0.0, 0.855 + 0.115 * math.cos(a)))
    g.add_tube(ring_pts, 0.022, sides=5, slot=SLOT_IRON, twist=0.08)
    # 环心水蓝宝珠 + 上下连接短柱
    g.add_ellipsoid((0.0, -0.004, 0.855), (0.060, 0.056, 0.060), segs=10, rings=3, slot=SLOT_IRON)
    g.add_cyl_between((0.0, 0.0, 0.912), (0.0, 0.0, 0.952), 0.012, 6, slot=SLOT_IRON)
    g.add_cyl_between((0.0, 0.0, 0.758), (0.0, 0.0, 0.798), 0.012, 6, slot=SLOT_IRON)
    # 环顶 3 浪峰尖 + 环侧小浪鳍 2 + 托座侧鳍 2
    g.add_spike((0.0, 0.020, 0.962), (0.0, 0.045, 1.030), 0.018, sides=4, slot=SLOT_IRON)
    g.add_spike((0.050, 0.015, 0.950), (0.085, 0.030, 1.008), 0.014, sides=4, slot=SLOT_IRON)
    g.add_spike((-0.050, 0.015, 0.950), (-0.085, 0.030, 1.008), 0.014, sides=4, slot=SLOT_IRON)
    g.add_spike((0.042, 0.0, 0.705), (0.125, 0.0, 0.765), 0.016, sides=4, slot=SLOT_IRON)
    g.add_spike((-0.042, 0.0, 0.705), (-0.125, 0.0, 0.765), 0.016, sides=4, slot=SLOT_IRON)
    g.transform(R_WEAPON, PIVOT_WEAPON)
    return {P_WEAPON: make_object(P_WEAPON, g, col, origin=tuple(PIVOT_WEAPON), mats=mats)}


CAPE_W_NC, CAPE_W_NR = 7, 6
CAPE_W_BOT = [0.70, 0.75, 0.90, 0.84, 0.94, 0.86, 0.92]   # 每列下摆 z (左长右短, 参差撕裂的短水纹后摆)
CAPE_W_US = list(np.linspace(-1.0, 1.0, CAPE_W_NC))


def cape_zb_w(u):
    return float(np.interp(u, CAPE_W_US, CAPE_W_BOT))


def cape_point_w(u, t, zb):
    w = 0.335 + 0.130 * t + 0.012 * math.sin(math.pi * t)
    yc = 0.185 + 0.040 * t + 0.100 * (t ** 1.6)
    wrap = 0.070 * (1.0 - t) + 0.045 * t
    x = u * w
    y = yc - wrap * (u * u) + 0.025 * math.sin(math.pi * t * 0.9)
    z_top = 1.660 - 0.040 * u * u
    z = z_top + (zb - z_top) * t
    return (x, y, z)


def cape_surface_pt_w(u, t, zb, extra=0.030):
    w = 0.335 + 0.130 * t + 0.012 * math.sin(math.pi * t)
    yc = 0.185 + 0.040 * t + 0.100 * (t ** 1.6)
    wrap = 0.070 * (1.0 - t) + 0.045 * t
    x = u * w
    y = yc - wrap * (u * u) + 0.025 * math.sin(math.pi * t * 0.9) + extra
    z_top = 1.660 - 0.040 * u * u
    z = z_top + (zb - z_top) * t
    return (x, y, z)


CAPE_CLASPS = [(0.26, 0.132, 1.640), (-0.26, 0.132, 1.640)]


def build_cape(col, mats):
    g = Geo()
    nc, nr = CAPE_W_NC, CAPE_W_NR
    us = np.linspace(-1.0, 1.0, nc); ts = np.linspace(0.0, 1.0, nr)
    F = [[cape_point_w(float(us[j]), float(ts[i]), CAPE_W_BOT[j]) for j in range(nc)] for i in range(nr)]
    TH = 0.022
    verts = []
    for row in F: verts += list(row)
    for row in F: verts += [(p[0], p[1] + TH, p[2]) for p in row]
    def fi(i, j): return i * nc + j
    def bi(i, j): return nc * nr + i * nc + j
    faces = []
    for i in range(nr - 1):
        for j in range(nc - 1):
            faces.append((fi(i, j), fi(i, j + 1), fi(i + 1, j + 1), fi(i + 1, j)))
            faces.append((bi(i, j), bi(i + 1, j), bi(i + 1, j + 1), bi(i, j + 1)))
    for i in range(nr - 1):
        faces.append((fi(i, 0), fi(i + 1, 0), bi(i + 1, 0), bi(i, 0)))
        faces.append((fi(i, nc - 1), bi(i, nc - 1), bi(i + 1, nc - 1), fi(i + 1, nc - 1)))
    for j in range(nc - 1):
        faces.append((fi(0, j), bi(0, j), bi(0, j + 1), fi(0, j + 1)))
        faces.append((fi(nr - 1, j), fi(nr - 1, j + 1), bi(nr - 1, j + 1), bi(nr - 1, j)))
    g.add(verts, faces, SLOT_IRON)
    for (cx_, cy_, cz_) in CAPE_CLASPS:
        g.add_ellipsoid((cx_, cy_, cz_), (0.034, 0.030, 0.034), segs=8, rings=3, slot=SLOT_IRON)
    return {P_CAPE: make_object(P_CAPE, g, col, origin=tuple(PIVOT_CAPE), mats=mats)}


def build(cols, mats):
    col = cols[C_BODY]; objs = {}
    objs.update(build_helmet(col, mats))
    objs.update(build_cuirass(col, mats))
    objs.update(build_pauldrons(col, mats))
    objs.update(build_gauntlets(col, mats))
    objs.update(build_greaves(col, mats))
    objs.update(build_weapon(col, mats))
    objs.update(build_cape(col, mats))
    return objs


def build_overlay(cols, mats):
    """黯蚀痕迹覆盖层 (独立对象, 仅 M_Corrupt; Boss 战前显示, 击败后隐藏)"""
    col = cols[C_OV]; objs = {}
    g = Geo()
    tubes = [
        ([(0.235, -0.075, 1.615), (0.170, -0.185, 1.575), (0.085, -0.245, 1.535), (0.000, -0.292, 1.495),
          (-0.090, -0.255, 1.440), (-0.170, -0.170, 1.360), (-0.206, -0.116, 1.270), (-0.190, -0.100, 1.190)],
         [0.015, 0.026, 0.024, 0.028, 0.024, 0.020, 0.016, 0.010]),
        ([(0.205, 0.020, 1.700), (0.300, -0.100, 1.680), (0.400, -0.110, 1.610), (0.455, -0.050, 1.530), (0.445, 0.020, 1.470)],
         [0.013, 0.022, 0.024, 0.018, 0.010]),
        ([(-0.198, -0.106, 0.625), (-0.190, -0.116, 0.520), (-0.180, -0.100, 0.420), (-0.168, -0.076, 0.320), (-0.152, -0.056, 0.235)],
         [0.012, 0.022, 0.020, 0.014, 0.008]),
        ([(-0.215, -0.080, 1.100), (-0.120, -0.176, 1.090), (0.000, -0.196, 1.088), (0.100, -0.184, 1.100), (0.190, -0.100, 1.120)],
         [0.013, 0.022, 0.020, 0.016, 0.009]),
        ([(0.125, -0.050, 1.900), (0.150, -0.020, 1.960), (0.155, 0.030, 2.010)], [0.009, 0.015, 0.007]),
    ]
    for (pts, rr) in tubes:
        g.add_tube(pts, rr, sides=4, slot=SLOT_CORRUPT, twist=0.35)
    spikes = [((0.0, -0.292, 1.495), (0.0, -0.385, 1.520), 0.020),
              ((0.365, -0.118, 1.610), (0.455, -0.165, 1.690), 0.018),
              ((-0.190, -0.108, 0.625), (-0.235, -0.155, 0.700), 0.016),
              ((-0.120, -0.215, 1.420), (-0.175, -0.280, 1.470), 0.015),
              ((0.135, -0.030, 1.955), (0.175, -0.040, 2.035), 0.013)]
    for (b_, t_, r_) in spikes:
        g.add_spike(b_, t_, r_, sides=4, slot=SLOT_CORRUPT)
    objs[OV_ARMOR] = make_object(OV_ARMOR, g, col, mats=mats)

    g2 = Geo()
    def cpt(u, t, extra=0.030):
        return cape_surface_pt_w(u, t, cape_zb_w(u), extra)
    cape_tubes = [
        ([cpt(-0.30, 0.08), cpt(-0.24, 0.20), cpt(-0.14, 0.34), cpt(-0.18, 0.48), cpt(-0.10, 0.62)], [0.012, 0.024, 0.022, 0.016, 0.009]),
        ([cpt(0.24, 0.08), cpt(0.30, 0.22), cpt(0.22, 0.36), cpt(0.28, 0.50), cpt(0.34, 0.64)], [0.011, 0.022, 0.020, 0.014, 0.008]),
    ]
    for (pts, rr) in cape_tubes:
        g2.add_tube(pts, rr, sides=4, slot=SLOT_CORRUPT, twist=0.4)
    g2.add_spike(cpt(-0.14, 0.34, 0.020), cpt(-0.14, 0.34, 0.078), 0.015, sides=4, slot=SLOT_CORRUPT)
    g2.add_spike(cpt(0.26, 0.26, 0.020), cpt(0.28, 0.24, 0.072), 0.013, sides=4, slot=SLOT_CORRUPT)
    objs[OV_CAPE] = make_object(OV_CAPE, g2, col, mats=mats)
    return objs


# ----------------------------------------------------------------------------- anchors / collision
def build_anchors(cols, mats):
    c = CFG; col = cols[C_ANC]; pl = c["place"]; objs = {}
    roles = {"ANCHOR_weak_CaptainWarden": "weak_point", "ANCHOR_fx_skill_CaptainWarden": "skill_water_ring_fx",
             "ANCHOR_drop_orb_CaptainWarden": "drop_orb"}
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
    g = Geo(); R, H, segs = 0.55 / math.cos(math.pi / 8.0), 2.10, 8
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
    objs["COL_CaptainWarden"] = finish(make_object("COL_CaptainWarden", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs


def steel_paint(wco, nrm, fh, sd, zr, base_shift=0.0, rust_amt=0.30, front_gain=0.05, top_gain=0.10):
    n1 = vnoise(wco, 2.2, sd); n2 = vnoise(wco, 0.9, sd + 1)
    s_ = 0.86 + 0.10 * n1 + 0.05 * n2 + 0.06 * fh + top_gain * np.clip(nrm[:, 2], -1, 1) + front_gain * np.clip(-nrm[:, 1], -1, 1) + base_shift
    s_ = np.clip(s_, 0.34, 1.30)
    rgb = mixc(COL["steel_dark"], COL["steel"], (s_ - 0.42) / 0.50)
    hi = np.clip((s_ - 0.98) / 0.20, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["steel_light"][None, :] * hi
    rgb = warm_cool(rgb, s_)
    if rust_amt > 0:
        rn = 0.5 + 0.5 * vnoise(wco, (3.4, 3.4, 2.0), sd + 7)
        rmask = np.clip(rn - 0.56, 0, 1) * 3.0
        rmask *= (0.50 + 0.50 * (1.0 - S(zr, 0.25, 1.80)))
        rmask = np.clip(rmask * (0.75 + rust_amt), 0, 0.92)
        rc = mixc(COL["rust_dark"], COL["rust"], 0.35 + 0.45 * (0.5 + 0.5 * vnoise(wco, 5.5, sd + 8)))
        rgb = rgb * (1 - rmask[:, None]) + rc * rmask[:, None]
    return rgb


def bronze_paint(wco, fh, sd, light=0.0):
    n1 = vnoise(wco, 3.0, sd); n2 = vnoise(wco, 1.1, sd + 1)
    s_ = np.clip(0.86 + 0.10 * n1 + 0.08 * n2 + 0.07 * fh + light, 0.35, 1.28)
    rgb = mixc(COL["bronze_dark"], COL["bronze"], (s_ - 0.48) / 0.50)
    hi = np.clip((s_ - 1.0) / 0.20, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["bronze_light"][None, :] * hi
    return rgb


def leather_paint(wco, fh, sd):
    n1 = vnoise(wco, (2.0, 2.0, 6.0), sd)
    s_ = np.clip(0.88 + 0.12 * n1 + 0.06 * fh, 0.5, 1.25)
    rgb = mixc(COL["leather_dark"], COL["leather"], (s_ - 0.55) / 0.45)
    return rgb * (0.86 + 0.16 * s_)[:, None]


def void_paint(wco, sd):
    n = 0.5 + 0.5 * vnoise(wco, 6.0, sd)
    rgb = mixc(COL["void_dark"], COL["void_mid"], n * 0.8)
    return rgb * (0.85 + 0.25 * n)[:, None]


# ----------------------------------------------------------------------------- vertex color painting (水 · 治水官)
def water_steel_paint(wco, nrm, fh, sd, zr, base_shift=0.0, rust_amt=0.28, front_gain=0.05, top_gain=0.10, stain_amt=0.55):
    rgb = steel_paint(wco, nrm, fh, sd, zr, base_shift=base_shift, rust_amt=rust_amt, front_gain=front_gain, top_gain=top_gain)
    sn = 0.5 + 0.5 * vnoise(wco, (3.2, 3.2, 0.9), sd + 11)
    streak = np.clip(sn - 0.52, 0, 1) * 2.2 * (0.45 + 0.55 * (1.0 - S(zr, 0.1, 1.7)))
    streak = np.clip(streak * stain_amt, 0, 0.75)
    vc_ = mixc(COL["verdigris_dark"], COL["water_dark"], 0.5 + 0.4 * (0.5 + 0.5 * vnoise(wco, 5.0, sd + 12)))
    rgb = rgb * (1 - streak[:, None]) + vc_ * streak[:, None]
    hn = np.clip((0.5 + 0.5 * vnoise(wco, (5.0, 5.0, 2.0), sd + 13)) - 0.70, 0, 1) * 2.0
    rgb = rgb * (1 - 0.32 * hn[:, None]) + COL["verdigris"][None, :] * (0.32 * hn[:, None])
    return rgb


def water_paint(wco, fh, sd, light=0.0):
    n1 = vnoise(wco, 3.2, sd); n2 = vnoise(wco, 1.2, sd + 1)
    s_ = np.clip(0.92 + 0.10 * n1 + 0.06 * n2 + 0.05 * fh + light, 0.5, 1.28)
    rgb = mixc(COL["water_dark"], COL["water"], (s_ - 0.55) / 0.45)
    hi = np.clip((s_ - 0.98) / 0.18, 0, 1)[:, None]
    rgb = rgb * (1 - hi) + COL["water_light"][None, :] * hi
    return rgb


def blackwater_paint(wco, sd):
    n1 = 0.5 + 0.5 * vnoise(wco, 7.0, sd); n2 = 0.5 + 0.5 * vnoise(wco, 2.0, sd + 1)
    rgb = mixc(COL["blackwater_dark"], COL["blackwater"], 0.35 + 0.55 * n1)
    hi = np.clip((n2 - 0.62) / 0.30, 0, 1)[:, None] * 0.50
    rgb = rgb * (1 - hi) + COL["blackwater_hi"][None, :] * hi
    return rgb * (0.85 + 0.25 * n1)[:, None]


def paint_all(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]
        nl = A["nl"]; npoly = A["npoly"]
        mnames = [m.name if m else "" for m in me.materials]
        pm = np.array(mnames)[A["mat"]][A["lf"]] if mnames else np.array([""] * nl)
        sd = SEED + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[A["lf"]]
        xr = wco[:, 0] - cx; yr = wco[:, 1] - cy; zr = wco[:, 2] - zg
        lpts = np.stack([xr, yr, zr], axis=1)
        is_corrupt = (pm == "M_Corrupt")

        if name == "CaptainWarden_Helmet":
            rgb = water_steel_paint(wco, nrm, fh, sd, zr, base_shift=0.03, rust_amt=0.22, front_gain=0.07, top_gain=0.12, stain_amt=0.45)
            crest = (np.abs(xr) < 0.036) & (zr > 1.90) & (yr > -0.14)
            rgb[crest] = bronze_paint(wco[crest], fh[crest], sd + 3, light=0.05)
            peak = (np.abs(xr) < 0.075) & (yr > 0.085) & (zr > 2.00) & (~crest)
            if peak.any():
                rgb[peak] = bronze_paint(wco[peak], fh[peak], sd + 4, light=0.04)
                ptip = peak & (yr > 0.150) & (zr > 2.055)
                if ptip.any():
                    rgb[ptip] = rgb[ptip] * 0.45 + water_paint(wco[ptip], fh[ptip], sd + 5, light=0.06) * 0.80
            fin = (np.abs(xr) > 0.132) & (zr > 1.88) & (yr > 0.005) & (~crest) & (~peak)
            if fin.any():
                rgb[fin] = water_steel_paint(wco[fin], nrm[fin], fh[fin], sd + 2, zr[fin], base_shift=0.08, rust_amt=0.10, front_gain=0.02, top_gain=0.10, stain_amt=0.35)
                ftip = fin & (yr > 0.060) & (zr > 1.94)
                if ftip.any():
                    rgb[ftip] = rgb[ftip] * 0.40 + water_paint(wco[ftip], fh[ftip], sd + 6, light=0.05) * 0.85
            sock = near_any(lpts, HELMET_SOCKETS, 0.058)
            rgb[sock] = bronze_paint(wco[sock], fh[sock], sd + 7, light=0.02)
            rv = near_any(lpts, HELMET_RIVETS, 0.018)
            rgb[rv] = bronze_paint(wco[rv], fh[rv], sd + 4, light=0.10)
            mount = near_any(lpts, [(0.0, -0.147, 1.994)], 0.050)
            rgb[mount] = bronze_paint(wco[mount], fh[mount], sd + 8, light=0.06)
            gem = ellip_mask(lpts, (0.0, -0.157, 1.994), (0.032, 0.020, 0.032))
            rgb[gem] = water_paint(wco[gem], fh[gem], sd + 9, light=0.12)
            lowc = is_corrupt & (zr < 1.828)
            rgb[lowc] = blackwater_paint(wco[lowc], sd + 10)
            otherc = is_corrupt & (~lowc)
            rgb[otherc] = void_paint(wco[otherc], sd + 11)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "CaptainWarden_Cuirass":
            rgb = water_steel_paint(wco, nrm, fh, sd, zr, base_shift=0.02, rust_amt=0.24, front_gain=0.08, top_gain=0.10, stain_amt=0.65)
            belt = (zr > 1.032) & (zr < 1.142)
            rgb[belt] = bronze_paint(wco[belt], fh[belt], sd + 2, light=-0.05)
            rim = (zr > 0.772) & (zr < 0.792)
            rgb[rim] = bronze_paint(wco[rim], fh[rim], sd + 3, light=0.0)
            disc = ellip_mask(lpts, (0.0, -0.246, 1.495), (0.100, 0.060, 0.100)) & (yr < -0.214)
            rgb[disc] = bronze_paint(wco[disc], fh[disc], sd + 4, light=0.08)
            gem = ellip_mask(lpts, (0.0, -0.268, 1.495), (0.064, 0.034, 0.064))
            rgb[gem] = water_paint(wco[gem], fh[gem], sd + 5, light=0.05)
            boss = near_any(lpts, [(0.0, -0.284, 1.495)], 0.030)
            rgb[boss] = water_paint(wco[boss], fh[boss], sd + 6, light=0.16)
            studs = near_any(lpts, [(0.078, -0.262, 1.495), (-0.078, -0.262, 1.495), (0.0, -0.262, 1.573), (0.0, -0.262, 1.417)], 0.018)
            rgb[studs] = bronze_paint(wco[studs], fh[studs], sd + 7, light=0.12)
            bkd = ellip_mask(lpts, (0.0, -0.195, 1.088), (0.054, 0.046, 0.054)) & (yr < -0.158)
            rgb[bkd] = bronze_paint(wco[bkd], fh[bkd], sd + 8, light=0.06)
            bkg = ellip_mask(lpts, (0.0, -0.208, 1.088), (0.034, 0.024, 0.034))
            rgb[bkg] = water_paint(wco[bkg], fh[bkg], sd + 9, light=0.08)
            bkb = near_any(lpts, [(0.0, -0.214, 1.088)], 0.022)
            rgb[bkb] = water_paint(wco[bkb], fh[bkb], sd + 10, light=0.16)
            gor = (zr > 1.735) & (zr <= 1.772)
            rgb[gor] = bronze_paint(wco[gor], fh[gor], sd + 11, light=0.02)
            rv = near_any(lpts, [(0.118, -0.086, 1.688), (-0.118, -0.086, 1.688)], 0.018)
            rgb[rv] = bronze_paint(wco[rv], fh[rv], sd + 12, light=0.10)
            for z0, z1 in ((0.986, 1.004), (0.916, 0.934), (0.849, 0.866)):
                dark = (zr >= z0) & (zr < z1) & (~belt)
                rgb[dark] *= 0.72
            rgb[is_corrupt] = blackwater_paint(wco[is_corrupt], sd + 13)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "CaptainWarden_Pauldrons":
            rgb = water_steel_paint(wco, nrm, fh, sd, zr, base_shift=0.02, rust_amt=0.24, front_gain=0.04, top_gain=0.13, stain_amt=0.55)
            topf = S(zr, 1.52, 1.68)
            rgb = rgb * (0.88 + 0.16 * topf)[:, None]
            rw = np.clip((np.abs(xr) - 0.432) / 0.030, 0, 1) * 0.85
            bz = bronze_paint(wco, fh, sd + 2, light=0.02)
            rgb = rgb * (1 - rw[:, None]) + bz * rw[:, None]
            crestr = (zr > 1.715) & (np.abs(xr) > 0.240) & (np.abs(xr) < 0.420) & (np.abs(yr) < 0.170)
            if crestr.any():
                nab = 0.5 + 0.5 * vnoise(wco[crestr], 3.0, sd + 3)
                wc2 = mixc(COL["water_dark"], COL["water"], 0.35 + 0.45 * nab) * (0.82 + 0.22 * nab)[:, None]
                rgb[crestr] = wc2
                ends = crestr & (np.abs(yr) > 0.095)
                rgb[ends] = bronze_paint(wco[ends], fh[ends], sd + 4, light=0.08)
            rv = near_any(lpts, PAULDRON_RIVETS, 0.020)
            rgb[rv] = bronze_paint(wco[rv], fh[rv], sd + 5, light=0.12)
            rgb[is_corrupt] = blackwater_paint(wco[is_corrupt], sd + 11)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "CaptainWarden_Gauntlets":
            rgb = water_steel_paint(wco, nrm, fh, sd, zr, base_shift=0.02, rust_amt=0.26, front_gain=0.04, top_gain=0.08, stain_amt=0.60)
            elbows = [tuple(ARM_R["E"]), tuple(ARM_L["E"]),
                      (ARM_R["E"].x - 0.068, ARM_R["E"].y, ARM_R["E"].z), (ARM_L["E"].x + 0.068, ARM_L["E"].y, ARM_L["E"].z)]
            em = near_any(lpts, elbows, 0.104)
            rgb[em] = bronze_paint(wco[em], fh[em], sd + 2, light=0.02)
            wc = near_any(lpts, [tuple(ARM_R["W"]), tuple(ARM_L["W"])], 0.100)
            rgb[wc] = bronze_paint(wco[wc], fh[wc], sd + 3, light=0.04)
            hm = near_any(lpts, [tuple(ARM_R["H"]), tuple(ARM_L["H"])], 0.092) & (~wc) & (~em)
            rgb[hm] = rgb[hm] * 0.82 + COL["leather"][None, :] * 0.18
            kn_c = [(ARM_R["H"].x, ARM_R["H"].y - 0.046, ARM_R["H"].z + 0.009), (ARM_L["H"].x, ARM_L["H"].y - 0.046, ARM_L["H"].z + 0.009)]
            kn = near_any(lpts, kn_c, 0.058)
            rgb[kn] = bronze_paint(wco[kn], fh[kn], sd + 5, light=0.10)
            rgb[is_corrupt] = blackwater_paint(wco[is_corrupt], sd + 11)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "CaptainWarden_Greaves":
            rgb = water_steel_paint(wco, nrm, fh, sd, zr, base_shift=0.02, rust_amt=0.26, front_gain=0.05, top_gain=0.08, stain_amt=0.60)
            knees = [(LEG_L["K"].x, LEG_L["K"].y - 0.011, LEG_L["K"].z - 0.005), (LEG_R["K"].x, LEG_R["K"].y - 0.011, LEG_R["K"].z - 0.005),
                     (LEG_L["K"].x + 0.068, LEG_L["K"].y, LEG_L["K"].z), (LEG_R["K"].x - 0.068, LEG_R["K"].y, LEG_R["K"].z)]
            km = near_any(lpts, knees, 0.108)
            rgb[km] = bronze_paint(wco[km], fh[km], sd + 2, light=0.05)
            ac = near_any(lpts, [(LEG_L["A"].x, LEG_L["A"].y, 0.250), (LEG_R["A"].x, LEG_R["A"].y, 0.250)], 0.080)
            rgb[ac] = bronze_paint(wco[ac], fh[ac], sd + 3, light=0.02)
            foot = zr < 0.105
            rgb[foot] = rgb[foot] * 0.80
            sole = (zr < 0.032) & (nrm[:, 2] < -0.3)
            rgb[sole] = rgb[sole] * 0.45
            lame = (zr > 0.100) & (zr < 0.142) & (yr < 0.02) & (np.abs(np.abs(xr) - 0.195) < 0.095) & (np.clip(np.abs(nrm[:, 2]), 0, 1) > 0.3)
            rgb[lame] = rgb[lame] * 1.10 + COL["steel_light"][None, :] * 0.08
            rgb[is_corrupt] = blackwater_paint(wco[is_corrupt], sd + 11)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == P_WEAPON:
            rel = wco - np.array(Vector(pl) + PIVOT_WEAPON, dtype=np.float32)
            Rm = np.array(R_WEAPON, dtype=np.float32)
            lp_ = rel @ Rm
            lx, ly, lz = lp_[:, 0], lp_[:, 1], lp_[:, 2]
            rgb = bronze_paint(wco, fh, sd, light=0.03)
            shaft = ((lz > -0.790) & (lz <= -0.124)) | ((lz > 0.166) & (lz <= 0.397)) | ((lz > 0.441) & (lz <= 0.571))
            if shaft.any():
                rgb[shaft] = water_steel_paint(wco[shaft], nrm[shaft], fh[shaft], sd + 2, zr[shaft], base_shift=-0.26, rust_amt=0.25, front_gain=0.05, top_gain=0.10, stain_amt=0.88)
            grip = (lz > -0.090) & (lz <= 0.126)
            rgb[grip] = leather_paint(wco[grip], fh[grip], sd + 3)
            orb = ellip_mask(lp_, (0.0, -0.004, 0.855), (0.068, 0.064, 0.068))
            rgb[orb] = water_paint(wco[orb], fh[orb], sd + 4, light=0.10)
            oc = ellip_mask(lp_, (0.0, -0.050, 0.875), (0.030, 0.024, 0.030))
            rgb[oc] = water_paint(wco[oc], fh[oc], sd + 5, light=0.24)
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == P_CAPE:
            rel = wco - np.array(Vector(pl) + PIVOT_CAPE, dtype=np.float32)
            lx, ly, lz = rel[:, 0], rel[:, 1], rel[:, 2]
            zw = lz + 1.660
            ze = np.clip((1.660 - zw) / 0.84, 0.0, 1.0)
            w_est = 0.335 + 0.130 * ze + 0.012 * np.sin(np.pi * ze)
            uu = np.clip(lx / (w_est + 1e-4), -1.0, 1.0)
            fold = np.sin(uu * math.pi * 2.4 + 0.6 * np.sin(zw * 4.5))
            n1 = vnoise(wco, 1.8, sd); n2 = vnoise(wco, 4.5, sd + 1)
            s_ = np.clip(0.86 + 0.12 * n1 + 0.08 * fold + 0.05 * n2 + 0.05 * fh + 0.06 * np.clip(nrm[:, 1], -1, 1), 0.32, 1.28)
            rgb = mixc(COL["cloth_dark"], COL["cloth"], (s_ - 0.40) / 0.55)
            hi = np.clip((s_ - 0.96) / 0.20, 0, 1)[:, None]
            rgb = rgb * (1 - hi) + COL["cloth_light"][None, :] * hi
            band = ze < 0.10
            if band.any():
                nb = 0.5 + 0.5 * n1[band]
                bc = mixc(COL["water_dark"], COL["water"], 0.30 + 0.45 * nb) * (0.80 + 0.25 * s_[band])[:, None]
                rgb[band] = bc
            trim = (np.abs(uu) > 0.93) & (ze >= 0.10) & (ze < 0.86)
            if trim.any():
                tc_ = mixc(COL["water_dark"], COL["cloth"], 0.40 + 0.25 * (0.5 + 0.5 * n1[trim]))
                rgb[trim] = rgb[trim] * 0.45 + tc_ * 0.60
            stain = np.clip((0.5 + 0.5 * vnoise(wco, (2.4, 2.4, 1.4), sd + 5)) - 0.52, 0, 1) * 2.6 * (0.50 + 0.50 * ze)
            stain = np.clip(stain, 0, 0.88)
            rgb = rgb * (1 - 0.70 * stain[:, None]) + COL["cloth_stain"][None, :] * (0.70 * stain[:, None])
            fray = S(ze, 0.84, 1.0)
            fn = 0.5 + 0.5 * vnoise(wco, (4.0, 4.0, 7.0), sd + 6)
            fc = mixc(COL["cloth_light"], COL["cloth_fray"], fn)
            rgb = rgb * (1 - (0.50 * fray)[:, None]) + fc * (0.50 * fray)[:, None]
            cl_l = [(cx_ - PIVOT_CAPE.x, cy_ - PIVOT_CAPE.y, cz_ - PIVOT_CAPE.z) for (cx_, cy_, cz_) in CAPE_CLASPS]
            clm = near_any(rel, cl_l, 0.050)
            rgb[clm] = bronze_paint(wco[clm], fh[clm], sd + 7, light=0.08)
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        else:
            set_colors(ob, np.ones((nl, 3), dtype=np.float32) * 0.8)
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
        d2 = (pts[:, 0] - c[0]) ** 2 + (pts[:, 1] - c[1]) ** 2 + (pts[:, 2] - c[2]) ** 2
        m |= (d2 < radius * radius)
    return m


def ellip_mask(pts, center, radii):
    return (((pts[:, 0] - center[0]) / radii[0]) ** 2 + ((pts[:, 1] - center[1]) / radii[1]) ** 2 +
            ((pts[:, 2] - center[2]) / radii[2]) ** 2) < 1.0


def static_test(objs, ov_objs):
    print("\n=== 静态/可动检查 (原点/缩放/姿态) ===")
    pl = Vector(CFG["place"]); ok = True
    for name, ob in objs.items():
        if name == P_WEAPON: exp = PIVOT_WEAPON + pl
        elif name == P_CAPE: exp = PIVOT_CAPE + pl
        else: exp = pl
        dev = (Vector(ob.location) - Vector(exp)).length
        sc = ob.scale
        if dev > 1e-4 or max(abs(s - 1.0) for s in sc) > 1e-5:
            ok = False; print("  FAIL", name, "loc dev", dev, "scale", tuple(sc))
    for name, ob in ov_objs.items():
        if (Vector(ob.location) - pl).length > 1e-4 or max(abs(s - 1.0) for s in ob.scale) > 1e-5:
            ok = False; print("  FAIL overlay", name, tuple(ob.location))
    print("  主体 7 对象原点: 静态 5 个=地面中心; PART_Weapon=%s PART_Cape=%s; 覆盖层 2 个=地面中心; 缩放=1 -> %s" %
          (tuple(round(v, 3) for v in PIVOT_WEAPON), tuple(round(v, 3) for v in PIVOT_CAPE), "PASS" if ok else "FAIL"))
    return ok


def part_test(objs):
    print("\n=== 可动件轴心测试 (旋转/复位 5 姿态, 无 NaN/退化) ===")
    ok = True
    for name, axis, angs in ((P_WEAPON, 'X', (0, 18, -12)), (P_CAPE, 'X', (0, 12, -8))):
        ob = objs[name]; base = ob.rotation_euler.copy(); r0 = ob.data.vertices[0].co.copy()
        for a in angs:
            e = base.copy()
            if axis == 'X': e.x += math.radians(a)
            else: e.y += math.radians(a)
            ob.rotation_euler = e; bpy.context.view_layer.update()
            p = ob.matrix_world @ r0
            if not all(math.isfinite(v) for v in p): ok = False
        ob.rotation_euler = base; bpy.context.view_layer.update()
        print("  %s 绕 %s 旋转 %s 后复位 -> %s" % (name, axis, angs, "PASS" if ok else "FAIL"))
    return ok


# ----------------------------------------------------------------------------- preview rig & renders
def setup_preview_rig(scn):
    col = bpy.data.collections.new(CFG["rig_name"]); scn.collection.children.link(col)
    lp.add_suns(col, "studio")
    # 背面补光 (让披风/背部可读; 仅从背后照向 -Y, 不影响正面受光)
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
    print("\n=== 对象列表 (集合 Enemy_CaptainWarden, 阶段 A 静态网格) ===")
    total_tris = 0; part_tris = 0; rows = []; mats_used = set()
    for ob in col.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        if ob.name.startswith("PART_"): part_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-28s tris=%4d  z:[%6.2f,%6.2f]  mats=%-16s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(m.replace("M_", "") for m in obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    ov_tris = 0
    print("\n=== 黯蚀痕迹覆盖层 (集合 Enemy_CaptainWarden_Overlay_Corrupt, 独立对象, M_Corrupt) ===")
    for ob in ovcol.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); ov_tris += tr
        obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-28s tris=%4d  z:[%6.2f,%6.2f]  mats=%s  Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(obm), "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 主体包围盒 X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("主体+PART 三角面: %d (静态 %d + PART %d, 预算 %d-%d, 余量 %d) + 覆盖层 %d / %d | 网格对象 %d | 静态检查: %s | PART 测试: %s" %
          (total_tris, total_tris - part_tris, part_tris, c["budget_min"], c["budget_max"], c["budget_max"] - total_tris, ov_tris, c["overlay_budget"],
           len(rows), "PASS" if ok_static else "FAIL", "PASS" if ok_part else "FAIL"))
    print("本资产材质 %d 个: %s | 对象: 主体/PART %d + 覆盖层 %d + 锚点 %d + 碰撞 %d" %
          (len(mats_used), sorted(mats_used), len(rows), len(ov_objs), len(anchors), len(col_objs)))
    print("\n=== 锚点 (集合 Enemy_CaptainWarden_Anchors, Empty/Plain Axes, size %.1f) ===" % c["anchors_size"])
    for ob in bpy.data.collections[C_ANC].objects:
        print("  %-32s loc=(%.2f, %.2f, %.2f)  (相对地面中心: %.3f, %.3f, %.3f)  role=%s" %
              (ob.name, *ob.location, ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2], ob.get("anchor_role", "")))
    print("\n=== 碰撞代理 (集合 Enemy_CaptainWarden_Collision, 线框, 不渲染) ===")
    for ob in bpy.data.collections[C_COL].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("  %-24s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z))
    print("\n=== 规格对照 ===")
    def bbb(n):
        mn, mx = bbox_world(objs[n]); return mx - mn, mn, mx
    zb = pl[2]
    sz_p = bbb("CaptainWarden_Pauldrons")[0]
    sz_w = bbb(P_WEAPON)[0]
    sz_c = bbb(P_CAPE)[0]
    col_mn, col_mx = bbox_world(col_objs["COL_CaptainWarden"])
    body_mx_z = max(bbb(n)[2].z for n in objs if not n.startswith("PART_")) - zb
    spec = [
        ("整体高度 (盔顶/波峰)", 2.10, max(r[2].z for r in rows if not r[0].startswith("PART_")) - zb, 0.05),
        ("静态主体高度", 2.10, body_mx_z, 0.05),
        ("肩宽 (Pauldrons X)", 0.94, sz_p.x, 0.08),
        ("治水权杖高 (bbox Z)", 2.00, sz_w.z, 0.08),
        ("披风高 (bbox Z)", 0.95, sz_c.z, 0.08),
        ("碰撞高", 2.10, col_mx.z - col_mn.z, 0.03),
        ("碰撞直径 X", 1.10, col_mx.x - col_mn.x, 0.05),
    ]
    for label, tgt, val, tol in spec:
        dev = val - tgt; pct = dev / abs(tgt) * 100.0
        print("  %-24s 规格 %7.3f  实测 %8.3f  偏差 %+6.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= tol * 100 + 1e-6 else "CHECK"))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))


def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    scn = get_scene(); print("active scene:", scn.name)
    clean(); cols = get_collections(scn); mats = get_materials()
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
    prev_hr[rig_col.name] = False
    for cl in bpy.data.collections:
        if cl.name not in (C_BODY, C_OV, rig_col.name): cl.hide_render = True
    for o in col_objs.values(): o.hide_render = True
    col_ov = cols[C_OV]
    files = []
    std_views = [
        ("front", rel((0.0, -4.9, 1.18)), rel((0.0, 0.0, 1.05)), 55, (1024, 1024)),
        ("side", rel((-4.9, -0.30, 1.18)), rel((0.0, 0.0, 1.05)), 55, (1024, 1024)),
        ("three_quarter", rel((3.30, -3.60, 1.70)), rel((0.0, 0.0, 1.05)), 55, (1024, 1024)),
        ("back", rel((-2.80, 4.10, 1.65)), rel((0.0, 0.0, 1.05)), 55, (1024, 1024)),
    ]
    col_ov.hide_render = True
    for vname, loc, tgt, lens, res in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_clean_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    for vname, loc, tgt, lens, res in [
        ("detail_head", rel((1.05, -1.72, 2.03)), rel((0.0, -0.02, 1.90)), 88, (1024, 1024)),
        ("detail_cape", rel((-1.85, 2.15, 1.55)), rel((0.0, 0.25, 1.18)), 66, (1024, 1024)),
        ("detail_weapon", rel((-1.90, -2.40, 1.25)), rel((-0.44, -0.26, 1.02)), 62, (1024, 1024)),
        ("detail_emblem", rel((0.55, -1.55, 1.62)), rel((0.0, -0.20, 1.50)), 88, (1024, 1024)),
    ]:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    fv = c["far_view"]
    lp.flat_world(scn, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 1.15)), rel((0.0, 0.0, 1.05)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(scn)
    col_ov.hide_render = False
    for vname, loc, tgt, lens, res in std_views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_corrupt_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    for cl in bpy.data.collections:
        cl.hide_render = prev_hr.get(cl.name, False)
    files.append(lp.placed_terrain_shot(scn, cam, c["asset"], rel((4.4, -6.0, 3.1)), rel((0.0, 0.0, 1.1)), 44,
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

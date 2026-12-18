# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A（静态网格）· 空甲骑士 Knight（杂兵）
# 依据: 敌人与Boss建模需求.md §2.2 / 敌人建模交接说明.md / OPENGL_AI接入规范.md §0-§3
# 造型: 一套空的铠甲自己站起来, 持剑持盾, 慢而重; 高约 1.85m, 肩宽约 0.8m; 原点=地面中心, 正面朝 -Y, 缩放 1
# 静态主体 5: Knight_Helmet / Knight_Cuirass / Knight_Pauldrons / Knight_Gauntlets / Knight_Greaves
# 可动件 2: PART_Sword (原点=右握点) / PART_Shield (原点=左前臂臂轴, 可被风吹偏转)
# 碰撞 1: COL_Knight (八边棱柱近似胶囊 r0.5 x h1.9, 无材质不渲染)
# 锚点 3: ANCHOR_sword_tip (劈砍命中点) / ANCHOR_shield (盾心) / ANCHOR_weak (背部)
# 材质: M_Accent (铁/钢/青铜, 顶点色) + M_Corrupt (甲缝内空/黯蚀锈迹, 顶点色) —— 不新增材质
# 集合: Enemy_Knight / Enemy_Knight_Collision / Enemy_Knight_Anchors; 导出 export/Knight.glb (由 finalize_enemy_knight.py)
# 幂等: 重跑时先清掉本资产集合 + PreviewRig_Knight, 不触碰其它资产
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

SEED = 20261218
SLOT_IRON, SLOT_CORRUPT = 0, 1          # M_Accent / M_Corrupt

CFG = dict(
    enemy_id="Knight", asset="Knight", tag="空甲骑士 (杂兵)", round=1, seed=SEED,
    place=(0.0, -16.0, 10.0),                       # 主工程 Scene 内预览摆放 (麦溪村台地)
    collections=["Enemy_Knight", "Enemy_Knight_Collision", "Enemy_Knight_Anchors"],
    rig_name="PreviewRig_Knight",
    budget_min=3000, budget_max=5000,
    materials=dict(roughness=0.9, metallic=0.0),
    anchors_size=0.5,
    far_view=dict(distance=12.0, width=512, height=512, lens=62, sky="#BFD3EA"),
)

# ----------------------------------------------------------------------------- 姿态 / 轴心 / 锚点常量 (相对地面中心, 正面 -Y)
PIVOT_SWORD = Vector((-0.425, -0.235, 0.885))       # 右手握点 (PART_Sword 原点)
R_SWORD = Euler((math.radians(-7.5), math.radians(4.2), 0.0), 'XYZ').to_matrix()   # 剑身下垂略前倾外撇
SWORD_TIP_LOCAL = Vector((0.0, 0.0, -0.84))         # 局部剑尖

PIVOT_SHIELD = Vector((0.375, -0.200, 1.115))       # 左前臂臂轴中点 (PART_Shield 原点)
C_SHIELD = Vector((0.315, -0.375, 1.100))           # 盾牌中心
R_SHIELD = Euler((math.radians(-4.0), 0.0, math.radians(8.0)), 'XYZ').to_matrix()
SHIELD_LOCAL_BOSS = Vector((0.0, -0.070, 0.045))
SHIELD_FRONT_LOCAL = Vector((0.0, -0.100, 0.045))   # 盾心正面 (盾徽中心)

ARM_R = dict(S=Vector((-0.300, 0.000, 1.405)), E=Vector((-0.385, -0.050, 1.155)),
             W=Vector((-0.425, -0.195, 0.915)), H=Vector((-0.425, -0.235, 0.885)))
ARM_L = dict(S=Vector((0.300, 0.000, 1.405)), E=Vector((0.390, -0.085, 1.150)),
             W=Vector((0.360, -0.315, 1.092)), H=Vector((0.352, -0.355, 1.087)))
LEG_L = dict(H=Vector((0.135, 0.010, 0.925)), K=Vector((0.160, -0.020, 0.560)), A=Vector((0.175, -0.040, 0.105)))
LEG_R = dict(H=Vector((-0.135, 0.015, 0.925)), K=Vector((-0.165, 0.030, 0.560)), A=Vector((-0.178, 0.050, 0.105)))

HELMET_RIVETS = [(0.120, -0.020, 1.655), (-0.120, -0.020, 1.655), (0.116, 0.035, 1.695), (-0.116, 0.035, 1.695)]
PAULDRON_RIVETS = [(0.262, -0.132, 1.440), (-0.262, -0.132, 1.440),
                   (0.336, -0.108, 1.362), (-0.336, -0.108, 1.362),
                   (0.356, -0.088, 1.300), (-0.356, -0.088, 1.300)]

ANCHOR_DEFS = [
    ("ANCHOR_sword_tip", (-0.08, -0.92, 1.05)),                                     # 劈砍命中点 (身前)
    ("ANCHOR_shield", tuple(C_SHIELD + R_SHIELD @ SHIELD_FRONT_LOCAL)),             # 盾心 (挡判定)
    ("ANCHOR_weak", (0.0, 0.245, 1.22)),                                            # 背部弱点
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
        """椭圆截面放样: rings = [(z, rx, ry, yoff), ...] (自下而上), yoff 为截面中心 y 偏移 (负=向前)"""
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
        """旋转体: profile=[(r,z),...]"""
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


def Rot(rx=0.0, ry=0.0, rz=0.0):
    return Euler((math.radians(rx), math.radians(ry), math.radians(rz)), 'XYZ').to_matrix()


def hex2lin(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)


def S(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t)


PALETTE_HEX = dict(
    steel_light="#B4BCC8", steel="#7F8691", steel_dark="#51565F", steel_shadow="#343840",
    steel_blue="#54657A", steel_blue_dark="#2F3B4C",
    bronze="#B08A4A", bronze_light="#E6C67E", bronze_dark="#6E5527",
    rust="#7E4B2C", rust_dark="#472B1E", rust_light="#A1683A",
    leather="#3A2F26", leather_dark="#231C17",
    void_dark="#130F18", void_mid="#261D30", void_hi="#3A2C48",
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
    # 清掉可能的遗留预览对象/网格
    for nm in ("PreviewGround_Knight", "PreviewCam_Knight"):
        o = bpy.data.objects.get(nm)
        if o:
            d = o.data; bpy.data.objects.remove(o, do_unlink=True)
            if d and d.users == 0 and isinstance(d, bpy.types.Mesh): bpy.data.meshes.remove(d)


def get_scene():
    scn = bpy.data.scenes.get("Scene") or bpy.context.scene
    try:
        bpy.context.window.scene = scn
    except Exception as e:
        print("window.scene:", e)
    return scn


def get_collections(scn):
    cols = {}
    for cname in CFG["collections"]:
        col = bpy.data.collections.get(cname)
        if col is None:
            col = bpy.data.collections.new(cname)
            scn.collection.children.link(col)
        cols[cname] = col
    return cols


def make_material(name):
    m = bpy.data.materials.get(name)
    if m is not None:
        return m                      # 复用已有共享材质, 不改动其节点 (M_Corrupt 的 alpha 链接供其它场景薄雾使用)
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


def bevel_mesh(me, width, angle_deg=30.0):
    bm = bmesh.new(); bm.from_mesh(me)
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(angle_deg)]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=width, offset_type='OFFSET', segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
    bm.to_mesh(me); bm.free(); me.update()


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


def make_object(name, geo, col, origin=(0.0, 0.0, 0.0), mats=None, bevel=0.0, recalc=True):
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
def build_helmet(col, mats):
    g = Geo()
    # 头盔穹顶 (萨莱特/巴布特式)
    dome = [(1.600, 0.118, 0.132, 0.000), (1.632, 0.124, 0.140, 0.000), (1.680, 0.123, 0.139, 0.000),
            (1.728, 0.115, 0.131, 0.000), (1.772, 0.096, 0.112, 0.000), (1.806, 0.060, 0.072, 0.000),
            (1.820, 0.020, 0.026, 0.000)]
    g.add_loft_ell(dome, segs=14, cx=0.0, cy=-0.004, slot=SLOT_IRON)
    # 帽檐/护颈外翻环
    brim = [(1.578, 0.120, 0.134, 0.000), (1.590, 0.136, 0.152, 0.006), (1.604, 0.140, 0.156, 0.008), (1.616, 0.124, 0.138, 0.000)]
    g.add_loft_ell(brim, segs=14, cx=0.0, cy=-0.004, slot=SLOT_IRON)
    # 面甲
    g.add_ellipsoid((0.0, -0.070, 1.686), (0.106, 0.064, 0.096), segs=10, rings=4, slot=SLOT_IRON)
    # 护颊
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.088, -0.040, 1.636), (0.045, 0.075, 0.072), segs=8, rings=3, slot=SLOT_IRON)
        for (rx, ry, rz) in HELMET_RIVETS:
            if rx * s > 0:
                g.add_ellipsoid((rx, ry, rz), (0.010, 0.010, 0.010), segs=6, rings=2, slot=SLOT_IRON)
    # 鼻梁护条
    g.add_box((0.0, -0.140, 1.688), (0.028, 0.030, 0.175), rot=Rot(rx=-4.0), slot=SLOT_IRON)
    # 眼部/口部暗缝 (M_Corrupt 空腔)
    g.add_box((0.050, -0.132, 1.722), (0.070, 0.022, 0.024), rot=Rot(rz=24.0), slot=SLOT_CORRUPT)
    g.add_box((-0.050, -0.132, 1.722), (0.070, 0.022, 0.024), rot=Rot(rz=-24.0), slot=SLOT_CORRUPT)
    g.add_box((0.0, -0.130, 1.642), (0.098, 0.022, 0.020), rot=Rot(rx=8.0), slot=SLOT_CORRUPT)
    # 盔顶青铜脊冠 (眉→顶→后)
    crest = [(0.0, -0.118, 1.705), (0.0, -0.105, 1.752), (0.0, -0.070, 1.796), (0.0, -0.020, 1.826),
             (0.0, 0.035, 1.830), (0.0, 0.080, 1.806), (0.0, 0.112, 1.762), (0.0, 0.130, 1.706)]
    g.add_tube(crest, [0.014, 0.018, 0.020, 0.021, 0.021, 0.019, 0.017, 0.014], sides=5, slot=SLOT_IRON)
    return {"Knight_Helmet": make_object("Knight_Helmet", g, col, mats=mats, bevel=0.0)}


def build_cuirass(col, mats):
    g = Geo()
    # 胸甲/背甲主壳
    main = [(0.985, 0.172, 0.128, 0.000), (1.050, 0.186, 0.146, -0.008), (1.130, 0.206, 0.160, -0.014),
            (1.220, 0.228, 0.172, -0.020), (1.310, 0.238, 0.178, -0.022), (1.385, 0.226, 0.162, -0.012),
            (1.440, 0.188, 0.136, 0.000), (1.475, 0.132, 0.108, 0.000)]
    g.add_loft_ell(main, segs=16, slot=SLOT_IRON)
    # 胸前中脊
    keel = [(0.0, -0.156, 1.035), (0.0, -0.176, 1.130), (0.0, -0.194, 1.220), (0.0, -0.202, 1.310), (0.0, -0.176, 1.385)]
    g.add_tube(keel, [0.010, 0.014, 0.016, 0.015, 0.010], sides=5, slot=SLOT_IRON)
    # 胸口徽记 (菱形铜牌 + 中心凸钉)
    g.add_box((0.0, -0.212, 1.305), (0.078, 0.026, 0.078), rot=Rot(ry=45.0), slot=SLOT_IRON)
    g.add_ellipsoid((0.0, -0.228, 1.305), (0.026, 0.016, 0.026), segs=8, rings=3, slot=SLOT_IRON)
    # 腰带 + 带扣
    belt = [(0.905, 0.184, 0.142, 0.0), (0.918, 0.196, 0.152, 0.0), (0.985, 0.196, 0.152, 0.0), (0.998, 0.182, 0.140, 0.0)]
    g.add_loft_ell(belt, segs=16, slot=SLOT_IRON)
    g.add_box((0.0, -0.160, 0.952), (0.085, 0.030, 0.075), slot=SLOT_IRON)
    g.add_ellipsoid((0.0, -0.178, 0.952), (0.022, 0.014, 0.022), segs=8, rings=2, slot=SLOT_IRON)
    # 裙甲三层
    lames = [
        [(0.890, 0.206, 0.166, 0.0), (0.900, 0.212, 0.170, 0.0), (0.965, 0.198, 0.156, 0.0), (0.975, 0.190, 0.148, 0.0)],
        [(0.825, 0.226, 0.184, 0.0), (0.835, 0.232, 0.189, 0.0), (0.892, 0.214, 0.172, 0.0), (0.900, 0.205, 0.164, 0.0)],
        [(0.760, 0.244, 0.202, 0.0), (0.770, 0.250, 0.207, 0.0), (0.826, 0.234, 0.191, 0.0), (0.832, 0.225, 0.183, 0.0)],
    ]
    for lm in lames:
        g.add_loft_ell(lm, segs=16, slot=SLOT_IRON)
    # 护颈 (gorget) + 颈部空腔 (M_Corrupt) + 颈部暗柱
    gorget = [(1.435, 0.176, 0.146, 0.0), (1.470, 0.150, 0.124, 0.0), (1.510, 0.126, 0.106, 0.0), (1.560, 0.118, 0.100, 0.0)]
    g.add_loft_ell(gorget, segs=14, slot=SLOT_IRON)
    g.add_ellipsoid((0.0, 0.0, 1.545), (0.088, 0.076, 0.045), segs=10, rings=3, slot=SLOT_CORRUPT)
    g.add_cyl_between((0.0, 0.0, 1.550), (0.0, 0.0, 1.635), 0.062, 8, slot=SLOT_CORRUPT)
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.105, -0.075, 1.495), (0.012, 0.012, 0.012), segs=6, rings=2, slot=SLOT_IRON)
    return {"Knight_Cuirass": make_object("Knight_Cuirass", g, col, mats=mats, bevel=0.0)}


def build_pauldrons(col, mats):
    g = Geo()
    for s in (-1, 1):
        g.add_ellipsoid((s * 0.285, 0.0, 1.445), (0.120, 0.168, 0.108), rot=Rot(ry=s * 14.0), segs=12, rings=4, slot=SLOT_IRON)
        g.add_ellipsoid((s * 0.326, 0.0, 1.372), (0.086, 0.158, 0.082), rot=Rot(ry=s * 30.0), segs=10, rings=3, slot=SLOT_IRON)
        g.add_ellipsoid((s * 0.344, 0.0, 1.305), (0.066, 0.142, 0.066), rot=Rot(ry=s * 42.0), segs=10, rings=3, slot=SLOT_IRON)
    for (rx, ry, rz) in PAULDRON_RIVETS:
        g.add_ellipsoid((rx, ry, rz), (0.010, 0.010, 0.010), segs=6, rings=2, slot=SLOT_IRON)
    return {"Knight_Pauldrons": make_object("Knight_Pauldrons", g, col, mats=mats, bevel=0.0)}


def _build_arm(g, arm, side):
    Sx, E, W, H = arm["S"], arm["E"], arm["W"], arm["H"]
    # 肩关节暗腔
    g.add_ellipsoid((Sx.x * 1.015, Sx.y, Sx.z), (0.060, 0.068, 0.060), segs=8, rings=3, slot=SLOT_CORRUPT)
    # 上臂甲
    g.add_cyl_between(Sx, E, 0.060, 8, r1=0.050, slot=SLOT_IRON)
    # 肘甲 + 肘翼
    g.add_ellipsoid(E, (0.072, 0.082, 0.076), segs=8, rings=3, slot=SLOT_IRON)
    g.add_ellipsoid((E.x + side * 0.060, E.y, E.z), (0.020, 0.050, 0.056), segs=8, rings=3, slot=SLOT_IRON)
    # 前臂甲
    d = (W - E).normalized()
    g.add_cyl_between(E, W, 0.056, 8, r1=0.049, slot=SLOT_IRON)
    # 腕口
    g.add_cyl_between(W - d * 0.045, W + d * 0.015, 0.060, 8, r1=0.053, slot=SLOT_IRON)
    # 手甲
    g.add_ellipsoid(H, (0.050, 0.062, 0.068), rot=Rot(rx=-10.0), segs=8, rings=3, slot=SLOT_IRON)
    # 指节护板 (右/左手都加)
    g.add_box((H.x, H.y - 0.040, H.z + 0.008), (0.078, 0.050, 0.022), rot=Rot(rx=-30.0), slot=SLOT_IRON)


def build_gauntlets(col, mats):
    g = Geo()
    _build_arm(g, ARM_R, -1)
    _build_arm(g, ARM_L, 1)
    return {"Knight_Gauntlets": make_object("Knight_Gauntlets", g, col, mats=mats, bevel=0.0)}


def _build_leg(g, leg, side):
    H, K, A = leg["H"], leg["K"], leg["A"]
    # 大腿甲 (cuisse)
    knee_dir = (H - K).normalized()
    g.add_cyl_between(H, K + knee_dir * 0.085, 0.088, 10, r1=0.070, slot=SLOT_IRON)
    # 膝部暗腔 + 膝甲 + 膝翼
    g.add_ellipsoid(K, (0.052, 0.056, 0.052), segs=8, rings=3, slot=SLOT_CORRUPT)
    g.add_ellipsoid((K.x, K.y - 0.010, K.z), (0.075, 0.088, 0.082), segs=10, rings=3, slot=SLOT_IRON)
    g.add_ellipsoid((K.x + side * 0.060, K.y, K.z), (0.018, 0.046, 0.050), segs=8, rings=3, slot=SLOT_IRON)
    # 胫甲 (小腿肚 + 收踝两段)
    shin_dir = (A - K).normalized()
    p_top = K + shin_dir * 0.060
    p_mid = K + (A - K) * 0.52
    g.add_cyl_between(p_top, p_mid, 0.066, 10, r1=0.079, slot=SLOT_IRON)
    g.add_cyl_between(p_mid, A + Vector((0, 0, 0.100)), 0.079, 10, r1=0.052, slot=SLOT_IRON)
    # 踝口铜箍
    g.add_cyl_between(A + Vector((0, 0, 0.085)), A + Vector((0, 0, 0.145)), 0.064, 10, r1=0.062, slot=SLOT_IRON)
    # 踝关节 + 铁靴 (三块盒 + 两道靴面甲片, 脚尖略外八)
    g.add_ellipsoid((A.x, A.y, 0.115), (0.060, 0.070, 0.060), segs=8, rings=3, slot=SLOT_IRON)
    g2 = Geo()
    g2.add_box((0.0, -0.035, 0.052), (0.115, 0.215, 0.100), slot=SLOT_IRON)
    g2.add_box((0.0, -0.160, 0.045), (0.098, 0.115, 0.074), slot=SLOT_IRON)
    g2.add_box((0.0, 0.062, 0.060), (0.108, 0.080, 0.105), slot=SLOT_IRON)
    g2.add_box((0.0, -0.085, 0.105), (0.118, 0.026, 0.018), slot=SLOT_IRON)
    g2.add_box((0.0, -0.125, 0.091), (0.106, 0.024, 0.016), slot=SLOT_IRON)
    g2.transform(Rot(rz=side * 8.0), (A.x, A.y, 0.0))
    g.merge(g2)


def build_greaves(col, mats):
    g = Geo()
    _build_leg(g, LEG_L, 1)
    _build_leg(g, LEG_R, -1)
    return {"Knight_Greaves": make_object("Knight_Greaves", g, col, mats=mats, bevel=0.0)}


# ----------------------------------------------------------------------------- build: 可动件
def build_sword(col, mats):
    """局部坐标系: 握点=原点, 剑身沿 -Z, 宽度沿 X, 厚度沿 Y; 世界 = PIVOT_SWORD + R_SWORD @ local"""
    g = Geo()
    # 握柄 (皮缠)
    g.add_cyl_between((0.0, 0.0, -0.035), (0.0, 0.0, 0.105), 0.0215, 8, slot=SLOT_IRON)
    # 柄端铜箍
    g.add_cyl_between((0.0, 0.0, -0.036), (0.0, 0.0, -0.012), 0.0255, 8, slot=SLOT_IRON)
    g.add_cyl_between((0.0, 0.0, 0.082), (0.0, 0.0, 0.102), 0.0255, 8, slot=SLOT_IRON)
    # 剑首 (配重球)
    g.add_ellipsoid((0.0, 0.0, 0.118), (0.038, 0.038, 0.044), segs=8, rings=3, slot=SLOT_IRON)
    # 十字护手 + 两端饰头 + 护手中心凸钉
    g.add_box((0.0, 0.0, -0.058), (0.270, 0.050, 0.048), slot=SLOT_IRON)
    for sx in (-1, 1):
        g.add_box((sx * 0.150, 0.0, -0.058), (0.036, 0.064, 0.064), slot=SLOT_IRON)
    g.add_ellipsoid((0.0, 0.0, -0.058), (0.030, 0.036, 0.036), segs=8, rings=3, slot=SLOT_IRON)
    # 剑身: 菱形截面, 渐收至剑尖
    stations = [(-0.082, 0.040, 0.014), (-0.110, 0.052, 0.016), (-0.160, 0.049, 0.015),
                (-0.420, 0.042, 0.012), (-0.640, 0.034, 0.010), (-0.780, 0.022, 0.007), (-0.840, 0.0015, 0.001)]
    verts = []; faces = []
    for (z, w, t) in stations:
        verts += [(w, 0.0, z), (0.0, t, z), (-w, 0.0, z), (0.0, -t, z)]
    nr = len(stations)
    for k in range(nr - 1):
        a = k * 4; b = (k + 1) * 4
        for i in range(4):
            j = (i + 1) % 4
            faces.append((a + i, a + j, b + j, b + i))
    faces.append((0, 1, 2, 3))
    faces.append(((nr - 1) * 4, (nr - 1) * 4 + 1, (nr - 1) * 4 + 2, (nr - 1) * 4 + 3))
    g.add(verts, faces, SLOT_IRON)
    # 变换到世界姿态
    g.transform(R_SWORD, PIVOT_SWORD)
    return {"PART_Sword": make_object("PART_Sword", g, col, origin=tuple(PIVOT_SWORD), mats=mats, bevel=0.0)}


SHIELD_OUTLINE_T = [0.0, 0.10, 0.24, 0.42, 0.60, 0.76, 0.88, 1.0]
SHIELD_OUTLINE_W = [0.022, 0.085, 0.150, 0.198, 0.228, 0.246, 0.250, 0.250]


def _shield_half_w(t):
    return float(np.interp(t, SHIELD_OUTLINE_T, SHIELD_OUTLINE_W))


def _shield_front_y(u, t):
    bulge = 0.055 * (max(math.sin(math.pi * t), 0.0) ** 0.65)
    return -bulge * (1.0 - 0.88 * u * u) - 0.004


def _shield_z(t):
    return -0.36 + 0.74 * t


def build_shield(col, mats):
    """局部坐标系: 盾心=原点, 正面朝 -Y, Z 上, X 右; 世界 = C_SHIELD + R_SHIELD @ local"""
    g = Geo()
    nc, nr = 7, 9
    us = np.linspace(-1.0, 1.0, nc)
    ts = np.linspace(0.0, 1.0, nr)
    F = [[(float(u * _shield_half_w(t)), _shield_front_y(u, t), _shield_z(t)) for u in us] for t in ts]
    TH = 0.026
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
    for i in range(nr - 1):                                # 左/右边缘
        faces.append((fi(i, 0), fi(i + 1, 0), bi(i + 1, 0), bi(i, 0)))
        faces.append((fi(i, nc - 1), bi(i, nc - 1), bi(i + 1, nc - 1), fi(i + 1, nc - 1)))
    for j in range(nc - 1):                                # 底/顶边缘
        faces.append((fi(0, j), bi(0, j), bi(0, j + 1), fi(0, j + 1)))
        faces.append((fi(nr - 1, j), fi(nr - 1, j + 1), bi(nr - 1, j + 1), bi(nr - 1, j)))
    g.add(verts, faces, SLOT_IRON)
    # 中脊 (青铜)
    spine_t = [0.03, 0.16, 0.32, 0.50, 0.68, 0.84, 0.98]
    spine = [(0.0, _shield_front_y(0.0, t) - 0.010, _shield_z(t)) for t in spine_t]
    g.add_tube(spine, [0.013, 0.018, 0.021, 0.022, 0.021, 0.018, 0.013], sides=6, slot=SLOT_IRON)
    # 周圈包边 (青铜管沿轮廓)
    rim = []
    rim.append((0.0, _shield_front_y(0.0, 0.0) - 0.010, _shield_z(0.0) - 0.004))
    for t in (0.12, 0.28, 0.44, 0.60, 0.76, 0.90, 1.0):
        rim.append((_shield_half_w(t), _shield_front_y(1.0, t) - 0.008, _shield_z(t)))
    for u in (0.62, 0.0, -0.62):
        rim.append((u * _shield_half_w(1.0), _shield_front_y(u, 1.0) - 0.008, _shield_z(1.0) + 0.002))
    for t in (0.90, 0.76, 0.60, 0.44, 0.28, 0.12):
        rim.append((-_shield_half_w(t), _shield_front_y(-1.0, t) - 0.008, _shield_z(t)))
    rim.append((0.0, _shield_front_y(0.0, 0.0) - 0.010, _shield_z(0.0) - 0.004))
    g.add_tube(rim, 0.0155, sides=5, slot=SLOT_IRON, twist=0.12)
    # 盾心凸圆 (盾徽)
    g.add_ellipsoid(tuple(SHIELD_LOCAL_BOSS), (0.062, 0.036, 0.062), segs=10, rings=3, slot=SLOT_IRON)
    # 盾面铆钉 4 颗
    for (u, t) in ((0.58, 0.76), (-0.58, 0.76), (0.52, 0.33), (-0.52, 0.33)):
        x = u * _shield_half_w(t); y = _shield_front_y(u, t) - 0.006; z = _shield_z(t)
        g.add_ellipsoid((x, y, z), (0.012, 0.010, 0.012), segs=6, rings=2, slot=SLOT_IRON)
    # 盾背握带 (两条皮带)
    for zc in (0.14, -0.03):
        g.add_box((0.0, 0.036, zc), (0.21, 0.022, 0.042), slot=SLOT_IRON)
    g.add_box((0.0, 0.050, 0.055), (0.046, 0.030, 0.26), slot=SLOT_IRON)
    # 变换到姿态
    g.transform(R_SHIELD, C_SHIELD)
    return {"PART_Shield": make_object("PART_Shield", g, col, origin=tuple(PIVOT_SHIELD), mats=mats, bevel=0.0)}


def build(cols, mats):
    col = cols["Enemy_Knight"]; objs = {}
    objs.update(build_helmet(col, mats))
    objs.update(build_cuirass(col, mats))
    objs.update(build_pauldrons(col, mats))
    objs.update(build_gauntlets(col, mats))
    objs.update(build_greaves(col, mats))
    objs.update(build_sword(col, mats))
    objs.update(build_shield(col, mats))
    return objs


# ----------------------------------------------------------------------------- vertex color painting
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
        rmask *= (0.50 + 0.50 * (1.0 - S(zr, 0.25, 1.65)))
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


def near_any(pts, centers, radius):
    m = np.zeros(len(pts), dtype=bool)
    for c in centers:
        d2 = (pts[:, 0] - c[0]) ** 2 + (pts[:, 1] - c[1]) ** 2 + (pts[:, 2] - c[2]) ** 2
        m |= (d2 < radius * radius)
    return m


def paint_all(objs):
    c = CFG; pl = c["place"]; cx, cy, zg = pl
    for name, ob in objs.items():
        me = ob.data; A = loop_arrays(me); loc = np.array(ob.location, dtype=np.float32)
        wco = A["vco"][A["lv"]] + loc; nrm = A["nrm"][A["lf"]]; area = A["area"][A["lf"]]
        nl = A["nl"]; npoly = A["npoly"]
        mnames = [m.name if m else "" for m in me.materials]
        pm = np.array(mnames)[A["mat"]][A["lf"]] if mnames else np.array([""] * nl)
        sd = SEED + sum(ord(ch) for ch in name)
        fh = facet_rng(npoly, sd % 5000 + 911)[A["lf"]]
        xr = wco[:, 0] - cx; yr = wco[:, 1] - cy; zr = wco[:, 2] - zg
        lpts = np.stack([xr, yr, zr], axis=1)
        is_corrupt = (pm == "M_Corrupt")

        if name == "Knight_Helmet":
            rgb = steel_paint(wco, nrm, fh, sd, zr, base_shift=0.03, rust_amt=0.22, front_gain=0.07, top_gain=0.12)
            # 青铜脊冠
            crest = (np.abs(xr) < 0.032) & (zr > 1.70) & (yr > -0.121)
            rgb[crest] = bronze_paint(wco[crest], fh[crest], sd + 3, light=0.05)
            # 铆钉
            rv = near_any(lpts, HELMET_RIVETS, 0.020)
            rgb[rv] = bronze_paint(wco[rv], fh[rv], sd + 4, light=0.10)
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Knight_Cuirass":
            rgb = steel_paint(wco, nrm, fh, sd, zr, base_shift=0.02, rust_amt=0.30, front_gain=0.08, top_gain=0.10)
            # 腰带 + 带扣 + 裙甲底缘 青铜
            belt = (zr > 0.902) & (zr < 1.000)
            rgb[belt] = bronze_paint(wco[belt], fh[belt], sd + 2, light=-0.05)
            rim = (zr > 0.752) & (zr < 0.778)
            rgb[rim] = bronze_paint(wco[rim], fh[rim], sd + 3, light=0.0)
            # 胸口菱形徽记 + 凸钉
            sig = (np.abs(xr) < 0.075) & (yr < -0.185) & (zr > 1.250) & (zr < 1.360)
            rgb[sig] = bronze_paint(wco[sig], fh[sig], sd + 4, light=0.10)
            # 护颈上缘青铜
            gor = (zr > 1.535) & (zr <= 1.575)
            rgb[gor] = bronze_paint(wco[gor], fh[gor], sd + 5, light=0.02)
            # 护颈铆钉
            rv = near_any(lpts, [(0.105, -0.075, 1.495), (-0.105, -0.075, 1.495)], 0.020)
            rgb[rv] = bronze_paint(wco[rv], fh[rv], sd + 6, light=0.10)
            # 裙甲层间阴影 (每层下缘压暗)
            for z0, z1 in ((0.868, 0.892), (0.803, 0.827), (0.740, 0.762)):
                dark = (zr >= z0) & (zr < z1) & (~belt)
                rgb[dark] *= 0.72
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Knight_Pauldrons":
            rgb = steel_paint(wco, nrm, fh, sd, zr, base_shift=0.02, rust_amt=0.28, front_gain=0.04, top_gain=0.13)
            topf = S(zr, 1.34, 1.50)
            rgb = rgb * (0.88 + 0.16 * topf)[:, None]
            # 外层镶铜边
            rw = np.clip((np.abs(xr) - 0.390) / 0.022, 0, 1) * 0.80
            bz = bronze_paint(wco, fh, sd + 2, light=0.02)
            rgb = rgb * (1 - rw[:, None]) + bz * rw[:, None]
            rv = near_any(lpts, PAULDRON_RIVETS, 0.022)
            rgb[rv] = bronze_paint(wco[rv], fh[rv], sd + 4, light=0.12)
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Knight_Gauntlets":
            rgb = steel_paint(wco, nrm, fh, sd, zr, base_shift=0.02, rust_amt=0.28, front_gain=0.04, top_gain=0.08)
            # 肘甲/肘翼 + 腕口 青铜
            elbows = [tuple(ARM_R["E"]), tuple(ARM_L["E"]), (ARM_R["E"].x - 0.060, ARM_R["E"].y, ARM_R["E"].z),
                      (ARM_L["E"].x + 0.060, ARM_L["E"].y, ARM_L["E"].z)]
            em = near_any(lpts, elbows, 0.090)
            rgb[em] = bronze_paint(wco[em], fh[em], sd + 2, light=0.02)
            wc = near_any(lpts, [tuple(ARM_R["W"]), tuple(ARM_L["W"])], 0.088)
            rgb[wc] = bronze_paint(wco[wc], fh[wc], sd + 3, light=0.04)
            # 手甲压暗 + 指节护板铜色
            hm = near_any(lpts, [tuple(ARM_R["H"]), tuple(ARM_L["H"])], 0.080) & (~wc) & (~em)
            rgb[hm] = rgb[hm] * 0.82 + COL["leather"][None, :] * 0.18
            kn = near_any(lpts, [(ARM_R["H"].x, ARM_R["H"].y - 0.040, ARM_R["H"].z + 0.008)], 0.048)
            rgb[kn] = bronze_paint(wco[kn], fh[kn], sd + 5, light=0.10)
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "Knight_Greaves":
            rgb = steel_paint(wco, nrm, fh, sd, zr, base_shift=0.02, rust_amt=0.30, front_gain=0.05, top_gain=0.08)
            # 膝甲青铜亮面 + 膝翼
            knees = [tuple(LEG_L["K"]) + (0.0, -0.010, 0.0), tuple(LEG_R["K"]) + (0.0, -0.010, 0.0),
                     (LEG_L["K"].x + 0.060, LEG_L["K"].y, LEG_L["K"].z), (LEG_R["K"].x - 0.060, LEG_R["K"].y, LEG_R["K"].z)]
            km = near_any(lpts, knees, 0.094)
            rgb[km] = bronze_paint(wco[km], fh[km], sd + 2, light=0.05)
            # 踝口铜箍
            ac = near_any(lpts, [(LEG_L["A"].x, LEG_L["A"].y, 0.115), (LEG_R["A"].x, LEG_R["A"].y, 0.115)], 0.072)
            rgb[ac] = bronze_paint(wco[ac], fh[ac], sd + 3, light=0.02)
            # 铁靴压暗 + 靴底暗面
            foot = zr < 0.095
            rgb[foot] = rgb[foot] * 0.80
            sole = (zr < 0.030) & (nrm[:, 2] < -0.3)
            rgb[sole] = rgb[sole] * 0.45
            # 靴面甲片略亮
            lame = (zr > 0.090) & (zr < 0.126) & (yr < 0) & (np.abs(np.abs(xr) - 0.17) < 0.085) & (np.clip(np.abs(nrm[:, 2]), 0, 1) > 0.3)
            rgb[lame] = rgb[lame] * 1.10 + COL["steel_light"][None, :] * 0.08
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "PART_Sword":
            rel = wco - np.array(Vector(pl) + PIVOT_SWORD, dtype=np.float32)
            Rm = np.array(R_SWORD, dtype=np.float32)
            lp_ = rel @ Rm                      # 局部坐标 = R^T @ rel (行向量写法)
            lx, ly, lz = lp_[:, 0], lp_[:, 1], lp_[:, 2]
            rgb = np.zeros((nl, 3), dtype=np.float32)
            # 剑首
            pom = lz > 0.098
            rgb[pom] = bronze_paint(wco[pom], fh[pom], sd + 1, light=0.12)
            # 护手 + 护手饰头/凸钉
            guard = (lz <= -0.030) & (lz >= -0.088) & (~pom)
            rgb[guard] = bronze_paint(wco[guard], fh[guard], sd + 2, light=0.06)
            # 握柄皮缠 + 铜箍
            grip = (lz > -0.030) & (lz <= 0.082) & (~pom)
            rgb[grip] = leather_paint(wco[grip], fh[grip], sd + 3)
            band = (lz > -0.038) & (lz <= -0.008) | (lz > 0.078) & (lz <= 0.104)
            rgb[band] = bronze_paint(wco[band], fh[band], sd + 4, light=0.04)
            # 剑身: 刃口/中脊亮钢, 近柄处暗锈
            blade = lz < -0.088
            if blade.any():
                bw = wco[blade]; bl = lp_[blade]; bz = bl[:, 2]; bx = bl[:, 0]
                # 该处半宽 (线性插值 stations, 用正距离升序)
                sw_d = np.array([0.082, 0.110, 0.160, 0.420, 0.640, 0.780, 0.840], dtype=np.float32)
                sw_w = np.array([0.040, 0.052, 0.049, 0.042, 0.034, 0.022, 0.0015], dtype=np.float32)
                wh = np.interp(-bz, sw_d, sw_w).astype(np.float32)
                edge = np.clip(np.abs(bx) / (wh + 1e-4), 0, 1)
                n1 = vnoise(bw, 1.6, sd + 5); n2 = vnoise(bw, 5.0, sd + 6)
                s_ = np.clip(0.79 + 0.12 * n1 + 0.05 * n2 + 0.10 * edge + 0.10 * S(-bz, 0.62, 0.84), 0.35, 1.28)
                base = mixc(COL["steel_dark"], COL["steel"], (s_ - 0.42) / 0.50)
                bright = np.clip(np.maximum(edge * 0.95, 0.55 * (1.0 - np.clip(np.abs(bx) / (0.24 * wh + 1e-4), 0, 1))) - 0.78, 0, 1) / 0.26
                rgb_b = base * (1 - bright[:, None]) + COL["steel_light"][None, :] * bright[:, None]
                # 刃根锈蚀
                rr = np.clip((0.5 + 0.5 * n1) - 0.36, 0, 1) * np.clip(1.0 - (bz + 0.088) / -0.16, 0, 1) * 0.55
                rgb_b = rgb_b * (1 - rr[:, None]) + COL["rust"][None, :] * rr[:, None]
                rgb[blade] = np.clip(rgb_b, 0, 1.2)
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        elif name == "PART_Shield":
            rel = wco - np.array(Vector(pl) + C_SHIELD, dtype=np.float32)
            Rm = np.array(R_SHIELD, dtype=np.float32)
            lp_ = rel @ Rm
            lx, ly, lz = lp_[:, 0], lp_[:, 1], lp_[:, 2]
            # 场色: 冷蓝钢面
            n1 = vnoise(wco, 1.8, sd); n2 = vnoise(wco, 4.0, sd + 1)
            s_ = np.clip(0.86 + 0.12 * n1 + 0.06 * n2 + 0.06 * fh, 0.4, 1.25)
            field = mixc(COL["steel_blue_dark"], COL["steel_blue"], (s_ - 0.42) / 0.52) * (0.86 + 0.22 * s_)[:, None]
            # 竖向高光
            hl = np.clip(1.0 - np.abs(lx) / 0.20, 0, 1) * 0.10
            field = field + COL["steel_light"][None, :] * hl[:, None]
            rgb = field
            # 盾背木板压暗
            back = ly > 0.022
            rgb[back] = rgb[back] * 0.55 + COL["leather_dark"][None, :] * 0.25
            # 背面皮带
            strap = back & (np.abs(lx) < 0.14) & (np.abs(lz - 0.055) < 0.20)
            rgb[strap] = leather_paint(wco[strap], fh[strap], sd + 2)
            # 盾心凸圆
            boss = ((lx / 0.078) ** 2 + ((ly + 0.074) / 0.055) ** 2 + ((lz - 0.045) / 0.078) ** 2) < 1.0
            rgb[boss] = bronze_paint(wco[boss], fh[boss], sd + 3, light=0.14)
            # 中脊 (青铜)
            spine = (np.abs(lx) < 0.034) & (ly < 0.006) & (lz > -0.345) & (lz < 0.382) & (~boss)
            rgb[spine] = bronze_paint(wco[spine], fh[spine], sd + 4, light=0.03)
            # 周圈包边: 轮廓附近 (按每点 z 求半宽)
            tt = np.clip((lz + 0.36) / 0.74, 0.0, 1.0)
            hw = np.interp(tt, SHIELD_OUTLINE_T, SHIELD_OUTLINE_W).astype(np.float32)
            rim = ((np.abs(lx) > hw - 0.045) | (lz > 0.352) | (lz < -0.335)) & (~boss) & (~strap) & (ly < 0.035)
            rgb[rim] = bronze_paint(wco[rim], fh[rim], sd + 5, light=0.02)
            # 铆钉
            riv_c = []
            for (u, t) in ((0.58, 0.76), (-0.58, 0.76), (0.52, 0.33), (-0.52, 0.33)):
                riv_c.append((u * _shield_half_w(t), _shield_front_y(u, t) - 0.008, _shield_z(t)))
            riv = near_any(lp_, riv_c, 0.022)
            rgb[riv] = bronze_paint(wco[riv], fh[riv], sd + 6, light=0.14)
            # 锈斑 (场+背, 边缘多)
            rn = 0.5 + 0.5 * vnoise(wco, (3.0, 3.0, 2.2), sd + 7)
            rmask = np.clip(rn - 0.55, 0, 1) * 2.8
            rmask *= (0.45 + 0.55 * np.clip(1.0 - (hw - np.abs(lx)) / 0.12, 0, 1))
            rmask = np.clip(rmask, 0, 0.85) * (~boss) * (~rim) * (~spine) * (~riv) * (~strap)
            rc = mixc(COL["rust_dark"], COL["rust"], 0.4 + 0.4 * (0.5 + 0.5 * vnoise(wco, 6.0, sd + 8)))
            rgb = rgb * (1 - rmask[:, None]) + rc * rmask[:, None]
            rgb[is_corrupt] = void_paint(wco[is_corrupt], sd + 9)
            set_colors(ob, np.clip(rgb, 0, 1.2))
        else:
            set_colors(ob, np.ones((nl, 3), dtype=np.float32) * 0.8)
    return True


# ----------------------------------------------------------------------------- anchors / collision
def build_anchors(cols, mats):
    c = CFG; col = cols["Enemy_Knight_Anchors"]; pl = c["place"]; objs = {}
    for name, loc_l in ANCHOR_DEFS:
        ob = bpy.data.objects.new(name, None); col.objects.link(ob)
        ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = c["anchors_size"]
        ob.location = (pl[0] + loc_l[0], pl[1] + loc_l[1], pl[2] + loc_l[2])
        ob["anchor_role"] = {"ANCHOR_sword_tip": "slash_hit", "ANCHOR_shield": "shield_block",
                             "ANCHOR_weak": "weak_point"}.get(name, "")
        objs[name] = ob
    return objs


def build_collision(cols):
    c = CFG; col = cols["Enemy_Knight_Collision"]; objs = {}; grey = COL["steel_shadow"]
    def finish(ob):
        me = ob.data; make_uv(me)
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = grey
        attr.data.foreach_set("color", rgba.ravel())
        ob.display_type = 'WIRE'; ob.hide_render = True
        return ob
    # 八边棱柱近似胶囊: r=0.5, z 0..1.9
    g = Geo(); R, H, segs = 0.5 / math.cos(math.pi / 8.0), 1.9, 8
    verts = []
    for z in (0.0, H):
        for i in range(segs):
            a = 2 * math.pi * i / segs + math.pi / 8.0
            verts.append((R * math.cos(a), R * math.sin(a), z))
    faces = []
    for i in range(segs):
        j = (i + 1) % segs; faces.append((i, j, segs + j, segs + i))
    c0 = len(verts); verts.append((0.0, 0.0, 0.0));
    for i in range(segs):
        j = (i + 1) % segs; faces.append((c0, j, i))
    c1 = len(verts); verts.append((0.0, 0.0, H))
    for i in range(segs):
        j = (i + 1) % segs; faces.append((c1, segs + i, segs + j))
    g.add(verts, faces, 0)
    objs["COL_Knight"] = finish(make_object("COL_Knight", g, col, mats=None, recalc=True))
    for o in objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    return objs


# ----------------------------------------------------------------------------- checks
def static_test(objs):
    print("\n=== 静态/可动检查 (原点/缩放/姿态) ===")
    pl = Vector(CFG["place"]); ok = True
    for name, ob in objs.items():
        if name.startswith("PART_"):
            exp = (PIVOT_SWORD if name == "PART_Sword" else PIVOT_SHIELD) + pl
        else:
            exp = pl
        dev = (Vector(ob.location) - Vector(exp)).length
        sc = ob.scale
        if dev > 1e-4 or max(abs(s - 1.0) for s in sc) > 1e-5:
            ok = False; print("  FAIL", name, "loc dev", dev, "scale", tuple(sc))
    print("  8 对象原点: 静态 5 个=地面中心; PART_Sword=%s PART_Shield=%s; 缩放=1 -> %s" %
          (tuple(round(v, 3) for v in PIVOT_SWORD), tuple(round(v, 3) for v in PIVOT_SHIELD), "PASS" if ok else "FAIL"))
    return ok


def part_test(objs):
    print("\n=== 可动件轴心测试 (旋转/复位 5 姿态, 无 NaN/退化) ===")
    ok = True
    for name, axis, angs in (("PART_Sword", 'X', (0, 20, -15)), ("PART_Shield", 'Y', (0, 25, -20))):
        ob = objs[name]; base = ob.rotation_euler.copy()
        r0 = ob.data.vertices[0].co.copy()
        for a in angs:
            e = base.copy()
            if axis == 'X': e.x += math.radians(a)
            else: e.y += math.radians(a)
            ob.rotation_euler = e; bpy.context.view_layer.update()
            mw = ob.matrix_world; p = mw @ r0
            if not all(math.isfinite(v) for v in p): ok = False
        ob.rotation_euler = base; bpy.context.view_layer.update()
        print("  %s 绕 %s 旋转 %s 后复位 -> %s" % (name, axis, angs, "PASS" if ok else "FAIL"))
    return ok


# ----------------------------------------------------------------------------- preview rig & renders
def setup_preview_rig(scn):
    col = bpy.data.collections.new(CFG["rig_name"]); scn.collection.children.link(col)
    lp.add_suns(col, "studio")
    lp.studio_world(scn)
    cam_d = bpy.data.cameras.new("PreviewCam_" + CFG["asset"]); cam_d.lens = 55; cam_d.clip_end = 1000
    cam = bpy.data.objects.new("PreviewCam_" + CFG["asset"], cam_d); col.objects.link(cam); scn.camera = cam
    lp.configure_eevee(scn)
    ground = lp.make_ground(scn, col, CFG["place"], CFG["asset"])
    cam["preview_ground"] = ground.name
    return cam, col


def render_one(cam, fp, loc, tgt, lens, res, rot=None):
    scn = bpy.context.scene
    cam.data.lens = lens; cam.location = loc
    cam.rotation_euler = Euler([math.radians(a) for a in rot], 'XYZ') if rot is not None else (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    scn.render.resolution_x, scn.render.resolution_y = res; scn.render.filepath = fp
    bpy.ops.render.render(write_still=True); print("  rendered:", fp, os.path.exists(fp)); return fp


# ----------------------------------------------------------------------------- report
def report(objs, anchors, col_objs, files, ok_static, ok_part):
    c = CFG; col = bpy.data.collections["Enemy_Knight"]; pl = c["place"]; zg = pl[2]
    print("\n=== 对象列表 (集合 Enemy_Knight, 阶段 A 静态网格) ===")
    total_tris = 0; rows = []; mats_used = set(); part_tris = 0
    for ob in col.objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons); total_tris += tr
        if ob.name.startswith("PART_"): part_tris += tr
        rows.append((ob.name, mn, mx, tr)); obm = [m.name for m in ob.data.materials if m]; mats_used.update(obm)
        print("  %-18s tris=%4d  z:[%6.2f,%6.2f]  mats=%-16s Col=%s  UV=%d" %
              (ob.name, tr, mn.z, mx.z, ",".join(m.replace("M_", "") for m in obm),
               "Y" if ob.data.color_attributes.get("Col") is not None else "N", len(ob.data.uv_layers)))
    allmn = Vector((min(r[1].x for r in rows), min(r[1].y for r in rows), min(r[1].z for r in rows)))
    allmx = Vector((max(r[2].x for r in rows), max(r[2].y for r in rows), max(r[2].z for r in rows)))
    print("放置: CFG['place']=(%.1f,%.1f,%.1f) | 包围盒 X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] | 尺寸 %.2f x %.2f x %.2f" %
          (pl[0], pl[1], pl[2], allmn.x, allmx.x, allmn.y, allmx.y, allmn.z, allmx.z, allmx.x - allmn.x, allmx.y - allmn.y, allmx.z - allmn.z))
    print("本体+PART 三角面: %d / %d (静态 %d + PART %d, 余量 %d) | 网格对象 %d | 静态检查: %s | PART 测试: %s" %
          (total_tris, c["budget_max"], total_tris - part_tris, part_tris, c["budget_max"] - total_tris, len(rows),
           "PASS" if ok_static else "FAIL", "PASS" if ok_part else "FAIL"))
    print("\n本资产材质 %d 个: %s | 对象: 主体 %d + 锚点 %d + 碰撞 %d" % (len(mats_used), sorted(mats_used), len(rows), len(anchors), len(col_objs)))
    print("\n=== 锚点 (集合 Enemy_Knight_Anchors, Empty/Plain Axes, size %.1f) ===" % c["anchors_size"])
    for ob in bpy.data.collections["Enemy_Knight_Anchors"].objects:
        print("  %-18s loc=(%.2f, %.2f, %.2f)  (相对地面中心: %.3f, %.3f, %.3f)  role=%s" %
              (ob.name, *ob.location, ob.location.x - pl[0], ob.location.y - pl[1], ob.location.z - pl[2], ob.get("anchor_role", "")))
    print("\n=== 碰撞代理 (集合 Enemy_Knight_Collision, 线框, 不渲染) ===")
    for ob in bpy.data.collections["Enemy_Knight_Collision"].objects:
        mn, mx = bbox_world(ob); tr = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("  %-14s tris=%3d  display=%s hide_render=%s  bbox=%.2f x %.2f x %.2f  z:[%.2f,%.2f]" %
              (ob.name, tr, ob.display_type, ob.hide_render, mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, mn.z, mx.z))
    print("\n=== 规格对照 ===")
    O = objs; zb = pl[2]
    def bbb(n):
        mn, mx = bbox_world(O[n]); return mx - mn, mn, mx
    sz_p, mn_p, mx_p = bbb("Knight_Pauldrons")
    body_mn = Vector((min(r[1].x for r in rows if not r[0].startswith("PART_")), min(r[1].y for r in rows if not r[0].startswith("PART_")), min(r[1].z for r in rows if not r[0].startswith("PART_"))))
    body_mx = Vector((max(r[2].x for r in rows if not r[0].startswith("PART_")), max(r[2].y for r in rows if not r[0].startswith("PART_")), max(r[2].z for r in rows if not r[0].startswith("PART_"))))
    col_mn, col_mx = bbox_world(col_objs["COL_Knight"])
    spec = [
        ("整体高度 (头顶)", 1.85, allmx.z - zb, 0.05),
        ("静态主体高度 (盔顶)", 1.85, body_mx.z - zb, 0.05),
        ("肩宽 (Pauldrons X)", 0.80, sz_p.x, 0.07),
        ("整体正面最前 (y min)", None, allmn.y - pl[1], 0),
        ("盾牌高度", 0.74, bbb("PART_Shield")[0].z, 0.06),
        ("盾牌宽度", 0.50, bbb("PART_Shield")[0].x, 0.08),
        ("剑全长(含首/尖)", 1.00, bbb("PART_Sword")[0].z, 0.06),
        ("碰撞高", 1.90, col_mx.z - zb, 0.03),
        ("碰撞直径 X", 1.00, col_mx.x - col_mn.x, 0.05),
    ]
    for label, tgt, val, tol in spec:
        if tgt is None:
            print("  %-28s (参考) 实测 %8.3f" % (label, val)); continue
        dev = val - tgt; pct = dev / abs(tgt) * 100.0
        print("  %-28s 规格 %7.3f  实测 %8.3f  偏差 %+6.3f (%+5.1f%%)  %s" % (label, tgt, val, dev, pct, "OK" if abs(pct) <= tol * 100 + 1e-6 else "CHECK"))
    print("\n预览文件 (相对工程 //):")
    for f in files: print("  //previews/" + os.path.basename(f))


def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); c = CFG
    scn = get_scene(); print("active scene:", scn.name)
    clean(); cols = get_collections(scn); mats = get_materials()
    print("materials:", {k: v.name for k, v in mats.items()})
    objs = build(cols, mats)
    bpy.context.view_layer.update(); paint_all(objs)
    anchors = build_anchors(cols, mats); col_objs = build_collision(cols)
    bpy.context.view_layer.update()
    ok_static = static_test(objs); ok_part = part_test(objs)
    cam, rig_col = setup_preview_rig(scn); pl = c["place"]
    def rel(p): return (p[0] + pl[0], p[1] + pl[1], p[2] + pl[2])
    prev_hr = {cl.name: cl.hide_render for cl in bpy.data.collections}
    prev_hr[rig_col.name] = False
    for cl in bpy.data.collections:
        if cl.name not in ("Enemy_Knight", c["rig_name"]): cl.hide_render = True
    for o in col_objs.values(): o.hide_render = True
    files = []
    views = [
        ("front", rel((0.0, -4.4, 1.02)), rel((0.0, 0.0, 0.94)), 55, (1024, 1024)),
        ("side", rel((-4.3, -0.25, 1.02)), rel((0.0, 0.0, 0.94)), 55, (1024, 1024)),
        ("three_quarter", rel((2.9, -3.25, 1.48)), rel((0.0, 0.0, 0.94)), 55, (1024, 1024)),
        ("back", rel((-2.35, 3.5, 1.42)), rel((0.0, 0.0, 0.94)), 55, (1024, 1024)),
        ("detail_head", rel((0.95, -1.55, 1.80)), rel((0.0, -0.02, 1.67)), 88, (1024, 1024)),
        ("detail_shield", rel((1.05, -1.85, 1.26)), rel((0.26, -0.34, 1.08)), 88, (1024, 1024)),
        ("detail_sword", rel((-1.35, -1.55, 0.98)), rel((-0.42, -0.27, 0.56)), 72, (1024, 1024)),
        ("detail_legs", rel((1.25, -1.95, 0.58)), rel((0.0, -0.04, 0.46)), 66, (1024, 1024)),
    ]
    for vname, loc, tgt, lens, res in views:
        files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_%s.png" % (c["asset"], vname)), loc, tgt, lens, res))
    # 远景剪影
    fv = c["far_view"]
    lp.flat_world(scn, hex2lin(fv["sky"]), 1.0)
    files.append(render_one(cam, os.path.join(PREVIEW_DIR, "%s_r1_far_silhouette.png" % c["asset"]),
                            rel((0.0, -fv["distance"], 1.0)), rel((0.0, 0.0, 0.95)), fv["lens"], (fv["width"], fv["height"])))
    lp.studio_world(scn)
    # 放置村庄台地总览 (地形+全部资产, 户外黄昏)
    for cl in bpy.data.collections:
        cl.hide_render = prev_hr.get(cl.name, False)
    files.append(lp.placed_terrain_shot(scn, cam, c["asset"], rel((4.2, -5.8, 2.6)), rel((0.0, 0.0, 1.0)), 46,
                                        os.path.join(PREVIEW_DIR, "%s_r1_placed_on_terrain.png" % c["asset"])))
    # 恢复集合显隐, 统一默认场景状态
    for cl in bpy.data.collections:
        if cl.name in prev_hr: cl.hide_render = prev_hr[cl.name]
    rig = bpy.data.collections.get(c["rig_name"])
    if rig: rig.hide_render = True; rig.hide_viewport = True
    for o in col_objs.values(): o.hide_render = True; o.display_type = 'WIRE'
    try:
        lp.scene_ready(scn)
    except Exception as e:
        print("scene_ready:", e)
    ec = bpy.data.collections.get("Enemy_Knight")
    if ec: ec.hide_render = False; ec.hide_viewport = False
    bpy.context.view_layer.update()
    report(objs, anchors, col_objs, files, ok_static, ok_part)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

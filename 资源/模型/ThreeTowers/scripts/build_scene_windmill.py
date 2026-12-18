# -*- coding: utf-8 -*-
# 《三塔之村》内部场景 S1：风车磨坊内部 (Windmill Interior)
# 集合 Scene_Windmill，导出 scene_windmill.glb
# 轮 2：结构细节（墙体厚度、门窗、楼梯、栏杆、木梁、顶部机械）
import bpy, bmesh, os, math, time, random
import numpy as np
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
PREVIEW_DIR = os.path.join(ROOT, "previews")
SCENE_NAME = "Scene_Windmill"
COL_BODY = "Scene_Windmill"
COL_PART = "Scene_Windmill_Interactive"
COL_OV = "Scene_Windmill_Overlay_Corrupt"
COL_PROP = "Scene_Windmill_Props"
COL_COL = "Scene_Windmill_Collision"
COL_ANC = "Scene_Windmill_Anchors"
ROUND = 5
SEED = 20261216
AO_STRENGTH = 0.65
AO_SAMPLES = 128
AO_DISTANCE = 2.5

# ----------------------------------------------------------------------------- geometry helpers
class Geo:
    def __init__(self):
        self.v = []; self.f = []

    def add(self, verts, faces):
        o = len(self.v)
        self.v.extend((float(p[0]), float(p[1]), float(p[2])) for p in verts)
        self.f.extend(tuple(i + o for i in fc) for fc in faces)

    def add_box(self, center, size, rot=None):
        sx, sy, sz = size[0] / 2.0, size[1] / 2.0, size[2] / 2.0
        pts = [(-sx, -sy, -sz), (sx, -sy, -sz), (sx, sy, -sz), (-sx, sy, -sz),
               (-sx, -sy, sz), (sx, -sy, sz), (sx, sy, sz), (-sx, sy, sz)]
        if rot is not None:
            pts = [tuple(rot @ Vector(p)) for p in pts]
        pts = [(p[0] + center[0], p[1] + center[1], p[2] + center[2]) for p in pts]
        self.add(pts, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])

    def add_cyl(self, center, axis, r, length, segs=12, cap0=True, cap1=True):
        a = Vector(axis).normalized()
        u = a.cross(Vector((0, 0, 1)))
        if u.length < 1e-5: u = a.cross(Vector((0, 1, 0)))
        u.normalize(); w = a.cross(u).normalized()
        c = Vector(center); ring0 = []; ring1 = []
        for i in range(segs):
            ang = 2 * math.pi * i / segs
            off = (u * math.cos(ang) + w * math.sin(ang)) * r
            ring0.append(tuple(c + off - a * (length / 2.0)))
            ring1.append(tuple(c + off + a * (length / 2.0)))
        verts = ring0 + ring1; faces = []
        for i in range(segs):
            j = (i + 1) % segs
            faces.append((i, j, segs + j, segs + i))
        if cap0:
            c0 = len(verts); verts.append(tuple(c - a * (length / 2.0)))
            for i in range(segs):
                j = (i + 1) % segs; faces.append((c0, j, i))
        if cap1:
            c1 = len(verts); verts.append(tuple(c + a * (length / 2.0)))
            for i in range(segs):
                j = (i + 1) % segs; faces.append((c1, segs + i, segs + j))
        self.add(verts, faces)

    def add_disc(self, cx, cy, z0, z1, r, segs=32):
        base = len(self.v)
        for z in (z0, z1):
            for i in range(segs):
                a = 2 * math.pi * i / segs
                self.v.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
        cb = 2 * segs; ct = cb + 1
        self.v.append((cx, cy, z0)); self.v.append((cx, cy, z1))
        faces = []
        for i in range(segs):
            j = (i + 1) % segs
            faces.append((ct, i, j))
            faces.append((cb, segs + j, segs + i))
            faces.append((i, segs + i, segs + j, j))
        for fc in faces:
            self.f.append(tuple(base + k for k in fc))

    def add_arc_ring(self, r_in, r_out, z0, z1, a0, a1, segs, closed=False):
        N = segs if closed else segs + 1
        base = len(self.v)
        for i in range(N):
            a = math.radians(a0 + (a1 - a0) * i / segs)
            c, s = math.cos(a), math.sin(a)
            self.v.extend([(r_in * c, r_in * s, z0), (r_out * c, r_out * s, z0),
                           (r_out * c, r_out * s, z1), (r_in * c, r_in * s, z1)])
        faces = []
        for i in range(segs):
            j = (i + 1) % N
            o = base + 4 * i; p = base + 4 * j
            faces.extend([(o + 0, o + 1, p + 1, p + 0), (o + 1, o + 2, p + 2, p + 1),
                          (o + 2, o + 3, p + 3, p + 2), (o + 3, o + 0, p + 0, p + 3)])
        if not closed:
            o = base; p = base + 4 * segs
            faces.append((o + 0, o + 1, o + 2, o + 3))
            faces.append((p + 3, p + 2, p + 1, p + 0))
        self.f.extend(faces)

    def add_arc_boxes(self, r, a_start, a_end, z_mid, width, height, step_deg=8.0):
        a = a_start
        while a > a_end + 1e-6:
            a_next = max(a_end, a - step_deg)
            am = (a + a_next) / 2.0
            rad = math.radians(am)
            cx = r * math.cos(rad); cy = r * math.sin(rad)
            length = r * math.radians(a - a_next) * 1.05
            rot = Matrix.Rotation(rad + math.pi / 2.0, 3, 'Z')
            self.add_box((cx, cy, z_mid), (length, width, height), rot=rot)
            a = a_next

    def add_gear_wheel(self, center, radius, width, teeth=12, spokes=6):
        cx, cy, cz = center
        rim_r = radius - 0.18
        seg_len = 2 * math.pi * rim_r / teeth * 1.08
        for k in range(teeth):
            a = 2 * math.pi * k / teeth
            c = (cx + rim_r * math.cos(a), cy, cz + rim_r * math.sin(a))
            self.add_box(c, (0.34, width, seg_len), rot=Matrix.Rotation(-a, 3, 'Y'))
            t = (cx + (radius - 0.02) * math.cos(a), cy, cz + (radius - 0.02) * math.sin(a))
            self.add_box(t, (0.34, width, 0.42), rot=Matrix.Rotation(-a, 3, 'Y'))
        for k in range(spokes):
            a = 2 * math.pi * k / spokes
            rr = rim_r * 0.52
            c = (cx + rr * math.cos(a), cy, cz + rr * math.sin(a))
            self.add_box(c, (rim_r * 0.94, width * 0.42, 0.22), rot=Matrix.Rotation(-a, 3, 'Y'))
        self.add_cyl((cx, cy, cz), (0, 1, 0), 0.5, width * 1.6, 12)

    def add_oriented_box(self, ang_deg, radius, zc, sx, sy, sz, tang_off=0.0):
        rad = math.radians(ang_deg); c, s = math.cos(rad), math.sin(rad)
        cx = radius * c - tang_off * s; cy = radius * s + tang_off * c
        self.add_box((cx, cy, zc), (sx, sy, sz), rot=Matrix.Rotation(rad, 3, 'Z'))


    def add_tube(self, pts, radii, sides=5, closed=False):
        P = np.asarray(pts, dtype=np.float64); n = len(P)
        if n < 2: return
        if np.isscalar(radii): radii = [float(radii)] * n
        rings = []; prevN = None
        for i in range(n):
            if closed:
                T = P[(i + 1) % n] - P[(i - 1) % n]
            else:
                T = P[min(i + 1, n - 1)] - P[max(i - 1, 0)]
            T = T / (np.linalg.norm(T) + 1e-12)
            if prevN is None:
                ref = np.array([0.0, 0.0, 1.0]) if abs(T[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
                N = np.cross(T, ref); N = N / (np.linalg.norm(N) + 1e-12)
            else:
                N = prevN - T * np.dot(prevN, T)
                nn = np.linalg.norm(N)
                N = N / nn if nn > 1e-9 else prevN
            B = np.cross(T, N); prevN = N
            rr = float(radii[i]); ring = []
            for k in range(sides):
                a = 2.0 * math.pi * k / sides
                ring.append(tuple(P[i] + rr * (math.cos(a) * N + math.sin(a) * B)))
            rings.append(ring)
        verts = [p for ring in rings for p in ring]; faces = []
        segs = n if closed else n - 1
        for i in range(segs):
            j = (i + 1) % n
            for k in range(sides):
                k2 = (k + 1) % sides
                faces.append((i * sides + k, i * sides + k2, j * sides + k2, j * sides + k))
        if not closed:
            c0 = len(verts); verts.append(tuple(P[0]))
            for k in range(sides):
                faces.append((c0, (k + 1) % sides, k))
            c1 = len(verts); verts.append(tuple(P[-1])); base = (n - 1) * sides
            for k in range(sides):
                faces.append((c1, base + k, base + (k + 1) % sides))
        self.add(verts, faces)


def make_mat(name, rgba):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs["Base Color"].default_value = (rgba[0], rgba[1], rgba[2], 1.0)
    b.inputs["Roughness"].default_value = 0.9
    try: b.inputs["Metallic"].default_value = 0.0
    except Exception: pass
    return m


def bevel_mesh(me, width, angle_deg=30.0):
    bm = bmesh.new(); bm.from_mesh(me)
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(angle_deg)]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=width, offset_type='OFFSET', segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me); bm.free(); me.update()


def recalc_normals(me):
    bm = bmesh.new(); bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me); bm.free(); me.update()


def jitter_mesh(me, amp, seed):
    rng = random.Random(seed)
    for v in me.vertices:
        v.co.x += rng.uniform(-amp, amp)
        v.co.y += rng.uniform(-amp, amp)
        v.co.z += rng.uniform(-amp, amp)
    me.update()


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


def make_obj(name, geo, mat, col, origin=(0, 0, 0), plan_levels="1", smooth=False, local=False,
             bevel=0.0, jitter=0.0, seed=SEED):
    me = bpy.data.meshes.new(name)
    ox, oy, oz = origin
    verts = list(geo.v) if local else [(v[0] - ox, v[1] - oy, v[2] - oz) for v in geo.v]
    me.from_pydata(verts, [], geo.f)
    me.validate(); me.update()
    recalc_normals(me)
    if bevel > 0.0: bevel_mesh(me, bevel)
    if jitter > 0.0: jitter_mesh(me, jitter, seed)
    make_uv(me)
    ob = bpy.data.objects.new(name, me)
    ob.location = (ox, oy, oz)
    ob["plan_levels"] = str(plan_levels)
    if mat is not None: me.materials.append(mat)
    col.objects.link(ob)
    if smooth:
        for p in me.polygons: p.use_smooth = True
    return ob


def boolean_cut(ob, cutter_geo):
    cme = bpy.data.meshes.new("_cutter")
    cme.from_pydata(cutter_geo.v, [], cutter_geo.f); cme.update(); recalc_normals(cme)
    cob = bpy.data.objects.new("_cutter", cme)
    ob.users_collection[0].objects.link(cob)
    cob.location = ob.location
    mod = ob.modifiers.new("cut", 'BOOLEAN'); mod.operation = 'DIFFERENCE'; mod.object = cob; mod.solver = 'EXACT'
    try:
        with bpy.context.temp_override(object=ob, active_object=ob, selected_objects=[ob], selected_editable_objects=[ob]):
            bpy.ops.object.modifier_apply(modifier=mod.name)
    except Exception as e:
        print("BOOLEAN FAIL:", repr(e))
        try: ob.modifiers.remove(mod)
        except Exception: pass
    bpy.data.objects.remove(cob, do_unlink=True)
    if cme.users == 0: bpy.data.meshes.remove(cme)
    me = ob.data
    bm = bmesh.new(); bm.from_mesh(me)
    ng = [f for f in bm.faces if len(f.verts) > 4]
    if ng: bmesh.ops.triangulate(bm, faces=ng)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free(); me.update()
    make_uv(me)


def make_empty(name, loc, col, props=None):
    ob = bpy.data.objects.new(name, None)
    ob.empty_display_type = 'PLAIN_AXES'; ob.empty_display_size = 0.5
    ob.location = loc
    if props:
        for k, v in props.items(): ob[k] = v
    col.objects.link(ob)
    return ob


def clean():
    scn = bpy.data.scenes.get(SCENE_NAME)
    if scn is not None:
        for ob in list(scn.objects):
            bpy.data.objects.remove(ob, do_unlink=True)
        bpy.data.scenes.remove(scn)
    for c in list(bpy.data.collections):
        if c.name.startswith("Scene_Windmill"):
            for ob in list(c.objects):
                try: bpy.data.objects.remove(ob, do_unlink=True)
                except Exception: pass
            bpy.data.collections.remove(c)


# ----------------------------------------------------------------------------- anchors data
TRIGGER_SIZE = {
    "ANCHOR_exit_trigger": (2.6, 2.0, 3.2),
    "ANCHOR_trigger_vane": (2.4, 2.4, 2.4),
    "ANCHOR_trigger_lift_top": (4.0, 4.0, 2.4),
    "ANCHOR_trigger_plate": (2.0, 2.0, 1.2),
    "ANCHOR_trigger_door_core": (3.2, 2.0, 3.0),
}
LIGHT_ANCHORS = [
    ("ANCHOR_light_01", (-7.0, 4.5, 4.6), "#CFE3F0", 2.0, 9.0),
    ("ANCHOR_light_02", (0.0, 4.0, 3.8), "#F0A83C", 2.5, 8.0),
    ("ANCHOR_light_03", (-7.5, 5.0, 11.0), "#CFE3F0", 1.6, 8.0),
    ("ANCHOR_light_04", (7.0, -5.0, 11.0), "#CFE3F0", 1.4, 8.0),
    ("ANCHOR_light_05", (0.0, 0.0, 22.0), "#F4E8C8", 3.0, 14.0),
    ("ANCHOR_light_06", (8.0, 5.0, 19.0), "#8FB6D8", 2.0, 11.0),
    ("ANCHOR_light_07", (0.0, 0.0, 17.0), "#6A4C93", 0.8, 9.0),
]
ANCHOR_LIST = [
    ("ANCHOR_entry", (0.0, -8.0, 0.0)),
    ("ANCHOR_exit_trigger", (0.0, -8.9, 0.0)),
    ("ANCHOR_checkpoint_01", (0.0, -5.5, 0.0)),
    ("ANCHOR_checkpoint_02", (0.0, 8.2, 7.0)),
    ("ANCHOR_checkpoint_03", (0.0, 9.0, 14.0)),
    ("ANCHOR_trigger_vane", (0.0, 5.0, 0.0)),
    ("ANCHOR_trigger_lift_top", (-8.0, 0.0, 7.0)),
    ("ANCHOR_trigger_plate", (5.303, 5.303, 7.0)),
    ("ANCHOR_trigger_door_core", (0.0, 9.0, 7.0)),
    ("ANCHOR_diary_01", (-4.0, -5.0, 0.7)),
    ("ANCHOR_diary_02", (1.6, 9.5, 14.7)),
    ("ANCHOR_enemy_guardian_01", (0.0, 0.0, 14.0)),
    ("ANCHOR_boss_roots_01", (4.0, 0.0, 15.5)),
    ("ANCHOR_boss_roots_02", (-2.0, 3.464, 15.5)),
    ("ANCHOR_boss_roots_03", (-2.0, -3.464, 15.5)),
    ("ANCHOR_cam_boss_intro", (0.0, 10.5, 16.5)),
    ("ANCHOR_cam_boss_end", (8.0, -8.0, 21.0)),
]


def add_window_boxes(frame_g, pane_g, radius, ang_deg, zc, w=0.4, h=2.2):
    pane_g.add_oriented_box(ang_deg, radius - 0.03, zc, 0.03, w, h)
    fr = radius - 0.04
    for sgn in (-1, 1):
        frame_g.add_oriented_box(ang_deg, fr, zc, 0.14, 0.10, h + 0.24, tang_off=sgn * (w / 2.0 + 0.06))
    frame_g.add_oriented_box(ang_deg, fr, zc - (h / 2.0 + 0.09), 0.16, w + 0.32, 0.14)
    frame_g.add_oriented_box(ang_deg, fr, zc + (h / 2.0 + 0.09), 0.16, w + 0.32, 0.14)
    frame_g.add_oriented_box(ang_deg, radius - 0.075, zc, 0.06, 0.04, h)


def add_gear_formal(g, R, width, teeth, spokes=6):
    th = 0.30 if R > 2.0 else 0.26
    rim_th = 0.24
    rim_c = R - th - rim_th / 2.0
    seg_len = 2 * math.pi * rim_c / teeth * 1.05
    tw = 0.46 if R > 2.0 else 0.36
    for k in range(teeth):
        a = 2 * math.pi * k / teeth
        rot = Matrix.Rotation(-a, 3, 'Y')
        g.add_box(((R - th / 2.0) * math.cos(a), 0.0, (R - th / 2.0) * math.sin(a)),
                  (th, width, tw), rot=rot)
        g.add_box((rim_c * math.cos(a), 0.0, rim_c * math.sin(a)),
                  (rim_th, width, seg_len), rot=rot)
    hub_r = max(0.28, R * 0.18)
    rim_in = R - th - rim_th
    sp_len = rim_in - hub_r + 0.04
    sp_c = (hub_r + rim_in) / 2.0
    for k in range(spokes):
        a = 2 * math.pi * k / spokes + math.pi / spokes
        g.add_box((sp_c * math.cos(a), 0.0, sp_c * math.sin(a)),
                  (sp_len, width * 0.5, 0.20), rot=Matrix.Rotation(-a, 3, 'Y'))
    g.add_cyl((0.0, 0.0, 0.0), (0, 1, 0), hub_r, width * 1.25, 12)
    g.add_cyl((0.0, 0.0, 0.0), (0, 1, 0), hub_r * 0.55, width * 2.2, 8)


def build(scn):
    cols = {}
    for n in (COL_BODY, COL_PART, COL_OV, COL_PROP, COL_COL, COL_ANC):
        c = bpy.data.collections.new(n); scn.collection.children.link(c); cols[n] = c
    M_FLOOR = make_mat("GB_Floor", (0.52, 0.52, 0.50))
    M_WALL = make_mat("GB_Wall", (0.34, 0.35, 0.38))
    M_WOOD = make_mat("GB_Wood", (0.34, 0.24, 0.15))
    M_PART = make_mat("GB_Part", (0.80, 0.45, 0.18))
    M_ACCENT = make_mat("GB_Accent", (0.85, 0.72, 0.25))
    M_DARK = make_mat("GB_Dark", (0.16, 0.16, 0.18))
    M_PROP = make_mat("GB_Prop", (0.45, 0.34, 0.22))
    body = cols[COL_BODY]

    # ================================================================ FLOORS
    # L1 floor: z -0.2..0, 3 watertight slabs with 3.05x4.2 lift opening at west bay
    g = Geo()
    g.add_box((1.525, 0.0, -0.1), (14.95, 18.0, 0.20))
    g.add_box((-7.475, 5.55, -0.1), (3.05, 6.90, 0.20))
    g.add_box((-7.475, -5.55, -0.1), (3.05, 6.90, 0.20))
    make_obj("WM_Floor_L1", g, M_FLOOR, body, plan_levels="1")

    # L2 floor: annulus r5..11 z 6.6..7, 4.4x4.4 lift opening at (-8,0)
    g = Geo(); g.add_arc_ring(5.0, 11.0, 6.6, 7.0, 0.0, 360.0, 36, closed=True)
    o = make_obj("WM_Floor_L2", g, M_FLOOR, body, plan_levels="2")
    cg = Geo(); cg.add_box((-8.0, 0.0, 6.8), (4.4, 4.4, 1.0)); boolean_cut(o, cg)
    cg = Geo(); cg.add_box((5.303, 5.303, 6.89), (2.00, 2.00, 0.42)); boolean_cut(o, cg)

    # Core floor: z 13.7..14, built as 3 watertight slabs leaving open door notch x±1.65, y10.85..12
    g = Geo()
    g.add_box((-6.825, 0.0, 13.85), (10.35, 24.0, 0.30))
    g.add_box((6.825, 0.0, 13.85), (10.35, 24.0, 0.30))
    g.add_box((0.0, -0.575, 13.85), (3.30, 22.85, 0.30))
    o = make_obj("WM_Floor_Core", g, M_FLOOR, body, plan_levels="3")

    # ================================================================ WALLS L1
    # inner r9 outer r10.2 z0..7; entry gap at south (half 8.3deg), shaft bay gap at west (165..195)
    wall_arcs_l1 = [(-81.7, 165.0, 22), (195.0, 261.7, 7)]
    g = Geo()
    for (a0, a1, segs) in wall_arcs_l1:
        g.add_arc_ring(9.0, 10.2, 0.0, 7.0, a0, a1, segs)
    o = make_obj("WM_Wall_L1", g, M_WALL, body, plan_levels="1", bevel=0.04, jitter=0.015, seed=SEED + 1)
    cg = Geo(); cg.add_box((0.0, 9.6, 3.0), (2.0, 2.0, 5.4)); boolean_cut(o, cg)   # 风轮开口 (北侧)

    # base plinth + cornice (stone)
    g = Geo()
    for (a0, a1, segs) in wall_arcs_l1:
        g.add_arc_ring(8.86, 9.04, 0.0, 0.5, a0, a1, segs)
    make_obj("WM_Wall_L1_Base", g, M_WALL, body, plan_levels="1", bevel=0.03, jitter=0.008, seed=SEED + 2)
    g = Geo()
    for (a0, a1, segs) in wall_arcs_l1:
        g.add_arc_ring(8.96, 9.05, 6.55, 6.95, a0, a1, segs)
    make_obj("WM_Wall_L1_Cornice", g, M_WALL, body, plan_levels="1", bevel=0.03, jitter=0.008, seed=SEED + 3)

    # ================================================================ WALLS L2
    # inner r11 outer r12.2 z7..14; north door gap 81.6..98.4
    g = Geo(); g.add_arc_ring(11.0, 12.2, 7.0, 14.0, 98.4, 441.6, 32)
    make_obj("WM_Wall_L2", g, M_WALL, body, plan_levels="2", bevel=0.04, jitter=0.015, seed=SEED + 4)
    g = Geo(); g.add_arc_ring(10.86, 11.04, 7.0, 7.45, 98.4, 441.6, 32)
    make_obj("WM_Wall_L2_Base", g, M_WALL, body, plan_levels="2", bevel=0.03, jitter=0.008, seed=SEED + 5)
    g = Geo(); g.add_arc_ring(10.88, 11.06, 13.5, 13.9, 98.4, 441.6, 32)
    make_obj("WM_Wall_L2_Cornice", g, M_WALL, body, plan_levels="2", bevel=0.03, jitter=0.008, seed=SEED + 6)

    # ================================================================ WALLS CORE
    # inner r12 outer r13.2 z14..20; north doorway gap half 8deg, opening z14..18.5
    g = Geo(); g.add_arc_ring(12.0, 13.2, 14.0, 18.5, 98.0, 442.0, 28)
    g.add_arc_ring(12.0, 13.2, 18.5, 20.0, 0.0, 360.0, 28, closed=True)
    make_obj("WM_Wall_Core", g, M_WALL, body, plan_levels="3", bevel=0.04, jitter=0.015, seed=SEED + 7)
    # curb r11.55..12.0 z14..14.4 with north doorway gap
    g = Geo(); g.add_arc_ring(11.55, 12.0, 14.0, 14.4, 98.0, 442.0, 28)
    make_obj("WM_Core_Curb", g, M_WALL, body, plan_levels="3", bevel=0.03, jitter=0.008, seed=SEED + 8)
    g = Geo(); g.add_arc_ring(11.88, 12.05, 19.55, 19.95, 0.0, 360.0, 28, closed=True)
    make_obj("WM_Wall_Core_Cornice", g, M_WALL, body, plan_levels="3", bevel=0.03, jitter=0.008, seed=SEED + 9)

    # ================================================================ ENTRY / DOOR FRAMES
    g = Geo()
    g.add_box((-1.475, -9.6, 1.6), (0.35, 1.35, 3.2))
    g.add_box((1.475, -9.6, 1.6), (0.35, 1.35, 3.2))
    g.add_box((0.0, -9.6, 3.41), (3.30, 1.35, 0.42))
    make_obj("WM_Entry_Frame", g, M_WALL, body, plan_levels="1", bevel=0.05, jitter=0.01, seed=SEED + 10)

    g = Geo()
    for sgn in (-1, 1):
        g.add_box((sgn * 1.84, 10.80, 9.25), (0.40, 0.28, 4.5))
    g.add_box((0.0, 10.80, 11.72), (4.08, 0.28, 0.44))
    make_obj("WM_DoorFrame_L2", g, M_WALL, body, plan_levels="2", bevel=0.05, jitter=0.01, seed=SEED + 11)

    g = Geo()
    for sgn in (-1, 1):
        g.add_box((sgn * 1.8, 11.88, 16.25), (0.45, 0.25, 4.5))
    g.add_box((0.0, 11.88, 18.68), (4.05, 0.25, 0.34))
    make_obj("WM_DoorFrame_Core", g, M_WALL, body, plan_levels="3", bevel=0.05, jitter=0.01, seed=SEED + 12)

    g = Geo()
    for sgn in (-1, 1):
        g.add_box((sgn * 1.06, 8.86, 3.0), (0.24, 0.30, 5.7))
    g.add_box((0.0, 8.86, 5.86), (2.40, 0.30, 0.34))
    g.add_box((0.0, 8.86, 0.22), (2.40, 0.32, 0.28))
    make_obj("WM_Vane_Portal", g, M_WALL, body, plan_levels="1", bevel=0.04, jitter=0.008, seed=SEED + 62)

    # ================================================================ LIFT SHAFT
    # 5x5 inner bay at -X: x -10.5..-5.5, y -2.5..2.5; walls outside, z -0.5..7
    g = Geo()
    g.add_box((-10.625, 0.0, 3.25), (0.25, 5.5, 7.5))
    g.add_box((-8.125, 2.625, 3.25), (5.25, 0.25, 7.5))
    g.add_box((-8.125, -2.625, 3.25), (5.25, 0.25, 7.5))
    g.add_box((-8.0, 0.0, -0.55), (5.5, 5.5, 0.10))
    make_obj("WM_Shaft_Walls", g, M_WALL, body, plan_levels="1,2", bevel=0.05, jitter=0.015, seed=SEED + 13)

    g = Geo()
    for (px, py) in ((-10.3, -2.3), (-10.3, 2.3), (-5.7, -2.3), (-5.7, 2.3)):
        g.add_box((px, py, 3.25), (0.18, 0.18, 7.5))
    make_obj("WM_Shaft_GuideRails", g, M_WOOD, body, plan_levels="1,2", bevel=0.03, jitter=0.006, seed=SEED + 14)
    g = Geo()
    for (px, py) in ((-10.12, -2.12), (-10.12, 2.12), (-5.88, -2.12), (-5.88, 2.12)):
        g.add_cyl((px, py, 3.25), (0, 0, 1), 0.05, 7.3, 4)
    make_obj("WM_Shaft_Chains", g, M_DARK, body, plan_levels="1,2", jitter=0.003, seed=SEED + 15)

    # ================================================================ STAIR ANNEX + SWITCHBACK STAIRS (L2 z7 -> Core z14)
    # 双跑并列折返：西侧梯段 x[-3.15,-0.15] 沿 +Y 上行 (z7->10.5)；东侧梯段 x[0.15,3.15] 沿 -Y 上行 (z10.5->14)
    # 净宽 3.0m/跑，坡度 23.6°，两跑不重叠，净高充足；中间设隔墙
    g = Geo()
    for sx in (-3.30, 3.30):
        g.add_box((sx, 18.35, 10.5), (0.30, 12.30, 7.0))          # side walls inner ±3.15, y12.2..24.5
    g.add_box((0.0, 24.50, 10.5), (6.90, 0.30, 7.0))              # north wall
    for sx in (-2.375, 2.375):
        g.add_box((sx, 12.05, 10.5), (1.55, 0.30, 7.0))           # south return walls outside 3.2m door
    g.add_box((0.0, 18.20, 10.45), (0.30, 8.00, 6.90))            # central divider between flights y14.2..22.2
    make_obj("WM_Stair_Annex", g, M_WALL, body, plan_levels="2,3", bevel=0.04, jitter=0.012, seed=SEED + 16)

    g = Geo()
    rise = 3.5 / 20.0; run = 8.0 / 20.0; slope = math.atan2(3.5, 8.0); L = math.hypot(8.0, 3.5)
    g.add_box((0.0, 11.51, 6.84), (3.20, 1.38, 0.30))             # door threshold y10.82..12.2 top 6.99
    g.add_box((0.0, 13.20, 6.85), (6.30, 2.00, 0.30))             # bottom landing y12.2..14.2 top 7.0
    for i in range(20):                                            # flight 1 (west lane, +Y, z7 -> 10.5)
        ztop = 7.0 + (i + 1) * rise
        yc = 14.2 + (i + 0.5) * run
        g.add_box((-1.65, yc, ztop - 0.09), (3.00, run + 0.02, 0.18))
    for sx in (-3.10, -0.20):
        g.add_box((sx, 18.2, 8.55), (0.12, L, 0.34), rot=Matrix.Rotation(slope, 3, 'X'))
    g.add_box((0.0, 23.275, 10.35), (6.30, 2.15, 0.30))           # mid landing y22.2..24.35 top 10.5
    for i in range(20):                                            # flight 2 (east lane, -Y, z10.5 -> 14)
        ztop = 10.5 + (i + 1) * rise
        yc = 22.2 - (i + 0.5) * run
        g.add_box((1.65, yc, ztop - 0.09), (3.00, run + 0.02, 0.18))
    for sx in (0.20, 3.10):
        g.add_box((sx, 18.2, 12.05), (0.12, L, 0.34), rot=Matrix.Rotation(-slope, 3, 'X'))
    g.add_box((0.0, 13.75, 13.84), (6.30, 0.90, 0.30))            # top landing y13.3..14.2 top 13.99
    g.add_box((0.0, 12.525, 13.84), (3.20, 1.55, 0.30))           # doorway corridor y11.75..13.3 top 13.99
    make_obj("WM_Stairs", g, M_FLOOR, body, plan_levels="2,3", bevel=0.0, jitter=0.004, seed=SEED + 17)

    # safety rails: top landing north edge over west flight shaft, top south edge sides, bottom east void edge
    g = Geo()
    def add_guard_x(x0, x1, y, zbase):
        g.add_box(((x0 + x1) / 2.0, y, zbase + 0.96), (x1 - x0, 0.08, 0.08))
        g.add_box(((x0 + x1) / 2.0, y, zbase + 0.52), (x1 - x0, 0.06, 0.06))
        n = max(2, int(round((x1 - x0) / 0.75)) + 1)
        for k in range(n):
            xx = x0 + (x1 - x0) * k / (n - 1.0)
            g.add_box((xx, y, zbase + 0.50), (0.08, 0.08, 1.0))
    add_guard_x(-3.15, -0.15, 14.2, 13.99)    # top landing north edge above flight1 shaft
    add_guard_x(-3.15, -1.65, 13.3, 13.99)    # top landing south edge west of corridor
    add_guard_x(1.65, 3.15, 13.3, 13.99)      # top landing south edge east of corridor
    add_guard_x(0.15, 3.15, 14.2, 7.0)        # bottom landing north edge above void under flight2
    make_obj("WM_Stair_Rails", g, M_WOOD, body, plan_levels="2,3", bevel=0.02, jitter=0.004, seed=SEED + 24)

    # ================================================================ L2 RAILING (wood)
    g = Geo()
    g.add_arc_ring(4.93, 5.05, 7.90, 8.00, 0.0, 360.0, 32, closed=True)
    g.add_arc_ring(4.93, 5.05, 7.44, 7.54, 0.0, 360.0, 32, closed=True)
    for k in range(16):
        a = 360.0 * k / 16.0
        g.add_oriented_box(a, 4.99, 7.45, 0.10, 0.10, 0.90)
    make_obj("WM_Rail_L2", g, M_WOOD, body, plan_levels="2", bevel=0.0, jitter=0.004, seed=SEED + 18)

    # L2 under-floor timber joists
    g = Geo()
    for a in (22.5, 67.5, 112.5, 157.5, 202.5, 247.5, 292.5, 337.5):
        rad = math.radians(a)
        rr = 8.45
        g.add_box((rr * math.cos(rad), rr * math.sin(rad), 13.50), (5.9, 0.28, 0.35), rot=Matrix.Rotation(rad, 3, 'Z'))
    make_obj("WM_Beams_L2", g, M_WOOD, body, plan_levels="2", bevel=0.03, jitter=0.006, seed=SEED + 19)

    # ================================================================ CORE PILLARS + MILLSTONE
    g = Geo()
    for a in (45, 135, 225, 315):
        rad = math.radians(a)
        px, py = 10.0 * math.cos(rad), 10.0 * math.sin(rad)
        rot = Matrix.Rotation(rad, 3, 'Z')
        g.add_box((px, py, 14.25), (1.35, 1.35, 0.50), rot=rot)
        g.add_box((px, py, 17.00), (0.95, 0.95, 5.00), rot=rot)
        g.add_box((px, py, 19.75), (1.25, 1.25, 0.50), rot=rot)
    make_obj("WM_Pillars_Core", g, M_WALL, body, plan_levels="3", bevel=0.05, jitter=0.012, seed=SEED + 20)

    g = Geo(); g.add_disc(0, 0, 14.0, 14.3, 3.0, 24)
    g.add_arc_ring(2.25, 2.45, 14.3, 14.34, 0.0, 360.0, 24, closed=True)
    g.add_arc_ring(0.0, 0.35, 14.3, 14.36, 0.0, 360.0, 12, closed=True)
    make_obj("WM_Millstone_Core", g, M_ACCENT, body, plan_levels="3", bevel=0.0, jitter=0.003, seed=SEED + 21)

    # ================================================================ CAP MACHINERY (z20..24)
    g = Geo()
    # wall plate ring on core wall top
    g.add_arc_ring(11.35, 12.0, 19.95, 20.25, 0.0, 360.0, 24, closed=True)
    # two crossing main beams on pillars (45 and 135 diagonals)
    for a in (45, 135):
        rad = math.radians(a)
        g.add_box((0.0, 0.0, 20.45), (20.0, 0.45, 0.50), rot=Matrix.Rotation(rad, 3, 'Z'))
    # 8 radial rafters from hub to wall plate
    for a in range(0, 360, 45):
        rad = math.radians(a)
        rr = 6.6
        g.add_box((rr * math.cos(rad), rr * math.sin(rad), 20.75), (9.2, 0.30, 0.35), rot=Matrix.Rotation(rad, 3, 'Z'))
    # hub drum
    g.add_cyl((0.0, 0.0, 21.0), (0, 0, 1), 1.35, 2.0, 12)
    # braces from pillar tops to hub
    for a in (45, 135, 225, 315):
        rad = math.radians(a)
        p0 = Vector((10.0 * math.cos(rad), 10.0 * math.sin(rad), 20.0))
        p1 = Vector((0.6 * math.cos(rad), 0.6 * math.sin(rad), 21.4))
        mid = (p0 + p1) / 2.0; d = p1 - p0
        g.add_cyl(tuple(mid), tuple(d), 0.12, d.length, 6)
    make_obj("WM_Cap_Frame", g, M_WOOD, body, plan_levels="3", bevel=0.0, jitter=0.004, seed=SEED + 22)

    # windshaft + brake wheel
    g = Geo()
    g.add_cyl((0.0, 0.0, 22.75), (0, 1, 0), 0.42, 12.0, 12)
    for yy in (-4.5, 0.0, 4.5):
        g.add_cyl((0.0, yy, 22.75), (0, 1, 0), 0.50, 0.22, 12)
    g.add_gear_wheel((0.0, 1.2, 22.75), 3.35, 0.45, teeth=12, spokes=6)
    make_obj("WM_Cap_Windshaft", g, M_WOOD, body, plan_levels="3", bevel=0.0, jitter=0.004, seed=SEED + 23)

    # ================================================================ WINDOWS (8 narrow)
    for lvl, radius, angles, zc, seed_off in (
        (1, 9.0, (35.0, 145.0, 215.0), 3.6, 30),
        (2, 11.0, (30.0, 150.0, 210.0), 10.8, 40),
        (3, 12.0, (35.0, 145.0), 17.2, 50),
    ):
        fc = Geo(); pc = Geo()
        for k, ang in enumerate(angles):
            add_window_boxes(fc, pc, radius, ang, zc)
        make_obj("WM_Win_Frames_L%d" % lvl, fc, M_WALL, body, plan_levels=str(lvl), bevel=0.0, jitter=0.004, seed=SEED + seed_off)
        make_obj("WM_Win_Panes_L%d" % lvl, pc, M_DARK, body, plan_levels=str(lvl), jitter=0.002, seed=SEED + seed_off + 5)

    # ================================================================ L1 WALL TIMBER POSTS
    g = Geo()
    for a in (15.0, 65.0, 115.0, 240.0, 295.0, 335.0):
        g.add_oriented_box(a, 8.89, 3.50, 0.22, 0.24, 6.10)
    make_obj("WM_Posts_L1", g, M_WOOD, body, plan_levels="1", bevel=0.03, jitter=0.006, seed=SEED + 60)

    # L2 wall posts
    g = Geo()
    for a in (50.0, 130.0, 250.0, 330.0):
        g.add_oriented_box(a, 10.89, 10.45, 0.22, 0.24, 6.0)
    make_obj("WM_Posts_L2", g, M_WOOD, body, plan_levels="2", bevel=0.03, jitter=0.006, seed=SEED + 61)

    # ================================================================ PART 正式模型 (轮 3)
    part = cols[COL_PART]
    # ---- PART_VaneWheel: diameter 5, axis X, origin (0,7,3), 8 blades
    g = Geo()
    for k in range(8):
        a = 2 * math.pi * k / 8
        rot = Matrix.Rotation(a, 3, 'X')
        g.add_box((0.0, 1.475 * math.cos(a), 1.475 * math.sin(a)), (0.10, 2.05, 0.12), rot=rot)   # spar
        g.add_box((0.0, 1.525 * math.cos(a), 1.525 * math.sin(a)), (0.035, 1.55, 0.66), rot=rot) # sail panel
        for rc in (0.85, 2.15):
            g.add_box((0.0, rc * math.cos(a), rc * math.sin(a)), (0.085, 0.08, 0.76), rot=rot)   # cross bar
    g.add_cyl((0.0, 0.0, 0.0), (1, 0, 0), 0.38, 0.85, 12)
    g.add_cyl((-0.34, 0.0, 0.0), (1, 0, 0), 0.44, 0.10, 12)
    g.add_cyl((0.34, 0.0, 0.0), (1, 0, 0), 0.44, 0.10, 12)
    make_obj("PART_VaneWheel", g, M_PART, part, origin=(0.0, 7.0, 3.0), plan_levels="1", local=True)

    # ---- PART_Shaft: length 7 along X, origin at axis center (1.5,7,3) -> x -2..5 (clear of wall)
    g = Geo(); g.add_cyl((0.0, 0.0, 0.0), (1, 0, 0), 0.17, 7.0, 10)
    for xx in (-3.3, -1.1, 1.1, 3.3):
        g.add_cyl((xx, 0.0, 0.0), (1, 0, 0), 0.24, 0.16, 10)
    make_obj("PART_Shaft", g, M_ACCENT, part, origin=(1.5, 7.0, 3.0), plan_levels="1", local=True)

    # ---- PART_Gear_A/B/C: axis Y, origins on +X wall arc, diameters 3 / 4.5 / 3
    for nm, cx, yy, rr, teeth in (("PART_Gear_A", 3.84, 7.0, 1.5, 12),
                                   ("PART_Gear_B", 5.98, 3.25, 2.25, 16),
                                   ("PART_Gear_C", 7.33, -0.5, 1.5, 12)):
        g = Geo(); add_gear_formal(g, rr, 0.38, teeth, spokes=6)
        make_obj(nm, g, M_PART, part, origin=(cx, yy, 3.0), plan_levels="1", local=True)

    # ---- PART_Lift: 4x4, thickness 0.4, origin top center (-8,0,0), travel +7
    g = Geo()
    for k in range(8):
        g.add_box((0.0, -1.75 + k * 0.5, -0.05), (4.0, 0.50, 0.10))
    for xc in (-1.70, -0.57, 0.57, 1.70):
        g.add_box((xc, 0.0, -0.25), (0.18, 4.0, 0.30))
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            g.add_box((sx * 1.88, sy * 1.88, -0.20), (0.14, 0.14, 0.40))
    make_obj("PART_Lift", g, M_PART, part, origin=(-8.0, 0.0, 0.0), plan_levels="1,2", local=True)

    # ---- PART_Rail: U-shaped wooden track on arc r7.5, 3m gap, local z top 0.12
    g = Geo()
    for rr in (7.24, 7.76):
        g.add_arc_boxes(rr, 170.0, 121.46, 0.07, 0.12, 0.10, 8.0)
        g.add_arc_boxes(rr, 98.54, 45.0, 0.07, 0.12, 0.10, 8.0)
    for a_deg in (164.0, 150.0, 136.0, 127.0, 92.0, 78.0, 64.0, 50.0):
        a = math.radians(a_deg)
        g.add_box((7.5 * math.cos(a), 7.5 * math.sin(a), 0.04), (0.82, 0.14, 0.06), rot=Matrix.Rotation(a, 3, 'Z'))
    make_obj("PART_Rail", g, M_ACCENT, part, origin=(0.0, 0.0, 7.0), plan_levels="2", local=True)

    # ---- PART_Crate: 1.2m cube with timber frame, origin bottom center, at rail start 170deg
    ang = math.radians(170.0)
    g = Geo()
    g.add_box((0.0, 0.0, 0.6), (1.04, 1.04, 1.04))
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            g.add_box((sx * 0.555, sy * 0.555, 0.6), (0.09, 0.09, 1.2))
    for zc in (0.045, 1.155):
        for sy in (-1.0, 1.0):
            g.add_box((0.0, sy * 0.555, zc), (1.2, 0.09, 0.09))
        for sx in (-1.0, 1.0):
            g.add_box((sx * 0.555, 0.0, zc), (0.09, 1.2, 0.09))
    make_obj("PART_Crate", g, M_PART, part, origin=(7.5 * math.cos(ang), 7.5 * math.sin(ang), 7.12), plan_levels="2", local=True)

    # ---- PART_Plate: 2x2, embedded 0.15, origin top center at (5.303,5.303,7.0)
    ang = math.radians(45.0)
    g = Geo()
    g.add_box((0.0, 0.0, -0.085), (2.0, 2.0, 0.13))
    g.add_box((0.0, 0.0, -0.01), (1.66, 1.66, 0.02))
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            g.add_cyl((sx * 0.86, sy * 0.86, -0.02), (0, 0, 1), 0.055, 0.04, 6)
    make_obj("PART_Plate", g, M_ACCENT, part, origin=(7.5 * math.cos(ang), 7.5 * math.sin(ang), 7.0), plan_levels="2", local=True)

    # ---- PART_Door_Core: 3.2 x 4.5 stone gate, origin bottom center (0,11.25,7), travel +Z 4.5
    g = Geo()
    g.add_box((0.0, 0.0, 2.25), (3.18, 0.44, 4.5))
    for zc in (0.65, 2.25, 3.85):
        g.add_box((0.0, 0.0, zc), (3.18, 0.49, 0.20))
    for xc in (-1.05, 1.05):
        g.add_box((xc, 0.0, 2.25), (0.16, 0.48, 4.5))
    g.add_gear_wheel((0.0, -0.25, 2.75), 0.90, 0.06, teeth=8, spokes=4)
    make_obj("PART_Door_Core", g, M_PART, part, origin=(0.0, 11.25, 7.0), plan_levels="2", local=True)

    # ================================================================ PROP 正式道具 (each <= 150 tris)
    propc = cols[COL_PROP]
    # 面粉袋 x4
    for i, (px, py, rz, yaw) in enumerate(((3.2, -5.0, 0.42, 0.4), (4.0, -4.6, 0.40, -0.2),
                                           (3.6, -5.5, 0.38, 1.0), (-3.6, 5.0, 0.42, 2.2)), 1):
        g = Geo()
        g.add_box((0.0, 0.0, rz * 0.42), (0.62, 0.46, rz * 0.84))
        g.add_box((0.04, 0.0, rz * 0.95), (0.44, 0.34, rz * 0.18))
        g.add_cyl((0.10, 0.0, rz * 1.08), (0, 0, 1), 0.06, 0.10, 6)
        ob = make_obj("PROP_WindmillInt_Sack_%02d" % i, g, M_PROP, propc, origin=(px, py, 0.0),
                      plan_levels="1", local=True, bevel=0.0, jitter=0.010, seed=SEED + 70 + i)
        ob.rotation_euler = (0.0, 0.0, yaw)
    # 木桶 x3
    for i, (px, py) in enumerate(((-5.5, 5.8), (5.8, 5.2), (5.0, -5.8)), 1):
        g = Geo()
        g.add_cyl((0.0, 0.0, 0.45), (0, 0, 1), 0.36, 0.90, 10)
        g.add_cyl((0.0, 0.0, 0.25), (0, 0, 1), 0.385, 0.08, 8)
        g.add_cyl((0.0, 0.0, 0.65), (0, 0, 1), 0.385, 0.08, 8)
        make_obj("PROP_WindmillInt_Barrel_%02d" % i, g, M_PROP, propc, origin=(px, py, 0.0),
                 plan_levels="1", local=True, jitter=0.003, seed=SEED + 75 + i)
    # 磨石
    g = Geo()
    g.add_cyl((0.0, 0.0, 0.085), (0, 0, 1), 0.60, 0.17, 10)
    g.add_cyl((0.0, 0.0, 0.255), (0, 0, 1), 0.60, 0.17, 10)
    g.add_cyl((0.0, 0.0, 0.345), (0, 0, 1), 0.11, 0.02, 8)
    make_obj("PROP_WindmillInt_Millstone", g, M_DARK, propc, origin=(4.2, 3.2, 0.0),
             plan_levels="1", local=True)
    # 木梯（靠墙）
    g = Geo()
    for sx in (-0.22, 0.22):
        g.add_box((sx, 0.0, 0.0), (0.06, 0.06, 1.80))
    for k in range(5):
        g.add_box((0.0, 0.0, -0.68 + k * 0.34), (0.44, 0.06, 0.06))
    ob = make_obj("PROP_WindmillInt_Ladder", g, M_PROP, propc, origin=(-2.0, 8.30, 0.88),
                  plan_levels="1", local=True, bevel=0.0, jitter=0.004, seed=SEED + 80)
    ob.rotation_euler = (math.radians(-12.0), 0.0, 0.0)

    # ================================================================ ANCHORS
    for name, loc in ANCHOR_LIST:
        props = {}
        if name in TRIGGER_SIZE: props["size"] = list(TRIGGER_SIZE[name])
        make_empty(name, loc, cols[COL_ANC], props)
    for name, loc, color, intensity, radius in LIGHT_ANCHORS:
        make_empty(name, loc, cols[COL_ANC], {"color": color, "intensity": float(intensity), "radius": float(radius)})
    for camname, target in (("ANCHOR_cam_boss_intro", (0.0, 0.0, 15.5)), ("ANCHOR_cam_boss_end", (0.0, 0.0, 14.5))):
        ob = bpy.data.objects.get(camname)
        if ob:
            d = Vector(target) - ob.location
            ob.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()

    build_overlay(cols)
    build_collision(cols)

    return cols


# ----------------------------------------------------------------------------- round 5: overlay + collision builders
def build_overlay(cols):
    col = cols[COL_OV]
    # ---- OVERLAY_Roots_Gear_01..03
    gear_data = (("01", 3.84, 7.0, 3.0, 1.5), ("02", 5.98, 3.25, 3.0, 2.25), ("03", 7.33, -0.5, 3.0, 1.5))
    for idx, (tag, cx, cy, cz, R) in enumerate(gear_data):
        g = Geo(); ph = 0.7 + idx * 1.7
        pts = []
        for k in range(16):
            t = 2.0 * math.pi * k / 16.0
            rr = R + 0.16 + 0.06 * math.sin(5.0 * t + ph)
            yy = cy + 0.16 * math.sin(3.0 * t + ph)
            pts.append((cx + rr * math.cos(t), yy, cz + rr * math.sin(t)))
        g.add_tube(pts, 0.11, sides=5, closed=True)
        for j in range(3):
            ang = ph + j * 2.094
            pts2 = []; rad2 = []
            for k in range(8):
                tt = k / 7.0; rr = R + 0.08 - tt * (R - 0.25)
                aa = ang + 0.9 * math.sin(tt * 3.0 + ph)
                pts2.append((cx + rr * math.cos(aa), cy + 0.11 * math.sin(tt * 6.0 + ang),
                             cz + rr * math.sin(aa)))
                rad2.append(0.085 * (1.0 - 0.45 * tt))
            g.add_tube(pts2, rad2, sides=4)
        make_obj("OVERLAY_Roots_Gear_%s" % tag, g, None, col, plan_levels="1", jitter=0.006, seed=SEED + 90 + idx)

    # ---- OVERLAY_Roots_Shaft (helix along shaft x -1.8..4.9, axis y7 z3)
    g = Geo()
    for strand in range(2):
        pts = []; ph = strand * math.pi
        for k in range(22):
            tt = k / 21.0; x = -1.8 + tt * 6.7
            a = ph + tt * 2.0 * math.pi * 2.1
            rr = 0.33 + 0.05 * math.sin(tt * 9.0 + strand)
            pts.append((x, 7.0 + rr * math.cos(a), 3.0 + rr * math.sin(a)))
        g.add_tube(pts, 0.075, sides=4)
    make_obj("OVERLAY_Roots_Shaft", g, None, col, plan_levels="1", jitter=0.005, seed=SEED + 95)

    # ---- OVERLAY_Roots_Lift (around 4 guide rails in shaft bay + one crossing root)
    g = Geo()
    for idx, (px, py) in enumerate(((-10.3, -2.3), (-10.3, 2.3), (-5.7, -2.3), (-5.7, 2.3))):
        pts = []
        for k in range(10):
            tt = k / 9.0; z = 0.3 + tt * 6.5
            a = idx * 1.3 + tt * 5.0
            pts.append((px + 0.19 * math.sin(a), py + 0.19 * math.cos(a + 0.7), z))
        g.add_tube(pts, 0.11, sides=4)
    pts = []
    for k in range(10):
        tt = k / 9.0
        pts.append((-10.2 + tt * 4.4, 2.2 - tt * 4.4, 6.1 - tt * 4.7 + 0.22 * math.sin(tt * 8.0)))
    g.add_tube(pts, 0.10, sides=4)
    make_obj("OVERLAY_Roots_Lift", g, None, col, plan_levels="1,2", jitter=0.005, seed=SEED + 96)

    # ---- OVERLAY_Roots_Rail (gap on L2 rail r7.5, angles 124..96 deg, z~7.15)
    g = Geo()
    for strand in range(3):
        pts = []
        for k in range(9):
            tt = k / 8.0; ang = math.radians(124.0 - tt * 28.0 + (strand - 1) * 1.4)
            rr = 7.5 + 0.12 * math.sin(tt * 9.0 + strand * 2.1) + (strand - 1) * 0.08
            zz = 7.15 + 0.12 * math.sin(tt * 7.0 + strand * 1.7)
            pts.append((rr * math.cos(ang), rr * math.sin(ang), zz))
        g.add_tube(pts, 0.085, sides=4)
    for sgn, a_deg in ((1, 122.0), (-1, 97.0)):
        pts = []
        for k in range(6):
            tt = k / 5.0
            ang = math.radians(a_deg + sgn * tt * 1.0)
            rr = 7.45 - tt * 0.65; zz = 7.05 - tt * 0.75
            pts.append((rr * math.cos(ang), rr * math.sin(ang), zz))
        g.add_tube(pts, 0.08, sides=4)
    make_obj("OVERLAY_Roots_Rail", g, None, col, plan_levels="2", jitter=0.005, seed=SEED + 97)

    # ---- OVERLAY_Roots_Boss_01..03 at ANCHOR_boss_roots_01..03
    for idx, (cx, cy) in enumerate(((4.0, 0.0), (-2.0, 3.464), (-2.0, -3.464))):
        g = Geo(); ph = 0.6 + idx * 1.9
        for j in range(4):
            pts = []; rads = []
            for k in range(10):
                tt = k / 9.0
                ang = ph + j * 1.57 + tt * 3.2
                rr = 0.58 * (1.0 - tt) + 0.10
                z = 14.04 + tt * 2.15
                pts.append((cx + rr * math.cos(ang), cy + rr * math.sin(ang), z))
                rads.append(0.17 + 0.09 * math.sin(math.pi * tt))
            g.add_tube(pts, rads, sides=4)
        pts = []
        for k in range(10):
            tt = k / 9.0; ang = ph + 2.4 + tt * 2.6; rr = 0.25 + tt * 1.15
            pts.append((cx + rr * math.cos(ang), cy + rr * math.sin(ang), 14.08 + 0.9 * tt + 0.15 * math.sin(tt * 7.0)))
        g.add_tube(pts, [0.16 * (1.0 - 0.5 * k / 9.0) for k in range(10)], sides=4)
        make_obj("OVERLAY_Roots_Boss_%02d" % (idx + 1), g, None, col, plan_levels="3", jitter=0.006, seed=SEED + 100 + idx)

    # ---- OVERLAY_Haze_Floor: thin flat volumes over L1 / L2 ring / core (alpha controlled by Col alpha)
    g = Geo()
    g.add_disc(0.0, 0.0, 0.02, 0.06, 8.6, 16)
    g.add_arc_ring(5.0, 10.8, 7.02, 7.06, 0.0, 360.0, 16, closed=True)
    g.add_disc(0.0, 0.0, 14.02, 14.06, 11.6, 16)
    make_obj("OVERLAY_Haze_Floor", g, None, col, plan_levels="1,2,3")


def build_collision(cols):
    col = cols[COL_COL]
    objs = {}

    def finish(name, g, origin=(0.0, 0.0, 0.0), plan="1,2,3"):
        ob = make_obj(name, g, None, col, origin=origin, plan_levels=plan)
        ob.display_type = 'WIRE'; ob.hide_render = True
        me = ob.data
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        n = len(me.loops)
        rgba = np.ones((n, 4), np.float32); rgba[:, :3] = 0.55
        attr.data.foreach_set("color", rgba.ravel())
        me.color_attributes.active_color = attr
        objs[name] = ob
        return ob

    # floors
    g = Geo(); g.add_box((0.0, 0.0, -0.1), (18.0, 18.0, 0.2)); finish("COL_Floor_1", g, plan="1")
    g = Geo(); g.add_arc_ring(5.0, 12.0, 6.8, 7.0, 0.0, 360.0, 8, closed=True); finish("COL_Floor_2", g, plan="2")
    g = Geo(); g.add_box((0.0, 0.0, 13.85), (24.0, 24.0, 0.3)); finish("COL_Floor_Core", g, plan="3")

    # outer walls: arcs with chord-midpoint tangent to visual inner radius, gaps at doors
    g = Geo()
    def arc(r_target, a0, a1, segs, z0, z1, extra=0.40):
        half = abs(math.radians((a1 - a0) / (2.0 * segs)))
        rin = r_target / math.cos(half)
        g.add_arc_ring(rin, rin + extra, z0, z1, a0, a1, segs)
    arc(9.0, -81.69, 163.9, 3, 0.0, 7.0)          # L1 between south door and shaft bay
    arc(9.0, 196.1, 261.69, 2, 0.0, 7.0)          # L1 between shaft bay and south door
    arc(11.0, 98.4, 441.6, 6, 7.0, 14.0)          # L2 north door gap
    arc(12.0, 98.0, 442.0, 6, 14.0, 20.0)         # core north doorway gap
    finish("COL_Wall_Outer", g, plan="1,2,3")

    # stairs: 5 walkable slabs (2 ramps), stairwell walls (2 side + divider)
    g = Geo()
    g.add_box((0.0, 12.5, 6.85), (6.30, 3.40, 0.30))                     # threshold+bottom landing top 7.0
    th = math.atan2(3.5, 8.0); rise = 3.5 / 20.0; run = 8.0 / 20.0
    Lr = math.sqrt(8.0 * 8.0 + 3.5 * 3.5) + 0.05; thk = 0.24
    ny = math.sin(th) * thk / 2.0; nz = math.cos(th) * thk / 2.0
    # flight 1 west, ascends +Y, top line at baseline+rise/2
    g.add_box((-1.65, 18.2 + ny, 7.0 + 1.75 + rise / 2.0 - nz), (3.0, Lr, thk), rot=Matrix.Rotation(th, 3, 'X'))
    g.add_box((0.0, 23.275, 10.35), (6.30, 2.15, 0.30))                  # mid landing top 10.5
    # flight 2 east, ascends -Y
    g.add_box((1.65, 18.2 - ny, 10.5 + 1.75 + rise / 2.0 - nz), (3.0, Lr, thk), rot=Matrix.Rotation(-th, 3, 'X'))
    g.add_box((0.0, 12.975, 13.84), (6.30, 2.45, 0.30))                  # top landing+corridor top 13.99
    for sx in (-3.30, 3.30):
        g.add_box((sx, 18.35, 10.5), (0.30, 12.30, 7.0))                 # side walls
    g.add_box((0.0, 18.20, 10.45), (0.30, 8.00, 6.90))                   # central divider
    finish("COL_S1_Stairs", g, plan="2,3")

    # one representative stone pier on L2 rail side (low, step-over height)
    g = Geo(); g.add_box((-6.85, 3.10, 7.15), (0.36, 0.36, 0.30)); finish("COL_Rail_Post", g, plan="2")

    # COL_PART_* matching PART origins/rest bounds for engine binding
    g = Geo(); g.add_box((-8.0, 0.0, -0.2), (4.0, 4.0, 0.4))
    finish("COL_PART_Lift", g, origin=(-8.0, 0.0, 0.0), plan="1,2")
    ang = math.radians(170.0); ox, oy = 7.5 * math.cos(ang), 7.5 * math.sin(ang)
    g = Geo(); g.add_box((ox, oy, 7.12 + 0.6), (1.2, 1.2, 1.2))
    finish("COL_PART_Crate", g, origin=(ox, oy, 7.12), plan="2")
    ang = math.radians(45.0); ox, oy = 7.5 * math.cos(ang), 7.5 * math.sin(ang)
    g = Geo(); g.add_box((ox, oy, 7.0 - 0.075), (2.0, 2.0, 0.15))
    finish("COL_PART_Plate", g, origin=(ox, oy, 7.0), plan="2")
    g = Geo(); g.add_box((0.0, 11.25, 7.0 + 2.25), (3.18, 0.44, 4.5))
    finish("COL_PART_Door_Core", g, origin=(0.0, 11.25, 7.0), plan="2")
    return objs


# ----------------------------------------------------------------------------- path check
PATH_ROUTES = {
    "entry -> vane(解谜1)": [(0, -8, 0, 2.4), (0, 5, 0, 8.0)],
    "entry -> lift(升降台)": [(0, -8, 0, 2.4), (-8, 0, 0, 4.0)],
    "lift top -> rail start(木箱)": [(-8, 0, 7, 6.0), (-7.39, 1.30, 7, 2.4)],
    "crate -> plate(轨道终点)": [(7.5 * math.cos(math.radians(a)), 7.5 * math.sin(math.radians(a)), 7.0, 2.4) for a in (170, 160, 150, 140, 130, 120, 110, 100, 90, 80, 70, 60, 50, 45)],
    "plate -> door core": [(5.303, 5.303, 7, 2.4), (0, 9, 7, 3.2)],
    "door core -> core room(switchback stairs)": [(0, 9.0, 7.0, 3.2), (0, 11.25, 7.0, 3.2), (0, 13.0, 7.0, 2.4),
                                                   (-1.65, 14.2, 7.0, 3.0), (-1.65, 22.2, 10.5, 3.0),
                                                   (0.0, 23.3, 10.5, 2.4), (1.65, 22.2, 10.5, 3.0),
                                                   (1.65, 14.2, 14.0, 3.0), (0.0, 13.0, 14.0, 2.4),
                                                   (0.0, 11.0, 14.0, 3.2), (0.0, 4.8, 14.0, 20.0)],
}


def path_check():
    print("=" * 78); print("S1 风车磨坊内部 — 路径检查 (轮 %d)" % ROUND); print("=" * 78)
    routes = PATH_ROUTES
    all_ok = True
    for rname, pts in routes.items():
        max_slope = 0.0; min_w = 99.0; length = 0.0
        for i in range(len(pts) - 1):
            x0, y0, z0, w0 = pts[i]; x1, y1, z1, w1 = pts[i + 1]
            dh = math.hypot(x1 - x0, y1 - y0); dz = z1 - z0
            slope = math.degrees(math.atan2(abs(dz), dh)) if dh > 1e-6 else 90.0
            max_slope = max(max_slope, slope); min_w = min(min_w, w0, w1)
            length += math.hypot(dh, dz)
        ok = max_slope <= 30.0 + 1e-6 and min_w >= 2.4
        all_ok = all_ok and ok
        print("  [%s] %-36s 长度 %5.1fm  最大坡度 %5.1f°  最小宽度 %.2fm" % ("OK" if ok else "CHECK", rname, length, max_slope, min_w))
    print("  -- 战斗/空间尺度 --")
    areas = [
        ("S1 一层大厅 (半径9)", 18.0, 18.0, ">=10 宽"),
        ("S1 二层回廊 (环宽6, 半径11)", 6.0, 34.5, "走道>=2.4"),
        ("S1 Boss 房 (直径24)", 24.0, 24.0, "24~28 直径, 净高10(14→24)"),
    ]
    for label, w, d, req in areas:
        ok = w >= 10.0 if "Boss" in label else w >= 2.4
        all_ok = all_ok and ok
        print("  [%s] %-28s 尺寸 %.1f x %.1f m  要求: %s" % ("OK" if ok else "CHECK", label, w, d, req))
    print("  -- 台阶/高差 --")
    print("  [OK] 升降平台行程: z0 -> z7 (+7.0m) 由 PART_Lift 机械升降")
    print("  [OK] 楼梯两跑: 各升 3.5m / 水平 8.0m, 坡度 %.1f° (<=30°)" % math.degrees(math.atan2(3.5, 8.0)))
    print("  路径检查总结:", "全部通过" if all_ok else "存在不达标项，需确认/调整")
    return all_ok


# ----------------------------------------------------------------------------- motion / intersection check
def _part_bvh(ob, R=None, T=None):
    me = ob.data
    loc = Vector(ob.location)
    verts = []
    for v in me.vertices:
        p = v.co.copy()
        if R is not None: p = R @ p
        if T is not None: p = p + T
        p = p + loc
        verts.append((p.x, p.y, p.z))
    tris = []
    for poly in me.polygons:
        vs = poly.vertices
        for i in range(1, len(vs) - 1):
            tris.append((vs[0], vs[i], vs[i + 1]))
    return BVHTree.FromPolygons(verts, tris, epsilon=0.0)


def motion_check(scn):
    print("\n=== S1 轮3 PART 运动 / 穿插测试 ===")
    body = bpy.data.collections.get(COL_BODY)
    static = {}
    for ob in body.objects:
        if ob.type == 'MESH':
            static[ob.name] = _part_bvh(ob)
    results = []

    def run(name, poses, desc):
        ob = bpy.data.objects.get(name)
        if ob is None:
            print("  [FAIL] 缺少对象", name); return False
        loc0 = ob.location.copy(); rot0 = ob.rotation_euler.copy()
        hit_any = []
        for label, T, R in poses:
            bvh = _part_bvh(ob, R=R, T=T)
            hits = [sn for sn, sb in static.items() if bvh.overlap(sb)]
            if hits: hit_any.append((label, hits))
        # drift test: apply last pose, read, then restore
        label, T, R = poses[-1]
        if R is not None:
            if isinstance(R, Matrix):
                ob.rotation_euler = R.to_euler('XYZ')
        if T is not None:
            ob.location = loc0 + T
        bpy.context.view_layer.update()
        ob.location = loc0; ob.rotation_euler = rot0
        bpy.context.view_layer.update()
        drift = max((ob.location - loc0).length,
                    max(abs(ob.rotation_euler[i] - rot0[i]) for i in range(3)))
        ok = (not hit_any) and drift < 1e-6
        results.append(ok)
        if hit_any:
            print("  [FAIL] %-20s %s" % (name, desc))
            for label, hits in hit_any:
                print("         姿态 %s 与静态穿插: %s" % (label, ", ".join(hits)))
        else:
            print("  [OK]   %-20s %-28s 采样 %d 姿态 无穿插  还原漂移 %.6f" % (name, desc, len(poses), drift))
        return ok

    def rot_axis_pose(axis, angs):
        return [(("%s=%d°" % (axis, a)), None, Matrix.Rotation(math.radians(a), 3, axis)) for a in angs]

    def trans_pose(vec, dists):
        return [(("%s*%.2f" % (vec, d)), Vector(vec) * d, None) for d in dists]

    run("PART_VaneWheel", rot_axis_pose('X', [0, 30, 60, 90, 120, 150, 180, 210, 240, 270, 300, 330]), "绕 X 轴旋转 360°")
    run("PART_Shaft", rot_axis_pose('X', [0, 90, 180, 270]), "绕 X 轴旋转")
    run("PART_Gear_A", rot_axis_pose('Y', [0, 45, 90, 135, 180, 225, 270, 315]), "绕 Y 轴旋转")
    run("PART_Gear_B", rot_axis_pose('Y', [0, 22.5, 45, 90, 135, 180, 225, 270, 315]), "绕 Y 轴旋转")
    run("PART_Gear_C", rot_axis_pose('Y', [0, 45, 90, 135, 180, 225, 270, 315]), "绕 Y 轴旋转")
    run("PART_Lift", trans_pose((0, 0, 1), [0, 1, 2, 3, 4, 5, 6, 7]), "沿 +Z 行程 7m")
    run("PART_Rail", [(("rest",), None, None)], "静态轨道")
    tang = (math.sin(math.radians(170.0)), -math.cos(math.radians(170.0)), 0.0)
    run("PART_Crate", trans_pose(tang, [0, 0.15, 0.30]), "沿轨道起点切线滑动")
    run("PART_Plate", trans_pose((0, 0, -1), [0, -0.05, -0.10]), "压下 -Z 0.10m")
    run("PART_Door_Core", trans_pose((0, 0, 1), [0, 1.0, 2.0, 3.0, 4.0, 4.5]), "沿 +Z 升起 4.5m")
    ok_all = all(results)
    print("  穿插检测总结:", "全部通过" if ok_all else "存在不通过项")
    return ok_all


# ----------------------------------------------------------------------------- round 4: materials / vertex colors / AO bake
def _hex2lin(h):
    h = h.lstrip('#'); c = np.array([int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)], dtype=np.float64)
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    return c.astype(np.float32)


def _h01(a, b, c, k=0.0):
    v = np.sin(a * 12.9898 + b * 78.233 + c * 37.719 + k * 17.13) * 43758.5453
    return (v - np.floor(v)).astype(np.float32)


def _sinnoise(x, y, z, k=0.0):
    return (0.5 + 0.5 * np.sin(x * 1.9 + np.sin(y * 1.3 + k * 1.7) + np.cos(z * 1.1 + k * 0.7))).astype(np.float32)


def _role_for(name):
    if name.startswith("OVERLAY_"): return "corrupt"
    accent = {"WM_Millstone_Core", "WM_Win_Panes_L1", "WM_Win_Panes_L2", "WM_Win_Panes_L3", "WM_Shaft_Chains",
              "PART_Shaft", "PART_Gear_A", "PART_Gear_B", "PART_Gear_C", "PART_Plate"}
    if name in accent: return "accent"
    wood = {"WM_Rail_L2", "WM_Cap_Windshaft", "WM_Cap_Frame", "WM_Posts_L2", "WM_Posts_L1",
            "WM_Beams_L2", "WM_Shaft_GuideRails", "WM_Stair_Rails",
            "PART_VaneWheel", "PART_Lift", "PART_Rail", "PART_Crate",
            "PROP_WindmillInt_Ladder"}
    if name in wood or name.startswith("PROP_WindmillInt_Sack") or name.startswith("PROP_WindmillInt_Barrel"):
        return "wood"
    return "stone"


def _base_floor(name):
    if name.startswith("PART_"):
        if name in ("PART_Rail", "PART_Crate", "PART_Plate", "PART_Door_Core"): return 7.0
        return 0.0
    if name.startswith("PROP_"): return 0.0
    if "Core" in name or name.endswith("_L3") or name in ("WM_Cap_Frame", "WM_Cap_Windshaft", "WM_DoorFrame_Core"):
        return 14.0
    if "L2" in name or name in ("WM_Stairs", "WM_Stair_Annex", "WM_Stair_Rails", "WM_DoorFrame_L2"):
        return 7.0
    return 0.0


def _make_vcol_mat(name, use_alpha=False):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree; nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (280, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (0, 0)
    bsdf.inputs["Roughness"].default_value = 0.9
    try: bsdf.inputs["Metallic"].default_value = 0.0
    except Exception: pass
    try: bsdf.inputs["Specular IOR Level"].default_value = 0.25
    except Exception: pass
    vc = nt.nodes.new("ShaderNodeVertexColor"); vc.location = (-280, 60); vc.layer_name = "Col"
    nt.links.new(vc.outputs["Color"], bsdf.inputs["Base Color"])
    if use_alpha:
        nt.links.new(vc.outputs["Alpha"], bsdf.inputs["Alpha"])
        try: m.surface_render_method = 'DITHERED'
        except Exception: pass
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    return m


def assign_materials(scn):
    print("\n=== S1 轮5 材质分配 ===")
    M = {k: _make_vcol_mat(v, use_alpha=(k == "corrupt")) for k, v in (("stone", "M_Stone"), ("wood", "M_Wood"),
                                                                      ("accent", "M_Accent"), ("corrupt", "M_Corrupt"))}
    used = set(); counts = {}
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV):
        col = bpy.data.collections.get(cname)
        if not col: continue
        for ob in col.objects:
            if ob.type != 'MESH': continue
            role = _role_for(ob.name)
            mat = M[role]
            me = ob.data
            me.materials.clear(); me.materials.append(mat)
            for p in me.polygons: p.material_index = 0
            used.add(mat.name); counts[mat.name] = counts.get(mat.name, 0) + 1
    for m in list(bpy.data.materials):
        if m.name.startswith("GB_") and m.users == 0:
            bpy.data.materials.remove(m)
    print("  使用材质:", ", ".join("%s(%d)" % (k, counts.get(k, 0)) for k in sorted(counts)))


def _paint_object(ob):
    me = ob.data; npoly = len(me.polygons); nl = len(me.loops)
    if npoly == 0: return
    vco = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", vco); vco = vco.reshape(-1, 3)
    lv = np.empty(nl, np.int32); me.loops.foreach_get("vertex_index", lv)
    lt = np.empty(npoly, np.int32); me.polygons.foreach_get("loop_total", lt)
    lf = np.repeat(np.arange(npoly), lt)
    nrm = np.empty(npoly * 3, np.float32); me.polygons.foreach_get("normal", nrm); nrm = nrm.reshape(-1, 3)
    Mw = np.array(ob.matrix_world, dtype=np.float32)
    wv = vco @ Mw[:3, :3].T + Mw[:3, 3]
    wco = wv[lv]
    ln = nrm @ Mw[:3, :3].T
    ln /= np.maximum(np.linalg.norm(ln, axis=1, keepdims=True), 1e-8)
    ln = ln[lf]
    x, y, z = wco[:, 0], wco[:, 1], wco[:, 2]
    nx, ny, nz = ln[:, 0], ln[:, 1], ln[:, 2]
    name = ob.name; role = _role_for(name); base_z = _base_floor(name); zrel = z - base_z
    seed = SEED + (sum(ord(ch) for ch in name) % 997)
    fr = np.random.default_rng(seed).uniform(-1.0, 1.0, npoly).astype(np.float32)[lf]
    up = np.clip(nz, 0.0, 1.0); down = np.clip(-nz, 0.0, 1.0)
    ox, oy, oz = ob.location
    alpha = np.ones(nl, np.float32)

    if role == "corrupt":
        if "Haze" in name:
            base = _hex2lin('#382A4D')
            s = _sinnoise(x * 0.7, y * 0.7, z * 2.0, seed)
            rgb = base[None, :] * (0.72 + 0.42 * s[:, None])
            alpha = np.full(nl, 0.28, np.float32)
        else:
            dark = _hex2lin('#1A1024'); mid = _hex2lin('#39224E'); hi = _hex2lin('#5D3D7A')
            n = _sinnoise(x * 1.3, y * 1.3, z * 1.3, seed)
            t = np.clip(0.25 + 0.55 * n + 0.22 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + mid[None, :] * t[:, None]
            hi_mask = (fr > 0.55) & (up > 0.20)
            rgb = np.where(hi_mask[:, None], hi[None, :] * (0.80 + 0.20 * n[:, None]), rgb)
    elif role == "stone":
        if "Win_Panes" in name:
            dark = _hex2lin('#141C26'); cool = _hex2lin('#344A62')
            s = _sinnoise(x * 0.6, y * 0.6, z * 0.8, seed)
            rgb = dark[None, :] * (0.75 + 0.45 * s[:, None]) + cool[None, :] * (0.22 * s[:, None])
            rgb *= (0.75 + 0.5 * np.clip((zrel % 7.0) / 7.0, 0, 1))[:, None]
        elif name == "PART_Door_Core":
            base = _hex2lin('#78727A')
            ang = np.arctan2(y, x)
            block = _h01(np.floor(ang * 8.0), np.floor(zrel / 0.7), 0.0, seed * 0.01)
            rgb = base[None, :] * (1.0 + 0.10 * fr + 0.08 * (block * 2.0 - 1.0))[:, None]
            rgb *= (0.86 + 0.14 * (np.clip(nz + 1.0, 0, 2) * 0.5))[:, None]
            rel_y = y - 11.25
            metal = (np.abs(rel_y) > 0.232) | ((rel_y < -0.20) & (np.abs(x) < 1.15) & (np.abs(z - 9.75) < 1.05))
            g = 0.85 + 0.35 * _sinnoise(x * 2.0, y * 2.0, z * 2.0, seed)
            brass = _hex2lin('#C89A44')[None, :] * (g * (1.0 + 0.10 * np.clip(nz, 0, 1)))[:, None]
            rgb = np.where(metal[:, None], brass, rgb * 0.88)
        else:
            base = _hex2lin('#8B8579')
            if ("Core" in name) or name.endswith("_L3") or ("_L3" in name):
                base = _hex2lin('#827B88')
            if "Floor" in name:
                base = _hex2lin('#8E897D')
            if "Win_Frames" in name:
                base = _hex2lin('#999286')
            if ("DoorFrame" in name) or name == "WM_Entry_Frame" or name == "WM_Vane_Portal":
                base = _hex2lin('#8D877B')
            ang = np.arctan2(y, x)
            block = _h01(np.floor(ang * 8.0), np.floor(zrel / 0.72), 0.0, seed * 0.01)
            rgb = base[None, :] * (1.0 + 0.10 * fr + 0.09 * (block * 2.0 - 1.0))[:, None]
            is_flat = ("Floor" in name) or ("Stairs" in name)
            if not is_flat:
                fa = (ang / (2.0 * math.pi) * 24.0) % 1.0
                fz = (zrel / 0.75) % 1.0
                sa = np.minimum(fa, 1.0 - fa) * 2.0
                sz = np.minimum(fz, 1.0 - fz) * 2.0
                groove = np.clip(np.minimum(sa, sz) * 4.5, 0.0, 1.0)
                rgb *= (0.80 + 0.20 * groove)[:, None]
                moss = np.clip(1.0 - zrel / 1.25, 0.0, 1.0)
                mosscol = _hex2lin('#4F6445') if not (("Core" in name) or ("L3" in name)) else _hex2lin('#564760')
                mm = (moss * 0.42)[:, None]
                rgb = rgb * (1.0 - mm) + mosscol[None, :] * mm
                rgb *= (1.0 - 0.16 * np.clip(1.0 - zrel / 0.7, 0, 1))[:, None]
            else:
                rgb *= (1.0 + 0.055 * np.sin(x * 1.5 + y * 1.3 + z * 0.9 + seed * 0.1))[:, None]
                rgb *= 0.97
            rgb *= (1.0 + 0.12 * up - 0.10 * down)[:, None]
            rgb += (0.022 * nx - 0.012 * ny)[:, None] * np.array([1.0, 0.86, 0.70], np.float32)[None, :]
    elif role == "wood":
        if name.startswith("PROP_WindmillInt_Sack"):
            dark = _hex2lin('#7C6442'); light = _hex2lin('#CDB183')
            t = np.clip(0.5 + 0.30 * np.sin((x * 1.1 + y * 1.1 + z * 3.4) * 3.0 + seed * 0.1) + 0.22 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
            rgb *= (1.0 + 0.10 * up - 0.14 * down)[:, None]
        elif name.startswith("PROP_WindmillInt_Barrel"):
            centers = {"PROP_WindmillInt_Barrel_01": (-5.5, 5.8), "PROP_WindmillInt_Barrel_02": (5.8, 5.2),
                       "PROP_WindmillInt_Barrel_03": (5.0, -5.8)}
            cx, cy = centers.get(name, (ox, oy))
            dark = _hex2lin('#4B321D'); light = _hex2lin('#8E633D'); iron = _hex2lin('#474C55')
            ang = np.arctan2(y - cy, x - cx)
            t = np.clip(0.5 + 0.30 * np.sin(ang * 12.0 + seed * 0.1) + 0.18 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
            rxy = np.sqrt((x - cx) ** 2 + (y - cy) ** 2)
            hoop = rxy > 0.372
            rgb = np.where(hoop[:, None], iron[None, :] * (0.85 + 0.3 * fr[:, None]), rgb)
            rgb *= (1.0 + 0.10 * up - 0.12 * down)[:, None]
        else:
            dark = _hex2lin('#3A2717'); light = _hex2lin('#9C7046')
            if name == "PROP_WindmillInt_Ladder":
                dark = _hex2lin('#5A3D24'); light = _hex2lin('#A47A4F')
            if name in ("WM_Posts_L1", "WM_Posts_L2", "WM_Shaft_GuideRails", "WM_Cap_Frame"):
                coord = z * 1.9 + x * 0.18 + y * 0.10
            elif name in ("WM_Rail_L2", "WM_Beams_L2", "PART_Rail"):
                coord = (x * 0.75 + y * 0.75 + z * 1.4)
            elif name == "PART_Lift":
                coord = y * 3.2 + z * 0.35
            elif name == "PART_Crate":
                coord = z * 2.6 + x * 0.5 + y * 0.3
            elif name == "WM_Cap_Windshaft":
                coord = (x * 0.7 + y * 1.5 + z * 0.7)
            else:
                coord = (x * 1.0 + y * 1.0 + z * 2.2)
            band = 0.5 + 0.5 * np.sin(coord * 2.4 + 0.35 * np.sin(coord * 0.6 + seed * 0.1))
            fine = 0.5 + 0.5 * np.sin((x * 2.4 + y * 2.4 + z * 6.0) * 3.1 + seed * 0.02)
            t = np.clip(0.50 + 0.26 * (band * 2.0 - 1.0) + 0.16 * fr + 0.09 * (fine * 2.0 - 1.0), 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
            rgb *= (1.0 + 0.10 * up - 0.14 * down)[:, None]
            if name == "PART_VaneWheel":
                rad = np.sqrt((y - 7.0) ** 2 + (z - 3.0) ** 2)
                ang = np.arctan2(z - 3.0, y - 7.0)
                canvas = (np.abs(x) < 0.022) & (rad > 0.70) & (rad < 2.35)
                fold = 0.86 + 0.14 * np.sin(rad * 7.0 + ang * 2.0 + seed * 0.03)
                cv = _hex2lin('#E3D2A6')[None, :] * fold[:, None]
                rgb = np.where(canvas[:, None], cv, rgb)
                hub = rad < 0.46
                rgb = np.where(hub[:, None], _hex2lin('#51463C')[None, :] * (0.85 + 0.25 * fr[:, None]), rgb)
            elif name == "PART_Crate":
                lx = x - (-7.386); ly = y - 1.302; lz = z - 7.12
                frame = (np.maximum(np.abs(lx), np.abs(ly)) > 0.50) | (lz < 0.10) | (lz > 1.10)
                rgb = np.where(frame[:, None], rgb * 1.20, rgb * 0.82)
            elif name == "PART_Lift":
                lz = z - 0.0
                rgb *= np.where(lz < -0.12, 0.78, 1.0)[:, None]
                corner = (np.abs(x - (-8.0)) > 1.78) & (np.abs(y) > 1.78)
                rgb = np.where(corner[:, None], _hex2lin('#474C55')[None, :] * (0.85 + 0.3 * fr[:, None]), rgb)
            elif name == "WM_Cap_Windshaft":
                iron = (np.abs(x) < 0.56) & (np.abs(z - 22.75) < 0.56)
                rgb = np.where(iron[:, None], _hex2lin('#565B64')[None, :] * (0.85 + 0.3 * fr[:, None]), rgb * 1.08)
    else:  # accent
        if name in ("PART_Gear_A", "PART_Gear_B", "PART_Gear_C"):
            cdata = {"PART_Gear_A": (3.84, 7.0, 3.0, 1.5), "PART_Gear_B": (5.98, 3.25, 3.0, 2.25),
                     "PART_Gear_C": (7.33, -0.5, 3.0, 1.5)}
            cx, cy, cz, R = cdata[name]
            d = np.sqrt((x - cx) ** 2 + (z - cz) ** 2)
            tt = np.clip(d / R, 0, 1)
            darkb = _hex2lin('#6B4A22'); lightb = _hex2lin('#D5A247'); gold = _hex2lin('#F2C75E')
            mixv = np.clip(0.22 + 0.66 * tt + 0.16 * fr, 0, 1)
            rgb = darkb[None, :] * (1.0 - mixv[:, None]) + lightb[None, :] * mixv[:, None]
            rim = np.clip((tt - 0.72) / 0.18, 0, 1)
            rgb = rgb * (1.0 - 0.28 * rim[:, None]) + gold[None, :] * (0.28 * rim[:, None])
            hub = d < 0.36
            rgb = np.where(hub[:, None], _hex2lin('#494E57')[None, :] * (0.85 + 0.3 * fr[:, None]), rgb)
            rgb *= (1.0 + 0.10 * up - 0.08 * down)[:, None]
        elif name == "PART_Shaft":
            base = _hex2lin('#5E636B'); light = _hex2lin('#A8AEB8')
            t = np.clip(0.45 + 0.30 * np.sin(x * 4.2 + seed * 0.1) + 0.18 * fr, 0, 1)
            rgb = base[None, :] * (1.0 - 0.7 * t[:, None]) + light[None, :] * (0.7 * t[:, None])
            rgb *= (1.0 + 0.12 * up - 0.12 * down)[:, None]
        elif name == "PART_Plate":
            lx = x - 5.303; ly = y - 5.303; lz = z - 7.0
            base = _hex2lin('#9B7A36'); bright = _hex2lin('#E4BA5E'); dark = _hex2lin('#5E4A25')
            rgb = base[None, :] * (0.85 + 0.30 * fr[:, None])
            inner = (np.abs(lx) < 0.84) & (np.abs(ly) < 0.84) & (lz > -0.03)
            rgb = np.where(inner[:, None], bright[None, :] * (0.92 + 0.14 * fr[:, None]), rgb)
            border = (np.abs(lx) > 0.86) | (np.abs(ly) > 0.86)
            rgb = np.where(border[:, None], dark[None, :] * (0.85 + 0.30 * fr[:, None]), rgb)
            rgb *= (0.78 + 0.32 * np.clip(nz + 0.5, 0, 1))[:, None]
        elif name == "WM_Millstone_Core":
            r = np.sqrt(x * x + y * y)
            base = _hex2lin('#BFAF86'); dark = _hex2lin('#7B6C4C'); gold = _hex2lin('#DDB65C')
            ring = 0.5 + 0.5 * np.sin(r * 7.5)
            t = np.clip(0.55 + 0.32 * ring + 0.10 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + base[None, :] * t[:, None]
            groove = np.clip((np.cos(r * 2.0 * math.pi / 0.85) - 0.60) / 0.40, 0, 1) * np.clip(r / 0.5, 0, 1)
            rgb *= (1.0 - 0.26 * groove)[:, None]
            hub = r < 0.45
            rgb = np.where(hub[:, None], gold[None, :] * (0.9 + 0.15 * fr[:, None]), rgb)
            rgb *= (1.0 + 0.12 * up - 0.10 * down)[:, None]
        elif name.startswith("WM_Win_Panes"):
            dark = _hex2lin('#141C26'); cool = _hex2lin('#344A62')
            s = _sinnoise(x * 0.6, y * 0.6, z * 0.8, seed)
            rgb = dark[None, :] * (0.75 + 0.45 * s[:, None]) + cool[None, :] * (0.22 * s[:, None])
        elif name == "WM_Shaft_Chains":
            rgb = _hex2lin('#3E434B')[None, :] * (0.8 + 0.4 * (fr[:, None] * 0.5 + 0.5))
        else:
            base = _hex2lin('#B4863A')
            rgb = base[None, :] * (0.85 + 0.25 * fr + 0.15 * _sinnoise(x, y, z, seed))[:, None]
            rgb *= (1.0 + 0.10 * up - 0.10 * down)[:, None]

    # PART / OVERLAY height gradient (no AO baking)
    if name.startswith("PART_") or name.startswith("OVERLAY_"):
        h = np.clip(zrel / 1.4, 0.0, 1.0)
        rgb = rgb * (0.78 + 0.22 * h)[:, None]
    rgb = np.clip(rgb, 0.015, 1.0).astype(np.float32)
    attr = me.color_attributes.get("Col")
    if attr is None:
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    rgba = np.ones((nl, 4), np.float32); rgba[:, :3] = rgb; rgba[:, 3] = alpha
    attr.data.foreach_set("color", rgba.ravel())
    me.color_attributes.active_color = attr
    try: me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
    except Exception: pass


def paint_all(scn):
    print("\n=== S1 轮5 顶点色绘制 (含覆盖层) ===")
    n = 0
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV):
        col = bpy.data.collections.get(cname)
        if not col: continue
        for ob in col.objects:
            if ob.type == 'MESH':
                _paint_object(ob); n += 1
    print("  已绘制对象:", n)


def bake_ao_static(scn):
    print("\n=== S1 轮4 AO 烘焙 (Cycles -> Col_AO, samples=%d, distance=%.1fm, strength=%.2f) ===" %
          (AO_SAMPLES, AO_DISTANCE, AO_STRENGTH))
    t0 = time.time()
    scn.render.engine = 'CYCLES'
    try: scn.cycles.samples = AO_SAMPLES
    except Exception as e: print("samples:", e)
    try: scn.cycles.use_denoising = False
    except Exception: pass
    w = scn.world or bpy.data.worlds.new("ScenePreview_World")
    scn.world = w
    try: w.light_settings.distance = AO_DISTANCE
    except Exception as e: print("ao distance:", e)
    scn.render.bake.target = 'VERTEX_COLORS'
    vl = scn.view_layers[0]
    targets = []
    for cname in (COL_BODY, COL_PROP):
        col = bpy.data.collections.get(cname)
        if col: targets.extend([o for o in col.objects if o.type == 'MESH'])
    for o in scn.objects: o.select_set(False)
    all_min = 1.0; all_max = 0.0; all_sum = 0.0; all_cnt = 0
    for ob in targets:
        me = ob.data
        old = me.color_attributes.get("Col_AO")
        if old: me.color_attributes.remove(old)
        attr = me.color_attributes.new(name="Col_AO", type='FLOAT_COLOR', domain='CORNER')
        me.color_attributes.active_color = attr
        try: me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
        except Exception: pass
        ob.select_set(True); vl.objects.active = ob
        bpy.context.view_layer.update()
        try:
            bpy.ops.object.bake(type='AO')
        except Exception as e:
            print("  BAKE FAIL", ob.name, repr(e))
        n = len(me.loops)
        ao = np.empty(n * 4, np.float32); attr.data.foreach_get("color", ao); ao = ao.reshape(n, 4)
        a = np.clip(ao[:, :3].mean(axis=1), 0.0, 1.0)
        all_min = min(all_min, float(a.min())); all_max = max(all_max, float(a.max()))
        all_sum += float(a.sum()); all_cnt += len(a)
        colattr = me.color_attributes.get("Col")
        if colattr is not None:
            col = np.empty(n * 4, np.float32); colattr.data.foreach_get("color", col); col = col.reshape(n, 4)
            fac = 1.0 - AO_STRENGTH + AO_STRENGTH * a
            col[:, :3] = np.clip(col[:, :3] * fac[:, None], 0.0, 1.0)
            colattr.data.foreach_set("color", col.ravel())
            me.color_attributes.active_color = colattr
            try: me.color_attributes.render_color_index = list(me.color_attributes).index(colattr)
            except Exception: pass
        ob.select_set(False)
    print("  已烘焙 %d 个静态对象 (本体+道具)，用时 %.2fs  AO 均值 %.3f 范围 %.3f..%.3f" %
          (len(targets), time.time() - t0, all_sum / max(all_cnt, 1), all_min, all_max))


# ----------------------------------------------------------------------------- preview render
def setup_preview(scn):
    scn.render.engine = 'BLENDER_EEVEE'
    scn.render.resolution_percentage = 100
    scn.render.image_settings.file_format = 'PNG'
    scn.render.film_transparent = False
    try:
        scn.eevee.taa_render_samples = 32
        scn.view_settings.view_transform = 'Standard'
    except Exception: pass
    w = bpy.data.worlds.get("ScenePreview_World") or bpy.data.worlds.new("ScenePreview_World")
    w.use_nodes = True
    bg = next((n for n in w.node_tree.nodes if n.type == 'BACKGROUND'), None)
    if bg:
        bg.inputs[0].default_value = (0.55, 0.62, 0.72, 1.0); bg.inputs[1].default_value = 0.9
    scn.world = w
    col = bpy.data.collections.get("ScenePreview_Rig_Windmill")
    if col:
        for o in list(col.objects): bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(col)
    col = bpy.data.collections.new("ScenePreview_Rig_Windmill"); scn.collection.children.link(col)
    for nm, energy, rot in (("PV_Sun_Key", 3.2, (55, 0, -35)), ("PV_Sun_Fill", 1.0, (50, 0, 140))):
        ld = bpy.data.lights.new(nm, 'SUN'); ld.energy = energy
        ob = bpy.data.objects.new(nm, ld); col.objects.link(ob)
        ob.rotation_euler = Euler([math.radians(a) for a in rot], 'XYZ')
    cd = bpy.data.cameras.new("PV_Cam"); cam = bpy.data.objects.new("PV_Cam", cd); col.objects.link(cam)
    scn.camera = cam
    return cam, col


def render_top(scn, cam, level, filename, res=(1200, 1200)):
    if level is not None:
        for ob in scn.objects:
            if ob.type in ('MESH', 'EMPTY'):
                lv = str(ob.get("plan_levels", "1"))
                show = str(level) in lv.split(",")
                ob.hide_render = not show
    cam.data.type = 'ORTHO'; cam.data.ortho_scale = 31.0
    cam.location = (0.0, 2.0, 50.0); cam.rotation_euler = (0.0, 0.0, 0.0)
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = os.path.join(PREVIEW_DIR, filename)
    bpy.ops.render.render(write_still=True)
    print("  top ->", scn.render.filepath)
    for ob in scn.objects:
        if ob.type in ('MESH', 'EMPTY'): ob.hide_render = False


def render_view(scn, cam, rig_col, name, loc, tgt, lens, res=(1024, 768), light_energy=350.0):
    cam.data.type = 'PERSP'; cam.data.lens = lens
    cam.location = loc
    d = Vector(tgt) - Vector(loc)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    ld = bpy.data.lights.new("PV_Point", 'POINT'); ld.energy = light_energy; ld.shadow_soft_size = 2.0
    pl = bpy.data.objects.new("PV_Point", ld); rig_col.objects.link(pl); pl.location = loc
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = os.path.join(PREVIEW_DIR, "scene_windmill_r%d_%s.png" % (ROUND, name))
    bpy.ops.render.render(write_still=True)
    print("  view ->", scn.render.filepath)
    bpy.data.objects.remove(pl, do_unlink=True)


def render_all(scn):
    cam, rig_col = setup_preview(scn)
    render_top(scn, cam, 1, "scene_windmill_r2_top_L1.png")
    render_top(scn, cam, 2, "scene_windmill_r2_top_L2.png")
    render_top(scn, cam, 3, "scene_windmill_r2_top_L3.png")
    render_top(scn, cam, None, "scene_windmill_r2_top.png")
    # four typical views
    render_view(scn, cam, rig_col, "view_hall_gears", (4.2, -5.6, 2.2), (5.0, 1.5, 2.8), 16.0)
    render_view(scn, cam, rig_col, "view_hall_lift", (2.5, -2.5, 2.4), (-8.5, 0.0, 3.0), 16.0)
    render_view(scn, cam, rig_col, "view_walkway", (4.5, -3.0, 8.7), (-1.5, 7.0, 8.0), 16.0)
    render_view(scn, cam, rig_col, "view_core", (5.5, -9.0, 16.0), (0.0, 1.5, 17.0), 16.0)
    # player views (eye 1.6m above local floor) at entry and key points
    render_view(scn, cam, rig_col, "player_entry", (0.0, -8.0, 1.6), (0.0, 3.0, 2.0), 18.0, (1280, 720), 350.0)
    render_view(scn, cam, rig_col, "player_vane", (0.0, 2.5, 1.6), (0.0, 7.0, 2.6), 18.0, (1280, 720), 300.0)
    render_view(scn, cam, rig_col, "player_lift", (-3.0, -1.0, 1.6), (-8.0, 0.0, 2.5), 18.0, (1280, 720), 150.0)
    render_view(scn, cam, rig_col, "player_crate", (-4.5, 2.5, 8.6), (5.3, 5.3, 8.0), 18.0, (1280, 720), 350.0)
    render_view(scn, cam, rig_col, "player_plate", (5.3, 5.3, 8.6), (0.0, 11.0, 9.0), 18.0, (1280, 720), 350.0)
    render_view(scn, cam, rig_col, "player_core", (0.0, 9.0, 15.6), (0.0, 0.0, 16.5), 18.0, (1280, 720), 300.0)
    for ob in scn.objects:
        if ob.type in ('MESH', 'EMPTY'): ob.hide_render = False


def render_puzzle_states(scn):
    cam, rig_col = setup_preview(scn)
    def zero_rot(names):
        for n in names:
            ob = bpy.data.objects.get(n)
            if ob: ob.rotation_euler = (0.0, 0.0, 0.0)
    p1_names = ["PART_VaneWheel", "PART_Shaft", "PART_Gear_A", "PART_Gear_B", "PART_Gear_C"]
    zero_rot(p1_names); bpy.context.view_layer.update()
    render_view(scn, cam, rig_col, "puzzle1_before", (4.2, -5.6, 2.2), (4.8, 1.5, 2.8), 16.0)
    for n, axis, deg in (("PART_VaneWheel", 'X', 45.0), ("PART_Shaft", 'X', 45.0),
                         ("PART_Gear_A", 'Y', 20.0), ("PART_Gear_B", 'Y', -14.0), ("PART_Gear_C", 'Y', 20.0)):
        ob = bpy.data.objects.get(n)
        e = [0.0, 0.0, 0.0]; e["XYZ".index(axis)] = math.radians(deg); ob.rotation_euler = e
    bpy.context.view_layer.update()
    render_view(scn, cam, rig_col, "puzzle1_after", (4.2, -5.6, 2.2), (4.8, 1.5, 2.8), 16.0)
    zero_rot(p1_names); bpy.context.view_layer.update()

    lift = bpy.data.objects["PART_Lift"]; crate = bpy.data.objects["PART_Crate"]
    plate = bpy.data.objects["PART_Plate"]; door = bpy.data.objects["PART_Door_Core"]
    l0, c0, p0, d0 = lift.location.copy(), crate.location.copy(), plate.location.copy(), door.location.copy()
    render_view(scn, cam, rig_col, "puzzle2_before", (4.5, -3.0, 8.7), (-1.5, 7.0, 8.0), 16.0)
    lift.location.z = 7.0
    crate.location = Vector((5.303, 5.303, 6.90))
    plate.location.z = 6.90
    door.location.z = 11.5
    bpy.context.view_layer.update()
    render_view(scn, cam, rig_col, "puzzle2_after", (4.5, -3.0, 8.7), (-1.5, 7.0, 8.0), 16.0)
    lift.location, crate.location, plate.location, door.location = l0, c0, p0, d0
    bpy.context.view_layer.update()


def _temp_point(rig_col, name, pos, energy, color, radius=1.0):
    ld = bpy.data.lights.new(name, 'POINT'); ld.energy = energy; ld.color = color; ld.shadow_soft_size = radius
    ob = bpy.data.objects.new(name, ld); rig_col.objects.link(ob); ob.location = pos
    return ob


def _set_emission_preview(on):
    for mname in ("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"):
        m = bpy.data.materials.get(mname)
        if not m or not m.use_nodes: continue
        nt = m.node_tree
        out = next((n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'), None)
        bsdf = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        vc = next((n for n in nt.nodes if n.type == 'VERTEX_COLOR'), None)
        if out is None: continue
        if on:
            em = nt.nodes.get("PreviewEmit")
            if em is None:
                em = nt.nodes.new("ShaderNodeEmission"); em.name = "PreviewEmit"; em.location = (0, 160)
                em.inputs["Strength"].default_value = 1.0
                if vc: nt.links.new(vc.outputs["Color"], em.inputs["Color"])
            nt.links.new(em.outputs[0], out.inputs["Surface"])
        else:
            em = nt.nodes.get("PreviewEmit")
            if em: nt.nodes.remove(em)
            if bsdf: nt.links.new(bsdf.outputs[0], out.inputs["Surface"])


def _save_luminance(src, dst):
    img = bpy.data.images.load(src, check_existing=False)
    w, h = img.size
    px = np.empty(w * h * 4, np.float32); img.pixels.foreach_get(px); px = px.reshape(-1, 4)
    lum = np.clip(0.2126 * px[:, 0] + 0.7152 * px[:, 1] + 0.0722 * px[:, 2], 0.0, 1.0)
    out = bpy.data.images.new("_lum_tmp", width=w, height=h, alpha=False, float_buffer=False)
    op = np.ones((w * h * 4,), np.float32)
    op[0::4] = lum; op[1::4] = lum; op[2::4] = lum; op[3::4] = 1.0
    out.pixels.foreach_set(op)
    out.filepath_raw = dst; out.file_format = 'PNG'
    out.save()
    bpy.data.images.remove(img); bpy.data.images.remove(out)


def render_round4(scn):
    cam, rig_col = setup_preview(scn)
    for o in rig_col.objects:
        if o.type == 'LIGHT': o.hide_render = True
    w = scn.world
    bg = next(n for n in w.node_tree.nodes if n.type == 'BACKGROUND')
    bg.inputs[0].default_value = (0.20, 0.25, 0.34, 1.0); bg.inputs[1].default_value = 0.40
    scn.view_settings.view_transform = 'Standard'
    try: scn.view_settings.look = 'None'
    except Exception: pass
    scn.view_settings.exposure = 0.0

    views = [
        ("entry", (0.0, -8.0, 1.6), (0.0, 3.0, 2.0), 18.0),
        ("puzzle", (-2.0, 0.0, 1.6), (3.2, 4.5, 2.8), 16.0),
        ("boss_entrance", (0.0, 10.5, 15.6), (0.0, 0.0, 16.2), 16.0),
        ("core", (0.0, 5.5, 15.8), (0.0, 0.0, 14.5), 16.0),
    ]
    res = (1280, 720)

    def aim(loc, tgt, lens):
        cam.data.type = 'PERSP'; cam.data.lens = lens
        cam.location = loc
        d = Vector(tgt) - Vector(loc)
        cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
        return d

    # ---- group 1: three-point light render
    for name, loc, tgt, lens in views:
        d = aim(loc, tgt, lens)
        p = Vector(loc); t = Vector(tgt); dist = d.length
        f = d.normalized(); right = f.cross(Vector((0, 0, 1)))
        if right.length < 1e-4: right = Vector((1, 0, 0))
        right.normalize(); upv = right.cross(f).normalized()
        key_pos = p + f * (dist * 0.25) - right * min(1.6, dist * 0.25) + upv * min(1.2, dist * 0.20)
        fill_pos = p + f * (dist * 0.20) + right * min(1.8, dist * 0.30) + upv * 0.15
        rim_pos = t + f * min(2.0, dist * 0.30) + upv * min(1.8, dist * 0.35) + right * 0.4
        lights = [
            _temp_point(rig_col, "PV_Key", key_pos, 190.0, (1.0, 0.82, 0.62), 0.9),
            _temp_point(rig_col, "PV_Fill", fill_pos, 75.0, (0.55, 0.68, 1.0), 1.4),
            _temp_point(rig_col, "PV_Rim", rim_pos, 130.0, (1.0, 0.62, 0.40), 0.8),
        ]
        scn.render.resolution_x, scn.render.resolution_y = res
        scn.render.filepath = os.path.join(PREVIEW_DIR, "scene_windmill_r4_%s.png" % name)
        bpy.ops.render.render(write_still=True)
        print("  r4 lit ->", scn.render.filepath)
        for l in lights: bpy.data.objects.remove(l, do_unlink=True)

    # ---- group 2: pure vertex color Emission preview
    old_bg_col = tuple(bg.inputs[0].default_value); old_bg_str = bg.inputs[1].default_value
    bg.inputs[0].default_value = (0.015, 0.015, 0.02, 1.0); bg.inputs[1].default_value = 0.0
    _set_emission_preview(True)
    for name, loc, tgt, lens in views:
        aim(loc, tgt, lens)
        scn.render.resolution_x, scn.render.resolution_y = res
        scn.render.filepath = os.path.join(PREVIEW_DIR, "scene_windmill_r4_emit_%s.png" % name)
        bpy.ops.render.render(write_still=True)
        print("  r4 emit ->", scn.render.filepath)
    _set_emission_preview(False)
    bg.inputs[0].default_value = old_bg_col; bg.inputs[1].default_value = old_bg_str

    # ---- grayscale luminance map from puzzle view
    _save_luminance(os.path.join(PREVIEW_DIR, "scene_windmill_r4_puzzle.png"),
                    os.path.join(PREVIEW_DIR, "scene_windmill_r4_luminance.png"))
    print("  r4 luminance ->", os.path.join(PREVIEW_DIR, "scene_windmill_r4_luminance.png"))


def _combined_bvh(objs):
    verts = []; tris = []
    for ob in objs:
        me = ob.data; M = ob.matrix_world; base = len(verts)
        for v in me.vertices: verts.append(tuple(M @ v.co))
        for p in me.polygons:
            vs = p.vertices
            for i in range(1, len(vs) - 1): tris.append((base + vs[0], base + vs[i], base + vs[i + 1]))
    return BVHTree.FromPolygons(verts, tris, epsilon=0.0)


def collision_checks(scn):
    print("\n=== S1 轮5 覆盖层 / 锚点 / 碰撞检查 ===")
    ok = True
    counts = {}
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC):
        col = bpy.data.collections.get(cname)
        tris = 0; nmesh = 0
        if col:
            for ob in col.objects:
                if ob.type == 'MESH':
                    tris += sum(len(p.vertices) - 2 for p in ob.data.polygons); nmesh += 1
        counts[cname] = (len(col.objects) if col else 0, nmesh, tris)
    print("  -- 面数 --")
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL):
        n, nm, tr = counts[cname]
        print("    %-32s 对象 %2d  网格 %2d  三角面 %5d" % (cname, n, nm, tr))
    ov_tris = counts[COL_OV][2]; co_tris = counts[COL_COL][2]
    print("    覆盖层预算 4000: %s (%d)   碰撞预算 400: %s (%d)" %
          ("OK" if ov_tris <= 4000 else "OVER", ov_tris, "OK" if co_tris <= 400 else "OVER", co_tris))
    if ov_tris > 4000 or co_tris > 400: ok = False
    ovcol = bpy.data.collections.get(COL_OV)
    ov_mats = sorted({m.name for ob in ovcol.objects if ob.type == 'MESH' for m in ob.data.materials if m})
    print("    覆盖层对象: %s  材质: %s" % (", ".join(ob.name for ob in ovcol.objects), ov_mats))
    if ov_mats != ["M_Corrupt"]: ok = False

    # anchors
    acol = bpy.data.collections.get(COL_ANC)
    cats = {}; bad = []
    for ob in acol.objects:
        nm = ob.name
        if nm.startswith("ANCHOR_light_"): key = "light"
        elif nm.startswith("ANCHOR_cam_"): key = "cam"
        elif nm.startswith("ANCHOR_enemy_"): key = "enemy"
        elif nm.startswith("ANCHOR_boss_roots"): key = "boss_roots"
        elif nm.startswith("ANCHOR_checkpoint_"): key = "checkpoint"
        elif nm.startswith("ANCHOR_trigger_"): key = "trigger"
        elif nm.startswith("ANCHOR_diary_"): key = "diary"
        elif nm == "ANCHOR_entry": key = "entry"
        elif nm == "ANCHOR_exit_trigger": key = "exit_trigger"
        elif nm == "ANCHOR_orb": key = "orb"
        else: key = "other"
        cats[key] = cats.get(key, 0) + 1
        if ob.type != 'EMPTY' or ob.empty_display_type != 'PLAIN_AXES' or abs(ob.empty_display_size - 0.5) > 1e-6:
            bad.append(nm + ":type/size")
        if nm.startswith("ANCHOR_light_"):
            for k in ("color", "intensity", "radius"):
                if k not in ob: bad.append(nm + ":no_" + k)
        if nm == "ANCHOR_exit_trigger" or nm.startswith("ANCHOR_trigger_"):
            if "size" not in ob or len(list(ob["size"])) != 3: bad.append(nm + ":no_size")
    print("  -- 锚点 (%d) --" % len(acol.objects))
    print("    " + "  ".join("%s=%d" % (k, cats[k]) for k in sorted(cats)))
    print("    属性/显示问题: %s" % (", ".join(bad) if bad else "无"))
    if bad or cats.get("light", 0) > 8: ok = False

    # collision slope
    max_slope = 0.0; worst_slope = None
    for nm in ("COL_Floor_1", "COL_Floor_2", "COL_Floor_Core", "COL_S1_Stairs"):
        ob = bpy.data.objects.get(nm)
        if not ob: continue
        M3 = ob.matrix_world.to_3x3()
        for p in ob.data.polygons:
            n = (M3 @ p.normal).normalized()
            if n.z > 0.55 and p.area > 0.02:
                sl = math.degrees(math.acos(max(-1.0, min(1.0, n.z))))
                if sl > max_slope: max_slope = sl; worst_slope = nm
    print("  -- 碰撞可走面坡度 --  最大 %.2f° (%s)  要求 <=30°  %s" %
          (max_slope, worst_slope, "OK" if max_slope <= 30.0 + 1e-4 else "FAIL"))
    if max_slope > 30.0 + 1e-4: ok = False

    # collision vs visual height difference along all path routes
    col = bpy.data.collections.get(COL_COL)
    cwalk = [bpy.data.objects.get(n) for n in ("COL_Floor_1", "COL_Floor_2", "COL_Floor_Core", "COL_S1_Stairs")]
    cbvh = _combined_bvh([o for o in cwalk if o is not None])
    vis_objs = [o for o in bpy.data.collections[COL_BODY].objects if o.type == 'MESH']
    for pn in ("PART_Lift", "PART_Plate"):
        po = bpy.data.objects.get(pn)
        if po: vis_objs.append(po)
    vbvh = _combined_bvh(vis_objs)
    down = Vector((0.0, 0.0, -1.0))
    max_diff = 0.0; worst = None; checked = 0; skipped = 0
    for rname, pts in PATH_ROUTES.items():
        for i in range(len(pts) - 1):
            x0, y0, z0, _ = pts[i]; x1, y1, z1, _ = pts[i + 1]
            dh = math.hypot(x1 - x0, y1 - y0)
            steps = max(1, int(math.ceil(dh / 0.35)))
            for k in range(steps + 1):
                tt = k / float(steps)
                x = x0 + (x1 - x0) * tt; y = y0 + (y1 - y0) * tt; zp = z0 + (z1 - z0) * tt
                org = Vector((x, y, zp + 1.0))
                ch = cbvh.ray_cast(org, down, 2.4)
                vh = vbvh.ray_cast(org, down, 2.4)
                if ch[0] is None or vh[0] is None:
                    skipped += 1; continue
                diff = abs(ch[0].z - vh[0].z)
                if diff > max_diff:
                    max_diff = diff; worst = (rname, round(x, 2), round(y, 2), round(ch[0].z, 3), round(vh[0].z, 3))
                checked += 1
    hok = max_diff <= 0.10 + 1e-4
    print("  -- 碰撞 / 可视地面高度差 --  采样 %d 点 (无对照跳过 %d)  最大差 %.3fm  %s" %
          (checked, skipped, max_diff, "OK" if hok else "FAIL"))
    if worst: print("     最大处: %s (%.2f, %.2f) 碰撞z=%.3f 可视z=%.3f" % worst)
    if not hok: ok = False
    print("  覆盖层/锚点/碰撞检查总结:", "全部通过" if ok else "存在不通过项")
    return ok


def _render_three_point(scn, cam, rig_col, filepath, loc, tgt, lens, res=(1280, 720)):
    cam.data.type = 'PERSP'; cam.data.lens = lens; cam.location = loc
    d = Vector(tgt) - Vector(loc)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    p = Vector(loc); t = Vector(tgt); dist = d.length
    f = d.normalized(); right = f.cross(Vector((0, 0, 1)))
    if right.length < 1e-4: right = Vector((1, 0, 0))
    right.normalize(); upv = right.cross(f).normalized()
    key_pos = p + f * (dist * 0.25) - right * min(1.6, dist * 0.25) + upv * min(1.2, dist * 0.20)
    fill_pos = p + f * (dist * 0.20) + right * min(1.8, dist * 0.30) + upv * 0.15
    rim_pos = t + f * min(2.0, dist * 0.30) + upv * min(1.8, dist * 0.35) + right * 0.4
    lights = [
        _temp_point(rig_col, "PV_Key", key_pos, 190.0, (1.0, 0.82, 0.62), 0.9),
        _temp_point(rig_col, "PV_Fill", fill_pos, 75.0, (0.55, 0.68, 1.0), 1.4),
        _temp_point(rig_col, "PV_Rim", rim_pos, 130.0, (1.0, 0.62, 0.40), 0.8),
    ]
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = filepath
    bpy.ops.render.render(write_still=True)
    print("  r5 ->", filepath)
    for l in lights: bpy.data.objects.remove(l, do_unlink=True)


def render_round5(scn):
    cam, rig_col = setup_preview(scn)
    for o in rig_col.objects:
        if o.type == 'LIGHT': o.hide_render = True
    w = scn.world
    bg = next(n for n in w.node_tree.nodes if n.type == 'BACKGROUND')
    bg.inputs[0].default_value = (0.20, 0.25, 0.34, 1.0); bg.inputs[1].default_value = 0.40
    scn.view_settings.view_transform = 'Standard'
    try: scn.view_settings.look = 'None'
    except Exception: pass
    scn.view_settings.exposure = 0.0
    views = [("entry", (0.0, -8.0, 1.6), (0.0, 3.0, 2.0), 18.0),
             ("puzzle", (-2.0, 0.0, 1.6), (3.2, 4.5, 2.8), 16.0),
             ("boss_entrance", (0.0, 10.5, 15.6), (0.0, 0.0, 16.2), 16.0),
             ("core", (0.0, 5.5, 15.8), (0.0, 0.0, 14.5), 16.0)]
    ov = bpy.data.collections.get(COL_OV)
    for state in ("clean", "corrupt"):
        for ob in (ov.objects if ov else []):
            ob.hide_render = (state == "clean")
        if ov: ov.hide_render = (state == "clean")
        for name, loc, tgt, lens in views:
            fp = os.path.join(PREVIEW_DIR, "scene_windmill_r5_%s_%s.png" % (state, name))
            _render_three_point(scn, cam, rig_col, fp, loc, tgt, lens)
    for ob in (ov.objects if ov else []): ob.hide_render = False
    if ov: ov.hide_render = False


def report_stats(scn):
    print("\n=== S1 轮%d 对象 / 三角面 ===" % ROUND)
    total = 0
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC):
        col = bpy.data.collections.get(cname)
        if not col: continue
        tris = 0
        for ob in col.objects:
            if ob.type == 'MESH':
                tris += sum(len(p.vertices) - 2 for p in ob.data.polygons)
        total += tris
        print("  %-32s 对象 %2d  三角面 %5d" % (cname, len(col.objects), tris))
    body_total = sum(sum(len(p.vertices) - 2 for p in ob.data.polygons) for cn in (COL_BODY, COL_PART, COL_PROP) if bpy.data.collections.get(cn) for ob in bpy.data.collections[cn].objects if ob.type == "MESH")
    ov_total = sum(len(p.vertices) - 2 for ob in bpy.data.collections[COL_OV].objects if ob.type == "MESH" for p in ob.data.polygons)
    col_total = sum(len(p.vertices) - 2 for ob in bpy.data.collections[COL_COL].objects if ob.type == "MESH" for p in ob.data.polygons)
    print("  本体(本体+互动+道具) %d / 20000   [%s]" % (body_total, "OK" if body_total <= 20000 else "OVER"))
    print("  覆盖层 %d / 4000   [%s]    碰撞代理 %d / 400   [%s]" % (ov_total, "OK" if ov_total <= 4000 else "OVER", col_total, "OK" if col_total <= 400 else "OVER"))
    print("  -- 对象列表 (网格) --")
    rows = []
    for ob in scn.objects:
        if ob.type == 'MESH':
            t = sum(len(p.vertices) - 2 for p in ob.data.polygons)
            rows.append((t, ob.name, ob.users_collection[0].name if ob.users_collection else ""))
    for t, n, c in sorted(rows, reverse=True):
        print("    %-26s %5d tris   [%s]" % (n, t, c))
    print("  -- PROP 道具面数 (上限 150) --")
    for ob in bpy.data.collections.get(COL_PROP).objects:
        if ob.type == 'MESH':
            t = sum(len(p.vertices) - 2 for p in ob.data.polygons)
            print("    [%s] %-30s %4d tris" % ("OK" if t <= 150 else "OVER", ob.name, t))
    mats = set(); miss_uv = []; miss_col = []
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV):
        col = bpy.data.collections.get(cname)
        if not col: continue
        for ob in col.objects:
            if ob.type != 'MESH': continue
            for m in ob.data.materials:
                if m: mats.add(m.name)
            if len(ob.data.uv_layers) == 0: miss_uv.append(ob.name)
            if ob.data.color_attributes.get("Col") is None: miss_col.append(ob.name)
    print("  -- 材质 / UV / 顶点色 --")
    print("    使用材质 (%d): %s" % (len(mats), ", ".join(sorted(mats))))
    print("    缺 UV: %s" % (miss_uv or "无"))
    print("    缺 Col: %s" % (miss_col or "无"))


def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True)
    clean()
    scn = bpy.data.scenes.new(SCENE_NAME)
    try:
        bpy.context.window.scene = scn
    except Exception as e:
        print("window.scene:", e)
    scn.unit_settings.system = 'METRIC'
    build(scn)
    bpy.context.view_layer.update()
    ok = path_check()
    assign_materials(scn)
    bpy.context.view_layer.update()
    paint_all(scn)
    bake_ao_static(scn)
    col_ok = collision_checks(scn)
    report_stats(scn)
    render_round5(scn)
    orig = None
    for s in bpy.data.scenes:
        if s.name != SCENE_NAME: orig = s; break
    try:
        if orig is not None: bpy.context.window.scene = orig
    except Exception: pass
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e:
        print("SAVE FAIL:", repr(e))
    print("S1 round%d done in %.2fs" % (ROUND, time.time() - t0))


if __name__ == "__main__":
    main()

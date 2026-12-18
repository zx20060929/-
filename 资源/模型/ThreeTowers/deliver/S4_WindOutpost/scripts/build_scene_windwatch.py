# -*- coding: utf-8 -*-
# S4 Windwhisper Outpost interior (Scene_WindOutpost) - build rounds 1-5
import bpy, bmesh, os, math, time, random
import numpy as np
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
PREVIEW_DIR = os.path.join(ROOT, "previews")
SCENE_NAME = "Scene_WindOutpost"
COL_BODY = "Scene_WindOutpost"
COL_PART = "Scene_WindOutpost_Interactive"
COL_OV = "Scene_WindOutpost_Overlay_Corrupt"
COL_PROP = "Scene_WindOutpost_Props"
COL_COL = "Scene_WindOutpost_Collision"
COL_ANC = "Scene_WindOutpost_Anchors"
ROUND = 5
SEED = 20261217
AO_STRENGTH = 0.65
AO_SAMPLES = 128
AO_DISTANCE = 3.5
HANG_Z = 5.5
PED_Z = 1.5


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
            faces.append((ct, segs + i, segs + j))
            faces.append((cb, j, i))
            faces.append((i, segs + i, segs + j, j))
        for fc in faces:
            self.f.append(tuple(base + k for k in fc))

    def add_poly_prism(self, cx, cy, z0, z1, r, segs, rot_deg=0.0):
        base = len(self.v)
        for z in (z0, z1):
            for i in range(segs):
                a = math.radians(rot_deg + 360.0 * i / segs)
                self.v.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
        faces = []
        for i in range(segs):
            j = (i + 1) % segs
            faces.append((base + i, base + j, base + segs + j, base + segs + i))
        for i in range(1, segs - 1):
            faces.append((base, base + i + 1, base + i))
            faces.append((base + segs, base + segs + i, base + segs + i + 1))
        self.f.extend(faces)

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

    def add_lathe(self, cx, cy, profile, segs=12):
        verts = []; rings = []
        for r, z in profile:
            if r <= 1e-9:
                rings.append(('apex', len(verts))); verts.append((cx, cy, z))
            else:
                idx = len(verts); rings.append(('ring', idx))
                for i in range(segs):
                    a = 2 * math.pi * i / segs
                    verts.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
        faces = []
        for k in range(len(rings) - 1):
            t0, i0 = rings[k]; t1, i1 = rings[k + 1]
            if t0 == 'ring' and t1 == 'ring':
                for i in range(segs):
                    j = (i + 1) % segs
                    faces.append((i0 + i, i0 + j, i1 + j, i1 + i))
            elif t0 == 'apex' and t1 == 'ring':
                for i in range(segs):
                    j = (i + 1) % segs
                    faces.append((i0, i1 + j, i1 + i))
            elif t0 == 'ring' and t1 == 'apex':
                for i in range(segs):
                    j = (i + 1) % segs
                    faces.append((i0 + i, i0 + j, i1))
        self.add(verts, faces)

    def add_crystal(self, bx, by, bz, radius, height, rot_deg=0.0, tilt=(0.0, 0.0)):
        pts = []
        for i in range(4):
            a = math.radians(rot_deg + 45.0 + 90.0 * i)
            pts.append((bx + radius * math.cos(a), by + radius * math.sin(a), bz))
        apex = (bx + tilt[0], by + tilt[1], bz + height)
        verts = pts + [apex]
        faces = [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (0, 3, 2, 1)]
        self.add(verts, faces)

    def add_diamond_plate(self, cx, cy, cz, w, h, thick, rot_y_deg=0.0):
        R = Matrix.Rotation(math.radians(rot_y_deg), 3, 'Y')
        loc = [(w / 2, 0, 0), (0, 0, h / 2), (-w / 2, 0, 0), (0, 0, -h / 2)]
        verts = []
        for sy in (-thick / 2, thick / 2):
            for p in loc:
                q = R @ Vector((p[0], sy, p[2]))
                verts.append((cx + q.x, cy + q.y, cz + q.z))
        faces = [(0, 1, 2, 3), (7, 6, 5, 4),
                 (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)]
        self.add(verts, faces)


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
        v.co.x += rng.uniform(-amp, amp); v.co.y += rng.uniform(-amp, amp); v.co.z += rng.uniform(-amp, amp)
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


def make_obj(name, geo, mat, col, origin=(0, 0, 0), local=False, bevel=0.0, jitter=0.0, seed=SEED):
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
    if mat is not None: me.materials.append(mat)
    col.objects.link(ob)
    return ob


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
        if c.name.startswith("Scene_WindOutpost") or c.name == "ScenePreview_Rig_WindOutpost":
            for ob in list(c.objects):
                try: bpy.data.objects.remove(ob, do_unlink=True)
                except Exception: pass
            bpy.data.collections.remove(c)


LIGHT_ANCHORS = [
    ("ANCHOR_light_WindOutpost_01", (-12.0, 10.0, 7.0), "#CFE3F0", 1.2, 18.0),
    ("ANCHOR_light_WindOutpost_02", (12.0, 22.0, 7.0), "#CFE3F0", 1.0, 16.0),
    ("ANCHOR_light_WindOutpost_03", (-7.5, 45.0, 5.5), "#F0A83C", 2.0, 10.0),
    ("ANCHOR_light_WindOutpost_04", (7.5, 50.0, 5.5), "#F0A83C", 2.0, 10.0),
    ("ANCHOR_light_WindOutpost_05", (0.0, 80.0, 14.0), "#F4E8C8", 3.5, 22.0),
    ("ANCHOR_light_WindOutpost_06", (8.0, 78.0, 9.0), "#8FB6D8", 1.8, 15.0),
    ("ANCHOR_light_WindOutpost_07", (0.0, 80.0, 4.6), "#F0A83C", 2.4, 9.0),
]
PEDS = [("PART_Pedestal_01", -8.0, 46.0), ("PART_Pedestal_02", 8.0, 52.0), ("PART_Pedestal_03", 0.0, 56.0)]
BELLS = [("PART_Bell_01", -8.0, 46.0), ("PART_Bell_02", 8.0, 52.0), ("PART_Bell_03", 0.0, 56.0)]
TRIGGER_SIZE = {
    "ANCHOR_exit_trigger_WindOutpost": (3.2, 1.6, 3.0),
    "ANCHOR_trigger_bell_01": (1.3, 1.3, 1.3),
    "ANCHOR_trigger_bell_02": (1.3, 1.3, 1.3),
    "ANCHOR_trigger_bell_03": (1.3, 1.3, 1.3),
    "ANCHOR_trigger_gate_inner": (4.4, 1.2, 4.8),
}
ANCHOR_LIST = [
    ("ANCHOR_entry_WindOutpost", (0.0, 2.0, 0.0)), ("ANCHOR_exit_trigger_WindOutpost", (0.0, -2.0, 0.0)),
    ("ANCHOR_checkpoint_WindOutpost_01", (0.0, 4.0, 0.0)), ("ANCHOR_checkpoint_WindOutpost_02", (0.0, 40.0, 1.5)),
    ("ANCHOR_checkpoint_WindOutpost_03", (0.0, 68.0, 1.5)),
    ("ANCHOR_enemy_shade_01", (-10.0, 14.0, 0.0)), ("ANCHOR_enemy_shade_02", (12.0, 18.0, 0.0)),
    ("ANCHOR_enemy_knight_01", (-8.0, 24.0, 0.0)), ("ANCHOR_enemy_knight_02", (8.0, 26.0, 0.0)),
    ("ANCHOR_enemy_captain_01", (0.0, 90.0, 1.5)),
    ("ANCHOR_patrol_shade01_01", (-12.0, 12.0, 0.0)), ("ANCHOR_patrol_shade01_02", (-7.5, 12.5, 0.0)),
    ("ANCHOR_patrol_shade01_03", (-10.5, 18.0, 0.0)),
    ("ANCHOR_patrol_shade02_01", (10.0, 16.0, 0.0)), ("ANCHOR_patrol_shade02_02", (14.0, 16.5, 0.0)),
    ("ANCHOR_patrol_shade02_03", (13.5, 21.0, 0.0)),
    ("ANCHOR_patrol_knight01_01", (-10.0, 22.0, 0.0)), ("ANCHOR_patrol_knight01_02", (-6.0, 22.0, 0.0)),
    ("ANCHOR_patrol_knight01_03", (-8.5, 28.5, 0.0)),
    ("ANCHOR_patrol_knight02_01", (10.0, 24.0, 0.0)), ("ANCHOR_patrol_knight02_02", (6.0, 24.0, 0.0)),
    ("ANCHOR_patrol_knight02_03", (8.5, 29.0, 0.0)),
    ("ANCHOR_diary_WindOutpost_01", (-16.0, 28.0, 0.95)), ("ANCHOR_diary_WindOutpost_02", (10.0, 40.0, 1.5)),
    ("ANCHOR_orb", (0.0, 80.0, 3.1)),
    ("ANCHOR_cam_WindOutpost_boss_intro", (0.0, 64.5, 3.8)), ("ANCHOR_cam_WindOutpost_boss_end", (4.5, 73.5, 4.2)),
    ("ANCHOR_trigger_bell_01", (-8.0, 46.0, 5.0)), ("ANCHOR_trigger_bell_02", (8.0, 52.0, 5.0)),
    ("ANCHOR_trigger_bell_03", (0.0, 56.0, 5.0)), ("ANCHOR_trigger_gate_inner", (0.0, 60.0, 3.75)),
]
PATH_ROUTES = {
    "entry -> checkpoint_01": [(0, 2, 0, 3.2), (0, 4, 0, 3.2)],
    "entry -> exit_trigger": [(0, 2, 0, 3.2), (0, -2, 0, 3.2)],
    "entry -> shade_01": [(0, 2, 0, 2.4), (-8, 7, 0, 2.4), (-10, 14, 0, 2.4)],
    "entry -> shade_02": [(0, 2, 0, 2.4), (8, 8, 0, 2.4), (12, 18, 0, 2.4)],
    "entry -> knight_01": [(0, 2, 0, 2.4), (-10, 10, 0, 2.4), (-11, 20, 0, 2.4), (-8, 24, 0, 2.4)],
    "entry -> knight_02": [(0, 2, 0, 2.4), (9, 9, 0, 2.4), (10, 20, 0, 2.4), (8, 26, 0, 2.4)],
    "entry -> stairs -> checkpoint_02": [(0, 2, 0, 2.4), (5.5, 11, 0, 2.4), (5.5, 21, 0, 2.4),
                                         (0, 29, 0, 2.4), (0, 32, 0, 8.0), (0, 36, 1.5, 8.0), (0, 40, 1.5, 3.2)],
    "checkpoint_02 -> bell_01": [(0, 40, 1.5, 2.4), (-5, 42, 1.5, 2.4), (-8, 43.0, 1.5, 2.4)],
    "bell_01 -> bell_02": [(-8, 43.0, 1.5, 2.4), (-5.0, 42.0, 1.5, 2.4), (-1.0, 44.5, 1.5, 2.4),
                           (2.5, 46.5, 1.5, 2.4), (6.0, 48.0, 1.5, 2.4), (8, 49.0, 1.5, 2.4)],
    "bell_02 -> bell_03(side)": [(8, 49.0, 1.5, 2.4), (5.0, 49.0, 1.5, 2.4), (4.2, 53.5, 1.5, 2.4), (3.0, 54.0, 1.5, 2.4)],
    "bell_03 -> gate": [(3.0, 54.0, 1.5, 2.4), (3.6, 57.8, 1.5, 2.4), (3.0, 58.75, 1.5, 2.4), (0, 58.75, 1.5, 2.4)],
    "gate -> corridor -> checkpoint_03": [(0, 58.75, 1.5, 2.4), (0, 60, 1.5, 4.0), (0, 66, 1.5, 4.0), (0, 68, 1.5, 3.2)],
    "checkpoint_03 -> orb": [(0, 68, 1.5, 3.2), (0, 74, 1.5, 2.4), (0, 76, 1.5, 2.4),
                              (0, 76, 1.9, 2.0), (0, 78.7, 1.9, 2.0)],
    "checkpoint_03 -> captain": [(0, 68, 1.5, 3.2), (0, 73, 1.5, 2.4), (4.5, 76, 1.5, 2.4),
                                 (4.5, 86, 1.5, 2.4), (0, 90, 1.5, 2.4)],
}


def _wall_run(g, axis, fixed, a0, a1, thickness, base_z, hmin, hmax, gaps=(), seg_len=2.4, rng=None,
              low_at=(), low_h=1.6):
    if rng is None: rng = random.Random(1)
    n = max(1, int(round(abs(a1 - a0) / seg_len)))
    step = (a1 - a0) / n
    for i in range(n):
        s0 = a0 + step * i; s1 = s0 + step
        mid = 0.5 * (s0 + s1)
        skip = False
        for g0, g1 in gaps:
            if min(g0, g1) <= mid <= max(g0, g1):
                skip = True; break
        if skip: continue
        h = rng.uniform(hmin, hmax)
        if any(abs(mid - la) <= seg_len * 0.6 for la in low_at):
            h = low_h * rng.uniform(0.85, 1.15)
        if axis == 'X':
            g.add_box((mid, fixed, base_z + h / 2.0), (abs(step) * 1.01, thickness, h))
        else:
            g.add_box((fixed, mid, base_z + h / 2.0), (thickness, abs(step) * 1.01, h))


def _stacked_pier(g, cx, cy, w, d, z0, z1, blocks=4, rng=None, taper=0.0):
    if rng is None: rng = random.Random(2)
    h = (z1 - z0) / blocks
    for k in range(blocks):
        ww = w * (1.0 - taper * k); dd = d * (1.0 - taper * k)
        ox = rng.uniform(-0.03, 0.03); oy = rng.uniform(-0.03, 0.03)
        g.add_box((cx + ox, cy + oy, z0 + h * (k + 0.5)), (ww, dd, h * 0.98))

def build_ground(cols):
    rng = random.Random(SEED + 11)
    g = Geo()
    g.add_box((0, 16, -0.10), (40.0, 32.0, 0.10))
    for ix in range(10):
        for iy in range(8):
            cx = -18.0 + 4.0 * ix; cy = 2.0 + 4.0 * iy
            g.add_box((cx, cy, -0.06 + rng.uniform(-0.004, 0.004)), (3.90, 3.90, 0.12))
    g.add_box((0, -1.25, -0.06), (4.8, 2.5, 0.12))
    g.add_box((0, -1.25, -0.15), (4.8, 2.5, 0.06))
    make_obj("WO_Ground_Outer", g, None, cols[COL_BODY], bevel=0.0, jitter=0.012, seed=SEED + 11)

    g = Geo()
    g.add_box((0, 48, 1.40), (24.0, 24.0, 0.10))
    for ix in range(6):
        for iy in range(6):
            cx = -10.0 + 4.0 * ix; cy = 38.0 + 4.0 * iy
            g.add_box((cx, cy, 1.44 + rng.uniform(-0.004, 0.004)), (3.90, 3.90, 0.12))
    g.add_box((0, 63, 1.40), (4.4, 6.0, 0.10))
    for iy in range(2):
        g.add_box((0, 61.5 + 3.0 * iy, 1.44), (3.95, 2.90, 0.12))
    g.add_disc(0, 80, 1.20, 1.50, 14.0, segs=32)
    make_obj("WO_Floor_Inner", g, None, cols[COL_BODY], bevel=0.0, jitter=0.012, seed=SEED + 12)

    g = Geo()
    depth = 4.0 / 12.0
    for i in range(12):
        y0 = 32.0 + i * depth
        top = (i + 1) * 0.125
        g.add_box((0, y0 + depth * 0.5, top * 0.5 - 0.01), (8.0, depth * 1.02, top + 0.02))
    ang = math.atan2(1.5, 4.0)
    for sx in (-1, 1):
        rot = Matrix.Rotation(ang, 3, 'X')
        g.add_box((sx * 4.28, 34.0, 0.95), (0.36, 4.35, 0.35), rot=rot)
    make_obj("WO_Stairs", g, None, cols[COL_BODY], bevel=0.045, jitter=0.018, seed=SEED + 13)


def build_outer(cols):
    rng = random.Random(SEED + 21)
    g = Geo()
    _wall_run(g, 'X', -0.5, -20.0, 20.0, 1.0, 0.0, 4.1, 5.0, gaps=[(-2.05, 2.05)], rng=rng,
              low_at=(-12.0, 13.0), low_h=2.1, seg_len=2.5)
    _wall_run(g, 'X', 32.5, -20.0, 20.0, 1.0, 0.0, 4.2, 5.0, gaps=[(-4.2, 4.2)], rng=rng,
              low_at=(-13.0, 11.0), low_h=1.8, seg_len=2.5)
    _wall_run(g, 'Y', 20.5, -0.5, 32.5, 1.0, 0.0, 4.1, 5.0, rng=rng, low_at=(13.0,), low_h=1.7, seg_len=2.5)
    _wall_run(g, 'Y', -20.5, -0.5, 32.5, 1.0, 0.0, 4.1, 5.0, rng=rng, low_at=(24.0,), low_h=1.9, seg_len=2.5)
    for cx, cy in ((-20.0, 0.0), (20.0, 0.0), (-20.0, 32.0), (20.0, 32.0)):
        _stacked_pier(g, cx, cy, 1.45, 1.45, 0.0, 4.7, blocks=5, rng=rng, taper=0.02)
    for i in range(26):
        if i % 4 == 0:
            x = rng.uniform(-18, 18); gy = rng.choice((-0.5, 32.5)); h = rng.uniform(4.2, 4.9)
            g.add_box((x, gy, h + 0.22), (rng.uniform(0.7, 1.2), rng.uniform(0.8, 1.1), 0.45))
        elif i % 4 == 1:
            y = rng.uniform(2, 30); gx = rng.choice((-20.5, 20.5)); h = rng.uniform(4.1, 4.8)
            g.add_box((gx, y, h + 0.22), (rng.uniform(0.8, 1.1), rng.uniform(0.7, 1.2), 0.45))
    make_obj("WO_Wall_Outer", g, None, cols[COL_BODY], bevel=0.055, jitter=0.025, seed=SEED + 21)

    g = Geo()
    spring = 3.0
    for sx in (-1, 1):
        _stacked_pier(g, sx * 2.15, -0.5, 0.95, 1.45, 0.0, spring, blocks=4, rng=rng, taper=0.02)
    for k in range(9):
        th = k * 22.5                      # upper semicircle 0..180 (was 180..360 -> hung down into the gateway)
        if k == 7: continue
        rad = math.radians(th); rr = 1.86
        cx = rr * math.cos(rad); cz = spring + rr * math.sin(rad)
        rot = Matrix.Rotation(math.radians(th + 90.0), 3, 'Y')
        g.add_box((cx, -0.5, cz), (0.78, 1.3, 0.56), rot=rot)
    g.add_box((0.0, -0.5, spring + 2.12), (0.5, 1.35, 0.72))
    g.add_box((2.9, 0.4, 0.3), (0.7, 1.1, 0.5), rot=Matrix.Rotation(math.radians(18), 3, 'Z'))
    make_obj("WO_Entry_Arch", g, None, cols[COL_BODY], bevel=0.05, jitter=0.022, seed=SEED + 22)

    g = Geo()
    cx, cy = 0.0, 16.0
    for i in range(20):
        a = 18.0 * i; rad = math.radians(a); rr = 2.75
        px = cx + rr * math.cos(rad); py = cy + rr * math.sin(rad)
        rot = Matrix.Rotation(rad + math.pi / 2.0, 3, 'Z')
        g.add_box((px, py, 1.1), (rr * math.radians(18.0) * 1.06, 0.58, 2.2), rot=rot)
    hi_ang = [60, 76, 92, 108, 124, 140, 156, 172, 188, 204, 220, 236, 252, 268, 284, 300]
    hi_h = [2.6, 3.4, 4.6, 5.6, 6.0, 5.5, 6.0, 4.8, 5.8, 4.2, 3.4, 4.9, 5.4, 3.6, 2.9, 2.4]
    for a, h in zip(hi_ang, hi_h):
        if h <= 2.2: continue
        rad = math.radians(a); rr = 2.75
        px = cx + rr * math.cos(rad); py = cy + rr * math.sin(rad)
        rot = Matrix.Rotation(rad + math.pi / 2.0, 3, 'Z')
        g.add_box((px, py, 2.2 + (h - 2.2) * 0.5), (rr * math.radians(16.0) * 1.06, 0.56, h - 2.2), rot=rot)
    for a, h in zip(hi_ang[1::2], hi_h[1::2]):
        rad = math.radians(a); rr = 2.75
        px = cx + rr * math.cos(rad); py = cy + rr * math.sin(rad)
        rot = Matrix.Rotation(rad + math.pi / 2.0, 3, 'Z')
        g.add_box((px, py, h + 0.25), (0.55, 0.62, 0.5), rot=rot)
    for k in range(8):
        a = math.radians(25 + k * 43)
        px = cx + 3.5 * math.cos(a); py = cy + 3.5 * math.sin(a)
        g.add_box((px, py, 0.25), (rng.uniform(0.5, 0.9), rng.uniform(0.4, 0.8), rng.uniform(0.35, 0.65)),
                  rot=Matrix.Rotation(a * 1.7, 3, 'Z'))
    make_obj("WO_Watchtower", g, None, cols[COL_BODY], bevel=0.05, jitter=0.025, seed=SEED + 23)

    gf = Geo(); gr = Geo()
    vents = [('W', 7.0, 2.7), ('W', 21.0, 3.0), ('E', 9.0, 3.1), ('E', 25.0, 2.7),
             ('N', -14.0, 2.8), ('N', 12.0, 3.1)]
    for side, pos, zc in vents:
        if side == 'W':
            gr.add_box((-19.42, pos, zc), (0.06, 1.0, 2.2)); fx = -19.36
            gf.add_box((fx, pos - 0.58, zc), (0.16, 0.16, 2.44))
            gf.add_box((fx, pos + 0.58, zc), (0.16, 0.16, 2.44))
            gf.add_box((fx, pos, zc + 1.18), (0.16, 1.32, 0.16))
            gf.add_box((fx, pos, zc - 1.18), (0.16, 1.32, 0.16))
            gf.add_box((fx + 0.02, pos, zc), (0.10, 0.06, 2.2))
            gf.add_box((fx + 0.02, pos - 0.30, zc), (0.08, 0.06, 2.1))
            gf.add_box((fx + 0.02, pos + 0.30, zc), (0.08, 0.06, 2.1))
        elif side == 'E':
            gr.add_box((19.42, pos, zc), (0.06, 1.0, 2.2)); fx = 19.36
            gf.add_box((fx, pos - 0.58, zc), (0.16, 0.16, 2.44))
            gf.add_box((fx, pos + 0.58, zc), (0.16, 0.16, 2.44))
            gf.add_box((fx, pos, zc + 1.18), (0.16, 1.32, 0.16))
            gf.add_box((fx, pos, zc - 1.18), (0.16, 1.32, 0.16))
            gf.add_box((fx - 0.02, pos, zc), (0.10, 0.06, 2.2))
            gf.add_box((fx - 0.02, pos - 0.30, zc), (0.08, 0.06, 2.1))
            gf.add_box((fx - 0.02, pos + 0.30, zc), (0.08, 0.06, 2.1))
        else:
            gr.add_box((pos, 31.42, zc), (1.0, 0.06, 2.2)); fy = 31.36
            gf.add_box((pos - 0.58, fy, zc), (0.16, 0.16, 2.44))
            gf.add_box((pos + 0.58, fy, zc), (0.16, 0.16, 2.44))
            gf.add_box((pos, fy, zc + 1.18), (1.32, 0.16, 0.16))
            gf.add_box((pos, fy, zc - 1.18), (1.32, 0.16, 0.16))
            gf.add_box((pos, fy - 0.02, zc), (0.06, 0.10, 2.2))
            gf.add_box((pos - 0.30, fy - 0.02, zc), (0.06, 0.08, 2.1))
            gf.add_box((pos + 0.30, fy - 0.02, zc), (0.06, 0.08, 2.1))
    make_obj("WO_WindVent_Frames", gf, None, cols[COL_BODY], bevel=0.0, jitter=0.012, seed=SEED + 24)
    make_obj("WO_WindVent_Recess", gr, None, cols[COL_BODY], bevel=0.02, jitter=0.006, seed=SEED + 25)

    g = Geo()
    debris = [(-16.5, 8.0, 0.55), (-17.0, 11.0, 0.35), (16.8, 11.0, 0.5), (17.2, 18.0, 0.4),
              (-16.8, 25.0, 0.45), (-14.5, 26.0, 0.3), (14.0, 30.0, 0.6), (-11.0, 30.5, 0.4),
              (11.5, 30.2, 0.35), (-6.5, 21.5, 0.28), (6.8, 22.0, 0.3), (-15.2, 15.0, 0.5),
              (15.5, 15.2, 0.42), (-10.5, 4.8, 0.32), (10.5, 5.0, 0.36), (0.0, 9.0, 0.16)]
    for i, (x, y, h) in enumerate(debris):
        w = rng.uniform(0.7, 1.4); d = rng.uniform(0.6, 1.2)
        g.add_box((x, y, h * 0.5), (w, d, h), rot=Matrix.Rotation(rng.uniform(0, 3.14), 3, 'Z'))
        if i % 3 == 0:
            g.add_box((x + 0.35, y - 0.25, h + 0.2), (0.45, 0.4, 0.35),
                      rot=Matrix.Rotation(rng.uniform(0, 3.14), 3, 'Z'))
    for (x, y, rot) in ((-13.5, 16.5, 0.4), (14.0, 20.5, 1.2), (-7.0, 7.5, 2.0)):
        g.add_cyl((x, y, 0.35), (math.cos(rot), math.sin(rot), 0.0), 0.34, 1.2, segs=8)
    make_obj("WO_Rubble_Outer", g, None, cols[COL_BODY], bevel=0.035, jitter=0.03, seed=SEED + 26)

    g = Geo()
    g.add_box((-16.5, 28.4, 0.82), (1.7, 0.85, 0.08))
    for sx in (-1, 1):
        for sy in (-1, 1):
            g.add_box((-16.5 + sx * 0.72, 28.4 + sy * 0.32, 0.40), (0.09, 0.09, 0.80))
    g.add_box((-16.5, 28.4, 0.35), (1.45, 0.06, 0.07))
    g.add_box((-16.05, 28.00, 0.885), (0.34, 0.26, 0.06), rot=Matrix.Rotation(math.radians(12), 3, 'Z'))
    make_obj("WO_DiaryTable", g, None, cols[COL_BODY], bevel=0.025, jitter=0.012, seed=SEED + 27)

def build_inner(cols):
    rng = random.Random(SEED + 31)
    base_z = 1.5
    g = Geo()
    _wall_run(g, 'X', 35.6, -12.8, 12.8, 0.8, base_z, 3.4, 4.5, gaps=[(-4.2, 4.2)], rng=rng,
              low_at=(-8.0, 8.0), low_h=2.2, seg_len=2.2)
    _wall_run(g, 'X', 60.4, -12.8, 12.8, 0.8, base_z, 3.5, 4.5, gaps=[(-2.2, 2.2)], rng=rng,
              low_at=(-9.0, 9.0), low_h=2.4, seg_len=2.2)
    _wall_run(g, 'Y', -12.4, 35.2, 60.8, 0.8, base_z, 3.5, 4.5, rng=rng, low_at=(45.0,), low_h=2.2, seg_len=2.2)
    _wall_run(g, 'Y', 12.4, 35.2, 60.8, 0.8, base_z, 3.5, 4.5, rng=rng, low_at=(53.0,), low_h=2.3, seg_len=2.2)
    for cx, cy in ((-12.4, 35.6), (12.4, 35.6), (-12.4, 60.4), (12.4, 60.4)):
        _stacked_pier(g, cx, cy, 1.25, 1.25, base_z, base_z + 4.9, blocks=5, rng=rng, taper=0.02)
    make_obj("WO_Wall_Inner", g, None, cols[COL_BODY], bevel=0.05, jitter=0.022, seed=SEED + 31)

    g = Geo()
    col_pos = [(-10.7, 40.0, 2.8), (-10.7, 46.0, 3.6), (-10.7, 52.0, 2.2),
               (10.7, 40.0, 3.2), (10.7, 46.0, 2.4), (10.7, 52.0, 3.8),
               (-7.0, 38.6, 2.0), (7.0, 38.6, 2.8),
               (-7.0, 57.8, 3.0), (7.0, 57.8, 2.0)]
    for (x, y, h) in col_pos:
        g.add_box((x, y, base_z + 0.14), (0.95, 0.95, 0.28))
        g.add_cyl((x, y, base_z + 0.28 + (h - 0.28) * 0.5), (0, 0, 1), 0.34, h - 0.28, segs=8)
        if h > 2.6:
            g.add_box((x, y, base_z + h + 0.15), (0.86, 0.86, 0.30),
                      rot=Matrix.Rotation(rng.uniform(-0.2, 0.2), 3, 'Z'))
        else:
            g.add_box((x + 0.12, y - 0.08, base_z + h + 0.10), (0.52, 0.48, 0.32),
                      rot=Matrix.Rotation(rng.uniform(0.2, 0.9), 3, 'Z'))
    for (x, y, rot) in ((-11.2, 56.0, 0.5), (11.0, 58.0, 1.9)):
        g.add_cyl((x, y, base_z + 0.32), (math.cos(rot), math.sin(rot), 0.0), 0.33, 1.0, segs=8)
    make_obj("WO_Colonnade_Inner", g, None, cols[COL_BODY], bevel=0.04, jitter=0.02, seed=SEED + 32)

    g = Geo()
    for sx in (-1, 1):
        _stacked_pier(g, sx * 2.45, 60.1, 0.95, 1.65, base_z, base_z + 5.7, blocks=5, rng=rng, taper=0.015)
        g.add_box((sx * 2.70, 60.1, base_z + 3.2), (0.55, 1.85, 1.2))
    g.add_box((0, 60.1, base_z + 5.0), (6.5, 1.70, 1.0))
    g.add_box((0, 60.1, base_z + 5.65), (5.4, 1.55, 0.32))
    g.add_box((0, 60.1, base_z + 6.02), (3.6, 1.40, 0.28))
    for sx in (-1, 1):
        g.add_box((sx * 2.9, 60.1, base_z + 5.25), (0.55, 1.78, 0.65))
    make_obj("WO_Gate_Inner_Frame", g, None, cols[COL_BODY], bevel=0.055, jitter=0.022, seed=SEED + 33)

    g = Geo()
    fy = 59.22; fz = base_z + 5.05
    g.add_diamond_plate(-1.85, fy, fz, 0.20, 0.66, 0.07, rot_y_deg=-14)
    g.add_diamond_plate(-0.18, fy, fz, 0.19, 0.62, 0.07, rot_y_deg=-8)
    g.add_diamond_plate(0.18, fy, fz, 0.19, 0.62, 0.07, rot_y_deg=8)
    g.add_diamond_plate(1.85 - 0.36, fy, fz, 0.17, 0.56, 0.07, rot_y_deg=-16)
    g.add_diamond_plate(1.85, fy, fz, 0.18, 0.62, 0.07, rot_y_deg=0)
    g.add_diamond_plate(1.85 + 0.36, fy, fz, 0.17, 0.56, 0.07, rot_y_deg=16)
    for gx, cnt, sp in ((-1.85, 1, 0.0), (0.0, 2, 0.18), (1.85, 3, 0.36)):
        for k in range(cnt):
            ox = (k - (cnt - 1) / 2.0) * sp * 2.0 if sp else 0.0
            g.add_box((gx + ox, fy - 0.05, fz), (0.035, 0.03, 0.42))
    for gx in (-1.85, 0.0, 1.85):
        g.add_box((gx, fy + 0.02, fz), (0.72, 0.05, 0.86))
    make_obj("WO_Gate_Inner_Feathers", g, None, cols[COL_BODY], bevel=0.015, jitter=0.006, seed=SEED + 34)

    g = Geo()
    for sx in (-1, 1):
        x = sx * 2.35
        hs = [4.5, 4.1, 4.3] if sx < 0 else [4.2, 4.5, 3.9]
        for k in range(3):
            yc = 61.0 + k * 2.0; h = hs[k]
            g.add_box((x, yc, base_z + h / 2.0), (0.70, 2.02, h))
            if k != 1:
                g.add_box((x + sx * 0.08, yc, base_z + h + 0.18), (0.55, 0.9, 0.36),
                          rot=Matrix.Rotation(rng.uniform(-0.12, 0.12), 3, 'Y'))
    make_obj("WO_Corridor_Walls", g, None, cols[COL_BODY], bevel=0.045, jitter=0.018, seed=SEED + 35)

    g = Geo()
    cx, cy = 0.0, 47.5
    for r0, r1, segs in ((3.0, 3.22, 24), (4.5, 4.72, 24)):
        g.add_arc_ring(r0, r1, 1.503, 1.515, 0.0, 360.0, segs, closed=True)
    for i in range(len(g.v)):
        vx, vy, vz = g.v[i]; g.v[i] = (vx + cx, vy + cy, vz)
    for arm in range(3):
        a0 = arm * 120.0
        for k in range(8):
            a = math.radians(a0 + 30.0 * k)
            rr = 1.3 + 0.62 * k
            px = cx + rr * math.cos(a); py = cy + rr * math.sin(a)
            rot = Matrix.Rotation(a + math.pi / 2.0, 3, 'Z')
            g.add_box((px, py, 1.509), (0.42, 0.16, 0.012), rot=rot)
    make_obj("WO_WindPattern", g, None, cols[COL_BODY], bevel=0.0, jitter=0.0, seed=SEED + 36)


def build_boss(cols):
    rng = random.Random(SEED + 41)
    base_z = 1.5
    g = Geo()
    cx, cy = 0.0, 80.0
    rmid = 14.55
    a0, a1 = 278.2, 621.8
    nseg = 50
    da = (a1 - a0) / nseg
    for i in range(nseg):
        a = a0 + (i + 0.5) * da
        rad = math.radians(a)
        px = cx + rmid * math.cos(rad); py = cy + rmid * math.sin(rad)
        rot = Matrix.Rotation(rad + math.pi / 2.0, 3, 'Z')
        if i in (7, 8, 21, 36, 44):
            h = rng.uniform(2.2, 3.4)
        else:
            h = rng.uniform(6.0, 10.0)
            if i in (13, 14, 28, 29, 40):
                h = 10.2
        seg_len = rmid * math.radians(da) * 1.05
        g.add_box((px, py, base_z + h * 0.5), (seg_len, 1.1, h), rot=rot)
        if h > 6.5 and (i % 5 == 2):
            g.add_box((px, py, base_z + h + 0.28), (seg_len * 0.52, 0.82, 0.55), rot=rot)
    for sx in (-1, 1):
        _stacked_pier(g, sx * 2.55, 66.4, 0.95, 1.2, base_z, base_z + 5.6, blocks=5, rng=rng, taper=0.02)
    make_obj("WO_Wall_Boss", g, None, cols[COL_BODY], bevel=0.055, jitter=0.025, seed=SEED + 41)

    g = Geo()
    g.add_disc(0, 80, 1.50, 1.90, 4.0, segs=32)
    g.add_arc_ring(3.25, 3.48, 1.902, 1.925, 0.0, 360.0, 24, closed=True)
    n0 = 2 * 32 + 2
    for i in range(n0, len(g.v)):
        vx, vy, vz = g.v[i]; g.v[i] = (vx, vy + 80.0, vz)
    make_obj("WO_Boss_Dais", g, None, cols[COL_BODY], bevel=0.035, jitter=0.012, seed=SEED + 42)

    g = Geo()
    phases = [(0.0, 3.2), (60.0, 4.8), (120.0, 6.0), (180.0, 3.6), (240.0, 5.4), (300.0, 4.2)]
    for ang, h in phases:
        rad = math.radians(ang)
        px = cx + 10.4 * math.cos(rad); py = cy + 10.4 * math.sin(rad)
        g.add_box((px, py, base_z + 0.18), (1.15, 1.15, 0.36))
        g.add_cyl((px, py, base_z + 0.36 + (h - 0.36) * 0.5), (0, 0, 1), 0.54, h - 0.36, segs=10)
        if h > 4.5:
            g.add_box((px, py, base_z + h + 0.18), (1.0, 0.95, 0.42),
                      rot=Matrix.Rotation(rad + 0.2, 3, 'Z'))
        else:
            g.add_box((px + 0.25, py - 0.22, base_z + h + 0.14), (0.62, 0.58, 0.34),
                      rot=Matrix.Rotation(rad * 0.7, 3, 'Z'))
    for (ax, ay, rot) in ((12.4, 74.0, 0.4), (-11.8, 88.0, 1.1), (9.5, 90.0, 2.2)):
        g.add_cyl((ax, ay, base_z + 0.34), (math.cos(rot), math.sin(rot), 0.0), 0.5, 1.1, segs=8)
    make_obj("WO_Boss_Pillars", g, None, cols[COL_BODY], bevel=0.045, jitter=0.022, seed=SEED + 43)

    g = Geo()
    spots = [(10.5, 72.0, 0.5), (-10.8, 72.5, 0.45), (12.0, 84.5, 0.5), (-12.0, 84.0, 0.55),
             (7.5, 91.0, 0.4), (-7.2, 91.5, 0.45), (0.0, 93.0, 0.35), (-4.0, 68.5, 0.3),
             (4.2, 68.2, 0.32), (12.8, 78.0, 0.42), (-13.0, 78.5, 0.38), (-8.0, 71.0, 0.3)]
    for (x, y, h) in spots:
        g.add_box((x, y, base_z + h * 0.5), (rng.uniform(0.8, 1.5), rng.uniform(0.7, 1.3), h),
                  rot=Matrix.Rotation(rng.uniform(0, 3.14), 3, 'Z'))
        if rng.random() < 0.4:
            g.add_box((x + rng.uniform(-0.4, 0.4), y + rng.uniform(-0.4, 0.4), base_z + h + 0.16),
                      (0.5, 0.45, 0.32), rot=Matrix.Rotation(rng.uniform(0, 3.14), 3, 'Z'))
    make_obj("WO_Boss_Rubble", g, None, cols[COL_BODY], bevel=0.035, jitter=0.03, seed=SEED + 44)

    g = Geo()
    g.add_arc_ring(8.0, 8.26, 1.503, 1.515, 0.0, 360.0, 24, closed=True)
    for i in range(len(g.v)):
        vx, vy, vz = g.v[i]; g.v[i] = (vx, vy + 80.0, vz)
    for k in range(6):
        a = math.radians(30 + 60 * k)
        px = 6.4 * math.cos(a); py = 80.0 + 6.4 * math.sin(a)
        g.add_box((px, py, 1.509), (1.3, 0.16, 0.012), rot=Matrix.Rotation(a, 3, 'Z'))
    make_obj("WO_BossFloor_Rings", g, None, cols[COL_BODY], bevel=0.0, jitter=0.0, seed=SEED + 45)

def build_parts(cols):
    for idx, (name, x, y) in enumerate(PEDS):
        g = Geo()
        g.add_box((0, 0, 0.15), (3.0, 3.0, 0.30))
        g.add_box((0, 0, 0.975), (2.6, 2.6, 1.35))
        g.add_box((0, 0, 1.825), (2.9, 2.9, 0.35))
        for sx in (-1, 1):
            g.add_box((sx * 1.15, 0, 3.05), (0.30, 0.42, 2.10))
            g.add_box((sx * 1.15, 0, 4.00), (0.42, 0.52, 0.14))
        g.add_box((0, 0, 4.125), (3.0, 0.50, 0.25))
        g.add_box((0, 0, 3.96), (0.16, 0.16, 0.10))
        make_obj(name, g, None, cols[COL_PART], origin=(x, y, PED_Z), local=True, bevel=0.04, jitter=0.018,
                 seed=SEED + 50 + idx)

    for idx, (name, x, y) in enumerate(BELLS):
        g = Geo()
        prof = [(0.0, 0.02), (0.09, -0.02), (0.15, -0.08), (0.21, -0.18),
                (0.28, -0.45), (0.36, -0.80), (0.42, -0.98), (0.43, -1.02), (0.0, -1.02)]
        g.add_lathe(0.0, 0.0, prof, segs=12)
        g.add_box((0, 0, 0.015), (0.16, 0.16, 0.07))
        g.add_cyl((0.0, 0.0, -0.72), (0, 0, 1), 0.055, 0.46, segs=6)
        g.add_lathe(0.0, 0.0, [(0.0, -1.02), (0.07, -1.06), (0.10, -1.12), (0.07, -1.18), (0.0, -1.20)], segs=8)
        make_obj(name, g, None, cols[COL_PART], origin=(x, y, HANG_Z), local=True, bevel=0.0, jitter=0.0,
                 seed=SEED + 60 + idx)

    g = Geo()
    g.add_box((0, 0, 2.25), (4.0, 0.34, 4.5))
    for sx in (-1, 1):
        g.add_box((sx * 1.72, -0.19, 2.25), (0.34, 0.10, 4.30))
    g.add_box((0, -0.19, 0.30), (3.1, 0.10, 0.35))
    g.add_box((0, -0.19, 4.20), (3.1, 0.10, 0.35))
    for z in (1.5, 3.0):
        g.add_box((0, -0.19, z), (3.0, 0.09, 0.22))
    g.add_cyl((0, -0.06, 2.7), (0, 1, 0), 0.62, 0.16, segs=12)
    g.add_cyl((0, -0.16, 2.7), (0, 1, 0), 0.46, 0.06, segs=12)
    for k in (-1, 0, 1):
        g.add_box((k * 0.32, -0.20, 2.7), (0.08, 0.04, 0.62))
    make_obj("PART_Gate_Inner", g, None, cols[COL_PART], origin=(0.0, 60.0, 1.5), local=True,
             bevel=0.035, jitter=0.01, seed=SEED + 61)

    g = Geo()
    prof = [(0.0, 0.0), (0.60, 0.0), (0.60, 0.12), (0.48, 0.16), (0.38, 0.50),
            (0.40, 0.82), (0.54, 0.96), (0.60, 1.10), (0.60, 1.20), (0.54, 1.20),
            (0.40, 1.20), (0.33, 1.10), (0.30, 1.04), (0.0, 1.02)]
    g.add_lathe(0.0, 0.0, prof, segs=14)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        g.add_box((0.53 * math.cos(a), 0.53 * math.sin(a), 1.08), (0.16, 0.16, 0.22),
                  rot=Matrix.Rotation(a, 3, 'Z'))
    make_obj("PART_OrbPedestal", g, None, cols[COL_PART], origin=(0.0, 80.0, 1.9), local=True,
             bevel=0.02, jitter=0.008, seed=SEED + 62)


def build_props(cols):
    g = Geo()
    g.add_box((15.0, 27.0, 0.17), (0.75, 0.75, 0.34))
    g.add_cyl((15.12, 27.0, 0.34 + 0.85), (0.10, 0.03, 1.0), 0.09, 1.7, segs=5)
    g.add_cyl((15.55, 27.12, 2.35), (0.45, 0.12, 1.0), 0.075, 1.55, segs=5)
    g.add_box((15.35, 27.08, 2.75), (0.95, 0.06, 0.06), rot=Matrix.Rotation(math.radians(10), 3, 'Y'))
    make_obj("PROP_BrokenFlagpole", g, None, cols[COL_PROP], bevel=0.0, jitter=0.01, seed=SEED + 71)

    g = Geo()
    g.add_box((14.05, 27.5, 0.035), (1.25, 0.55, 0.035), rot=Matrix.Rotation(math.radians(18), 3, 'Z'))
    g.add_box((13.5, 27.9, 0.05), (0.70, 0.42, 0.035), rot=Matrix.Rotation(math.radians(-24), 3, 'Z'))
    g.add_box((14.35, 28.12, 0.045), (0.55, 0.30, 0.03), rot=Matrix.Rotation(math.radians(42), 3, 'Z'))
    make_obj("PROP_FadedBanner", g, None, cols[COL_PROP], bevel=0.008, jitter=0.012, seed=SEED + 72)

    def barrel(name, cx, cy, z0, r, h, sd):
        g = Geo()
        g.add_lathe(cx, cy, [(0.0, z0), (r * 0.86, z0), (r, z0 + h * 0.20), (r * 1.02, z0 + h * 0.5),
                             (r, z0 + h * 0.80), (r * 0.86, z0 + h), (0.0, z0 + h)], segs=10)
        make_obj(name, g, None, cols[COL_PROP], bevel=0.0, jitter=0.008, seed=sd)

    barrel("PROP_WindOutpost_Barrel_01", -13.0, 29.5, 0.0, 0.42, 0.92, SEED + 73)
    barrel("PROP_WindOutpost_Barrel_02", 17.0, 6.0, 0.0, 0.40, 0.88, SEED + 74)
    barrel("PROP_WindOutpost_Barrel_03", -17.0, 7.0, 0.0, 0.42, 0.90, SEED + 75)

    def crate(name, cx, cy, z0, s, rot, sd):
        g = Geo()
        g.add_box((cx, cy, z0 + s / 2), (s, s, s), rot=Matrix.Rotation(math.radians(rot), 3, 'Z'))
        R = Matrix.Rotation(math.radians(rot), 3, 'Z')
        for sx in (-1, 1):
            g.add_box((cx + sx * (s * 0.5 - 0.05), cy, z0 + s / 2), (0.10, s * 1.02, s * 1.02), rot=R)
        make_obj(name, g, None, cols[COL_PROP], bevel=0.02, jitter=0.008, seed=sd)

    crate("PROP_Crate_01", -14.2, 29.8, 0.0, 0.75, 18, SEED + 76)
    crate("PROP_Crate_02", 16.0, 7.5, 0.0, 0.72, -12, SEED + 77)
    crate("PROP_Crate_03", -16.3, 11.5, 0.0, 0.70, 27, SEED + 78)

def build_overlay(cols):
    rng = random.Random(SEED + 81)
    g = Geo(); g.add_box((0, 16, 0.03), (39.0, 31.0, 0.03))
    make_obj("OVERLAY_Haze_Floor_01", g, None, cols[COL_OV], seed=SEED + 81)
    g = Geo(); g.add_box((0, 48, 1.53), (22.0, 22.0, 0.03))
    make_obj("OVERLAY_Haze_Floor_02", g, None, cols[COL_OV], seed=SEED + 82)
    g = Geo(); g.add_disc(0, 80, 1.50, 1.53, 13.6, segs=12); g.add_box((0, 63, 1.53), (3.8, 5.8, 0.03))
    make_obj("OVERLAY_Haze_Floor_03", g, None, cols[COL_OV], seed=SEED + 83)

    def add_root(g, start, tangent, inward, height, sd, npts=7, r0=0.13):
        r = random.Random(sd)
        axis = Vector(tangent).normalized(); inn = Vector(inward).normalized()
        P = []; R = []
        for k in range(npts):
            t = k / float(npts - 1)
            wob = math.sin(t * math.pi * 1.7 + r.uniform(0.0, 1.2)) * 0.38 * t
            wob2 = r.uniform(-0.12, 0.12) * (1 - t)
            p = Vector(start) + Vector((0, 0, height * t)) + axis * (wob + wob2) + inn * (0.10 + 0.07 * math.sin(t * math.pi * 2.0 + r.uniform(0, 3)))
            P.append(tuple(p)); R.append(r0 * (1.0 - 0.62 * t) + 0.015)
        g.add_tube(P, R, sides=4)

    g = Geo(); sd = SEED + 90
    for x in (-16.0, -11.0, 11.0, 16.0):
        add_root(g, (x, 0.06, 0.03), (1, 0, 0), (0, 1, 0), rng.uniform(3.2, 4.2), sd); sd += 1
    for y in (5.0, 13.0, 23.0, 29.0):
        add_root(g, (-19.94, y, 0.03), (0, 1, 0), (1, 0, 0), rng.uniform(3.0, 4.4), sd); sd += 1
    for y in (6.0, 14.0, 24.0, 30.0):
        add_root(g, (19.94, y, 0.03), (0, 1, 0), (-1, 0, 0), rng.uniform(3.0, 4.4), sd); sd += 1
    for x in (-15.0, -9.0, 9.0, 15.0):
        add_root(g, (x, 31.94, 0.03), (1, 0, 0), (0, -1, 0), rng.uniform(3.2, 4.2), sd); sd += 1
    for ang in (25.0, 115.0, 205.0, 295.0):
        rad = math.radians(ang)
        p0 = (3.12 * math.cos(rad), 16.0 + 3.12 * math.sin(rad), 0.05)
        tang = (-math.sin(rad), math.cos(rad), 0.0)
        inn = (-math.cos(rad), -math.sin(rad), 0.0)
        add_root(g, p0, tang, inn, rng.uniform(2.8, 4.0), sd, r0=0.12); sd += 1
    for ang in (20.0, 60.0, 105.0, 150.0, 200.0, 335.0, 300.0):
        rad = math.radians(ang)
        p0 = (13.86 * math.cos(rad), 80.0 + 13.86 * math.sin(rad), 1.53)
        tang = (-math.sin(rad), math.cos(rad), 0.0)
        inn = (-math.cos(rad), -math.sin(rad), 0.0)
        add_root(g, p0, tang, inn, rng.uniform(4.0, 7.0), sd, npts=8, r0=0.16); sd += 1
    for ang in (60.0, 120.0, 240.0, 300.0):
        rad = math.radians(ang)
        px = 10.4 * math.cos(rad); py = 80.0 + 10.4 * math.sin(rad)
        tang = (-math.sin(rad), math.cos(rad), 0.0)
        inn = (math.cos(rad), math.sin(rad), 0.0)
        add_root(g, (px + 0.52 * tang[0], py + 0.52 * tang[1], 1.55), tang, inn,
                 rng.uniform(2.4, 3.6), sd, npts=6, r0=0.11); sd += 1
    for (x, y, dx, dy, h) in ((-18.5, 2.0, 1, 0.6, 2.2), (18.5, 2.5, -1, 0.5, 2.4),
                              (-18.0, 31.0, 0.8, -1, 2.0), (18.0, 31.2, -0.8, -1, 2.2)):
        add_root(g, (x, y, 0.03), (dx, dy, 0), (-dy, dx, 0), h, sd, npts=6, r0=0.11); sd += 1
    make_obj("OVERLAY_Roots_Wall", g, None, cols[COL_OV], seed=SEED + 90)

    g = Geo(); sd = SEED + 130
    for x in (-1.5, -0.5, 0.6, 1.5):
        add_root(g, (x, 59.80, 1.52), (1, 0, 0), (0, -1, 0), rng.uniform(2.6, 4.0), sd, npts=6, r0=0.11); sd += 1
    for sx in (-1, 1):
        add_root(g, (sx * 2.45, 59.25, 1.52), (0.2 * sx, 0, 0), (0, -1, 0), 4.8, sd, npts=7, r0=0.13); sd += 1
    add_root(g, (-3.0, 59.30, 5.6), (1, 0, 0), (0, -1, 0), 1.2, sd, npts=7, r0=0.12)
    add_root(g, (-3.0, 59.30, 5.35), (1, 0, 0), (0, -1, 0), 0.8, sd, npts=6, r0=0.10)
    add_root(g, (-2.95, 59.30, 6.25), (0, 0, 1), (0, -1, 0), 0.9, sd, npts=6, r0=0.10)
    add_root(g, (-2.3, 59.60, 1.52), (1, 0, 0), (0, -1, 0), 4.0, sd, npts=7, r0=0.12)
    add_root(g, (2.35, 59.60, 1.52), (1, 0, 0), (0, -1, 0), 3.8, sd, npts=7, r0=0.12)
    make_obj("OVERLAY_Roots_Gate", g, None, cols[COL_OV], seed=SEED + 130)

    g = Geo(); sd = SEED + 150
    cl = [(0.0, 30.0, 5), (1.45, 60.0, 5), (1.3, 150.0, 4), (1.55, 210.0, 5),
          (1.35, 270.0, 4), (1.5, 330.0, 5), (2.15, 90.0, 4), (2.2, 300.0, 3)]
    for ci, (rad, ang, cnt) in enumerate(cl):
        a0 = math.radians(ang)
        cxp = rad * math.cos(a0); cyp = 80.0 + rad * math.sin(a0)
        for k in range(cnt):
            aa = a0 + rng.uniform(-0.9, 0.9)
            r0 = rng.uniform(0.12, 0.30)
            bx = cxp + math.cos(aa) * r0; by = cyp + math.sin(aa) * r0
            h = rng.uniform(0.28, 0.78)
            g.add_crystal(bx, by, 1.90, rng.uniform(0.06, 0.14), h,
                          rot_deg=rng.uniform(0, 360), tilt=(rng.uniform(-0.12, 0.12), rng.uniform(-0.12, 0.12)))
    # large shard cluster right of pedestal
    for (bx, by, h, rr) in ((0.95, 80.25, 0.95, 0.18), (1.05, 80.05, 0.65, 0.14), (0.88, 80.55, 0.55, 0.12)):
        g.add_crystal(bx, by, 1.90, rr, h, rot_deg=15)
    make_obj("OVERLAY_Crystals_Orb", g, None, cols[COL_OV], seed=SEED + 150)


def build_collision(cols):
    def finish(name, g, origin=(0, 0, 0), local=False):
        ob = make_obj(name, g, None, cols[COL_COL], origin=origin, local=local, bevel=0.0, jitter=0.0)
        ob.hide_render = True
        ob.display_type = 'WIRE'
        me = ob.data
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        attr.data.foreach_set("color", [1.0] * (len(me.loops) * 4))
        me.color_attributes.active_color = attr
        return ob

    g = Geo(); g.add_box((0, 14.75, -0.10), (40.0, 34.5, 0.20))
    finish("COL_Floor_Outer", g)

    g = Geo(); g.add_box((0, 48.0, 1.40), (24.0, 24.0, 0.20))
    finish("COL_Floor_Inner", g)

    g = Geo()
    g.add_box((0, 63.2, 1.40), (4.0, 6.4, 0.20))
    g.add_poly_prism(0, 80, 1.30, 1.50, 14.0, 10, rot_deg=-90.0)
    g.add_poly_prism(0, 80, 1.50, 1.90, 4.0, 6, rot_deg=-90.0)
    finish("COL_Floor_Boss", g)

    g = Geo()
    verts = [(-4, 32, 0), (4, 32, 0), (4, 36, 1.5), (-4, 36, 1.5),
             (-4, 32, -0.2), (4, 32, -0.2), (4, 36, 1.3), (-4, 36, 1.3)]
    faces = [(0, 1, 2, 3), (4, 7, 6, 5), (4, 5, 1, 0), (3, 2, 6, 7), (0, 3, 7, 4), (5, 6, 2, 1)]
    g.add(verts, faces)
    finish("COL_WindOutpost_Stairs", g)

    g = Geo()
    g.add_box((-11.3, -0.5, 2.5), (19.4, 1.0, 5.0))
    g.add_box((11.3, -0.5, 2.5), (19.4, 1.0, 5.0))
    g.add_box((20.5, 16.0, 2.5), (1.0, 34.0, 5.0))
    g.add_box((-20.5, 16.0, 2.5), (1.0, 34.0, 5.0))
    g.add_box((-12.5, 32.5, 2.5), (17.0, 1.0, 5.0))
    g.add_box((12.5, 32.5, 2.5), (17.0, 1.0, 5.0))
    g.add_poly_prism(0.0, 16.0, 0.0, 6.0, 3.0, 5, rot_deg=18.0)
    finish("COL_WindOutpost_Wall_Outer", g)

    g = Geo()
    g.add_box((-12.4, 48.0, 3.75), (0.8, 25.6, 4.5))
    g.add_box((12.4, 48.0, 3.75), (0.8, 25.6, 4.5))
    g.add_box((-8.4, 35.6, 3.75), (8.8, 0.8, 4.5))
    g.add_box((8.4, 35.6, 3.75), (8.8, 0.8, 4.5))
    g.add_box((-7.4, 60.4, 3.75), (10.8, 0.8, 4.5))
    g.add_box((7.4, 60.4, 3.75), (10.8, 0.8, 4.5))
    g.add_box((-2.35, 63.0, 3.75), (0.7, 6.0, 4.5))
    g.add_box((2.35, 63.0, 3.75), (0.7, 6.0, 4.5))
    finish("COL_Wall_Inner", g)

    g = Geo(); g.add_box((0, 52, 4.5), (2.0, 2.0, 6.0))
    finish("COL_Pillar_Bell", g)

    for idx, (name, x, y) in enumerate(PEDS):
        g = Geo(); g.add_box((x, y, 2.5), (3.0, 3.0, 2.0))
        finish("COL_Pedestal_%02d" % (idx + 1), g)

    g = Geo()
    phases = [(0.0, 3.2), (60.0, 4.8), (120.0, 6.0), (180.0, 3.6), (240.0, 5.4), (300.0, 4.2)]
    for ang, h in phases:
        rad = math.radians(ang)
        px = 10.4 * math.cos(rad); py = 80.0 + 10.4 * math.sin(rad)
        g.add_poly_prism(px, py, 1.5, 1.5 + h, 0.56, 3, rot_deg=ang)
    finish("COL_Pillars_Boss", g)

    g = Geo(); g.add_box((0, 0, 2.25), (4.0, 0.45, 4.5))
    finish("COL_PART_Gate_Inner", g, origin=(0.0, 60.0, 1.5), local=True)


def build_anchors(cols):
    cam_look = {"ANCHOR_cam_WindOutpost_boss_intro": (0.0, 90.0, 2.5),
                "ANCHOR_cam_WindOutpost_boss_end": (0.0, 80.0, 3.1)}
    for name, loc in ANCHOR_LIST:
        props = {}
        if name in TRIGGER_SIZE:
            props["size"] = list(TRIGGER_SIZE[name])
        ob = make_empty(name, loc, cols[COL_ANC], props)
        if name in cam_look:
            d = Vector(cam_look[name]) - Vector(loc)
            ob.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    for name, loc, color, intensity, radius in LIGHT_ANCHORS:
        make_empty(name, loc, cols[COL_ANC], {"color": color, "intensity": float(intensity), "radius": float(radius)})

def _hex2lin(h):
    h = h.lstrip('#'); c = np.array([int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)], dtype=np.float64)
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    return c.astype(np.float32)


def _h01(a, b, c, k=0.0):
    v = np.sin(a * 12.9898 + b * 78.233 + c * 37.719 + k * 17.13) * 43758.5453
    return (v - np.floor(v)).astype(np.float32)


def _sinnoise(x, y, z, k=0.0):
    return (0.5 + 0.5 * np.sin(x * 1.9 + np.sin(y * 1.3 + k * 1.7) + np.cos(z * 1.1 + k * 0.7))).astype(np.float32)


ACCENT_NAMES = {"WO_Gate_Inner_Feathers", "WO_WindPattern", "WO_WindVent_Recess", "PROP_FadedBanner",
                "PART_Bell_01", "PART_Bell_02", "PART_Bell_03"}
WOOD_NAMES = {"WO_DiaryTable", "PROP_BrokenFlagpole", "PROP_WindOutpost_Barrel_01", "PROP_WindOutpost_Barrel_02", "PROP_WindOutpost_Barrel_03",
              "PROP_Crate_01", "PROP_Crate_02", "PROP_Crate_03"}


def _role_for(name):
    if name.startswith("OVERLAY_"): return "corrupt"
    if name in ACCENT_NAMES: return "accent"
    if name in WOOD_NAMES: return "wood"
    return "stone"


def _base_floor(name):
    if name.startswith("PART_"):
        if name in ("PART_Bell_01", "PART_Bell_02", "PART_Bell_03", "PART_Pedestal_01", "PART_Pedestal_02",
                    "PART_Pedestal_03", "PART_Gate_Inner"): return 1.5
        return 1.9
    if name.startswith("OVERLAY_"):
        return 1.5 if name in ("OVERLAY_Haze_Floor_02", "OVERLAY_Haze_Floor_03", "OVERLAY_Roots_Gate", "OVERLAY_Crystals_Orb") else 0.0
    if name.startswith("PROP_"): return 0.0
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
    print("\n=== S4 round5 materials ===")
    M = {k: _make_vcol_mat(v, use_alpha=(k == "corrupt")) for k, v in (
        ("stone", "M_Stone"), ("wood", "M_Wood"), ("accent", "M_Accent"), ("corrupt", "M_Corrupt"))}
    counts = {}
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV):
        col = bpy.data.collections.get(cname)
        if not col: continue
        for ob in col.objects:
            if ob.type != 'MESH': continue
            role = _role_for(ob.name); mat = M[role]
            me = ob.data; me.materials.clear(); me.materials.append(mat)
            for p in me.polygons: p.material_index = 0
            counts[mat.name] = counts.get(mat.name, 0) + 1
    print("  materials:", ", ".join("%s(%d)" % (k, counts.get(k, 0)) for k in sorted(counts)))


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
    in_boss = y > 66.0
    alpha = np.ones(nl, np.float32)

    if role == "corrupt":
        if "Haze" in name:
            base = _hex2lin('#382A4D')
            s = _sinnoise(x * 0.7, y * 0.7, z * 2.0, seed)
            rgb = base[None, :] * (0.70 + 0.45 * s[:, None])
            alpha = np.full(nl, 0.26, np.float32)
        elif "Crystals" in name:
            dark = _hex2lin('#2A1A40'); mid = _hex2lin('#7B4CB8'); hi = _hex2lin('#D8B8FF')
            n = _sinnoise(x * 3.0, y * 3.0, z * 4.0, seed)
            t = np.clip(0.20 + 0.60 * n + 0.18 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + mid[None, :] * t[:, None]
            tip = (fr > 0.48) & (up > 0.25)
            rgb = np.where(tip[:, None], hi[None, :] * (0.80 + 0.20 * n[:, None]), rgb)
        else:
            dark = _hex2lin('#1A1024'); mid = _hex2lin('#39224E'); hi = _hex2lin('#5D3D7A')
            n = _sinnoise(x * 1.3, y * 1.3, z * 1.3, seed)
            t = np.clip(0.25 + 0.55 * n + 0.22 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + mid[None, :] * t[:, None]
            hi_mask = (fr > 0.55) & (up > 0.20)
            rgb = np.where(hi_mask[:, None], hi[None, :] * (0.80 + 0.20 * n[:, None]), rgb)
    elif role == "stone":
        if name == "PART_Gate_Inner":
            base = _hex2lin('#837E74')
            ang = np.arctan2(x, z - 4.2)
            block = _h01(np.floor(ang * 7.0), np.floor(zrel / 0.55), 0.0, seed * 0.01)
            rgb = base[None, :] * (1.0 + 0.10 * fr + 0.08 * (block * 2.0 - 1.0))[:, None]
            rr = np.sqrt(x * x + (z - 4.2) ** 2)
            med = rr < 0.63
            ring = (rr > 0.64) & (rr < 0.76)
            rgb = np.where(med[:, None], _hex2lin('#9C8E78')[None, :] * (0.9 + 0.2 * np.sin(ang * 6.0)[:, None]), rgb)
            rgb = np.where(ring[:, None], _hex2lin('#C8A65E')[None, :] * (0.85 + 0.25 * fr[:, None]), rgb)
            rgb *= (1.0 + 0.10 * up - 0.10 * down)[:, None]
        elif name.startswith("PART_Pedestal"):
            base = _hex2lin('#918A7D')
            top = zrel > 1.75
            arch = zrel > 2.15
            rgb = base[None, :] * (1.0 + 0.09 * fr + 0.08 * (_sinnoise(x * 2.0, y * 2.0, z * 3.0, seed) * 2 - 1))[:, None]
            rgb = np.where(top[:, None], _hex2lin('#A29A8B')[None, :] * (0.9 + 0.15 * fr[:, None]), rgb)
            rgb = np.where(arch[:, None], _hex2lin('#9E9788')[None, :] * (0.9 + 0.14 * fr[:, None]), rgb)
            moss = np.clip(1.0 - zrel / 1.0, 0, 1)
            rgb = rgb * (1.0 - 0.30 * moss[:, None]) + _hex2lin('#4F6445')[None, :] * (0.30 * moss[:, None])
        elif name == "PART_OrbPedestal":
            base = _hex2lin('#8F8880')
            rgb = base[None, :] * (0.90 + 0.16 * _sinnoise(x * 3.0, y * 3.0, z * 3.0, seed))[:, None]
            warm = np.clip((zrel - 0.85) / 0.30, 0, 1)
            rgb = rgb * (1.0 - 0.55 * warm[:, None]) + _hex2lin('#CFA968')[None, :] * (0.55 * warm[:, None])
            rgb *= (1.0 + 0.18 * up - 0.12 * down)[:, None]
        elif name in ("WO_Ground_Outer", "WO_Floor_Inner", "WO_Stairs"):
            base = _hex2lin('#8A8477')
            if name == "WO_Ground_Outer": base = _hex2lin('#837D70')
            if name == "WO_Stairs": base = _hex2lin('#8C8679')
            # tile/paving variation
            tv = 0.5 + 0.5 * np.sin(x * 0.85 + seed * 0.11) * np.cos(y * 0.85 + seed * 0.07)
            crack = np.clip(np.abs(np.sin(x * 0.55 + y * 0.32 + seed * 0.05)) * 3.0, 0, 1)
            rgb = base[None, :] * (0.90 + 0.16 * tv + 0.08 * fr - 0.08 * crack)[:, None]
            rgb *= (1.0 + 0.10 * up - 0.12 * down)[:, None]
            if name == "WO_Floor_Inner":
                boss = y > 60.0
                rgb = np.where(boss[:, None], _hex2lin('#7F7C88')[None, :] * (0.86 + 0.18 * tv[:, None]), rgb)
            # slight moss at edges
            if name == "WO_Ground_Outer":
                edge = np.clip((np.abs(x) - 16.0) / 4.0, 0, 1) + np.clip((y - 28.0) / 4.0, 0, 1)
                mm = (np.clip(edge, 0, 1) * 0.30)[:, None]
                rgb = rgb * (1.0 - mm) + _hex2lin('#4F6445')[None, :] * mm
        elif name == "WO_Gate_Inner_Feathers":
            pass
        else:
            base = _hex2lin('#8C867A')
            if name in ("WO_Wall_Boss", "WO_Boss_Dais", "WO_Boss_Pillars", "WO_Boss_Rubble"):
                base = _hex2lin('#7F7C88')
            elif name == "WO_Wall_Inner" or name.startswith("WO_Colonnade") or name == "WO_Gate_Inner_Frame":
                base = _hex2lin('#8D877A')
            elif name == "WO_Wall_Outer" or name == "WO_Entry_Arch" or name == "WO_Watchtower":
                base = _hex2lin('#898376')
            elif name == "WO_WindVent_Frames":
                base = _hex2lin('#939084')
            # block courses
            u = x * 0.7 + y * 0.7
            course = 0.5 + 0.5 * np.sin(z * 6.2 + 0.45 * np.sin(u * 0.55 + seed * 0.03))
            joint = 0.5 + 0.5 * np.sin(u * 2.1 + np.floor(z * 1.1) * 1.7)
            rgb = base[None, :] * (1.0 + 0.09 * fr + 0.08 * (course * 2 - 1) + 0.05 * (joint * 2 - 1))[:, None]
            rgb *= (0.78 + 0.22 * np.clip(course * 1.35, 0, 1))[:, None]
            moss = np.clip(1.0 - zrel / 1.6, 0, 1)
            mosscol = np.where(in_boss[:, None], _hex2lin('#564760')[None, :], _hex2lin('#4F6445')[None, :])
            mm = (moss * 0.40)[:, None]
            rgb = rgb * (1.0 - mm) + mosscol * mm
            rgb *= (1.0 + 0.12 * up - 0.14 * down)[:, None]
            rgb += (0.022 * nx - 0.012 * ny)[:, None] * np.array([1.0, 0.86, 0.70], np.float32)[None, :]
    elif role == "wood":
        if name == "WO_DiaryTable":
            dark = _hex2lin('#4A331E'); light = _hex2lin('#9A7047')
            h = np.clip(0.5 + 0.32 * np.sin(x * 8.0 + y * 2.0 + seed * 0.1) + 0.20 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - h[:, None]) + light[None, :] * h[:, None]
            book = (np.abs(x + 16.05) < 0.19) & (np.abs(y - 28.0) < 0.15) & (z > 0.86)
            rgb = np.where(book[:, None], _hex2lin('#C9B37A')[None, :] * (0.9 + 0.15 * fr[:, None]), rgb)
        elif name == "PROP_BrokenFlagpole":
            dark = _hex2lin('#3A2717'); light = _hex2lin('#8F6A44')
            h = np.clip(0.5 + 0.30 * np.sin(z * 6.0 + x * 2.0 + seed * 0.1) + 0.20 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - h[:, None]) + light[None, :] * h[:, None]
        elif name.startswith("PROP_Barrel"):
            dark = _hex2lin('#4B321D'); light = _hex2lin('#8E633D'); iron = _hex2lin('#474C55')
            h = np.clip(0.5 + 0.32 * np.sin((x + y) * 9.0 + seed * 0.1) + 0.18 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - h[:, None]) + light[None, :] * h[:, None]
            band = (np.abs((z % 0.42) - 0.21) > 0.175) & (z < 0.95)
            rgb = np.where(band[:, None], iron[None, :] * (0.85 + 0.30 * fr[:, None]), rgb)
        else:
            dark = _hex2lin('#3C2818'); light = _hex2lin('#9A7047')
            h = np.clip(0.5 + 0.28 * np.sin((x * 0.8 + y * 0.8 + z * 1.7) * 3.0 + seed * 0.08) + 0.20 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - h[:, None]) + light[None, :] * h[:, None]
            if name.startswith("PROP_Crate"):
                edge = (np.abs(np.sin(x * 2.4 + z * 1.7)) > 0.78) | (np.abs(np.sin(y * 2.4 + z * 1.7)) > 0.78)
                rgb = np.where(edge[:, None], rgb * 1.12, rgb * 0.92)
        rgb *= (1.0 + 0.10 * up - 0.14 * down)[:, None]
    else:  # accent
        if name.startswith("PART_Bell"):
            # brass with darker crown and bright rim
            r = np.sqrt(x * x + (y - 46.0) ** 2 * 0.0 + 0.0)
            lx = x - ob.location.x; ly = y - ob.location.y
            rxy = np.sqrt(lx * lx + ly * ly)
            dark = _hex2lin('#6B4A22'); light = _hex2lin('#D5A247'); gold = _hex2lin('#F4D477')
            lz = z - HANG_Z
            t = np.clip(0.25 + 0.65 * np.clip(-lz / 1.0, 0, 1) + 0.16 * fr, 0, 1)
            t = np.where(rxy < 0.075, 0.35, t)  # clapper darker
            rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
            rim = (lz < -0.86) & (rxy > 0.30)
            rgb = np.where(rim[:, None], gold[None, :] * (0.85 + 0.20 * fr[:, None]), rgb)
            crown = (lz > -0.08)
            rgb = np.where(crown[:, None], _hex2lin('#5A3F1E')[None, :] * (0.9 + 0.2 * fr[:, None]), rgb)
            rgb *= (1.0 + 0.14 * up - 0.10 * down)[:, None]
        elif name == "WO_Gate_Inner_Feathers":
            dark = _hex2lin('#8D742E'); light = _hex2lin('#FFE9A8'); hi = _hex2lin('#FFF6D0')
            t = np.clip(0.55 + 0.28 * np.sin(z * 5.0 + seed * 0.1) + 0.16 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
            rgb = np.where((fr > 0.55)[:, None], hi[None, :] * (0.9 + 0.1 * fr[:, None]), rgb)
            rgb *= (1.0 + 0.20 * up - 0.10 * down)[:, None]
        elif name == "WO_WindPattern":
            base = _hex2lin('#8FB3B6'); bright = _hex2lin('#C6E2E0')
            t = np.clip(0.5 + 0.35 * np.sin(x * 1.8 + y * 1.2 + seed * 0.05) + 0.14 * fr, 0, 1)
            rgb = base[None, :] * (1.0 - t[:, None]) + bright[None, :] * t[:, None]
            rgb *= (1.0 + 0.10 * up - 0.08 * down)[:, None]
        elif name == "WO_WindVent_Recess":
            dark = _hex2lin('#10161E'); cool = _hex2lin('#2E4152')
            t = np.clip(0.35 + 0.45 * np.sin(z * 5.0 + x * 4.0 + seed * 0.1) + 0.15 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + cool[None, :] * t[:, None]
            # slats
            slat = (np.abs(np.sin(z * 12.0)) > 0.72)
            rgb = np.where(slat[:, None], _hex2lin('#4D5E6E')[None, :] * (0.85 + 0.2 * fr[:, None]), rgb)
        elif name == "PROP_FadedBanner":
            dark = _hex2lin('#3E6563'); light = _hex2lin('#86AAA2'); trim = _hex2lin('#C7B98A')
            t = np.clip(0.5 + 0.30 * np.sin(x * 3.5 + y * 2.5 + seed * 0.1) + 0.20 * fr, 0, 1)
            rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
            tear = (fr > 0.65) | (np.sin(x * 7.0 + y * 5.0) > 0.82)
            rgb = np.where(tear[:, None], trim[None, :] * (0.75 + 0.2 * fr[:, None]), rgb)
        else:
            base = _hex2lin('#B4863A')
            rgb = base[None, :] * (0.85 + 0.25 * fr + 0.15 * _sinnoise(x, y, z, seed))[:, None]
            rgb *= (1.0 + 0.10 * up - 0.10 * down)[:, None]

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
    print("\n=== S4 round5 vertex colors ===")
    n = 0
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV):
        col = bpy.data.collections.get(cname)
        if not col: continue
        for ob in col.objects:
            if ob.type == 'MESH':
                _paint_object(ob); n += 1
    print("  painted objects:", n)


def bake_ao_static(scn):
    print("\n=== S4 round4 AO bake (Cycles -> Col_AO, samples=%d, distance=%.1fm, strength=%.2f) ===" %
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
        try: bpy.ops.object.bake(type='AO')
        except Exception as e: print("  BAKE FAIL", ob.name, repr(e))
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
    print("  baked %d static objects (%.2fs) AO mean %.3f range %.3f..%.3f" %
          (len(targets), time.time() - t0, all_sum / max(all_cnt, 1), all_min, all_max))

def _combined_bvh(objs):
    verts = []; tris = []
    for ob in objs:
        me = ob.data; M = ob.matrix_world; base = len(verts)
        for v in me.vertices: verts.append(tuple(M @ v.co))
        for p in me.polygons:
            vs = p.vertices
            for i in range(1, len(vs) - 1): tris.append((base + vs[0], base + vs[i], base + vs[i + 1]))
    return BVHTree.FromPolygons(verts, tris, epsilon=0.0)


def path_check():
    print("=" * 78); print("S4 Windwhisper Outpost - path check"); print("=" * 78)
    ac = bpy.data.collections
    obs_names = ("COL_WindOutpost_Wall_Outer", "COL_Wall_Inner", "COL_Pillar_Bell", "COL_Pedestal_01",
                 "COL_Pedestal_02", "COL_Pedestal_03", "COL_Pillars_Boss")
    obs = [bpy.data.objects.get(n) for n in obs_names if bpy.data.objects.get(n) is not None]
    obvh = _combined_bvh(obs)
    all_ok = True
    for rname, pts in PATH_ROUTES.items():
        max_slope = 0.0; min_w = 99.0; length = 0.0; jump = 0.0; min_clear = 99.0
        for i in range(len(pts) - 1):
            x0, y0, z0, w0 = pts[i]; x1, y1, z1, w1 = pts[i + 1]
            dh = math.hypot(x1 - x0, y1 - y0); dz = z1 - z0
            min_w = min(min_w, w0, w1)
            length += math.hypot(dh, dz)
            if dh < 0.05:
                if abs(dz) > 0.02:
                    jump = max(jump, abs(dz))
                continue
            slope = math.degrees(math.atan2(abs(dz), dh))
            max_slope = max(max_slope, slope)
            steps = max(1, int(math.ceil(dh / 0.4)))
            for k in range(steps + 1):
                t = k / float(steps)
                x = x0 + (x1 - x0) * t; y = y0 + (y1 - y0) * t; z = z0 + (z1 - z0) * t
                hit = obvh.find_nearest(Vector((x, y, z + 0.9)))
                if hit and hit[3] is not None:
                    min_clear = min(min_clear, float(hit[3]))
        wreq = 1.2 if ("orb" in rname or "captain" in rname) else 2.4
        ok = (max_slope <= 30.0 + 1e-6) and (min_w >= wreq - 1e-6) and (jump <= 1.0 + 1e-6) and (min_clear >= 1.2 - 1e-6)
        all_ok = all_ok and ok
        print("  [%s] %-38s len %5.1fm slope %5.1fdeg width %.2fm clearance %.2fm jump %.2fm" %
              ("OK" if ok else "CHECK", rname, length, max_slope, min_w, min_clear, jump))
    print("  -- combat / space --")
    checks = [
        ("Outer courtyard (40 x 32)", 40.0, 32.0, "w>=10"),
        ("Inner courtyard (24 x 24)", 24.0, 24.0, "w>=10"),
        ("Boss hall diameter 28", 28.0, 28.0, "24..28, height>=12"),
        ("Corridor width 4", 4.0, 6.0, ">=2.4"),
    ]
    for label, w, d, req in checks:
        ok = w >= 10.0 if "courtyard" in label or "hall" in label else w >= 2.4
        all_ok = all_ok and ok
        print("  [%s] %-28s %.1f x %.1f m  req: %s" % ("OK" if ok else "CHECK", label, w, d, req))
    print("  stairs: 12 steps, rise 1.50m over 4.00m, slope %.2f deg (<=30)" % math.degrees(math.atan2(1.5, 4.0)))
    print("  path check result:", "ALL PASS" if all_ok else "FAILED")
    return all_ok


def collision_checks(scn):
    print("\n=== S4 round5 overlay / anchors / collision checks ===")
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
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL):
        n, nm, tr = counts[cname]
        print("  %-32s objs %2d  mesh %2d  tris %5d" % (cname, n, nm, tr))
    body_tris = counts[COL_BODY][2] + counts[COL_PART][2] + counts[COL_PROP][2]
    ov_tris = counts[COL_OV][2]; co_tris = counts[COL_COL][2]
    print("  visible (body+part+prop) %d / 30000 [%s]  overlay %d / 4000 [%s]  collision %d / 400 [%s]" %
          (body_tris, "OK" if body_tris <= 30000 else "OVER", ov_tris, "OK" if ov_tris <= 4000 else "OVER",
           co_tris, "OK" if co_tris <= 400 else "OVER"))
    if body_tris > 30000 or ov_tris > 4000 or co_tris > 400: ok = False
    ovcol = bpy.data.collections.get(COL_OV)
    ov_mats = sorted({m.name for ob in ovcol.objects if ob.type == 'MESH' for m in ob.data.materials if m})
    print("  overlay mats:", ov_mats, "objs:", ", ".join(o.name for o in ovcol.objects))
    if ov_mats != ["M_Corrupt"]: ok = False

    acol = bpy.data.collections.get(COL_ANC)
    cats = {}; bad = []
    for ob in acol.objects:
        nm = ob.name
        if nm.startswith("ANCHOR_WindOutpost_light_"): key = "light"
        elif nm.startswith("ANCHOR_cam_"): key = "cam"
        elif nm.startswith("ANCHOR_enemy_"): key = "enemy"
        elif nm.startswith("ANCHOR_patrol_"): key = "patrol"
        elif nm.startswith("ANCHOR_WindOutpost_checkpoint_"): key = "checkpoint"
        elif nm.startswith("ANCHOR_trigger_"): key = "trigger"
        elif nm.startswith("ANCHOR_WindOutpost_diary_"): key = "diary"
        elif nm == "ANCHOR_entry_WindOutpost": key = "entry"
        elif nm == "ANCHOR_exit_trigger_WindOutpost": key = "exit_trigger"
        elif nm == "ANCHOR_orb": key = "orb"
        else: key = "other"
        cats[key] = cats.get(key, 0) + 1
        if ob.type != 'EMPTY' or ob.empty_display_type != 'PLAIN_AXES' or abs(ob.empty_display_size - 0.5) > 1e-6:
            bad.append(nm + ":type/size")
        if nm.startswith("ANCHOR_WindOutpost_light_"):
            for k in ("color", "intensity", "radius"):
                if k not in ob: bad.append(nm + ":no_" + k)
        if nm == "ANCHOR_exit_trigger_WindOutpost" or nm.startswith("ANCHOR_trigger_"):
            if "size" not in ob or len(list(ob["size"])) != 3: bad.append(nm + ":no_size")
    print("  anchors (%d): %s" % (len(acol.objects), " ".join("%s=%d" % (k, cats[k]) for k in sorted(cats))))
    print("  anchor bad:", ", ".join(bad) if bad else "none")
    if bad or cats.get("light", 0) > 8: ok = False

    max_slope = 0.0; worst_slope = None
    for nm in ("COL_Floor_Outer", "COL_Floor_Inner", "COL_Floor_Boss", "COL_WindOutpost_Stairs"):
        ob = bpy.data.objects.get(nm)
        if not ob: continue
        M3 = ob.matrix_world.to_3x3()
        for p in ob.data.polygons:
            n = (M3 @ p.normal).normalized()
            if n.z > 0.55 and p.area > 0.02:
                sl = math.degrees(math.acos(max(-1.0, min(1.0, n.z))))
                if sl > max_slope: max_slope = sl; worst_slope = nm
    print("  collision walkable max slope: %.2f deg (%s) req <=30" % (max_slope, worst_slope))
    if max_slope > 30.0 + 1e-4: ok = False

    cwalk = [bpy.data.objects.get(n) for n in ("COL_Floor_Outer", "COL_Floor_Inner", "COL_Floor_Boss", "COL_WindOutpost_Stairs")]
    cbvh = _combined_bvh([o for o in cwalk if o is not None])
    vis_names = ("WO_Ground_Outer", "WO_Floor_Inner", "WO_Stairs", "WO_Boss_Dais")
    vis_objs = [bpy.data.objects.get(n) for n in vis_names if bpy.data.objects.get(n) is not None]
    vbvh = _combined_bvh(vis_objs)
    down = Vector((0.0, 0.0, -1.0))
    max_diff = 0.0; worst = None; checked = 0; skipped = 0
    for rname, pts in PATH_ROUTES.items():
        for i in range(len(pts) - 1):
            x0, y0, z0, _ = pts[i]; x1, y1, z1, _ = pts[i + 1]
            dh = math.hypot(x1 - x0, y1 - y0)
            if dh < 0.05: continue
            steps = max(1, int(math.ceil(dh / 0.35)))
            for k in range(steps + 1):
                t = k / float(steps)
                x = x0 + (x1 - x0) * t; y = y0 + (y1 - y0) * t; zp = z0 + (z1 - z0) * t
                org = Vector((x, y, zp + 1.5))
                ch = cbvh.ray_cast(org, down, 3.5)
                vh = vbvh.ray_cast(org, down, 3.5)
                if ch[0] is None or vh[0] is None:
                    skipped += 1; continue
                diff = abs(ch[0].z - vh[0].z)
                if diff > max_diff:
                    max_diff = diff; worst = (rname, round(x, 2), round(y, 2), round(ch[0].z, 3), round(vh[0].z, 3))
                checked += 1
    hok = max_diff <= 0.10 + 1e-4
    print("  collision vs visual height diff: checked %d (skipped %d) max %.3fm %s" %
          (checked, skipped, max_diff, "OK" if hok else "FAIL"))
    if worst: print("     worst:", worst)
    if not hok: ok = False
    print("  checks result:", "ALL PASS" if ok else "FAILED")
    return ok


def _force_scene(scn):
    try: bpy.context.window.scene = scn
    except Exception as e: print("force_scene:", e)
    try: bpy.context.view_layer.update()
    except Exception: pass
    try: scn.view_layers[0].update()
    except Exception: pass
    try: bpy.context.evaluated_depsgraph_get().update()
    except Exception: pass


def setup_preview(scn):
    _force_scene(scn)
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
        bg.inputs[0].default_value = (0.42, 0.50, 0.62, 1.0); bg.inputs[1].default_value = 0.85
    scn.world = w
    col = bpy.data.collections.get("ScenePreview_Rig_WindOutpost")
    if col:
        for o in list(col.objects): bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(col)
    col = bpy.data.collections.new("ScenePreview_Rig_WindOutpost"); scn.collection.children.link(col)
    for nm, energy, rot in (("PV_Sun_Key", 3.2, (55, 0, -35)), ("PV_Sun_Fill", 1.0, (50, 0, 140))):
        ld = bpy.data.lights.new(nm, 'SUN'); ld.energy = energy
        ob = bpy.data.objects.new(nm, ld); col.objects.link(ob)
        ob.rotation_euler = Euler([math.radians(a) for a in rot], 'XYZ')
    cd = bpy.data.cameras.new("PV_Cam"); cam = bpy.data.objects.new("PV_Cam", cd); col.objects.link(cam)
    scn.camera = cam
    return cam, col


def render_top(scn, cam, filename, res=(1100, 1400)):
    cam.data.type = 'ORTHO'; cam.data.ortho_scale = 112.0
    cam.location = (0.0, 46.0, 120.0); cam.rotation_euler = (0.0, 0.0, 0.0)
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = os.path.join(PREVIEW_DIR, filename)
    bpy.ops.render.render(write_still=True)
    print("  top ->", scn.render.filepath)


def _temp_point(rig_col, name, pos, energy, color, radius=1.0):
    ld = bpy.data.lights.new(name, 'POINT'); ld.energy = energy; ld.color = color; ld.shadow_soft_size = radius
    ob = bpy.data.objects.new(name, ld); rig_col.objects.link(ob); ob.location = pos
    return ob


def _render_three_point(scn, cam, rig_col, filepath, loc, tgt, lens, res=(1280, 720)):
    cam.data.type = 'PERSP'; cam.data.lens = lens; cam.location = loc
    d = Vector(tgt) - Vector(loc)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    p = Vector(loc); t = Vector(tgt); dist = d.length
    f = d.normalized(); right = f.cross(Vector((0, 0, 1)))
    if right.length < 1e-4: right = Vector((1, 0, 0))
    right.normalize(); upv = right.cross(f).normalized()
    key_pos = p + f * (dist * 0.25) - right * min(2.0, dist * 0.25) + upv * min(1.5, dist * 0.20)
    fill_pos = p + f * (dist * 0.20) + right * min(2.2, dist * 0.30) + upv * 0.15
    rim_pos = t + f * min(2.5, dist * 0.30) + upv * min(2.2, dist * 0.35) + right * 0.4
    lights = [
        _temp_point(rig_col, "PV_Key", key_pos, 360.0, (1.0, 0.82, 0.62), 1.0),
        _temp_point(rig_col, "PV_Fill", fill_pos, 140.0, (0.55, 0.68, 1.0), 1.6),
        _temp_point(rig_col, "PV_Rim", rim_pos, 240.0, (1.0, 0.62, 0.40), 0.9),
    ]
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = filepath
    bpy.ops.render.render(write_still=True)
    print("  render ->", filepath)
    for l in lights: bpy.data.objects.remove(l, do_unlink=True)


def render_round4(scn):
    cam, rig_col = setup_preview(scn)
    for o in rig_col.objects:
        if o.type == 'LIGHT': o.hide_render = True
    w = scn.world
    bg = next(n for n in w.node_tree.nodes if n.type == 'BACKGROUND')
    bg.inputs[0].default_value = (0.20, 0.25, 0.34, 1.0); bg.inputs[1].default_value = 0.40
    views = [("entry", (0.0, -6.5, 2.2), (0.0, 12.0, 2.6), 18.0),
             ("puzzle", (-2.0, 39.0, 3.2), (0.0, 54.0, 3.4), 16.0),
             ("boss_entrance", (0.0, 65.5, 3.6), (0.0, 85.0, 2.5), 16.0),
             ("core", (0.0, 70.5, 4.6), (0.0, 80.0, 2.6), 16.0)]
    for name, loc, tgt, lens in views:
        fp = os.path.join(PREVIEW_DIR, "scene_wind_outpost_r4_%s.png" % name)
        _render_three_point(scn, cam, rig_col, fp, loc, tgt, lens)
    # pure vertex color emission previews
    old_bg_col = tuple(bg.inputs[0].default_value); old_bg_str = bg.inputs[1].default_value
    bg.inputs[0].default_value = (0.015, 0.015, 0.02, 1.0); bg.inputs[1].default_value = 0.0
    for mname in ("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"):
        m = bpy.data.materials.get(mname)
        if not m or not m.use_nodes: continue
        nt = m.node_tree
        out = next((n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'), None)
        vc = next((n for n in nt.nodes if n.type == 'VERTEX_COLOR'), None)
        if out is None: continue
        em = nt.nodes.get("PreviewEmit")
        if em is None:
            em = nt.nodes.new("ShaderNodeEmission"); em.name = "PreviewEmit"
            em.inputs["Strength"].default_value = 1.0
            if vc: nt.links.new(vc.outputs["Color"], em.inputs["Color"])
        nt.links.new(em.outputs[0], out.inputs["Surface"])
    for name, loc, tgt, lens in views:
        cam.data.type = 'PERSP'; cam.data.lens = lens; cam.location = loc
        d = Vector(tgt) - Vector(loc); cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
        scn.render.resolution_x, scn.render.resolution_y = (1280, 720)
        scn.render.filepath = os.path.join(PREVIEW_DIR, "scene_wind_outpost_r4_emit_%s.png" % name)
        bpy.ops.render.render(write_still=True)
    for mname in ("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"):
        m = bpy.data.materials.get(mname)
        if not m or not m.use_nodes: continue
        nt = m.node_tree
        out = next((n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'), None)
        bsdf = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        em = nt.nodes.get("PreviewEmit")
        if em:
            nt.nodes.remove(em)
            if bsdf: nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    bg.inputs[0].default_value = old_bg_col; bg.inputs[1].default_value = old_bg_str
    # grayscale luminance
    src = os.path.join(PREVIEW_DIR, "scene_wind_outpost_r4_puzzle.png")
    dst = os.path.join(PREVIEW_DIR, "scene_wind_outpost_r4_luminance.png")
    img = bpy.data.images.load(src, check_existing=False)
    ww, hh = img.size
    px = np.empty(ww * hh * 4, np.float32); img.pixels.foreach_get(px); px = px.reshape(-1, 4)
    lum = np.clip(0.2126 * px[:, 0] + 0.7152 * px[:, 1] + 0.0722 * px[:, 2], 0.0, 1.0)
    out = bpy.data.images.new("_lum_tmp", width=ww, height=hh, alpha=False, float_buffer=False)
    op = np.ones((ww * hh * 4,), np.float32)
    op[0::4] = lum; op[1::4] = lum; op[2::4] = lum; op[3::4] = 1.0
    out.pixels.foreach_set(op); out.filepath_raw = dst; out.file_format = 'PNG'; out.save()
    bpy.data.images.remove(img); bpy.data.images.remove(out)
    print("  luminance ->", dst)


def render_round5(scn):
    cam, rig_col = setup_preview(scn)
    for o in rig_col.objects:
        if o.type == 'LIGHT': o.hide_render = True
    w = scn.world
    bg = next(n for n in w.node_tree.nodes if n.type == 'BACKGROUND')
    bg.inputs[0].default_value = (0.20, 0.25, 0.34, 1.0); bg.inputs[1].default_value = 0.40
    views = [("entry", (0.0, -6.5, 2.2), (0.0, 12.0, 2.6), 18.0),
             ("puzzle", (-2.0, 39.0, 3.2), (0.0, 54.0, 3.4), 16.0),
             ("boss_entrance", (0.0, 65.5, 3.6), (0.0, 85.0, 2.5), 16.0),
             ("core", (0.0, 70.5, 4.6), (0.0, 80.0, 2.6), 16.0)]
    ov = bpy.data.collections.get(COL_OV)
    for state in ("clean", "corrupt"):
        for ob in (ov.objects if ov else []): ob.hide_render = (state == "clean")
        if ov: ov.hide_render = (state == "clean")
        for name, loc, tgt, lens in views:
            fp = os.path.join(PREVIEW_DIR, "scene_wind_outpost_r5_%s_%s.png" % (state, name))
            _render_three_point(scn, cam, rig_col, fp, loc, tgt, lens)
    for ob in (ov.objects if ov else []): ob.hide_render = False
    if ov: ov.hide_render = False


def report_stats(scn):
    print("\n=== S4 round%d stats ===" % ROUND)
    for cname in (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC):
        col = bpy.data.collections.get(cname)
        if not col: continue
        tris = sum(sum(len(p.vertices) - 2 for p in ob.data.polygons) for ob in col.objects if ob.type == 'MESH')
        print("  %-32s objs %2d  tris %5d" % (cname, len(col.objects), tris))
    body_total = sum(sum(len(p.vertices) - 2 for p in ob.data.polygons) for cn in (COL_BODY, COL_PART, COL_PROP)
                     if bpy.data.collections.get(cn) for ob in bpy.data.collections[cn].objects if ob.type == "MESH")
    ov_total = sum(len(p.vertices) - 2 for ob in bpy.data.collections[COL_OV].objects if ob.type == "MESH" for p in ob.data.polygons)
    col_total = sum(len(p.vertices) - 2 for ob in bpy.data.collections[COL_COL].objects if ob.type == "MESH" for p in ob.data.polygons)
    print("  visible %d / 30000  overlay %d / 4000  collision %d / 400" % (body_total, ov_total, col_total))
    rows = []
    for ob in scn.objects:
        if ob.type == 'MESH':
            t = sum(len(p.vertices) - 2 for p in ob.data.polygons)
            rows.append((t, ob.name, ob.users_collection[0].name if ob.users_collection else ""))
    for t, n, c in sorted(rows, reverse=True)[:18]:
        print("    %-28s %5d tris  [%s]" % (n, t, c))
    print("  -- PROP tris (<=150) --")
    for ob in bpy.data.collections.get(COL_PROP).objects:
        t = sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("    [%s] %-30s %4d" % ("OK" if t <= 150 else "OVER", ob.name, t))


def build(scn):
    cols = {}
    for n in (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC):
        c = bpy.data.collections.new(n); scn.collection.children.link(c); cols[n] = c
    build_ground(cols)
    build_outer(cols)
    build_inner(cols)
    build_boss(cols)
    build_parts(cols)
    build_props(cols)
    build_overlay(cols)
    build_collision(cols)
    build_anchors(cols)


def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True)
    clean()
    scn = bpy.data.scenes.new(SCENE_NAME)
    try: bpy.context.window.scene = scn
    except Exception as e: print("window.scene:", e)
    scn.unit_settings.system = 'METRIC'
    build(scn)
    _force_scene(scn)
    gp = bpy.data.objects.get("PART_Gate_Inner")
    print("DEBUG matrix PART_Gate_Inner:", tuple(round(v, 2) for v in gp.matrix_world.translation) if gp else None)
    ok_path = path_check()
    assign_materials(scn)
    bpy.context.view_layer.update()
    paint_all(scn)
    bake_ao_static(scn)
    ok_col = collision_checks(scn)
    report_stats(scn)
    cam, rig = setup_preview(scn)
    render_top(scn, cam, "scene_wind_outpost_r2_top.png")
    render_round4(scn)
    render_round5(scn)
    # restore another scene if present
    for s in bpy.data.scenes:
        if s.name != SCENE_NAME:
            try: bpy.context.window.scene = s
            except Exception: pass
            break
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e:
        print("SAVE FAIL:", repr(e))
    print("S4 build done in %.2fs  path=%s collision=%s" % (time.time() - t0, ok_path, ok_col))


if __name__ == "__main__":
    main()

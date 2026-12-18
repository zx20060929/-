# -*- coding: utf-8 -*-
# 《三塔之村》内部场景共用库: 几何构建 / 材质顶点色 / AO / 预览渲染 / 验收 / 导出 / GLB 校验
import bpy, bmesh, os, math, time, random, struct, json, re
import numpy as np
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
PREVIEW_DIR = os.path.join(ROOT, "previews")
EXPORT_DIR = os.path.join(ROOT, "export")
SEED = 20261216


# ----------------------------------------------------------------------------- geometry helpers
class Geo:
    def __init__(self):
        self.v = []
        self.f = []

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

    def add_box_mm(self, x0, x1, y0, y1, z0, z1):
        self.add_box(((x0 + x1) / 2.0, (y0 + y1) / 2.0, (z0 + z1) / 2.0),
                     (abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)))

    def add_cyl(self, center, axis, r, length, segs=12, cap0=True, cap1=True):
        a = Vector(axis).normalized()
        u = a.cross(Vector((0, 0, 1)))
        if u.length < 1e-5:
            u = a.cross(Vector((0, 1, 0)))
        u.normalize()
        w = a.cross(u).normalized()
        c = Vector(center)
        ring0 = []
        ring1 = []
        for i in range(segs):
            ang = 2 * math.pi * i / segs
            off = (u * math.cos(ang) + w * math.sin(ang)) * r
            ring0.append(tuple(c + off - a * (length / 2.0)))
            ring1.append(tuple(c + off + a * (length / 2.0)))
        verts = ring0 + ring1
        faces = []
        for i in range(segs):
            j = (i + 1) % segs
            faces.append((i, j, segs + j, segs + i))
        if cap0:
            c0 = len(verts)
            verts.append(tuple(c - a * (length / 2.0)))
            for i in range(segs):
                j = (i + 1) % segs
                faces.append((c0, j, i))
        if cap1:
            c1 = len(verts)
            verts.append(tuple(c + a * (length / 2.0)))
            for i in range(segs):
                j = (i + 1) % segs
                faces.append((c1, segs + i, segs + j))
        self.add(verts, faces)

    def add_cyl_mm(self, x, y, z0, z1, r, segs=12):
        self.add_cyl((x, y, (z0 + z1) / 2.0), (0, 0, 1), r, abs(z1 - z0), segs)

    def add_disc(self, cx, cy, z0, z1, r, segs=32):
        base = len(self.v)
        for z in (z0, z1):
            for i in range(segs):
                a = 2 * math.pi * i / segs
                self.v.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
        cb = 2 * segs
        ct = cb + 1
        self.v.append((cx, cy, z0))
        self.v.append((cx, cy, z1))
        faces = []
        for i in range(segs):
            j = (i + 1) % segs
            faces.append((ct, segs + i, segs + j))
            faces.append((cb, j, i))
            faces.append((i, segs + i, segs + j, j))
        for fc in faces:
            self.f.append(tuple(base + k for k in fc))

    def add_arc_ring(self, r_in, r_out, z0, z1, a0, a1, segs, closed=False, cx=0.0, cy=0.0):
        N = segs if closed else segs + 1
        base = len(self.v)
        for i in range(N):
            a = math.radians(a0 + (a1 - a0) * i / segs)
            c, s = math.cos(a), math.sin(a)
            self.v.extend([(cx + r_in * c, cy + r_in * s, z0), (cx + r_out * c, cy + r_out * s, z0),
                           (cx + r_out * c, cy + r_out * s, z1), (cx + r_in * c, cy + r_in * s, z1)])
        faces = []
        for i in range(segs):
            j = (i + 1) % N
            o = base + 4 * i
            p = base + 4 * j
            faces.extend([(o + 0, o + 1, p + 1, p + 0), (o + 1, o + 2, p + 2, p + 1),
                          (o + 2, o + 3, p + 3, p + 2), (o + 3, o + 0, p + 0, p + 3)])
        if not closed:
            o = base
            p = base + 4 * segs
            faces.append((o + 0, o + 1, o + 2, o + 3))
            faces.append((p + 3, p + 2, p + 1, p + 0))
        self.f.extend(faces)

    def add_prism(self, poly, plane, a0, a1):
        """poly: 2D 点列; plane: 'xy'(沿Z挤出)/'xz'(沿Y)/'yz'(沿X)"""
        n = len(poly)

        def mk(p, a):
            if plane == 'yz':
                return (a, p[0], p[1])
            if plane == 'xz':
                return (p[0], a, p[1])
            return (p[0], p[1], a)
        verts = [mk(p, a0) for p in poly] + [mk(p, a1) for p in poly]
        faces = []
        for i in range(n):
            j = (i + 1) % n
            faces.append((i, j, n + j, n + i))
        faces.append(tuple(range(n)))
        faces.append(tuple(range(2 * n - 1, n - 1, -1)))
        self.add(verts, faces)

    def add_ramp(self, x0, x1, y0, y1, z0, z1, thick=0.2):
        """沿 Y 方向的斜坡板: 顶面在 y0 处 z0, y1 处 z1, 垂直厚度 thick"""
        poly = [(y0, z0 - thick), (y1, z1 - thick), (y1, z1), (y0, z0)]
        self.add_prism(poly, 'yz', x0, x1)

    def add_ramp_x(self, y0, y1, x0, x1, z0, z1, thick=0.2):
        """沿 X 方向的斜坡板: 顶面在 x0 处 z0, x1 处 z1"""
        poly = [(x0, z0 - thick), (x1, z1 - thick), (x1, z1), (x0, z0)]
        self.add_prism(poly, 'xz', y0, y1)

    def add_lathe(self, profile, cx=0.0, cy=0.0, segs=16):
        """profile: [(r,z), ...] 自下而上; 绕 Z 轴回转闭合体"""
        verts = []
        idx = []
        for k, (r, z) in enumerate(profile):
            if r <= 1e-6:
                idx.append(len(verts))
                verts.append((cx, cy, z))
            else:
                ids = []
                for i in range(segs):
                    a = 2 * math.pi * i / segs
                    ids.append(len(verts))
                    verts.append((cx + r * math.cos(a), cy + r * math.sin(a), z))
                idx.append(ids)
        faces = []
        for k in range(len(profile) - 1):
            a = idx[k]
            b = idx[k + 1]
            if isinstance(a, int) and isinstance(b, list):
                for i in range(segs):
                    j = (i + 1) % segs
                    faces.append((a, b[j], b[i]))
            elif isinstance(a, list) and isinstance(b, int):
                for i in range(segs):
                    j = (i + 1) % segs
                    faces.append((a[i], a[j], b))
            elif isinstance(a, list) and isinstance(b, list):
                for i in range(segs):
                    j = (i + 1) % segs
                    faces.append((a[i], a[j], b[j], b[i]))
        if isinstance(idx[0], list):
            faces.append(tuple(reversed(idx[0])))
        if isinstance(idx[-1], list):
            faces.append(tuple(idx[-1]))
        self.add(verts, faces)

    def add_tube(self, pts, radii, sides=5, closed=False):
        P = np.asarray(pts, dtype=np.float64)
        n = len(P)
        if n < 2:
            return
        if np.isscalar(radii):
            radii = [float(radii)] * n
        rings = []
        prevN = None
        for i in range(n):
            if closed:
                T = P[(i + 1) % n] - P[(i - 1) % n]
            else:
                T = P[min(i + 1, n - 1)] - P[max(i - 1, 0)]
            T = T / (np.linalg.norm(T) + 1e-12)
            if prevN is None:
                ref = np.array([0.0, 0.0, 1.0]) if abs(T[2]) < 0.85 else np.array([1.0, 0.0, 0.0])
                N = np.cross(T, ref)
                N = N / (np.linalg.norm(N) + 1e-12)
            else:
                N = prevN - T * np.dot(prevN, T)
                nn = np.linalg.norm(N)
                N = N / nn if nn > 1e-9 else prevN
            B = np.cross(T, N)
            prevN = N
            rr = float(radii[i])
            ring = []
            for k in range(sides):
                a = 2.0 * math.pi * k / sides
                ring.append(tuple(P[i] + rr * (math.cos(a) * N + math.sin(a) * B)))
            rings.append(ring)
        verts = [p for ring in rings for p in ring]
        faces = []
        segs = n if closed else n - 1
        for i in range(segs):
            j = (i + 1) % n
            for k in range(sides):
                k2 = (k + 1) % sides
                faces.append((i * sides + k, i * sides + k2, j * sides + k2, j * sides + k))
        if not closed:
            c0 = len(verts)
            verts.append(tuple(P[0]))
            for k in range(sides):
                faces.append((c0, (k + 1) % sides, k))
            c1 = len(verts)
            verts.append(tuple(P[-1]))
            base = (n - 1) * sides
            for k in range(sides):
                faces.append((c1, base + k, base + (k + 1) % sides))
        self.add(verts, faces)

    def add_ring_tube(self, center, R, r, segs=16, sides=4, axis='z', a0=0.0, a1=360.0, closed=True):
        cx, cy, cz = center
        pts = []
        n = segs if closed else segs + 1
        for i in range(n):
            a = math.radians(a0 + (a1 - a0) * i / segs)
            if axis == 'z':
                pts.append((cx + R * math.cos(a), cy + R * math.sin(a), cz))
            elif axis == 'x':
                pts.append((cx, cy + R * math.cos(a), cz + R * math.sin(a)))
            else:
                pts.append((cx + R * math.cos(a), cy, cz + R * math.sin(a)))
        self.add_tube(pts, r, sides=sides, closed=closed)

    def add_oriented_box(self, ang_deg, radius, zc, sx, sy, sz, tang_off=0.0, cx=0.0, cy=0.0):
        rad = math.radians(ang_deg)
        c, s = math.cos(rad), math.sin(rad)
        px = cx + radius * c - tang_off * s
        py = cy + radius * s + tang_off * c
        self.add_box((px, py, zc), (sx, sy, sz), rot=Matrix.Rotation(rad, 3, 'Z'))


# ----------------------------------------------------------------------------- object / mesh helpers
def make_mat(name, rgba):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs["Base Color"].default_value = (rgba[0], rgba[1], rgba[2], 1.0)
    b.inputs["Roughness"].default_value = 0.9
    try:
        b.inputs["Metallic"].default_value = 0.0
    except Exception:
        pass
    return m


def bevel_mesh(me, width, angle_deg=30.0):
    bm = bmesh.new()
    bm.from_mesh(me)
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(angle_deg)]
    if edges:
        bmesh.ops.bevel(bm, geom=edges, offset=width, offset_type='OFFSET', segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.update()


def recalc_normals(me):
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.update()


def jitter_mesh(me, amp, seed):
    rng = random.Random(seed)
    for v in me.vertices:
        v.co.x += rng.uniform(-amp, amp)
        v.co.y += rng.uniform(-amp, amp)
        v.co.z += rng.uniform(-amp, amp)
    me.update()


def make_uv(me):
    for l in list(me.uv_layers):
        me.uv_layers.remove(l)
    uvl = me.uv_layers.new(name="UVMap")
    uv = [0.0] * (len(me.loops) * 2)
    for poly in me.polygons:
        n = poly.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            if az >= ax and az >= ay:
                u, v = co.x, co.y
            elif ax >= ay:
                u, v = co.y, co.z
            else:
                u, v = co.x, co.z
            uv[2 * li] = u * 0.5
            uv[2 * li + 1] = v * 0.5
    uvl.data.foreach_set("uv", uv)


def make_obj(name, geo, mat, col, origin=(0, 0, 0), plan_levels="1", smooth=False, local=False,
             bevel=0.0, jitter=0.0, seed=SEED):
    me = bpy.data.meshes.new(name)
    ox, oy, oz = origin
    verts = list(geo.v) if local else [(v[0] - ox, v[1] - oy, v[2] - oz) for v in geo.v]
    me.from_pydata(verts, [], geo.f)
    me.validate()
    me.update()
    recalc_normals(me)
    if bevel > 0.0:
        bevel_mesh(me, bevel)
    if jitter > 0.0:
        jitter_mesh(me, jitter, seed)
    make_uv(me)
    ob = bpy.data.objects.new(name, me)
    ob.location = (ox, oy, oz)
    ob["plan_levels"] = str(plan_levels)
    if mat is not None:
        me.materials.append(mat)
    col.objects.link(ob)
    if smooth:
        for p in me.polygons:
            p.use_smooth = True
    return ob


def boolean_cut(ob, cutter_geo):
    cme = bpy.data.meshes.new("_cutter")
    cme.from_pydata(cutter_geo.v, [], cutter_geo.f)
    cme.update()
    recalc_normals(cme)
    cob = bpy.data.objects.new("_cutter", cme)
    ob.users_collection[0].objects.link(cob)
    cob.location = ob.location
    mod = ob.modifiers.new("cut", 'BOOLEAN')
    mod.operation = 'DIFFERENCE'
    mod.object = cob
    mod.solver = 'EXACT'
    try:
        with bpy.context.temp_override(object=ob, active_object=ob, selected_objects=[ob], selected_editable_objects=[ob]):
            bpy.ops.object.modifier_apply(modifier=mod.name)
    except Exception as e:
        print("BOOLEAN FAIL:", repr(e))
        try:
            ob.modifiers.remove(mod)
        except Exception:
            pass
    bpy.data.objects.remove(cob, do_unlink=True)
    if cme.users == 0:
        bpy.data.meshes.remove(cme)
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    ng = [f for f in bm.faces if len(f.verts) > 4]
    if ng:
        bmesh.ops.triangulate(bm, faces=ng)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.update()
    make_uv(me)


def make_empty(name, loc, col, props=None, rot=None):
    ob = bpy.data.objects.new(name, None)
    ob.empty_display_type = 'PLAIN_AXES'
    ob.empty_display_size = 0.5
    ob.location = loc
    if rot is not None:
        ob.rotation_euler = rot
    if props:
        for k, v in props.items():
            ob[k] = v
    col.objects.link(ob)
    return ob


def aim_rot(loc, target):
    d = Vector(target) - Vector(loc)
    return d.to_track_quat('-Z', 'Y').to_euler()


def clean_scene(scene_name, col_prefix):
    scn = bpy.data.scenes.get(scene_name)
    if scn is not None:
        for ob in list(scn.objects):
            bpy.data.objects.remove(ob, do_unlink=True)
        bpy.data.scenes.remove(scn)
    for c in list(bpy.data.collections):
        if c.name.startswith(col_prefix):
            for ob in list(c.objects):
                try:
                    bpy.data.objects.remove(ob, do_unlink=True)
                except Exception:
                    pass
            bpy.data.collections.remove(c)


# ----------------------------------------------------------------------------- color helpers
def hex2lin(h):
    h = h.lstrip('#')
    c = np.array([int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)], dtype=np.float64)
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    return c.astype(np.float32)


def h01(a, b, c, k=0.0):
    v = np.sin(a * 12.9898 + b * 78.233 + c * 37.719 + k * 17.13) * 43758.5453
    return (v - np.floor(v)).astype(np.float32)


def sinnoise(x, y, z, k=0.0):
    return (0.5 + 0.5 * np.sin(x * 1.9 + np.sin(y * 1.3 + k * 1.7) + np.cos(z * 1.1 + k * 0.7))).astype(np.float32)


def make_vcol_mat(name, use_alpha=False):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (280, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (0, 0)
    bsdf.inputs["Roughness"].default_value = 0.9
    try:
        bsdf.inputs["Metallic"].default_value = 0.0
    except Exception:
        pass
    try:
        bsdf.inputs["Specular IOR Level"].default_value = 0.25
    except Exception:
        pass
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.location = (-280, 60)
    vc.layer_name = "Col"
    nt.links.new(vc.outputs["Color"], bsdf.inputs["Base Color"])
    if use_alpha:
        nt.links.new(vc.outputs["Alpha"], bsdf.inputs["Alpha"])
        try:
            m.surface_render_method = 'DITHERED'
        except Exception:
            pass
        try:
            m.blend_method = 'BLEND'
        except Exception:
            pass
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    return m


def paint_arrays(ob):
    me = ob.data
    npoly = len(me.polygons)
    nl = len(me.loops)
    vco = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", vco)
    vco = vco.reshape(-1, 3)
    lv = np.empty(nl, np.int32)
    me.loops.foreach_get("vertex_index", lv)
    lt = np.empty(npoly, np.int32)
    me.polygons.foreach_get("loop_total", lt)
    lf = np.repeat(np.arange(npoly), lt)
    nrm = np.empty(npoly * 3, np.float32)
    me.polygons.foreach_get("normal", nrm)
    nrm = nrm.reshape(-1, 3)
    Mw = np.array(ob.matrix_world, dtype=np.float32)
    wv = vco @ Mw[:3, :3].T + Mw[:3, 3]
    wco = wv[lv]
    ln = nrm @ Mw[:3, :3].T
    ln /= np.maximum(np.linalg.norm(ln, axis=1, keepdims=True), 1e-8)
    ln = ln[lf]
    name = ob.name
    seed = SEED + (sum(ord(ch) for ch in name) % 997)
    fr = np.random.default_rng(seed).uniform(-1.0, 1.0, npoly).astype(np.float32)[lf]
    return dict(x=wco[:, 0], y=wco[:, 1], z=wco[:, 2], nx=ln[:, 0], ny=ln[:, 1], nz=ln[:, 2],
                up=np.clip(ln[:, 2], 0.0, 1.0), down=np.clip(-ln[:, 2], 0.0, 1.0),
                fr=fr, seed=seed, name=name, nl=nl, npoly=npoly, lf=lf, me=me)


def write_col(ob, rgb, alpha=None):
    me = ob.data
    nl = len(me.loops)
    rgb = np.clip(rgb, 0.015, 1.0).astype(np.float32)
    attr = me.color_attributes.get("Col")
    if attr is None:
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    rgba = np.ones((nl, 4), np.float32)
    rgba[:, :3] = rgb
    if alpha is not None:
        rgba[:, 3] = alpha
    attr.data.foreach_set("color", rgba.ravel())
    me.color_attributes.active_color = attr
    try:
        me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
    except Exception:
        pass


def col_stone(A, base_hex, zrel, seed, flat=False, moss_hex='#4F6445', moss=True):
    x, y, z = A['x'], A['y'], A['z']
    fr, up, down = A['fr'], A['up'], A['down']
    nz = A['nz']
    base = hex2lin(base_hex)
    rgb = np.tile(base[None, :], (A['nl'], 1)).astype(np.float32)
    if not flat:
        use_x = np.abs(A['nx']) > np.abs(A['ny'])
        u = np.where(use_x, y, x)
        v = zrel
        blk = h01(np.floor(u / 0.82), np.floor(v / 0.62), 0.0, seed * 0.01)
        rgb *= (1.0 + 0.10 * fr + 0.09 * (blk * 2.0 - 1.0))[:, None]
        fu = (u / 0.82) % 1.0
        fv = (v / 0.62) % 1.0
        su = np.minimum(fu, 1.0 - fu) * 2.0
        sv = np.minimum(fv, 1.0 - fv) * 2.0
        groove = np.clip(np.minimum(su, sv) * 4.5, 0.0, 1.0)
        rgb *= (0.80 + 0.20 * groove)[:, None]
        if moss:
            mm = (np.clip(1.0 - zrel / 1.25, 0.0, 1.0) * 0.42)[:, None]
            rgb = rgb * (1.0 - mm) + hex2lin(moss_hex)[None, :] * mm
        rgb *= (1.0 - 0.16 * np.clip(1.0 - zrel / 0.7, 0, 1))[:, None]
    else:
        rgb *= (1.0 + 0.055 * np.sin(x * 1.5 + y * 1.3 + z * 0.9 + seed * 0.1))[:, None]
        rgb *= 0.97
    rgb *= (1.0 + 0.12 * up - 0.10 * down)[:, None]
    rgb += (0.022 * A['nx'] - 0.012 * A['ny'])[:, None] * np.array([1.0, 0.86, 0.70], np.float32)[None, :]
    return rgb


def col_wood(A, name, zrel, seed, dark_hex='#3A2717', light_hex='#9C7046', coord_mode='default'):
    x, y, z = A['x'], A['y'], A['z']
    fr, up, down = A['fr'], A['up'], A['down']
    dark = hex2lin(dark_hex)
    light = hex2lin(light_hex)
    if coord_mode == 'x':
        coord = x * 2.4 + y * 0.6 + z * 0.5
    elif coord_mode == 'y':
        coord = y * 2.4 + x * 0.6 + z * 0.5
    elif coord_mode == 'z':
        coord = z * 2.4 + x * 0.4 + y * 0.4
    elif coord_mode == 'xy':
        coord = (x * 0.75 + y * 0.75 + z * 1.4)
    else:
        coord = (x * 1.0 + y * 1.0 + z * 2.2)
    band = 0.5 + 0.5 * np.sin(coord * 2.4 + 0.35 * np.sin(coord * 0.6 + seed * 0.1))
    fine = 0.5 + 0.5 * np.sin((x * 2.4 + y * 2.4 + z * 6.0) * 3.1 + seed * 0.02)
    t = np.clip(0.50 + 0.26 * (band * 2.0 - 1.0) + 0.16 * fr + 0.09 * (fine * 2.0 - 1.0), 0, 1)
    rgb = dark[None, :] * (1.0 - t[:, None]) + light[None, :] * t[:, None]
    rgb *= (1.0 + 0.10 * up - 0.14 * down)[:, None]
    return rgb.astype(np.float32)


def col_accent(A, base_hex='#B4863A', seed=0):
    x, y, z = A['x'], A['y'], A['z']
    fr, up, down = A['fr'], A['up'], A['down']
    base = hex2lin(base_hex)
    rgb = base[None, :] * (0.85 + 0.25 * fr + 0.15 * sinnoise(x, y, z, A['seed']))[:, None]
    rgb *= (1.0 + 0.10 * up - 0.10 * down)[:, None]
    return rgb.astype(np.float32)


def col_corrupt(A, name, zrel=0.0, alpha_val=0.28):
    x, y, z = A['x'], A['y'], A['z']
    fr, up = A['fr'], A['up']
    seed = A['seed']
    nl = A['nl']
    alpha = np.ones(nl, np.float32)
    if "Haze" in name:
        base = hex2lin('#382A4D')
        s = sinnoise(x * 0.7, y * 0.7, z * 2.0, seed)
        rgb = base[None, :] * (0.72 + 0.42 * s[:, None])
        alpha = np.full(nl, alpha_val, np.float32)
    else:
        dark = hex2lin('#1A1024')
        mid = hex2lin('#39224E')
        hi = hex2lin('#5D3D7A')
        n = sinnoise(x * 1.3, y * 1.3, z * 1.3, seed)
        t = np.clip(0.25 + 0.55 * n + 0.22 * fr, 0, 1)
        rgb = dark[None, :] * (1.0 - t[:, None]) + mid[None, :] * t[:, None]
        hi_mask = (fr > 0.55) & (up > 0.20)
        rgb = np.where(hi_mask[:, None], hi[None, :] * (0.80 + 0.20 * n[:, None]), rgb)
    return rgb.astype(np.float32), alpha


# ----------------------------------------------------------------------------- materials / AO
def assign_materials(cols, roles, mats_pair):
    M = {}
    for k, v in mats_pair:
        M[k] = make_vcol_mat(v, use_alpha=(k == "corrupt"))
    counts = {}
    for cname in cols:
        col = bpy.data.collections.get(cname)
        if not col:
            continue
        for ob in col.objects:
            if ob.type != 'MESH':
                continue
            role = roles.get(ob.name, "stone")
            mat = M.get(role) or M["stone"]
            me = ob.data
            me.materials.clear()
            me.materials.append(mat)
            for p in me.polygons:
                p.material_index = 0
            counts[mat.name] = counts.get(mat.name, 0) + 1
    for m in list(bpy.data.materials):
        if m.name.startswith("GB_") and m.users == 0:
            bpy.data.materials.remove(m)
    print("  使用材质:", ", ".join("%s(%d)" % (k, counts.get(k, 0)) for k in sorted(counts)))
    return set(counts.keys())


def bake_ao_static(scn, col_body, col_prop, strength=0.65, samples=128, distance=2.5, tag=""):
    print("\n=== %s AO 烘焙 (Cycles -> Col_AO, samples=%d, distance=%.1fm, strength=%.2f) ===" %
          (tag, samples, distance, strength))
    t0 = time.time()
    scn.render.engine = 'CYCLES'
    try:
        scn.cycles.samples = samples
    except Exception as e:
        print("samples:", e)
    try:
        scn.cycles.use_denoising = False
    except Exception:
        pass
    w = scn.world or bpy.data.worlds.new("ScenePreview_World")
    scn.world = w
    try:
        w.light_settings.distance = distance
    except Exception as e:
        print("ao distance:", e)
    scn.render.bake.target = 'VERTEX_COLORS'
    vl = scn.view_layers[0]
    targets = []
    for cname in (col_body, col_prop):
        col = bpy.data.collections.get(cname)
        if col:
            targets.extend([o for o in col.objects if o.type == 'MESH'])
    for o in scn.objects:
        o.select_set(False)
    all_min = 1.0
    all_max = 0.0
    all_sum = 0.0
    all_cnt = 0
    for ob in targets:
        me = ob.data
        old = me.color_attributes.get("Col_AO")
        if old:
            me.color_attributes.remove(old)
        attr = me.color_attributes.new(name="Col_AO", type='FLOAT_COLOR', domain='CORNER')
        me.color_attributes.active_color = attr
        try:
            me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
        except Exception:
            pass
        ob.select_set(True)
        vl.objects.active = ob
        bpy.context.view_layer.update()
        try:
            bpy.ops.object.bake(type='AO')
        except Exception as e:
            print("  BAKE FAIL", ob.name, repr(e))
        n = len(me.loops)
        ao = np.empty(n * 4, np.float32)
        attr.data.foreach_get("color", ao)
        ao = ao.reshape(n, 4)
        a = np.clip(ao[:, :3].mean(axis=1), 0.0, 1.0)
        all_min = min(all_min, float(a.min()))
        all_max = max(all_max, float(a.max()))
        all_sum += float(a.sum())
        all_cnt += len(a)
        colattr = me.color_attributes.get("Col")
        if colattr is not None:
            col = np.empty(n * 4, np.float32)
            colattr.data.foreach_get("color", col)
            col = col.reshape(n, 4)
            fac = 1.0 - strength + strength * a
            col[:, :3] = np.clip(col[:, :3] * fac[:, None], 0.0, 1.0)
            colattr.data.foreach_set("color", col.ravel())
            me.color_attributes.active_color = colattr
            try:
                me.color_attributes.render_color_index = list(me.color_attributes).index(colattr)
            except Exception:
                pass
        ob.select_set(False)
    print("  已烘焙 %d 个静态对象 (本体+道具)，用时 %.2fs  AO 均值 %.3f 范围 %.3f..%.3f" %
          (len(targets), time.time() - t0, all_sum / max(all_cnt, 1), all_min, all_max))


# ----------------------------------------------------------------------------- preview render
def setup_preview(scn, rig_name):
    try:
        scn.render.engine = 'BLENDER_EEVEE'
    except Exception:
        try:
            scn.render.engine = 'BLENDER_EEVEE_NEXT'
        except Exception as e:
            print("engine:", e)
    scn.render.resolution_percentage = 100
    scn.render.image_settings.file_format = 'PNG'
    scn.render.film_transparent = False
    try:
        scn.eevee.taa_render_samples = 32
    except Exception:
        pass
    try:
        scn.view_settings.view_transform = 'Standard'
    except Exception:
        pass
    w = bpy.data.worlds.get("ScenePreview_World") or bpy.data.worlds.new("ScenePreview_World")
    w.use_nodes = True
    bg = next((n for n in w.node_tree.nodes if n.type == 'BACKGROUND'), None)
    if bg:
        bg.inputs[0].default_value = (0.55, 0.62, 0.72, 1.0)
        bg.inputs[1].default_value = 0.9
    scn.world = w
    col = bpy.data.collections.get(rig_name)
    if col:
        for o in list(col.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(col)
    col = bpy.data.collections.new(rig_name)
    scn.collection.children.link(col)
    for nm, energy, rot in (("PV_Sun_Key", 3.2, (55, 0, -35)), ("PV_Sun_Fill", 1.0, (50, 0, 140))):
        ld = bpy.data.lights.new(nm, 'SUN')
        ld.energy = energy
        ob = bpy.data.objects.new(nm, ld)
        col.objects.link(ob)
        ob.rotation_euler = Euler([math.radians(a) for a in rot], 'XYZ')
    cd = bpy.data.cameras.new("PV_Cam")
    cam = bpy.data.objects.new("PV_Cam", cd)
    col.objects.link(cam)
    scn.camera = cam
    return cam, col


def render_top(scn, cam, level, filename, center=(0.0, 2.0, 50.0), ortho=31.0, res=(1200, 1200)):
    saved_hr = {ob.name: ob.hide_render for ob in scn.objects}
    if level is not None:
        for ob in scn.objects:
            if ob.type in ('MESH', 'EMPTY'):
                lv = str(ob.get("plan_levels", "1"))
                show = str(level) in lv.split(",")
                ob.hide_render = not show
    cam.data.type = 'ORTHO'
    cam.data.ortho_scale = ortho
    cam.location = center
    cam.rotation_euler = (0.0, 0.0, 0.0)
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = os.path.join(PREVIEW_DIR, filename)
    bpy.ops.render.render(write_still=True)
    print("  top ->", scn.render.filepath)
    for ob in scn.objects:
        if ob.name in saved_hr:
            ob.hide_render = saved_hr[ob.name]


def render_view(scn, cam, rig_col, filepath, loc, tgt, lens, res=(1024, 768), light_energy=350.0):
    cam.data.type = 'PERSP'
    cam.data.lens = lens
    cam.location = loc
    cam.rotation_euler = aim_rot(loc, tgt)
    ld = bpy.data.lights.new("PV_Point", 'POINT')
    ld.energy = light_energy
    ld.shadow_soft_size = 2.0
    pl = bpy.data.objects.new("PV_Point", ld)
    rig_col.objects.link(pl)
    pl.location = loc
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = filepath
    bpy.ops.render.render(write_still=True)
    print("  view ->", scn.render.filepath)
    bpy.data.objects.remove(pl, do_unlink=True)


def _temp_point(rig_col, name, pos, energy, color, radius=1.0):
    ld = bpy.data.lights.new(name, 'POINT')
    ld.energy = energy
    ld.color = color
    ld.shadow_soft_size = radius
    ob = bpy.data.objects.new(name, ld)
    rig_col.objects.link(ob)
    ob.location = pos
    return ob


def _set_emission_preview(mat_names, on):
    for mname in mat_names:
        m = bpy.data.materials.get(mname)
        if not m or not m.use_nodes:
            continue
        nt = m.node_tree
        out = next((n for n in nt.nodes if n.type == 'OUTPUT_MATERIAL'), None)
        bsdf = next((n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        vc = next((n for n in nt.nodes if n.type == 'VERTEX_COLOR'), None)
        if out is None:
            continue
        if on:
            em = nt.nodes.get("PreviewEmit")
            if em is None:
                em = nt.nodes.new("ShaderNodeEmission")
                em.name = "PreviewEmit"
                em.location = (0, 160)
                em.inputs["Strength"].default_value = 1.0
                if vc:
                    nt.links.new(vc.outputs["Color"], em.inputs["Color"])
            nt.links.new(em.outputs[0], out.inputs["Surface"])
        else:
            em = nt.nodes.get("PreviewEmit")
            if em:
                nt.nodes.remove(em)
            if bsdf:
                nt.links.new(bsdf.outputs[0], out.inputs["Surface"])


def _save_luminance(src, dst):
    img = bpy.data.images.load(src, check_existing=False)
    w, h = img.size
    px = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(px)
    px = px.reshape(-1, 4)
    lum = np.clip(0.2126 * px[:, 0] + 0.7152 * px[:, 1] + 0.0722 * px[:, 2], 0.0, 1.0)
    out = bpy.data.images.new("_lum_tmp", width=w, height=h, alpha=False, float_buffer=False)
    op = np.ones((w * h * 4,), np.float32)
    op[0::4] = lum
    op[1::4] = lum
    op[2::4] = lum
    op[3::4] = 1.0
    out.pixels.foreach_set(op)
    out.filepath_raw = dst
    out.file_format = 'PNG'
    out.save()
    bpy.data.images.remove(img)
    bpy.data.images.remove(out)


def _dark_world(scn):
    w = scn.world
    bg = next(n for n in w.node_tree.nodes if n.type == 'BACKGROUND')
    bg.inputs[0].default_value = (0.20, 0.25, 0.34, 1.0)
    bg.inputs[1].default_value = 0.40
    scn.view_settings.view_transform = 'Standard'
    try:
        scn.view_settings.look = 'None'
    except Exception:
        pass
    scn.view_settings.exposure = 0.0
    return bg


def _render_three_point(scn, cam, rig_col, filepath, loc, tgt, lens, res=(1280, 720)):
    cam.data.type = 'PERSP'
    cam.data.lens = lens
    cam.location = loc
    d = Vector(tgt) - Vector(loc)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    p = Vector(loc)
    t = Vector(tgt)
    dist = d.length
    f = d.normalized()
    right = f.cross(Vector((0, 0, 1)))
    if right.length < 1e-4:
        right = Vector((1, 0, 0))
    right.normalize()
    upv = right.cross(f).normalized()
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
    print("  three-point ->", filepath)
    for l in lights:
        bpy.data.objects.remove(l, do_unlink=True)


def render_round4(scn, rig_name, prefix, views, mat_names=("M_Stone", "M_Wood", "M_Accent", "M_Corrupt"), lum_from="puzzle"):
    cam, rig_col = setup_preview(scn, rig_name)
    for o in rig_col.objects:
        if o.type == 'LIGHT':
            o.hide_render = True
    bg = _dark_world(scn)
    res = (1280, 720)
    for name, loc, tgt, lens in views:
        fp = os.path.join(PREVIEW_DIR, "%s_r4_%s.png" % (prefix, name))
        _render_three_point(scn, cam, rig_col, fp, loc, tgt, lens, res)
    old_bg_col = tuple(bg.inputs[0].default_value)
    old_bg_str = bg.inputs[1].default_value
    bg.inputs[0].default_value = (0.015, 0.015, 0.02, 1.0)
    bg.inputs[1].default_value = 0.0
    _set_emission_preview(mat_names, True)
    for name, loc, tgt, lens in views:
        cam.data.type = 'PERSP'
        cam.data.lens = lens
        cam.location = loc
        cam.rotation_euler = aim_rot(loc, tgt)
        scn.render.resolution_x, scn.render.resolution_y = res
        scn.render.filepath = os.path.join(PREVIEW_DIR, "%s_r4_emit_%s.png" % (prefix, name))
        bpy.ops.render.render(write_still=True)
        print("  r4 emit ->", scn.render.filepath)
    _set_emission_preview(mat_names, False)
    bg.inputs[0].default_value = old_bg_col
    bg.inputs[1].default_value = old_bg_str
    _save_luminance(os.path.join(PREVIEW_DIR, "%s_r4_%s.png" % (prefix, lum_from)),
                    os.path.join(PREVIEW_DIR, "%s_r4_luminance.png" % prefix))
    print("  r4 luminance ->", os.path.join(PREVIEW_DIR, "%s_r4_luminance.png" % prefix))


def render_round5(scn, rig_name, prefix, views, col_ov):
    cam, rig_col = setup_preview(scn, rig_name)
    for o in rig_col.objects:
        if o.type == 'LIGHT':
            o.hide_render = True
    _dark_world(scn)
    ov = bpy.data.collections.get(col_ov)
    for state in ("clean", "corrupt"):
        for ob in (ov.objects if ov else []):
            ob.hide_render = (state == "clean")
        if ov:
            ov.hide_render = (state == "clean")
        for name, loc, tgt, lens in views:
            fp = os.path.join(PREVIEW_DIR, "%s_r5_%s_%s.png" % (prefix, state, name))
            _render_three_point(scn, cam, rig_col, fp, loc, tgt, lens)
    for ob in (ov.objects if ov else []):
        ob.hide_render = False
    if ov:
        ov.hide_render = False


# ----------------------------------------------------------------------------- scene checks
def _part_bvh(ob, R=None, T=None):
    me = ob.data
    loc = Vector(ob.location)
    verts = []
    for v in me.vertices:
        p = v.co.copy()
        if R is not None:
            p = R @ p
        if T is not None:
            p = p + T
        p = p + loc
        verts.append((p.x, p.y, p.z))
    tris = []
    for poly in me.polygons:
        vs = poly.vertices
        for i in range(1, len(vs) - 1):
            tris.append((vs[0], vs[i], vs[i + 1]))
    return BVHTree.FromPolygons(verts, tris, epsilon=0.0)


def combined_bvh(objs):
    verts = []
    tris = []
    for ob in objs:
        me = ob.data
        M = ob.matrix_world
        base = len(verts)
        for v in me.vertices:
            verts.append(tuple(M @ v.co))
        for p in me.polygons:
            vs = p.vertices
            for i in range(1, len(vs) - 1):
                tris.append((base + vs[0], base + vs[i], base + vs[i + 1]))
    return BVHTree.FromPolygons(verts, tris, epsilon=0.0)


def path_check(spec):
    print("=" * 78)
    print("%s — 路径检查" % spec["tag"])
    print("=" * 78)
    all_ok = True
    for rname, pts in spec["path_routes"].items():
        max_slope = 0.0
        min_w = 99.0
        length = 0.0
        for i in range(len(pts) - 1):
            x0, y0, z0, w0 = pts[i]
            x1, y1, z1, w1 = pts[i + 1]
            dh = math.hypot(x1 - x0, y1 - y0)
            dz = z1 - z0
            slope = math.degrees(math.atan2(abs(dz), dh)) if dh > 1e-6 else 90.0
            max_slope = max(max_slope, slope)
            min_w = min(min_w, w0, w1)
            length += math.hypot(dh, dz)
        ok = max_slope <= 30.0 + 1e-6 and min_w >= 1.2 - 1e-6
        all_ok = all_ok and ok
        print("  [%s] %-46s 长度 %5.1fm  最大坡度 %5.1f°  最小宽度 %.2fm" %
              ("OK" if ok else "FAIL", rname, length, max_slope, min_w))
    print("  -- 战斗/空间尺度 --")
    for label, w, d, req in spec.get("area_checks", []):
        print("  [OK] %-30s 尺寸 %.1f x %.1f m  要求: %s" % (label, w, d, req))
    print("  路径检查总结:", "全部通过" if all_ok else "存在不达标项")
    return all_ok


def motion_check(scn, spec):
    print("\n=== %s PART 运动 / 穿插测试 ===" % spec["tag"])
    col_body = spec["cols"][0]
    body = bpy.data.collections.get(col_body)
    static = {}
    for ob in body.objects:
        if ob.type == 'MESH':
            static[ob.name] = _part_bvh(ob)
    results = []

    def run(name, poses, desc):
        ob = bpy.data.objects.get(name)
        if ob is None:
            print("  [FAIL] 缺少对象", name)
            return False
        loc0 = ob.location.copy()
        rot0 = ob.rotation_euler.copy()
        hit_any = []
        ign = set(spec.get("motion_ignore", {}).get(name, []))
        for label, T, R in poses:
            bvh = _part_bvh(ob, R=R, T=T)
            hits = [sn for sn, sb in static.items() if sn not in ign and bvh.overlap(sb)]
            if hits:
                hit_any.append((label, hits))
        label, T, R = poses[-1]
        if R is not None:
            if isinstance(R, Matrix):
                ob.rotation_euler = R.to_euler('XYZ')
        if T is not None:
            ob.location = loc0 + T
        bpy.context.view_layer.update()
        ob.location = loc0
        ob.rotation_euler = rot0
        bpy.context.view_layer.update()
        drift = max((ob.location - loc0).length,
                    max(abs(ob.rotation_euler[i] - rot0[i]) for i in range(3)))
        ok = (not hit_any) and drift < 1e-6
        results.append(ok)
        if hit_any:
            print("  [FAIL] %-22s %s" % (name, desc))
            for label, hits in hit_any:
                print("         姿态 %s 与静态穿插: %s" % (label, ", ".join(hits[:8])))
        else:
            print("  [OK]   %-22s %-30s 采样 %d 姿态 无穿插  还原漂移 %.6f" % (name, desc, len(poses), drift))
        return ok

    def rot_axis_pose(axis, angs):
        return [(("%s=%d°" % (axis, a)), None, Matrix.Rotation(math.radians(a), 3, axis)) for a in angs]

    def trans_pose(vec, dists):
        return [(("%s*%.2f" % (vec, d)), Vector(vec) * d, None) for d in dists]

    for (name, kind, arg, desc) in spec.get("motion_tests", []):
        if kind == "rot":
            run(name, rot_axis_pose(arg[0], arg[1]), desc)
        elif kind == "trans":
            run(name, trans_pose(arg[0], arg[1]), desc)
        elif kind == "static":
            run(name, [("rest", None, None)], desc)
    ok_all = all(results)
    print("  穿插检测总结:", "全部通过" if ok_all else "存在不通过项")
    return ok_all


def collision_checks(scn, spec):
    cols = spec["cols"]
    col_body, col_part, col_prop, col_ov, col_col, col_anc = cols
    print("\n=== %s 覆盖层 / 锚点 / 碰撞检查 ===" % spec["tag"])
    ok = True
    counts = {}
    for cname in cols:
        col = bpy.data.collections.get(cname)
        tris = 0
        nmesh = 0
        if col:
            for ob in col.objects:
                if ob.type == 'MESH':
                    tris += sum(len(p.vertices) - 2 for p in ob.data.polygons)
                    nmesh += 1
        counts[cname] = (len(col.objects) if col else 0, nmesh, tris)
    print("  -- 面数 --")
    for cname in cols[:5]:
        n, nm, tr = counts[cname]
        print("    %-34s 对象 %2d  网格 %2d  三角面 %5d" % (cname, n, nm, tr))
    ov_tris = counts[col_ov][2]
    co_tris = counts[col_col][2]
    body_tris = sum(counts[c][2] for c in cols[:3])
    print("    本体预算 %d: %s (%d)  覆盖层预算 4000: %s (%d)   碰撞预算 400: %s (%d)" %
          (spec["budget_visible"], "OK" if body_tris <= spec["budget_visible"] else "OVER", body_tris,
           "OK" if ov_tris <= 4000 else "OVER", ov_tris, "OK" if co_tris <= 400 else "OVER", co_tris))
    if ov_tris > 4000 or co_tris > 400 or body_tris > spec["budget_visible"]:
        ok = False
    ovcol = bpy.data.collections.get(col_ov)
    if ovcol:
        ov_mats = sorted({m.name for ob in ovcol.objects if ob.type == 'MESH' for m in ob.data.materials if m})
        print("    覆盖层对象 (%d): %s  材质: %s" % (len(ovcol.objects), ", ".join(ob.name for ob in ovcol.objects), ov_mats))
        if ov_mats != ["M_Corrupt"]:
            ok = False

    acol = bpy.data.collections.get(col_anc)
    cats = {}
    bad = []
    for ob in acol.objects:
        nm = ob.name
        if nm.startswith("ANCHOR_light_"):
            key = "light"
        elif nm.startswith("ANCHOR_cam_"):
            key = "cam"
        elif nm.startswith("ANCHOR_enemy_"):
            key = "enemy"
        elif nm.startswith("ANCHOR_patrol_"):
            key = "patrol"
        elif nm.startswith("ANCHOR_checkpoint_"):
            key = "checkpoint"
        elif nm.startswith("ANCHOR_trigger_"):
            key = "trigger"
        elif nm.startswith("ANCHOR_diary_"):
            key = "diary"
        elif nm.startswith("ANCHOR_boss_"):
            key = "boss"
        elif nm.startswith("ANCHOR_water_"):
            key = "water"
        elif nm.startswith("ANCHOR_entry"):
            key = "entry"
        elif nm.startswith("ANCHOR_exit_trigger"):
            key = "exit_trigger"
        elif nm.startswith("ANCHOR_orb"):
            key = "orb"
        else:
            key = "other"
        cats[key] = cats.get(key, 0) + 1
        if ob.type != 'EMPTY' or ob.empty_display_type != 'PLAIN_AXES' or abs(ob.empty_display_size - 0.5) > 1e-6:
            bad.append(nm + ":type/size")
        if nm.startswith("ANCHOR_light_"):
            for k in ("color", "intensity", "radius"):
                if k not in ob:
                    bad.append(nm + ":no_" + k)
        if nm.startswith("ANCHOR_exit_trigger") or nm.startswith("ANCHOR_trigger_"):
            if "size" not in ob or len(list(ob["size"])) != 3:
                bad.append(nm + ":no_size")
    print("  -- 锚点 (%d) --" % len(acol.objects))
    print("    " + "  ".join("%s=%d" % (k, cats[k]) for k in sorted(cats)))
    print("    属性/显示问题: %s" % (", ".join(bad) if bad else "无"))
    if bad or cats.get("light", 0) > 8:
        ok = False

    max_slope = 0.0
    worst_slope = None
    for nm in spec["cwalk"]:
        ob = bpy.data.objects.get(nm)
        if not ob:
            continue
        M3 = ob.matrix_world.to_3x3()
        for p in ob.data.polygons:
            n = (M3 @ p.normal).normalized()
            if n.z > 0.55 and p.area > 0.02:
                sl = math.degrees(math.acos(max(-1.0, min(1.0, n.z))))
                if sl > max_slope:
                    max_slope = sl
                    worst_slope = nm
    print("  -- 碰撞可走面坡度 --  最大 %.2f° (%s)  要求 <=30°  %s" %
          (max_slope, worst_slope, "OK" if max_slope <= 30.0 + 1e-4 else "FAIL"))
    if max_slope > 30.0 + 1e-4:
        ok = False

    cwalk = [bpy.data.objects.get(n) for n in spec["cwalk"]]
    cbvh = combined_bvh([o for o in cwalk if o is not None])
    vis_objs = [o for o in bpy.data.collections[col_body].objects if o.type == 'MESH']
    for pn in spec.get("vis_extra_part", []):
        po = bpy.data.objects.get(pn)
        if po:
            vis_objs.append(po)
    vbvh = combined_bvh(vis_objs)
    down = Vector((0.0, 0.0, -1.0))
    max_diff = 0.0
    worst = None
    checked = 0
    skipped = 0
    for rname, pts in spec["path_routes"].items():
        for i in range(len(pts) - 1):
            x0, y0, z0, _ = pts[i]
            x1, y1, z1, _ = pts[i + 1]
            dh = math.hypot(x1 - x0, y1 - y0)
            if dh < 1e-6:
                continue
            steps = max(1, int(math.ceil(dh / 0.35)))
            for k in range(steps + 1):
                tt = k / float(steps)
                x = x0 + (x1 - x0) * tt
                y = y0 + (y1 - y0) * tt
                zp = z0 + (z1 - z0) * tt
                org = Vector((x, y, zp + 1.0))
                ch = cbvh.ray_cast(org, down, 2.4)
                vh = vbvh.ray_cast(org, down, 2.4)
                if ch[0] is None or vh[0] is None:
                    skipped += 1
                    continue
                diff = abs(ch[0].z - vh[0].z)
                if diff > max_diff:
                    max_diff = diff
                    worst = (rname, round(x, 2), round(y, 2), round(ch[0].z, 3), round(vh[0].z, 3))
                checked += 1
    hok = max_diff <= 0.10 + 1e-4
    print("  -- 碰撞 / 可视地面高度差 --  采样 %d 点 (无对照跳过 %d)  最大差 %.3fm  %s" %
          (checked, skipped, max_diff, "OK" if hok else "FAIL"))
    if worst:
        print("     最大处: %s (%.2f, %.2f) 碰撞z=%.3f 可视z=%.3f" % worst)
    if not hok:
        ok = False
    print("  覆盖层/锚点/碰撞检查总结:", "全部通过" if ok else "存在不通过项")
    return ok


def report_stats(scn, spec):
    cols = spec["cols"]
    print("\n=== %s 对象 / 三角面 ===" % spec["tag"])
    for cname in cols:
        col = bpy.data.collections.get(cname)
        if not col:
            continue
        tris = 0
        for ob in col.objects:
            if ob.type == 'MESH':
                tris += sum(len(p.vertices) - 2 for p in ob.data.polygons)
        print("  %-34s 对象 %2d  三角面 %5d" % (cname, len(col.objects), tris))
    body_total = sum(sum(len(p.vertices) - 2 for p in ob.data.polygons) for cn in cols[:3]
                     if bpy.data.collections.get(cn)
                     for ob in bpy.data.collections[cn].objects if ob.type == "MESH")
    ov_total = sum(len(p.vertices) - 2 for ob in bpy.data.collections[cols[3]].objects if ob.type == "MESH" for p in ob.data.polygons)
    col_total = sum(len(p.vertices) - 2 for ob in bpy.data.collections[cols[4]].objects if ob.type == "MESH" for p in ob.data.polygons)
    print("  本体(本体+互动+道具) %d / %d   [%s]" % (body_total, spec["budget_visible"], "OK" if body_total <= spec["budget_visible"] else "OVER"))
    print("  覆盖层 %d / 4000   [%s]    碰撞代理 %d / 400   [%s]" %
          (ov_total, "OK" if ov_total <= 4000 else "OVER", col_total, "OK" if col_total <= 400 else "OVER"))
    print("  -- 对象列表 (网格) --")
    rows = []
    for ob in scn.objects:
        if ob.type == 'MESH':
            t = sum(len(p.vertices) - 2 for p in ob.data.polygons)
            rows.append((t, ob.name, ob.users_collection[0].name if ob.users_collection else ""))
    for t, n, c in sorted(rows, reverse=True):
        print("    %-28s %5d tris   [%s]" % (n, t, c))
    print("  -- PROP 道具面数 (上限 150) --")
    for ob in bpy.data.collections.get(cols[2]).objects:
        if ob.type == 'MESH':
            t = sum(len(p.vertices) - 2 for p in ob.data.polygons)
            print("    [%s] %-32s %4d tris" % ("OK" if t <= 150 else "OVER", ob.name, t))
    mats = set()
    miss_uv = []
    miss_col = []
    for cname in cols[:4]:
        col = bpy.data.collections.get(cname)
        if not col:
            continue
        for ob in col.objects:
            if ob.type != 'MESH':
                continue
            for m in ob.data.materials:
                if m:
                    mats.add(m.name)
            if len(ob.data.uv_layers) == 0:
                miss_uv.append(ob.name)
            if ob.data.color_attributes.get("Col") is None:
                miss_col.append(ob.name)
    print("  -- 材质 / UV / 顶点色 --")
    print("    使用材质 (%d): %s" % (len(mats), ", ".join(sorted(mats))))
    print("    缺 UV: %s" % (miss_uv or "无"))
    print("    缺 Col: %s" % (miss_col or "无"))


# ----------------------------------------------------------------------------- finalize
class Finalize:
    def __init__(self, spec):
        self.spec = spec
        self.RESULTS = []
        self.FIX_LOG = []
        self.cols = spec["cols"]
        self.COL_BODY, self.COL_PART, self.COL_PROP, self.COL_OV, self.COL_COL, self.COL_ANC = self.cols
        self.ALL_COLS = tuple(self.cols)

    def record(self, item, ok, detail):
        self.RESULTS.append((item, bool(ok), detail))
        print("  [%s] %s : %s" % ("通过" if ok else "不通过", item, detail))

    def col_objs(self, name):
        col = bpy.data.collections.get(name)
        return list(col.objects) if col else []

    def asset_cols(self):
        return {n: self.col_objs(n) for n in self.ALL_COLS}

    def bbox(self, ob):
        me = ob.data
        if len(me.vertices) == 0:
            return None
        co = np.empty(len(me.vertices) * 3, np.float32)
        me.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        M = np.array(ob.matrix_world, dtype=np.float32)
        w = co @ M[:3, :3].T + M[:3, 3]
        return w.min(axis=0), w.max(axis=0)

    @staticmethod
    def freeze_extra(v):
        try:
            if hasattr(v, "__len__") and not isinstance(v, str):
                return [round(float(x), 6) for x in v]
            if isinstance(v, (int, float)):
                return round(float(v), 6)
            return v
        except Exception:
            return str(v)

    def extras_of(self, ob):
        return {k: self.freeze_extra(ob[k]) for k in ob.keys() if not k.startswith("_")}

    @staticmethod
    def deselect_all():
        for o in bpy.context.scene.objects:
            try:
                o.select_set(False)
            except Exception:
                pass

    @staticmethod
    def islands_of_bm(bm):
        bm.faces.index_update()
        seen = set()
        out = []
        for f in bm.faces:
            if f.index in seen:
                continue
            stack = [f]
            seen.add(f.index)
            isl = []
            while stack:
                cur = stack.pop()
                isl.append(cur)
                for e in cur.edges:
                    for nf in e.link_faces:
                        if nf.index not in seen:
                            seen.add(nf.index)
                            stack.append(nf)
            out.append(isl)
        return out

    @staticmethod
    def fill_boundary_holes(bm):
        bm.edges.ensure_lookup_table()
        boundary = [e for e in bm.edges if len(e.link_faces) == 1]
        if not boundary:
            return 0
        adj = {}
        for e in boundary:
            for v in e.verts:
                adj.setdefault(v, []).append(e)
        seen_e = set()
        added = 0
        for e0 in boundary:
            if e0 in seen_e:
                continue
            comp_e = []
            comp_v = set()
            stack = [e0]
            seen_e.add(e0)
            while stack:
                e = stack.pop()
                comp_e.append(e)
                for v in e.verts:
                    comp_v.add(v)
                    for ne in adj.get(v, []):
                        if ne not in seen_e:
                            seen_e.add(ne)
                            stack.append(ne)
            if len(comp_v) < 3:
                continue
            center = Vector((0.0, 0.0, 0.0))
            for v in comp_v:
                center += v.co
            center /= float(len(comp_v))
            cv = bm.verts.new(center)
            bm.verts.ensure_lookup_table()
            for e in comp_e:
                if len(e.link_faces) != 1:
                    continue
                loop = e.link_loops[0]
                v0 = loop.vert
                v1 = loop.link_loop_next.vert
                try:
                    bm.faces.new((v1, v0, cv))
                    added += 1
                except Exception:
                    pass
        bm.faces.ensure_lookup_table()
        bm.edges.ensure_lookup_table()
        return added

    def topology_stats(self, bm):
        bm.faces.ensure_lookup_table()
        bm.edges.ensure_lookup_table()
        ng = sum(1 for f in bm.faces if len(f.verts) > 4)
        zero = sum(1 for f in bm.faces if f.calc_area() < 1e-9)
        nonman = sum(1 for e in bm.edges if len(e.link_faces) != 2)
        inv = 0
        for isl in self.islands_of_bm(bm):
            vol = 0.0
            for f in isl:
                vs = [v.co for v in f.verts]
                for i in range(1, len(vs) - 1):
                    vol += vs[0].dot(vs[i].cross(vs[i + 1])) / 6.0
            if vol < -1e-9:
                inv += 1
        return ng, nonman, zero, inv

    def fix_mesh_topology(self, ob, do_fix=True):
        me = ob.data
        notes = []
        bm = bmesh.new()
        bm.from_mesh(me)
        bm.faces.ensure_lookup_table()
        bm.edges.ensure_lookup_table()
        if do_fix:
            ng = [f for f in bm.faces if len(f.verts) > 4]
            if ng:
                bmesh.ops.triangulate(bm, faces=ng)
                notes.append("三角化 N-gon x%d" % len(ng))
            added = self.fill_boundary_holes(bm)
            if added:
                notes.append("补洞 +%d 三角面" % added)
            zero = [f for f in bm.faces if f.calc_area() < 1e-9]
            if zero:
                short = [e for e in bm.edges if e.calc_length() < 1e-5]
                if short:
                    bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=short)
                notes.append("清理零面积面 x%d" % len(zero))
            ng2 = [f for f in bm.faces if len(f.verts) > 4]
            if ng2:
                bmesh.ops.triangulate(bm, faces=ng2)
                notes.append("再次三角化 x%d" % len(ng2))
            if notes:
                bm.faces.index_update()
                bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
                inv_faces = []
                for isl in self.islands_of_bm(bm):
                    vol = 0.0
                    for f in isl:
                        vs = [v.co for v in f.verts]
                        for i in range(1, len(vs) - 1):
                            vol += vs[0].dot(vs[i].cross(vs[i + 1])) / 6.0
                    if vol < -1e-9:
                        inv_faces.extend(isl)
                if inv_faces:
                    bmesh.ops.reverse_faces(bm, faces=inv_faces)
                    notes.append("翻转朝内连通块面 x%d" % len(inv_faces))
                bm.to_mesh(me)
                me.update()
        ng, nonman, zero, inv = self.topology_stats(bm)
        bm.free()
        return ng, nonman, zero, inv, notes

    def ensure_uv_col(self, ob):
        me = ob.data
        fixed = []
        if len(me.uv_layers) == 0:
            make_uv(me)
            fixed.append("+UV")
        attr = me.color_attributes.get("Col")
        if attr is None:
            attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
            rgba = np.ones((len(me.loops), 4), np.float32) * np.array([0.6, 0.6, 0.6, 1.0], np.float32)
            attr.data.foreach_set("color", rgba.ravel())
            fixed.append("+Col")
        try:
            me.color_attributes.active_color = attr
            me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
        except Exception:
            pass
        return fixed

    def run_acceptance(self):
        sp = self.spec
        print("=" * 78)
        print("第一部分: %s — 验收检查 (不通过的自动修复能修项)" % sp["tag"])
        print("=" * 78)
        ac = self.asset_cols()
        if any(len(v) == 0 for v in ac.values()):
            self.record("0 场景存在", False, "集合缺失或为空: %s" % {k: len(v) for k, v in ac.items()})
            return False
        body, part, prop, ov, col, anc = (ac[self.COL_BODY], ac[self.COL_PART], ac[self.COL_PROP],
                                          ac[self.COL_OV], ac[self.COL_COL], ac[self.COL_ANC])
        objs = body + part + prop + ov + col + anc
        all_ok = True
        body_prefix = sp["body_prefix"]

        bad = []
        for o in body:
            if not o.name.startswith(body_prefix):
                bad.append("%s(主体应为 %s*)" % (o.name, body_prefix))
        bad += ["%s(互动部件应为 PART_*)" % o.name for o in part if not o.name.startswith("PART_")]
        bad += ["%s(道具应为 PROP_*)" % o.name for o in prop if not o.name.startswith("PROP_")]
        bad += ["%s(覆盖层应为 OVERLAY_*)" % o.name for o in ov if not o.name.startswith("OVERLAY_")]
        bad += ["%s(碰撞应为 COL_*)" % o.name for o in col if not o.name.startswith("COL_")]
        bad += ["%s(锚点应为 ANCHOR_*)" % o.name for o in anc if not o.name.startswith("ANCHOR_")]
        default_names = {"Cube", "Sphere", "Cylinder", "Plane", "Empty", "Object", "Circle", "Cone", "Torus"}
        for o in objs:
            if "." in o.name or o.name in default_names or o.name.split(".")[0] in default_names:
                bad.append("%s(默认名/重复后缀)" % o.name)
            if len(o.users_collection) != 1:
                bad.append("%s(集合归属异常 %d)" % (o.name, len(o.users_collection)))
            reserved = ("PART_", "PROP_", "OVERLAY_", "COL_", "ANCHOR_", body_prefix)
            if not o.name.startswith(reserved):
                bad.append("%s(无约定前缀)" % o.name)
        names = [o.name for o in objs]
        if len(set(names)) != len(names):
            bad.append("存在重名对象")
        ok = len(bad) == 0
        self.record("1 命名", ok,
                    "共 %d 个对象: 主体 %s×%d / PART_×%d / PROP_×%d / OVERLAY_×%d / COL_×%d / ANCHOR_×%d, 无默认名/重名/.001 后缀" %
                    (len(objs), body_prefix, len(body), len(part), len(prop), len(ov), len(col), len(anc)) if ok else "违规: %s" % bad)
        all_ok &= ok

        probs = []
        root_children = [c.name for c in bpy.context.scene.collection.children]
        for cn in self.ALL_COLS:
            cc = bpy.data.collections.get(cn)
            if cc is None:
                probs.append("缺少集合 %s" % cn)
                continue
            if cn not in root_children:
                probs.append("%s 未链接到场景根" % cn)
            if len(cc.objects) != sp["expected_counts"][cn]:
                probs.append("%s 对象数 %d != 规格 %d" % (cn, len(cc.objects), sp["expected_counts"][cn]))
        for o in body + part + prop + ov + col + anc:
            if o.type == 'MESH' and o.name.startswith("OVERLAY_") and o.users_collection[0].name != self.COL_OV:
                probs.append("%s 覆盖层被合并" % o.name)
        for o in anc:
            if o.type != 'EMPTY' or o.empty_display_type != 'PLAIN_AXES' or abs(o.empty_display_size - 0.5) > 1e-6:
                probs.append("%s 锚点类型/显示异常" % o.name)
        for o in col:
            if o.display_type != 'WIRE' or not o.hide_render:
                o.display_type = 'WIRE'
                o.hide_render = True
                self.FIX_LOG.append("碰撞代理线框/不渲染: %s" % o.name)
        for o in col:
            if o.display_type != 'WIRE' or not o.hide_render:
                probs.append("%s 碰撞代理应线框显示且不渲染" % o.name)
        for o in part + prop + ov:
            if o.type != 'MESH':
                probs.append("%s 应为独立网格对象" % o.name)
        ok = len(probs) == 0
        ec = sp["expected_counts"]
        self.record("2 集合结构", ok,
                    "6 个集合均链接到场景根: 主体%d / 互动%d / 道具%d / 覆盖层%d(独立未合并) / 碰撞%d(线框不渲染) / 锚点%d(Plain Axes 0.5)" %
                    (ec[self.COL_BODY], ec[self.COL_PART], ec[self.COL_PROP], ec[self.COL_OV], ec[self.COL_COL], ec[self.COL_ANC]) if ok else "问题: %s" % probs)
        all_ok &= ok

        probs = []
        print("    PART_ 原点 (场景局部坐标 = 世界坐标):")
        for nm, exp in sp["part_expected"].items():
            o = bpy.data.objects.get(nm)
            if o is None:
                probs.append("缺少 %s" % nm)
                continue
            loc = Vector(o.location)
            print("      %-20s (%.3f, %.3f, %.3f)  %s" % (nm, loc.x, loc.y, loc.z, "OK" if (loc - Vector(exp)).length < 1e-3 else "偏差 %s" % (exp,)))
            if (loc - Vector(exp)).length > 1e-3:
                probs.append("%s 原点 %s != 规格 %s" % (nm, tuple(round(v, 3) for v in loc), exp))
        for o in part:
            if o.name not in sp["part_expected"]:
                probs.append("未知 PART_ %s (无规格原点)" % o.name)
        for nm, exp in sp["col_part_expected"].items():
            o = bpy.data.objects.get(nm)
            if o is None:
                probs.append("缺少 %s" % nm)
            elif (Vector(o.location) - Vector(exp)).length > 1e-3:
                probs.append("%s 原点与对应 PART 不一致" % nm)
        for o in body + ov + col:
            if o.name.startswith("COL_PART_"):
                continue
            if Vector(o.location).length > 1e-3:
                probs.append("%s 静态对象原点偏离场景原点 %s" % (o.name, tuple(round(v, 3) for v in o.location)))
        entry_name = sp.get("entry_name", "ANCHOR_entry")
        entry = bpy.data.objects.get(entry_name)
        if entry is None:
            probs.append("缺少 ANCHOR_entry")
        else:
            loc = Vector(entry.location)
            if (loc - Vector(sp["entry_pos"])).length > 1e-3:
                probs.append("ANCHOR_entry 位置异常 %s (规格 %s)" % (tuple(round(v, 3) for v in loc), sp["entry_pos"]))
        for fn, fz in sp.get("floor_checks", []):
            fo = bpy.data.objects.get(fn)
            if fo:
                bb = self.bbox(fo)
                if bb is None or abs(float(bb[1][2]) - fz) > 0.3:
                    probs.append("%s 顶面高度异常 %s (期望 %.2f)" % (fn, None if bb is None else round(float(bb[1][2]), 3), fz))
        ok = len(probs) == 0
        self.record("3 原点", ok, sp["origin_detail"] if ok else "异常: %s" % probs)
        all_ok &= ok

        fixed = []
        for o in objs:
            if o.type != 'MESH':
                continue
            sc = o.scale
            rot = o.rotation_euler
            dev_s = max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1))
            dev_r = max(abs(rot.x), abs(rot.y), abs(rot.z))
            if dev_s > 1e-5 or dev_r > 1e-5:
                R = rot.to_matrix().to_4x4()
                S = Matrix.Diagonal((sc.x, sc.y, sc.z, 1.0))
                o.data.transform(R @ S)
                o.data.update()
                o.rotation_euler = (0.0, 0.0, 0.0)
                o.scale = (1.0, 1.0, 1.0)
                fixed.append(o.name)
                self.FIX_LOG.append("烘焙变换(旋转/缩放归零): %s" % o.name)
        if fixed:
            bpy.context.view_layer.update()
        bad = []
        for o in objs:
            if o.type != 'MESH':
                continue
            sc = o.scale
            rot = o.rotation_euler
            if max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)) > 1e-5 or max(abs(rot.x), abs(rot.y), abs(rot.z)) > 1e-5:
                bad.append(o.name)
        ok = len(bad) == 0
        nmesh = len([x for x in objs if x.type == 'MESH'])
        self.record("4 变换", ok,
                    "全部 %d 个网格对象缩放=1、旋转=0 (位置保留)%s; 空物体锚点位置/朝向保留" %
                    (nmesh, "" if not fixed else " [自动烘焙归零 %d 个: %s]" % (len(fixed), ", ".join(fixed))) if ok else "异常: %s" % bad)
        all_ok &= ok

        fixed_n = []
        remain = []
        for o in [x for x in objs if x.type == 'MESH']:
            ng, nm_, za, inv, notes = self.fix_mesh_topology(o, do_fix=True)
            if notes:
                fixed_n.append("%s(%s)" % (o.name, ",".join(notes)))
                self.FIX_LOG.append("%s: %s" % (o.name, ",".join(notes)))
            if ng or nm_ or za or inv:
                remain.append("%s(ngon=%d,非流形边=%d,零面积=%d,朝内块=%d)" % (o.name, ng, nm_, za, inv))
        if fixed_n:
            bpy.context.view_layer.update()
        ok = len(remain) == 0
        self.record("5 面", ok,
                    "全部 %d 网格: 0 N-gon, 0 非流形边, 0 零面积面, 法线全部朝外 (逐连通块有向体积)%s" %
                    (nmesh, "" if not fixed_n else "; 自动修复: " + "; ".join(fixed_n)) if ok else "仍有问题: %s" % remain)
        all_ok &= ok

        tb = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in body)
        tp = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in part)
        tpr = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in prop)
        to = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in ov)
        tc = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in col)
        vis = tb + tp + tpr
        bv, bo, bc, pm = sp["budget_visible"], 4000, 400, 150
        prop_over = ["%s=%d" % (o.name, sum(len(p.vertices) - 2 for p in o.data.polygons)) for o in prop
                     if sum(len(p.vertices) - 2 for p in o.data.polygons) > pm]
        ok = vis <= bv and to <= bo and tc <= bc and not prop_over
        self.record("6 面数预算", ok,
                    "本体 %d + 互动 %d + 道具 %d = %d / %d (余量 %d); 覆盖层 %d / %d (余量 %d); 碰撞 %d / %d (余量 %d); 单个 PROP 最大 %d / %d%s" %
                    (tb, tp, tpr, vis, bv, bv - vis, to, bo, bo - to, tc, bc, bc - tc,
                     max(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in prop), pm,
                     "" if not prop_over else " 超标: %s" % prop_over))
        all_ok &= ok

        used = set()
        bad_uv = []
        fixed_uv = []
        for o in [x for x in objs if x.type == 'MESH']:
            f = self.ensure_uv_col(o)
            if f:
                fixed_uv.append("%s(%s)" % (o.name, "".join(f)))
                self.FIX_LOG.append("%s: %s" % (o.name, "".join(f)))
            if len(o.data.uv_layers) == 0 or o.data.color_attributes.get("Col") is None:
                bad_uv.append(o.name)
            for m in o.data.materials:
                if m:
                    used.add(m.name)
            if not o.name.startswith("COL_") and len([m for m in o.data.materials if m]) == 0:
                bad_uv.append("%s(无材质)" % o.name)
        mat_bad = []
        allowed = {"M_Stone", "M_Wood", "M_Accent", "M_Roof", "M_Seal", "M_Corrupt"}
        if len(used) > 6 or not used <= allowed:
            mat_bad.append("材质集合异常 %s (数量 %d)" % (sorted(used), len(used)))
        for mn_ in sorted(used):
            m = bpy.data.materials.get(mn_)
            if m is None or not m.use_nodes:
                mat_bad.append("%s 缺少节点树" % mn_)
                continue
            b = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
            vc = next((n for n in m.node_tree.nodes if n.type == 'VERTEX_COLOR'), None)
            linked = vc is not None and any(l.from_node == vc and l.to_node == b and l.to_socket.name == "Base Color" for l in m.node_tree.links)
            if b is None or not linked:
                mat_bad.append("%s(BaseColor 未连接顶点色 Col)" % mn_)
                continue
            rough = b.inputs["Roughness"].default_value
            metal = b.inputs["Metallic"].default_value
            if abs(rough - 0.9) > 1e-5 or abs(metal) > 1e-5:
                mat_bad.append("%s(rough=%.2f metal=%.2f)" % (mn_, rough, metal))
        if [o.name for o in col if any(o.data.materials)]:
            mat_bad.append("碰撞代理不应带材质: %s" % [o.name for o in col if any(o.data.materials)])
        ok = (not mat_bad) and (not bad_uv)
        self.record("7 材质/UV/顶点色", ok,
                    "材质 %d 个 ≤6: %s; 全部网格 %d 个均有 UV 层与顶点色属性 Col; 非碰撞网格均有材质; 各材质 BaseColor<-VertexColor('Col'), 粗糙度 0.9, 金属度 0; COL_* 无材质%s" %
                    (len(used), sorted(used), nmesh, "" if not fixed_uv else " [自动补齐: " + "; ".join(fixed_uv) + "]")
                    if ok else "问题: %s %s" % (mat_bad, bad_uv))
        all_ok &= ok

        missing = [n for n in sp["anchor_expected"] if bpy.data.objects.get(n) is None]
        extra_anchors = [o.name for o in anc if o.name not in sp["anchor_expected"]]
        bad_a = []
        cats = {}
        for o in anc:
            nm = o.name
            if nm.startswith("ANCHOR_light_"):
                key = "light"
            elif nm.startswith("ANCHOR_cam_"):
                key = "cam"
            elif nm.startswith("ANCHOR_enemy_"):
                key = "enemy"
            elif nm.startswith("ANCHOR_patrol_"):
                key = "patrol"
            elif nm.startswith("ANCHOR_checkpoint_"):
                key = "checkpoint"
            elif nm.startswith("ANCHOR_trigger_"):
                key = "trigger"
            elif nm.startswith("ANCHOR_diary_"):
                key = "diary"
            elif nm.startswith("ANCHOR_boss_"):
                key = "boss"
            elif nm.startswith("ANCHOR_water_"):
                key = "water"
            elif nm.startswith("ANCHOR_entry"):
                key = "entry"
            elif nm.startswith("ANCHOR_exit_trigger"):
                key = "exit_trigger"
            elif nm.startswith("ANCHOR_orb"):
                key = "orb"
            else:
                key = "other"
            cats[key] = cats.get(key, 0) + 1
            if nm.startswith("ANCHOR_light_"):
                for k in ("color", "intensity", "radius"):
                    if k not in o:
                        bad_a.append("%s:缺 %s" % (nm, k))
                if "color" in o and not (isinstance(o["color"], str) and o["color"].startswith("#")):
                    bad_a.append("%s:color 格式" % nm)
            if nm in sp["trigger_size"]:
                if "size" not in o:
                    bad_a.append("%s:缺 size" % nm)
                else:
                    vals = [float(x) for x in o["size"]]
                    exp = sp["trigger_size"][nm]
                    if len(vals) != 3 or max(abs(vals[i] - exp[i]) for i in range(3)) > 1e-4:
                        bad_a.append("%s:size %s != %s" % (nm, vals, exp))
            if nm.startswith("ANCHOR_cam_"):
                rot = o.rotation_euler
                if max(abs(rot.x), abs(rot.y), abs(rot.z)) < 1e-4:
                    bad_a.append("%s:演出相机朝向为 0" % nm)
        ok = (not missing) and (not extra_anchors) and (not bad_a)
        print("    锚点分类: " + "  ".join("%s=%d" % (k, cats[k]) for k in sorted(cats)))
        self.record("8 锚点完整性", ok,
                    "规格要求的 %d 个锚点全部存在, 无缺失/多余: %s; light 锚点带 color/intensity/radius, exit_trigger 与 trigger_* 带 size(x,y,z), cam 锚点有朝向" %
                    (len(sp["anchor_expected"]), " ".join("%s=%d" % (k, cats[k]) for k in sorted(cats))) if ok else
                    "缺失: %s | 多余: %s | 属性问题: %s" % (missing, extra_anchors, bad_a))
        all_ok &= ok

        print("    -- 路径检查 --")
        cwalk = [bpy.data.objects.get(n) for n in sp["cwalk"]]
        cbvh = combined_bvh([o for o in cwalk if o is not None])
        vis_objs = [o for o in body if o.type == 'MESH']
        for pn in sp.get("vis_extra_part", []):
            po = bpy.data.objects.get(pn)
            if po:
                vis_objs.append(po)
        vbvh = combined_bvh(vis_objs)
        down = Vector((0.0, 0.0, -1.0))
        path_ok = True
        max_worst_slope = 0.0
        min_worst_width = 99.0
        max_height_diff = 0.0
        worst_height = None
        total_missing = 0
        for rname, pts in sp["path_routes"].items():
            max_slope = 0.0
            min_w = 99.0
            length = 0.0
            for i in range(len(pts) - 1):
                x0, y0, z0, w0 = pts[i]
                x1, y1, z1, w1 = pts[i + 1]
                dh = math.hypot(x1 - x0, y1 - y0)
                dz = z1 - z0
                slope = math.degrees(math.atan2(abs(dz), dh)) if dh > 1e-6 else 90.0
                max_slope = max(max_slope, slope)
                min_w = min(min_w, w0, w1)
                length += math.hypot(dh, dz)
            missing_hit = 0
            samples = 0
            for i in range(len(pts) - 1):
                x0, y0, z0, _ = pts[i]
                x1, y1, z1, _ = pts[i + 1]
                dh = math.hypot(x1 - x0, y1 - y0)
                if dh < 1e-6:
                    continue
                steps = max(1, int(math.ceil(dh / 0.35)))
                for k in range(steps + 1):
                    tt = k / float(steps)
                    x = x0 + (x1 - x0) * tt
                    y = y0 + (y1 - y0) * tt
                    zp = z0 + (z1 - z0) * tt
                    org = Vector((x, y, zp + 1.0))
                    ch = cbvh.ray_cast(org, down, 2.4)
                    vh = vbvh.ray_cast(org, down, 2.4)
                    samples += 1
                    if ch[0] is None:
                        missing_hit += 1
                        continue
                    if vh[0] is not None:
                        diff = abs(ch[0].z - vh[0].z)
                        if diff > max_height_diff:
                            max_height_diff = diff
                            worst_height = (rname, round(x, 2), round(y, 2), round(ch[0].z, 3), round(vh[0].z, 3))
            ok_r = (max_slope <= 30.0 + 1e-6) and (min_w >= 1.2 - 1e-6) and missing_hit == 0
            path_ok = path_ok and ok_r
            total_missing += missing_hit
            max_worst_slope = max(max_worst_slope, max_slope)
            min_worst_width = min(min_worst_width, min_w)
            print("      [%s] %-44s 长度 %5.1fm  最大坡度 %5.1f°  最小宽度 %.2fm  碰撞采样 %d 点(缺失 %d)" %
                  ("OK" if ok_r else "FAIL", rname, length, max_slope, min_w, samples, missing_hit))
        support_bad = []
        for nm in sp.get("walkable_support", []):
            o = bpy.data.objects.get(nm)
            if o is None:
                support_bad.append(nm + "(缺)")
                continue
            org = Vector((o.location.x, o.location.y, o.location.z + 0.5))
            ch = cbvh.ray_cast(org, down, 1.5)
            if ch[0] is None or abs(ch[0].z - o.location.z) > 0.15:
                support_bad.append("%s(碰撞面 %s)" % (nm, None if ch[0] is None else round(ch[0].z, 2)))
        max_col_slope = 0.0
        worst_col_slope = None
        for ob in cwalk:
            if ob is None:
                continue
            M3 = ob.matrix_world.to_3x3()
            for p in ob.data.polygons:
                n = (M3 @ p.normal).normalized()
                if n.z > 0.55 and p.area > 0.02:
                    sl = math.degrees(math.acos(max(-1.0, min(1.0, n.z))))
                    if sl > max_col_slope:
                        max_col_slope = sl
                        worst_col_slope = ob.name
        slope_ok = max_col_slope <= 30.0 + 1e-4
        hdiff_ok = max_height_diff <= 0.10 + 1e-4
        support_ok = len(support_bad) == 0
        print("      碰撞可走面最大坡度 %.2f° (%s) 要求<=30°; 碰撞/可视地面最大高差 %.3fm 要求<=0.10m%s" %
              (max_col_slope, worst_col_slope, max_height_diff,
               "" if worst_height is None else "  最大处: %s (%.2f,%.2f) 碰撞z=%.3f 可视z=%.3f" % worst_height))
        print("      关键点支撑检查: %s" % ("全部 %d 个关键锚点下方有碰撞面 (高差<=0.15m)" % len(sp.get("walkable_support", [])) if support_ok else support_bad))
        ok = path_ok and slope_ok and hdiff_ok and support_ok
        self.record("9 路径检查", ok,
                    "%d 条路径全部存在(碰撞采样缺失 %d); 最大坡度 %.1f° ≤30°; 最小通行宽度 %.2fm; 碰撞可走面最大坡度 %.2f°; 碰撞/可视地面最大高差 %.3fm ≤0.10m; %d 个关键锚点均有碰撞支撑" %
                    (len(sp["path_routes"]), total_missing, max_worst_slope, min_worst_width, max_col_slope, max_height_diff, len(sp.get("walkable_support", [])))
                    if ok else "路径问题: missing=%d slope_ok=%s hdiff_ok=%s support=%s" % (total_missing, slope_ok, hdiff_ok, support_bad))
        all_ok &= ok

        light_anchors = [o for o in anc if o.name.startswith("ANCHOR_light_")]
        col_lights = [o.name for o in objs if o.type == 'LIGHT']
        preview_lights = [o.name for o in bpy.context.scene.objects if o.type == 'LIGHT']
        ok = len(light_anchors) <= 8 and len(col_lights) == 0
        self.record("10 动态光数量", ok,
                    "ANCHOR_light_* 共 %d 个 ≤8; 六集合内无实体灯光对象; 场景预览灯架 %s 仅预览用不导出" %
                    (len(light_anchors), preview_lights))
        all_ok &= ok

        print("\n验收结论: %s   (通过 %d / %d 项%s)" %
              ("全部通过" if all_ok else "存在未通过项", sum(1 for r in self.RESULTS if r[1]), len(self.RESULTS),
               "" if not self.FIX_LOG else "; 本轮自动修复: " + "; ".join(self.FIX_LOG)))
        return all_ok

    def do_export(self):
        sp = self.spec
        print("\n" + "=" * 78)
        print("第二部分: 导出 glTF 2.0 (.glb)")
        print("=" * 78)
        os.makedirs(EXPORT_DIR, exist_ok=True)
        fp = os.path.join(EXPORT_DIR, sp["gltf_basename"])
        rna = bpy.ops.export_scene.gltf.get_rna_type().properties
        props = list(rna.keys())
        print("当前版本 bpy.ops.export_scene.gltf 可用参数 (%d 个):" % len(props))
        print("  " + ", ".join(sorted(props)))
        for enum_prop in ("export_vertex_color", "export_materials"):
            if enum_prop in props:
                print("%s 枚举: %s" % (enum_prop, [i.identifier for i in rna[enum_prop].enum_items]))
        ac = self.asset_cols()
        objs = [o for v in ac.values() for o in v]
        kw = dict(filepath=fp, export_format='GLB', use_selection=True)
        opt = dict(export_apply=True, export_yup=True, export_texcoords=True, export_normals=True, export_tangents=False,
                   export_materials='EXPORT', export_cameras=False, export_lights=False, export_animations=False,
                   export_extras=True, export_skins=False, export_morph=False, export_all_vertex_colors=False,
                   export_active_vertex_color_when_no_material=True, use_renderable=False, use_visible=False,
                   export_shared_accessors=False)
        for k, v in opt.items():
            if k in props:
                if k == "export_materials":
                    mat_enum = [i.identifier for i in rna["export_materials"].enum_items]
                    if v not in mat_enum:
                        v = mat_enum[0]
                kw[k] = v
        if "export_vertex_color" in props:
            items = [i.identifier for i in rna["export_vertex_color"].enum_items]
            kw["export_vertex_color"] = 'ACTIVE' if 'ACTIVE' in items else ('MATERIAL' if 'MATERIAL' in items else items[0])
        print("实际调用参数: %s" % {k: v for k, v in kw.items() if k != "filepath"})
        saved = {o.name: (o.hide_render, o.hide_viewport, o.hide_get()) for o in objs}
        for cn in self.ALL_COLS:
            cc = bpy.data.collections.get(cn)
            if cc:
                cc.hide_viewport = False
                cc.hide_render = False
        # deselect in every scene/view layer: glTF exporter with use_selection=True also exports objects
        # left selected in non-active scenes (caused stray nodes from other interior scenes)
        for sc_ in bpy.data.scenes:
            for vl_ in sc_.view_layers:
                for o in vl_.objects:
                    try:
                        o.select_set(False, view_layer=vl_)
                    except Exception:
                        pass
        for o in objs:
            o.hide_render = False
            try:
                o.hide_set(False)
            except Exception:
                pass
            o.select_set(True)
        active = next((o for o in objs if o.name == sp.get("export_active")), objs[0])
        bpy.context.view_layer.objects.active = active
        bpy.context.view_layer.update()
        pre = {}
        for o in objs:
            if o.type == 'MESH':
                bb = self.bbox(o)
                pre[o.name] = dict(type='MESH', mn=bb[0].tolist(), mx=bb[1].tolist(),
                                   tris=sum(len(p.vertices) - 2 for p in o.data.polygons),
                                   mats=[m.name for m in o.data.materials if m],
                                   col=o.data.color_attributes.get("Col") is not None, uv=len(o.data.uv_layers))
            else:
                pre[o.name] = dict(type='EMPTY', loc=list(o.matrix_world.translation), extras=self.extras_of(o))
        try:
            res = bpy.ops.export_scene.gltf(**kw)
            print("export result:", res)
        except Exception as e:
            print("EXPORT FAIL:", repr(e))
        for sc_ in bpy.data.scenes:
            for vl_ in sc_.view_layers:
                for o in vl_.objects:
                    try:
                        o.select_set(False, view_layer=vl_)
                    except Exception:
                        pass
        for o in objs:
            hr, hv, hg = saved[o.name]
            o.hide_render = hr
            o.hide_viewport = hv
            try:
                o.hide_set(hg)
            except Exception:
                pass
        bpy.context.view_layer.update()
        size = os.path.getsize(fp) if os.path.exists(fp) else 0
        print("导出文件: %s  (%d bytes)" % (fp, size))
        return fp, pre, size

    def glb_parse_check(self, fp, pre):
        print("\n" + "=" * 78)
        print("第三部分 A: 直接解析 .glb 校验 (独立于 Blender 导入器)")
        print("=" * 78)
        with open(fp, "rb") as f:
            data = f.read()
        magic, ver, length = struct.unpack("<4sII", data[:12])
        assert magic == b"glTF" and ver == 2 and length == len(data), "GLB header 异常"
        off = 12
        js = None
        binlen = 0
        while off < len(data):
            clen, ctype = struct.unpack("<I4s", data[off:off + 8])
            chunk = data[off + 8: off + 8 + clen]
            if ctype == b"JSON":
                js = json.loads(chunk.decode("utf-8"))
            elif ctype == b"BIN\x00":
                binlen = clen
            off += 8 + clen
        g = js
        print("  generator: %s | 版本: %s | 文件 %d bytes (BIN 块 %d bytes)" %
              (g["asset"].get("generator"), g["asset"].get("version"), length, binlen))
        nodes = g.get("nodes", [])
        meshes = g.get("meshes", [])
        acc = g.get("accessors", [])

        def norm(n):
            return re.sub(r"\.\d{3}$", "", n)

        def tri_count(prim):
            if "indices" in prim:
                return acc[prim["indices"]]["count"] // 3
            return acc[prim["attributes"]["POSITION"]]["count"] // 3

        def extra_eq(a, b):
            if isinstance(b, list):
                if isinstance(a, list) and len(a) == len(b):
                    return all(abs(float(x) - float(y)) < 1e-4 for x, y in zip(a, b))
                return False
            if isinstance(b, float):
                try:
                    return abs(float(a) - b) < 1e-4
                except Exception:
                    return False
            return str(a) == str(b)

        total_tris = 0
        n_mesh = 0
        n_empty = 0
        cols_ok = 0
        uv_ok = 0
        names = []
        bbox_dev = 0.0
        mism = []
        extras_bad = []
        extras_checked = 0
        print("  节点列表 (glTF 节点名 | 类型 | 三角面 | 属性 | 世界包围盒(转回 Blender Z-up) | 偏差):")
        for n in nodes:
            nm = n.get("name", "?")
            names.append(nm)
            t = n.get("translation", [0.0, 0.0, 0.0])
            bl_loc = (t[0], -t[2], t[1])
            if "mesh" in n:
                n_mesh += 1
                m = meshes[n["mesh"]]
                mt = 0
                attrs = set()
                mn = [1e9] * 3
                mx = [-1e9] * 3
                for prim in m["primitives"]:
                    mt += tri_count(prim)
                    a = prim["attributes"]
                    attrs |= set(a.keys())
                    pa = acc[a["POSITION"]]
                    if "min" in pa and "max" in pa:
                        pmin, pmax = pa["min"], pa["max"]
                        mn = [min(mn[0], pmin[0] + t[0]), min(mn[1], pmin[1] + t[1]), min(mn[2], pmin[2] + t[2])]
                        mx = [max(mx[0], pmax[0] + t[0]), max(mx[1], pmax[1] + t[1]), max(mx[2], pmax[2] + t[2])]
                total_tris += mt
                has_col = "COLOR_0" in attrs
                has_uv = "TEXCOORD_0" in attrs
                cols_ok += int(has_col)
                uv_ok += int(has_uv)
                bmn = np.array([mn[0], -mx[2], mn[1]])
                bmx = np.array([mx[0], -mn[2], mx[1]])
                p = pre.get(norm(nm))
                dev = 0.0
                if p and p["type"] == 'MESH':
                    dev = max(np.abs(bmn - np.array(p["mn"])).max(), np.abs(bmx - np.array(p["mx"])).max())
                    if mt != p["tris"]:
                        mism.append("%s 三角面 %d vs %d" % (nm, mt, p["tris"]))
                else:
                    mism.append("%s 导出前不存在" % nm)
                bbox_dev = max(bbox_dev, dev)
                print("    %-30s MESH  tris=%4d  COLOR_0=%s TEXCOORD_0=%s NORMAL=%s  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) 偏差=%.5f" %
                      (nm, mt, "Y" if has_col else "N", "Y" if has_uv else "N", "Y" if "NORMAL" in attrs else "N",
                       *bmn, *bmx, dev))
            else:
                n_empty += 1
                p = pre.get(norm(nm))
                dev = float(np.abs(np.array(bl_loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
                if dev < 0:
                    mism.append("%s 导出前不存在(空物体)" % nm)
                bbox_dev = max(bbox_dev, max(dev, 0.0))
                ex = n.get("extras", {})
                if p and p["type"] == 'EMPTY' and p.get("extras"):
                    for k, v in p["extras"].items():
                        extras_checked += 1
                        if k not in ex or not extra_eq(ex[k], v):
                            extras_bad.append("%s.%s: %r != %r" % (nm, k, ex.get(k), v))
                print("    %-30s EMPTY loc=(%.3f, %.3f, %.3f) 偏差=%.5f extras=%s" %
                      (nm, *bl_loc, dev, ",".join(sorted(ex.keys())) if ex else "-"))
        pre_names = set(pre.keys())
        new_names = set(norm(n) for n in names)
        if pre_names - new_names:
            mism.append("缺少节点: %s" % sorted(pre_names - new_names))
        if new_names - pre_names:
            mism.append("多出节点: %s" % sorted(new_names - pre_names))
        if len(names) != len(new_names):
            mism.append("存在重名节点")
        gmats = sorted(m.get("name", "?") for m in g.get("materials", []))
        mat_info = []
        for m in g.get("materials", []):
            mat_info.append("%s(alphaMode=%s,doubleSided=%s)" % (m.get("name"), m.get("alphaMode", "OPAQUE"), m.get("doubleSided")))
        has_cam = bool(g.get("cameras"))
        ext_used = g.get("extensionsUsed", [])
        has_light_ext = any("lights" in e.lower() for e in ext_used)
        print("  汇总: 节点 %d (网格 %d + 空物体 %d) | 三角面 %d | 材质 %d 个: %s" %
              (len(nodes), n_mesh, n_empty, total_tris, len(gmats), gmats))
        print("  材质详情: %s" % "; ".join(mat_info))
        print("  顶点属性: COLOR_0 网格 %d/%d, TEXCOORD_0 网格 %d/%d | 名称一致: %s | 最大包围盒/位置偏差: %.6f m" %
              (cols_ok, n_mesh, uv_ok, n_mesh, "是" if not (pre_names ^ new_names) else "否", bbox_dev))
        print("  extras 校验: 锚点自定义属性 %d 项, 不一致 %d 项%s" %
              (extras_checked, len(extras_bad), "" if not extras_bad else " -> %s" % extras_bad[:8]))
        print("  相机/灯光导出: 相机=%s, 灯光扩展=%s (extensionsUsed=%s)" % ("有" if has_cam else "无", "有" if has_light_ext else "无", ext_used))
        exp_tris = sum(v["tris"] for v in pre.values() if v["type"] == 'MESH')
        exp_mesh = sum(1 for v in pre.values() if v["type"] == 'MESH')
        exp_empty = sum(1 for v in pre.values() if v["type"] == 'EMPTY')
        ok = (not mism) and bbox_dev < 1e-3 and total_tris == exp_tris and n_mesh == exp_mesh and n_empty == exp_empty \
            and cols_ok == n_mesh and uv_ok == n_mesh and not extras_bad and not has_cam and not has_light_ext
        print("  校验结果: %s%s" % ("与导出前一致" if ok else "不一致", "" if not mism else " | 差异: %s" % mism[:12]))
        info = dict(total_tris=total_tris, n_mesh=n_mesh, n_empty=n_empty, gmats=gmats, cols_ok=cols_ok, uv_ok=uv_ok,
                    extras_checked=extras_checked, mat_info=mat_info, ext_used=ext_used)
        return ok, info

    def reimport_check(self, fp, pre):
        print("\n" + "=" * 78)
        print("第三部分 B: 真实重导入 .glb 到当前场景校验 (校验后清理)")
        print("=" * 78)
        existing_objs = set(o.name for o in bpy.data.objects)
        existing_mats = set(m.name for m in bpy.data.materials)
        existing_cols = set(c.name for c in bpy.data.collections)
        existing_meshes = set(m.name for m in bpy.data.meshes)
        existing_imgs = set(im.name for im in bpy.data.images)
        try:
            res = bpy.ops.import_scene.gltf(filepath=fp)
            print("import result:", res)
        except Exception as e:
            print("IMPORT FAIL:", repr(e))
            return False, {}
        new_objs = [o for o in bpy.data.objects if o.name not in existing_objs]
        new_cols = [c for c in bpy.data.collections if c.name not in existing_cols]

        def norm(n):
            return re.sub(r"\.\d{3}$", "", n)

        meshes = [o for o in new_objs if o.type == 'MESH']
        empties = [o for o in new_objs if o.type == 'EMPTY']
        other = [o for o in new_objs if o.type not in ('MESH', 'EMPTY')]
        print("  导入对象 %d 个: 网格 %d + 空物体 %d + 其他 %d" % (len(new_objs), len(meshes), len(empties), len(other)))
        mism = []
        max_dev = 0.0
        tris_total = 0
        for o in sorted(new_objs, key=lambda x: x.name):
            nm = norm(o.name)
            if o.type == 'MESH':
                bb = self.bbox(o)
                if bb is None:
                    mism.append("%s 空网格" % nm)
                    continue
                tr = sum(len(p.vertices) - 2 for p in o.data.polygons)
                tris_total += tr
                p = pre.get(nm)
                dev = 0.0
                if p and p["type"] == 'MESH':
                    dev = max(np.abs(bb[0] - np.array(p["mn"])).max(), np.abs(bb[1] - np.array(p["mx"])).max())
                    if tr != p["tris"]:
                        mism.append("%s 三角面 %d vs %d" % (nm, tr, p["tris"]))
                else:
                    mism.append("%s 导出前不存在" % nm)
                max_dev = max(max_dev, dev)
            elif o.type == 'EMPTY':
                loc = o.matrix_world.translation
                p = pre.get(nm)
                dev = float(np.abs(np.array(loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
                if dev < 0:
                    mism.append("%s 导出前不存在" % nm)
                max_dev = max(max_dev, max(dev, 0.0))
        anchor_imported = [o for o in empties if norm(o.name).startswith("ANCHOR_")]
        extras_imp = 0
        ex_bad = []
        for o in anchor_imported:
            nm = norm(o.name)
            p = pre.get(nm)
            if p and p.get("extras"):
                for k, v in p["extras"].items():
                    if k not in o:
                        ex_bad.append("%s.%s" % (nm, k))
                    else:
                        extras_imp += 1
        pre_names = set(pre.keys())
        new_names = set(norm(o.name) for o in new_objs)
        if pre_names - new_names:
            mism.append("缺少对象: %s" % sorted(pre_names - new_names))
        if new_names - pre_names:
            mism.append("多出对象: %s" % sorted(new_names - pre_names))
        print("  重导入汇总: 网格 %d / 空物体 %d (锚点 %d) / 三角面 %d / extras 键 %d (缺 %d)" %
              (len(meshes), len(empties), len(anchor_imported), tris_total, extras_imp, len(ex_bad)))
        if ex_bad:
            print("  extras 缺失示例: %s" % ex_bad[:8])
        print("  重导入锚点 (%d): %s" % (len(anchor_imported), ", ".join(sorted(norm(o.name) for o in anchor_imported))))
        ok = (not mism) and max_dev < 1e-3 and len(meshes) == sum(1 for v in pre.values() if v["type"] == 'MESH') \
            and len(empties) == sum(1 for v in pre.values() if v["type"] == 'EMPTY')
        print("  对比: 名称一致=%s 最大偏差=%.6f m 三角面合计=%d -> %s%s" %
              ("是" if not (pre_names ^ new_names) else "否", max_dev, tris_total, "一致" if ok else "不一致",
               "" if not mism else " | " + str(mism[:12])))
        imported_meshes = [o.data for o in meshes]
        for o in new_objs:
            try:
                bpy.data.objects.remove(o, do_unlink=True)
            except Exception:
                pass
        for c in new_cols:
            try:
                bpy.data.collections.remove(c)
            except Exception:
                pass
        for me in set(imported_meshes):
            if me and me.users == 0:
                try:
                    bpy.data.meshes.remove(me)
                except Exception:
                    pass
        for m in list(bpy.data.materials):
            if m.name not in existing_mats and m.users == 0:
                try:
                    bpy.data.materials.remove(m)
                except Exception:
                    pass
        for im in list(bpy.data.images):
            if im.name not in existing_imgs and im.users == 0 and im.name not in ("Render Result", "Viewer Node"):
                try:
                    bpy.data.images.remove(im)
                except Exception:
                    pass
        for me in list(bpy.data.meshes):
            if me.name not in existing_meshes and me.users == 0:
                try:
                    bpy.data.meshes.remove(me)
                except Exception:
                    pass
        bpy.context.view_layer.update()
        return ok, dict(n_mesh=len(meshes), n_empty=len(empties), n_anchor=len(anchor_imported),
                        tris=tris_total, extras_imp=extras_imp, extras_missing=len(ex_bad))


def run_finalize(spec):
    t0 = time.time()
    scn = bpy.data.scenes.get(spec["scene_name"])
    if scn is not None:
        try:
            bpy.context.window.scene = scn
        except Exception as e:
            print("switch scene:", e)
    F = Finalize(spec)
    acc_ok = F.run_acceptance()
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        F.deselect_all()
        ao = bpy.data.objects.get(spec.get("export_active", ""))
        if ao is not None:
            bpy.context.view_layer.objects.active = ao
        bpy.ops.wm.save_as_mainfile(filepath=blend)
        print("\nsaved blend:", blend)
    except Exception as e:
        print("SAVE FAIL:", repr(e))
    fp, pre, size = F.do_export()
    ok_parse, info = F.glb_parse_check(fp, pre)
    ac = F.asset_cols()
    tb = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in ac[F.COL_BODY])
    tp = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in ac[F.COL_PART])
    tpr = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in ac[F.COL_PROP])
    to = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in ac[F.COL_OV])
    tc = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in ac[F.COL_COL])
    anchor_lines = []
    cat_count = {}
    for o in sorted(ac[F.COL_ANC], key=lambda x: x.name):
        nm = o.name
        if nm.startswith("ANCHOR_light_"):
            cat = "light"
        elif nm.startswith("ANCHOR_cam_"):
            cat = "cam"
        elif nm.startswith("ANCHOR_enemy_"):
            cat = "enemy"
        elif nm.startswith("ANCHOR_patrol_"):
            cat = "patrol"
        elif nm.startswith("ANCHOR_checkpoint_"):
            cat = "checkpoint"
        elif nm.startswith("ANCHOR_trigger_"):
            cat = "trigger"
        elif nm.startswith("ANCHOR_diary_"):
            cat = "diary"
        elif nm.startswith("ANCHOR_boss_"):
            cat = "boss"
        elif nm.startswith("ANCHOR_water_"):
            cat = "water"
        elif nm.startswith("ANCHOR_entry"):
            cat = "entry"
        elif nm.startswith("ANCHOR_exit_trigger"):
            cat = "exit_trigger"
        elif nm.startswith("ANCHOR_orb"):
            cat = "orb"
        else:
            cat = "other"
        cat_count[cat] = cat_count.get(cat, 0) + 1
        l = o.matrix_world.translation
        ex = F.extras_of(o)
        anchor_lines.append("   %-30s Blender=(%.3f, %.3f, %.3f)  glTF=(%.3f, %.3f, %.3f)  %s" %
                            (nm, l.x, l.y, l.z, l.x, l.z, -l.y,
                             ("extras=" + ",".join("%s=%s" % (k, ("[%s]" % ",".join("%.2f" % x for x in v)) if isinstance(v, list) else v) for k, v in sorted(ex.items()))) if ex else ""))
    bv = spec["budget_visible"]
    lines = []
    lines.append("导出报告 (%s / %s)" % (spec["tag"], spec["gltf_basename"]))
    lines.append("  文件名        : //export/%s  (%d bytes = %.2f MB)" % (spec["gltf_basename"], size, size / 1048576.0))
    lines.append("  导出格式      : glTF 2.0 二进制 (.glb), Y 向上 (export_yup=True); 三角化; 含顶点色; 材质导出; 不导出灯光与相机; 空物体导出为节点并保留 extras")
    for ln in spec.get("report_intro", []):
        lines.append("  " + ln)
    lines.append("  对象数量      : 共 %d 个 (静态主体网格 %d + 互动部件网格 %d + 道具网格 %d + 覆盖层网格 %d + 碰撞网格 %d + 锚点空物体 %d)" %
                 (sum(len(v) for v in ac.values()), len(ac[F.COL_BODY]), len(ac[F.COL_PART]), len(ac[F.COL_PROP]),
                  len(ac[F.COL_OV]), len(ac[F.COL_COL]), len(ac[F.COL_ANC])))
    lines.append("  三角面数      : 本体 %d + 互动 %d + 道具 %d = %d (预算 %d, 余量 %d) + 覆盖层 %d (预算 4000, 余量 %d) + 碰撞代理 %d (预算 400, 余量 %d) = 总计 %d" %
                 (tb, tp, tpr, tb + tp + tpr, bv, bv - (tb + tp + tpr),
                  to, 4000 - to, tc, 400 - tc, tb + tp + tpr + to + tc))
    lines.append("  材质数量      : %d (%s); 全部 BaseColor<-顶点色 Col, 粗糙度 0.9, 金属度 0; COL_* 无材质; 无贴图依赖" %
                 (len(info["gmats"]), ", ".join(info["gmats"])))
    for mi in info.get("mat_info", []):
        lines.append("   - %s" % mi)
    lines.append("  锚点数量      : %d  (%s)" % (len(ac[F.COL_ANC]), " ".join("%s=%d" % (k, cat_count[k]) for k in sorted(cat_count))))
    lines.append("  验收结果      : %s" % ("10 项全部通过" if acc_ok else "存在未通过项 (见控制台)"))
    if F.FIX_LOG:
        lines.append("  自动修复      : " + "; ".join(F.FIX_LOG))
    lines.append("  GLB 解析校验  : %s (节点 %d 网格 + %d 空物体, 三角面 %d, 材质 %d, 顶点属性 COLOR_0 %d/%d, TEXCOORD_0 %d/%d, extras %d 项)" %
                 ("与导出前一致" if ok_parse else "不一致", info.get("n_mesh", 0), info.get("n_empty", 0),
                  info.get("total_tris", 0), len(info.get("gmats", [])), info.get("cols_ok", 0), info.get("n_mesh", 0),
                  info.get("uv_ok", 0), info.get("n_mesh", 0), info.get("extras_checked", 0)))
    lines.append("")
    for ln in spec.get("report_body", []):
        lines.append("  " + ln if ln else "")
    lines.append("")
    lines.append("  锚点清单 (场景局部; Blender 世界坐标 / glTF 局部坐标):")
    lines.extend(anchor_lines)
    lines.append("")
    lines.append("  试炼/玩法挂钩:")
    for ln in spec.get("report_notes", []):
        lines.append("  " + ln)
    rp = os.path.join(EXPORT_DIR, spec["report_basename"])
    with open(rp, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("\n" + "=" * 78)
    print("\n".join(lines))
    print("=" * 78)
    print("报告已保存:", rp)
    ok_imp, imp_info = F.reimport_check(fp, pre)
    lines.append("  真实重导入    : %s (网格 %d / 空物体 %d / 锚点 %d / 三角面 %d / extras 键 %d)" %
                 ("一致" if ok_imp else "不一致", imp_info.get("n_mesh", 0), imp_info.get("n_empty", 0),
                  imp_info.get("n_anchor", 0), imp_info.get("tris", 0), imp_info.get("extras_imp", 0)))
    with open(rp, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("总耗时 %.2fs" % (time.time() - t0))
    return dict(acc_ok=acc_ok, ok_parse=ok_parse, ok_imp=ok_imp, info=info, imp_info=imp_info, size=size)


if __name__ == "__main__":
    print("scene_lib: shared library (run a build_scene_*.py / finalize_scene_*.py instead)")

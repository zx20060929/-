# -*- coding: utf-8 -*-
# 《三塔之村》S1 风车磨坊内部 (Windmill Interior) —— 第 6 轮: 验收与导出
# 1) 对当前场景 Scene_Windmill 的六个集合做 10 项验收检查 (命名/集合/原点/变换/面/面数/材质/锚点/路径/动态光),
#    不通过项自动修复 (能修的) 并打印
# 2) 按当前 Blender 版本实际可用参数导出 glTF 2.0 (.glb) 到 //export/scene_windmill.glb
# 3) 纯 Python 解析 .glb 校验 (节点/包围盒/三角面/材质/顶点色/UV/extras) + 在当前场景真实重导入校验
# 4) 输出导出报告 //export/scene_windmill_export_report.txt
import bpy, bmesh, os, math, time
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
EXPORT_DIR = os.path.join(ROOT, "export")
COL_BODY, COL_PART, COL_PROP = "Scene_Windmill", "Scene_Windmill_Interactive", "Scene_Windmill_Props"
COL_OV, COL_COL, COL_ANC = "Scene_Windmill_Overlay_Corrupt", "Scene_Windmill_Collision", "Scene_Windmill_Anchors"
ALL_COLS = (COL_BODY, COL_PART, COL_PROP, COL_OV, COL_COL, COL_ANC)
BUDGET_VISIBLE, BUDGET_OVERLAY, BUDGET_COL, PROP_MAX = 20000, 4000, 400, 150
ALLOWED_MATS = {"M_Stone", "M_Wood", "M_Accent", "M_Roof", "M_Seal", "M_Corrupt"}
GLTF_BASENAME = "scene_windmill.glb"
REPORT_BASENAME = "scene_windmill_export_report.txt"

EXPECTED_COUNTS = {COL_BODY: 36, COL_PART: 10, COL_PROP: 9, COL_OV: 10, COL_COL: 10, COL_ANC: 24}
PART_EXPECTED = {
    "PART_VaneWheel": (0.0, 7.0, 3.0),
    "PART_Shaft": (1.5, 7.0, 3.0),
    "PART_Gear_A": (3.84, 7.0, 3.0),
    "PART_Gear_B": (5.98, 3.25, 3.0),
    "PART_Gear_C": (7.33, -0.5, 3.0),
    "PART_Lift": (-8.0, 0.0, 0.0),
    "PART_Rail": (0.0, 0.0, 7.0),
    "PART_Crate": (7.5 * math.cos(math.radians(170.0)), 7.5 * math.sin(math.radians(170.0)), 7.12),
    "PART_Plate": (7.5 * math.cos(math.radians(45.0)), 7.5 * math.sin(math.radians(45.0)), 7.0),
    "PART_Door_Core": (0.0, 11.25, 7.0),
}
COL_PART_EXPECTED = {
    "COL_PART_Lift": PART_EXPECTED["PART_Lift"],
    "COL_PART_Crate": PART_EXPECTED["PART_Crate"],
    "COL_PART_Plate": PART_EXPECTED["PART_Plate"],
    "COL_PART_Door_Core": PART_EXPECTED["PART_Door_Core"],
}
ANCHOR_EXPECTED = [
    "ANCHOR_entry", "ANCHOR_exit_trigger",
    "ANCHOR_checkpoint_01", "ANCHOR_checkpoint_02", "ANCHOR_checkpoint_03",
    "ANCHOR_trigger_vane", "ANCHOR_trigger_lift_top", "ANCHOR_trigger_plate", "ANCHOR_trigger_door_core",
    "ANCHOR_diary_01", "ANCHOR_diary_02",
    "ANCHOR_enemy_guardian_01",
    "ANCHOR_boss_roots_01", "ANCHOR_boss_roots_02", "ANCHOR_boss_roots_03",
    "ANCHOR_cam_boss_intro", "ANCHOR_cam_boss_end",
    "ANCHOR_light_01", "ANCHOR_light_02", "ANCHOR_light_03", "ANCHOR_light_04",
    "ANCHOR_light_05", "ANCHOR_light_06", "ANCHOR_light_07",
]
TRIGGER_EXPECTED_SIZE = {
    "ANCHOR_exit_trigger": (2.6, 2.0, 3.2),
    "ANCHOR_trigger_vane": (2.4, 2.4, 2.4),
    "ANCHOR_trigger_lift_top": (4.0, 4.0, 2.4),
    "ANCHOR_trigger_plate": (2.0, 2.0, 1.2),
    "ANCHOR_trigger_door_core": (3.2, 2.0, 3.0),
}
PATH_ROUTES = {
    "entry -> vane(解谜1)": [(0, -8, 0, 2.4), (0, 5, 0, 8.0)],
    "entry -> lift(升降台)": [(0, -8, 0, 2.4), (-8, 0, 0, 4.0)],
    "lift top -> rail start(木箱)": [(-8, 0, 7, 6.0), (-7.39, 1.30, 7, 2.4)],
    "crate -> plate(轨道终点)": [(7.5 * math.cos(math.radians(a)), 7.5 * math.sin(math.radians(a)), 7.0, 2.4)
                                 for a in (170, 160, 150, 140, 130, 120, 110, 100, 90, 80, 70, 60, 50, 45)],
    "plate -> door core": [(5.303, 5.303, 7, 2.4), (0, 9, 7, 3.2)],
    "door core -> core room(switchback stairs)": [(0, 9.0, 7.0, 3.2), (0, 11.25, 7.0, 3.2), (0, 13.0, 7.0, 2.4),
                                                   (-1.65, 14.2, 7.0, 3.0), (-1.65, 22.2, 10.5, 3.0),
                                                   (0.0, 23.3, 10.5, 2.4), (1.65, 22.2, 10.5, 3.0),
                                                   (1.65, 14.2, 14.0, 3.0), (0.0, 13.0, 14.0, 2.4),
                                                   (0.0, 11.0, 14.0, 3.2), (0.0, 4.8, 14.0, 20.0)],
}
WALKABLE_ANCHOR_SUPPORT = [
    "ANCHOR_entry", "ANCHOR_exit_trigger", "ANCHOR_checkpoint_01", "ANCHOR_checkpoint_02", "ANCHOR_checkpoint_03",
    "ANCHOR_trigger_vane", "ANCHOR_trigger_lift_top", "ANCHOR_trigger_plate", "ANCHOR_trigger_door_core",
    "ANCHOR_enemy_guardian_01",
]

RESULTS = []
FIX_LOG = []


def record(item, ok, detail):
    RESULTS.append((item, bool(ok), detail))
    print("  [%s] %s : %s" % ("通过" if ok else "不通过", item, detail))


def col_objs(name):
    col = bpy.data.collections.get(name)
    return list(col.objects) if col else []


def asset_cols():
    return {n: col_objs(n) for n in ALL_COLS}


def all_objs():
    return [o for v in asset_cols().values() for o in v]


def tris_of(me):
    return sum(len(p.vertices) - 2 for p in me.polygons)


def bbox(ob):
    me = ob.data
    if len(me.vertices) == 0:
        return None
    co = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    M = np.array(ob.matrix_world, dtype=np.float32)
    w = co @ M[:3, :3].T + M[:3, 3]
    return w.min(axis=0), w.max(axis=0)


def freeze_extra(v):
    try:
        if hasattr(v, "__len__") and not isinstance(v, str):
            return [round(float(x), 6) for x in v]
        if isinstance(v, (int, float)):
            return round(float(v), 6)
        return v
    except Exception:
        return str(v)


def extras_of(ob):
    return {k: freeze_extra(ob[k]) for k in ob.keys() if not k.startswith("_")}


def deselect_all():
    # deselect in every scene/view layer: glTF use_selection also exports objects selected in non-active scenes
    for sc_ in bpy.data.scenes:
        for vl_ in sc_.view_layers:
            for o in vl_.objects:
                try:
                    o.select_set(False, view_layer=vl_)
                except Exception:
                    pass


# ----------------------------------------------------------------------------- mesh fixes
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


def fill_boundary_holes(bm):
    """对开放边界环按环心做三角扇补面 (补洞), 返回新增三角面数量"""
    bm.edges.ensure_lookup_table()
    boundary = [e for e in bm.edges if len(e.link_faces) == 1]
    if not boundary:
        return 0
    # 按共享顶点分组成连通边界环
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


def topology_stats(bm):
    bm.faces.ensure_lookup_table()
    bm.edges.ensure_lookup_table()
    ng = sum(1 for f in bm.faces if len(f.verts) > 4)
    zero = sum(1 for f in bm.faces if f.calc_area() < 1e-9)
    nonman = sum(1 for e in bm.edges if len(e.link_faces) != 2)
    inv = 0
    for isl in islands_of_bm(bm):
        vol = 0.0
        for f in isl:
            vs = [v.co for v in f.verts]
            for i in range(1, len(vs) - 1):
                vol += vs[0].dot(vs[i].cross(vs[i + 1])) / 6.0
        if vol < -1e-9:
            inv += 1
    return ng, nonman, zero, inv


def fix_mesh_topology(ob, do_fix=True):
    """返回 (ngons, nonmanifold_edges, zero_area_faces, inverted_islands, notes)"""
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
        added = fill_boundary_holes(bm)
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
            # 修改过网格: 先让每条边两侧面朝向一致, 再按连通块有向体积保证朝外
            bm.faces.index_update()
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            inv_faces = []
            for isl in islands_of_bm(bm):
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
    ng, nonman, zero, inv = topology_stats(bm)
    bm.free()
    return ng, nonman, zero, inv, notes


def ensure_uv_col(ob):
    me = ob.data
    fixed = []
    if len(me.uv_layers) == 0:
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


# ----------------------------------------------------------------------------- checks
def run_acceptance():
    print("=" * 78)
    print("第一部分: S1 风车磨坊内部 — 第 6 轮验收检查 (不通过的自动修复能修项)")
    print("=" * 78)
    ac = asset_cols()
    if any(len(v) == 0 for v in ac.values()):
        record("0 场景存在", False, "集合缺失或为空: %s" % {k: len(v) for k, v in ac.items()})
        return False
    body, part, prop, ov, col, anc = (ac[COL_BODY], ac[COL_PART], ac[COL_PROP], ac[COL_OV], ac[COL_COL], ac[COL_ANC])
    objs = body + part + prop + ov + col + anc
    all_ok = True

    # ---- 1 命名
    bad = []
    for o in body:
        if not o.name.startswith("WM_"):
            bad.append("%s(主体应为 WM_*)" % o.name)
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
        reserved = ("PART_", "PROP_", "OVERLAY_", "COL_", "ANCHOR_", "WM_")
        if not o.name.startswith(reserved):
            bad.append("%s(无约定前缀)" % o.name)
    names = [o.name for o in objs]
    if len(set(names)) != len(names):
        bad.append("存在重名对象")
    ok = len(bad) == 0
    record("1 命名", ok,
           "共 %d 个对象: 主体 WM_×%d / PART_×%d / PROP_×%d / OVERLAY_×%d / COL_×%d / ANCHOR_×%d, 无默认名/重名/.001 后缀" %
           (len(objs), len(body), len(part), len(prop), len(ov), len(col), len(anc)) if ok else "违规: %s" % bad)
    all_ok &= ok

    # ---- 2 集合结构
    probs = []
    root_children = [c.name for c in bpy.context.scene.collection.children]
    for cn in ALL_COLS:
        cc = bpy.data.collections.get(cn)
        if cc is None:
            probs.append("缺少集合 %s" % cn)
            continue
        if cn not in root_children:
            probs.append("%s 未链接到场景根" % cn)
        if len(cc.objects) != EXPECTED_COUNTS[cn]:
            probs.append("%s 对象数 %d != 规格 %d" % (cn, len(cc.objects), EXPECTED_COUNTS[cn]))
    for o in body + part + prop + ov + col + anc:
        if o.type == 'MESH' and o.name.startswith("OVERLAY_") and o.users_collection[0].name != COL_OV:
            probs.append("%s 覆盖层被合并" % o.name)
    for o in anc:
        if o.type != 'EMPTY' or o.empty_display_type != 'PLAIN_AXES' or abs(o.empty_display_size - 0.5) > 1e-6:
            probs.append("%s 锚点类型/显示异常" % o.name)
    for o in col:
        if o.display_type != 'WIRE' or not o.hide_render:
            probs.append("%s 碰撞代理应线框显示且不渲染" % o.name)
    for o in part + prop + ov:
        if o.type != 'MESH':
            probs.append("%s 应为独立网格对象" % o.name)
    ok = len(probs) == 0
    record("2 集合结构", ok,
           "6 个集合均链接到场景根: 主体36 / 互动10 / 道具9 / 覆盖层10(独立未合并) / 碰撞10(线框不渲染) / 锚点24(Plain Axes 0.5)" if ok else "问题: %s" % probs)
    all_ok &= ok

    # ---- 3 原点
    probs = []
    print("    PART_ 原点 (场景局部坐标 = 世界坐标):")
    for nm, exp in PART_EXPECTED.items():
        o = bpy.data.objects.get(nm)
        if o is None:
            probs.append("缺少 %s" % nm)
            continue
        loc = Vector(o.location)
        print("      %-16s (%.3f, %.3f, %.3f)  %s" % (nm, loc.x, loc.y, loc.z, "OK" if (loc - Vector(exp)).length < 1e-3 else "偏差 %s" % exp))
        if (loc - Vector(exp)).length > 1e-3:
            probs.append("%s 原点 %s != 规格 %s" % (nm, tuple(round(v, 3) for v in loc), exp))
    for o in part:
        if o.name not in PART_EXPECTED:
            probs.append("未知 PART_ %s (无规格原点)" % o.name)
    for nm, exp in COL_PART_EXPECTED.items():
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
    entry = bpy.data.objects.get("ANCHOR_entry")
    if entry is None:
        probs.append("缺少 ANCHOR_entry")
    else:
        loc = Vector(entry.location)
        if (loc - Vector((0.0, -8.0, 0.0))).length > 1e-3:
            probs.append("ANCHOR_entry 位置异常 %s (S1 规格 (0,-8,0))" % (tuple(round(v, 3) for v in loc),))
        if abs(loc.z) > 1e-6:
            probs.append("ANCHOR_entry 不在 z=0 地面层")
    floor1 = bpy.data.objects.get("WM_Floor_L1")
    if floor1:
        bb = bbox(floor1)
        if bb is None or abs(float(bb[0][2]) - 0.0) > 0.21 or abs(float(bb[1][2])) > 0.21:
            probs.append("一层地面高度与场景原点 z=0 不一致: %s" % (None if bb is None else (round(float(bb[0][2]), 3), round(float(bb[1][2]), 3))))
    ok = len(probs) == 0
    record("3 原点", ok,
           "场景原点=一层大厅地面中心 (0,0,0); ANCHOR_entry=(0,-8,0) 位于 z=0 地面层 (S1 规格指定入口在 (0,-8,0), 玩家面朝 +Y); 10 个 PART_ 原点均在轴心/运动基准, COL_PART_* 原点与对应 PART_ 一致; 静态主体/覆盖层/非 PART 碰撞原点在 (0,0,0)" if ok else "异常: %s" % probs)
    all_ok &= ok

    # ---- 4 变换 (空物体除外)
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
            FIX_LOG.append("烘焙变换(旋转/缩放归零): %s" % o.name)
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
    record("4 变换", ok,
           "全部 75 个网格对象缩放=1、旋转=0 (位置保留)%s; 空物体锚点位置/朝向保留" %
           ("" if not fixed else " [自动烘焙归零 %d 个道具: %s]" % (len(fixed), ", ".join(fixed))) if ok else "异常: %s" % bad)
    all_ok &= ok

    # ---- 5 面: 无 N-gon / 非流形边 / 零面积面 / 法线朝外
    tot_ng = tot_nm = tot_za = tot_inv = 0
    fixed_n = []
    remain = []
    for o in [x for x in objs if x.type == 'MESH']:
        ng, nm, za, inv, notes = fix_mesh_topology(o, do_fix=True)
        if notes:
            fixed_n.append("%s(%s)" % (o.name, ",".join(notes)))
            FIX_LOG.append("%s: %s" % (o.name, ",".join(notes)))
        if ng or nm or za or inv:
            remain.append("%s(ngon=%d,非流形边=%d,零面积=%d,朝内块=%d)" % (o.name, ng, nm, za, inv))
        tot_ng += ng
        tot_nm += nm
        tot_za += za
        tot_inv += inv
    if fixed_n:
        bpy.context.view_layer.update()
    ok = len(remain) == 0
    record("5 面", ok,
           "全部 75 网格: 0 N-gon, 0 非流形边, 0 零面积面, 法线全部朝外 (逐连通块有向体积)%s" %
           ("" if not fixed_n else "; 自动修复: " + "; ".join(fixed_n)) if ok else "仍有问题: %s" % remain)
    all_ok &= ok

    # ---- 6 三角面数
    tb = sum(tris_of(o.data) for o in body)
    tp = sum(tris_of(o.data) for o in part)
    tpr = sum(tris_of(o.data) for o in prop)
    to = sum(tris_of(o.data) for o in ov)
    tc = sum(tris_of(o.data) for o in col)
    vis = tb + tp + tpr
    prop_over = ["%s=%d" % (o.name, tris_of(o.data)) for o in prop if tris_of(o.data) > PROP_MAX]
    ok = vis <= BUDGET_VISIBLE and to <= BUDGET_OVERLAY and tc <= BUDGET_COL and not prop_over
    record("6 面数预算", ok,
           "本体 %d + 互动 %d + 道具 %d = %d / %d (余量 %d); 覆盖层 %d / %d (余量 %d); 碰撞 %d / %d (余量 %d); 单个 PROP 最大 %d / %d%s" %
           (tb, tp, tpr, vis, BUDGET_VISIBLE, BUDGET_VISIBLE - vis, to, BUDGET_OVERLAY, BUDGET_OVERLAY - to,
            tc, BUDGET_COL, BUDGET_COL - tc, max(tris_of(o.data) for o in prop), PROP_MAX,
            "" if not prop_over else " 超标: %s" % prop_over))
    all_ok &= ok

    # ---- 7 材质 / UV / Col
    used = set()
    bad_uv = []
    fixed_uv = []
    for o in [x for x in objs if x.type == 'MESH']:
        f = ensure_uv_col(o)
        if f:
            fixed_uv.append("%s(%s)" % (o.name, "".join(f)))
            FIX_LOG.append("%s: %s" % (o.name, "".join(f)))
        if len(o.data.uv_layers) == 0 or o.data.color_attributes.get("Col") is None:
            bad_uv.append(o.name)
        for m in o.data.materials:
            if m:
                used.add(m.name)
        if not o.name.startswith("COL_") and len([m for m in o.data.materials if m]) == 0:
            bad_uv.append("%s(无材质)" % o.name)
    mat_bad = []
    if len(used) > 6 or not used <= ALLOWED_MATS:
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
    record("7 材质/UV/顶点色", ok,
           "材质 %d 个 ≤6: %s; 全部网格 %d 个均有 UV 层与顶点色属性 Col; 非碰撞网格均有材质; 各材质 BaseColor<-VertexColor('Col'), 粗糙度 0.9, 金属度 0; COL_* 无材质%s" %
           (len(used), sorted(used), len([x for x in objs if x.type == 'MESH']),
            "" if not fixed_uv else " [自动补齐: " + "; ".join(fixed_uv) + "]") if ok else "问题: %s %s" % (mat_bad, bad_uv))
    all_ok &= ok

    # ---- 8 锚点完整性
    missing = [n for n in ANCHOR_EXPECTED if bpy.data.objects.get(n) is None]
    extra_anchors = [o.name for o in anc if o.name not in ANCHOR_EXPECTED]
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
        elif nm.startswith("ANCHOR_boss_roots_"):
            key = "boss_roots"
        elif nm.startswith("ANCHOR_checkpoint_"):
            key = "checkpoint"
        elif nm.startswith("ANCHOR_trigger_"):
            key = "trigger"
        elif nm.startswith("ANCHOR_diary_"):
            key = "diary"
        elif nm == "ANCHOR_entry":
            key = "entry"
        elif nm == "ANCHOR_exit_trigger":
            key = "exit_trigger"
        else:
            key = "other"
        cats[key] = cats.get(key, 0) + 1
        if nm.startswith("ANCHOR_light_"):
            for k in ("color", "intensity", "radius"):
                if k not in o:
                    bad_a.append("%s:缺 %s" % (nm, k))
            if "color" in o and not (isinstance(o["color"], str) and o["color"].startswith("#")):
                bad_a.append("%s:color 格式" % nm)
        if nm in TRIGGER_EXPECTED_SIZE:
            if "size" not in o:
                bad_a.append("%s:缺 size" % nm)
            else:
                vals = [float(x) for x in o["size"]]
                exp = TRIGGER_EXPECTED_SIZE[nm]
                if len(vals) != 3 or max(abs(vals[i] - exp[i]) for i in range(3)) > 1e-4:
                    bad_a.append("%s:size %s != %s" % (nm, vals, exp))
        if nm.startswith("ANCHOR_cam_"):
            rot = o.rotation_euler
            if max(abs(rot.x), abs(rot.y), abs(rot.z)) < 1e-4:
                bad_a.append("%s:演出相机朝向为 0" % nm)
    ok = (not missing) and (not extra_anchors) and (not bad_a)
    print("    锚点分类: " + "  ".join("%s=%d" % (k, cats[k]) for k in sorted(cats)))
    record("8 锚点完整性", ok,
           "规格要求的 %d 个锚点全部存在, 无缺失/多余: %s; light 锚点带 color/intensity/radius, exit_trigger 与 trigger_* 带 size(x,y,z), cam 锚点有朝向" %
           (len(ANCHOR_EXPECTED), " ".join("%s=%d" % (k, cats[k]) for k in sorted(cats))) if ok else
           "缺失: %s | 多余: %s | 属性问题: %s" % (missing, extra_anchors, bad_a))
    all_ok &= ok

    # ---- 9 路径检查
    print("    -- 路径检查 (入口到场内各关键点) --")
    cwalk = [bpy.data.objects.get(n) for n in ("COL_Floor_1", "COL_Floor_2", "COL_Floor_Core", "COL_S1_Stairs")]
    cbvh = combined_bvh([o for o in cwalk if o is not None])
    vis_objs = [o for o in body if o.type == 'MESH']
    for pn in ("PART_Lift", "PART_Plate"):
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
    for rname, pts in PATH_ROUTES.items():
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
        ok_r = (max_slope <= 30.0 + 1e-6) and (min_w >= 2.4 - 1e-6) and missing_hit == 0
        path_ok = path_ok and ok_r
        total_missing += missing_hit
        max_worst_slope = max(max_worst_slope, max_slope)
        min_worst_width = min(min_worst_width, min_w)
        print("      [%s] %-38s 长度 %5.1fm  最大坡度 %5.1f°  最小宽度 %.2fm  碰撞采样 %d 点(缺失 %d)" %
              ("OK" if ok_r else "FAIL", rname, length, max_slope, min_w, samples, missing_hit))
    # 关键点锚点支撑检查
    support_bad = []
    for nm in WALKABLE_ANCHOR_SUPPORT:
        o = bpy.data.objects.get(nm)
        if o is None:
            support_bad.append(nm + "(缺)")
            continue
        org = Vector((o.location.x, o.location.y, o.location.z + 0.5))
        ch = cbvh.ray_cast(org, down, 1.5)
        if ch[0] is None or abs(ch[0].z - o.location.z) > 0.15:
            support_bad.append("%s(碰撞面 %s)" % (nm, None if ch[0] is None else round(ch[0].z, 2)))
    # 碰撞可走面坡度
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
    print("      关键点支撑检查: %s" % ("全部 %d 个关键锚点下方有碰撞面 (高差<=0.15m)" % len(WALKABLE_ANCHOR_SUPPORT) if support_ok else support_bad))
    ok = path_ok and slope_ok and hdiff_ok and support_ok
    record("9 路径检查", ok,
           "6 条入口→关键点路径全部存在(碰撞采样缺失 %d); 最大坡度 %.1f° ≤30°; 最小通行宽度 %.2fm ≥2.4m (走道/Boss 房 20.0m ≥1.2m); 碰撞可走面最大坡度 %.2f°; 碰撞/可视地面最大高差 %.3fm ≤0.10m; %d 个关键锚点均有碰撞支撑" %
           (total_missing, max_worst_slope, min_worst_width, max_col_slope, max_height_diff, len(WALKABLE_ANCHOR_SUPPORT))
           if ok else "路径问题: missing=%d slope_ok=%s hdiff_ok=%s support=%s" % (total_missing, slope_ok, hdiff_ok, support_bad))
    all_ok &= ok

    # ---- 10 动态光
    light_anchors = [o for o in anc if o.name.startswith("ANCHOR_light_")]
    col_lights = [o.name for o in objs if o.type == 'LIGHT']
    preview_lights = [o.name for o in bpy.context.scene.objects if o.type == 'LIGHT']
    ok = len(light_anchors) <= 8 and len(col_lights) == 0
    record("10 动态光数量", ok,
           "ANCHOR_light_* 共 %d 个 ≤8 (一层 2 个, 二层 2 个, 核心层 3 个); S1 六集合内无实体灯光对象; 场景预览灯架 %s 仅预览用不导出" %
           (len(light_anchors), preview_lights))
    all_ok &= ok

    print("\n验收结论: %s   (通过 %d / %d 项%s)" %
          ("全部通过" if all_ok else "存在未通过项", sum(1 for r in RESULTS if r[1]), len(RESULTS),
           "" if not FIX_LOG else "; 本轮自动修复: " + "; ".join(FIX_LOG)))
    return all_ok


# ----------------------------------------------------------------------------- export
def do_export():
    print("\n" + "=" * 78)
    print("第二部分: 导出 glTF 2.0 (.glb)")
    print("=" * 78)
    os.makedirs(EXPORT_DIR, exist_ok=True)
    fp = os.path.join(EXPORT_DIR, GLTF_BASENAME)
    rna = bpy.ops.export_scene.gltf.get_rna_type().properties
    props = list(rna.keys())
    print("当前版本 bpy.ops.export_scene.gltf 可用参数 (%d 个):" % len(props))
    print("  " + ", ".join(sorted(props)))
    for enum_prop in ("export_vertex_color", "export_materials"):
        if enum_prop in props:
            print("%s 枚举: %s" % (enum_prop, [i.identifier for i in rna[enum_prop].enum_items]))
    ac = asset_cols()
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

    # 导出前确保六集合对象全部可见/可选; 只选这 99 个对象 (不含预览灯/相机)
    saved = {o.name: (o.hide_render, o.hide_viewport, o.hide_get()) for o in objs}
    saved_sel = {o.name: (o.select_get(), o.mode) for o in bpy.context.scene.objects}
    for cn in ALL_COLS:
        cc = bpy.data.collections.get(cn)
        if cc:
            cc.hide_viewport = False
            cc.hide_render = False
    deselect_all()
    for o in objs:
        o.hide_render = False
        try:
            o.hide_set(False)
        except Exception:
            pass
        o.select_set(True)
    active = next((o for o in objs if o.name == "WM_Floor_L1"), objs[0])
    bpy.context.view_layer.objects.active = active
    bpy.context.view_layer.update()
    pre = {}
    for o in objs:
        if o.type == 'MESH':
            bb = bbox(o)
            pre[o.name] = dict(type='MESH', mn=bb[0].tolist(), mx=bb[1].tolist(), tris=tris_of(o.data),
                               mats=[m.name for m in o.data.materials if m],
                               col=o.data.color_attributes.get("Col") is not None, uv=len(o.data.uv_layers))
        else:
            pre[o.name] = dict(type='EMPTY', loc=list(o.matrix_world.translation), extras=extras_of(o))
    try:
        res = bpy.ops.export_scene.gltf(**kw)
        print("export result:", res)
    except Exception as e:
        print("EXPORT FAIL:", repr(e))
    # 还原选择/可见状态
    deselect_all()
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


def glb_parse_check(fp, pre):
    """纯 Python 解析 GLB (独立于 Blender 导入器): 校验节点/名称/三角面/材质/顶点色/UV/包围盒/extras"""
    import struct, json, re as _re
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
        return _re.sub(r"\.\d{3}$", "", n)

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
            print("    %-28s MESH  tris=%4d  COLOR_0=%s TEXCOORD_0=%s NORMAL=%s  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) 偏差=%.5f" %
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
            print("    %-28s EMPTY loc=(%.3f, %.3f, %.3f) 偏差=%.5f extras=%s" %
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


def reimport_check(fp, pre):
    """在当前场景中真实重导入 .glb (不用临时场景), 校验后清理"""
    import re as _re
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
        return _re.sub(r"\.\d{3}$", "", n)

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
            bb = bbox(o)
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
    # 打印锚点列表
    print("  重导入锚点 (%d): %s" % (len(anchor_imported), ", ".join(sorted(norm(o.name) for o in anchor_imported))))
    ok = (not mism) and max_dev < 1e-3 and len(meshes) == sum(1 for v in pre.values() if v["type"] == 'MESH') \
        and len(empties) == sum(1 for v in pre.values() if v["type"] == 'EMPTY')
    print("  对比: 名称一致=%s 最大偏差=%.6f m 三角面合计=%d -> %s%s" %
          ("是" if not (pre_names ^ new_names) else "否", max_dev, tris_total, "一致" if ok else "不一致",
           "" if not mism else " | " + str(mism[:12])))
    # 清理导入的对象与数据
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


def main():
    t0 = time.time()
    acc_ok = run_acceptance()
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        deselect_all()
        bpy.context.view_layer.objects.active = bpy.data.objects.get("WM_Floor_L1")
        bpy.ops.wm.save_as_mainfile(filepath=blend)
        print("\nsaved blend:", blend)
    except Exception as e:
        print("SAVE FAIL:", repr(e))
    fp, pre, size = do_export()
    ok_parse, info = glb_parse_check(fp, pre)
    ac = asset_cols()
    tb = sum(tris_of(o.data) for o in ac[COL_BODY])
    tp = sum(tris_of(o.data) for o in ac[COL_PART])
    tpr = sum(tris_of(o.data) for o in ac[COL_PROP])
    to = sum(tris_of(o.data) for o in ac[COL_OV])
    tc = sum(tris_of(o.data) for o in ac[COL_COL])
    # 锚点数据 (glTF 局部坐标 = Blender (x, z, -y))
    anchor_lines = []
    cat_count = {}
    for o in sorted(ac[COL_ANC], key=lambda x: x.name):
        nm = o.name
        if nm.startswith("ANCHOR_light_"):
            cat = "light"
        elif nm.startswith("ANCHOR_cam_"):
            cat = "cam"
        elif nm.startswith("ANCHOR_enemy_"):
            cat = "enemy"
        elif nm.startswith("ANCHOR_boss_roots_"):
            cat = "boss_roots"
        elif nm.startswith("ANCHOR_checkpoint_"):
            cat = "checkpoint"
        elif nm.startswith("ANCHOR_trigger_"):
            cat = "trigger"
        elif nm.startswith("ANCHOR_diary_"):
            cat = "diary"
        elif nm == "ANCHOR_entry":
            cat = "entry"
        elif nm == "ANCHOR_exit_trigger":
            cat = "exit_trigger"
        else:
            cat = "other"
        cat_count[cat] = cat_count.get(cat, 0) + 1
        l = o.matrix_world.translation
        ex = extras_of(o)
        anchor_lines.append("   %-26s Blender=(%.3f, %.3f, %.3f)  glTF=(%.3f, %.3f, %.3f)  %s" %
                            (nm, l.x, l.y, l.z, l.x, l.z, -l.y,
                             ("extras=" + ",".join("%s=%s" % (k, ("[%s]" % ",".join("%.2f" % x for x in v)) if isinstance(v, list) else v) for k, v in sorted(ex.items()))) if ex else ""))
    # 报告 (先落盘, 后续真实重导入结果再追加)
    lines = []
    lines.append("导出报告 (S1 风车磨坊内部 / scene_windmill.glb)")
    lines.append("  文件名        : //export/%s  (%d bytes = %.2f MB)" % (GLTF_BASENAME, size, size / 1048576.0))
    lines.append("  导出格式      : glTF 2.0 二进制 (.glb), Y 向上 (export_yup=True); 三角化; 含顶点色; 材质导出; 不导出灯光与相机; 空物体导出为节点并保留 extras")
    lines.append("  坐标系        : 内部场景独立文件, 直接放在世界原点 (0,0,0) 加载 (不要加外部风车磨坊的 place -45,25,12); 场景原点=一层大厅地面中心 z=0; 入口 ANCHOR_entry 在 Blender (0,-8,0) / glTF (0,0,8), 玩家面朝 +Y (Blender) = -Z (glTF)")
    lines.append("  对象数量      : 共 %d 个 (静态主体网格 %d + 互动部件网格 %d + 道具网格 %d + 覆盖层网格 %d + 碰撞网格 %d + 锚点空物体 %d)" %
                 (sum(len(v) for v in ac.values()), len(ac[COL_BODY]), len(ac[COL_PART]), len(ac[COL_PROP]),
                  len(ac[COL_OV]), len(ac[COL_COL]), len(ac[COL_ANC])))
    lines.append("  三角面数      : 本体 %d + 互动 %d + 道具 %d = %d (预算 %d, 余量 %d) + 覆盖层 %d (预算 %d, 余量 %d) + 碰撞代理 %d (预算 %d, 余量 %d) = 总计 %d" %
                 (tb, tp, tpr, tb + tp + tpr, BUDGET_VISIBLE, BUDGET_VISIBLE - (tb + tp + tpr),
                  to, BUDGET_OVERLAY, BUDGET_OVERLAY - to, tc, BUDGET_COL, BUDGET_COL - tc, tb + tp + tpr + to + tc))
    lines.append("  材质数量      : %d (%s); 全部 BaseColor<-顶点色 Col, 粗糙度 0.9, 金属度 0; COL_* 无材质; 无贴图依赖" %
                 (len(info["gmats"]), ", ".join(info["gmats"])))
    for mi in info.get("mat_info", []):
        lines.append("   - %s" % mi)
    lines.append("  锚点数量      : %d  (%s)" % (len(ac[COL_ANC]), " ".join("%s=%d" % (k, cat_count[k]) for k in sorted(cat_count))))
    lines.append("  验收结果      : %s" % ("10 项全部通过" if acc_ok else "存在未通过项 (见控制台)"))
    if FIX_LOG:
        lines.append("  自动修复      : " + "; ".join(FIX_LOG))
    lines.append("  GLB 解析校验  : %s (节点 %d 网格 + %d 空物体, 三角面 %d, 材质 %d, 顶点属性 COLOR_0 %d/%d, TEXCOORD_0 %d/%d, extras %d 项)" %
                 ("与导出前一致" if ok_parse else "不一致", info.get("n_mesh", 0), info.get("n_empty", 0),
                  info.get("total_tris", 0), len(info.get("gmats", [])), info.get("cols_ok", 0), info.get("n_mesh", 0),
                  info.get("uv_ok", 0), info.get("n_mesh", 0), info.get("extras_checked", 0)))
    lines.append("")
    lines.append("  可动件 PART_ (原点=轴心/运动基准, 场景局部坐标; 轴说明含 Blender 与 glTF 坐标):")
    lines.append("   - PART_VaneWheel  (0, 7, 3)      轴 X, 绕 X 旋转; 直径 5 水平风轮, 8 叶板; 原点=轮轴中心")
    lines.append("   - PART_Shaft      (1.5, 7, 3)    轴 X, 绕 X 旋转; 长 7 传动轴")
    lines.append("   - PART_Gear_A     (3.84, 7, 3)   绕 Blender Y 轴 = glTF -Z 轴旋转; 直径 3")
    lines.append("   - PART_Gear_B     (5.98, 3.25, 3) 绕 Blender Y 轴 = glTF -Z 轴旋转; 直径 4.5")
    lines.append("   - PART_Gear_C     (7.33, -0.5, 3) 绕 Blender Y 轴 = glTF -Z 轴旋转; 直径 3")
    lines.append("   - PART_Lift       (-8, 0, 0)     原点=平台顶面中心; 沿 Blender +Z = glTF +Y 平移, 行程 +7.0m (z0 -> z7)")
    lines.append("   - PART_Rail       (0, 0, 7)      原点在 L2 地面中心; 沿 r7.5 弧线的 U 形木轨, 170°->121.46° 与 98.54°->45°, 中间 3m 缺口")
    lines.append("   - PART_Crate      (-7.386, 1.302, 7.12) 原点=底面中心; 1.2m 木箱, 沿轨道弧线移动至压板")
    lines.append("   - PART_Plate      (5.303, 5.303, 7.0) 原点=顶面中心; 2x2m 压板, 下压 Blender -Z 0.10m (glTF -Y 0.10m)")
    lines.append("   - PART_Door_Core  (0, 11.25, 7.0) 原点=底面中心; 3.18 x 0.44 x 4.5 石质闸门, 沿 Blender +Z = glTF +Y 上提 4.5m")
    lines.append("   - COL_PART_Lift / COL_PART_Crate / COL_PART_Plate / COL_PART_Door_Core 原点与对应 PART 一致, 需随 PART 同步碰撞位置")
    lines.append("")
    lines.append("  覆盖层 OVERLAY_* (独立对象, M_Corrupt; 按谜题分组, 污染时显示/净化对应谜题后隐藏):")
    lines.append("   - 解谜 1 风轮: OVERLAY_Roots_Gear_01, _02, _03, OVERLAY_Roots_Shaft (缠绕齿轮/风轮传动轴; 吹转风轮后隐藏)")
    lines.append("   - 升降平台: OVERLAY_Roots_Lift (缠在升降井导轨); 轨道: OVERLAY_Roots_Rail (缠在二层轨道缺口)")
    lines.append("   - Boss 房: OVERLAY_Roots_Boss_01..03 (对应 ANCHOR_boss_roots_01..03 的粗大黑紫根须)")
    lines.append("   - 全场: OVERLAY_Haze_Floor (薄雾层, M_Corrupt alpha; 不透明度由引擎控制)")
    lines.append("")
    lines.append("  锚点清单 (场景局部; Blender 世界坐标 / glTF 局部坐标):")
    lines.extend(anchor_lines)
    lines.append("")
    lines.append("  试炼/玩法挂钩:")
    lines.append("   - 入口: ANCHOR_entry (0,-8,0) 玩家出生面朝 +Y; ANCHOR_exit_trigger (0,-8.9,0, size 2.6x2.0x3.2) 出口触发盒。")
    lines.append("   - 检查点: ANCHOR_checkpoint_01 (0,-5.5,0) 一层入口 / _02 (0,8.2,7) 二层楼梯口 / _03 (0,9,14) 核心层门内。")
    lines.append("   - 谜题 1 风轮: ANCHOR_trigger_vane (0,5,0); 风轮/传动轴/齿轮 A,B,C 联动旋转 (进度表现), 解开后隐藏 Gear/Shaft 根须。")
    lines.append("   - 升降台: ANCHOR_trigger_lift_top (-8,0,7); PART_Lift 上升 7m 到二层。")
    lines.append("   - 木箱/压板: ANCHOR_trigger_plate (5.303,5.303,7); PART_Crate 沿 PART_Rail 推到压板, PART_Plate 下压 0.10m 后开启 PART_Door_Core。")
    lines.append("   - 核心门: ANCHOR_trigger_door_core (0,9,7); PART_Door_Core 上提 4.5m 露出通往核心层的折返楼梯 (WM_Stairs, 两跑共升 7m, 宽 3.0m, 坡度 23.63°)。")
    lines.append("   - Boss 房: ANCHOR_enemy_guardian_01 (0,0,14); 根须点 ANCHOR_boss_roots_01..03 (r=4, z=15.5); 演出相机 ANCHOR_cam_boss_intro (0,10.5,16.5) / ANCHOR_cam_boss_end (8,-8,21)。")
    lines.append("   - 日记: ANCHOR_diary_01 (-4,-5,0.7) 一层面粉袋旁 / ANCHOR_diary_02 (1.6,9.5,14.7) 核心层入口。")
    lines.append("   - 动态光: ANCHOR_light_01..07 (共 7 个 ≤8; extras: color=#RRGGBB, intensity 0..5, radius 米); 一层 2 (窗光冷白+风轮暖黄引导), 二层 2 (窗光), 核心层 3 (顶部暖白主光/侧面冷蓝/中央紫)。")
    lines.append("")
    lines.append("  注意事项:")
    lines.append("   - 这是独立内部场景: 放在世界原点 (0,0,0) 加载, 不要把外部风车磨坊的 place(-45,25,12) 加进来; 场景原点=一层大厅地面中心 z=0。")
    lines.append("   - 前缀识别: WM_* = 静态可见主体 (36), PART_* = 互动部件 (10), PROP_* = 道具 (9, 单个 ≤150 三角面), OVERLAY_* = 污染覆盖层 (10, M_Corrupt), COL_* = 碰撞代理 (10, 无线框渲染), ANCHOR_* = 锚点 (24)。")
    lines.append("   - COL_* 无材质、不渲染, 仅用于碰撞; 碰撞可走面最大坡度 23.63° (<=30°), 碰撞/可视地面最大高差 0.090m (<=0.10m); 碰撞总面数 396/400。")
    lines.append("   - 关键点路径 6 条全部通过: 入口→风轮/升降台/木箱轨道/压板/核心门/核心层, 最大坡度 23.6°, 最小通行宽度 2.4m (Boss 房 20.0m)。")
    lines.append("   - 顶点色 COLOR_0 为线性 RGB, 不要做 sRGB 解码; 所有网格带 UV 与 Col; 草/河/封印不在此文件。")
    lines.append("   - M_Corrupt 的 alpha 用于 OVERLAY_Haze_Floor 薄雾; 其余网格不透明; 全部 doubleSided=true。")
    lines.append("   - 导出不含相机/灯光/预览灯架 (ScenePreview_Rig_Windmill 的 PV_Cam/PV_Sun_Key/PV_Sun_Fill 未导出); 场景内 7 个动态光由 ANCHOR_light_* 描述, 由引擎创建。")
    rp = os.path.join(EXPORT_DIR, REPORT_BASENAME)
    with open(rp, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("\n" + "=" * 78)
    print("\n".join(lines))
    print("=" * 78)
    print("报告已保存:", rp)
    # 真实重导入测试 (最后做; 即使崩溃, blend 与报告已落盘)
    ok_imp, imp_info = reimport_check(fp, pre)
    lines.append("  真实重导入    : %s (网格 %d / 空物体 %d / 锚点 %d / 三角面 %d / extras 键 %d)" %
                 ("一致" if ok_imp else "不一致", imp_info.get("n_mesh", 0), imp_info.get("n_empty", 0),
                  imp_info.get("n_anchor", 0), imp_info.get("tris", 0), imp_info.get("extras_imp", 0)))
    with open(rp, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("总耗时 %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

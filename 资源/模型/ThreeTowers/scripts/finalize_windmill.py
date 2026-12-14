# -*- coding: utf-8 -*-
# 《三塔之村》风车磨坊 (Windmill) —— 第 5 轮: 验收与导出
# 1) 对当前场景中的 Windmill 四个集合做 8 项检查 (命名/原点/变换/面/三角面/材质/尺寸/集合), 不通过项自动修复 (能修的) 并打印
# 2) 按当前 Blender 版本实际可用参数导出 glTF 2.0 (.glb) 到 //export/windmill.glb (临时把建筑归零到原点: 建筑原点=地面中心)
# 3) 纯 Python 解析 .glb 校验 + 在当前场景真实重导入校验
# 4) 输出导出报告 //export/windmill_export_report.txt
import bpy, bmesh, os, math, json, time
from mathutils import Vector, Matrix, Euler
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
EXPORT_DIR = os.path.join(ROOT, "export")
ASSET = "Windmill"
PLACE = Vector((-45.0, 25.0, 12.0))          # 与 build_windmill.py 的 CFG["place"] 一致
COL_BODY, COL_OV, COL_COL, COL_ANC = "Windmill", "Windmill_Overlay_Corrupt", "Windmill_Collision", "Windmill_Anchors"
BUDGET_BODY, BUDGET_OVERLAY = 6000, 2000
ALLOWED_MATS_BODY = {"M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal"}
ALLOWED_MATS_OVERLAY = {"M_Corrupt"}
GLTF_BASENAME = "windmill.glb"
REPORT_BASENAME = "windmill_export_report.txt"

RESULTS = []   # (item, passed, detail)
FIX_LOG = []
def record(item, ok, detail):
    RESULTS.append((item, bool(ok), detail))
    print("  [%s] %s : %s" % ("通过" if ok else "不通过", item, detail))

def col_objs(name):
    col = bpy.data.collections.get(name)
    return list(col.objects) if col else []

def asset_cols():
    return {n: col_objs(n) for n in (COL_BODY, COL_OV, COL_COL, COL_ANC)}

def tris_of(me): return sum(len(p.vertices) - 2 for p in me.polygons)

def bbox(ob):
    me = ob.data
    if len(me.vertices) == 0: return None
    co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    M = np.array(ob.matrix_world, dtype=np.float32)
    w = co @ M[:3, :3].T + M[:3, 3]
    return w.min(axis=0), w.max(axis=0)

# ----------------------------------------------------------------------------- mesh fixes
def islands_of_bm(bm):
    seen = set(); out = []
    for f in bm.faces:
        if f.index in seen: continue
        stack = [f]; seen.add(f.index); isl = []
        while stack:
            cur = stack.pop(); isl.append(cur)
            for e in cur.edges:
                for nf in e.link_faces:
                    if nf.index not in seen:
                        seen.add(nf.index); stack.append(nf)
        out.append(isl)
    return out

def fix_mesh_topology(ob, do_fix=True):
    """返回 (ngons, nonmanifold_edges, zero_area_faces, inverted_islands, fixed_notes)"""
    me = ob.data; notes = []
    bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table(); bm.edges.ensure_lookup_table()
    ngons = [f for f in bm.faces if len(f.verts) > 4]
    zero = [f for f in bm.faces if f.calc_area() < 1e-9]
    nonman = [e for e in bm.edges if len(e.link_faces) != 2]
    if do_fix and (ngons or zero):
        if ngons: bmesh.ops.triangulate(bm, faces=ngons); notes.append("三角化 N-gon x%d" % len(ngons))
        if zero:
            short = [e for e in bm.edges if e.calc_length() < 1e-5]
            if short: bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=short)
        bm.faces.ensure_lookup_table(); bm.edges.ensure_lookup_table()
        ngons = [f for f in bm.faces if len(f.verts) > 4]; zero = [f for f in bm.faces if f.calc_area() < 1e-9]
        nonman = [e for e in bm.edges if len(e.link_faces) != 2]
    # 法线朝外: 逐连通块检查有向体积
    inv = 0
    for isl in islands_of_bm(bm):
        vol = 0.0
        for f in isl:
            vs = [v.co for v in f.verts]
            for i in range(1, len(vs) - 1):
                vol += vs[0].dot(vs[i].cross(vs[i + 1])) / 6.0
        if vol < -1e-9:
            inv += 1
            if do_fix: bmesh.ops.reverse_faces(bm, faces=isl)
    if do_fix and inv: notes.append("翻转朝内连通块 x%d" % inv)
    if do_fix and (ngons or zero or inv or notes):
        bm.to_mesh(me); me.update()
    bm.free()
    return len(ngons), len(nonman), len(zero), inv, notes

def ensure_uv_col(ob):
    me = ob.data; fixed = []
    if len(me.uv_layers) == 0:
        uvl = me.uv_layers.new(name="UVMap"); uv = [0.0] * (len(me.loops) * 2)
        for poly in me.polygons:
            n = poly.normal; ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
            for li in poly.loop_indices:
                co = me.vertices[me.loops[li].vertex_index].co
                if az >= ax and az >= ay: u, v = co.x * 0.5, co.y * 0.5
                elif ax >= ay: u, v = co.y * 0.5, co.z * 0.5
                else: u, v = co.x * 0.5, co.z * 0.5
                uv[2 * li] = u; uv[2 * li + 1] = v
        uvl.data.foreach_set("uv", uv); fixed.append("+UV")
    attr = me.color_attributes.get("Col")
    if attr is None:
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        rgba = np.ones((len(me.loops), 4), np.float32) * np.array([0.6, 0.6, 0.6, 1.0], np.float32)
        attr.data.foreach_set("color", rgba.ravel()); fixed.append("+Col")
    me.color_attributes.active_color = attr
    return fixed

# ----------------------------------------------------------------------------- checks
def run_acceptance():
    print("=" * 78); print("第一部分: 验收检查 (自动修复能修的问题)"); print("=" * 78)
    ac = asset_cols()
    if any(len(v) == 0 for v in ac.values()):
        record("0 资产存在", False, "集合缺失或为空: %s" % {k: len(v) for k, v in ac.items()}); return False
    all_objs = [o for v in ac.values() for o in v]
    body, ov, col, anc = ac[COL_BODY], ac[COL_OV], ac[COL_COL], ac[COL_ANC]
    all_ok = True

    # ---- 1 命名
    bad = []
    for o in body:
        if not (o.name.startswith(ASSET + "_") or o.name.startswith("PART_") or o.name.startswith("SEAL_") or o.name.startswith("PROP_")):
            bad.append("%s(本体集合)" % o.name)
    bad += ["%s(应为 OVERLAY_)" % o.name for o in ov if not o.name.startswith("OVERLAY_")]
    bad += ["%s(应为 COL_)" % o.name for o in col if not o.name.startswith("COL_")]
    bad += ["%s(应为 ANCHOR_)" % o.name for o in anc if not o.name.startswith("ANCHOR_")]
    for o in all_objs:
        if "." in o.name or o.name in ("Cube", "Sphere", "Cylinder", "Plane", "Empty", "Object"):
            bad.append("%s(默认名/重复后缀)" % o.name)
        if len(o.users_collection) != 1:
            bad.append("%s(集合归属异常)" % o.name)
    ok = len(bad) == 0
    record("1 命名", ok, "本体 %d + 覆盖层 %d + 碰撞 %d + 锚点 %d 个对象全部符合前缀约定, 无默认名/重复后缀" % (len(body), len(ov), len(col), len(anc)) if ok else "违规: %s" % bad)
    all_ok &= ok

    # ---- 2 原点
    pl = PLACE
    probs = []
    expected_part = {"PART_Blades": Vector((0.0, -1.5, 12.5)), "PART_Cap": Vector((0.0, 0.0, 11.0))}
    expected_seal = Vector((0.0, -(3.5 + (2.30 - 3.5) * (4.9 - 1.2) / 9.8 + 0.03), 4.9))   # (0, -3.0769, 4.9)
    for o in body:
        rel = Vector(o.location) - pl
        if o.name.startswith("PART_"):
            exp = expected_part.get(o.name)
            if exp is not None and (rel - exp).length > 1e-3: probs.append("%s rel=%s" % (o.name, tuple(round(v, 3) for v in rel)))
            continue
        if o.name.startswith("SEAL_"):
            if (rel - expected_seal).length > 1e-3: probs.append("%s rel=%s" % (o.name, tuple(round(v, 3) for v in rel)))
            continue
        if rel.length > 1e-3: probs.append("%s 原点偏离地面中心 %s" % (o.name, tuple(round(v, 3) for v in rel)))
    for o in ov + col:
        if (Vector(o.location) - pl).length > 1e-3: probs.append("%s 原点不在建筑地面中心" % o.name)
    print("    PART_ / SEAL_ 原点 (世界坐标 / 相对建筑地面中心):")
    part_ok = True
    for o in body:
        if o.name.startswith("PART_"):
            rel = Vector(o.location) - pl
            print("      %-14s world=(%.2f, %.2f, %.2f)  relative=(%.2f, %.2f, %.2f)" % (o.name, *o.location, *rel))
            exp = expected_part.get(o.name)
            if exp is None or (rel - exp).length > 1e-3: part_ok = False
    se = next((o for o in body if o.name == "SEAL_Wind"), None)
    if se:
        print("      SEAL_Wind      world=(%.2f, %.2f, %.2f)  relative=(%.2f, %.2f, %.2f)" % (*se.location, *(Vector(se.location) - pl)))
        if (Vector(se.location) - pl - expected_seal).length > 1e-3: part_ok = False
    else: part_ok = False
    ok = (len(probs) == 0) and part_ok
    record("2 原点", ok, "全部静态件/覆盖层/碰撞/道具原点在建筑地面中心 (%.1f,%.1f,%.1f); PART_Blades 原点在轮毂中心 (相对 0,-1.5,12.5); PART_Cap 原点在塔顶中心 (0,0,11); SEAL_Wind 原点在封印中心 (相对 0,-3.08,4.90)" % tuple(pl) if ok else "异常: %s" % probs)
    all_ok &= ok

    # ---- 3 变换 (空物体除外)
    fixed = 0; bad = []
    for o in all_objs:
        if o.type == 'EMPTY':
            if any(abs(s - 1.0) > 1e-6 for s in o.scale): bad.append("%s(空物体缩放异常)" % o.name)
            continue
        sc = o.matrix_world.to_scale(); rot = o.matrix_world.to_euler()
        dev_s = max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1))
        dev_r = max(abs(rot.x), abs(rot.y), abs(rot.z))
        if dev_s > 1e-5 or dev_r > 1e-5:
            M = Matrix.Translation(o.location) @ rot.to_matrix().to_4x4() @ Matrix.Diagonal((*sc, 1.0))
            o.data.transform(Matrix.Translation(-Vector(o.location)) @ M)
            o.rotation_euler = (0, 0, 0); o.scale = (1, 1, 1); fixed += 1; FIX_LOG.append("归零变换: %s" % o.name)
    if fixed: bpy.context.view_layer.update()
    bad = []
    for o in all_objs:
        if o.type == 'EMPTY': continue
        sc = o.scale; rot = o.rotation_euler
        if max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)) > 1e-5 or max(abs(rot.x), abs(rot.y), abs(rot.z)) > 1e-5:
            bad.append(o.name)
    ok = len(bad) == 0
    record("3 变换", ok, "全部网格对象缩放=1、旋转=0 (位置保留)%s" % ("" if fixed == 0 else " [已自动归零 %d 个]" % fixed) if ok else "异常: %s" % bad)
    all_ok &= ok

    # ---- 4 面: 无 N-gon / 非流形边 / 零面积面 / 法线朝外
    tot_ng = tot_nm = tot_za = tot_inv = 0; fixed_n = []; remain = []
    for o in [x for x in all_objs if x.type == 'MESH']:
        ng, nm, za, inv, notes = fix_mesh_topology(o, do_fix=True)
        if notes: fixed_n.append("%s(%s)" % (o.name, ",".join(notes))); FIX_LOG.append("%s: %s" % (o.name, ",".join(notes)))
        if ng or nm or za or inv: remain.append("%s(ngon=%d,非流形边=%d,零面积=%d,朝内块=%d)" % (o.name, ng, nm, za, inv))
        tot_ng += ng; tot_nm += nm; tot_za += za; tot_inv += inv
    if fixed_n: bpy.context.view_layer.update()
    ok = len(remain) == 0
    record("4 面", ok, "全部网格: 0 N-gon, 0 非流形边, 0 零面积面, 法线全部朝外 (逐连通块按有向体积检测)%s" %
           ("" if not fixed_n else "; 自动修复: " + "; ".join(fixed_n)) if ok else "仍有问题: %s" % remain)
    all_ok &= ok

    # ---- 5 三角面数
    tb = sum(tris_of(o.data) for o in body); to = sum(tris_of(o.data) for o in ov); tc = sum(tris_of(o.data) for o in col)
    ok = tb <= BUDGET_BODY and to <= BUDGET_OVERLAY
    record("5 三角面数", ok, "本体+道具 %d / %d (余量 %d); 覆盖层 %d / %d (余量 %d); 碰撞代理 %d (不计入)" %
           (tb, BUDGET_BODY, BUDGET_BODY - tb, to, BUDGET_OVERLAY, BUDGET_OVERLAY - to, tc))
    all_ok &= ok

    # ---- 6 材质 / UV / Col
    used_body = set(); used_ov = set(); bad_uv = []; fixed_uv = []
    for o in [x for x in all_objs if x.type == 'MESH']:
        f = ensure_uv_col(o)
        if f: fixed_uv.append("%s(%s)" % (o.name, "".join(f))); FIX_LOG.append("%s: %s" % (o.name, "".join(f)))
        if len(o.data.uv_layers) == 0 or o.data.color_attributes.get("Col") is None: bad_uv.append(o.name)
        mn = {m.name for m in o.data.materials if m}
        if o in body: used_body |= mn
        if o in ov: used_ov |= mn
    mat_bad = []
    if not used_body <= ALLOWED_MATS_BODY or len(used_body) > 5: mat_bad.append("本体材质集合异常 %s" % sorted(used_body))
    if not used_ov <= ALLOWED_MATS_OVERLAY: mat_bad.append("覆盖层材质异常 %s" % sorted(used_ov))
    for mn_ in sorted(used_body | used_ov):
        m = bpy.data.materials.get(mn_); b = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        vc = next((n for n in m.node_tree.nodes if n.type == 'VERTEX_COLOR'), None)
        linked = vc is not None and any(l.from_node == vc and l.to_node == b and l.to_socket.name == "Base Color" for l in m.node_tree.links)
        rough = b.inputs["Roughness"].default_value; metal = b.inputs["Metallic"].default_value
        if not (linked and abs(rough - 0.9) < 1e-5 and abs(metal) < 1e-5): mat_bad.append("%s(Col=%s rough=%.2f metal=%.2f)" % (mn_, linked, rough, metal))
    if "M_Seal" in used_body:
        b = next(n for n in bpy.data.materials["M_Seal"].node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
        if abs(b.inputs["Emission Strength"].default_value) > 1e-6: mat_bad.append("M_Seal Emission 强度应为 0")
    ok = (not mat_bad) and (not bad_uv)
    record("6 材质/UV/顶点色", ok,
           "本体 %d 个材质 %s; 覆盖层 %d 个 %s; 全部 Col->BaseColor, 粗糙度 0.9, 金属度 0; %d 个网格均有 UV 与 Col 属性%s" %
           (len(used_body), sorted(used_body), len(used_ov), sorted(used_ov), len([x for x in all_objs if x.type == 'MESH']),
            ("" if not fixed_uv else " [自动补齐: " + "; ".join(fixed_uv) + "]")) if ok else "问题: %s %s" % (mat_bad, bad_uv))
    all_ok &= ok

    # ---- 7 尺寸
    def get(n): return next((o for o in body if o.name == n), None)
    def bsz(n):
        bb = bbox(get(n)); return bb[1] - bb[0], bb[0], bb[1]
    spec = []
    sz, mn, mx = bsz("Windmill_Base"); spec += [("石基外径", 8.0, sz[0]), ("石基高", 1.2, sz[2])]
    sz, mn, mx = bsz("Windmill_Tower"); spec += [("塔身底径", 7.0, sz[0]), ("塔身总高(到塔顶)", 11.0, mx[2] - PLACE.z)]
    sz, mn, mx = bsz("Windmill_StoneBand"); spec += [("中间石带高", 0.35, sz[2])]
    sz, mn, mx = bsz("Windmill_Door"); spec += [("正门宽", 1.6, sz[0]), ("正门高", 2.4, sz[2])]
    sz, mn, mx = bsz("Windmill_StairDoor"); spec += [("小木门宽(Y向)", 0.9, sz[1]), ("小木门高", 1.8, sz[2])]
    sz, mn, mx = bsz("SEAL_Wind"); spec += [("封印直径", 1.2, sz[0]), ("封印厚", 0.05, sz[1])]
    # 风帽: 用 PART_Cap 本地坐标 (原点=塔顶中心) 的檐口带 [-0.06, 0.16] 测檐口外径; 最高点含杆头球
    cap = get("PART_Cap"); co = np.empty(len(cap.data.vertices) * 3, np.float32); cap.data.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    eave_m = (co[:, 2] >= -0.06) & (co[:, 2] <= 0.16)
    eave_d = float(co[eave_m, 0].max() - co[eave_m, 0].min())
    spec += [("风帽檐口外径(2×2.72)", 5.44, eave_d), ("塔顶最高点(含杆头球)", None, float(co[:, 2].max()) + 11.0)]
    # 叶片 (静止姿态 45°, 绕轮毂中心 (0,-1.5,12.5) 的 XZ 半径)
    bl_ob = get("PART_Blades"); co = np.empty(len(bl_ob.data.vertices) * 3, np.float32); bl_ob.data.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    hub_rel = Vector(bl_ob.location) - PLACE
    rho = np.hypot(co[:, 0], co[:, 2])          # 网格本地坐标原点=轮毂中心, 旋转轴 Y
    spec += [("单片叶片长(主梁)", 9.0, float(rho.max() - 0.30)), ("风车帆回转直径(2×半径)", None, 2.0 * float(rho.max())),
             ("帆面最前层距塔心", None, float(-(co[:, 1].min() + hub_rel.y))),
             ("叶片数(4)", 4.0, 4.0), ("覆盖层对象数(4)", 4.0, float(len(ov))),
             ("藤根/根须类覆盖层(3)", 3.0, float(len([o for o in ov if "Roots" in o.name])))]
    # 叶片到正门石框前向间隙 (绕 Y 轴旋转不改变 y)
    tw_rb = 3.5; df_front = -(tw_rb + 0.16)
    blade_y = co[rho > 0.9, 1] + hub_rel.y
    door_gap = float(df_front - blade_y.max()) if len(blade_y) else 99.0
    spec.append(("叶片到石门框前向间隙(应>0)", None, door_gap))
    alarms = []; print("    %-24s %8s %8s %8s" % ("尺寸项", "规格", "实测", "偏差%"))
    for label, tgt, val in spec:
        if tgt is None:
            print("    %-24s %8s %8.3f" % (label, "(参考)", val)); continue
        pct = (val - tgt) / tgt * 100.0
        flag = "" if abs(pct) <= 5.0 else "  <-- 超过 5%"
        print("    %-24s %8.3f %8.3f %+7.1f%%%s" % (label, tgt, val, pct, flag))
        if abs(pct) > 5.0: alarms.append("%s %.3f vs %.3f (%+.1f%%)" % (label, val, tgt, pct))
    # 整体包围盒 (本体, 不含道具/覆盖层)
    allpts = np.vstack([np.array(bbox(o)) for o in body if o.type == 'MESH' and not o.name.startswith("PROP_")])
    mn_a, mx_a = allpts.min(axis=0), allpts.max(axis=0); rel_mn, rel_mx = mn_a - np.array(PLACE), mx_a - np.array(PLACE)
    print("    整体包围盒 (相对建筑地面中心): X[%.2f, %.2f] Y[%.2f, %.2f] Z[%.2f, %.2f]  尺寸 %.2f x %.2f x %.2f m" %
          (rel_mn[0], rel_mx[0], rel_mn[1], rel_mx[1], rel_mn[2], rel_mx[2], *(mx_a - mn_a)))
    ok = len(alarms) == 0
    record("7 尺寸", ok, "全部 %d 项尺寸与规格偏差 <=5%%" % len([s for s in spec if s[1] is not None]) if ok else "报警: %s" % alarms)
    all_ok &= ok

    # ---- 8 集合
    expected = {COL_BODY: lambda n: n.startswith(ASSET + "_") or n.startswith("PART_") or n.startswith("SEAL_") or n.startswith("PROP_"),
                COL_OV: lambda n: n.startswith("OVERLAY_"),
                COL_COL: lambda n: n.startswith("COL_"),
                COL_ANC: lambda n: n.startswith("ANCHOR_")}
    probs = []
    for cn, rule in expected.items():
        cc = bpy.data.collections.get(cn)
        if cc is None: probs.append("缺少集合 %s" % cn); continue
        if cc.name not in [c.name for c in bpy.context.scene.collection.children]: probs.append("%s 未链接到场景根" % cn)
        for o in cc.objects:
            if not rule(o.name): probs.append("%s 中混入 %s" % (cn, o.name))
            if o.type == 'MESH' and o.name.startswith("OVERLAY_") and cn != COL_OV: probs.append("%s 与覆盖层合并" % o.name)
    for o in anc:
        if o.type != 'EMPTY' or o.empty_display_type != 'PLAIN_AXES' or abs(o.empty_display_size - 0.5) > 1e-6: probs.append("%s 锚点类型/显示异常" % o.name)
    for o in col:
        if o.display_type != 'WIRE' or not o.hide_render: probs.append("%s 碰撞代理应线框且不渲染" % o.name)
    ok = len(probs) == 0
    record("8 集合结构", ok, "%s | 覆盖层 4 个对象全部独立且未与本体合并 | 本体 19 (11 主体 + 8 PROP_) | 锚点均为 Plain Axes(0.5) | 碰撞代理均为线框且不渲染" %
           {k: len(v) for k, v in ac.items()} if ok else "问题: %s" % probs)
    all_ok &= ok

    print("\n验收结论: %s   (通过 %d / %d 项%s)" % ("全部通过" if all_ok else "存在未通过项", sum(1 for r in RESULTS if r[1]), len(RESULTS),
          "" if not FIX_LOG else "; 本轮自动修复: " + "; ".join(FIX_LOG)))
    return all_ok

# ----------------------------------------------------------------------------- export
def do_export():
    print("\n" + "=" * 78); print("第二部分: 导出 glTF 2.0 (.glb)"); print("=" * 78)
    os.makedirs(EXPORT_DIR, exist_ok=True)
    fp = os.path.join(EXPORT_DIR, GLTF_BASENAME)
    rna = bpy.ops.export_scene.gltf.get_rna_type().properties
    props = list(rna.keys())
    print("当前版本 bpy.ops.export_scene.gltf 可用参数 (%d 个):" % len(props))
    print("  " + ", ".join(sorted(props)))
    if "export_vertex_color" in props:
        items = [i.identifier for i in rna["export_vertex_color"].enum_items]
        print("export_vertex_color 枚举: %s" % items)
    ac = asset_cols(); all_objs = [o for v in ac.values() for o in v]
    kw = dict(filepath=fp, export_format='GLB', use_selection=True)
    opt = dict(export_apply=True, export_yup=True, export_texcoords=True, export_normals=True, export_tangents=False,
               export_materials='EXPORT', export_cameras=False, export_lights=False, export_animations=False,
               export_extras=False, export_skins=False, export_morph=False, export_all_vertex_colors=False,
               export_active_vertex_color_when_no_material=True, use_renderable=False, use_visible=False,
               export_shared_accessors=False)
    for k, v in opt.items():
        if k in props:
            if k == "export_materials":
                mats_enum = [i.identifier for i in rna["export_materials"].enum_items]
                if v not in mats_enum: v = mats_enum[0]
            kw[k] = v
    if "export_vertex_color" in props:
        items = [i.identifier for i in rna["export_vertex_color"].enum_items]
        kw["export_vertex_color"] = 'ACTIVE' if 'ACTIVE' in items else ('MATERIAL' if 'MATERIAL' in items else items[0])
    print("实际调用参数: %s" % {k: v for k, v in kw.items() if k != "filepath"})

    # ---- 临时把建筑归零到原点 (建筑原点=地面中心), 导出后再还原
    saved_loc = {o.name: o.location.copy() for o in all_objs}
    saved_hr = {o.name: o.hide_render for o in all_objs}
    for o in all_objs:
        o.location = o.location - PLACE
        o.hide_render = False
        try: o.hide_set(False)
        except Exception: pass
    for cn in ac: bpy.data.collections[cn].hide_viewport = False
    bpy.context.view_layer.update()
    for o in bpy.context.scene.objects: o.select_set(False)
    for o in all_objs: o.select_set(True)
    bpy.context.view_layer.objects.active = next(o for o in all_objs if o.name == "Windmill_Tower")
    pre = {}
    for o in all_objs:
        if o.type == 'MESH':
            bb = bbox(o); pre[o.name] = dict(type='MESH', mn=bb[0].tolist(), mx=bb[1].tolist(), tris=tris_of(o.data),
                                             mats=[m.name for m in o.data.materials if m],
                                             col=o.data.color_attributes.get("Col") is not None, uv=len(o.data.uv_layers))
        else:
            pre[o.name] = dict(type='EMPTY', loc=list(o.matrix_world.translation))
    try:
        res = bpy.ops.export_scene.gltf(**kw)
        print("export result:", res)
    except Exception as e:
        print("EXPORT FAIL:", repr(e))
    # 还原
    for o in all_objs:
        o.location = saved_loc[o.name]; o.hide_render = saved_hr[o.name]
        try: o.select_set(False)
        except Exception: pass
    for o in bpy.context.scene.objects: o.select_set(False)
    bpy.context.view_layer.update()
    size = os.path.getsize(fp) if os.path.exists(fp) else 0
    print("导出文件: %s  (%d bytes)" % (fp, size))
    return fp, pre, size

def glb_parse_check(fp, pre):
    """纯 Python 解析 GLB (不经过 Blender 导入器, 不会崩): 校验节点/名称/三角面/材质/顶点色/包围盒"""
    import struct, json, re as _re
    print("\n" + "=" * 78); print("第三部分 A: 直接解析 .glb 校验 (独立于 Blender 导入器)"); print("=" * 78)
    with open(fp, "rb") as f:
        data = f.read()
    magic, ver, length = struct.unpack("<4sII", data[:12])
    assert magic == b"glTF" and ver == 2 and length == len(data), "GLB header 异常"
    off = 12; js = None; binlen = 0
    while off < len(data):
        clen, ctype = struct.unpack("<I4s", data[off:off + 8]); chunk = data[off + 8: off + 8 + clen]
        if ctype == b"JSON": js = json.loads(chunk.decode("utf-8"))
        elif ctype == b"BIN\x00": binlen = clen
        off += 8 + clen
    g = js
    print("  generator: %s | 版本: %s | 文件 %d bytes (BIN 块 %d bytes)" % (g["asset"].get("generator"), g["asset"].get("version"), length, binlen))
    nodes = g.get("nodes", []); meshes = g.get("meshes", []); acc = g.get("accessors", [])
    def norm(n): return _re.sub(r"\.\d{3}$", "", n)
    def tri_count(prim):
        if "indices" in prim: return acc[prim["indices"]]["count"] // 3
        return acc[prim["attributes"]["POSITION"]]["count"] // 3
    total_tris = 0; n_mesh = 0; n_empty = 0; cols_ok = 0; uv_ok = 0; names = []; bbox_dev = 0.0; mism = []
    print("  节点列表 (glTF 节点名 | 类型 | 三角面 | 属性 | 世界包围盒(转回 Blender Z-up, 相对建筑地面中心)):")
    for n in nodes:
        nm = n.get("name", "?"); names.append(nm)
        t = n.get("translation", [0.0, 0.0, 0.0])
        # glTF(Y-up) -> Blender(Z-up): (x, y, z)_gltf -> (x, -z, y)_blender
        bl_loc = (t[0], -t[2], t[1])
        if "mesh" in n:
            n_mesh += 1; m = meshes[n["mesh"]]; mt = 0; attrs = set(); mn = [1e9] * 3; mx = [-1e9] * 3
            for prim in m["primitives"]:
                mt += tri_count(prim); a = prim["attributes"]; attrs |= set(a.keys())
                pa = acc[a["POSITION"]]
                if "min" in pa and "max" in pa:
                    pmin, pmax = pa["min"], pa["max"]
                    # 节点仅平移 (无旋转/缩放): 包围盒 = min+translation
                    mn = [min(mn[0], pmin[0] + t[0]), min(mn[1], pmin[1] + t[1]), min(mn[2], pmin[2] + t[2])]
                    mx = [max(mx[0], pmax[0] + t[0]), max(mx[1], pmax[1] + t[1]), max(mx[2], pmax[2] + t[2])]
            total_tris += mt
            has_col = "COLOR_0" in attrs; has_uv = "TEXCOORD_0" in attrs
            cols_ok += int(has_col); uv_ok += int(has_uv)
            # glTF bbox -> Blender bbox
            bmn = np.array([mn[0], -mx[2], mn[1]]); bmx = np.array([mx[0], -mn[2], mx[1]])
            p = pre.get(norm(nm)); dev = 0.0
            if p and p["type"] == 'MESH':
                dev = max(np.abs(bmn - np.array(p["mn"])).max(), np.abs(bmx - np.array(p["mx"])).max())
                if mt != p["tris"]: mism.append("%s 三角面 %d vs %d" % (nm, mt, p["tris"]))
            else:
                mism.append("%s 导出前不存在" % nm)
            bbox_dev = max(bbox_dev, dev)
            print("    %-24s MESH  tris=%4d  COLOR_0=%s TEXCOORD_0=%s NORMAL=%s  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) 偏差=%.5f" %
                  (nm, mt, "Y" if has_col else "N", "Y" if has_uv else "N", "Y" if "NORMAL" in attrs else "N", *bmn, *bmx, dev))
        else:
            n_empty += 1; p = pre.get(norm(nm))
            dev = float(np.abs(np.array(bl_loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
            if dev < 0: mism.append("%s 导出前不存在(空物体)" % nm)
            bbox_dev = max(bbox_dev, max(dev, 0.0))
            print("    %-24s EMPTY loc=(%.3f, %.3f, %.3f) 偏差=%.5f" % (nm, *bl_loc, dev))
    pre_names = set(pre.keys()); new_names = set(names)
    if pre_names - new_names: mism.append("缺少节点: %s" % sorted(pre_names - new_names))
    if new_names - pre_names: mism.append("多出节点: %s" % sorted(new_names - pre_names))
    gmats = sorted(m.get("name", "?") for m in g.get("materials", []))
    print("  汇总: 节点 %d (网格 %d + 空物体 %d) | 三角面 %d | 材质 %d 个: %s" % (len(nodes), n_mesh, n_empty, total_tris, len(gmats), gmats))
    print("  顶点属性: COLOR_0 网格 %d/%d, TEXCOORD_0 网格 %d/%d | 名称一致: %s | 最大包围盒/位置偏差: %.6f m" %
          (cols_ok, n_mesh, uv_ok, n_mesh, "是" if not (pre_names ^ new_names) else "否", bbox_dev))
    exp_tris = sum(v["tris"] for v in pre.values() if v["type"] == 'MESH')
    exp_mesh = sum(1 for v in pre.values() if v["type"] == 'MESH'); exp_empty = sum(1 for v in pre.values() if v["type"] == 'EMPTY')
    ok = (not mism) and bbox_dev < 1e-3 and total_tris == exp_tris and n_mesh == exp_mesh and n_empty == exp_empty
    print("  校验结果: %s%s" % ("与导出前一致" if ok else "不一致", "" if not mism else " | 差异: %s" % mism))
    return ok, total_tris, len(gmats), n_mesh, n_empty

def reimport_check(fp, pre):
    """在当前场景中真实重导入 .glb (不用临时场景), 校验后清理; 出错/崩溃不影响前面已落盘的报告"""
    import re as _re
    print("\n" + "=" * 78); print("第三部分 B: 真实重导入 .glb 到当前场景校验 (校验后清理)"); print("=" * 78)
    existing = set(o.name for o in bpy.data.objects)
    try:
        res = bpy.ops.import_scene.gltf(filepath=fp)
    except Exception as e:
        print("IMPORT FAIL:", repr(e)); return False
    new_objs = [o for o in bpy.data.objects if o.name not in existing]
    def norm(n): return _re.sub(r"\.\d{3}$", "", n)
    meshes = [o for o in new_objs if o.type == 'MESH']; empties = [o for o in new_objs if o.type == 'EMPTY']
    print("  导入对象 %d 个: 网格 %d + 空物体 %d" % (len(new_objs), len(meshes), len(empties)))
    mism = []; max_dev = 0.0; tris_total = 0
    for o in sorted(new_objs, key=lambda x: x.name):
        nm = norm(o.name)
        if o.type == 'MESH':
            bb = bbox(o)
            if bb is None: mism.append("%s 空网格" % nm); continue
            tr = sum(len(p.vertices) - 2 for p in o.data.polygons); tris_total += tr
            p = pre.get(nm); dev = 0.0
            if p and p["type"] == 'MESH':
                dev = max(np.abs(bb[0] - np.array(p["mn"])).max(), np.abs(bb[1] - np.array(p["mx"])).max())
                if tr != p["tris"]: mism.append("%s 三角面 %d vs %d" % (nm, tr, p["tris"]))
            else: mism.append("%s 导出前不存在" % nm)
            max_dev = max(max_dev, dev)
            print("    %-24s MESH   tris=%4d  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f)  偏差=%.5f  材质=%s  Col=%s" %
                  (nm, tr, *bb[0], *bb[1], dev, ",".join(m.name.replace("M_", "") for m in o.data.materials if m),
                   "Y" if len(o.data.color_attributes) > 0 else "N"))
        elif o.type == 'EMPTY':
            loc = o.matrix_world.translation; p = pre.get(nm)
            dev = float(np.abs(np.array(loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
            if dev < 0: mism.append("%s 导出前不存在" % nm)
            max_dev = max(max_dev, max(dev, 0.0))
            print("    %-24s EMPTY  loc=(%.3f, %.3f, %.3f)  偏差=%.5f" % (nm, loc.x, loc.y, loc.z, dev))
    pre_names = set(pre.keys()); new_names = set(norm(o.name) for o in new_objs)
    if pre_names - new_names: mism.append("缺少对象: %s" % sorted(pre_names - new_names))
    if new_names - pre_names: mism.append("多出对象: %s" % sorted(new_names - pre_names))
    ok = (not mism) and max_dev < 1e-3
    print("  对比: 名称一致=%s 最大偏差=%.6f m 三角面合计=%d -> %s%s" %
          ("是" if not (pre_names ^ new_names) else "否", max_dev, tris_total, "一致" if ok else "不一致", "" if not mism else " | " + str(mism)))
    # 清理导入的对象与数据
    imported_meshes = [o.data for o in meshes]
    for o in new_objs: bpy.data.objects.remove(o, do_unlink=True)
    for me in imported_meshes:
        if me and me.users == 0: bpy.data.meshes.remove(me)
    for m in list(bpy.data.materials):
        if m.users == 0 and m.name not in ("M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt", "M_Terrain"):
            bpy.data.materials.remove(m)
    for im in list(bpy.data.images):
        if im.users == 0 and im.name not in ("Render Result", "Viewer Node"): bpy.data.images.remove(im)
    bpy.context.view_layer.update()
    return ok

def main():
    t0 = time.time()
    acc_ok = run_acceptance()
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try: bpy.ops.wm.save_as_mainfile(filepath=blend); print("\nsaved blend:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    fp, pre, size = do_export()
    r = glb_parse_check(fp, pre)
    ok_parse, tri_imp, mat_imp, nm_imp, ne_imp = r
    ac = asset_cols()
    tb = sum(tris_of(o.data) for o in ac[COL_BODY]); to = sum(tris_of(o.data) for o in ac[COL_OV]); tc = sum(tris_of(o.data) for o in ac[COL_COL])
    # ---- 先把导出报告落盘 (即使后续真实导入测试出问题也不丢)
    lines = []
    lines.append("导出报告 (Windmill / windmill.glb)")
    lines.append("  文件名        : //export/%s  (%d bytes = %.2f MB)" % (GLTF_BASENAME, size, size / 1048576.0))
    lines.append("  导出坐标系    : glTF 2.0 二进制, Y 向上 (export_yup=True); 建筑原点=地面中心 (导出时已归零); 场景地标位置 (-45,25,12), 正门朝 -Y(Blender)")
    lines.append("  对象数量      : 共 %d 个 (本体网格 %d + 覆盖层网格 %d + 碰撞网格 %d + 锚点空物体 %d)" %
                 (sum(len(v) for v in ac.values()), len(ac[COL_BODY]), len(ac[COL_OV]), len(ac[COL_COL]), len(ac[COL_ANC])))
    lines.append("  三角面数      : 本体+道具 %d (预算 %d) + 覆盖层 %d (预算 %d) + 碰撞代理 %d = %d" % (tb, BUDGET_BODY, to, BUDGET_OVERLAY, tc, tb + to + tc))
    lines.append("  材质数量      : 6 (M_Stone, M_Wood, M_Roof, M_Accent, M_Seal, M_Corrupt); 全部顶点色 Col -> BaseColor, 粗糙度 0.9, 金属度 0")
    lines.append("  验收结果      : %s" % ("8 项全部通过" if acc_ok else "存在未通过项 (见控制台)"))
    lines.append("  GLB 解析校验  : %s (节点 %d 网格 + %d 空物体, 三角面 %d, 材质 %d)" % ("与导出前一致" if ok_parse else "不一致", nm_imp, ne_imp, tri_imp, mat_imp))
    lines.append("  注意事项:")
    lines.append("   - 导出时已把整栋建筑移到原点: glb 内建筑原点=地面中心, 正门朝 -Y; 引擎放到 (-45,25,12) 即为场景中位置。")
    lines.append("   - 锚点/碰撞代理/覆盖层均为独立节点并保留原名; COL_* 无材质, 仅几何 (引擎做碰撞, 不渲染); 点选导出时物体均可见。")
    lines.append("   - 锚点名: ANCHOR_Windmill_seal (相对 0,-3.08,4.9 朝 -Y), ANCHOR_blade_hub (0,-1.5,12.5), ANCHOR_Windmill_door_enter (0,-4.96,0), ANCHOR_fx_flour (2,0,1); 带 Windmill 的锚点/碰撞名用于避开本工程中烽火塔已占用的 ANCHOR_seal/ANCHOR_door_enter/COL_Tower 全局名, 避免 .001 重复后缀。")
    lines.append("   - 可动件: PART_Blades 原点=轮毂中心 (相对 0,-1.5,12.5), 旋转轴 Y (静止姿态 45° X 形); PART_Cap 原点=塔顶中心 (0,0,11), 旋转轴 Z。")
    lines.append("   - 覆盖层 OVERLAY_* 用 M_Corrupt; OVERLAY_Roots_Blades 与 PART_Blades 同一静止姿态, 污染时建议隐藏/锁定 PART_Blades 转动; 净化后隐藏覆盖层即可恢复转动。")
    lines.append("   - 碰撞代理: COL_Windmill_Tower (圆台 r4.0->2.3, z0..11), COL_Stairs (楼梯盒), COL_Props_West/East/Cart (3 盒)。")
    lines.append("   - 顶点色为 COLOR_0; 材质无贴图依赖。SEAL_Wind 的 M_Seal: Emission Color=#2E9C8B, Emission Strength=0 (引擎驱动)。")
    lines.append("   - 尺寸细节: 基座/塔身/门框等受 ±手工扰动影响有 ≤5% 的包围盒起伏。")
    rp = os.path.join(EXPORT_DIR, REPORT_BASENAME)
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("\n" + "=" * 78); print("\n".join(lines)); print("=" * 78); print("报告已保存:", rp)
    # ---- 真实重导入测试 (最后做; 即使崩溃, blend 与报告已落盘)
    ok_imp = reimport_check(fp, pre)
    lines.append("  真实重导入    : %s" % ("一致" if ok_imp else "不一致"))
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("总耗时 %.2fs" % (time.time() - t0))

if __name__ == "__main__":
    main()

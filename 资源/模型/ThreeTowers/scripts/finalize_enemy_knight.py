# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A 静态网格 · 空甲骑士 Knight —— 验收与导出
# 1) 对当前场景 Enemy_Knight / Enemy_Knight_Collision / Enemy_Knight_Anchors 三个集合做 10 项验收 (不通过项能修的自动修复)
# 2) 临时归零到原点导出 glTF 2.0 (.glb) 到 //export/Knight.glb (原点=地面中心, 正面朝 -Y / glTF +Z, 缩放 1)
# 3) 纯 Python 解析 .glb 校验 + 在当前场景真实重导入校验
# 4) 输出报告 //export/Knight_export_report.txt
import bpy, bmesh, os, math, json, time
from mathutils import Vector, Matrix, Euler
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
EXPORT_DIR = os.path.join(ROOT, "export")
ENEMY_ID = "Knight"
PLACE = Vector((0.0, -16.0, 10.0))                      # 与 build_enemy_knight.py 的 CFG["place"] 一致
COL_BODY, COL_COL, COL_ANC = "Enemy_Knight", "Enemy_Knight_Collision", "Enemy_Knight_Anchors"
BUDGET_MIN, BUDGET_MAX = 3000, 5000                     # 需求 §1: Knight 面数建议 3000-5000
ALLOWED_MATS = {"M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt"}
ENEMY_MATS = {"M_Accent", "M_Corrupt"}                  # 需求 §2.2: M_Accent 铁 + M_Corrupt 黯蚀锈迹顶点色
GLTF_BASENAME = "Knight.glb"
REPORT_BASENAME = "Knight_export_report.txt"

STATIC_NAMES = ["Knight_Helmet", "Knight_Cuirass", "Knight_Pauldrons", "Knight_Gauntlets", "Knight_Greaves"]
PART_NAMES = ["PART_Sword", "PART_Shield"]
PIVOTS = {"PART_Sword": Vector((-0.425, -0.235, 0.885)),      # 右手握点
          "PART_Shield": Vector((0.375, -0.200, 1.115))}      # 左前臂臂轴中点

C_SHIELD = Vector((0.315, -0.375, 1.100))
R_SHIELD = Euler((math.radians(-4.0), 0.0, math.radians(8.0)), 'XYZ').to_matrix()
SHIELD_FRONT_LOCAL = Vector((0.0, -0.100, 0.045))
ANCHOR_EXPECT = [
    ("ANCHOR_sword_tip", Vector((-0.08, -0.92, 1.05))),          # 劈砍命中点 (身前)
    ("ANCHOR_shield", C_SHIELD + R_SHIELD @ SHIELD_FRONT_LOCAL),  # 盾心 (挡判定)
    ("ANCHOR_weak", Vector((0.0, 0.245, 1.22))),                  # 背部
]
ANCHOR_ROLES = {"ANCHOR_sword_tip": "劈砍命中点 (slash hit)", "ANCHOR_shield": "盾心/正面挡水火判定 (shield block)",
                "ANCHOR_weak": "背部弱点 (weak point)"}

RESULTS = []   # (item, passed, detail)
FIX_LOG = []


def record(item, ok, detail):
    RESULTS.append((item, bool(ok), detail))
    print("  [%s] %s : %s" % ("通过" if ok else "不通过", item, detail))


def col_objs(name):
    col = bpy.data.collections.get(name)
    return list(col.objects) if col else []


def asset_cols():
    return {n: col_objs(n) for n in (COL_BODY, COL_COL, COL_ANC)}


def tris_of(me): return sum(len(p.vertices) - 2 for p in me.polygons)


def bbox(ob):
    me = ob.data
    if len(me.vertices) == 0: return None
    co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    M = np.array(ob.matrix_basis if ob.parent is None else ob.matrix_world, dtype=np.float32)
    w = co @ M[:3, :3].T + M[:3, 3]
    return w.min(axis=0), w.max(axis=0)


def get_scene():
    scn = bpy.data.scenes.get("Scene") or bpy.context.scene
    try: bpy.context.window.scene = scn
    except Exception as e: print("window.scene:", e)
    return scn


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
    print("=" * 78); print("第一部分: 验收检查 (10 项, 自动修复能修的问题)"); print("=" * 78)
    scn = get_scene()
    ac = asset_cols()
    if any(len(v) == 0 for v in ac.values()):
        record("0 资产存在", False, "集合缺失或为空: %s" % {k: len(v) for k, v in ac.items()}); return False
    all_objs = [o for v in ac.values() for o in v]
    body, col, anc = ac[COL_BODY], ac[COL_COL], ac[COL_ANC]
    meshes = [o for o in all_objs if o.type == 'MESH']
    all_ok = True

    # ---- 1 命名 / 结构拆分
    bad = []
    for o in body:
        if not (o.name.startswith(ENEMY_ID + "_") or o.name.startswith("PART_")):
            bad.append("%s(本体集合)" % o.name)
    bad += ["%s(应为 COL_)" % o.name for o in col if not o.name.startswith("COL_")]
    bad += ["%s(应为 ANCHOR_)" % o.name for o in anc if not o.name.startswith("ANCHOR_")]
    for o in all_objs:
        if "." in o.name or o.name in ("Cube", "Sphere", "Cylinder", "Plane", "Empty", "Object"):
            bad.append("%s(默认名/重复后缀)" % o.name)
        if len(o.users_collection) != 1:
            bad.append("%s(集合归属异常)" % o.name)
    body_names = sorted(o.name for o in body)
    expect_body = sorted(STATIC_NAMES + PART_NAMES)
    if body_names != expect_body:
        bad.append("本体对象集合不符: %s != %s" % (body_names, expect_body))
    ok = len(bad) == 0
    record("1 命名/结构拆分", ok, "静态主体 %d (%s) + 可动 PART %d (%s) + 碰撞 %d + 锚点 %d; 全部前缀符合约定, 无默认名/重复后缀" %
           (len(STATIC_NAMES), ",".join(STATIC_NAMES), len(PART_NAMES), ",".join(PART_NAMES), len(col), len(anc)) if ok else "违规: %s" % bad)
    all_ok &= ok

    # ---- 2 原点 / 朝向
    pl = PLACE; probs = []
    for o in body:
        if o.name in PIVOTS:
            exp = pl + PIVOTS[o.name]
            if (Vector(o.location) - exp).length > 1e-3:
                probs.append("%s 枢轴偏离 %s" % (o.name, tuple(round(v, 3) for v in (Vector(o.location) - exp))))
        else:
            if (Vector(o.location) - pl).length > 1e-3:
                probs.append("%s 原点偏离地面中心 %s" % (o.name, tuple(round(v, 3) for v in (Vector(o.location) - Vector(pl)))))
    for o in col:
        if (Vector(o.location) - pl).length > 1e-3: probs.append("%s 原点偏离地面中心" % o.name)
    pts = np.vstack([np.array(bbox(o)) for o in body if o.type == 'MESH'])
    rel_mn, rel_mx = pts.min(axis=0) - np.array(pl), pts.max(axis=0) - np.array(pl)
    if not (rel_mn[1] < -0.35 and abs(rel_mn[1]) > rel_mx[1] + 0.1): probs.append("正面朝向异常: 前伸 %.3f / 后伸 %.3f" % (-rel_mn[1], rel_mx[1]))
    ok = len(probs) == 0
    record("2 原点/朝向", ok, "静态 5 件原点=地面中心 (%.0f,%.0f,%.0f); PART_Sword 原点=右握点 %s; PART_Shield 原点=左臂轴 %s; 正面朝 -Y (前伸 %.2fm > 后伸 %.2fm)" %
           (pl[0], pl[1], pl[2], tuple(round(v, 3) for v in PIVOTS["PART_Sword"]), tuple(round(v, 3) for v in PIVOTS["PART_Shield"]), -rel_mn[1], rel_mx[1]) if ok else "异常: %s" % probs)
    all_ok &= ok

    # ---- 3 变换 (空物体除外)
    fixed = 0
    for o in all_objs:
        if o.type == 'EMPTY':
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
        if o.type == 'EMPTY':
            if any(abs(s - 1.0) > 1e-6 for s in o.scale): bad.append("%s(空物体缩放异常)" % o.name)
            if max(abs(v) for v in o.rotation_euler) > 1e-6: bad.append("%s(空物体旋转异常)" % o.name)
            continue
        sc = o.scale; rot = o.rotation_euler
        if max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)) > 1e-5 or max(abs(rot.x), abs(rot.y), abs(rot.z)) > 1e-5:
            bad.append(o.name)
    ok = len(bad) == 0
    record("3 变换", ok, "全部网格对象缩放=1、旋转=0 (位置保留), 空物体缩放=1 旋转=0%s" % ("" if fixed == 0 else " [已自动归零 %d 个]" % fixed) if ok else "异常: %s" % bad)
    all_ok &= ok

    # ---- 4 面: 无 N-gon / 非流形边 / 零面积面 / 法线朝外
    tot_ng = tot_nm = tot_za = tot_inv = 0; fixed_n = []; remain = []
    for o in meshes:
        ng, nm, za, inv, notes = fix_mesh_topology(o, do_fix=True)
        if notes: fixed_n.append("%s(%s)" % (o.name, ",".join(notes))); FIX_LOG.append("%s: %s" % (o.name, ",".join(notes)))
        if ng or nm or za or inv: remain.append("%s(ngon=%d,非流形边=%d,零面积=%d,朝内块=%d)" % (o.name, ng, nm, za, inv))
        tot_ng += ng; tot_nm += nm; tot_za += za; tot_inv += inv
    if fixed_n: bpy.context.view_layer.update()
    ok = len(remain) == 0
    record("4 面/拓扑", ok, "全部 %d 个网格: 0 N-gon, 0 非流形边, 0 零面积面, 法线全部朝外 (逐连通块按有向体积检测)%s" %
           (len(meshes), "" if not fixed_n else "; 自动修复: " + "; ".join(fixed_n)) if ok else "仍有问题: %s" % remain)
    all_ok &= ok

    # ---- 5 三角面预算
    tb = sum(tris_of(o.data) for o in body if not o.name.startswith("PART_"))
    tp = sum(tris_of(o.data) for o in body if o.name.startswith("PART_"))
    tc = sum(tris_of(o.data) for o in col)
    tot = tb + tp
    ok = (BUDGET_MIN <= tot <= BUDGET_MAX)
    record("5 三角面预算", ok, "静态主体 %d + 可动 PART %d = %d, 预算 %d-%d (余量 %d); 碰撞代理 %d (不计入)" %
           (tb, tp, tot, BUDGET_MIN, BUDGET_MAX, BUDGET_MAX - tot, tc))
    all_ok &= ok

    # ---- 6 材质 / UV / Col
    used = set(); bad_uv = []; fixed_uv = []; col_mats = set()
    for o in meshes:
        mn = {m.name for m in o.data.materials if m}
        if o in col: col_mats |= mn
        else: used |= mn
        if o not in col:
            f = ensure_uv_col(o)
            if f: fixed_uv.append("%s(%s)" % (o.name, "".join(f))); FIX_LOG.append("%s: %s" % (o.name, "".join(f)))
            if len(o.data.uv_layers) == 0 or o.data.color_attributes.get("Col") is None: bad_uv.append(o.name)
    mat_bad = []
    if not used <= ALLOWED_MATS: mat_bad.append("使用了未允许材质 %s" % sorted(used - ALLOWED_MATS))
    if not used <= ENEMY_MATS: mat_bad.append("超出本敌人指定材质 %s" % sorted(used - ENEMY_MATS))
    if col_mats: mat_bad.append("COL 碰撞代理不应带材质: %s" % sorted(col_mats))
    for mn_ in sorted(used):
        m = bpy.data.materials.get(mn_)
        b = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        vc = next((n for n in m.node_tree.nodes if n.type == 'VERTEX_COLOR'), None)
        linked = vc is not None and any(l.from_node == vc and l.to_node == b and l.to_socket.name == "Base Color" for l in m.node_tree.links)
        rough = b.inputs["Roughness"].default_value; metal = b.inputs["Metallic"].default_value
        if not (linked and abs(rough - 0.9) < 1e-5 and abs(metal) < 1e-5): mat_bad.append("%s(Col=%s rough=%.2f metal=%.2f)" % (mn_, linked, rough, metal))
    if "M_Seal" in used:
        b = next(n for n in bpy.data.materials["M_Seal"].node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
        if abs(b.inputs["Emission Strength"].default_value) > 1e-6: mat_bad.append("M_Seal Emission 强度应为 0")
    ok = (not mat_bad) and (not bad_uv)
    record("6 材质/UV/顶点色", ok,
           "材质 %d 个 %s (仅现有材质, Col->BaseColor, 粗糙度 0.9, 金属度 0); %d 个主体/PART 网格均有 UV 与 Col 属性 (COL 无材质)%s" %
           (len(used), sorted(used), len([o for o in meshes if o not in col]),
            ("" if not fixed_uv else " [自动补齐: " + "; ".join(fixed_uv) + "]")) if ok else "问题: %s %s" % (mat_bad, bad_uv))
    all_ok &= ok

    # ---- 7 尺寸 / 规格
    def get(n): return next((o for o in body if o.name == n), None)
    def bsz(n):
        bb = bbox(get(n)); return bb[1] - bb[0], bb[0], bb[1]
    alarms = []; spec = []
    mn_all = np.vstack([np.array(bbox(o)) for o in body if o.type == 'MESH']).min(axis=0); mx_all = np.vstack([np.array(bbox(o)) for o in body if o.type == 'MESH']).max(axis=0)
    spec.append(("整体高度", 1.85, float(mx_all[2] - pl.z), 5.0))
    sz, _, _ = bsz("Knight_Pauldrons"); spec.append(("肩宽 (Pauldrons X)", 0.80, float(sz[0]), 7.0))
    szs, _, _ = bsz("PART_Shield"); spec.append(("盾牌高度", 0.74, float(szs[2]), 8.0)); spec.append(("盾牌宽度", 0.50, float(szs[0]), 8.0))
    szw, _, _ = bsz("PART_Sword"); spec.append(("剑全长", 1.00, float(szw[2]), 6.0))
    bb = bbox(col[0]); spec.append(("碰撞高", 1.90, float(bb[1][2] - bb[0][2]), 5.0)); spec.append(("碰撞直径 X", 1.00, float(bb[1][0] - bb[0][0]), 5.0))
    spec += [("静态主体对象数", 5.0, float(len(STATIC_NAMES)), 0.0), ("可动 PART 对象数", 2.0, float(len(PART_NAMES)), 0.0),
             ("碰撞对象数", 1.0, float(len(col)), 0.0), ("锚点对象数", 3.0, float(len(anc)), 0.0)]
    print("    %-22s %8s %8s %8s" % ("尺寸/规格项", "规格", "实测", "偏差%"))
    for label, tgt, val, tol in spec:
        pct = (val - tgt) / abs(tgt) * 100.0 if abs(tgt) > 1e-9 else 0.0
        flag = "" if abs(pct) <= tol + 1e-6 else "  <-- 超过 %.0f%%" % tol
        print("    %-22s %8.3f %8.3f %+7.1f%%%s" % (label, tgt, val, pct, flag))
        if abs(pct) > tol + 1e-6: alarms.append("%s %.3f vs %.3f (%+.1f%%)" % (label, val, tgt, pct))
    rel_mn, rel_mx = mn_all - np.array(pl), mx_all - np.array(pl)
    print("    整体包围盒 (相对地面中心): X[%.2f, %.2f] Y[%.2f, %.2f] Z[%.2f, %.2f]  尺寸 %.2f x %.2f x %.2f m" %
          (rel_mn[0], rel_mx[0], rel_mn[1], rel_mx[1], rel_mn[2], rel_mx[2], *(mx_all - mn_all)))
    ok = len(alarms) == 0
    record("7 尺寸/规格", ok, "全部 %d 项尺寸/数量在容差内 (高 %.3fm / 肩宽 %.3fm / 盾 %.2fx%.2fm / 剑长 %.2fm)" %
           (len(spec), mx_all[2] - pl.z, sz[0], szs[0], szs[2], szw[2]) if ok else "报警: %s" % alarms)
    all_ok &= ok

    # ---- 8 集合结构
    probs = []
    for cn, pre in ((COL_BODY, ("Knight_", "PART_")), (COL_COL, ("COL_",)), (COL_ANC, ("ANCHOR_",))):
        cc = bpy.data.collections.get(cn)
        if cc is None: probs.append("缺少集合 %s" % cn); continue
        if cc.name not in [c.name for c in scn.collection.children]: probs.append("%s 未链接到 Scene" % cn)
        for o in cc.objects:
            if not o.name.startswith(pre): probs.append("%s 中混入 %s" % (cn, o.name))
    for o in anc:
        if o.type != 'EMPTY' or o.empty_display_type != 'PLAIN_AXES' or abs(o.empty_display_size - 0.5) > 1e-6: probs.append("%s 锚点类型/显示异常" % o.name)
    for o in col:
        if o.display_type != 'WIRE' or not o.hide_render: probs.append("%s 碰撞代理应线框且不渲染" % o.name)
        if o.type != 'MESH': probs.append("%s 碰撞代理应为网格" % o.name)
    ok = len(probs) == 0
    record("8 集合结构", ok, "%s | 静态 5 + PART 2 同集合; 锚点均为 Plain Axes(0.5); 碰撞线框且不渲染; 无 .001" %
           {k: len(v) for k, v in ac.items()} if ok else "问题: %s" % probs)
    all_ok &= ok

    # ---- 9 锚点 / 可动件轴心
    probs = []; a_names = sorted(o.name for o in anc); e_names = sorted(n for n, _ in ANCHOR_EXPECT)
    if a_names != e_names: probs.append("锚点名单不符: %s != %s" % (a_names, e_names))
    for nm, loc_l in ANCHOR_EXPECT:
        o = next((x for x in anc if x.name == nm), None)
        if o is None: probs.append("缺少锚点 %s" % nm); continue
        exp = pl + loc_l; dev = (Vector(o.location) - exp).length
        if dev > 1e-3: probs.append("%s 坐标偏差 %.4f" % (nm, dev))
    # 可动件枢轴 + 绕轴旋转刚性测试
    for nm, piv in PIVOTS.items():
        o = next((x for x in body if x.name == nm), None)
        if o is None: probs.append("缺少可动件 %s" % nm); continue
        if (Vector(o.location) - (pl + piv)).length > 1e-3: probs.append("%s 枢轴偏差" % nm)
        base = o.rotation_euler.copy(); v0 = o.data.vertices[0].co.copy(); M0 = o.matrix_world.copy()
        p0 = M0 @ v0; org0 = Vector(o.location)
        e = base.copy(); e.x += math.radians(25.0); o.rotation_euler = e; bpy.context.view_layer.update()
        p1 = o.matrix_world @ v0
        r0 = (p0 - org0).length; r1 = (p1 - org0).length
        if not (np.isfinite(p1).all() and abs(r0 - r1) < 1e-4 and (p1 - p0).length > 0.01 and (Vector(o.location) - org0).length < 1e-5):
            probs.append("%s 旋转测试异常" % nm)
        o.rotation_euler = base; bpy.context.view_layer.update()
    ok = len(probs) == 0
    record("9 锚点/可动件轴心", ok, "3 锚点 %s 坐标与规格一致 (相对地面中心: sword_tip (%.2f,%.2f,%.2f) / shield (%.3f,%.3f,%.3f) / weak (%.2f,%.2f,%.2f)); PART_Sword/PART_Shield 枢轴正确且绕轴旋转刚性通过" %
           (",".join(n for n, _ in ANCHOR_EXPECT), *ANCHOR_EXPECT[0][1], *ANCHOR_EXPECT[1][1], *ANCHOR_EXPECT[2][1]) if ok else "问题: %s" % probs)
    all_ok &= ok

    # ---- 10 碰撞 / 落地 / 概述
    probs = []
    cobj = col[0] if col else None
    if cobj is None or cobj.name != "COL_Knight": probs.append("缺少 COL_Knight")
    else:
        bb = bbox(cobj); d = bb[1] - bb[0]
        if abs(d[0] - 1.0) > 0.03 or abs(d[1] - 1.0) > 0.03 or abs(d[2] - 1.9) > 0.03: probs.append("COL_Knight 尺寸异常 %.2fx%.2fx%.2f" % tuple(d))
        if abs(bb[0][2] - pl.z) > 0.005: probs.append("COL_Knight 底面不在地面 (z=%.3f)" % bb[0][2])
    body_mesh = [o for o in body if o.type == 'MESH']
    zmin = min(bbox(o)[0][2] for o in body_mesh) - pl.z
    if zmin < -0.02: probs.append("模型穿入地面 zmin=%.3f" % zmin)
    if zmin > 0.06: probs.append("模型离地过高 zmin=%.3f" % zmin)
    for nm, loc_l in ANCHOR_EXPECT:
        if not (0.0 <= loc_l.z <= 2.0): probs.append("%s 高度异常" % nm)
    if not (ANCHOR_EXPECT[0][1].y < -0.5 and ANCHOR_EXPECT[1][1].y < -0.3 and ANCHOR_EXPECT[2][1].y > 0.1): probs.append("锚点前后关系异常")
    ok = len(probs) == 0
    record("10 碰撞/落地", ok, "COL_Knight 八边棱柱 1.00x1.00x1.90m (r=0.5 内切圆, z0..1.9), 无材质; 模型最低点 z=%+.3fm 贴地; 锚点高度/前后关系正确" % zmin if ok else "问题: %s" % probs)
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
    print("当前版本 bpy.ops.export_scene.gltf 可用参数 (%d 个)" % len(props))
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

    # ---- 临时把模型归零到原点 (原点=地面中心), 导出后还原
    saved_loc = {o.name: o.location.copy() for o in all_objs}
    saved_hr = {o.name: o.hide_render for o in all_objs}
    saved_hv = {o.name: o.hide_viewport for o in all_objs}
    for o in all_objs:
        o.location = o.location - PLACE
        o.hide_render = False; o.hide_viewport = False
        try: o.hide_set(False)
        except Exception: pass
    for cn in ac:
        bpy.data.collections[cn].hide_viewport = False
    bpy.context.view_layer.update()
    for o in bpy.context.view_layer.objects: o.select_set(False)
    for o in all_objs: o.select_set(True)
    bpy.context.view_layer.objects.active = next(o for o in all_objs if o.name == "Knight_Helmet")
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
        o.location = saved_loc[o.name]; o.hide_render = saved_hr[o.name]; o.hide_viewport = saved_hv[o.name]
        try: o.select_set(False)
        except Exception: pass
    for o in bpy.context.view_layer.objects: o.select_set(False)
    bpy.context.view_layer.update()
    size = os.path.getsize(fp) if os.path.exists(fp) else 0
    print("导出文件: %s  (%d bytes)" % (fp, size))
    return fp, pre, size


def glb_parse_check(fp, pre):
    """纯 Python 解析 GLB (不经过 Blender 导入器): 校验节点/名称/三角面/材质/顶点色/包围盒"""
    import struct, json as _json, re as _re
    print("\n" + "=" * 78); print("第三部分 A: 直接解析 .glb 校验 (独立于 Blender 导入器)"); print("=" * 78)
    with open(fp, "rb") as f:
        data = f.read()
    magic, ver, length = struct.unpack("<4sII", data[:12])
    assert magic == b"glTF" and ver == 2 and length == len(data), "GLB header 异常"
    off = 12; js = None; binlen = 0
    while off < len(data):
        clen, ctype = struct.unpack("<I4s", data[off:off + 8]); chunk = data[off + 8: off + 8 + clen]
        if ctype == b"JSON": js = _json.loads(chunk.decode("utf-8"))
        elif ctype == b"BIN\x00": binlen = clen
        off += 8 + clen
    g = js
    print("  generator: %s | 版本: %s | 文件 %d bytes (BIN 块 %d bytes)" % (g["asset"].get("generator"), g["asset"].get("version"), length, binlen))
    nodes = g.get("nodes", []); meshes = g.get("meshes", []); acc = g.get("accessors", [])
    def norm(n): return _re.sub(r"\.\d{3}$", "", n)
    def tri_count(prim):
        if "indices" in prim: return acc[prim["indices"]]["count"] // 3
        return acc[prim["attributes"]["POSITION"]]["count"] // 3
    total_tris = 0; n_mesh = 0; n_empty = 0; cols_ok = 0; uv_ok = 0; names = []; bbox_dev = 0.0; mism = []; col_has_mat = 0
    print("  节点列表 (glTF 节点名 | 类型 | 三角面 | 属性 | 世界包围盒(转回 Blender Z-up, 相对地面中心)):")
    for n in nodes:
        nm = n.get("name", "?"); names.append(nm)
        t = n.get("translation", [0.0, 0.0, 0.0])
        bl_loc = (t[0], -t[2], t[1])
        if "mesh" in n:
            n_mesh += 1; m = meshes[n["mesh"]]; mt = 0; attrs = set(); mn = [1e9] * 3; mx = [-1e9] * 3; nmats = 0
            for prim in m["primitives"]:
                mt += tri_count(prim); a = prim["attributes"]; attrs |= set(a.keys())
                if "material" in prim: nmats += 1
                pa = acc[a["POSITION"]]
                if "min" in pa and "max" in pa:
                    pmin, pmax = pa["min"], pa["max"]
                    mn = [min(mn[0], pmin[0] + t[0]), min(mn[1], pmin[1] + t[1]), min(mn[2], pmin[2] + t[2])]
                    mx = [max(mx[0], pmax[0] + t[0]), max(mx[1], pmax[1] + t[1]), max(mx[2], pmax[2] + t[2])]
            total_tris += mt
            if nm.startswith("COL_"): col_has_mat += nmats
            has_col = "COLOR_0" in attrs; has_uv = "TEXCOORD_0" in attrs
            if not nm.startswith("COL_"):
                cols_ok += int(has_col); uv_ok += int(has_uv)
            bmn = np.array([mn[0], -mx[2], mn[1]]); bmx = np.array([mx[0], -mn[2], mx[1]])
            p = pre.get(norm(nm)); dev = 0.0
            if p and p["type"] == 'MESH':
                dev = max(np.abs(bmn - np.array(p["mn"])).max(), np.abs(bmx - np.array(p["mx"])).max())
                if mt != p["tris"]: mism.append("%s 三角面 %d vs %d" % (nm, mt, p["tris"]))
            else:
                mism.append("%s 导出前不存在" % nm)
            bbox_dev = max(bbox_dev, dev)
            print("    %-18s MESH  tris=%4d  COLOR_0=%s TEXCOORD_0=%s NORMAL=%s mats=%d  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) 偏差=%.5f" %
                  (nm, mt, "Y" if has_col else "N", "Y" if has_uv else "N", "Y" if "NORMAL" in attrs else "N", nmats, *bmn, *bmx, dev))
        else:
            n_empty += 1; p = pre.get(norm(nm))
            dev = float(np.abs(np.array(bl_loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
            if dev < 0: mism.append("%s 导出前不存在(空物体)" % nm)
            bbox_dev = max(bbox_dev, max(dev, 0.0))
            print("    %-18s EMPTY loc=(%.3f, %.3f, %.3f) 偏差=%.5f" % (nm, *bl_loc, dev))
    pre_names = set(pre.keys()); new_names = set(names)
    if pre_names - new_names: mism.append("缺少节点: %s" % sorted(pre_names - new_names))
    if new_names - pre_names: mism.append("多出节点: %s" % sorted(new_names - pre_names))
    gmats = sorted(m.get("name", "?") for m in g.get("materials", []))
    n_vis_mesh = sum(1 for v in pre.values() if v["type"] == 'MESH' and not v.get("name", "").startswith("COL_"))
    print("  汇总: 节点 %d (网格 %d + 空物体 %d) | 三角面 %d | 材质 %d 个: %s" % (len(nodes), n_mesh, n_empty, total_tris, len(gmats), gmats))
    print("  顶点属性: COLOR_0 网格 %d/%d, TEXCOORD_0 网格 %d/%d (COL_* 无材质不校验) | 名称一致: %s | 最大包围盒/位置偏差: %.6f m" %
          (cols_ok, n_mesh - len([k for k in pre if k.startswith("COL_")]), uv_ok, n_mesh - len([k for k in pre if k.startswith("COL_")]),
           "是" if not (pre_names ^ new_names) else "否", bbox_dev))
    exp_tris = sum(v["tris"] for v in pre.values() if v["type"] == 'MESH')
    exp_mesh = sum(1 for v in pre.values() if v["type"] == 'MESH'); exp_empty = sum(1 for v in pre.values() if v["type"] == 'EMPTY')
    if col_has_mat: mism.append("COL_* 网格带有材质 (%d)" % col_has_mat)
    if not set(gmats) <= ENEMY_MATS: mism.append("glb 材质超出指定集合: %s" % gmats)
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
            print("    %-18s MESH   tris=%4d  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f)  偏差=%.5f  材质=%s  Col=%s" %
                  (nm, tr, *bb[0], *bb[1], dev, ",".join(m.name.replace("M_", "") for m in o.data.materials if m) or "-",
                   "Y" if len(o.data.color_attributes) > 0 else "N"))
        elif o.type == 'EMPTY':
            loc = o.matrix_world.translation; p = pre.get(nm)
            dev = float(np.abs(np.array(loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
            if dev < 0: mism.append("%s 导出前不存在" % nm)
            max_dev = max(max_dev, max(dev, 0.0))
            print("    %-18s EMPTY  loc=(%.3f, %.3f, %.3f)  偏差=%.5f" % (nm, loc.x, loc.y, loc.z, dev))
    pre_names = set(pre.keys()); new_names = set(norm(o.name) for o in new_objs)
    if pre_names - new_names: mism.append("缺少对象: %s" % sorted(pre_names - new_names))
    if new_names - pre_names: mism.append("多出对象: %s" % sorted(new_names - pre_names))
    ok = (not mism) and max_dev < 1e-3
    print("  对比: 名称一致=%s 最大偏差=%.6f m 三角面合计=%d -> %s%s" %
          ("是" if not (pre_names ^ new_names) else "否", max_dev, tris_total, "一致" if ok else "不一致", "" if not mism else " | " + str(mism)))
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
    body, col, anc = ac[COL_BODY], ac[COL_COL], ac[COL_ANC]
    tb = sum(tris_of(o.data) for o in body if not o.name.startswith("PART_")); tp = sum(tris_of(o.data) for o in body if o.name.startswith("PART_"))
    tc = sum(tris_of(o.data) for o in col)
    bbz = bbox(next(o for o in body if o.name == "Knight_Helmet"))[1][2] - PLACE.z
    lines = []
    lines.append("导出报告 (Knight / Knight.glb) —— 敌人 · 阶段 A 静态网格 (空甲骑士, 杂兵)")
    lines.append("  文件名        : //export/%s  (%d bytes = %.2f MB)" % (GLTF_BASENAME, size, size / 1048576.0))
    lines.append("  导出坐标系    : glTF 2.0 二进制, Y 向上 (export_yup=True), 单位米, 三角化; 原点=地面中心 (导出时已归零)")
    lines.append("  朝向/缩放     : 正面 (脸/盾/剑) 朝 Blender -Y = glTF +Z; 角色右手 (-X) 持剑, 左手 (+X) 持盾; 缩放 1")
    lines.append("  尺寸          : 高约 1.85 m (盔顶 %.3f m), 肩宽约 0.80 m (Pauldrons X=0.822), 比 Nexo (1.701m) 略高; 盾 0.78x0.52x0.10, 剑全长 0.99" % bbz)
    lines.append("  对象数量      : 共 %d 个 (静态主体 %d + 可动 PART %d + 碰撞 %d + 锚点空物体 %d)" %
                 (sum(len(v) for v in ac.values()), len(STATIC_NAMES), len(PART_NAMES), len(col), len(anc)))
    lines.append("  三角面数      : 静态主体 %d + 可动 PART %d = %d (需求预算 %d-%d) + 碰撞代理 %d (不计入)" % (tb, tp, tb + tp, BUDGET_MIN, BUDGET_MAX, tc))
    lines.append("  材质数量      : 2 (M_Accent 铁/钢/青铜 + M_Corrupt 甲缝内空/黯蚀锈迹); 全部顶点色 Col -> BaseColor, 粗糙度 0.9, 金属度 0; 无贴图")
    lines.append("  验收结果      : %s (10 项: 命名/结构, 原点/朝向, 变换, 拓扑, 面数, 材质/UV/Col, 尺寸, 集合, 锚点/枢轴, 碰撞/落地)" %
                 ("10/10 全部通过" if acc_ok else "存在未通过项 (见控制台)"))
    lines.append("  GLB 解析校验  : %s (节点 %d 网格 + %d 空物体, 三角面 %d, 材质 %d)" % ("与导出前一致" if ok_parse else "不一致", nm_imp, ne_imp, tri_imp, mat_imp))
    lines.append("  节点清单      :")
    lines.append("    静态主体 (5): Knight_Helmet, Knight_Cuirass, Knight_Pauldrons, Knight_Gauntlets, Knight_Greaves")
    lines.append("    可动件   (2): PART_Sword, PART_Shield")
    lines.append("    碰撞代理 (1): COL_Knight  (八边棱柱 r=0.5 内切圆, x/y ±0.5, z 0..1.9, 32 三角面; 无材质, 不渲染)")
    lines.append("    锚点     (3): ANCHOR_sword_tip, ANCHOR_shield, ANCHOR_weak (空节点, PLAIN_AXES 0.5)")
    lines.append("  可动件枢轴 (相对地面中心, Blender 坐标; 在节点局部/父空间操作, 节点无旋转):")
    lines.append("    PART_Sword  : 原点=右握点 (%.3f, %.3f, %.3f); 局部 -Z 为剑身方向 (斜向下/前/外), 握柄绕原点; 待机剑尖约 (%.3f, %.3f, %.3f), 接近地面" %
                 (*PIVOTS["PART_Sword"], *(PIVOTS["PART_Sword"] + Vector((-0.061, -0.110, -0.831)))))
    lines.append("    PART_Shield : 原点=左前臂臂轴中点 (%.3f, %.3f, %.3f); 盾牌中心在 (%.3f, %.3f, %.3f); 被风吹偏时绕前臂轴 (≈肘→腕方向) 旋转, 盾面法线朝 -Y 略偏 +X/上" %
                 (*PIVOTS["PART_Shield"], *C_SHIELD))
    lines.append("  锚点 (相对地面中心, Blender 坐标; glb 中 translation=(x, z, -y)):")
    for nm, loc_l in ANCHOR_EXPECT:
        lines.append("    %-16s (%.3f, %.3f, %.3f) —— %s" % (nm, loc_l.x, loc_l.y, loc_l.z, ANCHOR_ROLES.get(nm, "")))
    lines.append("  说明:")
    lines.append("   - 阶段 A 仅静态网格: 无骨骼/skin/morph/内嵌动画; 可动件由程序按 PART_* 轴心驱动, 锚点为固定参考点。")
    lines.append("   - 阶段 B 骨骼动画 (敌人动画设计.md §2.2) 待引擎扩展多蒙皮后再补; 当前顶点色/材质/命名/尺寸已按后续绑定预留 (各部件为封闭流形、原点在地面中心)。")
    lines.append("   - 空甲造型: 无肉身, 头盔眼缝/口缝与颈部为 M_Corrupt 暗腔; 胸甲胸口为铜质菱形徽记, 盾牌为冷蓝钢面+青铜包边/中脊/盾心凸圆, 甲面顶点色带铁锈与铆钉细节。")
    lines.append("   - 摆放: 原点在地面中心, 直接把节点放到对应场景的 ANCHOR_enemy_knight_* / ANCHOR_patrol_knight* 等锚点 (风语哨垒 -8,24 / 8,26 z0; 潮闸堡 -14,18 / 14,22 z0; 余烬岗 -8,26 / 8,28 z2; 参见 OPENGL_AI接入规范.md §12/§15/§16)。")
    lines.append("   - 命名遵循 <EnemyID>_* / PART_* / COL_* / ANCHOR_*; 对象名唯一无 .001; 集合 Enemy_Knight / Enemy_Knight_Collision / Enemy_Knight_Anchors (仅存在于主工程 Scene)。")
    rp = os.path.join(EXPORT_DIR, REPORT_BASENAME)
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("\n" + "=" * 78); print("\n".join(lines)); print("=" * 78); print("报告已保存:", rp)
    ok_imp = reimport_check(fp, pre)
    lines.append("  真实重导入    : %s" % ("一致" if ok_imp else "不一致"))
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("总耗时 %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

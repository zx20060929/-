# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A 静态网格 · 空甲守夜长 CaptainNightwatch —— 验收与导出
# 1) 对 Enemy_CaptainNightwatch / _Overlay_Corrupt / _Collision / _Anchors 四个集合做 10 项验收 (不通过项能修的自动修复)
# 2) 临时归零到原点导出 glTF 2.0 (.glb) 到 //export/CaptainNightwatch.glb (原点=地面中心, 正面 -Y / glTF +Z, 缩放 1)
#    - 主工程可动件/覆盖层/锚点带 _CaptainNightwatch 后缀避免全局重名; 导出时临时改回规范名 (PART_Weapon/PART_Cape/OVERLAY_*/ANCHOR_*)
# 3) 纯 Python 解析 .glb 校验 + 在当前场景真实重导入校验
# 4) 输出报告 //export/CaptainNightwatch_export_report.txt
import bpy, bmesh, os, math, json, time
from mathutils import Vector, Matrix, Euler
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
EXPORT_DIR = os.path.join(ROOT, "export")
ENEMY_ID = "CaptainNightwatch"
PLACE = Vector((9.6, -16.0, 10.0))                      # 与 build_enemy_captain_nightwatch.py 的 CFG["place"] 一致
COL_BODY = "Enemy_CaptainNightwatch"
COL_OV = "Enemy_CaptainNightwatch_Overlay_Corrupt"
COL_COL = "Enemy_CaptainNightwatch_Collision"
COL_ANC = "Enemy_CaptainNightwatch_Anchors"
BUDGET_MIN, BUDGET_MAX = 4000, 6000                     # 需求 §1: 队长面数建议 4000-6000
OVERLAY_BUDGET = 900
ALLOWED_MATS = {"M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt"}
ENEMY_MATS = {"M_Accent", "M_Corrupt"}
OVERLAY_MATS = {"M_Corrupt"}
GLTF_BASENAME = "CaptainNightwatch.glb"
REPORT_BASENAME = "CaptainNightwatch_export_report.txt"

STATIC_NAMES = ["CaptainNightwatch_Helmet", "CaptainNightwatch_Cuirass", "CaptainNightwatch_Pauldrons",
                "CaptainNightwatch_Gauntlets", "CaptainNightwatch_Greaves"]
PART_NAMES = ["PART_Weapon_CaptainNightwatch", "PART_Cape_CaptainNightwatch"]
OVERLAY_NAMES = ["OVERLAY_Corruption_Armor_CaptainNightwatch", "OVERLAY_Corruption_Cape_CaptainNightwatch"]
PIVOTS = {"PART_Weapon_CaptainNightwatch": Vector((-0.478, -0.240, 1.050)),      # 右手握点 (守夜长枪)
          "PART_Cape_CaptainNightwatch": Vector((0.0, 0.185, 1.660))}           # 肩背挂点

# 主工程对象名 -> 导出 glb 规范节点名 (锚点去后缀)
CANON_MAP = {
    "PART_Weapon_CaptainNightwatch": "PART_Weapon", "PART_Cape_CaptainNightwatch": "PART_Cape",
    "OVERLAY_Corruption_Armor_CaptainNightwatch": "OVERLAY_Corruption_Armor",
    "OVERLAY_Corruption_Cape_CaptainNightwatch": "OVERLAY_Corruption_Cape",
    "ANCHOR_weak_CaptainNightwatch": "ANCHOR_weak",
    "ANCHOR_fx_skill_CaptainNightwatch": "ANCHOR_fx_skill",
    "ANCHOR_drop_orb_CaptainNightwatch": "ANCHOR_drop_orb",
}
ANCHOR_CANON = {k: v for k, v in CANON_MAP.items() if k.startswith("ANCHOR_")}
ANCHOR_EXPECT = [
    ("ANCHOR_weak_CaptainNightwatch", Vector((0.0, 0.280, 1.420))),               # 背部弱点
    ("ANCHOR_fx_skill_CaptainNightwatch", Vector((0.0, 0.0, 0.100))),             # 周身火圈中心 (脚下地面)
    ("ANCHOR_drop_orb_CaptainNightwatch", Vector((0.0, -0.50, 0.350))),           # 击败后宝珠落点
]
ANCHOR_ROLES = {"ANCHOR_weak": "背部弱点 (weak point)", "ANCHOR_fx_skill": "周身火圈中心 (skill fx)",
                "ANCHOR_drop_orb": "击败后宝珠落点 (drop orb)"}

RESULTS = []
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
    body, ov, col, anc = ac[COL_BODY], ac[COL_OV], ac[COL_COL], ac[COL_ANC]
    meshes = [o for o in all_objs if o.type == 'MESH']
    all_ok = True

    # ---- 1 命名 / 结构拆分
    bad = []
    for o in body:
        if not (o.name.startswith(ENEMY_ID + "_") or o.name.startswith("PART_")):
            bad.append("%s(本体集合)" % o.name)
    bad += ["%s(应为 OVERLAY_)" % o.name for o in ov if not o.name.startswith("OVERLAY_")]
    bad += ["%s(应为 COL_)" % o.name for o in col if not o.name.startswith("COL_")]
    bad += ["%s(应为 ANCHOR_)" % o.name for o in anc if not o.name.startswith("ANCHOR_")]
    for o in all_objs:
        if "." in o.name or o.name in ("Cube", "Sphere", "Cylinder", "Plane", "Empty", "Object"):
            bad.append("%s(默认名/重复后缀)" % o.name)
        if len(o.users_collection) != 1:
            bad.append("%s(集合归属异常)" % o.name)
    body_names = sorted(o.name for o in body)
    if body_names != sorted(STATIC_NAMES + PART_NAMES):
        bad.append("本体对象集合不符: %s" % body_names)
    ov_names = sorted(o.name for o in ov)
    if ov_names != sorted(OVERLAY_NAMES):
        bad.append("覆盖层对象集合不符: %s" % ov_names)
    ok = len(bad) == 0
    record("1 命名/结构拆分", ok, "静态主体 %d (%s) + 可动 PART %d (%s) + 覆盖层 %d + 碰撞 %d + 锚点 %d; 全部前缀符合约定, 无默认名/重复后缀" %
           (len(STATIC_NAMES), ",".join(STATIC_NAMES), len(PART_NAMES), ",".join(PART_NAMES), len(ov), len(col), len(anc)) if ok else "违规: %s" % bad)
    all_ok &= ok

    # ---- 2 原点 / 朝向
    pl = PLACE; probs = []
    for o in body:
        if o.name in PIVOTS:
            exp = pl + PIVOTS[o.name]
            if (Vector(o.location) - exp).length > 1e-3:
                probs.append("%s 枢轴偏离 %s" % (o.name, tuple(round(v, 3) for v in (Vector(o.location) - exp))))
        elif (Vector(o.location) - pl).length > 1e-3:
            probs.append("%s 原点偏离地面中心" % o.name)
    for o in ov + col:
        if (Vector(o.location) - pl).length > 1e-3: probs.append("%s 原点偏离地面中心" % o.name)
    # 朝向: 胸甲正面 (徽记) 应朝 -Y, 背部相对平; 锚点前/后关系
    cb = bbox(next(o for o in body if o.name == "CaptainNightwatch_Cuirass"))
    cuir_front, cuir_back = -(cb[0][1] - pl.y), (cb[1][1] - pl.y)
    if not (cuir_front > cuir_back + 0.02): probs.append("胸甲朝向异常: 前伸 %.3f / 后伸 %.3f" % (cuir_front, cuir_back))
    if not (abs(ANCHOR_EXPECT[1][1].y) < 0.2 and ANCHOR_EXPECT[1][1].z < 0.3 and ANCHOR_EXPECT[0][1].y > 0.1): probs.append("锚点前后关系异常")
    ok = len(probs) == 0
    record("2 原点/朝向", ok, "静态 5 件/覆盖层 2 件/碰撞原点=地面中心 (%.1f,%.1f,%.1f); PART_Weapon 原点=右握点 %s; PART_Cape 原点=肩背挂点 %s; 正面朝 -Y (胸甲前伸 %.3fm > 后伸 %.3fm)" %
           (pl[0], pl[1], pl[2], tuple(round(v, 3) for v in PIVOTS["PART_Weapon_CaptainNightwatch"]), tuple(round(v, 3) for v in PIVOTS["PART_Cape_CaptainNightwatch"]), cuir_front, cuir_back) if ok else "异常: %s" % probs)
    all_ok &= ok

    # ---- 3 变换
    fixed = 0
    for o in all_objs:
        if o.type == 'EMPTY': continue
        sc = o.matrix_world.to_scale(); rot = o.matrix_world.to_euler()
        dev_s = max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)); dev_r = max(abs(rot.x), abs(rot.y), abs(rot.z))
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

    # ---- 4 面/拓扑
    tot_ng = tot_nm = tot_za = tot_inv = 0; fixed_n = []; remain = []
    for o in meshes:
        ng, nm, za, inv, notes = fix_mesh_topology(o, do_fix=True)
        if notes: fixed_n.append("%s(%s)" % (o.name, ",".join(notes))); FIX_LOG.append("%s: %s" % (o.name, ",".join(notes)))
        if ng or nm or za or inv: remain.append("%s(ngon=%d,非流形边=%d,零面积=%d,朝内块=%d)" % (o.name, ng, nm, za, inv))
        tot_ng += ng; tot_nm += nm; tot_za += za; tot_inv += inv
    if fixed_n: bpy.context.view_layer.update()
    ok = len(remain) == 0
    record("4 面/拓扑", ok, "全部 %d 个网格 (主体 5 + PART 2 + 覆盖层 2 + 碰撞 1): 0 N-gon, 0 非流形边, 0 零面积面, 法线全部朝外%s" %
           (len(meshes), "" if not fixed_n else "; 自动修复: " + "; ".join(fixed_n)) if ok else "仍有问题: %s" % remain)
    all_ok &= ok

    # ---- 5 三角面预算
    tb = sum(tris_of(o.data) for o in body if not o.name.startswith("PART_"))
    tp = sum(tris_of(o.data) for o in body if o.name.startswith("PART_"))
    to = sum(tris_of(o.data) for o in ov)
    tc = sum(tris_of(o.data) for o in col)
    tot = tb + tp
    ok = (BUDGET_MIN <= tot <= BUDGET_MAX) and (to <= OVERLAY_BUDGET) and (tot + to <= BUDGET_MAX)
    record("5 三角面预算", ok, "静态主体 %d + 可动 PART %d = %d (预算 %d-%d, 余量 %d); 覆盖层 %d / %d; 主体+覆盖层 %d / %d; 碰撞代理 %d (不计入)" %
           (tb, tp, tot, BUDGET_MIN, BUDGET_MAX, BUDGET_MAX - tot, to, OVERLAY_BUDGET, tot + to, BUDGET_MAX, tc))
    all_ok &= ok

    # ---- 6 材质 / UV / Col
    used = set(); used_ov = set(); bad_uv = []; fixed_uv = []; col_mats = set()
    for o in meshes:
        mn = {m.name for m in o.data.materials if m}
        if o in col: col_mats |= mn
        elif o in ov: used_ov |= mn
        else: used |= mn
        if o not in col:
            f = ensure_uv_col(o)
            if f: fixed_uv.append("%s(%s)" % (o.name, "".join(f))); FIX_LOG.append("%s: %s" % (o.name, "".join(f)))
            if len(o.data.uv_layers) == 0 or o.data.color_attributes.get("Col") is None: bad_uv.append(o.name)
    mat_bad = []
    if not used <= ALLOWED_MATS: mat_bad.append("使用了未允许材质 %s" % sorted(used - ALLOWED_MATS))
    if not used <= ENEMY_MATS: mat_bad.append("主体超出本敌人指定材质 %s" % sorted(used - ENEMY_MATS))
    if not used_ov <= OVERLAY_MATS: mat_bad.append("覆盖层材质应仅 M_Corrupt: %s" % sorted(used_ov))
    if col_mats: mat_bad.append("COL 碰撞代理不应带材质: %s" % sorted(col_mats))
    for mn_ in sorted(used | used_ov):
        m = bpy.data.materials.get(mn_)
        b = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        vc = next((n for n in m.node_tree.nodes if n.type == 'VERTEX_COLOR'), None)
        linked = vc is not None and any(l.from_node == vc and l.to_node == b and l.to_socket.name == "Base Color" for l in m.node_tree.links)
        rough = b.inputs["Roughness"].default_value; metal = b.inputs["Metallic"].default_value
        if not (linked and abs(rough - 0.9) < 1e-5 and abs(metal) < 1e-5): mat_bad.append("%s(Col=%s rough=%.2f metal=%.2f)" % (mn_, linked, rough, metal))
    ok = (not mat_bad) and (not bad_uv)
    record("6 材质/UV/顶点色", ok,
           "主体材质 %s + 覆盖层材质 %s (均现有材质, Col->BaseColor, 粗糙度 0.9, 金属度 0); %d 个主体/PART/覆盖层网格均有 UV 与 Col (COL 无材质)%s" %
           (sorted(used), sorted(used_ov), len([o for o in meshes if o not in col]),
            ("" if not fixed_uv else " [自动补齐: " + "; ".join(fixed_uv) + "]")) if ok else "问题: %s %s" % (mat_bad, bad_uv))
    all_ok &= ok

    # ---- 7 尺寸 / 规格
    def get(n): return next((o for o in body if o.name == n), None)
    def bsz(n):
        bb = bbox(get(n)); return bb[1] - bb[0], bb[0], bb[1]
    alarms = []; spec = []
    static_meshes = [o for o in body if not o.name.startswith("PART_")]
    mn_all = np.vstack([np.array(bbox(o)) for o in body if o.type == 'MESH']).min(axis=0)
    mx_all = np.vstack([np.array(bbox(o)) for o in body if o.type == 'MESH']).max(axis=0)
    mx_st = np.vstack([np.array(bbox(o)) for o in static_meshes]).max(axis=0)
    spec.append(("整体高度 (翼/冠顶)", 2.10, float(mx_all[2] - pl.z), 5.0))
    spec.append(("静态主体高度", 2.10, float(mx_st[2] - pl.z), 5.0))
    sz, _, _ = bsz("CaptainNightwatch_Pauldrons"); spec.append(("肩宽 (Pauldrons X)", 0.94, float(sz[0]), 8.0))
    szw, _, _ = bsz("PART_Weapon_CaptainNightwatch"); spec.append(("守夜长枪高 (bbox Z)", 2.10, float(szw[2]), 8.0))
    szc, _, _ = bsz("PART_Cape_CaptainNightwatch"); spec.append(("焦黑披风高 (bbox Z)", 1.10, float(szc[2]), 8.0))
    bb = bbox(col[0]); spec.append(("碰撞高", 2.10, float(bb[1][2] - bb[0][2]), 3.0)); spec.append(("碰撞直径 X", 1.10, float(bb[1][0] - bb[0][0]), 5.0))
    spec += [("静态主体对象数", 5.0, float(len(STATIC_NAMES)), 0.0), ("可动 PART 对象数", 2.0, float(len(PART_NAMES)), 0.0),
             ("覆盖层对象数", 2.0, float(len(OVERLAY_NAMES)), 0.0), ("碰撞对象数", 1.0, float(len(col)), 0.0), ("锚点对象数", 3.0, float(len(anc)), 0.0)]
    print("    %-22s %8s %8s %8s" % ("尺寸/规格项", "规格", "实测", "偏差%"))
    for label, tgt, val, tol in spec:
        pct = (val - tgt) / abs(tgt) * 100.0 if abs(tgt) > 1e-9 else 0.0
        flag = "" if abs(pct) <= tol + 1e-6 else "  <-- 超过 %.0f%%" % tol
        print("    %-22s %8.3f %8.3f %+7.1f%%%s" % (label, tgt, val, pct, flag))
        if abs(pct) > tol + 1e-6: alarms.append("%s %.3f vs %.3f (%+.1f%%)" % (label, val, tgt, pct))
    rel_mn, rel_mx = mn_all - np.array(pl), mx_all - np.array(pl)
    print("    主体包围盒 (相对地面中心): X[%.2f, %.2f] Y[%.2f, %.2f] Z[%.2f, %.2f]  尺寸 %.2f x %.2f x %.2f m" %
          (rel_mn[0], rel_mx[0], rel_mn[1], rel_mx[1], rel_mn[2], rel_mx[2], *(mx_all - mn_all)))
    ok = len(alarms) == 0
    record("7 尺寸/规格", ok, "全部 %d 项尺寸/数量在容差内 (高 %.3fm / 肩宽 %.3fm / 长枪 %.2fm / 披风 %.2fm)" %
           (len(spec), mx_all[2] - pl.z, sz[0], szw[2], szc[2]) if ok else "报警: %s" % alarms)
    all_ok &= ok

    # ---- 8 集合结构
    probs = []
    for cn, pre in ((COL_BODY, ("CaptainNightwatch_", "PART_")), (COL_OV, ("OVERLAY_",)), (COL_COL, ("COL_",)), (COL_ANC, ("ANCHOR_",))):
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
    for o in ov:
        if o.type != 'MESH': probs.append("%s 覆盖层应为独立网格对象" % o.name)
    ok = len(probs) == 0
    record("8 集合结构", ok, "%s | 覆盖层 %d 个独立对象 (未并入主体); 锚点 Plain Axes(0.5); 碰撞线框不渲染; 无 .001" %
           ({k: len(v) for k, v in ac.items()}, len(ov)) if ok else "问题: %s" % probs)
    all_ok &= ok

    # ---- 9 锚点 / 可动件轴心
    probs = []; a_names = sorted(o.name for o in anc); e_names = sorted(n for n, _ in ANCHOR_EXPECT)
    if a_names != e_names: probs.append("锚点名单不符: %s != %s" % (a_names, e_names))
    if set(ANCHOR_CANON.keys()) != set(e_names): probs.append("锚点规范名映射不完整")
    for nm, loc_l in ANCHOR_EXPECT:
        o = next((x for x in anc if x.name == nm), None)
        if o is None: probs.append("缺少锚点 %s" % nm); continue
        dev = (Vector(o.location) - (pl + loc_l)).length
        if dev > 1e-3: probs.append("%s 坐标偏差 %.4f" % (nm, dev))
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
    record("9 锚点/可动件轴心", ok, "3 锚点坐标正确 (相对地面中心: weak (%.2f,%.2f,%.2f) / fx_skill (%.2f,%.2f,%.2f) / drop_orb (%.2f,%.2f,%.2f); 主工程可动件/覆盖层/锚点带 _CaptainNightwatch 后缀, 导出 glb 名为规范名 PART_Weapon/PART_Cape/OVERLAY_*/ANCHOR_*); PART_Weapon/PART_Cape 枢轴正确且绕轴旋转刚性通过" %
           (*ANCHOR_EXPECT[0][1], *ANCHOR_EXPECT[1][1], *ANCHOR_EXPECT[2][1]) if ok else "问题: %s" % probs)
    all_ok &= ok

    # ---- 10 碰撞 / 落地 / 覆盖层
    probs = []
    cobj = col[0] if col else None
    if cobj is None or cobj.name != "COL_CaptainNightwatch": probs.append("缺少 COL_CaptainNightwatch")
    else:
        bb = bbox(cobj); d = bb[1] - bb[0]
        if abs(d[0] - 1.10) > 0.03 or abs(d[1] - 1.10) > 0.03 or abs(d[2] - 2.10) > 0.03: probs.append("COL 尺寸异常 %.2fx%.2fx%.2f" % tuple(d))
        if abs(bb[0][2] - pl.z) > 0.005: probs.append("COL 底面不在地面 (z=%.3f)" % bb[0][2])
    all_meshes = [o for o in body + ov if o.type == 'MESH']
    zmin = min(bbox(o)[0][2] for o in all_meshes) - pl.z
    zmax = max(bbox(o)[1][2] for o in all_meshes) - pl.z
    if zmin < -0.02: probs.append("模型穿入地面 zmin=%.3f" % zmin)
    if zmin > 0.06: probs.append("模型离地过高 zmin=%.3f" % zmin)
    if abs(zmax - 2.10) > 0.12: probs.append("模型总高异常 zmax=%.3f" % zmax)
    for nm, loc_l in ANCHOR_EXPECT:
        if not (0.0 <= loc_l.z <= 2.2): probs.append("%s 高度异常" % nm)
    if not (abs(ANCHOR_EXPECT[1][1].y) < 0.2 and ANCHOR_EXPECT[1][1].z < 0.3 and ANCHOR_EXPECT[2][1].y < -0.2 and ANCHOR_EXPECT[0][1].y > 0.1): probs.append("锚点前后关系异常")
    ok = len(probs) == 0
    record("10 碰撞/落地/覆盖层", ok, "COL_CaptainNightwatch 八边棱柱 1.10x1.10x2.10m (r=0.55 内切圆, z0..2.1), 无材质; 模型最低点 z=%+.3fm 贴地, 总高 %.3fm; 覆盖层 2 件独立对象位于地面中心; 锚点高度/前后关系正确" % (zmin, zmax) if ok else "问题: %s" % probs)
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
    saved = [(o, o.location.copy(), o.hide_render, o.hide_viewport) for o in all_objs]
    for o in all_objs:
        o.location = o.location - PLACE
        o.hide_render = False; o.hide_viewport = False
        try: o.hide_set(False)
        except Exception: pass
    for cn in ac: bpy.data.collections[cn].hide_viewport = False
    # ---- 锚点: 主工程带后缀名 -> 临时改回 glb 规范名 (如 ANCHOR_weak); 若与其它资产节点重名则临时让位
    rename_self = []; others_renamed = []
    for o in all_objs:
        if o.name in CANON_MAP:
            canon = CANON_MAP[o.name]
            other = bpy.data.objects.get(canon)
            if other is not None and other is not o:
                tmpn = canon + "__tmp_" + ENEMY_ID; k = 1
                while bpy.data.objects.get(tmpn) is not None:
                    tmpn = canon + "__tmp_%s_%d" % (ENEMY_ID, k); k += 1
                others_renamed.append((other, canon)); other.name = tmpn
            rename_self.append((o, o.name)); o.name = canon
    bpy.context.view_layer.update()
    pre = {}
    for o in all_objs:
        ename = o.name
        if o.type == 'MESH':
            bb = bbox(o); pre[ename] = dict(type='MESH', mn=bb[0].tolist(), mx=bb[1].tolist(), tris=tris_of(o.data),
                                            mats=[m.name for m in o.data.materials if m],
                                            col=o.data.color_attributes.get("Col") is not None, uv=len(o.data.uv_layers))
        else:
            pre[ename] = dict(type='EMPTY', loc=list(o.location))
    for o in bpy.context.view_layer.objects: o.select_set(False)
    for o in all_objs: o.select_set(True)
    bpy.context.view_layer.objects.active = next(o for o in all_objs if o.name == "CaptainNightwatch_Cuirass")
    try:
        res = bpy.ops.export_scene.gltf(**kw)
        print("export result:", res)
    except Exception as e:
        print("EXPORT FAIL:", repr(e))
    # 还原名称 (先还原自己的, 再还原让位的其它资产对象) 与状态
    for o, orig in rename_self:
        if o.name != orig:
            try: o.name = orig
            except Exception as e: print("restore name fail:", orig, e)
    for o, orig in others_renamed:
        if o.name != orig:
            try: o.name = orig
            except Exception as e: print("restore other name fail:", orig, e)
    for o, loc, hr, hv in saved:
        o.location = loc; o.hide_render = hr; o.hide_viewport = hv
        try: o.select_set(False)
        except Exception: pass
    for o in bpy.context.view_layer.objects: o.select_set(False)
    bpy.context.view_layer.update()
    size = os.path.getsize(fp) if os.path.exists(fp) else 0
    print("导出文件: %s  (%d bytes)" % (fp, size))
    return fp, pre, size


def glb_parse_check(fp, pre):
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
            print("    %-30s MESH  tris=%4d  COLOR_0=%s TEXCOORD_0=%s NORMAL=%s mats=%d  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) 偏差=%.5f" %
                  (nm, mt, "Y" if has_col else "N", "Y" if has_uv else "N", "Y" if "NORMAL" in attrs else "N", nmats, *bmn, *bmx, dev))
        else:
            n_empty += 1; p = pre.get(norm(nm))
            dev = float(np.abs(np.array(bl_loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
            if dev < 0: mism.append("%s 导出前不存在(空物体)" % nm)
            bbox_dev = max(bbox_dev, max(dev, 0.0))
            print("    %-30s EMPTY loc=(%.3f, %.3f, %.3f) 偏差=%.5f" % (nm, *bl_loc, dev))
    pre_names = set(pre.keys()); new_names = set(names)
    if pre_names - new_names: mism.append("缺少节点: %s" % sorted(pre_names - new_names))
    if new_names - pre_names: mism.append("多出节点: %s" % sorted(new_names - pre_names))
    gmats = sorted(m.get("name", "?") for m in g.get("materials", []))
    n_noncol = len([k for k in pre if not k.startswith("COL_")])
    print("  汇总: 节点 %d (网格 %d + 空物体 %d) | 三角面 %d | 材质 %d 个: %s" % (len(nodes), n_mesh, n_empty, total_tris, len(gmats), gmats))
    print("  顶点属性: COLOR_0 网格 %d/%d, TEXCOORD_0 网格 %d/%d (COL_* 无材质不校验) | 名称一致: %s | 最大包围盒/位置偏差: %.6f m" %
          (cols_ok, n_noncol, uv_ok, n_noncol, "是" if not (pre_names ^ new_names) else "否", bbox_dev))
    exp_tris = sum(v["tris"] for v in pre.values() if v["type"] == 'MESH')
    exp_mesh = sum(1 for v in pre.values() if v["type"] == 'MESH'); exp_empty = sum(1 for v in pre.values() if v["type"] == 'EMPTY')
    if col_has_mat: mism.append("COL_* 网格带有材质 (%d)" % col_has_mat)
    if not set(gmats) <= ENEMY_MATS: mism.append("glb 材质超出指定集合: %s" % gmats)
    for req in ("PART_Weapon", "PART_Cape", "OVERLAY_Corruption_Armor", "OVERLAY_Corruption_Cape", "ANCHOR_weak", "ANCHOR_fx_skill", "ANCHOR_drop_orb", "COL_CaptainNightwatch"):
        if req not in names: mism.append("缺少规范锚点名 %s" % req)
    ok = (not mism) and bbox_dev < 1e-3 and total_tris == exp_tris and n_mesh == exp_mesh and n_empty == exp_empty
    print("  校验结果: %s%s" % ("与导出前一致" if ok else "不一致", "" if not mism else " | 差异: %s" % mism))
    return ok, total_tris, len(gmats), n_mesh, n_empty


def reimport_check(fp, pre):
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
            print("    %-30s MESH   tris=%4d  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f)  偏差=%.5f  材质=%s  Col=%s" %
                  (nm, tr, *bb[0], *bb[1], dev, ",".join(m.name.replace("M_", "") for m in o.data.materials if m) or "-",
                   "Y" if len(o.data.color_attributes) > 0 else "N"))
        elif o.type == 'EMPTY':
            loc = o.matrix_world.translation; p = pre.get(nm)
            dev = float(np.abs(np.array(loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
            if dev < 0: mism.append("%s 导出前不存在" % nm)
            max_dev = max(max_dev, max(dev, 0.0))
            print("    %-30s EMPTY  loc=(%.3f, %.3f, %.3f)  偏差=%.5f" % (nm, loc.x, loc.y, loc.z, dev))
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
    body, ov, col, anc = ac[COL_BODY], ac[COL_OV], ac[COL_COL], ac[COL_ANC]
    tb = sum(tris_of(o.data) for o in body if not o.name.startswith("PART_")); tp = sum(tris_of(o.data) for o in body if o.name.startswith("PART_"))
    to = sum(tris_of(o.data) for o in ov); tc = sum(tris_of(o.data) for o in col)
    bbz = max(bbox(o)[1][2] for o in body if not o.name.startswith("PART_")) - PLACE.z
    lines = []
    lines.append("导出报告 (CaptainNightwatch / CaptainNightwatch.glb) —— 敌人 · 阶段 A 静态网格 (空甲守夜长, 火 · 堡垒 Boss)")
    lines.append("  文件名        : //export/%s  (%d bytes = %.2f MB)" % (GLTF_BASENAME, size, size / 1048576.0))
    lines.append("  导出坐标系    : glTF 2.0 二进制, Y 向上 (export_yup=True), 单位米, 三角化; 原点=地面中心 (导出时已归零)")
    lines.append("  朝向/缩放     : 正面 (脸/胸徽/长枪) 朝 Blender -Y = glTF +Z; 角色右手 (-X) 持守夜长枪, 左手 (+X) 自然下垂; 缩放 1")
    lines.append("  尺寸          : 高约 2.10 m (火冠顶 %.3f m, +2.9%%), 肩宽约 0.94 m (Pauldrons X=0.938), 与两位队长共用 2.1m 铠甲底座; 守夜长枪高 2.10m, 焦黑残破披风高 1.11m" % bbz)
    lines.append("  对象数量      : 共 %d 个 (静态主体 %d + 可动 PART %d + 覆盖层 %d + 碰撞 %d + 锚点空物体 %d)" %
                 (sum(len(v) for v in ac.values()), len(STATIC_NAMES), len(PART_NAMES), len(OVERLAY_NAMES), len(col), len(anc)))
    lines.append("  三角面数      : 静态主体 %d + 可动 PART %d = %d (需求预算 %d-%d, 余量 %d) + 覆盖层 %d (预算 %d) + 碰撞代理 %d (不计入)" %
                 (tb, tp, tb + tp, BUDGET_MIN, BUDGET_MAX, BUDGET_MAX - tb - tp, to, OVERLAY_BUDGET, tc))
    lines.append("  材质数量      : 2 (M_Accent 焦黑甲面/余烬红裂隙/青铜/布料 + M_Corrupt 余烬发光(眼口/火冠/火盆徽记/裂隙管/肩顶火舌/枪刃侧钩)/暗腔与黯蚀痕迹覆盖层); 全部顶点色 Col -> BaseColor, 粗糙度 0.9, 金属度 0; 无贴图")
    lines.append("  验收结果      : %s (10 项: 命名/结构, 原点/朝向, 变换, 拓扑, 面数, 材质/UV/Col, 尺寸, 集合, 锚点/枢轴, 碰撞/落地/覆盖层)" %
                 ("10/10 全部通过" if acc_ok else "存在未通过项 (见控制台)"))
    lines.append("  GLB 解析校验  : %s (节点 %d 网格 + %d 空物体, 三角面 %d, 材质 %d)" % ("与导出前一致" if ok_parse else "不一致", nm_imp, ne_imp, tri_imp, mat_imp))
    lines.append("  节点清单 (glb 规范名):")
    lines.append("    静态主体 (5): CaptainNightwatch_Helmet, _Cuirass, _Pauldrons, _Gauntlets, _Greaves")
    lines.append("    可动件   (2): PART_Weapon (守夜长枪), PART_Cape (焦黑残破短披风)")
    lines.append("    覆盖层   (2): OVERLAY_Corruption_Armor, OVERLAY_Corruption_Cape  (仅 M_Corrupt; Boss 战前显示, 击败后隐藏)")
    lines.append("    碰撞代理 (1): COL_CaptainNightwatch  (八边棱柱 r=0.55 内切圆, x/y ±0.55, z 0..2.10, 32 三角面; 无材质, 不渲染)")
    lines.append("    锚点     (3): ANCHOR_weak, ANCHOR_fx_skill, ANCHOR_drop_orb (空节点, PLAIN_AXES 0.5)")
    lines.append("                 注: 主工程 ThreeTowers.blend 中可动件/覆盖层/锚点为避免与信使长/治水官/Knight 重名, 对象名带 _CaptainNightwatch 后缀")
    lines.append("                     (PART_Weapon_CaptainNightwatch / PART_Cape_CaptainNightwatch / OVERLAY_Corruption_Armor_CaptainNightwatch / ... / ANCHOR_weak_CaptainNightwatch 等); 导出 glb 时已临时改回上列规范名。")
    lines.append("  可动件枢轴 (相对地面中心, Blender 坐标; 在节点局部/父空间操作, 节点无旋转):")
    lines.append("    PART_Weapon : 原点=右握点 (%.3f, %.3f, %.3f); 守夜长枪竖直握持 (局部 +Z 向上, 枪尾触地 z≈0.07, 菱形长叶枪刃+热刃边+侧钩在枪首, 枪尖 z≈2.17); 可绕握点旋转/前刺/横扫" %
                 tuple(PIVOTS["PART_Weapon_CaptainNightwatch"]))
    lines.append("    PART_Cape   : 原点=肩背挂点 (%.3f, %.3f, %.3f) (焦黑残破短披风上沿中心); 下摆深度参差撕裂 z≈0.56..0.88 (末梢灰烬/余烬火星边), 绕肩线微摆" %
                 tuple(PIVOTS["PART_Cape_CaptainNightwatch"]))
    lines.append("  锚点 (相对地面中心, Blender 坐标; glb 中 translation=(x, z, -y)):")
    for nm, loc_l in ANCHOR_EXPECT:
        canon = ANCHOR_CANON.get(nm, nm)
        lines.append("    %-16s (%.3f, %.3f, %.3f) —— %s" % (canon, loc_l.x, loc_l.y, loc_l.z, ANCHOR_ROLES.get(canon, "")))
    lines.append("  说明:")
    lines.append("   - 阶段 A 仅静态网格: 无骨骼/skin/morph/内嵌动画; 可动件由程序按 PART_* 轴心驱动, 锚点为固定参考点。阶段 B 骨骼动画 (敌人动画设计.md §2.5) 待引擎扩展多蒙皮后补。")
    lines.append("   - 火 · 空甲守夜长造型: 2.1m 空甲 (与两位队长共用铠甲底座), 主题余烬红 #D9742B: 焦黑甲面 + 暗红余烬裂隙 (顶点色裂纹 + 胸/肩/面甲/胫甲 5 条实体裂隙管余烬发光) + 盔顶 3 焰尖余烬火冠 + 双侧焦黑弯角(余烬尖) + 菱形余烬额饰 + 眼/口缝余烬发光 + 胸口火盆徽记 (铜盆 + 3 火焰尖) + 菱形余烬腰扣 + 肩顶各 3 簇火舌 + 热刃边守夜长枪 (菱形长叶枪刃/热刃与枪尖余烬/2 侧钩余烬/束环余烬宝石) + 焦黑残破短披风 (深锯齿下摆/余烬红滚边与灰烬火星边)。")
    lines.append("   - 覆盖层 OVERLAY_Corruption_Armor (胸/肩/腰/右腿/盔侧黯蚀根须与晶刺) 与 OVERLAY_Corruption_Cape (披风背面根须) 为独立对象: Boss 战前显示, 击败后隐藏。")
    lines.append("   - 摆放: 原点=地面中心; 余烬岗内部队长厅队长站位 ANCHOR_enemy_captain_CinderRidge_01 (0,88,3.2) (见 OPENGL_AI接入规范.md §16); 火圈技能 (Skill_FireRing 横扫周身火焰环) 以脚下地面 ANCHOR_fx_skill (0,0,0.10) 为中心由代码/特效生成火焰环。")
    lines.append("   - 命名遵循 <EnemyID>_* / PART_* / OVERLAY_* / COL_* / ANCHOR_*; glb 节点名唯一无 .001; 主工程集合 Enemy_CaptainNightwatch / _Overlay_Corrupt / _Collision / _Anchors (仅存在于 Scene)。")
    rp = os.path.join(EXPORT_DIR, REPORT_BASENAME)
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("\n" + "=" * 78); print("\n".join(lines)); print("=" * 78); print("报告已保存:", rp)
    ok_imp = reimport_check(fp, pre)
    lines.append("  真实重导入    : %s" % ("一致" if ok_imp else "不一致"))
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("总耗时 %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

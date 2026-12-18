# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A 静态网格 · 灰烬守卫 AshGuard —— 验收与导出
# 1) 对 Enemy_AshGuard / _Overlay_Corrupt / _Collision / _Anchors 四个集合做 10 项验收 (不通过项能修的自动修复)
# 2) 临时归零到原点导出 glTF 2.0 (.glb) 到 //export/AshGuard.glb (原点=地面中心, 正面 -Y / glTF +Z, 缩放 1; PART_* 保留各自枢轴)
#    - 主工程核心锚点名 ANCHOR_weak_AshGuard (避让 Knight 的 ANCHOR_weak) 导出时临时改回规范名 ANCHOR_weak (冲突时对方临时让位)
# 3) 纯 Python 解析 .glb 校验 + 在当前场景真实重导入校验
# 4) 输出报告 //export/AshGuard_export_report.txt
import bpy, bmesh, os, math, json, time, struct
from mathutils import Vector, Matrix, Euler
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
EXPORT_DIR = os.path.join(ROOT, "export")
ENEMY_ID = "AshGuard"
PLACE = Vector((-14.4, -16.0, 10.0))                    # 与 build_enemy_ashguard.py 的 CFG["place"] 一致
COL_BODY = "Enemy_AshGuard"
COL_OV = "Enemy_AshGuard_Overlay_Corrupt"
COL_COL = "Enemy_AshGuard_Collision"
COL_ANC = "Enemy_AshGuard_Anchors"
BUDGET_MIN, BUDGET_MAX = 3000, 5000                     # 需求 §1: 建筑 Boss 面数建议 3000-5000
OVERLAY_BUDGET = 900
ENEMY_MATS = {"M_Corrupt", "M_Accent"}
OVERLAY_MATS = {"M_Corrupt"}
GLTF_BASENAME = "AshGuard.glb"
REPORT_BASENAME = "AshGuard_export_report.txt"

STATIC_NAMES = ["AshGuard_Body"]
PART_NAMES = ["PART_Ember_01", "PART_Ember_02", "PART_Ember_03", "PART_Ember_04"]
OVERLAY_NAMES = ["OVERLAY_AshShield"]
PIVOTS = {"PART_Ember_01": Vector((-0.66, -0.52, 1.60)), "PART_Ember_02": Vector((0.68, -0.44, 1.52)),
          "PART_Ember_03": Vector((-0.20, -0.32, 2.06)), "PART_Ember_04": Vector((0.28, 0.14, 0.86))}
CORE_POS = Vector((0.0, -0.400, 1.420))
SMOKE_POS = Vector((-0.80, -0.84, 1.16))
ANCHOR_WEAK_BLEND = "ANCHOR_weak_AshGuard"
CANON_MAP = {ANCHOR_WEAK_BLEND: "ANCHOR_weak"}
ANCHOR_EXPECT = [(ANCHOR_WEAK_BLEND, CORE_POS), ("ANCHOR_fx_smoke", SMOKE_POS)]
ANCHOR_ROLES = {"ANCHOR_weak": "核心 (胸中余烬灯芯, weak point)", "ANCHOR_fx_smoke": "挥黑雾出手点 (smoke swipe fx)"}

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
        if not (o.name in STATIC_NAMES or o.name.startswith("PART_Ember_")): bad.append("%s(本体集合)" % o.name)
    bad += ["%s(应为 OVERLAY_)" % o.name for o in ov if not o.name.startswith("OVERLAY_")]
    bad += ["%s(应为 COL_)" % o.name for o in col if not o.name.startswith("COL_")]
    bad += ["%s(应为 ANCHOR_)" % o.name for o in anc if not o.name.startswith("ANCHOR_")]
    for o in all_objs:
        if "." in o.name or o.name in ("Cube", "Sphere", "Cylinder", "Plane", "Empty", "Object"):
            bad.append("%s(默认名/重复后缀)" % o.name)
        if len(o.users_collection) != 1: bad.append("%s(集合归属异常)" % o.name)
    if sorted(o.name for o in body) != sorted(STATIC_NAMES + PART_NAMES): bad.append("本体对象集合不符: %s" % sorted(o.name for o in body))
    if sorted(o.name for o in ov) != sorted(OVERLAY_NAMES): bad.append("覆盖层对象不符: %s" % sorted(o.name for o in ov))
    if sorted(o.name for o in col) != ["COL_AshGuard"]: bad.append("碰撞对象不符: %s" % sorted(o.name for o in col))
    if sorted(o.name for o in anc) != sorted(n for n, _ in ANCHOR_EXPECT): bad.append("锚点对象不符: %s" % sorted(o.name for o in anc))
    ok = not bad
    record("1 命名/结构拆分", ok, "静态主体 1 (AshGuard_Body) + 可动 PART 4 (PART_Ember_01..04 余烬火星点) + 覆盖层 1 (OVERLAY_AshShield 黑暗庇护层) + 碰撞 1 + 锚点 2 (ANCHOR_weak_AshGuard 核心 / ANCHOR_fx_smoke); 全部前缀符合约定, 无默认名/重复后缀" if ok else "问题: %s" % bad); all_ok &= ok

    # ---- 2 原点 / 朝向 / PART 枢轴位置
    probs = []; infos = []
    for o in body:
        exp = PLACE if o.name in STATIC_NAMES else PLACE + PIVOTS[o.name]
        d = (o.location - exp).length
        if d > 1e-4: probs.append("%s 位置 %s (期望 %s, 偏差 %.4f)" % (o.name, tuple(round(x, 3) for x in o.location), tuple(round(x, 3) for x in exp), d))
        infos.append("%s @ %s" % (o.name, ("地面中心" if o.name in STATIC_NAMES else "余烬点 (%.2f,%.2f,%.2f)" % tuple(PIVOTS[o.name]))))
    for o in ov + col:
        if (o.location - PLACE).length > 1e-4: probs.append("%s 位置非地面中心" % o.name)
    bmn, bmx = bbox(next(o for o in body if o.name == "AshGuard_Body"))
    ry_min, ry_max = float(bmn[1] - PLACE.y), float(bmx[1] - PLACE.y)
    if not (ry_min < -0.60 and ry_max > 0.55): probs.append("主体前后朝向异常 (局部 Y %.2f..%.2f)" % (ry_min, ry_max))
    ok = not probs
    record("2 原点/朝向", ok, "; ".join(infos) + "; 正面 (眼口余烬缝/胸口灯窗/前探右爪) 朝 -Y, 背后炭披条与烟尾朝 +Y (主体局部 Y %.2f..+%.2f); 覆盖层/碰撞原点=地面中心" % (ry_min, ry_max) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 3 变换
    probs = []
    for o in all_objs:
        sc = o.scale; rt = o.rotation_euler
        if max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)) > 1e-6: probs.append("%s scale=(%.4f,%.4f,%.4f)" % (o.name, sc.x, sc.y, sc.z))
        if max(abs(rt.x), abs(rt.y), abs(rt.z)) > 1e-6: probs.append("%s rot=(%.4f,%.4f,%.4f)" % (o.name, rt.x, rt.y, rt.z))
    ok = not probs
    record("3 变换", ok, "全部 %d 个对象 (网格 %d + 空物体 %d) 缩放=1、旋转=0 (位置保留)" % (len(all_objs), len(meshes), len(anc)) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 4 面/拓扑
    probs = []
    for o in meshes:
        ng, nm_, zr, inv, notes = fix_mesh_topology(o, True)
        if notes: FIX_LOG.extend(["%s: %s" % (o.name, x) for x in notes])
        if ng or nm_ or zr or inv: probs.append("%s N-gon %d 非流形边 %d 零面积 %d 朝内 %d" % (o.name, ng, nm_, zr, inv))
    ok = not probs
    record("4 面/拓扑", ok, "全部 %d 个网格 (主体 1 + PART 4 + 覆盖层 1 + 碰撞 1): 0 N-gon, 0 非流形边, 0 零面积面, 法线全部朝外" % len(meshes) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 5 三角面预算
    tb = sum(tris_of(o.data) for o in body if not o.name.startswith("PART_")); tp = sum(tris_of(o.data) for o in body if o.name.startswith("PART_"))
    to = sum(tris_of(o.data) for o in ov); tc = sum(tris_of(o.data) for o in col)
    main = tb + tp
    ok = (BUDGET_MIN <= main <= BUDGET_MAX) and (to <= OVERLAY_BUDGET)
    record("5 三角面预算", ok, "静态 %d (AshGuard_Body) + PART %d (4 颗余烬火星点各 16) = %d (需求预算 %d-%d, 余量 %d) + 覆盖层 %d (预算 %d) + 碰撞代理 %d (不计入) = 导出 %d" %
           (tb, tp, main, BUDGET_MIN, BUDGET_MAX, BUDGET_MAX - main, to, OVERLAY_BUDGET, tc, main + to + tc) if ok else "超预算: 主体 %d 覆盖层 %d" % (main, to)); all_ok &= ok

    # ---- 6 材质/UV/顶点色
    probs = []; mats_seen = set()
    for o in body:
        fx = ensure_uv_col(o)
        if fx: FIX_LOG.extend(["%s: %s" % (o.name, x) for x in fx])
        obm = [m.name if m else None for m in o.data.materials]
        mats_seen.update(m for m in obm if m)
        if o.name == "AshGuard_Body":
            if set(obm) != {"M_Corrupt", "M_Accent"}: probs.append("%s 材质 %s (应为 M_Corrupt + M_Accent)" % (o.name, obm))
        else:
            if obm != ["M_Accent"]: probs.append("%s 材质 %s (应为 ['M_Accent'])" % (o.name, obm))
        if o.data.color_attributes.get("Col") is None: probs.append("%s 缺 Col" % o.name)
    for o in ov:
        fx = ensure_uv_col(o)
        if fx: FIX_LOG.extend(["%s: %s" % (o.name, x) for x in fx])
        obm = [m.name if m else None for m in o.data.materials]
        if obm != ["M_Corrupt"]: probs.append("%s 覆盖层材质 %s (应为 ['M_Corrupt'])" % (o.name, obm))
        if o.data.color_attributes.get("Col") is None: probs.append("%s 缺 Col" % o.name)
    for o in col:
        if len(o.data.materials) != 0: probs.append("COL 带材质")
    ok = not probs
    record("6 材质/UV/顶点色", ok, "AshGuard_Body: M_Corrupt (焦黑炭躯/灰烬白边) + M_Accent (余烬裂隙/眼口缝/灯芯/爪尖余烬, 顶点色 #8E3C16->#D9742B->#FFB45C/亮芯 #FFD98A); PART_Ember_*: 仅 M_Accent (余烬火星); 覆盖层: 仅 M_Corrupt (黑烟暗幕); 全部网格有 UV 与 Col; COL 无材质" if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 7 尺寸/规格
    def bsz(n):
        o = next(x for x in body if x.name == n); b = bbox(o); return b[1] - b[0]
    szb = bsz("AshGuard_Body")
    allmn = np.min([bbox(o)[0] for o in body + ov], axis=0); allmx = np.max([bbox(o)[1] for o in body + ov], axis=0)
    zb_ = PLACE.z
    overall_h = float(allmx[2] - zb_); overall_w = float(allmx[0] - allmn[0])
    cmin, cmax = bbox(col[0]); ch = float(cmax[2] - cmin[2]); cdx = float(cmax[0] - cmin[0]); cdy = float(cmax[1] - cmin[1])
    spec = [("整体高度 (炭冠/烟幕顶)", 2.30, overall_h, 5.0), ("主体宽 X (含双臂爪)", 1.80, float(szb[0]), 8.0),
            ("含烟幕宽 X", 1.95, overall_w, 10.0), ("碰撞高", 2.40, ch, 3.0), ("碰撞直径 X", 1.60, cdx, 5.0)]
    probs = []
    for label, tgt, val, tol in spec:
        pct = (val - tgt) / abs(tgt) * 100.0
        if abs(pct) > tol + 1e-6: probs.append("%s %.3f (规格 %.2f, %+.1f%%)" % (label, val, tgt, pct))
    ok = not probs
    record("7 尺寸/规格", ok, "全部 %d 项尺寸在容差内 (高 %.3fm / 主体宽 %.3fm / 含烟幕宽 %.3fm / 碰撞 %.2fx%.2fx%.2fm)" % (len(spec), overall_h, float(szb[0]), overall_w, cdx, cdy, ch) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 8 集合结构
    probs = []
    for cn_, exp_n in ((COL_BODY, len(STATIC_NAMES) + len(PART_NAMES)), (COL_OV, len(OVERLAY_NAMES)), (COL_COL, 1), (COL_ANC, len(ANCHOR_EXPECT))):
        c_ = bpy.data.collections.get(cn_)
        if c_ is None: probs.append("缺集合 %s" % cn_); continue
        if len(c_.objects) != exp_n: probs.append("%s 对象数 %d != %d" % (cn_, len(c_.objects), exp_n))
        if c_.name not in [cc.name for cc in scn.collection.children]: probs.append("%s 不在 Scene 根" % cn_)
    for o in all_objs:
        if ".0" in o.name: probs.append("%s 重复后缀" % o.name)
    for o in ov:
        if o.type != 'MESH' or o.parent is not None: probs.append("%s 覆盖层应为独立网格对象" % o.name)
    for o in anc:
        if o.empty_display_type != 'PLAIN_AXES' or abs(o.empty_display_size - 0.5) > 1e-6: probs.append("%s 锚点显示设置异常" % o.name)
    ok = not probs
    record("8 集合结构", ok, "{'Enemy_AshGuard': 5, 'Enemy_AshGuard_Overlay_Corrupt': 1, 'Enemy_AshGuard_Collision': 1, 'Enemy_AshGuard_Anchors': 2} | 覆盖层 OVERLAY_AshShield 为独立网格对象; 锚点 Plain Axes(0.5); 碰撞线框不渲染; 无 .001" if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 9 锚点 / PART 枢轴
    probs = []
    for nm, loc_l in ANCHOR_EXPECT:
        ob = bpy.data.objects.get(nm)
        if ob is None: probs.append("缺锚点 %s" % nm); continue
        rel = ob.location - PLACE
        if (rel - loc_l).length > 1e-4: probs.append("%s 位置 (%.3f,%.3f,%.3f)" % (nm, rel.x, rel.y, rel.z))
    rot_info = []
    for nm in PART_NAMES:
        ob = next((x for x in body if x.name == nm), None)
        if ob is None: probs.append("缺 %s" % nm); continue
        b0 = bbox(ob); r0 = ob.rotation_euler.copy()
        ob.rotation_euler = Euler((0.0, 0.0, math.radians(45.0)), 'XYZ'); bpy.context.view_layer.update(); b1 = bbox(ob)
        delta = float(np.abs(b1[0] - b0[0]).max() + np.abs(b1[1] - b0[1]).max())
        ob.rotation_euler = r0; bpy.context.view_layer.update()
        rot_info.append("%s 原位自转 45° 变化 %.3fm" % (nm, delta))
        if delta < 0.015: probs.append("%s 旋转测试变化过小 %.4f" % (nm, delta))
    ok = not probs
    record("9 锚点/可动件枢轴", ok, "2 锚点坐标正确 (相对地面中心: 核心 ANCHOR_weak_AshGuard (%.3f,%.3f,%.3f) / 出手点 ANCHOR_fx_smoke (%.3f,%.3f,%.3f)); 主工程用 ANCHOR_weak_AshGuard 避让 Knight, 导出 glb 时改规范名 ANCHOR_weak; 4 颗余烬火星点原点=各自位置且自转刚性通过 (%s)" %
           (*ANCHOR_EXPECT[0][1], *ANCHOR_EXPECT[1][1], "; ".join(rot_info)) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 10 碰撞/悬浮/覆盖层
    probs = []
    if abs(cmin[2] - PLACE.z) > 0.005 or abs(ch - 2.40) > 0.03: probs.append("COL z 范围 %.3f..%.3f" % (cmin[2] - PLACE.z, cmax[2] - PLACE.z))
    if abs(cdx - 1.60) > 0.05 or abs(cdy - 1.60) > 0.05: probs.append("COL 宽深 %.2f x %.2f" % (cdx, cdy))
    zmin = float(min(bbox(o)[0][2] for o in body)) - PLACE.z
    if not (0.05 <= zmin <= 0.25): probs.append("模型最低点 z=%+.3f (应半悬浮 0.05~0.25)" % zmin)
    ov_zmax = float(bbox(ov[0])[1][2]) - PLACE.z
    if not (2.25 <= ov_zmax <= 2.42): probs.append("覆盖层顶 %.2f 异常" % ov_zmax)
    if col[0].display_type != 'WIRE' or not col[0].hide_render: probs.append("COL 显示/渲染设置异常")
    ok = not probs
    record("10 碰撞/悬浮/覆盖层", ok, "COL_AshGuard 八边棱柱 1.60x1.60x2.40m (r=0.80 内切圆, z0..2.4), 无材质, 线框不渲染; 模型最低点 z=%+.3fm 半悬浮 (灰烟尾不触地), 总高 %.3fm; 覆盖层 OVERLAY_AshShield 为独立对象 (顶 z=%.2f, 黑烟暗幕不遮眼与胸口灯窗), 点亮四灯后隐藏即可" % (zmin, overall_h, ov_zmax) if ok else "问题: %s" % probs); all_ok &= ok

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
    # ---- 临时归零 + 锚点改规范名 (冲突时让位)
    saved = [(o, o.location.copy(), o.hide_render, o.hide_viewport) for o in all_objs]
    for o in all_objs:
        o.location = o.location - PLACE
        o.hide_render = False; o.hide_viewport = False
        try: o.hide_set(False)
        except Exception: pass
    for cn in ac: bpy.data.collections[cn].hide_viewport = False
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
        if o.type == 'MESH':
            bb = bbox(o); pre[o.name] = dict(type='MESH', mn=bb[0].tolist(), mx=bb[1].tolist(), tris=tris_of(o.data),
                                             mats=[m.name for m in o.data.materials if m], col=o.data.color_attributes.get("Col") is not None, uv=len(o.data.uv_layers))
        else:
            pre[o.name] = dict(type='EMPTY', loc=list(o.location))
    for o in bpy.context.view_layer.objects: o.select_set(False)
    for o in all_objs: o.select_set(True)
    bpy.context.view_layer.objects.active = next(o for o in all_objs if o.name == "AshGuard_Body")
    try:
        res = bpy.ops.export_scene.gltf(**kw); print("export result:", res)
    except Exception as e:
        print("EXPORT FAIL:", repr(e))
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
    import json as _json, re as _re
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
            else: mism.append("%s 导出前不存在" % nm)
            bbox_dev = max(bbox_dev, dev)
            print("    %-24s MESH  tris=%4d  COLOR_0=%s TEXCOORD_0=%s NORMAL=%s mats=%d  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) 偏差=%.5f" %
                  (nm, mt, "Y" if has_col else "N", "Y" if has_uv else "N", "Y" if "NORMAL" in attrs else "N", nmats, *bmn, *bmx, dev))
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
    n_noncol = len([k for k in pre if not k.startswith("COL_")])
    print("  汇总: 节点 %d (网格 %d + 空物体 %d) | 三角面 %d | 材质 %d 个: %s" % (len(nodes), n_mesh, n_empty, total_tris, len(gmats), gmats))
    print("  顶点属性: COLOR_0 网格 %d/%d, TEXCOORD_0 网格 %d/%d (COL_* 无材质不校验) | 名称一致: %s | 最大包围盒/位置偏差: %.6f m" %
          (cols_ok, n_noncol, uv_ok, n_noncol, "是" if not (pre_names ^ new_names) else "否", bbox_dev))
    exp_tris = sum(v["tris"] for v in pre.values() if v["type"] == 'MESH')
    exp_mesh = sum(1 for v in pre.values() if v["type"] == 'MESH'); exp_empty = sum(1 for v in pre.values() if v["type"] == 'EMPTY')
    if col_has_mat: mism.append("COL_* 网格带有材质 (%d)" % col_has_mat)
    if not set(gmats) <= ENEMY_MATS: mism.append("glb 材质超出指定集合: %s" % gmats)
    if not ({"M_Corrupt", "M_Accent"} <= set(gmats)): mism.append("缺少 M_Corrupt / M_Accent 材质: %s" % gmats)
    for req in ("AshGuard_Body", "PART_Ember_01", "PART_Ember_02", "PART_Ember_03", "PART_Ember_04", "OVERLAY_AshShield", "COL_AshGuard", "ANCHOR_weak", "ANCHOR_fx_smoke"):
        if req not in names: mism.append("缺少规范节点名 %s" % req)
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
            print("    %-24s MESH   tris=%4d  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f)  偏差=%.5f  材质=%s  Col=%s" %
                  (nm, tr, *bb[0], *bb[1], dev, ",".join(m.name.replace("M_", "") for m in o.data.materials if m) or "-",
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
    ok_parse, tri_imp, mat_imp, nm_imp, ne_imp = glb_parse_check(fp, pre)
    ac = asset_cols()
    body, ov, col, anc = ac[COL_BODY], ac[COL_OV], ac[COL_COL], ac[COL_ANC]
    tb = sum(tris_of(o.data) for o in body if not o.name.startswith("PART_")); tp = sum(tris_of(o.data) for o in body if o.name.startswith("PART_"))
    to = sum(tris_of(o.data) for o in ov); tc = sum(tris_of(o.data) for o in col)
    allmn = np.min([bbox(o)[0] for o in body + ov], axis=0); allmx = np.max([bbox(o)[1] for o in body + ov], axis=0)
    overall_h = float(allmx[2] - PLACE.z); overall_w = float(allmx[0] - allmn[0])
    szb = bbox(next(o for o in body if o.name == "AshGuard_Body")); bw = float(szb[1][0] - szb[0][0])
    zmin = float(min(bbox(o)[0][2] for o in body)) - PLACE.z
    lines = []
    lines.append("导出报告 (AshGuard / AshGuard.glb) —— 敌人 · 阶段 A 静态网格 (灰烬守卫, 火 · 烽火塔塔顶守护者)")
    lines.append("  文件名        : //export/%s  (%d bytes = %.2f MB)" % (GLTF_BASENAME, size, size / 1048576.0))
    lines.append("  导出坐标系    : glTF 2.0 二进制, Y 向上 (export_yup=True), 单位米, 三角化; 原点=地面中心 (导出时已归零)")
    lines.append("  朝向/缩放     : 正面 (余烬眼口/胸口灯窗/前探右爪) 朝 Blender -Y = glTF +Z; 背后炭披条与灰烟尾朝 +Y; 缩放 1; PART_* 节点保留各自枢轴 translation")
    lines.append("  尺寸          : 高约 2.30 m (炭冠/烟幕顶 %.3f m, +1.5%%), 主体宽约 %.3f m (含双臂爪), 含烟幕宽 %.3f m; 半悬浮 (最低点 z=%+.3fm, 灰烟尾不触地)" % (overall_h, bw, overall_w, zmin))
    lines.append("  节点数量      : 共 %d 个 (静态主体 1 + 可动 PART 4 + 覆盖层 1 + 碰撞 1 + 锚点空物体 2)" % sum(len(v) for v in ac.values()))
    lines.append("  三角面数      : 静态主体 %d + 可动 PART %d = %d (需求预算 %d-%d, 余量 %d) + 覆盖层 %d (预算 %d) + 碰撞代理 %d (不计入) = %d" %
                 (tb, tp, tb + tp, BUDGET_MIN, BUDGET_MAX, BUDGET_MAX - tb - tp, to, OVERLAY_BUDGET, tc, tb + tp + to + tc))
    lines.append("  材质数量      : 2 (M_Corrupt 焦黑炭躯/灰烬白边/黑烟暗幕 + M_Accent 余烬裂隙/眼口缝/灯芯/爪尖余烬/火星点, 顶点色 #8E3C16->#D9742B->#FFB45C 亮芯 #FFD98A); 全部顶点色 Col -> BaseColor, 粗糙度 0.9, 金属度 0; 无贴图")
    lines.append("  验收结果      : %s (10 项: 命名/结构, 原点/朝向, 变换, 拓扑, 面数, 材质/UV/Col, 尺寸, 集合, 锚点/枢轴, 碰撞/悬浮/覆盖层)" %
                 ("10/10 全部通过" if acc_ok else "存在未通过项 (见控制台)"))
    lines.append("  GLB 解析校验  : %s (节点 %d 网格 + %d 空物体, 三角面 %d, 材质 %d)" % ("与导出前一致" if ok_parse else "不一致", nm_imp, ne_imp, tri_imp, mat_imp))
    lines.append("  节点清单 (glb 规范名):")
    lines.append("    静态主体 (1): AshGuard_Body (M_Corrupt + M_Accent: 焦黑灯形炭躯 + 6 炭肋 + 6 炭甲片 + 10 腰煤块 + 胸中灯窗(凹腔/8 炭砾框/4 灯栅/余烬灯芯) + 5 余烬裂隙 + 炭盔头(眼口余烬缝/颊裂/8 顶炭冠) + 2 层肩甲(6 炭刺/8 钉/余烬肩裂) + 双臂(6 爪+爪尖余烬) + 5 腰裙片 + 8 灰烟尾 + 6 背后炭披条 + 2 臂裂)")
    lines.append("    可动件   (4): PART_Ember_01 / PART_Ember_02 / PART_Ember_03 / PART_Ember_04 (余烬火星点, M_Accent, 双八面体 16 面/颗)")
    lines.append("    覆盖层   (1): OVERLAY_AshShield (M_Corrupt 黑暗庇护层: 7 黑烟团 + 5 垂须 + 2 绕身烟带; 独立对象, 留出眼口与胸口灯窗; 点亮四灯后隐藏)")
    lines.append("    碰撞代理 (1): COL_AshGuard (八边棱柱 r=0.80 内切圆, x/y ±0.80, z 0..2.40, 32 三角面; 无材质, 不渲染)")
    lines.append("    锚点     (2): ANCHOR_weak (核心, 0,-0.40,1.42), ANCHOR_fx_smoke (挥手出雾点, -0.80,-0.84,1.16) (空节点, PLAIN_AXES 0.5)")
    lines.append("                 注: 主工程中核心锚点对象名为 ANCHOR_weak_AshGuard (避让 Knight 的 ANCHOR_weak); 导出 glb 时已临时改回规范名 ANCHOR_weak (Knight 锚点临时让位, 导出后已还原)。")
    lines.append("  余烬火星点枢轴 (相对地面中心, Blender 坐标; 节点无旋转):")
    for nm in PART_NAMES:
        lines.append("    %-14s %s (双八面体余烬晶粒, 16 面; 可原地漂浮/自转)" % (nm, tuple(round(x, 3) for x in PIVOTS[nm])))
    lines.append("  锚点 (相对地面中心, Blender 坐标; glb 中 translation=(x, z, -y)):")
    for nm, loc_l in ANCHOR_EXPECT:
        canon = CANON_MAP.get(nm, nm)
        lines.append("    %-14s (%.3f, %.3f, %.3f) —— %s" % (canon, loc_l.x, loc_l.y, loc_l.z, ANCHOR_ROLES.get(canon, "")))
    lines.append("  说明:")
    lines.append("   - 阶段 A 仅静态网格: 无骨骼/skin/morph/内嵌动画; 余烬火星点由程序按 PART_Ember_* 枢轴漂浮/自转, 锚点为固定参考点。阶段 B 骨骼动画 (敌人动画设计.md §2.8) 待引擎扩展多蒙皮后补。")
    lines.append("   - 火 · 灰烬守卫造型: 2.3m 半悬浮炭黑灯灵 (无腿, 灰烟尾不触地), 焦黑炭躯 + 灰烬白边 (M_Corrupt), 余烬红裂隙 #D9742B (M_Accent: 眼口缝/颊裂/胸口余烬灯芯/5 躯干裂隙/肩裂/臂裂/爪尖余烬/4 颗环绕余烬火星点); 胸口灯窗为炭黑凹腔 + 炭砾框 + 灯栅 + 余烬灯芯宝石 (可作 ANCHOR_weak 核心)。")
    lines.append("   - 覆盖层 OVERLAY_AshShield 为独立对象 (黑暗庇护层): 护盾阶段显示黑烟暗幕包裹身躯 (仍留眼口与胸口灯窗); 强化火依次点亮塔顶 4 座灯座 (PART_BeaconInt_Lamp_01..04, ANCHOR_lamp_flame_01..04) → 破盾后隐藏全部暗幕; 解放 (Liberate) 后黑雾散尽、缩成一盏暖黄灯。")
    lines.append("   - 摆放: 原点=地面中心; 烽火塔塔顶 `ANCHOR_enemy_guardian_Beacon_01` (0,0,36) (见 OPENGL_AI接入规范.md §14); `ANCHOR_fx_smoke` (-0.80,-0.84,1.16) 为右爪前方挥黑雾出手/黑雾特效起飞点 (Attack_Swipe / Attack_Extinguish)。")
    lines.append("   - 命名遵循 <EnemyID>_* / PART_* / OVERLAY_* / COL_* / ANCHOR_*; glb 节点名唯一无 .001; 主工程集合 Enemy_AshGuard / _Overlay_Corrupt / _Collision / _Anchors (仅存在于 Scene)。")
    rp = os.path.join(EXPORT_DIR, REPORT_BASENAME)
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("\n" + "=" * 78); print("\n".join(lines)); print("=" * 78); print("报告已保存:", rp)
    ok_imp = reimport_check(fp, pre)
    lines.append("  真实重导入    : %s" % ("一致" if ok_imp else "不一致"))
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("总耗时 %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

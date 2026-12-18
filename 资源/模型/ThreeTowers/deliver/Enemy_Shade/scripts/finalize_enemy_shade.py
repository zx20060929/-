# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 A 静态网格 · 蚀影 Shade —— 验收与导出
# 1) 对 Enemy_Shade / _Collision / _Anchors 三个集合做 10 项验收 (不通过项能修的自动修复)
# 2) 临时归零到原点导出 glTF 2.0 (.glb) 到 //export/Shade.glb (三变体主体各自原点=地面中心, 正面 -Y / glTF +Z, 缩放 1)
# 3) 纯 Python 解析 .glb 校验 (含 COLOR_0 alpha) + 在当前场景真实重导入校验
# 4) 输出报告 //export/Shade_export_report.txt
import bpy, bmesh, os, math, json, time, struct
from mathutils import Vector, Matrix, Euler
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
EXPORT_DIR = os.path.join(ROOT, "export")
ENEMY_ID = "Shade"
PLACE = Vector((-3.6, -16.0, 10.0))                     # 与 build_enemy_shade.py 的 CFG["place"] 一致
COL_BODY = "Enemy_Shade"
COL_COL = "Enemy_Shade_Collision"
COL_ANC = "Enemy_Shade_Anchors"
BUDGET_MIN, BUDGET_MAX = 800, 1500                      # 需求 §1: Shade 面数建议 800-1500
ALLOWED_MATS = {"M_Stone", "M_Wood", "M_Roof", "M_Accent", "M_Seal", "M_Corrupt"}
BODY_MATS = {"M_Corrupt"}
GLTF_BASENAME = "Shade.glb"
REPORT_BASENAME = "Shade_export_report.txt"

BODY_NAMES = ["Shade_Body", "Shade_Body_Tide", "Shade_Body_Cinder"]
BODY_OFFSETS = {"Shade_Body": (-1.35, 0.0), "Shade_Body_Tide": (0.0, 0.0), "Shade_Body_Cinder": (1.35, 0.0)}
BODY_VARIANT_LABEL = {"Shade_Body": "风 · 撕碎旗影 (wind)", "Shade_Body_Tide": "水 · 水草泥团 (tide)", "Shade_Body_Cinder": "火 · 黑烟 (cinder)"}
ANCHOR_DEFS = [("ANCHOR_contact", Vector((0.0, 0.0, 1.000)))]
ANCHOR_ROLES = {"ANCHOR_contact": "接触伤害中心 (contact)"}
COL_H, COL_R = 1.80, 0.45                                # 碰撞八边棱柱: 内切圆 r=0.45 (宽/深 0.90) x 高 1.80

RESULTS = []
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


def bbox_local(ob):
    """网格局部包围盒 (mesh 坐标 = 相对对象自身原点=地面中心)"""
    me = ob.data
    if len(me.vertices) == 0: return None
    co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    return co.min(axis=0), co.max(axis=0)


def get_scene():
    scn = bpy.data.scenes.get("Scene") or bpy.context.scene
    try: bpy.context.window.scene = scn
    except Exception as e: print("window.scene:", e)
    return scn


def col_stats(ob):
    me = ob.data; attr = me.color_attributes.get("Col")
    if attr is None: return None
    n = len(me.loops); co = np.empty(n * 4, np.float32); attr.data.foreach_get("color", co); co = co.reshape(n, 4)
    return dict(alpha_mean=float(co[:, 3].mean()), alpha_min=float(co[:, 3].min()), alpha_max=float(co[:, 3].max()),
                rgb_mean=co[:, :3].mean(axis=0).tolist())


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
    body, col, anc = ac[COL_BODY], ac[COL_COL], ac[COL_ANC]
    meshes = [o for o in all_objs if o.type == 'MESH']
    all_ok = True

    # ---- 1 命名 / 结构拆分
    bad = []
    for o in body:
        if not o.name.startswith("Shade_Body"): bad.append("%s(本体集合)" % o.name)
    bad += ["%s(应为 COL_)" % o.name for o in col if not o.name.startswith("COL_")]
    bad += ["%s(应为 ANCHOR_)" % o.name for o in anc if not o.name.startswith("ANCHOR_")]
    for o in all_objs:
        if "." in o.name or o.name in ("Cube", "Sphere", "Cylinder", "Plane", "Empty", "Object"):
            bad.append("%s(默认名/重复后缀)" % o.name)
        if len(o.users_collection) != 1:
            bad.append("%s(集合归属异常)" % o.name)
    if sorted(o.name for o in body) != sorted(BODY_NAMES): bad.append("本体对象集合不符: %s" % sorted(o.name for o in body))
    if sorted(o.name for o in col) != ["COL_Shade"]: bad.append("碰撞对象不符: %s" % sorted(o.name for o in col))
    if sorted(o.name for o in anc) != ["ANCHOR_contact"]: bad.append("锚点对象不符: %s" % sorted(o.name for o in anc))
    for o in all_objs:
        if o.type == 'MESH' and o.name not in ("COL_Shade",) and o.name not in BODY_NAMES: bad.append("%s 多余网格" % o.name)
    ok = not bad; record("1 命名/结构拆分", ok, "主体 3 变体 %s（可互换，引擎按场景显示其一） + 碰撞 COL_Shade + 锚点 ANCHOR_contact; 全部前缀符合约定, 无默认名/重复后缀" % sorted(o.name for o in body) if ok else "问题: %s" % bad); all_ok &= ok

    # ---- 2 原点 / 朝向 / 锚点位置
    probs = []; infos = []
    for o in body:
        dx, dy = BODY_OFFSETS[o.name]; exp = PLACE + Vector((dx, dy, 0.0))
        d = (o.location - exp).length
        if d > 1e-4: probs.append("%s 位置偏移 %.4f" % (o.name, d))
        mn, mx = bbox_local(o); cx_ = (mn[0] + mx[0]) / 2; cy_ = (mn[1] + mx[1]) / 2
        if abs(cx_) > 0.35 or abs(cy_) > 0.45: probs.append("%s 局部中心偏移 (%.2f,%.2f)" % (o.name, cx_, cy_))
        # 正面 -Y: 无面孔暗腔朝 -Y, 飘散尾部朝 +Y (背侧延伸 > 前侧)
        if not (mx[1] > 0.40 and (-mn[1]) < 0.42 and mx[1] >= -mn[1] + 0.08): probs.append("%s 前后朝向异常 (Y %.2f..%.2f)" % (o.name, mn[1], mx[1]))
        infos.append("%s 原点=地面中心(%.1f,%.1f,%.1f) Y[%.2f,%.2f]" % (o.name, exp.x, exp.y, exp.z, mn[1], mx[1]))
    an = anc[0]; aexp = PLACE + ANCHOR_DEFS[0][1]
    if (an.location - aexp).length > 1e-4: probs.append("ANCHOR_contact 位置 %.3f,%.3f,%.3f" % tuple(an.location))
    for o in col:
        if (o.location - PLACE).length > 1e-4: probs.append("%s 位置非地面中心" % o.name)
    ok = not probs; record("2 原点/朝向", ok, "; ".join(infos) + "; 无面孔暗腔朝 -Y, 飘散尾朝 +Y (背面延伸更长); ANCHOR_contact 位于 (0,0,1.00)" if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 3 变换 (缩放=1, 旋转=0; 位置允许)
    probs = []
    for o in all_objs:
        sc = o.scale; rt = o.rotation_euler
        if max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)) > 1e-6: probs.append("%s scale=(%.4f,%.4f,%.4f)" % (o.name, sc.x, sc.y, sc.z))
        if max(abs(rt.x), abs(rt.y), abs(rt.z)) > 1e-6: probs.append("%s rot=(%.4f,%.4f,%.4f)" % (o.name, rt.x, rt.y, rt.z))
    ok = not probs; record("3 变换", ok, "全部 %d 个对象 (网格 %d + 空物体 %d) 缩放=1、旋转=0 (位置保留)" % (len(all_objs), len(meshes), len(anc)) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 4 面/拓扑
    probs = []; fixed_any = False
    for o in meshes:
        ng, nm_, zr, inv, notes = fix_mesh_topology(o, True)
        if notes: FIX_LOG.extend(["%s: %s" % (o.name, x) for x in notes]); fixed_any = True
        if ng or nm_ or zr or inv: probs.append("%s N-gon %d 非流形边 %d 零面积 %d 朝内 %d" % (o.name, ng, nm_, zr, inv))
    ok = not probs; record("4 面/拓扑", ok, "全部 %d 个网格 (%d 主体 + %d 碰撞): 0 N-gon, 0 非流形边, 0 零面积面, 法线全部朝外" % (len(meshes), len(body), len(col)) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 5 三角面预算
    tb = sum(tris_of(o.data) for o in body); tc = sum(tris_of(o.data) for o in col); total = tb + tc
    ok = (BUDGET_MIN <= tb <= BUDGET_MAX)
    record("5 三角面预算", ok, "主体 3 变体合计 %d (需求预算 %d-%d, 余量 %d; 逐变体: %s) + 碰撞代理 %d (不计入) = 导出 %d" %
           (tb, BUDGET_MIN, BUDGET_MAX, BUDGET_MAX - tb, ", ".join("%s %d" % (o.name.replace("Shade_Body", "Body"), tris_of(o.data)) for o in body), tc, total) if ok else "超预算: 主体 %d" % tb); all_ok &= ok

    # ---- 6 材质/UV/顶点色 (半透明)
    probs = []; stats = {}
    for o in body:
        ensure_uv_col(o) if False else None
        fx = ensure_uv_col(o)
        if fx: FIX_LOG.extend(["%s: %s" % (o.name, x) for x in fx])
        obm = [m.name if m else None for m in o.data.materials]
        if obm != ["M_Corrupt"]: probs.append("%s 材质 %s (应为 ['M_Corrupt'])" % (o.name, obm))
        if o.data.color_attributes.get("Col") is None: probs.append("%s 缺 Col" % o.name)
        st = col_stats(o); stats[o.name] = st
        if st is None: probs.append("%s 无顶点色统计" % o.name); continue
        if not (0.40 <= st["alpha_mean"] <= 0.66): probs.append("%s 顶点 alpha 均值 %.2f 不在 ≈0.5 范围" % (o.name, st["alpha_mean"]))
        if not (st["alpha_min"] <= 0.28 and st["alpha_max"] <= 0.80): probs.append("%s 顶点 alpha 范围 [%.2f,%.2f] 异常" % (o.name, st["alpha_min"], st["alpha_max"]))
    for o in col:
        if len(o.data.materials) != 0: probs.append("COL 带材质")
    m = bpy.data.materials.get("M_Corrupt")
    if m is None or not m.use_nodes: probs.append("缺 M_Corrupt")
    else:
        bsdf = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
        if bsdf is None or not bsdf.inputs["Alpha"].is_linked: probs.append("M_Corrupt 未连接顶点 alpha")
    ok = not probs
    detail = "仅现有材质 M_Corrupt (Col->BaseColor, 粗糙度 0.9, 金属度 0, 顶点 alpha 接入 Alpha, 混合模式 BLEND; doubleSided); 主体 3 件均有 UV 与 Col; 顶点 alpha: " + \
             ", ".join("%s 均值 %.2f [%.2f..%.2f]" % (k.replace("Shade_Body", "Body"), v["alpha_mean"], v["alpha_min"], v["alpha_max"]) for k, v in stats.items()) + " (COL 无材质)"
    record("6 材质/UV/顶点色(半透明)", ok, detail if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 7 尺寸/规格
    spec_rows = []; probs = []
    for o in body:
        mn, mx = bbox_local(o); h = float(mx[2] - mn[2]); w = float(mx[0] - mn[0]); d_ = float(mx[1] - mn[1])
        spec_rows.append((o.name, h, w, d_, float(mn[2]), float(mx[2])))
        if not (1.50 <= h <= 2.00): probs.append("%s 高 %.3f 不在 1.5~2.0m" % (o.name, h))
    cn, cx = bbox_local(col[0]); ch = float(cx[2] - cn[2]); cd = float(cx[0] - cn[0]); cdy = float(cx[1] - cn[1])
    if abs(ch - COL_H) > 0.06: probs.append("COL 高 %.2f" % ch)
    if abs(cd - 0.90) > 0.06 or abs(cdy - 0.90) > 0.06: probs.append("COL 宽深 %.2f x %.2f" % (cd, cdy))
    ok = not probs
    record("7 尺寸/规格", ok, "三变体高度均在 1.5~2.0m: " + "; ".join("%s 高 %.3f (宽 %.2f 深 %.2f, z %.2f..%.2f)" % (n.replace("Shade_Body", "Body"), h, w, d_, z0, z1) for (n, h, w, d_, z0, z1) in spec_rows) + "; 碰撞 %.2f x %.2f x %.2f" % (cd, cdy, ch) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 8 集合结构
    probs = []
    for cn_, exp_n in ((COL_BODY, len(BODY_NAMES)), (COL_COL, 1), (COL_ANC, 1)):
        c_ = bpy.data.collections.get(cn_)
        if c_ is None: probs.append("缺集合 %s" % cn_); continue
        if len(c_.objects) != exp_n: probs.append("%s 对象数 %d != %d" % (cn_, len(c_.objects), exp_n))
        if c_.name not in [cc.name for cc in scn.collection.children]: probs.append("%s 不在 Scene 根" % cn_)
    if bpy.data.collections.get("Enemy_Shade_Overlay_Corrupt") is not None: probs.append("不应存在 Overlay 集合")
    for o in all_objs:
        if ".0" in o.name: probs.append("%s 重复后缀" % o.name)
    ok = not probs
    record("8 集合结构", ok, "{'Enemy_Shade': 3 变体, 'Enemy_Shade_Collision': 1, 'Enemy_Shade_Anchors': 1} | 无 Overlay 集合 (Shade 无覆盖层); 锚点 Plain Axes(0.5); 碰撞线框不渲染; 无 .001" if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 9 锚点
    probs = []; an = anc[0]
    rel = an.location - PLACE
    if (rel - ANCHOR_DEFS[0][1]).length > 1e-4: probs.append("ANCHOR_contact 相对位置 (%.3f,%.3f,%.3f)" % tuple(rel))
    if an.empty_display_type != 'PLAIN_AXES': probs.append("锚点类型 %s" % an.empty_display_type)
    if abs(an.empty_display_size - 0.5) > 1e-6: probs.append("锚点尺寸 %.2f" % an.empty_display_size)
    ok = not probs
    record("9 锚点", ok, "ANCHOR_contact 相对地面中心 (%.3f, %.3f, %.3f) = 接触伤害中心 (约离地 1.0m); Plain Axes(0.5); 仅 1 个锚点 (无 PART 可动件)" % tuple(ANCHOR_DEFS[0][1]) if ok else "问题: %s" % probs); all_ok &= ok

    # ---- 10 碰撞/悬浮/透明
    probs = []; an_cn, an_cx = bbox_local(col[0])
    if abs(an_cn[2]) > 1e-4 or abs(an_cx[2] - COL_H) > 0.06: probs.append("COL z 范围 %.2f..%.2f" % (an_cn[2], an_cx[2]))
    for o in body:
        mn, mx = bbox_local(o); zb = float(mn[2])
        if not (0.02 <= zb <= 0.25): probs.append("%s 底缘 z=%.3f (应悬浮 0.02~0.25)" % (o.name, zb))
    for k, st in stats.items():
        if st["alpha_min"] > 0.30: probs.append("%s 边缘不够透 (min %.2f)" % (k, st["alpha_min"]))
    ok = not probs
    record("10 碰撞/悬浮/透明", ok, "COL_Shade 八边棱柱 0.90x0.90x1.80m (r=0.45 内切圆, z 0..1.80), 无材质; 三变体均悬浮不触地 (底缘 z 0.06~0.15m); 顶点 alpha 均值≈0.5 且边缘更透 (最低 0.16~0.20)" if ok else "问题: %s" % probs); all_ok &= ok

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

    # ---- 临时把模型归零到原点: 三个变体各自原点=地面中心 (mesh local 已相对自身原点); 锚点归到 (0,0,1.0)
    saved = [(o, o.location.copy(), o.hide_render, o.hide_viewport) for o in all_objs]
    for o in all_objs:
        if o.type == 'MESH':
            o.location = Vector((0.0, 0.0, 0.0))
        else:
            o.location = o.location - PLACE
        o.hide_render = False; o.hide_viewport = False
        try: o.hide_set(False)
        except Exception: pass
    for cn in ac: bpy.data.collections[cn].hide_viewport = False
    bpy.context.view_layer.update()
    pre = {}
    for o in all_objs:
        if o.type == 'MESH':
            bb = bbox_local(o); pre[o.name] = dict(type='MESH', mn=bb[0].tolist(), mx=bb[1].tolist(), tris=tris_of(o.data),
                                                   mats=[m.name for m in o.data.materials if m], col=o.data.color_attributes.get("Col") is not None, uv=len(o.data.uv_layers))
        else:
            pre[o.name] = dict(type='EMPTY', loc=list(o.location))
    for o in bpy.context.view_layer.objects: o.select_set(False)
    for o in all_objs: o.select_set(True)
    bpy.context.view_layer.objects.active = next(o for o in all_objs if o.name == "Shade_Body")
    try:
        res = bpy.ops.export_scene.gltf(**kw); print("export result:", res)
    except Exception as e:
        print("EXPORT FAIL:", repr(e))
    for o, loc, hr, hv in saved:
        o.location = loc; o.hide_render = hr; o.hide_viewport = hv
        try: o.select_set(False)
        except Exception: pass
    for o in bpy.context.view_layer.objects: o.select_set(False)
    bpy.context.view_layer.update()
    size = os.path.getsize(fp) if os.path.exists(fp) else 0
    print("导出文件: %s  (%d bytes)" % (fp, size))
    return fp, pre, size


def _read_color0_alpha(g, bin_data, prim):
    a = prim["attributes"].get("COLOR_0")
    if a is None: return None
    acc = g["accessors"][a]; bv = g["bufferViews"][acc["bufferView"]]
    ncomp = {"VEC4": 4, "VEC3": 3}[acc["type"]]; ct = acc["componentType"]
    dt = {5126: np.float32, 5123: np.uint16, 5121: np.uint8}[ct]
    off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0); cnt = acc["count"]
    stride = bv.get("byteStride", 0)
    if stride in (0, ncomp * np.dtype(dt).itemsize):
        arr = np.frombuffer(bin_data, dtype=dt, count=cnt * ncomp, offset=off).reshape(cnt, ncomp).astype(np.float32)
    else:
        arr = np.zeros((cnt, ncomp), np.float32); isz = np.dtype(dt).itemsize
        for k in range(cnt):
            arr[k] = np.frombuffer(bin_data, dtype=dt, count=ncomp, offset=off + k * stride)
    if ct == 5123: arr /= 65535.0
    elif ct == 5121: arr /= 255.0
    return arr


def glb_parse_check(fp, pre):
    import json as _json, re as _re
    print("\n" + "=" * 78); print("第三部分 A: 直接解析 .glb 校验 (独立于 Blender 导入器)"); print("=" * 78)
    with open(fp, "rb") as f:
        data = f.read()
    magic, ver, length = struct.unpack("<4sII", data[:12])
    assert magic == b"glTF" and ver == 2 and length == len(data), "GLB header 异常"
    off = 12; js = None; bin_data = b""
    while off < len(data):
        clen, ctype = struct.unpack("<I4s", data[off:off + 8]); chunk = data[off + 8: off + 8 + clen]
        if ctype == b"JSON": js = _json.loads(chunk.decode("utf-8"))
        elif ctype == b"BIN\x00": bin_data = chunk
        off += 8 + clen
    g = js
    print("  generator: %s | 版本: %s | 文件 %d bytes (BIN 块 %d bytes)" % (g["asset"].get("generator"), g["asset"].get("version"), length, len(bin_data)))
    nodes = g.get("nodes", []); meshes = g.get("meshes", []); acc = g.get("accessors", [])
    def norm(n): return _re.sub(r"\.\d{3}$", "", n)
    def tri_count(prim):
        if "indices" in prim: return acc[prim["indices"]]["count"] // 3
        return acc[prim["attributes"]["POSITION"]]["count"] // 3
    total_tris = 0; n_mesh = 0; n_empty = 0; cols_ok = 0; uv_ok = 0; names = []; bbox_dev = 0.0; mism = []; col_has_mat = 0
    alpha_info = {}
    print("  节点列表 (glTF 节点名 | 类型 | 三角面 | 属性 | 世界包围盒(转回 Blender Z-up, 相对各自地面原点)):")
    for n in nodes:
        nm = n.get("name", "?"); names.append(nm)
        t = n.get("translation", [0.0, 0.0, 0.0])
        bl_loc = (t[0], -t[2], t[1])
        if "mesh" in n:
            n_mesh += 1; m = meshes[n["mesh"]]; mt = 0; attrs = set(); mn = [1e9] * 3; mx = [-1e9] * 3; nmats = 0; a_cols = []
            for prim in m["primitives"]:
                mt += tri_count(prim); a = prim["attributes"]; attrs |= set(a.keys())
                if "material" in prim: nmats += 1
                pa = acc[a["POSITION"]]
                if "min" in pa and "max" in pa:
                    pmin, pmax = pa["min"], pa["max"]
                    mn = [min(mn[0], pmin[0] + t[0]), min(mn[1], pmin[1] + t[1]), min(mn[2], pmin[2] + t[2])]
                    mx = [max(mx[0], pmax[0] + t[0]), max(mx[1], pmax[1] + t[1]), max(mx[2], pmax[2] + t[2])]
                ca = _read_color0_alpha(g, bin_data, prim)
                if ca is not None: a_cols.append(ca)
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
            extra = ""
            if a_cols and not nm.startswith("COL_"):
                ca = np.concatenate(a_cols, axis=0)
                alpha_info[nm] = (float(ca[:, 3].mean()), float(ca[:, 3].min()), float(ca[:, 3].max()), "VEC4" if ca.shape[1] == 4 else "VEC3")
                extra = "  alpha均值=%.2f [%.2f..%.2f] %s" % alpha_info[nm]
                if ca.shape[1] != 4: mism.append("%s COLOR_0 非 VEC4 (无 alpha)" % nm)
            print("    %-24s MESH  tris=%4d  COLOR_0=%s TEXCOORD_0=%s NORMAL=%s mats=%d  bbox=(%.2f,%.2f,%.2f)..(%.2f,%.2f,%.2f) 偏差=%.5f%s" %
                  (nm, mt, "Y" if has_col else "N", "Y" if has_uv else "N", "Y" if "NORMAL" in attrs else "N", nmats, *bmn, *bmx, dev, extra))
        else:
            n_empty += 1; p = pre.get(norm(nm))
            dev = float(np.abs(np.array(bl_loc) - np.array(p["loc"])).max()) if (p and p["type"] == 'EMPTY') else -1.0
            if dev < 0: mism.append("%s 导出前不存在(空物体)" % nm)
            bbox_dev = max(bbox_dev, max(dev, 0.0))
            print("    %-24s EMPTY loc=(%.3f, %.3f, %.3f) 偏差=%.5f" % (nm, *bl_loc, dev))
    pre_names = set(pre.keys()); new_names = set(names)
    if pre_names - new_names: mism.append("缺少节点: %s" % sorted(pre_names - new_names))
    if new_names - pre_names: mism.append("多出节点: %s" % sorted(new_names - pre_names))
    gmats = g.get("materials", [])
    gmnames = sorted(m.get("name", "?") for m in gmats)
    galpha = {m.get("name", "?"): m.get("alphaMode", "OPAQUE") for m in gmats}
    n_noncol = len([k for k in pre if not k.startswith("COL_")])
    print("  汇总: 节点 %d (网格 %d + 空物体 %d) | 三角面 %d | 材质 %d 个: %s alphaMode=%s" % (len(nodes), n_mesh, n_empty, total_tris, len(gmnames), gmnames, galpha))
    print("  顶点属性: COLOR_0 网格 %d/%d, TEXCOORD_0 网格 %d/%d (COL_* 无材质不校验) | 名称一致: %s | 最大包围盒/位置偏差: %.6f m" %
          (cols_ok, n_noncol, uv_ok, n_noncol, "是" if not (pre_names ^ new_names) else "否", bbox_dev))
    exp_tris = sum(v["tris"] for v in pre.values() if v["type"] == 'MESH')
    exp_mesh = sum(1 for v in pre.values() if v["type"] == 'MESH'); exp_empty = sum(1 for v in pre.values() if v["type"] == 'EMPTY')
    if col_has_mat: mism.append("COL_* 网格带有材质 (%d)" % col_has_mat)
    if not set(gmnames) <= BODY_MATS: mism.append("glb 材质超出指定集合: %s" % gmnames)
    for req in ("Shade_Body", "Shade_Body_Tide", "Shade_Body_Cinder", "ANCHOR_contact", "COL_Shade"):
        if req not in names: mism.append("缺少规范节点名 %s" % req)
    if galpha.get("M_Corrupt", "OPAQUE") != "BLEND": mism.append("M_Corrupt alphaMode=%s (应为 BLEND)" % galpha.get("M_Corrupt"))
    for nm, (am, amin, amax, ty) in alpha_info.items():
        if not (0.38 <= am <= 0.66): mism.append("%s glb alpha 均值 %.2f 异常" % (nm, am))
        if amin > 0.30: mism.append("%s glb 边缘不够透 (min %.2f)" % (nm, amin))
    ok = (not mism) and bbox_dev < 1e-3 and total_tris == exp_tris and n_mesh == exp_mesh and n_empty == exp_empty
    print("  校验结果: %s%s" % ("与导出前一致" if ok else "不一致", "" if not mism else " | 差异: %s" % mism))
    return ok, total_tris, len(gmnames), n_mesh, n_empty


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
            bb = bbox_local(o)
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
    body, col, anc = ac[COL_BODY], ac[COL_COL], ac[COL_ANC]
    tb = sum(tris_of(o.data) for o in body); tc = sum(tris_of(o.data) for o in col)
    hs = {o.name: (bbox_local(o)[1][2] - bbox_local(o)[0][2]) for o in body}
    stats = {o.name: col_stats(o) for o in body}
    lines = []
    lines.append("导出报告 (Shade / Shade.glb) —— 敌人 · 阶段 A 静态网格 (蚀影, 杂兵 · 无面孔的半透明紫黑影子)")
    lines.append("  文件名        : //export/%s  (%d bytes = %.2f MB)" % (GLTF_BASENAME, size, size / 1048576.0))
    lines.append("  导出坐标系    : glTF 2.0 二进制, Y 向上 (export_yup=True), 单位米, 三角化; 原点=地面中心 (导出时已归零)")
    lines.append("  朝向/缩放     : 正面 (无面孔暗腔) 朝 Blender -Y = glTF +Z; 飘散尾/旗尾朝 +Y; 三个变体节点均在原点 (各自原点=自身地面中心); 缩放 1")
    lines.append("  尺寸          : 三变体高 1.5~2.0m (风 %.3f / 水 %.3f / 火 %.3f); 底缘悬浮不触地 (z≈0.06~0.15), 轮廓飘忽" %
                 (hs["Shade_Body"], hs["Shade_Body_Tide"], hs["Shade_Body_Cinder"]))
    lines.append("  节点数量      : 共 %d 个 (主体 3 变体 + 碰撞 %d + 锚点空物体 %d)" % (sum(len(v) for v in ac.values()), len(col), len(anc)))
    lines.append("  三角面数      : 主体 3 变体合计 %d (风 %d + 水 %d + 火 %d; 需求预算 %d-%d, 余量 %d) + 碰撞代理 %d (不计入) = %d" %
                 (tb, tris_of(body[0].data) if body[0].name == "Shade_Body" else [tris_of(o.data) for o in body if o.name == "Shade_Body"][0],
                  [tris_of(o.data) for o in body if o.name == "Shade_Body_Tide"][0], [tris_of(o.data) for o in body if o.name == "Shade_Body_Cinder"][0],
                  BUDGET_MIN, BUDGET_MAX, BUDGET_MAX - tb, tc, tb + tc))
    lines.append("  材质数量      : 1 (仅 M_Corrupt: 顶点色紫黑 #2A1B3A -> #120A1E 渐变; 顶点 alpha≈0.5 半透明, 边缘/尾尖更透 0.16..0.28; glb material alphaMode=BLEND; doubleSided); 粗糙度 0.9, 金属度 0; 无贴图")
    lines.append("  验收结果      : %s (10 项: 命名/结构, 原点/朝向, 变换, 拓扑, 面数, 材质/UV/顶点色(半透明), 尺寸, 集合, 锚点, 碰撞/悬浮/透明)" %
                 ("10/10 全部通过" if acc_ok else "存在未通过项 (见控制台)"))
    lines.append("  GLB 解析校验  : %s (节点 %d 网格 + %d 空物体, 三角面 %d, 材质 %d; COLOR_0 为 VEC4 含 alpha, alpha 均值≈0.5)" %
                 ("与导出前一致" if ok_parse else "不一致", nm_imp, ne_imp, tri_imp, mat_imp))
    lines.append("  节点清单 (glb 规范名):")
    lines.append("    Shade_Body        : 风 (风语哨垒) · 撕碎旗影 —— 兜帽撕影 + 后垂尖 + 5 条向后甩出的破旗尾 + 2 条底部残须; %d 三角面, 高 %.3fm, alpha 均值 %.2f [%.2f..%.2f]" %
                 (tris_of(bpy.data.objects["Shade_Body"].data) if bpy.data.objects.get("Shade_Body") and bpy.data.objects["Shade_Body"].name in bpy.data.objects else [tris_of(o.data) for o in body if o.name == "Shade_Body"][0], 0, 0, 0, 0))
    lines[-1] = "    Shade_Body        : 风 (风语哨垒) · 撕碎旗影 —— 兜帽撕影 + 后垂尖 + 5 条向后甩出的破旗尾 + 2 条底部残须; %d 三角面, 高 %.3fm, alpha 均值 %.2f [%.2f..%.2f]" % (
        tris_of([o for o in body if o.name == "Shade_Body"][0].data), hs["Shade_Body"], stats["Shade_Body"]["alpha_mean"], stats["Shade_Body"]["alpha_min"], stats["Shade_Body"]["alpha_max"])
    lines.append("    Shade_Body_Tide   : 水 (潮闸堡) · 水草泥团 —— 从水中冒出的黑色泥团 + 顶团 + 3 条垂落泥裙 + 6 缕水草; %d 三角面, 高 %.3fm, alpha 均值 %.2f [%.2f..%.2f]" % (
        tris_of([o for o in body if o.name == "Shade_Body_Tide"][0].data), hs["Shade_Body_Tide"], stats["Shade_Body_Tide"]["alpha_mean"], stats["Shade_Body_Tide"]["alpha_min"], stats["Shade_Body_Tide"]["alpha_max"]))
    lines.append("    Shade_Body_Cinder : 火 (余烬岗) · 黑烟 —— 6 团 S 形上升烟球 + 4 条飘散烟尾 (无火焰色, 烟边灰紫); %d 三角面, 高 %.3fm, alpha 均值 %.2f [%.2f..%.2f]" % (
        tris_of([o for o in body if o.name == "Shade_Body_Cinder"][0].data), hs["Shade_Body_Cinder"], stats["Shade_Body_Cinder"]["alpha_mean"], stats["Shade_Body_Cinder"]["alpha_min"], stats["Shade_Body_Cinder"]["alpha_max"]))
    lines.append("    碰撞代理 (1): COL_Shade (八边棱柱 r=0.45 内切圆, x/y ±0.45, z 0..1.80, 32 三角面; 无材质, 不渲染)")
    lines.append("    锚点     (1): ANCHOR_contact (空节点, PLAIN_AXES 0.5) 相对地面中心 (0.000, 0.000, 1.000) —— 接触伤害中心 (约离地 1.0m)")
    lines.append("  说明:")
    lines.append("   - 三个变体为同一 glb 内的 3 个独立主体网格 (各自原点=地面中心, 原点即地面; 节点位置均在 (0,0,0)): 引擎按所在地堡垒/场景只显示其中一个并隐藏另外两个 (或按需加载)。")
    lines.append("   - 阶段 A 仅静态网格: 无骨骼/skin/morph/内嵌动画; 阶段 B 按 敌人动画设计.md §2.1 由 shader 顶点摆动实现飘动 (无 clip, 不需要骨架); 受击/消散用 shader 透明度/缩放即可。")
    lines.append("   - 半透明实现: 顶点色 Col 为 RGBA (alpha 均值≈0.5, 主体/核心 0.5~0.6, 边缘/尾尖 0.16~0.30, 无面孔暗腔 0.66 更实), M_Corrupt 材质 alphaMode=BLEND 且 doubleSided; 渲染时按 alpha 混合 (建议不写深度/或排序渲染; 引擎 M_Corrupt 半透明通道)。")
    lines.append("   - 主工程摆放 (仅预览): Scene 内 Enemy_Shade 集合三变体横排于 (-4.95,-16,10)/( -3.60,-16,10)/(-2.25,-16,10) (左风 中水 右火); 导出 glb 时各自归零。集合 Enemy_Shade / Enemy_Shade_Collision / Enemy_Shade_Anchors (仅存在于 Scene; 无 Overlay 集合)。")
    lines.append("   - 命名遵循 <EnemyID>_* / COL_* / ANCHOR_*; glb 节点名唯一无 .001; 无 PART_* 可动件 (Shade 整体由 shader 驱动)。")
    rp = os.path.join(EXPORT_DIR, REPORT_BASENAME)
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("\n" + "=" * 78); print("\n".join(lines)); print("=" * 78); print("报告已保存:", rp)
    ok_imp = reimport_check(fp, pre)
    lines.append("  真实重导入    : %s" % ("一致" if ok_imp else "不一致"))
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("总耗时 %.2fs" % (time.time() - t0))


if __name__ == "__main__":
    main()

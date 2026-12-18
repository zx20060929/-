# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 B（骨骼动画）导出脚本
# 用法: blender -b ThreeTowers.blend -P scripts/build_enemy_anim.py -- <EnemyID>
# 只读加载主工程 → 内存建骨架/蒙皮/动作 → 渲染 2 张关键姿势预览 → NLA 导出 export/<EnemyID>_anim.glb → 校验 → 报告; 不保存 ThreeTowers.blend
import bpy, os, sys, time, math
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path: sys.path.append(SCRIPT_DIR)
import anim_rig_lib as L
from anim_enemy_defs import build_all_defs, PLACE_DEFAULT


def canon_maps(asset_id):
    m = {}
    if asset_id == "AshGuard":
        m["ANCHOR_weak_AshGuard"] = "ANCHOR_weak"
    if asset_id.startswith("Captain"):
        pre = asset_id
        for bn, cn in (("ANCHOR_weak_%s" % pre, "ANCHOR_weak"), ("ANCHOR_fx_skill_%s" % pre, "ANCHOR_fx_skill"),
                       ("ANCHOR_drop_orb_%s" % pre, "ANCHOR_drop_orb")):
            if bpy.data.objects.get(bn) is not None: m[bn] = cn
        for bn, cn in (("PART_Weapon_%s" % pre, "PART_Weapon"), ("PART_Cape_%s" % pre, "PART_Cape"),
                       ("OVERLAY_Corruption_Armor_%s" % pre, "OVERLAY_Corruption_Armor"),
                       ("OVERLAY_Corruption_Cape_%s" % pre, "OVERLAY_Corruption_Cape")):
            if bpy.data.objects.get(bn) is not None: m[bn] = cn
    return m


def main():
    t0 = time.time()
    argv = sys.argv
    asset_id = "Knight"
    if "--" in argv and len(argv) > argv.index("--") + 1:
        asset_id = argv[argv.index("--") + 1].strip()
    D = build_all_defs()
    if asset_id not in D: print("unknown asset", asset_id, list(D.keys())); return
    cfg = D[asset_id]
    scn = L.get_scene(); scn.render.fps = L.FPS; scn.render.fps_base = 1.0
    print("==== 阶段 B 骨骼动画:", asset_id, "| scene:", scn.name, "| fps:", scn.render.fps)
    place = cfg["place"]
    # ---- objects
    objs = []; missing = []
    for n in cfg["asset_objects"]:
        o = bpy.data.objects.get(n)
        if o is None: missing.append(n)
        else: objs.append(o)
    col_ob = bpy.data.objects.get(cfg["col_obj"])
    if col_ob is None: missing.append(cfg["col_obj"])
    anchors = []
    for an in cfg["anchors"].keys():
        o = bpy.data.objects.get(an)
        if o is None: missing.append(an)
        else: anchors.append(o)
    if missing: raise RuntimeError("missing objects: %s" % missing)
    all_map = {o.name: o for o in objs}
    # ---- armature & skin
    arm = L.build_armature(cfg["arm_name"], place, cfg["bones"])
    print("armature:", arm.name, "bones:", len(arm.data.bones), [b.name for b in arm.data.bones])
    uncovered = [o.name for o in objs if o.name not in cfg["rigid"] and o.name not in cfg["weighted"]]
    if uncovered: raise RuntimeError("objects not skinned: %s" % uncovered)
    skin_stats = L.skin_meshes(arm, all_map, cfg["rigid"], cfg["weighted"])
    for k, v in skin_stats.items(): print("  skin %-38s %s" % (k, v))
    anc_par = L.parent_anchors(arm, cfg["anchors"])
    print("anchors parented:", anc_par)
    # ---- actions
    clip_acts = []
    for clip in cfg["clips"]:
        act = L.build_action(arm, clip)
        clip_acts.append((clip, act))
        print("  action %-18s dur=%.2fs keys=%d bones=%d" % (clip["name"], clip["dur"], sum(len(v) for v in clip["keys"].values()), len(clip["keys"])))
    # ---- previews
    L.PREVIEW_DIR and os.makedirs(L.PREVIEW_DIR, exist_ok=True)
    L.prepare_preview_visibility(asset_id, place)
    cam = cfg["cam"]; cam["id"] = asset_id
    shot_files = []
    for (cname, t, label) in cfg["shots"]:
        act = dict((c["name"], a) for (c, a) in clip_acts).get(cname)
        if act is None: continue
        fp = os.path.join(L.PREVIEW_DIR, "anim_%s_%s.png" % (asset_id, label))
        L.render_pose(arm, act, t, fp, cam, place, res=768)
        shot_files.append(fp)
    # ---- NLA + export
    arm.animation_data.action = None
    L.setup_nla(arm, clip_acts)
    print("NLA tracks:", [(t.name, [(s.name, s.frame_start, s.frame_end) for s in t.strips]) for t in arm.animation_data.nla_tracks])
    # canonical rename before export
    canon = canon_maps(asset_id); renamed = []
    for bn, cn in canon.items():
        ob = bpy.data.objects.get(bn)
        if ob is None: print("  canon missing:", bn); continue
        other = bpy.data.objects.get(cn)
        if other is not None and other is not ob:
            other.name = cn + "__tmp_" + asset_id
        renamed.append((ob, bn)); ob.name = cn
    all_names_export = [o.name for o in objs] + ([col_ob.name] if col_ob else []) + [a.name for a in anchors] + [arm.name]
    os.makedirs(L.EXPORT_DIR, exist_ok=True)
    fp = os.path.join(L.EXPORT_DIR, "%s_anim.glb" % asset_id)
    size = L.export_anim_glb(arm, objs + ([col_ob] if col_ob else []), anchors, place, fp, asset_id)
    for ob, orig in renamed: ob.name = orig
    # ---- verify
    expect_clips = [(c["name"], c["dur"]) for c in cfg["clips"]]
    ok, info, problems = L.parse_glb_anim(fp, expect_clips, len(cfg["bones"]), len(objs), all_names_export)
    # real reimport check
    print("\n真实重导入校验 (仅内存, 不保存):")
    existing = set(o.name for o in bpy.data.objects); existing_act = set(a.name for a in bpy.data.actions)
    try:
        bpy.ops.import_scene.gltf(filepath=fp)
        new_objs = [o for o in bpy.data.objects if o.name not in existing]
        new_acts = [a for a in bpy.data.actions if a.name not in existing_act]
        arm_imp = [o for o in new_objs if o.type == 'ARMATURE']
        print("  导入对象 %d (骨架 %d: %s) | 新动作 %d: %s" % (len(new_objs), len(arm_imp), [o.name for o in arm_imp],
              len(new_acts), sorted(a.name for a in new_acts)[:12]))
        ok_imp = len(arm_imp) == 1 and len(arm_imp[0].data.bones) == len(cfg["bones"]) and len(new_acts) >= len(expect_clips)
        if not ok_imp: problems.append("重导入校验不一致 (骨架 %d 动作 %d)" % (len(arm_imp), len(new_acts)))
        for o in new_objs: bpy.data.objects.remove(o, do_unlink=True)
        for a in new_acts: bpy.data.actions.remove(a)
    except Exception as e:
        print("  reimport fail:", repr(e)); problems.append("reimport fail: %r" % e); ok_imp = False
    # ---- report
    lines = []
    lines.append("阶段 B 骨骼动画导出报告 (%s / %s_anim.glb) —— 敌人 · 骨骼动画 (蒙皮 glb)" % (asset_id, asset_id))
    lines.append("  文件名        : //export/%s_anim.glb  (%d bytes = %.2f MB)" % (asset_id, size, size / 1048576.0))
    lines.append("  性质          : 阶段 B 蒙皮 glb (skin + animation); 阶段 A 静态 glb export/%s.glb 保持不变" % asset_id)
    lines.append("  骨架          : %s (%d 骨: %s)" % (arm.name, len(cfg["bones"]), ", ".join(b[0] for b in cfg["bones"])))
    lines.append("  蒙皮          : 刚性子骨: %s" % ", ".join("%s→%s" % (k, v) for k, v in cfg["rigid"].items()))
    lines.append("                 邻近骨混合 (≤2 影响/顶点, 权重和=1): %s" % ", ".join("%s[%s]" % (k, "+".join(v)) for k, v in cfg["weighted"].items()))
    lines.append("  覆盖层        : 随骨骼蒙皮 (阶段 A 的隐藏/显示开关仍按对象名/节点名控制)")
    lines.append("  锚点父级      : %s (静置世界坐标与阶段 A 一致; 随骨骼运动)" % ", ".join("%s→%s" % (k, v) for k, v in anc_par.items()))
    lines.append("  CLIP 列表 (%d 个; 名称/时长对齐 敌人动画设计.md; 原地无水平位移; 采样 30fps):" % len(expect_clips))
    got = info.get("durations", {})
    for c in cfg["clips"]:
        lines.append("    %-18s 目标 %.2fs  实测 %.3fs  通道≈%s  %s | %s" % (c["name"], c["dur"], got.get(c["name"], -1), "-", "循环" if c.get("loop") else "一次", c.get("notes", "")))
    lines.append("  GLB 解析校验  : %s (三角面 %d, 蒙皮网格 %d, 材质 %s, 权重和最大误差 %.5f, joints %d)" %
                 ("PASS" if ok else "FAIL: " + "; ".join(problems), info.get("total_tris", 0), info.get("skinned", 0), info.get("mats", []), info.get("wsum_err", 0.0), info.get("njoints", 0)))
    lines.append("  真实重导入    : %s" % ("一致" if ok_imp else "不一致"))
    lines.append("  说明          : %s" % cfg["notes"])
    lines.append("  PART 说明     : %s" % ("可动件已改由骨骼驱动 (见 蒙皮 段), 阶段 B 不再用 PART_* 枢轴程序驱动; 节点名仍保留" if cfg["rigid"] else "无 PART 可动件 (全部网格蒙皮)"))
    lines.append("  预览          : " + ", ".join("//previews/" + os.path.basename(f) for f in shot_files))
    lines.append("  主工程        : 未保存修改 (ThreeTowers.blend 保持阶段 A 状态); 本 glb 导出时已归零到原点 (正面 -Y / glTF +Z)")
    rp = os.path.join(L.EXPORT_DIR, "%s_anim_export_report.txt" % asset_id)
    with open(rp, "w", encoding="utf-8") as f: f.write("\n".join(lines) + "\n")
    print("\n" + "=" * 78); print("\n".join(lines)); print("=" * 78)
    print("报告:", rp)
    print("总耗时 %.2fs | %s" % (time.time() - t0, "PASS" if (ok and ok_imp) else "FAIL"))


if __name__ == "__main__":
    main()

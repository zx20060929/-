# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 B（骨骼动画）通用库 —— 骨架创建 / 自动蒙皮 / 动作生成 / NLA 导出 / GLB 校验
# 约定: 不保存主工程 ThreeTowers.blend (只读加载 → 内存建模 → 导出 export/<EnemyID>_anim.glb → 退出丢弃)
import bpy, math, os, json, struct
from mathutils import Vector, Quaternion, Euler, Matrix
import numpy as np

FPS = 30
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
PREVIEW_DIR = os.path.join(ROOT, "previews")
EXPORT_DIR = os.path.join(ROOT, "export")


def K(rx=0.0, ry=0.0, rz=0.0, loc=None, s=None):
    return ((rx, ry, rz), loc, s)


def get_scene():
    scn = bpy.data.scenes.get("Scene") or bpy.context.scene
    try: bpy.context.window.scene = scn
    except Exception as e: print("window.scene:", e)
    return scn


# ----------------------------------------------------------------------------- armature
def build_armature(name, place, bones):
    """bones: list of (bone_name, head_rel, tail_rel, parent_or_None); returns armature object placed at `place`"""
    scn = get_scene()
    ad = bpy.data.armatures.new(name + "_Data")
    ao = bpy.data.objects.new(name, ad)
    scn.collection.objects.link(ao)
    ao.location = Vector(place)
    for o in bpy.context.view_layer.objects: o.select_set(False)
    ao.select_set(True); bpy.context.view_layer.objects.active = ao
    bpy.ops.object.mode_set(mode='EDIT')
    ebs = {}
    for (bn, h, t, par) in bones:
        eb = ad.edit_bones.new(bn)
        eb.head = Vector(h); eb.tail = Vector(t); eb.roll = 0.0
        ebs[bn] = eb
    for (bn, h, t, par) in bones:
        if par:
            ebs[bn].parent = ebs[par]; ebs[bn].use_connect = False
    bpy.ops.object.mode_set(mode='OBJECT')
    for pb in ao.pose.bones:
        pb.rotation_mode = 'QUATERNION'
    return ao


def _bone_segments_world(arm_obj, bone_names):
    """world-space polylines for bones (7 samples along each bone)"""
    M = np.array(arm_obj.matrix_world, dtype=np.float64)
    out = {}
    for bn in bone_names:
        b = arm_obj.data.bones.get(bn)
        if b is None: continue
        h = np.array(b.head_local, dtype=np.float64); t_ = np.array(b.tail_local, dtype=np.float64)
        ts = np.linspace(0.0, 1.0, 7)[:, None]
        pts = h[None, :] * (1 - ts) + t_[None, :] * ts
        out[bn] = pts @ M[:3, :3].T + M[:3, 3]
    return out


def skin_meshes(arm_obj, obj_map, rigid_map, weighted_map):
    """obj_map: {name: object}; rigid_map {obj: bone}; weighted_map {obj: [candidate bones]} (inverse-distance 2-bone blend)"""
    bpy.context.view_layer.update()
    all_bones = set()
    for v in rigid_map.values(): all_bones.add(v)
    for v in weighted_map.values(): all_bones.update(v)
    segs = _bone_segments_world(arm_obj, all_bones)
    stats = {}
    for oname, bone in rigid_map.items():
        ob = obj_map[oname]; me = ob.data; n = len(me.vertices)
        for vg in list(ob.vertex_groups): ob.vertex_groups.remove(vg)
        vg = ob.vertex_groups.new(name=bone)
        vg.add(list(range(n)), 1.0, 'REPLACE')
        _add_arm_mod(ob, arm_obj)
        stats[oname] = dict(mode="rigid", bone=bone, verts=n)
    for oname, cands in weighted_map.items():
        ob = obj_map[oname]; me = ob.data; n = len(me.vertices)
        co = np.empty(n * 3, np.float32); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3).astype(np.float64)
        M = np.array(ob.matrix_world, dtype=np.float64)
        w = co @ M[:3, :3].T + M[:3, 3]
        D = np.zeros((n, len(cands)), np.float64)
        for j, bn in enumerate(cands):
            pts = segs[bn]
            D[:, j] = np.sqrt(((w[:, None, :] - pts[None, :, :]) ** 2).sum(axis=2)).min(axis=1)
        order = np.argsort(D, axis=1)
        d1 = D[np.arange(n), order[:, 0]]; d2 = D[np.arange(n), order[:, 1]]
        w1 = 1.0 / (d1 + 0.03) ** 4; w2 = 1.0 / (d2 + 0.03) ** 4
        use2 = (d2 < d1 * 1.9 + 0.06) & (d2 < 0.45)
        a1 = np.where(use2, w1 / (w1 + w2), 1.0); a2 = np.where(use2, w2 / (w1 + w2), 0.0)
        drop = a2 < 0.04
        a1 = np.where(drop, 1.0, a1); a2 = np.where(drop, 0.0, a2)
        for vg in list(ob.vertex_groups): ob.vertex_groups.remove(vg)
        vgs = {bn: ob.vertex_groups.new(name=bn) for bn in cands}
        cnt2 = 0
        for i in range(n):
            b1 = cands[order[i, 0]]; vgs[b1].add([i], float(a1[i]), 'REPLACE')
            if a2[i] > 0:
                b2 = cands[order[i, 1]]; vgs[b2].add([i], float(a2[i]), 'REPLACE'); cnt2 += 1
        _add_arm_mod(ob, arm_obj)
        stats[oname] = dict(mode="blend", cands=list(cands), verts=n, blended=cnt2)
    return stats


def _add_arm_mod(ob, arm_obj):
    for m in list(ob.modifiers):
        if m.type == 'ARMATURE': ob.modifiers.remove(m)
    mod = ob.modifiers.new("Armature", 'ARMATURE'); mod.object = arm_obj
    mod.use_vertex_groups = True


def parent_anchors(arm_obj, anchor_parent_map):
    out = {}
    for aname, bone in anchor_parent_map.items():
        ob = bpy.data.objects.get(aname)
        if ob is None: print("anchor missing:", aname); continue
        mw = ob.matrix_world.copy()
        ob.parent = arm_obj; ob.parent_type = 'BONE'; ob.parent_bone = bone
        bpy.context.view_layer.update()
        ob.matrix_world = mw
        bpy.context.view_layer.update()
        out[aname] = bone
    return out


# ----------------------------------------------------------------------------- actions / clips
def _slerp_safe_quat(rest_q, rot):
    W = Euler((math.radians(rot[0]), math.radians(rot[1]), math.radians(rot[2])), 'XYZ').to_quaternion()
    return rest_q.inverted() @ W @ rest_q


def build_action(arm_obj, clip):
    """clip: dict(name, dur, keys={bone: [K(...), ...]}); returns action"""
    if arm_obj.animation_data is None: arm_obj.animation_data_create()
    act = bpy.data.actions.new(clip["name"]); act.use_fake_user = True
    arm_obj.animation_data.action = act
    try:
        if hasattr(arm_obj.animation_data, "action_slot") and len(act.slots) > 0:
            arm_obj.animation_data.action_slot = act.slots[0]
    except Exception: pass
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = 'QUATERNION'; pb.rotation_quaternion = (1, 0, 0, 0); pb.location = (0, 0, 0); pb.scale = (1, 1, 1)
    for bn, klist in clip["keys"].items():
        pb = arm_obj.pose.bones.get(bn)
        if pb is None: print("  bone missing in rig:", bn); continue
        rest_q = pb.bone.matrix_local.to_quaternion()
        prev_q = None
        for item in sorted(klist, key=lambda x: x[0]):
            t = item[0]; kk = item[1] if len(item) > 1 else ((0, 0, 0), None, None)
            if isinstance(kk, (tuple, list)) and len(kk) == 3 and isinstance(kk[0], (tuple, list)):
                rot = kk[0] or (0, 0, 0); loc = kk[1] or (0, 0, 0); sc = kk[2]
            else:
                rot = (0, 0, 0); loc = (0, 0, 0); sc = None
            q = _slerp_safe_quat(rest_q, rot)
            if prev_q is not None and q.dot(prev_q) < 0.0:
                q = -q
            prev_q = q.copy()
            pb.rotation_quaternion = q
            pb.location = rest_q.inverted() @ Vector(loc)
            pb.scale = (sc, sc, sc) if sc is not None else (1, 1, 1)
            f = int(round(t * FPS))
            pb.keyframe_insert("rotation_quaternion", frame=f)
            pb.keyframe_insert("location", frame=f)
            if sc is not None:
                pb.keyframe_insert("scale", frame=f)
    return act


def setup_nla(arm_obj, clip_acts):
    ad = arm_obj.animation_data
    ad.action = None
    for tr in list(ad.nla_tracks): ad.nla_tracks.remove(tr)
    for (clip, act) in clip_acts:
        dur = clip["dur"]; nf = int(round(dur * FPS))
        tr = ad.nla_tracks.new(); tr.name = clip["name"]
        st = tr.strips.new(clip["name"], 0, act); st.name = clip["name"]
        try:
            if hasattr(st, "action_slot") and len(act.slots) > 0: st.action_slot = act.slots[0]
        except Exception: pass
        st.action_frame_start = 0.0; st.action_frame_end = float(nf)
        st.frame_start = 0.0; st.frame_end = float(nf)
    ad.use_nla = True


# ----------------------------------------------------------------------------- previews
def render_pose(arm_obj, act, t, fp, cam_info, place, res=768):
    scn = get_scene()
    arm_obj.animation_data.use_nla = False
    arm_obj.animation_data.action = act
    try:
        if hasattr(arm_obj.animation_data, "action_slot") and len(act.slots) > 0:
            arm_obj.animation_data.action_slot = act.slots[0]
    except Exception: pass
    scn.frame_set(int(round(t * FPS)))
    bpy.context.view_layer.update()
    cam = bpy.data.objects.get("PreviewCam_" + cam_info["id"])
    if cam is None: print("  camera missing"); return None
    cam.data.lens = cam_info["lens"]; cam.location = Vector(place) + Vector(cam_info["loc"])
    cam.rotation_euler = (Vector(place) + Vector(cam_info["tgt"]) - Vector(cam.location)).to_track_quat('-Z', 'Y').to_euler()
    scn.camera = cam
    scn.render.resolution_x = res; scn.render.resolution_y = res; scn.render.resolution_percentage = 100; scn.render.filepath = fp
    bpy.ops.render.render(write_still=True); print("  rendered:", fp, os.path.exists(fp))
    return fp


def prepare_preview_visibility(asset_id, place):
    """仅显示敌方主体/覆盖层集合 + 预览灯架集合; M_Corrupt 用 DITHERED 加速预览 (不保存 blend)"""
    scn = get_scene()
    rig_name = "PreviewRig_" + asset_id
    keep_render = set()
    for c in bpy.data.collections:
        if c.name.startswith("Enemy_" + asset_id): keep_render.add(c.name)
    keep_render.add(rig_name)
    for c in bpy.data.collections:
        c.hide_render = (c.name not in keep_render); c.hide_viewport = (c.name not in keep_render)
    rig = bpy.data.collections.get(rig_name)
    if rig is not None:
        rig.hide_render = False; rig.hide_viewport = False
        for o in rig.objects: o.hide_render = False
    for cname in ("Enemy_" + asset_id, "Enemy_%s_Overlay_Corrupt" % asset_id):
        c = bpy.data.collections.get(cname)
        if c is not None:
            c.hide_render = False; c.hide_viewport = False
    for o in list(bpy.data.objects):
        if o.name.startswith("PreviewGround_") or o.name.startswith("PreviewCam_"):
            o.hide_render = False
    mc = bpy.data.materials.get("M_Corrupt")
    if mc is not None and getattr(mc, "surface_render_method", None) is not None:
        try: mc.surface_render_method = 'DITHERED'
        except Exception: pass
    lp_ground_ok = True
    try: scn.camera = bpy.data.objects.get("PreviewCam_" + asset_id)
    except Exception: pass
    # 让 3D 预览相机看到地面: 直接渲染即可 (render 使用各集合 hide_render)


# ----------------------------------------------------------------------------- export & verify
def export_anim_glb(arm_obj, asset_objs, asset_anchors, place, fp, asset_id):
    """zero to origin: armature & mesh objects -place (anchors parented to armature follow automatically)"""
    scn = get_scene()
    scn.render.fps = FPS
    pl = Vector(place)
    arm_obj.location = arm_obj.location - pl
    for o in asset_objs:
        if o is None: continue
        if o.parent is not arm_obj and o.parent_type != 'BONE':
            o.location = o.location - pl
        o.hide_render = False; o.hide_viewport = False
        try: o.hide_set(False)
        except Exception: pass
    for an in asset_anchors:
        an.hide_render = False; an.hide_viewport = False
        try: an.hide_set(False)
        except Exception: pass
    for zn in ("Enemy_" + asset_id, "Enemy_%s_Overlay_Corrupt" % asset_id, "Enemy_%s_Collision" % asset_id, "Enemy_%s_Anchors" % asset_id):
        c = bpy.data.collections.get(zn)
        if c: c.hide_viewport = False
    bpy.context.view_layer.update()
    rna = bpy.ops.export_scene.gltf.get_rna_type().properties
    props = list(rna.keys())
    kw = dict(filepath=fp, export_format='GLB', use_selection=True)
    opt = dict(export_apply=False, export_yup=True, export_texcoords=True, export_normals=True, export_tangents=False,
               export_materials='EXPORT', export_cameras=False, export_lights=False, export_animations=True,
               export_extras=False, export_skins=True, export_morph=False, export_all_vertex_colors=False,
               export_active_vertex_color_when_no_material=True, use_renderable=False, use_visible=False,
               export_shared_accessors=False, export_animation_mode='NLA_TRACKS', export_force_sampling=True,
               export_anim_single_armature=True, export_anim_slide_to_zero=True, export_def_bones=False,
               export_hierarchy_flatten_bones=False, export_optimize_animation_size=False, export_leaf_bone=False,
               export_reset_pose_bones=True, export_bake_animation=False)
    for k, v in opt.items():
        if k in props:
            if k in ("export_materials", "export_animation_mode"):
                mats_enum = [i.identifier for i in rna[k].enum_items]
                if v not in mats_enum: print("  enum fallback", k, v, mats_enum); continue
            kw[k] = v
    if "export_vertex_color" in props:
        items = [i.identifier for i in rna["export_vertex_color"].enum_items]
        kw["export_vertex_color"] = 'ACTIVE' if 'ACTIVE' in items else ('MATERIAL' if 'MATERIAL' in items else items[0])
    print("  export kw:", {k: v for k, v in kw.items() if k != 'filepath'})
    for o in bpy.context.view_layer.objects: o.select_set(False)
    arm_obj.select_set(True)
    for o in asset_objs + asset_anchors:
        if o is not None: o.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    res = bpy.ops.export_scene.gltf(**kw)
    print("  export result:", res, os.path.getsize(fp) if os.path.exists(fp) else 0)
    return os.path.getsize(fp) if os.path.exists(fp) else 0


def parse_glb_anim(fp, expect_clips, expect_joints, expect_meshes, expect_name_prefixes):
    """parse glb: animations (names/durations/channels), skins, skinned meshes JOINTS_0/WEIGHTS_0, weights sum, materials, names"""
    print("\n" + "=" * 78); print("GLB 解析校验:", os.path.basename(fp)); print("=" * 78)
    with open(fp, "rb") as f: data = f.read()
    magic, ver, length = struct.unpack("<4sII", data[:12]); assert magic == b"glTF" and ver == 2
    off = 12; g = None; binc = b""
    while off < len(data):
        clen, ctype = struct.unpack("<I4s", data[off:off + 8]); ch = data[off + 8: off + 8 + clen]
        if ctype == b"JSON": g = json.loads(ch.decode("utf-8"))
        elif ctype == b"BIN\x00": binc = ch
        off += 8 + clen
    acc = g.get("accessors", []); bvs = g.get("bufferViews", []); nodes = g.get("nodes", [])
    def read_acc(i):
        a = acc[i]; bv = bvs[a["bufferView"]]; ct = a["componentType"]; ty = a["type"]
        ncomp = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[ty]
        dt = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}[ct]
        start = bv.get("byteOffset", 0) + a.get("byteOffset", 0); cnt = a["count"]
        arr = np.frombuffer(binc, dtype=dt, count=cnt * ncomp, offset=start).reshape(cnt, ncomp).copy()
        if a.get("normalized"):
            arr = arr.astype(np.float32) / {5121: 255.0, 5123: 65535.0}[ct]
        return arr
    node_names = [n.get("name", "?") for n in nodes]
    skins = g.get("skins", []); anims = g.get("animations", [])
    meshes = g.get("meshes", [])
    mats = sorted(m.get("name", "?") for m in g.get("materials", []))
    problems = []; info = {}
    # skins
    print("  nodes %d | skins %d | animations %d | meshes %d | materials %s" % (len(nodes), len(skins), len(anims), len(meshes), mats))
    for s_ in skins:
        print("    skin %-24s joints=%d" % (s_.get("name", "?"), len(s_.get("joints", []))))
    if len(skins) != 1: problems.append("skins 数量 %d (应为 1)" % len(skins))
    if skins and len(skins[0].get("joints", [])) != expect_joints:
        problems.append("joint 数 %d != %d" % (len(skins[0]["joints"]), expect_joints))
    # animations
    print("  animations:")
    got = {}
    for a in anims:
        nm = a.get("name", "?"); chs = a.get("channels", []); smp = a.get("samplers", [])
        dur = 0.0; tmin = 1e9
        for s_ in smp:
            ta = acc[s_["input"]]
            if "max" in ta: dur = max(dur, float(ta["max"][0]))
            if "min" in ta: tmin = min(tmin, float(ta["min"][0]))
        tgt = {}
        for c_ in chs:
            tgt[c_["target"]["path"]] = tgt.get(c_["target"]["path"], 0) + 1
        got[nm] = dur
        print("    %-18s dur=%.3fs (t0=%.3f) channels=%d %s" % (nm, dur, tmin, len(chs), tgt))
    for (cn, cd) in expect_clips:
        if cn not in got: problems.append("缺 clip %s" % cn)
        elif abs(got[cn] - cd) > 0.05: problems.append("%s 时长 %.3f != %.2f (±0.05)" % (cn, got[cn], cd))
    for nm in got:
        if nm not in [c[0] for c in expect_clips]: problems.append("多余 clip %s" % nm)
    info["durations"] = got
    # meshes: JOINTS/WEIGHTS for skinned, weights sum & joint range
    skinned = 0; total_tris = 0; wsum_err = 0.0; jmax = 0; njoints = len(skins[0]["joints"]) if skins else 0
    for mi, m in enumerate(meshes):
        mname = m.get("name", "?")
        tris = 0; attrs_all = set(); has_mat = 0
        for prim in m.get("primitives", []):
            a = prim["attributes"]; attrs_all |= set(a.keys())
            tris += acc[prim["indices"]]["count"] // 3 if "indices" in prim else acc[a["POSITION"]]["count"] // 3
            if "material" in prim: has_mat += 1
            if "JOINTS_0" in a and "WEIGHTS_0" in a:
                J = read_acc(a["JOINTS_0"]); W = read_acc(a["WEIGHTS_0"]).astype(np.float64)
                wsum = W.sum(axis=1); wsum_err = max(wsum_err, float(np.abs(wsum - 1.0).max())); jmax = max(jmax, int(J.max()))
        total_tris += tris
        if "JOINTS_0" in attrs_all:
            skinned += 1
        elif not mname.startswith("COL_"):
            problems.append("非 COL 网格未蒙皮: %s" % mname)
        if mname.startswith("COL_"):
            if attrs_all & {"JOINTS_0", "WEIGHTS_0"} or has_mat: problems.append("COL 带蒙皮或材质: %s" % mname)
        print("    mesh %-30s tris=%4d attrs=%s" % (mname, tris, ",".join(sorted(attrs_all))))
    if wsum_err > 1e-3: problems.append("权重和偏差 %.4f" % wsum_err)
    if jmax >= njoints: problems.append("JOINTS 越界 %d >= %d" % (jmax, njoints))
    info.update(dict(total_tris=total_tris, skinned=skinned, wsum_err=wsum_err, jmax=jmax, njoints=njoints, mats=mats))
    # names required
    for pref in expect_name_prefixes:
        if not any(n.startswith(pref) for n in node_names): problems.append("缺节点/骨骼前缀 %s" % pref)
    missing = [n for n in expect_name_prefixes if n in ("ANCHOR_weak", "ANCHOR_fx_smoke") or n.startswith("PART_") or n.startswith("OVERLAY_") or n.startswith("COL_") or n.endswith("_Body") or n.endswith("_Cuirass")]
    info["node_names"] = node_names
    ok = not problems
    print("  校验: %s (三角面 %d, 蒙皮网格 %d, 权重和误差 %.5f, joint 最大索引 %d/%d)%s" %
          ("PASS" if ok else "FAIL", total_tris, skinned, wsum_err, jmax + 1 if jmax else 0, njoints, "" if ok else " 问题: " + "; ".join(problems)))
    return ok, info, problems

# Blender 5.1 后台脚本：缩放 CC0 村民基体并同步蒙皮骨骼 rest、剥离形态键、改服装色、导出无动画 GLB。
# 用法：
#   blender.exe --background --factory-startup --python tools/experience/build_miya_blender.py -- <src.glb> <out.glb> <uniform_scale>
import json
import sys

import bpy  # pyright: ignore[reportMissingImports]


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    src, out, s = argv[0], argv[1], float(argv[2])

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=src)

    # 清动画（动作稍后由纯 Python 合并精确 5 个 CC0 clip）
    for obj in bpy.context.scene.objects:
        if obj.animation_data:
            obj.animation_data_clear()
    for act in list(bpy.data.actions):
        bpy.data.actions.remove(act)

    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    arms = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    assert arms, "导入基体没有 Armature"

    # scale 由外层 Python 直接从源 glTF POSITION accessor 计算（避免 Blender 蒙皮对象局部原点偏移干扰）
    print(f"[miya-blender] uniform scale={s:.6f}")

    # 在世界空间等比缩放顶点（对象 matrix_world 不动，避免父子双重缩放；等价于缩放后 Apply Scale 且 scale=1）
    for o in meshes:
        mw = o.matrix_world.copy()
        inv = mw.inverted()
        for v in o.data.vertices:
            v.co = inv @ ((mw @ v.co) * s)
        o.data.update()
        # 形态键由 export_morph=False 与后续 compact_character 双重剥离
        o.scale = (1.0, 1.0, 1.0)

    # 同步缩放骨骼 rest（head/tail 在世界空间乘 s；骨 roll/朝向不变，rest 平移与顶点一致缩放 -> IBM 自动一致）
    for arm in arms:
        mw = arm.matrix_world.copy()
        inv = mw.inverted()
        bpy.context.view_layer.objects.active = arm
        bpy.ops.object.mode_set(mode="EDIT")
        for eb in arm.data.edit_bones:
            eh = inv @ ((mw @ eb.head) * s)
            et = inv @ ((mw @ eb.tail) * s)
            eb.head = eh
            eb.tail = et
        bpy.ops.object.mode_set(mode="OBJECT")
        arm.scale = (1.0, 1.0, 1.0)


    # 服装材质改暖杏/米黄（白名单 cloth_ / NeckTowel，显式排除 Face/Skin/Eye/Hair/Body/眼睛等）
    avoid = ("face", "skin", "eye", "hair", "body", "mouth", "brow", "lash", "teeth")
    warm_apricot = (0.85, 0.58, 0.30, 1.0)
    warm_cream = (0.93, 0.86, 0.70, 1.0)
    recolored = []
    for mat in bpy.data.materials:
        low = mat.name.lower()
        if any(tok in low for tok in avoid):
            continue
        if not low.startswith(("cloth_", "necktowel")):
            continue
        rgba = warm_apricot if ("top" in low or "sleeve" in low) else warm_cream
        if "trim" in low:
            rgba = warm_apricot
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF") if mat.node_tree else None
        if bsdf is not None:
            inp = bsdf.inputs.get("Base Color")
            if inp is not None:
                for link in list(inp.links):
                    mat.node_tree.links.remove(link)
                inp.default_value = rgba
            m_in = bsdf.inputs.get("Metallic")
            if m_in is not None:
                m_in.default_value = 0.0
            r_in = bsdf.inputs.get("Roughness")
            if r_in is not None:
                r_in.default_value = 0.85
        mat.diffuse_color = rgba
        recolored.append(mat.name)

    bpy.ops.object.select_all(action="SELECT")
    kwargs = {
        "filepath": out,
        "export_format": "GLB",
        "export_animations": False,
        "export_skins": True,
        "export_morph": False,
        "export_yup": True,
        "export_apply": False,
    }
    try:
        bpy.ops.export_scene.gltf(**kwargs)
    except TypeError:
        kwargs.pop("export_skins", None)
        bpy.ops.export_scene.gltf(**kwargs)

    meta = {"scaleApplied": s, "recoloredMaterials": sorted(set(recolored))}
    print("[miya-blender-meta] " + json.dumps(meta, ensure_ascii=False))


if __name__ == "__main__":
    main()

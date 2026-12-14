# -*- coding: utf-8 -*-
# 重渲场景总览预览 (统一户外灯光预设): terrain_oblique_south / overview_three_assets / overview_all_landmarks
# 用法: blender -b ThreeTowers.blend -P scripts/rerender_scene_previews.py
import bpy, os, sys, math, time
from mathutils import Vector, Euler
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
if os.path.dirname(os.path.abspath(__file__)) not in sys.path:
    sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import lighting_preset as lp
PREVIEW_DIR = os.path.join(ROOT, "previews")

def main():
    t0 = time.time(); scn = bpy.context.scene
    lp.outdoor_world(scn); lp.configure_eevee(scn)
    for cl in bpy.data.collections:
        if cl.name in ("Terrain", "Grass", "River") or cl.name in ("BeaconTower", "Windmill", "Watermill", "Windwatch", "Tidegate", "Emberhold"):
            cl.hide_render = False
        else:
            cl.hide_render = True
    for o in bpy.data.objects:
        if o.type == 'MESH' and o.name.startswith("COL_"): o.hide_render = True
    old = bpy.data.collections.get("ScenePreview_Rig")
    if old:
        for o in list(old.objects): bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(old)
    rig = bpy.data.collections.new("ScenePreview_Rig"); scn.collection.children.link(rig)
    lp.add_suns(rig, "outdoor")
    cd = bpy.data.cameras.new("ScenePreviewCam"); cd.lens = 30; cd.clip_end = 3000
    cam = bpy.data.objects.new("ScenePreviewCam", cd); rig.objects.link(cam); scn.camera = cam
    def shot(name, loc, tgt, lens, res, frame=30):
        cam.data.lens = lens; cam.location = loc
        cam.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
        scn.render.resolution_x, scn.render.resolution_y = res; scn.render.resolution_percentage = 100
        scn.render.image_settings.file_format = 'PNG'
        scn.frame_set(frame)
        fp = os.path.join(PREVIEW_DIR, name); scn.render.filepath = fp
        bpy.ops.render.render(write_still=True); print("  rendered:", fp, os.path.exists(fp))
    shot("terrain_oblique_south.png", (2.0, -150.0, 122.0), (2.0, 42.0, 24.0), 22, (1280, 720))
    shot("overview_three_assets.png", (10.0, -175.0, 135.0), (0.0, 25.0, 22.0), 32, (1400, 900))
    shot("overview_all_landmarks.png", (25.0, -210.0, 150.0), (0.0, 30.0, 22.0), 28, (1400, 900))
    print("scene previews done in %.1fs" % (time.time() - t0))

if __name__ == "__main__":
    main()

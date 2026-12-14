# -*- coding: utf-8 -*-
# 《三塔之村》河流动画预览渲染 —— 俯瞰整张地图/整条河的 8s 无缝循环 (24fps x 192 帧)
# 用法: blender -b ThreeTowers.blend -P scripts/render_river_animation.py
# 输出: previews/river_flow_overview.mp4  与关键帧 previews/river_flow_key_XX.png
import bpy, os, math, time
from mathutils import Vector, Euler

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
PREVIEW_DIR = os.path.join(ROOT, "previews")
import sys as _sys
if os.path.dirname(os.path.abspath(__file__)) not in _sys.path: _sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import lighting_preset as lp
FPS = 24; LOOP_S = 8.0; F0 = 1; F1 = int(round(FPS * LOOP_S))     # 192 帧

def main():
    t0 = time.time(); scn = bpy.context.scene
    # 可见性: 只显示地形/草/河/六处建筑 (隐藏覆盖层/碰撞/各资产预览灯架)
    for cl in bpy.data.collections:
        if cl.name in ("Terrain", "Grass", "River") or cl.name in ("BeaconTower", "Windmill", "Watermill", "Windwatch", "Tidegate", "Emberhold"):
            cl.hide_render = False
        else:
            cl.hide_render = True
    for o in bpy.data.objects:
        if o.type == 'MESH' and o.name.startswith("COL_"): o.hide_render = True
    # 世界天空 + EEVEE 设置 (统一户外预设)
    lp.outdoor_world(scn); lp.configure_eevee(scn)
    # 临时灯光/相机集合
    old = bpy.data.collections.get("RiverAnim_Rig")
    if old:
        for o in list(old.objects): bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(old)
    rig = bpy.data.collections.new("RiverAnim_Rig"); scn.collection.children.link(rig)
    lp.add_suns(rig, "outdoor")
    cd = bpy.data.cameras.new("RiverAnimCam"); cd.lens = 29; cd.clip_end = 3000
    cam = bpy.data.objects.new("RiverAnimCam", cd); rig.objects.link(cam); scn.camera = cam
    loc = Vector((15.0, -70.0, 500.0)); tgt = Vector((15.0, 0.0, 0.0))
    cam.location = loc; cam.rotation_euler = (tgt - loc).to_track_quat('-Z', 'Y').to_euler()
    # 渲染参数
    r = scn.render
    r.engine = 'BLENDER_EEVEE'
    r.resolution_x = 1280; r.resolution_y = 720; r.resolution_percentage = 100
    r.fps = FPS; r.fps_base = 1.0
    scn.frame_start = F0; scn.frame_end = F1
    # 色彩管理/曝光由 lighting_preset.configure_eevee 统一设置 (AgX High Contrast)
    # 先出 4 张关键帧静帧 (PNG)
    r.image_settings.file_format = 'PNG'
    for idx, fr in enumerate((1, 49, 97, 145), 1):
        scn.frame_set(fr)
        fp = os.path.join(PREVIEW_DIR, "river_flow_key_%02d.png" % idx)
        r.filepath = fp
        t1 = time.time(); bpy.ops.render.render(write_still=True)
        print("key frame %d (f=%d) rendered in %.2fs -> %s" % (idx, fr, time.time() - t1, os.path.exists(fp)))
    # MP4 (H.264)
    mp4 = os.path.join(PREVIEW_DIR, "river_flow_overview.mp4")
    try: r.image_settings.media_type = 'VIDEO'
    except Exception as e: print("media_type VIDEO:", e)
    r.image_settings.file_format = 'FFMPEG'
    ff = r.ffmpeg
    for k, v in (("format", 'MPEG4'), ("codec", 'H264'), ("constant_rate_factor", 'HIGH'), ("ffmpeg_preset", 'GOOD'), ("audio_codec", 'NONE'), ("gopsize", 12)):
        try: setattr(ff, k, v)
        except Exception as e: print("ffmpeg set", k, "skip:", e)
    r.filepath = mp4
    r.use_file_extension = False
    scn.frame_set(F0)
    t1 = time.time()
    bpy.ops.render.render(animation=True)
    print("animation render done in %.1fs -> %s (%d bytes)" % (time.time() - t1, mp4, os.path.getsize(mp4) if os.path.exists(mp4) else -1))
    print("total %.1fs" % (time.time() - t0))

if __name__ == "__main__":
    main()

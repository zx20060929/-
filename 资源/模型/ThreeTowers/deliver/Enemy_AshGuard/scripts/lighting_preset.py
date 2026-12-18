# -*- coding: utf-8 -*-
# 《三塔之村》统一电影感黄昏灯光预设
# - 世界: 黄昏渐变 (相机光线看到明亮晚霞; 照明光线只给低强度冷蓝紫环境 → 拉高光比、阴影更深)
# - 灯光: 低角度暖金主光 + 冷蓝紫补光 + 橙红背光轮廓 + 弱暖地面反光
# - EEVEE: 64 采样 + 光线追踪 + Fast GI / 多阴影射线 + AgX High Contrast
# - 合成器: ColorBalance(冷暗部/暖高光) + 对比 + 饱和度 + 轻 Bloom + 暗角; 风景模式加 Mist 薄雾
# - scene_ready: 统一保存/视口状态 (隐藏全部预览灯架与 COL_*; 仅保留 Scene_Lighting + 环境 + 合成器)
import bpy, math, os
from mathutils import Vector, Euler

# ----------------------------------------------------------------------------- world
def _reset_world(scn):
    if scn.world is None:
        scn.world = bpy.data.worlds.new("World")
    scn.world.use_nodes = True
    nt = scn.world.node_tree
    for n in list(nt.nodes): nt.nodes.remove(n)
    return nt

def _dusk_split(scn, cam_strength, light_color, light_strength, stops, zmin, zmax):
    """Light Path 分光: Is Camera Ray=1 用晚霞渐变; 其它光线用低强度冷色环境光"""
    nt = _reset_world(scn)
    out = nt.nodes.new("ShaderNodeOutputWorld"); out.location = (760, 0)
    tc = nt.nodes.new("ShaderNodeTexCoord"); tc.location = (-820, 120)
    sep = nt.nodes.new("ShaderNodeSeparateXYZ"); sep.location = (-640, 120)
    mr = nt.nodes.new("ShaderNodeMapRange"); mr.location = (-460, 120)
    mr.inputs["From Min"].default_value = zmin; mr.inputs["From Max"].default_value = zmax
    ramp = nt.nodes.new("ShaderNodeValToRGB"); ramp.location = (-240, 120)
    cr = ramp.color_ramp
    cr.elements[0].position = stops[0][0]; cr.elements[0].color = (*stops[0][1], 1.0)
    cr.elements[1].position = stops[-1][0]; cr.elements[1].color = (*stops[-1][1], 1.0)
    for pos, col in stops[1:-1]:
        e = cr.elements.new(pos); e.color = (*col, 1.0)
    bgc = nt.nodes.new("ShaderNodeBackground"); bgc.name = "Background"; bgc.location = (60, 180)
    bgc.inputs["Strength"].default_value = float(cam_strength)
    bgl = nt.nodes.new("ShaderNodeBackground"); bgl.name = "BG_Light"; bgl.location = (60, -80)
    bgl.inputs["Color"].default_value = (*light_color, 1.0)
    bgl.inputs["Strength"].default_value = float(light_strength)
    lpn = nt.nodes.new("ShaderNodeLightPath"); lpn.location = (60, -340)
    mix = nt.nodes.new("ShaderNodeMixShader"); mix.location = (420, 0)
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    nt.links.new(sep.outputs["Z"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bgc.inputs["Color"])
    nt.links.new(lpn.outputs["Is Camera Ray"], mix.inputs["Fac"])
    nt.links.new(bgl.outputs["Background"], mix.inputs[1])
    nt.links.new(bgc.outputs["Background"], mix.inputs[2])
    nt.links.new(mix.outputs["Shader"], out.inputs["Surface"])

STUDIO_STOPS = [(0.00, (0.07, 0.05, 0.08)), (0.35, (0.34, 0.18, 0.22)), (0.55, (0.98, 0.48, 0.21)),
                (0.68, (0.50, 0.24, 0.34)), (1.00, (0.05, 0.07, 0.22))]
OUTDOOR_STOPS = [(0.00, (0.10, 0.06, 0.09)), (0.28, (0.55, 0.22, 0.22)), (0.48, (1.00, 0.48, 0.20)),
                 (0.64, (0.62, 0.27, 0.40)), (1.00, (0.06, 0.09, 0.30))]

def studio_world(scn):
    """电影感黄昏影棚: 晚霞渐变背景 + 低强度冷蓝紫环境光 + studio 合成器"""
    _dusk_split(scn, 0.60, (0.22, 0.24, 0.46), 0.34, STUDIO_STOPS, -0.95, 0.35)
    setup_compositor(scn, "studio")

def outdoor_world(scn, strength=0.85):
    """电影感黄昏户外: 晚霞天空 + 低强度冷蓝紫环境光 + landscape 合成器(薄雾)"""
    light_strength = 0.18 + 0.16 * float(strength)
    _dusk_split(scn, strength, (0.18, 0.23, 0.50), light_strength, OUTDOOR_STOPS, -0.85, 0.35)
    scn.world.mist_settings.use_mist = True
    scn.world.mist_settings.start = 120.0; scn.world.mist_settings.depth = 250.0
    try: scn.world.mist_settings.falloff = 'QUADRATIC'
    except Exception: pass
    setup_compositor(scn, "landscape")

def dusk_world(scn, strength=0.68):
    outdoor_world(scn, strength=strength)

def flat_world(scn, rgb, strength=1.0):
    """纯色世界 (远景剪影/无合成器)"""
    nt = _reset_world(scn)
    out = nt.nodes.new("ShaderNodeOutputWorld"); out.location = (300, 0)
    bg = nt.nodes.new("ShaderNodeBackground"); bg.name = "Background"; bg.location = (60, 0)
    bg.inputs["Color"].default_value = (float(rgb[0]), float(rgb[1]), float(rgb[2]), 1.0)
    bg.inputs["Strength"].default_value = float(strength)
    nt.links.new(bg.outputs["Background"], out.inputs["Surface"])
    try:
        scn.compositing_node_group = None
        scn.use_nodes = False
    except Exception: pass

# ----------------------------------------------------------------------------- lights
SUN_PRESETS = {
    "studio": [
        ("PreviewKey", 9.0, (1.0, 0.64, 0.38), (68.0, 0.0, -58.0), 3.5),
        ("PreviewFill", 1.5, (0.40, 0.50, 1.0), (58.0, 0.0, 55.0), 16.0),
        ("PreviewRim", 3.0, (1.0, 0.42, 0.24), (-16.0, 0.0, 158.0), 4.0),
        ("PreviewBounce", 0.65, (0.90, 0.52, 0.33), (165.0, 0.0, 20.0), 30.0),
    ],
    "outdoor": [
        ("PreviewKey", 8.6, (1.0, 0.62, 0.34), (68.0, 0.0, -58.0), 3.5),
        ("PreviewFill", 1.35, (0.38, 0.48, 1.0), (58.0, 0.0, 140.0), 14.0),
        ("PreviewRim", 2.6, (1.0, 0.42, 0.24), (-16.0, 0.0, 160.0), 4.0),
        ("PreviewBounce", 0.45, (0.90, 0.52, 0.33), (165.0, 0.0, 20.0), 30.0),
    ],
}
SCENE_SUNS = [
    ("SceneKey", 7.8, (1.0, 0.62, 0.34), (68.0, 0.0, -58.0), 3.5),
    ("SceneFill", 1.1, (0.38, 0.48, 1.0), (58.0, 0.0, 55.0), 16.0),
    ("SceneRim", 2.4, (1.0, 0.42, 0.24), (-16.0, 0.0, 160.0), 4.0),
    ("SceneBounce", 0.40, (0.90, 0.52, 0.33), (165.0, 0.0, 20.0), 30.0),
]

def _make_suns(col, specs):
    objs = []
    for (name, energy, color, rot, angle) in specs:
        ld = bpy.data.lights.new(name, 'SUN'); ld.energy = energy; ld.color = color; ld.angle = math.radians(angle)
        ob = bpy.data.objects.new(name, ld); col.objects.link(ob)
        ob.rotation_euler = Euler([math.radians(a) for a in rot], 'XYZ'); objs.append(ob)
    return objs

def add_suns(col, style="studio"):
    return _make_suns(col, SUN_PRESETS.get(style, SUN_PRESETS["studio"]))

# ----------------------------------------------------------------------------- render settings
def configure_eevee(scn, exposure=-0.05):
    try: scn.render.engine = 'BLENDER_EEVEE'
    except Exception as e: print("engine:", e)
    e = scn.eevee
    for k, v in (("taa_render_samples", 64), ("use_raytracing", True), ("use_shadows", True),
                 ("use_fast_gi", True), ("fast_gi_method", "GLOBAL_ILLUMINATION"),
                 ("fast_gi_ray_count", 4), ("fast_gi_step_count", 16), ("fast_gi_distance", 2.5),
                 ("shadow_ray_count", 2), ("shadow_step_count", 8), ("shadow_resolution_scale", 1.0)):
        try: setattr(e, k, v)
        except Exception: pass
    try:
        rto = e.ray_tracing_options
        rto.resolution_scale = '1'; rto.trace_max_roughness = 0.5; rto.screen_trace_quality = 0.5; rto.use_denoise = True
    except Exception: pass
    scn.render.resolution_percentage = 100
    scn.render.image_settings.file_format = 'PNG'
    scn.render.film_transparent = False
    try:
        scn.view_settings.view_transform = 'AgX'
        try: scn.view_settings.look = 'AgX - High Contrast'
        except Exception:
            try: scn.view_settings.look = 'AgX - Medium High Contrast'
            except Exception: scn.view_settings.look = 'None'
        scn.view_settings.exposure = float(exposure); scn.view_settings.gamma = 1.0
    except Exception as e: print("view_settings:", e)

# ----------------------------------------------------------------------------- compositor
def _comp_group(scn):
    old = bpy.data.node_groups.get("ThreeTowers_Compositor")
    if old: bpy.data.node_groups.remove(old)
    ng = bpy.data.node_groups.new("ThreeTowers_Compositor", "CompositorNodeTree")
    ng.interface.new_socket("Image", in_out='OUTPUT', socket_type='NodeSocketColor')
    return ng

def setup_compositor(scn, mode="studio", vig=None, bloom=None, contrast=None, sat=None, mist_strength=None, blur_px=None):
    """电影感黄昏后期: 冷暗部/暖高光 + 对比/饱和 + 轻 Bloom + 暗角 (+ 风景 Mist 薄雾)"""
    if mode == "none":
        try:
            scn.compositing_node_group = None
            scn.use_nodes = False
        except Exception: pass
        return
    landscape = (mode == "landscape")
    if vig is None: vig = 0.15 if landscape else 0.19
    if bloom is None: bloom = 0.16 if landscape else 0.21
    if contrast is None: contrast = 8.0 if landscape else 8.0
    if sat is None: sat = 1.04 if landscape else 1.02
    if mist_strength is None: mist_strength = 0.06
    if blur_px is None: blur_px = 240.0 if landscape else 200.0
    ng = _comp_group(scn)
    N = ng.nodes; L = ng.links
    try: bpy.context.view_layer.use_pass_mist = landscape
    except Exception: pass
    rl = N.new("CompositorNodeRLayers"); rl.location = (-1200, 0)
    img = rl.outputs["Image"]
    if landscape:
        fog = N.new("CompositorNodeRGB"); fog.location = (-960, 260); fog.outputs[0].default_value = (0.78, 0.56, 0.50, 1.0)
        mm = N.new("ShaderNodeMath"); mm.operation = 'MULTIPLY'; mm.location = (-960, 120); mm.inputs[1].default_value = mist_strength
        mx = N.new("ShaderNodeMix"); mx.data_type = 'RGBA'; mx.blend_type = 'MIX'; mx.label = "Mist"; mx.location = (-720, 160)
        L.new(rl.outputs["Mist"], mm.inputs[0]); L.new(mm.outputs[0], mx.inputs[0])
        L.new(img, mx.inputs[6]); L.new(fog.outputs[0], mx.inputs[7]); img = mx.outputs[2]
    # 冷暗部 / 暖高光
    cb = N.new("CompositorNodeColorBalance"); cb.location = (-460, 0); cb.label = "Cinematic Split"
    try:
        cb.inputs[4].default_value = (0.92, 0.95, 1.08, 1.0)    # Lift (shadows) cool
        cb.inputs[6].default_value = (1.00, 1.00, 1.02, 1.0)    # Gamma
        cb.inputs[8].default_value = (1.08, 1.01, 0.92, 1.0)    # Gain (highlights) warm
    except Exception as e: print("compositor color balance:", e)
    L.new(img, cb.inputs[0]); img = cb.outputs[0]
    bc = N.new("CompositorNodeBrightContrast"); bc.location = (-240, 0)
    bc.inputs[1].default_value = 0.0; bc.inputs[2].default_value = contrast
    L.new(img, bc.inputs[0]); img = bc.outputs[0]
    hs = N.new("CompositorNodeHueSat"); hs.location = (-40, 0)
    try:
        hs.inputs["Saturation"].default_value = sat; hs.inputs["Factor"].default_value = 1.0
    except Exception: pass
    L.new(img, hs.inputs[0]); img = hs.outputs[0]
    gl = N.new("CompositorNodeGlare"); gl.location = (160, 0); gl.label = "Bloom (seal/embers)"
    for k, v in (("Type", "Bloom"), ("Quality", "High"), ("Threshold", 1.15), ("Smoothness", 0.25), ("Strength", bloom), ("Size", 0.55)):
        try: gl.inputs[k].default_value = v
        except Exception: pass
    L.new(img, gl.inputs[0]); img = gl.outputs[0]
    # 暗角: EllipseMask -> Blur -> 1-mask -> dark mix
    em = N.new("CompositorNodeEllipseMask"); em.location = (-460, -380)
    try:
        em.inputs["Position"].default_value = (0.5, 0.5); em.inputs["Size"].default_value = (0.95, 0.95)
    except Exception: pass
    bl = N.new("CompositorNodeBlur"); bl.location = (-240, -380)
    try: bl.inputs["Size"].default_value = (blur_px, blur_px)
    except Exception as e: print("compositor blur size:", e)
    try: bl.inputs["Type"].default_value = 'Gaussian'
    except Exception: pass
    L.new(em.outputs["Mask"], bl.inputs["Image"])
    inv = N.new("ShaderNodeMath"); inv.operation = 'SUBTRACT'; inv.location = (-40, -380); inv.inputs[0].default_value = 1.0
    L.new(bl.outputs[0], inv.inputs[1])
    fac = N.new("ShaderNodeMath"); fac.operation = 'MULTIPLY'; fac.location = (160, -380); fac.inputs[1].default_value = vig
    L.new(inv.outputs[0], fac.inputs[0])
    vm = N.new("ShaderNodeMix"); vm.data_type = 'RGBA'; vm.blend_type = 'MIX'; vm.label = "Vignette"; vm.location = (400, 0)
    L.new(fac.outputs[0], vm.inputs[0]); L.new(img, vm.inputs[6]); vm.inputs[7].default_value = (0.015, 0.012, 0.02, 1.0)
    img = vm.outputs[2]
    outn = N.new("NodeGroupOutput"); outn.location = (640, 0)
    L.new(img, outn.inputs[0])
    scn.compositing_node_group = ng; scn.use_nodes = True
    return ng

# ----------------------------------------------------------------------------- preview ground
def _ground_material():
    gm = bpy.data.materials.get("M_PreviewGround")
    if gm is None:
        gm = bpy.data.materials.new("M_PreviewGround")
    gm.use_nodes = True
    nt = gm.node_tree
    for n in list(nt.nodes): nt.nodes.remove(n)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (420, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (160, 0)
    bsdf.inputs["Roughness"].default_value = 0.88; bsdf.inputs["Metallic"].default_value = 0.0
    if "Specular IOR Level" in bsdf.inputs: bsdf.inputs["Specular IOR Level"].default_value = 0.16
    tc = nt.nodes.new("ShaderNodeTexCoord"); tc.location = (-560, 0)
    sub = nt.nodes.new("ShaderNodeVectorMath"); sub.operation = 'SUBTRACT'; sub.location = (-380, 0)
    sub.inputs[1].default_value = (0.5, 0.5, 0.0)
    ln = nt.nodes.new("ShaderNodeVectorMath"); ln.operation = 'LENGTH'; ln.location = (-200, 0)
    mr = nt.nodes.new("ShaderNodeMapRange"); mr.location = (-20, 0)
    mr.inputs["From Min"].default_value = 0.0; mr.inputs["From Max"].default_value = 0.72
    ramp = nt.nodes.new("ShaderNodeValToRGB"); ramp.location = (120, -180)
    cr = ramp.color_ramp
    cr.elements[0].position = 0.0; cr.elements[0].color = (0.34, 0.27, 0.21, 1.0)
    cr.elements[1].position = 1.0; cr.elements[1].color = (0.055, 0.060, 0.085, 1.0)
    em = cr.elements.new(0.55); em.color = (0.17, 0.145, 0.13, 1.0)
    nt.links.new(tc.outputs["Generated"], sub.inputs[0])
    nt.links.new(sub.outputs["Vector"], ln.inputs[0])
    nt.links.new(ln.outputs["Value"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    gm.diffuse_color = (0.30, 0.25, 0.20, 1.0)
    return gm

def make_ground(scn, col, place, asset, size=160.0):
    name = "PreviewGround_" + asset
    me = bpy.data.meshes.get("PreviewGroundMesh") or bpy.data.meshes.new("PreviewGroundMesh")
    if len(me.vertices) == 0:
        S = 0.5
        me.from_pydata([(-S, -S, 0.0), (S, -S, 0.0), (S, S, 0.0), (-S, S, 0.0)], [], [(0, 1, 2, 3)]); me.update()
    me.materials.clear(); me.materials.append(_ground_material())
    ob = bpy.data.objects.new(name, me); col.objects.link(ob)
    ob.location = (float(place[0]), float(place[1]), float(place[2]) - 0.015)
    ob.scale = (size, size, 1.0)
    return ob

def placed_terrain_shot(scn, cam, asset, loc, tgt, lens, fp):
    """放置地形总览图: 地形+全部资产, 户外黄昏 + 薄雾合成器, 隐藏影棚地面/其它灯架"""
    rig_name = "PreviewRig_" + asset
    rig_col = bpy.data.collections.get(rig_name)
    if rig_col:
        for o in rig_col.objects:
            if o.name.startswith("PreviewGround_"): o.hide_render = True
    for cl in bpy.data.collections:
        if cl.name.startswith("PreviewRig_") or cl.name == "Terrain_Preview_Rig":
            cl.hide_render = (cl.name != rig_name) if rig_col else True
        elif cl.name == "Scene_Lighting":
            cl.hide_render = True
        else:
            cl.hide_render = False
    for o in bpy.data.objects:
        if o.type == 'MESH' and o.name.startswith("COL_"): o.hide_render = True
    outdoor_world(scn, strength=0.85)
    configure_eevee(scn, exposure=-0.05)
    scn.render.resolution_x, scn.render.resolution_y = 1280, 720
    cam.data.lens = lens; cam.location = loc
    cam.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    scn.render.filepath = fp; bpy.ops.render.render(write_still=True)
    print("  rendered:", fp, os.path.exists(fp))
    scene_ready(scn)
    return fp

# ----------------------------------------------------------------------------- default scene state
SCENE_LIGHTING = "Scene_Lighting"
RIG_PREFIXES = ("PreviewRig_", "GrassTmpRig", "WaterTmpRig", "ScenePreview_Rig", "RiverAnim_Rig")

def _ensure_scene_lighting(scn):
    old = bpy.data.collections.get(SCENE_LIGHTING)
    if old:
        for o in list(old.objects):
            d = o.data; bpy.data.objects.remove(o, do_unlink=True)
            if isinstance(d, bpy.types.Light) and d.users == 0: bpy.data.lights.remove(d)
        bpy.data.collections.remove(old)
    col = bpy.data.collections.new(SCENE_LIGHTING); scn.collection.children.link(col)
    _make_suns(col, SCENE_SUNS)
    return col

def scene_ready(scn=None):
    """统一默认场景: 隐藏全部预览灯架(视口+渲染)与 COL_*; 仅保留 Scene_Lighting + 黄昏户外世界(分光) + 电影合成器"""
    if scn is None: scn = bpy.context.scene
    for cl in bpy.data.collections:
        is_rig = cl.name.startswith("PreviewRig_") or cl.name in ("Terrain_Preview_Rig",) + RIG_PREFIXES
        if is_rig or cl.name == SCENE_LIGHTING:
            cl.hide_viewport = True; cl.hide_render = True
        elif "Collision" in cl.name or "Overlay" in cl.name:
            cl.hide_viewport = False; cl.hide_render = False
        elif cl.name in ("Terrain", "Grass", "River", "BeaconTower", "Windmill", "Watermill", "Windwatch", "Tidegate", "Emberhold"):
            cl.hide_viewport = False; cl.hide_render = False
    for o in bpy.data.objects:
        if o.type == 'MESH' and o.name.startswith("COL_"):
            o.hide_render = True; o.hide_viewport = True
    sl = _ensure_scene_lighting(scn)
    sl.hide_viewport = False; sl.hide_render = False
    dusk_world(scn, strength=0.68)
    configure_eevee(scn, exposure=-0.05)
    return sl

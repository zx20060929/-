# -*- coding: utf-8 -*-
# 《三塔之村》河流动画 (River water) —— 程序水纹理 + 沿河道中心线水面网格 + 双层流动材质 + GN 顶点波浪 + GLB 导出
# 1) terrain/tex_water_flow_512.png: 512x512 可平铺程序化水纹细节乘数贴图 (RGB 线性 0.55..1.05 中性水色条纹/高光点)
# 2) River 集合: River_Water 闭合带状水面网格 (中心线 706 截面 x 8 列; 宽度按真实河岸水位线求交, 边缘略埋入岸坡)
#    顶点色 COLOR_0 = 水色渐变(深蓝绿→浅青岸线)+泡沫泛白; UV0 = 世界米制平铺 (offset/4, arc/4);
#    UV1 = (flow_speed_factor, foam_mask) [给引擎 shader]; 点属性 s_arc/s_off [给 Blender GN 波浪]
# 3) M_Water: 两层 UV 滚动动画 (1.0 m/s 与 1.5 m/s, 8s = 2/3 个 4m 纹理周期, 首尾无缝) + 顶点色 + 高光泡沫
#    River_Water 挂 WaterWave GN: 顺流+横向行进波 ±3.5cm / ±2.2cm, 周期 4s / 2s (整除 8s 循环)
# 4) 导出 export/river_water.glb + export/river_water_meta.json + 预览图 previews/river_*.png
import bpy, os, json, math, struct, zlib, time, importlib.util
from mathutils import Vector, Euler
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if not os.path.isdir(os.path.join(ROOT, "previews")):
    ROOT = r"D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers"
TERRAIN_DIR = os.path.join(ROOT, "terrain")
EXPORT_DIR = os.path.join(ROOT, "export")
PREVIEW_DIR = os.path.join(ROOT, "previews")
import sys as _sys
if os.path.dirname(os.path.abspath(__file__)) not in _sys.path: _sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import lighting_preset as lp

def load_mod(name, fname):
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), fname)
    spec = importlib.util.spec_from_file_location(name, path); mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
    return mod
BG = load_mod("_bg_for_water", "build_grass.py")
S = BG.S; hexlin = BG.hexlin; mixc = BG.mixc; write_png = BG.write_png
META = BG.META; sample_h = BG.sample_h; BT = BG.BT

TILE = 4.0                    # 水纹理世界平铺边长 (m): UV0 = (offset/4, arc/4)
SPEED1 = 1.0                  # 层1 流速 (m/s) → 8s 滚 2 个纹理周期
SPEED2 = 1.5                  # 层2 流速 (m/s) → 8s 滚 3 个纹理周期
LOOP_S = 8.0
NCOLS = 8
COL_DEEP = hexlin("#144A66"); COL_MID = hexlin("#2878A4"); COL_SHALLOW = hexlin("#5AAFC4"); COL_FOAM = hexlin("#DDF0F4")

# ----------------------------------------------------------------------------- 1. tileable water detail texture
def gen_water_texture():
    n = 512; u = (np.arange(n) + 0.5) / n; U, V = np.meshgrid(u, u)
    def pnoise(seed, nterms, kxr, kyr, kxmin=1, kymin=0):
        r = np.random.default_rng(seed); out = np.zeros_like(U)
        for _ in range(nterms):
            kx = int(r.integers(kxmin, kxr + 1)); ky = int(r.integers(kymin, kyr + 1))
            if kx == 0 and ky == 0: kx = 1
            out += np.sin(2 * np.pi * (kx * U + ky * V) + r.uniform(0, 2 * np.pi)) / (1.0 + 0.10 * (abs(kx) + abs(ky)))
        return out / (nterms * 0.42)
    # 顺流(V)方向拉长的水纹: 低纵向频率, 较高横向频率
    streak = pnoise(20261214 + 511, 18, 14, 3, kxmin=4)
    streak2 = pnoise(20261214 + 512, 14, 26, 2, kxmin=10)
    broad = pnoise(20261214 + 513, 8, 3, 2)
    caust = pnoise(20261214 + 514, 12, 12, 10, kxmin=5)
    t = np.clip(0.50 + 0.20 * broad + 0.24 * streak + 0.18 * streak2, 0, 1)
    val = np.clip(0.55 + 0.50 * t + 0.10 * caust, 0.40, 1.12)
    # 高光点/泡沫碎点: 高频尖峰
    spk = pnoise(20261214 + 515, 16, 46, 36, kxmin=20)
    hi = np.clip((spk - 0.30) * 2.4, 0, 1)
    val = np.clip(val + 0.26 * hi, 0.40, 1.18)
    col = np.stack([val * 0.90, val * 0.98, val * 1.00], axis=-1)          # 略偏青的冷色细节乘数
    col = np.clip(col, 0.38, 1.18)
    srgb = np.where(col <= 0.0031308, col * 12.92, 1.055 * np.power(col, 1 / 2.4) - 0.055)
    arr8 = np.round(np.clip(srgb, 0, 1) * 255).astype(np.uint8)
    fp = os.path.join(TERRAIN_DIR, "tex_water_flow_512.png")
    write_png(fp, arr8)
    print("water texture:", fp, arr8.shape, "mean", arr8.mean().round(1), "sparkle%", round(float((hi > 0.3).mean()) * 100, 2))
    return fp, arr8

# ----------------------------------------------------------------------------- 2. river mesh geometry
def build_river_mesh():
    cl = np.array(META["river"]["centerline"], dtype=np.float64)
    x = cl[:, 0]; y = cl[:, 1]; z = cl[:, 2]
    n = len(cl)
    seg = np.hypot(np.diff(x), np.diff(y)); arc = np.concatenate([[0.0], np.cumsum(seg)])
    tx = np.gradient(x); ty = np.gradient(y); tl = np.hypot(tx, ty) + 1e-9; tx /= tl; ty /= tl
    nx_ = -ty; ny_ = tx
    hw = BT.river_hw(arc)
    print("river centerline: pts=%d length=%.1fm z[%.2f..%.2f] hw[%.2f..%.2f]" % (n, arc[-1], z.min(), z.max(), hw.min(), hw.max()))
    # 真实岸线求交: 沿法线两侧找地形高程 >= 水面高程的位置
    def bank_dist(i, side):
        zw = z[i]; px = x[i]; py = y[i]; nxi = nx_[i] * side; nyi = ny_[i] * side
        d_prev = hw[i] + 0.6; d = d_prev + 0.25
        while d <= hw[i] + 5.0:
            hh = sample_h(np.array([px + nxi * d]), np.array([py + nyi * d]))[0]
            if hh >= zw + 0.02:
                h0 = sample_h(np.array([px + nxi * d_prev]), np.array([py + nyi * d_prev]))[0]
                if abs(hh - h0) > 1e-6: d_cross = d_prev + 0.25 * (zw + 0.02 - h0) / (hh - h0)
                else: d_cross = d
                return float(np.clip(d_cross, hw[i] + 0.3, hw[i] + 4.6))
            d_prev = d; d += 0.25
        return float(hw[i] + 4.2)
    wl = np.array([bank_dist(i, +1) for i in range(n)], dtype=np.float64)
    wr = np.array([bank_dist(i, -1) for i in range(n)], dtype=np.float64)
    # 平滑宽度 (避免离散步进抖动)
    def smooth1(a, k=9):
        ker = np.ones(k) / k; pad = k // 2
        ap = np.pad(a, pad, mode='edge'); return np.convolve(ap, ker, mode='valid')
    wl = smooth1(wl, 11); wr = smooth1(wr, 11)
    wl += 0.22; wr += 0.22                                   # 边缘多埋入岸坡 0.22m 防漏缝
    print("water half-width incl bank: left[%.2f..%.2f] right[%.2f..%.2f] mean total %.2fm" %
          (wl.min(), wl.max(), wr.min(), wr.max(), (wl + wr).mean()))
    # 顶点色 / 泡沫
    grade = -np.gradient(z, arc)                              # 下游坡度 (正值)
    gsm = smooth1(grade, 25)
    foam_slope = S(gsm, 0.050, 0.115) * 0.58
    # 水车磨坊/潮闸堡附近局部增沫
    def arc_near(px, py):
        k = int(np.argmin(np.hypot(x - px, y - py))); return arc[k]
    a_wm = arc_near(40.0, -8.0); a_tg = arc_near(94.0, -80.0)
    boost_wm = np.exp(-((arc - a_wm) / 14.0) ** 2) * 0.45
    boost_tg = np.exp(-((arc - a_tg) / 11.0) ** 2) * 0.32
    # 顺流方向拉长的噪声斑块
    fnoise = 0.5 + 0.5 * (0.6 * np.sin(arc * 0.37 + 1.2 * np.sin(arc * 0.13)) * 0.7 + 0.5 * np.sin(arc * 0.83 + 0.7))
    verts = []; cols = []; uv0 = []; uv1 = []; s_arc = []; s_off = []
    for i in range(n):
        for j in range(NCOLS):
            t = j / (NCOLS - 1) * 2.0 - 1.0                  # -1..+1
            off = t * (wl[i] if t >= 0 else wr[i])
            px = x[i] + nx_[i] * off; py = y[i] + ny_[i] * off
            pz = z[i]
            verts.append((px, py, pz))
            e = abs(t)
            # 水色: 河心深 → 近岸浅青
            tt = np.clip(e ** 1.3 + 0.10 * np.sin(arc[i] * 0.21 + off * 0.4), 0, 1)
            c = mixc(COL_DEEP[None, :], COL_MID[None, :], np.array([np.clip(tt * 1.7, 0, 1)]))[0]
            c = mixc(c[None, :], COL_SHALLOW[None, :], np.array([np.clip((tt - 0.55) * 1.9, 0, 1)]))[0]
            # 泡沫: 坡度 + 岸线 + 局部增沫 + 斑块
            foam = float(np.clip(foam_slope[i] + 0.24 * (e ** 3.0) + boost_wm[i] + boost_tg[i] + 0.14 * fnoise[i] * (e ** 1.5), 0, 1))
            cf = np.clip(foam * 0.46, 0, 0.46)
            c = c * (1 - cf) + COL_FOAM * cf
            # 轻微深浅变化
            c = c * (0.90 + 0.16 * (0.5 + 0.5 * np.sin(arc[i] * 0.19 + off * 0.31 + 1.3)))
            cols.append(tuple(np.clip(c, 0, 1.2)))
            uv0.append((off / TILE, arc[i] / TILE))
            speed_f = float(np.clip(1.0 - 0.45 * e ** 1.5, 0.5, 1.0))
            uv1.append((speed_f, foam))
            s_arc.append(float(arc[i])); s_off.append(float(off))
    faces = []
    for i in range(n - 1):
        for j in range(NCOLS - 1):
            a = i * NCOLS + j; b = i * NCOLS + j + 1; c = (i + 1) * NCOLS + j + 1; d = (i + 1) * NCOLS + j
            faces.append((a, d, c, b))
    # 清理旧 River 集合
    old = bpy.data.collections.get("River")
    if old:
        for o in list(old.objects):
            data = o.data; bpy.data.objects.remove(o, do_unlink=True)
            if data and data.users == 0 and isinstance(data, bpy.types.Mesh): bpy.data.meshes.remove(data)
        bpy.data.collections.remove(old)
    col = bpy.data.collections.new("River"); bpy.context.scene.collection.children.link(col)
    me = bpy.data.meshes.new("River_Water")
    me.from_pydata(verts, [], faces); me.update()
    me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), dtype=bool))
    # 法线朝上检查
    bm = None
    # 顶点色
    attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    lv = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", lv)
    carr = np.array(cols, dtype=np.float32)
    rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = carr[lv]
    attr.data.foreach_set("color", rgba.ravel()); me.color_attributes.active_color = attr
    try: me.color_attributes.render_color_index = 0
    except Exception: pass
    u0 = me.uv_layers.new(name="UVMap"); u0.data.foreach_set("uv", np.array(uv0, dtype=np.float32)[lv].ravel())
    u1 = me.uv_layers.new(name="UV1"); u1.data.foreach_set("uv", np.array(uv1, dtype=np.float32)[lv].ravel())
    # 点属性给 GN
    for nm_, arr_ in (("s_arc", s_arc), ("s_off", s_off)):
        at = me.attributes.new(name=nm_, type='FLOAT', domain='POINT'); at.data.foreach_set("value", np.array(arr_, dtype=np.float32))
    # 朝上法线: 利用 recalc 外法线 (平面带) — 直接构造法线向上自定义 (水面平滑)
    try: me.normals_split_custom_set_from_vertices([(0.0, 0.0, 1.0)] * len(me.vertices))
    except Exception as e: print("water custom normals skip:", repr(e)[:60])
    # 物料
    tex_path = os.path.join(TERRAIN_DIR, "tex_water_flow_512.png")
    mat = make_water_material(tex_path)
    me.materials.append(mat)
    ob = bpy.data.objects.new("River_Water", me); col.objects.link(ob)
    ng = make_wave_group()
    md = ob.modifiers.new("WaterWave", 'NODES'); md.node_group = ng
    tr = sum(len(p.vertices) - 2 for p in me.polygons)
    print("River_Water built: verts=%d faces=%d tris=%d foam mean=%.3f max=%.3f" %
          (len(me.vertices), len(me.polygons), tr, float(np.array(uv1)[:, 1].mean()), float(np.array(uv1)[:, 1].max())))
    # 导出 GLB (临时移除 GN 修改器)
    ob.modifiers.remove(md)
    bpy.context.view_layer.update()
    for o in bpy.context.scene.objects:
        try: o.select_set(False)
        except Exception: pass
    ob.select_set(True); bpy.context.view_layer.objects.active = ob
    props = bpy.ops.export_scene.gltf.get_rna_type().properties.keys()
    glb = os.path.join(EXPORT_DIR, "river_water.glb")
    kw = dict(filepath=glb, export_format='GLB', use_selection=True)
    for k, v in (("export_apply", True), ("export_yup", True), ("export_texcoords", True), ("export_normals", True),
                 ("export_materials", 'EXPORT'), ("export_cameras", False), ("export_lights", False), ("export_animations", False),
                 ("export_tangents", False), ("export_skins", False), ("export_morph", False)):
        if k in props: kw[k] = v
    if "export_vertex_color" in props:
        items = [i.identifier for i in bpy.ops.export_scene.gltf.get_rna_type().properties["export_vertex_color"].enum_items]
        kw["export_vertex_color"] = 'ACTIVE' if 'ACTIVE' in items else ('MATERIAL' if 'MATERIAL' in items else items[0])
    if "export_all_vertex_colors" in props: kw["export_all_vertex_colors"] = False
    bpy.ops.export_scene.gltf(**kw); size = os.path.getsize(glb) if os.path.exists(glb) else 0
    print("exported", glb, size, "bytes")
    ob.select_set(False)
    md = ob.modifiers.new("WaterWave", 'NODES'); md.node_group = ng
    meta = dict(asset="river_water", texture="terrain/tex_water_flow_512.png",
                mesh=dict(verts=int(len(me.vertices)), tris=int(tr), sections=int(n), cols=NCOLS, length_m=round(float(arc[-1]), 2)),
                flow=dict(direction="+V = downstream (north y=+150 -> south y=-150)", tile_m=TILE,
                          layer1_speed_mps=SPEED1, layer2_speed_mps=SPEED2, loop_s=LOOP_S,
                          note="UV0=(offset_m/4, arc_m/4); over 8s layer1 shifts 2 tiles, layer2 3 tiles (seamless loop)"),
                attributes=dict(COLOR_0="linear RGB water albedo (deep teal center -> light cyan shore + baked foam lightening)",
                                TEXCOORD_1="UV1: x=flow speed factor (center 1.0 .. bank ~0.55), y=foam mask 0..1",
                                s_arc="point attr (Blender GN): arc length along centerline (m)",
                                s_off="point attr (Blender GN): signed offset across river (m)"),
                wave=dict(amp1_m=0.035, wavelength1_m=7.0, period1_s=4.0, amp2_m=0.022, period2_s=2.0,
                          formula="dz = 0.035*sin(2pi*(s_arc/7.0 - t/4.0)) + 0.022*sin(2pi*(s_off/3.2 + s_arc/2.8 - t/2.0)) + 0.012*sin(2pi*(s_arc/1.6 + s_off/1.4 - t/2.0))"),
                foam=dict(slope_range=[0.050, 0.115], note="grade = -dz_centerline/ds; foam mask drives foam color / shader breakup"),
                shader_hint="sample tex at uv0 + vec2(0, -speed1*t/4) and uv0*1.7 + vec2(0.13, -speed2*t/4*1.7); albedo = COLOR_0 * (0.55 + 0.55*tex.rgb_luma); extra white foam = smoothstep(0.62,0.95,tex2.r)*(0.4+0.6*UV1.y)")
    mp = os.path.join(EXPORT_DIR, "river_water_meta.json")
    with open(mp, "w", encoding="utf-8") as f: json.dump(meta, f, ensure_ascii=False, indent=1)
    print("meta saved:", mp)
    return ob, meta, glb, size

def make_water_material(tex_path):
    mat = bpy.data.materials.get("M_Water") or bpy.data.materials.new("M_Water")
    mat.use_nodes = True; nt = mat.node_tree
    for nd in list(nt.nodes): nt.nodes.remove(nd)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (900, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (600, 0)
    bsdf.inputs["Roughness"].default_value = 0.16; bsdf.inputs["Metallic"].default_value = 0.0
    if "Specular IOR Level" in bsdf.inputs: bsdf.inputs["Specular IOR Level"].default_value = 0.65
    img = bpy.data.images.load(tex_path, check_existing=True); img.colorspace_settings.name = 'sRGB'
    uv = nt.nodes.new("ShaderNodeUVMap"); uv.location = (-820, 80); uv.uv_map = "UVMap"
    # 层1: 世界平铺 4m, 1.0 m/s
    m1 = nt.nodes.new("ShaderNodeMapping"); m1.location = (-620, 180)
    m1.inputs["Scale"].default_value = (1.0, 1.0, 1.0)
    nt.links.new(uv.outputs["UV"], m1.inputs["Vector"])
    # 层2: 缩放 1.73 + 旋转 12° + 横向偏移, 1.5 m/s
    m2 = nt.nodes.new("ShaderNodeMapping"); m2.location = (-620, -140)
    m2.inputs["Scale"].default_value = (1.73, 1.73, 1.0)
    m2.inputs["Rotation"].default_value = (0.0, 0.0, math.radians(12.0))
    m2.inputs["Location"].default_value = (0.13, 0.0, 0.0)
    nt.links.new(uv.outputs["UV"], m2.inputs["Vector"])
    t1 = nt.nodes.new("ShaderNodeTexImage"); t1.location = (-380, 180); t1.image = img; t1.extension = 'REPEAT'; t1.interpolation = 'Linear'
    t2 = nt.nodes.new("ShaderNodeTexImage"); t2.location = (-380, -140); t2.image = img; t2.extension = 'REPEAT'; t2.interpolation = 'Linear'
    nt.links.new(m1.outputs["Vector"], t1.inputs["Vector"]); nt.links.new(m2.outputs["Vector"], t2.inputs["Vector"])
    # 两层细节相乘/平均: detail = 0.5*(t1+t2)+0.5*(t1*t2) 亮度→乘数
    mix12 = nt.nodes.new("ShaderNodeMixRGB"); mix12.blend_type = 'MIX'; mix12.location = (-120, 120); mix12.inputs["Fac"].default_value = 0.45
    nt.links.new(t1.outputs["Color"], mix12.inputs["Color1"]); nt.links.new(t2.outputs["Color"], mix12.inputs["Color2"])
    # 顶点色
    vc = nt.nodes.new("ShaderNodeVertexColor"); vc.location = (-380, -440); vc.layer_name = "Col"
    # 细节(去饱和为亮度乘数): RGB→BW → 0.5..1.1 范围
    bw = nt.nodes.new("ShaderNodeRGBToBW"); bw.location = (-120, -80); nt.links.new(mix12.outputs["Color"], bw.inputs["Color"])
    mr = nt.nodes.new("ShaderNodeMapRange"); mr.location = (60, -80)
    mr.inputs["From Min"].default_value = 0.45; mr.inputs["From Max"].default_value = 1.10
    mr.inputs["To Min"].default_value = 0.46; mr.inputs["To Max"].default_value = 1.18
    nt.links.new(bw.outputs["Val"], mr.inputs["Value"])
    mul1 = nt.nodes.new("ShaderNodeMixRGB"); mul1.blend_type = 'MULTIPLY'; mul1.location = (260, -60); mul1.inputs["Fac"].default_value = 1.0
    nt.links.new(vc.outputs["Color"], mul1.inputs["Color1"]); nt.links.new(mr.outputs["Result"], mul1.inputs["Color2"])     # Color2 is color socket? MapRange Result float→Color auto convert? use Combine? use MixRGB Color2 with float link auto gray
    # 动态高光白沫: 层2 亮度阈值 × 顶点色 G (UV1.y=foam)
    bw2 = nt.nodes.new("ShaderNodeRGBToBW"); bw2.location = (-120, -300); nt.links.new(t2.outputs["Color"], bw2.inputs["Color"])
    ramp = nt.nodes.new("ShaderNodeValToRGB"); ramp.location = (60, -300)
    ramp.color_ramp.elements[0].position = 0.72; ramp.color_ramp.elements[0].color = (0, 0, 0, 1)
    ramp.color_ramp.elements[1].position = 0.94; ramp.color_ramp.elements[1].color = (1, 1, 1, 1)
    nt.links.new(bw2.outputs["Val"], ramp.inputs["Fac"])
    bw3 = nt.nodes.new("ShaderNodeRGBToBW"); bw3.location = (200, -300); nt.links.new(ramp.outputs["Color"], bw3.inputs["Color"])
    uv1 = nt.nodes.new("ShaderNodeUVMap"); uv1.location = (-620, -460); uv1.uv_map = "UV1"
    sep1 = nt.nodes.new("ShaderNodeSeparateXYZ"); sep1.location = (-420, -460); nt.links.new(uv1.outputs["UV"], sep1.inputs["Vector"])
    foam_fac = nt.nodes.new("ShaderNodeMath"); foam_fac.operation = 'MULTIPLY'; foam_fac.location = (240, -360); nt.links.new(bw3.outputs["Val"], foam_fac.inputs[0]); nt.links.new(sep1.outputs["Y"], foam_fac.inputs[1])
    foam_amt = nt.nodes.new("ShaderNodeMath"); foam_amt.operation = 'MULTIPLY'; foam_amt.location = (400, -360); foam_amt.inputs[1].default_value = 0.85; nt.links.new(foam_fac.outputs["Value"], foam_amt.inputs[0])
    mixfoam = nt.nodes.new("ShaderNodeMixRGB"); mixfoam.blend_type = 'MIX'; mixfoam.location = (430, -60)
    nt.links.new(foam_amt.outputs["Value"], mixfoam.inputs["Fac"])
    nt.links.new(mul1.outputs["Color"], mixfoam.inputs["Color1"]); mixfoam.inputs["Color2"].default_value = (0.82, 0.93, 0.96, 1.0)
    nt.links.new(mixfoam.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    # ---- 动画: 两层 UV 顺流滚动, 8s = 2 / 3 个 4m 周期 (线性关键帧, 1 帧→193 帧)
    # 纹理坐标 v 随下游增加; 采样坐标 Location.y 随时间减小 → 图样向 +v (下游) 移动
    # 注意 Mapping 在 UV(米/4) 上先缩放: layer1 scale1 → 平移 -2 周期需 Loc.y -2.0; layer2 scale 1.73 → -3 周期 需 Loc.y -3.0 (缩放前)
    # 但 Blender Mapping 顺序: 默认先 Scale 后 Rotate 后 Translate (Location 在缩放后的坐标系? 实测 Blender Mapping: vector' = Rot*(Scale*vector) + Loc). 故 Loc 直接以纹理单位计
    old_interp = bpy.context.preferences.edit.keyframe_new_interpolation_type
    try: bpy.context.preferences.edit.keyframe_new_interpolation_type = 'LINEAR'
    except Exception: pass
    for mp_, speed in ((m1, SPEED1), (m2, SPEED2)):
        n_loops = speed * LOOP_S / TILE                               # 8s 滚动纹理周期数 (m1:2, m2:3)
        base = tuple(mp_.inputs["Location"].default_value)
        mp_.inputs["Location"].default_value = base; mp_.inputs["Location"].keyframe_insert("default_value", frame=1)
        mp_.inputs["Location"].default_value = (base[0], base[1] - n_loops * mp_.inputs["Scale"].default_value[1], base[2])
        mp_.inputs["Location"].keyframe_insert("default_value", frame=1 + int(LOOP_S * 24))
        mp_.inputs["Location"].default_value = base
    try: bpy.context.preferences.edit.keyframe_new_interpolation_type = old_interp
    except Exception: pass
    mat.use_backface_culling = False; mat.diffuse_color = (0.15, 0.45, 0.6, 1.0)
    # 确保所有滚动 keyframe 线性
    try:
        ad = nt.animation_data
        if ad and ad.action:
            act = ad.action
            fcs = []
            if hasattr(act, "fcurves") and len(getattr(act, "fcurves", [])): fcs = list(act.fcurves)
            else:
                for layer in getattr(act, "layers", []):
                    for strip in getattr(layer, "strips", []):
                        for cb in getattr(strip, "channelbags", []): fcs += list(cb.fcurves)
            for fc in fcs:
                for kp in fc.keyframe_points: kp.interpolation = 'LINEAR'
    except Exception as e: print("linear keyframe fix skip:", repr(e)[:80])
    return mat

def make_wave_group():
    ng = bpy.data.node_groups.get("WaterWave") or bpy.data.node_groups.new("WaterWave", 'GeometryNodeTree')
    for nd in list(ng.nodes): ng.nodes.remove(nd)
    for it in list(ng.interface.items_tree):
        try: ng.interface.remove(it)
        except Exception: pass
    ng.interface.new_socket("Geometry", in_out='INPUT', socket_type='NodeSocketGeometry')
    ng.interface.new_socket("Geometry", in_out='OUTPUT', socket_type='NodeSocketGeometry')
    N = ng.nodes; L = ng.links
    gin = N.new("NodeGroupInput"); gin.location = (-950, 0)
    gout = N.new("NodeGroupOutput"); gout.location = (620, 0)
    setp = N.new("GeometryNodeSetPosition"); setp.location = (380, 0)
    s_arc = N.new("GeometryNodeInputNamedAttribute"); s_arc.location = (-900, -160); s_arc.data_type = 'FLOAT'; s_arc.inputs["Name"].default_value = "s_arc"
    s_off = N.new("GeometryNodeInputNamedAttribute"); s_off.location = (-900, -280); s_off.data_type = 'FLOAT'; s_off.inputs["Name"].default_value = "s_off"
    tm = N.new("GeometryNodeInputSceneTime"); tm.location = (-900, -400)
    def M(op, a=None, b=None, loc=(0, 0)):
        n = N.new("ShaderNodeMath"); n.operation = op; n.location = loc
        if a is not None:
            if hasattr(a, "is_output"): L.new(a, n.inputs[0])
            else: n.inputs[0].default_value = a
        if b is not None:
            if hasattr(b, "is_output"): L.new(b, n.inputs[1])
            else: n.inputs[1].default_value = b
        return n.outputs[0]
    two_pi = 2 * math.pi
    def wave(arc_coef, off_coef, t_coef, t_div, amp, loc):
        a1 = M('MULTIPLY', s_arc.outputs["Attribute"], arc_coef, (loc[0] - 400, loc[1]))
        a2 = M('MULTIPLY', s_off.outputs["Attribute"], off_coef, (loc[0] - 400, loc[1] - 70))
        t1 = M('MULTIPLY', tm.outputs["Seconds"], -t_coef / t_div, (loc[0] - 400, loc[1] - 140))
        s_ = M('ADD', M('ADD', a1, a2, (loc[0] - 200, loc[1] - 30)), t1, (loc[0] - 40, loc[1] - 30))
        sn = M('SINE', M('MULTIPLY', s_, two_pi, (loc[0] + 80, loc[1] - 30)), None, (loc[0] + 220, loc[1] - 30))
        return M('MULTIPLY', sn, amp, (loc[0] + 360, loc[1] - 30))
    w1 = wave(1.0 / 7.0, 0.0, 1.0, 4.0, 0.035, (-480, -80))            # 顺流主波: λ=7m, 周期 4s
    w2 = wave(1.0 / 2.8, 1.0 / 3.2, 1.0, 2.0, 0.022, (-480, -260))     # 斜向次波: 周期 2s
    w3 = wave(1.0 / 1.6, 1.0 / 1.4, 1.0, 2.0, 0.012, (-480, -440))     # 细波: 周期 2s
    dz = M('ADD', M('ADD', w1, w2, (60, -140)), w3, (200, -140))
    cv = N.new("ShaderNodeCombineXYZ"); cv.location = (280, -260)
    # w2/w3 nodes at loc x+... may overlap setp; Set Position offset vector
    L.new(dz, cv.inputs["Z"])
    L.new(gin.outputs["Geometry"], setp.inputs["Geometry"])
    L.new(cv.outputs["Vector"], setp.inputs["Offset"])
    L.new(setp.outputs["Geometry"], gout.inputs["Geometry"])
    return ng

# ----------------------------------------------------------------------------- previews
def render_previews():
    scn = bpy.context.scene
    old_hide = {cl.name: cl.hide_render for cl in bpy.data.collections}
    old_cam = scn.camera
    old_res = (scn.render.resolution_x, scn.render.resolution_y, scn.render.resolution_percentage)
    old_fp = scn.render.filepath; old_fmt = scn.render.image_settings.file_format
    lp.outdoor_world(scn); lp.configure_eevee(scn)
    for cl in bpy.data.collections:
        if cl.name in ("Terrain", "Grass", "River") or cl.name in ("BeaconTower", "Windmill", "Watermill", "Windwatch", "Tidegate", "Emberhold"):
            cl.hide_render = False
        elif "Overlay" in cl.name or "Collision" in cl.name or cl.name.startswith("PreviewRig") or cl.name == "Terrain_Preview_Rig":
            cl.hide_render = True
        else:
            cl.hide_render = False
    for o in bpy.data.objects:
        if o.type == 'MESH' and o.name.startswith("COL_"): o.hide_render = True
    rig_col = bpy.data.collections.new("WaterTmpRig"); scn.collection.children.link(rig_col)
    rig = lp.add_suns(rig_col, "outdoor")
    cd = bpy.data.cameras.new("WaterCamTmp"); cd.lens = 36; cd.clip_end = 2500
    cam = bpy.data.objects.new("WaterCamTmp", cd); scn.collection.objects.link(cam); scn.camera = cam; rig.append(cam)
    scn.render.engine = 'BLENDER_EEVEE'
    try:
        pass
    except Exception: pass
    scn.render.resolution_percentage = 100; scn.render.image_settings.file_format = 'PNG'
    def shot(name, loc, tgt, lens, res, frame=30):
        cam.data.lens = lens; cam.location = loc; cam.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
        scn.render.resolution_x, scn.render.resolution_y = res; scn.frame_set(frame)
        fp = os.path.join(PREVIEW_DIR, name); scn.render.filepath = fp
        bpy.ops.render.render(write_still=True); print("  rendered:", fp, os.path.exists(fp))
    shot("river_watermill.png", (27.0, -29.0, 15.0), (43.0, -8.0, 8.6), 38, (1280, 720))
    shot("river_rapids_north.png", (44.0, 82.0, 34.0), (62.0, 48.0, 13.6), 36, (1280, 720))
    shot("river_tidegate.png", (108.0, -112.0, 20.0), (98.0, -88.0, 5.6), 38, (1280, 720))
    shot("river_overview.png", (35.0, -180.0, 145.0), (78.0, -10.0, 8.0), 34, (1400, 900))
    for o in rig:
        data = o.data; bpy.data.objects.remove(o, do_unlink=True)
        if isinstance(data, bpy.types.Camera) and data.users == 0: bpy.data.cameras.remove(data)
        elif isinstance(data, bpy.types.Light) and data.users == 0: bpy.data.lights.remove(data)
    if rig_col.name in bpy.data.collections: bpy.data.collections.remove(rig_col)
    scn.camera = old_cam
    for cl in bpy.data.collections: cl.hide_render = old_hide.get(cl.name, False)
    scn.render.resolution_x, scn.render.resolution_y, scn.render.resolution_percentage = old_res
    scn.render.filepath = old_fp; scn.render.image_settings.file_format = old_fmt
    bpy.context.view_layer.update()

def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); os.makedirs(EXPORT_DIR, exist_ok=True)
    tex_path, tex8 = gen_water_texture()
    ob, meta, glb, size = build_river_mesh()
    render_previews()
    print("\n=== WATER SUMMARY ===")
    print("mesh:", meta["mesh"], "glb:", glb, size, "bytes")
    lp.scene_ready(bpy.context.scene)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))

if __name__ == "__main__":
    main()

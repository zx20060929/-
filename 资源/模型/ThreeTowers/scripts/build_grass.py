# -*- coding: utf-8 -*-
# 《三塔之村》草地精致化 (Terrain grass detail) —— 程序纹理 + 地表草色增强 + 立体草丛/野花/芦苇 + 风摆 GN + 分块导出
# 1) terrain/tex_grass_detail_512.png: 512x512 可平铺程序化草叶纹理 (RGB)
# 2) Terrain_Preview 顶点色草地重绘 (确定性: 多层色差/近河湿绿/污染建筑周边枯黄), 并重导 export/terrain_preview.glb
# 3) Grass 集合: 5x5 空间分块 Grass_Chunk_r_c (每块一个合并网格, 共用 M_Grass + GrassWind GN):
#      草甸 ~9000 丛 (每丛 5-6 片 3 三角弯折草叶) + 野花 ~800 丛 + 河岸芦苇/香蒲 ~350 丛 ≈ 10,150 丛 / ~18 万+ 三角
#      UV0=草纹理平铺; UV1=(摆动权重, 相位) [给引擎风摆]; 点属性 sway/gphase [给 Blender GN 风摆]
# 4) 导出 export/terrain_grass.glb + export/terrain_grass_meta.json + 预览图 previews/grass_*.png
import bpy, bmesh, os, json, math, struct, zlib, time, importlib.util
from mathutils import Vector, Euler, kdtree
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
SEED = 20261214

# ----------------------------------------------------------------------------- png io
def write_png(path, arr):
    if arr.dtype == np.uint16:
        H, W = arr.shape; depth, ctype = 16, 0
        rows = [np.frombuffer(row.astype(">u2").tobytes(), dtype=np.uint8) for row in arr]
    elif arr.ndim == 2:
        H, W = arr.shape; depth, ctype = 8, 0
        rows = [row.astype(np.uint8) for row in arr]
    elif arr.shape[2] == 3:
        H, W, _ = arr.shape; depth, ctype = 8, 2
        rows = [row.astype(np.uint8).reshape(-1) for row in arr]
    else:
        H, W, _ = arr.shape; depth, ctype = 8, 6
        rows = [row.astype(np.uint8).reshape(-1) for row in arr]
    raw = b"".join(b"\x00" + r.tobytes() for r in rows)
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, depth, ctype, 0, 0, 0)) \
          + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f: f.write(png)

def read_png(path):
    """读取本项目生成的非隔行 PNG (gray8/gray16/RGB8/RGBA8), 返回 float32 0..1 (H,W) 或 (H,W,C), row0=图像顶行(北)"""
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos = 8; idat = b""; W = H = depth = ctype = None
    while pos < len(data):
        ln = struct.unpack(">I", data[pos:pos + 4])[0]; tag = data[pos + 4:pos + 8]; body = data[pos + 8:pos + 8 + ln]
        if tag == b"IHDR":
            W, H, depth, ctype, comp, flt, inter = struct.unpack(">IIBBBBB", body)
            assert inter == 0, "interlaced png unsupported"
        elif tag == b"IDAT": idat += body
        elif tag == b"IEND": break
        pos += 12 + ln
    ch = {0: 1, 2: 3, 6: 4}[ctype]; bpp = ch * (depth // 8)
    raw = zlib.decompress(idat); stride = W * bpp
    out = np.zeros((H, stride), dtype=np.uint8)
    prev = np.zeros(stride, dtype=np.uint8); p = 0
    for y in range(H):
        ft = raw[p]; p += 1
        cur = np.frombuffer(raw[p:p + stride], dtype=np.uint8).astype(np.int32).copy(); p += stride
        if ft == 0: pass
        elif ft == 1:
            for i in range(bpp, stride): cur[i] = (cur[i] + cur[i - bpp]) & 255
        elif ft == 2: cur = (cur + prev) & 255
        elif ft == 3:
            for i in range(stride):
                a = cur[i - bpp] if i >= bpp else 0
                cur[i] = (cur[i] + ((a + int(prev[i])) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = cur[i - bpp] if i >= bpp else 0; b = int(prev[i]); c = int(prev[i - bpp]) if i >= bpp else 0
                pa = abs(b - c); pb = abs(a - c); pc = abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                cur[i] = (cur[i] + pr) & 255
        out[y] = cur.astype(np.uint8); prev = cur.astype(np.uint8)
    if depth == 16:
        arr16 = np.frombuffer(out.tobytes(), dtype=">u2").reshape(H, W * ch).astype(np.float32) / 65535.0
        return arr16.reshape(H, W) if ch == 1 else arr16.reshape(H, W, ch)
    arrf = out.reshape(H, W * ch).astype(np.float32) / 255.0
    if ch == 1: return arrf.reshape(H, W)
    return arrf.reshape(H, W, ch)

# ----------------------------------------------------------------------------- build_terrain helpers
def load_bt():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "build_terrain.py")
    spec = importlib.util.spec_from_file_location("_bt_mod", path)
    mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
    return mod

BT = load_bt()
def S(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t)
def hexlin(h): return np.array(BT.hex2lin(h), dtype=np.float32)
def mixc(a, b, t):
    t = np.clip(np.asarray(t, dtype=np.float32), 0.0, 1.0)
    if t.ndim == 1: t = t[:, None]
    elif t.ndim == 0: t = t.reshape(1, 1)
    a = np.asarray(a, dtype=np.float32); b = np.asarray(b, dtype=np.float32)
    if a.ndim == 1: a = a[None, :]
    if b.ndim == 1: b = b[None, :]
    return a * (1.0 - t) + b * t
def sstep(x, a, b): return S(x, a, b)

# ----------------------------------------------------------------------------- load terrain data
META = json.load(open(os.path.join(TERRAIN_DIR, "terrain_meta.json"), encoding="utf-8"))
HM = META["height_map"]
H_TOP = read_png(os.path.join(TERRAIN_DIR, "terrain_height_1025.png"))            # row0=north
H_GRID = (HM["zmin"] + H_TOP * (HM["zmax"] - HM["zmin"]))[::-1, :].astype(np.float32)  # row0=south -> bilinear
SPLAT_TOP = read_png(os.path.join(TERRAIN_DIR, "terrain_splat_1024.png"))
SPLAT = SPLAT_TOP[::-1, :, :].astype(np.float32)
GRASSMASK = read_png(os.path.join(TERRAIN_DIR, "terrain_grassmask_512.png"))[::-1, :].astype(np.float32)
CELL_H = 300.0 / (H_GRID.shape[0] - 1)
_gy, _gx = np.gradient(H_GRID, CELL_H)
SLOPE_GRID = np.degrees(np.arctan(np.hypot(_gx, _gy))).astype(np.float32)

def sample_h(x, y): return BT.bilinear(H_GRID, np.asarray(x, np.float64), np.asarray(y, np.float64))
def sample_splat(i, x, y): return BT.sample_cells(SPLAT[:, :, i], np.asarray(x, np.float64), np.asarray(y, np.float64))
def sample_mask(x, y): return BT.sample_cells(GRASSMASK, np.asarray(x, np.float64), np.asarray(y, np.float64))
def sample_slope(x, y): return BT.bilinear(SLOPE_GRID, np.asarray(x, np.float64), np.asarray(y, np.float64))
def fbm(x, y, seed, wl, octv=3, gain=0.5):
    return BT.fbm(np.asarray(x, np.float64), np.asarray(y, np.float64), seed, wavelength=wl, octaves=octv, gain=gain)

# ----------------------------------------------------------------------------- 1. tileable grass texture 512
def gen_grass_texture():
    n = 512; u = (np.arange(n) + 0.5) / n; U, V = np.meshgrid(u, u)
    rng = np.random.default_rng(SEED + 301)
    def pnoise(seed, nterms, kxr, kyr, kxmin=1, kymin=0):
        r = np.random.default_rng(seed); out = np.zeros_like(U)
        for _ in range(nterms):
            kx = int(r.integers(kxmin, kxr + 1)); ky = int(r.integers(kymin, kyr + 1))
            if kx == 0 and ky == 0: kx = 1
            out += np.sin(2 * np.pi * (kx * U + ky * V) + r.uniform(0, 2 * np.pi)) / (1.0 + 0.12 * (abs(kx) + abs(ky)))
        return out / (nterms * 0.45)
    broad = pnoise(SEED + 311, 10, 3, 3)
    # 竖向(沿草叶长度 V)拉长笔触: 高横向频率, 低纵向频率
    streak = pnoise(SEED + 312, 16, 26, 3, kxmin=6)
    fine = pnoise(SEED + 313, 14, 48, 6, kxmin=12)
    patch = pnoise(SEED + 314, 6, 2, 2)
    # 作为"细节乘数贴图": 线性亮度约 0.62..1.05, 略带黄绿冷暖变化 (与顶点色相乘得到最终草色)
    t = np.clip(0.50 + 0.22 * broad + 0.26 * streak + 0.14 * fine, 0, 1)
    val = np.clip(0.66 + 0.30 * t + 0.08 * fine, 0.55, 1.08)
    yw = np.clip(0.5 + 0.5 * patch - 0.5, 0, 1) * 1.5
    col = np.stack([val * (0.94 + 0.06 * yw), val * (1.00 + 0.02 * (t - 0.5)), val * (0.90 - 0.06 * yw + 0.10 * (t - 0.5))], axis=-1)
    col = np.clip(col, 0.40, 1.12)
    # sRGB 编码写 PNG (Blender/glTF 以 sRGB 贴图读取)
    srgb = np.where(col <= 0.0031308, col * 12.92, 1.055 * np.power(np.clip(col, 0, 1), 1 / 2.4) - 0.055)
    arr8 = np.round(np.clip(srgb, 0, 1) * 255).astype(np.uint8)
    fp = os.path.join(TERRAIN_DIR, "tex_grass_detail_512.png")
    write_png(fp, arr8)
    print("grass texture:", fp, arr8.shape, "seam diff x/y:",
          float(np.abs(arr8[:, 0].astype(int) - arr8[:, -1].astype(int)).mean()),
          float(np.abs(arr8[0, :].astype(int) - arr8[-1, :].astype(int)).mean()))
    return fp, arr8

# ----------------------------------------------------------------------------- 2. terrain grass color refinement
G_LANDMARKS_CORRUPT = [(-45.0, 25.0, 15.0), (32.0, -14.0, 14.0), (20.0, 115.0, 12.0)]   # 风车/水车/烽火塔 (枯黄影响半径)
RIVER_PTS = np.array(META["river"]["centerline"], dtype=np.float64)

def refine_terrain_colors():
    ob = bpy.data.objects.get("Terrain_Preview")
    if ob is None: raise RuntimeError("Terrain_Preview missing")
    me = ob.data
    nv = len(me.vertices)
    vco = np.empty(nv * 3, np.float32); me.vertices.foreach_get("co", vco); co = vco.reshape(-1, 3)
    GX = co[:, 0].astype(np.float64); GY = co[:, 1].astype(np.float64); GZ = co[:, 2].astype(np.float64)
    wg = sample_splat(0, GX, GY); wk = sample_splat(1, GX, GY); wd = sample_splat(2, GX, GY); wa = sample_splat(3, GX, GY)
    tot = wg + wk + wd + wa; tot = np.where(tot < 1e-4, 1.0, tot)
    wg, wk, wd, wa = wg / tot, wk / tot, wd / tot, wa / tot
    nz = fbm(GX, GY, SEED + 11, 26.0, 3, 0.55)
    # 原版非草地分量 (保持与 build_terrain 一致)
    c_rock = hexlin(BT.CFG["COLORS"]["stone_shade"]); c_rock2 = hexlin("#C4BCA6")
    c_dirt = hexlin("#A8835A"); c_wet_water = hexlin("#2A4A52")
    nzc = np.clip(nz, 0, 1)
    elev = S(GZ, 40.0, 70.0)[..., None]
    kc = c_rock[None, :] + (c_rock2 - c_rock)[None, :] * np.clip(0.5 + nz, 0, 1)[:, None] * (1 - 0.5 * elev) + elev * 0.18
    dc = c_dirt[None, :] * (0.9 + 0.1 * nzc)[:, None]
    # 原版水面色 -> 改为湿暗河滩沙石 (新水面接管蓝色)
    xc = np.clip(wa, 0, 1)[:, None]
    wcol = mixc(hexlin("#5A5F52")[None, :], c_wet_water[None, :], np.clip(0.35 + 0.4 * (0.5 + 0.5 * fbm(GX, GY, SEED + 51, 7.0, 2)), 0, 1))
    # 新草地颜色 (多层确定性色差)
    n_big = fbm(GX, GY, SEED + 321, 78.0, 3, 0.55)
    n_med = fbm(GX, GY, SEED + 322, 24.0, 3, 0.55)
    n_fin = fbm(GX, GY, SEED + 323, 6.5, 3, 0.55)
    n_mic = fbm(GX, GY, SEED + 324, 2.2, 2, 0.5)
    n_dry = fbm(GX, GY, SEED + 325, 34.0, 2, 0.5)
    g_dark = hexlin("#4B7A42"); g_mid = hexlin("#6DA257"); g_light = hexlin("#9CC56B"); g_yel = hexlin("#C2C46E")
    t = np.clip(0.50 + 0.24 * n_big + 0.20 * n_med + 0.13 * n_fin + 0.07 * n_mic, 0, 1)
    gc = np.where((t < 0.5)[:, None], mixc(g_dark[None, :], g_mid[None, :], t[:, None] * 2.0),
                  mixc(g_mid[None, :], g_light[None, :], (t[:, None] - 0.5) * 2.0))
    # 枯黄/暖色斑块 (自然干草)
    yw = np.clip((n_dry - 0.20) * 1.7, 0, 1) * 0.34
    gc = gc * (1 - yw[:, None]) + g_yel[None, :] * yw[:, None]
    # 近河湿绿: 距河道中心线
    kd = kdtree.KDTree(len(RIVER_PTS)); 
    for k, (px, py, pz) in enumerate(RIVER_PTS): kd.insert((px, py, 0.0), k); kd.balance()
    dist_r = np.empty(nv, np.float32)
    for i in range(nv):
        co_, idx_, d_ = kd.find((GX[i], GY[i], 0.0)); dist_r[i] = d_
    wet = 1.0 - S(dist_r, 10.0, 30.0)
    wet_col = hexlin("#3F7A52")
    gc = gc * (1 - 0.34 * wet[:, None]) + wet_col[None, :] * (0.34 * wet[:, None])
    gc *= (0.90 + 0.22 * wet)[:, None]
    gc = gc * (0.97 + 0.07 * np.cos(np.minimum(SLOPE_GRID[0, 0] if False else sample_slope(GX, GY), 40.0) * math.pi / 60.0))[:, None]
    # 污染建筑周边略枯黄偏灰
    corrupt = np.zeros(nv, np.float32)
    for (lx, ly, lr) in G_LANDMARKS_CORRUPT:
        dd = np.hypot(GX - lx, GY - ly)
        corrupt = np.maximum(corrupt, 1.0 - S(dd, lr * 0.55, lr * 1.55))
    dry = hexlin("#A89B68")
    cf = (corrupt * (0.42 + 0.20 * np.clip(0.5 + 0.5 * n_med, 0, 1)))[:, None]
    gc = gc * (1 - cf) + dry[None, :] * cf
    # 微亮度起伏
    gc = gc * (0.94 + 0.10 * np.clip(0.5 + 0.5 * n_mic + 0.4 * n_fin, 0, 1))[:, None]
    gc = np.clip(gc, 0, 1)
    colr = np.clip(gc * wg[:, None] + kc * wk[:, None] + dc * wd[:, None] + wcol * wa[:, None], 0, 1)
    # 写回 corner 颜色
    attr = me.color_attributes.get("Col")
    if attr is None: attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
    lv = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", lv)
    rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = colr[lv]
    attr.data.foreach_set("color", rgba.ravel())
    me.color_attributes.active_color = attr
    try: me.color_attributes.render_color_index = list(me.color_attributes).index(attr)
    except Exception: pass
    me.update()
    print("terrain grass colors refined: verts", nv, "grass mean rgb", colr[wg > 0.5].mean(axis=0).round(3),
          "wet cells", float((wet > 0.3).mean()), "corrupt cells", float((corrupt > 0.2).mean()))
    # 重导 terrain_preview.glb (只换颜色)
    for o in bpy.context.scene.objects:
        try: o.select_set(False)
        except Exception: pass
    ob.select_set(True); bpy.context.view_layer.objects.active = ob
    props = bpy.ops.export_scene.gltf.get_rna_type().properties.keys()
    kw = dict(filepath=os.path.join(EXPORT_DIR, "terrain_preview.glb"), export_format='GLB', use_selection=True)
    for k, v in (("export_apply", True), ("export_yup", True), ("export_texcoords", True), ("export_normals", True),
                 ("export_materials", 'EXPORT'), ("export_cameras", False), ("export_lights", False), ("export_animations", False)):
        if k in props: kw[k] = v
    if "export_vertex_color" in props:
        items = [i.identifier for i in bpy.ops.export_scene.gltf.get_rna_type().properties["export_vertex_color"].enum_items]
        kw["export_vertex_color"] = 'ACTIVE' if 'ACTIVE' in items else ('MATERIAL' if 'MATERIAL' in items else items[0])
    if "export_all_vertex_colors" in props: kw["export_all_vertex_colors"] = False
    bpy.ops.export_scene.gltf(**kw); ob.select_set(False)
    print("exported terrain_preview.glb", os.path.getsize(kw["filepath"]), "bytes")

# ----------------------------------------------------------------------------- 3. grass geometry
C_WIND = np.array([0.94, 0.34], dtype=np.float32)     # 主导风向 (XY 平面, 朝 +X 略偏 +Y)

def clump_meadow(rng, h0, tint, phase):
    verts = []; faces = []; cols = []; uv0 = []; uv1 = []
    nb = int(rng.integers(7, 10))
    c_base = mixc(hexlin("#4E7B40")[None, :], hexlin("#6A9450")[None, :], np.array([tint]))[0] * rng.uniform(0.92, 1.10)
    c_tip = mixc(hexlin("#9EC568")[None, :], hexlin("#BFD87E")[None, :], np.array([rng.uniform(0, 1)]))[0] * rng.uniform(0.95, 1.12)
    for bi in range(nb):
        ang = rng.uniform(0, 2 * math.pi); r0 = rng.uniform(0.03, 0.26)
        base = np.array([r0 * math.cos(ang), r0 * math.sin(ang), 0.0])
        yawb = rng.uniform(0, math.pi); wx, wy = math.cos(yawb), math.sin(yawb)
        h = h0 * rng.uniform(0.80, 1.12); wb = rng.uniform(0.078, 0.112) * (0.80 + 0.30 * h0 / 0.6)
        lean = h * rng.uniform(0.22, 0.46); ld = ang + rng.normal(0.0, 0.45)
        bend = np.array([math.cos(ld) * lean + C_WIND[0] * 0.12 * h, math.sin(ld) * lean + C_WIND[1] * 0.12 * h])
        i = len(verts)
        p0 = base; hw = wb / 2
        bL = p0 + np.array([wx * hw, wy * hw, 0.0]); bR = p0 - np.array([wx * hw, wy * hw, 0.0])
        mp = p0 + np.array([bend[0] * 0.38, bend[1] * 0.38, h * 0.55]); wm = hw * 0.52
        mL = mp + np.array([wx * wm, wy * wm, 0.0]); mR = mp - np.array([wx * wm, wy * wm, 0.0])
        tip = p0 + np.array([bend[0], bend[1], h])
        verts += [bL, bR, mL, mR, tip]
        faces += [(i, i + 1, i + 3, i + 2), (i + 2, i + 3, i + 4)]
        cm = c_base * 0.52 + c_tip * 0.48
        cols += [c_base, c_base, cm, cm, c_tip]
        uv0 += [(0.0, 0.0), (0.5, 0.0), (0.10, h * 1.1), (0.40, h * 1.1), (0.25, h * 2.2)]
        uv1 += [(0.0, phase), (0.0, phase), (0.58, phase), (0.58, phase), (1.0, phase)]
    return verts, faces, cols, uv0, uv1

def clump_reed(rng, scale, tint, phase):
    verts = []; faces = []; cols = []; uv0 = []; uv1 = []
    nb = int(rng.integers(4, 6))
    c_base = mixc(hexlin("#4E6A32")[None, :], hexlin("#647C3E")[None, :], np.array([tint]))[0]
    c_tip = mixc(hexlin("#8FA457")[None, :], hexlin("#B0B96A")[None, :], np.array([rng.uniform(0, 1)]))[0]
    tips = []
    for bi in range(nb):
        ang = rng.uniform(0, 2 * math.pi); r0 = rng.uniform(0.02, 0.13) * scale
        base = np.array([r0 * math.cos(ang), r0 * math.sin(ang), 0.0])
        yawb = rng.uniform(0, math.pi); wx, wy = math.cos(yawb), math.sin(yawb)
        h = scale * rng.uniform(1.0, 1.45); wb = rng.uniform(0.036, 0.055)
        lean = h * rng.uniform(0.07, 0.16); ld = ang + rng.normal(0.0, 0.4)
        bend = np.array([math.cos(ld) * lean + C_WIND[0] * 0.08 * h, math.sin(ld) * lean + C_WIND[1] * 0.08 * h])
        i = len(verts); p0 = base; hw = wb / 2
        bL = p0 + np.array([wx * hw, wy * hw, 0.0]); bR = p0 - np.array([wx * hw, wy * hw, 0.0])
        mp = p0 + np.array([bend[0] * 0.38, bend[1] * 0.38, h * 0.58]); wm = hw * 0.55
        mL = mp + np.array([wx * wm, wy * wm, 0.0]); mR = mp - np.array([wx * wm, wy * wm, 0.0])
        tip = p0 + np.array([bend[0], bend[1], h])
        verts += [bL, bR, mL, mR, tip]; faces += [(i, i + 1, i + 3, i + 2), (i + 2, i + 3, i + 4)]
        cm = c_base * 0.5 + c_tip * 0.5; cols += [c_base, c_base, cm, cm, c_tip]
        uv0 += [(0.0, 0.0), (0.5, 0.0), (0.10, h * 1.1), (0.40, h * 1.1), (0.25, h * 2.2)]
        uv1 += [(0.0, phase), (0.0, phase), (0.58, phase), (0.58, phase), (1.0, phase)]
        tips.append(tip)
    # 香蒲棒 (1-2 根): 4 棱柱
    ncat = int(rng.integers(1, 3))
    c_cat = hexlin("#5E3F26") * rng.uniform(0.88, 1.08)
    for j in range(min(ncat, len(tips))):
        ctr = tips[j] + np.array([0.0, 0.0, 0.05]); r_ = 0.036; hh = 0.22
        i = len(verts); a0 = rng.uniform(0, 1.5)
        ring0 = []; ring1 = []
        for k in range(4):
            a_ = a0 + k * math.pi / 2; off = np.array([math.cos(a_) * r_, math.sin(a_) * r_, 0.0])
            ring0.append(ctr - np.array([0, 0, hh / 2]) + off); ring1.append(ctr + np.array([0, 0, hh / 2]) + off)
        verts += ring0 + ring1
        faces += [(i, i + 1, i + 5, i + 4), (i + 1, i + 2, i + 6, i + 5), (i + 2, i + 3, i + 7, i + 6), (i + 3, i, i + 4, i + 7),
                  (i + 4, i + 5, i + 6, i + 7), (i + 3, i + 2, i + 1, i)]
        cols += [c_cat] * 8
        uv0 += [(0.25, 0.0)] * 8
        uv1 += [(0.95, phase)] * 8
    return verts, faces, cols, uv0, uv1

def clump_flower(rng, scale, phase, fcolor_idx):
    verts = []; faces = []; cols = []; uv0 = []; uv1 = []
    palette = [hexlin("#F2EFE0"), hexlin("#F4D552"), hexlin("#B79CE0")]
    fc = palette[fcolor_idx % 3] * rng.uniform(0.92, 1.08)
    c_stem = hexlin("#4E7A3C")
    ns = int(rng.integers(1, 4))
    for si in range(ns):
        ang = rng.uniform(0, 2 * math.pi); r0 = rng.uniform(0.02, 0.12) * scale
        base = np.array([r0 * math.cos(ang), r0 * math.sin(ang), 0.0])
        h = scale * rng.uniform(0.20, 0.36); yawb = rng.uniform(0, math.pi)
        wx, wy = math.cos(yawb), math.sin(yawb); wb = 0.024
        ld = ang + rng.normal(0, 0.4); bend = np.array([math.cos(ld) * h * 0.18, math.sin(ld) * h * 0.18])
        i = len(verts); hw = wb / 2
        bL = base + np.array([wx * hw, wy * hw, 0.0]); bR = base - np.array([wx * hw, wy * hw, 0.0])
        tL = base + np.array([bend[0], bend[1], h]) + np.array([wx * hw * 0.5, wy * hw * 0.5, 0.0])
        tR = base + np.array([bend[0], bend[1], h]) - np.array([wx * hw * 0.5, wy * hw * 0.5, 0.0])
        verts += [bL, bR, tR, tL]; faces += [(i, i + 1, i + 2, i + 3)]
        cols += [c_stem, c_stem, c_stem * 1.05, c_stem * 1.05]
        uv0 += [(0.25, 0.0)] * 4; uv1 += [(0.0, phase), (0.0, phase), (0.7, phase), (0.7, phase)]
        # 花头: 2 片交叉小四边形
        top = base + np.array([bend[0], bend[1], h + 0.015])
        fs = rng.uniform(0.052, 0.078) * (0.85 + 0.3 * scale)
        for qi, (dx, dy) in enumerate(((1.0, 0.0), (0.0, 1.0))):
            i = len(verts)
            q = [top + np.array([-dx * fs, -dy * fs, -fs * 0.25]), top + np.array([dx * fs, -dy * fs, -fs * 0.25]),
                 top + np.array([dx * fs, dy * fs, fs * 0.35]), top + np.array([-dx * fs, dy * fs, fs * 0.35])]
            verts += q; faces += [(i, i + 1, i + 2, i + 3)]
            cols += [fc * 0.92, fc * 0.92, fc * 1.06, fc * 1.06]
            uv0 += [(0.25, 0.0)] * 4; uv1 += [(1.0, phase)] * 4
    return verts, faces, cols, uv0, uv1

def make_wind_group():
    ng = bpy.data.node_groups.get("GrassWind") or bpy.data.node_groups.new("GrassWind", 'GeometryNodeTree')
    for nd in list(ng.nodes): ng.nodes.remove(nd)
    # 清理旧 interface
    for it in list(ng.interface.items_tree):
        try: ng.interface.remove(it)
        except Exception: pass
    ng.interface.new_socket("Geometry", in_out='INPUT', socket_type='NodeSocketGeometry')
    ng.interface.new_socket("Geometry", in_out='OUTPUT', socket_type='NodeSocketGeometry')
    N = ng.nodes; L = ng.links
    gin = N.new("NodeGroupInput"); gin.location = (-900, 0)
    gout = N.new("NodeGroupOutput"); gout.location = (600, 0)
    setp = N.new("GeometryNodeSetPosition"); setp.location = (360, 0)
    pos = N.new("GeometryNodeInputPosition"); pos.location = (-860, -160)
    sep = N.new("ShaderNodeSeparateXYZ"); sep.location = (-680, -160)
    L.new(pos.outputs["Position"], sep.inputs["Vector"])
    sway = N.new("GeometryNodeInputNamedAttribute"); sway.location = (-860, -360); sway.data_type = 'FLOAT'; sway.inputs["Name"].default_value = "sway"
    gph = N.new("GeometryNodeInputNamedAttribute"); gph.location = (-860, -480); gph.data_type = 'FLOAT'; gph.inputs["Name"].default_value = "gphase"
    tm = N.new("GeometryNodeInputSceneTime"); tm.location = (-860, -600)
    def math_(op, a=None, b=None, loc=(0, 0), label=None):
        n = N.new("ShaderNodeMath"); n.operation = op; n.location = loc
        if label: n.label = label
        if a is not None:
            if hasattr(a, "is_output"): L.new(a, n.inputs[0])
            else: n.inputs[0].default_value = a
        if b is not None:
            if hasattr(b, "is_output"): L.new(b, n.inputs[1])
            else: n.inputs[1].default_value = b
        return n.outputs[0]
    two_pi = 2 * math.pi
    # a1 = t*(2pi/4) + phase*2pi + x*0.45 + y*0.18
    t1 = math_('MULTIPLY', tm.outputs["Seconds"], two_pi / 4.0, (-560, -560))
    p1 = math_('MULTIPLY', gph.outputs["Attribute"], two_pi, (-560, -460))
    xw = math_('MULTIPLY', sep.outputs["X"], 0.45, (-560, -340))
    yw = math_('MULTIPLY', sep.outputs["Y"], 0.18, (-560, -260))
    a1 = math_('ADD', math_('ADD', t1, p1, (-380, -520)), math_('ADD', xw, yw, (-380, -300)), (-220, -420))
    w1 = math_('SINE', a1, None, (-80, -420))
    # w2 = sin(t*(2pi/8) + phase*2pi + x*0.27 - y*0.40)
    t2 = math_('MULTIPLY', tm.outputs["Seconds"], two_pi / 8.0, (-560, -720))
    xw2 = math_('MULTIPLY', sep.outputs["X"], 0.27, (-560, -800))
    yw2 = math_('MULTIPLY', sep.outputs["Y"], 0.40, (-560, -880))
    a2 = math_('ADD', math_('ADD', t2, p1, (-380, -680)), math_('SUBTRACT', xw2, yw2, (-380, -820)), (-220, -700))
    w2 = math_('SINE', a2, None, (-80, -700))
    comb = math_('ADD', math_('MULTIPLY', w1, 0.62, (60, -440)), math_('MULTIPLY', w2, 0.38, (60, -640)), (180, -520))
    comb2 = math_('ADD', comb, 0.16, (180, -340))
    swp = math_('POWER', sway.outputs["Attribute"], 1.6, (-560, -220))
    disp = math_('MULTIPLY', math_('MULTIPLY', swp, 0.17, (-360, -200)), comb2, (-100, -200))
    ox = math_('MULTIPLY', disp, float(C_WIND[0]), (120, -180))
    oy = math_('MULTIPLY', disp, float(C_WIND[1]), (120, -260))
    oz = math_('MULTIPLY', disp, -0.20, (120, -340))
    combv = N.new("ShaderNodeCombineXYZ"); combv.location = (180, -240)
    L.new(ox, combv.inputs["X"]); L.new(oy, combv.inputs["Y"]); L.new(oz, combv.inputs["Z"])
    L.new(gin.outputs["Geometry"], setp.inputs["Geometry"])
    L.new(combv.outputs["Vector"], setp.inputs["Offset"])
    L.new(setp.outputs["Geometry"], gout.inputs["Geometry"])
    return ng

def get_grass_material(tex_path):
    mat = bpy.data.materials.get("M_Grass") or bpy.data.materials.new("M_Grass")
    mat.use_nodes = True; nt = mat.node_tree
    for nd in list(nt.nodes): nt.nodes.remove(nd)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (560, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (260, 0)
    bsdf.inputs["Roughness"].default_value = 0.88; bsdf.inputs["Metallic"].default_value = 0.0
    if "Specular IOR Level" in bsdf.inputs: bsdf.inputs["Specular IOR Level"].default_value = 0.22
    img = bpy.data.images.load(tex_path, check_existing=True); img.colorspace_settings.name = 'sRGB'
    tex = nt.nodes.new("ShaderNodeTexImage"); tex.location = (-360, 140); tex.image = img; tex.extension = 'REPEAT'; tex.interpolation = 'Linear'
    uv = nt.nodes.new("ShaderNodeUVMap"); uv.location = (-580, 140); uv.uv_map = "UVMap"
    vc = nt.nodes.new("ShaderNodeVertexColor"); vc.location = (-360, -140); vc.layer_name = "Col"
    mix = nt.nodes.new("ShaderNodeMixRGB"); mix.blend_type = 'MULTIPLY'; mix.location = (-80, 20); mix.inputs["Fac"].default_value = 1.0
    nt.links.new(uv.outputs["UV"], tex.inputs["Vector"])
    nt.links.new(tex.outputs["Color"], mix.inputs["Color1"])
    nt.links.new(vc.outputs["Color"], mix.inputs["Color2"])
    nt.links.new(mix.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
    mat.use_backface_culling = False; mat.diffuse_color = (0.35, 0.55, 0.25, 1.0)
    return mat

def build_grass(tex_path):
    # 清理旧集合/对象/属性
    for cname in ("Grass",):
        col = bpy.data.collections.get(cname)
        if col:
            for o in list(col.objects):
                data = o.data; bpy.data.objects.remove(o, do_unlink=True)
                if data and data.users == 0 and isinstance(data, bpy.types.Mesh): bpy.data.meshes.remove(data)
            bpy.data.collections.remove(col)
    ng = make_wind_group()
    mat = get_grass_material(tex_path)
    col = bpy.data.collections.new("Grass"); bpy.context.scene.collection.children.link(col)
    rng = np.random.default_rng(SEED + 400)
    # ---- 采样草甸位置 (vectorized weighted sampling)
    ncand = 140000
    cx_ = rng.uniform(-148.0, 148.0, ncand); cy_ = rng.uniform(-148.0, 148.0, ncand)
    wg = sample_splat(0, cx_, cy_); wk = sample_splat(1, cx_, cy_); wd = sample_splat(2, cx_, cy_); wa = sample_splat(3, cx_, cy_)
    gm = sample_mask(cx_, cy_); sl = sample_slope(cx_, cy_)
    ok = (gm > 0.05) & (wg > 0.30) & (wk < 0.42) & (wd < 0.18) & (wa < 0.10) & (sl < 34.0)
    ncl = 0.55 + 0.45 * np.clip(0.5 + 0.5 * fbm(cx_, cy_, SEED + 401, 18.0, 2, 0.5), 0, 1)
    rv = np.hypot(cx_, cy_); boost = 1.0 + 2.2 * (1.0 - S(rv, 18.0, 72.0))
    for lm in META["landmarks"]:
        if lm["id"] in ("village",): continue
        dd = np.hypot(cx_ - lm["x"], cy_ - lm["y"]); R = lm["radius"]
        boost += 1.1 * (1.0 - S(dd, R * 0.9, R * 1.9))
    # 路缘草更密 + 近河岸草甸略密
    boost += 0.85 * ((wd > 0.01) & (wd < 0.38))
    boost += 0.70 * ((wa > 0.005) & (wa < 0.45))
    p = np.where(ok, np.clip(gm * wg * ncl * boost, 0, 1), 0.0)
    n_meadow = 8800
    sel = rng.choice(ncand, size=n_meadow, replace=False, p=p / p.sum())
    mx = cx_[sel]; my = cy_[sel]
    # ---- 野花位置
    pf = np.where(ok & (sl < 26.0), np.clip(gm * wg * (0.35 + 0.65 * ncl) * (0.5 + 1.0 * boost * 0.7), 0, 1), 0.0)
    sel_f = rng.choice(ncand, size=800, replace=False, p=pf / pf.sum())
    fx = cx_[sel_f]; fy = cy_[sel_f]
    # ---- 芦苇位置: 沿河岸
    cl = np.array(META["river"]["centerline"], dtype=np.float64)      # x,y,z
    seg = np.hypot(np.diff(cl[:, 0]), np.diff(cl[:, 1])); arc = np.concatenate([[0.0], np.cumsum(seg)])
    tx = np.gradient(cl[:, 0]); ty = np.gradient(cl[:, 1]); tl = np.hypot(tx, ty) + 1e-9
    nx_ = -ty / tl; ny_ = tx / tl
    hw_ = BT.river_hw(arc)
    n_reeds = 330; rxs = []; rys = []; rzs = []
    nclusters = 150
    for ci in range(nclusters):
        k0 = rng.uniform(6, len(cl) - 8)
        side = 1.0 if rng.random() < 0.5 else -1.0
        nhere = int(rng.integers(4, 10))
        for j in range(nhere):
            k = int(np.clip(round(k0 + rng.uniform(-4, 4)), 1, len(cl) - 2))
            off = hw_[k] + rng.uniform(-0.10, 0.95)
            x = cl[k, 0] + nx_[k] * side * off + rng.normal(0, 0.12)
            y = cl[k, 1] + ny_[k] * side * off + rng.normal(0, 0.12)
            if abs(x) > 149.0 or abs(y) > 149.0: continue
            if sample_splat(2, np.array([x]), np.array([y]))[0] > 0.60: continue
            # 河岸坡较陡 (河床下切 2.5m), 允许到 68°; 贴水边即可
            if sample_slope(np.array([x]), np.array([y]))[0] > 68.0: continue
            rxs.append(x); rys.append(y)
            if len(rxs) >= n_reeds: break
        if len(rxs) >= n_reeds: break
    rxs = np.array(rxs[:n_reeds]); rys = np.array(rys[:n_reeds])
    print("grass sampled: meadow=%d flowers=%d reeds=%d (candidates ok=%d)" % (len(mx), len(fx), len(rxs), int(ok.sum())))
    # ---- 组装 5x5 分块
    NCH = 5; CHUNK = 60.0
    chunks = {}
    def chunk_key(x, y):
        ix = int(np.clip((x + 150.0) // CHUNK, 0, NCH - 1)); iy = int(np.clip((y + 150.0) // CHUNK, 0, NCH - 1))
        return (iy, ix)
    def chunk_get(k):
        if k not in chunks: chunks[k] = dict(v=[], f=[], c=[], u0=[], u1=[])
        return chunks[k]
    def append_clump(kind, x, y, z, scale, params):
        ch = chunk_get(chunk_key(x, y))
        phase = float(rng.random()); tint = float(rng.random())
        if kind == "meadow":
            h0 = params[0]
            vv, ff, cc, u0, u1 = clump_meadow(rng, h0, tint, phase)
        elif kind == "reed":
            vv, ff, cc, u0, u1 = clump_reed(rng, scale, tint, phase)
        else:
            vv, ff, cc, u0, u1 = clump_flower(rng, scale, phase, params[0])
        yaw = rng.uniform(0, 2 * math.pi); cyw, syw = math.cos(yaw), math.sin(yaw)
        base = len(ch["v"])
        for p, c_, a_, b_ in zip(vv, cc, u0, u1):
            px = p[0] * cyw - p[1] * syw + x; py = p[0] * syw + p[1] * cyw + y
            ch["v"].append((px, py, p[2] + z)); ch["c"].append(tuple(c_)); ch["u0"].append(tuple(a_)); ch["u1"].append(tuple(b_))
        for f in ff:
            ch["f"].append(tuple(i + base for i in f))
    # 高度/坡度
    mz = sample_h(mx, my) - 0.02
    for i in range(len(mx)):
        h0 = float(np.clip(rng.normal(0.60, 0.16), 0.36, 0.96))
        append_clump("meadow", float(mx[i]), float(my[i]), float(mz[i]), 1.0, (h0,))
    fz = sample_h(fx, fy) - 0.015
    for i in range(len(fx)):
        scale = float(rng.uniform(0.85, 1.2))
        append_clump("flower", float(fx[i]), float(fy[i]), float(fz[i]), scale, (i % 3,))
    rz = sample_h(rxs, rys) - 0.04
    for i in range(len(rxs)):
        scale = float(rng.uniform(0.85, 1.15))
        append_clump("reed", float(rxs[i]), float(rys[i]), float(rz[i]), scale, (0,))
    # ---- 创建分块 mesh 对象 + 材质 + GN
    objs = []; total_tris = 0; total_verts = 0; meta_chunks = []
    proto_counts = dict(meadow=len(mx), flower=len(fx), reed=len(rxs))
    for k in sorted(chunks.keys()):
        ch = chunks[k]
        if not ch["v"]: continue
        iy, ix = k
        name = "Grass_Chunk_%d_%d" % (iy, ix)
        me = bpy.data.meshes.new(name)
        me.from_pydata(ch["v"], [], ch["f"]); me.update()
        nv = len(me.vertices)
        me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), dtype=bool))
        # 顶点色
        attr = me.color_attributes.new(name="Col", type='FLOAT_COLOR', domain='CORNER')
        lv = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", lv)
        carr = np.array(ch["c"], dtype=np.float32)
        rgba = np.ones((len(me.loops), 4), np.float32); rgba[:, :3] = np.clip(carr[lv], 0, 1.25)
        attr.data.foreach_set("color", rgba.ravel()); me.color_attributes.active_color = attr
        try: me.color_attributes.render_color_index = 0
        except Exception: pass
        # UV0 / UV1
        u0 = me.uv_layers.new(name="UVMap"); uarr = np.array(ch["u0"], dtype=np.float32)[lv]
        u0.data.foreach_set("uv", uarr.ravel())
        u1 = me.uv_layers.new(name="UV1"); v1 = np.array(ch["u1"], dtype=np.float32)[lv]
        u1.data.foreach_set("uv", v1.ravel())
        # point attrs for GN
        sattr = me.attributes.new(name="sway", type='FLOAT', domain='POINT')
        sway_v = np.array(ch["u1"], dtype=np.float32)[:, 0]; sattr.data.foreach_set("value", sway_v)
        pattr = me.attributes.new(name="gphase", type='FLOAT', domain='POINT')
        phase_v = np.array(ch["u1"], dtype=np.float32)[:, 1]; pattr.data.foreach_set("value", phase_v)
        # 自定义法线: 统一向上偏软光照
        try: me.normals_split_custom_set_from_vertices([(0.0, 0.0, 1.0)] * nv)
        except Exception as e: print("custom normals skip:", repr(e)[:80])
        me.materials.append(mat)
        ob = bpy.data.objects.new(name, me); col.objects.link(ob)
        md = ob.modifiers.new("GrassWind", 'NODES'); md.node_group = ng
        objs.append(ob)
        tr = sum(len(p.vertices) - 2 for p in me.polygons); total_tris += tr; total_verts += nv
        xs_ = np.array(ch["v"])[:, 0]; ys_ = np.array(ch["v"])[:, 1]; zs_ = np.array(ch["v"])[:, 2]
        meta_chunks.append(dict(name=name, grid=[iy, ix], clumps=None, tris=int(tr), verts=int(nv),
                                bounds=[round(float(xs_.min()), 2), round(float(ys_.min()), 2), round(float(zs_.min()), 2),
                                        round(float(xs_.max()), 2), round(float(ys_.max()), 2), round(float(zs_.max()), 2)]))
    print("GRASS built: clumps=%d (%s) chunks=%d verts=%d tris=%d" %
          (sum(proto_counts.values()), proto_counts, len(objs), total_verts, total_tris))
    # ---- 导出 terrain_grass.glb (临时去掉 GN 修改器; 导出后加回)
    for ob in objs: ob.modifiers.remove(ob.modifiers["GrassWind"])
    bpy.context.view_layer.update()
    for o in bpy.context.scene.objects:
        try: o.select_set(False)
        except Exception: pass
    for ob in objs: ob.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    props = bpy.ops.export_scene.gltf.get_rna_type().properties.keys()
    glb = os.path.join(EXPORT_DIR, "terrain_grass.glb")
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
    for o in bpy.context.scene.objects:
        try: o.select_set(False)
        except Exception: pass
    # 加回 GN 修改器
    for ob in objs:
        md = ob.modifiers.new("GrassWind", 'NODES'); md.node_group = ng
    meta = dict(asset="terrain_grass", texture="terrain/tex_grass_detail_512.png",
                clumps=proto_counts, total_clumps=int(sum(proto_counts.values())), total_tris=int(total_tris), total_verts=int(total_verts),
                layout=dict(chunks=NCH, chunk_size_m=CHUNK, map_min=(-150.0, -150.0), map_max=(150.0, 150.0), chunks_meta=meta_chunks),
                attributes=dict(UV0="grass detail texture tiling (u across blade 0..0.5, v = height*2.2m)",
                                UV1="TEXCOORD_1: x = sway weight (0 root .. 1 tip), y = random phase 0..1 per clump",
                                COLOR_0="vertex color (linear RGB; multiply with texture baseColor)"),
                wind=dict(direction_xy=[float(C_WIND[0]), float(C_WIND[1])], max_tip_offset_m=0.17, primary_period_s=4.0, secondary_period_s=8.0,
                          hint="offset.xy = wind_dir * pow(sway,1.6) * 0.17 * (0.62*sin(2pi*t/4 + phase*2pi + 0.45*x + 0.18*y) + 0.38*sin(2pi*t/8 + phase*2pi + 0.27*x - 0.40*y) + 0.16); offset.z = -0.20*len(offset.xy)"),
                material_note="M_Grass: baseColor = tex_grass_detail_512 * COLOR_0; roughness 0.9, metallic 0, doubleSided=True")
    mp = os.path.join(EXPORT_DIR, "terrain_grass_meta.json")
    with open(mp, "w", encoding="utf-8") as f: json.dump(meta, f, ensure_ascii=False, indent=1)
    print("meta saved:", mp)
    return objs, meta, glb, size

# ----------------------------------------------------------------------------- preview rendering
def render_previews():
    scn = bpy.context.scene
    old_hide = {cl.name: cl.hide_render for cl in bpy.data.collections}
    old_cam = scn.camera
    old_res = (scn.render.resolution_x, scn.render.resolution_y, scn.render.resolution_percentage)
    old_fp = scn.render.filepath; old_fmt = scn.render.image_settings.file_format
    lp.outdoor_world(scn); lp.configure_eevee(scn)
    for cl in bpy.data.collections:
        if cl.name in ("Terrain", "Grass") or cl.name in ("BeaconTower", "Windmill", "Watermill", "Windwatch", "Tidegate", "Emberhold"):
            cl.hide_render = False
        elif "Overlay" in cl.name or "Collision" in cl.name or cl.name.startswith("PreviewRig") or cl.name == "Terrain_Preview_Rig":
            cl.hide_render = True
        else:
            cl.hide_render = False
    for o in bpy.data.objects:
        if o.type == 'MESH' and o.name.startswith("COL_"): o.hide_render = True
    # lights (统一户外三点日光)
    rig_col = bpy.data.collections.new("GrassTmpRig"); scn.collection.children.link(rig_col)
    rig_objs = lp.add_suns(rig_col, "outdoor")
    cd = bpy.data.cameras.new("GrassCamTmp"); cd.lens = 30; cd.clip_end = 2500
    cam = bpy.data.objects.new("GrassCamTmp", cd); scn.collection.objects.link(cam); scn.camera = cam; rig_objs.append(cam)
    scn.render.engine = 'BLENDER_EEVEE'
    try:
        pass
    except Exception: pass
    scn.render.resolution_percentage = 100; scn.render.image_settings.file_format = 'PNG'
    files = []
    def shot(name, loc, tgt, lens, res):
        cam.data.lens = lens; cam.location = loc
        cam.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
        scn.render.resolution_x, scn.render.resolution_y = res
        fp = os.path.join(PREVIEW_DIR, name); scn.render.filepath = fp
        scn.frame_set(30)
        bpy.ops.render.render(write_still=True); print("  rendered:", fp, os.path.exists(fp)); files.append(fp)
    shot("grass_overview.png", (30.0, -175.0, 128.0), (0.0, 25.0, 22.0), 30, (1400, 900))
    shot("grass_closeup_village.png", (-5.0, -22.0, 12.6), (-12.0, -8.0, 10.5), 42, (1280, 720))
    shot("grass_riverbank_reeds.png", (52.0, 6.0, 12.2), (46.0, -3.0, 8.9), 38, (1280, 720))
    shot("grass_landmarks_wide.png", (-20.0, -58.0, 46.0), (-10.0, 5.0, 16.0), 32, (1400, 900))
    # restore
    for o in rig_objs:
        data = o.data; bpy.data.objects.remove(o, do_unlink=True)
        if isinstance(data, bpy.types.Camera) and data.users == 0: bpy.data.cameras.remove(data)
        elif isinstance(data, bpy.types.Light) and data.users == 0: bpy.data.lights.remove(data)
    if rig_col.name in bpy.data.collections: bpy.data.collections.remove(rig_col)
    scn.camera = old_cam
    for cl in bpy.data.collections: cl.hide_render = old_hide.get(cl.name, False)
    scn.render.resolution_x, scn.render.resolution_y, scn.render.resolution_percentage = old_res
    scn.render.filepath = old_fp; scn.render.image_settings.file_format = old_fmt
    bpy.context.view_layer.update()
    return files

def main():
    t0 = time.time(); os.makedirs(PREVIEW_DIR, exist_ok=True); os.makedirs(EXPORT_DIR, exist_ok=True)
    tex_path, tex8 = gen_grass_texture()
    refine_terrain_colors()
    objs, meta, glb, size = build_grass(tex_path)
    files = render_previews()
    print("\n=== GRASS SUMMARY ===")
    print("clumps:", meta["clumps"], "total:", meta["total_clumps"], "tris:", meta["total_tris"], "verts:", meta["total_verts"])
    print("glb:", glb, size, "bytes | chunks:", len(meta["layout"]["chunks_meta"]))
    lp.scene_ready(bpy.context.scene)
    blend = os.path.join(ROOT, "ThreeTowers.blend")
    try:
        bpy.ops.wm.save_as_mainfile(filepath=blend); print("saved:", blend)
    except Exception as e: print("SAVE FAIL:", repr(e))
    print("done in %.2fs" % (time.time() - t0))

if __name__ == "__main__":
    main()
